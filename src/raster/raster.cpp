#include <algorithm>
#include "raster/raster.h"
namespace taro {
u32 blend(u32 d, u32 s, int cov) {
  u32 a = (s >> 24) * (u32)cov;                            // 0..65280
  if (a == 0) return d;
  if (a >= 65280) return s | 0xFF000000u;
  auto ch = [&](int k) { u32 x = s >> k & 255, y = d >> k & 255; return ((x * a + y * (65280 - a) + 32640) / 65280) << k; };
  return 0xFF000000u | ch(16) | ch(8) | ch(0);
}
u32 blend_alpha(u32 d, u32 s, int cov) {
  u32 a = ((s >> 24) * (u32)cov + 128) / 256, da = d >> 24;    // source alpha 0..255
  if (a == 0) return d;
  if (a == 255 || da == 0) return (s & 0xFFFFFF) | a << 24;
  u32 back = da * (255 - a), out = a * 255 + back;             // weights in 1/255
  auto ch = [&](int k) { u32 x = s >> k & 255, y = d >> k & 255; return ((x * a * 255 + y * back + out / 2) / out) << k; };
  return (out + 127) / 255 << 24 | ch(16) | ch(8) | ch(0);
}
u32 erase_pixel(u32 d, int cov) { u32 a = ((d >> 24) * (u32)(256 - cov) + 128) / 256; return a ? (d & 0xFFFFFF) | a << 24 : 0; }
static inline u32 mix(const Image& im, u32 d, u32 s, int cov) { return im.erase ? erase_pixel(d, cov) : im.alpha ? blend_alpha(d, s, cov) : blend(d, s, cov); }
static Rect isect(const Rect& a, const Rect& b) { Rect r{std::max(a.l, b.l), std::max(a.t, b.t), std::min(a.r, b.r), std::min(a.b, b.b)}; if (r.r < r.l) r.r = r.l; if (r.b < r.t) r.b = r.t; return r; }
void fill_rect(Image& im, const Rect& clip, const Rect& r0, u32 c) {
  Rect r = isect(isect(r0, clip), {0, 0, im.w, im.h});
  for (int y = r.t; y < r.b; y++) { u32* p = &im.px[(size_t)y * im.w]; if (c >> 24 == 255 && !im.erase) std::fill(p + r.l, p + r.r, c); else for (int x = r.l; x < r.r; x++) p[x] = mix(im, p[x], c, 256); }
}
void fill_rect_slow(Image& im, const Rect& clip, const Rect& r, u32 c) {
  for (int y = 0; y < im.h; y++) for (int x = 0; x < im.w; x++) if (r.has(x, y) && clip.has(x, y)) { u32& d = im.px[(size_t)y * im.w + x]; d = mix(im, d, c, 256); }
}
static i64 floor_div64(i64 a, i64 b) { i64 q = a / b; if (a % b != 0 && (a < 0) != (b < 0)) q--; return q; }
// An edge covers the sub-scanline ys when min(y0,y1) <= ys < max(y0,y1). A sample at xs is right of it when xs > x(ys).
void fill_path(Image& im, const Rect& clip0, const Path& p, u32 color) {
  Rect clip = isect(clip0, {0, 0, im.w, im.h}); if (clip.w() <= 0 || clip.h() <= 0) return;
  struct Edge { i32 x0, y0, x1, y1; int dir; }; vector<Edge> es; i32 ymin = INT32_MAX, ymax = INT32_MIN;
  for (auto& c : p.c) for (size_t i = 0; i < c.size(); i++) {
    Pt a = c[i], b = c[(i + 1) % c.size()]; if (a.y == b.y) continue;
    Edge e = a.y < b.y ? Edge{a.x, a.y, b.x, b.y, 1} : Edge{b.x, b.y, a.x, a.y, -1}; es.push_back(e); ymin = std::min(ymin, e.y0); ymax = std::max(ymax, e.y1);
  }
  if (es.empty()) return;
  int py0 = std::max(clip.t, (int)(ymin >> 8)), py1 = std::min(clip.b, (int)(ymax >> 8) + 1);
  vector<int> acc((size_t)clip.w() + 2); struct X { i64 i; int dir; }; vector<X> xs; i64 lo = (i64)clip.l * 16, hi = (i64)clip.r * 16;
  for (int y = py0; y < py1; y++) {
    std::fill(acc.begin(), acc.end(), 0); bool any = false;
    for (int k = 0; k < 16; k++) {
      i32 ys = y * 256 + k * 16 + 8; xs.clear();
      for (auto& e : es) if (e.y0 <= ys && ys < e.y1) {
        // smallest sample index i with (16 i + 8) > x(ys): 16 i + 8 > x0 + (ys-y0)*dx/dy
        i64 dy = e.y1 - e.y0, num = (i64)(e.x0 - 8) * dy + (i64)(ys - e.y0) * (e.x1 - e.x0);
        xs.push_back({floor_div64(num, 16 * dy) + 1, e.dir});
      }
      if (xs.empty()) continue;
      std::sort(xs.begin(), xs.end(), [](const X& a, const X& b) { return a.i < b.i; });
      int w = 0;
      for (size_t q = 0; q + 1 < xs.size(); q++) {
        w += xs[q].dir; if (TARO_FAULT("raster.evenodd") ? !(w & 1) : !w) continue;
        i64 a = std::max(xs[q].i, lo), b = std::min(xs[q + 1].i, hi); if (a >= b) continue;   // samples a..b-1 are inside
        any = true; int pa = (int)(a >> 4) - clip.l, pb = (int)((b - 1) >> 4) - clip.l;
        if (pa == pb) { acc[pa] += (int)(b - a); acc[pa + 1] -= (int)(b - a); }
        else {
          int first = 16 - (int)(a & 15), last = (int)((b - 1) & 15) + 1;
          acc[pa] += first; acc[pa + 1] += 16 - first; acc[pb] += last - 16; acc[pb + 1] -= last;
        }
      }
    }
    if (!any) continue;
    int cov = 0; u32* row = &im.px[(size_t)y * im.w];
    for (int x = 0; x < clip.w(); x++) { cov += acc[x]; if (cov) row[clip.l + x] = mix(im, row[clip.l + x], color, TARO_FAULT("render.cov_round") && cov == 128 ? 129 : cov); }
  }
}
void fill_path_slow(Image& im, const Rect& clip, const Path& p, u32 color) {
  for (int y = 0; y < im.h; y++) for (int x = 0; x < im.w; x++) {
    if (!clip.has(x, y)) continue;
    int cov = 0;
    for (int k = 0; k < 16; k++) for (int j = 0; j < 16; j++) {
      i64 sx = x * 256 + j * 16 + 8, sy = y * 256 + k * 16 + 8; int w = 0;
      for (auto& c : p.c) for (size_t i = 0; i < c.size(); i++) {
        Pt a = c[i], b = c[(i + 1) % c.size()]; if (a.y == b.y) continue;
        int dir = 1; if (a.y > b.y) { std::swap(a, b); dir = -1; }
        if (!(a.y <= sy && sy < b.y)) continue;
        // sample right of the edge: sx > a.x + (sy-a.y)*(b.x-a.x)/(b.y-a.y)
        if ((sx - a.x) * (b.y - a.y) > (sy - a.y) * (b.x - a.x)) w += dir;
      }
      if (w) cov++;
    }
    if (cov) { u32& d = im.px[(size_t)y * im.w + x]; d = mix(im, d, color, cov); }
  }
}
static const int kCos[17] = {65536, 65220, 64277, 62714, 60547, 57798, 54491, 50660, 46341, 41576, 36410, 30893, 25080, 19024, 12785, 6424, 0};   // cos(k*pi/32) * 65536
static i32 rmul(i32 r, int q) { return (i32)(((i64)r * q + 32768) >> 16); }
static void arc(vector<Pt>& v, i32 cx, i32 cy, i32 rx, i32 ry, int quad) {       // quarter turns clockwise on screen, starting at the top for quad 0
  for (int k = 0; k <= 16; k++) {
    int s = kCos[16 - k], c = kCos[k]; i32 dx, dy;
    switch (quad) { case 0: dx = s; dy = -c; break; case 1: dx = c; dy = s; break; case 2: dx = -s; dy = c; break; default: dx = -c; dy = -s; }
    v.push_back({cx + (dx < 0 ? -rmul(rx, -dx) : rmul(rx, dx)), cy + (dy < 0 ? -rmul(ry, -dy) : rmul(ry, dy))});
  }
}
Path round_rect_path(const Rect& r, int rad, bool rev) {
  rad = std::max(0, std::min(rad, std::min(r.w(), r.h()) / 2)); Path p; vector<Pt> v; i32 l = r.l * 256, t = r.t * 256, R = r.r * 256, b = r.b * 256, q = rad * 256;
  if (!rad) v = {{l, t}, {R, t}, {R, b}, {l, b}};
  else { arc(v, R - q, t + q, q, q, 0); arc(v, R - q, b - q, q, q, 1); arc(v, l + q, b - q, q, q, 2); arc(v, l + q, t + q, q, q, 3); }
  if (rev) std::reverse(v.begin(), v.end());
  p.c.push_back(v); return p;
}
Path ellipse_path(const Rect& r, bool rev) { Path p; vector<Pt> v; i32 cx = (r.l + r.r) * 128, cy = (r.t + r.b) * 128, rx = r.w() * 128, ry = r.h() * 128; for (int q = 0; q < 4; q++) arc(v, cx, cy, rx, ry, q); if (rev) std::reverse(v.begin(), v.end()); p.c.push_back(v); return p; }
void fill_round(Image& im, const Rect& clip, const Rect& r, int rad, u32 c) { if (r.w() <= 0 || r.h() <= 0) return; if (rad <= 0) fill_rect(im, clip, r, c); else fill_path(im, clip, round_rect_path(r, rad), c); }
void stroke_round(Image& im, const Rect& clip, const Rect& r, int rad, int w, u32 c) {
  if (w <= 0 || r.w() <= 0 || r.h() <= 0) return;
  Rect in{r.l + w, r.t + w, r.r - w, r.b - w};
  if (in.w() <= 0 || in.h() <= 0) { fill_round(im, clip, r, rad, c); return; }
  Path p = round_rect_path(r, rad), q = round_rect_path(in, std::max(0, rad - w), true); p.c.push_back(q.c[0]); fill_path(im, clip, p, c);
}
static inline int g16(const u8* p) { return p[0] | p[1] << 8; }
static inline int s16(const u8* p) { return (i16)g16(p); }
static int isqrt(i64 v) { i64 r = 0, b = i64(1) << 40; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return (int)r; }
static void quad(vector<Pt>& v, Pt a, Pt c, Pt b) {
  i64 dx = a.x - 2 * (i64)c.x + b.x, dy = a.y - 2 * (i64)c.y + b.y, m = std::max(dx < 0 ? -dx : dx, dy < 0 ? -dy : dy); int n = std::min(24, isqrt(m / 24) + 1);
  for (int t = 1; t <= n; t++) {
    i64 u = n - t, nn = (i64)n * n, X = u * u * a.x + 2 * u * t * c.x + (i64)t * t * b.x, Y = u * u * a.y + 2 * u * t * c.y + (i64)t * t * b.y;
    v.push_back({(i32)floor_div64(2 * X + nn, 2 * nn), (i32)floor_div64(2 * Y + nn, 2 * nn)});
  }
}
Path glyph_path(const FontSpec& f, u32 cp, int scale, i32 x0, i32 y0, int* adv) {
  GlyphRef g = font_glyph(f, cp); if (adv) *adv = cp < 0x20 || cp == 0x7F ? font_advance(f, cp) : g.adv26;
  Path p; if (cp < 0x20 || cp == 0x7F) return p;
  if (g.missing) {                      // a hollow box
    int w = g.adv26 * 4 * scale, h = font_ascent(f) * 256 * scale * 3 / 4, in = 256 * scale, m = in;
    p.c.push_back({{x0 + m, y0 - h}, {x0 + w - m, y0 - h}, {x0 + w - m, y0}, {x0 + m, y0}});
    p.c.push_back({{x0 + m + in, y0 - h + in}, {x0 + m + in, y0 - in}, {x0 + w - m - in, y0 - in}, {x0 + w - m - in, y0 - h + in}});
    return p;
  }
  const u8* d = g.o.data; i64 num = (i64)f.size * scale * 256, den = g.o.upem;
  auto X = [&](i64 x, i64 y) { if (g.o.shear) x += y / 5; return (i32)(x0 + floor_div64(2 * x * num + den, 2 * den)); };
  auto Y = [&](i64 y) { return (i32)(y0 - floor_div64(2 * y * num + den, 2 * den)); };
  for (int c = 0; c < g.o.ncontours; c++) {
    int n = g16(d); d += 2; struct Q { Pt p; bool on; }; vector<Q> q;
    for (int i = 0; i < n; i++, d += 6) q.push_back({{X(s16(d), s16(d + 2)), Y(s16(d + 2))}, g16(d + 4) != 0});
    if (n < 2) continue;
    auto mid = [](Pt a, Pt b) { return Pt{(a.x + b.x) >> 1, (a.y + b.y) >> 1}; };
    Pt start; size_t first = 0; if (q[0].on) { start = q[0].p; first = 1; } else if (q[n - 1].on) start = q[n - 1].p; else start = mid(q[0].p, q[n - 1].p);
    vector<Pt> v{start}; Pt cur = start; bool have = false; Pt ctl{0, 0};
    for (size_t i = 0; i < (size_t)n; i++) {
      const Q& k = q[(first + i) % n];
      if (k.on) { if (have) { quad(v, cur, ctl, k.p); have = false; } else v.push_back(k.p); cur = k.p; }
      else { if (have) { Pt m = mid(ctl, k.p); quad(v, cur, ctl, m); cur = m; } ctl = k.p; have = true; }
    }
    if (have) quad(v, cur, ctl, start);
    p.c.push_back(std::move(v));
  }
  return p;
}
void draw_text(Image& im, const Rect& clip, i32 x, int base, string_view t, const FontSpec& f, int scale, u32 color) {
  i32 x0 = x;
  for (size_t i = 0; i < t.size();) {
    int n; u32 c = utf8_decode(t.data() + i, &n); i += n; int adv; Path p = glyph_path(f, c, scale, TARO_FAULT("render.glyph_shift") ? x + 256 : x, base * 256, &adv);
    if (!p.c.empty() && (x >> 8) < clip.r + 200 && (x >> 8) > clip.l - 1000) fill_path(im, clip, p, color);
    x += adv * 4 * scale;
  }
  if (f.style & TS_UNDERLINE) { int th = std::max(1, f.size * scale / 14); fill_rect(im, clip, {x0 >> 8, base + th, (x + 255) >> 8, base + 2 * th}, color); }
}
Path segment_path(int x0, int y0, int x1, int y1, int width) {
  // Two round caps and a quadrilateral, all wound the same way, so nonzero filling unites them.
  i32 ax = x0 * 256 + 128, ay = y0 * 256 + 128, bx = x1 * 256 + 128, by = y1 * 256 + 128, r = width * 128; Path p;
  for (int k = 0; k < 2; k++) { vector<Pt> v; for (int q = 0; q < 4; q++) arc(v, k ? bx : ax, k ? by : ay, r, r, q); p.c.push_back(v); }
  i64 dx = bx - ax, dy = by - ay; int len = isqrt((dx * dx + dy * dy) * 256 / 256);
  if (len > 0) {
    i32 nx = (i32)floor_div64(-dy * r * 2 + len, 2 * (i64)len), ny = (i32)floor_div64(dx * r * 2 + len, 2 * (i64)len);
    vector<Pt> v = {{ax + nx, ay + ny}, {ax - nx, ay - ny}, {bx - nx, by - ny}, {bx + nx, by + ny}};
    i64 area = 0; for (int i = 0; i < 4; i++) area += (i64)v[i].x * v[(i + 1) % 4].y - (i64)v[(i + 1) % 4].x * v[i].y;
    if (area < 0) std::reverse(v.begin(), v.end());            // same direction as the caps (clockwise on screen)
    p.c.push_back(v);
  }
  return p;
}
void draw_image(Image& im, const Rect& clip0, int x0, int y0, const Image& src, int scale) {
  Rect c = isect(isect(clip0, {0, 0, im.w, im.h}), {x0 * scale, y0 * scale, (x0 + src.w) * scale, (y0 + src.h) * scale});
  for (int y = c.t; y < c.b; y++) for (int x = c.l; x < c.r; x++) { u32 s = src.px[(size_t)(y / scale - y0) * src.w + (x / scale - x0)]; if (s >> 24) { u32& d = im.px[(size_t)y * im.w + x]; d = mix(im, d, s, 256); } }
}
int flood_fill(Image& im, int x, int y, u32 color) {
  if (x < 0 || y < 0 || x >= im.w || y >= im.h) return 0;
  u32 from = im.px[(size_t)y * im.w + x]; if (!(from >> 24)) from = 0;
  auto same = [&](int px, int py) { u32 v = im.px[(size_t)py * im.w + px]; return v == from || (!(v >> 24) && !from); };
  if (from == color || (!from && !(color >> 24))) return 0;
  vector<Pt> st{{x, y}}; int n = 0;
  while (!st.empty()) {
    Pt p = st.back(); st.pop_back(); if (!same(p.x, p.y)) continue;
    int l = p.x, r = p.x; while (l > 0 && same(l - 1, p.y)) l--; while (r + 1 < im.w && same(r + 1, p.y)) r++;
    for (int k = l; k <= r; k++) { im.px[(size_t)p.y * im.w + k] = color; n++; }
    for (int dy : {-1, 1}) { int ny = p.y + dy; if (ny < 0 || ny >= im.h) continue; bool in = false; for (int k = l; k <= r; k++) { bool s = same(k, ny); if (s && !in) st.push_back({k, ny}); in = s; } }
  }
  return n;
}
}  // namespace taro

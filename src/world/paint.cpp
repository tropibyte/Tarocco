// Paint layers, paint tools and the virtual calendar.
#include <algorithm>
#include "world/world.h"
namespace taro {
static const char* kTools[] = {"browse", "pencil", "brush", "eraser", "line", "rect", "round", "oval", "bucket"};
int tool_find(string_view s) { for (int i = 0; i < TOOL_COUNT; i++) if (s == kTools[i]) return i; return -1; }
const char* tool_name(int t) { return kTools[t]; }
Image& World::layer(u32 o) {
  if (!TARO_FAULT("paint.stale_hash")) hash_cache.erase(o);
  auto it = layers.find(o); if (it != layers.end()) return it->second;
  Image& im = layers[o]; const Obj& st = objs[objs[o].stack]; im.alpha = true; im.init(st.width, st.height, 0); return im;
}
string World::layer_hash(u32 o) const {
  auto it = layers.find(o); if (it == layers.end()) return "";
  auto c = hash_cache.find(o); if (c != hash_cache.end()) return c->second;
  bool any = false; for (u32 p : it->second.px) if (p >> 24) { any = true; break; }
  string h; if (any) { string b; b.reserve(it->second.px.size() * 4); for (u32 p : it->second.px) { if (!(p >> 24)) p = 0; for (int k = 0; k < 32; k += 8) b += (char)(p >> k); } h = fmt_int(it->second.w) + "x" + fmt_int(it->second.h) + " " + sha256_hex(b).substr(0, 32); }
  return hash_cache[o] = h;
}
static void stroke_shape(Image& im, int kind, const Rect& r, int radius, int width, u32 c) {
  Rect all{0, 0, im.w, im.h}; if (r.w() <= 0 || r.h() <= 0) return;
  if (kind == 2) {
    Path p = ellipse_path(r); Rect in{r.l + width, r.t + width, r.r - width, r.b - width};
    if (width > 0 && in.w() > 0 && in.h() > 0) p.c.push_back(ellipse_path(in, true).c[0]);
    fill_path(im, all, p, c); return;
  }
  int rad = kind == 1 ? radius : 0; if (width > 0) stroke_round(im, all, r, rad, width, c); else fill_round(im, all, r, rad, c);
}
bool World::paint(i64 h, int op, const i64* v, size_t n, string_view color, string_view text, string_view font) {
  Obj* o = get(h); if (!o) return false;
  if (o->kind != K_CARD && o->kind != K_BACKGROUND) { err = string("cannot paint on a ") + kind_name(o->kind); return false; }
  u32 id = h_idx(h); paint_cost = 64; i64 c = 0;
  i64 range = op == PAINT_POLY ? 30000 * 256 : 30000;       // polygon points are in 1/256 pixel
  for (size_t i = 0; i < n; i++) if (v[i] < -range || v[i] > range) { err = "paint position is out of range"; return false; }
  if (op != PAINT_CLEAR && op != PAINT_IMAGE) { if (!parse_color(color, &c) || c == COLOR_AUTO) { err = "bad color " + str_repr(color); return false; } }
  auto width_ok = [&](i64 w, i64 lo) { if (w < lo || w > 200) { err = "bad line width " + fmt_int(w); return false; } return true; };
  const Obj& st = objs[o->stack]; auto area = [&](i64 l, i64 t, i64 r, i64 b) { l = std::max<i64>(l, 0); t = std::max<i64>(t, 0); r = std::min<i64>(r, st.width); b = std::min<i64>(b, st.height); if (r > l && b > t) paint_cost += (r - l) * (b - t) / 16; };
  bool er = c == 0 && op != PAINT_CLEAR && op != PAINT_IMAGE; u32 col = er ? 0xFF000000u : (u32)c;
  switch (op) {
    case PAINT_LINE: {
      if (!width_ok(v[4], 1)) return false;
      area(std::min(v[0], v[2]) - v[4], std::min(v[1], v[3]) - v[4], std::max(v[0], v[2]) + v[4], std::max(v[1], v[3]) + v[4]);
      Image& im = layer(id); im.erase = er; fill_path(im, {0, 0, im.w, im.h}, segment_path((int)v[0], (int)v[1], (int)v[2], (int)v[3], (int)v[4]), col); im.erase = false; return true;
    }
    case PAINT_RECT: case PAINT_ROUND: case PAINT_OVAL: {
      i64 rad = op == PAINT_ROUND ? v[4] : 0, w = op == PAINT_ROUND ? v[5] : v[4]; if (!width_ok(w, 0)) return false;
      if (rad < 0 || rad > 1000) { err = "bad radius " + fmt_int(rad); return false; }
      Rect r{(int)std::min(v[0], v[2]), (int)std::min(v[1], v[3]), (int)std::max(v[0], v[2]), (int)std::max(v[1], v[3])}; area(r.l, r.t, r.r, r.b);
      Image& im = layer(id); im.erase = er; stroke_shape(im, op == PAINT_RECT ? 0 : op == PAINT_ROUND ? 1 : 2, r, (int)rad, (int)w, col); im.erase = false; return true;
    }
    case PAINT_POLY: {
      if (n < 6) { err = "a polygon needs at least three points"; return false; }
      Path p; i64 l = 30000, t = 30000, r = -30000, b = -30000; vector<Pt> q; for (size_t i = 0; i + 1 < n; i += 2) { q.push_back({(i32)v[i], (i32)v[i + 1]}); l = std::min(l, v[i] >> 8); r = std::max(r, (v[i] >> 8) + 1); t = std::min(t, v[i + 1] >> 8); b = std::max(b, (v[i + 1] >> 8) + 1); }
      p.c.push_back(q); area(l, t, r, b); Image& im = layer(id); im.erase = er; fill_path(im, {0, 0, im.w, im.h}, p, col); im.erase = false; return true;
    }
    case PAINT_TEXT: {
      int f = font_find(font); if (f < 0) { err = "bad font " + str_repr(font); return false; }
      if (v[2] < 4 || v[2] > 200) { err = "bad text_size " + fmt_int(v[2]); return false; }
      FontSpec fs{(u8)f, 0, (int)v[2]}; paint_cost += (i64)text.size() * 16; Image& im = layer(id); im.erase = er; int y = (int)v[1] + font_ascent(fs); size_t i = 0;
      for (;;) { size_t e = text.find('\n', i); draw_text(im, {0, 0, im.w, im.h}, (i32)v[0] * 256, y, text.substr(i, e == string_view::npos ? e : e - i), fs, 1, col); if (e == string_view::npos) break; i = e + 1; y += font_line_height(fs); }
      im.erase = false; return true;
    }
    case PAINT_FILL: { Image& im = layer(id); paint_cost += (i64)im.w * im.h / 16; flood_fill(im, (int)v[0], (int)v[1], er ? 0 : col); return true; }
    case PAINT_CLEAR: layers.erase(id); hash_cache.erase(id); return true;
    case PAINT_IMAGE: {
      const Picture* pic = nullptr; for (auto& p : pictures) if (p.name == text && (!pic || p.stack == o->stack)) pic = &p;
      if (!pic) { err = "there is no picture " + str_repr(text); return false; }
      area(v[0], v[1], v[0] + pic->im.w, v[1] + pic->im.h); Image& im = layer(id); draw_image(im, {0, 0, im.w, im.h}, (int)v[0], (int)v[1], pic->im, 1); return true;
    }
  }
  return false;
}
i64 point_fixed(double d) { if (!(d >= -30000.0 && d <= 30000.0)) return INT64_MAX; return (i64)m_floor(d * 256.0 + 0.5); }
bool World::paint_pixel(i64 h, i64 x, i64 y, string* out) {
  Obj* o = get(h); if (!o) return false;
  if (o->kind != K_CARD && o->kind != K_BACKGROUND) { err = string("cannot paint on a ") + kind_name(o->kind); return false; }
  const Image* im = layer_of(h_idx(h)); u32 v = im && x >= 0 && y >= 0 && x < im->w && y < im->h ? im->px[(size_t)y * im->w + (size_t)x] : 0;
  *out = v >> 24 ? color_text(v) : "none"; return true;
}
bool World::choose(string_view t) { int k = tool_find(t); if (k < 0) { err = "there is no tool " + str_repr(t); return false; } tool = (u8)k; dragging = false; return true; }
bool World::pen(string_view color, i64 w, bool filled) {
  i64 c; if (!parse_color(color, &c) || c == COLOR_AUTO) { err = "bad color " + str_repr(color); return false; }
  if (w < 1 || w > 200) { err = "bad line width " + fmt_int(w); return false; }
  pen_color = c; pen_width = (int)w; pen_filled = filled; return true;
}
void World::tool_shape(Image& im, int s) const {
  if (!dragging || tool < TOOL_LINE || tool > TOOL_OVAL) return;
  bool er = pen_color == 0; im.erase = er && im.alpha; u32 c = er ? 0xFF000000u : (u32)pen_color; Rect r{std::min(drag_x, last_x) * s, std::min(drag_y, last_y) * s, (std::max(drag_x, last_x) + 1) * s, (std::max(drag_y, last_y) + 1) * s};
  if (!er || im.alpha) {
    if (tool == TOOL_LINE) fill_path(im, {0, 0, im.w, im.h}, segment_path(drag_x * s, drag_y * s, last_x * s, last_y * s, pen_width * s), c);
    else stroke_shape(im, tool == TOOL_RECT ? 0 : tool == TOOL_ROUND ? 1 : 2, r, 12 * s, pen_filled ? 0 : pen_width * s, c);
  }
  im.erase = false;
}
static int pen_size(const World& w) { return w.tool == TOOL_PENCIL ? 1 : w.tool == TOOL_ERASER ? std::max(w.pen_width, 12) : w.pen_width; }
static void segment(World& w, Image& im, int x0, int y0, int x1, int y1) {
  im.erase = w.tool == TOOL_ERASER || w.pen_color == 0; fill_path(im, {0, 0, im.w, im.h}, segment_path(x0, y0, x1, y1, pen_size(w)), im.erase ? 0xFF000000u : (u32)w.pen_color); im.erase = false;
}
void World::tool_down(int x, int y) {
  drag_x = last_x = x; drag_y = last_y = y;
  if (tool == TOOL_BUCKET) { Image& im = layer(paint_target()); flood_fill(im, x, y, (u32)pen_color); return; }
  dragging = true; if (tool <= TOOL_ERASER) segment(*this, layer(paint_target()), x, y, x, y);
}
void World::tool_move(int x, int y) {
  if (!dragging) return;
  if (tool <= TOOL_ERASER && (x != last_x || y != last_y)) segment(*this, layer(paint_target()), last_x, last_y, x, y);
  last_x = x; last_y = y;
}
void World::tool_up(int x, int y) { if (!dragging) return; tool_move(x, y); if (tool >= TOOL_LINE) tool_shape(layer(paint_target()), 1); dragging = false; }
bool World::drag(i64 x0, i64 y0, i64 x1, i64 y1) {
  if (tool == TOOL_BROWSE) { err = "choose a paint tool before dragging"; return false; }
  for (i64 v : {x0, y0, x1, y1}) if (v < -30000 || v > 30000) { err = "paint position is out of range"; return false; }
  const Obj& st = objs[cur_stack()]; paint_cost = 64 + (i64)st.width * st.height / 16; tool_down((int)x0, (int)y0); tool_up((int)x1, (int)y1); return true;
}
// ---- calendar ----
static i64 days_from_civil(i64 y, i64 m, i64 d) { y -= m <= 2; i64 era = floor_div(y, 400), yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy; return era * 146097 + doe - 730425; }   // days since 2000-01-01
static string two(i64 v) { return (v < 10 ? "0" : "") + fmt_int(v); }
string World::today() const {
  i64 z = floor_div(epoch + floor_div(clock, 60), 86400) + 730425, era = floor_div(z, 146097), doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153, d = doy - (153 * mp + 2) / 5 + 1, m = mp + (mp < 10 ? 3 : -9), y = yoe + era * 400 + (m <= 2);
  string ys = fmt_int(y); while (ys.size() < 4) ys = "0" + ys;
  return ys + "-" + two(m) + "-" + two(d);
}
string World::clock_time() const { i64 s = floor_mod(epoch + floor_div(clock, 60), 86400); return two(s / 3600) + ":" + two(s / 60 % 60) + ":" + two(s % 60); }
bool parse_date(string_view s, i64* out) {
  auto num = [&](size_t a, size_t n, i64* v) { *v = 0; for (size_t i = a; i < a + n; i++) { if (i >= s.size() || s[i] < '0' || s[i] > '9') return false; *v = *v * 10 + (s[i] - '0'); } return true; };
  i64 y, m, d, H = 0, M = 0, S = 0; if ((s.size() != 10 && s.size() != 19) || !num(0, 4, &y) || s[4] != '-' || !num(5, 2, &m) || s[7] != '-' || !num(8, 2, &d)) return false;
  if (s.size() == 19 && (s[10] != 'T' || !num(11, 2, &H) || s[13] != ':' || !num(14, 2, &M) || s[16] != ':' || !num(17, 2, &S))) return false;
  bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; static const int dm[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (y < 1 || m < 1 || m > 12 || d < 1 || d > dm[m - 1] + (m == 2 && leap) || H > 23 || M > 59 || S > 59) return false;
  *out = days_from_civil(y, m, d) * 86400 + H * 3600 + M * 60 + S; return true;
}
}  // namespace taro

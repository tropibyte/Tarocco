// Build-time converter: TrueType outlines -> compact TRF1 blob (subset, composites flattened).
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include "base/base.h"
using namespace taro;
static string F;
static u32 u16at(size_t o) { return o + 2 <= F.size() ? (u32)(u8)F[o] << 8 | (u8)F[o + 1] : 0; }
static i32 s16at(size_t o) { return (i16)u16at(o); }
static u32 u32at(size_t o) { return u16at(o) << 16 | u16at(o + 2); }
struct Tab { size_t off = 0, len = 0; };
static std::map<string, Tab> T;
struct Pt { int x, y, on; };
struct Glyph { vector<vector<Pt>> c; };
static size_t loca(u32 g) { size_t l = T["loca"].off; return s16at(T["head"].off + 50) ? u32at(l + 4 * g) : 2 * u16at(l + 2 * g); }
static bool load(u32 g, Glyph& out, int depth = 0) {
  size_t a = loca(g), b = loca(g + 1); if (a == b) return true;
  if (depth > 6) return false;
  size_t p = T["glyf"].off + a; int nc = s16at(p); p += 10;
  if (nc >= 0) {
    vector<u32> ends; for (int i = 0; i < nc; i++, p += 2) ends.push_back(u16at(p));
    p += 2 + u16at(p); u32 np = nc ? ends.back() + 1 : 0;
    vector<u8> fl; while (fl.size() < np) { u8 f = (u8)F[p++]; fl.push_back(f); if (f & 8) { int r = (u8)F[p++]; while (r--) fl.push_back(f); } }
    vector<int> xs, ys; int v = 0;
    for (u32 i = 0; i < np; i++) { if (fl[i] & 2) { int d = (u8)F[p++]; v += fl[i] & 16 ? d : -d; } else if (!(fl[i] & 16)) { v += s16at(p); p += 2; } xs.push_back(v); }
    v = 0;
    for (u32 i = 0; i < np; i++) { if (fl[i] & 4) { int d = (u8)F[p++]; v += fl[i] & 32 ? d : -d; } else if (!(fl[i] & 32)) { v += s16at(p); p += 2; } ys.push_back(v); }
    u32 s = 0; for (u32 e : ends) { vector<Pt> c; for (u32 i = s; i <= e; i++) c.push_back({xs[i], ys[i], fl[i] & 1}); s = e + 1; out.c.push_back(c); }
    return true;
  }
  for (;;) {
    u32 fl = u16at(p), gi = u16at(p + 2); p += 4; int dx, dy;
    if (fl & 1) { dx = s16at(p); dy = s16at(p + 2); p += 4; } else { dx = (i8)F[p]; dy = (i8)F[p + 1]; p += 2; }
    if (!(fl & 2)) return false;
    int xx = 16384, xy = 0, yx = 0, yy = 16384;
    if (fl & 8) { xx = yy = s16at(p); p += 2; } else if (fl & 64) { xx = s16at(p); yy = s16at(p + 2); p += 4; }
    else if (fl & 128) { xx = s16at(p); xy = s16at(p + 2); yx = s16at(p + 4); yy = s16at(p + 6); p += 8; }
    Glyph sub; if (!load(gi, sub, depth + 1)) return false;
    auto rnd = [](i64 v) { return (int)(v >= 0 ? (v + 8192) >> 14 : -((-v + 8192) >> 14)); };
    for (auto& c : sub.c) { for (auto& q : c) { int x = rnd((i64)q.x * xx + (i64)q.y * yx), y = rnd((i64)q.x * xy + (i64)q.y * yy); q.x = x + dx; q.y = y + dy; } out.c.push_back(c); }
    if (!(fl & 32)) break;
  }
  return true;
}
static string B;
static void w16(u32 v) { B += (char)v; B += (char)(v >> 8); }
static void w32(u32 v) { w16(v & 0xffff); w16(v >> 16); }
int main(int n, char** a) {
  if (n != 3 || !read_file(a[1], F)) { fprintf(stderr, "usage: tarofont in.ttf out.tarof\n"); return 2; }
  int nt = (int)u16at(4); for (int i = 0; i < nt; i++) { size_t o = 12 + 16 * i; T[F.substr(o, 4)] = {u32at(o + 8), u32at(o + 12)}; }
  std::map<u32, u32> cmap; size_t cm = T["cmap"].off; int nsub = (int)u16at(cm + 2);
  for (int i = 0; i < nsub; i++) {
    size_t s = cm + u32at(cm + 4 + 8 * i + 4); if (u16at(s) != 4) continue;
    u32 sc = u16at(s + 6) / 2;
    for (u32 k = 0; k < sc; k++) {
      u32 e = u16at(s + 14 + 2 * k), st = u16at(s + 16 + 2 * sc + 2 * k), dl = u16at(s + 16 + 4 * sc + 2 * k); size_t ro = s + 16 + 6 * sc + 2 * k; u32 r = u16at(ro);
      for (u32 c = st; c <= e && c != 0xFFFF; c++) { u32 g = r ? u16at(ro + r + 2 * (c - st)) : c; if (g) { g = (g + dl) & 0xFFFF; cmap[c] = g; } }
    }
    break;
  }
  static const u32 R[][2] = {{0x20,0x7E},{0xA0,0x24F},{0x2C6,0x2DD},{0x370,0x3FF},{0x400,0x45F},{0x490,0x491},{0x1E80,0x1E85},{0x2010,0x2027},{0x2030,0x203A},{0x20AC,0x20AC},{0x2116,0x2116},{0x2122,0x2122},{0x2190,0x2199},{0x2200,0x222B},{0x2248,0x2248},{0x2260,0x2265},{0x25A0,0x25CF},{0x2600,0x2606},{0x2660,0x2667},{0x2713,0x2718}};
  vector<std::pair<u32, u32>> cps; vector<u32> glyphs; std::map<u32, u32> gi;
  for (auto& r : R) for (u32 c = r[0]; c <= r[1]; c++) { auto it = cmap.find(c); if (it == cmap.end()) continue; if (!gi.count(it->second)) { gi[it->second] = (u32)glyphs.size(); glyphs.push_back(it->second); } cps.push_back({c, gi[it->second]}); }
  size_t hh = T["hhea"].off; u32 nhm = u16at(hh + 34);
  B = "TRF1"; w16(u16at(T["head"].off + 18)); w16(u16at(hh + 4)); w16((u32)-s16at(hh + 6)); w16((u32)glyphs.size()); w16((u32)cps.size()); w16(0);
  for (auto& c : cps) { w32(c.first); w16(c.second); w16(0); }
  string pts; size_t tab = B.size();
  (void)tab; string head = B; B.clear();
  string gt;
  for (u32 g : glyphs) {
    Glyph gl; if (!load(g, gl)) { fprintf(stderr, "tarofont: cannot load glyph %u\n", g); return 1; }
    string save = B; B.clear();
    w16(u16at(T["hmtx"].off + 4 * std::min(g, nhm - 1))); w16((u32)gl.c.size()); w32((u32)pts.size());
    gt += B; B.clear();
    for (auto& c : gl.c) { w16((u32)c.size()); for (auto& q : c) { w16((u32)(q.x & 0xffff)); w16((u32)(q.y & 0xffff)); w16((u32)q.on); } }
    pts += B; B = save;
  }
  string all = head + gt + pts;
  if (!write_file(a[2], all)) return 1;
  printf("%s: %zu glyphs, %zu bytes\n", path_base(a[1]).c_str(), glyphs.size(), all.size());
  return 0;
}

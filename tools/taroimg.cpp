// taroimg cmp expected.png actual.png diff.png | info file.png | glyph FONT STYLE SIZE CODEPOINT (ASCII coverage) | sheet out.png files...
#include <algorithm>
#include <cstdio>
#include <cstring>
#include "base/num.h"
#include "render/render.h"
using namespace taro;
static bool load(const char* p, Image* im) { string s, e; if (!read_file(p, s)) { fprintf(stderr, "cannot read %s\n", p); return false; } if (!png_decode(s, im, &e)) { fprintf(stderr, "%s: %s\n", p, e.c_str()); return false; } return true; }
int main(int argc, char** argv) {
  string c = argc > 1 ? argv[1] : "";
  if (c == "cmp" && argc >= 4) {
    Image a, b; if (!load(argv[2], &a) || !load(argv[3], &b)) return 2;
    if (a.w != b.w || a.h != b.h) { printf("size differs: %dx%d and %dx%d\n", a.w, a.h, b.w, b.h); return 1; }
    int n = 0, fx = 0, fy = 0; Image d = a; for (size_t i = 0; i < a.px.size(); i++) { if (a.px[i] != b.px[i]) { if (!n) { fx = (int)(i % a.w); fy = (int)(i / a.w); } n++; d.px[i] = 0xFFFF0000; } else { u32 v = a.px[i]; d.px[i] = 0xFF000000 | ((v >> 2 & 0x3F3F3F) + 0xA0A0A0); } }
    if (!n) return 0;
    printf("%d pixels differ, first at %d,%d: expected #%06x, got #%06x\n", n, fx, fy, a.px[(size_t)fy * a.w + fx] & 0xFFFFFF, b.px[(size_t)fy * a.w + fx] & 0xFFFFFF);
    if (argc > 4) write_file(argv[4], png_encode(d));
    return 1;
  }
  if (c == "info" && argc == 3) { Image a; if (!load(argv[2], &a)) return 2; string p((const char*)a.px.data(), a.px.size() * 4); printf("%dx%d %s\n", a.w, a.h, sha256_hex(p).substr(0, 16).c_str()); return 0; }
  if (c == "raw" && argc == 4) { Image a; if (!load(argv[2], &a)) return 2; string o; for (u32 v : a.px) { o += (char)(v >> 16); o += (char)(v >> 8); o += (char)v; } return write_file(argv[3], o) ? 0 : 2; }
  if (c == "glyphs" && argc == 5) {   // every printable ASCII and Latin-1 glyph as text
    i64 f, s, z; parse_int(argv[2], &f); parse_int(argv[3], &s); parse_int(argv[4], &z); FontSpec fs{(u8)f, (u8)s, (int)z};
    for (u32 cp = 33; cp < 256; cp++) {
      if (cp > 126 && cp < 161) continue;
      int adv; int W = z * 3 / 2 + 4, H = font_line_height(fs) + 2; Path p = glyph_path(fs, cp, 1, 512, (font_ascent(fs) + 1) * 256, &adv); Image im; im.init((int)W, H, 0xFF000000); fill_path(im, {0, 0, (int)W, H}, p, 0xFFFFFFFF);
      printf("U+%04X adv=%d missing=%d\n", cp, adv, font_glyph(fs, cp).missing);
      for (int y = 0; y < H; y++) { string l; for (int x = 0; x < W; x++) { int v = im.px[(size_t)y * W + x] & 255; l += v == 0 ? ' ' : " .:-=+*#%@"[1 + v * 8 / 255]; } while (!l.empty() && l.back() == ' ') l.pop_back(); printf("%s\n", l.c_str()); }
    }
    return 0;
  }
  if (c == "cover" && argc == 6) {    // coverage of one glyph as hex rows, for comparison with FreeType
    i64 f, s, z, cp; parse_int(argv[2], &f); parse_int(argv[3], &s); parse_int(argv[4], &z); parse_int(argv[5], &cp); FontSpec fs{(u8)f, (u8)s, (int)z}; int W = (int)z * 2, H = (int)z * 2, adv; Path p = glyph_path(fs, (u32)cp, 1, (i32)(z / 2) * 256, (i32)(z + z / 2) * 256, &adv); Image im; im.init(W, H, 0xFF000000); fill_path(im, {0, 0, W, H}, p, 0xFFFFFFFF);
    for (int y = 0; y < H; y++) { for (int x = 0; x < W; x++) printf("%02x", im.px[(size_t)y * W + x] & 255); puts(""); } return 0;
  }
  if (c == "chain" && argc == 4) { i64 f, s; parse_int(argv[2], &f); parse_int(argv[3], &s); for (u32 cp = 0x20; cp < 0x30000; cp++) { GlyphRef g = font_glyph({(u8)f, (u8)s, 16}, cp); if (!g.missing) printf("%x %d\n", cp, g.face); } return 0; }
  if (c == "fonts") { for (int i = 0; i < FONT_COUNT; i++) printf("%d %s|%d|%d\n", i, kFonts[i].name, kFonts[i].family, kFonts[i].style); return 0; }
  if (c == "outline" && argc == 5) { i64 f, s, cp; parse_int(argv[2], &f); parse_int(argv[3], &s); parse_int(argv[4], &cp); GlyphRef g = font_glyph({(u8)f, (u8)s, 16}, (u32)cp); const u8* d = g.o.data; auto rd = [](const u8* p) { return (int)(i16)(p[0] | p[1] << 8); }; printf("upem %d\n", g.o.upem); for (int k = 0; k < g.o.ncontours; k++) { int n = rd(d); d += 2; for (int i = 0; i < n; i++, d += 6) printf("%d,%d,%d ", rd(d), rd(d + 2), rd(d + 4)); puts(""); } return 0; }
  if (c == "sheet" && argc > 3) {
    const int W = 420, H = 330, cols = 4; int n = argc - 3, rows = (n + cols - 1) / cols; Image s; s.init(W * cols, H * rows, 0xFFDADDE2);
    for (int i = 0; i < n; i++) { Image a; if (!load(argv[3 + i], &a)) return 2; int ox = i % cols * W + 10, oy = i / cols * H + 10, mw = W - 20, mh = H - 40; i64 num = std::min((i64)mw * 4096 / a.w, (i64)mh * 4096 / a.h); if (num > 4096) num = 4096; int tw = (int)(a.w * num / 4096), th = (int)(a.h * num / 4096); for (int y = 0; y < th; y++) for (int x = 0; x < tw; x++) { i64 x0 = (i64)x * 4096 / num, x1 = std::max(x0 + 1, (i64)(x + 1) * 4096 / num), y0 = (i64)y * 4096 / num, y1 = std::max(y0 + 1, (i64)(y + 1) * 4096 / num); u32 rr = 0, gg = 0, bb = 0, k = 0; for (i64 v = y0; v < y1 && v < a.h; v++) for (i64 u = x0; u < x1 && u < a.w; u++) { u32 q = a.px[(size_t)v * a.w + u]; rr += q >> 16 & 255; gg += q >> 8 & 255; bb += q & 255; k++; } if (k) s.px[(size_t)(oy + y) * s.w + ox + x] = 0xFF000000 | rr / k << 16 | gg / k << 8 | bb / k; }
      string t = argv[3 + i]; size_t p = t.rfind('/'), q = p == string::npos ? p : t.rfind('/', p - 1); t = q == string::npos ? t : t.substr(q + 1); draw_text(s, {0, 0, s.w, s.h}, ox * 256, oy + mh + 22, t, {FONT_SANS, 0, 16}, 1, 0xFF1F2430); }
    return write_file(argv[2], png_encode(s)) ? 0 : 2;
  }
  fprintf(stderr, "usage: taroimg cmp|info|raw|glyphs|cover|outline|sheet ...\n"); return 2;
}

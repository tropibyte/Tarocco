#include "text/text.h"
namespace taro {
#define INC(sym, file) \
  __asm__(".section .rodata\n.global " #sym "\n.balign 16\n" #sym ":\n.incbin \"" TARO_FONT_DIR "/" file "\"\n.balign 16\n.byte 0\n.previous\n"); \
  extern "C" const u8 sym[];
INC(tarof_sans_r, "Carlito-Regular.tarof") INC(tarof_sans_b, "Carlito-Bold.tarof") INC(tarof_sans_i, "Carlito-Italic.tarof") INC(tarof_sans_z, "Carlito-BoldItalic.tarof")
INC(tarof_serif_r, "Caladea-Regular.tarof") INC(tarof_serif_b, "Caladea-Bold.tarof") INC(tarof_serif_i, "Caladea-Italic.tarof") INC(tarof_serif_z, "Caladea-BoldItalic.tarof")
INC(tarof_mono_r, "DejaVuSansMono.tarof") INC(tarof_mono_b, "DejaVuSansMono-Bold.tarof")

static inline int g16(const u8* p) { return p[0] | p[1] << 8; }
static inline u32 g32(const u8* p) { return (u32)g16(p) | (u32)g16(p + 2) << 16; }
const FontInfo kFonts[FONT_COUNT] = {
#define FONT(id, name, family, style) {name, FONT_##family, style},
#include "text/fonts.def"
#undef FONT
};
static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
int font_find(string_view n) {
  for (int i = 0; i < FONT_COUNT; i++) { string_view k = kFonts[i].name; bool eq = k.size() == n.size(); for (size_t q = 0; eq && q < n.size(); q++) eq = lower(k[q]) == lower(n[q]); if (eq) return i; }
  return -1;
}
string font_list() { string o; for (int i = 0; i < FONT_COUNT; i++) o += string(i ? ", " : "") + kFonts[i].name; return o; }
struct Face { const u8* b; bool shear; int index; };
static const u8* kFaces(int i) { const u8* t[] = {tarof_sans_r, tarof_sans_b, tarof_sans_i, tarof_sans_z, tarof_serif_r, tarof_serif_b, tarof_serif_i, tarof_serif_z, tarof_mono_r, tarof_mono_b}; return t[i]; }
static Face face_in(int family, int style) {
  if (family == FONT_MONO) return {kFaces(8 + (style & 1)), (style & 2) != 0, 8 + (style & 1)};
  int i = (family == FONT_SERIF ? 4 : 0) + (style & 3); return {kFaces(i), false, i};
}
static Face face_of(const FontSpec& f) { const FontInfo& k = kFonts[f.font]; return face_in(k.family, f.style | k.style); }
static int find_glyph(const u8* b, u32 cp) {
  int lo = 0, n = g16(b + 12), hi = n; const u8* t = b + 16;
  while (lo < hi) { int m = (lo + hi) / 2; if (g32(t + 8 * m) < cp) lo = m + 1; else hi = m; }
  return lo < n && g32(t + 8 * lo) == cp ? g16(t + 8 * lo + 4) : -1;
}
bool font_has(u8 font, u8 style, u32 cp) { return find_glyph(face_of({font, style, 16}).b, cp) >= 0; }
GlyphRef font_glyph(const FontSpec& f, u32 cp) {
  Face fc = face_of(f); int g = find_glyph(fc.b, cp), style = f.style | kFonts[f.font].style;
  for (int fam : {FONT_SANS, FONT_MONO, FONT_SERIF}) { if (g >= 0 || TARO_FAULT("text.no_fallback")) break; Face q = face_in(fam, style); g = find_glyph(q.b, cp); if (g >= 0) fc = q; }
  int upem = g16(fc.b + 4);
  if (g < 0) return {{upem, 0, nullptr, false}, f.size * 64 * 5 / 8, true, -1};
  const u8* gt = fc.b + 16 + 8 * g16(fc.b + 12) + 8 * g; const u8* pts = fc.b + 16 + 8 * g16(fc.b + 12) + 8 * g16(fc.b + 10);
  int adv = g16(gt);
  if (TARO_FAULT("text.advance")) adv += upem / 8;
  return {{upem, g16(gt + 2), pts + g32(gt + 4), fc.shear}, (int)(((i64)adv * f.size * 64 + upem / 2) / upem), false, fc.index};
}
int font_ascent(const FontSpec& f) { const u8* b = face_of(f).b; int u = g16(b + 4); return (g16(b + 6) * f.size + u - 1) / u; }
int font_descent(const FontSpec& f) { const u8* b = face_of(f).b; int u = g16(b + 4); return (g16(b + 8) * f.size + u - 1) / u; }
int font_line_height(const FontSpec& f) { return font_ascent(f) + font_descent(f); }
int font_advance(const FontSpec& f, u32 cp) {
  if (cp == '\t') return 4 * font_advance(f, ' ');
  if (cp < 0x20 || cp == 0x7F) return 0;
  return font_glyph(f, cp).adv26;
}
int text_width26(string_view t, const FontSpec& f) {
  int w = 0; for (size_t i = 0; i < t.size();) { int n; u32 c = utf8_decode(t.data() + i, &n); w += font_advance(f, c); i += n; } return w;
}
Layout layout_text(string_view t, const FontSpec& f, int width, bool wrap, u8 align) {
  Layout L; L.ascent = font_ascent(f); L.line_h = font_line_height(f);
  int maxw = width > 0 && wrap ? width * 64 : 0x7fffffff;
  size_t i = 0;
  for (;;) {
    size_t start = i, brk = 0; int w = 0, vis = 0, brk_vis = 0; bool have_brk = false, nl = false;
    while (i < t.size()) {
      int n; u32 c = utf8_decode(t.data() + i, &n);
      if (c == '\n') { nl = true; break; }
      int a = font_advance(f, c); bool sp = c == ' ' || c == '\t';
      if (!sp && w + a > maxw && i > start) {
        if (have_brk && !TARO_FAULT("text.wrap_char")) { i = brk; vis = brk_vis; }
        break;
      }
      w += a; i += n;
      if (sp) { have_brk = true; brk = i; brk_vis = vis; }
      else { vis = w; }
    }
    size_t end = i; size_t next = nl ? i + 1 : i;
    // Trailing spaces hang past the edge; w26 ignores them.
    Line ln{start, end, next, 0, vis};
    if (align != AL_LEFT && width > 0) { int slack = width * 64 - (TARO_FAULT("text.align_spaces") ? w : vis); if (slack < 0) slack = 0; ln.x26 = align == AL_CENTER ? slack / 2 : slack; ln.x26 &= ~63; }
    L.lines.push_back(ln);
    i = next;
    if (i >= t.size() && !nl) break;
  }
  L.height = (int)L.lines.size() * L.line_h;
  return L;
}
int layout_line_of(const Layout& l, size_t off) {
  int r = 0;
  for (size_t k = 0; k < l.lines.size(); k++) if (l.lines[k].start <= off) r = (int)k;
  return r;
}
int layout_x26(const Layout& l, string_view t, const FontSpec& f, int line, size_t off) {
  const Line& n = l.lines[line]; int x = n.x26;
  for (size_t i = n.start; i < off && i < n.end;) { int k; u32 c = utf8_decode(t.data() + i, &k); x += font_advance(f, c); i += k; }
  return x;
}
size_t layout_hit(const Layout& l, string_view t, const FontSpec& f, int x, int y) {
  int k = y < 0 ? 0 : y / l.line_h; if (k >= (int)l.lines.size()) k = (int)l.lines.size() - 1;
  const Line& n = l.lines[k]; int px = x * 64 + 32, cx = n.x26;
  size_t i = n.start;
  while (i < n.end) {
    int m; u32 c = utf8_decode(t.data() + i, &m); int a = font_advance(f, c);
    if (px < cx + a / 2) return i;
    cx += a;
    // A wrapped line's end offset equals the next line's start; keep the caret on the clicked line.
    if (i + m >= n.end && n.next == n.end && (size_t)k + 1 < l.lines.size()) return i;
    i += m;
  }
  return n.end;
}
}  // namespace taro

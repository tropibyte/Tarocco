#include "tarotest.h"
#include "base/num.h"
#include "render/render.h"
using namespace taro;
TEST(layout_tables, "TEXT-LAYOUT") {
  FontSpec f{FONT_MONO, 0, 16}; int adv = font_advance(f, 'x'); CHECK(adv > 0); auto lines = [&](const char* t, int cols) { Layout l = layout_text(t, f, cols * adv / 64 + 1, true, AL_LEFT); string o; for (auto& n : l.lines) o += "[" + string(t).substr(n.start, n.end - n.start) + "]"; return o; };
  EQ(lines("", 10), string("[]")); EQ(lines("abc", 10), string("[abc]")); EQ(lines("aa bb cc", 5), string("[aa bb ][cc]")); EQ(lines("aa bb cc", 2), string("[aa ][bb ][cc]")); EQ(lines("abcdefgh", 3), string("[abc][def][gh]")); EQ(lines("a\nb", 10), string("[a][b]")); EQ(lines("a\n", 10), string("[a][]")); EQ(lines("\n\n", 10), string("[][][]")); EQ(lines("ab abcdefg x", 4), string("[ab ][abcd][efg ][x]")); EQ(lines("aa    bb", 3), string("[aa    ][bb]")); EQ(lines("  abc", 4), string("[  ][abc]"));
}
TEST(layout_properties_random, "TEXT-LAYOUT") {
  Rng r; r.s = 3; static const char* words[] = {"a", "the", "extraordinarily", "x y", " ", "\n", "\xC3\xA9t\xC3\xA9", "\xE2\x9C\x93", "  ", "W"};
  for (int k = 0; k < 4000; k++) {
    string t; int n = (int)r.below(20); for (int i = 0; i < n; i++) { t += words[r.below(10)]; if (r.below(2)) t += ' '; }
    FontSpec f{(u8)r.below(3), (u8)r.below(4), (int)(8 + r.below(30))}; int w = (int)(10 + r.below(300)); u8 al = (u8)r.below(3); Layout l = layout_text(t, f, w, r.below(4) != 0, al);
    bool wrapped = false; size_t at = 0;
    for (size_t i = 0; i < l.lines.size(); i++) {
      auto& q = l.lines[i]; EQ(q.start, at); CHECK(q.end >= q.start && q.next >= q.end); CHECK(q.next - q.end <= 1); if (q.next == q.end + 1) CHECK(t[q.end] == '\n'); for (size_t z = q.start; z < q.end; z++) CHECK(t[z] != '\n'); at = q.next; (void)wrapped;
      string s = t.substr(q.start, q.end - q.start); size_t e = s.size(); while (e && (s[e-1] == ' ')) e--; EQ(q.w26, text_width26(s.substr(0, e), f)); CHECK(q.x26 >= 0); if (al != AL_LEFT && q.w26 <= w * 64) CHECK(q.x26 + q.w26 <= w * 64 + 63);
    }
    EQ(at, t.size()); EQ(l.height, (int)l.lines.size() * l.line_h);
    Layout m = layout_text(t, f, w, true, al); for (auto& q : m.lines) { string s = t.substr(q.start, q.end - q.start); CHECK(q.w26 <= w * 64 || utf8_count(s) <= 1 || s.find_first_not_of(' ') == string::npos || utf8_count(s.substr(s.find_first_not_of(' '))) >= 1); if (q.w26 > w * 64) { size_t b = s.find_first_not_of(' '); string body = b == string::npos ? "" : s.substr(0, s.find_last_not_of(' ') + 1); CHECK(utf8_count(body) <= 1); } }
  }
}
TEST(layout_hit_inverts_layout, "TEXT-HIT") {
  string t = "Hello w\xC3\xB6rld, this wraps \xE2\x9C\x93 over\nseveral lines"; for (int sz : {10, 16, 33}) for (u8 al = 0; al < 3; al++) for (u8 fnt = 0; fnt < 3; fnt++) { FontSpec f{fnt, 0, sz}; Layout l = layout_text(t, f, 150, true, al); for (size_t k = 0; k < l.lines.size(); k++) for (size_t i = l.lines[k].start; i < l.lines[k].end; i += utf8_len((u8)t[i])) { int x0 = layout_x26(l, t, f, (int)k, i), n; int a = font_advance(f, utf8_decode(&t[i], &n)); if (a < 200) continue; EQ(layout_hit(l, t, f, (x0 + a / 8) >> 6, (int)k * l.line_h + 1), i); if (i + n < l.lines[k].end) EQ(layout_hit(l, t, f, (x0 + a * 7 / 8) >> 6, (int)k * l.line_h + 1), i + n); EQ(layout_line_of(l, i), (int)k); } EQ(layout_hit(l, t, f, -100, -100), (size_t)0); EQ(layout_hit(l, t, f, 9999, 9999), t.size()); }
}
TEST(classic_font_names, "FONT-CLASSIC") {
  struct { const char* n; u8 fam, st; } t[] = {{"Chicago", FONT_SANS, TS_BOLD}, {"Geneva", FONT_SANS, 0}, {"New York", FONT_SERIF, 0}, {"Times", FONT_SERIF, 0}, {"Helvetica", FONT_SANS, 0}, {"Courier", FONT_MONO, 0}, {"Monaco", FONT_MONO, 0}, {"sans", FONT_SANS, 0}, {"serif", FONT_SERIF, 0}, {"mono", FONT_MONO, 0}};
  EQ(sizeof t / sizeof t[0], (size_t)FONT_COUNT);
  for (auto& x : t) {
    int id = font_find(x.n); CHECK(id >= 0); if (id < 0) continue;
    string up, lo; for (const char* p = x.n; *p; p++) { up += (char)(*p >= 'a' && *p <= 'z' ? *p - 32 : *p); lo += (char)(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p); } EQ(font_find(up), id); EQ(font_find(lo), id); EQ(string(kFonts[id].name), string(x.n));
    for (u8 st = 0; st < 4; st++) { FontSpec a{(u8)id, st, 21}, b{x.fam, (u8)(st | x.st), 21}; EQ(font_ascent(a), font_ascent(b)); EQ(font_line_height(a), font_line_height(b)); for (u32 c : {(u32)'A', (u32)'m', (u32)0xE9, (u32)0x2713, (u32)0x4E2D}) { GlyphRef g = font_glyph(a, c), h = font_glyph(b, c); EQ(g.adv26, h.adv26); EQ(g.face, h.face); CHECK(g.o.data == h.o.data); } }
  }
  for (const char* bad : {"", "Arial", "Chicag", "Chicago ", "New  York", "NewYork"}) EQ(font_find(bad), -1); CHECK(font_list().find("New York") != string::npos);
}
TEST(missing_characters_fall_back, "FONT-FALLBACK") {
  FontSpec serif{FONT_SERIF, TS_BOLD, 20}; EQ(font_glyph(serif, 'A').face, 5); EQ(font_glyph(serif, 0x3B1).face, 1); EQ(font_glyph(serif, 0x2713).face, 9); EQ(font_glyph({FONT_SANS, 0, 20}, 0x2713).face, 8); EQ(font_glyph({FONT_MONO, TS_ITALIC, 20}, 'A').face, 8);
  GlyphRef box = font_glyph(serif, 0x4E2D); CHECK(box.missing); EQ(box.face, -1); EQ(box.adv26, 20 * 40); for (u32 c : {(u32)0x1F600, (u32)0xE000, (u32)0x10FFFF, (u32)0xFFFD}) { CHECK(font_glyph(serif, c).adv26 > 0); }
  // missing characters take part in layout like any other
  string t = "a\xE4\xB8\xAD" "b \xF0\x9F\x98\x80\xF0\x9F\x98\x80 c"; Layout l = layout_text(t, serif, 45, true, AL_LEFT); size_t at = 0; for (auto& n : l.lines) { EQ(n.start, at); at = n.next; CHECK(n.w26 <= 45 * 64); } EQ(at, t.size()); CHECK(l.lines.size() >= 2); EQ(layout_hit(layout_text(t, serif, 0, false, AL_LEFT), t, serif, 9999, 0), t.size()); EQ(text_width26("\xE4\xB8\xAD", serif), box.adv26);
}
TEST(font_metrics_sane, "FONT-METRICS") { for (u8 f = 0; f < 3; f++) for (u8 s = 0; s < 4; s++) for (int z : {8, 16, 64}) { FontSpec q{f, s, z}; CHECK(font_ascent(q) > z / 2 && font_ascent(q) <= z * 2); CHECK(font_descent(q) > 0 && font_descent(q) < z); EQ(font_line_height(q), font_ascent(q) + font_descent(q)); for (u32 c = 32; c < 127; c++) { CHECK(font_has(f, s, c)); CHECK(font_advance(q, c) > 0); } EQ(font_advance(q, '\t'), 4 * font_advance(q, ' ')); EQ(font_advance(q, 7), 0); CHECK(font_glyph(q, 0x4E2D).missing); } FontSpec m{FONT_MONO, 0, 20}; for (u32 c = 33; c < 127; c++) EQ(font_advance(m, c), font_advance(m, ' ')); CHECK(!font_glyph({FONT_SANS, 0, 16}, 0x2713).missing); }

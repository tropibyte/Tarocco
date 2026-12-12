// Font metrics and text layout. Pure integer functions used by drawing, clicking and editing.
#pragma once
#include "base/base.h"
namespace taro {
enum TextStyle : u8 { TS_BOLD = 1, TS_ITALIC = 2, TS_UNDERLINE = 4 };
enum FontId : u8 {
#define FONT(id, name, family, style) FONT_##id,
#include "text/fonts.def"
#undef FONT
  FONT_COUNT
};
struct FontInfo { const char* name; u8 family; u8 style; };
extern const FontInfo kFonts[FONT_COUNT];
int font_find(string_view name);           // any case; -1 when unknown
string font_list();                        // "sans, serif, ..." for messages
enum Align : u8 { AL_LEFT, AL_CENTER, AL_RIGHT };
struct FontSpec { u8 font = FONT_SANS; u8 style = 0; int size = 16; };

struct Outline { int upem; int ncontours; const u8* data; bool shear; };   // data: contours {u16 n, n*(i16 x,i16 y,u16 on)}
struct GlyphRef { Outline o; int adv26; bool missing; int face; };          // advance in 26.6 pixels; face: bundled file used, -1 for the box
// A character is looked for in the font itself, then in sans, mono and serif with the same style; if none has it, a hollow box is drawn.
GlyphRef font_glyph(const FontSpec& f, u32 cp);
int font_ascent(const FontSpec& f);        // pixels
int font_descent(const FontSpec& f);
int font_line_height(const FontSpec& f);
int font_advance(const FontSpec& f, u32 cp);   // 26.6
bool font_has(u8 font, u8 style, u32 cp);      // in that face itself, before fallback

struct Line { size_t start, end, next; int x26, w26; };   // [start,end) drawn; next = start of following line; w26 without trailing spaces
struct Layout { vector<Line> lines; int line_h; int ascent; int height; };
// width <= 0 or !wrap: no wrapping. Alignment needs width > 0.
Layout layout_text(string_view t, const FontSpec& f, int width, bool wrap, u8 align);
int layout_line_of(const Layout& l, size_t off);                                    // caret offset -> line index
int layout_x26(const Layout& l, string_view t, const FontSpec& f, int line, size_t off);   // caret x in 26.6
size_t layout_hit(const Layout& l, string_view t, const FontSpec& f, int x, int y);   // pixel -> nearest caret offset
int text_width26(string_view t, const FontSpec& f);
}  // namespace taro

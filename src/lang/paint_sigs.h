// Painting methods of cards and backgrounds: argument codes (i int, s str, p list of points); how many are required.
#pragma once
#include "world/world.h"
namespace taro {
struct PaintSig { const char* name; int op; const char* args; int required; };
inline const PaintSig* paint_sig(string_view n) {
  static const PaintSig t[] = {{"paint_line", PAINT_LINE, "iiiisi", 5}, {"paint_rect", PAINT_RECT, "iiiisi", 5}, {"paint_round", PAINT_ROUND, "iiiiisi", 6}, {"paint_oval", PAINT_OVAL, "iiiisi", 5}, {"paint_poly", PAINT_POLY, "ps", 2}, {"paint_text", PAINT_TEXT, "iissis", 3}, {"paint_fill", PAINT_FILL, "iis", 3}, {"paint_clear", PAINT_CLEAR, "", 0}, {"paint_image", PAINT_IMAGE, "sii", 3}};
  for (auto& x : t) if (n == x.name) return &x;
  return nullptr;
}
}  // namespace taro

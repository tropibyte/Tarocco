// Cards, buttons and fields drawn with the rasteriser. Reads state only.
#pragma once
#include "raster/raster.h"
#include "world/world.h"
namespace taro {
Image render_card(World& w, int scale);
struct Palette { u32 bg, surface, text, border, accent, accent_text, disabled, selection, caret; };
const Palette& palette(int theme);
}  // namespace taro

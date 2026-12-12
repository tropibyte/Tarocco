// Integer rasteriser and PNG. Antialiasing by 16x16 samples per pixel, so results are exact.
#pragma once
#include "base/base.h"
#include "text/text.h"
namespace taro {
struct Rect { int l = 0, t = 0, r = 0, b = 0; int w() const { return r - l; } int h() const { return b - t; } bool has(int x, int y) const { return x >= l && x < r && y >= t && y < b; } };
// 0xAARRGGBB. Frames are opaque; paint layers and pictures have alpha = true and may be transparent.
struct Image { int w = 0, h = 0; vector<u32> px; bool alpha = false, erase = false; void init(int ww, int hh, u32 c) { w = ww; h = hh; px.assign((size_t)ww * hh, c); } };
struct Pt { i32 x, y; };                                  // 1/256 pixel
struct Path { vector<vector<Pt>> c; void move(i32 x, i32 y) { c.push_back({{x, y}}); } void line(i32 x, i32 y) { c.back().push_back({x, y}); } };
// Nonzero winding. The slow version tests every sample against every edge; both must agree exactly.
void fill_path(Image& im, const Rect& clip, const Path& p, u32 color);
void fill_path_slow(Image& im, const Rect& clip, const Path& p, u32 color);
void fill_rect(Image& im, const Rect& clip, const Rect& r, u32 color);
void fill_rect_slow(Image& im, const Rect& clip, const Rect& r, u32 color);
Path round_rect_path(const Rect& r, int radius, bool reverse = false);             // whole pixels
Path ellipse_path(const Rect& r, bool reverse = false);
Path segment_path(int x0, int y0, int x1, int y1, int width);                      // thick line with round ends, through pixel centres
void fill_round(Image& im, const Rect& clip, const Rect& r, int radius, u32 color);
void stroke_round(Image& im, const Rect& clip, const Rect& r, int radius, int width, u32 color);   // inside the rect
void draw_text(Image& im, const Rect& clip, i32 x256, int baseline, string_view t, const FontSpec& f, int scale, u32 color);
Path glyph_path(const FontSpec& f, u32 cp, int scale, i32 x256, i32 y256, int* adv26);
void draw_image(Image& im, const Rect& clip, int x, int y, const Image& src, int scale);   // src over im
int flood_fill(Image& im, int x, int y, u32 color);       // 4-connected area of equal colour; returns pixels changed
u32 blend(u32 dst, u32 src, int cov);                     // onto an opaque pixel; cov 0..256
u32 blend_alpha(u32 dst, u32 src, int cov);               // onto a possibly transparent pixel
u32 erase_pixel(u32 dst, int cov);                        // takes alpha away
string png_encode(const Image& im);                       // RGB, or RGBA when im.alpha
bool png_decode(string_view data, Image* out, string* err = nullptr);   // out->alpha tells whether the file had an alpha channel
}  // namespace taro

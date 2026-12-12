// Cards, buttons and fields.
#include <algorithm>
#include "render/render.h"
namespace taro {
const Palette& palette(int t) {
  static const Palette p[TH_COUNT] = {
    //  background  surface     text        border      accent      accent text disabled    selection   caret
    {0xFFF4F5F7, 0xFFFFFFFF, 0xFF1F2430, 0xFFC8CDD6, 0xFF2F6FED, 0xFFFFFFFF, 0xFF9AA2AE, 0xFFBBD3FF, 0xFF2F6FED},
    {0xFF1B1E24, 0xFF282C35, 0xFFE7EAF0, 0xFF474E5B, 0xFF5B8DFF, 0xFF0B1020, 0xFF6D7582, 0xFF35507F, 0xFF8FB0FF},
    {0xFFFFFFFF, 0xFFFFFFFF, 0xFF000000, 0xFF000000, 0xFF000000, 0xFFFFFFFF, 0xFF808080, 0xFFB0B0B0, 0xFF000000}};
  return p[t];
}
namespace {
struct D {
  World& w; Image& im; int s; const Palette& P; int theme;
  Rect S(const Rect& r) const { return {r.l * s, r.t * s, r.r * s, r.b * s}; }
  static u32 pick(i64 c, u32 dflt) { return c == COLOR_AUTO ? dflt : (u32)c; }
  void text_line(const Rect& box, const Rect& clip, const string& t, const FontSpec& f, u8 align, u32 color) {
    // one centred line of text per \n, vertically centred in the box
    Layout l = layout_text(t, f, box.w(), false, align); int y = box.t + (box.h() - l.height) / 2;
    for (auto& n : l.lines) { draw_text(im, S(clip), (box.l * 64 + n.x26) * 4 * s, (y + l.ascent) * s, string_view(t).substr(n.start, n.end - n.start), f, s, color); y += l.line_h; }
  }
  void shadow(const Rect& r, int rad) {
    if (theme == TH_CLASSIC) { fill_round(im, {0, 0, im.w, im.h}, S({r.l + 3, r.t + 3, r.r + 3, r.b + 3}), rad * s, 0xFF000000); return; }
    for (int k = 5; k >= 0; k--) fill_round(im, {0, 0, im.w, im.h}, S({r.l - k, r.t - k + 3, r.r + k, r.b + k + 3}), (rad + k) * s, (theme == TH_DARK ? 0x18000000u : 0x0C101828u));
  }
  static u32 mix(u32 a, u32 b, int cov) { return blend(a, (b & 0xFFFFFF) | 0xFF000000u, cov); }
  void button(u32 i) {
    const Obj& o = w.objs[i]; Rect r = o.rect, all{0, 0, im.w, im.h}; bool down = w.pressed == i && w.hover == i && o.enabled && o.auto_hilite, hov = w.hover == i && o.enabled && theme != TH_CLASSIC, box = o.style == ST_CHECKBOX || o.style == ST_RADIO, on = o.hilite;
    u32 text = pick(o.color, P.text), fill = 0, border = 0; int rad = 0, bw = 0; bool has_fill = false;
    switch (o.style) {
      case ST_OPAQUE: has_fill = true; fill = P.surface; break;
      case ST_RECTANGLE: has_fill = true; fill = P.surface; border = P.border; bw = 1; break;
      case ST_ROUNDRECT: case ST_SHADOW: has_fill = true; fill = P.surface; border = P.border; bw = 1; rad = 8; break;
      case ST_DEFAULT: has_fill = true; fill = P.accent; text = pick(o.color, P.accent_text); rad = 8; if (theme == TH_CLASSIC) { fill = P.surface; text = pick(o.color, P.text); border = P.border; bw = 3; } break;
      case ST_LINK: text = pick(o.color, P.accent); break;
      default: break;
    }
    if (o.fill != COLOR_AUTO) { fill = (u32)o.fill; has_fill = (fill >> 24) != 0; }
    if (o.border != COLOR_AUTO) { border = (u32)o.border; if (!bw) bw = 1; }
    if (o.radius >= 0) rad = o.radius;
    if (o.border_width >= 0) { bw = o.border_width; if (bw && o.border == COLOR_AUTO) border = P.border; }
    if (!box && on) { has_fill = true; fill = P.accent; text = P.accent_text; }
    if (down && !box) { if (theme == TH_CLASSIC) { has_fill = true; fill = P.text; text = P.bg; } else { fill = has_fill ? mix(fill, P.text, 40) : (P.text & 0xFFFFFF) | 0x22000000u; has_fill = true; } }
    else if (hov && !box) { fill = has_fill ? mix(fill, P.text, 14) : (P.text & 0xFFFFFF) | 0x10000000u; has_fill = true; if (o.style == ST_LINK) has_fill = o.fill != COLOR_AUTO; }
    if (!o.enabled) { text = P.disabled; if (o.style == ST_DEFAULT && theme != TH_CLASSIC) { fill = P.border; text = P.disabled; } }
    if (o.style == ST_SHADOW) shadow(r, rad);
    if (has_fill) fill_round(im, all, S(r), rad * s, fill);
    if (bw && border >> 24) stroke_round(im, all, S(r), rad * s, bw * s, border);
    FontSpec f = o.font; if (o.style == ST_LINK) f.style |= TS_UNDERLINE;
    if (!box) { text_line({r.l + 4, r.t, r.r - 4, r.b}, r, o.label, f, o.align, text); return; }
    int cy = (r.t + r.b) / 2; Rect b{r.l + 2, cy - 9, r.l + 20, cy + 9}; u32 edge = o.enabled ? (on ? P.accent : mix(P.border, P.text, 60)) : P.border, in = on && o.enabled && theme != TH_CLASSIC ? P.accent : P.surface; if (hov && !on) in = mix(in, P.text, 14); if (down) in = mix(in, P.text, 40);
    int br = o.style == ST_RADIO ? 9 : theme == TH_CLASSIC ? 0 : 4;
    fill_round(im, all, S(b), br * s, in); stroke_round(im, all, S(b), br * s, s, edge);
    u32 mk = !o.enabled ? P.disabled : theme == TH_CLASSIC ? P.text : P.accent_text;
    if (on && o.style == ST_CHECKBOX) {
      static const int pts[6][2] = {{4, 9}, {6, 7}, {8, 9}, {13, 4}, {15, 6}, {8, 13}}; Path p; for (int k = 0; k < 6; k++) { i32 x = (b.l + pts[k][0]) * 256 * s, y = (b.t + pts[k][1]) * 256 * s; if (k) p.line(x, y); else p.move(x, y); } fill_path(im, all, p, mk);
    }
    if (on && o.style == ST_RADIO) fill_path(im, all, ellipse_path(S({b.l + 5, b.t + 5, b.r - 5, b.b - 5})), mk);
    text_line({r.l + 28, r.t, r.r - 2, r.b}, r, o.label, f, o.align, text);
  }
  void field(u32 i) {
    const Obj& o = w.objs[i]; Rect r = o.rect, all{0, 0, im.w, im.h}; bool foc = w.focus == i; u32 fill = P.surface, border = P.border; bool has_fill = o.style != ST_TRANSPARENT; int bw = o.style == ST_TRANSPARENT || o.style == ST_OPAQUE ? 0 : 1, rad = o.style == ST_ROUNDRECT ? 10 : (o.style == ST_RECTANGLE || o.style == ST_SHADOW || o.style == ST_SCROLLING) && theme != TH_CLASSIC ? 5 : 0;
    if (o.fill != COLOR_AUTO) { fill = (u32)o.fill; has_fill = fill >> 24; }
    if (o.border != COLOR_AUTO) { border = (u32)o.border; if (!bw) bw = 1; }
    if (o.radius >= 0) rad = o.radius;
    if (o.border_width >= 0) bw = o.border_width;
    if (o.style == ST_SHADOW) shadow(r, rad);
    if (has_fill) fill_round(im, all, S(r), rad * s, fill);
    if (bw && border >> 24) stroke_round(im, all, S(r), rad * s, bw * s, border);
    if (foc && !TARO_FAULT("draw.no_focus_ring")) stroke_round(im, all, S(r), rad * s, 2 * s, P.accent);
    Rect t = w.text_rect(i); const string* tp = w.text_slot(World::handle(i), false); static const string none; const string& txt = tp ? *tp : none; Layout l = layout_text(txt, o.font, t.w(), o.wrap, o.align);
    int past = std::max(0, l.height - t.h()), sc = (int)std::min<i64>(w.scroll_of(i), past); Rect tc{std::max(t.l, r.l), std::max(t.t, r.t), std::min(t.r, r.r), std::min(t.b, r.b)}; if (o.style != ST_SCROLLING) tc.r = std::max(tc.r, r.r - 2); u32 col = pick(o.color, P.text); i64 sa = std::min(w.sel_a, w.sel_b), sb = std::max(w.sel_a, w.sel_b);
    for (size_t k = 0; k < l.lines.size(); k++) {
      const Line& n = l.lines[k]; int y = t.t + (int)k * l.line_h - sc; if (y + l.line_h <= r.t) continue; if (y >= r.b) break;
      if (foc && sa < sb && (i64)n.start < sb && (i64)n.end >= sa) {
        size_t a = std::max<size_t>((size_t)sa, n.start), b = std::min<size_t>((size_t)sb, n.end); int x0 = layout_x26(l, txt, o.font, (int)k, a), x1 = layout_x26(l, txt, o.font, (int)k, b); if ((i64)n.next > (i64)n.end && sb > (i64)n.end) x1 += 6 * 64;
        fill_rect(im, S(tc), S({t.l + (x0 >> 6), y, t.l + ((x1 + 63) >> 6), y + l.line_h}), P.selection);
      }
      draw_text(im, S(tc), (t.l * 64 + n.x26) * 4 * s, (y + l.ascent) * s, string_view(txt).substr(n.start, n.end - n.start), o.font, s, col);
    }
    if (foc) { int ln = layout_line_of(l, (size_t)w.sel_b), x = layout_x26(l, txt, o.font, ln, (size_t)w.sel_b) >> 6, y = t.t + ln * l.line_h - sc; fill_rect(im, S({tc.l - 1, tc.t, r.r, tc.b}), S({t.l + x, y + 1, t.l + x + 2, y + l.line_h - 1}), P.caret); }
    if (o.style == ST_SCROLLING) {
      Rect tr{r.r - 12, r.t + 3, r.r - 4, r.b - 3}; int view = t.h(), full = std::max(l.height, 1);
      if (full > view && tr.h() > 20) { int th = std::max(16, (int)((i64)tr.h() * view / full)), mx = full - view, off = (int)((i64)(tr.h() - th) * std::min(sc, mx) / mx); fill_round(im, all, S(tr), 4 * s, mix(fill, P.text, 14)); fill_round(im, all, S({tr.l, tr.t + off, tr.r, tr.t + off + th}), 4 * s, mix(fill, P.text, 90)); }
    }
  }
};
}  // namespace
Image render_card(World& w, int scale) {
  Image im; const Obj& st = w.objs[w.objs[w.cur].stack]; const Palette& P = palette(st.theme); const Obj &cd = w.objs[w.cur], &bg = w.objs[cd.owner];
  u32 c = P.bg; for (i64 f : {st.fill, bg.fill, cd.fill}) if (f != COLOR_AUTO) c = blend(c, (u32)f, 256);
  im.init(st.width * scale, st.height * scale, c);
  D d{w, im, scale, P, st.theme}; auto parts = w.visible_parts(); bool card_layer = false; Rect all{0, 0, im.w, im.h};
  if (const Image* l = w.layer_of(cd.owner)) draw_image(im, all, 0, 0, *l, scale);
  if (TARO_FAULT("render.z_order")) std::reverse(parts.begin(), parts.end());
  auto paint_card = [&] { if (card_layer) return; card_layer = true; if (const Image* l = w.layer_of(w.cur)) if (!TARO_FAULT("draw.no_card_paint")) draw_image(im, all, 0, 0, *l, scale); };
  for (u32 p : parts) { if (w.objs[p].owner == w.cur) paint_card(); if (w.objs[p].kind == K_BUTTON) d.button(p); else d.field(p); }
  paint_card(); w.tool_shape(im, scale); return im;
}
}  // namespace taro

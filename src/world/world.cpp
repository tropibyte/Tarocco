#include "world/world.h"
#include <algorithm>
#include <cstring>
namespace taro {
const PropInfo kProps[P_COUNT] = {
#define TYPE_S 'S'
#define TYPE_I 'I'
#define TYPE_B 'B'
#define TYPE_R 'R'
#define PROP(id, name, type, kinds, w) {name, TYPE_##type, kinds, w},
#include "world/props.def"
#undef PROP
};
int prop_find(string_view n) { for (int i = 0; i < P_COUNT; i++) if (n == kProps[i].name) return i; return -1; }
bool prop_on(int p, Kind k) { return strchr(kProps[p].kinds, "KGCUF"[k]) != nullptr; }
const char* kind_name(Kind k) { static const char* t[] = {"stack", "background", "card", "button", "field"}; return t[k]; }
static const char* kStyles[] = {"transparent", "opaque", "rectangle", "roundrect", "shadow", "checkbox", "radio", "default", "link", "scrolling"};
static const char* kThemes[] = {"light", "dark", "classic"};
static const char* kAligns[] = {"left", "center", "right"};
static int find_in(const char* const* t, int n, string_view s) { for (int i = 0; i < n; i++) if (s == t[i]) return i; return -1; }
int style_find(string_view s) { return find_in(kStyles, ST_COUNT, s); }
const char* style_name(int s) { return kStyles[s]; }
int theme_find(string_view s) { return find_in(kThemes, TH_COUNT, s); }
const char* theme_name(int t) { return kThemes[t]; }
const char* font_name(int f) { return kFonts[f].name; }
int align_find(string_view s) { return find_in(kAligns, 3, s); }
const char* align_name(int a) { return kAligns[a]; }
bool style_allowed(Kind k, int s) {
  if (k == K_BUTTON) return s >= 0 && s < ST_COUNT && s != ST_SCROLLING;
  return s == ST_TRANSPARENT || s == ST_OPAQUE || s == ST_RECTANGLE || s == ST_SHADOW || s == ST_SCROLLING || s == ST_ROUNDRECT;
}
bool text_style_parse(string_view s, u8* out) {
  u8 r = 0; size_t i = 0;
  if (s == "plain" || s.empty()) { *out = 0; return true; }
  while (i < s.size()) {
    size_t e = s.find(' ', i); if (e == string_view::npos) e = s.size();
    string_view w = s.substr(i, e - i); u8 b = w == "bold" ? TS_BOLD : w == "italic" ? TS_ITALIC : w == "underline" ? TS_UNDERLINE : 0;
    if (!b || (r & b)) return false;
    r |= b; i = e + 1; if (e + 1 == s.size()) return false;
  }
  *out = r; return true;
}
string text_style_text(u8 s) {
  string o; if (s & TS_BOLD) o += "bold"; if (s & TS_ITALIC) o += o.empty() ? "italic" : " italic"; if (s & TS_UNDERLINE) o += o.empty() ? "underline" : " underline";
  return o.empty() ? "plain" : o;
}
bool parse_color(string_view s, i64* out) {
  if (s == "auto") { *out = COLOR_AUTO; return true; }
  if (s == "none") { *out = 0; return true; }
  static const struct { const char* n; u32 c; } names[] = {{"black",0xFF000000},{"white",0xFFFFFFFF},{"red",0xFFFF0000},{"green",0xFF008000},{"blue",0xFF0000FF},{"yellow",0xFFFFFF00},{"cyan",0xFF00FFFF},{"magenta",0xFFFF00FF},{"gray",0xFF808080},{"silver",0xFFC0C0C0},{"orange",0xFFFFA500},{"purple",0xFF800080},{"teal",0xFF008080},{"navy",0xFF000080},{"maroon",0xFF800000},{"olive",0xFF808000},{"lime",0xFF00FF00},{"pink",0xFFFFC0CB},{"brown",0xFFA52A2A},{"gold",0xFFFFD700}};
  for (auto& n : names) if (s == n.n) { *out = n.c; return true; }
  if (s.size() < 4 || s[0] != '#') return false;
  u32 d[8]; size_t n = s.size() - 1; if (n != 3 && n != 6 && n != 8) return false;
  for (size_t i = 0; i < n; i++) { char c = s[i+1]; if (c >= '0' && c <= '9') d[i] = c - '0'; else if (c >= 'a' && c <= 'f') d[i] = c - 'a' + 10; else if (c >= 'A' && c <= 'F') d[i] = c - 'A' + 10; else return false; }
  u32 r, g, b, a = 255;
  if (n == 3) { r = d[0] * 17; g = d[1] * 17; b = d[2] * 17; } else { r = d[0]*16+d[1]; g = d[2]*16+d[3]; b = d[4]*16+d[5]; if (n == 8) a = d[6]*16+d[7]; }
  *out = a << 24 | r << 16 | g << 8 | b; return true;
}
string color_text(i64 c) {
  if (c == COLOR_AUTO) return "auto";
  if (c == 0) return "none";
  const char* h = "0123456789abcdef"; string o = "#"; u32 v = (u32)c;
  for (int k = 20; k >= 0; k -= 4) o += h[v >> k & 15];
  if (v >> 24 != 255) { o += h[v >> 28]; o += h[v >> 24 & 15]; }
  return o;
}

// ---- objects ----
Obj* World::get(i64 h) {
  u32 i = h_idx(h);
  if (h == 0 || i >= objs.size()) { err = "no such object"; return nullptr; }
  if (objs[i].deleted) { err = string("the ") + kind_name(objs[i].kind) + " was deleted"; return nullptr; }
  u32 c = h_card(h);
  if (c != NONE && objs[c].deleted) { err = "the card was deleted"; return nullptr; }
  return &objs[i];
}
u32 World::bg_of(u32 i) const {
  const Obj& o = objs[i];
  switch (o.kind) { case K_STACK: return NONE; case K_BACKGROUND: return i; case K_CARD: return o.owner; default: return objs[o.owner].kind == K_CARD ? objs[o.owner].owner : o.owner; }
}
string World::path(u32 i) const { const Obj& o = objs[i]; return o.kind == K_STACK ? o.id : objs[o.stack].id + "/" + o.id; }
string World::describe(u32 i) const { return string(kind_name(objs[i].kind)) + " " + (objs[i].name.empty() ? "" : "\"" + objs[i].name + "\" ") + "(" + path(i) + ")"; }
u32 World::by_path(const string& p) const { for (u32 i = 0; i < objs.size(); i++) if (!objs[i].deleted && path(i) == p) return i; return NONE; }

string* World::text_slot(i64 h, bool create) {
  Obj& o = objs[h_idx(h)];
  if (o.shared || !on_background(h_idx(h))) return &o.text;
  u32 c = h_card(h); if (c == NONE) c = cur;
  if (c == NONE || bg_of(c) != o.owner) { err = "field \"" + o.name + "\" is on a background that is not showing"; return nullptr; }
  static string empty;
  auto it = o.card_text.find(c);
  if (it != o.card_text.end()) return &it->second;
  if (!create) { empty.clear(); return &empty; }
  return &o.card_text[c];
}
i64 World::scroll_of(u32 f) const {
  const Obj& o = objs[f]; if (o.shared || !on_background(f)) return o.scroll;
  auto it = o.card_scroll.find(cur); return it == o.card_scroll.end() ? 0 : it->second;
}
i64* World::scroll_slot(i64 h) {
  Obj& o = objs[h_idx(h)];
  if (o.shared || !on_background(h_idx(h))) return &o.scroll;
  u32 c = h_card(h); if (c == NONE) c = cur;
  if (c == NONE || bg_of(c) != o.owner) { err = "field \"" + o.name + "\" is on a background that is not showing"; return nullptr; }
  return &o.card_scroll[c];
}
static bool no_prop(World& w, const Obj& o, int p) { w.err = string("a ") + kind_name(o.kind) + " has no property '" + kProps[p].name + "'"; return false; }
bool World::get_str(i64 h, int p, string* out) {
  Obj* o = get(h); if (!o) return false;
  if (!prop_on(p, o->kind)) return no_prop(*this, *o, p);
  switch (p) {
    case P_NAME: *out = o->name; break; case P_ID: *out = o->id; break; case P_KIND: *out = kind_name(o->kind); break;
    case P_TEXT: { string* t = text_slot(h, false); if (!t) return false; *out = *t; break; }
    case P_LABEL: *out = o->label; break; case P_STYLE: *out = style_name(o->style); break;
    case P_FILL: *out = color_text(o->fill); break; case P_COLOR: *out = color_text(o->color); break; case P_BORDER: *out = color_text(o->border); break;
    case P_FONT: *out = font_name(o->font.font); break; case P_TEXT_STYLE: *out = text_style_text(o->font.style); break;
    case P_ALIGN: *out = align_name(o->align); break; case P_THEME: *out = theme_name(o->theme); break;
    default: return no_prop(*this, *o, p);
  }
  return true;
}
static i64 index_of(const vector<u32>& v, u32 x) { for (size_t i = 0; i < v.size(); i++) if (v[i] == x) return (i64)i; return -1; }
bool World::get_int(i64 h, int p, i64* out) {
  Obj* o = get(h); if (!o) return false;
  if (!prop_on(p, o->kind)) return no_prop(*this, *o, p);
  u32 i = h_idx(h);
  switch (p) {
    case P_INDEX: *out = o->kind == K_STACK ? index_of(stacks, i) : o->kind == K_BACKGROUND ? index_of(objs[o->stack].bgs, i) : o->kind == K_CARD ? index_of(objs[o->stack].cards, i) : index_of(objs[o->owner].parts, i); break;
    case P_WIDTH: *out = o->kind == K_STACK ? o->width : o->rect.w(); break; case P_HEIGHT: *out = o->kind == K_STACK ? o->height : o->rect.h(); break;
    case P_LEFT: *out = o->rect.l; break; case P_TOP: *out = o->rect.t; break;
    case P_VISIBLE: *out = o->visible; break; case P_ENABLED: *out = o->enabled; break; case P_HILITE: *out = o->hilite; break; case P_AUTO_HILITE: *out = o->auto_hilite; break; case P_PALETTE: *out = o->palette; break;
    case P_FAMILY: *out = o->family; break; case P_LOCK_TEXT: *out = o->lock_text; break; case P_WRAP: *out = o->wrap; break; case P_SHARED: *out = o->shared; break;
    case P_SCROLL: { i64* s = scroll_slot(h); if (!s) return false; *out = *s; break; }
    case P_RADIUS: *out = o->radius; break; case P_BORDER_WIDTH: *out = o->border_width; break; case P_TEXT_SIZE: *out = o->font.size; break;
    case P_CARD_COUNT: *out = (i64)o->cards.size(); break;
    default: return no_prop(*this, *o, p);
  }
  return true;
}
bool World::get_rect(i64 h, i64 v[4]) {
  Obj* o = get(h); if (!o) return false;
  if (!prop_on(P_RECT, o->kind)) return no_prop(*this, *o, P_RECT);
  v[0] = o->rect.l; v[1] = o->rect.t; v[2] = o->rect.r; v[3] = o->rect.b; return true;
}
bool World::set_str(i64 h, int p, string_view v) {
  Obj* o = get(h); if (!o) return false;
  if (!prop_on(p, o->kind)) return no_prop(*this, *o, p);
  auto bad = [&] { err = string("bad ") + kProps[p].name + " " + str_repr(v); return false; };
  i64 c; int k; u8 ts;
  switch (p) {
    case P_NAME: o->name = v; break;
    case P_TEXT: {
      string* t = text_slot(h, true); if (!t) return false;
      *t = v;
      if (focus == h_idx(h) && (h_card(h) == NONE || h_card(h) == cur)) { sel_a = std::min<i64>(sel_a, (i64)v.size()); sel_b = std::min<i64>(sel_b, (i64)v.size()); while (sel_a < (i64)v.size() && ((u8)v[sel_a] & 0xC0) == 0x80) sel_a++; while (sel_b < (i64)v.size() && ((u8)v[sel_b] & 0xC0) == 0x80) sel_b++; }
      break;
    }
    case P_LABEL: o->label = v; break;
    case P_STYLE: k = style_find(v); if (!style_allowed(o->kind, k)) return bad(); o->style = (u8)k; break;
    case P_FILL: if (!parse_color(v, &c)) return bad(); o->fill = c; break;
    case P_COLOR: if (!parse_color(v, &c)) return bad(); o->color = c; break;
    case P_BORDER: if (!parse_color(v, &c)) return bad(); o->border = c; break;
    case P_FONT: k = font_find(v); if (k < 0) return bad(); o->font.font = (u8)k; break;
    case P_TEXT_STYLE: if (!text_style_parse(v, &ts)) return bad(); o->font.style = ts; break;
    case P_ALIGN: k = align_find(v); if (k < 0) return bad(); o->align = (u8)k; break;
    case P_THEME: k = theme_find(v); if (k < 0) return bad(); o->theme = (u8)k; break;
    default: return no_prop(*this, *o, p);
  }
  return true;
}
static bool in_range(i64 v, i64 lo, i64 hi) { return v >= lo && v <= hi; }
bool World::set_rect(i64 h, const i64 v[4]) {
  Obj* o = get(h); if (!o) return false;
  if (!prop_on(P_RECT, o->kind)) return no_prop(*this, *o, P_RECT);
  for (int i = 0; i < 4; i++) if (!in_range(v[i], -30000, 30000)) { err = "rect is out of range"; return false; }
  if (v[2] < v[0] || v[3] < v[1]) { err = "rect must have left <= right and top <= bottom"; return false; }
  o->rect = {(int)v[0], (int)v[1], (int)v[2], (int)v[3]}; return true;
}
bool World::set_int(i64 h, int p, i64 v) {
  Obj* o = get(h); if (!o) return false;
  if (!prop_on(p, o->kind)) return no_prop(*this, *o, p);
  auto bad = [&] { err = string("bad ") + kProps[p].name + " " + fmt_int(v); return false; };
  if ((p == P_WIDTH || p == P_HEIGHT) && o->kind == K_STACK) {
    if (!in_range(v, 1, 8192)) return bad();
    (p == P_WIDTH ? o->width : o->height) = (int)v; return true;
  }
  i64 r[4] = {o->rect.l, o->rect.t, o->rect.r, o->rect.b};
  switch (p) {
    case P_WIDTH: if (!in_range(v, 0, 30000)) return bad(); r[2] = r[0] + v; return set_rect(h, r);
    case P_HEIGHT: if (!in_range(v, 0, 30000)) return bad(); r[3] = r[1] + v; return set_rect(h, r);
    case P_LEFT: if (!in_range(v, -30000, 30000)) return bad(); r[2] += v - r[0]; r[0] = v; return set_rect(h, r);
    case P_TOP: if (!in_range(v, -30000, 30000)) return bad(); r[3] += v - r[1]; r[1] = v; return set_rect(h, r);
    case P_VISIBLE: o->visible = v; break; case P_ENABLED: o->enabled = v; break; case P_HILITE: o->hilite = v; break; case P_AUTO_HILITE: o->auto_hilite = v; break; case P_PALETTE: o->palette = v; break;
    case P_LOCK_TEXT: o->lock_text = v; break; case P_WRAP: o->wrap = v; break;
    case P_SCROLL: { if (!in_range(v, 0, 1000000)) return bad(); i64* s = scroll_slot(h); if (!s) return false; *s = v; break; }
    case P_RADIUS: if (!in_range(v, -1, 1000)) return bad(); o->radius = (int)v; break;
    case P_BORDER_WIDTH: if (!in_range(v, -1, 100)) return bad(); o->border_width = (int)v; break;
    case P_TEXT_SIZE: if (!in_range(v, 4, 200)) return bad(); o->font.size = (int)v; break;
    default: return no_prop(*this, *o, p);
  }
  return true;
}

// ---- lookup ----
static i64 part_in(World& w, const vector<u32>& v, Kind k, string_view n, u32 ctx) {
  for (u32 i : v) if (w.objs[i].kind == k && w.objs[i].name == n) return World::handle(i, ctx);
  return 0;
}
i64 World::find_part(char scope, Kind k, string_view n) {
  i64 h = 0; u32 bg = bg_of(cur);
  if (scope != 'g') h = part_in(*this, objs[cur].parts, k, n, NONE);
  if (!h && scope != 'c') h = part_in(*this, objs[bg].parts, k, n, NONE);
  if (!h) err = string("there is no ") + kind_name(k) + " " + str_repr(n) + (scope == 'c' ? " on this card" : scope == 'g' ? " on this background" : " here");
  return h;
}
i64 World::find_part_on(i64 owner, Kind k, string_view n) {
  Obj* o = get(owner); if (!o) return 0;
  u32 i = h_idx(owner); i64 h = 0;
  if (o->kind == K_CARD) { h = part_in(*this, o->parts, k, n, NONE); if (!h) h = part_in(*this, objs[o->owner].parts, k, n, i); }
  else if (o->kind == K_BACKGROUND) h = part_in(*this, o->parts, k, n, NONE);
  if (!h) err = string("there is no ") + kind_name(k) + " " + str_repr(n) + " on " + describe(i);
  return h;
}
i64 World::find_card(u32 s, string_view n) {
  for (u32 i : objs[s].cards) if (objs[i].name == n) return handle(i);
  err = "there is no card " + str_repr(n) + " in stack " + str_repr(objs[s].name); return 0;
}
i64 World::card_at(u32 s, i64 k) {
  if (k < 0 || k >= (i64)objs[s].cards.size()) { err = "there is no card at index " + fmt_int(k); return 0; }
  return handle(objs[s].cards[k]);
}
i64 World::find_background(u32 s, string_view n) {
  for (u32 i : objs[s].bgs) if (objs[i].name == n) return handle(i);
  err = "there is no background " + str_repr(n) + " in stack " + str_repr(objs[s].name); return 0;
}
i64 World::find_stack(string_view n) {
  for (u32 i : stacks) if (objs[i].name == n) return handle(i);
  err = "there is no stack " + str_repr(n); return 0;
}

// ---- navigation ----
bool World::nav_begin(Nav* n, i64 to) {
  Obj* o = get(to); if (!o) return false;
  u32 t = h_idx(to);
  if (o->kind == K_STACK) t = o->cards[0];
  else if (o->kind == K_BACKGROUND) { u32 f = NONE; for (u32 c : objs[o->stack].cards) if (objs[c].owner == t) { f = c; break; } if (f == NONE) { err = "that background has no cards"; return false; } t = f; }
  else if (o->kind != K_CARD) { err = string("cannot go to a ") + kind_name(o->kind); return false; }
  *n = Nav{cur, t, 0, 0, false, false};
  if (t == cur) n->step = 99; else n->serial = ++nav_serial;
  return true;
}
bool World::nav_begin_back(Nav* n) {
  while (!history.empty() && objs[history.back()].deleted) history.pop_back();
  if (history.empty()) { *n = Nav{cur, cur, 0, 99, true, false}; return true; }
  u32 t = history.back(); history.pop_back();
  if (!nav_begin(n, handle(t))) return false;
  n->back = true; return true;
}
bool World::nav_begin_rel(Nav* n, int how) {
  auto& c = objs[cur_stack()].cards; i64 i = index_of(c, cur), m = (i64)c.size();
  if (TARO_FAULT("world.next_off") && how == 0) i++;
  i64 t = how == 0 ? (i + 1) % m : how == 1 ? (i + m - 1) % m : how == 2 ? 0 : m - 1;
  return nav_begin(n, handle(c[t]));
}
bool World::nav_next(Nav* n, u32* target, const char** msg) {
  for (;;) {
    if (n->step >= 99) return false;
    if (n->from != NONE && n->step > 0 && n->serial != nav_serial) return false;   // a handler navigated elsewhere
    bool sc = n->from == NONE || objs[n->from].stack != objs[n->to].stack, bc = n->from == NONE || objs[n->from].owner != objs[n->to].owner;
    int s = n->step++;
    switch (s) {
      case 0: if (n->from != NONE && focus != NONE) { u32 f = focus; bool changed = false; if (string* t = text_slot(handle(f), false)) changed = *t != focus_text; focus = NONE; sel_a = sel_b = 0; *target = f; *msg = changed ? "close_field" : "exit_field"; return true; } break;
      case 1: if (n->from != NONE && !objs[n->from].deleted) { *target = n->from; *msg = "close_card"; return true; } break;
      case 2: if (n->from != NONE && bc && !objs[n->from].deleted) { *target = n->from; *msg = "close_background"; return true; } break;
      case 3: if (n->from != NONE && sc && !objs[n->from].deleted) { *target = n->from; *msg = "close_stack"; return true; } break;
      case 4:
        if (n->from != NONE && !n->back && !objs[n->from].deleted) { history.push_back(n->from); if (history.size() > 100) history.erase(history.begin()); }
        cur = n->to; pressed = NONE; hover = NONE; dragging = false;
        if (n->del != NONE) delete_done(n->del);
        break;
      case 5: if (sc) { *target = n->to; *msg = "open_stack"; return true; } break;
      case 6: if (bc && !TARO_FAULT("world.skip_open_bg")) { *target = n->to; *msg = "open_background"; return true; } break;
      case 7: if (n->created) { *target = n->to; *msg = "new_card"; return true; } break;
      case 8: *target = n->to; *msg = "open_card"; return true;
      default: n->step = 99; return false;
    }
  }
}
i64 World::new_card() {
  u32 s = cur_stack(); if (objs[s].cards.size() >= 10000) { err = "too many cards"; return 0; }
  Obj c; c.kind = K_CARD; c.stack = s; c.owner = objs[cur].owner;
  for (;;) { c.id = "n" + fmt_int(objs[s].next_new++); bool used = false; for (auto& o : objs) if (o.stack == s && o.id == c.id) used = true; if (!used) break; }
  u32 idx = (u32)objs.size(); objs.push_back(c);
  auto& v = objs[s].cards; v.insert(v.begin() + index_of(v, cur) + 1, idx);
  return handle(idx);
}
bool World::delete_check(i64 h) {
  Obj* o = get(h); if (!o) return false;
  if (objs[o->stack].cards.size() <= 1) { err = "cannot delete the only card in a stack"; return false; }
  return true;
}
void World::delete_done(u32 c) {
  auto& v = objs[objs[c].stack].cards; i64 i = index_of(v, c); if (i >= 0) v.erase(v.begin() + i);
  layers.erase(c); hash_cache.erase(c);
  objs[c].deleted = true; for (u32 p : objs[c].parts) objs[p].deleted = true;
  history.erase(std::remove(history.begin(), history.end(), c), history.end());
  if (pressed != NONE && objs[pressed].deleted) pressed = NONE;
  if (hover != NONE && objs[hover].deleted) hover = NONE;
}
static bool contains_ci(string_view h, string_view n) {
  auto lo = [](char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; };
  if (n.size() > h.size()) return false;
  for (size_t i = 0; i + n.size() <= h.size(); i++) { size_t k = 0; while (k < n.size() && lo(h[i+k]) == lo(n[k])) k++; if (k == n.size()) return true; }
  return false;
}
i64 World::find_text(string_view n) {
  auto& cs = objs[cur_stack()].cards; size_t m = cs.size(), at = (size_t)index_of(cs, cur);
  for (size_t k = 1; k <= m; k++) {
    u32 c = cs[(at + k) % m];
    for (u32 own : {objs[c].owner, c})
      for (u32 p : objs[own].parts) if (objs[p].kind == K_FIELD) { string* t = text_slot(handle(p, own == c ? NONE : c), false); if (t && contains_ci(*t, n)) return handle(c); }
  }
  return 0;
}

// ---- dialogs and trace ----
string World::next_reply(const string& kind, const string& prompt, const vector<string>& options, const string& fallback) {
  string r;
  if (live_reply) { if (!live_reply(kind, prompt, options, &r)) r = fallback; replies_used.push_back(r); return r; }
  if (input && input_pos < input->size() && (*input)[input_pos].kind == "reply") { replies_used.push_back((*input)[input_pos].text); return (*input)[input_pos++].text; }
  return fallback;
}
void World::trace(string_view l) { trace_buf += l; trace_buf += '\n'; }
void World::print(string_view s) {
  out_buf += s; out_buf += '\n';
  string e = taro_escape(s), o; for (char c : e) { if (c == '\n') o += "\\u{a}"; else o += c; }
  trace_buf += "> "; trace_buf += o; trace_buf += '\n';
}

// ---- canonical dump ----
static void dump_obj(const World& w, XWriter& x, u32 i) {
  const Obj& o = w.objs[i];
  x.open(kind_name(o.kind)); x.attr("id", o.id); x.attr("name", taro_escape(o.name));
  auto font = [&] { x.attr("font", font_name(o.font.font)); x.attr("text_size", (i64)o.font.size); x.attr("text_style", text_style_text(o.font.style)); x.attr("align", align_name(o.align)); };
  auto flag = [&](const char* n, bool v) { x.attr(n, v ? "true" : "false"); };
  switch (o.kind) {
    case K_STACK:
      x.attr("width", (i64)o.width); x.attr("height", (i64)o.height); x.attr("theme", theme_name(o.theme)); x.attr("fill", color_text(o.fill)); x.attr("new", (i64)o.next_new);
      for (u32 b : o.bgs) dump_obj(w, x, b);
      for (u32 c : o.cards) dump_obj(w, x, c);
      break;
    case K_BACKGROUND: case K_CARD:
      if (o.kind == K_CARD) x.attr("background", w.objs[o.owner].id);
      x.attr("fill", color_text(o.fill));
      if (string h = w.layer_hash(i); !h.empty()) x.attr("paint", h);
      for (u32 p : o.parts) dump_obj(w, x, p);
      break;
    default: {
      string r = fmt_int(o.rect.l) + "," + fmt_int(o.rect.t) + "," + fmt_int(o.rect.r) + "," + fmt_int(o.rect.b);
      x.attr("rect", r); if (!TARO_FAULT("world.dump_style")) x.attr("style", style_name(o.style)); flag("visible", o.visible);
      if (o.kind == K_BUTTON) { x.attr("label", taro_escape(o.label)); flag("enabled", o.enabled); flag("hilite", o.hilite); flag("auto_hilite", o.auto_hilite); if (o.palette) flag("palette", true); x.attr("family", o.family); }
      else { flag("lock_text", o.lock_text); flag("wrap", o.wrap); flag("shared", o.shared); }
      x.attr("fill", color_text(o.fill)); x.attr("color", color_text(o.color)); x.attr("border", color_text(o.border)); x.attr("radius", (i64)o.radius); x.attr("border_width", (i64)o.border_width);
      font();
      if (o.kind == K_FIELD) {
        bool per = w.objs[o.owner].kind == K_BACKGROUND && !o.shared;
        if (!per) { x.attr("scroll", o.scroll); if (!o.text.empty()) { x.open("text"); x.text(taro_escape(o.text)); x.close(); } }
        else for (u32 c : w.objs[o.stack].cards) {
          auto t = o.card_text.find(c); auto s = o.card_scroll.find(c); bool ht = t != o.card_text.end() && !t->second.empty(), hs = s != o.card_scroll.end() && s->second;
          if (ht || hs) { x.open("text"); x.attr("card", w.objs[c].id); if (hs) x.attr("scroll", s->second); x.text(ht ? taro_escape(t->second) : ""); x.close(); }
        }
      }
    }
  }
  x.close();
}
string World::dump(const vector<VarOut>& vars) const {
  XWriter x; x.open("state"); x.attr("format", "1"); x.attr("project", taro_escape(project));
  auto ref = [&](u32 i) { return i == NONE ? string("none") : path(i); };
  x.attr("card", ref(cur)); x.attr("clock", clock); x.attr("random", sha256_hex(std::to_string(rng.s)).substr(0, 16));
  x.attr("mouse", fmt_int(mx) + "," + fmt_int(my)); x.attr("click", fmt_int(cx) + "," + fmt_int(cy)); x.attr("button", button ? "down" : "up"); x.attr("pressed", ref(pressed)); x.attr("hover", ref(hover));
  x.attr("epoch", epoch); x.attr("tool", tool_name(tool)); x.attr("pen", color_text(pen_color) + "," + fmt_int(pen_width) + (pen_filled ? ",filled" : "") + (pen_bg ? ",background" : ""));
  if (dragging) x.attr("drag", fmt_int(drag_x) + "," + fmt_int(drag_y) + "," + fmt_int(last_x) + "," + fmt_int(last_y));
  x.attr("focus", ref(focus)); x.attr("selection", fmt_int(sel_a) + "," + fmt_int(sel_b));
  if (focus != NONE) x.attr("focus_text", sha256_hex(focus_text).substr(0, 16));
  for (u32 h : history) { x.open("history"); x.attr("card", path(h)); x.close(); }
  for (auto& v : vars) { x.open("var"); x.attr("owner", v.owner); x.attr("name", v.name); x.attr("value", taro_escape(v.value)); x.close(); }
  for (u32 s : stacks) dump_obj(*this, x, s);
  x.close(); return x.out;
}

// ---- blob ----
namespace {
struct W { string o; void u(u64 v) { do { u8 b = v & 127; v >>= 7; o += (char)(b | (v ? 128 : 0)); } while (v); } void i(i64 v) { u((u64)v << 1 ^ (u64)(v >> 63)); } void s(const string& t) { u(t.size()); o += t; } void v(const vector<u32>& x) { u(x.size()); for (u32 e : x) u(e); } };
struct R { string_view b; size_t p = 0; bool ok = true;
  u64 u() { u64 v = 0; int k = 0; for (;;) { if (p >= b.size() || k > 63) { ok = false; return 0; } u8 c = (u8)b[p++]; v |= (u64)(c & 127) << k; k += 7; if (!(c & 128)) return v; } }
  i64 i() { u64 v = u(); return (i64)(v >> 1 ^ (0 - (v & 1))); }
  string s() { u64 n = u(); if (n > b.size() - p) { ok = false; return ""; } string r(b.substr(p, n)); p += n; return r; }
  vector<u32> v() { u64 n = u(); vector<u32> r; if (n > b.size()) { ok = false; return r; } while (n--) r.push_back((u32)u()); return r; } };
}
static void put_core(const World& x, W& w) {
  w.s(x.project); w.v(x.stacks); w.u(x.start); w.u(x.home); w.u(x.rng.s); w.u(x.objs.size());
  for (auto& o : x.objs) {
    w.u(o.kind); w.u(o.stack); w.u(o.owner); w.s(o.id); w.s(o.name); w.v(o.parts); w.v(o.cards); w.v(o.bgs);
    w.i(o.rect.l); w.i(o.rect.t); w.i(o.rect.r); w.i(o.rect.b); w.u(o.style);
    w.u(o.visible | o.enabled << 1 | o.hilite << 2 | o.auto_hilite << 3 | o.lock_text << 4 | o.shared << 5 | o.wrap << 6 | o.deleted << 7 | o.palette << 8);
    w.s(o.text); w.s(o.label); w.u(o.card_text.size()); for (auto& t : o.card_text) { w.u(t.first); w.s(t.second); }
    w.u(o.card_scroll.size()); for (auto& t : o.card_scroll) { w.u(t.first); w.i(t.second); }
    w.i(o.scroll); w.i(o.family); w.i(o.fill); w.i(o.color); w.i(o.border); w.i(o.radius); w.i(o.border_width);
    w.u(o.font.font); w.u(TARO_FAULT("world.blob_style") ? 0 : o.font.style); w.u(o.font.size); w.u(o.align); w.i(o.width); w.i(o.height); w.u(o.theme); w.u(TARO_FAULT("image.card_counter") ? 1 : o.next_new);
  }
  w.u(x.layers.size()); for (auto& l : x.layers) { w.u(l.first); w.s(png_encode(l.second)); }
}
static bool get_core(World& x, R& r) {
  x.project = r.s(); x.stacks = r.v(); x.start = (u32)r.u(); x.home = (u32)r.u(); x.rng.s = r.u(); u64 n = r.u();
  x.objs.clear();
  for (u64 k = 0; k < n && r.ok; k++) {
    Obj o; o.kind = (Kind)r.u(); o.stack = (u32)r.u(); o.owner = (u32)r.u(); o.id = r.s(); o.name = r.s(); o.parts = r.v(); o.cards = r.v(); o.bgs = r.v();
    o.rect.l = (int)r.i(); o.rect.t = (int)r.i(); o.rect.r = (int)r.i(); o.rect.b = (int)r.i(); o.style = (u8)r.u();
    u64 f = r.u(); o.visible = f & 1; o.enabled = f >> 1 & 1; o.hilite = f >> 2 & 1; o.auto_hilite = f >> 3 & 1; o.lock_text = f >> 4 & 1; o.shared = f >> 5 & 1; o.wrap = f >> 6 & 1; o.deleted = f >> 7 & 1; o.palette = f >> 8 & 1;
    o.text = r.s(); o.label = r.s(); u64 m = r.u(); while (m-- && r.ok) { u32 c = (u32)r.u(); o.card_text[c] = r.s(); }
    m = r.u(); while (m-- && r.ok) { u32 c = (u32)r.u(); o.card_scroll[c] = r.i(); }
    o.scroll = r.i(); o.family = r.i(); o.fill = r.i(); o.color = r.i(); o.border = r.i(); o.radius = (int)r.i(); o.border_width = (int)r.i();
    o.font.font = (u8)r.u(); o.font.style = (u8)r.u(); o.font.size = (int)r.u(); o.align = (u8)r.u(); o.width = (int)r.i(); o.height = (int)r.i(); o.theme = (u8)r.u(); o.next_new = (u32)r.u();
    x.objs.push_back(std::move(o));
  }
  x.layers.clear();
  for (u64 m = r.u(); m-- && r.ok;) { u32 i = (u32)r.u(); string s = r.s(); Image im; if (!png_decode(s, &im) || !im.alpha) return false; x.layers[i] = im; }
  return r.ok;
}
string World::save_blob() const {
  W w; w.s("TRW1"); put_core(*this, w);
  w.u(pictures.size()); for (auto& p : pictures) { w.u(p.stack); w.s(p.name); Image im = p.im; im.alpha = true; w.s(png_encode(im)); }
  return w.o;
}
bool World::load_blob(string_view b) {
  R r{b}; if (r.s() != "TRW1" || !get_core(*this, r)) return false;
  pictures.clear(); hash_cache.clear();
  for (u64 m = r.u(); m-- && r.ok;) { Picture p; p.stack = (u32)r.u(); p.name = r.s(); string s = r.s(); if (!png_decode(s, &p.im)) return false; pictures.push_back(p); }
  return r.ok && r.p == b.size();
}
string World::save_state() const {
  W w; w.s("TRS2"); put_core(*this, w);
  w.u(cur); w.v(history); w.i(clock); w.i(mx); w.i(my); w.i(cx); w.i(cy); w.u(button); w.u(pressed); w.u(hover); w.u(focus); w.i(sel_a); w.i(sel_b); w.s(TARO_FAULT("image.focus_text") ? "" : focus_text); w.i(epoch);
  w.u(tool); w.i(pen_color); w.i(pen_width); w.u(pen_filled | pen_bg << 1 | dragging << 2); w.i(drag_x); w.i(drag_y); w.i(last_x); w.i(last_y); return w.o;
}
// A forged or outdated image must never leave the world in a shape that running it could not have produced.
static bool consistent(const World& w, const vector<Obj>& was, const vector<u32>& stacks) {
  auto in = [](i64 v, i64 lo, i64 hi) { return v >= lo && v <= hi; };
  auto color = [&](i64 c) { return in(c, -1, 0xFFFFFFFF); };
  size_t n = w.objs.size(), n0 = was.size(); if (n < n0 || w.stacks != stacks || w.start >= n || (w.home != NONE && w.home >= n)) return false;
  auto is = [&](u32 i, Kind k) { return i < n && w.objs[i].kind == k; };
  for (size_t i = 0; i < n; i++) {
    const Obj& o = w.objs[i];
    if (i < n0) { const Obj& a = was[i]; if (o.kind != a.kind || o.stack != a.stack || o.owner != a.owner || o.id != a.id || o.parts != a.parts || o.bgs != a.bgs || o.shared != a.shared) return false; }
    else if (o.kind != K_CARD || !is(o.stack, K_STACK) || !is(o.owner, K_BACKGROUND) || w.objs[o.owner].stack != o.stack || !o.parts.empty() || !o.bgs.empty()) return false;
    if (o.kind == K_STACK) { if (!in(o.width, 1, 8192) || !in(o.height, 1, 8192) || o.theme >= TH_COUNT || o.cards.empty() || o.deleted) return false; vector<char> seen(n, 0); for (u32 c : o.cards) { if (!is(c, K_CARD) || w.objs[c].stack != i || w.objs[c].deleted || seen[c]) return false; seen[c] = 1; } for (size_t c = 0; c < n; c++) if (w.objs[c].kind == K_CARD && w.objs[c].stack == i && !w.objs[c].deleted && !seen[c]) return false; }
    else if (!o.cards.empty() || (o.kind == K_BACKGROUND && o.deleted)) return false;
    if (o.kind >= K_BUTTON) {
      bool gone = w.objs[o.owner].kind == K_CARD && w.objs[o.owner].deleted; if (o.deleted != gone || !style_allowed(o.kind, o.style) || o.font.font >= FONT_COUNT || o.font.style > 7 || !in(o.font.size, 4, 200) || o.align > AL_RIGHT || !in(o.radius, -1, 1000) || !in(o.border_width, -1, 100) || !in(o.family, 0, 99)) return false;
      for (i64 v : {o.rect.l, o.rect.t, o.rect.r, o.rect.b}) if (!in(v, -30000, 30000)) return false;
      if (o.rect.r < o.rect.l || o.rect.b < o.rect.t || !in(o.scroll, 0, 100000000)) return false;
      for (auto& t : o.card_text) if (!is(t.first, K_CARD) || w.objs[t.first].owner != o.owner || !utf8_valid(t.second)) return false;
      for (auto& t : o.card_scroll) if (!is(t.first, K_CARD) || w.objs[t.first].owner != o.owner || !in(t.second, 0, 100000000)) return false;
      if (w.objs[o.owner].kind == K_CARD && (!o.card_text.empty() || !o.card_scroll.empty())) return false;
    }
    if (!color(o.fill) || !color(o.color) || !color(o.border) || !utf8_valid(o.id) || !utf8_valid(o.name) || !utf8_valid(o.text) || !utf8_valid(o.label)) return false;
  }
  for (auto& l : w.layers) if ((!is(l.first, K_CARD) && !is(l.first, K_BACKGROUND)) || l.second.w > 8192 || l.second.h > 8192) return false;
  if (!is(w.cur, K_CARD) || w.objs[w.cur].deleted) return false;
  for (u32 h : w.history) if (!is(h, K_CARD) || w.objs[h].deleted) return false;
  if (w.history.size() > 1000000) return false;
  for (u32 p : {w.pressed, w.hover, w.focus}) if (p != NONE && (p >= n || w.objs[p].kind < K_CARD || w.objs[p].deleted)) return false;
  for (u32 p : {w.pressed, w.hover, w.focus}) if (p != NONE && w.objs[p].kind >= K_BUTTON && w.on_background(p) && p == w.focus && w.bg_of(w.cur) != w.objs[p].owner) return false;
  if (w.focus != NONE && (w.objs[w.focus].kind != K_FIELD || (!w.on_background(w.focus) && w.objs[w.focus].owner != w.cur))) return false;
  if (!in(w.clock, 0, i64(1) << 50) || !in(w.epoch, -63113904000, 252455616000) || !in(w.mx, -100000000, 100000000) || !in(w.my, -100000000, 100000000) || !in(w.cx, -100000000, 100000000) || !in(w.cy, -100000000, 100000000) || !in(w.sel_a, 0, i64(1) << 40) || !in(w.sel_b, 0, i64(1) << 40) || !utf8_valid(w.focus_text)) return false;
  for (i64 v : {w.drag_x, w.drag_y, w.last_x, w.last_y}) if (!in(v, -100000000, 100000000)) return false;
  return w.tool < TOOL_COUNT && in(w.pen_color, 0, 0xFFFFFFFF) && in(w.pen_width, 1, 200);
}
bool World::load_state(string_view b) {
  vector<Obj> was = objs; vector<u32> was_stacks = stacks;
  R r{b}; if (r.s() != "TRS2" || !get_core(*this, r)) return false;
  hash_cache.clear(); cur = (u32)r.u(); history = r.v(); clock = r.i(); mx = r.i(); my = r.i(); cx = r.i(); cy = r.i(); button = r.u() != 0; pressed = (u32)r.u(); hover = (u32)r.u(); focus = (u32)r.u(); sel_a = r.i(); sel_b = r.i(); focus_text = r.s(); epoch = r.i();
  tool = (u8)r.u(); pen_color = r.i(); pen_width = (int)r.i(); u64 f = r.u(); pen_filled = f & 1; pen_bg = f >> 1 & 1; dragging = f >> 2 & 1; drag_x = (int)r.i(); drag_y = (int)r.i(); last_x = (int)r.i(); last_y = (int)r.i();
  return r.ok && r.p == b.size() && consistent(*this, was, was_stacks);
}
u32 World::by_path_any(const string& p) const { for (u32 i = 0; i < objs.size(); i++) if (path(i) == p) return i; return NONE; }
}  // namespace taro

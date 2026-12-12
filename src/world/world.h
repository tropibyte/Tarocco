// The live project: stacks, backgrounds, cards, parts, navigation, input, clock, random state.
// Shared by both engines. Never calls scripts: engines drive it and send messages themselves.
#pragma once
#include <functional>
#include <map>
#include "base/base.h"
#include "base/num.h"
#include "raster/raster.h"
#include "text/text.h"
#include "xml/xml.h"
namespace taro {
enum Kind : u8 { K_STACK, K_BACKGROUND, K_CARD, K_BUTTON, K_FIELD };
enum Style : u8 { ST_TRANSPARENT, ST_OPAQUE, ST_RECTANGLE, ST_ROUNDRECT, ST_SHADOW, ST_CHECKBOX, ST_RADIO, ST_DEFAULT, ST_LINK, ST_SCROLLING, ST_COUNT };
enum Theme : u8 { TH_LIGHT, TH_DARK, TH_CLASSIC, TH_COUNT };
enum Prop : u8 {
#define PROP(id, name, type, kinds, w) P_##id,
#include "world/props.def"
#undef PROP
  P_COUNT
};
struct PropInfo { const char* name; char type; const char* kinds; bool writable; };
extern const PropInfo kProps[P_COUNT];
int prop_find(string_view name);
bool prop_on(int prop, Kind k);
const char* kind_name(Kind k);

constexpr u32 NONE = 0xFFFFFFFF;
constexpr i64 COLOR_AUTO = -1;                    // taken from the theme

struct Obj {
  Kind kind = K_STACK; bool deleted = false;
  u32 stack = NONE, owner = NONE;                 // owner: part -> card/background; card -> background; background -> stack
  string id, name;
  vector<u32> parts, cards, bgs;                  // z-order; stack only: cards, backgrounds
  Rect rect; u8 style = 0;
  bool visible = true, enabled = true, hilite = false, auto_hilite = true, lock_text = false, shared = false, wrap = true, palette = false;   // palette: works while a paint tool is chosen
  string text, label;
  std::map<u32, string> card_text;                // background field, not shared: text per card
  std::map<u32, i64> card_scroll;
  i64 scroll = 0, family = 0;
  i64 fill = COLOR_AUTO, color = COLOR_AUTO, border = COLOR_AUTO;   // 0xAARRGGBB
  int radius = -1, border_width = -1;
  FontSpec font; u8 align = AL_LEFT;
  int width = 0, height = 0; u8 theme = TH_LIGHT; // stack
  u32 next_new = 1;                               // stack: id counter for new cards
};

struct InputArg { char t; i64 i = 0; double f = 0; string s; };   // t: i f b s
struct InputEvent { string kind; i64 x = 0, y = 0, n = 0; string name, text, target; bool shift = false; vector<InputArg> args; int line = 0; };
bool input_parse(string_view xml, const string& file, vector<InputEvent>* out, Diags& d, i64* epoch = nullptr);

struct VarOut { string owner, name, value; };     // script variables and globals, provided by the engine

// Navigation in small steps so that engines can send each message themselves. Plain data only.
struct Nav { u32 from, to; u32 serial; int step; bool back; bool created; u32 del = 0xFFFFFFFF; };   // del: card to delete at the moment of switching

enum Tool : u8 { TOOL_BROWSE, TOOL_PENCIL, TOOL_BRUSH, TOOL_ERASER, TOOL_LINE, TOOL_RECT, TOOL_ROUND, TOOL_OVAL, TOOL_BUCKET, TOOL_COUNT };
enum PaintOp : int { PAINT_LINE, PAINT_RECT, PAINT_ROUND, PAINT_OVAL, PAINT_POLY, PAINT_TEXT, PAINT_FILL, PAINT_CLEAR, PAINT_IMAGE };
i64 point_fixed(double pixels);               // 1/256 pixel; a value out of range when it does not fit
int tool_find(string_view s); const char* tool_name(int t);
struct Picture { u32 stack; string name; Image im; };
struct World {
  vector<Obj> objs; vector<u32> stacks; string project;
  u32 start = NONE, home = NONE;
  // ---- state ----
  u32 cur = NONE; vector<u32> history; i64 clock = 0; Rng rng;
  i64 mx = -1, my = -1, cx = -1, cy = -1; bool button = false;   // from the recorded events only: last position, last press, is the button down
  u32 pressed = NONE, hover = NONE;
  u32 focus = NONE; i64 sel_a = 0, sel_b = 0; string focus_text; // text when focus began
  u32 nav_serial = 0;
  i64 epoch = 0;                                  // virtual date: seconds since 2000-01-01 at clock 0
  // ---- paint ----
  std::map<u32, Image> layers;                    // by card or background
  u8 tool = TOOL_BROWSE; i64 pen_color = 0xFF000000; int pen_width = 2; bool pen_filled = false, pen_bg = false;
  bool dragging = false; int drag_x = 0, drag_y = 0, last_x = 0, last_y = 0;
  vector<Picture> pictures;                       // embedded images; part of the program, not of the state
  i64 paint_cost = 0;                             // budget charge of the last paint operation
  // ---- run control ----
  i64 max_steps = 20000000, max_heap = i64(1) << 30; int max_depth = 900;
  string trace_buf; string out_buf;               // everything / plain print output
  const vector<InputEvent>* input = nullptr; size_t input_pos = 0;
  string err;                                     // message of the last failed call

  // objects and handles. handle 0 = none. low 32 bits: index+1, high 32: card index+1 for background parts.
  static i64 handle(u32 idx, u32 card = NONE) { return (i64)((u64)(idx + 1) | (card == NONE ? 0 : (u64)(card + 1) << 32)); }
  static u32 h_idx(i64 h) { return (u32)((u64)h & 0xFFFFFFFFu) - 1; }
  static u32 h_card(i64 h) { u32 c = (u32)((u64)h >> 32); return c ? c - 1 : NONE; }
  Obj* get(i64 h);                                // null + err when missing or deleted
  u32 bg_of(u32 idx) const;                       // background of a card/background/part, NONE for a stack
  u32 stack_of(u32 idx) const { return objs[idx].kind == K_STACK ? idx : objs[idx].stack; }
  bool on_background(u32 part) const { return objs[objs[part].owner].kind == K_BACKGROUND; }
  string path(u32 idx) const;                     // stack/id
  string describe(u32 idx) const;                 // button "Add" (counter/u2)
  u32 by_path(const string& p) const;

  bool get_str(i64 h, int prop, string* out);
  bool get_int(i64 h, int prop, i64* out);        // ints and bools
  bool get_rect(i64 h, i64 out[4]);
  bool set_str(i64 h, int prop, string_view v);
  bool set_int(i64 h, int prop, i64 v);
  bool set_rect(i64 h, const i64 v[4]);
  string* text_slot(i64 h, bool create);          // field text honouring per-card text
  i64* scroll_slot(i64 h);
  i64 scroll_of(u32 field) const;                 // never creates anything

  // lookup by name. 0 + err when not found.
  i64 find_part(char scope, Kind k, string_view name);          // scope: c current card, g current background, * card then background
  i64 find_part_on(i64 owner, Kind k, string_view name);        // card.field(...)
  i64 find_card(u32 stack, string_view name);
  i64 card_at(u32 stack, i64 index);
  i64 find_background(u32 stack, string_view name);
  i64 find_stack(string_view name);
  u32 cur_stack() const { return objs[cur].stack; }
  i64 current_card() const { return handle(cur); }

  // navigation
  bool nav_begin(Nav* n, i64 to);                 // to: card, background or stack handle
  bool nav_begin_back(Nav* n);
  bool nav_begin_rel(Nav* n, int how);            // 0 next 1 prev 2 first 3 last
  bool nav_next(Nav* n, u32* target, const char** msg);   // next message to send; false when done. Performs the switch.
  i64 new_card();                                 // creates after current; 0 + err on failure
  bool delete_check(i64 card);                    // may this card be deleted?
  void delete_done(u32 card);
  i64 find_text(string_view needle);              // card handle or 0 (not an error)

  // dialogs, trace
  string next_reply(const string& kind, const string& prompt, const vector<string>& options, const string& fallback);
  void print(string_view s);
  void trace(string_view line);

  // editing (engine default for keys) and geometry
  Rect text_rect(u32 field) const;
  Layout field_layout(u32 field);
  void place_caret(u32 field, int x, int y, bool extend);
  void edit_key(const string& key, const string& text, bool shift);
  void show_caret();
  u32 hit(int x, int y) const;                    // topmost visible part on the current card, or the card
  int max_scroll(u32 field);
  vector<u32> visible_parts() const;              // back to front

  // painting
  u32 paint_target() const { return pen_bg ? bg_of(cur) : cur; }
  bool paint(i64 h, int op, const i64* v, size_t n, string_view color, string_view text, string_view font);
  bool paint_pixel(i64 h, i64 x, i64 y, string* out);
  bool choose(string_view tool); bool pen(string_view color, i64 width, bool filled);
  void tool_down(int x, int y); void tool_move(int x, int y); void tool_up(int x, int y);
  void tool_shape(Image& im, int scale) const;    // the shape being dragged
  bool drag(i64 x0, i64 y0, i64 x1, i64 y1);
  const Image* layer_of(u32 obj) const { auto it = layers.find(obj); return it == layers.end() ? nullptr : &it->second; }
  string layer_hash(u32 obj) const;               // "" when nothing is painted
  string today() const; string clock_time() const;
  string dump(const vector<VarOut>& vars) const;  // canonical XML
  string save_blob() const;                       // initial state and pictures, for compiled binaries
  bool load_blob(string_view b);
  string save_state() const;                      // everything that changes while running; pictures belong to the program
  bool load_state(string_view b);
  u32 by_path_any(const string& p) const;         // also finds deleted objects
  // live mode: asks the person instead of the recorded input. Returns false when there is nobody to ask.
  std::function<bool(const string& kind, const string& prompt, const vector<string>& options, string* reply)> live_reply; vector<string> replies_used;
 private:
  mutable std::map<u32, string> hash_cache; Image& layer(u32 obj);
};
bool parse_date(string_view s, i64* epoch);      // 2026-03-14 or 2026-03-14T09:26:53
bool parse_color(string_view s, i64* out);
string color_text(i64 c);
int style_find(string_view s); const char* style_name(int s);
int theme_find(string_view s); const char* theme_name(int t);
const char* font_name(int f);
int align_find(string_view s); const char* align_name(int a);
bool text_style_parse(string_view s, u8* out); string text_style_text(u8 s);
bool style_allowed(Kind k, int style);
}  // namespace taro

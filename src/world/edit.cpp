// Field geometry, hit testing and text editing. All of it is deterministic state.
#include "world/world.h"
#include <algorithm>
namespace taro {
Rect World::text_rect(u32 f) const {
  const Obj& o = objs[f]; Rect r = o.rect; r.l += 6; r.r -= 6; r.t += 4; r.b -= 4;
  if (o.style == ST_SCROLLING) r.r -= 12;
  if (r.r < r.l) r.r = r.l;
  if (r.b < r.t) r.b = r.t;
  return r;
}
Layout World::field_layout(u32 f) {
  const Obj& o = objs[f]; string* t = text_slot(handle(f), false); static const string none;
  return layout_text(t ? *t : none, o.font, text_rect(f).w(), o.wrap, o.align);
}
int World::max_scroll(u32 f) {
  Layout l = field_layout(f); int h = l.height - text_rect(f).h();
  return h > 0 ? h : 0;
}
void World::show_caret() {
  if (focus == NONE) return;
  i64* s = scroll_slot(handle(focus)); if (!s) return;
  Layout l = field_layout(focus); int ln = layout_line_of(l, (size_t)sel_b), top = ln * l.line_h, h = text_rect(focus).h();
  if (*s > std::max(0, l.height - h)) *s = std::max(0, l.height - h);
  if (top + l.line_h > *s + h) *s = top + l.line_h - h;
  if (top < *s) *s = top;
  if (*s < 0) *s = 0;
}
void World::place_caret(u32 f, int x, int y, bool extend) {
  string* t = text_slot(handle(f), false); i64* s = scroll_slot(handle(f)); if (!t || !s) return;
  Rect r = text_rect(f); Layout l = field_layout(f);
  int m = l.height - r.h(), sc = (int)std::min<i64>(*s, m > 0 ? m : 0);   // a scroll past the end shows the end
  sel_b = (i64)layout_hit(l, *t, objs[f].font, x - r.l, y - r.t + sc);
  if (!extend) sel_a = sel_b;
}
static size_t prev_cp(const string& t, size_t i) { if (i == 0) return 0; i--; while (i > 0 && ((u8)t[i] & 0xC0) == 0x80) i--; return i; }
static size_t next_cp(const string& t, size_t i) { if (i >= t.size()) return t.size(); i++; while (i < t.size() && ((u8)t[i] & 0xC0) == 0x80) i++; return i; }
void World::edit_key(const string& key, const string& text, bool shift) {
  if (focus == NONE) return;
  string* t = text_slot(handle(focus), true); if (!t) return;
  auto clampv = [&](i64 v) { return std::max<i64>(0, std::min<i64>(v, (i64)t->size())); };
  sel_a = clampv(sel_a); sel_b = clampv(sel_b);
  i64 lo = std::min(sel_a, sel_b), hi = std::max(sel_a, sel_b);
  auto replace = [&](const string& s) { t->replace((size_t)lo, (size_t)(hi - lo), s); sel_a = sel_b = lo + (i64)s.size(); };
  auto move = [&](i64 p) { sel_b = p; if (!shift) sel_a = p; };
  if (key == "backspace") { if (lo == hi) lo = TARO_FAULT("edit.byte_backspace") ? (lo ? lo - 1 : 0) : (i64)prev_cp(*t, (size_t)lo); replace(""); }
  else if (key == "delete") { if (lo == hi) hi = (i64)next_cp(*t, (size_t)hi); replace(""); }
  else if (key == "left") move(!shift && lo != hi ? lo : (i64)prev_cp(*t, (size_t)sel_b));
  else if (key == "right") move(!shift && lo != hi ? hi : (i64)next_cp(*t, (size_t)sel_b));
  else if (key == "home" || key == "end" || key == "up" || key == "down") {
    Layout l = field_layout(focus); int ln = layout_line_of(l, (size_t)sel_b);
    if (key == "home") move((i64)l.lines[ln].start);
    else if (key == "end") {
      const Line& L = l.lines[ln]; size_t e = L.end;
      if (L.next == L.end && (size_t)ln + 1 < l.lines.size()) e = prev_cp(*t, e);   // wrapped: stay on this line
      move((i64)e);
    }
    else {
      int x = layout_x26(l, *t, objs[focus].font, ln, (size_t)sel_b), to = ln + (key == "up" ? -1 : 1);
      if (to < 0) move(0); else if (to >= (int)l.lines.size()) move((i64)t->size());
      else move((i64)layout_hit(l, *t, objs[focus].font, x >> 6, to * l.line_h));
    }
  }
  else if (key == "select_all") { sel_a = 0; sel_b = (i64)t->size(); }
  else if (!text.empty()) replace(text);
  show_caret();
}
vector<u32> World::visible_parts() const {
  vector<u32> v;
  if (cur == NONE) return v;
  for (u32 own : {objs[cur].owner, cur}) for (u32 p : objs[own].parts) if (objs[p].visible) v.push_back(p);
  return v;
}
u32 World::hit(int x, int y) const {
  auto v = visible_parts();
  if (TARO_FAULT("world.hit_order")) std::reverse(v.begin(), v.end());
  for (size_t k = v.size(); k-- > 0;) if (objs[v[k]].rect.has(x, y)) return v[k];
  return cur;
}

// ---- recorded input ----
static bool parse_i(const string& s, i64* v) { return parse_int(s, v) == ParseNum::Ok && s.find_first_of("_ \t\n") == string::npos; }
bool input_parse(string_view xml, const string& file, vector<InputEvent>* out, Diags& d, i64* epoch) {
  XNode root; if (!xml_parse(xml, file, &root, d)) return false;
  if (root.name != "input") { d.error(root.pos, "I001", "expected <input>, found <" + root.name + ">"); return false; }
  for (auto& a : root.attrs) {
    if (a.name == "date") { i64 e; if (!parse_date(a.value, &e)) { d.error(a.pos, "I013", "date must be like 2026-03-14 or 2026-03-14T09:26:53"); return false; } if (epoch) *epoch = e; continue; }
    if (a.name != "format" || a.value != "1") { d.error(a.pos, "I002", "expected format=\"1\""); return false; }
  }
  if (!root.attr("format")) { d.error(root.pos, "I002", "expected format=\"1\""); return false; }
  struct Spec { const char* kind; const char* req; const char* opt; bool text; };
  static const Spec specs[] = {{"click", "x y", "shift", false}, {"mouse_down", "x y", "shift", false}, {"mouse_up", "x y", "", false}, {"mouse_move", "x y", "", false}, {"wheel", "x y n", "", false},
    {"key", "name", "shift", false}, {"type", "", "", true}, {"tick", "", "n", false}, {"reply", "", "", true}, {"send", "target message", "", false}, {"snap", "name", "", false}, {"tool", "name", "color width filled layer", false}, {"save", "name", "", false}};
  auto has = [](const char* list, const string& w) { string l = string(" ") + list + " "; return l.find(" " + w + " ") != string::npos; };
  static const char* keys = "return tab backspace delete left right up down home end escape select_all";
  for (auto& k : root.kids) {
    const Spec* sp = nullptr; for (auto& s : specs) if (k.name == s.kind) sp = &s;
    if (!sp) { d.error(k.pos, "I003", "unknown input <" + k.name + ">"); continue; }
    InputEvent e; e.kind = k.name; e.line = k.pos.line; e.n = 1; string seen = " ";
    for (auto& a : k.attrs) {
      if (!has(sp->req, a.name) && !has(sp->opt, a.name)) { d.error(a.pos, "I004", "<" + k.name + "> has no attribute '" + a.name + "'"); continue; }
      seen += a.name + " ";
      if (a.name == "x" || a.name == "y" || a.name == "n") {
        i64 v; if (!parse_i(a.value, &v) || v < -100000 || v > 100000 || (k.name == "tick" && v < 1)) { d.error(a.pos, "I005", "'" + a.name + "' must be a whole number in range"); continue; }
        (a.name == "x" ? e.x : a.name == "y" ? e.y : e.n) = v;
      } else if (a.name == "shift") { if (a.value != "true" && a.value != "false") d.error(a.pos, "I006", "shift must be true or false"); e.shift = a.value == "true"; }
      else if (a.name == "color") { i64 c; if (!parse_color(a.value, &c) || c == COLOR_AUTO) d.error(a.pos, "I014", "bad color"); e.text = a.value; }
      else if (a.name == "width") { i64 v; if (!parse_i(a.value, &v) || v < 1 || v > 200) d.error(a.pos, "I014", "width must be 1 to 200"); e.n = v; e.x = 1; }
      else if (a.name == "filled") { if (a.value != "true" && a.value != "false") d.error(a.pos, "I014", "filled must be true or false"); e.y = a.value == "true" ? 2 : 1; }
      else if (a.name == "layer") { if (a.value != "card" && a.value != "background") d.error(a.pos, "I014", "layer must be card or background"); e.target = a.value; }
      else if (a.name == "target") e.target = a.value;
      else e.name = a.value;
    }
    string req = sp->req; size_t i = 0;
    while (i < req.size()) { size_t z = req.find(' ', i); if (z == string::npos) z = req.size(); string w = req.substr(i, z - i); if (seen.find(" " + w + " ") == string::npos) d.error(k.pos, "I007", "<" + k.name + "> needs '" + w + "'"); i = z + 1; }
    if (k.name == "key") {
      if (utf8_count(e.name) == 1 && !e.name.empty() && (u8)e.name[0] >= 0x20) e.text = e.name;
      else if (!has(keys, e.name)) d.error(k.pos, "I008", "unknown key '" + e.name + "'");
    }
    if (k.name == "tool" && tool_find(e.name) < 0) d.error(k.pos, "I014", "unknown tool '" + e.name + "'");
    if (k.name == "snap" || k.name == "save") for (char c : e.name) if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) { d.error(k.pos, "I009", "names use letters, digits, '-' and '_'"); break; }
    if (sp->text) { if (!taro_unescape(k.text, &e.text)) d.error(k.pos, "I010", "bad escape"); }
    else if (k.text.find_first_not_of(" \t\n") != string::npos) d.error(k.pos, "I011", "<" + k.name + "> holds no text");
    for (auto& c : k.kids) {
      if (k.name != "send" || c.name != "arg") { d.error(c.pos, "I003", "unexpected <" + c.name + ">"); continue; }
      InputArg a; auto* t = c.attr("type"); string ty = t ? t->value : "";
      if (c.attrs.size() != 1 || !c.kids.empty()) { d.error(c.pos, "I012", "<arg> needs exactly type="); continue; }
      if (ty == "int") { a.t = 'i'; if (!parse_i(c.text, &a.i)) d.error(c.pos, "I012", "bad int"); }
      else if (ty == "float") { a.t = 'f'; if (!parse_float(c.text, &a.f)) d.error(c.pos, "I012", "bad float"); }
      else if (ty == "bool") { a.t = 'b'; a.i = c.text == "true"; if (c.text != "true" && c.text != "false") d.error(c.pos, "I012", "bad bool"); }
      else if (ty == "str") { a.t = 's'; if (!taro_unescape(c.text, &a.s)) d.error(c.pos, "I012", "bad escape"); }
      else d.error(c.pos, "I012", "arg type must be int, float, bool or str");
      e.args.push_back(a);
    }
    out->push_back(e);
  }
  if (root.text.find_first_not_of(" \t\n") != string::npos) d.error(root.pos, "I011", "<input> holds no text");
  return d.ok();
}
}  // namespace taro

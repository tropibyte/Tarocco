#include "stack/stack.h"
namespace taro {
string dedent(string_view t, vector<int>* removed) {
  vector<string_view> lines; size_t i = 0;
  for (;;) { size_t e = t.find('\n', i); if (e == string_view::npos) { lines.push_back(t.substr(i)); break; } lines.push_back(t.substr(i, e - i)); i = e + 1; }
  auto blank = [](string_view l) { return l.find_first_not_of(" \t") == string_view::npos; };
  string margin; bool have = false;
  for (auto l : lines) {
    if (blank(l)) continue;
    string_view ind = l.substr(0, l.find_first_not_of(" \t"));
    if (!have) { margin = ind; have = true; }
    else { size_t k = 0; while (k < margin.size() && k < ind.size() && margin[k] == ind[k]) k++;
      if (TARO_FAULT("stack.dedent") && k > 2) k--; margin.resize(k); }
  }
  string o; if (removed) removed->clear();
  for (size_t k = 0; k < lines.size(); k++) {
    if (blank(lines[k])) { if (removed) removed->push_back((int)lines[k].size()); }
    else { o += lines[k].substr(margin.size()); if (removed) removed->push_back((int)margin.size()); }
    if (k + 1 < lines.size()) o += '\n';
  }
  return o;
}
namespace {
bool id_ok(const string& s) {
  if (s.empty()) return false;
  for (size_t i = 0; i < s.size(); i++) { char c = s[i]; bool al = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; if (!al && !(i && ((c >= '0' && c <= '9') || c == '-'))) return false; }
  return true;
}
bool num(const string& s, i64* v) { return !s.empty() && s[0] != '+' && s.find_first_of("_ \t\n") == string::npos && parse_int(s, v) == ParseNum::Ok; }

struct Loader {
  Project& p; Diags& d; World& w;
  Loader(Project& pp, Diags& dd) : p(pp), d(dd), w(pp.world) {}
  struct Pending { u32 card; string bg; Pos pos; };
  void err(const Pos& ps, const char* c, const string& m) { d.error(ps, c, m); }
  bool blank(const string& s) { return s.find_first_not_of(" \t\n\r") == string::npos; }
  void no_text(const XNode& n) { if (!blank(n.text)) err(n.text_pos(n.text.find_first_not_of(" \t\n\r")), "S003", "<" + n.name + "> holds no text of its own"); }
  void only_text(const XNode& n) { for (auto& k : n.kids) err(k.pos, "S004", "<" + n.name + "> cannot contain <" + k.name + ">"); }

  bool flag(const XAttr& a, bool* v) { if (a.value == "true") *v = true; else if (a.value == "false") *v = false; else { err(a.pos, "S010", "'" + a.name + "' must be true or false"); return false; } return true; }
  bool integer(const XAttr& a, i64 lo, i64 hi, i64* v) { if (!num(a.value, v) || *v < lo || *v > hi) { err(a.pos, "S011", "'" + a.name + "' must be a whole number from " + fmt_int(lo) + " to " + fmt_int(hi)); return false; } return true; }
  bool color(const XAttr& a, i64* v) { if (!parse_color(a.value, v)) { err(a.pos, "S012", "'" + a.name + "' must be a color: auto, none, a color name, #rgb, #rrggbb or #rrggbbaa"); return false; } return true; }
  bool rect(const XAttr& a, Rect* r) {
    i64 v[4]; size_t i = 0; string s = a.value; int n = 0; bool ok = true;
    while (ok && n < 4) { size_t e = n < 3 ? s.find(',', i) : s.size(); if (e == string::npos) { ok = false; break; } string t = s.substr(i, e - i); ok = num(t, &v[n]) && v[n] >= -30000 && v[n] <= 30000; n++; i = e + 1; }
    if (!ok || n != 4) { err(a.pos, "S013", "'rect' must be left,top,right,bottom"); return false; }
    if (v[2] < v[0] || v[3] < v[1]) { err(a.pos, "S014", "'rect' must have left <= right and top <= bottom"); return false; }
    *r = {(int)v[0], (int)v[1], (int)v[2], (int)v[3]}; return true;
  }
  void script(const XNode& n, u32 obj, const string& file) {
    only_text(n);
    for (auto& s : p.scripts) if (s.obj == obj) { err(n.pos, "S020", "only one <script> is allowed here"); return; }
    const XAttr* src = nullptr;
    for (auto& a : n.attrs) { if (a.name == "src") src = &a; else err(a.pos, "S002", "<script> has no attribute '" + a.name + "'"); }
    Script s; s.obj = obj; string raw;
    if (src) {
      if (!blank(n.text)) { err(n.pos, "S021", "a script is either inline or src=, not both"); return; }
      if (src->value.empty() || src->value[0] == '/' || src->value.find("..") != string::npos) { err(src->pos, "S022", "src must be a file next to the stack, without '..'"); return; }
      string dir = path_dir(file), path = dir.empty() ? src->value : dir + "/" + src->value, t;
      if (!read_file(path, t)) { err(src->pos, "S023", "cannot read script file '" + src->value + "'"); return; }
      size_t bad; if (!utf8_valid(t, &bad)) { err({path, 1, 1}, "S024", "script file is not valid UTF-8"); return; }
      for (size_t i = 0; i < t.size(); i++) { if (t[i] == '\r') { raw += '\n'; if (i + 1 < t.size() && t[i+1] == '\n') i++; } else raw += t[i]; }
      s.file = path; p.files.push_back(path);
      int ln = 1; s.lines.push_back({1, 1}); for (char c : raw) if (c == '\n') s.lines.push_back({++ln, 1});
    } else {
      raw = n.text; s.file = file;
      Pos q = n.text_pos(0); s.lines.push_back({q.line, q.col});
      for (size_t i = 0; i < raw.size(); i++) if (raw[i] == '\n') { Pos z = n.text_pos(i + 1); s.lines.push_back({z.line, z.col}); }
    }
    size_t st = 0;                                    // tabs in indentation
    for (size_t ln = 0; st <= raw.size(); ln++) {
      size_t e = raw.find('\n', st); if (e == string::npos) e = raw.size();
      size_t k = st; while (k < e && (raw[k] == ' ' || raw[k] == '\t')) k++;
      if (k < e) for (size_t j = st; j < k; j++) if (raw[j] == '\t') { err({s.file, s.lines[ln].line, s.lines[ln].col + (int)(j - st)}, "S025", "tabs are not allowed in indentation"); return; }
      st = e + 1;
    }
    vector<int> cut; s.text = dedent(raw, &cut);
    for (size_t i = 0; i < s.lines.size() && i < cut.size(); i++) s.lines[i].col += cut[i];
    if (!blank(raw)) p.scripts.push_back(s);
  }
  std::map<string, Pos> ids;
  bool png(const XNode& n, const string& file, Image* im, string* name) {
    const XAttr* src = nullptr;
    for (auto& a : n.attrs) { if (a.name == "src") src = &a; else if (!(n.name == "image" && a.name == "id")) err(a.pos, "S002", "<" + n.name + "> has no attribute '" + a.name + "'"); }
    only_text(n); no_text(n);
    if (!src || src->value.empty() || src->value[0] == '/' || src->value.find("..") != string::npos) { err(src ? src->pos : n.pos, "S022", "src must be a PNG file next to the stack, without '..'"); return false; }
    string dir = path_dir(file), path = dir.empty() ? src->value : dir + "/" + src->value, data, e;
    if (!read_file(path, data)) { err(src->pos, "S045", "cannot read picture '" + src->value + "'"); return false; }
    if (!png_decode(data, im, &e)) { err(src->pos, "S046", "'" + src->value + "' is not a usable PNG file: " + e); return false; }
    p.files.push_back(path); *name = src->value; return true;
  }
  void paint(const XNode& n, u32 obj, const string& file) {
    Image im; string src; if (!png(n, file, &im, &src)) return;
    if (w.layers.count(obj)) { err(n.pos, "S047", "only one <paint> is allowed here"); return; }
    const Obj& st = w.objs[w.objs[obj].stack]; Image l; l.alpha = true; l.init(st.width, st.height, 0); draw_image(l, {0, 0, l.w, l.h}, 0, 0, im, 1); w.layers[obj] = l; p.assets.push_back({obj, "", src});
  }
  bool take_id(const XNode& n, Obj& o) {
    auto* a = n.attr("id"); if (!a) { err(n.pos, "S005", "<" + n.name + "> needs an id"); return false; }
    if (!id_ok(a->value) && !TARO_FAULT("stack.any_id")) { err(a->pos, "S006", "id must be letters, digits, '_' or '-', and not start with a digit"); return false; }
    auto it = ids.find(a->value); if (it != ids.end()) { err(a->pos, "S007", "id '" + a->value + "' is already used at line " + std::to_string(it->second.line)); return false; }
    ids[a->value] = a->pos; o.id = a->value; return true;
  }
  void part(const XNode& n, u32 owner, u32 stack, const string& file) {
    Obj o; o.kind = n.name == "button" ? K_BUTTON : K_FIELD; o.stack = stack; o.owner = owner;
    o.style = o.kind == K_BUTTON ? ST_ROUNDRECT : ST_RECTANGLE; o.align = o.kind == K_BUTTON ? AL_CENTER : AL_LEFT;
    take_id(n, o);
    bool has_rect = false, has_label = false, has_align = false; i64 v; bool onbg = w.objs[owner].kind == K_BACKGROUND;
    for (auto& a : n.attrs) {
      const string& k = a.name;
      if (k == "id") continue;
      if (k == "name") o.name = a.value;
      else if (k == "rect") { has_rect = true; rect(a, &o.rect); }
      else if (k == "style") { int s = style_find(a.value); if (!style_allowed(o.kind, s)) err(a.pos, "S015", "a " + n.name + " has no style '" + a.value + "'"); else o.style = (u8)s; }
      else if (k == "visible") flag(a, &o.visible);
      else if (k == "fill") color(a, &o.fill); else if (k == "color") color(a, &o.color); else if (k == "border") color(a, &o.border);
      else if (k == "radius") { if (integer(a, 0, 1000, &v)) o.radius = (int)v; }
      else if (k == "border_width") { if (integer(a, 0, 100, &v)) o.border_width = (int)v; }
      else if (k == "font") { int f = font_find(a.value); if (f < 0) err(a.pos, "S016", "font must be one of " + font_list()); else o.font.font = (u8)f; }
      else if (k == "text_size") { if (integer(a, 4, 200, &v)) o.font.size = (int)v; }
      else if (k == "text_style") { if (!text_style_parse(a.value, &o.font.style)) err(a.pos, "S017", "text_style must be plain, or any of bold italic underline"); }
      else if (k == "align") { int z = align_find(a.value); if (z < 0) err(a.pos, "S018", "align must be left, center or right"); else { o.align = (u8)z; has_align = true; } }
      else if (o.kind == K_BUTTON && k == "label") { o.label = a.value; has_label = true; }
      else if (o.kind == K_BUTTON && k == "enabled") flag(a, &o.enabled);
      else if (o.kind == K_BUTTON && k == "hilite") flag(a, &o.hilite);
      else if (o.kind == K_BUTTON && k == "auto_hilite") flag(a, &o.auto_hilite);
      else if (o.kind == K_BUTTON && k == "palette") flag(a, &o.palette);
      else if (o.kind == K_BUTTON && k == "family") { if (integer(a, 0, 99, &v)) o.family = v; }
      else if (o.kind == K_FIELD && k == "lock_text") flag(a, &o.lock_text);
      else if (o.kind == K_FIELD && k == "wrap") flag(a, &o.wrap);
      else if (o.kind == K_FIELD && k == "shared") { flag(a, &o.shared); if (!onbg) err(a.pos, "S019", "'shared' only applies to background fields"); }
      else err(a.pos, "S002", "<" + n.name + "> has no attribute '" + k + "'");
    }
    if (!has_rect) err(n.pos, "S026", "<" + n.name + "> needs a rect");
    if (!has_label && o.kind == K_BUTTON) o.label = o.name;
    if (!has_align && (o.style == ST_CHECKBOX || o.style == ST_RADIO)) o.align = AL_LEFT;
    no_text(n);
    u32 idx = (u32)w.objs.size(); bool seen_text = false;
    w.objs.push_back(o); w.objs[owner].parts.push_back(idx);
    for (auto& k : n.kids) {
      if (k.name == "script") script(k, idx, file);
      else if (k.name == "text" && o.kind == K_FIELD) {
        for (auto& a : k.attrs) err(a.pos, "S002", "<text> has no attribute '" + a.name + "'");
        only_text(k);
        if (seen_text) err(k.pos, "S008", "only one <text> is allowed here");
        if (onbg && !o.shared) err(k.pos, "S027", "a background field that is not shared takes its text from <fieldtext> in each card");
        seen_text = true; w.objs[idx].text = k.text;
      } else err(k.pos, "S004", "<" + n.name + "> cannot contain <" + k.name + ">");
    }
  }
  bool stack(const XNode& root, const string& file, u32* out) {
    ids.clear();
    if (root.name != "stack") { err(root.pos, "S001", "expected <stack>, found <" + root.name + ">"); return false; }
    u32 si = (u32)w.objs.size(); { Obj o; o.kind = K_STACK; o.width = 800; o.height = 600; w.objs.push_back(o); }
    bool fmt = false; i64 v; bool home = false;
    for (auto& a : root.attrs) {
      Obj& o = w.objs[si];
      if (a.name == "format") { fmt = true; if (a.value != "1") err(a.pos, "S009", "only format 1 is supported"); }
      else if (a.name == "name") {
        o.name = a.value; bool ok = !a.value.empty() && a.value != "global"; for (char c : a.value) if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '_' || c == '-')) ok = false;
        if (!ok) err(a.pos, "S028", "a stack name uses letters, digits, spaces, '-' and '_'");
        for (u32 s : w.stacks) if (w.objs[s].name == o.name) err(a.pos, "S029", "two stacks are named '" + o.name + "'");
        o.id = o.name;
      }
      else if (a.name == "width") { if (integer(a, 1, 8192, &v)) o.width = (int)v; }
      else if (a.name == "height") { if (integer(a, 1, 8192, &v)) o.height = (int)v; }
      else if (a.name == "theme") { int t = theme_find(a.value); if (t < 0) err(a.pos, "S030", "theme must be light, dark or classic"); else o.theme = (u8)t; }
      else if (a.name == "fill") color(a, &o.fill);
      else if (a.name == "home") flag(a, &home);
      else err(a.pos, "S002", "<stack> has no attribute '" + a.name + "'");
    }
    if (!fmt) err(root.pos, "S009", "<stack> needs format=\"1\"");
    if (w.objs[si].name.empty()) err(root.pos, "S028", "<stack> needs a name");
    if (home) { if (w.home != NONE) err(root.pos, "S031", "only one stack may be home"); w.home = si; }
    w.stacks.push_back(si);
    no_text(root);
    std::map<string, u32> bgs;
    for (auto& k : root.kids) {
      if (k.name != "background") continue;
      u32 bi = (u32)w.objs.size(); { Obj o; o.kind = K_BACKGROUND; o.stack = si; o.owner = si; take_id(k, o);
        for (auto& a : k.attrs) { if (a.name == "id") continue; if (a.name == "name") o.name = a.value; else if (a.name == "fill") color(a, &o.fill); else err(a.pos, "S002", "<background> has no attribute '" + a.name + "'"); }
        bgs[o.id] = bi; w.objs.push_back(o); w.objs[si].bgs.push_back(bi); }
      no_text(k);
      for (auto& c : k.kids) { if (c.name == "script") script(c, bi, file); else if (c.name == "paint") paint(c, bi, file); else if (c.name == "button" || c.name == "field") part(c, bi, si, file); else err(c.pos, "S004", "<background> cannot contain <" + c.name + ">"); }
    }
    for (auto& k : root.kids) {
      if (k.name == "background") continue;
      if (k.name == "script") { script(k, si, file); continue; }
      if (k.name == "image") { Obj t; Picture q; string src; if (take_id(k, t) && png(k, file, &q.im, &src)) { q.stack = si; q.name = t.id; q.im.alpha = true; w.pictures.push_back(q); p.assets.push_back({si, t.id, src}); } continue; }
      if (k.name != "card") { err(k.pos, "S004", "<stack> cannot contain <" + k.name + ">"); continue; }
      u32 ci = (u32)w.objs.size(); bool okbg = false; { Obj o; o.kind = K_CARD; o.stack = si; take_id(k, o);
        for (auto& a : k.attrs) {
          if (a.name == "id") continue;
          if (a.name == "name") o.name = a.value; else if (a.name == "fill") color(a, &o.fill);
          else if (a.name == "background") { auto it = bgs.find(a.value); okbg = true; if (it == bgs.end()) { err(a.pos, "S032", "there is no background with id '" + a.value + "'"); o.owner = si; } else o.owner = it->second; }
          else err(a.pos, "S002", "<card> has no attribute '" + a.name + "'");
        }
        if (!okbg) { err(k.pos, "S032", "<card> needs a background"); o.owner = si; }
        w.objs.push_back(o); w.objs[si].cards.push_back(ci); }
      no_text(k);
      for (auto& c : k.kids) {
        if (c.name == "script") script(c, ci, file);
        else if (c.name == "paint") paint(c, ci, file);
        else if (c.name == "button" || c.name == "field") part(c, ci, si, file);
        else if (c.name == "fieldtext") {
          only_text(c); auto* f = c.attr("field");
          for (auto& a : c.attrs) if (a.name != "field") err(a.pos, "S002", "<fieldtext> has no attribute '" + a.name + "'");
          if (!f) { err(c.pos, "S033", "<fieldtext> needs field="); continue; }
          u32 fi = NONE; for (u32 q : w.objs[w.objs[ci].owner].parts) if (w.objs[q].kind == K_FIELD && w.objs[q].id == f->value) fi = q;
          if (fi == NONE) { err(f->pos, "S034", "this card's background has no field with id '" + f->value + "'"); continue; }
          if (w.objs[fi].shared) { err(f->pos, "S035", "field '" + f->value + "' is shared; its text belongs in the background"); continue; }
          if (w.objs[fi].card_text.count(ci)) { err(f->pos, "S036", "text for field '" + f->value + "' is given twice"); continue; }
          w.objs[fi].card_text[ci] = c.text;
        } else err(c.pos, "S004", "<card> cannot contain <" + c.name + ">");
      }
    }
    if (w.objs[si].cards.empty()) err(root.pos, "S037", "a stack needs at least one card");
    *out = si; return true;
  }
};
}  // namespace

string Project::hash() const { string s = world.save_blob(); for (auto& c : scripts) s += world.path(c.obj) + "\n" + c.text + "\n"; return sha256_hex(s); }
bool project_load(const string& path, Project* p, Diags& d) {
  string src; if (!read_file(path, src)) { d.error({path, 1, 1}, "S040", "cannot read the file"); return false; }
  XNode root; if (!xml_parse(src, path, &root, d)) return false;
  p->files.push_back(path);
  Loader L(*p, d); World& w = p->world; u32 si;
  if (root.name != "project") {
    if (!L.stack(root, path, &si)) return false;
    w.project = w.objs[si].name; w.start = si;
    return d.ok();
  }
  string start; Pos start_pos; bool fmt = false;
  for (auto& a : root.attrs) {
    if (a.name == "format") { fmt = true; if (a.value != "1") d.error(a.pos, "S009", "only format 1 is supported"); }
    else if (a.name == "name") w.project = a.value;
    else if (a.name == "start") { start = a.value; start_pos = a.pos; }
    else d.error(a.pos, "S002", "<project> has no attribute '" + a.name + "'");
  }
  if (!fmt) d.error(root.pos, "S009", "<project> needs format=\"1\"");
  if (w.project.empty()) d.error(root.pos, "S041", "<project> needs a name");
  L.no_text(root);
  for (auto& k : root.kids) {
    auto* a = k.attr("src");
    if (k.name != "stack" || !a || k.attrs.size() != 1 || !k.kids.empty()) { d.error(k.pos, "S042", "<project> contains only <stack src=\"file\"/>"); continue; }
    if (a->value.empty() || a->value[0] == '/' || a->value.find("..") != string::npos) { d.error(a->pos, "S022", "src must be a file next to the project, without '..'"); continue; }
    string dir = path_dir(path), f = dir.empty() ? a->value : dir + "/" + a->value, t; XNode r;
    if (!read_file(f, t)) { d.error(a->pos, "S040", "cannot read '" + a->value + "'"); continue; }
    p->files.push_back(f);
    if (xml_parse(t, f, &r, d)) L.stack(r, f, &si);
  }
  if (w.stacks.empty()) { d.error(root.pos, "S043", "<project> needs at least one stack"); return false; }
  w.start = w.stacks[0];
  if (!start.empty()) { w.start = NONE; for (u32 s : w.stacks) if (w.objs[s].name == start) w.start = s; if (w.start == NONE) d.error(start_pos, "S044", "there is no stack named '" + start + "'"); }
  return d.ok();
}

// ---- canonical stack XML ----
static void w_part(const Project& p, XWriter& x, u32 i) {
  const World& w = p.world; const Obj& o = w.objs[i]; bool btn = o.kind == K_BUTTON;
  x.open(kind_name(o.kind)); x.attr("id", o.id);
  if (!o.name.empty()) x.attr("name", o.name);
  x.attr("rect", fmt_int(o.rect.l) + "," + fmt_int(o.rect.t) + "," + fmt_int(o.rect.r) + "," + fmt_int(o.rect.b));
  x.attr("style", style_name(o.style));
  if (btn && o.label != o.name) x.attr("label", o.label);
  if (!o.visible) x.attr("visible", "false");
  if (btn) { if (!o.enabled) x.attr("enabled", "false"); if (o.hilite) x.attr("hilite", "true"); if (!o.auto_hilite) x.attr("auto_hilite", "false"); if (o.palette) x.attr("palette", "true"); if (o.family) x.attr("family", o.family); }
  else { if (o.lock_text) x.attr("lock_text", "true"); if (!o.wrap) x.attr("wrap", "false"); if (o.shared) x.attr("shared", "true"); }
  if (o.fill != COLOR_AUTO) x.attr("fill", color_text(o.fill));
  if (o.color != COLOR_AUTO) x.attr("color", color_text(o.color));
  if (o.border != COLOR_AUTO) x.attr("border", color_text(o.border));
  if (o.radius >= 0) x.attr("radius", (i64)o.radius);
  if (o.border_width >= 0) x.attr("border_width", (i64)o.border_width);
  if (o.font.font != FONT_SANS) x.attr("font", font_name(o.font.font));
  if (o.font.size != 16) x.attr("text_size", (i64)o.font.size);
  if (o.font.style) x.attr("text_style", text_style_text(o.font.style));
  x.attr("align", align_name(o.align));
  if (!btn && !o.text.empty()) { x.open("text"); x.text(o.text); x.close(); }
  for (auto& s : p.scripts) if (s.obj == i) { x.open("script"); x.text(s.text); x.close(); }
  x.close();
}
string stack_canonical(const Project& p, u32 si) {
  const World& w = p.world; const Obj& s = w.objs[si]; XWriter x;
  auto scr = [&](u32 i) { for (auto& c : p.scripts) if (c.obj == i) { x.open("script"); x.text(c.text); x.close(); } };
  x.open("stack"); x.attr("format", "1"); x.attr("name", s.name); x.attr("width", (i64)s.width); x.attr("height", (i64)s.height); x.attr("theme", theme_name(s.theme));
  if (s.fill != COLOR_AUTO) x.attr("fill", color_text(s.fill));
  if (w.home == si) x.attr("home", "true");
  scr(si);
  for (auto& a : p.assets) if (a.obj == si) { x.open("image"); x.attr("id", a.name); x.attr("src", a.src); x.close(); }
  for (u32 b : s.bgs) {
    x.open("background"); x.attr("id", w.objs[b].id); if (!w.objs[b].name.empty()) x.attr("name", w.objs[b].name); if (w.objs[b].fill != COLOR_AUTO) x.attr("fill", color_text(w.objs[b].fill));
    scr(b); for (auto& a : p.assets) if (a.obj == b) { x.open("paint"); x.attr("src", a.src); x.close(); }
    for (u32 q : w.objs[b].parts) w_part(p, x, q);
    x.close();
  }
  for (u32 c : s.cards) {
    x.open("card"); x.attr("id", w.objs[c].id); if (!w.objs[c].name.empty()) x.attr("name", w.objs[c].name); x.attr("background", w.objs[w.objs[c].owner].id); if (w.objs[c].fill != COLOR_AUTO) x.attr("fill", color_text(w.objs[c].fill));
    scr(c);
    for (auto& a : p.assets) if (a.obj == c) { x.open("paint"); x.attr("src", a.src); x.close(); }
    for (u32 q : w.objs[w.objs[c].owner].parts) { auto it = w.objs[q].card_text.find(c); if (it != w.objs[q].card_text.end()) { x.open("fieldtext"); x.attr("field", w.objs[q].id); x.text(it->second); x.close(); } }
    for (u32 q : w.objs[c].parts) w_part(p, x, q);
    x.close();
  }
  x.close(); return x.out;
}
}  // namespace taro

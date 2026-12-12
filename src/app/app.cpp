#include "app/app.h"
#include <cstdio>
#include <cstring>
#include "render/render.h"
namespace taro {
namespace {
const vector<InputArg> kNoArgs;
struct Loop {
  World& w; Engine& e; const AppOptions& o; int* fails; bool stop = false;
  Sent send(u32 t, const char* m, const vector<InputArg>& a = kNoArgs) {
    if (stop) return {};
    Sent s = e.send(t, m, a); if (s.error && !TARO_FAULT("app.go_on_after_error")) stop = true;
    return s;
  }
  bool nav(Nav n) {
    u32 t; const char* m;
    while (!stop && w.nav_next(&n, &t, &m)) send(t, m);
    return !stop;
  }
  void set_focus(u32 f) {
    if (w.focus == f) return;
    if (w.focus != NONE) {
      u32 old = w.focus; bool ch = false; if (string* t = w.text_slot(World::handle(old), false)) ch = *t != w.focus_text;
      w.focus = NONE; w.sel_a = w.sel_b = 0;
      send(old, ch ? "close_field" : "exit_field"); if (stop) return;
    }
    if (f == NONE || w.objs[f].deleted || w.focus != NONE) return;
    string* t = w.text_slot(World::handle(f), false); if (!t) return;
    w.focus = f; w.focus_text = *t; w.sel_a = w.sel_b = (i64)t->size();
    send(f, "open_field");
  }
  bool is_part(u32 x) const { return w.objs[x].kind == K_BUTTON || w.objs[x].kind == K_FIELD; }
  void set_mouse(i64 x, i64 y) {
    w.mx = x; w.my = y; u32 h = w.hit((int)x, (int)y); set_hover(is_part(h) ? h : NONE);
  }
  void set_hover(u32 h) {
    if (h == w.hover) return;
    u32 old = w.hover; w.hover = h;
    if (old != NONE && !w.objs[old].deleted && !TARO_FAULT("app.no_leave")) send(old, "mouse_leave");
    if (h != NONE && w.hover == h) send(h, "mouse_enter");
  }
  void mouse_down(const InputEvent& ev) {
    set_mouse(ev.x, ev.y); if (stop) return;
    u32 h = w.hit((int)ev.x, (int)ev.y); const Obj& ob = w.objs[h];
    w.pressed = NONE;
    if (ob.kind == K_FIELD && !ob.lock_text) {
      bool same = w.focus == h;
      if (!same) set_focus(h);
      if (stop || w.focus != h) return;
      w.place_caret(h, (int)ev.x, (int)ev.y, same && ev.shift); return;
    }
    if (w.focus != NONE) { set_focus(NONE); if (stop) return; h = w.hit((int)ev.x, (int)ev.y); }
    if (w.objs[h].kind == K_BUTTON && !w.objs[h].enabled) return;
    w.pressed = h; send(h, "mouse_down");
  }
  void mouse_up(const InputEvent& ev) {
    w.button = false; set_mouse(ev.x, ev.y); if (stop) return;
    u32 p = w.pressed; w.pressed = NONE; if (p == NONE) return;
    if (w.hit((int)ev.x, (int)ev.y) != p) return;
    Obj& ob = w.objs[p];
    if (ob.kind == K_BUTTON && ob.auto_hilite) {
      if (ob.style == ST_CHECKBOX) ob.hilite = !ob.hilite;
      else if (ob.style == ST_RADIO) { if (ob.family) for (u32 q : w.objs[ob.owner].parts) if (w.objs[q].kind == K_BUTTON && w.objs[q].style == ST_RADIO && w.objs[q].family == ob.family) w.objs[q].hilite = false; w.objs[p].hilite = true; }
    }
    send(p, "mouse_up");
  }
  void key(const string& name, const string& text, bool shift) {
    u32 t = w.focus != NONE ? w.focus : w.cur; Nav n;
    if (name == "return") { if (send(t, "return_key").engine && !stop && w.focus == t) w.edit_key("text", "\n", false); return; }
    if (name == "tab") { if (send(t, "tab_key").engine && !stop) next_field(shift); return; }
    InputArg a; a.t = 's'; a.s = name;
    Sent s = send(t, "key_down", {a}); if (!s.engine || stop) return;
    if (w.focus != NONE) { if (w.focus == t) w.edit_key(text.empty() ? name : "text", text, shift); return; }
    int how = name == "right" ? 0 : name == "left" ? 1 : name == "home" ? 2 : name == "end" ? 3 : -1;
    if (how >= 0 && w.nav_begin_rel(&n, how)) nav(n);
  }
  void next_field(bool back) {
    vector<u32> fs; for (u32 p : w.visible_parts()) if (w.objs[p].kind == K_FIELD && !w.objs[p].lock_text) fs.push_back(p);
    if (fs.empty()) return;
    size_t i = fs.size(); for (size_t k = 0; k < fs.size(); k++) if (fs[k] == w.focus) i = k;
    u32 to = i == fs.size() ? (back ? fs.back() : fs[0]) : fs[(i + (back ? fs.size() - 1 : 1)) % fs.size()];
    set_focus(to); if (!stop && w.focus == to) { w.sel_a = 0; if (string* t = w.text_slot(World::handle(to), false)) w.sel_b = (i64)t->size(); }
  }
  void event(const InputEvent& ev) {
    const string& k = ev.kind;
    bool down = k == "click" || k == "mouse_down", up = k == "click" || k == "mouse_up", mouse = down || up || k == "mouse_move";
    if (mouse || k == "wheel") { w.mx = ev.x; w.my = ev.y; }      // what mouse_loc() and click_loc() report: the event being handled, never a live pointer
    if (down) { w.cx = ev.x; w.cy = ev.y; w.button = true; }
    else if (up) w.button = false;
    if (mouse && w.tool != TOOL_BROWSE && w.pressed == NONE) {     // painting: no messages, except for palette buttons
      int x = (int)ev.x, y = (int)ev.y; u32 h = w.hit(x, y); bool pal = w.objs[h].palette && !w.dragging;
      if (!pal || !down) {
        if (down) w.tool_down(x, y);
        if (k == "mouse_move") { w.tool_move(x, y); if (!w.dragging) { if (w.hover != NONE && !w.objs[w.hover].palette) w.hover = NONE; set_hover(pal ? h : NONE); } }
        if (up) w.tool_up(x, y);
        if (up) w.button = false;
        return;
      }
    }
    if (k == "tool") { w.choose(ev.name); if (!ev.text.empty()) { i64 c; parse_color(ev.text, &c); w.pen_color = c; } if (ev.x) w.pen_width = (int)ev.n; if (ev.y) w.pen_filled = ev.y == 2; if (!ev.target.empty()) w.pen_bg = ev.target == "background"; }
    else if (k == "click") { mouse_down(ev); if (!stop) mouse_up(ev); w.button = false; }
    else if (k == "mouse_down") mouse_down(ev);
    else if (k == "mouse_up") mouse_up(ev);
    else if (k == "mouse_move") { set_mouse(ev.x, ev.y); if (!stop && w.hover != NONE) send(w.hover, "mouse_within"); }
    else if (k == "wheel") { u32 h = w.hit((int)ev.x, (int)ev.y); if (w.objs[h].kind == K_FIELD) if (i64* s = w.scroll_slot(World::handle(h))) { i64 m = w.max_scroll(h), v = (*s > m ? m : *s) + ev.n; *s = v < 0 ? 0 : v > m ? m : v; } }
    else if (k == "key") key(ev.name, ev.text, ev.shift);
    else if (k == "type") { for (size_t i = 0; i < ev.text.size() && !stop;) { int n; u32 c = utf8_decode(ev.text.data() + i, &n); string s = ev.text.substr(i, n); if (c == '\n') key("return", "", false); else if (c == '\t') key("tab", "", false); else key(s, s, false); i += n; } }
    else if (k == "tick") { for (i64 i = 0; i < ev.n && !stop; i++) { w.clock++; if (w.pressed != NONE) send(w.pressed, "mouse_still_down"); if (!stop) send(w.cur, "idle"); } }
    else if (k == "reply") w.trace("? unused reply");
    else if (k == "send") { u32 t = w.by_path(ev.target); if (t == NONE) { w.trace("! no object " + ev.target); (*fails)++; } else send(t, ev.name.c_str(), ev.args); }
    else if (k == "save") { if (o.images.empty()) w.trace("# save " + ev.name); else { string d = image_save(w, e); w.trace("# save " + ev.name); if (!write_file(o.images + "/" + ev.name + ".taroimage", d)) { w.trace("! cannot write image " + ev.name); (*fails)++; } } }
    else if (k == "snap") {
      const Obj& st = w.objs[w.cur_stack()]; if ((i64)st.width * st.height * o.scale * o.scale > 64000000) { w.trace("! frame " + ev.name + " is too large"); (*fails)++; return; }
      Image im = render_card(w, o.scale); string px((const char*)im.px.data(), im.px.size() * 4);
      w.trace("# snap " + ev.name + " " + std::to_string(im.w) + "x" + std::to_string(im.h) + " " + sha256_hex(px).substr(0, 16));
      if (!o.frames.empty()) { string png = png_encode(im); if (!write_file(o.frames + "/" + ev.name + ".png", png)) { w.trace("! cannot write frame " + ev.name); (*fails)++; } }
    }
  }
};
string show(const InputEvent& e) {
  string s = e.kind;
  if (e.kind == "click" || e.kind == "mouse_down" || e.kind == "mouse_up" || e.kind == "mouse_move" || e.kind == "wheel") s += " " + fmt_int(e.x) + "," + fmt_int(e.y);
  if (e.kind == "tick" || e.kind == "wheel") s += " " + fmt_int(e.n);
  if (e.kind == "send") s += " " + e.target + " " + e.name;
  else if (!e.name.empty()) s += " " + e.name;
  return s;
}
}  // namespace

string error_lines(const string& type, const string& msg, const string& file, int line, const string& func) {
  string m; for (char c : taro_escape(msg)) { if (c == '\n') m += "\\u{a}"; else m += c; }
  return "! " + type + (m.empty() ? "" : ": " + m) + "\n!   at " + path_base(file) + ":" + std::to_string(line) + " in " + func;
}
// ---- images ----
static void put(string& o, string_view s) { for (int k = 0; k < 8; k++) o += (char)(s.size() >> (8 * k)); o += s; }
string image_save(World& w, Engine& e) {
  string o = "TAROIMG2"; put(o, e.program_hash()); put(o, w.save_state()); auto vs = e.vars(); put(o, std::to_string(vs.size()));
  for (auto& v : vs) { put(o, v.owner); put(o, v.name); put(o, v.value); }
  return o + sha256_hex(o);
}
bool image_load(string_view d, World& w, Engine& e, string* err) {
  auto bad = [&](const char* m) { *err = m; return false; };
  if (d.substr(0, 7) != "TAROIMG") return bad("this is not a saved image");
  if (d.size() < 80 || d.substr(d.size() - 64) != sha256_hex(d.substr(0, d.size() - 64))) { if (!TARO_FAULT("image.no_checksum")) return bad("the image is damaged"); }
  if (d[7] != '2') return bad("this image was saved in a different format");
  d.remove_suffix(64); size_t p = 8; bool ok = true;
  auto get = [&]() -> string { u64 n = 0; if (p + 8 > d.size()) { ok = false; return ""; } for (int k = 7; k >= 0; k--) n = n << 8 | (u8)d[p + k]; p += 8; if (n > d.size() - p) { ok = false; return ""; } string s(d.substr(p, n)); p += n; return s; };
  string hash = get(), state = get(), cnt = get(); i64 n = 0;
  if (!ok || parse_int(cnt, &n) != ParseNum::Ok || n < 0) return bad("the image is damaged");
  if (hash != e.program_hash()) return bad("this image belongs to a different program");
  vector<VarOut> vs; for (i64 i = 0; i < n && ok; i++) { VarOut v; v.owner = get(); v.name = get(); v.value = get(); if (!utf8_valid(v.value)) ok = false; vs.push_back(v); }
  if (!ok || p != d.size()) return bad("the image is damaged");
  vector<Picture> pics = w.pictures; if (!w.load_state(state)) return bad("the image is damaged");
  w.pictures = pics; return e.restore(vs, err);
}
// ---- recording and live mode ----
string event_xml(const InputEvent& e) {
  XWriter x; x.open(e.kind); const string& k = e.kind; bool xy = k == "click" || k == "mouse_down" || k == "mouse_up" || k == "mouse_move" || k == "wheel";
  if (xy) { x.attr("x", e.x); x.attr("y", e.y); }
  if (k == "wheel" || k == "tick") x.attr("n", e.n);
  if (k == "send") { x.attr("target", e.target); x.attr("message", e.name); }
  else if (!e.name.empty()) x.attr("name", e.name);
  if (k == "tool") { if (!e.text.empty()) x.attr("color", e.text); if (e.x) x.attr("width", e.n); if (e.y) x.attr("filled", e.y == 2 ? "true" : "false"); if (!e.target.empty()) x.attr("layer", e.target); }
  if (e.shift) x.attr("shift", "true");
  if (k == "type" || k == "reply") x.text(taro_escape(e.text));
  for (auto& a : e.args) { x.open("arg"); x.attr("type", a.t == 'i' ? "int" : a.t == 'f' ? "float" : a.t == 'b' ? "bool" : "str"); x.text(a.t == 'i' ? fmt_int(a.i) : a.t == 'f' ? float_repr(a.f) : a.t == 'b' ? (a.i ? "true" : "false") : taro_escape(a.s)); x.close(); }
  x.close(); return x.out;
}
static bool read_line(string* l) { l->clear(); int c; while ((c = fgetc(stdin)) != EOF) { if (c == '\n') return true; *l += (char)c; if (l->size() > 1 << 20) return false; } return !l->empty(); }
static void say(const string& s) { fwrite(s.data(), 1, s.size(), stdout); fputc('\n', stdout); }
static string one_line(string_view s) { string o; for (char c : taro_escape(s)) { if (c == '\n') o += "\\u{a}"; else if (c == '\t') o += "\\u{9}"; else o += c; } return o; }
static void show_frame(World& w, const AppOptions& o, vector<u32>* last) {
  const Obj& st = w.objs[w.cur_stack()]; if ((i64)st.width * st.height * o.scale * o.scale > 64000000) { say("NOTE the card is too large to show"); return; }
  Image im = render_card(w, o.scale); if (im.px == *last) return;
  string px(im.px.size() * 3, '\0'); size_t k = 0; for (u32 p : im.px) { px[k++] = (char)(p >> 16); px[k++] = (char)(p >> 8); px[k++] = (char)p; }
  last->swap(im.px); say("FRAME " + fmt_int(im.w) + " " + fmt_int(im.h)); fwrite(px.data(), 1, px.size(), stdout);
}
void run_events(World& w, Engine& e, const vector<InputEvent>& ev, const AppOptions& o, int* fails) {
  bool watched = !o.live || !o.trace.empty() || !o.state_dir.empty();      // a person at the window needs no hash of the state after every event, nor an endless trace
  auto finish = [&](size_t n) {
    if (!watched && !o.save_each) return;
    string d = w.dump(e.vars());
    w.trace("= " + sha256_hex(d).substr(0, 32));
    if (!o.state_dir.empty()) write_file(o.state_dir + "/" + std::to_string(n) + ".xml", d);
    if (o.save_each && !o.images.empty()) write_file(o.images + "/" + std::to_string(n) + ".taroimage", image_save(w, e));
  };
  string rec, start_date = w.today() + "T" + w.clock_time();
  vector<u32> last; bool editing = false;
  auto replies = [&] { for (auto& t : w.replies_used) { InputEvent q; q.kind = "reply"; q.text = t; if (!o.record.empty()) rec += event_xml(q); } w.replies_used.clear(); };
  auto notes = [&](size_t from) { if (!o.live) return; size_t i = from; while (i < w.trace_buf.size()) { size_t z = w.trace_buf.find('\n', i); string l = w.trace_buf.substr(i, z - i); if (l[0] == '>' || l[0] == '!' || l[0] == '*') say("NOTE " + l); i = z + 1; } show_frame(w, o, &last); if ((w.focus != NONE) != editing) { editing = !editing; say(editing ? "FOCUS 1" : "FOCUS 0"); } say("READY"); fflush(stdout); };
  w.input = &ev; w.input_pos = 0;
  size_t mark = 0;
  if (!o.load.empty()) w.trace("@0 resume");
  else { w.trace("@0 start"); w.cur = w.objs[w.start].cards[0]; Loop l{w, e, o, fails}; e.begin_event(); if (e.start()) { Nav n{NONE, w.cur, ++w.nav_serial, 0, false, false}; l.nav(n); } else (*fails)++; if (l.stop) (*fails)++; }
  finish(0); replies(); notes(mark);
  size_t n = 1;
  for (;;) {
    InputEvent x; 
    if (w.input_pos < ev.size()) x = ev[w.input_pos++];
    else if (o.live) {
      string l; if (!read_line(&l) || l == "quit") break;
      vector<InputEvent> one; Diags d; if (!input_parse("<input format=\"1\">" + l + "</input>", "live", &one, d) || one.size() != 1) { say("NOTE bad event " + one_line(l)); say("READY"); fflush(stdout); continue; }
      x = one[0];
    } else break;
    if (!watched) { w.trace_buf.clear(); w.out_buf.clear(); }
    mark = w.trace_buf.size(); if (!o.record.empty()) rec += event_xml(x);
    w.trace("@" + std::to_string(n) + " " + show(x));
    Loop l{w, e, o, fails}; e.begin_event(); l.event(x); if (l.stop) (*fails)++;
    finish(n++); replies(); notes(mark);
  }
  if (!o.record.empty() && !write_file(o.record, "<input format=\"1\"" + (o.load.empty() || o.dated ? " date=\"" + start_date + "\"" : string()) + ">\n" + rec + "</input>\n")) { w.trace("! cannot write the recording"); (*fails)++; }
}
int app_main(int argc, char** argv, World& w, Engine& e) {
  AppOptions o; i64 v;
  for (int i = 1; i < argc; i++) {
    string a = argv[i]; auto val = [&]() -> string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--input") o.input = val(); else if (a == "--trace") o.trace = val(); else if (a == "--state") o.state = val(); else if (a == "--frames") o.frames = val();
    else if (a == "--state-dir") o.state_dir = val();
    else if (a == "--date") { o.dated = true; if (!parse_date(val(), &w.epoch)) { fprintf(stderr, "--date must be like 2026-03-14 or 2026-03-14T09:26:53\n"); return 2; } }
    else if (a == "--load") o.load = val(); else if (a == "--save") o.save = val(); else if (a == "--images") o.images = val(); else if (a == "--record") o.record = val();
    else if (a == "--live") o.live = o.quiet = true; else if (a == "--save-each") o.save_each = true;
    else if (a == "--quiet") o.quiet = true;
    else if (a == "--scale") { if (parse_int(val(), &v) != ParseNum::Ok || v < 1 || v > 4) { fprintf(stderr, "--scale must be 1 to 4\n"); return 2; } o.scale = (int)v; }
    else if (a == "--max-steps") { if (parse_int(val(), &v) != ParseNum::Ok || v < 1) { fprintf(stderr, "--max-steps needs a number\n"); return 2; } w.max_steps = v; }
    else if (a == "--max-heap") { if (parse_int(val(), &v) != ParseNum::Ok || v < 1) { fprintf(stderr, "--max-heap needs a number\n"); return 2; } w.max_heap = v; }
    else if (a == "--gc-stress" || a == "--check-types") {}      // engine options, read elsewhere
    else { fprintf(stderr, "unknown option %s\nusage: [--input events.xml] [--trace file] [--state file] [--frames dir] [--scale n] [--max-steps n] [--max-heap n] [--quiet]\n", a.c_str()); return 2; }
  }
  vector<InputEvent> ev;
  if (!o.input.empty()) {
    string s; Diags d;
    if (!read_file(o.input, s)) { fprintf(stderr, "cannot read %s\n", o.input.c_str()); return 2; }
    i64 given = INT64_MIN; bool ok = input_parse(s, o.input, &ev, d, &given); if (given != INT64_MIN) { w.epoch = given; o.dated = true; }
    if (!ok) { fputs(d.text().c_str(), stderr); return 2; }
  }
  if (!o.load.empty()) {
    string s, err; if (!read_file(o.load, s)) { fprintf(stderr, "cannot read %s\n", o.load.c_str()); return 2; }
    i64 date = w.epoch; e.begin_event(); if (!image_load(s, w, e, &err)) { fprintf(stderr, "%s: %s\n", o.load.c_str(), err.c_str()); return 5; }
    if (o.dated) w.epoch = date - floor_div(w.clock, 60);       // the image goes on at the date that was given, not at the one it was saved
  }
  if (o.live) w.live_reply = [](const string& kind, const string& prompt, const vector<string>& opts, string* reply) {
    string l = kind == "ask" ? "ASK " : "ANSWER "; l += one_line(prompt); for (auto& x : opts) l += "\t" + one_line(x);
    say(l); fflush(stdout);
    for (;;) {
      string in; if (!read_line(&in)) return false;
      vector<InputEvent> one; Diags d; if (input_parse("<input format=\"1\">" + in + "</input>", "live", &one, d) && one.size() == 1 && one[0].kind == "reply") { *reply = one[0].text; return true; }
      say("NOTE expected a reply, not " + one_line(in)); fflush(stdout);
    }
  };
  int fails = 0;
  run_events(w, e, ev, o, &fails);
  if (!o.save.empty() && !write_file(o.save, image_save(w, e))) { fprintf(stderr, "cannot write %s\n", o.save.c_str()); return 2; }
  if (!o.quiet) fwrite(w.out_buf.data(), 1, w.out_buf.size(), stdout);
  if (!o.trace.empty() && !write_file(o.trace, w.trace_buf)) { fprintf(stderr, "cannot write %s\n", o.trace.c_str()); return 2; }
  if (!o.state.empty() && !write_file(o.state, w.dump(e.vars()))) { fprintf(stderr, "cannot write %s\n", o.state.c_str()); return 2; }
  return 0;
}
}  // namespace taro

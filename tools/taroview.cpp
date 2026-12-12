// Live window for a compiled stack (or a project, through taroi): taroview app-or-project.xml [--scale n] [--record f] [--date d] [--load f] [--save f] [--trace f]
// Speaks the X11 protocol directly over its socket; no GUI toolkit and no Xlib. The stack itself runs in its own process in --live mode.
#include <ctime>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include "raster/raster.h"
#include "world/world.h"
using namespace taro;
[[noreturn]] static void die(const string& m) { fprintf(stderr, "taroview: %s\n", m.c_str()); exit(1); }

// ---- X11 ----
struct X11 {
  int fd = -1; u32 base = 0, mask = 0, next = 0, root = 0, visual = 0, win = 0, gc = 0, wm_delete = 0, wm_protocols = 0; u32 max_req = 65536; u8 depth = 24; int min_key = 8, max_key = 255, per_code = 0; vector<u32> syms; string in; int w = 0, h = 0;
  void out(const string& s) { size_t i = 0; while (i < s.size()) { ssize_t n = write(fd, s.data() + i, s.size() - i); if (n <= 0) die("lost the X server"); i += (size_t)n; } }
  static void p16(string& s, u32 v) { s += (char)v; s += (char)(v >> 8); }
  static void p32(string& s, u32 v) { p16(s, v & 0xFFFF); p16(s, v >> 16); }
  static u32 g16(const string& s, size_t i) { return (u8)s[i] | (u32)(u8)s[i + 1] << 8; }
  static u32 g32(const string& s, size_t i) { return g16(s, i) | g16(s, i + 2) << 16; }
  static void pad(string& s) { while (s.size() % 4) s += '\0'; }
  string request(u8 op, u8 data, const string& body) { string s; s += (char)op; s += (char)data; p16(s, (u32)(body.size() / 4 + 1)); return s + body; }
  string want(size_t n) { string s; while (s.size() < n) { char b[65536]; ssize_t k = read(fd, b, std::min(n - s.size(), sizeof b)); if (k <= 0) die("the X server closed the connection"); s.append(b, (size_t)k); } return s; }
  string reply() { for (;;) { string e = want(32); if (e[0] == 1) return e + want(g32(e, 4) * 4); if (e[0] == 0) die("X error " + std::to_string((int)(u8)e[1])); in += e; } }
  u32 id() { return base | (next++ & mask); }
  u32 atom(const string& n) { string b; p16(b, (u32)n.size()); p16(b, 0); b += n; pad(b); out(request(16, 0, b)); return g32(reply(), 8); }
  void property(u32 prop, u32 type, u8 fmt, const string& v) { string b; p32(b, win); p32(b, prop); p32(b, type); b += (char)fmt; b += string(3, '\0'); p32(b, (u32)(v.size() / (fmt / 8))); b += v; pad(b); out(request(18, 0, b)); }
  void connect_to(const char* dpy) {
    if (!dpy || !strchr(dpy, ':')) die("DISPLAY is not set");
    string num = strchr(dpy, ':') + 1; num = num.substr(0, num.find('.')); sockaddr_un a; memset(&a, 0, sizeof a); a.sun_family = AF_UNIX; snprintf(a.sun_path, sizeof a.sun_path, "/tmp/.X11-unix/X%s", num.c_str());
    fd = socket(AF_UNIX, SOCK_STREAM, 0); if (fd < 0 || connect(fd, (sockaddr*)&a, sizeof a)) die(string("cannot reach the X server at ") + dpy);
    string name, cookie, auth; const char* xa = getenv("XAUTHORITY"); string path = xa ? xa : string(getenv("HOME") ? getenv("HOME") : "") + "/.Xauthority";
    if (read_file(path, auth)) for (size_t i = 2; i + 2 <= auth.size();) { auto fld = [&] { string s; if (i + 2 > auth.size()) { i = auth.size() + 1; return s; } size_t n = (u8)auth[i] << 8 | (u8)auth[i + 1]; i += 2; if (i + n > auth.size()) { i = auth.size() + 1; return s; } s = auth.substr(i, n); i += n; return s; }; string addr = fld(), disp = fld(), nm = fld(), data = fld(); if (nm == "MIT-MAGIC-COOKIE-1" && (disp == num || disp.empty())) { name = nm; cookie = data; break; } i += 2; }
    string s = "l"; s += '\0'; p16(s, 11); p16(s, 0); p16(s, (u32)name.size()); p16(s, (u32)cookie.size()); p16(s, 0); s += name; pad(s); s += cookie; pad(s); out(s);
    string h8 = want(8), r = want(g16(h8, 6) * 4); if (h8[0] != 1) die("the X server refused the connection: " + r.substr(0, (u8)h8[1]));
    base = g32(r, 4); mask = g32(r, 8); u32 vlen = g16(r, 16); max_req = g16(r, 18) * 4; u32 nfmt = (u8)r[21]; min_key = (u8)r[26]; max_key = (u8)r[27]; if (r[22] != 0) die("big-endian displays are not supported");
    size_t p = 32 + ((vlen + 3) & ~3u) + 8 * nfmt; root = g32(r, p); visual = g32(r, p + 32); depth = (u8)r[p + 38]; if (depth != 24 && depth != 32) die("a 24-bit display is needed");
  }
  void open(int ww, int hh, const string& title) {
    w = ww; h = hh; win = id(); string b; p32(b, win); p32(b, root); p16(b, 0); p16(b, 0); p16(b, (u32)w); p16(b, (u32)h); p16(b, 0); p16(b, 1); p32(b, visual); p32(b, 0x800); p32(b, 1 | 4 | 8 | 0x40 | 0x8000);   // events: keys, buttons, motion, exposure
    out(request(1, depth, b)); wm_protocols = atom("WM_PROTOCOLS"); wm_delete = atom("WM_DELETE_WINDOW"); string v; p32(v, wm_delete); property(wm_protocols, 4, 32, v); property(39, 31, 8, title);
    string hint; p32(hint, 16 | 32); for (int i = 0; i < 4; i++) p32(hint, 0); for (int i = 0; i < 2; i++) { p32(hint, (u32)w); p32(hint, (u32)h); } for (int i = 0; i < 10; i++) p32(hint, 0); hint.resize(72); property(40, 41, 32, hint);
    string c; gc = id(); p32(c, gc); p32(c, win); p32(c, 0); out(request(55, 0, c)); string m; p32(m, win); out(request(8, 0, m));
    ask_keys(); keys(reply());
  }
  void ask_keys() { string k; k += (char)min_key; k += (char)(max_key - min_key + 1); p16(k, 0); out(request(101, 0, k)); }
  void keys(const string& r) { syms.clear(); per_code = (u8)r[1]; for (size_t i = 32; i + 4 <= r.size(); i += 4) syms.push_back(g32(r, i)); }
  void resize(int ww, int hh) { if (ww == w && hh == h) return; w = ww; h = hh; string b; p32(b, win); p16(b, 4 | 8); p16(b, 0); p32(b, (u32)w); p32(b, (u32)h); out(request(12, 0, b)); }
  void show(const Image& im) {
    int rows = std::max(1, (int)((max_req - 64) / (im.w * 4)));
    for (int y = 0; y < im.h; y += rows) { int n = std::min(rows, im.h - y); string b; p32(b, win); p32(b, gc); p16(b, (u32)im.w); p16(b, (u32)n); p16(b, 0); p16(b, (u32)y); b += '\0'; b += (char)depth; p16(b, 0); b.append((const char*)&im.px[(size_t)y * im.w], (size_t)n * im.w * 4); out(request(72, 2, b)); }
  }
  u32 keysym(int code, bool shift, bool caps) {
    if (code < min_key || code > max_key || per_code < 1) return 0;
    size_t i = (size_t)(code - min_key) * per_code; u32 a = syms[i], b = per_code > 1 ? syms[i + 1] : 0; if (!b && a >= 'a' && a <= 'z') b = a - 32;
    bool letter = a >= 'a' && a <= 'z'; return (shift != (caps && letter)) && b ? b : a;
  }
};
// ---- the stack's process ----
struct Proc {
  int in = -1, out = -1; pid_t pid = 0; string buf; bool ready = false, done = false;
  void start(vector<string> cmd) {
    int a[2], b[2]; if (pipe(a) || pipe(b)) die("cannot start the stack");
    pid = fork(); if (pid < 0) die("cannot start the stack");
    if (pid == 0) { dup2(a[0], 0); dup2(b[1], 1); for (int f : {a[0], a[1], b[0], b[1]}) close(f); vector<char*> v; for (auto& s : cmd) v.push_back(s.data()); v.push_back(nullptr); execv(v[0], v.data()); fprintf(stderr, "taroview: cannot run %s\n", cmd[0].c_str()); _exit(127); }
    close(a[0]); close(b[1]); in = a[1]; out = b[0];
  }
  void send(const string& l) { string s = l + "\n"; size_t i = 0; while (i < s.size()) { ssize_t n = write(in, s.data() + i, s.size() - i); if (n <= 0) { done = true; return; } i += (size_t)n; } ready = false; }
};
struct Dialog { bool open = false, ask = false; string prompt, text; vector<string> buttons; vector<Rect> where; };
struct View {
  bool ticks = true; X11 x; Proc p; Image frame; std::deque<string> queue; Dialog dlg; bool dirty = false; int scale = 1; string title = "Tarocco";
  static string un(const string& s) { string o; return taro_unescape(s, &o) ? o : s; }
  bool take() {     // handle one message from the stack; false when incomplete
    size_t e = p.buf.find('\n'); if (e == string::npos) return false;
    string l = p.buf.substr(0, e);
    if (l.rfind("FRAME ", 0) == 0) {
      int w = 0, h = 0; sscanf(l.c_str(), "FRAME %d %d", &w, &h); size_t n = (size_t)w * h * 3; if (w < 1 || h < 1 || w > 16384 || h > 16384) die("bad frame"); if (p.buf.size() < e + 1 + n) return false;
      frame.init(w, h, 0); for (size_t i = 0; i < (size_t)w * h; i++) { const u8* q = (const u8*)p.buf.data() + e + 1 + i * 3; frame.px[i] = 0xFF000000u | q[0] << 16 | q[1] << 8 | q[2]; }
      p.buf.erase(0, e + 1 + n); if (!x.win) x.open(w, h, title.c_str()); x.resize(w, h); dirty = true; return true;
    }
    p.buf.erase(0, e + 1);
    if (l == "READY") p.ready = true;
    else if (l.rfind("NOTE ", 0) == 0) fprintf(stderr, "%s\n", un(l.substr(5)).c_str());
    else if (l.rfind("ASK ", 0) == 0 || l.rfind("ANSWER ", 0) == 0) {
      dlg = Dialog(); dlg.open = true; dlg.ask = l[1] == 'S'; string r = l.substr(dlg.ask ? 4 : 7); vector<string> f; size_t i = 0; for (;;) { size_t t = r.find('\t', i); f.push_back(un(r.substr(i, t == string::npos ? t : t - i))); if (t == string::npos) break; i = t + 1; }
      dlg.prompt = f[0]; if (dlg.ask) { dlg.text = f.size() > 1 ? f[1] : ""; dlg.buttons = {"OK"}; } else for (size_t k = 1; k < f.size(); k++) dlg.buttons.push_back(f[k]);
      dirty = true;
    }
    return true;
  }
  void answer(const string& t) { dlg.open = false; dirty = true; p.send("<reply>" + xml_escape_text(taro_escape(t)) + "</reply>"); }
  void paint() {
    if (!x.win) return;
    Image im = frame;
    if (dlg.open) {
      Rect all{0, 0, im.w, im.h}; fill_rect(im, all, all, 0x60000000); FontSpec f{FONT_SANS, 0, 16}; int w = std::min(360, im.w - 20); Layout l = layout_text(dlg.prompt, f, w - 40, true, AL_LEFT); int h = l.height + (dlg.ask ? 48 : 0) + 84; Rect r{(im.w - w) / 2, std::max(4, (im.h - h) / 2), (im.w + w) / 2, std::max(4, (im.h - h) / 2) + h};
      fill_round(im, all, r, 10, 0xFFFFFFFF); stroke_round(im, all, r, 10, 1, 0xFFC8CDD6); int y = r.t + 20; for (auto& n : l.lines) { draw_text(im, r, (r.l + 20) * 256, y + l.ascent, string_view(dlg.prompt).substr(n.start, n.end - n.start), f, 1, 0xFF1F2430); y += l.line_h; }
      if (dlg.ask) { Rect t{r.l + 20, y + 10, r.r - 20, y + 42}; stroke_round(im, all, t, 5, 2, 0xFF2F6FED); draw_text(im, {t.l + 4, t.t, t.r - 4, t.b}, (t.l + 8) * 256, t.t + 8 + l.ascent, dlg.text + "|", f, 1, 0xFF1F2430); }
      dlg.where.clear(); int bx = r.r - 20; for (size_t k = 0; k < dlg.buttons.size(); k++) { int bw = std::max(70, text_width26(dlg.buttons[k], f) / 64 + 28); Rect b{bx - bw, r.b - 50, bx, r.b - 16}; bx -= bw + 10; fill_round(im, all, b, 8, k ? 0xFFE7EAF0 : 0xFF2F6FED); draw_text(im, b, (b.l * 64 + (bw * 64 - text_width26(dlg.buttons[k], f)) / 2) * 4, b.t + 8 + l.ascent - 1, dlg.buttons[k], f, 1, k ? 0xFF1F2430 : 0xFFFFFFFF); dlg.where.push_back(b); }
    }
    x.show(im); dirty = false;
  }
  void event(const string& s) { if (!queue.empty() && s.rfind("<mouse_move", 0) == 0 && queue.back().rfind("<mouse_move", 0) == 0) queue.back() = s; else queue.push_back(s); }
  bool x_event(const string& e) {       // false = close
    int t = (u8)e[0] & 127; int ex = (i16)X11::g16(e, 24), ey = (i16)X11::g16(e, 26); u32 st = X11::g16(e, 28); string xy = "x=\"" + std::to_string(ex / scale) + "\" y=\"" + std::to_string(ey / scale) + "\"";
    if (t == 12) dirty = true;
    else if (t == 34) x.ask_keys();                    // the keyboard changed
    else if (t == 33 && X11::g32(e, 8) == x.wm_protocols && X11::g32(e, 12) == x.wm_delete) return false;
    else if (t == 6 && !dlg.open) event("<mouse_move " + xy + "/>");
    else if (t == 4) {
      int b = (u8)e[1];
      if (dlg.open) { if (b == 1) for (size_t k = 0; k < dlg.where.size(); k++) if (dlg.where[k].has(ex, ey)) { answer(dlg.ask ? dlg.text : dlg.buttons[k]); break; } }
      else if (b == 1) event("<mouse_down " + xy + ((st & 1) ? " shift=\"true\"" : "") + "/>");
      else if (b == 4 || b == 5) event("<wheel " + xy + " n=\"" + (b == 4 ? "-40" : "40") + "\"/>");
    }
    else if (t == 5 && (u8)e[1] == 1 && !dlg.open) event("<mouse_up " + xy + "/>");
    else if (t == 2) {
      u32 k = x.keysym((u8)e[1], st & 1, st & 2); static const struct { u32 k; const char* n; } keys[] = {{0xFF0D, "return"}, {0xFF8D, "return"}, {0xFF09, "tab"}, {0xFE20, "tab"}, {0xFF08, "backspace"}, {0xFFFF, "delete"}, {0xFF51, "left"}, {0xFF52, "up"}, {0xFF53, "right"}, {0xFF54, "down"}, {0xFF50, "home"}, {0xFF57, "end"}, {0xFF1B, "escape"}};
      string name; for (auto& q : keys) if (q.k == k) name = q.n;
      string ch; if ((k >= 0x20 && k < 0x7F) || (k >= 0xA0 && k < 0x100)) utf8_append(ch, k); else if ((k >> 24) == 1) utf8_append(ch, k & 0xFFFFFF);
      if ((st & 4) && (k == 'q' || k == 'Q')) return false;
      if ((st & 4) && (k == 'a' || k == 'A')) { name = "select_all"; ch = ""; }
      if (dlg.open) {
        if (name == "return") answer(dlg.ask ? dlg.text : dlg.buttons[0]); else if (dlg.ask && name == "backspace" && !dlg.text.empty()) { do dlg.text.pop_back(); while (!dlg.text.empty() && ((u8)dlg.text.back() & 0xC0) == 0x80); dirty = true; } else if (dlg.ask && !ch.empty()) { dlg.text += ch; dirty = true; }
      } else if (!name.empty()) event("<key name=\"" + name + "\"" + ((st & 1) ? " shift=\"true\"" : "") + "/>");
      else if (!ch.empty() && !(st & 4)) event("<key name=\"" + xml_escape_attr(ch) + "\"" + ((st & 1) ? " shift=\"true\"" : "") + "/>");
    }
    return true;
  }
  static i64 now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
  int run() {
    i64 last = now(), ticked = 0; bool open = true;
    while (open && !p.done) {
      pollfd f[2] = {{p.out, POLLIN, 0}, {x.fd, POLLIN, 0}}; poll(f, 2, 50);
      if (f[0].revents) { char b[1 << 16]; ssize_t n = read(p.out, b, sizeof b); if (n <= 0) p.done = true; else p.buf.append(b, (size_t)n); while (take()) {} }
      if (f[1].revents) { char b[1 << 16]; ssize_t n = read(x.fd, b, sizeof b); if (n <= 0) break; x.in.append(b, (size_t)n); }
      while (open && x.in.size() >= 32) { string e = x.in.substr(0, 32); if (e[0] == 1) { size_t n = 32 + X11::g32(e, 4) * 4; if (x.in.size() < n) break; x.keys(x.in.substr(0, n)); x.in.erase(0, n); continue; } x.in.erase(0, 32); if (e[0] == 0) fprintf(stderr, "taroview: X error %d\n", (int)(u8)e[1]); else open = x_event(e); }
      if (p.ready && !queue.empty()) { string e = queue.front(); queue.pop_front(); p.send(e); }
      else if (p.ready && !dlg.open && ticks) { i64 t = (now() - last) * 60 / 1000 - ticked; if (t >= 6) { ticked += t; p.send("<tick n=\"" + std::to_string(std::min<i64>(t, 600)) + "\"/>"); } }
      if (dirty) paint();
    }
    if (!p.done) { while (!p.ready && !p.done) { if (dlg.open) answer(""); char b[1 << 16]; ssize_t n = read(p.out, b, sizeof b); if (n <= 0) break; p.buf.append(b, (size_t)n); while (take()) {} } p.send("quit"); }
    close(p.in); int st = 0; waitpid(p.pid, &st, 0); return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
  }
};
int main(int argc, char** argv) {
  signal(SIGPIPE, SIG_IGN); View v; vector<string> extra; string app;
  for (int i = 1; i < argc; i++) { string a = argv[i]; if ((a == "--scale" || a == "--record" || a == "--load" || a == "--save" || a == "--trace" || a == "--images" || a == "--frames" || a == "--input" || a == "--date") && i + 1 < argc) { extra.push_back(a); extra.push_back(argv[++i]); if (a == "--scale") v.scale = std::max(1, atoi(argv[i])); } else if (a == "--no-ticks") v.ticks = false; else if (app.empty() && a[0] != '-') app = a; else { app.clear(); break; } }
  if (app.empty()) { fprintf(stderr, "usage: taroview app-or-project.xml [--scale n] [--input f] [--record f] [--date d] [--load f] [--save f] [--trace f] [--no-ticks]\n"); return 2; }
  bool dated = false; for (auto& a : extra) if (a == "--date" || a == "--input") dated = true;
  if (!dated) { time_t t = time(nullptr); char b[32]; strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%S", localtime(&t)); extra.push_back("--date"); extra.push_back(b); }   // the stack's clock starts at the real time; recordings keep it
  v.title = path_base(app); if (v.title.size() > 4 && v.title.substr(v.title.size() - 4) == ".xml") v.title.resize(v.title.size() - 4);
  if (!v.title.empty() && v.title[0] >= 'a' && v.title[0] <= 'z') v.title[0] -= 32;
  v.x.connect_to(getenv("DISPLAY"));
  vector<string> cmd; if (app.size() > 4 && app.substr(app.size() - 4) == ".xml") { char me[4096]; ssize_t n = readlink("/proc/self/exe", me, sizeof me - 1); string dir = n > 0 ? path_dir(string(me, (size_t)n)) : "."; cmd = {dir + "/taroi", app}; } else cmd = {app.find('/') == string::npos ? "./" + app : app};
  cmd.push_back("--live"); cmd.insert(cmd.end(), extra.begin(), extra.end()); v.p.start(cmd); return v.run();
}

// Finds the first difference between two runs of a project.
//   tarodiff A B                              two run folders: trace, state.xml, states/N.xml, frames/*.png
//   tarodiff run PROJECT INPUT DIR [options]  runs interpreter and compiled binary into DIR/interpreter and DIR/binary, then compares
// Exit code: 0 the same, 1 different, 2 could not run or read.
#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <set>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "base/num.h"
#include "raster/raster.h"
using namespace taro;
namespace {
string na, nb; int problems = 0;
vector<string> lines(const string& s) { vector<string> o; size_t a = 0; while (a < s.size()) { size_t z = s.find('\n', a); if (z == string::npos) z = s.size(); o.push_back(s.substr(a, z - a)); a = z + 1; } return o; }
string cut(const string& s) { return s.size() > 300 ? s.substr(0, 300) + "..." : s; }
void found(const string& what, const string& a, const string& b) { printf("%s\n  %-12s %s\n  %-12s %s\n", what.c_str(), (na + ":").c_str(), cut(a).c_str(), (nb + ":").c_str(), cut(b).c_str()); problems++; }
// The first line that differs, or -1. Missing lines read "<end>".
int first_line(const vector<string>& a, const vector<string>& b, string* x, string* y) {
  for (size_t i = 0; i < std::max(a.size(), b.size()); i++) { *x = i < a.size() ? a[i] : "<end>"; *y = i < b.size() ? b[i] : "<end>"; if (*x != *y) return (int)i; }
  return -1;
}
string attr(const string& l, const char* k) { size_t p = l.find(string(" ") + k + "=\""); if (p == string::npos) return ""; p += strlen(k) + 3; size_t z = l.find('"', p); return l.substr(p, z - p); }
// The objects around a line of a state file, outermost first, by indentation.
string around(const vector<string>& v, size_t at) {
  string o; size_t ind = string::npos; vector<string> up;
  for (size_t i = std::min(at, v.size() - 1) + 1; i-- > 0;) { size_t n = v[i].find_first_not_of(' '); if (n == string::npos || v[i][n] != '<' || v[i][n + 1] == '/' || n >= ind) continue; ind = n; size_t z = v[i].find_first_of(" >", n); string id = attr(v[i], "id"); up.push_back(v[i].substr(n + 1, z - n - 1) + (id.empty() ? "" : " " + id)); }
  for (size_t i = up.size(); i-- > 0;) o += (o.empty() ? "" : " > ") + up[i];
  return o;
}
// When two state lines are the same element, name the attribute that differs.
string which(const string& a, const string& b) {
  size_t p = 0;
  while ((p = a.find("=\"", p)) != string::npos) { size_t s = a.rfind(' ', p); string k = a.substr(s + 1, p - s - 1); if (attr(a, k.c_str()) != attr(b, k.c_str())) return "attribute " + k; p = a.find('"', p + 2); if (p == string::npos) break; }
  return "";
}
bool state(const string& what, const string& fa, const string& fb) {
  string a, b, x, y; bool ha = read_file(fa, a), hb = read_file(fb, b); if (!ha && !hb) return false;
  if (ha != hb) { found(what + " is missing on one side", ha ? "present" : "missing", hb ? "present" : "missing"); return true; }
  if (a == b) return false;
  vector<string> va = lines(a), vb = lines(b); int i = first_line(va, vb, &x, &y); string w = which(x, y);
  found(what + ", line " + std::to_string(i + 1) + ", in " + around((size_t)i < va.size() ? va : vb, (size_t)i) + (w.empty() ? "" : ", " + w), x, y); return true;
}
void frame(const string& n, const string& fa, const string& fb) {
  string a, b, e; bool ha = read_file(fa, a), hb = read_file(fb, b);
  if (ha != hb) { found("frame " + n + " is missing on one side", ha ? "present" : "missing", hb ? "present" : "missing"); return; }
  if (a == b) return;
  Image p, q; if (!png_decode(a, &p, &e) || !png_decode(b, &q, &e)) { found("frame " + n + " is not a picture", e, ""); return; }
  if (p.w != q.w || p.h != q.h) { found("frame " + n + ", size", std::to_string(p.w) + "x" + std::to_string(p.h), std::to_string(q.w) + "x" + std::to_string(q.h)); return; }
  int k = 0, f = -1; for (size_t i = 0; i < p.px.size(); i++) if (p.px[i] != q.px[i]) { if (!k) f = (int)i; k++; }
  if (!k) return;      // the same pixels, compressed differently
  char u[16], v[16]; snprintf(u, sizeof u, "#%06x", p.px[f] & 0xFFFFFF); snprintf(v, sizeof v, "#%06x", q.px[f] & 0xFFFFFF);
  found("frame " + n + ", " + std::to_string(k) + " pixels, first at " + std::to_string(f % p.w) + "," + std::to_string(f / p.w), u, v);
}
std::set<string> listing(const string& d) { std::set<string> o; if (DIR* h = opendir(d.c_str())) { while (dirent* e = readdir(h)) if (strlen(e->d_name) > 4 && !strcmp(e->d_name + strlen(e->d_name) - 4, ".png")) o.insert(e->d_name); closedir(h); } return o; }
int compare(const string& A, const string& B) {
  string a, b, x, y; na = A.substr(A.rfind('/') + 1); nb = B.substr(B.rfind('/') + 1); if (na == nb) { na = "first"; nb = "second"; }
  if (!read_file(A + "/trace", a) || !read_file(B + "/trace", b)) { fprintf(stderr, "tarodiff: no trace in %s or %s\n", A.c_str(), B.c_str()); return 2; }
  vector<string> va = lines(a), vb = lines(b); int i = first_line(va, vb, &x, &y);
  if (i >= 0) {
    string ev = "@0 start"; for (int k = 0; k <= i && k < (int)va.size(); k++) if (va[k][0] == '@') ev = va[k];
    found("trace line " + std::to_string(i + 1) + ", during event " + ev, x, y); string n = ev.substr(1, ev.find(' ') - 1);
    state("state after event " + n, A + "/states/" + n + ".xml", B + "/states/" + n + ".xml");
  } else state("final state", A + "/state.xml", B + "/state.xml");
  std::set<string> fs = listing(A + "/frames"); for (auto& f : listing(B + "/frames")) fs.insert(f);
  for (auto& f : fs) { int had = problems; frame(f, A + "/frames/" + f, B + "/frames/" + f); if (problems != had) break; }
  if (!problems) printf("the same: %zu trace lines, %zu frames\n", va.size(), fs.size());
  return problems ? 1 : 0;
}
int exec(const vector<string>& cmd, const string& log) {
  pid_t p = fork();
  if (!p) { int f = open(log.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0644); dup2(f, 1); dup2(f, 2); alarm(60); vector<char*> v; for (auto& c : cmd) v.push_back((char*)c.c_str()); v.push_back(nullptr); execv(v[0], v.data()); _exit(127); }
  int st = 0; waitpid(p, &st, 0); return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}
}  // namespace
int main(int argc, char** argv) {
  if (argc == 3 && strcmp(argv[1], "run")) return compare(argv[1], argv[2]);
  if (argc < 5 || strcmp(argv[1], "run")) { fprintf(stderr, "usage: tarodiff A B | tarodiff run project.xml input.xml DIR [engine options]\n"); return 2; }
  char me[4096]; ssize_t n = readlink("/proc/self/exe", me, sizeof me); string bin = path_dir(string(me, n > 0 ? (size_t)n : 0)), dir = argv[4], log; vector<string> more(argv + 5, argv + argc); mkdir(dir.c_str(), 0755);
  auto broken = [&](const char* what) { read_file(dir + "/log", log); fprintf(stderr, "tarodiff: %s: %s", what, log.c_str()); return 2; };
  auto engine = [&](const char* name, vector<string> cmd) { string o = dir + "/" + name; mkdir(o.c_str(), 0755); for (const char* s : {"/states", "/frames"}) mkdir((o + s).c_str(), 0755); for (auto& f : listing(o + "/frames")) unlink((o + "/frames/" + f).c_str()); for (const string& x : {string("--input"), string(argv[3]), string("--quiet"), string("--trace"), o + "/trace", string("--state"), o + "/state.xml", string("--state-dir"), o + "/states", string("--frames"), o + "/frames"}) cmd.push_back(x); cmd.insert(cmd.end(), more.begin(), more.end()); unlink((o + "/trace").c_str()); return exec(cmd, dir + "/log"); };
  if (exec({bin + "/taroc", argv[2], "-o", dir + "/app"}, dir + "/log")) return broken("the compiler refused it");
  if (engine("interpreter", {bin + "/taroi", argv[2]})) return broken("the interpreter stopped");
  if (int r = engine("binary", {dir + "/app"})) { printf("the binary stopped with exit code %d\n", r); return 1; }
  return compare(dir + "/interpreter", dir + "/binary");
}

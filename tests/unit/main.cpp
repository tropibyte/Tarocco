// tarotest [--list] [--results file] [--fault name] [filter]
#include <cstring>
#include <ctime>
#include "tarotest.h"
#include "base/num.h"
namespace tarotest {
std::vector<Test>& all() { static std::vector<Test> v; return v; }
static int g_fails; static std::string g_first;
void fail(const char* f, int l, const std::string& m) { if (g_fails++ < 5) { std::string t = std::string(f) + ":" + std::to_string(l) + ": " + m; if (g_first.empty()) g_first = t; fprintf(stderr, "  %s\n", t.c_str()); } }
std::string show(const std::string& s) { return "\"" + s.substr(0, 300) + "\""; }
std::string show(const char* s) { return show(std::string(s)); }
std::string show(double v) { return taro::float_repr(v); }
}
int main(int argc, char** argv) {
  std::string filter, results; std::vector<std::string> skip; bool list = false;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--list")) list = true;
    else if (!strcmp(argv[i], "--skip") && i + 1 < argc) skip.push_back(argv[++i]);
    else if (!strcmp(argv[i], "--results") && i + 1 < argc) results = argv[++i];
    else filter = argv[i];
  }
  int bad = 0, n = 0; std::string out;
  for (auto& t : tarotest::all()) {
    if (!filter.empty() && !strstr(t.name, filter.c_str())) continue;
    bool no = false; for (auto& s : skip) no = no || strstr(t.name, s.c_str()); if (no) continue;
    if (list) { printf("%s %s\n", t.name, t.feats); continue; }
    tarotest::g_fails = 0; n++;
    auto t0 = clock(); t.fn(); double sec = double(clock() - t0) / CLOCKS_PER_SEC; if (sec > 1) printf("  %s took %.1f s\n", t.name, sec);
    if (tarotest::g_fails) { bad++; fprintf(stderr, "FAIL unit.%s (%d checks)\n", t.name, tarotest::g_fails); }
    out += std::string(tarotest::g_fails ? "FAIL" : "PASS") + " unit." + t.name + " " + t.feats + "\n";
  }
  if (!results.empty()) taro::write_file(results, out);
  if (!list) printf("unit: %d tests, %d failed\n", n, bad);
  return bad ? 1 : 0;
}

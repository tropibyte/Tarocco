// Traceability gate: tarotrace features.xml session results-file...
// Fails when a delivered feature has no passing test, a test names an unknown feature, or a test failed or was skipped.
#include <cstdio>
#include <map>
#include <set>
#include "base/num.h"
#include "xml/xml.h"
using namespace taro;
int main(int argc, char** argv) {
  if (argc < 4) { fprintf(stderr, "usage: tarotrace features.xml session results...\n"); return 2; }
  string s; XNode n; Diags d; i64 session = 0;
  if (!read_file(argv[1], s) || !xml_parse(s, argv[1], &n, d) || n.name != "features") { fprintf(stderr, "bad features file\n%s", d.text().c_str()); return 2; }
  if (parse_int(argv[2], &session) != ParseNum::Ok) return 2;
  struct F { i64 session; string what; int pass = 0; }; std::map<string, F> fs; int bad = 0;
  for (auto& k : n.kids) {
    auto *id = k.attr("id"), *se = k.attr("session"); i64 q;
    if (k.name != "feature" || !id || !se || parse_int(se->value, &q) != ParseNum::Ok || k.text.empty()) { fprintf(stderr, "%s:%d: bad feature entry\n", argv[1], k.pos.line); bad++; continue; }
    if (fs.count(id->value)) { fprintf(stderr, "feature %s is listed twice\n", id->value.c_str()); bad++; }
    fs[id->value] = {q, k.text, 0};
  }
  int tests = 0; std::set<string> names;
  for (int i = 3; i < argc; i++) {
    string r; if (!read_file(argv[i], r)) { fprintf(stderr, "cannot read results %s\n", argv[i]); bad++; continue; }
    size_t p = 0; int line = 0;
    while (p < r.size()) {
      size_t e = r.find('\n', p); if (e == string::npos) e = r.size();
      string l = r.substr(p, e - p); p = e + 1; line++; if (l.empty()) continue;
      vector<string> w; size_t q = 0; while (q < l.size()) { size_t z = l.find(' ', q); if (z == string::npos) z = l.size(); if (z > q) w.push_back(l.substr(q, z - q)); q = z + 1; }
      if (w.size() < 3 || (w[0] != "PASS" && w[0] != "FAIL" && w[0] != "SKIP")) { fprintf(stderr, "%s:%d: bad result line: %s\n", argv[i], line, l.c_str()); bad++; continue; }
      tests++; if (!names.insert(w[1]).second) { fprintf(stderr, "test %s reported twice\n", w[1].c_str()); bad++; }
      if (w[0] == "FAIL") { fprintf(stderr, "test %s failed\n", w[1].c_str()); bad++; }
      if (w[0] == "SKIP") { fprintf(stderr, "test %s was skipped\n", w[1].c_str()); bad++; }
      for (size_t k = 2; k < w.size(); k++) { auto it = fs.find(w[k]); if (it == fs.end()) { fprintf(stderr, "test %s names unknown feature %s\n", w[1].c_str(), w[k].c_str()); bad++; } else if (w[0] == "PASS") it->second.pass++; }
    }
  }
  int due = 0, covered = 0;
  for (auto& f : fs) if (f.second.session <= session) { due++; if (f.second.pass) covered++; else { fprintf(stderr, "feature %s (%s) has no passing test\n", f.first.c_str(), f.second.what.c_str()); bad++; } }
  printf("traceability: %d tests, %d of %d features covered, %d problems\n", tests, covered, due, bad);
  return bad ? 1 : 0;
}

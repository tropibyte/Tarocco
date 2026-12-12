// Deterministic fuzzers: tarofuzz MODE SEED COUNT corpus-files...   modes: xml script front input png elf blob spec
#include <cstdio>
#include <cstring>
#include "elf/elf.h"
#include "front.h"
#include "render/render.h"
#include "a64/a64.h"
using namespace taro;
static Rng r;
static string mutate(const string& s, const vector<string>& corpus, const vector<string>& dict) {
  string t = s; int n = 1 + (int)r.below(4);
  for (int k = 0; k < n; k++) {
    size_t i = t.empty() ? 0 : (size_t)r.below((i64)t.size() + 1);
    switch (r.below(8)) {
      case 0: if (i < t.size()) t[i] = (char)r.below(256); break;
      case 1: t.insert(i, 1, (char)r.below(128)); break;
      case 2: if (i < t.size()) t.erase(i, 1 + (size_t)r.below(8)); break;
      case 3: t.insert(i, dict[(size_t)r.below((i64)dict.size())]); break;
      case 4: { const string& o = corpus[(size_t)r.below((i64)corpus.size())]; if (o.size() > 4) { size_t a = (size_t)r.below((i64)o.size()); t.insert(i, o.substr(a, 1 + (size_t)r.below(40))); } break; }
      case 5: if (i < t.size()) { size_t l = 1 + (size_t)r.below(30); t.insert(i, t.substr(i, l)); } break;
      case 6: t.resize(i); break;
      default: if (i < t.size()) t.replace(i, 1 + (size_t)r.below(3), dict[(size_t)r.below((i64)dict.size())]);
    }
  }
  return t;
}
static string piece(const string& s, size_t max) { if (s.size() <= max) return s; size_t a = (size_t)r.below((i64)(s.size() - max)); while (a > 0 && s[a - 1] != '\n') a--; return s.substr(a, max); }
int main(int argc, char** argv) {
  if (argc < 5) { fprintf(stderr, "usage: tarofuzz MODE SEED COUNT corpus...\n"); return 2; }
  string mode = argv[1]; i64 seed, count; parse_int(argv[2], &seed); parse_int(argv[3], &count); r.s = (u64)seed; vector<string> corpus;
  for (int i = 4; i < argc; i++) { string s; if (!read_file(argv[i], s)) { fprintf(stderr, "cannot read %s\n", argv[i]); return 2; } corpus.push_back(s); }
  vector<string> xd = {"<a>", "</a>", "<![CDATA[", "]]>", "<!--", "-->", "&lt;", "&#x41;", "&#", ";", "\"", "'", "=", "<?xml version='1.0'?>", "<!DOCTYPE a>", "/>", "\xC3\xA9", "\xED\xA0\x80", "\xF0\x9F\x98\x80", "name=\"x\"", "\r\n", std::string(1, '\0')};
  vector<string> sd = {"def f():\n", "if x:\n    ", "class A:\n    ", "try:\n", "except E as e:\n", "finally:\n", "for i in ", "while ", "return ", "f'{x:>5}'", "'''", "\"", "'", "(", ")", "[", "]", "{", "}", ":", "=", "+=", "**", "//", "->", "lambda", "None", "not ", " and ", " is ", "\n", "\n    ", "\n        ", "\\\n", "#", "0x", "1e5", "9223372036854775808", "self.x", "global g\n", "raise", "forward()", "send(me, 'f')", "x: int | None = None", "list[int]", "\t", "\xC3\xA9", "super().m()", "assert x, ", "del x[0]", "print(", "[i for i in x if i]", "{k: v for k, v in d.items()}"};
  i64 ok = 0;
  for (i64 n = 0; n < count; n++) {
    const string& base = corpus[(size_t)r.below((i64)corpus.size())];
    if (mode == "xml") { string t = mutate(piece(base, 300), corpus, xd); XNode x; Diags d; if (xml_parse(t, "f", &x, d)) { ok++; XNode y; Diags e; string c = xml_c14n(x); if (!xml_parse(c, "g", &y, e) || xml_c14n(y) != c) { fprintf(stderr, "not stable: %s\n", t.c_str()); return 1; } } else if (d.ok()) { fprintf(stderr, "rejected without a message\n"); return 1; } }
    else if (mode == "script") { Script s; s.obj = 0; s.file = "f.py"; s.text = mutate(piece(base, 200), corpus, sd); if (!utf8_valid(s.text)) continue; s.lines.push_back({1, 1}); for (char c : s.text) if (c == '\n') s.lines.push_back({(int)s.lines.size() + 1, 1}); Module m; AstIds ids; Diags d; if (parse(s, ids, &m, d)) { ok++; dump_ast(m); } else if (d.ok()) { fprintf(stderr, "rejected without a message: %s\n", s.text.c_str()); return 1; } }
    else if (mode == "front") {      // the whole compiler on mutated programs; accepted ones must pass the IR verifier and generate code
      Project p; Diags d; string t = mutate(base, corpus, sd); if (!utf8_valid(t)) continue; Obj st, bg, cd; st.kind = K_STACK; st.id = st.name = "T"; st.width = st.height = 100; bg.kind = K_BACKGROUND; bg.id = "b"; bg.stack = bg.owner = 0; cd.kind = K_CARD; cd.id = "c"; cd.name = "c"; cd.stack = 0; cd.owner = 1; st.bgs = {1}; st.cards = {2}; p.world.objs = {st, bg, cd}; p.world.stacks = {0}; p.world.start = 0; p.files = {"f"};
      Script s; s.obj = 0; s.file = "f.py"; s.text = t; s.lines.push_back({1, 1}); for (char c : s.text) if (c == '\n') s.lines.push_back({(int)s.lines.size() + 1, 1}); p.scripts.push_back(s);
      Sema sm(p, d); if (!sm.run()) { if (d.ok()) { fprintf(stderr, "rejected without a message\n%s\n", t.c_str()); return 1; } continue; }
      IrProgram ir; auto sym = [](const string&) -> u64 { return 0x500000; }; CodeOut c; if (!lower(sm, &ir, sym, d) || !generate(ir, sym, &c, d) || !generate_a64(ir, [](const string&) -> u64 { return 0x0C001000; }, &c, d)) { fprintf(stderr, "accepted program failed in the back end:\n%s\n%s\n", d.text().c_str(), t.c_str()); return 1; }
      ok++;
    }
    else if (mode == "input") { vector<InputEvent> ev; Diags d; string t = mutate(base, corpus, xd); if (input_parse(t, "f", &ev, d)) ok++; else if (d.ok()) return 1; }
    else if (mode == "png") { string t = mutate(base, corpus, {"IHDR", "IDAT", "IEND", string("\0\0\0\1", 4)}); Image im; if (png_decode(t, &im)) ok++; }
    else if (mode == "blob") { World w; if (w.load_blob(mutate(base, corpus, {"TRW1", string(3, '\xFF')}))) { ok++; } }
    else if (mode == "elf") { Template t; string e; if (elf_read(mutate(base, corpus, {string(8, '\xFF')}), &t, &e)) ok++; }
    else if (mode == "spec") { FmtSpec f; string s = piece(base, 20); s = mutate(s, corpus, {"<", ">", "^", "0", "5", ",", ".3", "f", "x", "%"}); if (utf8_valid(s) && s.size() < 40 && parse_spec(s, &f)) { if (!*spec_error(f, 'i')) format_int((i64)r.next(), f); if (!*spec_error(f, 'f')) format_float(bitsd(r.next()), f); if (!*spec_error(f, 's')) format_str("h\xC3\xA9llo", f); ok++; } i64 v; double dv; parse_int(s, &v); parse_float(s, &dv); }
    else return 2;
  }
  printf("%s: %lld inputs, %lld accepted\n", mode.c_str(), (long long)count, (long long)ok); return 0;
}

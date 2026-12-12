// Random test programs.  tarogen program SEED  -> Python-subset script with main()     tarogen stack SEED DIR -> project.xml + input.xml
#include <cstdio>
#include <cstring>
#include "base/num.h"
#include "raster/raster.h"
using namespace taro;
namespace {
enum Ty { INT, FLT, BOOL, STR, LI, LS, DSI, TIS, OPTI, OBJ, NTY };
const char* kAnn[] = {"int", "float", "bool", "str", "list[int]", "list[str]", "dict[str, int]", "tuple[int, str]", "int | None", "Base"};
struct Gen {
  Rng r; string o; int ind = 0, budget = 0; int loop = 0; bool in_main = false;
  struct Var { string n; Ty t; }; vector<Var> vars;
  struct Fn { string n; vector<Ty> ps; Ty ret; }; vector<Fn> fns; int nid = 0; bool stack_mode = false; vector<string> script_vars; int depth_limit = 3; Ty ret = NTY;
  int R(int n) { return (int)r.below(n); }
  string S(int n) { return std::to_string(n); }
  void line(const string& s) { o += string(ind * 4, ' ') + s + "\n"; }
  string pick(Ty t) { vector<string> c; for (auto& v : vars) if (v.t == t) c.push_back(v.n); return c.empty() ? "" : c[R((int)c.size())]; }
  string lit(Ty t) {
    static const char* words[] = {"''", "'a'", "'xyz'", "'Hello World'", "'b c  d'", "\"it's\"", "'12'", "'-7'", "'1.5'", "'\\n\\t'", "'\\u00e9\\u2713'", "'zz,yy,xx'"};
    switch (t) {
      case INT: { static const int v[] = {0, 1, 2, 3, 5, 7, 10, -1, -2, -5, 100, 1000, -37, 255}; return S(v[R(14)]); }
      case FLT: { static const char* v[] = {"0.0", "1.0", "0.5", "-2.25", "3.14159", "1e10", "1e-7", "-0.1", "100.75", "2.5"}; return v[R(10)]; }
      case BOOL: return R(2) ? "True" : "False"; case STR: return words[R(12)];
      case LI: { string s = "["; int n = 1 + R(3); for (int i = 0; i < n; i++) s += (i ? ", " : "") + lit(INT); return s + "]"; }
      case LS: { string s = "["; int n = 1 + R(3); for (int i = 0; i < n; i++) s += (i ? ", " : "") + lit(STR); return s + "]"; }
      case DSI: { string s = "{"; int n = 1 + R(3); static const char* k[] = {"'a'", "'b'", "'k'", "'xyz'"}; for (int i = 0; i < n; i++) s += (i ? ", " : "") + string(k[R(4)]) + ": " + lit(INT); return s + "}"; }
      case TIS: return "(" + lit(INT) + ", " + lit(STR) + ")"; case OPTI: return R(2) ? "None" : lit(INT); case OBJ: { static const char* k[] = {"Base", "Left", "Right"}; return string(k[R(3)]) + "(" + lit(INT) + ")"; }
      default: return "0";
    }
  }
  // Templates: $I $F $B $S $L $W $D are expressions of a type, $A is ASCII text, $k a small number, $i and $s are names (or literals).
  string fill(const string& t, int d) {
    string out;
    for (size_t i = 0; i < t.size(); i++) {
      if (t[i] != '$') { out += t[i]; continue; }
      switch (t[++i]) { case 'I': out += E(INT, d - 1); break; case 'F': out += E(FLT, d - 1); break; case 'B': out += E(BOOL, d - 1); break; case 'S': out += E(STR, d - 1); break; case 'L': out += E(LI, d - 1); break; case 'W': out += E(LS, d - 1); break; case 'D': out += E(DSI, d - 1); break; case 'k': out += S(R(5)); break; case 'i': out += v_or(INT); break; case 's': out += v_or(STR); break; case 'A': out += ascii(d - 1); break; }
    }
    return out;
  }
  string ascii(int d) { static const char* w[] = {"'abc'", "'ABC def'", "'  x '", "'42'", "'a1'", "' '", "''", "'Hello World'", "'hello world again'"}; switch (R(6)) { case 0: return "str(" + E(INT, d) + ")"; case 1: return string(w[R(9)]) + "[" + S(R(3)) + ":]"; case 2: return "(" + string(w[R(9)]) + " + " + w[R(9)] + ")"; default: return w[R(9)]; } }
  string more(Ty t, int d) {
    static const vector<string> I = {"(~$I)", "($I % 1000 << $k)", "($I % 50) ** 2", "$S.count($S)", "$S.rfind($S)", "$W.index($S)", "divmod($I, 7)[1]", "divmod($I, $I)[0]", "math.floor($F % 1000.0)", "math.ceil($F % 1000.0)", "math.trunc($F % 100.0)", "(+$I)", "_kw($I, c=$A)", "_kw(b=$I, a=$I)", "_kw($I)", "_half($I)", "sum([p * q % 9 for p in $L[:3] for q in $L[:3]])", "$L.index($I)", "$L.count($I)", "$S.find($S)", "round($F % 100.0)", "maybe($I)"};
    static const vector<string> F = {"round(math.sin($F % 7.0), 6)", "round(math.cos($F % 7.0), 6)", "round(math.tan($F % 1.5), 6)", "round(math.atan($F), 6)", "round(math.atan2($F % 9.0, $F % 9.0), 6)", "round(math.asin($F % 2.0 - 1.0), 6)", "round(math.acos($F % 2.0 - 1.0), 6)", "round(math.exp($F % 5.0), 5)", "round(math.log(1.0 + abs($F) % 1000.0), 6)", "round(math.log10(1.0 + abs($F) % 1000.0), 6)", "round(math.log2(1.0 + abs($F) % 1000.0), 6)", "math.sqrt(abs($F))", "math.sqrt($F)", "math.fabs($F)", "math.fmod($F, $F)", "round(math.pow(abs($F) % 10.0, 2.5), 4)", "round(math.degrees($F % 7.0), 6)", "round(math.radians($F % 700.0), 6)", "math.pi", "math.e", "math.tau", "math.inf", "math.nan", "math.floor(2.5) / 2"};
    static const vector<string> B = {"$A.isalnum()", "$A.isalpha()", "$A.isdigit()", "$A.islower()", "$A.isspace()", "$A.isupper()", "$S.startswith($S)", "$S.endswith($S)", "any([q > 1 for q in $L])", "all([q > 1 for q in $L])", "($I not in $L)", "($S not in $S)", "math.isnan($F)", "math.isinf($F)", "($S not in $D)"};
    static const vector<string> T = {"$A.upper()", "$A.lower()", "$A.capitalize()", "$A.title()", "$A.swapcase()", "$A.ljust(1$k)", "$S.rjust(9)", "$S.ljust(8, '.')", "$S.lstrip()", "$S.rstrip()", "$S.removeprefix($S)", "$S.removesuffix($S)", "f'{$i!r}|{$s!s:>8}|{$s!r}'", "('a' + $A).rjust(1$k, '-')", "repr(sorted([0.0, -0.0, float($I % 2), -0.0, 0.0, 1.0]))", "repr(sorted([($I % 2 * -0.0, 'a'), (0.0, 'a'), (-0.0, $S)], reverse=$B))", "repr(Pair($I % 3, $S))", "str(Pair($I % 2, $S) < Pair($I % 2, $S))"};
    static const vector<string> L = {"[p + q for p in $L[:3] for q in $L[:3]]", "sorted($L, reverse=True)", "$L.copy()", "[v for k, v in $D.items()]"};
    static const vector<string> W = {"$S.splitlines()", "$A.title().split()", "sorted($W, reverse=$B)", "list($D.keys())"};
    static const vector<string> D = {"{k: v + 1 for k, v in $D.items() if v != 2}", "$D.copy()"};
    const vector<string>& v = t == INT ? I : t == FLT ? F : t == BOOL ? B : t == STR ? T : t == LI ? L : t == LS ? W : D; for (;;) { const string& q = v[R((int)v.size())]; if (stack_mode && q.find('_') != string::npos) continue; return fill(q, d); }
  }
  bool extra() {                                   // one statement of the rarer kinds
    static const vector<string> is = {"$v %= 1000\n$v <<= $k", "$v %= 1000\n$v *= $I % 100", "$v &= $I", "$v |= $I % 4096", "$v >>= $k", "$v %= 1000\n$v **= 2", "$v = $w = $I % 77"}, ls = {"$v.insert($k - 2, $I)", "$v.sort()", "$v.sort(reverse=$B)", "$v.reverse()", "$v.extend($L[:3])", "$v.clear()", "print($v.copy(), $v == $L)", "$v = $v[:9]"}, ds = {"$v.update($D)", "$v.clear()", "print(list($v.keys()), list($v.items()), $v.copy())", "for kk, vv in $v.items():\n    print(kk, vv)"}, fs = {"$v /= $F", "$v *= $F", "$v -= $I"};
    Ty t = (Ty[]){INT, INT, LI, LI, DSI, FLT}[R(6)]; const vector<string>& c = t == INT ? is : t == LI ? ls : t == DSI ? ds : fs; string v = pick(t); if (v.empty()) return false;
    string q = c[R((int)c.size())], u; for (size_t i = 0; i < q.size(); i++) if (q[i] == '$' && (q[i + 1] == 'v' || q[i + 1] == 'w')) { u += q[i + 1] == 'v' ? v : pick(t); i++; } else u += q[i];
    u = fill(u, 2); size_t a = 0; while (a <= u.size()) { size_t z = u.find('\n', a); if (z == string::npos) z = u.size(); line(u.substr(a, z - a)); a = z + 1; } return true;
  }
  string E(Ty t, int d) {
    if (d <= 0 || R(6) == 0) { string v = pick(t); return !v.empty() && R(4) ? v : lit(t); }
    auto e = [&](Ty q) { return E(q, d - 1); };
    if (R(9) == 0 && t != OPTI) return "(" + e(t) + " if " + e(BOOL) + " else " + e(t) + ")";
    if (t <= DSI && R(3) == 0) return more(t, d);
    for (auto& f : fns) if (f.ret == t && R(8) == 0) { string s = f.n + "("; for (size_t i = 0; i < f.ps.size(); i++) s += (i ? ", " : "") + e(f.ps[i]); return s + ")"; }
    switch (t) {
      case INT: switch (R(22)) {
        case 0: return "(" + e(INT) + " + " + e(INT) + ")"; case 1: return "(" + e(INT) + " - " + e(INT) + ")"; case 2: return "(" + e(INT) + " * " + e(INT) + " % 10007)"; case 3: return "(" + e(INT) + " // " + e(INT) + ")"; case 4: return "(" + e(INT) + " % " + e(INT) + ")"; case 5: return "len(" + e((Ty[]){STR, LI, LS, DSI}[R(4)]) + ")"; case 6: return "sum(" + e(LI) + ")"; case 7: return "max(" + e(INT) + ", " + e(INT) + ")"; case 8: return e(LI) + "[" + e(INT) + "]"; case 9: return e(DSI) + "[" + e(STR) + "]"; case 10: return e(DSI) + ".get(" + e(STR) + ", " + e(INT) + ")"; case 11: return "int(" + e(STR) + ")"; case 12: return e(TIS) + "[0]"; case 13: return "abs(" + e(INT) + ")"; case 14: return "(" + e(INT) + string((const char*[]){" & ", " | ", " ^ "}[R(3)]) + e(INT) + ")"; case 15: return "(-" + e(INT) + ")"; case 16: return "(" + e(INT) + " >> " + S(R(6)) + ")"; case 17: return "ord((" + e(STR) + " + 'q')[0])"; case 18: return e(STR) + ".find(" + e(STR) + ")"; case 19: return e(OBJ) + ".val(" + e(INT) + ")"; case 20: return e(OBJ) + ".n"; default: return "min(" + e(LI) + ")"; }
      case FLT: switch (R(11)) { case 0: return "(" + e(FLT) + " + " + e(FLT) + ")"; case 1: return "(" + e(FLT) + " - " + e(INT) + ")"; case 2: return "(" + e(FLT) + " * " + e(FLT) + ")"; case 3: return "(" + e(INT) + " / " + e(INT) + ")"; case 4: return "(" + e(FLT) + " / " + e(FLT) + ")"; case 5: return "float(" + e(INT) + ")"; case 6: return "abs(" + e(FLT) + ")"; case 7: return "round(" + e(FLT) + ", " + S(R(4)) + ")"; case 8: return "(" + e(FLT) + " // " + e(INT) + ")"; case 9: return "(" + e(FLT) + " % " + e(FLT) + ")"; default: return "float(" + e(STR) + ")"; }
      case BOOL: { static const char* cmp[] = {" < ", " <= ", " > ", " >= ", " == ", " != "}; switch (R(13)) { case 0: case 1: return "(" + e(INT) + cmp[R(6)] + e(INT) + ")"; case 2: return "(" + e(FLT) + cmp[R(6)] + e(R(2) ? FLT : INT) + ")"; case 3: return "(" + e(STR) + cmp[R(6)] + e(STR) + ")"; case 4: return "(" + e(LI) + cmp[R(6)] + e(LI) + ")"; case 5: return "(" + e(BOOL) + " and " + e(BOOL) + ")"; case 6: return "(" + e(BOOL) + " or " + e(BOOL) + ")"; case 7: return "(not " + e((Ty[]){BOOL, INT, STR, LI}[R(4)]) + ")"; case 8: return "(" + e(STR) + " in " + e((Ty[]){STR, LS, DSI}[R(3)]) + ")"; case 9: return "(" + e(INT) + " in " + e(LI) + ")"; case 10: { string v = pick(OPTI); return v.empty() ? lit(BOOL) : "(" + v + (R(2) ? " is None)" : " is not None)"); } case 11: return "(" + e(INT) + " < " + e(INT) + " <= " + e(INT) + ")"; default: { string v = pick(OBJ); return v.empty() ? lit(BOOL) : "isinstance(" + v + ", " + (R(2) ? "Left" : "Right") + ")"; } } }
      case STR: switch (R(20)) {
        case 0: return "(" + e(STR) + " + " + e(STR) + ")"; case 1: return "str(" + e((Ty[]){INT, FLT, BOOL, LI, LS, DSI, TIS, OPTI, OBJ}[R(9)]) + ")"; case 2: return e(STR) + "[" + e(INT) + "]"; case 3: return e(STR) + "[" + e(INT) + ":" + e(INT) + "]"; case 4: return "(" + e(STR) + " * " + S(R(4)) + ")"; case 5: return e(STR) + ".replace(" + e(STR) + ", " + e(STR) + ")[:40]"; case 6: return "','.join(" + e(LS) + ")"; case 7: return "f'{" + v_or(INT) + "}-{" + v_or(FLT) + ":.3f}|{" + v_or(STR) + ":>8}'"; case 8: return e(STR) + ".strip()"; case 9: return e(LS) + "[" + e(INT) + "]"; case 10: return e(TIS) + "[1]"; case 11: return "repr(" + e((Ty[]){STR, LS, FLT, OBJ}[R(4)]) + ")"; case 12: return e(STR) + "[::" + S(R(2) ? -1 : 2) + "]"; case 13: return "f'{" + v_or(INT) + ":" + string((const char*[]){"5", "05", "+", "x", ",", "<6", "^7"}[R(7)]) + "}'"; case 14: return e(STR) + ".zfill(" + S(R(8)) + ")"; case 15: return "chr(97 + " + e(INT) + " % 26)"; case 16: return e(OBJ) + ".name()"; case 17: return e(STR) + ".center(" + S(R(12)) + ", '*')"; case 18: return "max(" + e(LS) + ")"; default: return "str(" + e(OBJ) + " + " + e(OBJ) + ")"; }
      case LI: switch (R(11)) { case 0: return "[" + e(INT) + ", " + e(INT) + "]"; case 1: return "(" + e(LI) + " + " + e(LI) + ")[:20]"; case 2: return "sorted(" + e(LI) + ")"; case 3: return e(LI) + "[" + S(R(5) - 2) + ":" + S(R(6)) + "]"; case 4: return "[q * 2 for q in " + e(LI) + " if q " + (R(2) ? "> 0" : "% 2 == 0") + "]"; case 5: return "list(range(" + e(INT) + " % 7))"; case 6: return "[len(w) for w in " + e(LS) + "]"; case 7: return "list(" + e(DSI) + ".values())"; case 8: return "[i + j for i, j in zip(" + e(LI) + ", " + e(LI) + ")]"; case 9: return "[i * v % 97 for i, v in enumerate(" + e(LI) + ")]"; default: return "list(reversed(" + e(LI) + "))"; }
      case LS: switch (R(7)) { case 0: return e(STR) + ".split(" + string((const char*[]){"", "','", "' '"}[R(3)]) + ")"; case 1: return "[" + e(STR) + ", " + e(STR) + "]"; case 2: return "[c for c in " + e(STR) + "[:9]]"; case 3: return "sorted(" + e(LS) + ")"; case 4: return "list(" + e(DSI) + ")"; case 5: return "[str(q) for q in " + e(LI) + "]"; default: return "(" + e(LS) + " + " + e(LS) + ")[:12]"; }
      case DSI: switch (R(3)) { case 0: return "{" + e(STR) + ": " + e(INT) + ", 'a': " + e(INT) + "}"; case 1: return "{k: len(k) for k in " + e(LS) + "}"; default: return lit(DSI); }
      case TIS: return "(" + e(INT) + ", " + e(STR) + ")";
      case OPTI: return R(2) ? e(DSI) + ".get(" + e(STR) + ")" : lit(OPTI);
      case OBJ: return R(3) ? lit(OBJ) : "Base(" + e(INT) + ")";
      default: return "0";
    }
  }
  string v_or(Ty t) { string v = pick(t); return v.empty() ? (t == STR ? "\"lit\"" : lit(t)) : v; }
  vector<string> reuse = {"lines", "items", "words", "card", "target", "random", "go", "field", "stack", "find", "mouse", "ticks", "me"};   // built-in names a handler may take for itself
  string fresh(Ty t) { string n = "v" + S(nid++); if (!stack_mode && !reuse.empty() && R(6) == 0) { n = reuse.back(); reuse.pop_back(); } vars.push_back({n, t}); return n; }
  // A block whose new variables disappear afterwards (they may not be definitely assigned).
  template <class F> void scope(F f) { size_t n = vars.size(); ind++; f(); ind--; vars.resize(n); }
  void block(int d) { int n = 1 + R(3); for (int i = 0; i < n; i++) stmt(d); }
  void stmt(int d) {
    if (--budget < 0) { line("pass"); return; }
    if (R(4) == 0 && extra()) return;
    int k = R(d > 0 ? 26 : 14);
    switch (k) {
      case 0: case 1: case 2: { Ty t = (Ty)R(NTY); string e = E(t, depth_limit); string n = fresh(t); vars.pop_back(); line(n + (t == LI || t == LS || t == DSI || t == OPTI || t == OBJ ? string(": ") + kAnn[t] : string()) + " = " + e); vars.push_back({n, t}); return; }
      case 3: case 4: { Ty t = (Ty)R(NTY); string v = pick(t); if (v.empty()) { line("print(" + E(INT, 2) + ")"); return; } line(v + " = " + E(t, depth_limit)); return; }
      case 5: { string v = pick(INT); if (v.empty()) { line("pass"); return; } line(v + string((const char*[]){" += ", " -= ", " //= ", " %= ", " ^= "}[R(5)]) + E(INT, 2)); return; }
      case 6: { string v = pick(LI); if (v.empty()) { line("print(" + E(STR, 2) + ")"); return; } switch (R(8)) { case 0: line("if len(" + v + ") < 20: " + v + ".append(" + E(INT, 2) + ")"); break; case 1: line(v + ".insert(" + S(R(5) - 2) + ", " + E(INT, 1) + ")"); break; case 2: line("print(" + v + ".pop(" + (R(2) ? "" : S(R(4) - 2)) + "))"); break; case 3: line(v + ".sort(" + (R(2) ? "reverse=" + E(BOOL, 1) : "") + ")"); break; case 4: line(v + "[" + E(INT, 1) + "] = " + E(INT, 2)); break; case 5: line(v + ".reverse()"); break; case 6: line("del " + v + "[" + E(INT, 1) + "]"); break; default: line(v + ".remove(" + E(INT, 1) + ")"); } return; }
      case 7: { string v = pick(DSI); if (v.empty()) { line("print(" + E(FLT, 2) + ")"); return; } switch (R(5)) { case 0: line(v + "[" + E(STR, 1) + "[:6]] = " + E(INT, 2)); break; case 1: line("print(" + v + ".pop(" + E(STR, 1) + ", -1))"); break; case 2: line("del " + v + "[" + E(STR, 1) + "]"); break; case 3: line(v + "['a'] = " + v + ".get('a', 0) + 1"); break; default: line("print(" + v + ".setdefault(" + E(STR, 1) + "[:4], " + E(INT, 1) + "))"); } return; }
      case 8: case 9: case 10: { int n = 1 + R(3); string s = "print("; for (int i = 0; i < n; i++) s += (i ? ", " : "") + E((Ty)R(NTY), depth_limit); line(s + ")"); return; }
      case 11: { string v = pick(OBJ); if (v.empty()) { line("print(" + E(OBJ, 1) + ")"); return; } line(R(2) ? v + ".n += " + E(INT, 1) : v + ".bump(" + E(INT, 1) + ")"); return; }
      case 12: { string a = pick(INT), b = pick(STR); if (a.empty() || b.empty()) { line("pass"); return; } line(a + ", " + b + " = " + E(TIS, 2)); return; }
      case 13: { string v = pick(OPTI); if (v.empty()) { line("assert " + E(BOOL, 2) + ", " + E(STR, 1)); return; } line("if " + v + " is not None:"); scope([&] { line("print(" + v + " + 1)"); }); return; }
      case 14: case 15: line("if " + E(BOOL, 2) + ":"); scope([&] { block(d - 1); }); if (R(2)) { if (R(2)) { line("elif " + E((Ty[]){BOOL, INT, STR}[R(3)], 2) + ":"); scope([&] { block(d - 1); }); } line("else:"); scope([&] { block(d - 1); }); } return;
      case 16: case 17: {
        int q = R(5); string it, tg; Ty t = INT; if (q == 0) it = "range(" + S(R(5)) + ")"; else if (q == 1) { it = E(LI, 1) + "[:5]"; } else if (q == 2) { it = E(STR, 1) + "[:4]"; t = STR; } else if (q == 3) { it = E(LS, 1) + "[:4]"; t = STR; } else { it = "sorted(" + E(DSI, 1) + ")"; t = STR; }
        size_t n0 = vars.size(); tg = "v" + S(nid++); line("for " + tg + " in " + it + ":"); vars.push_back({tg, t}); ind++; loop++; block(d - 1); if (R(5) == 0) { line("if " + E(BOOL, 1) + ":"); scope([&] { line(R(2) ? "break" : "continue"); }); } loop--; ind--; vars.resize(n0); return;
      }
      case 18: { string c = "w" + S(nid++); line(c + " = " + S(1 + R(4))); line("while " + c + " > 0:"); ind++; loop++; line(c + " -= 1"); size_t n0 = vars.size(); block(d - 1); vars.resize(n0); loop--; ind--; return; }
      case 19: case 20: case 21: {
        static const char* ex[] = {"IndexError", "KeyError", "ZeroDivisionError", "ValueError", "(IndexError, KeyError)", "LookupError", "ArithmeticError", "Exception", "AssertionError", "AppErr", "NotImplementedError", "OverflowError", "TypeError", "(NameError, AttributeError)", "RecursionError"};
        line("try:"); scope([&] { block(d - 1); if (R(4) == 0) line("raise " + string((const char*[]){"ValueError('rv')", "AppErr(3)", "KeyError('kk')", "RuntimeError('re')", "NotImplementedError('ni')", "OverflowError('ov')", "TypeError('ty')", "NameError('na')", "AttributeError('at')", "RecursionError('rc')"}[R(10)])); });
        int n = 1 + R(2); for (int i = 0; i < n; i++) { string nm = "e" + S(nid++); line("except " + string(ex[R(15)]) + " as " + nm + ":"); scope([&] { line("print('caught', " + nm + ")"); if (R(3) == 0) block(d - 1); if (R(6) == 0) line("raise"); }); }
        if (R(8) == 0) { line("except:"); scope([&] { line("print('anything')"); }); }
        if (R(3) == 0) { line("else:"); scope([&] { block(d - 1); }); }
        if (R(3) == 0) { line("finally:"); scope([&] { line("print('fin')"); }); }
        return;
      }
      case 24: case 25: {                       // leaving a try block early
        line("try:"); scope([&] { stmt(d - 1); string out = loop && R(2) ? (R(2) ? "break" : "continue") : ret == NTY ? string("return") : "return " + E(ret, 2); line("if " + E(BOOL, 1) + ":"); scope([&] { line(out); }); stmt(d - 1); });
        if (R(3) == 0) { line("except ZeroDivisionError:"); scope([&] { stmt(d - 1); }); }
        line("finally:"); scope([&] { line("print('leaving', " + E(INT, 1) + ")"); }); return;
      }
      case 22: if (loop && R(2)) { line("if " + E(BOOL, 1) + ":"); scope([&] { line(R(2) ? "break" : "continue"); }); } else line("print(" + E(LI, 2) + ", " + E(LS, 2) + ")"); return;
      default: line("print(" + E(STR, 3) + ")"); return;
    }
  }
  void classes() {
    o += "class Pair:\n    def __init__(self, k: int, s: str):\n        self.k = k\n        self.s = s\n    def __lt__(self, o: 'Pair') -> bool:\n        return self.k < o.k\n    def __repr__(self) -> str:\n        return str(self.k) + self.s[:2]\n\n";
    o += "import math\n\ndef _kw(a: int, b: int = 3, c: str = 'x') -> int:\n    return a % 1000 * 2 - b + len(c)\n\ndef _half(x: int) -> int:\n    return x // 2\n\ndef maybe(n: int) -> int:\n    q = 5 if n % 2 == 0 else None\n    return 0 if q is None else q + n % 3\n\n";
    o += "class AppErr(Exception):\n    def __init__(self, code: int):\n        super().__init__('app ' + str(code))\n        self.code = code\n\n";
    o += "class Base:\n    tag = 'b'\n    def __init__(self, n: int):\n        self.n = n\n    def val(self, k: int) -> int:\n        return self.n + k\n    def name(self):\n        return self.tag + str(self.n)\n    def bump(self, k: int):\n        self.n += k\n        if self.n > 500:\n            raise AppErr(self.n)\n    def __repr__(self):\n        return self.name()\n    def __eq__(self, o):\n        return self.n == o.n\n    def __add__(self, o: 'Base'):\n        return Base((self.n + o.n) % 1000)\n\n";
    o += "class Left(Base):\n    def __init__(self, n: int):\n        super().__init__(n * 2 % 1000)\n        self.xs = [n]\n    def val(self, k: int):\n        self.xs.append(k)\n        return sum(self.xs[-3:])\n    def name(self):\n        return 'L' + super().name()\n\n";
    o += "class Right(Base):\n    def val(self, k: int):\n        if k == 0:\n            raise ZeroDivisionError('right')\n        return self.n // k\n    def __str__(self):\n        return '<' + repr(self) + '>'\n\n";
  }
  void function(int i) {
    Fn f; f.n = "f" + S(i); int n = R(4); for (int k = 0; k < n; k++) f.ps.push_back((Ty)R(NTY)); f.ret = (Ty)R(NTY);
    string h = "def " + f.n + "("; vars.clear(); for (int k = 0; k < n; k++) { string p = "p" + S(k); h += (k ? ", " : "") + p + ": " + kAnn[f.ps[k]]; vars.push_back({p, f.ps[k]}); }
    line(h + ") -> " + kAnn[f.ret] + ":"); ind++; budget = 10; ret = f.ret; size_t n0 = vars.size(); block(2); if (R(3) == 0) { line("if " + E(BOOL, 2) + ":"); scope([&] { line("return " + E(f.ret, 2)); }); } line("return " + E(f.ret, 2)); vars.resize(n0); ind--; o += "\n"; fns.push_back(f);
  }
  string program(u64 seed) {
    r.s = seed * 7919 + 13; classes(); int n = 1 + R(3); for (int i = 0; i < n; i++) function(i);
    vars.clear(); ret = NTY; line("def main():"); ind++; int parts = 3 + R(4);
    for (int i = 0; i < parts; i++) { size_t n0 = vars.size(); line("try:"); ind++; budget = 14; int k = 2 + R(4); for (int q = 0; q < k; q++) stmt(3); ind--; vars.resize(n0); string nm = "x" + S(i); line("except Exception as " + nm + ":"); ind++; line("print('part " + S(i) + "', " + nm + ")"); ind--; }
    ind--; return o;
  }
};
// Random stacks: several backgrounds, cards, parts and scripts whose handlers trace the path, navigate, forward and send.
struct StackGen {
  Rng r; string x; int R(int n) { return (int)r.below(n); } string S(int n) { return std::to_string(n); }
  vector<string> msgs = {"mouse_up", "mouse_up", "mouse_up", "mouse_down", "mouse_down", "ping", "calc", "open_card", "close_card", "idle", "key_down", "open_stack", "mouse_enter"}; vector<string> parts_names, card_names, targets; int nstacks = 1; bool home = false;
  Gen g;
  string expr(Ty t) { g.r.s = r.below(1000000007) + 1; g.stack_mode = true; g.depth_limit = 2; return g.E(t, 2); }
  string num() { return S(R(340) - 10); }
  string color() { static const char* c[] = {"'red'", "'#1c6fd4'", "'none'", "'#00800080'", "'gold'", "'auto'", "'black'"}; return c[R(7)]; }
  string canvas() { return R(3) ? "this_card()" : "this_background()"; }
  string obj() { static const char* o[] = {"this_card()", "this_stack()", "this_background()", "bg_button('B')", "bg_field('per')", "bg_field('shared')", "card_at(0)", "card('card1')", "background('bg0')", "me", "target()"}; return o[R(11)]; }
  // Rarer things a handler may do. '\n' separates lines; every line is indented by the caller.
  int uniq = 0;
  string rare() { string t = rare_text(), o, u = S(uniq++); for (size_t i = 0; i < t.size(); i++) if (t[i] == '@') o += u; else o += t[i]; return o; }
  string rare_text() {          // '@' makes a variable's name unique
    
    string pt = num() + ", " + num() + ", " + num() + ", " + num(), pen = ", " + color() + (R(2) ? ", " + S(R(6)) : "");
    auto q = [&](std::initializer_list<const char*> l) { return string(*(l.begin() + R((int)l.size()))); };
    switch (R(49)) {
      case 0: return "b@ = bg_button('B')\nprint(b@.id, b@.kind, b@.rect, b@.width, b@.height, b@.top, b@.left, b@.style, b@.enabled, b@.visible, b@.label, b@.text_size, b@.text_style, b@.font, b@.align, b@.fill, b@.color, b@.border, b@.radius)";
      case 1: return "f@ = bg_field('per')\nprint(f@.scroll, f@.lock_text, f@.wrap, f@.font, f@.align, f@.text_size, f@.rect, f@.text[:20])";
      case 2: return "bg_button('B').style = " + q({"'shadow'", "'checkbox'", "'radio'", "'link'", "'opaque'", "'rectangle'", "'transparent'", "'scrolling'"});
      case 3: return "bg_field('per').style = " + q({"'shadow'", "'scrolling'", "'opaque'", "'rectangle'", "'transparent'", "'radio'"});
      case 4: return string(R(2) ? "bg_button('B')" : "bg_field('per')") + ".font = " + q({"'Chicago'", "'GENEVA'", "'new york'", "'Times'", "'Helvetica'", "'Courier'", "'Monaco'", "'serif'", "'Papyrus'"});
      case 5: return string(R(2) ? "bg_button('B')" : "bg_field('per')") + "." + q({"fill", "color", "border"}) + " = " + color();
      case 6: return string(R(2) ? "bg_button('B')" : "bg_field('per')") + ".text_style = " + q({"'bold'", "'italic underline'", "'plain'", "'wavy'"});
      case 7: return string(R(2) ? "bg_button('B')" : "bg_field('per')") + "." + q({"text_size", "radius", "border_width", "width", "height", "top"}) + " = " + S(R(60) - 5);
      case 8: return "bg_field('per')." + q({"scroll = 40", "scroll = 99999", "wrap = not bg_field('per').wrap", "align = 'center'", "align = 'right'", "lock_text = not bg_field('per').lock_text"});
      case 9: return "bg_button('B')." + q({"enabled", "visible", "auto_hilite", "hilite"}) + " = " + (R(3) ? "True" : "False");
      case 10: return "l@, t@, rr@, bb@ = bg_button('B').rect\nbg_button('B').rect = (l@, t@, rr@ + " + S(R(9) - 4) + ", bb@)";
      case 11: return "bg_button('B').label = " + expr(STR) + "[:12]"; case 12: return "this_card().name = 'n' + " + expr(STR) + "[:4]";
      case 13: return "print(find(" + q({"'text'", "'a'", "'card'", "'zzz'"}) + "))"; case 14: return "print(answer(" + expr(STR) + ", 'Yes', 'No'))"; case 15: return "print(ask('Name?', " + expr(STR) + "))"; case 16: return "beep()\nwait(" + S(R(70)) + ")\nprint(ticks())"; case 17: return "print(today(), clock_time())";
      case 18: return "print(items(" + expr(STR) + "), words(" + expr(STR) + "), lines(" + expr(STR) + "))"; case 19: return "print(set_word('a b c', " + S(R(5) - 1) + ", " + expr(STR) + "))"; case 20: return "print(set_item('a,b', " + S(R(4) - 1) + ", 'Z'), set_line('x\\ny', " + S(R(4) - 1) + ", 'Q'))";
      case 21: return R(2) ? "go_first()" : "go_last()"; case 22: return "if this_stack().card_count < 9:\n    c@ = make_card()\n    c@.name = 'made' + str(this_stack().card_count)"; case 23: return "print(card('card0').name, card_at(1).field('per').text[:9], this_stack().card_count)";
      case 24: return canvas() + ".paint_line(" + pt + pen + ")"; case 25: return canvas() + ".paint_rect(" + pt + pen + ")"; case 26: return canvas() + ".paint_oval(" + pt + pen + ")"; case 27: return canvas() + ".paint_round(" + pt + ", " + S(R(20)) + pen + ")"; case 28: return canvas() + ".paint_poly([(" + num() + ", " + num() + "), (" + num() + ", " + num() + "), (" + num() + ", " + num() + ")], " + color() + ")"; case 29: return canvas() + ".paint_poly([(" + num() + ".25, " + num() + ".5), (" + num() + ".75, 3.0), (1.0, " + num() + ".125)], " + color() + ")";
      case 30: return canvas() + ".paint_text(" + num() + ", " + num() + ", " + expr(STR) + "[:9]" + (R(2) ? ", " + color() + ", " + S(6 + R(30)) + (R(2) ? ", 'Times'" : "") : "") + ")"; case 31: return canvas() + ".paint_fill(" + num() + ", " + num() + ", " + color() + ")"; case 32: return R(3) ? "print(" + canvas() + ".paint_pixel(" + num() + ", " + num() + "))" : canvas() + ".paint_clear()"; case 33: return canvas() + ".paint_image(" + q({"'pic'", "'pic'", "'no' + 'pic'"}) + ", " + num() + ", " + num() + ")";
      case 34: return "choose(" + q({"'pencil'", "'brush'", "'eraser'", "'line'", "'rect'", "'round'", "'oval'", "'bucket'"}) + ")\npen('" + q({"red", "#00a0ff80", "black"}) + "', " + S(1 + R(12)) + ", " + (R(2) ? "True" : "False") + ")\ndrag(" + pt + ")\nchoose('browse')";
      case 35: return "w@: list[Object] = [" + obj() + ", " + obj() + "]\no@ = w@[" + S(R(2)) + "]\nif isinstance(o@, Button):\n    print('button', o@.label)\nelif isinstance(o@, Field):\n    print('field', o@.text[:9])\nelif isinstance(o@, Card):\n    print('card', o@.index)\nelif isinstance(o@, Background):\n    print('background', o@.name)\nelif isinstance(o@, Stack):\n    print('stack', o@.card_count)";
      case 36: return "things@: list[Object] = [me, target(), this_card(), bg_button('B')]\nprint([q@.kind for q@ in things@])"; case 37: return "b@ = button('btn' + str(" + S(R(3)) + "))\nb@.hilite = not b@.hilite"; case 38: return "f@ = field('fld' + str(" + S(R(3)) + "))\nf@.text += " + expr(STR) + "[:5]"; case 39: return "cd_button('btn' + str(" + S(R(3)) + ")).top += 3\nprint(cd_field('fld' + str(" + S(R(3)) + ")).text)";
      case 40: return "w@ = lookup(" + S(R(3)) + ")\nif w@ is not None:\n    print(w@)"; case 41: return "note(" + expr(BOOL) + ", " + expr(FLT) + ", " + expr(STR) + ")"; case 42: return "print(" + expr((Ty)R(NTY)) + ", " + expr((Ty)R(NTY)) + ")"; case 43: return "kept.append(" + expr(INT) + ")\nif len(kept) > 8:\n    kept.clear()\nprint(kept)"; case 44: return "x@ = y@ = " + expr(INT) + " % 100\nprint(x@, y@, _mine(x@))";
      case 46: return "x@, y@ = " + q({"mouse_loc()", "click_loc()"}) + "\nprint(x@ // 10, y@ // 10, mouse())"; case 47: return "print(mouse_loc() == click_loc(), click_loc()[" + S(R(2)) + "])"; case 48: return "bg_button('B').palette = " + string(R(3) ? "True" : "False");
      default: return "saved@ = " + expr((Ty)(R(2) ? LI : LS)) + "\nfor k@ in range(3):\n    try:\n        print(saved@[k@ * " + S(R(3)) + "])\n    except IndexError as e@:\n        print(e@)";
    }
  }
  static string indent(const string& t, const string& in) { string o = in; for (char c : t) { o += c; if (c == '\n') o += in; } return o + "\n"; }
  string act(int d, const string& m, bool& ended) {
    string in(8 + d * 4, ' '); ended = false;
    if (R(2)) { string t = rare(); return R(6) ? in + "try:\n" + indent(t, in + "    ") + in + "except " + string(R(2) ? "TaroError" : "Exception") + " as bad:\n" + in + "    print('refused', bad)\n" : indent(t, in); }
    if (R(9) == 0 && m != "calc") { ended = true; return in + (R(2) ? "go_next()\n" : R(2) ? "go_prev()\n" : "go(card_at(" + S(R(3)) + "))\n") + in + "forward()\n"; }
    switch (R(17)) {
      case 0: return in + "print('" + m + "', me.name, target().name, hits)\n"; case 1: return in + "global hits\n" + in + "hits += 1\n"; case 2: return in + "go_next()\n"; case 3: return in + "go_prev()\n"; case 4: ended = true; return in + "forward()\n"; case 5: return in + "ping(" + S(R(5)) + ")\n";
      case 6: return in + "print(calc(" + S(R(9)) + ", " + S(R(9)) + "))\n"; case 7: return in + "send(" + (R(2) ? "this_card()" : R(2) ? "this_stack()" : "this_background()") + ", 'ping', " + S(R(5)) + ")\n"; case 8: return in + "bg_field('shared').text = this_card().name + str(ticks())\n"; case 9: return in + "bg_field('per').text = bg_field('per').text[-6:] + '" + string(1, (char)('a' + R(26))) + "'\n";
      case 10: return in + "if hits % " + S(2 + R(3)) + " == 0:\n" + in + "    print('even', this_card().index)\n"; case 11: return in + "global shared_total\n" + in + "shared_total += random(" + S(2 + R(50)) + ")\n" + in + "print(shared_total)\n"; case 12: return in + "try:\n" + in + "    print(10 // (hits % 3))\n" + in + "except ZeroDivisionError as e:\n" + in + "    log.append(str(e))\n"; case 13: return in + "log.append(me.name + target().name)\n"; case 14: return R(3) ? in + "go_back()\n" : in + "go(card_at(" + S(R(3)) + "))\n"; case 15: return nstacks > 1 && R(2) ? in + "go(stack('S" + S(R(nstacks)) + "'))\n" : in + "bg_button('B').hilite = not bg_button('B').hilite\n";
      default: return R(4) ? in + "bg_button('B').left = 10 + hits % 50\n" : R(2) ? in + "raise ValueError('oops ' + str(hits))\n" : in + "try:\n" + in + "    remove_card()\n" + in + "except TaroError as e:\n" + in + "    print(e)\n";
    }
  }
  string script(const string& kind) {
    if (R(3) == 0 && kind != "stack") return "";
    string s = "import math\nhits = 0\nlog: list[str] = []\nkept: list[int] = []\ndef _mine(n: int, by: int = 2) -> int:\n    return n * by\n"; int n = kind == "stack" ? 4 : 1 + R(3); vector<string> used; if (kind == "stack") { s += "def ping(n: int):\n    global hits\n    hits += n\n    print('ping stack', n, me.name, target().name)\n"; used.push_back("ping"); s += "def calc(a: int, b: int) -> int:\n    return a * b + hits\n"; used.push_back("calc"); }
    for (int i = 0; i < n; i++) {
      string m = msgs[R((int)msgs.size())]; bool dup = false; for (auto& u : used) if (u == m) dup = true; if (dup) continue; used.push_back(m);
      string sig = m == "ping" ? "ping(n: int)" : m == "calc" ? "calc(a: int, b: int) -> int" : m == "key_down" ? "key_down(key)" : m; if (sig.find('(') == string::npos) sig += "()";
      s += "def " + sig + ":\n    if depth_guard(1):\n        return" + string(m == "calc" ? " 0" : "") + "\n    try:\n"; bool ended = false, g = false; string body; int k = 1 + R(4);
      for (int q = 0; q < k && !ended; q++) { string a = act(0, m, ended); if (m == "calc" && a.find("forward") != string::npos) { ended = false; continue; } body += a; (void)g; }
      // one global statement per name, at the top
      string gl; for (const char* nm : {"hits", "shared_total"}) { string pat = "        global " + string(nm) + "\n"; size_t p; bool any = false; while ((p = body.find(pat)) != string::npos) { body.erase(p, pat.size()); any = true; } if (any) gl += "    global " + string(nm) + "\n"; }
      size_t tr = s.rfind("    try:\n"); s.insert(tr, gl); if (body.empty()) body = "        pass\n"; s += body; s += "    finally:\n        depth_guard(-1)\n"; if (m == "calc" ) s += "    return a - b\n";
    }
    return s;
  }
  static string esc(const string& s) { string o; for (char c : s) { if (c == '&') o += "&amp;"; else if (c == '<') o += "&lt;"; else o += c; } return o; }
  string dirname; int files = 0;
  void scr(const string& kind) { string s = script(kind); if (s.empty()) return; if (R(6) == 0) { string f = "f" + S(files++) + ".py"; write_file(dirname + "/" + f, s); x += "<script src=\"" + f + "\"/>\n"; } else x += "<script>\n" + esc(s) + "</script>\n"; }
  string looks(bool button) {
    string o; auto add = [&](const char* k, const string& v) { o += string(" ") + k + "=\"" + v + "\""; }; static const char* fonts[] = {"sans", "serif", "mono", "Chicago", "Geneva", "New York", "Times", "Helvetica", "Courier", "Monaco"}; static const char* cols[] = {"#fff0c2", "auto", "none", "teal", "#c0362c80"};
    for (int i = R(4); i > 0; i--) switch (R(button ? 13 : 11)) {
      case 0: if (o.find(" font=") == string::npos) add("font", fonts[R(10)]); break; case 1: if (o.find(" fill=") == string::npos) add("fill", cols[R(5)]); break; case 2: if (o.find(" color=") == string::npos) add("color", cols[R(5)]); break; case 3: if (o.find(" border=") == string::npos) add("border", cols[R(5)]); break; case 4: if (o.find(" radius=") == string::npos) add("radius", S(R(20))); break; case 5: if (o.find(" border_width=") == string::npos) add("border_width", S(R(5))); break; case 6: if (o.find(" text_size=") == string::npos) add("text_size", S(8 + R(24))); break; case 7: if (o.find(" text_style=") == string::npos) add("text_style", (const char*[]){"bold", "italic", "bold underline", "plain"}[R(4)]); break; case 8: if (o.find(" align=") == string::npos) add("align", (const char*[]){"left", "center", "right"}[R(3)]); break; case 9: if (o.find(" visible=") == string::npos) add("visible", R(3) ? "true" : "false"); break;
      case 10: if (button) { if (o.find(" enabled=") == string::npos) add("enabled", R(2) ? "true" : "false"); } else if (o.find(" wrap=") == string::npos) add("wrap", R(2) ? "true" : "false"); break;
      case 11: if (o.find(" palette=") == string::npos) add("palette", R(3) ? "true" : "false"); break;
      default: { const char* k = (const char*[]){"hilite", "auto_hilite", "label", "family"}[R(4)]; if (o.find(string(" ") + k + "=") == string::npos) add(k, k[0] == 'l' ? "Label " + S(R(9)) : k[0] == 'f' ? S(R(3)) : R(2) ? "true" : "false"); }
    }
    return o;
  }
  string bstyle() { return (const char*[]){"transparent", "opaque", "rectangle", "roundrect", "shadow", "default", "link", "checkbox", "radio"}[R(9)]; }
  string fstyle() { return (const char*[]){"transparent", "opaque", "rectangle", "roundrect", "shadow", "scrolling"}[R(6)]; }
  string fill_attr() { return R(4) ? "" : string(" fill=\"") + (const char*[]){"#eef", "none", "auto", "#203040"}[R(4)] + "\""; }
  void picture(const string& f, int w, int h) { Image im; im.init(w, h, 0); im.alpha = true; u32 c = 0xFF000000u | (u32)r.below(0x1000000); for (int y = 0; y < h; y++) for (int q = 0; q < w; q++) if ((q / 7 + y / 5) % 3) im.px[(size_t)y * w + q] = (q * 255 / w) % 200 < 100 ? c : (c & 0xFFFFFF) | 0x80000000u; write_file(dirname + "/" + f, png_encode(im)); }
  string stack(int si) {
    x = "<stack format=\"1\" name=\"S" + S(si) + "\" width=\"320\" height=\"240\" theme=\"" + (const char*[]){"light", "dark", "classic"}[R(3)] + "\"" + fill_attr() + ">\n"; scr("stack"); x += "<image id=\"pic\" src=\"pic.png\"/>\n"; int nb = 1 + R(2); vector<int> per;
    for (int b = 0; b < nb; b++) { x += "<background id=\"b" + S(b) + "\" name=\"bg" + S(b) + "\"" + fill_attr() + ">\n"; scr("bg"); if (R(4) == 0) x += "<paint src=\"layer.png\"/>\n"; x += "<field id=\"bs" + S(b) + "\" name=\"shared\" rect=\"10,200,150,230\" shared=\"true\" lock_text=\"true\" style=\"" + fstyle() + "\"" + looks(false) + "/><field id=\"bp" + S(b) + "\" name=\"per\" rect=\"160,200,310,230\" style=\"" + fstyle() + "\"" + looks(false) + "/><button id=\"bb" + S(b) + "\" name=\"B\" rect=\"10,160,90,190\" style=\"" + bstyle() + "\"" + looks(true) + ">\n"; scr("part"); x += "</button>\n</background>\n"; }
    int nc = 3 + R(3);
    for (int c = 0; c < nc; c++) {
      int b = R(nb); x += "<card id=\"c" + S(c) + "\" name=\"card" + S(c) + "\" background=\"b" + S(b) + "\"" + fill_attr() + ">\n"; scr("card"); if (R(6) == 0) x += "<paint src=\"layer.png\"/>\n"; if (R(2)) x += "<fieldtext field=\"bp" + S(b) + "\">start " + S(c) + "</fieldtext>\n"; int np = R(4);
      for (int p = 0; p < np; p++) {
        string pos = S(10 + p * 100) + "," + S(20 + R(60)) + "," + S(90 + p * 100) + "," + S(100 + R(40)); bool btn = R(3);
        x += btn ? "<button id=\"p" + S(c) + S(p) + "\" name=\"btn" + S(p) + "\" rect=\"" + pos + "\" style=\"" + bstyle() + "\"" + looks(true) + ">\n" : "<field id=\"p" + S(c) + S(p) + "\" name=\"fld" + S(p) + "\" rect=\"" + pos + "\" style=\"" + fstyle() + "\"" + looks(false) + (R(4) ? "" : " lock_text=\"true\"") + ">\n<text>text " + S(p) + "</text>"; scr("part"); x += btn ? "</button>\n" : "</field>\n";
      }
      x += "</card>\n";
    }
    x += "</stack>\n"; return x;
  }
  void run(u64 seed, const string& dir) {
    r.s = seed * 104729 + 7; nstacks = 1 + R(3); home = R(2); dirname = dir; picture("pic.png", 5 + R(40), 5 + R(40)); picture("layer.png", 320, 240);
    string p = "<project format=\"1\" name=\"P\" start=\"S0\">\n";
    for (int i = 0; i < nstacks; i++) { string t = stack(i); write_file(dir + "/s" + S(i) + ".xml", t); p += "<stack src=\"s" + S(i) + ".xml\"/>\n"; }
    Gen k; k.r.s = seed; k.classes(); write_file(dir + "/home.xml", "<stack format=\"1\" name=\"Home\" home=\"true\" width=\"320\" height=\"240\"><script>\n" + esc(k.o) + "guard = 0\ndef depth_guard(n: int) -> bool:\n    global guard\n    guard += n\n    if guard > 12:\n        guard -= n\n        return True\n    return False\ndef ping(n: int):\n    print('ping home', n, target().name)\ndef calc(a: int, b: int) -> int:\n    return -1\ndef note(a: bool, b: float, c: str):\n    print('note', a, b, c)\ndef lookup(n: int) -> Optional[str]:\n    return 'found' if n == 1 else None\n</script><background id=\"b\"/><card id=\"c\" name=\"hm\" background=\"b\"><script>\ndef mouse_up():\n    go_back()\n</script></card></stack>\n");
    p += "<stack src=\"home.xml\"/>\n"; write_file(dir + "/project.xml", p + "</project>\n");
    string e = "<input format=\"1\"" + string(R(2) ? " date=\"2024-02-2" + S(R(10)) + (R(2) ? "T23:59:0" + S(R(10)) : "") + "\"" : "") + ">\n"; int n = 12 + R(20);
    for (int i = 0; i < n; i++) {
      string xy = "x=\"" + S(R(330)) + "\" y=\"" + S(R(250)) + "\"", sh = R(5) ? "" : " shift=\"true\""; e += i ? "" : "";
      switch (R(17)) {
        case 0: case 1: case 2: e += "<click " + xy + sh + "/>\n"; break; case 3: e += "<click x=\"" + S(20 + R(3) * 100) + "\" y=\"" + S(60 + R(30)) + "\"/>\n"; break; case 4: e += "<mouse_move " + xy + "/>\n"; break; case 5: e += "<tick" + (R(2) ? " n=\"" + S(1 + R(3)) + "\"" : string()) + "/>\n"; break; case 6: e += "<type>" + string(1, (char)('a' + R(26))) + (R(2) ? "b\n" : "é ") + "</type>\n"; break;
        case 7: e += "<key name=\"" + string((const char*[]){"left", "right", "home", "end", "tab", "return", "backspace", "up", "down", "delete", "escape", "select_all"}[R(12)]) + "\"" + sh + "/>\n"; break;
        case 8: e += "<send target=\"S" + S(R(nstacks)) + "/c" + S(R(4)) + "\" message=\"ping\"><arg type=\"int\">" + S(R(9)) + "</arg></send>\n"; break; case 9: e += "<mouse_down " + xy + sh + "/>\n<mouse_up " + xy + "/>\n"; break; case 10: e += "<wheel " + xy + " n=\"" + S(R(60) - 20) + "\"/>\n"; break;
        case 11: e += "<send target=\"S" + S(R(nstacks)) + "\" message=\"note\"><arg type=\"bool\">" + string(R(2) ? "true" : "false") + "</arg><arg type=\"float\">" + S(R(100)) + ".5</arg><arg type=\"str\">hi é</arg></send>\n"; break; case 12: e += "<reply>" + string((const char*[]){"Yes", "No", "", "Ann"}[R(4)]) + "</reply>\n"; break; case 13: e += "<save name=\"v" + S(i) + "\"/>\n"; break;
        case 14: case 15: e += "<tool name=\"" + string((const char*[]){"pencil", "brush", "eraser", "line", "rect", "round", "oval", "bucket"}[R(8)]) + "\"" + (R(2) ? " color=\"#a0408080\"" : "") + (R(2) ? " width=\"" + S(1 + R(15)) + "\"" : string()) + (R(2) ? string(" filled=\"") + (R(2) ? "true" : "false") + "\"" : string()) + (R(2) ? string(" layer=\"") + (R(2) ? "card" : "background") + "\"" : string()) + "/>\n<mouse_down " + xy + "/><mouse_move x=\"" + S(R(320)) + "\" y=\"" + S(R(240)) + "\"/><mouse_up x=\"" + S(R(320)) + "\" y=\"" + S(R(240)) + "\"/>\n<tool name=\"browse\"/>\n"; break;
        default: e += "<snap name=\"s" + S(i) + "\"/>\n";
      }
    }
    write_file(dir + "/input.xml", e + "<snap name=\"end\"/>\n</input>\n");
  }
};
}  // namespace
int main(int argc, char** argv) {
  i64 seed;
  if (argc >= 3 && !strcmp(argv[1], "program") && parse_int(argv[2], &seed) == ParseNum::Ok) { Gen g; string s = g.program((u64)seed); fwrite(s.data(), 1, s.size(), stdout); return 0; }
  if (argc >= 4 && !strcmp(argv[1], "programs") && parse_int(argv[2], &seed) == ParseNum::Ok) { i64 n; if (argc < 5 || parse_int(argv[3], &n) != ParseNum::Ok) return 2; for (i64 i = 0; i < n; i++) { Gen g; write_file(string(argv[4]) + "/p" + std::to_string(seed + i) + ".py", g.program((u64)(seed + i))); } return 0; }
  if (argc >= 4 && !strcmp(argv[1], "stack") && parse_int(argv[2], &seed) == ParseNum::Ok) { StackGen g; g.run((u64)seed, argv[3]); return 0; }
  fprintf(stderr, "usage: tarogen program SEED | programs SEED COUNT DIR | stack SEED DIR\n"); return 2;
}

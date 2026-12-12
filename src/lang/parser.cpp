#include <charconv>
#include <cstring>
#include <set>
#include "lang/ast.h"
#include "lang/reserved.h"
namespace taro {
namespace {
struct Ps {
  const Script& sc; AstIds& ids; Module& m; Diags& d; vector<Token> toks; size_t p = 0; bool bad = false; int depth = 0;
  Ps(const Script& s, AstIds& i, Module& mm, Diags& dd) : sc(s), ids(i), m(mm), d(dd) {}
  const Token& t() const { return toks[p]; }
  const Token& pk(int n = 1) const { return toks[p + n < toks.size() ? p + n : toks.size() - 1]; }
  bool is(const char* s) const { return (t().t == T::Op || t().t == T::Name) && t().s == s; }
  bool isn(const char* s, int n) const { return (pk(n).t == T::Op || pk(n).t == T::Name) && pk(n).s == s; }
  bool kw(const Token& x) const { return x.t == T::Name && reserved_word(x.s) == Rw::Keyword; }
  bool take(const char* s) { if (is(s)) { p++; return true; } return false; }
  void err(const Token& k, const char* code, const string& msg) { if (!bad) d.error(script_pos(sc, k.line, k.col), code, msg); bad = true; }
  void err(int l, int c, const char* code, const string& msg) { if (!bad) d.error(script_pos(sc, l, c), code, msg); bad = true; }
  string show() const { switch (t().t) { case T::Newline: return "end of line"; case T::End: return "end of script"; case T::Indent: return "indentation"; case T::Dedent: return "end of block"; default: return "'" + t().s + "'"; } }
  bool expect(const char* s) { if (take(s)) return true; err(t(), "P001", string("expected '") + s + "', found " + show()); return false; }
  Expr* ne(EK k, const Token& at) { return ne(k, at.line, at.col); }
  Expr* ne(EK k, int l, int c) { auto e = std::make_unique<Expr>(); e->k = k; e->id = ids.expr++; e->line = l; e->col = c; m.exprs.push_back(std::move(e)); return m.exprs.back().get(); }
  Stmt* nst(SK k, const Token& at) { auto s = std::make_unique<Stmt>(); s->k = k; s->id = ids.stmt++; s->line = at.line; s->col = at.col; m.stmts.push_back(std::move(s)); return m.stmts.back().get(); }
  struct Deep { Ps& q; Deep(Ps& x) : q(x) { if (++q.depth > 150) q.err(q.t(), "P002", "nested too deeply"); } ~Deep() { q.depth--; } };

  void clash(const Token& k, const char* use) { err(k, "R001", reserved_message(k.s, use)); }
  string ident(const char* use = "a name here") {
    if (t().t != T::Name) { err(t(), "P003", "expected a name, found " + show()); return ""; }
    if (kw(t())) { clash(t(), use); return ""; }
    return toks[p++].s;
  }
  // ---- expressions ----
  Expr* test() {            // conditional expression
    Deep g(*this); if (bad) return ne(EK::None_, t());
    if (kw(t()) && pk().t == T::Op && pk().s == "=" && t().s != "None" && t().s != "True" && t().s != "False") { clash(t(), "the name of a variable"); return ne(EK::None_, t()); }
    if (is("lambda")) { err(t(), "P103", "lambda is not supported; use a def"); return ne(EK::None_, t()); }
    if (is("yield")) { err(t(), "P104", "generators (yield) are not supported"); return ne(EK::None_, t()); }
    const Token s = t(); Expr* e = or_();
    if (!bad && is(":=")) { err(t(), "P105", "':=' is not supported"); return e; }
    if (!bad && is("if") ) {
      p++; Expr* c = or_(); if (!expect("else")) return e;
      Expr* o = test(); Expr* r = ne(EK::IfExp, s); r->a = {c, e, o}; if (TARO_FAULT("parse.ifexp_swap")) std::swap(r->a[1], r->a[2]);
      return r;
    }
    return e;
  }
  Expr* or_() { return boolop("or"); }
  Expr* boolop(const char* op) {
    bool isor = op[0] == 'o'; const Token s = t(); Expr* e = isor ? boolop("and") : not_();
    if (bad || !is(op)) return e;
    Expr* r = ne(EK::BoolOp, s); r->s = isor ? "Or" : "And"; r->a = {e};
    while (!bad && take(op)) r->a.push_back(isor ? boolop("and") : not_());
    return r;
  }
  Expr* not_() {
    Deep g(*this); if (bad) return ne(EK::None_, t());
    if (is("not")) { const Token s = t(); p++; Expr* e = not_(); Expr* r = ne(EK::UnaryOp, s); r->s = "Not"; r->a = {e}; return r; }
    return compare();
  }
  Expr* compare() {
    const Token s = t(); Expr* e = binary(0); Expr* r = nullptr;
    for (;;) {
      if (bad) return e;
      string op;
      if (is("<")) op = "Lt"; else if (is(">")) op = "Gt"; else if (is("<=")) op = "LtE"; else if (is(">=")) op = "GtE"; else if (is("==")) op = "Eq"; else if (is("!=")) op = "NotEq";
      else if (is("in")) op = "In"; else if (is("is")) op = isn("not", 1) ? "IsNot" : "Is"; else if (is("not") && isn("in", 1)) op = "NotIn"; else break;
      p += op == "IsNot" || op == "NotIn" ? 2 : 1;
      Expr* b = binary(0);
      if (!r) { r = ne(EK::Compare, s); r->a = {e}; }
      r->ops.push_back(op); r->a.push_back(b);
    }
    return r ? r : e;
  }
  Expr* binary(int lvl) {
    static const struct { const char* s; const char* n; int l; } ops[] = {{"|","BitOr",0},{"^","BitXor",1},{"&","BitAnd",2},{"<<","LShift",3},{">>","RShift",3},{"+","Add",4},{"-","Sub",4},{"*","Mult",5},{"/","Div",5},{"//","FloorDiv",5},{"%","Mod",5},{"@","MatMult",5}};
    if (lvl > 5) return unary();
    const Token s = t(); Expr* e = binary(lvl + 1); int links = 0;
    for (;;) {
      if (bad) return e;
      const char* n = nullptr; for (auto& o : ops) if (o.l == lvl && t().t == T::Op && t().s == o.s) n = o.n;
      if (!n) return e;
      if (!strcmp(n, "MatMult")) { err(t(), "P106", "'@' is not supported"); return e; }
      if (++links > 500) { err(t(), "P002", "nested too deeply"); return e; }
      p++; Expr* b = binary(lvl + 1); Expr* r = ne(EK::BinOp, s); r->s = n; r->a = {e, b}; e = r;
    }
  }
  Expr* unary() {
    Deep g(*this); if (bad) return ne(EK::None_, t());
    const Token s = t(); const char* n = is("-") ? "USub" : is("+") ? "UAdd" : is("~") ? "Invert" : nullptr;
    if (n) {
      p++; Expr* e = unary(); Expr* r = ne(EK::UnaryOp, s); r->s = n; r->a = {e};
      if (e->k == EK::Int && e->big) { if (s.s == "-") e->big = false; else err(e->line, e->col, "P010", "integer is too large (the limit is 9223372036854775807)"); }
      return r;
    }
    Expr* e = primary();
    if (!bad && is("**")) { p++; Expr* b = TARO_FAULT("parse.pow_left") ? primary() : unary(); Expr* r = ne(EK::BinOp, s); r->s = "Pow"; r->a = {e, b}; if (e->big) err(e->line, e->col, "P010", "integer is too large (the limit is 9223372036854775807)"); return r; }
    return e;
  }
  Expr* primary() {
    if (is("await")) { err(t(), "P107", "async code is not supported"); return ne(EK::None_, t()); }
    const Token s = t(); Expr* e = atom(); int links = 0;
    for (;;) {
      if (bad) return e;
      if (++links > 500) { err(t(), "P002", "nested too deeply"); return e; }
      if (is(".")) { p++; Expr* r = ne(EK::Attribute, s); r->s = ident(); r->a = {e}; e = r; }
      else if (is("(")) {
        p++; Expr* r = ne(EK::Call, s); r->a = {e};
        while (!bad && !is(")")) {
          if (is("*") || is("**")) { err(t(), "P108", "argument unpacking (* and **) is not supported"); break; }
          if (t().t == T::Name && !kw(t()) && isn("=", 1)) {
            Keyword k; k.line = t().line; k.col = t().col; k.name = t().s; p += 2; k.value = test();
            for (auto& o : r->kw) if (o.name == k.name) err(k.line, k.col, "P011", "keyword argument '" + k.name + "' is repeated");
            r->kw.push_back(k);
          } else {
            const Token at = t(); Expr* x = test();
            if (!r->kw.empty()) err(at, "P012", "positional arguments must come before keyword arguments");
            if (!bad && is("for")) { err(t(), "P109", "generator expressions are not supported; write a list: [... for ...]"); break; }
            r->a.push_back(x);
          }
          if (!take(",")) break;
        }
        if (bad || !expect(")")) return r;
        e = r;
      }
      else if (is("[")) {
        p++; Expr* r = ne(EK::Subscript, s); Expr* ix = slice_item();
        if (!bad && is(",")) { Expr* tp = ne(EK::Tuple, ix->line, ix->col); tp->a = {ix}; while (take(",") && !is("]")) tp->a.push_back(slice_item()); for (auto* x : tp->a) if (x->k == EK::Slice) err(x->line, x->col, "P110", "multi-dimensional slices are not supported"); ix = tp; }
        if (bad || !expect("]")) return r;
        r->a = {e, ix}; e = r;
      }
      else return e;
    }
  }
  Expr* slice_item() {
    const Token s = t(); Expr* lo = nullptr;
    if (is("*")) { err(t(), "P108", "unpacking is not supported here"); return ne(EK::None_, t()); }
    if (!is(":")) { lo = test(); if (bad || !is(":")) return lo; }
    Expr* r = ne(EK::Slice, s); p++;
    Expr *hi = nullptr, *st = nullptr;
    if (!is(":") && !is("]") && !is(",")) hi = test();
    if (!bad && take(":")) if (!is("]") && !is(",")) st = test();
    r->a = {lo, hi, st}; return r;
  }
  void comp_clauses(Expr* r) {
    while (!bad && (is("for") || is("async"))) {
      if (is("async")) { err(t(), "P107", "async code is not supported"); return; }
      p++; Comp c; c.target = target_list(); if (bad || !expect("in")) return;
      c.iter = or_();
      while (!bad && take("if")) c.ifs.push_back(or_nocond());
      r->comps.push_back(c);
    }
  }
  Expr* or_nocond() { return or_(); }
  Expr* atom() {
    Deep g(*this); if (bad) return ne(EK::None_, t());
    const Token s = t();
    switch (s.t) {
      case T::Number: p++; return number(s);
      case T::String: case T::FString: return strings();
      case T::Name: {
        if (s.s == "None") { p++; return ne(EK::None_, s); }
        if (s.s == "True" || s.s == "False") { p++; Expr* e = ne(EK::Bool, s); e->i = s.s == "True"; return e; }
        if (kw(s)) { if (s.s == "lambda") err(s, "P103", "lambda is not supported; use a def"); else if (s.s == "yield") err(s, "P104", "generators (yield) are not supported"); else clash(s, "used here as a name or value"); return ne(EK::None_, s); }
        p++; Expr* e = ne(EK::Name, s); e->s = s.s; return e;
      }
      case T::Op:
        if (s.s == "(") {
          p++;
          if (take(")")) return ne(EK::Tuple, s);
          if (is("*")) { err(t(), "P108", "unpacking is not supported here"); return ne(EK::None_, s); }
          Expr* e = test();
          if (bad) return e;
          if (is("for") || is("async")) { err(t(), "P109", "generator expressions are not supported; write a list: [... for ...]"); return e; }
          if (is(",")) { Expr* r = ne(EK::Tuple, s); r->a = {e}; while (!bad && take(",")) { if (is(")")) break; if (is("*")) { err(t(), "P108", "unpacking is not supported here"); break; } r->a.push_back(test()); } if (bad || !expect(")")) return r; return r; }
          expect(")"); 
          if (e->big) err(e->line, e->col, "P010", "integer is too large (the limit is 9223372036854775807)");
          return e;
        }
        if (s.s == "[") {
          p++; if (take("]")) return ne(EK::List, s);
          if (is("*")) { err(t(), "P108", "unpacking is not supported here"); return ne(EK::None_, s); }
          Expr* e = test();
          if (bad) return e;
          if (is("for") || is("async")) { Expr* r = ne(EK::ListComp, s); r->a = {e}; comp_clauses(r); if (!bad) expect("]"); return r; }
          Expr* r = ne(EK::List, s); r->a = {e};
          while (!bad && take(",")) { if (is("]")) break; if (is("*")) { err(t(), "P108", "unpacking is not supported here"); break; } r->a.push_back(test()); }
          if (!bad) expect("]");
          return r;
        }
        if (s.s == "{") {
          p++; if (take("}")) return ne(EK::Dict, s);
          if (is("**") || is("*")) { err(t(), "P108", "unpacking is not supported here"); return ne(EK::None_, s); }
          Expr* k = test();
          if (bad) return k;
          if (!is(":")) { err(s, "P111", "sets are not supported; use a dict or a list"); return k; }
          p++; Expr* v = test();
          if (bad) return v;
          if (is("for") || is("async")) { Expr* r = ne(EK::DictComp, s); r->a = {k, v}; comp_clauses(r); if (!bad) expect("}"); return r; }
          Expr* r = ne(EK::Dict, s); r->a = {k, v};
          while (!bad && take(",")) { if (is("}")) break; if (is("**")) { err(t(), "P108", "unpacking is not supported here"); break; } Expr* k2 = test(); if (bad || !expect(":")) break; Expr* v2 = test(); r->a.push_back(k2); r->a.push_back(v2); }
          if (!bad) expect("}");
          return r;
        }
        if (s.s == "...") { err(s, "P112", "'...' is not supported"); return ne(EK::None_, s); }
        [[fallthrough]];
      default: err(s, "P001", "expected an expression, found " + show()); return ne(EK::None_, s);
    }
  }
  Expr* number(const Token& s) {
    string t; for (char c : s.s) if (c != '_') t += c;
    int base = 10; size_t k = 0;
    if (t.size() > 1 && t[0] == '0' && strchr("xXoObB", t[1])) { char b = t[1] | 32; base = b == 'x' ? 16 : b == 'o' ? 8 : 2; k = 2; }
    else if (t.find_first_of(".eE") != string::npos) { Expr* e = ne(EK::Float, s); parse_float(t, &e->f); return e; }
    u64 v = 0; bool over = false;
    for (; k < t.size(); k++) { int h = t[k] >= 'a' ? t[k] - 'a' + 10 : t[k] >= 'A' ? t[k] - 'A' + 10 : t[k] - '0'; u64 nv; if (__builtin_mul_overflow(v, (u64)base, &nv) || __builtin_add_overflow(nv, (u64)h, &nv)) over = true; v = nv; }
    Expr* e = ne(EK::Int, s);
    if (over || v > (1ull << 63)) { err(s, "P010", "integer is too large (the limit is 9223372036854775807)"); return e; }
    if (v == 1ull << 63) e->big = true;
    e->i = (i64)v; return e;
  }
  // Decode escapes of a non-raw literal piece.
  string unescape(const string& s, bool raw, const Token& at) {
    if (raw) return s;
    string o;
    for (size_t i = 0; i < s.size(); i++) {
      if (s[i] != '\\') { o += s[i]; continue; }
      char c = s[++i];
      auto hex = [&](int n) -> i64 { u32 v = 0; for (int k = 0; k < n; k++) { char h = i + 1 < s.size() ? s[i+1] : 0; int g = h >= '0' && h <= '9' ? h - '0' : (h|32) >= 'a' && (h|32) <= 'f' ? (h|32) - 'a' + 10 : -1; if (g < 0) { err(at, "L015", "bad escape in string"); return 0; } v = v * 16 + g; i++; } return v; };
      u32 v;
      switch (c) {
        case '\n': break; case '\\': o += '\\'; break; case '\'': o += '\''; break; case '"': o += '"'; break;
        case 'a': o += 7; break; case 'b': o += 8; break; case 'f': o += 12; break; case 'n': o += 10; break; case 'r': o += 13; break; case 't': o += 9; break; case 'v': o += 11; break;
        case 'x': utf8_append(o, (u32)hex(2)); break;
        case 'u': case 'U': v = (u32)hex(c == 'u' ? 4 : 8); if (v > 0x10FFFF || (v >= 0xD800 && v < 0xE000)) { err(at, "L016", "not a valid character in string escape"); v = '?'; } utf8_append(o, v); break;
        case 'N': err(at, "L017", "\\N{...} escapes are not supported; use \\u"); break;
        default:
          if (c >= '0' && c <= '7') { v = c - '0'; for (int k = 0; k < 2 && i + 1 < s.size() && s[i+1] >= '0' && s[i+1] <= '7'; k++) v = v * 8 + (s[++i] - '0'); if (v > 255) { err(at, "L015", "bad escape in string"); v = '?'; } utf8_append(o, v); }
          else err(at, "L015", string("unknown escape '\\") + c + "' in string");
      }
    }
    return o;
  }
  Expr* strings() {
    const Token s = t(); bool anyf = false; string acc; vector<Expr*> parts;
    auto flush = [&] { if (!acc.empty()) { Expr* e = ne(EK::Str, s); e->s = acc; parts.push_back(e); acc.clear(); } };
    while (!bad && (t().t == T::String || t().t == T::FString)) {
      const Token k = t(); p++;
      size_t q = k.s.find_first_of("'\""); bool raw = false; for (size_t z = 0; z < q; z++) if ((k.s[z] | 32) == 'r') raw = true;
      size_t ql = k.s.compare(q, 3, string(3, k.s[q])) == 0 && k.s.size() >= q + 6 ? 3 : 1;
      string body = k.s.substr(q + ql, k.s.size() - q - 2 * ql);
      if (k.t == T::String) { acc += unescape(body, raw, k); continue; }
      anyf = true;
      // position tracking inside the f-string body
      int l = k.line, c = k.col + (int)(q + ql); string lit;
      auto step = [&](char ch) { if (ch == '\n') { l++; c = 0; } else c++; };
      auto flit = [&] { acc += unescape(lit, raw, k); lit.clear(); };
      for (size_t i = 0; i < body.size() && !bad;) {
        char ch = body[i];
        if (ch == '\\' && !raw) { lit += ch; step(ch); i++; if (i < body.size()) { lit += body[i]; step(body[i]); i++; } continue; }
        if ((ch == '{' || ch == '}') && i + 1 < body.size() && body[i+1] == ch) { lit += ch; step(ch); step(ch); i += 2; continue; }
        if (ch == '}') { err(l, c, "P013", "single '}' is not allowed in an f-string"); break; }
        if (ch != '{') { lit += ch; step(ch); i++; continue; }
        flit(); flush();
        int fl = l, fc = c;
        step(ch); i++;
        // find the end of the expression
        int dep = 0; size_t e = i; char sq = 0; int tri = 0;
        for (; e < body.size(); e++) {
          char x = body[e];
          if (sq) { if (x == sq && (!tri || body.compare(e, 3, string(3, sq)) == 0)) { e += tri ? 2 : 0; sq = 0; } continue; }
          if (x == '"' || x == '\'') { tri = body.compare(e, 3, string(3, x)) == 0; sq = x; if (tri) e += 2; continue; }
          if (x == '(' || x == '[' || x == '{') dep++;
          else if (x == ')' || x == ']') dep--;
          else if (x == '}') { if (dep == 0) break; dep--; }
          else if (dep == 0 && x == ':') break;
          else if (dep == 0 && x == '!' && e + 1 < body.size() && body[e+1] != '=') break;
          else if (dep == 0 && x == '=' && !(e + 1 < body.size() && body[e+1] == '=') && !(e > i && strchr("=!<>", body[e-1]))) { err(fl, fc, "P113", "f-string '=' is not supported"); break; }
        }
        if (bad) break;
        string ex = body.substr(i, e - i);
        if (ex.find_first_not_of(" \t\n") == string::npos) { err(fl, fc, "P014", "empty field in f-string"); break; }
        vector<Token> sub; 
        if (!lex(ex, sc, &sub, d, true, l, c)) { bad = true; break; }
        vector<Token> keep = std::move(toks); size_t kp = p; toks = std::move(sub); p = 0;
        Expr* fe = nullptr;
        { const Token s0 = this->t(); fe = test(); if (!bad && is(",")) { Expr* tp = ne(EK::Tuple, s0); tp->a = {fe}; while (take(",") && this->t().t != T::End) tp->a.push_back(test()); fe = tp; } }
        if (!bad && this->t().t != T::End) err(this->t(), "P001", "unexpected " + show() + " in f-string field");
        toks = std::move(keep); p = kp;
        if (bad) break;
        for (; i < e; i++) step(body[i]);
        Expr* r = ne(EK::Formatted, fl, fc); r->a = {fe};
        if (i < body.size() && body[i] == '!') {
          step('!'); i++; size_t z = i; while (z < body.size() && body[z] != ':' && body[z] != '}') z++;
          r->s = body.substr(i, z - i); if (r->s != "r" && r->s != "s") { err(l, c, "P015", "only !r and !s conversions are supported"); break; }
          for (; i < z; i++) step(body[i]);
        }
        if (i < body.size() && body[i] == ':') {
          step(':'); i++; size_t z = body.find('}', i); r->has_spec = true; r->spec = unescape(body.substr(i, z - i), raw, k);
          for (; i < z; i++) step(body[i]);
        }
        step('}'); i++;
        parts.push_back(r);
      }
      flit();
    }
    if (!anyf) { Expr* e = ne(EK::Str, s); e->s = acc; return e; }
    flush(); Expr* j = ne(EK::JoinedStr, s); j->a = parts; return j;
  }
  // a, b, c  (tuple without parentheses)
  Expr* testlist() {
    const Token s = t();
    if (is("*")) { err(t(), "P108", "unpacking is not supported here"); return ne(EK::None_, t()); }
    Expr* e = test();
    if (bad || !is(",")) return e;
    Expr* r = ne(EK::Tuple, s); r->a = {e};
    while (!bad && take(",")) { if (t().t == T::Newline || is("=") || is(")") || is(":") || is(";")) break; if (is("*")) { err(t(), "P108", "unpacking is not supported here"); break; } r->a.push_back(test()); }
    return r;
  }
  Expr* target_list() {      // for targets: stop before 'in'
    const Token s = t(); Expr* e = one_target();
    if (bad || !is(",")) { check_target(e); return e; }
    Expr* r = ne(EK::Tuple, s); r->a = {e};
    while (!bad && take(",")) { if (is("in")) { if (isn("in", 1)) clash(t(), "the name of a loop variable"); break; } r->a.push_back(one_target()); }
    check_target(r); return r;
  }
  Expr* one_target() { if (kw(t())) { clash(t(), "the name of a loop variable"); return ne(EK::None_, t()); } if (is("*")) { err(t(), "P108", "unpacking is not supported here"); return ne(EK::None_, t()); } return primary(); }
  void check_target(Expr* e) {
    if (bad) return;
    switch (e->k) {
      case EK::Name: case EK::Attribute: return;
      case EK::Subscript: if (e->a[1]->k == EK::Slice) err(e->line, e->col, "P114", "assigning to a slice is not supported"); return;
      case EK::Tuple: if (e->a.empty()) err(e->line, e->col, "P016", "cannot assign to ()"); for (auto* x : e->a) check_target(x); return;
      case EK::List: err(e->line, e->col, "P016", "write the targets without [ ]"); return;
      case EK::None_: case EK::Bool: err(e->line, e->col, "R001", reserved_message(e->k == EK::None_ ? "None" : e->i ? "True" : "False", "the name of a variable")); return;
      default: err(e->line, e->col, "P016", "cannot assign to this");
    }
  }
  // ---- statements ----
  void block(vector<Stmt*>& out) {
    Deep g(*this); if (bad) return;
    if (!expect(":")) return;
    if (t().t != T::Newline) { simple_line(out); return; }
    p++;
    if (t().t != T::Indent) { err(t(), "P004", "expected an indented block"); return; }
    p++;
    while (!bad && t().t != T::Dedent && t().t != T::End) statement(out);
    if (!bad && t().t == T::Dedent) p++;
  }
  void simple_line(vector<Stmt*>& out) {
    for (;;) {
      simple(out); if (bad) return;
      if (take(";")) { if (t().t == T::Newline) break; continue; }
      break;
    }
    if (t().t != T::Newline) { err(t(), "P001", "unexpected " + show()); return; }
    p++;
  }
  void statement(vector<Stmt*>& out) {
    const Token s = t();
    if (s.t == T::Indent) { err(s, "P005", "unexpected indentation"); return; }
    if (kw(s) && pk().t == T::Op && (pk().s == "=" || (pk().s.size() > 1 && pk().s.back() == '=' && !strchr("=!<>:", pk().s[0])) || pk().s == "<<=" || pk().s == ">>=" || pk().s == ",")) { clash(s, "the name of a variable"); return; }
    if (kw(s) && pk().t == T::Op && pk().s == ":" && s.s != "else" && s.s != "try" && s.s != "finally" && s.s != "except" && pk(2).t == T::Name && !kw(pk(2)) && isn("=", 3)) { clash(s, "the name of a variable"); return; }
    if (is("@")) { err(s, "P115", "decorators are not supported"); return; }
    if (s.t == T::Name) {
      if (s.s == "if") { out.push_back(if_()); return; }
      if (s.s == "while") { p++; Stmt* w = nst(SK::While, s); w->value = test(); if (!bad) block(w->body); if (!bad && is("else")) err(t(), "P116", "'else' on a loop is not supported"); out.push_back(w); return; }
      if (s.s == "for") { p++; Stmt* f = nst(SK::For, s); f->target = target_list(); if (bad || !expect("in")) return; f->value = testlist(); if (!bad) block(f->body); if (!bad && is("else")) err(t(), "P116", "'else' on a loop is not supported"); out.push_back(f); return; }
      if (s.s == "def") { out.push_back(def_()); return; }
      if (s.s == "class") { out.push_back(class_()); return; }
      if (s.s == "try") { out.push_back(try_()); return; }
      if (s.s == "with") { err(s, "P117", "'with' is not supported"); return; }
      if (s.s == "async") { err(s, "P107", "async code is not supported"); return; }
      if (s.s == "match" && (pk().t == T::Name || pk().t == T::Number || pk().t == T::String || pk().t == T::FString) && !kw(pk())) { err(s, "P118", "'match' is not supported; use if/elif"); return; }
      if (s.s == "type" && pk().t == T::Name && isn("=", 2)) { err(s, "P119", "type aliases are not supported"); return; }
    }
    simple_line(out);
  }
  int elifs = 0;
  Stmt* if_() {
    if (elifs > 500) { err(t(), "P002", "nested too deeply"); return nst(SK::Pass, t()); }
    const Token s = t(); p++; Stmt* r = nst(SK::If, s); r->value = test(); if (!bad) block(r->body);
    if (bad) return r;
    if (is("elif")) { elifs++; r->orelse.push_back(if_()); elifs--; }
    else if (take("else")) block(r->orelse);
    return r;
  }
  Stmt* def_() {
    const Token s = t(); p++; Stmt* r = nst(SK::FunctionDef, s); r->nline = t().line; r->ncol = t().col; r->name = ident("the name of a handler");
    if (!bad && is("[")) { err(t(), "P120", "generic functions are not supported"); return r; }
    if (bad || !expect("(")) return r;
    bool seen_def = false;
    while (!bad && !is(")")) {
      if (is("*") || is("**") || is("/")) { err(t(), "P121", "'*', '**' and '/' in parameters are not supported"); return r; }
      Param q; q.ann = q.def = nullptr; q.line = t().line; q.col = t().col; q.name = ident("the name of a parameter");
      if (bad) return r;
      for (auto& o : r->params) if (o.name == q.name) err(q.line, q.col, "P017", "parameter '" + q.name + "' is repeated");
      if (take(":")) q.ann = test();
      if (!bad && take("=")) { q.def = test(); seen_def = true; }
      else if (seen_def) err(q.line, q.col, "P018", "a parameter without a default follows one with a default");
      r->params.push_back(q);
      if (!take(",")) break;
    }
    if (bad || !expect(")")) return r;
    if (take("->")) r->ann = test();
    if (!bad) block(r->body);
    return r;
  }
  Stmt* class_() {
    const Token s = t(); p++; Stmt* r = nst(SK::ClassDef, s); r->nline = t().line; r->ncol = t().col; r->name = ident("the name of a class");
    if (!bad && is("[")) { err(t(), "P120", "generic classes are not supported"); return r; }
    if (!bad && take("(")) {
      while (!bad && !is(")")) { if (t().t == T::Name && isn("=", 1)) { err(t(), "P122", "class keyword arguments are not supported"); return r; } r->targets.push_back(test()); if (!take(",")) break; }
      if (bad || !expect(")")) return r;
      if (r->targets.size() > 1) err(r->targets[1]->line, r->targets[1]->col, "P123", "a class can have only one base class");
    }
    if (!bad) block(r->body);
    return r;
  }
  Stmt* try_() {
    const Token s = t(); p++; Stmt* r = nst(SK::Try, s); block(r->body);
    if (bad) return r;
    bool bare = false;
    while (!bad && is("except")) {
      Except e; e.type = nullptr; e.line = t().line; e.col = t().col; p++;
      if (bare) { err(e.line, e.col, "P019", "a bare 'except:' must come last"); return r; }
      if (is("*")) { err(t(), "P124", "'except*' is not supported"); return r; }
      if (!is(":")) { e.type = test(); if (!bad && is(",")) { err(t(), "P020", "write several exceptions as (A, B)"); return r; } if (!bad && take("as")) { e.nline = t().line; e.ncol = t().col; e.name = ident("the name of an exception variable"); } }
      else bare = true;
      if (!bad) block(e.body);
      r->handlers.push_back(std::move(e));
    }
    if (!bad && is("else")) { if (r->handlers.empty()) { err(t(), "P021", "'else' needs an 'except'"); return r; } p++; block(r->orelse); }
    if (!bad && take("finally")) block(r->finally);
    if (!bad && r->handlers.empty() && r->finally.empty()) err(s, "P022", "'try' needs 'except' or 'finally'");
    return r;
  }
  void simple(vector<Stmt*>& out) {
    const Token s = t();
    if (s.t == T::Name) {
      const string& n = s.s;
      if (n == "pass") { p++; out.push_back(nst(SK::Pass, s)); return; }
      if (n == "break") { p++; out.push_back(nst(SK::Break, s)); return; }
      if (n == "continue") { p++; out.push_back(nst(SK::Continue, s)); return; }
      if (n == "return") { p++; Stmt* r = nst(SK::Return, s); if (t().t != T::Newline && !is(";")) r->value = testlist(); out.push_back(r); return; }
      if (n == "global") { p++; Stmt* r = nst(SK::Global, s); do { r->npos.push_back({t().line, t().col}); r->names.push_back(ident("the name of a global")); } while (!bad && take(",")); out.push_back(r); return; }
      if (n == "nonlocal") { err(s, "P125", "nested functions and 'nonlocal' are not supported"); return; }
      if (n == "raise") { p++; Stmt* r = nst(SK::Raise, s); if (t().t != T::Newline && !is(";")) { r->value = test(); if (!bad && is("from")) err(t(), "P126", "'raise ... from' is not supported"); } out.push_back(r); return; }
      if (n == "assert") { p++; Stmt* r = nst(SK::Assert, s); r->value = test(); if (!bad && take(",")) r->ann = test(); out.push_back(r); return; }
      if (n == "del") {
        p++; Stmt* r = nst(SK::Delete, s);
        do { if (t().t == T::Newline) break; Expr* e = primary(); if (!bad && (e->k != EK::Subscript)) err(e->line, e->col, "P127", "'del' works only on a dict key or list index"); if (!bad && e->a[1]->k == EK::Slice) err(e->line, e->col, "P114", "deleting a slice is not supported"); r->targets.push_back(e); } while (!bad && take(","));
        out.push_back(r); return;
      }
      if (n == "import") { p++; Stmt* r = nst(SK::Import, s); if (is("math") && pk().t == T::Newline) { r->name = "math"; p++; } else err(s, "P128", "only 'import math' is supported"); out.push_back(r); return; }
      if (n == "from") { err(s, "P128", "only 'import math' is supported"); return; }
    }
    Expr* e = testlist();
    if (bad) return;
    if (e->big) { err(e->line, e->col, "P010", "integer is too large (the limit is 9223372036854775807)"); return; }
    if (is(":")) {
      if (e->k != EK::Name && e->k != EK::Attribute && e->k != EK::Subscript) { err(e->line, e->col, "P016", "cannot annotate this"); return; }
      if (e->k == EK::Subscript) { err(e->line, e->col, "P016", "cannot annotate this"); return; }
      p++; Stmt* r = nst(SK::AnnAssign, s); r->target = e; r->ann = test(); if (!bad && take("=")) r->value = testlist(); out.push_back(r); return;
    }
    if (is("=")) {
      Stmt* r = nst(SK::Assign, s); r->targets.push_back(e);
      while (!bad && take("=")) r->targets.push_back(testlist());
      if (bad) return;
      r->value = r->targets.back(); r->targets.pop_back();
      for (auto* x : r->targets) check_target(x);
      out.push_back(r); return;
    }
    static const struct { const char* s; const char* n; } aug[] = {{"+=","Add"},{"-=","Sub"},{"*=","Mult"},{"/=","Div"},{"//=","FloorDiv"},{"%=","Mod"},{"**=","Pow"},{"&=","BitAnd"},{"|=","BitOr"},{"^=","BitXor"},{"<<=","LShift"},{">>=","RShift"}};
    for (auto& a : aug) if (t().t == T::Op && t().s == a.s) {
      if (e->k == EK::Tuple) { err(e->line, e->col, "P016", "cannot use this as an augmented assignment target"); return; }
      check_target(e); if (bad) return;
      p++; Stmt* r = nst(SK::AugAssign, s); r->name = a.n; r->target = e; r->value = testlist(); out.push_back(r); return;
    }
    if (is("@=")) { err(t(), "P106", "'@' is not supported"); return; }
    Stmt* r = nst(SK::Expr, s); r->value = e; out.push_back(r);
  }
  bool run() {
    if (!lex(sc.text, sc, &toks, d)) return false;
    while (!bad && t().t != T::End) statement(m.body);
    if (!bad) for (auto& e : m.exprs) if (e->k == EK::Int && e->big) { err(e->line, e->col, "P010", "integer is too large (the limit is 9223372036854775807)"); break; }
    return !bad;
  }
};

// ---- dump ----
string dump_e(const Expr* e);
string list_e(const vector<Expr*>& v) { string o; for (auto* x : v) o += " " + dump_e(x); return o; }
string at(int l, int c) { return "@" + std::to_string(l) + ":" + std::to_string(c); }
string dump_comps(const Expr* e) { string o; for (auto& c : e->comps) { o += " (for " + dump_e(c.target) + " " + dump_e(c.iter); for (auto* x : c.ifs) o += " (if " + dump_e(x) + ")"; o += ")"; } return o; }
string dump_e(const Expr* e) {
  if (!e) return "-";
  string p = at(e->line, e->col);
  switch (e->k) {
    case EK::None_: return "(None" + p + ")";
    case EK::Bool: return string(e->i ? "(True" : "(False") + p + ")";
    case EK::Int: return "(Int" + p + " " + std::to_string((u64)e->i) + ")";
    case EK::Float: return "(Float" + p + " " + float_repr(e->f) + ")";
    case EK::Str: return "(Str" + p + " " + str_repr(e->s) + ")";
    case EK::Name: return "(Name" + p + " " + e->s + ")";
    case EK::BinOp: return "(" + e->s + p + list_e(e->a) + ")";
    case EK::UnaryOp: return "(" + e->s + p + list_e(e->a) + ")";
    case EK::BoolOp: return "(" + e->s + p + list_e(e->a) + ")";
    case EK::Compare: { string o = "(Compare" + p + " " + dump_e(e->a[0]); for (size_t i = 0; i < e->ops.size(); i++) o += " " + e->ops[i] + " " + dump_e(e->a[i+1]); return o + ")"; }
    case EK::Call: { string o = "(Call" + p + list_e(e->a); for (auto& k : e->kw) o += " " + k.name + "=" + dump_e(k.value); return o + ")"; }
    case EK::Attribute: return "(Attr" + p + " " + dump_e(e->a[0]) + " " + e->s + ")";
    case EK::Subscript: return "(Sub" + p + list_e(e->a) + ")";
    case EK::Slice: return "(Slice" + p + list_e(e->a) + ")";
    case EK::IfExp: return "(IfExp" + p + list_e(e->a) + ")";
    case EK::List: return "(List" + p + list_e(e->a) + ")";
    case EK::Tuple: return "(Tuple" + p + list_e(e->a) + ")";
    case EK::Dict: return "(Dict" + p + list_e(e->a) + ")";
    case EK::ListComp: return "(ListComp" + p + list_e(e->a) + dump_comps(e) + ")";
    case EK::DictComp: return "(DictComp" + p + list_e(e->a) + dump_comps(e) + ")";
    case EK::JoinedStr: { string o = "(FStr" + p; for (auto* x : e->a) o += x->k == EK::Str ? " " + str_repr(x->s) : " " + dump_e(x); return o + ")"; }
    case EK::Formatted: return "(Fmt " + dump_e(e->a[0]) + " " + (e->s.empty() ? "-" : e->s) + " " + (e->has_spec ? str_repr(e->spec) : "-") + ")";
  }
  return "?";
}
void dump_b(const vector<Stmt*>& b, int ind, string& o);
void dump_s(const Stmt* s, int ind, string& o) {
  string in(ind * 2, ' '), p = at(s->line, s->col);
  auto line = [&](const string& t) { o += in + t + "\n"; };
  switch (s->k) {
    case SK::Expr: line("Expr" + p + " " + dump_e(s->value)); break;
    case SK::Assign: { string t = "Assign" + p; for (auto* x : s->targets) t += " " + dump_e(x); line(t + " = " + dump_e(s->value)); break; }
    case SK::AugAssign: line("AugAssign" + p + " " + dump_e(s->target) + " " + s->name + " " + dump_e(s->value)); break;
    case SK::AnnAssign: line("AnnAssign" + p + " " + dump_e(s->target) + " : " + dump_e(s->ann) + " = " + dump_e(s->value)); break;
    case SK::If: line("If" + p + " " + dump_e(s->value)); dump_b(s->body, ind + 1, o); if (!s->orelse.empty()) { line("else"); dump_b(s->orelse, ind + 1, o); } break;
    case SK::While: line("While" + p + " " + dump_e(s->value)); dump_b(s->body, ind + 1, o); break;
    case SK::For: line("For" + p + " " + dump_e(s->target) + " in " + dump_e(s->value)); dump_b(s->body, ind + 1, o); break;
    case SK::Break: line("Break" + p); break; case SK::Continue: line("Continue" + p); break; case SK::Pass: line("Pass" + p); break;
    case SK::Return: line("Return" + p + " " + dump_e(s->value)); break;
    case SK::Global: { string t = "Global" + p; for (auto& n : s->names) t += " " + n; line(t); break; }
    case SK::FunctionDef: { string t = "Def" + p + " " + s->name; for (auto& q : s->params) t += " [" + q.name + at(q.line, q.col) + " : " + dump_e(q.ann) + " = " + dump_e(q.def) + "]"; line(t + " -> " + dump_e(s->ann)); dump_b(s->body, ind + 1, o); break; }
    case SK::ClassDef: { string t = "Class" + p + " " + s->name; for (auto* x : s->targets) t += " " + dump_e(x); line(t); dump_b(s->body, ind + 1, o); break; }
    case SK::Try: line("Try" + p); dump_b(s->body, ind + 1, o); for (auto& h : s->handlers) { line("except" + at(h.line, h.col) + " " + dump_e(h.type) + " " + (h.name.empty() ? "-" : h.name)); dump_b(h.body, ind + 1, o); } if (!s->orelse.empty()) { line("else"); dump_b(s->orelse, ind + 1, o); } if (!s->finally.empty()) { line("finally"); dump_b(s->finally, ind + 1, o); } break;
    case SK::Raise: line("Raise" + p + " " + dump_e(s->value)); break;
    case SK::Assert: line("Assert" + p + " " + dump_e(s->value) + " " + dump_e(s->ann)); break;
    case SK::Delete: line("Delete" + p + list_e(s->targets)); break;
    case SK::Import: line("Import" + p + " " + s->name); break;
  }
}
void dump_b(const vector<Stmt*>& b, int ind, string& o) { for (auto* s : b) dump_s(s, ind, o); }
}  // namespace
bool parse(const Script& sc, AstIds& ids, Module* m, Diags& d) { m->script = &sc; Ps p(sc, ids, *m, d); return p.run(); }
Expr* parse_type_text(const string& t, const Script& sc, int line, int col, AstIds& ids, Module& m, Diags& d) {
  Ps p(sc, ids, m, d); if (!lex(t, sc, &p.toks, d, true, line, col + 1)) return nullptr;
  Expr* e = p.test(); if (!p.bad && p.t().t != T::End) p.err(p.t(), "P001", "unexpected " + p.show() + " in annotation");
  return p.bad ? nullptr : e;
}
string dump_ast(const Module& m) { string o; dump_b(m.body, 0, o); return o; }
}  // namespace taro

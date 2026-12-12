#include <cstring>
#include "lang/ast.h"
namespace taro {
Pos script_pos(const Script& s, int line, int col) {
  if (line < 1) line = 1;
  if ((size_t)line > s.lines.size()) line = (int)s.lines.size();
  if (s.lines.empty()) return {s.file, line, col + 1};
  return {s.file, s.lines[line - 1].line, s.lines[line - 1].col + col};
}
Pos Module::pos(int l, int c) const { return script_pos(*script, l, c); }
namespace {
bool ns(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool dg(char c) { return c >= '0' && c <= '9'; }
struct Lx {
  const string& s; const Script& sc; vector<Token>& out; Diags& d; size_t i = 0; int line, base; size_t ls = 0;   // col = i - ls + base(first line only)
  bool first_line = true, bad = false;
  Lx(const string& ss, const Script& c, vector<Token>& o, Diags& dd, int l, int b) : s(ss), sc(c), out(o), d(dd), line(l), base(b) {}
  int col(size_t k) const { return (int)(k - ls) + (first_line ? base : 0); }
  bool fail(size_t k, const string& code, const string& m) { if (!bad) d.error(script_pos(sc, line, col(k)), code, m); bad = true; return false; }
  void newline(size_t k) { line++; ls = k; first_line = false; }
  void put(T t, size_t a, size_t b, int l, int c) { out.push_back({t, s.substr(a, b - a), l, c, a, b}); }
  // Skip a string body starting after the prefix at the quote. Returns false on error.
  bool skip_string(bool fstr, bool raw) {
    size_t q0 = i; char q = s[i]; bool tri = s.compare(i, 3, string(3, q)) == 0; i += tri ? 3 : 1;
    int l0 = line; int c0 = col(q0);
    auto unterminated = [&] { if (!bad) d.error(script_pos(sc, l0, c0), "L003", "string is never closed"); bad = true; return false; };
    for (;;) {
      if (i >= s.size()) return unterminated();
      char c = s[i];
      if (c == '\n') { if (!tri) return unterminated(); i++; newline(i); continue; }
      if (c == '\\') { 
        (void)raw;
        i++; if (i >= s.size()) return unterminated();
        if (s[i] == '\n') { i++; newline(i); } else i++;
        continue; }
      if (c == q && (!tri || s.compare(i, 3, string(3, q)) == 0)) { i += tri ? 3 : 1; return true; }
      if (fstr && c == '{') {
        if (i + 1 < s.size() && s[i+1] == '{') { i += 2; continue; }
        i++; if (!skip_field(tri)) return false; continue;
      }
      i++;
    }
  }
  bool skip_field(bool tri) {      // inside { ... } of an f-string
    int depth = 0; bool spec = false;
    for (;;) {
      if (i >= s.size()) return fail(i ? i - 1 : 0, "L004", "f-string field is never closed");
      char c = s[i];
      if (c == '\n') { if (!tri) return fail(i, "L004", "f-string field is never closed"); i++; newline(i); continue; }
      if (c == '\\' ) return fail(i, "L005", "backslash is not supported inside an f-string field");
      if (!spec && (c == '"' || c == '\'')) {
        bool f = false; size_t k = i; while (k > 0 && (s[k-1] == 'f' || s[k-1] == 'F' || s[k-1] == 'r' || s[k-1] == 'R')) { k--; if (s[k] == 'f' || s[k] == 'F') f = true; }
        if (!skip_string(f, false)) return false;
        continue;
      }
      if (!spec && c == '#') return fail(i, "L006", "comments are not supported inside an f-string field");
      if (!spec && (c == '(' || c == '[')) depth++;
      else if (!spec && (c == ')' || c == ']')) depth--;
      else if (c == '{') { if (spec) return fail(i, "L007", "nested fields in a format specification are not supported"); depth++; }
      else if (c == '}') { if (spec || depth == 0) { i++; return true; } depth--; }
      else if (c == ':' && depth == 0 && !spec) spec = true;
      else if (spec && (c == '"' || c == '\'') && !tri) return fail(i, "L004", "f-string field is never closed");
      i++;
    }
  }
  bool number() {
    size_t a = i; bool isf = false; int l = line, c = col(i);
    auto run = [&](auto ok) { bool any = false; while (i < s.size()) { if (ok(s[i])) { any = true; i++; } else if (s[i] == '_' && any && i + 1 < s.size() && ok(s[i+1])) i++; else break; } return any; };
    if (s[i] == '0' && i + 1 < s.size() && strchr("xXoObB", s[i+1])) {
      char b = s[i+1] | 32; i += 2; if (i < s.size() && s[i] == '_') i++;
      bool any = b == 'x' ? run([](char h) { return dg(h) || ((h|32) >= 'a' && (h|32) <= 'f'); }) : b == 'o' ? run([](char h) { return h >= '0' && h <= '7'; }) : run([](char h) { return h == '0' || h == '1'; });
      if (!any || (i < s.size() && (dg(s[i]) || ns(s[i])))) return fail(i, "L008", "bad number");
    } else {
      run(dg);
      size_t ie = i;
      if (i < s.size() && s[i] == '.') { isf = true; i++; run(dg); }
      if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
        size_t k = i + 1; if (k < s.size() && (s[k] == '+' || s[k] == '-')) k++;
        if (k < s.size() && dg(s[k])) { isf = true; i = k; run(dg); }
      }
      if (i < s.size() && (s[i] == 'j' || s[i] == 'J')) return fail(a, "P101", "complex numbers are not supported");
      if (i < s.size() && (ns(s[i]) || dg(s[i]))) return fail(i, "L008", "bad number");
      if (!isf && ie - a > 1 && s[a] == '0') { for (size_t k = a; k < ie; k++) if (s[k] != '0' && s[k] != '_') return fail(a, "L009", "leading zeros are not allowed in integers"); }
    }
    put(T::Number, a, i, l, c); return true;
  }
  bool run(bool in_expr) {
    vector<int> ind{0}; vector<std::pair<char, Pos>> br; bool bol = !in_expr;
    if (in_expr) br.push_back({'{', {}});
    for (;;) {
      if (bol && br.empty()) {
        size_t k = i; while (k < s.size() && s[k] == ' ') k++;
        if (k < s.size() && s[k] == '\t') return fail(k, "L001", "tabs are not allowed in indentation");
        if (k < s.size() && s[k] == '\n') { i = k + 1; newline(i); continue; }
        if (k < s.size() && s[k] == '#') { while (k < s.size() && s[k] != '\n') k++; i = k; if (i < s.size()) { i++; newline(i); continue; } }
        if (k >= s.size()) { i = k; }
        else {
          int w = (int)(k - ls); i = k; bol = false;
          if (w > ind.back() || (TARO_FAULT("lex.indent") && w == ind.back() && w > 4)) { ind.push_back(w); out.push_back({T::Indent, "", line, w, k, k}); }
          else if (w < ind.back()) {
            while (ind.back() > w) { ind.pop_back(); out.push_back({T::Dedent, "", line, w, k, k}); }
            if (ind.back() != w) return fail(k, "L002", "this line's indentation does not match any outer level");
          }
        }
      }
      if (i >= s.size()) break;
      char c = s[i];
      if (c == ' ' || c == '\t' || c == '\f') { i++; continue; }
      if (c == '#') { if (in_expr) return fail(i, "L006", "comments are not supported inside an f-string field"); while (i < s.size() && s[i] != '\n') i++; continue; }
      if (c == '\n') {
        if (br.empty()) { put(T::Newline, i, i + 1, line, col(i)); bol = true; }
        i++; newline(i); continue;
      }
      if (c == '\\') { if (i + 1 < s.size() && s[i+1] == '\n') { i += 2; newline(i); if (i >= s.size()) return fail(i, "L010", "unexpected end after '\\'"); continue; } return fail(i, "L010", "unexpected character after '\\'"); }
      if (ns(c)) {
        size_t a = i; int l = line, co = col(i); while (i < s.size() && (ns(s[i]) || dg(s[i]))) i++;
        if (i < s.size() && (u8)s[i] >= 0x80) return fail(i, "L011", "names use ASCII letters, digits and '_' only");
        string p = s.substr(a, i - a); for (char& x : p) x |= 32;
        if (i < s.size() && (s[i] == '"' || s[i] == '\'') && p.size() <= 2) {
          if (p == "b" || p == "br" || p == "rb") return fail(a, "P102", "bytes are not supported");
          if (p == "r" || p == "u" || p == "f" || p == "fr" || p == "rf") {
            bool f = p.find('f') != string::npos; if (!skip_string(f, p.find('r') != string::npos)) return false;
            put(f ? T::FString : T::String, a, i, l, co); continue;
          }
        }
        put(T::Name, a, i, l, co); continue;
      }
      if (dg(c) || (c == '.' && i + 1 < s.size() && dg(s[i+1]))) { if (!number()) return false; continue; }
      if (c == '"' || c == '\'') { size_t a = i; int l = line, co = col(i); if (!skip_string(false, false)) return false; put(T::String, a, i, l, co); continue; }
      static const char* ops[] = {"**=", "//=", "<<=", ">>=", "...", "**", "//", "<<", ">>", "<=", ">=", "==", "!=", "->", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "@=", ":=", "+", "-", "*", "/", "%", "@", "&", "|", "^", "~", "<", ">", "(", ")", "[", "]", "{", "}", ",", ":", ".", ";", "=", "!"};
      const char* hit = nullptr; for (auto* o : ops) if (s.compare(i, strlen(o), o) == 0) { hit = o; break; }
      if (!hit) return fail(i, "L012", (u8)c >= 0x80 ? "names use ASCII letters, digits and '_' only" : string("unexpected character '") + (c < 32 || c == 127 ? "?" : string(1, c)) + "'");
      if (strchr("([{", *hit) && !hit[1]) br.push_back({*hit, script_pos(sc, line, col(i))});
      else if (strchr(")]}", *hit) && !hit[1]) {
        char want = *hit == ')' ? '(' : *hit == ']' ? '[' : '{';
        if (br.size() <= (in_expr ? 1u : 0u)) return fail(i, "L013", string("unmatched '") + *hit + "'");
        if (br.back().first != want) return fail(i, "L013", string("'") + *hit + "' does not match '" + br.back().first + "'");
        br.pop_back();
      }
      put(T::Op, i, i + strlen(hit), line, col(i)); i += strlen(hit);
    }
    if (br.size() > (in_expr ? 1u : 0u)) { if (!bad) d.error(br.back().second, "L014", string("'") + br.back().first + "' is never closed"); bad = true; return false; }
    if (!in_expr) {
      if (!out.empty() && out.back().t != T::Newline && out.back().t != T::Dedent) { if (!bol) put(T::Newline, i, i, line, col(i)); }
      while (ind.size() > 1) { ind.pop_back(); out.push_back({T::Dedent, "", line + (s.empty() || s.back() == '\n' ? 0 : 1), 0, i, i}); }
    }
    out.push_back({T::End, "", line, col(i), i, i});
    return true;
  }
};
}  // namespace
bool lex(const string& src, const Script& sc, vector<Token>* out, Diags& d, bool in_expr, int l, int c) {
  Lx x(src, sc, *out, d, l, c); return x.run(in_expr);
}
string dump_tokens(const vector<Token>& ts) {
  static const char* n[] = {"NAME", "NUMBER", "STRING", "FSTRING", "OP", "NEWLINE", "INDENT", "DEDENT", "END"};
  string o;
  for (auto& t : ts) {
    o += string(n[(int)t.t]) + " ";
    if (t.t == T::Indent || t.t == T::Dedent || t.t == T::End || t.t == T::Newline) o += std::to_string(t.line) + "\n";
    else { o += std::to_string(t.line) + ":" + std::to_string(t.col) + " " + str_repr(t.s) + "\n"; }
  }
  return o;
}
}  // namespace taro

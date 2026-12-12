#include "base/num.h"
#include <charconv>
#include <cstring>
#include "base/unicode_table.h"

namespace taro {
i64 floor_div(i64 a, i64 b) {
  i64 q = a / b;
  if (TARO_FAULT("num.floordiv_trunc")) return q;
  if (a % b != 0 && ((a < 0) != (b < 0))) q--;
  return q;
}
i64 floor_mod(i64 a, i64 b) {
  if (b == -1) return 0;
  i64 r = a % b;
  if (r != 0 && ((r < 0) != (b < 0))) r += b;
  return r;
}
bool ipow_ok(i64 base, i64 e, i64* r) {
  i64 acc = 1;
  while (e > 0) {
    if (e & 1) if (!mul_ok(acc, base, &acc)) return false;
    e >>= 1;
    if (e && !mul_ok(base, base, &base)) {
      return false;  // more factors remain, and |base| >= 2^32 so the product cannot fit
    }
  }
  *r = acc; return true;
}
double true_div(i64 a, i64 b) {
  const i64 L = i64(1) << 53;
  if ((a <= L && a >= -L && b <= L && b >= -L) || TARO_FAULT("num.naive_div")) return (double)a / (double)b;
  bool neg = (a < 0) != (b < 0);
  u64 ua = a < 0 ? 0 - (u64)a : (u64)a, ub = b < 0 ? 0 - (u64)b : (u64)b;
  if (!ua) return neg ? -0.0 : 0.0;
  // Scale so the quotient has at least 64 significant bits, then round once with a sticky bit.
  int sh = 63 + (64 - __builtin_clzll(ub)) - (64 - __builtin_clzll(ua)) + 1;
  if (sh > 63) {
    // numerator << sh may exceed 128 bits only when ua is small; split the shift.
  }
  unsigned __int128 num = ua; int left = 0;
  int lz = __builtin_clzll(ua) + 64;         // leading zeros in 128 bits
  left = sh < lz ? sh : lz; num <<= left;    // as much as fits
  unsigned __int128 q = num / ub; bool sticky = num % ub != 0;
  int e = -left;
  int bits = 0; for (unsigned __int128 t = q; t; t >>= 1) bits++;
  int drop = bits - 53;
  u64 m;
  if (drop > 0) {
    unsigned __int128 half = (unsigned __int128)1 << (drop - 1), rest = q & (((unsigned __int128)1 << drop) - 1);
    m = (u64)(q >> drop);
    if (rest > half || (rest == half && (sticky || (m & 1)))) m++;
    e += drop;
  } else m = (u64)q;
  double d = (double)m;
  while (e > 0) { d *= 2; e--; }
  while (e < 0) { d /= 2; e++; }
  return neg ? -d : d;
}
int cmp_int_float(i64 a, double b) {
  if (b != b) return 2;
  if (b >= 9223372036854775808.0) return -1;
  if (b < -9223372036854775808.0) return 1;
  double t = m_trunc(b); i64 ib = (i64)t;
  if (a != ib) return a < ib ? -1 : 1;
  double fr = b - t;
  return fr > 0 ? -1 : fr < 0 ? 1 : 0;
}
static double copysign_(double m, double s) { return bitsd((dbits(m) & ~(1ull << 63)) | (dbits(s) & (1ull << 63))); }
double float_mod(double a, double b) {
  double m = m_fmod(a, b);
  if (m != 0) { if ((b < 0) != (m < 0)) m += b; }
  else m = copysign_(0.0, b);
  return m;
}
double float_floor_div(double a, double b) {
  double mod = m_fmod(a, b), div = (a - mod) / b;
  if (mod != 0) { if ((b < 0) != (mod < 0)) div -= 1.0; }
  if (div != 0) {
    double f = m_floor(div);
    if (div - f > 0.5) f += 1.0;
    return f;
  }
  return copysign_(0.0, a / b);
}

// ---- text ----
string fmt_int(i64 v) { char b[32]; auto r = std::to_chars(b, b + 32, v); return string(b, r.ptr); }

// Decimal digits and exponent of the shortest representation; v finite and nonzero allowed zero.
static void shortest(double v, string& digits, int& exp10) {
  char b[64]; auto r = std::to_chars(b, b + 64, v < 0 ? -v : v, std::chars_format::scientific);
  digits.clear(); char* p = b;
  for (; p < r.ptr && *p != 'e'; p++) if (*p != '.') digits += *p;
  exp10 = 0; if (p < r.ptr) { p++; bool n = *p == '-'; if (*p == '+' || *p == '-') p++; std::from_chars(p, r.ptr, exp10); if (n) exp10 = -exp10; }
}
static string exp_text(int e) {
  string s = e < 0 ? "e-" : "e+"; if (e < 0) e = -e;
  if (e < 10) s += '0';
  return s + fmt_int(e);
}
string float_repr(double v) {
  if (v != v) return "nan";
  if (m_isinf(v)) return v < 0 ? "-inf" : "inf";
  string s; if (dbits(v) >> 63) s = "-";
  if (v == 0) return s + "0.0";
  string d; int e; shortest(v, d, e);
  if (TARO_FAULT("num.repr_digits") && d.size() > 15) d.pop_back();
  if (e < -4 || e >= 16) {
    s += d[0]; if (d.size() > 1) { s += '.'; s.append(d, 1, string::npos); }
    return s + exp_text(e);
  }
  if (e < 0) { s += "0."; s.append(-e - 1, '0'); s += d; return s; }
  if ((int)d.size() <= e + 1) { s += d; s.append(e + 1 - d.size(), '0'); return s + ".0"; }
  s.append(d, 0, e + 1); s += '.'; s.append(d, e + 1, string::npos);
  return s;
}
bool uni_numberish(string_view s) {
  for (size_t i = 0; i < s.size();) { int n; u32 c = utf8_decode(s.data() + i, &n); i += n; if (c >= 0x80) for (auto& r : kUniNumberish) if (c >= r[0] && c <= r[1]) return true; }
  return false;
}
bool cp_printable(u32 c) {
  if (c < 0x20 || c == 0x7F) return false;
  if (c < 0x7F) return true;
  size_t lo = 0, hi = sizeof kNonPrintable / sizeof kNonPrintable[0];
  while (lo < hi) { size_t m = (lo + hi) / 2; if (kNonPrintable[m][1] < c) lo = m + 1; else hi = m; }
  return !(lo < sizeof kNonPrintable / sizeof kNonPrintable[0] && kNonPrintable[lo][0] <= c);
}
string str_repr(string_view s) {
  bool sq = false, dq = false;
  for (char c : s) { if (c == '\'') sq = true; if (c == '"') dq = true; }
  char q = sq && !dq ? '"' : '\'';
  string o(1, q); const char* hx = "0123456789abcdef";
  for (size_t i = 0; i < s.size();) {
    int n; u32 c = utf8_decode(s.data() + i, &n);
    if (c == (u32)q || c == '\\') { o += '\\'; o += (char)c; }
    else if (c == '\n') o += "\\n"; else if (c == '\r') o += "\\r"; else if (c == '\t') o += "\\t";
    else if (cp_printable(c)) o.append(s.data() + i, n);
    else if (c < 0x100) { o += "\\x"; o += hx[c >> 4]; o += hx[c & 15]; }
    else if (c < 0x10000) { o += "\\u"; for (int k = 12; k >= 0; k -= 4) o += hx[c >> k & 15]; }
    else { o += "\\U"; for (int k = 28; k >= 0; k -= 4) o += hx[c >> k & 15]; }
    i += n;
  }
  return o + q;
}
static bool py_space(unsigned char c) { return c == ' ' || (c >= 9 && c <= 13) || (c >= 0x1C && c <= 0x1F); }
static string_view strip_ws(string_view s) {
  while (!s.empty() && py_space(s.front())) s.remove_prefix(1);
  while (!s.empty() && py_space(s.back())) s.remove_suffix(1);
  return s;
}
ParseNum parse_int(string_view s, i64* out) {
  s = strip_ws(s);
  bool neg = false;
  if (!s.empty() && (s[0] == '+' || s[0] == '-')) { neg = s[0] == '-'; s.remove_prefix(1); }
  if (s.empty()) return ParseNum::Bad;
  bool prev_us = true, range = false; u64 v = 0;
  for (char c : s) {
    if (c == '_') { if (prev_us) return ParseNum::Bad; prev_us = true; continue; }
    if (c < '0' || c > '9') return ParseNum::Bad;
    prev_us = false;
    u64 lim = neg ? (1ull << 63) : (1ull << 63) - 1;
    if (v > (lim - (u64)(c - '0')) / 10) range = true; else v = v * 10 + (u64)(c - '0');
  }
  if (prev_us) return ParseNum::Bad;
  if (range) return ParseNum::Range;
  *out = neg ? (i64)(0 - v) : (i64)v; return ParseNum::Ok;
}
bool parse_float(string_view s, double* out) {
  s = strip_ws(s);
  bool neg = false;
  if (!s.empty() && (s[0] == '+' || s[0] == '-')) { neg = s[0] == '-'; s.remove_prefix(1); }
  if (s.empty()) return false;
  string low; for (char c : s) low += (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
  if (low == "inf" || low == "infinity") { *out = neg ? -__builtin_inf() : __builtin_inf(); return true; }
  if (low == "nan") { *out = __builtin_nan(""); return true; }
  string t; size_t i = 0; int digits = 0;
  auto run = [&]() -> bool {       // digits with single underscores between
    bool last = false; size_t st = i;
    while (i < low.size()) {
      char c = low[i];
      if (c >= '0' && c <= '9') { t += c; last = true; digits++; i++; }
      else if (c == '_') { if (!last || i + 1 >= low.size() || low[i+1] < '0' || low[i+1] > '9') return false; last = false; i++; }
      else break;
    }
    (void)st; return true;
  };
  if (!run()) return false;
  if (i < low.size() && low[i] == '.') { t += '.'; i++; if (i < low.size() && low[i] == '_') return false; if (!run()) return false; }
  if (!digits) return false;
  if (i < low.size() && low[i] == 'e') {
    t += 'e'; i++;
    if (i < low.size() && (low[i] == '+' || low[i] == '-')) { if (low[i] == '-') t += '-'; i++; }
    int d0 = digits; if (i < low.size() && low[i] == '_') return false;
    if (!run()) return false;
    if (digits == d0) return false;
  }
  if (i != low.size()) return false;
  if (t[0] == '.') t = "0" + t;
  double v = 0; auto r = std::from_chars(t.data(), t.data() + t.size(), v);
  if (r.ec == std::errc::result_out_of_range) {
    // Decide overflow or underflow from the position of the first nonzero digit plus the exponent.
    long e10 = 0, seen = -1, point = -1, k = 0; size_t x = t.find('e');
    string mant = t.substr(0, x);
    for (char c : mant) { if (c == '.') point = k; else { if (c != '0' && seen < 0) seen = k; k++; } }
    if (point < 0) point = k;
    if (x != string::npos) { string ex = t.substr(x + 1); bool n = ex[0] == '-'; for (char c : ex) if (c >= '0' && c <= '9' && e10 < 100000000) e10 = e10 * 10 + (c - '0'); if (n) e10 = -e10; }
    v = (point - seen + e10) > 0 ? __builtin_inf() : 0.0;
  }
  *out = neg ? -v : v; return true;
}
bool round_int(double v, i64* out) {
  if (v != v || v >= 9223372036854775808.0 || v < -9223372036854775808.0) return false;
  double t = m_trunc(v), f = v - t;
  if (f < 0) f = -f;
  i64 i = (i64)t;
  if (f > 0.5 || (f == 0.5 && ((i & 1) || TARO_FAULT("num.round_half_up")))) i += v < 0 ? -1 : 1;
  *out = i; return true;
}
double round_ndigits(double v, int nd) {
  if (v != v || m_isinf(v)) return v;
  char b[800]; auto r = std::to_chars(b, b + 800, v, std::chars_format::fixed, nd);
  double o = 0; std::from_chars(b, r.ptr, o);
  return o;
}

// ---- format specifications ----
bool parse_spec(string_view s, FmtSpec* f) {
  *f = FmtSpec(); size_t i = 0; bool fill_given = false;
  auto isal = [](char c) { return c == '<' || c == '>' || c == '^' || c == '='; };
  if (!s.empty()) {
    int n; u32 c = utf8_decode(s.data(), &n);
    if ((size_t)n < s.size() && isal(s[n])) { f->fill = c; f->align = s[n]; i = n + 1; fill_given = true; }
    else if (isal(s[0])) { f->align = s[0]; i = 1; }
  }
  if (i < s.size() && (s[i] == '+' || s[i] == '-' || s[i] == ' ')) f->sign = s[i++];
  if (i < s.size() && s[i] == '#') { f->alt = true; i++; }
  if (i < s.size() && s[i] == '0') { f->zero = true; if (!fill_given) f->fill = '0'; i++; }
  while (i < s.size() && s[i] >= '0' && s[i] <= '9') { f->width = f->width * 10 + (s[i++] - '0'); if (f->width > 10000) return false; }
  if (i < s.size() && (s[i] == ',' || s[i] == '_')) f->group = s[i++];
  if (i < s.size() && s[i] == '.') {
    i++; if (i >= s.size() || s[i] < '0' || s[i] > '9') return false;
    f->prec = 0; while (i < s.size() && s[i] >= '0' && s[i] <= '9') { f->prec = f->prec * 10 + (s[i++] - '0'); if (f->prec > 400) return false; }
  }
  if (i < s.size()) f->type = s[i++];
  return i == s.size();
}
const char* spec_error(const FmtSpec& f, char kind) {
  auto in = [&](const char* set) { return f.type == 0 || strchr(set, f.type) != nullptr; };
  if (f.alt) return "'#' is not supported";
  if (kind == 's') {
    if (!in("s")) return "this format code does not work with str";
    if (f.sign) return "sign is not allowed with str";
    if (f.group) return "',' and '_' are not allowed with str";
    if (f.align == '=') return "'=' alignment is not allowed with str";
    return "";
  }
  if (kind == 'i') {
    if (!in("dxXobfFeEgG%")) return "this format code does not work with int";
    bool fl = f.type && strchr("fFeEgG%", f.type);
    if (f.prec >= 0 && !fl) return "precision is not allowed with int";
    if (f.group == ',' && f.type && strchr("xXob", f.type)) return "',' is not allowed with this format code";
    return "";
  }
  if (!in("fFeEgG%")) return "this format code does not work with float";
  if (f.type == 0 && f.prec >= 0) return "a precision needs a format code such as 'f' or 'g'";
  return "";
}
static string pad(const string& sign, const string& body, const FmtSpec& f, char def_align) {
  size_t w = utf8_count(sign) + utf8_count(body); size_t n = (size_t)f.width > w ? f.width - w : 0;
  string fl; for (size_t i = 0; i < n; i++) utf8_append(fl, f.fill);
  char a = f.align ? f.align : f.zero && def_align == '>' ? '=' : def_align;
  if (a == '<') return sign + body + fl;
  if (a == '=') return sign + fl + body;
  if (a == '^') { string l, r; for (size_t i = 0; i < n; i++) utf8_append(i < n / 2 ? l : r, f.fill); return l + sign + body + r; }
  return fl + sign + body;
}
// Insert group separators into the leading digits; with '0=' fill, zero-pad to width including separators.
static string group_digits(const string& digits, char sep, int every, int minw) {
  string o; int n = 0;
  for (size_t i = digits.size(); i-- > 0;) { if (n && n % every == 0) o.insert(o.begin(), sep); o.insert(o.begin(), digits[i]); n++; }
  while ((int)o.size() < minw) { if (n % every == 0) { o.insert(o.begin(), sep); if ((int)o.size() >= minw) { o.insert(o.begin(), '0'); n++; break; } } o.insert(o.begin(), '0'); n++; }
  return o;
}
static string sign_text(bool neg, const FmtSpec& f) { return neg ? "-" : f.sign == '+' ? "+" : f.sign == ' ' ? " " : ""; }
static string finish_num(bool neg, string ip, const string& rest, const FmtSpec& f, int every) {
  string sg = sign_text(neg, f);
  if (f.group) {
    int minw = 0;
    if (f.fill == '0' && (f.align == '=' || (!f.align && f.zero))) minw = f.width - (int)sg.size() - (int)rest.size();
    ip = group_digits(ip, f.group, every, minw);
  }
  return pad(sg, ip + rest, f, '>');
}
string format_int(i64 v, const FmtSpec& f) {
  if (f.type && strchr("fFeEgG%", f.type)) return format_float((double)v, f);
  u64 u = v < 0 ? 0 - (u64)v : (u64)v; int base = f.type == 'x' || f.type == 'X' ? 16 : f.type == 'o' ? 8 : f.type == 'b' ? 2 : 10;
  const char* digits = f.type == 'X' ? "0123456789ABCDEF" : "0123456789abcdef"; string d; do { d.insert(d.begin(), digits[u % (u64)base]); u /= (u64)base; } while (u);
  return finish_num(v < 0, d, "", f, base == 10 ? 3 : 4);
}
string format_float(double v, const FmtSpec& f) {
  bool neg = dbits(v) >> 63; if (v != v) neg = false;
  char ty = f.type; bool up = ty == 'F' || ty == 'E' || ty == 'G';
  string ip, rest;
  if (v != v || m_isinf(v)) {
    string t = v != v ? "nan" : "inf"; if (up) for (char& c : t) c -= 32;
    if (ty == '%') rest = "%";
    FmtSpec g = f; g.group = 0;
    return pad(sign_text(neg, f), t + rest, g, '>');
  }
  double a = neg ? -v : v;
  if (ty == 0) { string s = float_repr(a); size_t k = s.find_first_not_of("0123456789"); ip = s.substr(0, k); rest = s.substr(k); return finish_num(neg, ip, rest, f, 3); }
  if (ty == '%') a *= 100;
  int p = f.prec < 0 ? 6 : f.prec; char b[1200]; string s;
  if (ty == 'f' || ty == 'F' || ty == '%') { auto r = std::to_chars(b, b + 1200, a, std::chars_format::fixed, p); s.assign(b, r.ptr); }
  else if (ty == 'e' || ty == 'E') { auto r = std::to_chars(b, b + 1200, a, std::chars_format::scientific, p); s.assign(b, r.ptr); }
  else {
    if (p == 0) p = 1;
    auto r = std::to_chars(b, b + 1200, a, std::chars_format::scientific, p - 1); s.assign(b, r.ptr);
    size_t x = s.find('e'); int e = 0; { const char* q = s.c_str() + x + 1; bool n = *q == '-'; if (*q == '+' || *q == '-') q++; std::from_chars(q, s.c_str() + s.size(), e); if (n) e = -e; }
    if (e >= -4 && e < p) { auto r2 = std::to_chars(b, b + 1200, a, std::chars_format::fixed, p - 1 - e); s.assign(b, r2.ptr); x = s.size(); }
    string m = s.substr(0, x), ex = s.substr(x);
    if (m.find('.') != string::npos) { while (m.back() == '0') m.pop_back(); if (m.back() == '.') m.pop_back(); }
    s = m + ex;
  }
  if (up) for (char& c : s) if (c == 'e') c = 'E';
  size_t k = s.find_first_not_of("0123456789"); if (k == string::npos) k = s.size();
  ip = s.substr(0, k); rest = s.substr(k); if (ty == '%') rest += '%';
  return finish_num(neg, ip, rest, f, 3);
}
string format_str(string_view v, const FmtSpec& f) {
  string s(v);
  if (f.prec >= 0 && utf8_count(s) > (size_t)f.prec) s.resize(utf8_offset(s, f.prec));
  return pad("", s, f, '<');
}

u64 Rng::next() {
  u64 z = (s += 0x9E3779B97F4A7C15ull);
  z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull; z = (z ^ z >> 27) * 0x94D049BB133111EBull;
  return z ^ z >> 31;
}
i64 Rng::below(i64 n) {
  if (n <= 1) return 0;
  u64 un = (u64)n, lim = ~0ull - (~0ull % un + 1) % un, v;
  do v = next(); while (v > lim);
  return (i64)(v % un);
}
}  // namespace taro

// Line-oriented access to number and text routines for conformance tests against CPython.
#include <cstdio>
#include <cstring>
#include <iostream>
#include "base/num.h"
#include "stack/stack.h"
using namespace taro;
static double D(const string& s) { return bitsd(strtoull(s.c_str(), nullptr, 16)); }
static string H(double d) { char b[32]; snprintf(b, 32, "%016llx", (unsigned long long)dbits(d)); return b; }
static string unhex(const string& h) { string o; for (size_t i = 0; i + 1 < h.size(); i += 2) o += (char)strtol(h.substr(i, 2).c_str(), nullptr, 16); return o; }
int main() {
  string line;
  while (std::getline(std::cin, line)) {
    vector<string> w; size_t q = 0; for (;;) { size_t z = line.find(' ', q); w.push_back(line.substr(q, z - q)); if (z == string::npos) break; q = z + 1; }
    while (w.size() < 4) w.push_back(""); const string& c = w[0]; string o = "?"; i64 a = 0, b = 0; if (w.size() > 1) parse_int(w[1], &a); if (w.size() > 2) parse_int(w[2], &b);
    if (c == "repr") o = float_repr(D(w[1])); else if (c == "srepr") o = str_repr(unhex(w.size() > 1 ? w[1] : ""));
    else if (c == "pint") { i64 v; ParseNum r = parse_int(unhex(w[1]), &v); o = r == ParseNum::Bad ? "bad" : r == ParseNum::Range ? "range" : fmt_int(v); }
    else if (c == "pflt") { double v; o = parse_float(unhex(w[1]), &v) ? (v != v ? "nan" : H(v)) : "bad"; }
    else if (c == "div") o = H(true_div(a, b)); else if (c == "fdiv") o = fmt_int(floor_div(a, b)); else if (c == "mod") o = fmt_int(floor_mod(a, b));
    else if (c == "ffdiv") o = H(float_floor_div(D(w[1]), D(w[2]))); else if (c == "ffmod") o = H(float_mod(D(w[1]), D(w[2])));
    else if (c == "cmp") o = fmt_int(cmp_int_float(a, D(w[2]))); else if (c == "round") { i64 v; o = round_int(D(w[1]), &v) ? fmt_int(v) : "range"; } else if (c == "roundn") o = H(round_ndigits(D(w[1]), (int)b));
    else if (c == "fi" || c == "ff" || c == "fs") { FmtSpec f; string sp = unhex(w[2]); if (!parse_spec(sp, &f) || *spec_error(f, c[1])) o = "bad"; else o = c == "fi" ? format_int(a, f) : c == "ff" ? format_float(D(w[1]), f) : format_str(unhex(w[1]), f); }
    else if (c == "m1") { double x = D(w[2]), r; const string& n = w[1]; r = n == "sin" ? m_sin(x) : n == "cos" ? m_cos(x) : n == "tan" ? m_tan(x) : n == "asin" ? m_asin(x) : n == "acos" ? m_acos(x) : n == "atan" ? m_atan(x) : n == "exp" ? m_exp(x) : n == "log" ? m_log(x) : n == "log2" ? m_log2(x) : n == "log10" ? m_log10(x) : n == "sqrt" ? m_sqrt(x) : n == "floor" ? m_floor(x) : n == "ceil" ? m_ceil(x) : m_trunc(x); o = H(r); }
    else if (c == "m2") { double x = D(w[2]), y = D(w[3]); o = H(w[1] == "pow" ? m_pow(x, y) : w[1] == "atan2" ? m_atan2(x, y) : m_fmod(x, y)); }
    else if (c == "dedent") o = sha256_hex(dedent(unhex(w.size() > 1 ? w[1] : ""), nullptr));
    else if (c == "sha") o = sha256_hex(unhex(w.size() > 1 ? w[1] : "")); else if (c == "utf8") o = utf8_valid(unhex(w[1])) ? "1" : "0";
    string e; for (char ch : o) { if (ch == '\n') e += "\\n"; else e += ch; }
    puts(e.c_str());
  }
  return 0;
}

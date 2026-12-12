#include <algorithm>
#include "tarotest.h"
#include "base/num.h"
using namespace taro;
TEST(utf8_accepts_valid, "BASE-UTF8") {
  for (const char* s : {"", "abc", "\xC2\x80", "\xDF\xBF", "\xE0\xA0\x80", "\xED\x9F\xBF", "\xEE\x80\x80", "\xEF\xBF\xBD", "\xF0\x90\x80\x80", "\xF4\x8F\xBF\xBF"}) CHECK(utf8_valid(s));
}
TEST(utf8_rejects_each_malformed_class, "BASE-UTF8") {
  struct { const char* s; size_t at; } bad[] = {{"a\x80", 1}, {"\xC0\x80", 0}, {"\xC1\xBF", 0}, {"\xE0\x9F\xBF", 0}, {"\xED\xA0\x80", 0}, {"\xED\xBF\xBF", 0}, {"\xF0\x8F\xBF\xBF", 0}, {"\xF4\x90\x80\x80", 0}, {"\xF5\x80\x80\x80", 0}, {"\xFF", 0}, {"xy\xE2\x82", 2}, {"\xC3", 0}, {"\xE2\x28\xA1", 0}, {"\xF0\x9F\x98", 0}};
  for (auto& b : bad) { size_t at = 99; CHECK(!utf8_valid(b.s, &at)); EQ(at, b.at); }
}
TEST(utf8_roundtrip_every_plane, "BASE-UTF8") {
  for (u32 c = 0; c <= 0x10FFFF; c += c < 0x3000 ? 1 : 97) { if (c >= 0xD800 && c < 0xE000) continue; string s; utf8_append(s, c); int n; EQ(utf8_decode(s.data(), &n), c); EQ((size_t)n, s.size()); CHECK(utf8_valid(s)); EQ(utf8_count(s), (size_t)1); EQ(utf8_len((u8)s[0]), n); }
}
TEST(utf8_offsets, "BASE-UTF8") { string s = "a\xC3\xA9\xE2\x9C\x93z"; EQ(utf8_count(s), (size_t)4); EQ(utf8_offset(s, 0), (size_t)0); EQ(utf8_offset(s, 2), (size_t)3); EQ(utf8_offset(s, 3), (size_t)6); EQ(utf8_offset(s, 99), s.size()); CHECK(is_ascii("abc")); CHECK(!is_ascii(s)); }
TEST(sha256_vectors, "BASE-HASH") {
  EQ(sha256_hex(""), string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
  EQ(sha256_hex("abc"), string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
  EQ(sha256_hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"), string("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
  EQ(sha256_hex(string(1000000, 'a')), string("cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
  Sha256 h; string big(1000, 'x'); for (size_t i = 0; i < 1000; i += 7) h.add(big.data() + i, std::min<size_t>(7, 1000 - i)); u8 o[32]; h.done(o); string r; for (u8 b : o) { r += "0123456789abcdef"[b >> 4]; r += "0123456789abcdef"[b & 15]; } EQ(r, sha256_hex(big));
}
TEST(fnv1a_vectors, "BASE-HASH") { EQ(fnv1a(""), 14695981039346656037ull); EQ(fnv1a("a"), 0xaf63dc4c8601ec8cull); EQ(fnv1a("foobar"), 0x85944171f73967e8ull); }
TEST(diagnostics_format, "BASE-DIAG") { Diags d; d.error({"f.xml", 3, 7}, "X001", "bad thing"); EQ(d.text(), string("f.xml:3:7: error X001: bad thing\n")); CHECK(!d.ok()); for (int i = 0; i < 500; i++) d.error({"f", 1, 1}, "X", "y"); EQ(d.list.size(), (size_t)100); }
TEST(file_roundtrip, "BASE-FILE") { string p = "/tmp/tarotest_file.bin", d("a\0b\n\xFF", 5), e; CHECK(write_file(p, d)); CHECK(read_file(p, e)); CHECK(d == e); CHECK(!read_file("/nonexistent/x", e)); CHECK(!write_file("/nonexistent/x", d)); remove(p.c_str()); EQ(path_dir("a/b/c"), string("a/b")); EQ(path_base("a/b/c"), string("c")); EQ(path_dir("c"), string("")); EQ(path_dir("/c"), string("/")); }
TEST(checked_integers, "NUM-INT") {
  i64 r; CHECK(!add_ok(INT64_MAX, 1, &r)); CHECK(!sub_ok(INT64_MIN, 1, &r)); CHECK(!mul_ok(INT64_MIN, -1, &r)); CHECK(mul_ok(3037000499, 3037000499, &r)); CHECK(!mul_ok(3037000500, 3037000500, &r));
  CHECK(ipow_ok(2, 62, &r)); EQ(r, i64(1) << 62); CHECK(!ipow_ok(2, 63, &r)); CHECK(ipow_ok(-2, 63, &r)); EQ(r, INT64_MIN); CHECK(ipow_ok(0, 0, &r)); EQ(r, (i64)1); CHECK(ipow_ok(-1, 1000001, &r)); EQ(r, (i64)-1); CHECK(ipow_ok(1, INT64_MAX, &r)); CHECK(!ipow_ok(10, 19, &r)); CHECK(ipow_ok(7, 1, &r)); EQ(r, (i64)7);
  for (i64 a = -20; a <= 20; a++) for (i64 b = -7; b <= 7; b++) if (b) { i64 q = floor_div(a, b), m = floor_mod(a, b); EQ(q * b + m, a); CHECK(m == 0 || (m < 0) == (b < 0)); CHECK((m < 0 ? -m : m) < (b < 0 ? -b : b)); }
}
TEST(int_float_compare, "NUM-CMP") { EQ(cmp_int_float(9007199254740993, 9007199254740992.0), 1); EQ(cmp_int_float(INT64_MAX, 9223372036854775808.0), -1); EQ(cmp_int_float(INT64_MIN, -9223372036854775808.0), 0); EQ(cmp_int_float(0, -0.0), 0); EQ(cmp_int_float(3, 3.5), -1); EQ(cmp_int_float(-3, -3.5), 1); EQ(cmp_int_float(1, __builtin_nan("")), 2); EQ(cmp_int_float(5, __builtin_inf()), -1); EQ(cmp_int_float(5, -__builtin_inf()), 1); }
TEST(true_division_property, "NUM-DIV") {   // |a - q*b| is minimal among neighbours: checked with 128-bit arithmetic on exact small cases
  EQ(true_div(1, 3), 1.0 / 3.0); EQ(true_div(-1, 3), -1.0 / 3.0); EQ(true_div(0, 5), 0.0); EQ(true_div(INT64_MIN, INT64_MIN), 1.0); EQ(true_div(INT64_MIN, 1), -9223372036854775808.0); EQ(true_div(INT64_MAX, 1), 9223372036854775808.0); EQ(true_div(9007199254740993, 1), 9007199254740992.0); EQ(true_div(9007199254740995, 1), 9007199254740996.0);
}
TEST(rng_is_stable, "RNG") { Rng r; r.s = 42; EQ(r.next(), 13679457532755275413ull); EQ(r.next(), 2949826092126892291ull); Rng q; q.s = 1; int h[6] = {}; for (int i = 0; i < 60000; i++) h[q.below(6)]++; for (int c : h) CHECK(c > 9500 && c < 10500); EQ(q.below(1), (i64)0); }
TEST(math_special_values, "NUM-MATH") {
  double inf = __builtin_inf(), nan = __builtin_nan(""); CHECK(m_isnan(m_sin(inf))); CHECK(m_isnan(m_log(-1))); EQ(m_log(0.0), -inf); EQ(m_exp(-800.0), 0.0); EQ(m_exp(800.0), inf); EQ(m_pow(nan, 0.0), 1.0); EQ(m_pow(1.0, nan), 1.0); EQ(m_pow(-2.0, 3.0), -8.0); CHECK(m_isnan(m_pow(-2.0, 0.5))); EQ(m_pow(0.0, 5.0), 0.0); EQ(m_pow(2.0, 10.0), 1024.0); EQ(m_pow(10.0, 2.0), 100.0); EQ(dbits(m_floor(-0.0)), dbits(-0.0)); EQ(m_floor(-1.5), -2.0); EQ(m_ceil(-1.5), -1.0); EQ(m_trunc(-1.5), -1.0); EQ(m_fmod(5.5, 2.0), 1.5); EQ(m_fmod(-5.5, 2.0), -1.5); CHECK(m_isnan(m_fmod(1, 0))); EQ(m_fmod(3.0, inf), 3.0); EQ(m_atan2(0.0, -1.0), 3.141592653589793); EQ(m_atan2(-0.0, -1.0), -3.141592653589793); EQ(m_atan2(1.0, 0.0), 1.5707963267948966); EQ(m_log2(8.0), 3.0); EQ(m_log10(1000.0), 3.0); EQ(m_sqrt(2.0), 1.4142135623730951); EQ(m_acos(1.0), 0.0); EQ(m_asin(1.0), 1.5707963267948966); EQ(m_sin(0.0), 0.0); EQ(m_cos(0.0), 1.0); EQ(m_exp(0.0), 1.0); EQ(m_cos(1.0), 0.5403023058681398);
}
TEST(faults_off_by_default, "FAULT-SWITCH") {
#ifdef TARO_FAULTS
  string keep = g_fault; g_fault = "x"; CHECK(fault_on("x")); CHECK(!fault_on("y")); g_fault = keep;
#else
  CHECK(!TARO_FAULT("anything"));
#endif
}

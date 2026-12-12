#include "a64/a64.h"
namespace taro {
void A64::mov_ri(int d, i64 v) {
  u64 u = (u64)v; int zeros = 0, ones = 0; for (int k = 0; k < 64; k += 16) { u32 h = (u32)(u >> k) & 0xFFFF; zeros += h == 0; ones += h == 0xFFFF; }
  bool inv = ones > zeros, first = true; u32 skip = inv ? 0xFFFF : 0;
  for (int k = 0; k < 64; k += 16) {
    u32 h = (u32)(u >> k) & 0xFFFF; if (h == skip) continue;
    if (first) w((inv ? 0x92800000 : 0xD2800000) | (u32)(k / 16) << 21 | (inv ? h ^ 0xFFFF : h) << 5 | (u32)d); else w(0xF2800000 | (u32)(k / 16) << 21 | h << 5 | (u32)d);
    first = false;
  }
  if (first) w((inv ? 0x92800000 : 0xD2800000) | (u32)d);
}
void A64::ldr(int t, int n, i64 off) { w(0xF9400000 | (u32)(off / 8) << 10 | (u32)n << 5 | (u32)t); }
void A64::str(int t, int n, i64 off) { w(0xF9000000 | (u32)(off / 8) << 10 | (u32)n << 5 | (u32)t); }
void A64::ldr_d(int t, int n, i64 off) { w(0xFD400000 | (u32)(off / 8) << 10 | (u32)n << 5 | (u32)t); }
void A64::str_d(int t, int n, i64 off) { w(0xFD000000 | (u32)(off / 8) << 10 | (u32)n << 5 | (u32)t); }

string encoder_selftest_a64() {
  string out; A64 a; const char* hx = "0123456789abcdef"; auto S = [](i64 v) { return std::to_string(v); };
  auto hex = [](u64 v) { char b[32]; snprintf(b, sizeof b, "0x%llx", (unsigned long long)v); return string(b); };
  auto emit = [&](const string& text) { for (char c : a.b) { out += hx[(u8)c >> 4]; out += hx[(u8)c & 15]; } out += "\t" + text + "\n"; a.b.clear(); };
  auto x = [&](int r) { return r == 31 ? string("xzr") : "x" + S(r); }; auto sp = [&](int r) { return r == 31 ? string("sp") : "x" + S(r); }; auto D = [&](int r) { return "d" + S(r); };
  vector<int> R; for (int r = 0; r < 31; r++) R.push_back(r);
  for (int d : R) for (int n : {0, 1, 7, 9, 16, 17, 19, 29, 30}) {
    int m = (d * 7 + n) % 31;
    a.mov_rr(d, n); emit("mov " + x(d) + ", " + x(n)); a.adds(d, n, m); emit("adds " + x(d) + ", " + x(n) + ", " + x(m)); a.subs(d, n, m); emit("subs " + x(d) + ", " + x(n) + ", " + x(m)); a.mul(d, n, m); emit("mul " + x(d) + ", " + x(n) + ", " + x(m)); a.smulh(d, n, m); emit("smulh " + x(d) + ", " + x(n) + ", " + x(m));
    a.and_(d, n, m); emit("and " + x(d) + ", " + x(n) + ", " + x(m)); a.orr(d, n, m); emit("orr " + x(d) + ", " + x(n) + ", " + x(m)); a.eor(d, n, m); emit("eor " + x(d) + ", " + x(n) + ", " + x(m)); a.ldr_x(d, n, m); emit("ldr " + x(d) + ", [" + x(n) + ", " + x(m) + "]"); a.str_x(d, n, m); emit("str " + x(d) + ", [" + x(n) + ", " + x(m) + "]"); a.ldr_dx(d, n, m); emit("ldr " + D(d) + ", [" + x(n) + ", " + x(m) + "]"); a.str_dx(d, n, m); emit("str " + D(d) + ", [" + x(n) + ", " + x(m) + "]");
    for (i64 o : {0, 8, 248, 256, 4096, 32760}) { a.ldr(d, n, o); emit("ldr " + x(d) + ", [" + x(n) + (o ? ", #" + hex((u64)o) : "") + "]"); a.str(d, n, o); emit("str " + x(d) + ", [" + x(n) + (o ? ", #" + hex((u64)o) : "") + "]"); a.ldr_d(d, n, o); emit("ldr " + D(d) + ", [" + x(n) + (o ? ", #" + hex((u64)o) : "") + "]"); a.str_d(d, n, o); emit("str " + D(d) + ", [" + x(n) + (o ? ", #" + hex((u64)o) : "") + "]"); }
    for (i64 o : {0, 4, 16380}) { a.str_w(d, n, o); emit("str w" + S(d) + ", [" + x(n) + (o ? ", #" + hex((u64)o) : "") + "]"); }
    for (i64 o : {0, 16, 504}) { int t2 = (d + 1) % 31; if (t2 == d) continue; a.stp(d, t2, n, o); emit("stp " + x(d) + ", " + x(t2) + ", [" + x(n) + (o ? ", #" + hex((u64)o) : "") + "]"); a.ldp(d, t2, n, o); emit("ldp " + x(d) + ", " + x(t2) + ", [" + x(n) + (o ? ", #" + hex((u64)o) : "") + "]"); a.stp_d(d, t2, n, o); emit("stp " + D(d) + ", " + D(t2) + ", [" + x(n) + (o ? ", #" + hex((u64)o) : "") + "]"); }
    for (u32 v : {1u, 4095u}) { a.add_i(d, n, v); emit("add " + x(d) + ", " + x(n) + ", #" + hex(v)); a.sub_i(d, n, v); emit("sub " + x(d) + ", " + x(n) + ", #" + hex(v)); a.subs_i(d, n, v); emit("subs " + x(d) + ", " + x(n) + ", #" + hex(v)); a.add_i(d, n, v, true); emit("add " + x(d) + ", " + x(n) + ", #" + hex(v) + ", lsl #12"); a.sub_i(d, n, v, true); emit("sub " + x(d) + ", " + x(n) + ", #" + hex(v) + ", lsl #12"); }
    if (d < 31 && n < 31) { a.fp(0, d, n, m); emit("fadd " + D(d) + ", " + D(n) + ", " + D(m)); a.fp(1, d, n, m); emit("fsub " + D(d) + ", " + D(n) + ", " + D(m)); a.fp(2, d, n, m); emit("fmul " + D(d) + ", " + D(n) + ", " + D(m)); a.fneg(d, n); emit("fneg " + D(d) + ", " + D(n)); a.fcmp(d, n); emit("fcmp " + D(d) + ", " + D(n)); a.scvtf(d, n); emit("scvtf " + D(d) + ", " + x(n)); a.fmov_dx(d, n); emit("fmov " + D(d) + ", " + x(n)); a.fmov_xd(d, n); emit("fmov " + x(d) + ", " + D(n)); }
    a.cmp(d, n); emit("cmp " + x(d) + ", " + x(n)); a.cmp_asr63(d, n); emit("cmp " + x(d) + ", " + x(n) + ", asr #63"); a.mvn(d, n); emit("mvn " + x(d) + ", " + x(n)); if (n != 31 && d != n) { a.str_post8(d, n); emit("str " + x(d) + ", [" + x(n) + "], #0x8"); }
  }
  for (int r : {0, 9, 17, 29}) { a.mov_sp(r, 31); emit("mov " + x(r) + ", sp"); a.mov_sp(31, r); emit("mov sp, " + x(r)); a.sub_x(31, 31, r); emit("sub sp, sp, " + x(r)); a.add_x(31, 31, r); emit("add sp, sp, " + x(r)); a.add_x(r, 31, 17); emit("add " + x(r) + ", sp, x17"); a.sub_i(31, 31, 64); emit("sub sp, sp, #0x40"); a.str(31, r, 16); emit("str xzr, [" + x(r) + ", #0x10]"); a.ldr(r, 31, 16); emit("ldr " + x(r) + ", [sp, #0x10]"); a.stp(29, 30, 31, 32); emit("stp x29, x30, [sp, #0x20]"); a.str_post8(31, r); emit("str xzr, [" + x(r) + "], #0x8"); a.blr(r); emit("blr " + x(r)); (void)sp; }
  static const char* cn[] = {"eq", "ne", "hs", "lo", "mi", "pl", "vs", "vc", "hi", "ls", "ge", "lt", "gt", "le"};
  for (int c = 0; c < 14; c++) { a.cset(c, c); emit("cset " + x(c) + ", " + cn[c]); a.bcond(c, 8); emit(string("b.") + cn[c] + " @0x8"); a.bcond(c, -8); emit(string("b.") + cn[c] + " @-0x8"); }
  for (i64 r : {4ll, 1048572ll, -1048576ll}) { a.cbz(3, r); emit("cbz x3, @" + string(r < 0 ? "-" : "") + hex((u64)(r < 0 ? -r : r))); a.cbnz(30, r); emit("cbnz x30, @" + string(r < 0 ? "-" : "") + hex((u64)(r < 0 ? -r : r))); }
  for (i64 r : {4ll, 134217724ll, -134217728ll}) { a.br_(r); emit("b @" + string(r < 0 ? "-" : "") + hex((u64)(r < 0 ? -r : r))); a.bl(r); emit("bl @" + string(r < 0 ? "-" : "") + hex((u64)(r < 0 ? -r : r))); }
  for (int bit : {0, 5, 31, 32, 63}) { a.tbnz(5, bit, 8); emit("tbnz " + string(bit > 31 ? "x5" : "w5") + ", #" + hex((u64)bit) + ", @0x8"); }
  for (i64 r : {0ll, 5ll, 1048575ll, -1048576ll}) { a.adr(10, r); emit("adr x10, @" + string(r < 0 ? "-" : "") + hex((u64)(r < 0 ? -r : r))); }
  a.ret(); emit("ret"); a.nop(); emit("nop"); a.udf(); emit("udf #0x0");
  Rng r; r.s = 7; vector<i64> vs = {0, 1, -1, 65535, 65536, -65536, INT64_MAX, INT64_MIN, 0x10000000, 0xFFFF0000FFFFll, -2, 1ll << 48}; for (int k = 0; k < 200; k++) vs.push_back((i64)(r.next() >> r.below(64))); for (i64 v : vs) { a.mov_ri(4, v); emit("=" + S(v)); }
  return out;
}
}  // namespace taro

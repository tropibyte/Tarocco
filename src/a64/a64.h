// 64-bit ARM machine code: a small encoder (only the forms we emit) and the code generator.
#pragma once
#include "x64/x64.h"
namespace taro {
struct A64 {
  enum Reg : u8 { X0, X1, X2, X3, X4, X5, X6, X7, X8, X9, X10, X11, X12, X13, X14, X15, X16, X17, X19 = 19, X29 = 29, X30 = 30, SPZ = 31 };   // 31: stack pointer or zero, by instruction
  enum Cond : u8 { EQ, NE, HS, LO, MI, PL, VS, VC, HI, LS, GE, LT, GT, LE };
  string b; u64 base = 0;
  u64 here() const { return base + b.size(); }
  void w(u32 v) { for (int k = 0; k < 32; k += 8) b += (char)(v >> k); }
  void mov_ri(int d, i64 v);                         // one to four instructions
  void mov_rr(int d, int s) { w(0xAA0003E0 | (u32)s << 16 | (u32)d); }
  void mov_sp(int d, int s) { w(0x91000000 | (u32)s << 5 | (u32)d); }             // to or from the stack pointer
  bool ldr_ok(i64 off) const { return off >= 0 && off < 32768 && off % 8 == 0; }
  void ldr(int t, int n, i64 off); void str(int t, int n, i64 off);               // off: 0..32760, a multiple of 8
  void ldr_x(int t, int n, int m) { w(0xF8606800 | (u32)m << 16 | (u32)n << 5 | (u32)t); }
  void str_x(int t, int n, int m) { w(0xF8206800 | (u32)m << 16 | (u32)n << 5 | (u32)t); }
  void str_w(int t, int n, i64 off) { w(0xB9000000 | (u32)(off / 4) << 10 | (u32)n << 5 | (u32)t); }
  void str_post8(int t, int n) { w(0xF8008400 | (u32)n << 5 | (u32)t); }
  void ldr_d(int t, int n, i64 off); void str_d(int t, int n, i64 off);
  void ldr_dx(int t, int n, int m) { w(0xFC606800 | (u32)m << 16 | (u32)n << 5 | (u32)t); }
  void str_dx(int t, int n, int m) { w(0xFC206800 | (u32)m << 16 | (u32)n << 5 | (u32)t); }
  void stp(int t, int t2, int n, i64 off) { w(0xA9000000 | ((u32)(off / 8) & 127) << 15 | (u32)t2 << 10 | (u32)n << 5 | (u32)t); }
  void ldp(int t, int t2, int n, i64 off) { w(0xA9400000 | ((u32)(off / 8) & 127) << 15 | (u32)t2 << 10 | (u32)n << 5 | (u32)t); }
  void stp_d(int t, int t2, int n, i64 off) { w(0x6D000000 | ((u32)(off / 8) & 127) << 15 | (u32)t2 << 10 | (u32)n << 5 | (u32)t); }
  void add_i(int d, int n, u32 v, bool sh = false) { w(0x91000000 | (sh ? 1u << 22 : 0) | v << 10 | (u32)n << 5 | (u32)d); }
  void sub_i(int d, int n, u32 v, bool sh = false) { w(0xD1000000 | (sh ? 1u << 22 : 0) | v << 10 | (u32)n << 5 | (u32)d); }
  void add_x(int d, int n, int m) { w(0x8B206000 | (u32)m << 16 | (u32)n << 5 | (u32)d); }     // extended form: d and n may be the stack pointer
  void sub_x(int d, int n, int m) { w(0xCB206000 | (u32)m << 16 | (u32)n << 5 | (u32)d); }
  void adds(int d, int n, int m) { w(0xAB000000 | (u32)m << 16 | (u32)n << 5 | (u32)d); }
  void subs(int d, int n, int m) { w(0xEB000000 | (u32)m << 16 | (u32)n << 5 | (u32)d); }
  void subs_i(int d, int n, u32 v) { w(0xF1000000 | v << 10 | (u32)n << 5 | (u32)d); }
  void cmp(int n, int m) { subs(SPZ, n, m); }
  void cmp_asr63(int n, int m) { w(0xEB80FC1F | (u32)m << 16 | (u32)n << 5); }                   // compare n with the sign of m spread over 64 bits
  void mul(int d, int n, int m) { w(0x9B007C00 | (u32)m << 16 | (u32)n << 5 | (u32)d); }
  void smulh(int d, int n, int m) { w(0x9B407C00 | (u32)m << 16 | (u32)n << 5 | (u32)d); }
  void and_(int d, int n, int m) { w(0x8A000000 | (u32)m << 16 | (u32)n << 5 | (u32)d); }
  void orr(int d, int n, int m) { w(0xAA000000 | (u32)m << 16 | (u32)n << 5 | (u32)d); }
  void eor(int d, int n, int m) { w(0xCA000000 | (u32)m << 16 | (u32)n << 5 | (u32)d); }
  void mvn(int d, int m) { w(0xAA2003E0 | (u32)m << 16 | (u32)d); }
  void cset(int d, int c) { w(0x9A9F07E0 | (u32)(c ^ 1) << 12 | (u32)d); }
  void bcond(int c, i64 rel) { w(0x54000000 | ((u32)(rel / 4) & 0x7FFFF) << 5 | (u32)c); }
  void br_(i64 rel) { w(0x14000000 | ((u32)(rel / 4) & 0x3FFFFFF)); }
  void bl(i64 rel) { w(0x94000000 | ((u32)(rel / 4) & 0x3FFFFFF)); }
  void blr(int n) { w(0xD63F0000 | (u32)n << 5); }
  void ret() { w(0xD65F03C0); }
  void cbz(int t, i64 rel) { w(0xB4000000 | ((u32)(rel / 4) & 0x7FFFF) << 5 | (u32)t); }
  void cbnz(int t, i64 rel) { w(0xB5000000 | ((u32)(rel / 4) & 0x7FFFF) << 5 | (u32)t); }
  void tbnz(int t, int bit, i64 rel) { w(0x37000000 | (u32)(bit >> 5) << 31 | (u32)(bit & 31) << 19 | ((u32)(rel / 4) & 0x3FFF) << 5 | (u32)t); }
  void adr(int d, i64 rel) { w(0x10000000 | ((u32)rel & 3) << 29 | ((u32)(rel >> 2) & 0x7FFFF) << 5 | (u32)d); }
  void udf() { w(0); }
  void nop() { w(0xD503201F); }
  void fp(int op, int d, int n, int m) { static const u32 k[] = {0x1E602800, 0x1E603800, 0x1E600800}; w(k[op] | (u32)m << 16 | (u32)n << 5 | (u32)d); }   // 0 add 1 subtract 2 multiply, doubles
  void fneg(int d, int n) { w(0x1E614000 | (u32)n << 5 | (u32)d); }
  void fcmp(int n, int m) { w(0x1E602000 | (u32)m << 16 | (u32)n << 5); }
  void scvtf(int d, int n) { w(0x9E620000 | (u32)n << 5 | (u32)d); }
  void fmov_dx(int d, int n) { w(0x9E670000 | (u32)n << 5 | (u32)d); }
  void fmov_xd(int d, int n) { w(0x9E660000 | (u32)n << 5 | (u32)d); }
};
bool generate_a64(const IrProgram& p, const std::function<u64(const string&)>& sym, CodeOut* out, Diags& d);
string encoder_selftest_a64();      // lines "hex<TAB>expected text" for comparison with llvm-objdump
}  // namespace taro

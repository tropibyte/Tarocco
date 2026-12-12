// x86-64 machine code: a small encoder (only the forms we emit) and the code generator.
#pragma once
#include "ir/ir.h"
namespace taro {
enum Reg : u8 { RAX, RCX, RDX, RBX, RSP, RBP, RSI, RDI, R8, R9, R10, R11, R12, R13, R14, R15 };
struct Asm {
  string b; u64 base = 0;
  u64 here() const { return base + b.size(); }
  void byte(int v) { b += (char)v; }
  void i32_(i64 v) { for (int k = 0; k < 4; k++) byte((int)(v >> (8 * k)) & 255); }
  void i64_(u64 v) { for (int k = 0; k < 8; k++) byte((int)(v >> (8 * k)) & 255); }
  // 64-bit integer forms
  void mov_rr(Reg d, Reg s); void mov_ri(Reg d, i64 v); void mov_rm(Reg d, Reg base_, i32 disp); void mov_mr(Reg base_, i32 disp, Reg s); void mov_mi(Reg base_, i32 disp, i32 v);
  void mov_r_abs(Reg d, u64 a); void mov_abs_r(u64 a, Reg s); void mov_abs_i32(u64 a, i32 v); void dec_abs(u64 a);   // absolute 32-bit addresses
  void lea(Reg d, Reg base_, i32 disp); void lea_rip(Reg d, i32 rel);
  void alu_rr(int op, Reg d, Reg s);           // op: 0 add 1 or 4 and 5 sub 6 xor 7 cmp
  void alu_ri(int op, Reg d, i32 v); void imul_rr(Reg d, Reg s); void neg(Reg r); void not_(Reg r); void test_rr(Reg a, Reg b); void bt_mi(Reg base_, i32 disp, int bit); void bts_mi(Reg base_, i32 disp, int bit); void bt_rr(Reg a, Reg b);
  void cmp_abs_i8(u64 a, i8 v);
  void setcc(int cc, Reg r); void movzx8(Reg d, Reg s);
  void jcc(int cc, i32 rel); void jmp(i32 rel); void call(i32 rel); void call_r(Reg r); void call_m(Reg base_, i32 disp); void ret(); void push(Reg r); void pop(Reg r); void leave(); void ud2(); void rep_stosq();
  // doubles
  void movsd_xm(int x, Reg base_, i32 disp); void movsd_mx(Reg base_, i32 disp, int x); void sd(int op, int d, int s);   // op: 0x58 add 0x5C sub 0x59 mul
  void ucomisd(int a, int b); void cvtsi2sd(int x, Reg r); void movq_xr(int x, Reg r); void movq_rx(Reg r, int x); void xorpd(int d, int s);
 private:
  void rex(bool w, int reg, int idx, int rm, bool byte_reg = false); void modrm(int reg, Reg base_, i32 disp); void modrr(int reg, int rm);
};
// Condition codes
enum { CC_O = 0, CC_NO = 1, CC_B = 2, CC_AE = 3, CC_E = 4, CC_NE = 5, CC_BE = 6, CC_A = 7, CC_P = 10, CC_NP = 11, CC_L = 12, CC_GE = 13, CC_LE = 14, CC_G = 15 };
struct CodeOut { string code; vector<u64> fn_addr; };
bool generate(const IrProgram& p, const std::function<u64(const string&)>& sym, CodeOut* out, Diags& d);
string encoder_selftest();          // lines "hex<TAB>expected text" for comparison with objdump
}  // namespace taro

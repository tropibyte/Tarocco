#include "x64/x64.h"
namespace taro {
void Asm::rex(bool w, int reg, int idx, int rm, bool br) { int r = 0x40 | (w ? 8 : 0) | (reg >> 3 & 1) << 2 | (idx >> 3 & 1) << 1 | (rm >> 3 & 1); if (r != 0x40 || (br && (reg >= 4 || rm >= 4))) byte(r); }
void Asm::modrr(int reg, int rm) { byte(0xC0 | (reg & 7) << 3 | (rm & 7)); }
void Asm::modrm(int reg, Reg bs, i32 d) {
  bool d8 = d >= -128 && d <= 127; int mod = d == 0 && (bs & 7) != 5 ? 0 : d8 ? 1 : 2;
  byte(mod << 6 | (reg & 7) << 3 | (bs & 7)); if ((bs & 7) == 4) byte(0x24);
  if (mod == 1) byte(d & 255); else if (mod == 2) i32_(d);
}
void Asm::mov_rr(Reg d, Reg s) { rex(true, s, 0, d); byte(0x89); modrr(s, d); }
void Asm::mov_ri(Reg d, i64 v) {
  if (v == 0) { rex(false, d, 0, d); byte(0x31); modrr(d, d); }
  else if (v > 0 && v <= 0xFFFFFFFFll) { rex(false, 0, 0, d); byte(0xB8 | (d & 7)); i32_(v); }
  else if (v >= INT32_MIN && v < 0) { rex(true, 0, 0, d); byte(0xC7); modrr(0, d); i32_(v); }
  else { rex(true, 0, 0, d); byte(0xB8 | (d & 7)); i64_((u64)v); }
}
void Asm::mov_rm(Reg d, Reg bs, i32 o) { rex(true, d, 0, bs); byte(0x8B); modrm(d, bs, o); }
void Asm::mov_mr(Reg bs, i32 o, Reg s) { rex(true, s, 0, bs); byte(0x89); modrm(s, bs, o); }
void Asm::mov_mi(Reg bs, i32 o, i32 v) { rex(true, 0, 0, bs); byte(0xC7); modrm(0, bs, o); i32_(v); }
static void abs32(Asm& a, int reg, u64 ad) { a.byte((reg & 7) << 3 | 4); a.byte(0x25); a.i32_((i64)ad); }
void Asm::mov_r_abs(Reg d, u64 a) { rex(true, d, 0, 0); byte(0x8B); abs32(*this, d, a); }
void Asm::mov_abs_r(u64 a, Reg s) { rex(true, s, 0, 0); byte(0x89); abs32(*this, s, a); }
void Asm::mov_abs_i32(u64 a, i32 v) { byte(0xC7); abs32(*this, 0, a); i32_(v); }
void Asm::dec_abs(u64 a) { rex(true, 0, 0, 0); byte(0xFF); abs32(*this, 1, a); }
void Asm::cmp_abs_i8(u64 a, i8 v) { byte(0x80); abs32(*this, 7, a); byte(v & 255); }
void Asm::lea(Reg d, Reg bs, i32 o) { rex(true, d, 0, bs); byte(0x8D); modrm(d, bs, o); }
void Asm::lea_rip(Reg d, i32 rel) { rex(true, d, 0, 0); byte(0x8D); byte((d & 7) << 3 | 5); i32_(rel); }
void Asm::alu_rr(int op, Reg d, Reg s) { rex(true, s, 0, d); byte(op << 3 | 1); modrr(s, d); }
void Asm::alu_ri(int op, Reg d, i32 v) { rex(true, 0, 0, d); if (v >= -128 && v <= 127) { byte(0x83); modrr(op, d); byte(v & 255); } else { byte(0x81); modrr(op, d); i32_(v); } }
void Asm::imul_rr(Reg d, Reg s) { rex(true, d, 0, s); byte(0x0F); byte(0xAF); modrr(d, s); }
void Asm::neg(Reg r) { rex(true, 0, 0, r); byte(0xF7); modrr(3, r); }
void Asm::not_(Reg r) { rex(true, 0, 0, r); byte(0xF7); modrr(2, r); }
void Asm::test_rr(Reg a, Reg c) { rex(true, c, 0, a); byte(0x85); modrr(c, a); }
void Asm::bt_mi(Reg bs, i32 o, int bit) { rex(true, 0, 0, bs); byte(0x0F); byte(0xBA); modrm(4, bs, o); byte(bit); }
void Asm::bts_mi(Reg bs, i32 o, int bit) { rex(true, 0, 0, bs); byte(0x0F); byte(0xBA); modrm(5, bs, o); byte(bit); }
void Asm::bt_rr(Reg a, Reg c) { rex(true, c, 0, a); byte(0x0F); byte(0xA3); modrr(c, a); }
void Asm::setcc(int cc, Reg r) { rex(false, 0, 0, r, true); byte(0x0F); byte(0x90 | cc); modrr(0, r); }
void Asm::movzx8(Reg d, Reg s) { rex(true, d, 0, s); byte(0x0F); byte(0xB6); modrr(d, s); }
void Asm::jcc(int cc, i32 rel) { byte(0x0F); byte(0x80 | cc); i32_(rel); }
void Asm::jmp(i32 rel) { byte(0xE9); i32_(rel); }
void Asm::call(i32 rel) { byte(0xE8); i32_(rel); }
void Asm::call_r(Reg r) { rex(false, 0, 0, r); byte(0xFF); modrr(2, r); }
void Asm::call_m(Reg bs, i32 o) { rex(false, 0, 0, bs); byte(0xFF); modrm(2, bs, o); }
void Asm::ret() { byte(0xC3); }
void Asm::push(Reg r) { rex(false, 0, 0, r); byte(0x50 | (r & 7)); }
void Asm::pop(Reg r) { rex(false, 0, 0, r); byte(0x58 | (r & 7)); }
void Asm::leave() { byte(0xC9); }
void Asm::ud2() { byte(0x0F); byte(0x0B); }
void Asm::rep_stosq() { byte(0xF3); byte(0x48); byte(0xAB); }
void Asm::movsd_xm(int x, Reg bs, i32 o) { byte(0xF2); rex(false, x, 0, bs); byte(0x0F); byte(0x10); modrm(x, bs, o); }
void Asm::movsd_mx(Reg bs, i32 o, int x) { byte(0xF2); rex(false, x, 0, bs); byte(0x0F); byte(0x11); modrm(x, bs, o); }
void Asm::sd(int op, int d, int s) { if (TARO_FAULT("enc.sd_swap")) { int t = d; d = s; s = t; } byte(0xF2); rex(false, d, 0, s); byte(0x0F); byte(op); modrr(d, s); }
void Asm::ucomisd(int a, int c) { byte(0x66); rex(false, a, 0, c); byte(0x0F); byte(0x2E); modrr(a, c); }
void Asm::cvtsi2sd(int x, Reg r) { byte(0xF2); rex(true, x, 0, r); byte(0x0F); byte(0x2A); modrr(x, r); }
void Asm::movq_xr(int x, Reg r) { byte(0x66); rex(true, x, 0, r); byte(0x0F); byte(0x6E); modrr(x, r); }
void Asm::movq_rx(Reg r, int x) { byte(0x66); rex(true, x, 0, r); byte(0x0F); byte(0x7E); modrr(x, r); }
void Asm::xorpd(int d, int s) { byte(0x66); rex(false, d, 0, s); byte(0x0F); byte(0x57); modrr(d, s); }

string encoder_selftest() {
  static const char* R64[] = {"rax","rcx","rdx","rbx","rsp","rbp","rsi","rdi","r8","r9","r10","r11","r12","r13","r14","r15"};
  static const char* R32[] = {"eax","ecx","edx","ebx","esp","ebp","esi","edi","r8d","r9d","r10d","r11d","r12d","r13d","r14d","r15d"};
  static const char* R8_[] = {"al","cl","dl","bl","spl","bpl","sil","dil","r8b","r9b","r10b","r11b","r12b","r13b","r14b","r15b"};
  string out; Asm a; const char* hx = "0123456789abcdef";
  auto emit = [&](const string& text) { for (char c : a.b) { out += hx[(u8)c >> 4]; out += hx[(u8)c & 15]; } out += "\t" + text + "\n"; a.b.clear(); };
  auto h = [&](i64 v) { string s; bool n = v < 0; u64 u = n ? 0 - (u64)v : (u64)v; do { s.insert(s.begin(), hx[u & 15]); u >>= 4; } while (u); return string(n ? "-0x" : "0x") + s; };
  auto h64 = [&](i64 v) { string s; u64 u = (u64)v; do { s.insert(s.begin(), hx[u & 15]); u >>= 4; } while (u); return "0x" + s; };
  auto mem = [&](int b, i32 d) { string s = string("QWORD PTR [") + R64[b]; if (d > 0 || (d == 0 && (b & 7) == 5)) s += "+" + h(d); else if (d < 0) s += h(d); return s + "]"; };
  auto addr = [&](int b, i32 d) { string s = string("[") + R64[b]; if (d > 0 || (d == 0 && (b & 7) == 5)) s += "+" + h(d); else if (d < 0) s += h(d); return s + "]"; };
  const i32 disps[] = {0, 8, -8, 127, -128, 128, -129, 0x12345, -0x12345};
  const char* alu[] = {"add", "or", 0, 0, "and", "sub", "xor", "cmp"};
  for (int d = 0; d < 16; d++) {
    Reg r = (Reg)d;
    for (int s = 0; s < 16; s++) {
      a.mov_rr(r, (Reg)s); emit(string("mov ") + R64[d] + "," + R64[s]);
      for (int op : {0, 1, 4, 5, 6, 7}) { a.alu_rr(op, r, (Reg)s); emit(string(alu[op]) + " " + R64[d] + "," + R64[s]); }
      a.imul_rr(r, (Reg)s); emit(string("imul ") + R64[d] + "," + R64[s]);
      a.test_rr(r, (Reg)s); emit(string("test ") + R64[d] + "," + R64[s]);
      a.movzx8(r, (Reg)s); emit(string("movzx ") + R64[d] + "," + R8_[s]);
      a.bt_rr(r, (Reg)s); emit(string("bt ") + R64[d] + "," + R64[s]);
    }
    for (int b = 0; b < 16; b++) for (i32 q : disps) {
      a.mov_rm(r, (Reg)b, q); emit(string("mov ") + R64[d] + "," + mem(b, q));
      a.mov_mr((Reg)b, q, r); emit(string("mov ") + mem(b, q) + "," + R64[d]);
      a.lea(r, (Reg)b, q); emit(string("lea ") + R64[d] + "," + addr(b, q));
      a.movsd_xm(d, (Reg)b, q); emit("movsd xmm" + std::to_string(d) + "," + mem(b, q));
      a.movsd_mx((Reg)b, q, d); emit("movsd " + mem(b, q) + ",xmm" + std::to_string(d));
    }
    for (i32 q : disps) { a.mov_mi(r, q, 77); emit("mov " + mem(d, q) + ",0x4d"); a.mov_mi(r, q, -2); emit("mov " + mem(d, q) + ",0xfffffffffffffffe"); a.bt_mi(r, q, 5); emit("bt " + mem(d, q) + ",0x5"); a.bts_mi(r, q, 61); emit("bts " + mem(d, q) + ",0x3d"); a.call_m(r, q); emit("call " + mem(d, q)); }
    a.mov_ri(r, 0); emit(string("xor ") + R32[d] + "," + R32[d]);
    a.mov_ri(r, 0x7fffffff); emit(string("mov ") + R32[d] + ",0x7fffffff"); a.mov_ri(r, 0xfedcba98ll); emit(string("mov ") + R32[d] + ",0xfedcba98");
    a.mov_ri(r, -5); emit(string("mov ") + R64[d] + ",0xfffffffffffffffb"); a.mov_ri(r, 0x123456789abcdefll); emit(string("movabs ") + R64[d] + ",0x123456789abcdef"); a.mov_ri(r, INT64_MIN); emit(string("movabs ") + R64[d] + ",0x8000000000000000");
    for (int op : {0, 1, 4, 5, 6, 7}) for (i32 v : {1, -1, 127, -128}) { a.alu_ri(op, r, v); emit(string(alu[op]) + " " + R64[d] + "," + h64(v)); }
    for (int op : {0, 1, 4, 5, 6, 7}) for (i32 v : {128, -129, 0x123456}) { a.alu_ri(op, r, v); string t = string(alu[op]) + " " + R64[d] + "," + h64(v); emit(t); }
    a.neg(r); emit(string("neg ") + R64[d]); a.not_(r); emit(string("not ") + R64[d]); a.push(r); emit(string("push ") + R64[d]); a.pop(r); emit(string("pop ") + R64[d]); a.call_r(r); emit(string("call ") + R64[d]);
    static const char* cc[] = {"o","no","b","ae","e","ne","be","a","s","ns","p","np","l","ge","le","g"};
    a.setcc(d, RCX); emit(string("set") + cc[d] + " cl"); a.setcc(CC_E, r); emit(string("sete ") + R8_[d]);
    a.jcc(d, 0); emit(string("j") + cc[d] + " 0x6");
    a.mov_r_abs(r, 0x20001234); emit(string("mov ") + R64[d] + ",QWORD PTR ds:0x20001234"); a.mov_abs_r(0x20001234, r); emit(string("mov QWORD PTR ds:0x20001234,") + R64[d]);
    a.lea_rip(r, 0); emit(string("lea ") + R64[d] + ",[rip+0x0]");
    for (int s = 0; s < 16; s++) {
      string x = "xmm" + std::to_string(d), y = "xmm" + std::to_string(s);
      a.sd(0x58, d, s); emit("addsd " + x + "," + y); a.sd(0x5C, d, s); emit("subsd " + x + "," + y); a.sd(0x59, d, s); emit("mulsd " + x + "," + y);
      a.ucomisd(d, s); emit("ucomisd " + x + "," + y); a.xorpd(d, s); emit("xorpd " + x + "," + y);
      a.cvtsi2sd(d, (Reg)s); emit("cvtsi2sd " + x + "," + R64[s]); a.movq_xr(d, (Reg)s); emit("movq " + x + "," + R64[s]); a.movq_rx((Reg)s, d); emit(string("movq ") + R64[s] + "," + x);
    }
  }
  a.mov_abs_i32(0x20001234, 99); emit("mov DWORD PTR ds:0x20001234,0x63"); a.dec_abs(0x20001234); emit("dec QWORD PTR ds:0x20001234"); a.cmp_abs_i8(0x20001234, 0); emit("cmp BYTE PTR ds:0x20001234,0x0");
  a.jmp(0); emit("jmp 0x5"); a.call(0); emit("call 0x5"); a.ret(); emit("ret"); a.leave(); emit("leave"); a.ud2(); emit("ud2"); a.rep_stosq(); emit("rep stos QWORD PTR es:[rdi],rax");
  return out;
}
}  // namespace taro

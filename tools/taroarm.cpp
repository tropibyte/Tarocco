// A 64-bit ARM processor in software, for tests only: runs a static Linux or Android executable on an x86-64 machine.
//   taroarm program args...              runs it
//   taroarm --decode program             prints "address name" for every instruction word in executable segments (checked against llvm-objdump)
//   TAROARM_COUNT=1                      prints the number of executed instructions at the end
// The guest's memory is the host's own (the program is mapped at its fixed addresses), so system calls only need renumbering.
// Rules: an instruction that is not implemented, or not defined, stops the program with its address. Nothing is guessed.
#include <elf.h>
#include <fcntl.h>
#include <sys/auxv.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <cmath>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include "base/base.h"
using namespace taro;
namespace {
using u128 = unsigned __int128; using i128 = __int128;
union Vec { u8 b[16]; u16 h[8]; u32 s[4]; u64 d[2]; i8 sb[16]; i16 sh[8]; i32 ss[4]; i64 sd[2]; float f[4]; double g[2]; };
enum { ZR = 31, SP = 32, SINK = 33 };         // x[31] always reads 0; writes to the zero register go to x[33]
struct Cpu { u64 x[34]; u64 pc; Vec v[32]; bool n, z, c, o; u32 fpcr, fpsr; u64 tls, excl; bool excl_on; u64 count; };
struct Ins { void (*f)(Cpu&, const Ins&); const char* name; u64 imm; u32 raw; u8 rd, rn, rm, ra, a, b, c, e; };
[[noreturn]] void stop(const Cpu& c, const char* what, u32 raw) { fprintf(stderr, "taroarm: %s at %#lx: %08x\n", what, (unsigned long)c.pc - 4, raw); _exit(99); }
#define H(n) void n([[maybe_unused]] Cpu& c, [[maybe_unused]] const Ins& i)
#define X c.x
inline void* at_(u64 a) { return (void*)((i64)(a << 8) >> 8); }      // the top byte of an address is ignored, as Linux sets ARM up
template <class T> T ld(u64 a) { T t; memcpy(&t, at_(a), sizeof t); return t; }
template <class T> void st(u64 a, T t) { memcpy(at_(a), &t, sizeof t); }
u64 bits(u64 v, int hi, int lo) { return v >> lo & ((hi - lo == 63) ? ~0ull : (1ull << (hi - lo + 1)) - 1); }
i64 sx(u64 v, int n) { return (i64)(v << (64 - n)) >> (64 - n); }
u64 w32(bool sf, u64 v) { return sf ? v : (u32)v; }
H(undef) { stop(c, "undefined instruction", i.raw); }
H(todo) { stop(c, "instruction not implemented", i.raw); }
// ---- flags ----
bool cond(const Cpu& c, int k) {
  bool r; switch (k >> 1) { case 0: r = c.z; break; case 1: r = c.c; break; case 2: r = c.n; break; case 3: r = c.o; break; case 4: r = c.c && !c.z; break; case 5: r = c.n == c.o; break; case 6: r = c.n == c.o && !c.z; break; default: return true; }
  return k & 1 ? !r : r;
}
u64 addc(Cpu& c, bool sf, u64 a, u64 b, bool cin, bool set) {
  if (sf) { u64 r = a + b + cin; if (set) { u128 w = (u128)a + b + cin; c.n = (i64)r < 0; c.z = !r; c.c = (u64)(w >> 64) != 0; c.o = (~(a ^ b) & (a ^ r)) >> 63; } return r; }
  u32 x = (u32)a, y = (u32)b, r = x + y + cin; if (set) { u64 w = (u64)x + y + cin; c.n = (i32)r < 0; c.z = !r; c.c = w >> 32 != 0; c.o = (~(x ^ y) & (x ^ r)) >> 31; } return r;
}
void nz(Cpu& c, bool sf, u64 r) { c.n = sf ? (i64)r < 0 : (i32)r < 0; c.z = sf ? !r : !(u32)r; c.c = c.o = false; }
// ---- integer: a = 64-bit form, b = options ----
H(adr) { X[i.rd] = i.imm; }
template <bool sub, bool set> H(add_i) { X[i.rd] = addc(c, i.a, X[i.rn], sub ? ~i.imm : i.imm, sub, set); }
u64 shifted(const Cpu& c, const Ins& i) {        // b = kind, imm = amount
  u64 v = c.x[i.rm]; int n = (int)i.imm; if (!i.a) v = (u32)v;
  switch (i.b) { case 0: v <<= n; break; case 1: v >>= n; break; case 2: v = i.a ? (u64)((i64)v >> n) : (u32)((i32)v >> n); break; default: if (n) v = i.a ? v >> n | v << (64 - n) : (u32)v >> n | (u32)v << (32 - n); }
  return w32(i.a, v);
}
template <bool sub, bool set> H(add_r) { u64 m = shifted(c, i); X[i.rd] = addc(c, i.a, X[i.rn], sub ? ~m : m, sub, set); }
template <bool sub, bool set> H(add_x) {         // extended register: b = option, imm = shift
  u64 m = X[i.rm]; switch (i.b) { case 0: m = (u8)m; break; case 1: m = (u16)m; break; case 2: m = (u32)m; break; case 3: break; case 4: m = (u64)(i64)(i8)m; break; case 5: m = (u64)(i64)(i16)m; break; case 6: m = (u64)(i64)(i32)m; break; default: break; }
  m <<= i.imm; X[i.rd] = addc(c, i.a, X[i.rn], sub ? ~m : m, sub, set);
}
template <int op, bool set> H(logic_i) { u64 r = op == 0 ? X[i.rn] & i.imm : op == 1 ? X[i.rn] | i.imm : X[i.rn] ^ i.imm; r = w32(i.a, r); if (set) nz(c, i.a, r); X[i.rd] = r; }
template <int op, bool inv, bool set> H(logic_r) { u64 m = shifted(c, i); if (inv) m = ~m; u64 r = op == 0 ? X[i.rn] & m : op == 1 ? X[i.rn] | m : X[i.rn] ^ m; r = w32(i.a, r); if (set) nz(c, i.a, r); X[i.rd] = r; }
H(movz) { X[i.rd] = i.imm; }
H(movk) { X[i.rd] = w32(i.a, (X[i.rd] & ~(0xFFFFull << i.b)) | i.imm); }
template <int kind> H(bitfield) {                // 0 signed, 1 insert, 2 unsigned; b = r, e = s
  int r = i.b, s = i.e, W = i.a ? 64 : 32; u64 v = w32(i.a, X[i.rn]), out, old = kind == 1 ? X[i.rd] : 0;
  if (s >= r) { int n = s - r + 1; u64 f = v >> r & (n == 64 ? ~0ull : (1ull << n) - 1); if (kind == 0) f = (u64)sx(f, n); out = kind == 1 ? (old & ~(n == 64 ? ~0ull : (1ull << n) - 1)) | f : f; }
  else { int n = s + 1, at = W - r; u64 m = (1ull << n) - 1, f = (v & m) << at; if (kind == 0) f = (u64)sx(v & m, n) << at; out = kind == 1 ? (old & ~(m << at)) | f : f; }
  X[i.rd] = w32(i.a, out);
}
H(extr) { int n = (int)i.imm; u64 hi = X[i.rn], lo = X[i.rm]; X[i.rd] = i.a ? (n ? lo >> n | hi << (64 - n) : lo) : (n ? (u32)lo >> n | (u32)hi << (32 - n) : (u32)lo); }
H(b_) { c.pc = i.imm; }
H(bl_) { X[30] = c.pc; c.pc = i.imm; }
H(bcond) { if (cond(c, i.a)) c.pc = i.imm; }
template <bool nonzero> H(cbz) { if ((w32(i.a, X[i.rd]) != 0) == nonzero) c.pc = i.imm; }
template <bool nonzero> H(tbz) { if ((X[i.rd] >> i.a & 1) == nonzero) c.pc = i.imm; }
H(br) { c.pc = X[i.rn]; }
H(blr) { u64 t = X[i.rn]; X[30] = c.pc; c.pc = t; }
H(nop) {}
H(clrex) { c.excl_on = false; }
H(fence) { __sync_synchronize(); }
H(brk) { stop(c, "breakpoint", i.raw); }
H(mrs) {
  switch (i.imm) { case 0xDE82: X[i.rd] = c.tls; break; case 0xDA20: X[i.rd] = c.fpcr; break; case 0xDA21: X[i.rd] = c.fpsr; break; case 0xD801: X[i.rd] = 0x8444C004; break; case 0xD807: X[i.rd] = 4; break; case 0xDF02: { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); X[i.rd] = (u64)t.tv_sec * 1000000000ull + (u64)t.tv_nsec; break; } case 0xDF00: X[i.rd] = 1000000000; break; case 0xDA10: X[i.rd] = (u64)c.n << 31 | (u64)c.z << 30 | (u64)c.c << 29 | (u64)c.o << 28; break; default: stop(c, "system register not implemented", i.raw); }
}
H(msr) { u64 v = X[i.rd]; switch (i.imm) { case 0xDE82: c.tls = v; break; case 0xDA20: if (v & 0x03C00000) stop(c, "floating-point mode not implemented", i.raw); c.fpcr = (u32)v; break; case 0xDA21: c.fpsr = (u32)v; break; case 0xDA10: c.n = v >> 31 & 1; c.z = v >> 30 & 1; c.c = v >> 29 & 1; c.o = v >> 28 & 1; break; default: stop(c, "system register not implemented", i.raw); } }
H(dc_zva) { memset(at_(X[i.rd] & ~63ull), 0, 64); }
template <bool sub, bool set> H(adc) { X[i.rd] = addc(c, i.a, X[i.rn], sub ? ~X[i.rm] : X[i.rm], c.c, set); }
template <bool sub> H(ccmp) { u64 m = i.e ? i.rm : X[i.rm]; if (cond(c, i.b)) addc(c, i.a, X[i.rn], sub ? ~m : m, sub, true); else { c.n = i.c >> 3 & 1; c.z = i.c >> 2 & 1; c.c = i.c >> 1 & 1; c.o = i.c & 1; } }
template <int k> H(csel) { u64 r; if (cond(c, i.b)) r = X[i.rn]; else { r = X[i.rm]; if (k == 1) r++; if (k == 2) r = ~r; if (k == 3) r = 0 - r; } X[i.rd] = w32(i.a, r); }
H(rbit) { u64 v = X[i.rn], r = 0; int W = i.a ? 64 : 32; for (int k = 0; k < W; k++) r |= (v >> k & 1) << (W - 1 - k); X[i.rd] = r; }
H(rev16) { u64 v = X[i.rn]; X[i.rd] = w32(i.a, (v & 0x00FF00FF00FF00FFull) << 8 | (v >> 8 & 0x00FF00FF00FF00FFull)); }
H(rev32) { u64 v = X[i.rn]; X[i.rd] = i.a ? (u64)__builtin_bswap32((u32)(v >> 32)) << 32 | __builtin_bswap32((u32)v) : __builtin_bswap32((u32)v); }
H(rev64) { X[i.rd] = __builtin_bswap64(X[i.rn]); }
H(clz) { u64 v = X[i.rn]; X[i.rd] = i.a ? (v ? (u64)__builtin_clzll(v) : 64) : ((u32)v ? (u64)__builtin_clz((u32)v) : 32); }
H(cls) { u64 v = X[i.rn]; X[i.rd] = i.a ? (u64)__builtin_clrsbll((i64)v) : (u64)__builtin_clrsb((i32)v); }
H(udiv) { u64 a = w32(i.a, X[i.rn]), b = w32(i.a, X[i.rm]); X[i.rd] = b ? a / b : 0; }
H(sdiv) { if (i.a) { i64 a = (i64)X[i.rn], b = (i64)X[i.rm]; X[i.rd] = !b ? 0 : b == -1 ? 0 - (u64)a : (u64)(a / b); } else { i32 a = (i32)X[i.rn], b = (i32)X[i.rm]; X[i.rd] = !b ? 0 : b == -1 ? 0 - (u32)a : (u32)(a / b); } }
template <int k> H(shiftv) { int W = i.a ? 64 : 32, n = (int)(X[i.rm] & (u64)(W - 1)); u64 v = w32(i.a, X[i.rn]), r = k == 0 ? v << n : k == 1 ? v >> n : k == 2 ? (i.a ? (u64)((i64)v >> n) : (u32)((i32)v >> n)) : n ? v >> n | v << (W - n) : v; X[i.rd] = w32(i.a, r); }
template <bool sub> H(madd) { u64 p = X[i.rn] * X[i.rm]; X[i.rd] = w32(i.a, sub ? X[i.ra] - p : X[i.ra] + p); }
template <bool sub, bool sg> H(maddl) { u64 p = sg ? (u64)((i64)(i32)X[i.rn] * (i64)(i32)X[i.rm]) : (u64)(u32)X[i.rn] * (u32)X[i.rm]; X[i.rd] = sub ? X[i.ra] - p : X[i.ra] + p; }
H(smulh) { X[i.rd] = (u64)((i128)(i64)X[i.rn] * (i64)X[i.rm] >> 64); }
H(umulh) { X[i.rd] = (u64)((u128)X[i.rn] * X[i.rm] >> 64); }
H(crc32cx) { u32 r = (u32)X[i.rn]; u64 v = X[i.rm]; int n = 8 << i.b; for (int k = 0; k < n; k++) { u32 b = (r ^ (u32)(v >> k)) & 1; r = r >> 1 ^ (b ? (i.e ? 0x82F63B78u : 0xEDB88320u) : 0); } X[i.rd] = r; }
// ---- loads and stores. addressing: e = 0 [n,#imm]  1 post-index  3 pre-index  2 register offset (b = option, c = shift) ----
u64 addr(Cpu& c, const Ins& i) {
  u64 a = c.x[i.rn];
  if (i.e == 0) return a + i.imm;
  if (i.e == 1) { c.x[i.rn] = a + i.imm; return a; }
  if (i.e == 3) { a += i.imm; c.x[i.rn] = a; return a; }
  u64 m = c.x[i.rm]; if (i.b == 2) m = (u32)m; else if (i.b == 6) m = (u64)(i64)(i32)m; return a + (m << i.c);
}
template <class T, class R> H(load) { u64 a = addr(c, i); X[i.rd] = (u64)(R)(T)ld<T>(a); }
template <class T> H(store) { u64 v = X[i.rd]; u64 a = addr(c, i); st<T>(a, (T)v); }
template <int n> H(vload) { u64 a = addr(c, i); Vec v{}; memcpy(&v, at_(a), n); c.v[i.rd] = v; }
template <int n> H(vstore) { u64 a = addr(c, i); memcpy(at_(a), &c.v[i.rd], n); }
template <class T, class R> H(loadp) { u64 a = addr(c, i); T p = ld<T>(a), q = ld<T>(a + sizeof(T)); X[i.rd] = (u64)(R)p; X[i.ra] = (u64)(R)q; }
template <class T> H(storep) { T p = (T)X[i.rd], q = (T)X[i.ra]; u64 a = addr(c, i); st<T>(a, p); st<T>(a + sizeof(T), q); }
template <int n> H(vloadp) { u64 a = addr(c, i); Vec p{}, q{}; memcpy(&p, at_(a), n); memcpy(&q, at_(a + n), n); c.v[i.rd] = p; c.v[i.ra] = q; }
template <int n> H(vstorep) { u64 a = addr(c, i); memcpy(at_(a), &c.v[i.rd], n); memcpy(at_(a + n), &c.v[i.ra], n); }
template <class T, class R> H(load_lit) { X[i.rd] = (u64)(R)ld<T>(i.imm); }
template <int n> H(vload_lit) { Vec v{}; memcpy(&v, (void*)i.imm, n); c.v[i.rd] = v; }
template <class T> H(ldxr) { u64 a = X[i.rn]; X[i.rd] = ld<T>(a); c.excl = a; c.excl_on = true; }
template <class T> H(stxr) { u64 a = X[i.rn]; bool ok = c.excl_on && c.excl == a; if (ok) st<T>(a, (T)X[i.rd]); c.excl_on = false; X[i.rm] = !ok; }
template <class T> H(ldar) { X[i.rd] = ld<T>(X[i.rn]); }
template <class T> H(stlr) { st<T>(X[i.rn], (T)X[i.rd]); }
H(ldst_multi) {      // ld1/st1/ld2.. of whole registers: a = q, b = registers, c = interleave, ra = element size log2, e = load | post<<1
  int n = i.a ? 16 : 8; u64 at = X[i.rn]; Vec t[4];
  if (i.c == 1) { for (int k = 0; k < i.b; k++) { Vec& v = c.v[(i.rd + k) & 31]; if (i.e & 1) { Vec z{}; memcpy(&z, at_(at + (u64)(k * n)), (size_t)n); v = z; } else memcpy(at_(at + (u64)(k * n)), &v, (size_t)n); } }
  else { int es = 1 << i.ra, el = n / es; for (int k = 0; k < i.b; k++) { if (i.e & 1) memset(&t[k], 0, 16); else t[k] = c.v[(i.rd + k) & 31]; }
    for (int q = 0; q < el; q++) for (int k = 0; k < i.b; k++) { void* m = at_(at + (u64)((q * i.b + k) * es)); if (i.e & 1) memcpy(&t[k].b[q * es], m, (size_t)es); else memcpy(m, &t[k].b[q * es], (size_t)es); }
    if (i.e & 1) for (int k = 0; k < i.b; k++) c.v[(i.rd + k) & 31] = t[k]; }
  if (i.e & 2) X[i.rn] = at + (i.rm == ZR ? (u64)(n * i.b) : X[i.rm]);
}
H(ldst_one) {        // one element (imm = byte position) or replicate (b = 1); ra = size log2, e = load | post<<1
  u64 at = X[i.rn]; int es = 1 << i.ra; Vec& v = c.v[i.rd];
  if (i.b) { Vec z{}; for (int k = 0; k < (i.a ? 16 : 8); k += es) memcpy(&z.b[k], at_(at), (size_t)es); v = z; } else if (i.e & 1) memcpy(&v.b[i.imm], at_(at), (size_t)es); else memcpy(at_(at), &v.b[i.imm], (size_t)es);
  if (i.e & 2) X[i.rn] = at + (i.rm == ZR ? (u64)es : X[i.rm]);
}
// ---- floating point, scalar. ARM gives the positive default NaN for invalid operations, x86 the negative one. ----
double fix(double r, double a, double b = 0) { return r != r && a == a && b == b ? __builtin_bit_cast(double, 0x7FF8000000000000ull) : r; }
float fix(float r, float a, float b = 0) { return r != r && a == a && b == b ? __builtin_bit_cast(float, 0x7FC00000u) : r; }
template <class F> F& fr(Cpu& c, int n) { if constexpr (sizeof(F) == 8) return c.v[n].g[0]; else return c.v[n].f[0]; }
template <class F> void setf(Cpu& c, int n, F v) { Vec z{}; if constexpr (sizeof(F) == 8) z.g[0] = v; else z.f[0] = v; c.v[n] = z; }
template <class F> F quiet(F v) { if constexpr (sizeof(F) == 8) return __builtin_bit_cast(double, __builtin_bit_cast(u64, v) | 1ull << 51); else return __builtin_bit_cast(float, __builtin_bit_cast(u32, v) | 1u << 22); }
template <class F> F fmax_(F a, F b, bool mn, bool num) {
  if (a != a || b != b) { if (num && a != a && b == b) return b; if (num && b != b && a == a) return a; return quiet(a != a ? a : b); }
  if (a == 0 && b == 0) return (std::signbit(a) && std::signbit(b)) || (mn && (std::signbit(a) || std::signbit(b))) ? -F(0) : F(0);
  return mn ? (a < b ? a : b) : (a > b ? a : b);
}
template <class F> F fop(int op, F a, F b) { switch (op) { case 0: return fix(a * b, a, b); case 1: return fix(a / b, a, b); case 2: return fix(a + b, a, b); case 3: return fix(a - b, a, b); case 4: return fmax_(a, b, false, false); case 5: return fmax_(a, b, true, false); case 6: return fmax_(a, b, false, true); case 7: return fmax_(a, b, true, true); default: { F r = fix(a * b, a, b); return r != r && a == a && b == b ? r : -r; } } }
template <class F, int op> H(f2) { setf<F>(c, i.rd, fop<F>(op, fr<F>(c, i.rn), fr<F>(c, i.rm))); }
template <class F> H(fmov_r) { setf<F>(c, i.rd, fr<F>(c, i.rn)); }
template <class F> void flip(Cpu& c, const Ins& i, int k) { using U = std::conditional_t<sizeof(F) == 8, u64, u32>; U v = __builtin_bit_cast(U, fr<F>(c, i.rn)), s = U(1) << (sizeof(F) * 8 - 1); v = k ? v ^ s : v & ~s; setf<F>(c, i.rd, __builtin_bit_cast(F, v)); }
template <class F> H(fabs_) { flip<F>(c, i, 0); }
template <class F> H(fneg) { flip<F>(c, i, 1); }
template <class F> H(fsqrt) { F a = fr<F>(c, i.rn), r; if constexpr (sizeof(F) == 8) r = __builtin_sqrt(a); else r = __builtin_sqrtf(a); setf<F>(c, i.rd, fix(r, a)); }
template <class A, class B> H(fcvt) { A a = fr<A>(c, i.rn); B r = (B)a; setf<B>(c, i.rd, r); }
template <class F> F roundm(F v, int m) {       // 0 nearest even, 1 up, 2 down, 3 to zero, 4 nearest away
  if (v != v) return quiet(v);
  switch (m) { case 0: return (F)__builtin_rint((double)v); case 1: return (F)__builtin_ceil((double)v); case 2: return (F)__builtin_floor((double)v); case 3: return (F)__builtin_trunc((double)v); default: return (F)__builtin_round((double)v); }
}
template <class F, int m> H(frint) { setf<F>(c, i.rd, roundm(fr<F>(c, i.rn), m)); }
template <class F> H(fimm) { setf<F>(c, i.rd, (F)__builtin_bit_cast(double, i.imm)); }
template <class F> H(fcmp) { F a = fr<F>(c, i.rn), b = i.b ? F(0) : fr<F>(c, i.rm); if (a != a || b != b) { c.n = c.z = false; c.c = c.o = true; } else { c.n = a < b; c.z = a == b; c.c = !(a < b); c.o = false; } }
template <class F> H(fccmp) { if (cond(c, i.b)) { Ins k = i; k.b = 0; fcmp<F>(c, k); } else { c.n = i.c >> 3 & 1; c.z = i.c >> 2 & 1; c.c = i.c >> 1 & 1; c.o = i.c & 1; } }
template <class F> H(fcsel) { setf<F>(c, i.rd, fr<F>(c, cond(c, i.b) ? i.rn : i.rm)); }
template <class F> H(fmadd) { F a = fr<F>(c, i.ra), n = fr<F>(c, i.rn), m = fr<F>(c, i.rm); if (i.b & 1) n = -n; if (i.b & 2) a = -a; setf<F>(c, i.rd, fix((F)(sizeof(F) == 8 ? __builtin_fma((double)n, (double)m, (double)a) : (double)__builtin_fmaf((float)n, (float)m, (float)a)), fix(n, m), a)); }
template <class F, class I> H(cvt_if) { F r = i.b ? (F)((I)X[i.rn]) / (F)(1ull << i.b) : (F)((I)X[i.rn]); setf<F>(c, i.rd, r); }
template <class I, class F> I sat(F v) {         // v is already rounded to an integer
  if (v != v) return 0;
  const F lo = (F)std::numeric_limits<I>::min(), hi = -(F)(std::numeric_limits<I>::min() ? std::numeric_limits<I>::min() : 0); (void)hi;
  if (std::is_signed_v<I>) { if (v < lo) return std::numeric_limits<I>::min(); if (v >= -lo) return std::numeric_limits<I>::max(); return (I)v; }
  if (v <= 0) return 0; if (v >= (F)__builtin_ldexp(1.0, (int)sizeof(I) * 8)) return std::numeric_limits<I>::max(); return (I)v;
}
template <class F, class I> H(cvt_fi) { F v = fr<F>(c, i.rn); if (i.b) v *= (F)(1ull << i.b); X[i.rd] = (u64)(std::make_unsigned_t<I>)sat<I, F>(roundm(v, i.c)); }
H(fmov_wx) { X[i.rd] = i.a ? c.v[i.rn].d[0] : c.v[i.rn].s[0]; }
H(fmov_xw) { Vec z{}; if (i.a) z.d[0] = X[i.rn]; else z.s[0] = (u32)X[i.rn]; c.v[i.rd] = z; }
H(fmov_top_x) { X[i.rd] = c.v[i.rn].d[1]; }
H(fmov_x_top) { c.v[i.rd].d[1] = X[i.rn]; }
// ---- vectors. a = q (16 bytes), b = element size log2, c = operation ----
u64 el(const Vec& v, int sz, int k) { switch (sz) { case 0: return v.b[k]; case 1: return v.h[k]; case 2: return v.s[k]; default: return v.d[k]; } }
void put(Vec& v, int sz, int k, u64 x) { switch (sz) { case 0: v.b[k] = (u8)x; break; case 1: v.h[k] = (u16)x; break; case 2: v.s[k] = (u32)x; break; default: v.d[k] = x; } }
i64 sel(const Vec& v, int sz, int k) { return sx(el(v, sz, k), 8 << sz); }
u64 mask(int sz) { return sz == 3 ? ~0ull : (1ull << (8 << sz)) - 1; }
#define LANES int n = (i.a ? 16 : 8) >> i.b; Vec r{}; const Vec a = c.v[i.rn]; [[maybe_unused]] const Vec b = c.v[i.rm]; const int z = i.b;
enum { V_ADD, V_SUB, V_CMEQ, V_CMTST, V_CMGT, V_CMGE, V_CMHI, V_CMHS, V_MUL, V_MLA, V_MLS, V_SMAX, V_SMIN, V_UMAX, V_UMIN, V_USHL, V_SSHL, V_SABD, V_UABD, V_UQADD, V_UQSUB, V_SQADD, V_SQSUB, V_UHADD, V_URHADD };
H(v3) {
  LANES const Vec old = c.v[i.rd];
  for (int k = 0; k < n; k++) {
    u64 x = el(a, z, k), y = el(b, z, k), q = 0; i64 p = sel(a, z, k), s = sel(b, z, k); int W = 8 << z;
    switch (i.c) {
      case V_ADD: q = x + y; break; case V_SUB: q = x - y; break; case V_CMEQ: q = x == y ? ~0ull : 0; break; case V_CMTST: q = x & y ? ~0ull : 0; break; case V_CMGT: q = p > s ? ~0ull : 0; break; case V_CMGE: q = p >= s ? ~0ull : 0; break; case V_CMHI: q = x > y ? ~0ull : 0; break; case V_CMHS: q = x >= y ? ~0ull : 0; break;
      case V_MUL: q = x * y; break; case V_MLA: q = el(old, z, k) + x * y; break; case V_MLS: q = el(old, z, k) - x * y; break; case V_SMAX: q = (u64)(p > s ? p : s); break; case V_SMIN: q = (u64)(p < s ? p : s); break; case V_UMAX: q = x > y ? x : y; break; case V_UMIN: q = x < y ? x : y; break;
      case V_USHL: { int t = (i8)y; q = t >= W || t <= -W ? 0 : t >= 0 ? x << t : x >> -t; break; } case V_SSHL: { int t = (i8)y; q = t >= W ? 0 : t <= -W ? (u64)(p >> 63) : t >= 0 ? (u64)p << t : (u64)(p >> -t); break; }
      case V_SABD: q = (u64)(p > s ? p - s : s - p); break; case V_UABD: q = x > y ? x - y : y - x; break; case V_UQADD: q = x + y > mask(z) || x + y < x ? mask(z) : x + y; break; case V_UQSUB: q = x > y ? x - y : 0; break;
      case V_UHADD: q = (x + y) >> 1; break; case V_URHADD: q = (x + y + 1) >> 1; break; default: stop(c, "vector operation not implemented", i.raw);
    }
    put(r, z, k, q);
  }
  c.v[i.rd] = r;
}
H(vpair) {          // pairwise: c as above
  LANES for (int k = 0; k < n; k++) { const Vec& s = k < n / 2 ? a : b; int j = (k < n / 2 ? k : k - n / 2) * 2; u64 x = el(s, z, j), y = el(s, z, j + 1), q = 0; i64 p = sel(s, z, j), t = sel(s, z, j + 1); switch (i.c) { case V_ADD: q = x + y; break; case V_UMAX: q = x > y ? x : y; break; case V_UMIN: q = x < y ? x : y; break; case V_SMAX: q = (u64)(p > t ? p : t); break; case V_SMIN: q = (u64)(p < t ? p : t); break; default: stop(c, "vector operation not implemented", i.raw); } put(r, z, k, q); }
  c.v[i.rd] = r;
}
template <int op> H(vbit) {   // 0 and 1 bic 2 orr 3 orn 4 eor 5 bsl 6 bit 7 bif
  const Vec a = c.v[i.rn], b = c.v[i.rm], d = c.v[i.rd]; Vec r{};
  for (int k = 0; k < (i.a ? 2 : 1); k++) { u64 x = a.d[k], y = b.d[k], q = d.d[k]; r.d[k] = op == 0 ? x & y : op == 1 ? x & ~y : op == 2 ? x | y : op == 3 ? x | ~y : op == 4 ? x ^ y : op == 5 ? (q & x) | (~q & y) : op == 6 ? (x & y) | (q & ~y) : (x & ~y) | (q & y); }
  c.v[i.rd] = r;
}
template <class F> H(vf3) {   // c: as fop, 16.. compares, 20 pairwise add, 24 fmla, 25 fmls; b = size
  int n = (i.a ? 16 : 8) / (int)sizeof(F); const Vec a = c.v[i.rn], b = c.v[i.rm], old = c.v[i.rd]; Vec r{}; auto G = [](const Vec& v, int k) -> F { if constexpr (sizeof(F) == 8) return v.g[k]; else return v.f[k]; };
  auto P = [&](int k, F v) { if constexpr (sizeof(F) == 8) r.g[k] = v; else r.f[k] = v; }; auto M = [&](int k, bool t) { if constexpr (sizeof(F) == 8) r.d[k] = t ? ~0ull : 0; else r.s[k] = t ? ~0u : 0; };
  for (int k = 0; k < n; k++) {
    F x = G(a, k), y = i.e ? G(b, i.e - 1) : G(b, k);
    if (i.c < 10) P(k, fop<F>(i.c, x, y)); else if (i.c == 16) M(k, x == y); else if (i.c == 17) M(k, x >= y); else if (i.c == 18) M(k, x > y);
    else if (i.c == 20) { const Vec& s = k < n / 2 ? a : b; int j = (k < n / 2 ? k : k - n / 2) * 2; P(k, fop<F>(2, G(s, j), G(s, j + 1))); }
    else if (i.c == 24 || i.c == 25) { F q = i.c == 25 ? -x : x; P(k, fix((F)(sizeof(F) == 8 ? __builtin_fma((double)q, (double)y, (double)G(old, k)) : (double)__builtin_fmaf((float)q, (float)y, (float)G(old, k))), fix(x, y), G(old, k))); }
    else stop(c, "vector operation not implemented", i.raw);
  }
  c.v[i.rd] = r;
}
enum { M_CNT, M_NOT, M_RBIT, M_REV64, M_REV32, M_REV16, M_ABS, M_NEG, M_CMGT0, M_CMGE0, M_CMEQ0, M_CMLE0, M_CMLT0, M_XTN, M_UADDLP, M_SADDLP, M_SHLL, M_CLZ, M_FABS, M_FNEG, M_SCVTF, M_UCVTF, M_FCVTZS, M_FCVTL, M_FCVTN, M_FSQRT, M_FCMGT0, M_FCMGE0, M_FCMEQ0, M_FCMLE0, M_FCMLT0, M_RINTM, M_RINTP, M_RINTZ, M_RINTN, M_UQXTN, M_SQXTN, M_SQXTUN, M_UADALP, M_FCVTZU };
H(vmisc) {
  LANES int W = 8 << z; if (i.e) n = 1;
  auto F1 = [&](auto fn) { if (z == 3) for (int k = 0; k < n; k++) r.g[k] = fn(a.g[k]); else for (int k = 0; k < n; k++) r.f[k] = (float)fn((double)a.f[k]); };
  auto FC = [&](auto fn) { for (int k = 0; k < n; k++) put(r, z, k, fn(z == 3 ? a.g[k] : (double)a.f[k]) ? ~0ull : 0); };
  switch (i.c) {
    case M_CNT: for (int k = 0; k < n; k++) r.b[k] = (u8)__builtin_popcount(a.b[k]); break; case M_NOT: r.d[0] = ~a.d[0]; if (i.a) r.d[1] = ~a.d[1]; break; case M_RBIT: for (int k = 0; k < n; k++) { u8 x = a.b[k], q = 0; for (int t = 0; t < 8; t++) q |= (u8)((x >> t & 1) << (7 - t)); r.b[k] = q; } break;
    case M_REV64: case M_REV32: case M_REV16: { int g = i.c == M_REV64 ? 8 : i.c == M_REV32 ? 4 : 2, e = 1 << z; for (int at = 0; at < (i.a ? 16 : 8); at += g) for (int k = 0; k < g; k += e) memcpy(&r.b[at + g - e - k], &a.b[at + k], (size_t)e); break; }
    case M_ABS: for (int k = 0; k < n; k++) { i64 p = sel(a, z, k); put(r, z, k, p < 0 ? 0 - (u64)p : (u64)p); } break; case M_NEG: for (int k = 0; k < n; k++) put(r, z, k, 0 - el(a, z, k)); break;
    case M_CMGT0: for (int k = 0; k < n; k++) put(r, z, k, sel(a, z, k) > 0 ? ~0ull : 0); break; case M_CMGE0: for (int k = 0; k < n; k++) put(r, z, k, sel(a, z, k) >= 0 ? ~0ull : 0); break; case M_CMEQ0: for (int k = 0; k < n; k++) put(r, z, k, !el(a, z, k) ? ~0ull : 0); break; case M_CMLE0: for (int k = 0; k < n; k++) put(r, z, k, sel(a, z, k) <= 0 ? ~0ull : 0); break; case M_CMLT0: for (int k = 0; k < n; k++) put(r, z, k, sel(a, z, k) < 0 ? ~0ull : 0); break;
    case M_XTN: case M_UQXTN: case M_SQXTN: case M_SQXTUN: { int m = 8 >> z; if (i.a) r.d[0] = c.v[i.rd].d[0]; for (int k = 0; k < m; k++) { u64 x = el(a, z + 1, k); i64 p = sel(a, z + 1, k); if (i.c == M_UQXTN && x > mask(z)) x = mask(z); i64 hi = (i64)(mask(z) >> 1); if (i.c == M_SQXTN) x = (u64)(p > hi ? hi : p < -hi - 1 ? -hi - 1 : p); if (i.c == M_SQXTUN) x = p < 0 ? 0 : (u64)p > mask(z) ? mask(z) : (u64)p; put(r, z, k + (i.a ? m : 0), x); } break; }
    case M_UADDLP: case M_UADALP: for (int k = 0; k < n / 2; k++) put(r, z + 1, k, el(a, z, 2 * k) + el(a, z, 2 * k + 1) + (i.c == M_UADALP ? el(c.v[i.rd], z + 1, k) : 0)); break; case M_SADDLP: for (int k = 0; k < n / 2; k++) put(r, z + 1, k, (u64)(sel(a, z, 2 * k) + sel(a, z, 2 * k + 1))); break;
    case M_SHLL: { int m = 8 >> z; for (int k = 0; k < m; k++) put(r, z + 1, k, el(a, z, k + (i.a ? m : 0)) << W); break; }
    case M_CLZ: for (int k = 0; k < n; k++) { u64 x = el(a, z, k); put(r, z, k, x ? (u64)(__builtin_clzll(x) - (64 - W)) : (u64)W); } break;
    case M_FABS: for (int k = 0; k < n; k++) put(r, z, k, el(a, z, k) & mask(z) >> 1); break; case M_FNEG: for (int k = 0; k < n; k++) put(r, z, k, el(a, z, k) ^ (mask(z) ^ mask(z) >> 1)); break;
    case M_SCVTF: if (z == 3) for (int k = 0; k < n; k++) r.g[k] = (double)a.sd[k]; else for (int k = 0; k < n; k++) r.f[k] = (float)a.ss[k]; break; case M_UCVTF: if (z == 3) for (int k = 0; k < n; k++) r.g[k] = (double)a.d[k]; else for (int k = 0; k < n; k++) r.f[k] = (float)a.s[k]; break;
    case M_FCVTZS: for (int k = 0; k < n; k++) put(r, z, k, z == 3 ? (u64)sat<i64, double>(roundm(a.g[k], 3)) : (u64)(i64)sat<i32, float>(roundm(a.f[k], 3))); break; case M_FCVTZU: for (int k = 0; k < n; k++) put(r, z, k, z == 3 ? sat<u64, double>(roundm(a.g[k], 3)) : sat<u32, float>(roundm(a.f[k], 3))); break;
    case M_FCVTL: for (int k = 0; k < 2; k++) r.g[k] = (double)a.f[k + (i.a ? 2 : 0)]; break; case M_FCVTN: if (i.a) r.d[0] = c.v[i.rd].d[0]; for (int k = 0; k < 2; k++) r.f[k + (i.a ? 2 : 0)] = (float)a.g[k]; break;
    case M_FSQRT: if (z == 3) for (int k = 0; k < n; k++) r.g[k] = fix(__builtin_sqrt(a.g[k]), a.g[k]); else for (int k = 0; k < n; k++) r.f[k] = fix(__builtin_sqrtf(a.f[k]), a.f[k]); break;
    case M_FCMGT0: FC([](double x) { return x > 0; }); break; case M_FCMGE0: FC([](double x) { return x >= 0; }); break; case M_FCMEQ0: FC([](double x) { return x == 0; }); break; case M_FCMLE0: FC([](double x) { return x <= 0; }); break; case M_FCMLT0: FC([](double x) { return x < 0; }); break;
    case M_RINTM: F1([](double x) { return roundm(x, 2); }); break; case M_RINTP: F1([](double x) { return roundm(x, 1); }); break; case M_RINTZ: F1([](double x) { return roundm(x, 3); }); break; case M_RINTN: F1([](double x) { return roundm(x, 0); }); break;
    default: stop(c, "vector operation not implemented", i.raw);
  }
  c.v[i.rd] = r;
}
H(vacross) {        // c: V_ADD, V_UMAX.. ; e = 1: widening add (uaddlv), 2: signed
  LANES u64 q = i.e == 2 ? (u64)sel(a, z, 0) : i.c == V_SMAX || i.c == V_SMIN ? (u64)sel(a, z, 0) : el(a, z, 0);
  for (int k = 1; k < n; k++) { u64 y = el(a, z, k); i64 s = sel(a, z, k); switch (i.c) { case V_ADD: q += i.e == 2 ? (u64)s : y; break; case V_UMAX: q = q > y ? q : y; break; case V_UMIN: q = q < y ? q : y; break; case V_SMAX: q = (u64)((i64)q > s ? (i64)q : s); break; default: q = (u64)((i64)q < s ? (i64)q : s); } }
  put(r, i.e ? z + 1 : z, 0, q); c.v[i.rd] = r;
}
H(dup_e) { LANES u64 v = el(a, z, (int)i.imm); if (i.e) n = 1; for (int k = 0; k < n; k++) put(r, z, k, v); c.v[i.rd] = r; }
H(dup_g) { LANES for (int k = 0; k < n; k++) put(r, z, k, X[i.rn]); (void)a; c.v[i.rd] = r; }
H(ins_g) { put(c.v[i.rd], i.b, (int)i.imm, X[i.rn]); }
H(ins_e) { put(c.v[i.rd], i.b, (int)i.imm, el(c.v[i.rn], i.b, i.c)); }
H(umov) { X[i.rd] = el(c.v[i.rn], i.b, (int)i.imm); }
H(smov) { X[i.rd] = w32(i.a, (u64)sel(c.v[i.rn], i.b, (int)i.imm)); }
H(vperm) { LANES int h = n / 2, o = i.e; for (int k = 0; k < n; k++) { u64 q = 0; switch (i.c) { case 0: { int j = 2 * k + o; q = j < n ? el(a, z, j) : el(b, z, j - n); break; } case 1: q = k & 1 ? el(b, z, k - 1 + o) : el(a, z, k + o); break; default: { int j = k / 2 + (o ? h : 0); q = k & 1 ? el(b, z, j) : el(a, z, j); } } put(r, z, k, q); } c.v[i.rd] = r; }
H(ext) { const Vec a = c.v[i.rn], b = c.v[i.rm]; Vec r{}; int n = i.a ? 16 : 8; for (int k = 0; k < n; k++) { int j = k + (int)i.imm; r.b[k] = j < n ? a.b[j] : b.b[j - n]; } c.v[i.rd] = r; }
H(tbl) { Vec r{}, m = c.v[i.rm]; for (int k = 0; k < (i.a ? 16 : 8); k++) { int j = m.b[k]; if (j < 16 * i.b) r.b[k] = c.v[(i.rn + j / 16) & 31].b[j % 16]; else if (i.e) r.b[k] = c.v[i.rd].b[k]; } c.v[i.rd] = r; }
enum { S_SHL, S_USHR, S_SSHR, S_USRA, S_SSRA, S_SLI, S_SRI, S_SHRN, S_RSHRN, S_USHLL, S_SSHLL, S_URSHR, S_SRSHR, S_UQSHRN, S_SQSHL };
H(vshift) {          // imm = amount
  LANES int t = (int)i.imm, W = 8 << z; const Vec old = c.v[i.rd];
  if (i.c == S_USHLL || i.c == S_SSHLL) { int m = 8 >> z; for (int k = 0; k < m; k++) { int j = k + (i.a ? m : 0); put(r, z + 1, k, (i.c == S_USHLL ? el(a, z, j) : (u64)sel(a, z, j)) << t); } }
  else if (i.c == S_SHRN || i.c == S_RSHRN || i.c == S_UQSHRN) { int m = 8 >> z; if (i.a) r.d[0] = old.d[0]; for (int k = 0; k < m; k++) { u64 q = (el(a, z + 1, k) + (i.c == S_RSHRN ? 1ull << (t - 1) : 0)) >> t; if (i.c == S_UQSHRN && q > mask(z)) q = mask(z); put(r, z, k + (i.a ? m : 0), q); } }
  else { if (i.e) n = 1; for (int k = 0; k < n; k++) { u64 x = el(a, z, k), d = el(old, z, k), q; i64 p = sel(a, z, k); switch (i.c) { case S_SHL: q = x << t; break; case S_USHR: q = t == 64 ? 0 : x >> t; break; case S_SSHR: q = (u64)(p >> (t == 64 ? 63 : t)); break; case S_USRA: q = d + (t == 64 ? 0 : x >> t); break; case S_SSRA: q = d + (u64)(p >> (t == 64 ? 63 : t)); break; case S_SLI: q = x << t | (d & ((1ull << t) - 1)); break; case S_SRI: q = t == W ? d : x >> t | (d & ~(mask(z) >> t)); break; case S_URSHR: q = (x >> (t - 1)) / 2 + ((x >> (t - 1)) & 1); break; default: stop(c, "vector shift not implemented", i.raw); } put(r, z, k, q); } }
  c.v[i.rd] = r;
}
H(vfix) {            // with imm fraction bits; c: 0 scvtf 1 ucvtf 2 fcvtzs 3 fcvtzu
  LANES if (i.e) n = 1; double m = __builtin_ldexp(1.0, (int)i.imm);
  for (int k = 0; k < n; k++) { if (z == 3) { if (i.c == 0) r.g[k] = (double)a.sd[k] / m; else if (i.c == 1) r.g[k] = (double)a.d[k] / m; else if (i.c == 2) r.sd[k] = sat<i64, double>(roundm(a.g[k] * m, 3)); else r.d[k] = sat<u64, double>(roundm(a.g[k] * m, 3)); } else { if (i.c == 0) r.f[k] = (float)a.ss[k] / (float)m; else if (i.c == 1) r.f[k] = (float)a.s[k] / (float)m; else if (i.c == 2) r.ss[k] = sat<i32, float>(roundm(a.f[k] * (float)m, 3)); else r.s[k] = sat<u32, float>(roundm(a.f[k] * (float)m, 3)); } }
  c.v[i.rd] = r;
}
H(vmovi) { Vec r{}; const Vec old = c.v[i.rd]; for (int k = 0; k < (i.a ? 2 : 1); k++) r.d[k] = i.c == 0 ? i.imm : i.c == 1 ? old.d[k] | i.imm : old.d[k] & ~i.imm; c.v[i.rd] = r; }
enum { L_ADDL, L_ADDW, L_SUBL, L_SUBW, L_MULL, L_MLAL, L_MLSL, L_ADDHN, L_SUBHN, L_ABDL, L_ABAL, L_PMULL };
H(vlong) {           // three different widths: e = signed, ra = indexed element + 1
  int z = i.b, m = 8 >> z; const Vec a = c.v[i.rn], b = c.v[i.rm], old = c.v[i.rd]; Vec r{}; int o = i.a ? m : 0;
  if (i.c == L_ADDHN || i.c == L_SUBHN) { if (i.a) r.d[0] = old.d[0]; for (int k = 0; k < m; k++) { u64 x = el(a, z + 1, k), y = el(b, z + 1, k); put(r, z, k + o, (i.c == L_ADDHN ? x + y : x - y) >> (8 << z)); } c.v[i.rd] = r; return; }
  if (i.c == L_PMULL) { if (z) { u128 q = 0; for (int t = 0; t < 64; t++) if (b.d[i.a] >> t & 1) q ^= (u128)a.d[i.a] << t; r.d[0] = (u64)q; r.d[1] = (u64)(q >> 64); } else for (int k = 0; k < 8; k++) { u32 q = 0; for (int t = 0; t < 8; t++) if (b.b[k + o] >> t & 1) q ^= (u32)a.b[k + o] << t; r.h[k] = (u16)q; } c.v[i.rd] = r; return; }
  for (int k = 0; k < m; k++) {
    auto g = [&](const Vec& v, int j) { return i.e ? (u64)sel(v, z, j) : el(v, z, j); }; u64 x = i.c == L_ADDW || i.c == L_SUBW ? el(a, z + 1, k) : g(a, k + o), y = g(b, i.ra ? i.ra - 1 : k + o), d = el(old, z + 1, k), q;
    switch (i.c) { case L_ADDL: case L_ADDW: q = x + y; break; case L_SUBL: case L_SUBW: q = x - y; break; case L_MULL: q = x * y; break; case L_MLAL: q = d + x * y; break; case L_MLSL: q = d - x * y; break; case L_ABDL: q = (i64)x > (i64)y ? x - y : y - x; break; default: q = d + ((i64)x > (i64)y ? x - y : y - x); } put(r, z + 1, k, q);
  }
  c.v[i.rd] = r;
}
H(vidx) {            // integer multiply by element: imm = index
  LANES const Vec old = c.v[i.rd]; u64 y = el(b, z, (int)i.imm); for (int k = 0; k < n; k++) { u64 p = el(a, z, k) * y; put(r, z, k, i.c == V_MUL ? p : i.c == V_MLA ? el(old, z, k) + p : el(old, z, k) - p); } c.v[i.rd] = r;
}
H(addp_d) { Vec r{}; r.d[0] = c.v[i.rn].d[0] + c.v[i.rn].d[1]; c.v[i.rd] = r; }
H(faddp_s) { if (i.b) setf<double>(c, i.rd, fop<double>(i.c, c.v[i.rn].g[0], c.v[i.rn].g[1])); else setf<float>(c, i.rd, fop<float>(i.c, c.v[i.rn].f[0], c.v[i.rn].f[1])); }
H(svc);
// ---- decoder ----
bool bitmask(int N, int imms, int immr, bool sf, u64* out) {
  int len = 31 - __builtin_clz((u32)(N << 6 | (~imms & 63)) | 0); if ((N << 6 | (~imms & 63)) == 0 || len < 1) return false;
  int e = 1 << len, lv = e - 1, S = imms & lv, Rr = immr & lv; if (S == lv || (!sf && N)) return false;
  u64 w = (1ull << (S + 1)) - 1, m = e == 64 ? ~0ull : (1ull << e) - 1; if (Rr) w = (w >> Rr | w << (e - Rr)) & m;
  for (int k = e; k < 64; k *= 2) w |= w << k;
  *out = sf ? w : (u32)w; return true;
}
double fpimm(int v) { u64 b = v >> 6 & 1; return __builtin_bit_cast(double, (u64)(v >> 7) << 63 | (b ? 0x3FCull : 0x400ull) << 52 | (u64)(v >> 4 & 3) << 52 | (u64)(v & 15) << 48); }
void decode(u32 w, u64 pc, Ins& i) {
  i = Ins(); i.raw = w; i.f = undef; i.name = "udf"; i.rd = w & 31; i.rn = w >> 5 & 31; i.rm = w >> 16 & 31; i.ra = w >> 10 & 31; bool sf = w >> 31; auto B = [&](int h, int l) { return (int)bits(w, h, l); }; auto is = [&](void (*f)(Cpu&, const Ins&), const char* n) { i.f = f; i.name = n; };
  auto dst = [](u8& r) { if (r == 31) r = SINK; }; auto sp = [](u8& r) { if (r == 31) r = SP; };
  int op0 = B(28, 25);
  if ((op0 & 14) == 8) {                          // data processing, immediate
    int k = B(25, 23); i.a = sf;
    if (k <= 1) { u64 im = (u64)(sx((u64)B(23, 5), 19) << 2 | B(30, 29)); i.imm = sf ? (pc & ~4095ull) + (im << 12) : pc + im; dst(i.rd); return is(adr, sf ? "adrp" : "adr"); }
    if (k == 2) { u64 im = (u64)B(21, 10) << (B(22, 22) ? 12 : 0); i.imm = im; sp(i.rn); int op = B(30, 29); if (op & 1) dst(i.rd); else sp(i.rd); switch (op) { case 0: return is(add_i<false, false>, "add"); case 1: return is(add_i<false, true>, "adds"); case 2: return is(add_i<true, false>, "sub"); default: return is(add_i<true, true>, "subs"); } }
    if (k == 4) { u64 m; if (!bitmask(B(22, 22), B(15, 10), B(21, 16), sf, &m)) return; i.imm = m; int op = B(30, 29); if (op == 3) dst(i.rd); else sp(i.rd); switch (op) { case 0: return is(logic_i<0, false>, "and"); case 1: return is(logic_i<1, false>, "orr"); case 2: return is(logic_i<2, false>, "eor"); default: return is(logic_i<0, true>, "ands"); } }
    if (k == 5) { int hw = B(22, 21) * 16, op = B(30, 29); if (!sf && hw > 16) return; u64 v = (u64)B(20, 5) << hw; if (op == 1) return; if (op == 3) { if (i.rd == 31) { dst(i.rd); } i.imm = v; i.b = (u8)hw; return is(movk, "movk"); } dst(i.rd); i.imm = op == 0 ? w32(sf, ~v) : v; return is(movz, op == 0 ? "movn" : "movz"); }
    if (k == 6) { int N = B(22, 22), r = B(21, 16), s = B(15, 10); if (N != (int)sf || (!sf && (r > 31 || s > 31))) return; i.b = (u8)r; i.e = (u8)s; int op = B(30, 29); if (op == 1 && i.rd == 31) {} dst(i.rd); switch (op) { case 0: return is(bitfield<0>, "sbfm"); case 1: if (i.rd == SINK) return is(nop, "bfm"); return is(bitfield<1>, "bfm"); case 2: return is(bitfield<2>, "ubfm"); default: return; } }
    if (k == 7 && B(30, 29) == 0 && !B(21, 21) && B(22, 22) == (int)sf && (sf || B(15, 10) < 32)) { i.imm = (u64)B(15, 10); dst(i.rd); return is(extr, "extr"); }
    return;
  }
  if ((op0 & 14) == 10) {                         // branches, system
    if (B(30, 26) == 5) { i.imm = pc + (u64)(sx((u64)B(25, 0), 26) * 4); return is(sf ? bl_ : b_, sf ? "bl" : "b"); }
    if (B(30, 25) == 0x1A) { i.imm = pc + (u64)(sx((u64)B(23, 5), 19) * 4); i.a = sf; return B(24, 24) ? is(cbz<true>, "cbnz") : is(cbz<false>, "cbz"); }
    if (B(30, 25) == 0x1B) { i.imm = pc + (u64)(sx((u64)B(18, 5), 14) * 4); i.a = (u8)(sf << 5 | B(23, 19)); return B(24, 24) ? is(tbz<true>, "tbnz") : is(tbz<false>, "tbz"); }
    if (B(31, 24) == 0x54 && !B(4, 4)) { i.imm = pc + (u64)(sx((u64)B(23, 5), 19) * 4); i.a = (u8)B(3, 0); static const char* n[] = {"b.eq", "b.ne", "b.hs", "b.lo", "b.mi", "b.pl", "b.vs", "b.vc", "b.hi", "b.ls", "b.ge", "b.lt", "b.gt", "b.le", "b.al", "b.nv"}; return is(bcond, n[i.a]); }
    if ((w & 0xFFFFFC1F) == 0xD61F0000) return is(br, "br");
    if ((w & 0xFFFFFC1F) == 0xD63F0000) return is(blr, "blr");
    if ((w & 0xFFFFFC1F) == 0xD65F0000) return is(br, "ret");
    if ((w & 0xFFE0001F) == 0xD4000001) return is(svc, "svc");
    if ((w & 0xFFE0001F) == 0xD4200000) return is(brk, "brk");
    if ((w & 0xFFFFF01F) == 0xD503201F) return is(nop, "hint");
    if ((w & 0xFFFFF000) == 0xD5033000) { int o = B(7, 5); return o == 2 ? is(clrex, "clrex") : is(fence, o == 4 ? "dsb" : o == 5 ? "dmb" : o == 6 ? "isb" : "sb"); }
    if ((w & 0xFFFFFFE0) == 0xD50B7420) return is(dc_zva, "dc");
    if ((w & 0xFFF80000) == 0xD5080000) return is(todo, B(15, 12) == 7 ? "dc" : "sys");
    if ((w & 0xFFF00000) == 0xD5300000) { i.imm = (u64)B(19, 5) | 0x8000; dst(i.rd); return is(mrs, "mrs"); }
    if ((w & 0xFFF00000) == 0xD5100000) { i.imm = (u64)B(19, 5) | 0x8000; return is(msr, "msr"); }
    return;
  }
  if ((op0 & 7) == 5) {                           // data processing, registers
    i.a = sf; int S = B(29, 29), op = B(30, 30), g = B(28, 24);
    if (g == 0x0A) { i.b = (u8)B(23, 22); i.imm = (u64)B(15, 10); if (!sf && i.imm > 31) return; dst(i.rd); switch (B(30, 29) << 1 | B(21, 21)) { case 0: return is(logic_r<0, false, false>, "and"); case 1: return is(logic_r<0, true, false>, "bic"); case 2: return is(logic_r<1, false, false>, "orr"); case 3: return is(logic_r<1, true, false>, "orn"); case 4: return is(logic_r<2, false, false>, "eor"); case 5: return is(logic_r<2, true, false>, "eon"); case 6: return is(logic_r<0, false, true>, "ands"); default: return is(logic_r<0, true, true>, "bics"); } }
    if (g == 0x0B && !B(21, 21)) { i.b = (u8)B(23, 22); i.imm = (u64)B(15, 10); if (i.b == 3 || (!sf && i.imm > 31)) return; dst(i.rd); switch (op << 1 | S) { case 0: return is(add_r<false, false>, "add"); case 1: return is(add_r<false, true>, "adds"); case 2: return is(add_r<true, false>, "sub"); default: return is(add_r<true, true>, "subs"); } }
    if (g == 0x0B && B(23, 22) == 0 && B(12, 10) <= 4) { i.b = (u8)B(15, 13); i.imm = (u64)B(12, 10); sp(i.rn); if (S) dst(i.rd); else sp(i.rd); switch (op << 1 | S) { case 0: return is(add_x<false, false>, "add"); case 1: return is(add_x<false, true>, "adds"); case 2: return is(add_x<true, false>, "sub"); default: return is(add_x<true, true>, "subs"); } }
    if (g == 0x1A && B(23, 21) == 0 && B(15, 10) == 0) { dst(i.rd); switch (op << 1 | S) { case 0: return is(adc<false, false>, "adc"); case 1: return is(adc<false, true>, "adcs"); case 2: return is(adc<true, false>, "sbc"); default: return is(adc<true, true>, "sbcs"); } }
    if (g == 0x1A && B(23, 21) == 2 && S && !B(10, 10) && !B(4, 4)) { i.b = (u8)B(15, 12); i.e = (u8)B(11, 11); i.c = (u8)B(3, 0); return op ? is(ccmp<true>, "ccmp") : is(ccmp<false>, "ccmn"); }
    if (g == 0x1A && B(23, 21) == 4 && !S && !B(11, 11)) { i.b = (u8)B(15, 12); dst(i.rd); switch (op << 1 | B(10, 10)) { case 0: return is(csel<0>, "csel"); case 1: return is(csel<1>, "csinc"); case 2: return is(csel<2>, "csinv"); default: return is(csel<3>, "csneg"); } }
    if (g == 0x1A && B(23, 21) == 6 && !S && op) { if (i.rm) return; dst(i.rd); switch (B(15, 10)) { case 0: return is(rbit, "rbit"); case 1: return is(rev16, "rev16"); case 2: return is(rev32, sf ? "rev32" : "rev"); case 3: return sf ? is(rev64, "rev") : (void)0; case 4: return is(clz, "clz"); case 5: return is(cls, "cls"); } return; }
    if (g == 0x1A && B(23, 21) == 6 && !S) { dst(i.rd); int o = B(15, 10); i.b = (u8)(o & 3); i.e = (u8)(o >> 2 & 1); switch (o) { case 2: return is(udiv, "udiv"); case 3: return is(sdiv, "sdiv"); case 8: return is(shiftv<0>, "lslv"); case 9: return is(shiftv<1>, "lsrv"); case 10: return is(shiftv<2>, "asrv"); case 11: return is(shiftv<3>, "rorv"); } if (o >= 16 && o < 24 && (sf == (i.b == 3))) { static const char* n[] = {"crc32b", "crc32h", "crc32w", "crc32x", "crc32cb", "crc32ch", "crc32cw", "crc32cx"}; return is(crc32cx, n[o - 16]); } return; }
    if (g == 0x1B && B(30, 29) == 0) { int o = B(23, 21) << 1 | B(15, 15); dst(i.rd); if (o == 0) return is(madd<false>, "madd"); if (o == 1) return is(madd<true>, "msub"); if (!sf) return; switch (o) { case 2: return is(maddl<false, true>, "smaddl"); case 3: return is(maddl<true, true>, "smsubl"); case 4: return is(smulh, "smulh"); case 10: return is(maddl<false, false>, "umaddl"); case 11: return is(maddl<true, false>, "umsubl"); case 12: return is(umulh, "umulh"); } return; }
    return;
  }
  if ((op0 & 5) == 4) {                           // loads and stores
    int size = B(31, 30), V = B(26, 26);
    if (B(29, 24) == 0x08 && !V) {                // exclusive, acquire, release
      int o = B(23, 21) << 1 | B(15, 15); sp(i.rn); static const char* lx[] = {"ldxrb", "ldxrh", "ldxr", "ldxr"}; static const char* lax[] = {"ldaxrb", "ldaxrh", "ldaxr", "ldaxr"}; static const char* sxn[] = {"stxrb", "stxrh", "stxr", "stxr"}; static const char* slx[] = {"stlxrb", "stlxrh", "stlxr", "stlxr"}; static const char* la[] = {"ldarb", "ldarh", "ldar", "ldar"}; static const char* sl[] = {"stlrb", "stlrh", "stlr", "stlr"}; bool zm = B(20, 16) == 31, za = B(14, 10) == 31;
      void (*L[])(Cpu&, const Ins&) = {ldxr<u8>, ldxr<u16>, ldxr<u32>, ldxr<u64>}; void (*S[])(Cpu&, const Ins&) = {stxr<u8>, stxr<u16>, stxr<u32>, stxr<u64>}; void (*A[])(Cpu&, const Ins&) = {ldar<u8>, ldar<u16>, ldar<u32>, ldar<u64>}; void (*T[])(Cpu&, const Ins&) = {stlr<u8>, stlr<u16>, stlr<u32>, stlr<u64>};
      if (o == 4 || o == 5) { if (!zm || !za) return; dst(i.rd); return is(L[size], o & 1 ? lax[size] : lx[size]); }
      if (o == 0 || o == 1) { if (!za) return; dst(i.rm); return is(S[size], o & 1 ? slx[size] : sxn[size]); }
      if (o == 13) { dst(i.rd); return is(A[size], la[size]); }
      if (o == 9) return is(T[size], sl[size]);
      static const char* cs[] = {"casb", "cash", "cas", "cas"}; return is(todo, (o & 4) || o >= 4 ? cs[size] : "ldxp");
    }
    if (B(29, 27) == 3 && !B(24, 24)) {           // literal
      i.imm = pc + (u64)(sx((u64)B(23, 5), 19) * 4); if (V) switch (size) { case 0: return is(vload_lit<4>, "ldr"); case 1: return is(vload_lit<8>, "ldr"); case 2: return is(vload_lit<16>, "ldr"); default: return; }
      dst(i.rd); switch (size) { case 0: return is(load_lit<u32, u64>, "ldr"); case 1: return is(load_lit<u64, u64>, "ldr"); case 2: return is(load_lit<i32, i64>, "ldrsw"); default: return is(nop, "prfm"); }
    }
    if (B(29, 27) == 5) {                         // pairs
      int m = B(24, 23), L = B(22, 22); i.e = m == 1 ? 1 : m == 3 ? 3 : 0; sp(i.rn); u64 im = (u64)sx((u64)B(21, 15), 7); const char *ln = m == 0 ? "ldnp" : "ldp", *sn = m == 0 ? "stnp" : "stp";
      if (V) { int n = 4 << size; if (size == 3) return; i.imm = im * (u64)n; if (L) return size == 0 ? is(vloadp<4>, ln) : size == 1 ? is(vloadp<8>, ln) : is(vloadp<16>, ln); return size == 0 ? is(vstorep<4>, sn) : size == 1 ? is(vstorep<8>, sn) : is(vstorep<16>, sn); }
      if (size == 3) return; if (L) { dst(i.rd); dst(i.ra); } if (size == 1) { if (!L) return is(todo, "stgp"); i.imm = im * 4; return m ? is(loadp<i32, i64>, "ldpsw") : (void)0; } i.imm = im * (size ? 8 : 4); if (L) return size ? is(loadp<u64, u64>, ln) : is(loadp<u32, u64>, ln); return size ? is(storep<u64>, sn) : is(storep<u32>, sn);
    }
    if (B(29, 27) == 7) {                         // one register
      int opc = B(23, 22); bool uns = B(24, 24); sp(i.rn); int scale = V ? (opc & 2 ? 4 : size) : size; const char *L = "", *S = ""; bool un = false;
      if (V && (opc & 2) && size) return;
      if (uns) { i.e = 0; i.imm = (u64)B(21, 10) << scale; }
      else if (!B(21, 21)) { int m = B(11, 10); i.imm = (u64)sx((u64)B(20, 12), 9); if (m == 2) return; i.e = (u8)m; un = m == 0; }
      else { int m = B(11, 10); if (m != 2) { static const char* at[] = {"ldadd", "ldclr", "ldeor", "ldset", "ldsmax", "ldsmin", "ldumax", "ldumin", "swp"}; int o = B(15, 12); return m == 0 && !V && o < 9 ? is(todo, at[o]) : (void)0; } if (!(B(15, 13) & 2)) return; i.e = 2; i.b = (u8)B(15, 13); i.c = (u8)(B(12, 12) ? scale : 0); }
      if (V) { bool l = opc & 1; L = un ? "ldur" : "ldr"; S = un ? "stur" : "str"; switch (scale) { case 0: return l ? is(vload<1>, L) : is(vstore<1>, S); case 1: return l ? is(vload<2>, L) : is(vstore<2>, S); case 2: return l ? is(vload<4>, L) : is(vstore<4>, S); case 3: return l ? is(vload<8>, L) : is(vstore<8>, S); default: return l ? is(vload<16>, L) : is(vstore<16>, S); } }
      if (opc) dst(i.rd);
      switch (size << 2 | opc) {
        case 0: return is(store<u8>, un ? "sturb" : "strb"); case 1: return is(load<u8, u64>, un ? "ldurb" : "ldrb"); case 2: return is(load<i8, i64>, un ? "ldursb" : "ldrsb"); case 3: return is(load<i8, u32>, un ? "ldursb" : "ldrsb");
        case 4: return is(store<u16>, un ? "sturh" : "strh"); case 5: return is(load<u16, u64>, un ? "ldurh" : "ldrh"); case 6: return is(load<i16, i64>, un ? "ldursh" : "ldrsh"); case 7: return is(load<i16, u32>, un ? "ldursh" : "ldrsh");
        case 8: return is(store<u32>, un ? "stur" : "str"); case 9: return is(load<u32, u64>, un ? "ldur" : "ldr"); case 10: return is(load<i32, i64>, un ? "ldursw" : "ldrsw");
        case 12: return is(store<u64>, un ? "stur" : "str"); case 13: return is(load<u64, u64>, un ? "ldur" : "ldr"); case 14: if (i.e == 1 || i.e == 3) return; return is(nop, un ? "prfum" : "prfm"); default: return;
      }
    }
    if (!sf && B(29, 24) == 0x0C) {               // ld1..ld4 of several whole registers
      bool post = B(23, 23); if (B(21, 21) || (!post && i.rm)) return; i.a = (u8)B(30, 30); i.ra = (u8)B(11, 10); i.e = (u8)(B(22, 22) | post << 1); sp(i.rn); int n, sel_ = 1; switch (B(15, 12)) { case 0: n = 4; sel_ = 4; break; case 2: n = 4; break; case 4: n = 3; sel_ = 3; break; case 6: n = 3; break; case 7: n = 1; break; case 8: n = 2; sel_ = 2; break; case 10: n = 2; break; default: return; }
      if (sel_ > 1 && i.ra == 3 && !i.a) return; i.b = (u8)n; i.c = (u8)sel_; static const char* ln[] = {"", "ld1", "ld2", "ld3", "ld4"}; static const char* sn[] = {"", "st1", "st2", "st3", "st4"}; return is(ldst_multi, B(22, 22) ? ln[sel_] : sn[sel_]);
    }
    if (!sf && B(29, 24) == 0x0D) {               // one element, or replicate
      bool post = B(23, 23), L = B(22, 22); if (!post && i.rm) return; int R = B(21, 21), o = B(15, 13), S = B(12, 12), z = B(11, 10), q = B(30, 30); if (R || (o & 1)) return is(todo, L ? "ld2" : "st2"); i.a = (u8)q; i.e = (u8)(L | post << 1); sp(i.rn);
      if (o == 6) { if (!L || S) return; i.b = 1; i.ra = (u8)z; return is(ldst_one, "ld1r"); } if (o == 0) { i.ra = 0; i.imm = (u64)(q << 3 | S << 2 | z); } else if (o == 2) { if (z & 1) return; i.ra = 1; i.imm = (u64)((q << 2 | S << 1 | z >> 1) * 2); } else if (z == 0) { i.ra = 2; i.imm = (u64)((q << 1 | S) * 4); } else if (z == 1 && !S) { i.ra = 3; i.imm = (u64)(q * 8); } else return; return is(ldst_one, L ? "ld1" : "st1");
    }
    if (B(31, 24) == 0xD9 || B(31, 24) == 0x19) return is(todo, "stg");
    return;
  }
  if ((op0 & 7) == 7) {                           // floating point and vectors
    int t = B(23, 22); bool D = t == 1;
#define FP(h, nm) (D ? is(h<double>, nm) : is(h<float>, nm))
#define FP2(h, k, nm) (D ? is(h<double, k>, nm) : is(h<float, k>, nm))
    if (B(30, 24) == 0x1E && B(21, 21)) {         // scalar
      if (B(15, 10) == 0) {                       // with general registers
        int rm = B(20, 19), o = B(18, 16); i.a = sf;
        if (rm == 0 && (o == 6 || o == 7) && ((sf && t == 1) || (!sf && t == 0))) { if (o == 6) { dst(i.rd); return is(fmov_wx, "fmov"); } return is(fmov_xw, "fmov"); }
        if (sf && t == 2 && rm == 1 && o >= 6) { if (o == 6) { dst(i.rd); return is(fmov_top_x, "fmov"); } return is(fmov_x_top, "fmov"); }
        if (t > 1) return is(todo, "fcvt16");
        if (rm == 0 && (o == 2 || o == 3)) { if (D) return o == 2 ? (sf ? is(cvt_if<double, i64>, "scvtf") : is(cvt_if<double, i32>, "scvtf")) : (sf ? is(cvt_if<double, u64>, "ucvtf") : is(cvt_if<double, u32>, "ucvtf")); return o == 2 ? (sf ? is(cvt_if<float, i64>, "scvtf") : is(cvt_if<float, i32>, "scvtf")) : (sf ? is(cvt_if<float, u64>, "ucvtf") : is(cvt_if<float, u32>, "ucvtf")); }
        if (o < 2 || (rm == 0 && (o == 4 || o == 5))) {
          static const char* n[2][5] = {{"fcvtns", "fcvtps", "fcvtms", "fcvtzs", "fcvtas"}, {"fcvtnu", "fcvtpu", "fcvtmu", "fcvtzu", "fcvtau"}}; int m = o >= 4 ? 4 : rm, u = o & 1; i.c = (u8)m; dst(i.rd);
          if (D) return u ? (sf ? is(cvt_fi<double, u64>, n[1][m]) : is(cvt_fi<double, u32>, n[1][m])) : (sf ? is(cvt_fi<double, i64>, n[0][m]) : is(cvt_fi<double, i32>, n[0][m])); return u ? (sf ? is(cvt_fi<float, u64>, n[1][m]) : is(cvt_fi<float, u32>, n[1][m])) : (sf ? is(cvt_fi<float, i64>, n[0][m]) : is(cvt_fi<float, i32>, n[0][m]));
        }
        return;
      }
      if (sf || t > 1) return is(sf ? undef : todo, "fp16");
      if (B(14, 10) == 16) {                      // one source
        switch (B(20, 15)) { case 0: return FP(fmov_r, "fmov"); case 1: return FP(fabs_, "fabs"); case 2: return FP(fneg, "fneg"); case 3: return FP(fsqrt, "fsqrt"); case 4: if (!D) return; return is(fcvt<double, float>, "fcvt"); case 5: if (D) return; return is(fcvt<float, double>, "fcvt"); case 8: return FP2(frint, 0, "frintn"); case 9: return FP2(frint, 1, "frintp"); case 10: return FP2(frint, 2, "frintm"); case 11: return FP2(frint, 3, "frintz"); case 12: return FP2(frint, 4, "frinta"); case 14: return FP2(frint, 0, "frintx"); case 15: return FP2(frint, 0, "frinti"); } return is(todo, "fcvt");
      }
      if (B(13, 10) == 8) { if (B(15, 14) || (B(2, 0))) return; i.b = (u8)B(3, 3); if (i.b && i.rm) return; return FP(fcmp, B(4, 4) ? "fcmpe" : "fcmp"); }
      if (B(12, 10) == 4) { if (i.rn) return; i.imm = __builtin_bit_cast(u64, fpimm(B(20, 13))); return FP(fimm, "fmov"); }
      if (B(11, 10) == 1) { i.b = (u8)B(15, 12); i.c = (u8)B(3, 0); return FP(fccmp, B(4, 4) ? "fccmpe" : "fccmp"); }
      if (B(11, 10) == 2) switch (B(15, 12)) { case 0: return FP2(f2, 0, "fmul"); case 1: return FP2(f2, 1, "fdiv"); case 2: return FP2(f2, 2, "fadd"); case 3: return FP2(f2, 3, "fsub"); case 4: return FP2(f2, 4, "fmax"); case 5: return FP2(f2, 5, "fmin"); case 6: return FP2(f2, 6, "fmaxnm"); case 7: return FP2(f2, 7, "fminnm"); case 8: return FP2(f2, 8, "fnmul"); default: return; }
      if (B(11, 10) == 3) { i.b = (u8)B(15, 12); return FP(fcsel, "fcsel"); }
      return;
    }
    if (B(30, 24) == 0x1E) {                      // fixed point
      int rm = B(20, 19), o = B(18, 16), s = 64 - B(15, 10); if (t > 1 || (!sf && s > 32)) return; i.a = sf; i.b = (u8)s; if (s == 64) return is(todo, "scvtf");
      if (rm == 0 && o == 2) return D ? (sf ? is(cvt_if<double, i64>, "scvtf") : is(cvt_if<double, i32>, "scvtf")) : (sf ? is(cvt_if<float, i64>, "scvtf") : is(cvt_if<float, i32>, "scvtf")); if (rm == 0 && o == 3) return D ? (sf ? is(cvt_if<double, u64>, "ucvtf") : is(cvt_if<double, u32>, "ucvtf")) : (sf ? is(cvt_if<float, u64>, "ucvtf") : is(cvt_if<float, u32>, "ucvtf"));
      if (rm == 3 && o < 2) { i.c = 3; dst(i.rd); if (o == 0) return D ? (sf ? is(cvt_fi<double, i64>, "fcvtzs") : is(cvt_fi<double, i32>, "fcvtzs")) : (sf ? is(cvt_fi<float, i64>, "fcvtzs") : is(cvt_fi<float, i32>, "fcvtzs")); return D ? (sf ? is(cvt_fi<double, u64>, "fcvtzu") : is(cvt_fi<double, u32>, "fcvtzu")) : (sf ? is(cvt_fi<float, u64>, "fcvtzu") : is(cvt_fi<float, u32>, "fcvtzu")); }
      return;
    }
    if (B(30, 24) == 0x1F && !sf) { if (t > 1) return; i.b = (u8)(B(21, 21) << 1 | B(15, 15)); static const char* n[] = {"fmadd", "fmsub", "fnmadd", "fnmsub"}; int k = i.b; i.b = (u8)(k == 0 ? 0 : k == 1 ? 1 : k == 2 ? 3 : 2); return FP(fmadd, n[k]); }
    // ---- vectors ----
    bool scalar = B(28, 28); if (sf || (scalar && !B(30, 30))) return; int U = B(29, 29), z = t; i.a = (u8)(scalar ? 0 : B(30, 30)); i.b = (u8)z; if (!B(27, 27) || !B(25, 25)) return;
    if (!B(24, 24)) {
      if (!scalar && !U && B(21, 21) == 0 && !B(15, 15) && B(11, 10) == 2 && B(29, 29) == 0) { int o = B(14, 12); if (z == 3 && !i.a) return; i.e = (u8)(o >> 2); switch (o & 3) { case 1: i.c = 0; return is(vperm, o >> 2 ? "uzp2" : "uzp1"); case 2: i.c = 1; return is(vperm, o >> 2 ? "trn2" : "trn1"); case 3: i.c = 2; return is(vperm, o >> 2 ? "zip2" : "zip1"); default: return; } }
      if (!scalar && !U && z == 0 && !B(21, 21) && !B(15, 15) && B(11, 10) == 0) { i.b = (u8)(B(14, 13) + 1); i.e = (u8)B(12, 12); return is(tbl, i.e ? "tbx" : "tbl"); }
      if (!scalar && U && z == 0 && !B(21, 21) && !B(15, 15) && !B(10, 10)) { i.imm = (u64)B(14, 11); if (!i.a && i.imm > 7) return; return is(ext, "ext"); }
      if (z == 0 && !B(21, 21) && !B(15, 15) && B(10, 10)) {      // copy
        int im5 = B(20, 16), im4 = B(14, 11); if (!im5 || im5 == 16) return; int s = __builtin_ctz((u32)im5); i.b = (u8)s; i.imm = (u64)(im5 >> (s + 1));
        if (scalar) { if (U || im4) return; i.e = 1; i.a = 1; return is(dup_e, "dup"); }
        if (U) { i.c = (u8)(im4 >> s); if (!i.a) return; return is(ins_e, "ins"); }
        switch (im4) { case 0: if (s == 3 && !i.a) return; return is(dup_e, "dup"); case 1: if (s == 3 && !i.a) return; return is(dup_g, "dup"); case 3: if (!i.a) return; return is(ins_g, "ins"); case 5: dst(i.rd); if (s == 3 || (s == 2 && !i.a)) return; return is(smov, "smov"); case 7: dst(i.rd); if ((s == 3) != (i.a == 1)) return; return is(umov, "umov"); default: return; }
      }
      if (!B(21, 21)) return is(todo, "simd-other");
      if (B(11, 10) == 0) {                       // three different
        int o = B(15, 12); i.e = (u8)!U; if (z == 3 && o != 14) return is(todo, "simd-long"); i.ra = 0; static const char* N[2][16][2] = {{{"saddl", "saddl2"}, {"saddw", "saddw2"}, {"ssubl", "ssubl2"}, {"ssubw", "ssubw2"}, {"addhn", "addhn2"}, {"sabal", "sabal2"}, {"subhn", "subhn2"}, {"sabdl", "sabdl2"}, {"smlal", "smlal2"}, {}, {"smlsl", "smlsl2"}, {}, {"smull", "smull2"}, {}, {"pmull", "pmull2"}, {}}, {{"uaddl", "uaddl2"}, {"uaddw", "uaddw2"}, {"usubl", "usubl2"}, {"usubw", "usubw2"}, {"raddhn", "raddhn2"}, {"uabal", "uabal2"}, {"rsubhn", "rsubhn2"}, {"uabdl", "uabdl2"}, {"umlal", "umlal2"}, {}, {"umlsl", "umlsl2"}, {}, {"umull", "umull2"}, {}, {}, {}}};
        const char* n = N[U][o][i.a]; if (!n || scalar) return is(todo, "simd-long"); static const i8 K[16] = {L_ADDL, L_ADDW, L_SUBL, L_SUBW, L_ADDHN, L_ABAL, L_SUBHN, L_ABDL, L_MLAL, -1, L_MLSL, -1, L_MULL, -1, L_PMULL, -1}; if (K[o] < 0 || (U && (o == 4 || o == 6))) return is(todo, n); i.c = (u8)K[o]; if (o == 14) { if (z == 1 || z == 2) return; } return is(vlong, n);
      }
      if (B(11, 10) == 2) {                       // two registers, across lanes, pairwise scalar
        int g = B(20, 17), o = B(16, 12); 
        if (scalar && g == 8) { if (!U && z == 3 && o == 27) return is(addp_d, "addp"); if (U && (o == 13 || o == 12 || o == 15)) { i.b = (u8)(z & 1); i.c = (u8)(o == 13 ? 2 : o == 12 ? (z & 2 ? 7 : 6) : (z & 2 ? 5 : 4)); return is(faddp_s, o == 13 ? "faddp" : o == 12 ? (z & 2 ? "fminnmp" : "fmaxnmp") : (z & 2 ? "fminp" : "fmaxp")); } return is(todo, "simd-pair"); }
        if (!scalar && g == 8) { if (z == 3 || (z == 2 && !i.a)) return; switch (o) { case 27: if (U) return; i.c = V_ADD; return is(vacross, "addv"); case 10: i.c = U ? V_UMAX : V_SMAX; return is(vacross, U ? "umaxv" : "smaxv"); case 26: i.c = U ? V_UMIN : V_SMIN; return is(vacross, U ? "uminv" : "sminv"); case 3: i.c = V_ADD; i.e = U ? 1 : 2; return is(vacross, U ? "uaddlv" : "saddlv"); } return is(todo, "simd-across"); }
        if (g) return is(todo, "simd-crypto");
        if (scalar && o != 29 && !(z == 3 && (o == 8 || o == 9 || o == 10 || o == 11)) && o != 27) return is(todo, "simd-scalar2");
        i.e = scalar;
        auto M = [&](int k, const char* n) { i.c = (u8)k; is(vmisc, n); }; bool fz = o >= 12 && (o <= 15 || o >= 24);
        if (!fz) switch (o) {
          case 0: return U ? M(M_REV32, "rev32") : M(M_REV64, "rev64"); case 1: return U ? (void)0 : M(M_REV16, "rev16"); case 2: return U ? M(M_UADDLP, "uaddlp") : M(M_SADDLP, "saddlp"); case 4: return U ? M(M_CLZ, "clz") : is(todo, "cls"); case 5: if (!U) return M(M_CNT, "cnt"); i.b = 0; return z == 0 ? M(M_NOT, "not") : z == 1 ? M(M_RBIT, "rbit") : (void)0; case 6: return U ? M(M_UADALP, "uadalp") : is(todo, "sadalp");
          case 8: return U ? M(M_CMGE0, "cmge") : M(M_CMGT0, "cmgt"); case 9: return U ? M(M_CMLE0, "cmle") : M(M_CMEQ0, "cmeq"); case 10: return U ? (void)0 : M(M_CMLT0, "cmlt"); case 11: return U ? M(M_NEG, "neg") : M(M_ABS, "abs"); case 18: if (z == 3) return; return U ? M(M_SQXTUN, i.a ? "sqxtun2" : "sqxtun") : M(M_XTN, i.a ? "xtn2" : "xtn"); case 19: if (!U || z == 3) return; return M(M_SHLL, i.a ? "shll2" : "shll"); case 20: if (z == 3) return; return U ? M(M_UQXTN, i.a ? "uqxtn2" : "uqxtn") : M(M_SQXTN, i.a ? "sqxtn2" : "sqxtn"); case 22: if (U || z != 1) return is(todo, "fcvtn"); return M(M_FCVTN, i.a ? "fcvtn2" : "fcvtn"); case 23: if (U || z != 1) return is(todo, "fcvtl"); return M(M_FCVTL, i.a ? "fcvtl2" : "fcvtl");
        } else { i.b = (u8)(2 + (z & 1)); if (i.b == 3 && !i.a && !scalar) return; if (scalar) { i.e = 1; if (o == 29 && z < 2) return U ? M(M_UCVTF, "ucvtf") : M(M_SCVTF, "scvtf"); if (o == 27 && z >= 2) return U ? M(M_FCVTZU, "fcvtzu") : M(M_FCVTZS, "fcvtzs"); return is(todo, "simd-scalarf"); }
          switch (o << 1 | z >> 1) { case 25: return U ? M(M_FCMGE0, "fcmge") : M(M_FCMGT0, "fcmgt"); case 27: return U ? M(M_FCMLE0, "fcmle") : M(M_FCMEQ0, "fcmeq"); case 29: return U ? (void)0 : M(M_FCMLT0, "fcmlt"); case 31: return U ? M(M_FNEG, "fneg") : M(M_FABS, "fabs"); case 48: return U ? is(todo, "frinta") : M(M_RINTN, "frintn"); case 50: return U ? is(todo, "frintx") : M(M_RINTM, "frintm"); case 49: return U ? (void)0 : M(M_RINTP, "frintp"); case 51: return U ? is(todo, "frinti") : M(M_RINTZ, "frintz"); case 55: return U ? M(M_FCVTZU, "fcvtzu") : M(M_FCVTZS, "fcvtzs"); case 58: return U ? M(M_UCVTF, "ucvtf") : M(M_SCVTF, "scvtf"); case 63: return U ? M(M_FSQRT, "fsqrt") : (void)0; } }
        return is(todo, "simd-misc");
      }
      if (B(10, 10)) {                            // three same
        int o = B(15, 11); auto T = [&](int k, const char* n) { i.c = (u8)k; is(v3, n); }; auto Pp = [&](int k, const char* n) { i.c = (u8)k; is(vpair, n); };
        if (z == 3 && !i.a && !scalar && o != 3) return;
        if (scalar && (z != 3 || !(o == 16 || o == 17 || o == 6 || o == 7 || o == 8)) && o < 24) return is(todo, "simd-scalar3");
        switch (o) {
          case 1: return U ? T(V_UQADD, "uqadd") : is(todo, "sqadd"); case 2: return U ? T(V_URHADD, "urhadd") : is(todo, "srhadd"); case 0: return U ? T(V_UHADD, "uhadd") : is(todo, "shadd"); case 5: return U ? T(V_UQSUB, "uqsub") : is(todo, "sqsub");
          case 3: switch (U << 2 | z) { case 0: return is(vbit<0>, "and"); case 1: return is(vbit<1>, "bic"); case 2: return is(vbit<2>, "orr"); case 3: return is(vbit<3>, "orn"); case 4: return is(vbit<4>, "eor"); case 5: return is(vbit<5>, "bsl"); case 6: return is(vbit<6>, "bit"); default: return is(vbit<7>, "bif"); }
          case 6: return U ? T(V_CMHI, "cmhi") : T(V_CMGT, "cmgt"); case 7: return U ? T(V_CMHS, "cmhs") : T(V_CMGE, "cmge"); case 8: return U ? T(V_USHL, "ushl") : T(V_SSHL, "sshl"); case 12: return U ? T(V_UMAX, "umax") : T(V_SMAX, "smax"); case 13: return U ? T(V_UMIN, "umin") : T(V_SMIN, "smin"); case 14: return U ? T(V_UABD, "uabd") : T(V_SABD, "sabd");
          case 16: return U ? T(V_SUB, "sub") : T(V_ADD, "add"); case 17: return U ? T(V_CMEQ, "cmeq") : T(V_CMTST, "cmtst"); case 18: return U ? T(V_MLS, "mls") : T(V_MLA, "mla"); case 19: return U ? is(todo, "pmul") : T(V_MUL, "mul"); case 20: return U ? Pp(V_UMAX, "umaxp") : Pp(V_SMAX, "smaxp"); case 21: return U ? Pp(V_UMIN, "uminp") : Pp(V_SMIN, "sminp"); case 23: return U ? (void)0 : Pp(V_ADD, "addp");
        }
        if (o >= 24) {
          if (scalar) return is(todo, "simd-scalarf3"); auto Ff = [&](int k, const char* n) { i.c = (u8)k; i.e = 0; return z & 1 ? is(vf3<double>, n) : is(vf3<float>, n); }; int hi = z >> 1;
          switch (o) { case 24: return U ? is(todo, "fmaxnmp") : hi ? Ff(7, "fminnm") : Ff(6, "fmaxnm"); case 25: return U ? is(todo, "fmlal") : hi ? Ff(25, "fmls") : Ff(24, "fmla"); case 26: return U ? (hi ? is(todo, "fabd") : Ff(20, "faddp")) : hi ? Ff(3, "fsub") : Ff(2, "fadd"); case 27: return U && !hi ? Ff(0, "fmul") : is(todo, "fmulx"); case 28: return U ? (hi ? Ff(18, "fcmgt") : Ff(17, "fcmge")) : hi ? (void)0 : Ff(16, "fcmeq"); case 30: return U ? is(todo, "fmaxp") : hi ? Ff(5, "fmin") : Ff(4, "fmax"); case 31: return U && !hi ? Ff(1, "fdiv") : is(todo, "frecps"); }
        }
        return is(todo, "simd-same");
      }
      return;
    }
    if (B(10, 10) && !B(23, 23)) {
      int immh = B(22, 19), immb = B(18, 16), o = B(15, 11);
      if (!immh && !scalar) {                     // modified immediate
        u64 v = (u64)(B(18, 16) << 5 | B(9, 5)); int cm = B(15, 12); if (B(11, 11)) return is(todo, "fmov"); int op = U; u64 r;
        if (cm < 8) { r = v << 8 * (cm >> 1); r |= r << 32; } else if (cm < 12) { r = v << 8 * (cm >> 1 & 1); r |= r << 16; r |= r << 32; } else if (cm < 14) { r = cm & 1 ? v << 16 | 0xFFFF : v << 8 | 0xFF; r |= r << 32; } else if (cm == 14) { if (op) { r = 0; for (int k = 0; k < 8; k++) if (v >> k & 1) r |= 0xFFull << 8 * k; } else r = v * 0x0101010101010101ull; } else { if (op) { if (!i.a) return; r = __builtin_bit_cast(u64, fpimm((int)v)); } else { float f = (float)fpimm((int)v); u32 q = __builtin_bit_cast(u32, f); r = (u64)q << 32 | q; } i.imm = r; return is(vmovi, "fmov"); }
        bool lg = (cm < 12) && (cm & 1); i.c = (u8)(lg ? (op ? 2 : 1) : 0); if (!lg && op && cm != 14) r = ~r; i.imm = r; return is(vmovi, lg ? (op ? "bic" : "orr") : op && cm != 14 ? "mvni" : "movi");
      }
      if (!immh) return; int s = 31 - __builtin_clz((u32)immh), whole = immh << 3 | immb, W = 8 << s; i.b = (u8)s; i.e = scalar; auto Z = [&](int k, int amount, const char* n) { i.c = (u8)k; i.imm = (u64)amount; is(vshift, n); }; int right = 2 * W - whole, left = whole - W; if (s == 3 && !i.a && !scalar) return; if (o == 28 || o == 31) { if (s < 2) return is(todo, "simd-fix"); i.c = (u8)((o == 31) * 2 + U); i.imm = (u64)right; static const char* n[] = {"scvtf", "ucvtf", "fcvtzs", "fcvtzu"}; return is(vfix, n[i.c]); } if (scalar && s != 3) return is(todo, "simd-shift");
      switch (o) { case 0: return U ? Z(S_USHR, right, "ushr") : Z(S_SSHR, right, "sshr"); case 2: return U ? Z(S_USRA, right, "usra") : Z(S_SSRA, right, "ssra"); case 4: return U ? Z(S_URSHR, right, "urshr") : is(todo, "srshr"); case 8: return U ? Z(S_SRI, right, "sri") : (void)0; case 10: return U ? Z(S_SLI, left, "sli") : Z(S_SHL, left, "shl"); case 16: if (s == 3) return; return U ? is(todo, "sqshrun") : Z(S_SHRN, right, i.a ? "shrn2" : "shrn"); case 17: if (s == 3) return; return U ? is(todo, "sqrshrun") : Z(S_RSHRN, right, i.a ? "rshrn2" : "rshrn"); case 18: if (s == 3 || !U) return is(todo, "sqshrn"); return Z(S_UQSHRN, right, i.a ? "uqshrn2" : "uqshrn"); case 20: if (s == 3) return; return U ? Z(S_USHLL, left, i.a ? "ushll2" : "ushll") : Z(S_SSHLL, left, i.a ? "sshll2" : "sshll"); } return is(todo, "simd-shift");
    }
    if (!B(10, 10)) {                             // by element
      int o = B(15, 12), L = B(21, 21), Mb = B(20, 20), Hh = B(11, 11); if (scalar) return is(todo, "simd-element"); int ix = z == 1 ? Hh << 2 | L << 1 | Mb : Hh << 1 | L; if (z == 1) i.rm &= 15; i.imm = (u64)ix;
      if (!U && (o == 9 || o == 1 || o == 5) && z >= 2) { i.e = (u8)((z == 3 ? Hh : ix) + 1); i.c = (u8)(o == 9 ? 0 : o == 1 ? 24 : 25); const char* n = o == 9 ? "fmul" : o == 1 ? "fmla" : "fmls"; return z == 3 ? is(vf3<double>, n) : is(vf3<float>, n); }
      if (z == 0 || z == 3) return is(todo, "simd-element"); if (!U && o == 8) { i.c = V_MUL; return is(vidx, "mul"); } if (U && o == 0) { i.c = V_MLA; return is(vidx, "mla"); } if (U && o == 4) { i.c = V_MLS; return is(vidx, "mls"); }
      if (o == 10 || o == 2 || o == 6) { i.c = (u8)(o == 10 ? L_MULL : o == 2 ? L_MLAL : L_MLSL); i.e = (u8)!U; i.ra = (u8)(ix + 1); static const char* N[2][3][2] = {{{"smull", "smull2"}, {"smlal", "smlal2"}, {"smlsl", "smlsl2"}}, {{"umull", "umull2"}, {"umlal", "umlal2"}, {"umlsl", "umlsl2"}}}; return is(vlong, N[U][o == 10 ? 0 : o == 2 ? 1 : 2][i.a]); }
      return is(todo, "simd-element");
    }
    return;
  }
}
// ---- system calls: Linux numbers of ARM64 to those of this machine ----
struct KStat { u64 dev, ino; u32 mode, nlink, uid, gid; u64 rdev, pad1; i64 size; i32 blksize, pad2; i64 blocks; i64 at, atn, mt, mtn, ct, ctn; u32 u4, u5; };
i64 sys(i64 n, u64 a, u64 b, u64 d, u64 e, u64 f, u64 g) { i64 r = syscall(n, a, b, d, e, f, g); return r == -1 ? -errno : r; }
H(svc) {
  u64 a = X[0], b = X[1], d = X[2], e = X[3], f = X[4], g = X[5]; i64 r = -ENOSYS; static const struct { int arm, host; } same[] = {{17, SYS_getcwd}, {23, SYS_dup}, {25, SYS_fcntl}, {29, SYS_ioctl}, {34, SYS_mkdirat}, {35, SYS_unlinkat}, {48, SYS_faccessat}, {57, SYS_close}, {59, SYS_pipe2}, {61, SYS_getdents64}, {62, SYS_lseek}, {63, SYS_read}, {64, SYS_write}, {65, SYS_readv}, {66, SYS_writev}, {72, SYS_pselect6}, {73, SYS_ppoll}, {78, SYS_readlinkat}, {96, SYS_set_tid_address}, {98, SYS_futex}, {99, SYS_set_robust_list}, {101, SYS_nanosleep}, {113, SYS_clock_gettime}, {115, SYS_clock_nanosleep}, {120, SYS_sched_getscheduler}, {121, SYS_sched_getparam}, {123, SYS_sched_getaffinity}, {131, SYS_tgkill}, {160, SYS_uname}, {167, SYS_prctl}, {172, SYS_getpid}, {173, SYS_getppid}, {174, SYS_getuid}, {175, SYS_geteuid}, {176, SYS_getgid}, {177, SYS_getegid}, {178, SYS_gettid}, {179, SYS_sysinfo}, {214, SYS_brk}, {215, SYS_munmap}, {216, SYS_mremap}, {222, SYS_mmap}, {226, SYS_mprotect}, {233, SYS_madvise}, {261, SYS_prlimit64}, {278, SYS_getrandom}};
  int n = (int)X[8];
  if (n == 93 || n == 94) { if (getenv("TAROARM_COUNT")) fprintf(stderr, "taroarm: %llu instructions\n", (unsigned long long)c.count); _exit((int)a); }
  else if (n == 56) { int fl = (int)d & ~0x3C000, q = (int)d; if (q & 0x4000) fl |= O_DIRECTORY; if (q & 0x8000) fl |= O_NOFOLLOW; if (q & 0x10000) fl |= O_DIRECT; r = sys(SYS_openat, a, b, (u64)fl, e, 0, 0); }
  else if (n == 80 || n == 79) { struct stat s; r = n == 80 ? fstat((int)a, &s) : fstatat((int)a, (const char*)b, &s, (int)e); if (r < 0) r = -errno; else { KStat k{}; k.dev = s.st_dev; k.ino = s.st_ino; k.mode = s.st_mode; k.nlink = (u32)s.st_nlink; k.uid = s.st_uid; k.gid = s.st_gid; k.rdev = s.st_rdev; k.size = s.st_size; k.blksize = (i32)s.st_blksize; k.blocks = s.st_blocks; k.mt = s.st_mtim.tv_sec; k.mtn = s.st_mtim.tv_nsec; memcpy((void*)(n == 80 ? b : d), &k, sizeof k); } }
  else if (n == 134 || n == 135 || n == 132) r = 0;                // signal handlers, masks and stacks: none are delivered
  else if (n == 214) { static u64 top = 0; if (!top) { top = (u64)mmap((void*)0x30000000, 64u << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); } static u64 cur = top; if (a >= top && a <= top + (64u << 20)) cur = a; r = (i64)cur; }
  else if (n == 167 && (i32)a == 0x53564d41) r = sys(SYS_prctl, a, b, d, e, f, 0);
  else { bool hit = false; for (auto& s : same) if (s.arm == n) { hit = true; if (n == 222 || n == 226) d &= ~(u64)0x30; if (n == 222 && (e & 0x10)) e |= 0; r = sys(s.host, a, b, d, e, f, g); } if (!hit) { fprintf(stderr, "taroarm: system call %d not implemented\n", n); _exit(98); } }
  X[0] = (u64)r;
}
struct Range { u64 lo, hi; vector<Ins> ins; vector<u8> done; };
vector<Range> code;
[[noreturn]] void run(Cpu& c) {
  Range* R = &code[0];
  for (;;) {
    if (c.pc - R->lo >= R->hi - R->lo) { R = nullptr; for (auto& q : code) if (c.pc - q.lo < q.hi - q.lo) R = &q; if (!R || c.pc & 3) { fprintf(stderr, "taroarm: jump to %#lx, which is not code (from near %#lx)\n", (unsigned long)c.pc, (unsigned long)c.x[30]); _exit(99); } }
    size_t k = (c.pc - R->lo) >> 2; Ins& i = R->ins[k]; if (!R->done[k]) { decode(ld<u32>(c.pc), c.pc, i); R->done[k] = 1; }
    c.pc += 4; c.count++; i.f(c, i);
  }
}
Cpu* the_cpu;
void on_fault(int sig, siginfo_t* si, void*) { fprintf(stderr, "taroarm: the program touched %p (signal %d) at %#lx, called from %#lx\n", si->si_addr, sig, (unsigned long)the_cpu->pc - 4, (unsigned long)the_cpu->x[30]); _exit(97); }
}  // namespace
int main(int argc, char** argv) {
  bool dec = argc == 3 && !strcmp(argv[1], "--decode"); int at = dec ? 2 : 1; if (argc <= at) { fprintf(stderr, "usage: taroarm program args... | taroarm --decode program\n"); return 2; }
  string f; if (!read_file(argv[at], f)) { fprintf(stderr, "taroarm: cannot read %s\n", argv[at]); return 2; }
  Elf64_Ehdr h; if (f.size() < sizeof h) { fprintf(stderr, "taroarm: not an executable\n"); return 2; }
  memcpy(&h, f.data(), sizeof h); if (memcmp(f.data(), "\177ELF\2\1", 6) || h.e_machine != EM_AARCH64 || h.e_type != ET_EXEC || h.e_phoff + (u64)h.e_phnum * sizeof(Elf64_Phdr) > f.size()) { fprintf(stderr, "taroarm: not a static 64-bit ARM executable\n"); return 2; }
  u64 phdr = 0;
  for (int k = 0; k < h.e_phnum; k++) {
    Elf64_Phdr p; memcpy(&p, f.data() + h.e_phoff + (size_t)k * sizeof p, sizeof p); if (p.p_type == PT_INTERP) { fprintf(stderr, "taroarm: dynamic executables are not supported\n"); return 2; }
    if (p.p_type == PT_PHDR) phdr = p.p_vaddr;
    if (p.p_type != PT_LOAD || !p.p_memsz) continue;
    if (p.p_offset + p.p_filesz > f.size() || p.p_vaddr % 4096 != p.p_offset % 4096) { fprintf(stderr, "taroarm: bad segment\n"); return 2; }
    u64 lo = p.p_vaddr & ~4095ull, hi = (p.p_vaddr + p.p_memsz + 4095) & ~4095ull; void* m = mmap((void*)lo, hi - lo, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0); if (m != (void*)lo) { fprintf(stderr, "taroarm: cannot map %#lx\n", (unsigned long)lo); return 2; }
    memcpy((void*)p.p_vaddr, f.data() + p.p_offset, p.p_filesz); if (!(p.p_flags & PF_W)) mprotect(m, hi - lo, PROT_READ);
    if (p.p_flags & PF_X) { Range r; r.lo = p.p_vaddr & ~3ull; r.hi = p.p_vaddr + p.p_filesz; r.ins.resize((r.hi - r.lo) / 4 + 1); r.done.resize(r.ins.size()); code.push_back(std::move(r)); }
    if (!phdr && p.p_offset == 0) phdr = p.p_vaddr + h.e_phoff;
  }
  if (dec) { for (auto& r : code) for (u64 a = r.lo; a + 4 <= r.hi; a += 4) { Ins i; decode(ld<u32>(a), a, i); printf("%lx %s%s\n", (unsigned long)a, i.f == todo ? "!" : "", i.name); } return 0; }
  static Cpu c; u64 sz = 64u << 20, stk = (u64)mmap(nullptr, sz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0) + sz - 4096;
  auto str = [&](const char* s) { size_t n = strlen(s) + 1; stk -= n; memcpy((void*)stk, s, n); return stk; };
  vector<u64> av, ev, w; for (int k = at; k < argc; k++) av.push_back(str(argv[k])); for (char** e = environ; *e; e++) ev.push_back(str(*e)); u64 rnd[2] = {0x0123456789ABCDEF, 0xFEDCBA9876543210}; stk = (stk & ~15ull) - 16; memcpy((void*)stk, rnd, 16); u64 rp = stk;
  w.push_back(av.size()); for (u64 a : av) w.push_back(a); w.push_back(0); for (u64 a : ev) w.push_back(a); w.push_back(0);
  u64 aux[][2] = {{AT_PHDR, phdr}, {AT_PHENT, sizeof(Elf64_Phdr)}, {AT_PHNUM, h.e_phnum}, {AT_PAGESZ, 4096}, {AT_ENTRY, h.e_entry}, {AT_UID, getuid()}, {AT_EUID, geteuid()}, {AT_GID, getgid()}, {AT_EGID, getegid()}, {AT_HWCAP, 3}, {AT_HWCAP2, 0}, {AT_CLKTCK, 100}, {AT_RANDOM, rp}, {AT_SECURE, 0}, {AT_EXECFN, av[0]}, {AT_NULL, 0}}; for (auto& a : aux) { w.push_back(a[0]); w.push_back(a[1]); }
  stk = (stk - w.size() * 8) & ~15ull; memcpy((void*)stk, w.data(), w.size() * 8); c.x[SP] = stk; c.pc = h.e_entry; the_cpu = &c; struct sigaction sa{}; sa.sa_sigaction = on_fault; sa.sa_flags = SA_SIGINFO; for (int q : {SIGSEGV, SIGBUS, SIGILL, SIGFPE}) sigaction(q, &sa, nullptr); run(c);
}

// IR -> 64-bit ARM machine code. The same plan as for x86-64: every value lives in a stack slot, nothing is kept in registers between instructions.
#include <cstring>
#include "a64/a64.h"
namespace taro {
namespace {
struct Gen {
  const IrProgram& P; const std::function<u64(const string&)>& sym; CodeOut& out; Diags& d; A64 a;
  struct Fix { size_t at; int fn; }; vector<Fix> fn_fix; u64 rt_addr[RT_COUNT]; bool far = false;
  u64 s_shadow, s_depth, s_pos, s_try, s_msg, s_direct, s_exc, s_sb, s_roots;
  Gen(const IrProgram& p, const std::function<u64(const string&)>& s, CodeOut& o, Diags& dd) : P(p), sym(s), out(o), d(dd) {}
  // The frame pointer is the bottom of the frame, so every slot has a positive offset.
  const IrFn* F = nullptr; vector<i64> slot, try_at; i64 frame = 0, shadow_at = 0, ctx_area = 0; int nrefs = 0;
  vector<size_t> bl; struct BFix { size_t at; int b; bool abs; }; vector<BFix> bfix; vector<size_t> ovf;
  enum { FP = A64::X29, S0 = A64::X9, S1 = A64::X10, T0 = A64::X16, T1 = A64::X17, ZR = A64::SPZ };

  void ld(int r, int base, i64 off) { if (a.ldr_ok(off)) a.ldr(r, base, off); else { a.mov_ri(T1, off); a.ldr_x(r, base, T1); } }
  void st(int r, int base, i64 off) { if (a.ldr_ok(off)) a.str(r, base, off); else { a.mov_ri(T1, off); a.str_x(r, base, T1); } }
  void lea(int r, i64 off) { if (off < 4096) a.add_i(r, FP, (u32)off); else { a.mov_ri(T1, off); a.add_x(r, FP, T1); } }
  void gld(int r, u64 ad) { a.mov_ri(T0, (i64)ad); a.ldr(r, T0, 0); }                 // a variable at a fixed address
  void gst(int r, u64 ad) { a.mov_ri(T0, (i64)ad); a.str(r, T0, 0); }
  void load(int r, const Opnd& o) { if (o.k == Opnd::V) ld(r, FP, slot[o.v]); else a.mov_ri(r, o.kind == 'f' ? (i64)dbits(o.f) : o.imm); }
  void loadd(int x, const Opnd& o) { if (o.k == Opnd::V) { if (a.ldr_ok(slot[o.v])) a.ldr_d(x, FP, slot[o.v]); else { a.mov_ri(T1, slot[o.v]); a.ldr_dx(x, FP, T1); } } else { a.mov_ri(S0, (i64)dbits(o.f)); a.fmov_dx(x, S0); } }
  void store(int v, int r) { if (v >= 0) st(r, FP, slot[v]); }
  void stored(int v, int x) { if (a.ldr_ok(slot[v])) a.str_d(x, FP, slot[v]); else { a.mov_ri(T1, slot[v]); a.str_dx(x, FP, T1); } }
  void call_abs(u64 t) { i64 rel = (i64)t - (i64)a.here(); if (rel >= (1ll << 27) || rel < -(1ll << 27)) far = true; a.bl(rel); }
  // jumps: a short conditional skips a long unconditional one, so any distance works
  void patch26(size_t at, size_t to) { u32 w; memcpy(&w, &a.b[at], 4); w = (w & 0xFC000000) | ((u32)(((i64)to - (i64)at) / 4) & 0x3FFFFFF); memcpy(&a.b[at], &w, 4); }
  void jmp(int b) { bfix.push_back({a.b.size(), b, false}); a.br_(0); }
  void skip14(size_t at) { u32 w; memcpy(&w, &a.b[at], 4); w |= ((u32)((a.b.size() - at) / 4) & 0x3FFF) << 5; memcpy(&a.b[at], &w, 4); }
  void skip19(size_t at) { u32 w; memcpy(&w, &a.b[at], 4); w |= ((u32)((a.b.size() - at) / 4) & 0x7FFFF) << 5; memcpy(&a.b[at], &w, 4); }
  void overflow_if_not(int cond_ok) { a.bcond(cond_ok, 8); ovf.push_back(a.b.size()); a.br_(0); }
  void epilogue() {
    ld(S0, FP, shadow_at); gst(S0, s_shadow); if (!TARO_FAULT("a64.depth_leak")) { a.mov_ri(T0, (i64)s_depth); a.ldr(S0, T0, 0); a.sub_i(S0, S0, 1); a.str(S0, T0, 0); }
    ld_sp(A64::X30, frame - 8); ld_sp(A64::X29, frame - 16); a.mov_ri(T1, frame); a.add_x(ZR, ZR, T1); a.ret();
  }
  void ld_sp(int r, i64 off) { if (a.ldr_ok(off)) a.ldr(r, ZR, off); else { a.mov_ri(T0, off); a.ldr_x(r, ZR, T0); } }
  void st_sp(int r, i64 off) { if (a.ldr_ok(off)) a.str(r, ZR, off); else { a.mov_ri(T0, off); a.str_x(r, ZR, T0); } }
  void args_out(const Ins& i, size_t from) { for (size_t k = from; k < i.a.size(); k++) { load(S0, i.a[k]); st(S0, FP, 8 * (i64)(k - from)); } }
  void call_fn(int fn) { fn_fix.push_back({a.b.size(), fn}); a.bl(0); }

  void fn(const IrFn& f) {
    F = &f; bl.assign(f.blocks.size(), 0); bfix.clear(); ovf.clear(); slot.assign(f.kinds.size(), 0); try_at.clear(); nrefs = 0;
    // from the bottom: outgoing arguments, shadow frame with the reference slots, plain slots, message context, try records, saved registers
    i64 off = 8 * (i64)f.max_args + 8; shadow_at = off; off += 24;
    for (size_t v = 0; v < f.kinds.size(); v++) if (f.kinds[v] == 'r') { slot[v] = off; off += 8; nrefs++; }
    for (size_t v = 0; v < f.kinds.size(); v++) if (f.kinds[v] != 'r') { slot[v] = off; off += 8; }
    if (f.direct_ctx) { ctx_area = off; off += (i64)((sizeof(Ctx) + 7) & ~7u); }
    for (int t = 0; t < f.ntry; t++) { try_at.push_back(off); off += (i64)sizeof(TryRecA64); }
    frame = (off + 16 + 15) & ~15ll;
    while (a.b.size() % 16) a.nop();
    out.fn_addr[f.id] = a.here();
    if (frame < 4096) a.sub_i(ZR, ZR, (u32)frame); else { a.mov_ri(T1, frame); a.sub_x(ZR, ZR, T1); }
    st_sp(A64::X29, frame - 16); st_sp(A64::X30, frame - 8); a.mov_sp(FP, ZR);
    if (f.ctx >= 0) st(A64::X0, FP, slot[f.ctx]);
    st(A64::X0, FP, shadow_at + 16);
    if (nrefs > 0) { lea(S0, shadow_at + 24); a.mov_ri(S1, nrefs); a.str_post8(ZR, S0); a.subs_i(S1, S1, 1); a.bcond(A64::NE, -8); }
    gld(S0, s_shadow); st(S0, FP, shadow_at); a.mov_ri(S0, nrefs); st(S0, FP, shadow_at + 8);
    if (!TARO_FAULT("a64.no_shadow_link")) { lea(S0, shadow_at); gst(S0, s_shadow); }
    for (size_t k = 0; k < f.params.size(); k++) { ld(S0, A64::X1, 8 * (i64)k); store(f.params[k], S0); }
    call_abs(rt_addr[RT_taro_enter]);
    for (size_t b = 0; b < f.blocks.size(); b++) {
      bl[b] = a.b.size(); const auto& L = f.blocks[b].ins;
      for (size_t k = 0; k < L.size(); k++) ins(L[k], k + 1 == L.size() ? (int)b + 1 : -1);
      if (L.empty()) a.udf();
    }
    if (!ovf.empty()) { for (size_t o : ovf) patch26(o, a.b.size()); call_abs(rt_addr[RT_taro_overflow]); a.udf(); }
    for (auto& x : bfix) {
      if (!x.abs) { patch26(x.at, bl[x.b]); continue; }
      u64 t = a.base + bl[x.b]; u32 w[2]; memcpy(w, &a.b[x.at], 8); w[0] |= (u32)(t & 0xFFFF) << 5; w[1] |= (u32)(t >> 16 & 0xFFFF) << 5; memcpy(&a.b[x.at], w, 8);      // movz, movk of a landing address
    }
  }
  void ins(const Ins& i, int next) {
    switch (i.op) {
      case Op::Mov: load(S0, i.a[0]); store(i.dst, S0); break;
      case Op::Add: case Op::Sub: load(S0, i.a[0]); load(S1, i.a[1]); if (i.op == Op::Add) a.adds(S0, S0, S1); else a.subs(S0, S0, S1); if (i.n == 0 && !TARO_FAULT("a64.no_overflow")) overflow_if_not(A64::VC); store(i.dst, S0); break;
      case Op::Mul:               // the upper half of the product must be the sign of the lower one
        load(S0, i.a[0]); load(S1, i.a[1]); if (i.n == 0) { a.smulh(A64::X11, S0, S1); a.mul(S0, S0, S1); a.cmp_asr63(A64::X11, S0); if (!TARO_FAULT("a64.no_mul_overflow")) overflow_if_not(A64::EQ); } else a.mul(S0, S0, S1);
        store(i.dst, S0); break;
      case Op::And: load(S0, i.a[0]); load(S1, i.a[1]); a.and_(S0, S0, S1); store(i.dst, S0); break;
      case Op::Or: load(S0, i.a[0]); load(S1, i.a[1]); a.orr(S0, S0, S1); store(i.dst, S0); break;
      case Op::Xor: load(S0, i.a[0]); load(S1, i.a[1]); a.eor(S0, S0, S1); store(i.dst, S0); break;
      case Op::Neg: load(S0, i.a[0]); a.subs(S0, ZR, S0); overflow_if_not(A64::VC); store(i.dst, S0); break;
      case Op::Inv: load(S0, i.a[0]); a.mvn(S0, S0); store(i.dst, S0); break;
      case Op::FAdd: case Op::FSub: case Op::FMul: loadd(0, i.a[0]); loadd(1, i.a[1]); a.fp(i.op == Op::FAdd ? 0 : i.op == Op::FSub ? 1 : 2, 0, 0, 1); stored(i.dst, 0); break;
      case Op::FNeg: loadd(0, i.a[0]); a.fneg(0, 0); stored(i.dst, 0); break;
      case Op::I2F: load(S0, i.a[0]); a.scvtf(0, S0); stored(i.dst, 0); break;
      case Op::Cmp: {
        load(S0, i.a[0]); load(S1, i.a[1]); a.cmp(S0, S1); static const int cc[] = {A64::EQ, A64::NE, A64::LT, A64::LE, A64::GT, A64::GE}; int c = cc[(int)i.cc]; if (TARO_FAULT("a64.cmp_le") && c == A64::LE) c = A64::LT;
        a.cset(S0, c); store(i.dst, S0); break;
      }
      case Op::FCmp: {            // with NaN every comparison is false except !=: these conditions say so
        loadd(0, i.a[0]); loadd(1, i.a[1]); a.fcmp(0, 1); static const int cc[] = {A64::EQ, A64::NE, A64::MI, A64::LS, A64::GT, A64::GE}; int c = cc[(int)i.cc]; if (TARO_FAULT("a64.nan_less") && c == A64::MI) c = A64::LT; a.cset(S0, c); store(i.dst, S0); break;
      }
      case Op::Br: load(S0, i.a[0]); a.cbz(S0, 8); jmp(i.b1); if (i.b2 != next) jmp(i.b2); break;
      case Op::Jmp: if (i.b1 != next) jmp(i.b1); break;
      case Op::Ret: if (i.a.empty()) a.mov_ri(A64::X0, 0); else load(A64::X0, i.a[0]); epilogue(); break;
      case Op::Rt: {
        const char* s = kRt[i.n].sig; int ni = 0, nf = 0;
        for (size_t k = 0; k < i.a.size(); k++) if (s[2 + k] == 'f') loadd(nf++, i.a[k]);        // floats first: their immediates use a scratch register
        for (size_t k = 0; k < i.a.size(); k++) if (s[2 + k] != 'f') load(ni++, i.a[k]);
        call_abs(rt_addr[i.n]);
        if (strchr(kRt[i.n].flags, 'n')) { a.udf(); break; }
        if (i.dst >= 0) { if (s[0] == 'f') stored(i.dst, 0); else store(i.dst, A64::X0); }
        break;
      }
      case Op::Call: args_out(i, 0); ld(A64::X0, FP, slot[F->ctx]); lea(A64::X1, 0); call_fn((int)i.n); store(i.dst, A64::X0); break;
      case Op::CallV: args_out(i, 0); load(S0, i.a[0]); ld(S0, S0, (i64)offsetof(HInst, cls)); ld(S0, S0, (i64)(offsetof(CD, vt) + 8 * i.n)); ld(A64::X0, FP, slot[F->ctx]); lea(A64::X1, 0); a.blr(S0); store(i.dst, A64::X0); break;
      case Op::CallMsg:
        if (i.n2 < 0) { args_out(i, 1); load(A64::X0, i.a[0]); a.mov_ri(A64::X1, i.n); lea(A64::X2, 0); call_abs(rt_addr[RT_taro_reg_send]); store(i.dst, A64::X0); break; }
        args_out(i, 0); ld(A64::X0, FP, slot[F->ctx]); a.mov_ri(A64::X1, i.n2); a.mov_ri(A64::X2, i.n); lea(A64::X3, 0); call_abs(s_msg); store(i.dst, A64::X0); break;
      case Op::CallDirect:        // the handler is known; build its message context, then call it
        args_out(i, 0); lea(A64::X0, ctx_area); ld(A64::X1, FP, slot[F->ctx]); a.mov_ri(A64::X2, i.n2); a.mov_ri(A64::X3, i.n3); lea(A64::X4, 0); a.mov_ri(A64::X5, i.n4); call_abs(s_direct);
        lea(A64::X0, ctx_area); lea(A64::X1, 0); call_fn((int)i.n); store(i.dst, A64::X0); break;
      case Op::LoadVar: {
        a.mov_ri(T0, i.n); a.ldr(S0, T0, 0); size_t ok = a.b.size(); a.cbnz(S0, 0); a.mov_ri(A64::X0, i.n2); call_abs(rt_addr[RT_taro_unset]); a.udf(); skip19(ok);
        a.ldr(S0, T0, 8); store(i.dst, S0); break;
      }
      case Op::StoreVar: load(S0, i.a[0]); a.mov_ri(T0, i.n); a.str(S0, T0, 8); a.mov_ri(S0, 1); a.str(S0, T0, 0); break;
      case Op::GetField: {
        load(A64::X0, i.a[0]); a.ldr(S0, A64::X0, (i64)offsetof(HInst, mask)); size_t ok = a.b.size(); a.tbnz(S0, (int)i.n, 0); a.mov_ri(A64::X1, i.n2); call_abs(rt_addr[RT_taro_missing_attr]); a.udf(); skip14(ok);
        a.ldr(S0, A64::X0, (i64)(offsetof(HInst, v) + 8 * i.n)); store(i.dst, S0); break;
      }
      case Op::SetField: load(S0, i.a[0]); load(S1, i.a[1]); a.str(S1, S0, (i64)(offsetof(HInst, v) + 8 * i.n)); a.ldr(S1, S0, (i64)offsetof(HInst, mask)); a.mov_ri(A64::X11, (i64)(1ull << i.n)); a.orr(S1, S1, A64::X11); a.str(S1, S0, (i64)offsetof(HInst, mask)); break;
      case Op::TupGet: load(S0, i.a[0]); ld(S0, S0, (i64)(offsetof(HTuple, v) + 8 * i.n)); store(i.dst, S0); break;
      case Op::TupSet: load(S0, i.a[0]); load(S1, i.a[1]); st(S1, S0, (i64)(offsetof(HTuple, v) + 8 * i.n)); break;
      case Op::TryPush: {
        lea(A64::X11, try_at[i.n]); auto put = [&](size_t o, int r) { a.str(r, A64::X11, (i64)o); };
        gld(S0, s_try); put(offsetof(TryRecA64, prev), S0); a.mov_sp(S0, ZR); put(offsetof(TryRecA64, sp), S0); put(offsetof(TryRecA64, fp), FP);
        for (int k = 0; k < 10; k += 2) a.stp(19 + k, 20 + k, A64::X11, (i64)offsetof(TryRecA64, x19_28) + 8 * k);
        for (int k = 0; k < 8; k += 2) a.stp_d(8 + k, 9 + k, A64::X11, (i64)offsetof(TryRecA64, d8_15) + 8 * k);
        bfix.push_back({a.b.size(), i.b1, true}); a.w(0xD2800000 | (u32)S0); a.w(0xF2A00000 | (u32)S0); put(offsetof(TryRecA64, landing), S0);
        lea(S0, shadow_at); put(offsetof(TryRecA64, shadow), S0); gld(S0, s_depth); put(offsetof(TryRecA64, depth), S0); gld(S0, s_sb); put(offsetof(TryRecA64, sb), S0); gld(S0, s_roots); put(offsetof(TryRecA64, roots), S0);
        gst(A64::X11, s_try); break;
      }
      case Op::TryPop: ld(S0, FP, try_at[i.n] + (i64)offsetof(TryRecA64, prev)); gst(S0, s_try); break;
      case Op::Landing: gld(S0, s_exc); store(i.dst, S0); break;
      case Op::SetPos: a.mov_ri(S0, i.n); a.mov_ri(T0, (i64)s_pos); a.str_w(S0, T0, 0); break;
      case Op::Dead: a.udf(); break;
    }
  }
  bool run() {
    a.base = CODE_BASE; out.fn_addr.assign(P.fns.size(), 0);
    for (int i = 0; i < RT_COUNT; i++) { rt_addr[i] = sym(kRt[i].name); if (!rt_addr[i]) { d.error({}, "G003", string("runtime symbol missing: ") + kRt[i].name); return false; } }
    struct { u64* p; const char* n; } g[] = {{&s_shadow, "taro_shadow"}, {&s_depth, "taro_depth"}, {&s_pos, "taro_pos"}, {&s_try, "taro_try"}, {&s_exc, "taro_exc"}, {&s_msg, "taro_msg"}, {&s_direct, "taro_direct"}, {&s_sb, "taro_sb_len"}, {&s_roots, "taro_roots_len"}};
    for (auto& x : g) { *x.p = sym(x.n); if (!*x.p) { d.error({}, "G003", string("runtime symbol missing: ") + x.n); return false; } }
    for (auto& f : P.fns) fn(f);
    for (auto& x : fn_fix) patch26(x.at, out.fn_addr[x.fn] - a.base);
    if (far || a.b.size() > 60u << 20) { d.error({}, "G004", "the generated program is too large"); return false; }
    out.code = a.b; return true;
  }
};
}  // namespace
bool generate_a64(const IrProgram& p, const std::function<u64(const string&)>& sym, CodeOut* out, Diags& d) { Gen g(p, sym, *out, d); return g.run(); }
}  // namespace taro

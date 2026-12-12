// IR -> machine code. Every value lives in a stack slot; nothing is kept in registers between instructions.
#include <cstring>
#include "x64/x64.h"
namespace taro {
namespace {
struct Gen {
  const IrProgram& P; const std::function<u64(const string&)>& sym; CodeOut& out; Diags& d; Asm a;
  struct Fix { size_t at; int fn; }; vector<Fix> fn_fix; u64 rt_addr[RT_COUNT];
  u64 s_shadow, s_depth, s_pos, s_try, s_msg, s_direct, s_exc;
  Gen(const IrProgram& p, const std::function<u64(const string&)>& s, CodeOut& o, Diags& dd) : P(p), sym(s), out(o), d(dd) {}
  const IrFn* F = nullptr; vector<i32> slot; i32 frame = 0, shadow_at = 0, args_at = 0, ctx_area = 0; vector<i32> try_at; int nrefs = 0;
  vector<size_t> bl; struct BFix { size_t at; int b; }; vector<BFix> bfix;

  void load(Reg r, const Opnd& o) { if (o.k == Opnd::V) a.mov_rm(r, RBP, slot[o.v]); else if (o.kind == 'f') a.mov_ri(r, (i64)dbits(o.f)); else a.mov_ri(r, o.imm); }
  void loadx(int x, const Opnd& o) { if (o.k == Opnd::V) a.movsd_xm(x, RBP, slot[o.v]); else { a.mov_ri(RAX, (i64)dbits(o.f)); a.movq_xr(x, RAX); } }
  void store(int v, Reg r) { if (v >= 0) a.mov_mr(RBP, slot[v], r); }
  void call_abs(u64 t) { a.call((i32)((i64)t - (i64)(a.here() + 5))); }
  void jcc(int cc, int b) { a.jcc(cc, 0); bfix.push_back({a.b.size() - 4, b}); }
  void jmp(int b) { a.jmp(0); bfix.push_back({a.b.size() - 4, b}); }
  size_t fwd(int cc) { a.jcc(cc, 0); return a.b.size() - 4; }
  void patch(size_t at, size_t to) { i32 rel = (i32)((i64)to - (i64)(at + 4)); memcpy(&a.b[at], &rel, 4); }
  void land(size_t at) { patch(at, a.b.size()); }
  void epilogue() { a.mov_rm(RCX, RBP, shadow_at); a.mov_abs_r(s_shadow, RCX); if (!TARO_FAULT("x64.depth_leak")) a.dec_abs(s_depth);
    a.leave(); a.ret(); }
  void args_out(const Ins& i, size_t from) { for (size_t k = from; k < i.a.size(); k++) { load(RAX, i.a[k]); a.mov_mr(RSP, args_at + 8 * (i32)(k - from), RAX); } }
  void call_fn(int fn) { a.call(0); fn_fix.push_back({a.b.size() - 4, fn}); }
  vector<size_t> ovf;      // overflow jumps of this function

  void fn(const IrFn& f) {
    F = &f; bl.assign(f.blocks.size(), 0); bfix.clear(); ovf.clear(); slot.assign(f.kinds.size(), 0); try_at.clear();
    // frame: [rbp-8...] plain slots, then try records, context area, shadow frame with reference slots, outgoing arguments at rsp
    i32 off = 0; nrefs = 0;
    for (size_t v = 0; v < f.kinds.size(); v++) if (f.kinds[v] != 'r') { off -= 8; slot[v] = off; } else nrefs++;
    for (int t = 0; t < f.ntry; t++) { off -= (i32)sizeof(TryRecX64); try_at.push_back(off); }
    if (f.direct_ctx) { off -= (i32)((sizeof(Ctx) + 7) & ~7u); ctx_area = off; }
    off -= 24 + 8 * nrefs; shadow_at = off; { int k = 0; for (size_t v = 0; v < f.kinds.size(); v++) if (f.kinds[v] == 'r') slot[v] = shadow_at + 24 + 8 * k++; }
    off -= 8 * (i32)f.max_args + 8; args_at = 0; frame = (-off + 15) & ~15;
    while (a.b.size() % 16) a.byte(0x90);
    out.fn_addr[f.id] = a.here();
    a.push(RBP); a.mov_rr(RBP, RSP); a.alu_ri(5, RSP, frame);
    if (f.ctx >= 0) a.mov_mr(RBP, slot[f.ctx], RDI);
    a.mov_rr(RDX, RSI); a.mov_mr(RBP, shadow_at + 16, RDI);
    if (nrefs > 0) { a.lea(RDI, RBP, shadow_at + 24); a.mov_ri(RCX, nrefs); a.mov_ri(RAX, 0); a.rep_stosq(); }
    a.mov_r_abs(RAX, s_shadow); a.mov_mr(RBP, shadow_at, RAX); a.mov_mi(RBP, shadow_at + 8, nrefs);
    if (!TARO_FAULT("x64.no_shadow_link")) { a.lea(RAX, RBP, shadow_at); a.mov_abs_r(s_shadow, RAX); }
    for (size_t k = 0; k < f.params.size(); k++) { a.mov_rm(RAX, RDX, 8 * (i32)k); store(f.params[k], RAX); }
    call_abs(rt_addr[RT_taro_enter]);
    // blocks in order; unreachable empty blocks are skipped
    for (size_t b = 0; b < f.blocks.size(); b++) {
      bl[b] = a.b.size();
      const auto& L = f.blocks[b].ins;
      for (size_t k = 0; k < L.size(); k++) ins(L[k], k + 1 == L.size() ? (int)b + 1 : -1);
      if (L.empty()) a.ud2();
    }
    if (!ovf.empty()) { for (size_t o : ovf) land(o); call_abs(rt_addr[RT_taro_overflow]); a.ud2(); }
    for (auto& x : bfix) patch(x.at, bl[x.b]);
  }
  void arith(const Ins& i, int op) {
    load(RAX, i.a[0]); load(RCX, i.a[1]);
    if (op == 8) a.imul_rr(RAX, RCX); else a.alu_rr(op, RAX, RCX);
    if (i.n == 0 && (op == 0 || op == 5 || op == 8) && !TARO_FAULT("x64.no_overflow")) ovf.push_back(fwd(CC_O));
    store(i.dst, RAX);
  }
  void ins(const Ins& i, int next) {
    switch (i.op) {
      case Op::Mov: load(RAX, i.a[0]); store(i.dst, RAX); break;
      case Op::Add: arith(i, 0); break;
      case Op::Sub: arith(i, 5); break;
      case Op::Mul: arith(i, 8); break;
      case Op::And: arith(i, 4); break;
      case Op::Or: arith(i, 1); break;
      case Op::Xor: arith(i, 6); break;
      case Op::Neg: load(RAX, i.a[0]); a.neg(RAX); ovf.push_back(fwd(CC_O)); store(i.dst, RAX); break;
      case Op::Inv: load(RAX, i.a[0]); a.not_(RAX); store(i.dst, RAX); break;
      case Op::FAdd: case Op::FSub: case Op::FMul: loadx(0, i.a[0]); loadx(1, i.a[1]); a.sd(i.op == Op::FAdd ? 0x58 : i.op == Op::FSub ? 0x5C : 0x59, 0, 1); a.movsd_mx(RBP, slot[i.dst], 0); break;
      case Op::FNeg: load(RAX, i.a[0]); a.mov_ri(RCX, INT64_MIN); a.alu_rr(6, RAX, RCX); store(i.dst, RAX); break;
      case Op::I2F: load(RAX, i.a[0]); a.cvtsi2sd(0, RAX); a.movsd_mx(RBP, slot[i.dst], 0); break;
      case Op::Cmp: {
        load(RAX, i.a[0]); load(RCX, i.a[1]); a.alu_rr(7, RAX, RCX);
        static const int cc[] = {CC_E, CC_NE, CC_L, CC_LE, CC_G, CC_GE};
        int c = cc[(int)i.cc]; if (TARO_FAULT("x64.cmp_le") && c == CC_LE) c = CC_L;
        a.setcc(c, RAX); a.movzx8(RAX, RAX); store(i.dst, RAX); break;
      }
      case Op::FCmp: {
        // ucomisd sets CF/ZF/PF; NaN must make every comparison false except !=.
        bool swap = i.cc == CC::Lt || i.cc == CC::Le; loadx(0, i.a[swap ? 1 : 0]); loadx(1, i.a[swap ? 0 : 1]); a.ucomisd(0, 1);
        if (i.cc == CC::Eq || i.cc == CC::Ne) {
          a.setcc(i.cc == CC::Eq ? CC_NP : CC_P, RCX); a.setcc(i.cc == CC::Eq ? CC_E : CC_NE, RAX); a.movzx8(RAX, RAX); a.movzx8(RCX, RCX); a.alu_rr(i.cc == CC::Eq ? 4 : 1, RAX, RCX);
        } else { a.setcc(i.cc == CC::Lt || i.cc == CC::Gt ? CC_A : CC_AE, RAX); a.movzx8(RAX, RAX); }
        store(i.dst, RAX); break;
      }
      case Op::Br: load(RAX, i.a[0]); a.test_rr(RAX, RAX); jcc(CC_NE, i.b1); if (i.b2 != next) jmp(i.b2); break;
      case Op::Jmp: if (i.b1 != next) jmp(i.b1); break;
      case Op::Ret: if (i.a.empty()) a.mov_ri(RAX, 0); else load(RAX, i.a[0]); epilogue(); break;
      case Op::Rt: {
        const char* s = kRt[i.n].sig; static const Reg ir[] = {RDI, RSI, RDX, RCX, R8, R9}; int ni = 0, nf = 0;
        // floats first: loading a float immediate uses rax only
        for (size_t k = 0; k < i.a.size(); k++) if (s[2 + k] == 'f') loadx(nf++, i.a[k]);
        for (size_t k = 0; k < i.a.size(); k++) if (s[2 + k] != 'f') load(ir[ni++], i.a[k]);
        call_abs(rt_addr[i.n]);
        if (strchr(kRt[i.n].flags, 'n')) { a.ud2(); break; }
        if (i.dst >= 0) { if (s[0] == 'f') a.movsd_mx(RBP, slot[i.dst], 0); else store(i.dst, RAX); }
        break;
      }
      case Op::Call: args_out(i, 0); a.mov_rm(RDI, RBP, slot[F->ctx]); a.lea(RSI, RSP, args_at); call_fn((int)i.n); store(i.dst, RAX); break;
      case Op::CallV: args_out(i, 0); load(RAX, i.a[0]); a.mov_rm(RAX, RAX, (i32)offsetof(HInst, cls)); a.mov_rm(RDI, RBP, slot[F->ctx]); a.lea(RSI, RSP, args_at); a.call_m(RAX, (i32)(offsetof(CD, vt) + 8 * i.n)); store(i.dst, RAX); break;
      case Op::CallMsg:
        if (i.n2 < 0) { args_out(i, 1); load(RDI, i.a[0]); a.mov_ri(RSI, i.n); a.lea(RDX, RSP, args_at); call_abs(rt_addr[RT_taro_reg_send]); store(i.dst, RAX); break; }
        args_out(i, 0); a.mov_rm(RDI, RBP, slot[F->ctx]); a.mov_ri(RSI, i.n2); a.mov_ri(RDX, i.n); a.lea(RCX, RSP, args_at); call_abs(s_msg); store(i.dst, RAX); break;
      case Op::CallDirect:      // the handler is known; build its message context, then call it
        args_out(i, 0); a.lea(RDI, RBP, ctx_area); a.mov_rm(RSI, RBP, slot[F->ctx]); a.mov_ri(RDX, i.n2); a.mov_ri(RCX, i.n3); a.lea(R8, RSP, args_at); a.mov_ri(R9, i.n4); call_abs(s_direct);
        a.lea(RDI, RBP, ctx_area); a.lea(RSI, RSP, args_at); call_fn((int)i.n); store(i.dst, RAX); break;
      case Op::LoadVar: {
        a.mov_r_abs(RAX, (u64)i.n); a.test_rr(RAX, RAX); size_t ok = fwd(CC_NE); a.mov_ri(RDI, i.n2); call_abs(rt_addr[RT_taro_unset]); a.ud2(); land(ok);
        a.mov_r_abs(RAX, (u64)i.n + 8); store(i.dst, RAX); break;
      }
      case Op::StoreVar: load(RAX, i.a[0]); a.mov_abs_r((u64)i.n + 8, RAX); a.mov_ri(RAX, 1); a.mov_abs_r((u64)i.n, RAX); break;
      case Op::GetField: {
        load(RAX, i.a[0]); a.bt_mi(RAX, (i32)offsetof(HInst, mask), (int)i.n); size_t ok = fwd(CC_B);
        a.mov_rr(RDI, RAX); a.mov_ri(RSI, i.n2); call_abs(rt_addr[RT_taro_missing_attr]); a.ud2(); land(ok);
        a.mov_rm(RAX, RAX, (i32)(offsetof(HInst, v) + 8 * i.n)); store(i.dst, RAX); break;
      }
      case Op::SetField: load(RAX, i.a[0]); load(RCX, i.a[1]); a.mov_mr(RAX, (i32)(offsetof(HInst, v) + 8 * i.n), RCX); a.bts_mi(RAX, (i32)offsetof(HInst, mask), (int)i.n); break;
      case Op::TupGet: load(RAX, i.a[0]); a.mov_rm(RAX, RAX, (i32)(offsetof(HTuple, v) + 8 * i.n)); store(i.dst, RAX); break;
      case Op::TupSet: load(RAX, i.a[0]); load(RCX, i.a[1]); a.mov_mr(RAX, (i32)(offsetof(HTuple, v) + 8 * i.n), RCX); break;
      case Op::TryPush: {
        i32 r = try_at[i.n]; auto put = [&](size_t o, Reg q) { a.mov_mr(RBP, r + (i32)o, q); };
        a.mov_r_abs(RAX, s_try); put(offsetof(TryRecX64, prev), RAX); put(offsetof(TryRecX64, rsp), RSP); put(offsetof(TryRecX64, rbp), RBP); put(offsetof(TryRecX64, rbx), RBX); put(offsetof(TryRecX64, r12), R12); put(offsetof(TryRecX64, r13), R13); put(offsetof(TryRecX64, r14), R14); put(offsetof(TryRecX64, r15), R15);
        a.lea_rip(RAX, 0); bfix.push_back({a.b.size() - 4, i.b1}); put(offsetof(TryRecX64, landing), RAX);
        a.lea(RAX, RBP, shadow_at); put(offsetof(TryRecX64, shadow), RAX);
        a.mov_r_abs(RAX, s_depth); put(offsetof(TryRecX64, depth), RAX);
        a.mov_r_abs(RAX, sym("taro_sb_len")); put(offsetof(TryRecX64, sb), RAX); a.mov_r_abs(RAX, sym("taro_roots_len")); put(offsetof(TryRecX64, roots), RAX);
        a.lea(RAX, RBP, r); a.mov_abs_r(s_try, RAX); break;
      }
      case Op::TryPop: a.mov_rm(RAX, RBP, try_at[i.n] + (i32)offsetof(TryRecX64, prev)); a.mov_abs_r(s_try, RAX); break;
      case Op::Landing: a.mov_r_abs(RAX, s_exc); store(i.dst, RAX); break;
      case Op::SetPos: a.mov_abs_i32(s_pos, (i32)i.n); break;
      case Op::Dead: a.ud2(); break;
    }
  }
  bool run() {
    a.base = CODE_BASE; out.fn_addr.assign(P.fns.size(), 0);
    for (int i = 0; i < RT_COUNT; i++) { rt_addr[i] = sym(kRt[i].name); if (!rt_addr[i]) { d.error({}, "G003", string("runtime symbol missing: ") + kRt[i].name); return false; } }
    struct { u64* p; const char* n; } g[] = {{&s_shadow, "taro_shadow"}, {&s_depth, "taro_depth"}, {&s_pos, "taro_pos"}, {&s_try, "taro_try"}, {&s_exc, "taro_exc"}, {&s_msg, "taro_msg"}, {&s_direct, "taro_direct"}};
    for (auto& x : g) { *x.p = sym(x.n); if (!*x.p) { d.error({}, "G003", string("runtime symbol missing: ") + x.n); return false; } }
    for (auto& f : P.fns) fn(f);
    for (auto& x : fn_fix) { i64 rel = (i64)out.fn_addr[x.fn] - (i64)(a.base + x.at + 4); i32 r = (i32)rel; memcpy(&a.b[x.at], &r, 4); }
    if (a.b.size() > 200u << 20) { d.error({}, "G004", "the generated program is too large"); return false; }
    out.code = a.b; return true;
  }
};
}  // namespace
bool generate(const IrProgram& p, const std::function<u64(const string&)>& sym, CodeOut* out, Diags& d) { Gen g(p, sym, *out, d); return g.run(); }
}  // namespace taro

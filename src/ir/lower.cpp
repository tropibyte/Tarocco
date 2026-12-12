// Typed syntax tree -> IR.
#include <cstring>
#include <set>
#include "ir/ir.h"
#include "lang/paint_sigs.h"
namespace taro {
namespace {
struct Lower {
  Sema& S; IrProgram& P; Data& D; const std::function<u64(const string&)>& sym; Diags& d;
  std::map<string, u64> tds; std::map<ClassInfo*, u64> cds; std::map<FuncInfo*, int> fn_ix; std::map<VarInfo*, u64> var_slot; std::map<string, int> pos_ix; vector<PosD> poss;
  IrFn* F = nullptr; FuncInfo* fn = nullptr; ScriptInfo* sc = nullptr; int cur = 0; std::map<LocalVar*, int> lv;
  vector<int> freev[3], live; int line = 1;
  struct Cleanup { int rec; const vector<Stmt*>* fin; };
  vector<Cleanup> cl; struct LoopCtx { int brk, cont; size_t depth; }; vector<LoopCtx> loops; vector<int> excs;
  Type *tInt, *tFloat, *tBool, *tStr, *tNone; vector<std::unique_ptr<Type>> own; u64 td_strlist = 0;

  Lower(Sema& s, IrProgram& p, const std::function<u64(const string&)>& y, Diags& dd) : S(s), P(p), D(p.data), sym(y), d(dd) { tInt = s.tInt; tFloat = s.tFloat; tBool = s.tBool; tStr = s.tStr; tNone = s.tNone; }
  ExprInfo& I(const Expr* e) { return S.info[e->id]; }
  Type* mk(TK k, vector<Type*> a = {}) { own.push_back(std::make_unique<Type>()); own.back()->k = k; own.back()->a = std::move(a); return own.back().get(); }
  Type* opt(Type* t) { t = resolve(t); return t->k == TK::Opt || t->k == TK::None ? t : mk(TK::Opt, {t}); }
  Type* strip(Type* t) { t = resolve(t); return t->k == TK::Opt ? resolve(t->a[0]) : t; }
  char rep(Type* t) { t = resolve(t); switch (t->k) { case TK::Int: case TK::Bool: case TK::Obj: return 'i'; case TK::Float: return 'f'; case TK::Opt: return resolve(t->a[0])->k == TK::Obj ? 'i' : 'r'; default: return 'r'; } }

  // ---- descriptors ----
  string key(Type* t) { t = resolve(t); string o = std::to_string((int)t->k); if (t->k == TK::Class) return o + "c" + std::to_string(t->cls->id); if (t->k == TK::Obj) return o; o += "("; for (auto* x : t->a) o += key(x) + ","; return o + ")"; }
  u64 td(Type* t) {
    t = resolve(t); string k = key(t); auto it = tds.find(k); if (it != tds.end()) return it->second;
    vector<u64> a; if (t->k != TK::Class && t->k != TK::Obj) for (auto* x : t->a) a.push_back(td(x));
    u64 p = D.alloc(32 + 8 * (a.empty() ? 1 : a.size()), 16); tds[k] = p;
    static const std::map<TK, u64> kinds = {{TK::None, TD_NONE}, {TK::Int, TD_INT}, {TK::Float, TD_FLOAT}, {TK::Bool, TD_BOOL}, {TK::Str, TD_STR}, {TK::List, TD_LIST}, {TK::Dict, TD_DICT}, {TK::Tuple, TD_TUPLE}, {TK::Opt, TD_OPT}, {TK::Class, TD_CLASS}, {TK::Obj, TD_OBJ}};
    D.put64(p, kinds.at(t->k)); D.put64(p + 8, a.size()); D.put64(p + 16, rep(t) == 'r'); D.put64(p + 24, t->k == TK::Class ? cds.at(t->cls) : 0);
    for (size_t i = 0; i < a.size(); i++) D.put64(p + 32 + 8 * i, a[i]);
    return p;
  }
  u64 list_td(Type* el) { return td(mk(TK::List, {el})); }
  void classes() {
    for (auto& c : S.classes) if (c.builtin) cds[&c] = sym("taro_class_" + c.name); else cds[&c] = D.alloc(offsetof(CD, vt) + 8 * (c.vtable.size() + 1), 16);
    for (auto& c : S.classes) if (!c.builtin) {
      u64 p = cds[&c]; vector<ClassInfo*> chain; for (ClassInfo* k = &c; k; k = k->base) chain.insert(chain.begin(), k);
      vector<FieldInfo*> fs; for (auto* k : chain) for (auto* f : k->fields) fs.push_back(f);
      u64 fa = D.alloc(16 * (fs.size() + 1)), mask = 0;
      for (size_t i = 0; i < fs.size(); i++) { u64 n = D.cstr(fs[i]->name), t = td(fs[i]->cell); D.put64(fa + 16 * i, n); D.put64(fa + 16 * i + 8, t); if (rep(fs[i]->cell) == 'r') mask |= 1ull << i; }
      bool key = false; for (auto* k : chain) if (k->builtin && k->name == "KeyError") key = true;
      D.put64(p + offsetof(CD, parent), c.base ? cds[c.base] : 0); D.put64(p + offsetof(CD, name), D.cstr(c.name)); D.put64(p + offsetof(CD, owner), D.cstr(S.prj.world.path(c.script->obj))); D.put64(p + offsetof(CD, nfields), fs.size()); D.put64(p + offsetof(CD, refmask), mask); D.put64(p + offsetof(CD, fields), fa);
      D.put64(p + offsetof(CD, is_exc), c.is_exc); D.put64(p + offsetof(CD, is_key), key);
      if (FuncInfo* f = c.method("__str__")) D.put_code(p + offsetof(CD, f_str), fn_ix[f]);
      if (FuncInfo* f = c.method("__repr__")) D.put_code(p + offsetof(CD, f_repr), fn_ix[f]);
      if (FuncInfo* f = c.method("__eq__")) D.put_code(p + offsetof(CD, f_eq), fn_ix[f]);
      for (size_t i = 0; i < c.vtable.size(); i++) D.put_code(p + offsetof(CD, vt) + 8 * i, fn_ix[c.vtable[i]]);
    }
  }
  // ---- emission ----
  static Opnd V(int v) { Opnd o; o.k = Opnd::V; o.v = v; return o; }
  static Opnd C(i64 i) { Opnd o; o.k = Opnd::Imm; o.imm = i; return o; }
  static Opnd CF(double f) { Opnd o; o.k = Opnd::Imm; o.kind = 'f'; o.f = f; return o; }
  static Opnd CR(u64 a) { Opnd o; o.k = Opnd::Imm; o.kind = 'r'; o.imm = (i64)a; return o; }
  char kind(const Opnd& o) { return o.k == Opnd::V ? F->kinds[o.v] : o.kind; }
  int tmp(char k) {
    int q = k == 'i' ? 0 : k == 'f' ? 1 : 2; int v;
    if (!freev[q].empty()) { v = freev[q].back(); freev[q].pop_back(); } else { v = (int)F->kinds.size(); F->kinds.push_back(k); }
    live.push_back(v); return v;
  }
  int perm(char k) { int v = (int)F->kinds.size(); F->kinds.push_back(k); return v; }
  void release(size_t mark) { while (live.size() > mark) { int v = live.back(); live.pop_back(); freev[F->kinds[v] == 'i' ? 0 : F->kinds[v] == 'f' ? 1 : 2].push_back(v); } }
  int nb() { F->blocks.emplace_back(); return (int)F->blocks.size() - 1; }
  bool ended() { auto& b = F->blocks[cur].ins; if (b.empty()) return false; Op o = b.back().op; return o == Op::Br || o == Op::Jmp || o == Op::Ret || o == Op::Dead || (o == Op::Rt && strchr(kRt[b.back().n].flags, 'n')); }
  Ins& em(Op op, int dst, vector<Opnd> a = {}) { if (ended()) cur = nb(); F->blocks[cur].ins.push_back({}); Ins& i = F->blocks[cur].ins.back(); i.op = op; i.dst = dst; i.a = std::move(a); if (i.a.size() > F->max_args) F->max_args = i.a.size(); return i; }
  void jmp(int b) { if (!ended()) em(Op::Jmp, -1).b1 = b; }
  void br(const Opnd& c, int t, int f) { Ins& i = em(Op::Br, -1, {c}); i.b1 = t; i.b2 = f; }
  void at(int b) { cur = b; }
  void mov(int dst, const Opnd& o) { em(Op::Mov, dst, {o}); }
  int pos_id(int ln) {
    Pos p = script_pos(*sc->src, ln, 0); string f = fn->kind == FK::Init ? "<script>" : fn->cls ? fn->cls->name + "." + fn->name : fn->name; string k = p.file + ":" + std::to_string(p.line) + ":" + f;
    auto it = pos_ix.find(k); if (it != pos_ix.end()) return it->second;
    int i = (int)poss.size(); u64 fc = D.cstr(path_base(p.file)), fu = D.cstr(f); poss.push_back({(const char*)fc, (const char*)fu, (u64)p.line}); return pos_ix[k] = i;
  }
  void setpos() { em(Op::SetPos, -1).n = pos_id(line); }
  Opnd rt(RtId id, vector<Opnd> a, char want = 0) {
    const char* s = kRt[id].sig; char r = s[0]; int dst = r == 'v' ? -1 : tmp(r == 'x' ? (want ? want : 'i') : r);
    Ins& i = em(Op::Rt, dst, std::move(a)); i.n = id;
    if (strchr(kRt[id].flags, 's')) setpos();
    return dst >= 0 ? V(dst) : CR(0);
  }
  Opnd un(Op op, char k, const Opnd& a) { int t = tmp(k); em(op, t, {a}); return V(t); }
  Opnd bin(Op op, char k, const Opnd& a, const Opnd& b) { int t = tmp(k); em(op, t, {a, b}); return V(t); }
  Opnd raw_add(const Opnd& a, const Opnd& b) { int t = tmp('i'); em(Op::Add, t, {a, b}).n = 1; return V(t); }
  Opnd cmp(CC c, const Opnd& a, const Opnd& b) { int t = tmp('i'); bool f = kind(a) == 'f'; Ins& i = em(f ? Op::FCmp : Op::Cmp, t, {a, b}); i.cc = c; return V(t); }
  Opnd notb(const Opnd& a) { return cmp(CC::Eq, a, C(0)); }
  Opnd str(const string& s) { return CR(D.str(s)); }
  Opnd cs(const string& s) { return C((i64)D.cstr(s)); }
  Opnd copy(const Opnd& o) { int t = tmp(kind(o)); mov(t, o); return V(t); }

  // ---- conversions ----
  Opnd conv(const Opnd& o, Type* from, Type* to) {
    from = resolve(from); to = resolve(to);
    if (from == to) return o;
    char rf = rep(from), rt_ = rep(to);
    if (to->k == TK::Opt && from->k != TK::Opt) {
      if (from->k == TK::None) return rt_ == 'i' ? C(0) : CR(0);
      Type* in = resolve(to->a[0]);
      if ((in->k == TK::Int || in->k == TK::Float || in->k == TK::Bool) && !TARO_FAULT("lower.no_box")) return rt(RT_taro_box, {o});
      return o;
    }
    if (from->k == TK::Opt && to->k != TK::Opt) {
      if (to->k == TK::None) return CR(0);
      Type* in = resolve(from->a[0]);
      if (in->k == TK::Int || in->k == TK::Float || in->k == TK::Bool) return rt(RT_taro_unbox, {o}, rt_);
      return o;
    }
    if (from->k == TK::Int && to->k == TK::Float) return un(Op::I2F, 'f', o);
    if (rf != rt_) { if (to->k == TK::None) return CR(0); return rt_ == 'i' ? C(0) : rt_ == 'f' ? CF(0) : CR(0); }
    return o;
  }
  Opnd exto(Expr* e, Type* to) { Opnd o = ex(e); return conv(o, I(e).t, to); }
  Opnd flt(Expr* e) { return exto(e, tFloat); }

  // ---- conditions ----
  Opnd truth(const Opnd& o, Type* t) {
    t = resolve(t);
    switch (t->k) {
      case TK::Bool: return o;
      case TK::Int: return cmp(CC::Ne, o, C(0));
      case TK::Float: return cmp(CC::Ne, o, CF(0));
      case TK::None: return C(0);
      default: return rt(RT_taro_truth, {o, C((i64)td(t))});
    }
  }
  void cond(Expr* e, int bt, int bf) {
    if (e->k == EK::UnaryOp && e->s == "Not") { cond(e->a[0], bf, bt); return; }
    if (e->k == EK::BoolOp) {
      bool isand = e->s == "And";
      for (size_t i = 0; i < e->a.size(); i++) { if (i + 1 == e->a.size()) { cond(e->a[i], bt, bf); return; } int nx = nb(); if (isand) cond(e->a[i], nx, bf); else cond(e->a[i], bt, nx); at(nx); }
    }
    Opnd o = ex(e); Opnd c = truth(o, I(e).t); br(c, bt, bf);
  }
  Opnd cond_val(Expr* e) { int r = tmp('i'), t = nb(), f = nb(), end = nb(); cond(e, t, f); at(t); mov(r, C(1)); jmp(end); at(f); mov(r, C(0)); jmp(end); at(end); return V(r); }

  // ---- equality and order ----
  Opnd eq(const Opnd& a, Type* ta, const Opnd& b, Type* tb, bool ident = false) {
    ta = resolve(ta); tb = resolve(tb);
    if (ta->k == TK::None || tb->k == TK::None) {
      Type* o = ta->k == TK::None ? tb : ta; const Opnd& v = ta->k == TK::None ? b : a;
      if (o->k == TK::None) return C(1);
      if (o->k != TK::Opt) return C(0);
      return cmp(CC::Eq, v, rep(o) == 'i' ? C(0) : CR(0));
    }
    Type *sa = strip(ta), *sb = strip(tb);
    if (ta->k == TK::Opt || tb->k == TK::Opt) {
      if (sa->k == TK::Obj) return cmp(CC::Eq, a, b);
      Type* j = sa->k == TK::Class && sb->k == TK::Class && sa->cls != sb->cls ? (sa->cls->derives(sb->cls) ? sb : sa) : sa;
      Type* ot = opt(j); Opnd x = conv(a, ta, ta->k == TK::Opt ? ta : opt(sa)), y = conv(b, tb, tb->k == TK::Opt ? tb : opt(sb));
      return rt(ident ? RT_taro_eq_id : RT_taro_eq, {x, y, C((i64)td(ot))});
    }
    if (sa->k == TK::Int && sb->k == TK::Float) return cmp(CC::Eq, rt(RT_taro_cmp_if, {a, b}), C(0));
    if (sa->k == TK::Float && sb->k == TK::Int) return cmp(CC::Eq, rt(RT_taro_cmp_if, {b, a}), C(0));
    switch (sa->k) {
      case TK::Int: case TK::Bool: case TK::Obj: case TK::Float: return cmp(CC::Eq, a, b);
      case TK::Str: return rt(RT_taro_str_eq, {a, b});
      default: return rt(ident ? RT_taro_eq_id : RT_taro_eq, {a, b, C((i64)td(sa))});
    }
  }
  Opnd compare(const string& op, Expr* le, const Opnd& a, Expr* re, const Opnd& b) {
    Type *ta = resolve(I(le).t), *tb = resolve(I(re).t);
    if (op == "Eq") return eq(a, ta, b, tb);
    if (op == "NotEq") return notb(eq(a, ta, b, tb));
    if (op == "Is" || op == "IsNot") {
      Opnd r;
      if (ta->k == TK::None || tb->k == TK::None) r = eq(a, ta, b, tb); else r = cmp(CC::Eq, a, b);
      return op == "Is" ? r : notb(r);
    }
    if (op == "In" || op == "NotIn") { Opnd r = contains(a, ta, b, tb); return op == "In" ? r : notb(r); }
    CC c = op == "Lt" ? CC::Lt : op == "LtE" ? CC::Le : op == "Gt" ? CC::Gt : CC::Ge;
    if (ta->k == TK::Class) { FuncInfo* f = ta->cls->method(op == "Lt" ? "__lt__" : op == "LtE" ? "__le__" : op == "Gt" ? "__gt__" : "__ge__"); return call_method(f, ta->cls, a, {conv(b, tb, f->sig->params[0])}); }
    if (ta->k == TK::Int && tb->k == TK::Int) return cmp(c, a, b);
    if (ta->k == TK::Float && tb->k == TK::Float) return cmp(c, a, b);
    Opnd o;
    if (ta->k == TK::Int && tb->k == TK::Float) o = rt(RT_taro_cmp_if, {a, b});
    else if (ta->k == TK::Float && tb->k == TK::Int) { Opnd q = rt(RT_taro_cmp_if, {b, a}); // reversed: swap direction, keep 2 = unordered
      int r = tmp('i'), u = nb(), n = nb(), e = nb(); br(cmp(CC::Eq, q, C(2)), u, n); at(u); mov(r, C(2)); jmp(e); at(n); mov(r, un(Op::Neg, 'i', q)); jmp(e); at(e); o = V(r); }
    else o = rt(RT_taro_order, {a, b, C((i64)td(ta))});
    Opnd ok = cmp(CC::Ne, o, C(2)), r = cmp(c, o, C(0)); return bin(Op::And, 'i', ok, r);
  }
  Opnd contains(const Opnd& a, Type* ta, const Opnd& b, Type* tb) {
    switch (tb->k) {
      case TK::Str: return rt(RT_taro_str_in, {a, b});
      case TK::Dict: return cmp(CC::Ge, rt(RT_taro_dict_find, {b, a}), C(0));
      case TK::List: { Type* el = resolve(tb->a[0]); if (el->k == TK::Class && ta->k == TK::Class) return rt(RT_taro_list_contains, {b, a, C((i64)td(el))}); return rt(RT_taro_list_contains, {b, conv(a, ta, el), C((i64)td(el))}); }
      case TK::Tuple: {
        int r = tmp('i'), done = nb(); mov(r, C(0));
        for (size_t i = 0; i < tb->a.size(); i++) { Type* et = resolve(tb->a[i]); int t = tmp(rep(et)); em(Op::TupGet, t, {b}).n = (i64)i; Opnd q = eq(V(t), et, a, ta, true); int hit = nb(), nx = nb(); br(q, hit, nx); at(hit); mov(r, C(1)); jmp(done); at(nx); }
        jmp(done); at(done); return V(r);
      }
      case TK::Class: { FuncInfo* f = tb->cls->method("__contains__"); return call_method(f, tb->cls, b, {conv(a, ta, f->sig->params[0])}); }
      default: return C(0);
    }
  }
  // ---- calls ----
  bool overridden(FuncInfo* f, ClassInfo* c) { if (c->method(f->name) != f) return true; for (auto* s : c->subs) if (overridden(f, s)) return true; return false; }
  Opnd call_fn(FuncInfo* f, vector<Opnd> a) { char k = rep(f->sig->ret); int t = tmp(k); em(Op::Call, t, std::move(a)).n = fn_ix[f]; setpos(); return V(t); }
  Opnd call_method(FuncInfo* f, ClassInfo* c, const Opnd& self, vector<Opnd> a) {
    a.insert(a.begin(), self);
    if (!overridden(f, c) || TARO_FAULT("lower.no_virtual")) return call_fn(f, std::move(a));
    char k = rep(f->sig->ret); int t = tmp(k); em(Op::CallV, t, std::move(a)).n = f->vslot; setpos(); return V(t);
  }
  // Evaluate arguments in source order, return them in parameter order.
  vector<Opnd> user_args(Expr* e, FuncInfo* f) {
    std::map<Expr*, Opnd> got; if (TARO_FAULT("lower.arg_order")) for (size_t i = e->a.size(); i-- > 1;) got[e->a[i]] = ex(e->a[i]);
    else for (size_t i = 1; i < e->a.size(); i++) got[e->a[i]] = ex(e->a[i]);
    for (auto& k : e->kw) got[k.value] = ex(k.value);
    vector<Opnd> o; auto& as = I(e).args;
    for (size_t i = 0; i < as.size(); i++) { auto it = got.find(as[i]); Opnd v = it != got.end() ? it->second : ex(as[i]); o.push_back(conv(v, I(as[i]).t, f->sig->params[i])); }
    return o;
  }
  vector<Opnd> msg_args(Expr* e, size_t from, MsgSig* m) { vector<Opnd> v; for (size_t i = from; i < e->a.size(); i++) v.push_back(ex(e->a[i])); for (size_t i = 0; i < v.size(); i++) v[i] = conv(v[i], I(e->a[from + i]).t, m->sig.params[i]); return v; }
  void chk_none(const Opnd& o, Type* t, int code, const string& name = "") { t = resolve(t); if (t->k == TK::Opt || t->k == TK::None) rt(RT_taro_chk_none, {o, C(code), cs(name)}); }
  Opnd self_val() { return V(lv.at(&fn->locals.front())); }
  Opnd new_obj(ClassInfo* c) {
    Opnd o = rt(RT_taro_new, {C((i64)cds.at(c))}); vector<ClassInfo*> chain; for (ClassInfo* k = c; k; k = k->base) chain.insert(chain.begin(), k);
    for (auto* k : chain) for (auto* f : k->fields) if (f->def) { Opnd v = exto(f->def, f->cell); em(Op::SetField, -1, {o, v}).n = c->field_index(f->name); }
    return o;
  }
  Opnd load_var(VarInfo* v) { int t = tmp(rep(v->cell)); Ins& i = em(Op::LoadVar, t); i.n = (i64)var_slot.at(v); i.n2 = (i64)D.cstr(v->name); return V(t); }
  void store_var(VarInfo* v, const Opnd& o) { em(Op::StoreVar, -1, {o}).n = (i64)var_slot.at(v); }
  Opnd local(LocalVar* l) { auto it = lv.find(l); if (it == lv.end()) { int v = perm(rep(l->cell)); lv[l] = v; return V(v); } return V(it->second); }

  // ---- iteration ----
  struct Yield { Opnd v; Type* t = nullptr; vector<Yield> parts; };
  struct It { char k; vector<Opnd> r; Type* el = nullptr; vector<It> sub; int what = 0; };
  struct Pre { bool ready = false; It it; Opnd v; Type* t = nullptr; };
  Opnd keep(const Opnd& o) { return copy(o); }
  Pre pre(Expr* e) {
    Pre p; ExprInfo& x = I(e); p.t = resolve(x.t);
    if (p.t->k != TK::Iter) { p.v = keep(ex(e)); return p; }
    p.ready = true; It& it = p.it;
    if (x.ck == CK::TypeMethod) {          // d.keys() / values() / items()
      Expr* b = e->a[0]->a[0]; Opnd dv = ex(b); Type* bt = resolve(I(b).t); chk_none(dv, bt, 0, e->a[0]->s); it = dict_it(keep(dv), strip(bt), e->a[0]->s == "keys" ? 0 : e->a[0]->s == "values" ? 1 : 2); return p;
    }
    const string& n = e->a[0]->s;
    if (n == "range") { vector<Opnd> a; for (size_t i = 1; i < e->a.size(); i++) a.push_back(ex(e->a[i])); it = range_it(a.size() > 1 ? a[0] : C(0), a.size() > 1 ? a[1] : a[0], a.size() > 2 ? a[2] : C(1), false); return p; }
    if (n == "reversed") {
      Expr* q = e->a[1]; Type* qt = resolve(I(q).t);
      if (qt->k == TK::Iter) { vector<Opnd> a; for (size_t i = 1; i < q->a.size(); i++) a.push_back(ex(q->a[i])); it = range_it(a.size() > 1 ? a[0] : C(0), a.size() > 1 ? a[1] : a[0], a.size() > 2 ? a[2] : C(1), true); return p; }
      Opnd v = ex(q); chk_none(v, qt, 7);
      if (strip(qt)->k == TK::Str) { it = fin_val(rt(RT_taro_str_rev, {v}), tStr); return p; }
      it.k = 'R'; it.el = resolve(strip(qt)->a[0]); Opnd lst = keep(v); int ix = tmp('i'); mov(ix, raw_add(rt(RT_taro_list_len, {lst}), C(-1))); it.r = {lst, V(ix)}; return p;
    }
    if (n == "enumerate") {
      auto& as = x.args; Pre q = pre(as[0]); Opnd st = as.size() > 1 ? ex(as[1]) : C(0); int c = tmp('i'); mov(c, st); c_unused = c;
      it.k = 'E'; it.sub.push_back(fin(q)); it.r = {V(c)}; it.el = resolve(x.t->a[0]); return p;
    }
    if (n == "zip") { Pre a = pre(e->a[1]), b = pre(e->a[2]); it.k = 'Z'; it.sub.push_back(fin(a)); it.sub.push_back(fin(b)); it.el = resolve(x.t->a[0]); return p; }
    return p;
  }
  int c_unused = 0;
  It fin(Pre& p) { return p.ready ? p.it : fin_val(p.v, p.t); }
  It iter(Expr* e) { Pre p = pre(e); return fin(p); }
  It dict_it(const Opnd& dv, Type* dt, int what) {
    It it; it.k = 'D'; it.what = what; Opnd l = rt(RT_taro_dict_len, {dv}), v = rt(RT_taro_dict_ver, {dv}); int pos = tmp('i'); mov(pos, C(0)); it.r = {dv, V(pos), l, v}; it.el = dt; return it;
  }
  It range_it(const Opnd& b, const Opnd& e, const Opnd& s, bool rev) {
    It it; it.k = 'N'; it.el = tInt; Opnd st = keep(s); Opnd n = keep(rt(RT_taro_range_count, {b, e, st})); int c = tmp('i');
    if (!rev) { mov(c, raw_sub(b, st)); it.r = {V(c), n, st}; }
    else { Opnd last = raw_add(b, raw_mul(raw_add(n, C(-1)), st)); Opnd ns = raw_sub(C(0), st); mov(c, raw_sub(last, ns)); it.r = {V(c), n, keep(ns)}; }
    return it;
  }
  Opnd raw_sub(const Opnd& a, const Opnd& b) { int t = tmp('i'); em(Op::Sub, t, {a, b}).n = 1; return V(t); }
  Opnd raw_mul(const Opnd& a, const Opnd& b) { int t = tmp('i'); em(Op::Mul, t, {a, b}).n = 1; return V(t); }
  It fin_val(const Opnd& v, Type* t) {
    t = resolve(t); It it; chk_none(v, t, 5); t = strip(t);
    switch (t->k) {
      case TK::Str: { it.k = 'S'; it.el = tStr; int o = tmp('i'); mov(o, C(0)); it.r = {keep(v), V(o)}; break; }
      case TK::Dict: return dict_it(keep(v), t, 0);
      case TK::Tuple: {
        Type* el = resolve(t->a[0]); Opnd l = rt(RT_taro_list_new, {C((i64)list_td(el)), C((i64)t->a.size())});
        for (size_t i = 0; i < t->a.size(); i++) { int q = tmp(rep(el)); em(Op::TupGet, q, {v}).n = (i64)i; rt(RT_taro_list_push, {l, V(q)}); }
        int ix = tmp('i'); mov(ix, C(0)); it.k = 'L'; it.el = el; it.r = {l, V(ix)}; break;
      }
      default: { it.k = 'L'; it.el = resolve(t->a[0]); int ix = tmp('i'); mov(ix, C(0)); it.r = {keep(v), V(ix)}; break; }
    }
    return it;
  }
  Yield next(It& it, int done) {
    Yield y; int go = nb();
    switch (it.k) {
      case 'N': { br(cmp(CC::Gt, it.r[1], C(0)), go, done); at(go); mov(it.r[1].v, raw_add(it.r[1], C(-1))); mov(it.r[0].v, raw_add(it.r[0], it.r[2])); y.v = copy(it.r[0]); y.t = tInt; break; }
      case 'L': { br(cmp(CC::Lt, it.r[1], rt(RT_taro_list_len, {it.r[0]})), go, done); at(go); y.v = rt(RT_taro_list_raw, {it.r[0], it.r[1]}, rep(it.el)); mov(it.r[1].v, raw_add(it.r[1], C(1))); y.t = it.el; break; }
      case 'R': { int chk = nb(), out = nb(); br(cmp(CC::Ge, it.r[1], C(0)), chk, out); at(chk); br(cmp(CC::Lt, it.r[1], rt(RT_taro_list_len, {it.r[0]})), go, out); at(out); mov(it.r[1].v, C(-1)); jmp(done); at(go); y.v = rt(RT_taro_list_raw, {it.r[0], it.r[1]}, rep(it.el)); mov(it.r[1].v, raw_add(it.r[1], C(-1))); y.t = it.el; break; }
      case 'S': { Opnd s = rt(RT_taro_str_at, {it.r[0], it.r[1]}); br(cmp(CC::Ne, s, CR(0)), go, done); at(go); mov(it.r[1].v, rt(RT_taro_str_step, {it.r[0], it.r[1]})); y.v = s; y.t = tStr; break; }
      case 'D': {
        Opnd p = rt(RT_taro_dict_next, {it.r[0], it.r[1], it.r[2], it.r[3]}); br(cmp(CC::Ge, p, C(0)), go, done); at(go); mov(it.r[1].v, raw_add(p, C(1)));
        Yield k, v; k.t = resolve(it.el->a[0]); v.t = resolve(it.el->a[1]);
        if (it.what != 1) k.v = rt(RT_taro_dict_key, {it.r[0], p}, rep(k.t));
        if (it.what != 0) v.v = rt(RT_taro_dict_val, {it.r[0], p}, rep(v.t));
        if (it.what == 0) y = k; else if (it.what == 1) y = v; else { y.parts = {k, v}; y.t = mk(TK::Tuple, {it.el->a[0], it.el->a[1]}); }
        break;
      }
      case 'E': { Yield s = next(it.sub[0], done); Yield c; c.v = copy(it.r[0]); c.t = tInt; mov(it.r[0].v, raw_add(it.r[0], C(1))); y.parts = {c, s}; y.t = it.el; jmp(go); at(go); break; }
      case 'Z': { Yield a = next(it.sub[0], done), b = next(it.sub[1], done); y.parts = {a, b}; y.t = it.el; jmp(go); at(go); break; }
    }
    return y;
  }
  Opnd value(const Yield& y) {
    if (y.parts.empty()) return y.v;
    Type* t = resolve(y.t); Opnd o = rt(RT_taro_tuple_new, {C((i64)td(t))});
    for (size_t i = 0; i < y.parts.size(); i++) { Opnd v = conv(value(y.parts[i]), y.parts[i].t, t->a[i]); em(Op::TupSet, -1, {o, v}).n = (i64)i; }
    return o;
  }
  void assign_yield(Expr* t, const Yield& y) {
    if (t->k == EK::Tuple && !y.parts.empty() && t->a.size() == y.parts.size()) { for (size_t i = 0; i < t->a.size(); i++) assign_yield(t->a[i], y.parts[i]); return; }
    assign(t, value(y), y.t);
  }
  // Collect any iterable into a fresh list with element type el (no budget charge).
  Opnd drain(Expr* e, Type* el, bool charged = true) {
    Type* t = resolve(I(e).t); RtId push = charged ? RT_taro_list_append : RT_taro_list_push;
    if (t->k == TK::List) return rt(RT_taro_list_take, {ex(e), C((i64)list_td(el))});
    It it = iter(e); Opnd l = rt(RT_taro_list_new, {C((i64)list_td(el)), C(0)});
    int h = nb(), done = nb(); jmp(h); at(h); Yield y = next(it, done); rt(push, {l, conv(value(y), y.t, el)}); jmp(h); at(done); return l;
  }
  Type* elem_of(Type* t) { t = strip(t); if (t->k == TK::Str) return tStr; return resolve(t->a[0]); }

  // ---- text ----
  void text_val(Expr* e, const Opnd& v, int mode) { rt(RT_taro_sb_val, {v, C((i64)td(I(e).t)), C(mode)}); }
  u64 spec_addr(const FmtSpec& f) {        // field by field into zeroed memory: padding bytes must not vary
    alignas(FmtSpec) char b[sizeof(FmtSpec)]; memset(b, 0, sizeof b); auto* q = (FmtSpec*)b; q->fill = f.fill; q->align = f.align; q->sign = f.sign; q->type = f.type; q->zero = f.zero; q->alt = f.alt; q->group = f.group; q->width = f.width; q->prec = f.prec;
    return D.blob(string(b, sizeof b));
  }
  Opnd to_text(Expr* e, int mode) { Opnd v = ex(e); if (mode == 0 && resolve(I(e).t)->k == TK::Str) return v; Opnd m = rt(RT_taro_sb_begin, {}); text_val(e, v, mode); return rt(RT_taro_sb_end, {m, C(0)}); }

  // ---- expressions ----
  Opnd ex(Expr* e) {
    ExprInfo& x = I(e);
    switch (e->k) {
      case EK::None_: return CR(0);
      case EK::Bool: return C(e->i);
      case EK::Int: return C(e->i);
      case EK::Float: return CF(e->f);
      case EK::Str: return str(e->s);
      case EK::Name:
        if (x.bind == Bind::Me) return C(World::handle(sc->obj));
        if (x.bind == Bind::Local) return conv(local(x.local), x.decl, x.t);
        if (x.bind == Bind::Var) return conv(load_var(x.var), x.decl, x.t);
        return CR(0);
      case EK::BinOp: { Opnd a = ex(e->a[0]), b = ex(e->a[1]); return arith(e->s, a, I(e->a[0]).t, b, I(e->a[1]).t); }
      case EK::UnaryOp: {
        if (e->s == "Not") return notb(cond_val(e->a[0]));
        Type* t = resolve(I(e->a[0]).t);
        if (e->s == "USub" && e->a[0]->k == EK::Int) return C((i64)(0 - (u64)e->a[0]->i));
        if (e->s == "USub" && e->a[0]->k == EK::Float) return CF(-e->a[0]->f);
        Opnd a = ex(e->a[0]);
        if (e->s == "Invert") return un(Op::Inv, 'i', a);
        if (e->s == "UAdd") return a;
        if (t->k == TK::Class) return call_method(t->cls->method("__neg__"), t->cls, a, {});
        return t->k == TK::Float ? un(Op::FNeg, 'f', a) : un(Op::Neg, 'i', a);
      }
      case EK::BoolOp: {
        if (x.cond) return cond_val(e);
        bool isor = e->s == "Or"; Type* rt_ = resolve(x.t); int r = tmp(rep(rt_)), end = nb();
        for (size_t i = 0; i < e->a.size(); i++) {
          Opnd v = ex(e->a[i]); Type* vt = resolve(I(e->a[i]).t);
          if (I(e->a[i]).cond && e->a[i]->k == EK::BoolOp) vt = tBool;
          if (i + 1 == e->a.size()) { mov(r, conv(v, vt, rt_)); jmp(end); break; }
          v = copy(v); int take = nb(), nx = nb(); Opnd t = truth(v, vt); if (isor) br(t, take, nx); else br(t, nx, take);
          at(take);
          if (isor && vt->k == TK::None) mov(r, rep(rt_) == 'i' ? C(0) : rep(rt_) == 'f' ? CF(0) : CR(0));
          else if (isor && vt->k == TK::Opt && rt_->k != TK::Opt) mov(r, conv(v, vt, rt_));
          else mov(r, conv(v, vt, rt_));
          jmp(end); at(nx);
        }
        at(end); return V(r);
      }
      case EK::Compare: {
        if (e->ops.size() == 1) { Opnd a = ex(e->a[0]), b = ex(e->a[1]); return compare(e->ops[0], e->a[0], a, e->a[1], b); }
        int r = tmp('i'), end = nb(), fail = nb(); Opnd a = ex(e->a[0]);
        for (size_t i = 0; i < e->ops.size(); i++) { Opnd b = ex(e->a[i+1]); Opnd c = compare(e->ops[i], e->a[i], a, e->a[i+1], b); int nx = nb(); br(c, nx, fail); at(nx); a = b; }
        mov(r, C(1)); jmp(end); at(fail); mov(r, C(0)); jmp(end); at(end); return V(r);
      }
      case EK::IfExp: { int r = tmp(rep(x.t)), t = nb(), f = nb(), end = nb(); cond(e->a[0], t, f); at(t); mov(r, exto(e->a[1], x.t)); jmp(end); at(f); mov(r, exto(e->a[2], x.t)); jmp(end); at(end); return V(r); }
      case EK::List: { Type* el = resolve(x.t)->a[0]; vector<Opnd> v; for (auto* a : e->a) v.push_back(exto(a, el)); Opnd l = rt(RT_taro_list_new, {C((i64)td(x.t)), C((i64)v.size())}); for (auto& o : v) rt(RT_taro_list_push, {l, o}); return l; }
      case EK::Tuple: { Type* t = resolve(x.t); vector<Opnd> v; for (size_t i = 0; i < e->a.size(); i++) v.push_back(exto(e->a[i], t->a[i])); Opnd o = rt(RT_taro_tuple_new, {C((i64)td(t))}); for (size_t i = 0; i < v.size(); i++) em(Op::TupSet, -1, {o, v[i]}).n = (i64)i; return o; }
      case EK::Dict: { Type* t = resolve(x.t); vector<Opnd> v; for (size_t i = 0; i < e->a.size(); i++) v.push_back(exto(e->a[i], t->a[i % 2])); Opnd o = rt(RT_taro_dict_new, {C((i64)td(t))}); for (size_t i = 0; i + 1 < v.size(); i += 2) rt(RT_taro_dict_set, {o, v[i], v[i+1]}); return o; }
      case EK::ListComp: case EK::DictComp: {
        Type* t = resolve(x.t); bool lst = e->k == EK::ListComp; Pre first = pre(e->comps[0].iter); It it0 = fin(first);
        Opnd o = lst ? rt(RT_taro_list_new, {C((i64)td(t)), C(0)}) : rt(RT_taro_dict_new, {C((i64)td(t))});
        comp(e, 0, it0, [&] {
          if (lst) { Opnd v = exto(e->a[0], t->a[0]); rt(RT_taro_list_append, {o, v}); }
          else { Opnd k = exto(e->a[0], t->a[0]), v = exto(e->a[1], t->a[1]); rt(RT_taro_dict_set, {o, k, v}); }
        });
        return o;
      }
      case EK::JoinedStr: {
        Opnd m = rt(RT_taro_sb_begin, {});
        for (auto* p : e->a) {
          if (p->k == EK::Str) { rt(RT_taro_sb_str, {str(p->s)}); continue; }
          Opnd v = ex(p->a[0]); bool sp = p->has_spec && !p->spec.empty(); FmtSpec f; if (sp) parse_spec(p->spec, &f); Type* t = resolve(I(p->a[0]).t);
          if (!sp) text_val(p->a[0], v, p->s == "r");
          else if (!p->s.empty()) { Opnd m2 = rt(RT_taro_sb_begin, {}); text_val(p->a[0], v, p->s == "r"); rt(RT_taro_sb_pad, {m2, C((i64)spec_addr(f))}); }
          else rt(RT_taro_sb_fmt, {v, C((i64)spec_addr(f)), C(t->k == TK::Int ? 'i' : t->k == TK::Float ? 'f' : 's')});
        }
        return rt(RT_taro_sb_end, {m, C(1)});
      }
      case EK::Attribute: {
        if (x.bind == Bind::MathConst) { static const std::map<string, double> c = {{"pi", 3.141592653589793}, {"e", 2.718281828459045}, {"tau", 6.283185307179586}, {"inf", __builtin_inf()}, {"nan", __builtin_nan("")}}; return CF(c.at(e->s)); }
        Opnd b = ex(e->a[0]); return get_attr(e, b);
      }
      case EK::Subscript: { Opnd b = ex(e->a[0]); if (e->a[1]->k == EK::Slice) return slice(b, e); Opnd i = ex(e->a[1]); return get_item(e, b, i); }
      case EK::Call: return call(e);
      default: return CR(0);
    }
  }
  void comp(Expr* e, size_t k, It it, const std::function<void()>& body) {
    Comp& c = e->comps[k]; int h = nb(), skip = nb(), done = nb(); jmp(h); at(h);
    Yield y = next(it, done); assign_yield(c.target, y);
    for (auto* q : c.ifs) { int ok = nb(); cond(q, ok, skip); at(ok); }
    if (k + 1 < e->comps.size()) { It in = iter(e->comps[k + 1].iter); comp(e, k + 1, in, body); } else body();
    jmp(skip); at(skip); rt(RT_taro_backedge, {}); jmp(h); at(done);
  }
  Opnd arith(const string& op, const Opnd& a, Type* ta, const Opnd& b, Type* tb) {
    ta = resolve(ta); tb = resolve(tb);
    if (ta->k == TK::Class) {
      static const std::map<string, const char*> dn = {{"Add","__add__"},{"Sub","__sub__"},{"Mult","__mul__"},{"Div","__truediv__"},{"FloorDiv","__floordiv__"},{"Mod","__mod__"}};
      FuncInfo* f = ta->cls->method(dn.at(op)); return call_method(f, ta->cls, a, {conv(b, tb, f->sig->params[0])});
    }
    if (ta->k == TK::Int && tb->k == TK::Int) {
      if (op == "Add") return bin(Op::Add, 'i', a, b);
      if (op == "Sub") return TARO_FAULT("lower.sub_swap") ? bin(Op::Sub, 'i', b, a) : bin(Op::Sub, 'i', a, b);
      if (op == "Mult") return bin(Op::Mul, 'i', a, b);
      if (op == "Div") return rt(RT_taro_idiv, {a, b});
      if (op == "FloorDiv") return rt(RT_taro_ifloor, {a, b});
      if (op == "Mod") return rt(RT_taro_imod, {a, b});
      if (op == "Pow") return rt(RT_taro_ipow, {a, b});
      if (op == "BitOr") return bin(Op::Or, 'i', a, b);
      if (op == "BitAnd") return bin(Op::And, 'i', a, b);
      if (op == "BitXor") return bin(Op::Xor, 'i', a, b);
      return rt(op == "LShift" ? RT_taro_shl : RT_taro_shr, {a, b});
    }
    if ((ta->k == TK::Int || ta->k == TK::Float) && (tb->k == TK::Int || tb->k == TK::Float)) {
      Opnd x = conv(a, ta, tFloat), y = conv(b, tb, tFloat);
      if (op == "Add") return bin(Op::FAdd, 'f', x, y);
      if (op == "Sub") return bin(Op::FSub, 'f', x, y);
      if (op == "Mult") return bin(Op::FMul, 'f', x, y);
      return rt(op == "Div" ? RT_taro_fdiv : op == "FloorDiv" ? RT_taro_ffloor : op == "Mod" ? RT_taro_fmod : RT_taro_fpow, {x, y});
    }
    if (op == "Add") return ta->k == TK::Str ? rt(RT_taro_concat, {a, b}) : rt(RT_taro_list_concat, {a, b});
    bool swap = ta->k == TK::Int; const Opnd &s = swap ? b : a, &n = swap ? a : b; Type* st = swap ? tb : ta;
    return st->k == TK::Str ? rt(RT_taro_repeat, {s, n}) : rt(RT_taro_list_repeat, {s, n});
  }
  Opnd get_attr(Expr* e, const Opnd& b) {
    ExprInfo& x = I(e); Type* bt = resolve(I(e->a[0]).t); chk_none(b, bt, 0, e->s);
    if (x.prop >= 0) {
      Opnd p = C(x.prop);
      switch (kProps[x.prop].type) { case 'S': return rt(RT_taro_get_s, {b, p}); case 'R': return rt(RT_taro_get_rect, {b}); default: return rt(RT_taro_get_i, {b, p}); }
    }
    if (bt->k == TK::None) return CR(0);
    int t = tmp(rep(x.decl)); Ins& i = em(Op::GetField, t, {b}); i.n = x.field; i.n2 = (i64)D.cstr(e->s); return conv(V(t), x.decl, x.t);
  }
  Opnd get_item(Expr* e, const Opnd& b, const Opnd& i) {
    Type* bt = resolve(I(e->a[0]).t); chk_none(b, bt, 2); Type* t = strip(bt); ExprInfo& x = I(e);
    switch (t->k) {
      case TK::Str: return rt(RT_taro_str_get, {b, i});
      case TK::List: return rt(RT_taro_list_get, {b, i}, rep(t->a[0]));
      case TK::Dict: return rt(RT_taro_dict_get, {b, i}, rep(t->a[1]));
      case TK::Tuple: { int q = tmp(rep(t->a[x.field])); em(Op::TupGet, q, {b}).n = x.field; return V(q); }
      case TK::Class: { FuncInfo* f = t->cls->method("__getitem__"); return call_method(f, t->cls, b, {conv(i, I(e->a[1]).t, f->sig->params[0])}); }
      default: return CR(0);
    }
  }
  Opnd slice(const Opnd& b, Expr* e) {
    Expr* s = e->a[1]; int flags = 0; Opnd v[3] = {C(0), C(0), C(1)};
    for (int i = 0; i < 3; i++) if (s->a[i]) { v[i] = ex(s->a[i]); flags |= 1 << i; }
    Type* bt = resolve(I(e->a[0]).t); chk_none(b, bt, 2);
    return rt(strip(bt)->k == TK::Str ? RT_taro_str_slice : RT_taro_list_slice, {b, v[0], v[1], v[2], C(flags)});
  }
  Opnd call(Expr* e) {
    ExprInfo& x = I(e); Expr* c = e->a[0];
    switch (x.ck) {
      case CK::Private: { vector<Opnd> a = user_args(e, x.fn); return call_fn(x.fn, a); }
      case CK::Message: {
        vector<Opnd> a = msg_args(e, 1, x.msg); FuncInfo* f = S.static_handler(sc, x.msg); int t = tmp(rep(x.msg->sig.ret));
        if (f) { Ins& i = em(Op::CallDirect, t, a); i.n = fn_ix[f]; i.n2 = sc->obj; i.n3 = x.msg->id; i.n4 = f->script->obj; F->direct_ctx = true; }
        else { Ins& i = em(Op::CallMsg, t, a); i.n = x.msg->id; i.n2 = sc->obj; }
        setpos(); return V(t);
      }
      case CK::Send: {
        Opnd o = ex(e->a[1]); vector<Opnd> a = msg_args(e, 3, x.msg); a.insert(a.begin(), o); int t = tmp(rep(x.msg->sig.ret));
        Ins& i = em(Op::CallMsg, t, a); i.n = x.msg->id; i.n2 = -1; setpos(); return V(t);
      }
      case CK::New: {
        if (x.fn) { vector<Opnd> a = user_args(e, x.fn); Opnd o = new_obj(x.cls); a.insert(a.begin(), o); call_fn(x.fn, a); return o; }
        Opnd m = CR(0); for (auto* q : x.args) m = ex(q);
        Opnd o = new_obj(x.cls); if (!x.args.empty()) rt(RT_taro_exc_set, {o, m}); return o;
      }
      case CK::SuperMethod: {
        if (!x.fn) { Opnd m = CR(0); for (auto* q : x.args) m = ex(q); if (x.cls->is_exc) rt(RT_taro_exc_set, {self_val(), m}); return CR(0); }
        vector<Opnd> a = user_args(e, x.fn); a.insert(a.begin(), self_val()); return call_fn(x.fn, a);
      }
      case CK::Method: { Opnd o = ex(c->a[0]); chk_none(o, I(c->a[0]).t, 0, c->s); vector<Opnd> a = user_args(e, x.fn); return call_method(x.fn, x.cls, o, a); }
      case CK::TypeMethod: {
        Opnd o = ex(c->a[0]); Type* t = resolve(I(c->a[0]).t); chk_none(o, t, 0, c->s); t = strip(t);
        if (t->k == TK::Str) return str_method(e, o, c->s);
        if (t->k == TK::List) return list_method(e, o, c->s, t);
        return dict_method(e, o, c->s, t);
      }
      case CK::ObjMethod: {
        Opnd o = ex(c->a[0]); Type* t = resolve(I(c->a[0]).t); chk_none(o, t, 0, c->s); const string& n = c->s;
        if (n.compare(0, 6, "paint_") == 0) return paint(e, o, n);
        Opnd a = ex(e->a[1]);
        if (n == "field" || n == "button") return rt(RT_taro_find_part_on, {o, C(n == "field" ? K_FIELD : K_BUTTON), a});
        if (n == "card") return rt(RT_taro_find_card, {o, a});
        if (n == "card_at") return rt(RT_taro_card_at, {o, a});
        return rt(RT_taro_find_bg, {o, a});
      }
      case CK::MathFn: return math(e, c->s);
      case CK::Builtin: return builtin(e, c->s);
      default: return CR(0);
    }
  }
  Opnd paint(Expr* e, const Opnd& o, const string& n) {
    vector<Opnd> a; for (size_t i = 1; i < e->a.size(); i++) a.push_back(ex(e->a[i]));
    if (n == "paint_pixel") return rt(RT_taro_paint_pixel, {o, a[0], a[1]});
    const PaintSig* p = paint_sig(n); vector<Opnd> nums; Opnd color = str(p->op == PAINT_TEXT ? "black" : ""), text = str(""), font = str("sans"); int ns = 0; Opnd l = rt(RT_taro_list_new, {C((i64)list_td(tInt)), C(8)});
    for (size_t i = 0; i < a.size(); i++) switch (p->args[i]) {
      case 'i': nums.push_back(a[i]); break;
      case 's': if (p->op == PAINT_TEXT) { if (ns == 0) text = a[i]; else if (ns == 1) color = a[i]; else font = a[i]; ns++; } else if (p->op == PAINT_IMAGE) text = a[i]; else color = a[i]; break;
      default: { Type* pt = resolve(resolve(I(e->a[i + 1]).t)->a[0]); rt(RT_taro_flat_points, {l, a[i], C(pt->k == TK::Tuple && resolve(pt->a[0])->k == TK::Float)}); }
    }
    size_t full = 0; for (const char* q = p->args; *q; q++) if (*q == 'i') full++;
    while (nums.size() < full) nums.push_back(C(p->op == PAINT_LINE ? 1 : p->op == PAINT_TEXT ? 16 : 0));
    for (auto& v : nums) rt(RT_taro_list_push, {l, v});
    rt(RT_taro_paint, {o, C(p->op), l, color, text, font}); return CR(0);
  }
  static int idx(const char* list, const string& n) { int i = 0; const char* p = list; while (*p) { const char* q = strchr(p, ' '); size_t l = q ? (size_t)(q - p) : strlen(p); if (n.size() == l && !n.compare(0, l, p, l)) return i; i++; p += l; if (*p) p++; } return -1; }
  Opnd math(Expr* e, const string& n) {
    int k = idx("floor ceil trunc", n);
    if (k >= 0) { if (resolve(I(e->a[1]).t)->k == TK::Int) return ex(e->a[1]); return rt(RT_taro_math_int, {C(k), ex(e->a[1])}); }
    if (n == "isnan" || n == "isinf") return rt(RT_taro_math_bool, {C(n == "isinf"), flt(e->a[1])});
    if (e->a.size() == 3) { Opnd a = flt(e->a[1]), b = flt(e->a[2]); return rt(RT_taro_math2, {C(idx("atan2 log fmod pow", n)), a, b}); }
    return rt(RT_taro_math1, {C(idx("sqrt sin cos tan asin acos atan exp log log2 log10 fabs degrees radians", n)), flt(e->a[1])});
  }
  Opnd str_method(Expr* e, const Opnd& s, const string& n) {
    vector<Opnd> a; 
    if (n == "join") { Type* el = elem_of(I(e->a[1]).t); Opnd l = drain(e->a[1], el); return rt(RT_taro_join, {s, l}); }
    for (size_t i = 1; i < e->a.size(); i++) a.push_back(ex(e->a[i]));
    int k;
    if ((k = idx("upper lower swapcase title capitalize", n)) >= 0) return rt(RT_taro_str_case, {s, C(k)});
    if ((k = idx("isdigit isalpha isalnum isspace isupper islower", n)) >= 0) return rt(RT_taro_str_pred, {s, C(k)});
    if ((k = idx("strip lstrip rstrip", n)) >= 0) return rt(RT_taro_strip, {s, a.empty() ? CR(0) : a[0], C(k)});
    if (n == "split") return rt(RT_taro_split, {s, a.empty() ? CR(0) : a[0], a.size() > 1 ? a[1] : C(-1)});
    if (n == "splitlines") return rt(RT_taro_splitlines, {s});
    if (n == "replace") return rt(RT_taro_replace, {s, a[0], a[1]});
    if ((k = idx("find rfind index count", n)) >= 0) return rt(RT_taro_str_find, {s, a[0], C(k)});
    if ((k = idx("startswith endswith", n)) >= 0) return rt(RT_taro_str_affix, {s, a[0], C(k)});
    if ((k = idx("removeprefix removesuffix", n)) >= 0) return rt(RT_taro_remove_affix, {s, a[0], C(k)});
    if (n == "zfill") return rt(RT_taro_zfill, {s, a[0]});
    return rt(RT_taro_just, {s, a[0], a.size() > 1 ? a[1] : CR(0), C(idx("ljust rjust center", n))});
  }
  Opnd list_method(Expr* e, const Opnd& l, const string& n, Type* t) {
    Type* el = resolve(t->a[0]); auto A = [&](size_t i) { return e->a[i + 1]; };
    auto needle = [&]() -> Opnd { Opnd v = ex(A(0)); Type* vt = resolve(I(A(0)).t); if (vt->k == TK::Class && el->k == TK::Class) return v; return conv(v, vt, el); };
    if (n == "append") { rt(RT_taro_list_append, {l, exto(A(0), el)}); return CR(0); }
    if (n == "extend") {
      Type* st = resolve(I(A(0)).t);
      if (st->k == TK::List) { rt(RT_taro_list_extend, {l, ex(A(0))}); return CR(0); }
      if (st->k == TK::Tuple) { Opnd q = drain(A(0), el, false); rt(RT_taro_list_extend, {l, q}); return CR(0); }
      It it = iter(A(0)); int h = nb(), done = nb(); jmp(h); at(h); Yield y = next(it, done); rt(RT_taro_list_append, {l, conv(value(y), y.t, el)}); jmp(h); at(done); return CR(0);
    }
    if (n == "insert") { Opnd i = ex(A(0)), v = exto(A(1), el); rt(RT_taro_list_insert, {l, i, v}); return CR(0); }
    if (n == "pop") return e->a.size() > 1 ? rt(RT_taro_list_pop, {l, ex(A(0)), C(1)}, rep(el)) : rt(RT_taro_list_pop, {l, C(0), C(0)}, rep(el));
    if (n == "remove") { rt(RT_taro_list_remove, {l, needle(), C((i64)td(el))}); return CR(0); }
    if (n == "index") return rt(RT_taro_list_index, {l, needle(), C((i64)td(el))});
    if (n == "count") return rt(RT_taro_list_count, {l, needle(), C((i64)td(el))});
    if (n == "reverse") { rt(RT_taro_list_reverse, {l}); return CR(0); }
    if (n == "clear") { rt(RT_taro_list_clear, {l}); return CR(0); }
    if (n == "copy") return rt(RT_taro_list_copy, {l, C((i64)td(t))});
    Opnd rev = e->kw.empty() ? C(0) : ex(e->kw[0].value); rt(RT_taro_list_sort, {l, rev}); return CR(0);
  }
  Opnd dict_method(Expr* e, const Opnd& dd, const string& n, Type* t) {
    Type *K = resolve(t->a[0]), *Vt = resolve(t->a[1]); auto A = [&](size_t i) { return e->a[i + 1]; };
    if (n == "get") {
      Opnd k = exto(A(0), K); Type* rt_ = resolve(I(e).t); Opnd def = e->a.size() > 2 ? copy(exto(A(1), rt_)) : conv(CR(0), tNone, rt_);
      int r = tmp(rep(rt_)); Opnd p = rt(RT_taro_dict_find, {dd, k}); int hit = nb(), miss = nb(), end = nb(); br(cmp(CC::Ge, p, C(0)), hit, miss);
      at(hit); mov(r, conv(rt(RT_taro_dict_val, {dd, p}, rep(Vt)), Vt, rt_)); jmp(end); at(miss); mov(r, def); jmp(end); at(end); return V(r);
    }
    if (n == "pop") { Opnd k = exto(A(0), K); if (e->a.size() > 2) { Opnd v = exto(A(1), Vt); return rt(RT_taro_dict_pop, {dd, k, C(1), v}, rep(Vt)); } return rt(RT_taro_dict_pop, {dd, k, C(0), C(0)}, rep(Vt)); }
    if (n == "setdefault") { Opnd k = exto(A(0), K), v = exto(A(1), Vt); return rt(RT_taro_dict_setdefault, {dd, k, v}, rep(Vt)); }
    if (n == "clear") { rt(RT_taro_dict_clear, {dd}); return CR(0); }
    if (n == "copy") return rt(RT_taro_dict_copy, {dd});
    rt(RT_taro_dict_update, {dd, ex(A(0))}); return CR(0);
  }
  Opnd builtin(Expr* e, const string& n) {
    size_t k = e->a.size() - 1; auto A = [&](size_t i) { return e->a[i + 1]; }; ExprInfo& x = I(e);
    auto t0 = [&] { return resolve(I(A(0)).t); };
    if (n == "print") { vector<Opnd> v; for (size_t i = 0; i < k; i++) v.push_back(ex(A(i))); Opnd m = rt(RT_taro_sb_begin, {}); for (size_t i = 0; i < k; i++) { if (i) rt(RT_taro_sb_char, {C(' ')}); text_val(A(i), v[i], 0); } rt(RT_taro_print, {m}); return CR(0); }
    if (n == "len") {
      Opnd v = ex(A(0)); Type* t = t0(); chk_none(v, t, 1); t = strip(t);
      switch (t->k) { case TK::Str: return rt(RT_taro_str_len, {v}); case TK::List: return rt(RT_taro_list_len, {v}); case TK::Dict: return rt(RT_taro_dict_len, {v}); case TK::Tuple: return C((i64)t->a.size()); case TK::Class: return rt(RT_taro_neg_len, {call_method(t->cls->method("__len__"), t->cls, v, {})}); default: return C(0); }
    }
    if (n == "str") return k == 0 ? str("") : to_text(A(0), 0);
    if (n == "repr") return to_text(A(0), 1);
    if (n == "int") { Opnd v = ex(A(0)); switch (t0()->k) { case TK::Float: return rt(RT_taro_f2i, {v}); case TK::Str: return rt(RT_taro_parse_int, {v}); default: return v; } }
    if (n == "float") { Opnd v = ex(A(0)); switch (t0()->k) { case TK::Str: return rt(RT_taro_parse_float, {v}); case TK::Float: return v; default: return un(Op::I2F, 'f', v); } }
    if (n == "bool") { Opnd v = ex(A(0)); return truth(v, t0()); }
    if (n == "abs") { Opnd v = ex(A(0)); return t0()->k == TK::Float ? rt(RT_taro_fabs, {v}) : rt(RT_taro_iabs, {v}); }
    if (n == "min" || n == "max") {
      Type* el = resolve(x.t); Opnd l;
      if (k == 1) l = drain(A(0), elem_of(t0()->k == TK::Iter ? t0() : t0()));
      else { vector<Opnd> v; for (size_t i = 0; i < k; i++) v.push_back(exto(A(i), el)); l = rt(RT_taro_list_new, {C((i64)list_td(el)), C((i64)k)}); for (auto& o : v) rt(RT_taro_list_push, {l, o}); }
      return rt(RT_taro_minmax, {l, C(n == "max")}, rep(el));
    }
    if (n == "sum") {
      Type* el = elem_of(I(x.args[0]).t); Pre p = pre(x.args[0]); Opnd st = x.args.size() > 1 ? ex(x.args[1]) : C(0); It it = fin(p);
      Opnd l = rt(RT_taro_list_new, {C((i64)list_td(el)), C(0)}); int h = nb(), done = nb(); jmp(h); at(h); Yield y = next(it, done); rt(RT_taro_list_append, {l, value(y)}); jmp(h); at(done);
      return resolve(x.t)->k == TK::Int ? rt(RT_taro_sum_i, {l, st}) : rt(RT_taro_sum_f, {l, st, C(el->k == TK::Float)});
    }
    if (n == "round") { Opnd v = ex(A(0)); if (k == 1) return t0()->k == TK::Int ? v : rt(RT_taro_round, {v}); return rt(RT_taro_roundn, {v, ex(A(1))}); }
    if (n == "sorted") { Type* el = resolve(x.t)->a[0]; Pre p = pre(A(0)); Opnd rev = e->kw.empty() ? C(0) : copy(ex(e->kw[0].value)); Opnd l = pour(p, el); rt(RT_taro_list_sort, {l, rev}); return l; }
    if (n == "list") return k == 0 ? rt(RT_taro_list_new, {C((i64)td(x.t)), C(0)}) : drain(A(0), resolve(x.t)->a[0]);
    if (n == "dict") return rt(RT_taro_dict_new, {C((i64)td(x.t))});
    if (n == "any" || n == "all") {
      bool any = n == "any"; It it = iter(A(0)); int r = tmp('i'), h = nb(), done = nb(), hit = nb(), end = nb(); jmp(h); at(h); Yield y = next(it, done); rt(RT_taro_consume, {}); Opnd t = truth(value(y), y.t); if (any) br(t, hit, h); else br(t, h, hit);
      at(hit); mov(r, C(any)); jmp(end); at(done); mov(r, C(!any)); jmp(end); at(end); return V(r);
    }
    if (n == "ord") return rt(RT_taro_ord, {ex(A(0))});
    if (n == "chr") return rt(RT_taro_chr, {ex(A(0))});
    if (n == "divmod") { Opnd a = ex(A(0)), b = ex(A(1)); return rt(RT_taro_divmod, {a, b, C((i64)td(x.t))}); }
    if (n == "isinstance") { Opnd v = ex(A(0)); Type* w = resolve(x.c0); if (w->k == TK::Class) return t0()->k == TK::None ? C(0) : rt(RT_taro_isinst, {v, C((i64)cds.at(w->cls))}); return t0()->k == TK::None ? C(0) : rt(RT_taro_objkind, {v, C(w->obj)}); }
    if (n == "range" || n == "enumerate" || n == "zip" || n == "reversed") { iter(e); return CR(0); }
    // ---- Tarocco ----
    if (n == "me") return C(World::handle(sc->obj));
    if (n == "target") return rt(RT_taro_target, {V(F->ctx)});
    if (n == "this_card") return rt(RT_taro_this, {C(K_CARD)});
    if (n == "this_background") return rt(RT_taro_this, {C(K_BACKGROUND)});
    if (n == "this_stack") return rt(RT_taro_this, {C(K_STACK)});
    if (n == "card") return rt(RT_taro_find_card, {C(0), ex(A(0))});
    if (n == "card_at") return rt(RT_taro_card_at, {C(0), ex(A(0))});
    if (n == "background") return rt(RT_taro_find_bg, {C(0), ex(A(0))});
    if (n == "stack") return rt(RT_taro_find_stack, {ex(A(0))});
    if (n == "cd_field") return rt(RT_taro_find_part, {C('c'), C(K_FIELD), ex(A(0))});
    if (n == "bg_field") return rt(RT_taro_find_part, {C('g'), C(K_FIELD), ex(A(0))});
    if (n == "field") return rt(RT_taro_find_part, {C('*'), C(K_FIELD), ex(A(0))});
    if (n == "cd_button") return rt(RT_taro_find_part, {C('c'), C(K_BUTTON), ex(A(0))});
    if (n == "bg_button") return rt(RT_taro_find_part, {C('g'), C(K_BUTTON), ex(A(0))});
    if (n == "button") return rt(RT_taro_find_part, {C('*'), C(K_BUTTON), ex(A(0))});
    if (n == "go") { rt(RT_taro_go, {ex(A(0))}); return CR(0); }
    int r = idx("go_next go_prev go_first go_last", n); if (r >= 0) { rt(RT_taro_go_rel, {C(r)}); return CR(0); }
    if (n == "go_back") { rt(RT_taro_go_back, {}); return CR(0); }
    if (n == "make_card") return rt(RT_taro_make_card, {});
    if (n == "remove_card") { rt(RT_taro_remove_card, {}); return CR(0); }
    if (n == "find") return rt(RT_taro_findtext, {ex(A(0))});
    if (n == "beep") { rt(RT_taro_beep, {}); return CR(0); }
    if (n == "ticks") return rt(RT_taro_ticks, {});
    if (n == "today" || n == "clock_time") return rt(RT_taro_date, {C(n == "clock_time")});
    if (n == "mouse") return rt(RT_taro_mouse, {});
    if (n == "mouse_loc" || n == "click_loc") return rt(RT_taro_mouse_at, {C(n == "click_loc"), C((i64)td(x.t))});
    if (n == "choose") { rt(RT_taro_choose, {ex(A(0))}); return CR(0); }
    if (n == "pen") { Opnd a = ex(A(0)), b = ex(A(1)); Opnd f = k > 2 ? ex(A(2)) : C(0); rt(RT_taro_pen, {a, b, f}); return CR(0); }
    if (n == "drag") { vector<Opnd> v; for (size_t i = 0; i < 4; i++) v.push_back(ex(A(i))); rt(RT_taro_drag, v); return CR(0); }
    if (n == "wait") { rt(RT_taro_wait, {ex(A(0))}); return CR(0); }
    if (n == "random") return rt(RT_taro_random, {ex(A(0))});
    if (n == "answer" || n == "ask") { vector<Opnd> v; for (size_t i = 0; i < k; i++) v.push_back(ex(A(i))); Opnd opts = k > 1 ? v[1] : CR(0);
      for (size_t i = 2; i < k; i++) opts = rt(RT_taro_concat, {rt(RT_taro_concat, {opts, str("\x1f")}), v[i]});
      return rt(RT_taro_dialog, {v[0], opts, C(n == "ask")}); }
    int ck = idx("words lines items", n); if (ck >= 0) return rt(RT_taro_chunks, {ex(A(0)), C(ck)});
    ck = idx("set_word set_line set_item", n); if (ck >= 0) { Opnd a = ex(A(0)), b = ex(A(1)), c = ex(A(2)); return rt(RT_taro_set_chunk, {a, b, c, C(ck)}); }
    return CR(0);
  }
  Opnd pour(Pre& p, Type* el) {
    if (!p.ready && p.t->k == TK::List) return rt(RT_taro_list_take, {p.v, C((i64)list_td(el))});
    It it = fin(p); Opnd l = rt(RT_taro_list_new, {C((i64)list_td(el)), C(0)}); int h = nb(), done = nb(); jmp(h); at(h); Yield y = next(it, done); rt(RT_taro_list_append, {l, conv(value(y), y.t, el)}); jmp(h); at(done); return l;
  }
  // ---- statements ----
  void assign(Expr* t, const Opnd& v, Type* vt) {
    ExprInfo& x = I(t); vt = resolve(vt);
    switch (t->k) {
      case EK::Name: if (x.bind == Bind::Local) { Opnd l = local(x.local); mov(l.v, conv(v, vt, x.local->cell)); } else if (x.bind == Bind::Var) store_var(x.var, conv(v, vt, x.var->cell)); return;
      case EK::Tuple:
        if (vt->k == TK::Tuple) { vector<Opnd> q; for (size_t i = 0; i < t->a.size(); i++) { int r = tmp(rep(vt->a[i])); em(Op::TupGet, r, {v}).n = (i64)i; q.push_back(V(r)); } for (size_t i = 0; i < t->a.size(); i++) assign(t->a[i], q[i], vt->a[i]); }
        else { Type* el = resolve(vt->a[0]); rt(RT_taro_unpack, {v, C((i64)t->a.size())}); vector<Opnd> q; for (size_t i = 0; i < t->a.size(); i++) q.push_back(rt(RT_taro_list_raw, {v, C((i64)i)}, rep(el))); for (size_t i = 0; i < t->a.size(); i++) assign(t->a[i], q[i], el); }
        return;
      case EK::Attribute: { Opnd vv = v.k == Opnd::V ? copy(v) : v; Opnd o = ex(t->a[0]); set_attr(t, o, vv, vt); return; }
      case EK::Subscript: { Opnd vv = v.k == Opnd::V ? copy(v) : v; Opnd o = ex(t->a[0]); Opnd i = ex(t->a[1]); set_item(t, o, i, vv, vt); return; }
      default: return;
    }
  }
  void set_attr(Expr* t, const Opnd& o, const Opnd& v, Type* vt) {
    Type* bt = resolve(I(t->a[0]).t); chk_none(o, bt, 0, t->s); Type* s = strip(bt);
    if (s->k == TK::Obj) { int p = prop_find(t->s); switch (kProps[p].type) { case 'S': rt(RT_taro_set_s, {o, C(p), v}); return; case 'R': rt(RT_taro_set_rect, {o, v}); return; default: rt(RT_taro_set_i, {o, C(p), v}); return; } }
    if (s->k != TK::Class) return;
    FieldInfo* f = s->cls->field(t->s); em(Op::SetField, -1, {o, conv(v, vt, f->cell)}).n = s->cls->field_index(t->s);
  }
  void set_item(Expr* t, const Opnd& o, const Opnd& i, const Opnd& v, Type* vt) {
    Type* bt = resolve(I(t->a[0]).t); chk_none(o, bt, 3); Type* s = strip(bt);
    if (s->k == TK::List) rt(RT_taro_list_set, {o, i, conv(v, vt, s->a[0])});
    else if (s->k == TK::Dict) rt(RT_taro_dict_set, {o, i, conv(v, vt, s->a[1])});
    else if (s->k == TK::Class) { FuncInfo* f = s->cls->method("__setitem__"); Opnd a = conv(i, I(t->a[1]).t, f->sig->params[0]), b = conv(v, vt, f->sig->params[1]); call_method(f, s->cls, o, {a, b}); }
  }
  bool is_forward(Expr* e) { return e && e->k == EK::Call && I(e).ck == CK::Forward; }
  void run_cleanups(size_t down_to) {
    vector<Cleanup> save = cl;
    while (cl.size() > down_to) { Cleanup c = cl.back(); cl.pop_back(); em(Op::TryPop, -1).n = c.rec; if (c.fin && !TARO_FAULT("lower.skip_finally")) { auto le = excs; block(*c.fin); excs = le; if (ended()) break; } }
    cl = save;
  }
  void ret(const Opnd& v0) { if (cl.empty()) { em(Op::Ret, -1, {v0}); return; } Opnd v = v0; if (v.k == Opnd::V) { int t = perm(kind(v)); mov(t, v); v = V(t); } run_cleanups(0); if (!ended()) em(Op::Ret, -1, {v}); }
  void block(const vector<Stmt*>& b) { for (auto* s : b) { if (ended()) return; stmt(s); } }
  void stmt(Stmt* s) { size_t mark = live.size(); int l0 = line; stmt0(s); release(mark); (void)l0; }
  void stmt0(Stmt* s) {
    line = s->line; 
    switch (s->k) { case SK::Global: case SK::Import: case SK::FunctionDef: case SK::ClassDef: return; default: break; }
    setpos();
    switch (s->k) {
      case SK::Expr: if (is_forward(s->value)) { ret(rt(RT_taro_forward, {V(F->ctx)}, rep(fn->sig->ret))); return; } ex(s->value); return;
      case SK::Assign: {
        if (s->value->k == EK::Tuple && s->targets.size() == 1 && s->targets[0]->k == EK::Tuple) {   // a, b = x, y without building a tuple
          Type* vt = resolve(I(s->value).t); vector<Opnd> v; for (size_t i = 0; i < s->value->a.size(); i++) v.push_back(copy(exto(s->value->a[i], vt->a[i])));
          for (size_t i = 0; i < v.size(); i++) assign(s->targets[0]->a[i], v[i], vt->a[i]);
          return;
        }
        Opnd v = ex(s->value); if (v.k == Opnd::V && s->targets.size() > 1) v = copy(v);
        for (auto* t : s->targets) assign(t, v, I(s->value).t);
        return;
      }
      case SK::AnnAssign: if (s->value) { Opnd v = ex(s->value); assign(s->target, v, I(s->value).t); } return;
      case SK::AugAssign: {
        Expr* t = s->target; Opnd o, i, a; Type* at_ = resolve(I(t).t);
        if (t->k == EK::Name) a = ex(t);
        else { o = ex(t->a[0]); if (t->k == EK::Attribute) a = get_attr(t, o); else { i = ex(t->a[1]); a = get_item(t, o, i); } }
        Opnd b = ex(s->value), r; Type* rt_ = resolve(S.aug_type.at(s->id));
        if (at_->k == TK::List && s->name == "Add") { rt(RT_taro_list_extend, {a, b}); r = a; } else r = arith(s->name, a, at_, b, I(s->value).t);
        if (t->k == EK::Name) assign(t, r, rt_); else if (t->k == EK::Attribute) set_attr(t, o, r, rt_); else set_item(t, o, i, r, rt_);
        return;
      }
      case SK::If: { int t = nb(), f = nb(), end = nb(); cond(s->value, t, f); at(t); block(s->body); jmp(end); at(f); block(s->orelse); jmp(end); fix(end); return; }
      case SK::While: {
        int h = nb(), body = nb(), cont = nb(), done = nb(); jmp(h); at(h); line = s->line; setpos();
        if (s->value->k == EK::Bool && s->value->i) jmp(body); else cond(s->value, body, done);
        at(body); loops.push_back({done, cont, cl.size()}); block(s->body); loops.pop_back(); jmp(cont);
        at(cont); if (has_pred(cont)) { rt(RT_taro_backedge, {}); jmp(h); } else em(Op::Dead, -1);
        fix(done); return;
      }
      case SK::For: {
        It it = iter(s->value); int h = nb(), cont = nb(), done = nb(); jmp(h); at(h); line = s->line; setpos();
        Yield y = next(it, done); assign_yield(s->target, y);
        loops.push_back({done, cont, cl.size()}); block(s->body); loops.pop_back(); jmp(cont);
        at(cont); if (has_pred(cont)) { rt(RT_taro_backedge, {}); jmp(h); } else em(Op::Dead, -1);
        at(done); return;
      }
      case SK::Break: run_cleanups(loops.back().depth); jmp(loops.back().brk); return;
      case SK::Continue: run_cleanups(loops.back().depth); jmp(loops.back().cont); return;
      case SK::Pass: return;
      case SK::Return: if (is_forward(s->value)) { ret(rt(RT_taro_forward, {V(F->ctx)}, rep(fn->sig->ret))); return; } ret(s->value ? exto(s->value, fn->sig->ret) : none_ret()); return;
      case SK::Raise: {
        if (!s->value) { em_raise(V(excs.back())); return; }
        ExprInfo& x = I(s->value);
        if (x.bind == Bind::ClassRef) { Opnd o = new_obj(x.cls); if (FuncInfo* f = x.cls->method("__init__")) call_fn(f, {o}); em_raise(o); return; }
        em_raise(ex(s->value)); return;
      }
      case SK::Assert: { int ok = nb(), bad = nb(); cond(s->value, ok, bad); at(bad); Opnd m = s->ann ? ex(s->ann) : CR(0); Ins& i = em(Op::Rt, -1, {m}); i.n = RT_taro_assert; at(ok); return; }
      case SK::Delete:
        for (auto* t : s->targets) { Opnd o = ex(t->a[0]), i = ex(t->a[1]); Type* bt = resolve(I(t->a[0]).t); chk_none(o, bt, 4); if (strip(bt)->k == TK::List) rt(RT_taro_list_del, {o, i}); else if (strip(bt)->k == TK::Dict) rt(RT_taro_dict_del, {o, i}); }
        return;
      case SK::Try: try_(s); return;
      default: return;
    }
  }
  void em_raise(const Opnd& o) { Ins& i = em(Op::Rt, -1, {o}); i.n = RT_taro_raise; }
  bool has_pred(int b) { for (auto& bl : F->blocks) for (auto& i : bl.ins) if (i.b1 == b || i.b2 == b) return true; return false; }
  void fix(int b) { at(b); if (!has_pred(b)) em(Op::Dead, -1); }
  Opnd none_ret() { return conv(CR(0), tNone, fn->sig->ret); }
  void try_(Stmt* s) {
    bool fin = !s->finally.empty(); int end = nb(), frec = -1, fland = -1;
    if (fin) { frec = F->ntry++; fland = nb(); Ins& i = em(Op::TryPush, -1); i.n = frec; i.b1 = fland; cl.push_back({frec, &s->finally}); }
    if (!s->handlers.empty()) {
      int rec = F->ntry++, land = nb(), after = nb(); Ins& i = em(Op::TryPush, -1); i.n = rec; i.b1 = land; cl.push_back({rec, nullptr});
      block(s->body); cl.pop_back();
      if (!ended()) { em(Op::TryPop, -1).n = rec; block(s->orelse); jmp(after); }
      at(land); int exc = perm('r'); em(Op::Landing, exc);
      for (auto& h : s->handlers) {
        int body = nb(), nx = nb();
        if (!h.type) jmp(body);
        else { vector<Expr*> ts = h.type->k == EK::Tuple ? h.type->a : vector<Expr*>{h.type}; for (size_t k = 0; k < ts.size(); k++) { Opnd m = rt(RT_taro_isinst, {V(exc), C((i64)cds.at(I(ts[k]).cls))}); if (k + 1 == ts.size()) br(m, body, nx); else { int q = nb(); br(m, body, q); at(q); } } }
        at(body);
        if (!h.name.empty()) { LocalVar* l = S.exc_var.at({s->id, h.line}); mov(local(l).v, V(exc)); }
        excs.push_back(exc); block(h.body); excs.pop_back(); jmp(after);
        at(nx); if (!h.type) { em(Op::Dead, -1); }
      }
      if (!ended()) em_raise(V(exc));
      at(after); if (!has_pred(after)) { em(Op::Dead, -1); }
    } else { block(s->body); if (!ended()) block(s->orelse); }
    if (fin) {
      cl.pop_back();
      if (!ended()) { em(Op::TryPop, -1).n = frec; block(s->finally); jmp(end); }
      at(fland); int exc = perm('r'); em(Op::Landing, exc); block(s->finally); if (!ended()) em_raise(V(exc));
      fix(end);
    } else { jmp(end); fix(end); }
  }
  // ---- functions ----
  void func(FuncInfo* f, IrFn& out) {
    F = &out; fn = f; sc = f->script; lv.clear(); for (auto& v : freev) v.clear(); live.clear(); cl.clear(); loops.clear(); excs.clear();
    out.ctx = perm('i'); out.blocks.clear(); cur = nb();
    for (auto& l : f->locals) if (l.is_param) { int v = perm(rep(l.cell)); lv[&l] = v; out.params.push_back(v); }
    for (auto& l : f->locals) if (!l.is_param) lv[&l] = perm(rep(l.cell));
    out.nparams = (int)out.params.size();
    if (f->kind == FK::Init) { for (auto* st : sc->mod.body) if (st->k == SK::Assign || st->k == SK::AnnAssign) stmt(st); line = sc->mod.body.empty() ? 1 : line; em(Op::Ret, -1, {CR(0)}); }
    else { line = f->def->line; setpos(); block(f->def->body); if (!ended()) em(Op::Ret, -1, {none_ret()}); }
    if (out.kinds.size() > 6000) d.error(f->def ? script_pos(*f->script->src, f->def->line, f->def->col) : Pos{}, "G001", "'" + f->name + "' is too large to compile");
  }
  bool run() {
    // function numbering first: descriptors refer to functions
    for (auto& f : S.funcs) { fn_ix[&f] = (int)P.fns.size(); P.fns.emplace_back(); P.fns.back().id = fn_ix[&f]; P.fns.back().name = S.prj.world.path(f.script->obj) + ":" + (f.cls ? f.cls->name + "." : "") + f.name; }
    classes();
    for (auto& v : S.vars) { u64 a = D.alloc(16, 16); var_slot[&v] = a; }
    for (auto& f : S.funcs) { func(&f, P.fns[fn_ix[&f]]); string e = ir_verify(P.fns[fn_ix[&f]]); if (!e.empty()) { d.error({}, "G002", "internal: " + e); return false; } }
    // program header
    const World& W = S.prj.world; string blob = W.save_blob();
    u64 h = D.alloc(sizeof(Program), 16); P.header = h; u64 ba = D.blob(blob);
    u64 ma = D.alloc(sizeof(MsgD) * (S.msgs.size() + 1));
    for (size_t i = 0; i < S.msgs.size(); i++) { auto& m = S.msgs[i]; string codes; for (auto* t : m.sig.params) { switch (resolve(t)->k) { case TK::Int: codes += 'i'; break; case TK::Float: codes += 'f'; break; case TK::Bool: codes += 'b'; break; case TK::Str: codes += 's'; break; default: codes += '?'; } } u64 n = D.cstr(m.name), c = D.cstr(m.handlers.empty() && !m.engine ? "-" : codes); D.put64(ma + 24 * i, n); D.put64(ma + 24 * i + 8, c); D.put64(ma + 24 * i + 16, m.engine); }
    u64 sa = D.alloc(sizeof(ScriptD) * (S.scripts.size() + 1));
    for (size_t i = 0; i < S.scripts.size(); i++) {
      auto& s = S.scripts[i]; u64 ha = D.alloc(8 * (S.msgs.size() + 1)); D.put64(sa + 24 * i, s.obj); D.put_code(sa + 24 * i + 8, fn_ix[s.init]); D.put64(sa + 24 * i + 16, ha);
      for (auto& f : s.funcs) if (f.second->kind == FK::Handler) D.put_code(ha + 8 * f.second->msg->id, fn_ix[f.second]);
    }
    vector<VarInfo*> vs; for (auto& s : S.scripts) for (auto& v : s.vars) vs.push_back(v.second); for (auto& g : S.globals) vs.push_back(g.second);
    u64 va = D.alloc(sizeof(VarD) * (vs.size() + 1));
    for (size_t i = 0; i < vs.size(); i++) { u64 o = D.cstr(vs[i]->owner), n = D.cstr(vs[i]->name), t = td(vs[i]->cell); D.put64(va + 40 * i, o); D.put64(va + 40 * i + 8, n); D.put64(va + 40 * i + 16, t); D.put64(va + 40 * i + 24, var_slot[vs[i]]); D.put64(va + 40 * i + 32, vs[i]->global); }
    u64 pa = D.alloc(sizeof(PosD) * (poss.size() + 1)); for (size_t i = 0; i < poss.size(); i++) { D.put64(pa + 24 * i, (u64)poss[i].file); D.put64(pa + 24 * i + 8, (u64)poss[i].func); D.put64(pa + 24 * i + 16, poss[i].line); }
    u64 tsl = list_td(tStr), tr = td(mk(TK::Tuple, {tInt, tInt, tInt, tInt}));
    vector<u64> cdv; for (auto& c : S.classes) cdv.push_back(cds[&c]);
    u64 cda = D.alloc(8 * (cdv.size() + 1)); for (size_t i = 0; i < cdv.size(); i++) D.put64(cda + 8 * i, cdv[i]);
    u64 hh = D.cstr(S.prj.hash());
    u64 hv[] = {PROGRAM_MAGIC, ba, blob.size(), S.msgs.size(), ma, S.scripts.size(), sa, vs.size(), va, poss.size(), pa, tsl, tr, cdv.size(), cda, hh};
    for (size_t i = 0; i < sizeof hv / 8; i++) D.put64(h + 8 * i, hv[i]);
    return d.ok();
  }
};
}  // namespace
bool lower(Sema& s, IrProgram* out, const std::function<u64(const string&)>& sym, Diags& d) { Lower l(s, *out, sym, d); out->data.alloc(16); return l.run(); }
}  // namespace taro

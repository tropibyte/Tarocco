#include "interp/interp.h"
#include <algorithm>
#include <set>
#include <cstring>
#include "base/num.h"
namespace taro {
struct ICls { string name; ICls* base = nullptr; Stmt* def = nullptr; const Module* mod = nullptr; u32 script = 0; std::map<string, Stmt*> methods; vector<std::pair<string, Expr*>> defaults; bool exc = false; };
namespace {
using P = std::shared_ptr<IObj>;
struct PyExc { IVal v; };                 // a script exception in flight
struct Limit { string what; };            // step/memory limit: cannot be caught by scripts
struct ForwardRet { IVal v; };
IVal vint(i64 i) { IVal v; v.k = VK::Int; v.i = i; return v; }
IVal vbool(bool b) { IVal v; v.k = VK::Bool; v.i = b; return v; }
IVal vflt(double d) { IVal v; v.k = VK::Float; v.f = d; return v; }
IVal vstr(string s) { IVal v; v.k = VK::Str; v.p = std::make_shared<IObj>(); v.p->s = std::move(s); return v; }
IVal vobj(i64 h) { IVal v; v.k = VK::Obj; v.i = h; return v; }
IVal vlist(vector<IVal> e = {}) { IVal v; v.k = VK::List; v.p = std::make_shared<IObj>(); v.p->v = std::move(e); return v; }
IVal vtuple(vector<IVal> e) { IVal v = vlist(std::move(e)); v.k = VK::Tuple; return v; }
IVal vdict() { IVal v = vlist(); v.k = VK::Dict; return v; }
string dkey(const IVal& k) { return k.k == VK::Int ? "i" + std::to_string(k.i) : "s" + k.p->s; }
bool uspace(u32 c) { return (c >= 9 && c <= 13) || (c >= 0x1C && c <= 0x20) || c == 0x85 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000; }
vector<u32> cps(const string& s) { vector<u32> o; for (size_t i = 0; i < s.size();) { int n; o.push_back(utf8_decode(s.data() + i, &n)); i += n; } return o; }
string enc(const vector<u32>& v) { string o; for (u32 c : v) utf8_append(o, c); return o; }
string enc1(u32 c) { string o; utf8_append(o, c); return o; }
}  // namespace
// Long chains of objects are taken apart one by one: nested destructors would use up the stack.
IObj::~IObj() {
  static thread_local vector<P> trash; static thread_local bool busy = false;
  for (auto& x : v) if (x.p) trash.push_back(std::move(x.p));
  for (auto& x : attr) if (x.second.p) trash.push_back(std::move(x.second.p));
  if (busy) return;
  busy = true; while (!trash.empty()) { P q = std::move(trash.back()); trash.pop_back(); } busy = false;
}
const string& icls_name(const IObj& o) { return o.cls->name; }
bool icls_is(const IObj& o, const string& n) { for (ICls* c = o.cls; c; c = c->base) if (c->name == n) return true; return false; }
string ival_kind(const IVal& v) { static const char* n[] = {"None", "bool", "int", "float", "str", "list", "dict", "tuple", "inst", "obj", "iter"}; return n[(int)v.k]; }

struct Interp : Engine {
  World& w; Observer obs;
  struct Scr { const Module* m; u32 obj; vector<u32> chain; std::map<string, Stmt*> funcs; std::map<string, ICls*> classes; std::map<string, IVal> vars; vector<string> var_names; };
  vector<Scr> scr; vector<std::unique_ptr<ICls>> classes; std::map<string, ICls*> bclasses; std::map<string, IVal> globals;
  std::map<string, int> known_msgs;             // message names with a handler somewhere
  i64 steps = 0, heap = 0; int depth = 0;
  struct Msg { string name; u32 target; u32 anchor; vector<IVal> args; u32 reported; };   // target: start of the path; reported: what target() answers
  struct Path { Msg m; int stage = 0; vector<u32> seen; bool* reached; };
  struct Frame { u32 script = 0; Path* path = nullptr; std::map<string, IVal> locals; std::set<string> globals_; std::set<string> local_names; vector<std::map<string, IVal>*> comps; ICls* cls = nullptr; string func; u32 target = 0, anchor = NONE; };
  Frame* fr = nullptr; int line = 0; vector<P> handling;
  Stmt const* cur_stmt = nullptr;

  std::map<string, string> sigs;             // message name -> argument codes, for injected messages
  Interp(World& ww, const vector<Module*>& mods, const std::map<string, char>& gd, const std::map<string, string>& sg, Observer o) : w(ww), obs(o), sigs(sg) {
    static const char* ex[][2] = {{"Exception",""},{"ArithmeticError","Exception"},{"ZeroDivisionError","ArithmeticError"},{"OverflowError","ArithmeticError"},{"LookupError","Exception"},{"IndexError","LookupError"},{"KeyError","LookupError"},{"ValueError","Exception"},{"TypeError","Exception"},{"RuntimeError","Exception"},{"RecursionError","RuntimeError"},{"NotImplementedError","RuntimeError"},{"AttributeError","Exception"},{"NameError","Exception"},{"AssertionError","Exception"},{"TaroError","Exception"}};
    for (auto& e : ex) { auto c = std::make_unique<ICls>(); c->name = e[0]; c->exc = true; if (*e[1]) c->base = bclasses[e[1]]; bclasses[e[0]] = c.get(); classes.push_back(std::move(c)); }
    for (auto* m : mods) { Scr s; s.m = m; s.obj = m->script->obj; scr.push_back(std::move(s)); }
    for (size_t i = 0; i < scr.size(); i++) {
      auto& s = scr[i]; const Obj& ob = w.objs[s.obj]; s.chain.push_back((u32)i);
      auto add = [&](u32 x) { if (x == NONE) return; for (size_t k = 0; k < scr.size(); k++) if (scr[k].obj == x && std::find(s.chain.begin(), s.chain.end(), (u32)k) == s.chain.end()) s.chain.push_back((u32)k); };
      if (ob.kind == K_BUTTON || ob.kind == K_FIELD) add(ob.owner);
      add(w.bg_of(s.obj)); add(ob.kind == K_STACK ? s.obj : ob.stack); add(w.home);
    }
    for (size_t i = 0; i < scr.size(); i++) for (auto* st : scr[i].m->body) {
      if (st->k == SK::FunctionDef) { scr[i].funcs[st->name] = st; if (st->name[0] != '_') known_msgs[st->name]++; }
      if (st->k == SK::ClassDef) { auto c = std::make_unique<ICls>(); c->name = st->name; c->def = st; c->mod = scr[i].m; c->script = (u32)i; scr[i].classes[st->name] = c.get(); classes.push_back(std::move(c)); }
      std::function<void(Expr*)> nm = [&](Expr* e) { if (e->k == EK::Name) { if (std::find(scr[i].var_names.begin(), scr[i].var_names.end(), e->s) == scr[i].var_names.end()) scr[i].var_names.push_back(e->s); } else for (auto* x : e->a) nm(x); };
      if (st->k == SK::Assign) for (auto* t : st->targets) nm(t);
      if (st->k == SK::AnnAssign) nm(st->target);
    }
    for (auto& c : classes) if (c->def) {
      if (!c->def->targets.empty()) c->base = find_class(c->script, c->def->targets[0]->s);
      for (auto* st : c->def->body) {
        if (st->k == SK::FunctionDef) c->methods[st->name] = st;
        if (st->k == SK::Assign) c->defaults.push_back({st->targets[0]->s, st->value});
        if (st->k == SK::AnnAssign && st->value) c->defaults.push_back({st->target->s, st->value});
      }
    }
    for (auto& c : classes) for (ICls* b = c.get(); b; b = b->base) if (bclasses.count(b->name) && bclasses[b->name] == b) c->exc = true;
    for (auto& g : gd) { IVal v; switch (g.second) { case 'i': v = vint(0); break; case 'f': v = vflt(0); break; case 'b': v = vbool(false); break; case 's': v = vstr(""); break; case 'l': v = vlist(); break; case 'd': v = vdict(); break; default: break; } globals[g.first] = v; }
  }
  ICls* find_class(u32 s, const string& n) {
    for (u32 k : scr[s].chain) { auto it = scr[k].classes.find(n); if (it != scr[k].classes.end()) return it->second; }
    auto it = bclasses.find(n); return it == bclasses.end() ? nullptr : it->second;
  }
  Stmt* method(ICls* c, const string& n, ICls** owner = nullptr) { for (; c; c = c->base) { auto it = c->methods.find(n); if (it != c->methods.end()) { if (owner) *owner = c; return it->second; } } return nullptr; }

  // ---- raising ----
  IVal make_exc(ICls* c, bool has, const string& m, bool pre = false) {
    IVal v; v.k = VK::Inst; v.p = std::make_shared<IObj>(); v.p->cls = c; v.p->exc_pre = pre; if (has) v.p->v.push_back(vstr(m)); return v;
  }
  void stamp(IVal& v) { if (!v.p->exc_set) { v.p->exc_set = true; v.p->exc_pos_file = scr[fr->script].m->script->file; v.p->exc_line = script_pos(*scr[fr->script].m->script, line, 0).line; v.p->exc_func = fr->func; } }
  [[noreturn]] void raise(const char* cls, const string& m, bool pre = false) { IVal v = make_exc(bclasses[cls], true, m, pre); stamp(v); throw PyExc{v}; }
  [[noreturn]] void taro_err() { raise("TaroError", w.err); }
  [[noreturn]] void overflow() { raise("OverflowError", "integer overflow"); }
  void charge(i64 n) { heap += n; if (heap > w.max_heap || n < 0) throw Limit{"memory limit reached"}; }
  void step() { if (++steps > w.max_steps) throw Limit{"step limit reached"}; }

  // ---- text of values ----
  string str(const IVal& v) {
    if (v.k == VK::Str) return v.p->s;
    if (v.k == VK::Inst) {
      if (Stmt* m = method(v.p->cls, "__str__")) { (void)m; return call_method(v, "__str__", {}).p->s; }
      if (v.p->cls->exc && !method(v.p->cls, "__repr__")) return exc_text(v);
      if (v.p->cls->exc) return exc_text(v);
    }
    return repr(v);
  }
  string exc_text(const IVal& v) {
    if (v.p->v.empty()) return "";
    bool key = false; for (ICls* c = v.p->cls; c; c = c->base) if (c->name == "KeyError") key = true;
    return key && !v.p->exc_pre ? str_repr(v.p->v[0].p->s) : v.p->v[0].p->s;
  }
  string repr(const IVal& v) {
    switch (v.k) {
      case VK::None: return "None"; case VK::Bool: return v.i ? "True" : "False"; case VK::Int: return std::to_string(v.i); case VK::Float: return float_repr(v.f); case VK::Str: return str_repr(v.p->s);
      case VK::List: case VK::Tuple: { string o = v.k == VK::List ? "[" : "("; for (size_t i = 0; i < v.p->v.size(); i++) { if (i) o += ", "; IVal e = v.p->v[i]; o += repr(e); } if (v.k == VK::Tuple && v.p->v.size() == 1) o += ","; return o + (v.k == VK::List ? "]" : ")"); }
      case VK::Dict: { string o = "{"; bool first = true; for (size_t i = 0; i * 2 < v.p->v.size(); i++) if (v.p->alive[i]) { if (!first) o += ", "; first = false; IVal k = v.p->v[2*i], x = v.p->v[2*i+1]; o += repr(k) + ": " + repr(x); } return o + "}"; }
      case VK::Inst:
        if (method(v.p->cls, "__repr__")) return call_method(v, "__repr__", {}).p->s;
        if (v.p->cls->exc) return v.p->cls->name + (v.p->v.empty() ? "()" : "(" + (v.p->exc_pre ? v.p->v[0].p->s : str_repr(v.p->v[0].p->s)) + ")");
        return "<" + v.p->cls->name + ">";
      case VK::Obj: { World& W = w; u32 i = World::h_idx(v.i); return "<" + string(kind_name(W.objs[i].kind)) + " " + W.path(i) + ">"; }
      default: return "<iterable>";
    }
  }
  bool truth(const IVal& v) {
    switch (v.k) { case VK::None: return false; case VK::Bool: case VK::Int: return v.i != 0; case VK::Float: return v.f != 0; case VK::Str: return !v.p->s.empty(); case VK::List: case VK::Tuple: return !v.p->v.empty(); case VK::Dict: return v.p->live > 0; default: return true; }
  }
  bool num(const IVal& v) { return v.k == VK::Int || v.k == VK::Float; }
  double fl(const IVal& v) { return v.k == VK::Int ? (double)v.i : v.f; }
  int cmp_num(const IVal& a, const IVal& b) {    // -1 0 1, 2 unordered
    if (a.k == VK::Int && b.k == VK::Int) return a.i < b.i ? -1 : a.i > b.i;
    if (a.k == VK::Float && b.k == VK::Float) return a.f != a.f || b.f != b.f ? 2 : a.f < b.f ? -1 : a.f > b.f;
    if (a.k == VK::Int) return cmp_int_float(a.i, b.f);
    int c = cmp_int_float(b.i, a.f); return c == 2 ? 2 : -c;
  }
  bool eq(const IVal& a, const IVal& b) {
    if (num(a) && num(b)) return cmp_num(a, b) == 0;
    if (a.k != b.k) return false;
    switch (a.k) {
      case VK::None: return true; case VK::Bool: return a.i == b.i; case VK::Str: return a.p->s == b.p->s; case VK::Obj: return a.i == b.i;
      case VK::List: case VK::Tuple: if (a.p->v.size() != b.p->v.size()) return false; for (size_t i = 0; i < a.p->v.size(); i++) { if (i >= b.p->v.size()) return false; IVal x = a.p->v[i], y = b.p->v[i]; if (!same_identity_or_eq(x, y)) return false; } return true;
      case VK::Dict: {
        if (a.p->live != b.p->live) return false;
        for (size_t i = 0; 2 * i < a.p->v.size(); i++) if (a.p->alive[i]) { auto it = b.p->index.find(dkey(a.p->v[2*i])); if (it == b.p->index.end()) return false; IVal x = a.p->v[2*i+1], y = b.p->v[2*it->second+1]; if (!same_identity_or_eq(x, y)) return false; }
        return true;
      }
      case VK::Inst: {          // Python's order: a strict subclass on the right goes first
        bool sub = false; if (a.p->cls != b.p->cls) for (ICls* k = b.p->cls; k; k = k->base) if (k == a.p->cls) sub = true;
        if (sub && method(b.p->cls, "__eq__")) return truth(call_method(b, "__eq__", {a}));
        if (method(a.p->cls, "__eq__")) return truth(call_method(a, "__eq__", {b}));
        return a.p == b.p;
      }
      default: return false;
    }
  }
  bool same_identity_or_eq(const IVal& a, const IVal& b) { if (a.k == VK::Inst && b.k == VK::Inst && a.p == b.p) return true; return eq(a, b); }
  bool less(const IVal& a, const IVal& b) { return order(a, b) == -1; }
  int order(const IVal& a, const IVal& b) {      // sequences and scalars; 2 unordered
    if (num(a) && num(b)) return cmp_num(a, b);
    if (a.k == VK::Str) { int c = a.p->s.compare(b.p->s); return c < 0 ? -1 : c > 0; }
    size_t n = std::min(a.p->v.size(), b.p->v.size());
    for (size_t i = 0; i < n; i++) if (!eq(a.p->v[i], b.p->v[i])) return order(a.p->v[i], b.p->v[i]);
    return a.p->v.size() < b.p->v.size() ? -1 : a.p->v.size() > b.p->v.size();
  }
  // ---- dict ----
  IVal* dget(const P& d, const IVal& k) { auto it = d->index.find(dkey(k)); return it == d->index.end() ? nullptr : &d->v[2 * it->second + 1]; }
  void dset(const P& d, const IVal& k, const IVal& v) {
    if (IVal* x = dget(d, k)) { *x = v; return; }
    charge(32);
    d->index[dkey(k)] = d->v.size() / 2; d->v.push_back(k); d->v.push_back(v); d->alive.push_back(1); d->live++; d->version++;
  }
  bool ddel(const P& d, const IVal& k, IVal* out) {
    auto it = d->index.find(dkey(k)); if (it == d->index.end()) return false;
    size_t i = it->second; if (out) *out = d->v[2*i+1]; d->alive[i] = 0; d->v[2*i] = d->v[2*i+1] = IVal(); d->index.erase(it); d->live--; d->version++;
    return true;
  }
  [[noreturn]] void key_error(const IVal& k) { if (k.k == VK::Str) raise("KeyError", k.p->s); raise("KeyError", repr(k), true); }

  // ---- iteration ----
  std::function<bool(IVal*)> iter(const IVal& v) {
    switch (v.k) {
      case VK::List: case VK::Tuple: { P p = v.p; auto i = std::make_shared<size_t>(0); return [p, i](IVal* o) { if (*i >= p->v.size()) return false; *o = p->v[(*i)++]; return true; }; }
      case VK::Str: { P p = v.p; auto i = std::make_shared<size_t>(0); return [p, i](IVal* o) { if (*i >= p->s.size()) return false; int n = utf8_len((u8)p->s[*i]); *o = vstr(p->s.substr(*i, n)); *i += n; return true; }; }
      case VK::Dict: return dict_iter(v.p, 0);
      case VK::Iter: return v.p->next;
      case VK::None: raise("TypeError", "'NoneType' object is not iterable");
      default: raise("TypeError", "not iterable");
    }
  }
  std::function<bool(IVal*)> dict_iter(P p, int what) {
    auto i = std::make_shared<size_t>(0); size_t live = p->live; u64 ver = p->version;
    return [this, p, i, live, ver, what](IVal* o) {
      if (p->live != live) raise("RuntimeError", "dictionary changed size during iteration");
      if (p->version != ver) raise("RuntimeError", "dictionary keys changed during iteration");
      while (2 * *i < p->v.size() && !p->alive[*i]) (*i)++;
      if (2 * *i >= p->v.size()) return false;
      IVal k = p->v[2 * *i], x = p->v[2 * *i + 1]; (*i)++;
      *o = what == 0 ? k : what == 1 ? x : vtuple({k, x}); return true;
    };
  }
  IVal mkiter(std::function<bool(IVal*)> f) { IVal v; v.k = VK::Iter; v.p = std::make_shared<IObj>(); v.p->next = std::move(f); return v; }
  vector<IVal> drain(const IVal& v) { vector<IVal> o; auto it = iter(v); IVal x; while (it(&x)) { charge(8); o.push_back(x); } return o; }

  // ---- arithmetic (independent of the compiled runtime) ----
  i64 chk(__int128 v) { if (v > INT64_MAX || v < INT64_MIN) overflow(); return (i64)v; }
  IVal arith(const string& op, const IVal& a, const IVal& b) {
    if (a.k == VK::Int && b.k == VK::Int) {
      __int128 x = a.i, y = b.i;
      if (op == "Add") return vint(chk(x + y));
      if (op == "Sub") return vint(chk(x - y));
      if (op == "Mult") return vint(chk(x * y));
      if (op == "Div") { if (!y) raise("ZeroDivisionError", "division by zero"); return vflt(true_div(a.i, b.i)); }
      if (op == "FloorDiv" || op == "Mod") {
        if (!y) raise("ZeroDivisionError", op == "Mod" ? "integer modulo by zero" : "integer division or modulo by zero");
        __int128 q = x / y, r = x - q * y; if (r && ((r < 0) != (y < 0))) { q -= 1; r += y; }
        return vint(chk(op == "Mod" ? r : q));
      }
      if (op == "Pow") { __int128 r = 1; if (y > 64 && x != 0 && x != 1 && x != -1) overflow(); if (y > 64) return vint(x == -1 ? (y % 2 ? -1 : 1) : (i64)x); for (int i = 0; i < (int)y; i++) r = chk(r * x); return vint((i64)r); }
      if (op == "BitOr") return vint(a.i | b.i);
      if (op == "BitAnd") return vint(a.i & b.i);
      if (op == "BitXor") return vint(a.i ^ b.i);
      if (op == "LShift" || op == "RShift") {
        if (y < 0) raise("ValueError", "negative shift count");
        if (op == "RShift") return vint(y > 63 ? (x < 0 ? -1 : 0) : a.i >> (int)y);
        if (x == 0) return vint(0);
        if (y > 63) overflow();
        return vint(chk(x * ((__int128)1 << (int)y)));
      }
    }
    if (num(a) && num(b)) {
      double x = fl(a), y = fl(b);
      if (op == "Add") return vflt(x + y);
      if (op == "Sub") return vflt(x - y);
      if (op == "Mult") return vflt(x * y);
      if (op == "Div") { if (y == 0) raise("ZeroDivisionError", "float division by zero"); return vflt(x / y); }
      if (op == "FloorDiv") { if (y == 0) raise("ZeroDivisionError", "float floor division by zero"); return vflt(float_floor_div(x, y)); }
      if (op == "Mod") { if (y == 0) raise("ZeroDivisionError", "float modulo"); return vflt(float_mod(x, y)); }
      if (op == "Pow") {
        if (x == 0 && y < 0) raise("ZeroDivisionError", "0.0 cannot be raised to a negative power");
        if (x < 0 && !m_isinf(x) && !m_isinf(y) && m_floor(y) != y) raise("ValueError", "negative number cannot be raised to a fractional power");
        double r = m_pow(x, y); if (m_isinf(r) && !m_isinf(x) && !m_isinf(y)) raise("OverflowError", "(34, 'Numerical result out of range')", true);
        return vflt(r);
      }
    }
    if (a.k == VK::Inst) {
      static const std::map<string, const char*> dn = {{"Add","__add__"},{"Sub","__sub__"},{"Mult","__mul__"},{"Div","__truediv__"},{"FloorDiv","__floordiv__"},{"Mod","__mod__"}};
      return call_method(a, dn.at(op), {b});
    }
    if (op == "Add" && a.k == VK::Str) { charge((i64)(a.p->s.size() + b.p->s.size())); return vstr(a.p->s + b.p->s); }
    if (op == "Add" && a.k == VK::List) { charge(8 * (i64)(a.p->v.size() + b.p->v.size())); vector<IVal> o = a.p->v; o.insert(o.end(), b.p->v.begin(), b.p->v.end()); return vlist(o); }
    if (op == "Mult") {
      const IVal &s = a.k == VK::Int ? b : a, &n = a.k == VK::Int ? a : b; i64 c = n.i < 0 ? 0 : n.i;
      i64 each = s.k == VK::Str ? (i64)s.p->s.size() : 8 * (i64)s.p->v.size(); __int128 tot = (__int128)each * c; charge(tot > INT64_MAX / 4 ? INT64_MAX / 4 : (i64)tot);
      if (s.k == VK::Str) { string o; if (each) for (i64 i = 0; i < c; i++) o += s.p->s; return vstr(o); }
      vector<IVal> o; if (each) for (i64 i = 0; i < c; i++) o.insert(o.end(), s.p->v.begin(), s.p->v.end()); return vlist(o);
    }
    raise("TypeError", "unsupported operand");
  }
  // ---- functions ----
  struct Depth { Interp& n; Frame* f0; int l0; Depth(Interp& x, Frame* f) : n(x), f0(x.fr), l0(x.line) { n.step_enter(); n.fr = f; } ~Depth() { n.depth--; n.fr = f0; n.line = l0; } };
  void step_enter() { if (depth >= w.max_depth) raise("RecursionError", "maximum recursion depth exceeded"); depth++; if (++steps > w.max_steps) { depth--; throw Limit{"step limit reached"}; } }
  static void assigned(const vector<Stmt*>& b, std::set<string>& out, std::set<string>& gl) {
    std::function<void(Expr*)> t = [&](Expr* e) { if (e->k == EK::Name) out.insert(e->s); else if (e->k == EK::Tuple) for (auto* x : e->a) t(x); };
    for (auto* s : b) {
      if (s->k == SK::Assign) for (auto* x : s->targets) t(x);
      if (s->k == SK::AugAssign || s->k == SK::AnnAssign || s->k == SK::For) t(s->target);
      if (s->k == SK::Global) gl.insert(s->names.begin(), s->names.end());
      for (auto& h : s->handlers) { if (!h.name.empty()) out.insert(h.name); assigned(h.body, out, gl); }
      assigned(s->body, out, gl); assigned(s->orelse, out, gl); assigned(s->finally, out, gl);
    }
  }
  std::map<const Stmt*, std::pair<std::set<string>, std::set<string>>> scope_cache;
  IVal run_body(Stmt* def, Frame& f, const vector<IVal>& args) {
    auto it = scope_cache.find(def);
    if (it == scope_cache.end()) { auto& p = scope_cache[def]; assigned(def->body, p.first, p.second); for (auto& n : p.second) p.first.erase(n); for (auto& q : def->params) p.first.insert(q.name); it = scope_cache.find(def); }
    f.local_names = it->second.first; f.globals_ = it->second.second;
    for (size_t i = 0; i < def->params.size(); i++) f.locals[def->params[i].name] = args[i];
    Depth d(*this, &f);
    IVal ret; Flow r = block(def->body, &ret);
    return r == Ret ? ret : IVal();
  }
  // Handler body run for an object, inside a message path.
  IVal run_handler(u32 s, Stmt* def, Path* path) {
    Frame f; f.script = s; f.path = path; f.func = def->name; f.target = path->m.reported; f.anchor = path->m.anchor;
    return run_body(def, f, path->m.args);
  }
  IVal call_private(u32 s, Stmt* def, const vector<IVal>& a) { Frame f; f.script = s; f.path = nullptr; f.func = def->name; f.target = fr->target; f.anchor = fr->anchor; return run_body(def, f, a); }
  IVal call_method_of(ICls* owner, Stmt* def, const IVal& self, vector<IVal> a) {
    a.insert(a.begin(), self); Frame f; f.script = owner->script; f.cls = owner; f.func = owner->name + "." + def->name; f.target = fr ? fr->target : scr[owner->script].obj; f.anchor = fr ? fr->anchor : NONE;
    return run_body(def, f, a);
  }
  IVal call_method(const IVal& self, const string& n, const vector<IVal>& a) { ICls* o = nullptr; Stmt* m = method(self.p->cls, n, &o); return call_method_of(o, m, self, a); }
  // ---- message path ----
  // Next object on the path, or NONE at the end.
  u32 path_next(Path& p) {
    const Obj& t = w.objs[p.m.target]; bool part = t.kind == K_BUTTON || t.kind == K_FIELD;
    for (;;) {
      int s = p.stage++; u32 x = NONE; bool dyn = w.cur != p.m.anchor;
      switch (s) {
        case 0: x = p.m.target; break;
        case 1: if (part) { if (w.objs[t.owner].kind == K_CARD) x = t.owner; else if (p.m.anchor != NONE && w.objs[p.m.anchor].owner == t.owner) x = p.m.anchor; } break;
        case 2: if (t.kind != K_STACK) x = w.bg_of(p.m.target); break;
        case 3: x = w.stack_of(p.m.target); break;
        case 4: if (dyn) x = w.cur; break;
        case 5: if (dyn) x = w.objs[w.cur].owner; break;
        case 6: if (dyn) x = w.objs[w.cur].stack; break;
        case 7: x = w.home; break;
        default: return NONE;
      }
      if (x == NONE || std::find(p.seen.begin(), p.seen.end(), x) != p.seen.end()) continue;
      p.seen.push_back(x); return x;
    }
  }
  u32 anchor_for(u32 target, u32 inherit, bool nested) {
    const Obj& t = w.objs[target];
    if (t.kind == K_CARD) return target;
    if ((t.kind == K_BUTTON || t.kind == K_FIELD) && w.objs[t.owner].kind == K_CARD) return t.owner;
    if (nested) return inherit;
    u32 c = w.cur; u32 own = t.kind == K_BUTTON || t.kind == K_FIELD ? t.owner : target;
    if (t.kind == K_STACK) return w.objs[c].stack == own ? c : NONE;
    return w.objs[c].owner == own ? c : NONE;
  }
  bool engine_msg(const string& n) { static const std::set<string> e = {"open_stack","close_stack","open_background","close_background","open_card","close_card","new_card","delete_card","mouse_down","mouse_still_down","mouse_up","mouse_enter","mouse_within","mouse_leave","key_down","return_key","tab_key","open_field","close_field","exit_field","idle"}; return e.count(n) > 0; }
  IVal walk(Path& p) {
    for (;;) {
      u32 o = path_next(p);
      if (o == NONE) {
        if (p.reached) *p.reached = true;
        if (!engine_msg(p.m.name)) raise("TaroError", "no handler for message '" + p.m.name + "'");
        return IVal();
      }
      for (size_t i = 0; i < scr.size(); i++) if (scr[i].obj == o) { auto it = scr[i].funcs.find(p.m.name); if (it != scr[i].funcs.end()) { if (it->second->name[0] != '_') return run_handler((u32)i, it->second, &p); } }
    }
  }
  IVal send_msg(u32 target, const string& n, vector<IVal> args, u32 inherit, bool nested, bool* reached = nullptr) {
    Path p; p.m = {n, target, anchor_for(target, inherit, nested), std::move(args), nested ? fr->target : target}; p.reached = reached; return walk(p);
  }
  void run_nav(Nav n) { u32 t; const char* m; while (w.nav_next(&n, &t, &m)) send_msg(t, m, {}, NONE, false); }

  // ---- expressions ----
  IVal ev(Expr* e) { IVal v = ev0(e); if (obs) obs(e, v); return v; }
  IVal* lookup(const string& n) {
    for (size_t i = fr->comps.size(); i-- > 0;) { auto it = fr->comps[i]->find(n); if (it != fr->comps[i]->end()) return &it->second; }
    if (fr->local_names.count(n)) { auto it = fr->locals.find(n); if (it == fr->locals.end()) raise("NameError", "cannot access local variable '" + n + "' where it is not associated with a value"); return &it->second; }
    for (u32 k : scr[fr->script].chain) { if (std::find(scr[k].var_names.begin(), scr[k].var_names.end(), n) != scr[k].var_names.end()) { auto it = scr[k].vars.find(n); if (it == scr[k].vars.end()) raise("NameError", "name '" + n + "' is not defined"); return &it->second; } }
    if (fr->globals_.count(n)) { auto it = globals.find(n); if (it != globals.end()) return &it->second; }
    return nullptr;
  }
  bool is_var(const string& n) {
    for (auto* c : fr->comps) if (c->count(n)) return true;
    if (fr->local_names.count(n)) return true;
    for (u32 k : scr[fr->script].chain) if (std::find(scr[k].var_names.begin(), scr[k].var_names.end(), n) != scr[k].var_names.end()) return true;
    return fr->globals_.count(n) && globals.count(n);
  }
  i64 index_of(const IVal& i, size_t n) { i64 k = i.i; if (k < 0) k += (i64)n; return k < 0 || k >= (i64)n ? -1 : k; }
  IVal ev0(Expr* e) {
    switch (e->k) {
      case EK::None_: return IVal();
      case EK::Bool: return vbool(e->i);
      case EK::Int: return vint(e->i);
      case EK::Float: return vflt(e->f);
      case EK::Str: return vstr(e->s);
      case EK::Name: { if (e->s == "me" && !is_var("me")) return vobj(World::handle(scr[fr->script].obj)); IVal* v = lookup(e->s); if (!v) raise("NameError", "name '" + e->s + "' is not defined"); return *v; }
      case EK::BinOp: { IVal a = ev(e->a[0]), b = ev(e->a[1]); return arith(e->s, a, b); }
      case EK::UnaryOp: {
        IVal a = ev(e->a[0]);
        if (e->s == "Not") return vbool(!truth(a));
        if (e->s == "Invert") return vint(~a.i);
        if (a.k == VK::Inst) return call_method(a, "__neg__", {});
        if (e->s == "UAdd") return a;
        if (a.k == VK::Float) return vflt(-a.f);
        if (e->a[0]->k == EK::Int && a.i == INT64_MIN) return a;       // literal -9223372036854775808
        return vint(chk(-(__int128)a.i));
      }
      case EK::BoolOp: { IVal v; for (size_t i = 0; i < e->a.size(); i++) { v = ev(e->a[i]); if (i + 1 < e->a.size() && truth(v) == (e->s == "Or")) return v; } return v; }
      case EK::Compare: {
        IVal a = ev(e->a[0]);
        for (size_t i = 0; i < e->ops.size(); i++) { IVal b = ev(e->a[i+1]); if (!compare(e->ops[i], a, b)) return vbool(false); a = b; }
        return vbool(true);
      }
      case EK::IfExp: return truth(ev(e->a[0])) ? ev(e->a[1]) : ev(e->a[2]);
      case EK::List: { vector<IVal> v; for (auto* x : e->a) v.push_back(ev(x)); return vlist(v); }
      case EK::Tuple: { vector<IVal> v; for (auto* x : e->a) v.push_back(ev(x)); return vtuple(v); }
      case EK::Dict: { IVal d = vdict(); vector<IVal> v; for (auto* x : e->a) v.push_back(ev(x)); for (size_t i = 0; i + 1 < v.size(); i += 2) dset(d.p, v[i], v[i+1]); return d; }
      case EK::ListComp: { IVal o = vlist(); comp(e, 0, [&] { IVal v = ev(e->a[0]); charge(8); o.p->v.push_back(v); }); return o; }
      case EK::DictComp: { IVal o = vdict(); comp(e, 0, [&] { IVal k = ev(e->a[0]); IVal v = ev(e->a[1]); dset(o.p, k, v); }); return o; }
      case EK::JoinedStr: {
        string o;
        for (auto* p : e->a) {
          if (p->k == EK::Str) { o += p->s; continue; }
          IVal v = ev(p->a[0]);
          FmtSpec f; parse_spec(p->spec, &f); bool sp = p->has_spec && !p->spec.empty();
          if (p->s == "r") { string t = repr(v); o += sp ? format_str(t, f) : t; }
          else if (!sp || p->s == "s") { string t = str(v); o += sp ? format_str(t, f) : t; }
          else o += v.k == VK::Int ? format_int(v.i, f) : v.k == VK::Float ? format_float(v.f, f) : format_str(v.p->s, f);
        }
        charge((i64)o.size()); return vstr(o);
      }
      case EK::Attribute: {
        if (e->a[0]->k == EK::Name && e->a[0]->s == "math" && !is_var("math")) { static const std::map<string, double> c = {{"pi", 3.141592653589793}, {"e", 2.718281828459045}, {"tau", 6.283185307179586}, {"inf", __builtin_inf()}, {"nan", __builtin_nan("")}}; return vflt(c.at(e->s)); }
        return attr(ev(e->a[0]), e->s);
      }
      case EK::Subscript: {
        IVal a = ev(e->a[0]);
        if (e->a[1]->k == EK::Slice) return slice(a, e->a[1]);
        IVal i = ev(e->a[1]); return get_item(a, i);
      }
      case EK::Call: return call(e);
      default: return IVal();
    }
  }
  bool compare(const string& op, const IVal& a, const IVal& b) {
    if (op == "Is" || op == "IsNot") { bool s = a.k == b.k && (a.k == VK::None || (a.k == VK::Inst ? a.p == b.p : false)); return s == (op == "Is"); }
    if (op == "Eq") return eq(a, b);
    if (op == "NotEq") return !eq(a, b);
    if (op == "In" || op == "NotIn") {
      bool r = false;
      switch (b.k) {
        case VK::Str: r = b.p->s.find(a.p->s) != string::npos; break;
        case VK::List: case VK::Tuple: for (size_t i = 0; i < b.p->v.size() && !r; i++) { IVal x = b.p->v[i]; r = same_identity_or_eq(x, a); } break;
        case VK::Dict: r = a.k != VK::None && dget(b.p, a); break;
        case VK::Inst: r = truth(call_method(b, "__contains__", {a})); break;
        default: raise("TypeError", "argument of type 'NoneType' is not iterable");
      }
      return r == (op == "In");
    }
    if (a.k == VK::Inst) return truth(call_method(a, op == "Lt" ? "__lt__" : op == "LtE" ? "__le__" : op == "Gt" ? "__gt__" : "__ge__", {b}));
    // Sequences compare by first difference; <= on NaN inside is decided on that element.
    int c = order(a, b); if (c == 2) return false;
    return op == "Lt" ? c < 0 : op == "LtE" ? c <= 0 : op == "Gt" ? c > 0 : c >= 0;
  }
  void comp(Expr* e, size_t k, const std::function<void()>& body, std::map<string, IVal>* scope = nullptr) {
    std::map<string, IVal> own; 
    IVal first; if (k == 0) first = ev(e->comps[0].iter);
    if (k == 0) { scope = &own; std::function<void(Expr*)> nm = [&](Expr* t) { if (t->k == EK::Name) own[t->s]; else for (auto* x : t->a) nm(x); }; for (auto& c : e->comps) nm(c.target); fr->comps.push_back(scope); }
    struct Pop { Frame* f; bool on; size_t n; ~Pop() { if (on) f->comps.resize(n); } } pop{fr, k == 0, fr->comps.size() - 1};
    Comp& c = e->comps[k]; auto it = iter(k == 0 ? first : ev(c.iter)); IVal x;
    while (it(&x)) {
      assign(c.target, x); bool ok = true; for (auto* q : c.ifs) if (!truth(ev(q))) { ok = false; break; }
      if (ok) { if (k + 1 < e->comps.size()) comp(e, k + 1, body, scope); else body(); }
      step();
    }
  }
  IVal attr(const IVal& o, const string& n) {
    if (o.k == VK::None) raise("AttributeError", "'NoneType' object has no attribute '" + n + "'");
    if (o.k == VK::Inst) { auto it = o.p->attr.find(n); if (it == o.p->attr.end()) raise("AttributeError", "'" + o.p->cls->name + "' object has no attribute '" + n + "'"); return it->second; }
    int p = prop_find(n); string s; i64 i, r[4];
    switch (kProps[p].type) {
      case 'S': if (!w.get_str(o.i, p, &s)) taro_err(); return vstr(s);
      case 'R': if (!w.get_rect(o.i, r)) taro_err(); return vtuple({vint(r[0]), vint(r[1]), vint(r[2]), vint(r[3])});
      default: if (!w.get_int(o.i, p, &i)) taro_err(); return kProps[p].type == 'B' ? vbool(i) : vint(i);
    }
  }
  void set_attr(const IVal& o, const string& n, const IVal& v) {
    if (o.k == VK::None) raise("AttributeError", "'NoneType' object has no attribute '" + n + "'");
    if (o.k == VK::Inst) { o.p->attr[n] = v; return; }
    int p = prop_find(n); bool ok;
    switch (kProps[p].type) {
      case 'S': ok = w.set_str(o.i, p, v.p->s); break;
      case 'R': { i64 r[4]; for (int i = 0; i < 4; i++) r[i] = v.p->v[i].i; ok = w.set_rect(o.i, r); break; }
      default: ok = w.set_int(o.i, p, v.i);
    }
    if (!ok) taro_err();
  }
  IVal get_item(const IVal& a, const IVal& i) {
    i64 k;
    switch (a.k) {
      case VK::None: raise("TypeError", "'NoneType' object is not subscriptable");
      case VK::Str: { size_t n = utf8_count(a.p->s); k = index_of(i, n); if (k < 0) raise("IndexError", "string index out of range"); size_t o = utf8_offset(a.p->s, (size_t)k); return vstr(a.p->s.substr(o, utf8_len((u8)a.p->s[o]))); }
      case VK::List: k = index_of(i, a.p->v.size()); if (k < 0) raise("IndexError", "list index out of range"); return a.p->v[k];
      case VK::Tuple: k = index_of(i, a.p->v.size()); return a.p->v[k];
      case VK::Dict: { IVal* v = dget(a.p, i); if (!v) key_error(i); return *v; }
      case VK::Inst: return call_method(a, "__getitem__", {i});
      default: raise("TypeError", "not subscriptable");
    }
  }
  void set_item(const IVal& a, const IVal& i, const IVal& v) {
    switch (a.k) {
      case VK::None: raise("TypeError", "'NoneType' object does not support item assignment");
      case VK::List: { i64 k = index_of(i, a.p->v.size()); if (k < 0) raise("IndexError", "list assignment index out of range"); a.p->v[k] = v; return; }
      case VK::Dict: dset(a.p, i, v); return;
      default: call_method(a, "__setitem__", {i, v});
    }
  }
  IVal slice(const IVal& a, Expr* s) {
    IVal lo, hi, st; if (s->a[0]) lo = ev(s->a[0]); if (s->a[1]) hi = ev(s->a[1]); if (s->a[2]) st = ev(s->a[2]);
    if (a.k == VK::None) raise("TypeError", "'NoneType' object is not subscriptable");
    i64 step_ = st.k == VK::None ? 1 : st.i; if (!step_) raise("ValueError", "slice step cannot be zero");
    vector<u32> cp; if (a.k == VK::Str) cp = cps(a.p->s);
    i64 n = a.k == VK::Str ? (i64)cp.size() : (i64)a.p->v.size();
    auto fix = [&](const IVal& v, i64 dflt) { if (v.k == VK::None) return dflt; i64 x = v.i; if (x < 0) { x += n; if (x < 0) x = step_ < 0 ? -1 : 0; } else if (x >= n) x = step_ < 0 ? n - 1 : n; return x; };
    i64 b = fix(lo, step_ < 0 ? n - 1 : 0), e = fix(hi, step_ < 0 ? -1 : n);
    vector<IVal> o; vector<u32> oc;
    for (__int128 i = b; step_ > 0 ? i < e : i > e; i += step_) { if (a.k == VK::Str) oc.push_back(cp[(size_t)i]); else o.push_back(a.p->v[(size_t)i]); }
    if (a.k == VK::Str) { string r = enc(oc); charge((i64)r.size()); return vstr(r); }
    charge(8 * (i64)o.size()); return vlist(o);
  }
  // Bind arguments of a user function: parameters skip `skip` (self).
  vector<IVal> bind(Stmt* def, size_t skip, Expr* e) {
    vector<IVal> out(def->params.size() - skip); vector<char> got(out.size());
    for (size_t i = 1; i < e->a.size(); i++) { out[i-1] = ev(e->a[i]); got[i-1] = 1; }
    for (auto& k : e->kw) { IVal v = ev(k.value); for (size_t i = 0; i < out.size(); i++) if (def->params[i+skip].name == k.name) { out[i] = v; got[i] = 1; } }
    for (size_t i = 0; i < out.size(); i++) if (!got[i]) out[i] = ev(def->params[i+skip].def);
    return out;
  }
  vector<IVal> pos_args(Expr* e, size_t from = 1) { vector<IVal> o; for (size_t i = from; i < e->a.size(); i++) o.push_back(ev(e->a[i])); return o; }
  IVal construct(ICls* c, Expr* e) {
    ICls* ow = nullptr; Stmt* init = method(c, "__init__", &ow);
    vector<IVal> a = init ? bind(init, 1, e) : pos_args(e);
    IVal v = blank(c);
    if (init) call_method_of(ow, init, v, a); else if (c->exc && !a.empty()) v.p->v.push_back(a[0]);
    return v;
  }
  IVal blank(ICls* c) {
    charge(64); IVal v; v.k = VK::Inst; v.p = std::make_shared<IObj>(); v.p->cls = c;
    std::function<void(ICls*)> defs = [&](ICls* k) { if (k->base) defs(k->base); for (auto& d : k->defaults) v.p->attr[d.first] = ev(d.second); };
    defs(c); return v;
  }
  IVal call(Expr* e) {
    Expr* c = e->a[0];
    if (c->k == EK::Name) {
      const string& n = c->s;
      if (ICls* k = find_class(fr->script, n)) return construct(k, e);
      if (n[0] == '_') { Stmt* d = scr[fr->script].funcs.at(n); vector<IVal> a = bind(d, 0, e); return call_private(fr->script, d, a); }
      if (known_msgs.count(n) || engine_msg(n)) { vector<IVal> a = pos_args(e); return send_msg(scr[fr->script].obj, n, a, fr->anchor, true); }
      return builtin(e, n);
    }
    // method call
    Expr* b = c->a[0]; const string& n = c->s;
    if (b->k == EK::Name && b->s == "math" && !is_var("math")) return math(n, pos_args(e));
    if (b->k == EK::Call && b->a[0]->k == EK::Name && b->a[0]->s == "super") {
      IVal self = fr->locals.at(self_name()); ICls* ow = nullptr; Stmt* m = method(fr->cls->base, n, &ow);
      if (!m) { vector<IVal> a = pos_args(e); if (fr->cls->exc) { self.p->v.clear(); if (!a.empty()) self.p->v.push_back(a[0]); } return IVal(); }
      return call_method_of(ow, m, self, bind(m, 1, e));
    }
    IVal o = ev(b);
    switch (o.k) {
      case VK::None: raise("AttributeError", "'NoneType' object has no attribute '" + n + "'");
      case VK::Inst: { ICls* ow = nullptr; Stmt* m = method(o.p->cls, n, &ow); vector<IVal> a = bind(m, 1, e); return call_method_of(ow, m, o, a); }
      case VK::Str: return str_method(o, n, pos_args(e));
      case VK::List: if (n == "sort") { bool rev = false; for (auto& k : e->kw) rev = truth(ev(k.value)); o.p->v = sorted(o.p->v, rev); return IVal(); } return list_method(o, n, pos_args(e));
      case VK::Dict: return dict_method(o, n, pos_args(e));
      case VK::Obj: {
        vector<IVal> a = pos_args(e); i64 h = 0;
        if (n.compare(0, 6, "paint_") == 0) {
          if (n == "paint_pixel") { string s; if (!w.paint_pixel(o.i, a[0].i, a[1].i, &s)) taro_err(); return vstr(s); }
          static const std::map<string, int> ops = {{"paint_line", PAINT_LINE}, {"paint_rect", PAINT_RECT}, {"paint_round", PAINT_ROUND}, {"paint_oval", PAINT_OVAL}, {"paint_poly", PAINT_POLY}, {"paint_text", PAINT_TEXT}, {"paint_fill", PAINT_FILL}, {"paint_clear", PAINT_CLEAR}, {"paint_image", PAINT_IMAGE}};
          int op = ops.at(n); vector<i64> v; vector<string> s;
          for (auto& x : a) { if (x.k == VK::Int) v.push_back(x.i); else if (x.k == VK::Str) s.push_back(x.p->s); else for (auto& pt : x.p->v) for (auto& q : pt.p->v) v.push_back(q.k == VK::Float ? point_fixed(q.f) : q.i < -30000 || q.i > 30000 ? INT64_MAX : q.i * 256); }
          string color, text, font = "sans";
          if (op == PAINT_TEXT) { text = s[0]; color = s.size() > 1 ? s[1] : "black"; if (s.size() > 2) font = s[2]; if (v.size() < 3) v.push_back(16); }
          else if (op == PAINT_IMAGE) text = s[0]; else if (!s.empty()) color = s[0];
          if (op == PAINT_LINE && v.size() < 5) v.push_back(1);
          if ((op == PAINT_RECT || op == PAINT_OVAL) && v.size() < 5) v.push_back(0);
          if (op == PAINT_ROUND && v.size() < 6) v.push_back(0);
          if (!w.paint(o.i, op, v.data(), v.size(), color, text, font)) taro_err();
          charge(w.paint_cost); return IVal();
        }
        if (n == "field" || n == "button") h = w.find_part_on(o.i, n == "field" ? K_FIELD : K_BUTTON, a[0].p->s);
        else { if (!w.get(o.i)) taro_err(); u32 s = World::h_idx(o.i); h = n == "card" ? w.find_card(s, a[0].p->s) : n == "card_at" ? w.card_at(s, a[0].i) : w.find_background(s, a[0].p->s); }
        if (!h) taro_err();
        return vobj(h);
      }
      default: raise("AttributeError", n);
    }
  }
  string self_name() { ICls* c = fr->cls; auto it = c->methods.find(fr->func.substr(c->name.size() + 1)); return it->second->params[0].name; }
  vector<IVal> sorted(vector<IVal> v, bool rev) {
    std::function<void(const IVal&)> nan = [&](const IVal& x) { if (x.k == VK::Float && x.f != x.f) raise("ValueError", "cannot sort nan"); if (x.k == VK::List || x.k == VK::Tuple) for (auto& y : x.p->v) nan(y); };
    for (auto& x : v) nan(x);
    // insertion of each element after its equals keeps the order stable (binary search, then insert)
    vector<IVal> o;
    for (auto& x : v) { auto it = std::upper_bound(o.begin(), o.end(), x, [&](const IVal& a, const IVal& b) { return rev ? less(b, a) : less(a, b); }); o.insert(it, x); }
    return o;
  }
  IVal math(const string& n, const vector<IVal>& a) {
    double x = fl(a[0]), y = a.size() > 1 ? fl(a[1]) : 0;
    auto dom = [&] { raise("ValueError", "math domain error"); };
    auto to_int = [&](double d) { if (d != d) raise("ValueError", "cannot convert float NaN to integer"); if (m_isinf(d)) raise("OverflowError", "cannot convert float infinity to integer"); if (d >= 9223372036854775808.0 || d < -9223372036854775808.0) overflow(); return vint((i64)d); };
    bool inf = m_isinf(x);
    if (n == "floor" || n == "ceil" || n == "trunc") { if (a[0].k == VK::Int) return a[0]; return to_int(n == "floor" ? m_floor(x) : n == "ceil" ? m_ceil(x) : m_trunc(x)); }
    if (n == "sqrt") { if (x < 0) dom(); return vflt(m_sqrt(x)); }
    if (n == "sin" || n == "cos" || n == "tan") { if (inf) dom(); return vflt(n == "sin" ? m_sin(x) : n == "cos" ? m_cos(x) : m_tan(x)); }
    if (n == "asin" || n == "acos") { if (m_fabs(x) > 1) dom(); return vflt(n == "asin" ? m_asin(x) : m_acos(x)); }
    if (n == "atan") return vflt(m_atan(x));
    if (n == "atan2") return vflt(m_atan2(x, y));
    if (n == "exp") { double r = m_exp(x); if (m_isinf(r) && !inf) raise("OverflowError", "math range error"); return vflt(r); }
    if (n == "log" || n == "log2" || n == "log10") {
      if (x <= 0) dom();
      if (a.size() == 1) return vflt(n == "log" ? m_log(x) : n == "log2" ? m_log2(x) : m_log10(x));
      if (y <= 0) dom();
      double den = m_log(y); if (den == 0) raise("ZeroDivisionError", "float division by zero"); return vflt(m_log(x) / den);
    }
    if (n == "fabs") return vflt(m_fabs(x));
    if (n == "fmod") { if ((inf && y == y) || (y == 0 && x == x)) dom(); return vflt(m_fmod(x, y)); }
    if (n == "pow") { double r = m_pow(x, y); if (r != r && x == x && y == y) dom(); if (m_isinf(r) && !inf && !m_isinf(y)) { if (x == 0) dom(); raise("OverflowError", "math range error"); } return vflt(r); }
    if (n == "isnan") return vbool(x != x);
    if (n == "isinf") return vbool(inf);
    if (n == "degrees") return vflt(x * (180.0 / 3.141592653589793));
    return vflt(x * (3.141592653589793 / 180.0));
  }
  void need_ascii(const string& s, const char* fn) { if (!is_ascii(s)) raise("TaroError", string(fn) + "() supports ASCII text only"); }
  static bool up(char c) { return c >= 'A' && c <= 'Z'; }
  static bool lo(char c) { return c >= 'a' && c <= 'z'; }
  static bool al(char c) { return up(c) || lo(c); }
  static bool dg(char c) { return c >= '0' && c <= '9'; }
  vector<string> split_ws(const string& s, i64 maxn) {
    vector<u32> c = cps(s); vector<string> o; size_t i = 0, n = c.size();
    for (;;) {
      while (i < n && uspace(c[i])) i++;
      if (i >= n) break;
      if (maxn >= 0 && (i64)o.size() == maxn) { size_t e = n; while (e > i && uspace(c[e-1])) e--; o.push_back(enc(vector<u32>(c.begin() + i, c.begin() + e))); break; }
      size_t b = i; while (i < n && !uspace(c[i])) i++;
      o.push_back(enc(vector<u32>(c.begin() + b, c.begin() + i)));
    }
    return o;
  }
  IVal strs(const vector<string>& v) { vector<IVal> o; for (auto& s : v) o.push_back(vstr(s)); return vlist(o); }
  vector<string> split_on(const string& s, const string& sep, i64 maxn) { vector<string> o; size_t i = 0; for (;;) { size_t e = maxn >= 0 && (i64)o.size() >= maxn ? string::npos : s.find(sep, i); if (e == string::npos) { o.push_back(s.substr(i)); return o; } o.push_back(s.substr(i, e - i)); i = e + sep.size(); } }
  IVal str_method(const IVal& ov, const string& n, const vector<IVal>& a) {
    const string s = ov.p->s; auto A = [&](size_t i) -> const string& { return a[i].p->s; };
    if (n == "upper" || n == "lower" || n == "swapcase" || n == "title" || n == "capitalize") {
      need_ascii(s, n.c_str()); string o = s; bool prev = false;
      for (size_t i = 0; i < o.size(); i++) {
        char c = o[i]; char U = lo(c) ? (char)(c - 32) : c, L = up(c) ? (char)(c + 32) : c;
        o[i] = n == "upper" ? U : n == "lower" ? L : n == "swapcase" ? (up(c) ? L : U) : n == "title" ? (prev ? L : U) : (i ? L : U);
        prev = al(c);
      }
      return vstr(o);
    }
    if (n.size() > 2 && n[0] == 'i' && n[1] == 's') {
      need_ascii(s, n.c_str()); if (s.empty()) return vbool(false);
      bool all = true, cased = false;
      for (char c : s) {
        if (n == "isdigit") all &= dg(c); else if (n == "isalpha") all &= al(c); else if (n == "isalnum") all &= al(c) || dg(c); else if (n == "isspace") all &= uspace((u8)c);
        else { if (al(c)) { cased = true; all &= n == "isupper" ? up(c) : lo(c); } }
      }
      return vbool(all && ((n != "isupper" && n != "islower") || cased));
    }
    if (n == "strip" || n == "lstrip" || n == "rstrip") {
      vector<u32> c = cps(s), set = a.empty() ? vector<u32>() : cps(A(0)); size_t b = 0, e = c.size();
      auto drop = [&](u32 x) { return a.empty() ? uspace(x) : std::find(set.begin(), set.end(), x) != set.end(); };
      if (n != "rstrip") while (b < e && drop(c[b])) b++;
      if (n != "lstrip") while (e > b && drop(c[e-1])) e--;
      return vstr(enc(vector<u32>(c.begin() + b, c.begin() + e)));
    }
    if (n == "split") { i64 mx = a.size() > 1 ? a[1].i : -1; if (a.empty()) return strs(split_ws(s, -1)); if (A(0).empty()) raise("ValueError", "empty separator"); return strs(split_on(s, A(0), mx)); }
    if (n == "splitlines") {
      vector<u32> c = cps(s); vector<string> o; size_t b = 0;
      for (size_t i = 0; i < c.size(); i++) { u32 x = c[i]; if ((x >= 10 && x <= 13) || (x >= 0x1C && x <= 0x1E) || x == 0x85 || x == 0x2028 || x == 0x2029) { o.push_back(enc(vector<u32>(c.begin() + b, c.begin() + i))); if (x == 13 && i + 1 < c.size() && c[i+1] == 10) i++; b = i + 1; } }
      if (b < c.size()) o.push_back(enc(vector<u32>(c.begin() + b, c.end())));
      return strs(o);
    }
    if (n == "join") { string o; bool first = true; for (auto& v : drain(a[0])) { if (!first) o += s; first = false; o += v.p->s; } charge((i64)o.size()); return vstr(o); }
    if (n == "replace") {
      string o; const string &f = A(0), &t = A(1);
      if (f.empty()) { o = t; for (u32 c : cps(s)) { utf8_append(o, c); o += t; } }
      else { size_t i = 0; for (;;) { size_t e = s.find(f, i); if (e == string::npos) { o += s.substr(i); break; } o += s.substr(i, e - i) + t; i = e + f.size(); } }
      charge((i64)o.size()); return vstr(o);
    }
    if (n == "find" || n == "rfind" || n == "index") { size_t p = n == "rfind" ? s.rfind(A(0)) : s.find(A(0)); if (p == string::npos) { if (n == "index") raise("ValueError", "substring not found"); return vint(-1); } return vint((i64)utf8_count(s.substr(0, p))); }
    if (n == "count") { if (A(0).empty()) return vint((i64)utf8_count(s) + 1); i64 k = 0; for (size_t i = s.find(A(0)); i != string::npos; i = s.find(A(0), i + A(0).size())) k++; return vint(k); }
    if (n == "startswith") return vbool(s.size() >= A(0).size() && s.compare(0, A(0).size(), A(0)) == 0);
    if (n == "endswith") return vbool(s.size() >= A(0).size() && s.compare(s.size() - A(0).size(), string::npos, A(0)) == 0);
    if (n == "removeprefix") return vstr(s.size() >= A(0).size() && s.compare(0, A(0).size(), A(0)) == 0 ? s.substr(A(0).size()) : s);
    if (n == "removesuffix") return vstr(!A(0).empty() && s.size() >= A(0).size() && s.compare(s.size() - A(0).size(), string::npos, A(0)) == 0 ? s.substr(0, s.size() - A(0).size()) : s);
    i64 len = (i64)utf8_count(s), wd = a[0].i, pad = wd > len ? wd - len : 0; charge(pad);
    if (n == "zfill") { bool sg = !s.empty() && (s[0] == '+' || s[0] == '-'); return vstr((sg ? s.substr(0, 1) : "") + string((size_t)pad, '0') + (sg ? s.substr(1) : s)); }
    string fill = a.size() > 1 ? A(1) : " "; if (utf8_count(fill) != 1) raise("TypeError", "The fill character must be exactly one character long");
    i64 left = n == "ljust" ? 0 : n == "rjust" ? pad : pad / 2 + (pad & wd & 1); string L, R; for (i64 i = 0; i < pad; i++) (i < left ? L : R) += fill;
    return vstr(L + s + R);
  }
  IVal list_method(const IVal& o, const string& n, const vector<IVal>& a) {
    auto& v = o.p->v;
    if (n == "append") { charge(8); v.push_back(a[0]); return IVal(); }
    if (n == "extend") { extend(o, a[0]); return IVal(); }
    if (n == "insert") { charge(8); i64 k = a[0].i, m = (i64)v.size(); if (k < 0) { k += m; if (k < 0) k = 0; } if (k > m) k = m; v.insert(v.begin() + k, a[1]); return IVal(); }
    if (n == "pop") { if (v.empty()) raise("IndexError", "pop from empty list"); i64 k = a.empty() ? (i64)v.size() - 1 : index_of(a[0], v.size()); if (k < 0) raise("IndexError", "pop index out of range"); IVal x = v[k]; v.erase(v.begin() + k); return x; }
    if (n == "remove" || n == "index") { for (size_t i = 0; i < o.p->v.size(); i++) { IVal x = o.p->v[i]; if (same_identity_or_eq(x, a[0])) { if (n == "index") return vint((i64)i); if (i < o.p->v.size()) o.p->v.erase(o.p->v.begin() + i); return IVal(); } } if (n == "remove") raise("ValueError", "list.remove(x): x not in list"); raise("ValueError", repr(a[0]) + " is not in list"); }
    if (n == "count") { i64 k = 0; for (size_t i = 0; i < o.p->v.size(); i++) { IVal x = o.p->v[i]; if (same_identity_or_eq(x, a[0])) k++; } return vint(k); }
    if (n == "reverse") { std::reverse(v.begin(), v.end()); return IVal(); }
    if (n == "clear") { v.clear(); return IVal(); }
    return vlist(v);
  }
  void extend(const IVal& o, const IVal& src) {
    if (src.k == VK::List || src.k == VK::Tuple) { vector<IVal> c = src.p->v; charge(8 * (i64)c.size()); o.p->v.insert(o.p->v.end(), c.begin(), c.end()); return; }
    auto it = iter(src); IVal x; while (it(&x)) { charge(8); o.p->v.push_back(x); }
  }
  IVal dict_method(const IVal& o, const string& n, const vector<IVal>& a) {
    P d = o.p;
    if (n == "keys" || n == "values" || n == "items") return mkiter(dict_iter(d, n == "keys" ? 0 : n == "values" ? 1 : 2));
    if (n == "get") { IVal* v = dget(d, a[0]); return v ? *v : a.size() > 1 ? a[1] : IVal(); }
    if (n == "pop") { IVal x; if (ddel(d, a[0], &x)) return x; if (a.size() > 1) return a[1]; key_error(a[0]); }
    if (n == "setdefault") { if (IVal* v = dget(d, a[0])) return *v; dset(d, a[0], a[1]); return a[1]; }
    if (n == "clear") { d->v.clear(); d->alive.clear(); d->index.clear(); d->live = 0; d->version++; return IVal(); }
    if (n == "copy") { IVal r = vdict(); for (size_t i = 0; 2 * i < d->v.size(); i++) if (d->alive[i]) dset(r.p, d->v[2*i], d->v[2*i+1]); return r; }
    if (n == "update") { vector<IVal> c = a[0].p->v; vector<char> al2 = a[0].p->alive; for (size_t i = 0; 2 * i < c.size(); i++) if (al2[i]) dset(d, c[2*i], c[2*i+1]); return IVal(); }
    raise("AttributeError", n);
  }
  IVal builtin(Expr* e, const string& n) {
    if (n == "isinstance") {
      IVal v = ev(e->a[1]); const string& t = e->a[2]->s;
      if (ICls* c = find_class(fr->script, t)) { if (v.k != VK::Inst) return vbool(false); for (ICls* k = v.p->cls; k; k = k->base) if (k == c) return vbool(true); return vbool(false); }
      if (v.k != VK::Obj) return vbool(false);
      static const char* kn[] = {"Stack", "Background", "Card", "Button", "Field"}; return vbool(t == kn[w.objs[World::h_idx(v.i)].kind]);
    }
    if (n == "send") {
      IVal o = ev(e->a[1]); ev(e->a[2]); vector<IVal> a = pos_args(e, 3);
      if (!w.get(o.i)) taro_err();
      return send_msg(World::h_idx(o.i), e->a[2]->s, a, NONE, false);
    }
    vector<IVal> a = pos_args(e); std::map<string, IVal> kw; for (auto& k : e->kw) kw[k.name] = ev(k.value);
    if (n == "print") { string o; for (size_t i = 0; i < a.size(); i++) { if (i) o += ' '; o += str(a[i]); } charge((i64)o.size()); w.print(o); return IVal(); }
    if (n == "len") {
      switch (a[0].k) { case VK::Str: return vint((i64)utf8_count(a[0].p->s)); case VK::List: case VK::Tuple: return vint((i64)a[0].p->v.size()); case VK::Dict: return vint((i64)a[0].p->live); case VK::Inst: { IVal r = call_method(a[0], "__len__", {}); if (r.i < 0) raise("ValueError", "__len__() should return >= 0"); return r; } default: raise("TypeError", "object of type 'NoneType' has no len()"); }
    }
    if (n == "str") return a.empty() ? vstr("") : vstr(str(a[0]));
    if (n == "repr") return vstr(repr(a[0]));
    if (n == "bool") return vbool(truth(a[0]));
    if (n == "int") {
      if (a[0].k == VK::Int || a[0].k == VK::Bool) return vint(a[0].i);
      if (a[0].k == VK::Float) { double d = a[0].f; if (d != d) raise("ValueError", "cannot convert float NaN to integer"); if (m_isinf(d)) raise("OverflowError", "cannot convert float infinity to integer"); if (d >= 9223372036854775808.0 || d < -9223372036854775808.0) overflow(); return vint((i64)d); }
      if (uni_numberish(a[0].p->s)) raise("TaroError", "int() supports ASCII digits only"); i64 v; ParseNum r = parse_int(a[0].p->s, &v); if (r == ParseNum::Bad) raise("ValueError", "invalid literal for int() with base 10: " + str_repr(a[0].p->s)); if (r == ParseNum::Range) overflow(); return vint(v);
    }
    if (n == "float") { if (a[0].k == VK::Str) { if (uni_numberish(a[0].p->s)) raise("TaroError", "float() supports ASCII digits only"); double d; if (!parse_float(a[0].p->s, &d)) raise("ValueError", "could not convert string to float: " + str_repr(a[0].p->s)); return vflt(d); } return vflt(a[0].k == VK::Float ? a[0].f : (double)a[0].i); }
    if (n == "abs") { if (a[0].k == VK::Float) return vflt(m_fabs(a[0].f)); return vint(chk(a[0].i < 0 ? -(__int128)a[0].i : a[0].i)); }
    if (n == "min" || n == "max") {
      vector<IVal> v = a.size() == 1 ? drain(a[0]) : a; if (v.empty()) raise("ValueError", n + "() iterable argument is empty");
      IVal b = v[0]; for (size_t i = 1; i < v.size(); i++) if (n == "min" ? less(v[i], b) : less(b, v[i])) b = v[i];
      return b;
    }
    if (n == "sum") {
      IVal st = a.size() > 1 ? a[1] : kw.count("start") ? kw["start"] : vint(0); vector<IVal> v = drain(a[0]);
      if (st.k == VK::Int) { i64 t = st.i; for (auto& x : v) t = chk((__int128)t + x.i); return vint(t); }
      double t = st.f, c = 0;
      for (auto& x : v) { if (x.k == VK::Float) { double y = x.f, s = t + y; if (m_fabs(t) >= m_fabs(y)) c += (t - s) + y; else c += (y - s) + t; t = s; } else t += (double)x.i; }
      if (c != 0 && c == c && !m_isinf(c)) t += c;
      return vflt(t);
    }
    if (n == "round") {
      if (a.size() == 1) { if (a[0].k == VK::Int) return a[0]; double d = a[0].f; if (d != d) raise("ValueError", "cannot convert float NaN to integer"); if (m_isinf(d)) raise("OverflowError", "cannot convert float infinity to integer"); i64 v; if (!round_int(d, &v)) overflow(); return vint(v); }
      if (a[1].i < 0 || a[1].i > 300) raise("TaroError", "round() digits must be 0 to 300"); return vflt(round_ndigits(a[0].f, (int)a[1].i));
    }
    if (n == "sorted") return vlist(sorted(drain(a[0]), kw.count("reverse") && truth(kw["reverse"])));
    if (n == "list") return vlist(a.empty() ? vector<IVal>() : drain(a[0]));
    if (n == "dict") return vdict();
    if (n == "range") {
      i64 b = a.size() > 1 ? a[0].i : 0, en = a.size() > 1 ? a[1].i : a[0].i, st = a.size() > 2 ? a[2].i : 1; if (!st) raise("ValueError", "range() arg 3 must not be zero");
      auto i = std::make_shared<__int128>(b); IVal it = mkiter([i, en, st](IVal* o) { if (st > 0 ? *i >= en : *i <= en) return false; *o = vint((i64)*i); *i += st; return true; });
      it.p->v = {vint(b), vint(en), vint(st)}; return it;
    }
    if (n == "reversed") {
      if (a[0].k == VK::Iter) { __int128 b = a[0].p->v[0].i, en = a[0].p->v[1].i, st = a[0].p->v[2].i, cnt = st > 0 ? (en > b ? (en - b + st - 1) / st : 0) : (b > en ? (b - en - st - 1) / -st : 0); auto k = std::make_shared<__int128>(cnt); return mkiter([=](IVal* o) { if (*k <= 0) return false; --*k; *o = vint((i64)(b + *k * st)); return true; }); }
      if (a[0].k == VK::Str) { auto c = std::make_shared<vector<u32>>(cps(a[0].p->s)); return mkiter([c](IVal* o) { if (c->empty()) return false; *o = vstr(enc1(c->back())); c->pop_back(); return true; }); }
      if (a[0].k == VK::None) raise("TypeError", "'NoneType' object is not reversible");
      P p = a[0].p; auto k = std::make_shared<i64>((i64)p->v.size() - 1); return mkiter([p, k](IVal* o) { if (*k < 0 || *k >= (i64)p->v.size()) { *k = -1; return false; } *o = p->v[(size_t)(*k)--]; return true; });
    }
    if (n == "enumerate") { i64 st = a.size() > 1 ? a[1].i : kw.count("start") ? kw["start"].i : 0; auto it = iter(a[0]); auto k = std::make_shared<i64>(st); return mkiter([it, k](IVal* o) { IVal x; if (!it(&x)) return false; *o = vtuple({vint((*k)++), x}); return true; }); }
    if (n == "zip") { auto x = iter(a[0]), y = iter(a[1]); return mkiter([x, y](IVal* o) { IVal p, q; if (!x(&p) || !y(&q)) return false; *o = vtuple({p, q}); return true; }); }
    if (n == "any" || n == "all") { auto it = iter(a[0]); IVal x; while (it(&x)) { charge(8); if (truth(x) == (n == "any")) return vbool(n == "any"); } return vbool(n == "all"); }
    if (n == "ord") { size_t c = utf8_count(a[0].p->s); if (c != 1) raise("TypeError", "ord() expected a character, but string of length " + std::to_string(c) + " found"); int l; return vint(utf8_decode(a[0].p->s.data(), &l)); }
    if (n == "chr") { if (a[0].i < 0 || a[0].i > 0x10FFFF) raise("ValueError", "chr() arg not in range(0x110000)"); if (a[0].i >= 0xD800 && a[0].i < 0xE000) raise("TaroError", "chr() does not make surrogates"); return vstr(enc1((u32)a[0].i)); }
    if (n == "divmod") { if (!a[1].i) raise("ZeroDivisionError", "integer division or modulo by zero"); IVal q = arith("FloorDiv", a[0], a[1]); return vtuple({q, arith("Mod", a[0], a[1])}); }
    // ---- Tarocco ----
    auto H = [&](i64 h) { if (!h) taro_err(); return vobj(h); };
    if (n == "me") return vobj(World::handle(scr[fr->script].obj));
    if (n == "target") return vobj(World::handle(fr->target));
    if (n == "this_card") return vobj(w.current_card());
    if (n == "this_background") return vobj(World::handle(w.objs[w.cur].owner));
    if (n == "this_stack") return vobj(World::handle(w.cur_stack()));
    if (n == "card") return H(w.find_card(w.cur_stack(), a[0].p->s));
    if (n == "card_at") return H(w.card_at(w.cur_stack(), a[0].i));
    if (n == "background") return H(w.find_background(w.cur_stack(), a[0].p->s));
    if (n == "stack") return H(w.find_stack(a[0].p->s));
    if (n == "cd_field") return H(w.find_part('c', K_FIELD, a[0].p->s));
    if (n == "bg_field") return H(w.find_part('g', K_FIELD, a[0].p->s));
    if (n == "field") return H(w.find_part('*', K_FIELD, a[0].p->s));
    if (n == "cd_button") return H(w.find_part('c', K_BUTTON, a[0].p->s));
    if (n == "bg_button") return H(w.find_part('g', K_BUTTON, a[0].p->s));
    if (n == "button") return H(w.find_part('*', K_BUTTON, a[0].p->s));
    Nav nav;
    if (n == "go") { if (!w.nav_begin(&nav, a[0].i)) taro_err(); run_nav(nav); return IVal(); }
    if (n == "go_next" || n == "go_prev" || n == "go_first" || n == "go_last") { if (!w.nav_begin_rel(&nav, n == "go_next" ? 0 : n == "go_prev" ? 1 : n == "go_first" ? 2 : 3)) taro_err(); run_nav(nav); return IVal(); }
    if (n == "go_back") { if (!w.nav_begin_back(&nav)) taro_err(); run_nav(nav); return IVal(); }
    if (n == "make_card") { i64 h = w.new_card(); if (!h) taro_err(); w.nav_begin(&nav, h); nav.created = true; run_nav(nav); return vobj(h); }
    if (n == "remove_card") {
      u32 c = w.cur; if (!w.delete_check(World::handle(c))) taro_err();
      send_msg(c, "delete_card", {}, NONE, false);
      if (w.cur == c) { w.nav_begin_rel(&nav, 0); nav.del = c; run_nav(nav); if (!w.objs[c].deleted) raise("TaroError", "the card was not deleted: a handler went elsewhere"); return IVal(); }
      if (!w.delete_check(World::handle(c))) taro_err();
      w.delete_done(c); return IVal();
    }
    if (n == "find") { i64 h = w.find_text(a[0].p->s); if (!h) return vbool(false); if (!w.nav_begin(&nav, h)) taro_err(); run_nav(nav); return vbool(true); }
    if (n == "beep") { w.trace("* beep"); return IVal(); }
    if (n == "ticks") return vint(w.clock);
    if (n == "today") return vstr(w.today());
    if (n == "clock_time") return vstr(w.clock_time());
    if (n == "mouse") return vstr(w.button ? "down" : "up");
    if (n == "mouse_loc") return vtuple({vint(w.mx), vint(w.my)});
    if (n == "click_loc") return vtuple({vint(w.cx), vint(w.cy)});
    if (n == "choose") { if (!w.choose(a[0].p->s)) taro_err(); return IVal(); }
    if (n == "pen") { if (!w.pen(a[0].p->s, a[1].i, a.size() > 2 ? truth(a[2]) : false)) taro_err(); return IVal(); }
    if (n == "drag") { if (!w.drag(a[0].i, a[1].i, a[2].i, a[3].i)) taro_err(); charge(w.paint_cost); return IVal(); }
    if (n == "wait") { if (a[0].i < 0 || a[0].i > 1000000000) raise("TaroError", "wait() needs 0 to 1000000000 ticks"); w.clock += a[0].i; return IVal(); }
    if (n == "random") { if (a[0].i < 1) raise("TaroError", "random() needs a positive number"); return vint(w.rng.below(a[0].i)); }
    if (n == "answer" || n == "ask") { vector<string> opts; for (size_t i = 1; i < a.size(); i++) opts.push_back(a[i].p->s); for (size_t i = 2; i < a.size(); i++) { i64 t = 0; for (size_t q = 1; q < i; q++) t += (i64)a[q].p->s.size() + 1; charge(t); charge(t + (i64)a[i].p->s.size()); }
      if (opts.empty()) opts.push_back(n == "answer" ? "OK" : "");
      string r = w.next_reply(n, a[0].p->s, opts, opts[0]); w.trace("? " + n + " " + str_repr(a[0].p->s) + " -> " + str_repr(r)); return vstr(r); }
    if (n == "words") return strs(split_ws(a[0].p->s, -1));
    if (n == "lines") return strs(split_on(a[0].p->s, "\n", -1));
    if (n == "items") return strs(split_on(a[0].p->s, ",", -1));
    if (n == "set_line" || n == "set_item") {
      string sep = n == "set_line" ? "\n" : ","; vector<string> v = split_on(a[0].p->s, sep, -1); i64 k = index_of(a[1], v.size()); if (k < 0) raise("IndexError", n.substr(4) + " index out of range"); v[k] = a[2].p->s;
      string o; for (size_t i = 0; i < v.size(); i++) o += (i ? sep : "") + v[i];
      charge((i64)o.size()); return vstr(o);
    }
    if (n == "set_word") {
      vector<u32> c = cps(a[0].p->s); vector<std::pair<size_t, size_t>> wd; size_t i = 0; while (i < c.size()) { while (i < c.size() && uspace(c[i])) i++; size_t b = i; while (i < c.size() && !uspace(c[i])) i++; if (i > b) wd.push_back({b, i}); }
      i64 k = index_of(a[1], wd.size()); if (k < 0) raise("IndexError", "word index out of range");
      string o = enc(vector<u32>(c.begin(), c.begin() + wd[k].first)) + a[2].p->s + enc(vector<u32>(c.begin() + wd[k].second, c.end())); charge((i64)o.size()); return vstr(o);
    }
    raise("NameError", "name '" + n + "' is not defined");
  }
  // ---- statements ----
  enum Flow { Norm, Brk, Cont, Ret };
  Flow block(const vector<Stmt*>& b, IVal* ret) { for (auto* s : b) { Flow f = stmt(s, ret); if (f != Norm) return f; } return Norm; }
  void assign(Expr* t, const IVal& v) {
    switch (t->k) {
      case EK::Name: {
        for (size_t i = fr->comps.size(); i-- > 0;) { auto it = fr->comps[i]->find(t->s); if (it != fr->comps[i]->end()) { it->second = v; return; } }
        if (fr->local_names.count(t->s)) { fr->locals[t->s] = v; return; }
        for (u32 k : scr[fr->script].chain) if (std::find(scr[k].var_names.begin(), scr[k].var_names.end(), t->s) != scr[k].var_names.end()) { scr[k].vars[t->s] = v; return; }
        globals[t->s] = v; return;
      }
      case EK::Tuple: {
        size_t n = t->a.size(), m = v.p->v.size(); vector<IVal> c = v.p->v;
        if (m < n) raise("ValueError", "not enough values to unpack (expected " + std::to_string(n) + ", got " + std::to_string(m) + ")");
        if (m > n) raise("ValueError", "too many values to unpack (expected " + std::to_string(n) + ")");
        for (size_t i = 0; i < n; i++) assign(t->a[i], c[i]);
        return;
      }
      case EK::Attribute: { IVal o = ev(t->a[0]); set_attr(o, t->s, v); return; }
      case EK::Subscript: { IVal o = ev(t->a[0]); IVal i = ev(t->a[1]); set_item(o, i, v); return; }
      default: return;
    }
  }
  bool is_forward(Expr* e) { return e && e->k == EK::Call && e->a[0]->k == EK::Name && e->a[0]->s == "forward" && !is_var("forward"); }
  Flow stmt(Stmt* s, IVal* ret) {
    line = s->line;
    switch (s->k) {
      case SK::Expr: if (is_forward(s->value)) { *ret = walk(*fr->path); return Ret; } ev(s->value); return Norm;
      case SK::Assign: { IVal v = ev(s->value); for (auto* t : s->targets) assign(t, v); return Norm; }
      case SK::AnnAssign: if (s->value) assign(s->target, ev(s->value)); return Norm;
      case SK::AugAssign: {
        Expr* t = s->target; IVal o, i, a;
        if (t->k == EK::Name) a = ev(t); else { o = ev(t->a[0]); if (t->k == EK::Attribute) { a = attr(o, t->s); } else { i = ev(t->a[1]); a = get_item(o, i); } }
        IVal b = ev(s->value), r;
        if (a.k == VK::List && s->name == "Add") { extend(a, b); r = a; } else r = arith(s->name, a, b);
        if (t->k == EK::Name) assign(t, r); else if (t->k == EK::Attribute) set_attr(o, t->s, r); else set_item(o, i, r);
        return Norm;
      }
      case SK::If: return truth(ev(s->value)) ? block(s->body, ret) : block(s->orelse, ret);
      case SK::While:
        for (;;) { line = s->line; if (!truth(ev(s->value))) return Norm; Flow f = block(s->body, ret); if (f == Brk) return Norm; if (f == Ret) return Ret; if (!TARO_FAULT("interp.no_step")) step(); }
      case SK::For: {
        auto it = iter(ev(s->value)); IVal x;
        for (;;) { line = s->line; if (!it(&x)) return Norm; assign(s->target, x); Flow f = block(s->body, ret); if (f == Brk) return Norm; if (f == Ret) return Ret; step(); }
      }
      case SK::Break: return Brk; case SK::Continue: return Cont; case SK::Pass: case SK::Global: case SK::Import: case SK::FunctionDef: case SK::ClassDef: return Norm;
      case SK::Return: if (is_forward(s->value)) *ret = walk(*fr->path); else *ret = s->value ? ev(s->value) : IVal(); return Ret;
      case SK::Raise: {
        if (!s->value) { IVal v; v.k = VK::Inst; v.p = handling.back(); throw PyExc{v}; }
        IVal v; ICls* c = s->value->k == EK::Name && !is_var(s->value->s) ? find_class(fr->script, s->value->s) : nullptr;
        if (c) { v = blank(c); ICls* ow = nullptr; if (Stmt* m = method(c, "__init__", &ow)) { vector<IVal> a; call_method_of(ow, m, v, a); } } else v = ev(s->value);
        stamp(v); throw PyExc{v};
      }
      case SK::Assert: { if (truth(ev(s->value))) return Norm; IVal v = make_exc(bclasses["AssertionError"], s->ann != nullptr, s->ann ? str(ev(s->ann)) : ""); stamp(v); throw PyExc{v}; }
      case SK::Delete:
        for (auto* t : s->targets) {
          IVal o = ev(t->a[0]), i = ev(t->a[1]);
          if (o.k == VK::None) raise("TypeError", "'NoneType' object does not support item deletion");
          if (o.k == VK::List) { i64 k = index_of(i, o.p->v.size()); if (k < 0) raise("IndexError", "list assignment index out of range"); o.p->v.erase(o.p->v.begin() + k); }
          else if (!ddel(o.p, i, nullptr)) key_error(i);
        }
        return Norm;
      case SK::Try: {
        Flow f = Norm;
        auto fin = [&](Flow cur, IVal* r) { if (s->finally.empty()) return cur; IVal r2; int l0 = line; (void)l0; Flow g = block(s->finally, &r2); if (g != Norm) { if (g == Ret) *r = r2; return g; } return cur; };
        int d0 = depth; Frame* f0 = fr; size_t c0 = fr->comps.size(), h0 = handling.size();
        auto restore = [&] { depth = d0; fr = f0; fr->comps.resize(c0); handling.resize(h0); };
        try {
          bool ok = false;
          try { f = block(s->body, ret); ok = true; }
          catch (PyExc& x) {
            restore(); Except* hit = nullptr;
            for (auto& h : s->handlers) {
              if (!h.type) { hit = &h; break; }
              vector<Expr*> ts = h.type->k == EK::Tuple ? h.type->a : vector<Expr*>{h.type};
              for (auto* t : ts) { ICls* c = find_class(fr->script, t->s); for (ICls* k = x.v.p->cls; k && !hit; k = k->base) if (k == c) hit = &h; }
              if (hit) break;
            }
            if (!hit) throw;
            if (!hit->name.empty()) assign_name(hit->name, x.v);
            handling.push_back(x.v.p);
            f = block(hit->body, ret);
            handling.resize(h0);
          }
          if (ok && f == Norm && !s->orelse.empty()) f = block(s->orelse, ret);
        } catch (PyExc& x) {
          restore(); if (s->finally.empty()) throw;
          PyExc keep = x; IVal r2; Flow g = fin(Norm, &r2); if (g == Norm && !TARO_FAULT("interp.finally_swallows")) throw keep; *ret = r2; return g;
        }
        return fin(f, ret);
      }
    }
    return Norm;
  }
  void assign_name(const string& n, const IVal& v) { Expr t; t.k = EK::Name; t.s = n; assign(&t, v); }

  // ---- engine interface ----
  void report(const PyExc& x) {
    string m; try { m = str(x.v); } catch (PyExc&) { m = "<exception str() failed>"; } catch (Limit&) { m = "<exception str() failed>"; }
    w.trace(error_lines(x.v.p->cls->name, m, x.v.p->exc_pos_file, x.v.p->exc_line, x.v.p->exc_func));
  }
  string lim_file; int lim_line = 0; string lim_func;
  void begin_event() override { steps = heap = 0; }
  template <class F> bool guarded(F f) {
    Frame top; top.script = 0; top.func = "<engine>"; bool err = false;
    try { f(); }
    catch (PyExc& x) { depth = 0; handling.clear(); Frame t2; t2.script = 0; t2.func = "<engine>"; t2.target = scr.empty() ? 0 : scr[0].obj; fr = &t2; report(x); err = true; }
    catch (Limit& l) { w.trace("! " + l.what); err = true; }
    fr = nullptr; depth = 0; handling.clear(); return err;
  }
  bool start() override {
    for (size_t i = 0; i < scr.size(); i++) {
      bool e = guarded([&] {
        Frame f; f.script = (u32)i; f.func = "<script>"; f.target = scr[i].obj; f.anchor = anchor_for(scr[i].obj, NONE, false); Frame* keep = fr; fr = &f;
        Depth d(*this, &f); IVal r;
        for (auto* st : scr[i].m->body) if (st->k == SK::Assign || st->k == SK::AnnAssign) stmt(st, &r);
        (void)keep;
      });
      if (e) return false;
    }
    return true;
  }
  Sent send(u32 target, const string& msg, const vector<InputArg>& args) override {
    Sent r; vector<IVal> a;
    auto sg = sigs.find(msg); if (sg != sigs.end()) { string t; for (auto& x : args) t += x.t; if (t != sg->second) { w.trace("! bad arguments for " + msg); r.error = true; return r; } }
    for (auto& x : args) a.push_back(x.t == 'i' ? vint(x.i) : x.t == 'f' ? vflt(x.f) : x.t == 'b' ? vbool(x.i) : vstr(x.s));
    r.error = guarded([&] { Frame f; f.script = 0; f.func = "<engine>"; if (!scr.empty()) fr = &f; send_msg_top(target, msg, a, &r.engine); });
    return r;
  }
  void send_msg_top(u32 t, const string& m, vector<IVal>& a, bool* reached) {
    Path p; p.m = {m, t, anchor_for(t, NONE, false), a, t}; p.reached = reached;
    for (;;) {
      u32 o = path_next(p);
      if (o == NONE) { if (!*reached) *reached = true; if (!engine_msg(m)) raise_top(m); return; }
      for (size_t i = 0; i < scr.size(); i++) if (scr[i].obj == o) { auto it = scr[i].funcs.find(m); if (it != scr[i].funcs.end()) {
        run_handler((u32)i, it->second, &p); return; } }
    }
  }
  [[noreturn]] void raise_top(const string& m) { IVal v = make_exc(bclasses["TaroError"], true, "no handler for message '" + m + "'"); v.p->exc_set = true; v.p->exc_pos_file = "engine"; v.p->exc_line = 0; v.p->exc_func = "send"; throw PyExc{v}; }
  // ---- state dump of script values ----
  // Containers and instances are written once, as numbered objects in order of discovery, so shared and cyclic data need no recursion.
  std::map<const IObj*, int> seen_; vector<P> queue_;
  string enc_val(const IVal& v) {
    switch (v.k) {
      case VK::None: return "None"; case VK::Bool: return v.i ? "True" : "False"; case VK::Int: return std::to_string(v.i); case VK::Float: return float_repr(v.f); case VK::Str: return str_repr(v.p->s);
      case VK::Obj: { u32 i = World::h_idx(v.i), c = World::h_card(v.i); return "<" + string(kind_name(w.objs[i].kind)) + " " + w.path(i) + (c == NONE ? "" : "@" + w.objs[c].id) + ">"; }
      case VK::Tuple: { string o = "("; for (size_t i = 0; i < v.p->v.size(); i++) o += (i ? ", " : "") + enc_val(v.p->v[i]); return o + ")"; }
      default: break;
    }
    auto it = seen_.find(v.p.get());
    if (it == seen_.end()) { it = seen_.insert({v.p.get(), (int)seen_.size() + 1}).first; queue_.push_back(v.p); kinds_.push_back(v.k); }
    return "@" + std::to_string(it->second);
  }
  vector<VK> kinds_;
  string enc_obj(const IVal& v) {
    string o;
    if (v.k == VK::List) { o += "["; for (size_t i = 0; i < v.p->v.size(); i++) o += (i ? ", " : "") + enc_val(v.p->v[i]); return o + "]"; }
    if (v.k == VK::Dict) { o += "{"; bool f = true; for (size_t i = 0; 2 * i < v.p->v.size(); i++) if (v.p->alive[i]) { o += (f ? "" : ", ") + enc_val(v.p->v[2*i]) + ": " + enc_val(v.p->v[2*i+1]); f = false; } return o + "}"; }
    o += (v.p->cls->def ? w.path(scr[v.p->cls->script].obj) : "") + ":" + v.p->cls->name + "("; bool f = true;
    if (v.p->cls->exc) {
      if (!v.p->v.empty()) { o += "#msg " + str_repr(v.p->v[0].p->s); f = false; }
      if (v.p->exc_pre) { o += string(f ? "" : ", ") + "#pre"; f = false; }
      if (v.p->exc_set) { o += string(f ? "" : ", ") + "#at " + str_repr(path_base(v.p->exc_pos_file) + ":" + std::to_string(v.p->exc_line) + ":" + v.p->exc_func); f = false; }
    }
    for (auto& a : v.p->attr) { o += (f ? "" : ", ") + a.first + "=" + enc_val(a.second); f = false; }
    return o + ")";
  }
  // ---- reading values back: an independent reader of the same notation ----
  struct Rd { const string& s; size_t i = 0; bool bad = false; char c() const { return i < s.size() ? s[i] : 0; } void sp() { while (c() == ' ' || c() == ',') i++; } bool eat(const string& t) { if (i <= s.size() && s.compare(i, t.size(), t) == 0) { i += t.size(); return true; } return false; } };
  vector<IVal> objs_;
  string rd_str(Rd& r) {
    string o; char q = r.c(); if (q != '\'' && q != '"') { r.bad = true; return o; }
    r.i++;
    while (r.c() && r.c() != q) {
      if (r.c() != '\\') { o += r.s[r.i++]; continue; }
      r.i++; char e = r.c(); r.i++; int n = e == 'x' ? 2 : e == 'u' ? 4 : e == 'U' ? 8 : 0;
      if (n) { u32 v = r.i < r.s.size() ? (u32)strtoul(r.s.substr(r.i, (size_t)n).c_str(), nullptr, 16) : 0; r.i += (size_t)n; if (v > 0x10FFFF || (v >= 0xD800 && v < 0xE000)) r.bad = true; else utf8_append(o, v); }
      else o += e == 'n' ? '\n' : e == 'r' ? '\r' : e == 't' ? '\t' : e;
    }
    r.i++; if (!utf8_valid(o)) r.bad = true;
    return o;
  }
  IVal rd(Rd& r) {
    r.sp(); if (r.bad) return IVal();
    if (r.eat("None")) return IVal();
    if (r.eat("True")) return vbool(true);
    if (r.eat("False")) return vbool(false);
    char c = r.c();
    if (c == '\'' || c == '"') return vstr(rd_str(r));
    if (c == '(') { r.i++; vector<IVal> v; for (;;) { r.sp(); if (r.eat(")")) return vtuple(v); if (!r.c() || r.bad) { r.bad = true; return IVal(); } v.push_back(rd(r)); } }
    if (c == '@') { r.i++; size_t n = 0; while (r.c() >= '0' && r.c() <= '9') n = n * 10 + (size_t)(r.s[r.i++] - '0'); if (!n || n > objs_.size()) { r.bad = true; return IVal(); } return objs_[n - 1]; }
    if (c == '<') { size_t e = r.s.find('>', r.i), b = r.s.find(' ', r.i); if (e == string::npos || b == string::npos || b > e) { r.bad = true; return IVal(); } string p = r.s.substr(b + 1, e - b - 1), card; r.i = e + 1; size_t q = p.find('@'); if (q != string::npos) { card = p.substr(q + 1); p = p.substr(0, q); } u32 o = w.by_path_any(p); if (o == NONE) { r.bad = true; return IVal(); } u32 cd = NONE; if (!card.empty()) cd = w.by_path_any(w.path(w.stack_of(o)) + "/" + card); return vobj(World::handle(o, cd)); }
    size_t b = r.i; while (r.c() && !strchr(",)]}: ", r.c())) r.i++;
    string t = r.s.substr(b, r.i - b); i64 n; double d; if (parse_int(t, &n) == ParseNum::Ok) return vint(n); if (parse_float(t, &d)) return vflt(d); r.bad = true; return IVal();
  }
  bool restore(const vector<VarOut>& vs, string* err) override {
    objs_.clear(); bool bad = false; size_t used = 0;
    for (auto& v : vs) if (v.owner == "object") {          // shells first: objects refer to each other
      IVal o; o.p = std::make_shared<IObj>(); o.k = v.value.empty() ? VK::None : v.value[0] == '[' ? VK::List : v.value[0] == '{' ? VK::Dict : VK::Inst;
      if (o.k == VK::Inst) { size_t e = v.value.find('('); string nm = v.value.substr(0, e); for (auto& c : classes) if ((c->def ? w.path(scr[c->script].obj) : "") + ":" + c->name == nm) o.p->cls = c.get(); if (!o.p->cls) bad = true; }
      objs_.push_back(o);
    }
    size_t k = 0;
    if (!bad) for (auto& v : vs) if (v.owner == "object") {
      IVal o = objs_[k++]; Rd r{v.value};
      if (o.k == VK::List) { r.i = 1; for (;;) { r.sp(); if (r.eat("]") || !r.c() || r.bad) break; o.p->v.push_back(rd(r)); } }
      else if (o.k == VK::Dict) { r.i = 1; for (;;) { r.sp(); if (r.eat("}") || !r.c() || r.bad) break; IVal kk = rd(r); if (!r.eat(":")) { r.bad = true; break; } heap = 0; if (kk.k != VK::Int && kk.k != VK::Str) { r.bad = true; break; } dset(o.p, kk, rd(r)); } }
      else {
        r.i = v.value.find('(') + 1;
        for (;;) {
          r.sp(); if (r.eat(")") || !r.c() || r.bad) break;
          if (r.eat("#msg ")) { o.p->v.push_back(vstr(rd_str(r))); continue; }
          if (r.eat("#pre")) { o.p->exc_pre = true; continue; }
          if (r.eat("#at ")) { string q = rd_str(r); size_t x = q.find(':'), y = q.find(':', x + 1); if (y == string::npos) { r.bad = true; break; } o.p->exc_set = true; o.p->exc_pos_file = q.substr(0, x); o.p->exc_line = atoi(q.c_str() + x + 1); o.p->exc_func = q.substr(y + 1); continue; }
          size_t e = v.value.find('=', r.i); if (e == string::npos) { r.bad = true; break; }
          string f = v.value.substr(r.i, e - r.i); r.i = e + 1; o.p->attr[f] = rd(r);
        }
      }
      if (r.bad) bad = true;
      used++;
    }
    if (!bad) for (size_t i = 0; i <= scr.size(); i++) {
      vector<string> names; if (i < scr.size()) names = scr[i].var_names; else for (auto& g : globals) names.push_back(g.first);
      string owner = i < scr.size() ? w.path(scr[i].obj) : "global";
      for (auto& n : names) {
        const VarOut* hit = nullptr; for (auto& v : vs) if (v.owner == owner && v.name == n) hit = &v;
        if (!hit) { *err = "the image has no value for " + n; return false; }
        used++; if (hit->value == "<unset>") { scr[i].vars.erase(n); continue; }
        Rd r{hit->value}; IVal v = rd(r); if (r.bad || r.i != hit->value.size() || (fits_ && !fits_(owner, n, v))) { bad = true; break; }
        if (i < scr.size()) scr[i].vars[n] = v; else globals[n] = v;
      }
    }
    if (bad || used != vs.size()) { *err = "the image's values do not fit this program"; return false; }
    return true;
  }
  VarCheck fits_; string hash_; string program_hash() override { return hash_; }
  vector<VarOut> vars() override {
    seen_.clear(); queue_.clear(); kinds_.clear(); vector<VarOut> o;
    for (auto& s : scr) { vector<string> n = s.var_names; std::sort(n.begin(), n.end()); for (auto& x : n) { auto it = s.vars.find(x); o.push_back({w.path(s.obj), x, it == s.vars.end() ? "<unset>" : enc_val(it->second)}); } }
    for (auto& g : globals) o.push_back({"global", g.first, enc_val(g.second)});
    for (size_t i = 0; i < queue_.size(); i++) { IVal v; v.k = kinds_[i]; v.p = queue_[i]; o.push_back({"object", std::to_string(i + 1), enc_obj(v)}); }
    return o;
  }
};
Engine* make_interp(World& w, const vector<Module*>& mods, const std::map<string, char>& gd, const std::map<string, string>& sigs, Observer obs, VarCheck fits, const string& hash) { auto* i = new Interp(w, mods, gd, sigs, obs); i->hash_ = hash; i->fits_ = fits; return i; }
}  // namespace taro

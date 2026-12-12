#include "lang/sema.h"
#include "lang/paint_sigs.h"
#include "lang/reserved.h"
#include <algorithm>
#include <cstring>
#include <functional>
namespace taro {
const char* const kEngineMessages[] = {"open_stack","close_stack","open_background","close_background","open_card","close_card","new_card","delete_card","mouse_down","mouse_still_down","mouse_up","mouse_enter","mouse_within","mouse_leave","key_down","return_key","tab_key","open_field","close_field","exit_field","idle",nullptr};
// A word that may be called: built-in functions, conversion types and language words.
bool is_builtin_name(const string& n) { Rw k = reserved_word(n); return k == Rw::Function || k == Rw::Type || k == Rw::Special || k == Rw::Object || k == Rw::Forbidden; }
static const std::set<string> kDunders = {"__init__","__str__","__repr__","__eq__","__lt__","__le__","__gt__","__ge__","__len__","__contains__","__getitem__","__setitem__","__add__","__sub__","__mul__","__truediv__","__floordiv__","__mod__","__neg__"};

// ---- types ----
static Type* find(Type* t) { while (t->k == TK::Var && t->link) t = t->link; return t; }
Type* resolve(Type* t) { if (!t) return nullptr; t = find(t); while (t->k == TK::Var && t->bound) t = find(t->bound); return t; }
static const char* obj_text(int k) { static const char* n[] = {"Stack", "Background", "Card", "Button", "Field"}; return k < 0 ? "Object" : n[k]; }
static string ttext(Type* t, int depth) {
  t = resolve(t);
  if (!t) return "?";
  if (depth > 8) return "...";
  switch (t->k) {
    case TK::Var: return "?"; case TK::None: return "None"; case TK::Int: return "int"; case TK::Float: return "float"; case TK::Bool: return "bool"; case TK::Str: return "str";
    case TK::List: return "list[" + ttext(t->a[0], depth + 1) + "]";
    case TK::Dict: return "dict[" + ttext(t->a[0], depth + 1) + ", " + ttext(t->a[1], depth + 1) + "]";
    case TK::Tuple: { string o = "tuple["; for (size_t i = 0; i < t->a.size(); i++) o += (i ? ", " : "") + ttext(t->a[i], depth + 1); return o + (t->a.empty() ? "()]" : "]"); }
    case TK::Opt: return ttext(t->a[0], depth + 1) + " | None";
    case TK::Class: return t->cls->name; case TK::Obj: return obj_text(t->obj);
    case TK::Iter: return "iterable of " + ttext(t->a[0], depth + 1);
  }
  return "?";
}
string type_text(Type* t) { return ttext(t, 0); }
bool type_eq(Type* a, Type* b) {
  a = resolve(a); b = resolve(b);
  if (a == b) return true;
  if (!a || !b || a->k != b->k || a->k == TK::Var) return false;
  if (a->k == TK::Class) return a->cls == b->cls;
  if (a->k == TK::Obj) return a->obj == b->obj;
  if (a->a.size() != b->a.size()) return false;
  for (size_t i = 0; i < a->a.size(); i++) if (!type_eq(a->a[i], b->a[i])) return false;
  return true;
}
FuncInfo* ClassInfo::method(const string& n) const { for (const ClassInfo* c = this; c; c = c->base) { auto it = c->methods.find(n); if (it != c->methods.end()) return it->second; } return nullptr; }
FieldInfo* ClassInfo::field(const string& n) const { for (const ClassInfo* c = this; c; c = c->base) for (auto* f : c->fields) if (f->name == n) return f; return nullptr; }
int ClassInfo::field_count() const { return (base ? base->field_count() : 0) + (int)fields.size(); }
int ClassInfo::field_index(const string& n) const {
  if (base) { int i = base->field_index(n); if (i >= 0) return i; }
  int b = base ? base->field_count() : 0; for (size_t i = 0; i < fields.size(); i++) if (fields[i]->name == n) return b + (int)i;
  return -1;
}
bool ClassInfo::derives(const ClassInfo* b) const { for (const ClassInfo* c = this; c; c = c->base) if (c == b) return true; return false; }

// ---- implementation ----
struct Sema::Impl {
  Sema& S; Diags& d; bool report = false, changed = false;
  FuncInfo* fn = nullptr; ScriptInfo* sc = nullptr;
  struct Flow { std::map<string, Type*> nar; std::set<string> def; bool dead = false; };
  Flow fl; vector<std::map<string, LocalVar*>*> comps; int init_line = 0;
  struct Loop { vector<Flow>* breaks; vector<Flow>* conts; };
  vector<Loop> loops; int try_depth = 0; int handler_depth = 0;
  Impl(Sema& s) : S(s), d(s.d) {}

  // ---- helpers ----
  Type* mk(TK k, vector<Type*> a = {}) { S.types.push_back({k, std::move(a)}); return &S.types.back(); }
  Type* var() { return mk(TK::Var); }
  Type* fixed(Type* t) { Type* v = var(); v->bound = t; v->fixed = true; return v; }
  Type* cls_t(ClassInfo* c) { Type* t = mk(TK::Class); t->cls = c; return t; }
  Type* obj_t(int k) { Type* t = mk(TK::Obj); t->obj = k; return t; }
  Type* opt(Type* t) { t = resolve(t); if (t->k == TK::Opt || t->k == TK::None || t->k == TK::Var) return t->k == TK::None ? t : t; return mk(TK::Opt, {t}); }
  bool unk(Type* t) { t = resolve(t); return !t || t->k == TK::Var; }
  Type* U() { return var_unknown; }
  Type* var_unknown = nullptr;
  Pos ps(int l, int c) { return script_pos(*sc->src, l, c); }
  Pos ps(const Expr* e) { return ps(e->line, e->col); }
  Type* err(const Expr* e, const char* code, const string& m) { if (report) d.error(ps(e), code, m); return U(); }
  void err(const Stmt* e, const char* code, const string& m) { if (report) d.error(ps(e->line, e->col), code, m); }
  void hard(const Pos& p, const char* code, const string& m) { d.error(p, code, m); }
  ExprInfo& I(const Expr* e) { return S.info[e->id]; }
  bool numeric(Type* t) { t = resolve(t); return t->k == TK::Int || t->k == TK::Float; }
  bool isk(Type* t, TK k) { return resolve(t)->k == k; }

  bool occurs(Type* v, Type* t, int depth = 0) {
    t = find(t); if (t == v) return true;
    if (depth > 40) return true;
    if (t->k == TK::Var) return t->bound && occurs(v, t->bound, depth + 1);
    if (t->k == TK::Class || t->k == TK::Obj) return false;
    for (auto* x : t->a) if (occurs(v, x, depth + 1)) return true;
    return false;
  }
  ClassInfo* common(ClassInfo* a, ClassInfo* b) { for (ClassInfo* c = a; c; c = c->base) if (b->derives(c)) return c; return nullptr; }
  // Least common type, or null when there is none.
  Type* join(Type* a, Type* b) {
    a = resolve(a); b = resolve(b);
    if (a == b) return a;
    if (a->k == TK::Var) return b;
    if (b->k == TK::Var) return a;
    if (a->k == TK::None && b->k == TK::None) return a;
    if (a->k == TK::Iter || b->k == TK::Iter) return nullptr;
    if (a->k == TK::None) return opt(b);
    if (b->k == TK::None) return TARO_FAULT("sema.none_vanishes") ? a : opt(a);
    if (a->k == TK::Opt || b->k == TK::Opt) {
      Type* x = a->k == TK::Opt ? resolve(a->a[0]) : a; Type* y = b->k == TK::Opt ? resolve(b->a[0]) : b;
      Type* j = join(x, y); if (!j) return nullptr;
      if (a->k == TK::Opt && j == x) return a;
      return opt(j);
    }
    if (a->k != b->k) return nullptr;
    switch (a->k) {
      case TK::List: case TK::Dict: case TK::Tuple:
        if (a->a.size() != b->a.size()) return nullptr;
        for (size_t i = 0; i < a->a.size(); i++) if (!unify(a->a[i], b->a[i])) return nullptr;
        return a;
      case TK::Class: { ClassInfo* c = common(a->cls, b->cls); if (!c) return nullptr; return c == a->cls ? a : c == b->cls ? b : cls_t(c); }
      case TK::Obj: return a->obj == b->obj ? a : a->obj < 0 ? a : b->obj < 0 ? b : obj_t(-1);
      default: return a;
    }
  }
  bool set_bound(Type* v, Type* t) {
    if (occurs(v, t)) return false;
    if (!v->bound || !(v->bound == t)) { v->bound = t; changed = true; }
    return true;
  }
  bool unify(Type* a, Type* b) {
    a = find(a); b = find(b);
    if (a == b) return true;
    if (a->k == TK::Var && b->k == TK::Var) {
      if (a->fixed && b->fixed) return type_eq(a->bound, b->bound) || unify(a->bound, b->bound);
      if (b->fixed) std::swap(a, b);
      if (a->fixed) { if (b->bound && !assignable(b->bound, a->bound)) return false; b->link = a; changed = true; return true; }
      Type* j = a->bound && b->bound ? join(a->bound, b->bound) : a->bound ? a->bound : b->bound;
      if (a->bound && b->bound && !j) return false;
      a = find(a); b = find(b); if (a == b) return true;
      if (j && (occurs(a, j) || occurs(b, j))) return false;
      b->link = a; a->bound = j; changed = true; return true;
    }
    if (b->k == TK::Var) std::swap(a, b);
    if (a->k == TK::Var) {
      if (a->fixed) return type_eq(a->bound, b) || unify(a->bound, b);
      if (a->bound && !assignable(a->bound, b)) return false;
      if (occurs(a, b)) return false;
      a->bound = b; a->fixed = true; changed = true; return true;
    }
    if (a->k != b->k) return false;
    if (a->k == TK::Class) return a->cls == b->cls;
    if (a->k == TK::Obj) return a->obj == b->obj;
    if (a->a.size() != b->a.size()) return false;
    for (size_t i = 0; i < a->a.size(); i++) if (!unify(a->a[i], b->a[i])) return false;
    return true;
  }
  bool assignable(Type* f, Type* t) {
    f = resolve(f); t = resolve(t);
    if (f == t || f->k == TK::Var || t->k == TK::Var) return f->k != TK::Iter;
    if (f->k == TK::Iter) return false;
    if (t->k == TK::Opt) { if (f->k == TK::None) return true; if (f->k == TK::Opt) return assignable(f->a[0], t->a[0]); return assignable(f, t->a[0]); }
    if (f->k != t->k) return false;
    switch (f->k) {
      case TK::Class: return f->cls->derives(t->cls);
      case TK::Obj: return t->obj < 0 || t->obj == f->obj;
      case TK::List: case TK::Dict: case TK::Tuple: if (f->a.size() != t->a.size()) return false; for (size_t i = 0; i < f->a.size(); i++) if (!unify(f->a[i], t->a[i])) return false; return true;
      case TK::Opt: return false;
      default: return true;
    }
  }
  // A value of type `from` is stored into `cell`.
  bool flow(Type* from, Type* cell) {
    from = resolve(from); Type* c = find(cell);
    if (from->k == TK::Var) return true;
    if (from->k == TK::Iter) return false;
    if (c->k != TK::Var) return assignable(from, c);
    if (c->fixed) return assignable(from, c->bound);
    if (!c->bound) return set_bound(c, from);
    Type* j = join(c->bound, from);
    c = find(cell);
    if (!j) return false;
    if (c->bound != j && !type_eq(c->bound, j)) return set_bound(c, j);
    return true;
  }
  bool flow_at(const Expr* e, Type* from, Type* cell, const string& what) {
    if (flow(from, cell)) return true;
    Type *f = resolve(from), *t = resolve(cell);
    string hint;
    if (f->k == TK::Iter) { err(e, "T010", "this can only be looped over; wrap it in list(...) to keep it"); return false; }
    if (f->k == TK::Int && t->k == TK::Float) hint = " (write 1.0 or float(x); ints are not converted silently)";
    else if (f->k == TK::Opt && assignable(f->a[0], t)) hint = " (it may be None here; test 'is not None' first)";
    else if ((f->k == TK::Float && t->k == TK::Int)) hint = " (use int(x) or round(x))";
    err(e, "T001", what + " has type " + type_text(t) + ", but this is " + type_text(f) + hint);
    return false;
  }

  // ---- setup ----
  void builtin_class(const char* n, const char* base) {
    S.classes.emplace_back(); ClassInfo* c = &S.classes.back(); c->name = n; c->builtin = true; c->is_exc = true; c->id = (int)S.classes.size() - 1;
    if (base) { c->base = S.exc(base); c->base->subs.push_back(c); }
    S.builtin_classes.push_back(c);
  }
  ClassInfo* class_lookup(ScriptInfo* s, const string& n) {
    for (auto* x : s->chain) { auto it = x->classes.find(n); if (it != x->classes.end()) return it->second; }
    for (auto* c : S.builtin_classes) if (c->name == n) return c;
    return nullptr;
  }
  Type* annotation(Expr* e) {
    auto bad = [&](const string& m) { d.error(ps(e), "T002", m); return S.tNone; };
    switch (e->k) {
      case EK::None_: return S.tNone;
      case EK::Str: { if (e->s.find('"') != string::npos || e->s.find('\'') != string::npos) return bad("not a type"); Expr* q = parse_type_text(e->s, *sc->src, e->line, e->col, S.ids, sc->mod, d); return q ? annotation(q) : S.tNone; }
      case EK::Name: { Type* t = named(e, e->s); if (t) return t; if (e->s == "list" || e->s == "dict" || e->s == "tuple" || e->s == "Optional") return bad("'" + e->s + "' needs its element types, such as " + (e->s == "dict" ? "dict[str, int]" : e->s + "[int]")); return bad("unknown type '" + e->s + "'"); }
      case EK::BinOp:
        if (e->s == "BitOr") { Type* a = annotation(e->a[0]); Type* b = annotation(e->a[1]); if (a->k == TK::None) std::swap(a, b); if (b->k == TK::None) return TARO_FAULT("sema.none_vanishes") ? a : opt(a); return bad("only 'T | None' unions are supported"); }
        return bad("not a type");
      case EK::Subscript: {
        if (e->a[0]->k != EK::Name) return bad("not a type");
        const string& n = e->a[0]->s; Expr* ix = e->a[1];
        vector<Expr*> args; if (ix->k == EK::Tuple) args = ix->a; else args = {ix};
        if (n == "list" && args.size() == 1) return mk(TK::List, {annotation(args[0])});
        if (n == "Optional" && args.size() == 1) return opt(annotation(args[0]));
        if (n == "dict" && args.size() == 2) { Type* k = annotation(args[0]); if (k->k != TK::Int && k->k != TK::Str) return bad("dict keys must be int or str"); return mk(TK::Dict, {k, annotation(args[1])}); }
        if (n == "tuple" && !args.empty()) { vector<Type*> v; for (auto* x : args) v.push_back(annotation(x)); return mk(TK::Tuple, v); }
        return bad("unknown type '" + n + "[...]'");
      }
      default: return bad("not a type");
    }
  }
  Type* named(Expr*, const string& n) {
    if (n == "int") return S.tInt;
    if (n == "float") return S.tFloat;
    if (n == "bool") return S.tBool;
    if (n == "str") return S.tStr;
    if (n == "None") return S.tNone;
    for (int k = -1; k < 5; k++) if (n == obj_text(k)) return obj_t(k);
    if (ClassInfo* c = class_lookup(sc, n)) return cls_t(c);
    return nullptr;
  }
  MsgSig* msg(const string& n) {
    auto it = S.msg_by_name.find(n); if (it != S.msg_by_name.end()) return it->second;
    S.msgs.emplace_back(); MsgSig* m = &S.msgs.back(); m->name = n; m->id = (int)S.msgs.size() - 1; m->sig.ret = var(); S.msg_by_name[n] = m; return m;
  }
  FuncInfo* new_func(FK k, Stmt* st, ScriptInfo* s) {
    S.funcs.emplace_back(); FuncInfo* f = &S.funcs.back(); f->kind = k; f->def = st; f->script = s; f->name = st ? st->name : "<script>"; f->id = (int)S.funcs.size() - 1; return f;
  }
  LocalVar* add_local(FuncInfo* f, const string& n, Type* cell, bool param = false) {
    f->locals.push_back({n, cell, (int)f->locals.size(), param}); f->by_name[n] = &f->locals.back(); return &f->locals.back();
  }
  // names assigned in a body (not entering nested defs)
  void targets(Expr* e, std::set<string>& out) { if (e->k == EK::Name) out.insert(e->s); else if (e->k == EK::Tuple) for (auto* x : e->a) targets(x, out); }
  void assigned(const vector<Stmt*>& b, std::set<string>& out, std::set<string>* globs) {
    for (auto* s : b) {
      switch (s->k) {
        case SK::Assign: for (auto* t : s->targets) targets(t, out); break;
        case SK::AugAssign: case SK::AnnAssign: targets(s->target, out); break;
        case SK::For: targets(s->target, out); break;
        case SK::Global: if (globs) for (auto& n : s->names) globs->insert(n); break;
        default: break;
      }
      assigned(s->body, out, globs); assigned(s->orelse, out, globs); assigned(s->finally, out, globs);
      for (auto& h : s->handlers) { if (!h.name.empty()) out.insert(h.name); assigned(h.body, out, globs); }
    }
  }
  void collect_locals(FuncInfo* f) {
    std::set<string> as, gl; assigned(f->def->body, as, &gl);
    f->globals = gl;
    for (auto& n : gl) {
      if (f->by_name.count(n)) { d.error(script_pos(*f->script->src, f->def->line, f->def->col), "N010", "'" + n + "' is both a parameter and global"); continue; }
    }
    for (auto& n : as) {
      if (gl.count(n) || f->by_name.count(n)) continue;
      add_local(f, n, var());
    }
  }
  void find_nested(const vector<Stmt*>& b) {
    for (auto* s : b) {
      if (s->k == SK::FunctionDef) hard(ps(s->line, s->col), "P129", "a def inside a function is not supported");
      if (s->k == SK::ClassDef) hard(ps(s->line, s->col), "P130", "a class inside a function is not supported");
      if (s->k == SK::Import) hard(ps(s->line, s->col), "P131", "put 'import math' at the top of the script");
      find_nested(s->body); find_nested(s->orelse); find_nested(s->finally); for (auto& h : s->handlers) find_nested(h.body);
    }
  }
  void self_fields(ClassInfo* c, FuncInfo* m, const string& self, const vector<Stmt*>& b) {
    auto add = [&](Expr* e) {
      if (e->k != EK::Attribute || e->a[0]->k != EK::Name || e->a[0]->s != self) return;
      if (c->field(e->s)) return;
      S.fields.push_back({e->s, var(), nullptr, ps(e)}); c->fields.push_back(&S.fields.back());
    };
    std::function<void(Expr*)> tgt = [&](Expr* e) { if (e->k == EK::Tuple) for (auto* x : e->a) tgt(x); else add(e); };
    for (auto* s : b) {
      if (s->k == SK::Assign) for (auto* t : s->targets) tgt(t);
      if (s->k == SK::AnnAssign && s->target->k == EK::Attribute) { add(s->target); if (FieldInfo* f = c->field(s->target->s)) if (s->target->a[0]->k == EK::Name && s->target->a[0]->s == self) fix_cell(f->cell, annotation(s->ann), ps(s->target), "attribute '" + f->name + "'"); }
      if (s->k == SK::For) tgt(s->target);
      self_fields(c, m, self, s->body); self_fields(c, m, self, s->orelse); self_fields(c, m, self, s->finally); for (auto& h : s->handlers) self_fields(c, m, self, h.body);
    }
  }
  void fix_cell(Type* cell, Type* t, const Pos& p, const string& what) {
    Type* c = find(cell);
    if (c->k != TK::Var) { if (!type_eq(c, t)) hard(p, "T003", what + " is annotated differently elsewhere (" + type_text(c) + " and " + type_text(t) + ")"); return; }
    if (c->fixed) { if (!type_eq(c->bound, t)) hard(p, "T003", what + " is annotated differently elsewhere (" + type_text(c->bound) + " and " + type_text(t) + ")"); return; }
    c->bound = t; c->fixed = true;
  }
  void bind_params(FuncInfo* f, size_t skip) {
    Stmt* st = f->def;
    for (size_t i = skip; i < st->params.size(); i++) {
      auto& q = st->params[i];
      Type* cell = f->sig->params[i - skip];
      if (q.ann) fix_cell(cell, annotation(q.ann), ps(q.line, q.col), "parameter " + std::to_string(i - skip + 1) + " of '" + f->name + "'");
      add_local(f, q.name, cell, true);
      f->pnames.push_back(q.name); f->defaults.push_back(q.def);
      if (q.def && !const_expr(q.def)) hard(ps(q.def), "N012", "a default value must be a constant");
    }
    if (st->ann) fix_cell(f->sig->ret, annotation(st->ann), ps(st->ann), "the result of '" + f->name + "'");
  }
  bool const_expr(Expr* e) {
    switch (e->k) { case EK::None_: case EK::Bool: case EK::Int: case EK::Float: case EK::Str: return true; case EK::UnaryOp: return (e->s == "USub" || e->s == "UAdd") && (e->a[0]->k == EK::Int || e->a[0]->k == EK::Float); default: return false; }
  }

  // Names other scripts can see may not be reserved words. Names local to a handler may reuse built-in names, as in Python. See reserved.def.
  void clash(const string& n, const Pos& p, bool local_name, const char* use) { if (local_name ? reserved_everywhere(n) : reserved_word(n) != Rw::None) hard(p, "R001", reserved_message(n, use)); }
  void names_target(Expr* e, bool local_name, const char* use) {
    if (e->k == EK::Name) clash(e->s, ps(e), local_name, use);
    else if (e->k == EK::Tuple) for (auto* x : e->a) names_target(x, local_name, use);
  }
  void names_in(const vector<Stmt*>& b, bool in_class, bool in_func) {
    for (auto* s : b) {
      const char* var = in_func ? "the name of a variable" : "the name of a script variable";
      if (!in_class) switch (s->k) {
        case SK::Assign: for (auto* t : s->targets) names_target(t, in_func, var); break;
        case SK::AnnAssign: case SK::AugAssign: names_target(s->target, in_func, var); break;
        case SK::For: names_target(s->target, in_func, "the name of a loop variable"); break;
        case SK::FunctionDef: clash(s->name, ps(s->nline, s->ncol), false, "the name of a handler"); break;
        case SK::Global: for (size_t i = 0; i < s->names.size(); i++) clash(s->names[i], ps(s->npos[i].first, s->npos[i].second), false, "the name of a global"); break;
        default: break;
      }
      if (s->k == SK::ClassDef) clash(s->name, ps(s->nline, s->ncol), false, "the name of a class");
      if (s->k == SK::FunctionDef) for (auto& q : s->params) clash(q.name, ps(q.line, q.col), true, "the name of a parameter");
      bool fn_body = in_func || s->k == SK::FunctionDef;
      for (auto& h : s->handlers) { if (!h.name.empty()) clash(h.name, ps(h.nline, h.ncol), fn_body, "the name of an exception variable"); names_in(h.body, false, fn_body); }
      names_in(s->body, s->k == SK::ClassDef, fn_body); names_in(s->orelse, false, fn_body); names_in(s->finally, false, fn_body);
    }
  }
  bool setup() {
    Project& P = S.prj;
    const World& W = P.world;
    for (size_t i = 0; i < P.scripts.size(); i++) {
      S.scripts.emplace_back(); ScriptInfo& s = S.scripts.back(); s.src = &P.scripts[i]; s.obj = P.scripts[i].obj; s.index = (int)i;
      parse(P.scripts[i], S.ids, &s.mod, d);
    }
    if (!d.ok()) return false;
    for (auto& s : S.scripts) { sc = &s; names_in(s.mod.body, false, false); for (auto& e : s.mod.exprs) for (auto& c : e->comps) names_target(c.target, true, "the name of a comprehension variable"); }
    if (!d.ok()) return false;
    S.info.resize(S.ids.expr + 1);
    // visibility chains
    for (auto& s : S.scripts) {
      const Obj& o = W.objs[s.obj];
      s.chain.push_back(&s);
      auto add = [&](u32 ob) { if (ob == NONE) return; for (auto& x : S.scripts) if (x.obj == ob && std::find(s.chain.begin(), s.chain.end(), &x) == s.chain.end()) s.chain.push_back(&x); };
      if (o.kind == K_BUTTON || o.kind == K_FIELD) add(o.owner);
      u32 bg = W.bg_of(s.obj); add(bg); add(W.stack_of(s.obj)); add(W.home);
    }
    for (const char* const* m = kEngineMessages; *m; m++) { MsgSig* s = msg(*m); s->engine = true; s->arity = 0; s->sig.ret->bound = S.tNone; s->sig.ret->fixed = true; if (!strcmp(*m, "key_down")) { s->arity = 1; s->sig.params.push_back(fixed(S.tStr)); } }
    // classes first (names), then bases, then members
    for (auto& s : S.scripts) { sc = &s;
      for (auto* st : s.mod.body) if (st->k == SK::ClassDef) {
        if (s.classes.count(st->name)) { hard(ps(st->line, st->col), "N001", "class '" + st->name + "' is defined twice"); continue; }
        S.classes.emplace_back(); ClassInfo* c = &S.classes.back(); c->name = st->name; c->def = st; c->script = &s; c->id = (int)S.classes.size() - 1; s.classes[st->name] = c;
      } }
    if (!d.ok()) return false;
    for (auto& c : S.classes) if (c.def) {
      sc = c.script;
      for (auto* x : c.script->chain) if (x != c.script && x->classes.count(c.name)) hard(ps(c.def->line, c.def->col), "N001", "class '" + c.name + "' already exists in an enclosing script");
      if (!c.def->targets.empty()) {
        Expr* b = c.def->targets[0];
        if (b->k != EK::Name) { hard(ps(b), "N003", "the base class must be a class name"); continue; }
        c.base = class_lookup(c.script, b->s);
        if (!c.base) { hard(ps(b), "N003", "unknown base class '" + b->s + "'"); continue; }
        if (c.base->script == c.script && c.base->def->line >= c.def->line) { hard(ps(b), "N004", "base class '" + b->s + "' must be defined first"); c.base = nullptr; continue; }
        c.base->subs.push_back(&c);
      }
    }
    if (!d.ok()) return false;
    for (auto& c : S.classes) { int n = 0; for (ClassInfo* b = c.base; b; b = b->base) if (++n > 1000) { hard({}, "N004", "class cycle"); return false; } }
    for (auto& c : S.classes) for (ClassInfo* b = c.base; b; b = b->base) if (b->is_exc) c.is_exc = true;
    // script level
    for (auto& s : S.scripts) { sc = &s;
      for (size_t i = 0; i < s.mod.body.size(); i++) {
        Stmt* st = s.mod.body[i];
        auto declare = [&](Expr* t, Expr* ann) {
          if (t->k != EK::Name) { hard(ps(t), "N005", "only names can be assigned at script level"); return; }
          if (s.vars.count(t->s)) { if (ann) hard(ps(t), "N006", "script variable '" + t->s + "' is declared twice"); return; }
          S.vars.emplace_back(); VarInfo* v = &S.vars.back(); v->name = t->s; v->cell = var(); v->pos = ps(t); v->script = &s; v->index = (int)S.vars.size() - 1; v->owner = W.path(s.obj);
          if (ann) { v->cell->bound = annotation(ann); v->cell->fixed = true; }
          s.vars[t->s] = v;
        };
        switch (st->k) {
          case SK::Assign: { std::set<string> ns; bool okk = true; for (auto* t : st->targets) { std::function<void(Expr*)> go = [&](Expr* e) { if (e->k == EK::Tuple) { for (auto* x : e->a) go(x); } else declare(e, nullptr); }; go(t); } (void)ns; (void)okk; break; }
          case SK::AnnAssign: declare(st->target, st->ann); if (!st->value) hard(ps(st->line, st->col), "N007", "a script variable needs a starting value"); break;
          case SK::FunctionDef: {
            if (s.funcs.count(st->name)) { hard(ps(st->line, st->col), "N001", "'" + st->name + "' is defined twice in this script"); break; }
            bool priv = st->name[0] == '_'; FuncInfo* f = new_func(priv ? FK::Private : FK::Handler, st, &s); s.funcs[st->name] = f;
            if (priv) { S.sigs.emplace_back(); f->sig = &S.sigs.back(); f->sig->ret = var(); for (size_t k = 0; k < st->params.size(); k++) f->sig->params.push_back(var()); }
            else {
              MsgSig* m = msg(st->name); f->msg = m; f->sig = &m->sig; m->handlers.push_back(f);
              if (m->arity < 0) { m->arity = (int)st->params.size(); m->first = ps(st->line, st->col); for (size_t k = 0; k < st->params.size(); k++) m->sig.params.push_back(var()); }
              else if (m->arity != (int)st->params.size() && !TARO_FAULT("sema.arity")) { hard(ps(st->line, st->col), "M001", "message '" + st->name + "' has " + std::to_string(m->arity) + " parameter(s)" + (m->engine ? "" : " at " + m->first.file + ":" + std::to_string(m->first.line)) + ", but " + std::to_string(st->params.size()) + " here; all handlers of a message must agree"); f->sig = nullptr; break; }
              for (auto& q : st->params) if (q.def) hard(ps(q.line, q.col), "M002", "message handlers cannot have default values (private '_' functions and methods can)");
            }
            break;
          }
          case SK::ClassDef: break;
          case SK::Import: s.math = true; break;
          case SK::Pass: break;
          case SK::Expr: if (st->value->k == EK::Str) break; [[fallthrough]];
          default: hard(ps(st->line, st->col), "N008", "only variables, handlers, classes and 'import math' are allowed at script level; put this inside a handler");
        }
      }
    }
    if (!d.ok()) return false;
    for (auto& s : S.scripts) { sc = &s; for (auto& v : s.vars) { if (s.funcs.count(v.first)) hard(v.second->pos, "N001", "'" + v.first + "' is both a variable and a handler"); if (s.classes.count(v.first)) hard(v.second->pos, "N001", "'" + v.first + "' is both a variable and a class"); } }
    // class members
    for (auto& c : S.classes) if (c.def) {
      sc = c.script;
      for (auto* st : c.def->body) {
        switch (st->k) {
          case SK::Pass: break;
          case SK::Expr: if (st->value->k == EK::Str) break; hard(ps(st->line, st->col), "N009", "only attributes and methods are allowed in a class body"); break;
          case SK::AnnAssign: case SK::Assign: {
            Expr* t = st->k == SK::Assign ? st->targets[0] : st->target;
            if (t->k != EK::Name || (st->k == SK::Assign && st->targets.size() > 1)) { hard(ps(t), "N009", "only attributes and methods are allowed in a class body"); break; }
            bool own = false; for (auto* f : c.fields) if (f->name == t->s) own = true;
            if (own || c.field(t->s)) { hard(ps(t), "N001", "attribute '" + t->s + "' is declared twice"); break; }
            if (t->s.size() > 1 && t->s[0] == '_' && t->s[1] == '_') { hard(ps(t), "N013", "names starting with '__' are reserved"); break; }
            S.fields.push_back({t->s, var(), nullptr, ps(t)}); FieldInfo* f = &S.fields.back(); c.fields.push_back(f);
            if (st->k == SK::AnnAssign) { f->cell->bound = annotation(st->ann); f->cell->fixed = true; }
            if (st->value) { if (!const_expr(st->value)) hard(ps(st->value), "N014", "a class-level value must be a constant (it would be shared by all objects); set it in __init__"); f->def = st->value; }
            break;
          }
          case SK::FunctionDef: {
            if (c.methods.count(st->name)) { hard(ps(st->line, st->col), "N001", "method '" + st->name + "' is defined twice"); break; }
            if (st->name.size() > 4 && st->name.substr(0, 2) == "__" && !kDunders.count(st->name)) { hard(ps(st->line, st->col), "N013", "method '" + st->name + "' is not supported"); break; }
            if (st->params.empty()) { hard(ps(st->line, st->col), "N015", "a method needs 'self' as its first parameter"); break; }
            if (st->params[0].def || st->params[0].ann) hard(ps(st->params[0].line, st->params[0].col), "N015", "'self' takes no annotation or default");
            FuncInfo* f = new_func(FK::Method, st, c.script); f->cls = &c; c.methods[st->name] = f; break;
          }
          default: hard(ps(st->line, st->col), "N009", "only attributes and methods are allowed in a class body");
        }
      }
    }
    if (!d.ok()) return false;
    std::function<void(ClassInfo*)> members = [&](ClassInfo* c) {
      if (c->def) {
        sc = c->script;
        c->vtable = c->base ? c->base->vtable : vector<FuncInfo*>{};
        for (auto* st : c->def->body) if (st->k == SK::FunctionDef) {
          FuncInfo* f = c->methods[st->name]; FuncInfo* b = c->base ? c->base->method(st->name) : nullptr;
          if (b && st->name != "__init__") {
            f->sig = b->sig;
            if (b->def->params.size() != st->params.size()) { hard(ps(st->line, st->col), "N016", "method '" + st->name + "' must have the same parameters as in " + b->cls->name); f->sig = nullptr; continue; }
            for (size_t i = 1; i < st->params.size(); i++) {
              if (st->params[i].name != b->def->params[i].name) hard(ps(st->params[i].line, st->params[i].col), "N016", "parameter '" + st->params[i].name + "' is named '" + b->def->params[i].name + "' in " + b->cls->name);
              Expr *x = st->params[i].def, *y = b->def->params[i].def;
              if (!x != !y || (x && (x->k != y->k || x->s != y->s || x->i != y->i || x->f != y->f || x->a.size() != y->a.size() || (x->a.size() && (x->a[0]->i != y->a[0]->i || x->a[0]->f != y->a[0]->f))))) hard(ps(st->params[i].line, st->params[i].col), "N016", "parameter '" + st->params[i].name + "' must have the same default as in " + b->cls->name);
            }
            f->vslot = b->vslot; c->vtable[f->vslot] = f;
          } else {
            S.sigs.emplace_back(); f->sig = &S.sigs.back(); f->sig->ret = var(); for (size_t k = 1; k < st->params.size(); k++) f->sig->params.push_back(var());
            if (st->name != "__init__") { f->vslot = (int)c->vtable.size(); c->vtable.push_back(f); }
          }
          if (!d.ok()) return;
          if (st->name == "__str__" || st->name == "__repr__") fix_cell(f->sig->ret, S.tStr, ps(st->line, st->col), "the result of " + st->name);
          if (st->name == "__eq__" || st->name == "__lt__" || st->name == "__le__" || st->name == "__gt__" || st->name == "__ge__" || st->name == "__contains__") fix_cell(f->sig->ret, S.tBool, ps(st->line, st->col), "the result of " + st->name);
          if (st->name == "__len__") fix_cell(f->sig->ret, S.tInt, ps(st->line, st->col), "the result of " + st->name);
          if (st->name == "__init__" || st->name == "__setitem__") fix_cell(f->sig->ret, S.tNone, ps(st->line, st->col), "the result of " + st->name);
          static const std::map<string, size_t> arity = {{"__str__",1},{"__repr__",1},{"__eq__",2},{"__lt__",2},{"__le__",2},{"__gt__",2},{"__ge__",2},{"__len__",1},{"__contains__",2},{"__getitem__",2},{"__setitem__",3},{"__add__",2},{"__sub__",2},{"__mul__",2},{"__truediv__",2},{"__floordiv__",2},{"__mod__",2},{"__neg__",1}};
          auto ar = arity.find(st->name); if (ar != arity.end() && ar->second != st->params.size()) hard(ps(st->line, st->col), "N017", st->name + " takes " + std::to_string(ar->second) + " parameters including self");
          if (!d.ok()) return;
          add_local(f, st->params[0].name, fixed(cls_t(c)), true);
          bind_params(f, 1);
          if (st->name == "__eq__") { if (c->base && !b) hard(ps(st->line, st->col), "N035", "__eq__ must be defined in the base class of the hierarchy, so that every pair of objects can be compared"); else if (!flow(cls_t(c), f->sig->params[0]) && !b) hard(ps(st->line, st->col), "N035", "the parameter of __eq__ must accept any " + c->name); }
          if (st->name == "__lt__" || st->name == "__le__" || st->name == "__gt__" || st->name == "__ge__") if (c->base || !c->subs.empty()) hard(ps(st->line, st->col), "N036", "ordering methods work only in a class without base class and subclasses");
          if (c->is_exc && st->name.substr(0, 2) == "__" && st->name != "__init__" && st->name != "__str__" && st->name != "__repr__") hard(ps(st->line, st->col), "N013", "exceptions can define only __init__, __str__ and __repr__");
          if (c->is_exc && st->name == "__init__") {
            bool ok = false;
            for (auto* q : st->body) if (q->k == SK::Expr && q->value->k == EK::Call && q->value->a[0]->k == EK::Attribute && q->value->a[0]->s == "__init__" && q->value->a[0]->a[0]->k == EK::Call && q->value->a[0]->a[0]->a[0]->k == EK::Name && q->value->a[0]->a[0]->a[0]->s == "super") ok = true;
            if (!ok) hard(ps(st->line, st->col), "N018", "__init__ of an exception class must call super().__init__(message) directly");
          }
        }
        for (auto& m : c->methods) self_fields(c, m.second, m.second->def->params[0].name, m.second->def->body);
        for (auto* f : c->fields) { if (c->method(f->name)) hard(f->pos, "N001", "'" + f->name + "' is both an attribute and a method"); if (c->is_exc && (f->name == "args" || f->name == "message_")) hard(f->pos, "N013", "'" + f->name + "' is reserved in exceptions"); }
        if (c->field_count() > 60) hard(ps(c->def->line, c->def->col), "N019", "a class can have at most 60 attributes");
      }
      for (auto* s : c->subs) members(s);
    };
    for (auto& c : S.classes) if (!c.base) members(&c);
    if (!d.ok()) return false;
    // a subclass may declare a field that a later-processed base method also uses: fields were added base first, so only re-check shadowing
    for (auto& s : S.scripts) { sc = &s;
      for (auto& f : s.funcs) if (f.second->sig) bind_params(f.second, 0);
      FuncInfo* in = new_func(FK::Init, nullptr, &s); S.sigs.emplace_back(); in->sig = &S.sigs.back(); in->sig->ret = fixed(S.tNone); s.init = in;
    }
    if (!d.ok()) return false;
    for (auto& f : S.funcs) if (f.def) { sc = f.script; find_nested(f.def->body); collect_locals(&f); }
    // handler names must not collide with classes
    for (auto& c : S.classes) if (S.msg_by_name.count(c.name)) hard(c.def ? script_pos(*c.script->src, c.def->line, c.def->col) : Pos{}, "N001", "'" + c.name + "' is both a class and a message");
    // project-wide globals
    for (auto& f : S.funcs) if (f.def) for (auto& n : f.globals) {
      bool found = false; for (auto* x : f.script->chain) if (x->vars.count(n)) found = true;
      if (!found && !S.globals.count(n)) { S.vars.emplace_back(); VarInfo* v = &S.vars.back(); v->name = n; v->cell = var(); v->global = true; v->owner = "global"; v->index = (int)S.vars.size() - 1; v->pos = script_pos(*f.script->src, f.def->line, f.def->col); S.globals[n] = v; }
    }
    return d.ok();
  }

  // ---- flow state ----
  string key_of(const Expr* e) {
    if (e->k == EK::Name) return e->s;
    if (e->k == EK::Attribute) { string b = key_of(e->a[0]); return b.empty() ? "" : b + "." + e->s; }
    return "";
  }
  bool is_local_name(const string& n) { for (size_t i = comps.size(); i-- > 0;) if (comps[i]->count(n)) return true; return fn->by_name.count(n) > 0; }
  void kill_dotted() {
    if (TARO_FAULT("sema.keep_narrowing")) return;
    for (auto it = fl.nar.begin(); it != fl.nar.end();) { bool dotted = it->first.find('.') != string::npos; if (dotted || !is_local_name(it->first)) it = fl.nar.erase(it); else ++it; }
  }
  void kill_name(const string& n) { for (auto it = fl.nar.begin(); it != fl.nar.end();) { if (it->first == n || it->first.compare(0, n.size() + 1, n + ".") == 0) it = fl.nar.erase(it); else ++it; } }
  void kill_attr(const string& a) { for (auto it = fl.nar.begin(); it != fl.nar.end();) { if (("." + it->first + ".").find("." + a + ".") != string::npos && it->first.find('.') != string::npos) it = fl.nar.erase(it); else ++it; } }
  static Flow merge(const Flow& a, const Flow& b, Impl* self) {
    if (a.dead) return b;
    if (b.dead) return a;
    Flow r; std::set_intersection(a.def.begin(), a.def.end(), b.def.begin(), b.def.end(), std::inserter(r.def, r.def.begin()));
    for (auto& n : a.nar) { auto it = b.nar.find(n.first); if (it != b.nar.end()) { Type* x = resolve(n.second); Type* y = resolve(it->second); if (type_eq(x, y)) r.nar[n.first] = x; else if (x->k != TK::None && y->k != TK::None && x->k != TK::Var && y->k != TK::Var && (x->k == TK::Class || x->k == TK::Obj)) { Type* j = self->join(x, y); if (j) r.nar[n.first] = j; } } }
    return r;
  }
  void narrow_to(const Expr* e, Type* t, Flow& f) { string k = key_of(e); if (!k.empty()) f.nar[k] = t; }

  // ---- expressions ----
  LocalVar* local(const string& n) {
    for (size_t i = comps.size(); i-- > 0;) { auto it = comps[i]->find(n); if (it != comps[i]->end()) return it->second; }
    auto it = fn->by_name.find(n); return it == fn->by_name.end() ? nullptr : it->second;
  }
  VarInfo* script_var(const string& n) {
    for (auto* x : sc->chain) { auto it = x->vars.find(n); if (it != x->vars.end()) return it->second; }
    if (fn->globals.count(n)) { auto it = S.globals.find(n); if (it != S.globals.end()) return it->second; }
    return nullptr;
  }
  Type* set(Expr* e, Type* t) { I(e).t = t; return t; }
  Type* read_narrowed(Expr* e, Type* decl) {
    I(e).decl = decl; string k = key_of(e); Type* r = resolve(decl);
    if (!k.empty()) { auto it = fl.nar.find(k); if (it != fl.nar.end()) { Type* n = resolve(it->second); if (n->k != TK::Var && r->k != TK::Var && compatible_narrow(n, r)) return set(e, n); } }
    return set(e, r);
  }
  bool compatible_narrow(Type* n, Type* d) {       // n must be a refinement of d
    if (type_eq(n, d)) return true;
    if (d->k == TK::Opt) { if (n->k == TK::None) return true; return compatible_narrow(n, resolve(d->a[0])); }
    if (d->k == TK::Class && n->k == TK::Class) return n->cls->derives(d->cls);
    if (d->k == TK::Obj && n->k == TK::Obj) return d->obj < 0 || d->obj == n->obj;
    return false;
  }
  Type* name(Expr* e) {
    const string& n = e->s; ExprInfo& x = I(e);
    if (n == "me" && !local(n)) { x.bind = Bind::Me; return set(e, obj_t(S.prj.world.objs[sc->obj].kind)); }
    if (LocalVar* v = local(n)) {
      x.bind = Bind::Local; x.local = v;
      if (!fl.def.count(n) && !fl.dead && !TARO_FAULT("sema.no_assignment_check")) { bool comp = false; for (auto* c : comps) if (c->count(n)) comp = true; if (!comp) err(e, "N020", "'" + n + "' may not have a value yet here"); }
      if (unk(v->cell)) { err(e, "T004", "cannot work out the type of '" + n + "'; add an annotation"); return set(e, U()); }
      return read_narrowed(e, v->cell);
    }
    if (VarInfo* v = script_var(n)) {
      x.bind = Bind::Var; x.var = v;
      if (unk(v->cell)) { err(e, "T004", "cannot work out the type of '" + n + "'; add an annotation"); return set(e, U()); }
      return read_narrowed(e, v->cell);
    }
    if (class_lookup(sc, n)) return set(e, err(e, "N021", "class '" + n + "' cannot be used as a value"));
    if (S.msg_by_name.count(n) || sc->funcs.count(n)) return set(e, err(e, "N022", "'" + n + "' must be called: " + n + "(...)"));
    if (S.globals.count(n)) return set(e, err(e, "N023", "'" + n + "' is a global; declare it with 'global " + n + "' in this handler"));
    if (n == "math") return set(e, err(e, sc->math ? "N021" : "N024", sc->math ? "'math' cannot be used as a value" : "write 'import math' at the top of the script first"));
    if (is_builtin_name(n)) return set(e, err(e, "N022", "'" + n + "' must be called: " + n + "(...)"));
    return set(e, err(e, "N025", "unknown name '" + n + "'"));
  }
  Type* elem_cell(Expr* e, int which = 0) { ExprInfo& x = I(e); Type*& c = which ? x.c1 : x.c0; if (!c) c = var(); return c; }

  bool truth_ok(Expr* e, Type* t) {
    t = resolve(t);
    if ((e->k == EK::Name || e->k == EK::Attribute) && I(e).decl && resolve(I(e).decl)->k == TK::Opt && t->k != TK::Opt && !(t->k == TK::Class && any_method(t->cls, "__len__"))) return true;   // declared optional: the test makes sense
    switch (t->k) {
      case TK::Var: case TK::Bool: case TK::Int: case TK::Float: case TK::Str: case TK::List: case TK::Dict: case TK::None: return true;
      case TK::Opt: { Type* i = resolve(t->a[0]); if (i->k == TK::Tuple || i->k == TK::Obj) return true; if (i->k == TK::Class) { if (any_method(i->cls, "__len__")) { err(e, "T005", "this class defines __len__; test 'is not None' or len(...) instead"); return false; } return true; } return truth_ok(e, i); }
      case TK::Class: if (I(e).cond) {} err(e, "T005", "a " + t->cls->name + " is always true here; compare it with something"); return false;
      case TK::Obj: err(e, "T005", "an object is always true; compare it with something"); return false;
      case TK::Tuple: err(e, "T005", "a tuple's truth never changes; compare it with something"); return false;
      case TK::Iter: err(e, "T005", "this cannot be used as a condition"); return false;
    }
    return false;
  }
  bool any_method(ClassInfo* c, const char* n) { if (c->method(n)) return true; for (auto* s : c->subs) if (any_method(s, n)) return true; return false; }
  bool printable(Type* t, int depth = 0) {         // str()/print() must not show addresses
    t = resolve(t); if (depth > 20) return true;
    switch (t->k) {
      case TK::Class: { if (t->cls->is_exc) return true; if (!t->cls->method("__str__") && !t->cls->method("__repr__")) return false; return depth == 0 || t->cls->method("__repr__"); }
      case TK::List: case TK::Dict: case TK::Tuple: case TK::Opt: for (auto* x : t->a) if (!printable(x, t->k == TK::Opt ? depth : depth + 1)) return false; return true;
      case TK::Iter: return false;
      default: return true;
    }
  }
  void need_printable(Expr* e, Type* t, int depth = 0) {
    if (unk(t)) return;
    if (!printable(t, depth)) err(e, "T006", resolve(t)->k == TK::Iter ? "wrap this in list(...) first" : "printing " + type_text(t) + " would show a memory address; give the class __repr__ (or __str__)");
  }
  bool has_class(Type* t, int depth = 0) { t = resolve(t); if (t->k == TK::Class) return true; if (t->k == TK::Obj || depth > 20) return false; for (auto* x : t->a) if (has_class(x, depth + 1)) return true; return false; }

  // Equality allowed between a and b?
  bool eq_ok(Type* a, Type* b) {
    a = resolve(a); b = resolve(b);
    if (a->k == TK::Var || b->k == TK::Var) return true;
    if (a->k == TK::None || b->k == TK::None) { Type* o = a->k == TK::None ? b : a; return o->k == TK::Opt || o->k == TK::None; }
    bool opts = a->k == TK::Opt || b->k == TK::Opt;
    if (a->k == TK::Opt) a = resolve(a->a[0]);
    if (b->k == TK::Opt) b = resolve(b->a[0]);
    if (numeric(a) && numeric(b)) return !opts || a->k == b->k;
    if (a->k == TK::Iter || b->k == TK::Iter) return false;
    if (a->k != b->k) return false;
    switch (a->k) {
      case TK::Class: return common(a->cls, b->cls) != nullptr;
      case TK::Obj: return true;
      case TK::List: case TK::Dict: case TK::Tuple: if (a->a.size() != b->a.size()) return false; for (size_t i = 0; i < a->a.size(); i++) if (!type_eq(a->a[i], b->a[i]) && !(unk(a->a[i]) || unk(b->a[i]))) return false; return true;
      default: return true;
    }
  }
  // May a value of type l be searched for among elements of type el?
  bool elem_ok(Type* l, Type* el) {
    l = resolve(l); el = resolve(el);
    if (l->k == TK::Var || el->k == TK::Var) return true;
    if (l->k == TK::Class && el->k == TK::Class) return common(l->cls, el->cls) != nullptr;
    if (l->k == TK::Obj && el->k == TK::Obj) return true;
    Type* e2 = el->k == TK::Opt && l->k != TK::Opt && l->k != TK::None ? resolve(el->a[0]) : el;
    if (l->k == TK::None) return el->k == TK::Opt || el->k == TK::None;
    if (l->k != e2->k && !(numeric(l) && l->k == e2->k)) return false;
    return eq_ok(l, e2) && assignable(l, el);
  }
  bool orderable(Type* t, int depth = 0) {
    t = resolve(t);
    switch (t->k) { case TK::Var: case TK::Int: case TK::Float: case TK::Str: return true; case TK::List: case TK::Tuple: if (depth > 10) return false; for (auto* x : t->a) if (!orderable(x, depth + 1)) return false; return true; default: return false; }
  }
  // The type of a value once it is known not to be None, for attribute access etc. (run-time checked)
  Type* strip(Type* t) { t = resolve(t); return t->k == TK::Opt ? resolve(t->a[0]) : t; }

  Type* expr(Expr* e) {
    ExprInfo& x = I(e); x.cond = false;
    switch (e->k) {
      case EK::None_: return set(e, S.tNone);
      case EK::Bool: return set(e, S.tBool);
      case EK::Int: return set(e, S.tInt);
      case EK::Float: return set(e, S.tFloat);
      case EK::Str: return set(e, S.tStr);
      case EK::Name: return name(e);
      case EK::BinOp: return set(e, binop(e, e->s, e->a[0], e->a[1]));
      case EK::UnaryOp: {
        if (e->s == "Not") { Flow t, f; cond(e, t, f); fl = merge(t, f, this); return set(e, S.tBool); }
        Type* t = resolve(expr(e->a[0]));
        if (t->k == TK::Var) return set(e, t);
        if (e->s == "Invert") { if (t->k != TK::Int) return set(e, err(e, "T011", "'~' needs an int, not " + type_text(t))); return set(e, t); }
        if (t->k == TK::Class && e->s == "USub" && t->cls->method("__neg__")) { kill_dotted(); return set(e, resolve_ret(t->cls->method("__neg__")->sig->ret)); }
        if (!numeric(t)) return set(e, err(e, "T011", string("unary '") + (e->s == "USub" ? "-" : "+") + "' needs a number, not " + type_text(t)));
        return set(e, t);
      }
      case EK::BoolOp: return set(e, boolop(e));
      case EK::Compare: return compare(e);
      case EK::IfExp: {
        Flow t, f; cond(e->a[0], t, f);
        fl = t; Type* a = expr(e->a[1]); Flow fa = fl;
        fl = f; Type* b = expr(e->a[2]); fl = merge(fa, fl, this);
        Type* c = elem_cell(e); flow(a, c);
        if (!flow(b, c)) return set(e, err(e, "T012", "the two results have different types: " + type_text(a) + " and " + type_text(b)));
        return set(e, resolve(c));
      }
      case EK::List: { Type* c = elem_cell(e); for (auto* a : e->a) { Type* t = expr(a); flow_at(a, t, c, "the list's element"); } if (!x.t || resolve(x.t)->k != TK::List) x.t = mk(TK::List, {c}); return x.t; }
      case EK::Tuple: {
        if (x.args.empty() && !e->a.empty()) {}
        if (!x.t || resolve(x.t)->k != TK::Tuple) { vector<Type*> v; for (size_t i = 0; i < e->a.size(); i++) v.push_back(var()); x.t = mk(TK::Tuple, v); }
        Type* tt = x.t; for (size_t i = 0; i < e->a.size(); i++) { Type* t = expr(e->a[i]); flow_at(e->a[i], t, tt->a[i], "the tuple's element"); }
        I(e).t = tt; return tt;
      }
      case EK::Dict: {
        Type *k = elem_cell(e, 0), *v = elem_cell(e, 1);
        for (size_t i = 0; i + 1 < e->a.size(); i += 2) { Type* kt = expr(e->a[i]); key_ok(e->a[i], kt); flow_at(e->a[i], kt, k, "the dict's key"); Type* vt = expr(e->a[i+1]); flow_at(e->a[i+1], vt, v, "the dict's value"); }
        ExprInfo& y = I(e); if (!y.t || resolve(y.t)->k != TK::Dict) y.t = mk(TK::Dict, {k, v}); return y.t;
      }
      case EK::ListComp: case EK::DictComp: return comp(e);
      case EK::JoinedStr:
        for (auto* p : e->a) if (p->k == EK::Formatted) formatted(p);
        kill_dotted(); return set(e, S.tStr);
      case EK::Formatted: return set(e, S.tStr);
      case EK::Attribute: return attribute(e);
      case EK::Subscript: return subscript(e);
      case EK::Slice: return set(e, err(e, "T013", "a slice is only allowed inside [ ]"));
      case EK::Call: return set(e, call(e));
    }
    return U();
  }
  void formatted(Expr* p) {
    Type* t = resolve(expr(p->a[0])); set(p, S.tStr);
    if (t->k == TK::Var) return;
    need_printable(p->a[0], t, p->s == "r");
    if (p->has_spec && !p->spec.empty()) {
      char k = p->s.empty() ? (t->k == TK::Int ? 'i' : t->k == TK::Float ? 'f' : t->k == TK::Str ? 's' : 0) : 's';
      FmtSpec f;
      if (!k) { err(p->a[0], "T014", "a format specification works with int, float and str, not " + type_text(t)); return; }
      if (!parse_spec(p->spec, &f)) { err(p->a[0], "T014", "bad format specification " + str_repr(p->spec)); return; }
      const char* m = spec_error(f, k); if (*m) err(p->a[0], "T014", string("bad format specification ") + str_repr(p->spec) + ": " + m);
    }
  }
  void key_ok(Expr* e, Type* t) { t = resolve(t); if (t->k != TK::Var && t->k != TK::Int && t->k != TK::Str) err(e, "T015", "dict keys must be int or str, not " + type_text(t)); }
  Type* resolve_ret(Type* t) { t = resolve(t); return t->k == TK::Var ? U() : t; }

  Type* binop(Expr* e, const string& op, Expr* le, Expr* re) {
    Type* a = resolve(expr(le)); Type* b = resolve(expr(re));
    return binop_t(e, op, a, b, re);
  }
  Type* binop_t(Expr* e, const string& op, Type* a, Type* b, Expr* re) {
    if (a->k == TK::Class) {
      static const std::map<string, const char*> dn = {{"Add","__add__"},{"Sub","__sub__"},{"Mult","__mul__"},{"Div","__truediv__"},{"FloorDiv","__floordiv__"},{"Mod","__mod__"}};
      auto it = dn.find(op); FuncInfo* m = it == dn.end() ? nullptr : a->cls->method(it->second);
      if (!m) return err(e, "T011", "class " + a->cls->name + " does not define this operator");
      flow_at(re, b, m->sig->params[0], "the operand"); kill_dotted(); return resolve_ret(m->sig->ret);
    }
    if (a->k == TK::Var || b->k == TK::Var) return a->k == TK::Float || b->k == TK::Float ? S.tFloat : op == "Div" ? S.tFloat : U();
    static const std::map<string, const char*> sym = {{"Add","+"},{"Sub","-"},{"Mult","*"},{"Div","/"},{"FloorDiv","//"},{"Mod","%"},{"Pow","**"},{"BitOr","|"},{"BitAnd","&"},{"BitXor","^"},{"LShift","<<"},{"RShift",">>"}};
    auto bad = [&]() -> Type* {
      string h;
      if (a->k == TK::Opt || b->k == TK::Opt) h = " (it may be None here; test 'is not None' first)";
      else if (a->k == TK::Bool || b->k == TK::Bool) h = " (bool is not a number here; use int(x))";
      else if (op == "Add" && (a->k == TK::Str) != (b->k == TK::Str)) h = " (use str(x) or an f-string)";
      else if (op == "Mod" && a->k == TK::Str) h = " (use an f-string)";
      return err(e, "T011", string("'") + sym.at(op) + "' does not work between " + type_text(a) + " and " + type_text(b) + h);
    };
    bool num = numeric(a) && numeric(b), ints = a->k == TK::Int && b->k == TK::Int;
    if (op == "Add") {
      if (num) return ints ? S.tInt : S.tFloat;
      if (a->k == TK::Str && b->k == TK::Str) return a;
      if (a->k == TK::List && b->k == TK::List) { if (!unify(a->a[0], b->a[0])) return bad(); return a; }
      return bad();
    }
    if (op == "Mult") {
      if (num) return ints ? S.tInt : S.tFloat;
      if ((a->k == TK::Str || a->k == TK::List) && b->k == TK::Int) return a;
      if (a->k == TK::Int && (b->k == TK::Str || b->k == TK::List)) return b;
      return bad();
    }
    if (op == "Sub" || op == "FloorDiv" || op == "Mod") return num ? (ints ? S.tInt : S.tFloat) : bad();
    if (op == "Div") return num ? S.tFloat : bad();
    if (op == "Pow") {
      if (!num) return bad();
      if (!ints) return S.tFloat;
      if (re->k == EK::Int) return S.tInt;
      return err(e, "T016", "int ** int needs a non-negative whole-number literal as exponent (the result type would depend on its value); use float(x) ** n");
    }
    return ints ? S.tInt : bad();
  }
  Type* boolop(Expr* e) {
    // Value context: operands must have a common type.
    bool isor = e->s == "Or"; Type* c = elem_cell(e); Flow out; out.dead = true; bool ok = true;
    for (size_t i = 0; i < e->a.size(); i++) {
      Expr* a = e->a[i]; bool last = i + 1 == e->a.size();
      if (last) { Type* t = expr(a); if (!flow(t, c)) ok = false; out = merge(out, fl, this); break; }
      Flow t, f; Type* ty;
      if (a->k == EK::BoolOp) { ty = resolve(expr(a)); truth_ok(a, ty); t = f = fl; }   // its value matters, not only its truth
      else ty = cond(a, t, f);
      Type* v = resolve(ty);
      Type* kept = isor && v->k == TK::Opt ? resolve(v->a[0]) : v;
      if (!flow(kept, c)) ok = false;
      out = merge(out, isor ? t : f, this); fl = isor ? f : t;
    }
    fl = out;
    if (!ok) { string ts; for (auto* a : e->a) ts += (ts.empty() ? "" : " and ") + type_text(I(a).t); return err(e, "T012", "the operands have different types: " + ts); }
    return resolve(c);
  }
  // Evaluate e as a condition; t/f receive the state when it is true/false. Returns the operand's type.
  Type* cond(Expr* e, Flow& t, Flow& f) {
    if (e->k == EK::UnaryOp && e->s == "Not") { cond(e->a[0], f, t); I(e).cond = true; return set(e, S.tBool); }
    if (e->k == EK::BoolOp) {
      bool isand = e->s == "And"; Flow acc; acc.dead = true; bool allbool = true;
      for (size_t i = 0; i < e->a.size(); i++) {
        Flow ti, fi; Type* ty = cond(e->a[i], ti, fi); if (resolve(ty)->k != TK::Bool) allbool = false;
        if (isand) { acc = merge(acc, fi, this); fl = ti; } else { acc = merge(acc, ti, this); fl = fi; }
      }
      if (isand) { t = fl; f = acc; } else { t = acc; f = fl; }
      (void)allbool; I(e).cond = true; return set(e, S.tBool);
    }
    Type* ty = resolve(expr(e));
    I(e).cond = true; t = f = fl;
    if (ty->k == TK::Var) return ty;
    if (e->k == EK::Compare && e->ops.size() == 1) {
      const string& op = e->ops[0];
      bool neg = op == "IsNot" || op == "NotEq", eq = op == "Is" || op == "Eq";
      if (neg || eq) {
        Expr* o = e->a[1]->k == EK::None_ ? e->a[0] : e->a[0]->k == EK::None_ ? e->a[1] : nullptr;
        if (o) {
          Type* ot = resolve(I(o).t);
          if (ot && ot->k == TK::Opt) { narrow_to(o, resolve(ot->a[0]), neg ? t : f); narrow_to(o, S.tNone, neg ? f : t); }
          if (ot && ot->k == TK::None && I(o).decl && resolve(I(o).decl)->k == TK::Opt) narrow_to(o, resolve(resolve(I(o).decl)->a[0]), neg ? t : f);   // just assigned None; the other branch never runs
        }
      }
      return ty;
    }
    if (e->k == EK::Call && e->a[0]->k == EK::Name && e->a[0]->s == "isinstance" && !local("isinstance") && e->a.size() == 3) {
      Type* target = isinst_type(e->a[2]); Type* ot = resolve(I(e->a[1]).t);
      if (target && ot->k != TK::Var) {
        narrow_to(e->a[1], target, t);
        if (ot->k == TK::Opt && type_eq(resolve(ot->a[0]), target)) narrow_to(e->a[1], S.tNone, f);
      }
      return ty;
    }
    truth_ok(e, ty);
    if (ty->k == TK::Opt) narrow_to(e, resolve(ty->a[0]), t);
    if (ty->k == TK::None && (e->k == EK::Name || e->k == EK::Attribute) && I(e).decl && resolve(I(e).decl)->k == TK::Opt) narrow_to(e, resolve(resolve(I(e).decl)->a[0]), t);
    return ty;
  }
  Type* isinst_type(Expr* e) {
    if (e->k != EK::Name || local(e->s)) return nullptr;
    for (int k = 0; k < 5; k++) if (e->s == obj_text(k)) return obj_t(k);
    if (ClassInfo* c = class_lookup(sc, e->s)) return cls_t(c);
    return nullptr;
  }
  Type* compare(Expr* e) {
    Type* l = resolve(expr(e->a[0]));
    bool cls = has_class(l);
    for (size_t i = 0; i < e->ops.size(); i++) {
      Flow keep = fl;
      Expr* re = e->a[i+1]; Type* r = resolve(expr(re)); const string& op = e->ops[i];
      if (i) fl = merge(keep, fl, this);
      if (has_class(r)) cls = true;
      if (l->k != TK::Var && r->k != TK::Var) {
        if (l->k == r->k && (l->k == TK::List || l->k == TK::Dict) && (has_unknown(l) || has_unknown(r))) for (size_t q = 0; q < l->a.size(); q++) unify(l->a[q], r->a[q]);
        if (op == "Eq" || op == "NotEq") {
          if (!eq_ok(l, r)) err(e, "T017", "comparing " + type_text(l) + " with " + type_text(r) + " is always unequal");
          Type* c = strip(l);
          if (c->k == TK::Class && c->cls->method("__eq__") && strip(r)->k == TK::Class) flow_at(re, strip(r), c->cls->method("__eq__")->sig->params[0], "the operand");
        } else if (op == "Is" || op == "IsNot") {
          bool none = l->k == TK::None || r->k == TK::None;
          if (none) { Type* o = l->k == TK::None ? r : l; Expr* oe = l->k == TK::None ? re : e->a[i]; Type* od = I(oe).decl ? resolve(I(oe).decl) : o; bool narrowed = (oe->k == EK::Name || oe->k == EK::Attribute) && od->k == TK::Opt; if (o->k != TK::Opt && o->k != TK::None && !narrowed) err(e, "T018", type_text(o) + " is never None"); }
          else if (strip(l)->k != TK::Class || strip(r)->k != TK::Class) err(e, "T018", "'is' works with None and class instances; use '=='");
          else if (!common(strip(l)->cls, strip(r)->cls)) err(e, "T017", "these can never be the same object");
        } else if (op == "In" || op == "NotIn") {
          switch (r->k) {
            case TK::Str: if (l->k != TK::Str) err(e, "T019", "'in' on a str needs a str, not " + type_text(l)); break;
            case TK::List: if (!elem_ok(l, r->a[0])) err(e, "T017", "a " + type_text(l) + " can never be in " + type_text(r)); break;
            case TK::Tuple: for (auto* q : r->a) if (!eq_ok(l, q)) { err(e, "T017", "a " + type_text(l) + " can never be in " + type_text(r)); break; } break;
            case TK::Dict: if (!unk(r->a[0]) && !type_eq(l, r->a[0])) err(e, "T017", "a " + type_text(l) + " can never be in " + type_text(r)); break;
            case TK::Class: { FuncInfo* m = r->cls->method("__contains__"); if (!m) err(e, "T019", r->cls->name + " does not define __contains__"); else flow_at(e->a[i], l, m->sig->params[0], "the operand"); break; }
            default: err(e, "T019", "'in' does not work with " + type_text(r) + (r->k == TK::Opt ? " (it may be None here)" : r->k == TK::Iter ? "; wrap it in list(...)" : ""));
          }
        } else {
          static const std::map<string, const char*> dn = {{"Lt","__lt__"},{"LtE","__le__"},{"Gt","__gt__"},{"GtE","__ge__"}};
          if (l->k == TK::Class) { FuncInfo* m = l->cls->method(dn.at(op)); if (!m) err(e, "T020", "class " + l->cls->name + " does not define " + dn.at(op)); else flow_at(re, r, m->sig->params[0], "the operand"); }
          else if (!((numeric(l) && numeric(r)) || (l->k == r->k && orderable(l) && type_eq(l, r))))
            err(e, "T020", "cannot order " + type_text(l) + " and " + type_text(r) + (l->k == TK::Opt || r->k == TK::Opt ? " (it may be None here)" : ""));
        }
      }
      l = r;
    }
    if (cls) kill_dotted();
    return set(e, S.tBool);
  }
  Type* comp(Expr* e) {
    auto& vars = S.comp_vars[e->id];
    std::set<string> names; for (auto& c : e->comps) targets_all(c.target, names);
    size_t n0 = comps.size(); Flow before = fl;
    // the first iterable is evaluated outside the comprehension's scope
    bool first = true;
    for (auto& c : e->comps) {
      Type* it = resolve(expr(c.iter)); Type* el = iter_elem(c.iter, it);
      if (first) {
        for (auto& n : names) if (!vars.count(n)) { fn->locals.push_back({n, var(), (int)fn->locals.size(), false}); vars[n] = &fn->locals.back(); }
        comps.push_back(&vars); first = false;
        for (auto& n : names) kill_name(n);
      }
      kill_dotted();
      if (el) assign(c.target, el, nullptr); else bind_unknown(c.target);
      for (auto* q : c.ifs) { Flow t, f; cond(q, t, f); fl = t; }
    }
    Type* r;
    if (e->k == EK::ListComp) { Type* c = elem_cell(e); Type* t = expr(e->a[0]); flow_at(e->a[0], t, c, "the list's element"); ExprInfo& x = I(e); if (!x.t || resolve(x.t)->k != TK::List) x.t = mk(TK::List, {c}); r = x.t; }
    else {
      Type *k = elem_cell(e, 0), *v = elem_cell(e, 1); Type* kt = expr(e->a[0]); key_ok(e->a[0], kt); flow_at(e->a[0], kt, k, "the dict's key"); Type* vt = expr(e->a[1]); flow_at(e->a[1], vt, v, "the dict's value");
      ExprInfo& x = I(e); if (!x.t || resolve(x.t)->k != TK::Dict) x.t = mk(TK::Dict, {k, v}); r = x.t;
    }
    comps.resize(n0);
    Flow after; after.def = before.def; after.dead = before.dead; for (auto& q : before.nar) if (q.first.find('.') == string::npos && fl.nar.count(q.first) && !names.count(q.first)) after.nar[q.first] = q.second;
    fl = after; kill_dotted_if_calls();
    return set(e, r);
  }
  void kill_dotted_if_calls() { kill_dotted(); }
  void targets_all(Expr* e, std::set<string>& out) { if (e->k == EK::Name) out.insert(e->s); else if (e->k == EK::Tuple) for (auto* x : e->a) targets_all(x, out); else hard(ps(e), "P132", "a comprehension variable must be a plain name"); }
  void bind_unknown(Expr* t) { if (t->k == EK::Name) { fl.def.insert(t->s); kill_name(t->s); LocalVar* v = local(t->s); if (v) { I(t).bind = Bind::Local; I(t).local = v; } } else if (t->k == EK::Tuple) for (auto* x : t->a) bind_unknown(x); }
  // Element type produced by looping over t; null if unknown or an error was reported.
  Type* iter_elem(Expr* e, Type* t) {
    t = resolve(t);
    switch (t->k) {
      case TK::Var: return nullptr;
      case TK::List: case TK::Dict: case TK::Iter: { Type* r = resolve(t->a[0]); return r->k == TK::Var ? nullptr : r; }
      case TK::Str: return S.tStr;
      case TK::Tuple: for (auto* x : t->a) if (!type_eq(x, t->a[0])) { err(e, "T021", "looping over a tuple needs elements of one type"); return nullptr; } if (t->a.empty()) { err(e, "T021", "looping over an empty tuple"); return nullptr; } return unk(t->a[0]) ? nullptr : resolve(t->a[0]);
      default: err(e, "T021", "cannot loop over " + type_text(t) + (t->k == TK::Opt ? " (it may be None here)" : "")); return nullptr;
    }
  }
  Type* attribute(Expr* e) {
    Expr* b = e->a[0]; ExprInfo& x0 = I(e); x0.bind = Bind::None;
    if (b->k == EK::Name && b->s == "math" && !local("math")) {
      if (!sc->math) return set(e, err(e, "N024", "write 'import math' at the top of the script first"));
      if (e->s == "pi" || e->s == "e" || e->s == "inf" || e->s == "nan" || e->s == "tau") { I(e).bind = Bind::MathConst; return set(e, S.tFloat); }
      return set(e, err(e, "N026", "math." + e->s + " is not supported" + (math_fn(e->s) ? " as a value; call it" : "")));
    }
    if (b->k == EK::Name && !local(b->s) && !script_var(b->s) && class_lookup(sc, b->s)) return set(e, err(e, "N021", "class attributes are read through an object, not the class"));
    Type* t = resolve(expr(b)); ExprInfo& x = I(e);
    if (t->k == TK::Var) return set(e, U());
    Type* s = strip(t);
    if (s->k == TK::Class) {
      int i = s->cls->field_index(e->s);
      if (i < 0) { if (s->cls->method(e->s)) return set(e, err(e, "N022", "method '" + e->s + "' must be called")); return set(e, err(e, "N027", s->cls->name + " has no attribute '" + e->s + "'")); }
      x.field = i; x.cls = s->cls; Type* c = s->cls->field(e->s)->cell;
      if (unk(c)) { err(e, "T004", "cannot work out the type of attribute '" + e->s + "'; add an annotation"); return set(e, U()); }
      return read_narrowed(e, c);
    }
    if (s->k == TK::Obj) {
      int p = prop_find(e->s);
      if (p < 0 || (s->obj >= 0 && !prop_on(p, (Kind)s->obj))) return set(e, err(e, "N027", string("a ") + obj_text(s->obj) + " has no property '" + e->s + "'"));
      if (s->obj < 0 && strcmp(kProps[p].kinds, "KGCUF")) return set(e, err(e, "N027", "not every object has '" + e->s + "'; test isinstance(x, Button) or the like first"));
      x.prop = p; char ty = kProps[p].type;
      if (ty == 'R') { if (!x.c0) x.c0 = mk(TK::Tuple, {S.tInt, S.tInt, S.tInt, S.tInt}); return set(e, x.c0); }
      return set(e, ty == 'S' ? S.tStr : ty == 'I' ? S.tInt : S.tBool);
    }
    return set(e, err(e, "N027", type_text(t) + " has no attribute '" + e->s + "'"));
  }
  Type* subscript(Expr* e) {
    Type* t = resolve(expr(e->a[0])); Expr* ix = e->a[1];
    if (ix->k == EK::Slice) {
      for (auto* q : ix->a) if (q) { Type* it = resolve(expr(q)); if (it->k != TK::Int && it->k != TK::Var && it->k != TK::None) err(q, "T022", "slice positions must be int, not " + type_text(it)); if (it->k == TK::None) err(q, "T022", "leave the position out instead of None"); }
      Type* s = strip(t);
      if (t->k == TK::Var) return set(e, U());
      if (s->k == TK::Str || s->k == TK::List) return set(e, s);
      return set(e, err(e, "T022", "cannot slice " + type_text(t)));
    }
    Type* it = resolve(expr(ix));
    if (t->k == TK::Var) return set(e, U());
    Type* s = strip(t);
    switch (s->k) {
      case TK::Str: if (it->k != TK::Int && it->k != TK::Var) err(ix, "T022", "an index must be int, not " + type_text(it)); return set(e, S.tStr);
      case TK::List: if (it->k != TK::Int && it->k != TK::Var) err(ix, "T022", "an index must be int, not " + type_text(it)); { Type* r = resolve(s->a[0]); if (r->k == TK::Var) { err(e, "T004", "cannot work out the element type of this list; add an annotation"); return set(e, U()); } return set(e, r); }
      case TK::Dict: { if (it->k != TK::Var && !type_eq(it, s->a[0]) && !unk(s->a[0])) err(ix, "T022", "this dict's keys are " + type_text(s->a[0]) + ", not " + type_text(it)); Type* r = resolve(s->a[1]); if (r->k == TK::Var) { err(e, "T004", "cannot work out the value type of this dict; add an annotation"); return set(e, U()); } return set(e, r); }
      case TK::Tuple: {
        i64 k; bool ok = false; if (ix->k == EK::Int) { k = ix->i; ok = true; } else if (ix->k == EK::UnaryOp && ix->s == "USub" && ix->a[0]->k == EK::Int) { k = -ix->a[0]->i; ok = true; }
        if (!ok) return set(e, err(ix, "T022", "a tuple index must be a literal number"));
        if (k < 0) k += (i64)s->a.size();
        if (k < 0 || k >= (i64)s->a.size()) return set(e, err(ix, "T022", "tuple index out of range"));
        I(e).field = (int)k; return set(e, resolve(s->a[k]));
      }
      case TK::Class: { FuncInfo* m = s->cls->method("__getitem__"); if (!m) return set(e, err(e, "T022", s->cls->name + " does not define __getitem__")); flow_at(ix, it, m->sig->params[0], "the index"); kill_dotted(); return set(e, resolve_ret(m->sig->ret)); }
      default: return set(e, err(e, "T022", "cannot index " + type_text(t)));
    }
  }
  static bool math_fn(const string& n) { static const std::set<string> f = {"sqrt","sin","cos","tan","asin","acos","atan","atan2","exp","log","log2","log10","floor","ceil","trunc","fabs","fmod","pow","isnan","isinf","degrees","radians"}; return f.count(n) > 0; }

  // ---- calls ----
  bool no_kw(Expr* e) { if (!e->kw.empty()) { err(e, "C001", "keyword arguments are not supported here"); return false; } return true; }
  bool argc(Expr* e, size_t lo, size_t hi, const string& n) {
    size_t k = e->a.size() - 1;
    if (k < lo || k > hi) { err(e, "C002", n + "() takes " + (lo == hi ? std::to_string(lo) : std::to_string(lo) + " to " + std::to_string(hi)) + " argument(s), not " + std::to_string(k)); return false; }
    return true;
  }
  Type* arg(Expr* e, size_t i) { return resolve(expr(e->a[i + 1])); }
  bool want(Expr* a, Type* t, TK k, const char* what) { t = resolve(t); if (t->k == TK::Var || t->k == k) return true; err(a, "C003", string(what) + " must be " + (k == TK::Int ? "int" : k == TK::Str ? "str" : k == TK::Bool ? "bool" : k == TK::Float ? "float" : "a list") + ", not " + type_text(t)); return false; }
  bool want_num(Expr* a, Type* t, const char* what) { t = resolve(t); if (t->k == TK::Var || numeric(t)) return true; err(a, "C003", string(what) + " must be a number, not " + type_text(t)); return false; }

  // Bind positional + keyword + default arguments of a user function. Fills info.args.
  void bind_args(Expr* e, FuncInfo* f, const string& n) {
    vector<Expr*> out(f->sig->params.size(), nullptr); size_t k = e->a.size() - 1;
    vector<Type*> ts;
    for (size_t i = 0; i < k; i++) ts.push_back(expr(e->a[i+1]));
    vector<Type*> kts; for (auto& q : e->kw) kts.push_back(expr(q.value));
    ExprInfo& x = I(e);
    if (k > out.size()) { err(e, "C002", n + "() takes " + std::to_string(out.size()) + " argument(s), not " + std::to_string(k)); x.args.clear(); return; }
    for (size_t i = 0; i < k; i++) { out[i] = e->a[i+1]; flow_at(out[i], ts[i], f->sig->params[i], "parameter '" + f->pnames[i] + "' of " + n); }
    for (size_t j = 0; j < e->kw.size(); j++) {
      auto& q = e->kw[j]; size_t i = std::find(f->pnames.begin(), f->pnames.end(), q.name) - f->pnames.begin();
      if (i == f->pnames.size()) { if (report) d.error(ps(q.line, q.col), "C004", n + "() has no parameter '" + q.name + "'"); continue; }
      if (out[i]) { if (report) d.error(ps(q.line, q.col), "C004", "parameter '" + q.name + "' is given twice"); continue; }
      out[i] = q.value; flow_at(q.value, kts[j], f->sig->params[i], "parameter '" + q.name + "' of " + n);
    }
    for (size_t i = 0; i < out.size(); i++) if (!out[i]) {
      if (f->defaults[i]) { out[i] = f->defaults[i]; ScriptInfo* s0 = sc; sc = f->script; Type* t = expr(out[i]); flow_at(out[i], t, f->sig->params[i], "parameter '" + f->pnames[i] + "'"); sc = s0; }
      else { err(e, "C002", n + "() is missing argument '" + f->pnames[i] + "'"); x.args.clear(); return; }
    }
    I(e).args = out;
  }
  Type* call_msg(Expr* e, MsgSig* m, size_t first) {   // arguments from e->a[first]
    no_kw(e);
    size_t k = e->a.size() - first; vector<Type*> ts; for (size_t i = 0; i < k; i++) ts.push_back(expr(e->a[first + i]));
    if ((int)k != m->arity) return err(e, "C002", "message '" + m->name + "' takes " + std::to_string(m->arity) + " argument(s), not " + std::to_string(k));
    ExprInfo& x = I(e); x.args.clear(); x.msg = m; m->sent = true;
    for (size_t i = 0; i < k; i++) { flow_at(e->a[first + i], ts[i], m->sig.params[i], "parameter " + std::to_string(i + 1) + " of '" + m->name + "'"); x.args.push_back(e->a[first + i]); }
    kill_dotted(); return resolve_ret(m->sig.ret);
  }
  Type* call(Expr* e) {
    Expr* c = e->a[0]; ExprInfo& x = I(e); x.ck = CK::None;
    if (c->k == EK::Name) {
      const string& n = c->s;
      if (local(n) || (script_var(n) && !sc->funcs.count(n))) { expr(c); return err(e, "C005", local(n) && (reserved_word(n) != Rw::None || S.msg_by_name.count(n)) ? "'" + n + "' is a variable in this whole handler, so " + n + "(...) cannot be called here" : "'" + n + "' is not a function"); }
      if (ClassInfo* k = class_lookup(sc, n)) {
        if (init_line && k->script == sc && k->def && k->def->line > init_line) err(e, "N028", "class '" + n + "' is defined later in this script");
        return construct(e, k);
      }
      if (n[0] == '_') {
        auto it = sc->funcs.find(n); if (it == sc->funcs.end()) return err(e, "N025", "unknown name '" + n + "' (names starting with '_' are private to one script)");
        if (init_line && it->second->def->line > init_line) err(e, "N028", "'" + n + "' is defined later in this script");
        x.ck = CK::Private; x.fn = it->second; bind_args(e, it->second, n); kill_dotted(); return resolve_ret(it->second->sig->ret);
      }
      auto m = S.msg_by_name.find(n);
      if (m != S.msg_by_name.end() && !is_builtin_name(n)) {
        auto own = sc->funcs.find(n); if (init_line && own != sc->funcs.end() && own->second->def->line > init_line) err(e, "N028", "'" + n + "' is defined later in this script");
        x.ck = CK::Message;
        if (m->second->handlers.empty() && !m->second->engine) return err(e, "M003", "no script handles message '" + n + "'");
        return call_msg(e, m->second, 1);
      }
      if (is_builtin_name(n)) { x.ck = CK::Builtin; return builtin(e, n); }
      return err(c, "N025", "unknown name '" + n + "'");
    }
    if (c->k == EK::Attribute) return method_call(e, c);
    expr(c); return err(e, "C005", "this is not a function");
  }
  Type* construct(Expr* e, ClassInfo* k) {
    ExprInfo& x = I(e); x.ck = CK::New; x.cls = k; x.fn = k->method("__init__");
    if (x.fn) bind_args(e, x.fn, k->name);
    else {
      no_kw(e); x.args.clear(); size_t n = e->a.size() - 1;
      for (size_t i = 0; i < n; i++) { Type* t = expr(e->a[i+1]); if (k->is_exc) want(e->a[i+1], t, TK::Str, "an exception's message"); }
      ExprInfo& y = I(e); for (size_t i = 0; i < n; i++) y.args.push_back(e->a[i+1]);
      if (n > (k->is_exc ? 1u : 0u)) err(e, "C002", k->name + "() takes " + (k->is_exc ? "0 or 1 arguments" : "no arguments"));
    }
    kill_dotted(); return cls_t(k);
  }
  Type* method_call(Expr* e, Expr* c) {
    const string& n = c->s; Expr* b = c->a[0]; 
    if (b->k == EK::Name && b->s == "math" && !local("math")) {
      if (!sc->math) return err(e, "N024", "write 'import math' at the top of the script first");
      return math_call(e, n);
    }
    if (b->k == EK::Call && b->a[0]->k == EK::Name && b->a[0]->s == "super" && !local("super") && b->a.size() == 1) {
      if (fn->kind != FK::Method) return err(e, "C006", "super() works only inside a method");
      ClassInfo* k = fn->cls->base;
      if (!k) return err(e, "C006", fn->cls->name + " has no base class");
      I(e).ck = CK::SuperMethod; I(e).cls = k; FuncInfo* f = k->method(n); I(e).fn = f;
      if (!fl.def.count("")) {}
      if (n == "__init__" && !f) {
        no_kw(e); vector<Expr*> as; for (size_t i = 1; i < e->a.size(); i++) { Type* t = expr(e->a[i]); if (k->is_exc) want(e->a[i], t, TK::Str, "an exception's message"); as.push_back(e->a[i]); }
        I(e).args = as; if (as.size() > (k->is_exc ? 1u : 0u)) err(e, "C002", k->name + "() takes " + (k->is_exc ? "0 or 1 arguments" : "no arguments"));
        return S.tNone;
      }
      if (!f) return err(e, "N027", k->name + " has no method '" + n + "'");
      bind_args(e, f, n); kill_dotted(); return resolve_ret(f->sig->ret);
    }
    if (b->k == EK::Name && !local(b->s) && !script_var(b->s) && class_lookup(sc, b->s)) return err(e, "N021", "methods are called on an object, not on the class");
    Type* t = resolve(expr(b));
    if (t->k == TK::Var) { for (size_t i = 1; i < e->a.size(); i++) expr(e->a[i]); return U(); }
    Type* s = strip(t);
    switch (s->k) {
      case TK::Class: {
        FuncInfo* f = s->cls->method(n);
        if (!f || n == "__init__") { for (size_t i = 1; i < e->a.size(); i++) expr(e->a[i]); return err(c, "N027", s->cls->name + (s->cls->field_index(n) >= 0 ? "'s attribute '" + n + "' is not a method" : " has no method '" + n + "'")); }
        I(e).ck = CK::Method; I(e).cls = s->cls; I(e).fn = f; bind_args(e, f, n); kill_dotted(); return resolve_ret(f->sig->ret);
      }
      case TK::Str: I(e).ck = CK::TypeMethod; return str_method(e, n);
      case TK::List: I(e).ck = CK::TypeMethod; return list_method(e, n, s);
      case TK::Dict: I(e).ck = CK::TypeMethod; return dict_method(e, n, s);
      case TK::Obj: I(e).ck = CK::ObjMethod; return obj_method(e, n, s);
      default: for (size_t i = 1; i < e->a.size(); i++) expr(e->a[i]); return err(c, "N027", type_text(t) + " has no method '" + n + "'");
    }
  }
  Type* math_call(Expr* e, const string& n) {
    if (!math_fn(n)) return err(e, "N026", "math." + n + " is not supported");
    I(e).ck = CK::MathFn; no_kw(e);
    bool two = n == "atan2" || n == "fmod" || n == "pow"; if (!argc(e, two ? 2 : 1, two || n == "log" ? 2 : 1, "math." + n)) return n == "floor" ? S.tInt : S.tFloat;
    for (size_t i = 1; i < e->a.size(); i++) want_num(e->a[i], expr(e->a[i]), "the argument");
    if (n == "floor" || n == "ceil" || n == "trunc") return S.tInt;
    if (n == "isnan" || n == "isinf") return S.tBool;
    return S.tFloat;
  }
  Type* lst(Expr* e, Type* el) { ExprInfo& x = I(e); if (!x.c0) x.c0 = var(); if (el) flow(el, x.c0); if (!x.t || resolve(x.t)->k != TK::List) x.t = mk(TK::List, {x.c0}); return x.t; }
  Type* str_list(Expr* e) { ExprInfo& x = I(e); if (!x.t || resolve(x.t)->k != TK::List) x.t = mk(TK::List, {S.tStr}); return x.t; }
  Type* str_method(Expr* e, const string& n) {
    no_kw(e); size_t k = e->a.size() - 1;
    auto strs = [&](size_t lo, size_t hi) { if (!argc(e, lo, hi, n)) return; for (size_t i = 0; i < k; i++) want(e->a[i+1], arg(e, i), TK::Str, "the argument"); };
    static const std::set<string> zero_s = {"upper","lower","title","capitalize","swapcase"}, preds = {"isdigit","isalpha","isalnum","isspace","isupper","islower"};
    if (zero_s.count(n)) { argc(e, 0, 0, n); return S.tStr; }
    if (preds.count(n)) { argc(e, 0, 0, n); return S.tBool; }
    if (n == "strip" || n == "lstrip" || n == "rstrip") { strs(0, 1); return S.tStr; }
    if (n == "split" ) { if (argc(e, 0, 2, n)) { if (k > 0) want(e->a[1], arg(e, 0), TK::Str, "the separator"); if (k > 1) want(e->a[2], arg(e, 1), TK::Int, "the limit"); } return str_list(e); }
    if (n == "splitlines") { argc(e, 0, 0, n); return str_list(e); }
    if (n == "join") { if (argc(e, 1, 1, n)) { Type* t = arg(e, 0); Type* el = iter_elem(e->a[1], t); if (!el && t->k == TK::List) unify(t->a[0], S.tStr); if (el && el->k != TK::Str) err(e->a[1], "C003", "join() needs strings, not " + type_text(t)); } return S.tStr; }
    if (n == "replace") { strs(2, 2); return S.tStr; }
    if (n == "find" || n == "rfind" || n == "index" || n == "count") { strs(1, 1); return S.tInt; }
    if (n == "startswith" || n == "endswith") { strs(1, 1); return S.tBool; }
    if (n == "removeprefix" || n == "removesuffix") { strs(1, 1); return S.tStr; }
    if (n == "zfill") { if (argc(e, 1, 1, n)) want(e->a[1], arg(e, 0), TK::Int, "the width"); return S.tStr; }
    if (n == "ljust" || n == "rjust" || n == "center") { if (argc(e, 1, 2, n)) { want(e->a[1], arg(e, 0), TK::Int, "the width"); if (k > 1) want(e->a[2], arg(e, 1), TK::Str, "the fill"); } return S.tStr; }
    for (size_t i = 0; i < k; i++) expr(e->a[i+1]);
    return err(e, "N027", "str has no supported method '" + n + "'");
  }
  bool kw_reverse(Expr* e) { for (auto& q : e->kw) { if (q.name != "reverse") { if (report) d.error(ps(q.line, q.col), "C004", "only 'reverse' is supported here"); return false; } want(q.value, expr(q.value), TK::Bool, "reverse"); } return true; }
  Type* list_method(Expr* e, const string& n, Type* l) {
    Type* el = l->a[0]; size_t k = e->a.size() - 1; if (n != "sort") no_kw(e);
    auto elem = [&](size_t i) { Type* t = arg(e, i); flow_at(e->a[i+1], t, el, "the list's element"); };
    auto idx = [&](size_t i) { want(e->a[i+1], arg(e, i), TK::Int, "the index"); };
    if (n == "append") { if (argc(e, 1, 1, n)) elem(0); return S.tNone; }
    if (n == "extend") { if (argc(e, 1, 1, n)) { Type* t = arg(e, 0); Type* x = iter_elem(e->a[1], t); if (x) { if (resolve(t)->k == TK::List ? !unify(t->a[0], el) : !flow(x, el)) err(e->a[1], "T001", "cannot extend " + type_text(l) + " with " + type_text(t)); } else if (resolve(t)->k == TK::List) unify(resolve(t)->a[0], el); } return S.tNone; }
    if (n == "insert") { if (argc(e, 2, 2, n)) { idx(0); elem(1); } return S.tNone; }
    if (n == "pop") { if (argc(e, 0, 1, n) && k) idx(0); Type* r = resolve(el); return r->k == TK::Var ? U() : r; }
    if (n == "remove" || n == "index" || n == "count") { if (argc(e, 1, 1, n)) { Type* t = arg(e, 0); if (!elem_ok(t, el)) err(e->a[1], "T017", "a " + type_text(t) + " can never be in " + type_text(l)); if (has_class(el)) kill_dotted(); } return n == "remove" ? S.tNone : S.tInt; }
    if (n == "reverse" || n == "clear") { argc(e, 0, 0, n); return S.tNone; }
    if (n == "copy") { argc(e, 0, 0, n); return l; }
    if (n == "sort") { argc(e, 0, 0, n); kw_reverse(e); if (!orderable(el)) err(e, "T020", "cannot sort " + type_text(l)); return S.tNone; }
    for (size_t i = 0; i < k; i++) expr(e->a[i+1]);
    return err(e, "N027", "list has no supported method '" + n + "'");
  }
  Type* dict_method(Expr* e, const string& n, Type* dt) {
    Type *K = dt->a[0], *V = dt->a[1]; no_kw(e); size_t k = e->a.size() - 1;
    auto key = [&] { Type* t = arg(e, 0); flow_at(e->a[1], t, K, "the dict's key"); };
    auto rv = [&]() -> Type* { Type* r = resolve(V); return r->k == TK::Var ? U() : r; };
    if (n == "keys" || n == "values" || n == "items") {
      argc(e, 0, 0, n); ExprInfo& x = I(e);
      if (n == "items") { if (!x.c0) x.c0 = mk(TK::Tuple, {K, V}); } else x.c0 = n == "keys" ? K : V;
      if (!x.t || resolve(x.t)->k != TK::Iter) x.t = mk(TK::Iter, {x.c0});
      return x.t;
    }
    if (n == "get") {
      if (!argc(e, 1, 2, n)) return U();
      key(); if (k == 1) { Type* v = rv(); return v == U() ? v : opt(v); }
      Type* t = arg(e, 1); ExprInfo& x = I(e); if (!x.c1) x.c1 = var(); if (!unk(V)) flow(V, x.c1);
      if (!flow(t, x.c1)) err(e->a[2], "T001", "the default is " + type_text(t) + ", but the values are " + type_text(V));
      return resolve(x.c1)->k == TK::Var ? U() : resolve(x.c1);
    }
    if (n == "pop") { if (!argc(e, 1, 2, n)) return U(); key(); if (k == 2) { Type* t = arg(e, 1); flow_at(e->a[2], t, V, "the dict's value"); } return rv(); }
    if (n == "setdefault") { if (!argc(e, 2, 2, n)) return U(); key(); Type* t = arg(e, 1); flow_at(e->a[2], t, V, "the dict's value"); return rv(); }
    if (n == "clear") { argc(e, 0, 0, n); return S.tNone; }
    if (n == "copy") { argc(e, 0, 0, n); return dt; }
    if (n == "update") { if (argc(e, 1, 1, n)) { Type* t = arg(e, 0); if (t->k != TK::Var && (t->k != TK::Dict || !unify(t->a[0], K) || !unify(t->a[1], V))) err(e->a[1], "T001", "cannot update " + type_text(dt) + " with " + type_text(t)); } return S.tNone; }
    for (size_t i = 0; i < k; i++) expr(e->a[i+1]);
    return err(e, "N027", "dict has no supported method '" + n + "'");
  }
  // Literal object names are checked now, against every place the name could be found.
  void check_name(Expr* a, const char* what, std::function<bool(const Obj&)> ok) {
    if (a->k != EK::Str || rename_seen) return;
    for (auto& o : S.prj.world.objs) if (ok(o)) return;
    // names may also be created at run time by make_card + .name
    err(a, "N029", string("there is no ") + what + " named " + str_repr(a->s));
  }
  bool rename_seen = false;
  Type* obj_method(Expr* e, const string& n, Type* o) {
    no_kw(e); const World& W = S.prj.world;
    auto str1 = [&] { if (argc(e, 1, 1, n)) want(e->a[1], arg(e, 0), TK::Str, "the name"); };
    if ((n == "field" || n == "button") && (o->obj == K_CARD || o->obj == K_BACKGROUND)) {
      str1(); Kind k = n == "field" ? K_FIELD : K_BUTTON; if (e->a.size() > 1) check_name(e->a[1], n.c_str(), [&](const Obj& q) { return q.kind == k && q.name == e->a[1]->s; }); return obj_t(k);
    }
    if (o->obj == K_STACK) {
      if (n == "card") { str1(); return obj_t(K_CARD); }
      if (n == "card_at") { if (argc(e, 1, 1, n)) want(e->a[1], arg(e, 0), TK::Int, "the index"); return obj_t(K_CARD); }
      if (n == "background") { str1(); if (e->a.size() > 1) check_name(e->a[1], "background", [&](const Obj& q) { return q.kind == K_BACKGROUND && q.name == e->a[1]->s; }); return obj_t(K_BACKGROUND); }
    }
    if (o->obj == K_CARD || o->obj == K_BACKGROUND) {
      if (n == "paint_pixel") { if (argc(e, 2, 2, n)) for (size_t i = 0; i < 2; i++) want(e->a[i + 1], arg(e, i), TK::Int, "the position"); return S.tStr; }
      if (const PaintSig* ps_ = paint_sig(n)) {
        if (!argc(e, (size_t)ps_->required, strlen(ps_->args), n)) { for (size_t i = 1; i < e->a.size(); i++) expr(e->a[i]); return S.tNone; }
        for (size_t i = 0; i + 1 < e->a.size(); i++) {
          Type* t = arg(e, i); char c = ps_->args[i];
          if (c != 'p') { want(e->a[i + 1], t, c == 'i' ? TK::Int : TK::Str, "the argument"); continue; }
          Type* el = t->k == TK::List ? resolve(t->a[0]) : nullptr; if (t->k != TK::Var && !(el && el->k == TK::Tuple && el->a.size() == 2 && numeric(el->a[0]) && resolve(el->a[0])->k == resolve(el->a[1])->k) && !(el && el->k == TK::Var)) err(e->a[i + 1], "C003", "the points must be list[tuple[int, int]] or list[tuple[float, float]], not " + type_text(t));
        }
        if (ps_->op == PAINT_IMAGE && e->a[1]->k == EK::Str) { bool ok = false; for (auto& p : W.pictures) if (p.name == e->a[1]->s) ok = true; if (!ok) err(e->a[1], "N029", "there is no picture named " + str_repr(e->a[1]->s)); }
        return S.tNone;
      }
    }
    for (size_t i = 1; i < e->a.size(); i++) expr(e->a[i]);
    return err(e, "N027", string("a ") + obj_text(o->obj) + " has no method '" + n + "'");
  }
  Type* builtin(Expr* e, const string& n) {
    size_t k = e->a.size() - 1; const World& W = S.prj.world; ExprInfo& x = I(e); x.args.clear();
    auto A = [&](size_t i) { return e->a[i + 1]; };
    if (n != "sorted" && n != "enumerate" && n != "sum") { if (!no_kw(e)) return U(); }
    // ---- language ----
    if (n == "print") { for (size_t i = 0; i < k; i++) need_printable(A(i), arg(e, i)); kill_dotted(); return S.tNone; }
    if (n == "len") {
      if (!argc(e, 1, 1, n)) return S.tInt;
      Type* t = strip(arg(e, 0));
      if (t->k == TK::Class) { if (!t->cls->method("__len__")) err(A(0), "C003", t->cls->name + " does not define __len__"); else kill_dotted(); return S.tInt; }
      if (t->k != TK::Var && t->k != TK::Str && t->k != TK::List && t->k != TK::Dict && t->k != TK::Tuple) err(A(0), "C003", "len() does not work with " + type_text(t));
      return S.tInt;
    }
    if (n == "str" || n == "repr") { if (n == "str" && k == 0) return S.tStr; if (argc(e, 1, 1, n)) { Type* t = arg(e, 0); need_printable(A(0), t); if (n == "repr" && !unk(t) && strip(t)->k == TK::Class && !strip(t)->cls->is_exc && !strip(t)->cls->method("__repr__")) err(A(0), "T006", "repr() needs the class to define __repr__"); kill_dotted(); } return S.tStr; }
    if (n == "int") { if (argc(e, 1, 1, n)) { Type* t = arg(e, 0); if (t->k != TK::Var && !numeric(t) && t->k != TK::Str && t->k != TK::Bool) err(A(0), "C003", "int() does not work with " + type_text(t)); } return S.tInt; }
    if (n == "float") { if (argc(e, 1, 1, n)) { Type* t = arg(e, 0); if (t->k != TK::Var && !numeric(t) && t->k != TK::Str && t->k != TK::Bool) err(A(0), "C003", "float() does not work with " + type_text(t)); } return S.tFloat; }
    if (n == "bool") { if (argc(e, 1, 1, n)) { Type* t = arg(e, 0); truth_ok(A(0), t); } return S.tBool; }
    if (n == "abs") { if (!argc(e, 1, 1, n)) return U(); Type* t = arg(e, 0); want_num(A(0), t, "the argument"); return t; }
    if (n == "min" || n == "max") {
      if (k == 0) { err(e, "C002", n + "() needs arguments"); return U(); }
      if (k == 1) { Type* t = arg(e, 0); Type* el = iter_elem(A(0), t); if (!el) return U(); if (!orderable(el)) return err(A(0), "T020", n + "() cannot order " + type_text(el)); return el; }
      Type* c = elem_cell(e); for (size_t i = 0; i < k; i++) { Type* t = arg(e, i); if (t->k == TK::Var) continue; if (!orderable(t)) err(A(i), "T020", n + "() cannot order " + type_text(t)); else if (!flow(t, c)) err(A(i), "C007", n + "() needs arguments of one type (" + type_text(c) + " and " + type_text(t) + ")"); }
      Type* r = resolve(c); return r->k == TK::Var ? U() : r;
    }
    if (n == "sum") {
      for (auto& q : e->kw) { if (q.name != "start") { if (report) d.error(ps(q.line, q.col), "C004", "sum() has no parameter '" + q.name + "'"); return U(); } }
      if (!argc(e, 1, 2, n)) return U();
      if (k == 2 && !e->kw.empty()) { err(e, "C004", "start is given twice"); return U(); }
      Type* t = arg(e, 0); Type* el = iter_elem(A(0), t); Expr* st = k == 2 ? A(1) : e->kw.empty() ? nullptr : e->kw[0].value; Type* s = st ? resolve(expr(st)) : S.tInt; I(e).args = {A(0)}; if (st) I(e).args.push_back(st);
      if (!el && t->k == TK::List && numeric(s)) unify(t->a[0], s);
      if (!el || s->k == TK::Var) return U();
      if (!numeric(el) || !numeric(s)) return err(A(0), "C003", "sum() adds numbers, not " + type_text(el));
      if (el->k == TK::Float && s->k == TK::Int) return err(e, "C008", "a sum of floats needs a float start: sum(xs, 0.0) (Python gives the int 0 when the list is empty)");
      return s->k == TK::Float ? S.tFloat : S.tInt;
    }
    if (n == "round") { if (!argc(e, 1, 2, n)) return U(); Type* t = arg(e, 0); want_num(A(0), t, "the argument"); if (k == 1) return S.tInt; want(A(1), arg(e, 1), TK::Int, "the number of digits"); if (t->k == TK::Int) return err(e, "C003", "round(x, n) needs a float"); return S.tFloat; }
    if (n == "sorted") { kw_reverse(e); if (!argc(e, 1, 1, n)) return U(); Type* t = arg(e, 0); Type* el = iter_elem(A(0), t); if (el && !orderable(el)) err(A(0), "T020", "cannot sort " + type_text(t)); return lst(e, el); }
    if (n == "list") { if (!argc(e, 0, 1, n)) return U(); if (k == 0) return lst(e, nullptr); Type* t = arg(e, 0); Type* el = iter_elem(A(0), t); return lst(e, el); }
    if (n == "dict") { argc(e, 0, 0, n); ExprInfo& y = I(e); if (!y.c0) { y.c0 = var(); y.c1 = var(); } if (!y.t || resolve(y.t)->k != TK::Dict) y.t = mk(TK::Dict, {y.c0, y.c1}); return y.t; }
    auto iter = [&](Type* el) -> Type* { ExprInfo& y = I(e); if (!y.c0) y.c0 = var(); if (el) flow(el, y.c0); if (!y.t || resolve(y.t)->k != TK::Iter) y.t = mk(TK::Iter, {y.c0}); return y.t; };
    if (n == "range") { if (argc(e, 1, 3, n)) for (size_t i = 0; i < k; i++) want(A(i), arg(e, i), TK::Int, "the argument"); return iter(S.tInt); }
    if (n == "reversed") { if (!argc(e, 1, 1, n)) return U(); Type* t = arg(e, 0); if (t->k == TK::Iter && !(A(0)->k == EK::Call && A(0)->a[0]->k == EK::Name && A(0)->a[0]->s == "range")) { err(A(0), "C003", "reversed() needs a list, str or range"); return U(); } if (t->k == TK::Dict || t->k == TK::Tuple) { err(A(0), "C003", "reversed() needs a list, str or range"); return U(); } return iter(iter_elem(A(0), t)); }
    if (n == "enumerate") {
      for (auto& q : e->kw) if (q.name != "start") { if (report) d.error(ps(q.line, q.col), "C004", "enumerate() has no parameter '" + q.name + "'"); return U(); }
      if (!argc(e, 1, 2, n)) return U();
      Type* t = arg(e, 0); Type* el = iter_elem(A(0), t); Expr* st = k == 2 ? A(1) : e->kw.empty() ? nullptr : e->kw[0].value; if (st) want(st, expr(st), TK::Int, "start");
      ExprInfo& y = I(e); y.args = {A(0)}; if (st) y.args.push_back(st);
      if (!y.c1) y.c1 = var();
      if (el) flow(el, y.c1);
      if (!y.c0) y.c0 = mk(TK::Tuple, {S.tInt, y.c1});
      if (!y.t || resolve(y.t)->k != TK::Iter) y.t = mk(TK::Iter, {y.c0});
      return el ? y.t : U();
    }
    if (n == "zip") {
      if (!argc(e, 2, 2, n)) return U();
      Type* a = arg(e, 0); Type* ae = iter_elem(A(0), a); Type* b = arg(e, 1); Type* be = iter_elem(A(1), b); ExprInfo& y = I(e);
      if (!y.c0) y.c0 = mk(TK::Tuple, {var(), var()});
      Type* tp = y.c0;
      if (ae) flow(ae, tp->a[0]); 
      if (be) flow(be, tp->a[1]);
      if (!y.t || resolve(y.t)->k != TK::Iter) y.t = mk(TK::Iter, {tp});
      return ae && be ? y.t : U();
    }
    if (n == "any" || n == "all") { if (argc(e, 1, 1, n)) { Type* t = arg(e, 0); Type* el = iter_elem(A(0), t); if (el) truth_ok(A(0), el); } return S.tBool; }
    if (n == "ord") { if (argc(e, 1, 1, n)) want(A(0), arg(e, 0), TK::Str, "the argument"); return S.tInt; }
    if (n == "chr") { if (argc(e, 1, 1, n)) want(A(0), arg(e, 0), TK::Int, "the argument"); return S.tStr; }
    if (n == "divmod") { if (argc(e, 2, 2, n)) { want(A(0), arg(e, 0), TK::Int, "the argument"); want(A(1), arg(e, 1), TK::Int, "the argument"); } ExprInfo& y = I(e); if (!y.c0) y.c0 = mk(TK::Tuple, {S.tInt, S.tInt}); return y.c0; }
    if (n == "isinstance") {
      if (!argc(e, 2, 2, n)) return S.tBool;
      Type* t = arg(e, 0); Type* w = isinst_type(A(1)); 
      if (!w) { err(A(1), "C009", "isinstance() needs a class or an object type such as Button"); return S.tBool; }
      if (t->k == TK::Var) return S.tBool;
      Type* s = strip(t);
      if (A(0)->k == EK::Name || A(0)->k == EK::Attribute) if (I(A(0)).decl) s = strip(I(A(0)).decl);   // what was just assigned does not make the test pointless
      bool ok = (s->k == TK::Class && w->k == TK::Class && (s->cls->derives(w->cls) || w->cls->derives(s->cls))) || (s->k == TK::Obj && w->k == TK::Obj && (s->obj < 0 || s->obj == w->obj));
      if (!ok) err(e, "C009", type_text(t) + " can never be " + type_text(w));
      I(e).c0 = w; return S.tBool;
    }
    if (n == "super") return err(e, "C006", "use super().method(...)");
    // ---- Tarocco ----
    auto str1 = [&](const char* what) { if (argc(e, 1, 1, n)) { want(A(0), arg(e, 0), TK::Str, what); return true; } return false; };
    if (n == "me") { argc(e, 0, 0, n); return obj_t(W.objs[sc->obj].kind); }
    if (n == "target") { argc(e, 0, 0, n); return obj_t(-1); }
    if (n == "this_card") { argc(e, 0, 0, n); return obj_t(K_CARD); }
    if (n == "this_background") { argc(e, 0, 0, n); return obj_t(K_BACKGROUND); }
    if (n == "this_stack") { argc(e, 0, 0, n); return obj_t(K_STACK); }
    if (n == "card") { str1("the name"); if (k) check_name(A(0), "card", [&](const Obj& o) { return o.kind == K_CARD && o.name == A(0)->s; }); return obj_t(K_CARD); }
    if (n == "card_at") { if (argc(e, 1, 1, n)) want(A(0), arg(e, 0), TK::Int, "the index"); return obj_t(K_CARD); }
    if (n == "background") { str1("the name"); if (k) check_name(A(0), "background", [&](const Obj& o) { return o.kind == K_BACKGROUND && o.name == A(0)->s; }); return obj_t(K_BACKGROUND); }
    if (n == "stack") { str1("the name"); if (k) check_name(A(0), "stack", [&](const Obj& o) { return o.kind == K_STACK && o.name == A(0)->s; }); return obj_t(K_STACK); }
    for (const char* pf : {"cd_field", "bg_field", "field", "cd_button", "bg_button", "button"}) if (n == pf) {
      Kind kd = n.find("field") != string::npos ? K_FIELD : K_BUTTON; char scope = n[0] == 'c' ? 'c' : n[0] == 'b' && n[1] == 'g' ? 'g' : '*';
      str1("the name");
      if (k) check_name(A(0), scope == 'c' ? (kd == K_FIELD ? "card field" : "card button") : scope == 'g' ? (kd == K_FIELD ? "background field" : "background button") : kind_name(kd), [&](const Obj& o) { return o.kind == kd && o.name == A(0)->s && (scope == '*' || (W.objs[o.owner].kind == K_CARD) == (scope == 'c')); });
      return obj_t(kd);
    }
    if (n == "go") { if (argc(e, 1, 1, n)) { Type* t = arg(e, 0); if (t->k != TK::Var && (t->k != TK::Obj || t->obj == K_BUTTON || t->obj == K_FIELD || t->obj < 0)) err(A(0), "C003", "go() needs a card, background or stack, not " + type_text(t)); } kill_dotted(); return S.tNone; }
    if (n == "go_next" || n == "go_prev" || n == "go_first" || n == "go_last" || n == "go_back" || n == "remove_card") { argc(e, 0, 0, n); kill_dotted(); return S.tNone; }
    if (n == "make_card") { argc(e, 0, 0, n); kill_dotted(); return obj_t(K_CARD); }
    if (n == "find") { str1("the text"); kill_dotted(); return S.tBool; }
    if (n == "beep") { argc(e, 0, 0, n); return S.tNone; }
    if (n == "ticks") { argc(e, 0, 0, n); return S.tInt; }
    if (n == "today" || n == "clock_time" || n == "mouse") { argc(e, 0, 0, n); return S.tStr; }
    if (n == "mouse_loc" || n == "click_loc") { argc(e, 0, 0, n); ExprInfo& y = I(e); if (!y.c0) y.c0 = mk(TK::Tuple, {S.tInt, S.tInt}); return y.c0; }
    if (n == "choose") { str1("the tool"); return S.tNone; }
    if (n == "pen") { if (argc(e, 2, 3, n)) { want(A(0), arg(e, 0), TK::Str, "the color"); want(A(1), arg(e, 1), TK::Int, "the width"); if (k > 2) want(A(2), arg(e, 2), TK::Bool, "filled"); } return S.tNone; }
    if (n == "drag") { if (argc(e, 4, 4, n)) for (size_t i = 0; i < 4; i++) want(A(i), arg(e, i), TK::Int, "the position"); return S.tNone; }
    if (n == "wait") { if (argc(e, 1, 1, n)) want(A(0), arg(e, 0), TK::Int, "the number of ticks"); return S.tNone; }
    if (n == "random") { if (argc(e, 1, 1, n)) want(A(0), arg(e, 0), TK::Int, "the argument"); return S.tInt; }
    if (n == "answer") { if (argc(e, 1, 4, n)) for (size_t i = 0; i < k; i++) want(A(i), arg(e, i), TK::Str, "the argument"); return S.tStr; }
    if (n == "ask") { if (argc(e, 1, 2, n)) for (size_t i = 0; i < k; i++) want(A(i), arg(e, i), TK::Str, "the argument"); return S.tStr; }
    if (n == "words" || n == "lines" || n == "items") { str1("the text"); return str_list(e); }
    if (n == "set_word" || n == "set_line" || n == "set_item") { if (argc(e, 3, 3, n)) { want(A(0), arg(e, 0), TK::Str, "the text"); want(A(1), arg(e, 1), TK::Int, "the index"); want(A(2), arg(e, 2), TK::Str, "the new text"); } return S.tStr; }
    if (n == "forward") return err(e, "C010", "forward() must be a statement of its own, or 'return forward()'");
    if (n == "send") {
      if (k < 2) return err(e, "C002", "send() needs an object and a message name");
      Type* t = arg(e, 0); if (t->k != TK::Var && t->k != TK::Obj) err(A(0), "C003", "send() needs an object, not " + type_text(t));
      if (A(1)->k != EK::Str) return err(A(1), "M004", "the message name must be a literal string");
      expr(A(1));
      auto it = S.msg_by_name.find(A(1)->s);
      if (it == S.msg_by_name.end() || (it->second->handlers.empty() && !it->second->engine)) return err(A(1), "M003", "no script handles message " + str_repr(A(1)->s));
      I(e).ck = CK::Send; return call_msg(e, it->second, 3);
    }
    for (size_t i = 0; i < k; i++) expr(A(i));
    static const std::set<string> obj_types = {"Stack","Background","Card","Button","Field","Object"};
    if (obj_types.count(n)) return err(e, "N030", n + " objects come from the stack; they cannot be constructed");
    if (n == "eval" || n == "exec" || n == "do") return err(e, "P133", n + "() is not supported: there is no interpreter in a compiled stack");
    return err(e, "N025", "'" + n + "' is not supported");
  }

  // ---- statements ----
  void assign(Expr* t, Type* v, Expr* src) {
    v = resolve(v);
    const Expr* at = src ? src : t;
    switch (t->k) {
      case EK::Name: {
        const string& n = t->s; ExprInfo& x = I(t);
        if (LocalVar* l = local(n)) {
          x.bind = Bind::Local; x.local = l; flow_at(at, v, l->cell, "'" + n + "'"); kill_name(n); fl.def.insert(n);
          Type* c = resolve(l->cell); x.decl = l->cell; x.t = c;
          if (v->k != TK::Var && c->k != TK::Var && !type_eq(v, c) && compatible_narrow(v, c)) fl.nar[n] = v;
          return;
        }
        if (VarInfo* sv = script_var(n)) {
          x.bind = Bind::Var; x.var = sv; flow_at(at, v, sv->cell, "'" + n + "'"); kill_name(n); Type* c = resolve(sv->cell); x.decl = sv->cell; x.t = c;
          if (v->k != TK::Var && c->k != TK::Var && !type_eq(v, c) && compatible_narrow(v, c)) fl.nar[n] = v;
          return;
        }
        return;
      }
      case EK::Tuple: {
        if (v->k == TK::Var) { for (auto* x : t->a) assign(x, U(), nullptr); return; }
        if (v->k == TK::Tuple) {
          if (v->a.size() != t->a.size()) { err(at, "T023", "cannot unpack " + std::to_string(v->a.size()) + " values into " + std::to_string(t->a.size()) + " names"); for (auto* x : t->a) assign(x, U(), nullptr); return; }
          for (size_t i = 0; i < t->a.size(); i++) assign(t->a[i], resolve(v->a[i]), src ? t->a[i] : nullptr);
          I(t).t = v; return;
        }
        if (v->k == TK::List) { for (auto* x : t->a) assign(x, resolve(v->a[0]), src ? x : nullptr); I(t).t = v; return; }
        err(at, "T023", "cannot unpack " + type_text(v)); for (auto* x : t->a) assign(x, U(), nullptr); return;
      }
      case EK::Attribute: {
        Type* bt = resolve(expr(t->a[0])); ExprInfo& x = I(t);
        if (bt->k == TK::Var) return;
        Type* s = strip(bt);
        if (s->k == TK::Class) {
          int i = s->cls->field_index(t->s);
          if (i < 0) { err(t, "N027", s->cls->name + " has no attribute '" + t->s + "'"); return; }
          x.field = i; x.cls = s->cls; FieldInfo* f = s->cls->field(t->s); flow_at(at, v, f->cell, "attribute '" + t->s + "'"); x.decl = f->cell; x.t = resolve(f->cell);
          kill_attr(t->s); string k = key_of(t); Type* c = resolve(f->cell);
          if (!k.empty() && v->k != TK::Var && c->k != TK::Var && !type_eq(v, c) && compatible_narrow(v, c)) fl.nar[k] = v;
          return;
        }
        if (s->k == TK::Obj) {
          int p = prop_find(t->s);
          if (p < 0 || (s->obj >= 0 && !prop_on(p, (Kind)s->obj)) || (s->obj < 0 && strcmp(kProps[p].kinds, "KGCUF"))) { err(t, "N027", string("a ") + obj_text(s->obj) + " has no property '" + t->s + "'"); return; }
          if (!kProps[p].writable) { err(t, "N031", "property '" + t->s + "' cannot be changed"); return; }
          x.prop = p; char ty = kProps[p].type; Type* w = ty == 'S' ? S.tStr : ty == 'I' ? S.tInt : ty == 'B' ? S.tBool : mk(TK::Tuple, {S.tInt, S.tInt, S.tInt, S.tInt});
          x.t = w; if (!assignable(v, w)) err(at, "T001", "property '" + t->s + "' is " + type_text(w) + ", but this is " + type_text(v));
          return;
        }
        err(t, "N027", type_text(bt) + " has no attribute '" + t->s + "'"); return;
      }
      case EK::Subscript: {
        Type* bt = resolve(expr(t->a[0])); Type* it = resolve(expr(t->a[1]));
        if (bt->k == TK::Var) return;
        Type* s = strip(bt); ExprInfo& x = I(t);
        if (s->k == TK::List) { if (it->k != TK::Int && it->k != TK::Var) err(t->a[1], "T022", "an index must be int, not " + type_text(it)); flow_at(at, v, s->a[0], "the list's element"); x.t = resolve(s->a[0]); return; }
        if (s->k == TK::Dict) { key_ok(t->a[1], it); flow_at(t->a[1], it, s->a[0], "the dict's key"); flow_at(at, v, s->a[1], "the dict's value"); x.t = resolve(s->a[1]); return; }
        if (s->k == TK::Class) { FuncInfo* m = s->cls->method("__setitem__"); if (!m) { err(t, "T022", s->cls->name + " does not define __setitem__"); return; } flow_at(t->a[1], it, m->sig->params[0], "the index"); flow_at(at, v, m->sig->params[1], "the value"); kill_dotted(); x.t = resolve(m->sig->params[1]); return; }
        err(t, "T022", "cannot assign to an element of " + type_text(bt) + (s->k == TK::Str ? " (strings cannot be changed)" : "")); return;
      }
      default: return;
    }
  }
  void block(const vector<Stmt*>& b) {
    for (auto& s : b) {
      if (fl.dead) {                    // code that can never run is still checked, but nothing follows from it
        Flow keep = fl; fl.dead = false; for (auto& l : fn->locals) fl.def.insert(l.name);
        for (size_t i = &s - &b[0]; i < b.size(); i++) { stmt(b[i]); fl.dead = false; }
        fl = keep; fl.dead = true; return;
      }
      stmt(s);
    }
  }
  void loop_head(const vector<Stmt*>& body, Expr* target) {
    std::set<string> as; assigned(body, as, nullptr); if (target) targets(target, as);
    for (auto& n : as) kill_name(n);
    kill_dotted();
  }
  bool is_forward(Expr* e) { return e && e->k == EK::Call && e->a[0]->k == EK::Name && e->a[0]->s == "forward" && !local("forward"); }
  void do_forward(Expr* e) {
    if (fn->kind != FK::Handler) { err(e, "C010", "forward() works only inside a message handler"); return; }
    if (e->a.size() != 1 || !e->kw.empty()) err(e, "C002", "forward() takes no arguments");
    I(e).ck = CK::Forward; I(e).msg = fn->msg; I(e).t = resolve(fn->sig->ret); fl.dead = true;
  }
  void stmt(Stmt* s) {
    switch (s->k) {
      case SK::Expr:
        if (is_forward(s->value)) { do_forward(s->value); return; }
        { Type* t = resolve(expr(s->value)); if (t->k == TK::Iter) err(s->value, "T010", "this has no effect"); }
        return;
      case SK::Assign: {
        Type* v = resolve(expr(s->value));
        if (v->k == TK::Iter) { err(s->value, "T010", "this can only be looped over; wrap it in list(...) to keep it"); v = U(); }
        for (auto* t : s->targets) assign(t, v, s->value);
        return;
      }
      case SK::AnnAssign: {
        if (s->target->k == EK::Attribute) {
          if (s->target->a[0]->k != EK::Name || fn->kind != FK::Method || s->target->a[0]->s != fn->def->params[0].name) { err(s->target, "N032", "only self attributes can be annotated"); return; }
          if (s->value) assign(s->target, expr(s->value), s->value);
          return;
        }
        LocalVar* l = fn->kind == FK::Init ? nullptr : local(s->target->s);
        if (fn->kind != FK::Init) {
          if (!l) { err(s->target, "N033", "'" + s->target->s + "' is global here and cannot be annotated"); return; }
          if (!ann_done.count(s->id)) { ann_done.insert(s->id); fix_cell(l->cell, annotation(s->ann), ps(s->target), "'" + l->name + "'"); }
        }
        if (s->value) assign(s->target, expr(s->value), s->value);
        return;
      }
      case SK::AugAssign: {
        Expr* t = s->target; Type* a = resolve(expr(t)); Type* b = resolve(expr(s->value));
        if (a->k == TK::Var && t->k == EK::Name && !local(t->s)) { VarInfo* g = script_var(t->s); if (g && g->global && (numeric(b) || b->k == TK::Str || b->k == TK::List)) { flow(b, g->cell); a = resolve(g->cell); } }   // globals start empty
        if (a->k == TK::List && s->name == "Add") { // in place
          if (b->k != TK::Var && (b->k != TK::List || !unify(a->a[0], b->a[0]))) err(s->value, "T011", "'+=' on a list needs a list of the same type, not " + type_text(b));
          aug_type[s->id] = a; if (t->k == EK::Attribute && I(t).prop >= 0) {} return;
        }
        if (a->k == TK::List) { err(s->target, "T011", "only '+=' works on a list"); return; }
        Type* r = binop_t(t, s->name, a, b, s->value); aug_type[s->id] = r;
        ExprInfo save = I(t);
        assign(t, r, s->value);
        if (t->k == EK::Attribute || t->k == EK::Subscript) { ExprInfo& x = I(t); x.t = save.t; x.decl = save.decl; x.prop = save.prop; if (save.prop >= 0 && !kProps[save.prop].writable) {} }
        else { I(t).t = save.t; I(t).decl = save.decl; }
        return;
      }
      case SK::If: {
        Flow t, f; cond(s->value, t, f);
        fl = t; block(s->body); Flow a = fl;
        fl = f; block(s->orelse); fl = merge(a, fl, this); return;
      }
      case SK::While: {
        bool forever = s->value->k == EK::Bool && s->value->i;
        loop_head(s->body, nullptr);
        Flow t, f; cond(s->value, t, f);
        vector<Flow> brk, cont; loops.push_back({&brk, &cont});
        fl = t; block(s->body); loops.pop_back();
        Flow out = f; if (forever) out.dead = true;
        for (auto& b : brk) out = merge(out, b, this);
        // conditions re-tested after the body may have invalidated nothing new: loop_head already removed it
        fl = out; return;
      }
      case SK::For: {
        Type* it = resolve(expr(s->value)); Type* el = iter_elem(s->value, it);
        loop_head(s->body, s->target); Flow before = fl;
        vector<Flow> brk, cont; loops.push_back({&brk, &cont});
        if (el) assign(s->target, el, nullptr); else { bind_unknown(s->target); }
        block(s->body); loops.pop_back();
        Flow out = before; for (auto& b : brk) out = merge(out, b, this);
        fl = out; return;
      }
      case SK::Break: if (loops.empty()) { err(s, "F002", "'break' outside a loop"); return; } loops.back().breaks->push_back(fl); fl.dead = true; return;
      case SK::Continue: if (loops.empty()) { err(s, "F002", "'continue' outside a loop"); return; } fl.dead = true; return;
      case SK::Return:
        if (in_finally) err(s, "F003", "'return' inside finally is not supported");
        if (is_forward(s->value)) { do_forward(s->value); return; }
        { Type* t = s->value ? resolve(expr(s->value)) : S.tNone;
          if (t->k == TK::Iter) err(s->value, "T010", "wrap this in list(...) first");
          else if (fn->kind == FK::Init) err(s, "F002", "'return' outside a handler");
          else if (!flow(t, fn->sig->ret)) { Pos p = s->value ? ps(s->value) : ps(s->line, s->col); if (report) d.error(p, "T001", "the result of '" + fn->name + "' is " + type_text(fn->sig->ret) + ", but this returns " + type_text(t)); } }
        fl.dead = true; return;
      case SK::Pass: case SK::Import: return;
      case SK::Global: return;
      case SK::FunctionDef: case SK::ClassDef: return;
      case SK::Raise: {
        if (!s->value) { if (!handler_depth) err(s, "F004", "'raise' without an exception works only inside 'except'"); fl.dead = true; return; }
        if (s->value->k == EK::Name && !local(s->value->s) && !script_var(s->value->s)) {
          ClassInfo* c = class_lookup(sc, s->value->s);
          if (c) { if (!c->is_exc) err(s->value, "F005", c->name + " is not an exception class"); ExprInfo& x = I(s->value); x.bind = Bind::ClassRef; x.cls = c; x.t = cls_t(c); FuncInfo* in = c->method("__init__"); if (in && in->sig && !in->sig->params.empty()) err(s->value, "C002", c->name + "() needs arguments"); fl.dead = true; return; }
        }
        Type* t = resolve(expr(s->value));
        if (t->k != TK::Var && (t->k != TK::Class || !t->cls->is_exc)) err(s->value, "F005", "only exceptions can be raised, not " + type_text(t));
        fl.dead = true; return;
      }
      case SK::Assert: {
        Flow t, f; cond(s->value, t, f);
        if (s->ann) { fl = f; Type* m = expr(s->ann); need_printable(s->ann, m); if (!unk(m) && resolve(m)->k != TK::Str) err(s->ann, "C003", "the assert message must be str"); }
        fl = t; return;
      }
      case SK::Delete:
        for (auto* t : s->targets) {
          Type* b = resolve(expr(t->a[0])); Type* it = resolve(expr(t->a[1]));
          if (b->k == TK::Var) continue;
          Type* q = strip(b);
          if (q->k == TK::List) { if (it->k != TK::Int && it->k != TK::Var) err(t->a[1], "T022", "an index must be int, not " + type_text(it)); }
          else if (q->k == TK::Dict) { if (it->k != TK::Var && !type_eq(it, q->a[0])) err(t->a[1], "T022", "this dict's keys are " + type_text(q->a[0]) + ", not " + type_text(it)); }
          else err(t, "T022", "cannot delete from " + type_text(b));
        }
        return;
      case SK::Try: {
        std::set<string> as; assigned(s->body, as, nullptr);
        Flow start = fl; block(s->body);
        Flow body_end = fl;
        if (!s->orelse.empty()) { block(s->orelse); body_end = fl; }
        Flow exc = start; { Flow k = fl; fl = exc; for (auto& n : as) kill_name(n); kill_dotted(); exc = fl; fl = k; }
        Flow out = body_end;
        std::set<string> as_all = as; 
        for (auto& h : s->handlers) {
          fl = exc; Type* ht = nullptr;
          vector<Expr*> ts; if (h.type) { if (h.type->k == EK::Tuple) ts = h.type->a; else ts = {h.type}; }
          for (auto* t : ts) {
            ClassInfo* c = t->k == EK::Name && !local(t->s) ? class_lookup(sc, t->s) : nullptr;
            if (!c || !c->is_exc) { err(t, "F005", t->k == EK::Name && local(t->s) ? "'" + t->s + "' is a variable in this whole handler, not an exception class" : "'except' needs exception classes"); continue; }
            I(t).cls = c; I(t).bind = Bind::ClassRef; I(t).t = cls_t(c); Type* ct = cls_t(c); if (!ht) ht = ct; else ht = join(ht, ct);
          }
          if (!h.name.empty()) {
            LocalVar* l = local(h.name);
            if (l && ht) { if (!flow(ht, l->cell)) { if (report) d.error(ps(h.line, h.col), "T001", "'" + h.name + "' is " + type_text(l->cell) + " elsewhere"); } kill_name(h.name); fl.def.insert(h.name); if (compatible_narrow(ht, resolve(l->cell)) && !type_eq(ht, resolve(l->cell))) fl.nar[h.name] = ht; exc_var[{s->id, h.line}] = l; }
            if (!l) err(s, "N033", "'" + h.name + "' is global here and cannot be used with 'as'");
          }
          handler_depth++; block(h.body); handler_depth--;
          if (!h.name.empty()) { fl.def.erase(h.name); kill_name(h.name); }
          std::set<string> as2; assigned(h.body, as2, nullptr); as_all.insert(as2.begin(), as2.end());
          out = merge(out, fl, this);
        }
        if (!s->finally.empty()) {
          assigned(s->orelse, as_all, nullptr);
          Flow fin = start; fl = fin; for (auto& n : as_all) kill_name(n); kill_dotted(); fin = fl; fin.dead = false;
          // names defined on every way in
          fl = fin; bool inf = in_finally; in_finally = true; auto saved = loops; loops.clear(); block(s->finally); loops = saved; in_finally = inf;
          bool fin_dead = fl.dead;
          std::set<string> newdef; for (auto& n : fl.def) if (!fin.def.count(n)) newdef.insert(n);
          std::set<string> as3; assigned(s->finally, as3, nullptr);
          fl = out; for (auto& n : as3) kill_name(n); kill_dotted(); fl.def.insert(newdef.begin(), newdef.end()); if (fin_dead) fl.dead = true;
          return;
        }
        fl = out; return;
      }
    }
  }
  std::set<int> ann_done; std::map<int, Type*>& aug_type = S.aug_type; std::map<std::pair<int, int>, LocalVar*>& exc_var = S.exc_var; bool in_finally = false;

  void func(FuncInfo& f) {
    fn = &f; sc = f.script; fl = Flow(); comps.clear(); loops.clear(); handler_depth = 0; in_finally = false;
    if (!f.sig) return;
    if (f.kind == FK::Init) {
      for (auto* st : f.script->mod.body) if (st->k == SK::Assign || st->k == SK::AnnAssign) { init_line = st->line; stmt(st); init_line = 0; }
      return;
    }
    for (auto& l : f.locals) if (l.is_param) fl.def.insert(l.name);
    block(f.def->body);
    if (!fl.dead && !flow(S.tNone, f.sig->ret)) err(f.def, "F006", "'" + f.name + "' must return " + type_text(f.sig->ret) + ", but can reach its end without returning");
    for (auto& l : f.locals) if (unk(l.cell) && report) {
      if (l.is_param) err(f.def, "T004", "cannot work out the type of parameter '" + l.name + "' of '" + f.name + "' (nothing calls it with a known type); add an annotation");
    }
  }
  void class_defaults(ClassInfo& c) {
    if (!c.def) return;
    sc = c.script; fn = c.script->init; fl = Flow();
    for (auto* f : c.fields) if (f->def) { Type* t = expr(f->def); flow_at(f->def, t, f->cell, "attribute '" + f->name + "'"); }
  }
  void pass() {     // classes and script variables first, so that conflicts are reported where they are used
    for (auto& c : S.classes) class_defaults(c);
    for (auto& f : S.funcs) if (f.kind == FK::Init || (f.kind == FK::Method && f.name == "__init__")) func(f);
    for (auto& f : S.funcs) if (f.kind != FK::Init && !(f.kind == FK::Method && f.name == "__init__")) func(f);
  }
  bool has_unknown(Type* t, int depth = 0) { t = resolve(t); if (!t || t->k == TK::Var) return true; if (t->k == TK::Class || t->k == TK::Obj || depth > 30) return false; for (auto* x : t->a) if (has_unknown(x, depth + 1)) return true; return false; }
  bool run() {
    var_unknown = var();
    static const char* excs[][2] = {{"Exception",nullptr},{"ArithmeticError","Exception"},{"ZeroDivisionError","ArithmeticError"},{"OverflowError","ArithmeticError"},{"LookupError","Exception"},{"IndexError","LookupError"},{"KeyError","LookupError"},{"ValueError","Exception"},{"TypeError","Exception"},{"RuntimeError","Exception"},{"RecursionError","RuntimeError"},{"NotImplementedError","RuntimeError"},{"AttributeError","Exception"},{"NameError","Exception"},{"AssertionError","Exception"},{"TaroError","Exception"}};
    for (auto& x : excs) builtin_class(x[0], x[1]);
    if (!setup()) return false;
    S.info.resize(S.ids.expr + 1);            // string annotations added expressions
    // cards can be renamed: literal card names are then checked at run time only
    for (auto& s : S.scripts) for (auto& st : s.mod.stmts) for (auto* t : st->targets) if (t->k == EK::Attribute && t->s == "name") rename_seen = true;
    int n = 0;
    do { changed = false; pass(); if (++n > 200) { d.error({S.prj.files[0], 1, 1}, "T099", "type inference did not settle"); return false; } } while (changed && d.ok());
    if (!d.ok()) return false;
    // A container nothing is ever put into may hold anything: call its element type None. Likewise results that never arrive.
    for (int stage = 0; stage < 2; stage++) {
      bool any = false;
      auto dflt = [&](Type* c, Type* t) { if (!c) return; c = find(c); if (c->k == TK::Var && !c->bound) { c->bound = t; any = true; } };
      if (stage == 0) { for (auto& s : S.scripts) for (auto& e : s.mod.exprs) { ExprInfo& x = S.info[e->id]; bool dict = e->k == EK::Dict || e->k == EK::DictComp || (e->k == EK::Call && x.ck == CK::Builtin && e->a[0]->s == "dict"), list = e->k == EK::List || e->k == EK::ListComp || (e->k == EK::Call && x.ck == CK::Builtin && (e->a[0]->s == "list" || e->a[0]->s == "sorted")); if (dict) { dflt(x.c0, S.tStr); dflt(x.c1, S.tNone); } else if (list) dflt(x.c0, S.tNone); } }
      else for (auto& f : S.funcs) if (f.sig && f.kind != FK::Init) dflt(f.sig->ret, S.tNone);
      if (any) { n = 0; do { changed = false; pass(); if (++n > 200) return false; } while (changed && d.ok()); }
    }
    report = true; changed = false; pass();
    if (!d.ok()) return false;
    // everything must be known
    auto loc_pos = [&](FuncInfo& f) { return f.def ? script_pos(*f.script->src, f.def->line, f.def->col) : Pos{}; };
    for (auto& f : S.funcs) for (auto& l : f.locals) if (has_unknown(l.cell)) d.error(loc_pos(f), "T004", "cannot work out the type of '" + l.name + "' in '" + f.name + "' (" + type_text(l.cell) + "); add an annotation");
    for (auto& v : S.vars) if (has_unknown(v.cell)) d.error(v.pos, "T004", "cannot work out the type of '" + v.name + "' (" + type_text(v.cell) + "); add an annotation");
    for (auto& c : S.classes) for (auto* f : c.fields) if (has_unknown(f->cell)) d.error(f->pos, "T004", "cannot work out the type of attribute '" + f->name + "' (" + type_text(f->cell) + "); add an annotation");
    for (auto& s : S.scripts) for (auto& e : s.mod.exprs) { Type* t = S.info[e->id].t; if (t && has_unknown(t) && d.ok()) d.error(script_pos(*s.src, e->line, e->col), "T004", "cannot work out the type of this (" + type_text(t) + "); add an annotation"); }
    for (auto& v : S.globals) { Type* t = resolve(v.second->cell); if (t->k == TK::Class || t->k == TK::Tuple || t->k == TK::Obj) d.error(v.second->pos, "N034", "global '" + v.first + "' has type " + type_text(t) + ", which has no empty value; declare it at script level instead"); }
    for (auto& f : S.funcs) if (f.sig && f.kind != FK::Init) { Type* r = resolve(f.sig->ret); if (r->k == TK::Var) { Type* c = find(f.sig->ret); c->bound = S.tNone; } }
    return d.ok();
  }
};

Sema::Sema(Project& p, Diags& dd) : prj(p), d(dd) {
  auto mk = [&](TK k) { types.push_back({k, {}}); return &types.back(); };
  tInt = mk(TK::Int); tFloat = mk(TK::Float); tBool = mk(TK::Bool); tStr = mk(TK::Str); tNone = mk(TK::None);
}
ClassInfo* Sema::exc(const char* n) { for (auto* c : builtin_classes) if (c->name == n) return c; return nullptr; }
bool Sema::run() { Impl i(*this); return i.run(); }
ScriptInfo* Sema::script_of(u32 obj) { for (auto& s : scripts) if (s.obj == obj) return &s; return nullptr; }
FuncInfo* Sema::static_handler(ScriptInfo* s, MsgSig* m) {
  auto in = [&](u32 ob) -> FuncInfo* { ScriptInfo* x = script_of(ob); if (!x) return nullptr; auto it = x->funcs.find(m->name); return it == x->funcs.end() ? nullptr : it->second; };
  const World& W = prj.world; const Obj& o = W.objs[s->obj];
  if (FuncInfo* f = in(s->obj)) return f;                      // own script always comes first
  if (o.kind == K_BUTTON || o.kind == K_FIELD) {
    if (W.objs[o.owner].kind == K_BACKGROUND) { for (u32 c : W.objs[o.stack].cards) if (W.objs[c].owner == o.owner && in(c)) return nullptr; }
    else if (FuncInfo* f = in(o.owner)) return f;
  }
  u32 bg = W.bg_of(s->obj);
  if (bg != NONE) if (FuncInfo* f = in(bg)) return f;
  return in(W.stack_of(s->obj));
}
string Sema::dump_types() const {
  string o;
  for (auto& s : scripts) {
    o += "script " + prj.world.path(s.obj) + "\n";
    for (auto& v : s.vars) o += "  var " + v.first + ": " + type_text(v.second->cell) + "\n";
    for (auto& c : s.classes) { o += "  class " + c.first + (c.second->base ? "(" + c.second->base->name + ")" : "") + "\n"; for (auto* f : c.second->fields) o += "    attr " + f->name + ": " + type_text(f->cell) + "\n"; }
    for (auto& f : funcs) if (f.script == &s && f.def) {
      o += "  def " + (f.cls ? f.cls->name + "." : "") + f.name + "("; size_t sk = f.kind == FK::Method ? 1 : 0;
      for (size_t i = 0; i < f.pnames.size(); i++) o += (i ? ", " : "") + f.pnames[i] + ": " + type_text(f.sig->params[i]);
      (void)sk; o += ") -> " + type_text(f.sig->ret) + "\n";
      for (auto& l : f.locals) if (!l.is_param) o += "    " + l.name + ": " + type_text(l.cell) + "\n";
    }
    for (auto& e : s.mod.exprs) { auto& x = info[e->id]; if (x.t && e->k != EK::Formatted) o += "  @" + std::to_string(e->line) + ":" + std::to_string(e->col) + " " + type_text(x.t) + "\n"; }
  }
  for (auto& g : globals) o += "global " + g.first + ": " + type_text(g.second->cell) + "\n";
  for (auto& m : msgs) if (!m.handlers.empty()) { o += "message " + m.name + "("; for (size_t i = 0; i < m.sig.params.size(); i++) o += (i ? ", " : "") + type_text(m.sig.params[i]); o += ") -> " + type_text(m.sig.ret) + "\n"; }
  return o;
}
string Sema::dump_paths() const {
  string o;
  for (auto& m : msgs) if (!m.handlers.empty()) { o += m.name + ":"; for (auto* h : m.handlers) o += " " + prj.world.path(h->script->obj); o += "\n"; }
  Sema* self = const_cast<Sema*>(this);
  for (auto& s : self->scripts) for (auto& e : s.mod.exprs) { auto& x = info[e->id]; if (x.ck == CK::Message) { FuncInfo* f = self->static_handler(&s, x.msg); o += "call " + prj.world.path(s.obj) + ":" + std::to_string(e->line) + " " + x.msg->name + " -> " + (f ? prj.world.path(f->script->obj) : "walk") + "\n"; } }
  return o;
}
}  // namespace taro

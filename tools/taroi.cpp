// Reference interpreter: taroi project.xml [app options] [--check-types]
#include <pthread.h>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <set>
#include "front.h"
#include "interp/interp.h"
using namespace taro;
static int g_argc; static char** g_argv; static int g_rc;
static string describe(const IVal& v) { return ival_kind(v); }
// Does a run-time value have the inferred type?
static bool fits(const IVal& v, Type* t, World& w, int depth = 0) {
  t = resolve(t); if (!t || depth > 6) return true;
  switch (t->k) {
    case TK::None: return v.k == VK::None; case TK::Int: return v.k == VK::Int; case TK::Float: return v.k == VK::Float; case TK::Bool: return v.k == VK::Bool; case TK::Str: return v.k == VK::Str;
    case TK::Opt: return v.k == VK::None || fits(v, t->a[0], w, depth);
    case TK::List: if (v.k != VK::List) return false; for (auto& x : v.p->v) if (!fits(x, t->a[0], w, depth + 1)) return false; return true;
    case TK::Tuple: if (v.k != VK::Tuple || v.p->v.size() != t->a.size()) return false; for (size_t i = 0; i < t->a.size(); i++) if (!fits(v.p->v[i], t->a[i], w, depth + 1)) return false; return true;
    case TK::Dict: if (v.k != VK::Dict) return false; for (size_t i = 0; 2 * i < v.p->v.size(); i++) if (v.p->alive[i] && (!fits(v.p->v[2*i], t->a[0], w, depth + 1) || !fits(v.p->v[2*i+1], t->a[1], w, depth + 1))) return false; return true;
    case TK::Class: return v.k == VK::Inst && icls_is(*v.p, t->cls->name);
    case TK::Obj: return v.k == VK::Obj && (t->obj < 0 || w.objs[World::h_idx(v.i)].kind == (Kind)t->obj);
    case TK::Iter: return v.k == VK::Iter; case TK::Var: return true;
  }
  return true;
}
// The same through whole object graphs, for values read back from a saved image.
static bool fits_all(const IVal& v, Type* t, World& w, std::set<std::pair<const IObj*, Type*>>& seen, int depth = 0) {
  t = resolve(t); if (!t || t->k == TK::Var) return true;
  if (depth > 2000) return false;
  if (t->k == TK::Opt) { if (v.k == VK::None) return true; t = resolve(t->a[0]); }
  if (t->k != TK::List && t->k != TK::Tuple && t->k != TK::Dict && t->k != TK::Class) return fits(v, t, w);
  if (t->k == TK::Class ? v.k != VK::Inst : v.k != (t->k == TK::List ? VK::List : t->k == TK::Tuple ? VK::Tuple : VK::Dict)) return false;
  if (!seen.insert({v.p.get(), t}).second) return true;
  if (t->k == TK::List) { for (auto& x : v.p->v) if (!fits_all(x, t->a[0], w, seen, depth + 1)) return false; return true; }
  if (t->k == TK::Tuple) { if (v.p->v.size() != t->a.size()) return false; for (size_t i = 0; i < t->a.size(); i++) if (!fits_all(v.p->v[i], t->a[i], w, seen, depth + 1)) return false; return true; }
  if (t->k == TK::Dict) { for (size_t i = 0; 2 * i < v.p->v.size(); i++) if (v.p->alive[i] && (!fits_all(v.p->v[2*i], t->a[0], w, seen, depth + 1) || !fits_all(v.p->v[2*i+1], t->a[1], w, seen, depth + 1))) return false; return true; }
  if (!icls_is(*v.p, t->cls->name)) return false;
  ClassInfo* c = t->cls; std::function<ClassInfo*(ClassInfo*)> find = [&](ClassInfo* k) -> ClassInfo* { if (k->name == icls_name(*v.p)) return k; for (auto* s : k->subs) if (ClassInfo* r = find(s)) return r; return nullptr; };
  c = find(c); if (!c) return false;
  for (auto& a : v.p->attr) { FieldInfo* f = c->field(a.first); if (!f || !fits_all(a.second, f->cell, w, seen, depth + 1)) return false; }
  return true;
}
static int run() {
  bool check = false; vector<char*> args{g_argv[0]};
  for (int i = 2; i < g_argc; i++) { if (!strcmp(g_argv[i], "--check-types")) check = true; else args.push_back(g_argv[i]); 
  }
  Project p; Diags d; std::unique_ptr<Sema> s;
  if (!front_end(g_argv[1], p, s, d)) { fputs(d.text().c_str(), stderr); return 1; }
  vector<Module*> mods; for (auto& x : s->scripts) mods.push_back(&x.mod);
  std::map<string, char> gd; for (auto& g : s->globals) { Type* t = resolve(g.second->cell); gd[g.first] = t->k == TK::List ? 'l' : t->k == TK::Dict ? 'd' : t->k == TK::Opt || t->k == TK::None ? 'n' : type_code(t); }
  int bad = 0; World& w = p.world;
  Observer ob; if (check) ob = [&](const Expr* e, const IVal& v) { ExprInfo& x = s->info[e->id]; if (x.t && !x.cond && !fits(v, x.t, w)) { if (bad++ < 5) fprintf(stderr, "type check: line %d col %d has type %s but the value is %s\n", e->line, e->col, type_text(x.t).c_str(), describe(v).c_str()); } };
  Engine* e = make_interp(w, mods, gd, msg_sigs(*s), ob, [&](const string& owner, const string& name, const IVal& v) {
    std::set<std::pair<const IObj*, Type*>> seen; if (owner == "global") { for (auto& g : s->globals) if (g.first == name) return fits_all(v, g.second->cell, w, seen); return false; }
    for (auto& x : s->scripts) if (w.path(x.obj) == owner) { auto it = x.vars.find(name); return it != x.vars.end() && fits_all(v, it->second->cell, w, seen); }
    return false;
  }, p.hash());
  int rc = app_main((int)args.size(), args.data(), w, *e);
  if (bad) { fprintf(stderr, "type check: %d violations\n", bad); return 4; }
  return rc;
}
static void* thread_main(void*) { g_rc = run(); return nullptr; }
int main(int argc, char** argv) {
  if (argc < 2) { fprintf(stderr, "usage: taroi project.xml [--check-types] [options]\n"); return 2; }
  g_argc = argc; g_argv = argv;
  pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, size_t(2) << 30);     // deep recursion is part of the language
  pthread_t t; if (pthread_create(&t, &a, thread_main, nullptr)) { fprintf(stderr, "cannot start\n"); return 2; }
  pthread_join(t, nullptr); fflush(stdout); exit(g_rc);
}

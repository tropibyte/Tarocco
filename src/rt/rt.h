// Runtime internals. Rule: no owned C++ object may be alive when a function here raises.
#pragma once
#include "app/app.h"
#include "rt/layout.h"
namespace taro {
extern "C" {
extern Shadow* taro_shadow; extern u64 taro_depth, taro_sb_len, taro_roots_len; extern u32 taro_pos; extern TryRec* taro_try; extern HInst* taro_exc;
extern CD taro_class_Exception, taro_class_ArithmeticError, taro_class_ZeroDivisionError, taro_class_OverflowError, taro_class_LookupError, taro_class_IndexError, taro_class_KeyError, taro_class_ValueError, taro_class_TypeError, taro_class_RuntimeError, taro_class_RecursionError, taro_class_NotImplementedError, taro_class_AttributeError, taro_class_NameError, taro_class_AssertionError, taro_class_TaroError;
}
extern World* W; extern Program* prog; extern i64 g_steps, g_heap; extern bool g_gc_stress; extern const char* g_limit;
HStr* new_str(string_view s);
inline string_view sv(const HStr* s) { return {s->s, s->len}; }
[[noreturn]] void raise_h(CD* c, HStr* msg, bool pre = false);
[[noreturn]] void raise_lit(CD* c, const char* msg);
[[noreturn]] void unwind(HInst* e);
[[noreturn]] void limit(const char* what);
// Builds the message in an inner scope, so nothing owned is alive when control leaves.
#define RAISE(cd, expr) do { HStr* m__; { string t__ = (expr); m__ = new_str(t__); } raise_h(&cd, m__); } while (0)
#define RAISE_PRE(cd, expr) do { HStr* m__; { string t__ = (expr); m__ = new_str(t__); } raise_h(&cd, m__, true); } while (0)
#define TARO_ERR() do { HStr* m__ = new_str(W->err); raise_h(&taro_class_TaroError, m__); } while (0)
void charge(i64 n);
HList* new_list(TD* td, u64 cap);
void list_push(HList* l, u64 v);
HInst* new_inst(CD* c);
HDict* new_dict(TD* td);
void* rt_alloc(size_t n, u32 kind);
void gc_poll(bool force); void gc_collect(); u64 gc_objects();
void sb_add(const char* p, size_t n); inline void sb_add(string_view s) { sb_add(s.data(), s.size()); }
string_view sb_from(u64 mark);
void text_of(u64 v, TD* t, int mode);
bool eq_val(u64 a, u64 b, TD* t, bool ident);
int order_val(u64 a, u64 b, TD* t);
u64 call_script(u64 fn, u64* args);
bool uspace(u32 c);
struct Root { u64 at; explicit Root(void* p); };   // pins an object until the enclosing helper returns (see roots_len in TryRec)
extern "C" u64 taro_walk(Ctx* c);
u32 anchor_for(u32 target, u32 inherit, bool nested);
bool dict_eq(HDict* a, HDict* b); 
}  // namespace taro

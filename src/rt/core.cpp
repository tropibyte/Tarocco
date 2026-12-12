// Runtime core: heap and collector, raising, message path, engine, entry point.
#include <sys/mman.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include "rt/rt.h"
namespace taro {
extern "C" {
Shadow* taro_shadow; u64 taro_depth, taro_sb_len, taro_roots_len; u32 taro_pos; TryRec* taro_try; HInst* taro_exc;
#define EXC(n, base, key) CD taro_class_##n = {base, #n, "", 0, 0, nullptr, 1, key, 0, 0, 0, {0}};
EXC(Exception, nullptr, 0) EXC(ArithmeticError, &taro_class_Exception, 0) EXC(ZeroDivisionError, &taro_class_ArithmeticError, 0) EXC(OverflowError, &taro_class_ArithmeticError, 0) EXC(LookupError, &taro_class_Exception, 0) EXC(IndexError, &taro_class_LookupError, 0) EXC(KeyError, &taro_class_LookupError, 1)
EXC(ValueError, &taro_class_Exception, 0) EXC(TypeError, &taro_class_Exception, 0) EXC(RuntimeError, &taro_class_Exception, 0) EXC(RecursionError, &taro_class_RuntimeError, 0) EXC(NotImplementedError, &taro_class_RuntimeError, 0) EXC(AttributeError, &taro_class_Exception, 0) EXC(NameError, &taro_class_Exception, 0) EXC(AssertionError, &taro_class_Exception, 0) EXC(TaroError, &taro_class_Exception, 0)
// Reserved segments .tarotext and .tarodata (below): the compiler points these at the program's own code and data.
u64 taro_invoke(u64 fn, Ctx* c, u64* args, TryRec* r, u64* out);
[[noreturn]] void taro_jump(TryRec* r);
}
#if defined(__aarch64__)
static_assert(offsetof(TryRecA64, x19_28) == 24 && offsetof(TryRecA64, d8_15) == 104 && offsetof(TryRecA64, landing) == 168 && offsetof(TryRecA64, roots) == 200);
__asm__(R"(
.text
.balign 4
.macro GET r, s
  adrp \r, \s
  ldr \r, [\r, :lo12:\s]
.endm
.global taro_invoke
.type taro_invoke, %function
taro_invoke:
  stp x29, x30, [sp, #-32]!
  mov x29, sp
  stp x3, x4, [sp, #16]
  GET x10, taro_try
  str x10, [x3]
  mov x10, sp
  stp x10, x29, [x3, #8]
  stp x19, x20, [x3, #24]
  stp x21, x22, [x3, #40]
  stp x23, x24, [x3, #56]
  stp x25, x26, [x3, #72]
  stp x27, x28, [x3, #88]
  stp d8, d9, [x3, #104]
  stp d10, d11, [x3, #120]
  stp d12, d13, [x3, #136]
  stp d14, d15, [x3, #152]
  adr x10, 1f
  str x10, [x3, #168]
  GET x10, taro_shadow
  str x10, [x3, #176]
  GET x10, taro_depth
  str x10, [x3, #184]
  GET x10, taro_sb_len
  str x10, [x3, #192]
  GET x10, taro_roots_len
  str x10, [x3, #200]
  adrp x9, taro_try
  str x3, [x9, :lo12:taro_try]
  mov x9, x0
  mov x0, x1
  mov x1, x2
  blr x9
  ldp x3, x4, [sp, #16]
  str x0, [x4]
  ldr x10, [x3]
  adrp x9, taro_try
  str x10, [x9, :lo12:taro_try]
  mov x0, #0
2:
  ldp x29, x30, [sp], #32
  ret
1:
  mov x0, #1
  b 2b
.global taro_jump
.type taro_jump, %function
taro_jump:
  ldp x9, x29, [x0, #8]
  mov sp, x9
  ldp x19, x20, [x0, #24]
  ldp x21, x22, [x0, #40]
  ldp x23, x24, [x0, #56]
  ldp x25, x26, [x0, #72]
  ldp x27, x28, [x0, #88]
  ldp d8, d9, [x0, #104]
  ldp d10, d11, [x0, #120]
  ldp d12, d13, [x0, #136]
  ldp d14, d15, [x0, #152]
  ldr x9, [x0, #168]
  br x9
.global taro_on_stack
.type taro_on_stack, %function
taro_on_stack:
  stp x29, x30, [sp, #-16]!
  mov x29, sp
  mov sp, x0
  mov x9, x1
  mov w0, w2
  mov x1, x3
  blr x9
  mov sp, x29
  ldp x29, x30, [sp], #16
  ret
)");
#else
#if !defined(__ANDROID__)             // there the compiler adds two segments of its own, see elf.cpp
__asm__(R"(
.section .tarotext,"ax",@progbits
.global taro_code_slot
taro_code_slot: .fill 16, 1, 0xCC
.section .tarodata,"aw",@progbits
.global taro_data_slot
taro_data_slot: .fill 16, 1, 0
)");
#endif
__asm__(R"(
.text
.global taro_invoke
taro_invoke:
  push %rbp
  push %rbx
  push %r12
  push %r13
  push %r14
  push %r15
  sub $8, %rsp
  mov %rcx, %r12
  mov %r8, %r13
  mov taro_try, %rax
  mov %rax, 0(%rcx)
  mov %rsp, 8(%rcx)
  mov %rbp, 16(%rcx)
  mov %rbx, 24(%rcx)
  mov %r12, 32(%rcx)
  mov %r13, 40(%rcx)
  mov %r14, 48(%rcx)
  mov %r15, 56(%rcx)
  lea 1f(%rip), %rax
  mov %rax, 64(%rcx)
  mov taro_shadow, %rax
  mov %rax, 72(%rcx)
  mov taro_depth, %rax
  mov %rax, 80(%rcx)
  mov taro_sb_len, %rax
  mov %rax, 88(%rcx)
  mov taro_roots_len, %rax
  mov %rax, 96(%rcx)
  mov %rcx, taro_try
  mov %rdi, %rax
  mov %rsi, %rdi
  mov %rdx, %rsi
  call *%rax
  mov %rax, (%r13)
  mov (%r12), %rax
  mov %rax, taro_try
  xor %eax, %eax
2:
  add $8, %rsp
  pop %r15
  pop %r14
  pop %r13
  pop %r12
  pop %rbx
  pop %rbp
  ret
1:
  mov $1, %eax
  jmp 2b
.global taro_jump
taro_jump:
  mov 8(%rdi), %rsp
  mov 16(%rdi), %rbp
  mov 24(%rdi), %rbx
  mov 32(%rdi), %r12
  mov 40(%rdi), %r13
  mov 48(%rdi), %r14
  mov 56(%rdi), %r15
  jmp *64(%rdi)
.global taro_on_stack
taro_on_stack:
  push %rbp
  mov %rsp, %rbp
  mov %rdi, %rsp
  mov %rsi, %rax
  mov %edx, %edi
  mov %rcx, %rsi
  call *%rax
  mov %rbp, %rsp
  pop %rbp
  ret
)");
#endif
extern "C" int taro_on_stack(void* top, int (*fn)(int, char**), int argc, char** argv);

World* W; Program* prog; i64 g_steps, g_heap; bool g_gc_stress; const char* g_limit;
static vector<Hdr*>* heap; static u64 since_gc, gc_limit = 16u << 20; static u32 epoch = 1;
static u64 roots[4096];
static TryRec* top_rec; static vector<u32>* script_of;

[[noreturn]] static void fatal(const char* m) { fprintf(stderr, "fatal: %s\n", m); _Exit(70); }
void* rt_alloc(size_t n, u32 kind) {
  auto* h = (Hdr*)calloc(1, n); if (!h) fatal("out of memory");
  h->kind = kind; h->mark = epoch; heap->push_back(h); since_gc += n; return h;
}
Root::Root(void* p) : at(taro_roots_len) { if (taro_roots_len >= 4096) fatal("root stack overflow"); roots[taro_roots_len++] = (u64)p; }

HStr* new_str(string_view s) {
  auto* o = (HStr*)rt_alloc(offsetof(HStr, s) + s.size() + 1, HK_STR); o->len = s.size(); if (s.size()) memcpy(o->s, s.data(), s.size());
  o->cps = utf8_count(s); return o;
}
HList* new_list(TD* td, u64 cap) { auto* l = (HList*)rt_alloc(sizeof(HList), HK_LIST); l->td = td; if (cap) { l->v = (u64*)malloc(8 * cap); if (!l->v) fatal("out of memory"); l->cap = cap; since_gc += 8 * cap; } return l; }
void list_push(HList* l, u64 v) {
  if (l->len == l->cap) { u64 c = l->cap ? l->cap * 2 : 4; l->v = (u64*)realloc(l->v, 8 * c); if (!l->v) fatal("out of memory"); since_gc += 8 * (c - l->cap); l->cap = c; }
  l->v[l->len++] = v;
}
HInst* new_inst(CD* c) { auto* o = (HInst*)rt_alloc(offsetof(HInst, v) + 8 * (c->nfields + 1), HK_INST); o->cls = c; return o; }

// ---- collector: precise mark and sweep, only at taro_enter / taro_backedge ----
static vector<u64>* work;
static void mark(u64 p) { if (!p) return; auto* h = (Hdr*)p; if (h->mark == epoch || h->mark == HK_STATIC) return; h->mark = epoch; work->push_back(p); }
static void mark_td(u64 v, TD* t) { if (t->isref) mark(v); }
void gc_collect() {
  epoch++; if (epoch == HK_STATIC) epoch = 1;
  for (Shadow* s = TARO_FAULT("rt.gc_skip_frame") && taro_shadow ? taro_shadow->prev : taro_shadow; s; s = s->prev) for (u64 i = 0; i < s->n; i++) mark(s->v[i]);
  for (u64 i = 0; i < prog->nvars; i++) { VarD& d = prog->vars[i]; if (d.td->isref && d.slot->set && !TARO_FAULT("rt.gc_skip_vars")) mark(d.slot->v); }
  for (u64 i = 0; i < taro_roots_len; i++) mark(roots[i]);
  mark((u64)taro_exc);
  while (!work->empty()) {
    u64 p = work->back(); work->pop_back(); auto* h = (Hdr*)p;
    switch (h->kind) {
      case HK_LIST: { auto* l = (HList*)p; if (l->td->a[0]->isref) for (u64 i = 0; i < l->len; i++) mark(l->v[i]); break; }
      case HK_DICT: { auto* d = (HDict*)p; bool k = d->td->a[0]->isref, v = d->td->a[1]->isref; for (u64 i = 0; i < d->used; i++) if (d->e[i].alive) { if (k) mark(d->e[i].key); if (v) mark(d->e[i].val); } break; }
      case HK_TUPLE: { auto* t = (HTuple*)p; for (u64 i = 0; i < t->td->n; i++) mark_td(t->v[i], t->td->a[i]); break; }
      case HK_INST: { auto* o = (HInst*)p; mark((u64)o->msg); u64 m = o->cls->refmask & o->mask; for (u64 i = 0; m; i++, m >>= 1) if (m & 1) mark(o->v[i]); break; }
      default: break;
    }
  }
  size_t k = 0; u64 live = 0;
  for (Hdr* h : *heap) {
    if (h->mark == epoch) { (*heap)[k++] = h; live += 64; continue; }
    if (h->kind == HK_LIST) free(((HList*)h)->v);
    if (h->kind == HK_DICT) { free(((HDict*)h)->e); free(((HDict*)h)->ix); }
    if (TARO_FAULT("rt.gc_poison") || g_gc_stress) { if (h->kind == HK_STR) memset(((HStr*)h)->s, '?', ((HStr*)h)->len); else if (h->kind == HK_LIST) ((HList*)h)->len = 0; }
    free(h);
  }
  heap->resize(k); since_gc = 0; gc_limit = std::max<u64>(16u << 20, live * 2);
}
u64 gc_objects() { return heap->size(); }
void gc_poll(bool) { if (since_gc > gc_limit || g_gc_stress) gc_collect(); }

// ---- raising ----
[[noreturn]] void unwind(HInst* e) {
  taro_exc = e; TryRec* r = taro_try; taro_try = r->prev; taro_shadow = r->shadow; taro_depth = r->depth; if (!TARO_FAULT("rt.sb_not_restored")) taro_sb_len = r->sb;
  taro_roots_len = r->roots;
  taro_jump(r);
}
static void stamp(HInst* e) { if (!(e->meta & 2) || TARO_FAULT("rt.restamp")) e->meta = (e->meta & 1) | 2 | (u64)taro_pos << 8; }
[[noreturn]] void raise_h(CD* c, HStr* m, bool pre) { HInst* e = new_inst(c); e->msg = m; if (pre) e->meta |= 1; stamp(e); unwind(e); }
[[noreturn]] void raise_lit(CD* c, const char* m) { raise_h(c, new_str(m)); }
[[noreturn]] void limit(const char* what) { g_limit = what; taro_try = top_rec; unwind(nullptr); }
void charge(i64 n) { g_heap += n; if (g_heap > W->max_heap || n < 0) limit("memory limit reached"); }
extern "C" {
void taro_raise(HInst* e) { stamp(e); unwind(e); }
void taro_overflow() { raise_lit(&taro_class_OverflowError, "integer overflow"); }
void taro_unset(const char* n) { RAISE(taro_class_NameError, string("name '") + n + "' is not defined"); }
void taro_missing_attr(HInst* o, const char* n) { RAISE(taro_class_AttributeError, string("'") + o->cls->name + "' object has no attribute '" + n + "'"); }
void taro_chk_none(u64 v, u64 code, const char* n) {
  if (v) return;
  switch (code) {
    case 0: RAISE(taro_class_AttributeError, string("'NoneType' object has no attribute '") + n + "'");
    case 1: raise_lit(&taro_class_TypeError, "object of type 'NoneType' has no len()");
    case 2: raise_lit(&taro_class_TypeError, "'NoneType' object is not subscriptable");
    case 3: raise_lit(&taro_class_TypeError, "'NoneType' object does not support item assignment");
    case 4: raise_lit(&taro_class_TypeError, "'NoneType' object does not support item deletion");
    case 7: raise_lit(&taro_class_TypeError, "'NoneType' object is not reversible");
    default: raise_lit(&taro_class_TypeError, "'NoneType' object is not iterable");
  }
}
void taro_enter() {
  if (taro_depth >= (u64)W->max_depth) raise_lit(&taro_class_RecursionError, "maximum recursion depth exceeded");
  taro_depth++;
  if (++g_steps > W->max_steps) limit("step limit reached");
  gc_poll(false);
}
void taro_backedge() { if (++g_steps > W->max_steps) limit("step limit reached"); gc_poll(false); }

// ---- message path ----
static u32 path_next(Ctx* c) {
  const Obj& t = W->objs[c->start]; bool part = t.kind == K_BUTTON || t.kind == K_FIELD;
  while (c->stage < 8) {
    u32 x = NONE; bool moved = W->cur != c->anchor;
    switch (c->stage++) {
      case 0: x = c->start; break;
      case 1: if (part) { bool on_card = W->objs[t.owner].kind == K_CARD; if (on_card) x = t.owner; else if (c->anchor != NONE && W->objs[c->anchor].owner == t.owner) x = c->anchor; } break;
      case 2: x = W->bg_of(c->start); if (TARO_FAULT("rt.path_skip_bg")) x = NONE; break;
      case 3: x = W->stack_of(c->start); break;
      case 4: if (moved && !TARO_FAULT("rt.no_dynamic_path")) x = W->cur; break;
      case 5: if (moved) x = W->bg_of(W->cur); break;
      case 6: if (moved) x = W->cur_stack(); break;
      case 7: x = W->home; break;
    }
    if (x == NONE) continue;
    bool dup = false; for (u32 i = 0; i < c->nseen; i++) if (c->seen[i] == x) dup = true;
    if (dup) continue;
    c->seen[c->nseen++] = x; return x;
  }
  return NONE;
}
u64 taro_walk(Ctx* c) {
  for (;;) {
    u32 o = path_next(c);
    if (o == NONE) {
      if (c->reached) *c->reached = 1;
      if (!prog->msgs[c->msg].engine) RAISE(taro_class_TaroError, string("no handler for message '") + prog->msgs[c->msg].name + "'");
      return 0;
    }
    u32 s = o < script_of->size() ? (*script_of)[o] : NONE;
    if (s != NONE) if (u64 f = prog->scripts[s].handlers[c->msg]) return ((ScriptFn)f)(c, c->args);
  }
}
static void ctx_init(Ctx* c, u32 start, u32 anchor, u32 msg, u64* args) { c->start = c->target = start; c->anchor = anchor; c->msg = msg; c->stage = 0; c->args = args; c->reached = nullptr; c->nseen = 0; }
// A handler calling another: the path starts at me, but target() stays what it was.
u64 taro_msg(Ctx* cur, u64 me, u64 msg, u64* args) { Ctx c; ctx_init(&c, (u32)me, anchor_for((u32)me, cur->anchor, true), (u32)msg, args); if (!TARO_FAULT("rt.call_changes_target")) c.target = cur->target; return taro_walk(&c); }
void taro_direct(Ctx* out, Ctx* cur, u64 me, u64 msg, u64* args, u64 owner) { ctx_init(out, (u32)me, anchor_for((u32)me, cur->anchor, true), (u32)msg, args); if (!TARO_FAULT("rt.call_changes_target")) out->target = cur->target; u32 o; do o = path_next(out); while (o != owner && o != NONE); }
u64 taro_reg_send(i64 h, u64 msg, u64* args) { if (!W->get(h)) TARO_ERR(); u32 t = World::h_idx(h); Ctx c; ctx_init(&c, t, anchor_for(t, NONE, false), (u32)msg, args); return taro_walk(&c); }
void taro_dict_set(HDict* d, u64 k, u64 v);
u64 taro_forward(Ctx* c) { return taro_walk(c); }
i64 taro_target(Ctx* c) { return World::handle(c->target); }

// ---- navigation ----
static u32 msg_id(const char* n) { for (u64 i = 0; i < prog->nmsgs; i++) if (!strcmp(prog->msgs[i].name, n)) return (u32)i; return NONE; }
static void send_engine(u32 t, const char* m) { Ctx c; ctx_init(&c, t, anchor_for(t, NONE, false), msg_id(m), nullptr); taro_walk(&c); }
static void run_nav(Nav n) { u32 t; const char* m; while (W->nav_next(&n, &t, &m)) send_engine(t, m); }
void taro_go(i64 h) { Nav n; if (!W->nav_begin(&n, h)) TARO_ERR(); run_nav(n); }
void taro_go_rel(i64 how) { Nav n; if (!W->nav_begin_rel(&n, (int)how)) TARO_ERR(); run_nav(n); }
void taro_go_back() { Nav n; if (!W->nav_begin_back(&n)) TARO_ERR(); run_nav(n); }
i64 taro_make_card() { i64 h = W->new_card(); if (!h) TARO_ERR(); Nav n; W->nav_begin(&n, h); n.created = true; run_nav(n); return h; }
void taro_remove_card() {
  u32 c = W->cur; if (!W->delete_check(World::handle(c))) TARO_ERR();
  send_engine(c, "delete_card"); Nav n;
  if (W->cur == c) {
    W->nav_begin_rel(&n, 0); n.del = c; run_nav(n);
    if (!W->objs[c].deleted) raise_lit(&taro_class_TaroError, "the card was not deleted: a handler went elsewhere");
    return;
  }
  if (!W->delete_check(World::handle(c))) TARO_ERR();
  W->delete_done(c);
}
i64 taro_findtext(HStr* s) { i64 h = W->find_text(sv(s)); if (!h) return 0; Nav n; if (!W->nav_begin(&n, h)) TARO_ERR(); run_nav(n); return 1; }
}  // extern C
u32 anchor_for(u32 target, u32 inherit, bool nested) {
  const Obj& t = W->objs[target]; bool part = t.kind == K_BUTTON || t.kind == K_FIELD; u32 c = W->cur;
  if (t.kind == K_CARD) return target;
  if (part && W->objs[t.owner].kind == K_CARD) return t.owner;
  if (nested) return inherit;
  if (t.kind == K_STACK) return W->objs[c].stack == target ? c : NONE;
  return W->objs[c].owner == (part ? t.owner : target) ? c : NONE;
}
static Ctx idle_ctx;
u64 call_script(u64 fn, u64* args) { return ((ScriptFn)fn)(taro_shadow && taro_shadow->ctx ? taro_shadow->ctx : &idle_ctx, args); }

// ---- engine ----
struct RtEngine : Engine {
  static u64 text_tramp(Ctx*, u64* a) { text_of(a[0], (TD*)a[1], 0); return 0; }
  void report() {
    HInst* e = taro_exc; CD* c = e->cls; TD t = {TD_CLASS, 0, 1, c, {nullptr}}; u64 args[2] = {(u64)e, (u64)&t}, out; TryRec r; Root keep(e); u64 m0 = taro_sb_len; string msg;
    u64 mt = e->meta; TryRec* outer = top_rec; top_rec = &r;
    if (taro_invoke((u64)text_tramp, &idle_ctx, args, &r, &out)) msg = "<exception str() failed>"; else msg = string(sb_from(m0));
    top_rec = outer; taro_sb_len = m0; taro_roots_len = keep.at; g_limit = nullptr;
    u32 p = (u32)(mt >> 8); if (p < prog->npos) W->trace(error_lines(c->name, msg, prog->pos[p].file, (int)prog->pos[p].line, prog->pos[p].func)); else W->trace(error_lines(c->name, msg, "engine", 0, "send"));
  }
  bool run(u64 fn, Ctx* c, u64* args) {      // true on a script error
    TryRec r; u64 out; top_rec = &r; g_limit = nullptr; taro_pos = 0xFFFFFFFF;
    bool bad = taro_invoke(fn, c, args, &r, &out); top_rec = nullptr;
    if (!bad) return false;
    if (g_limit) { W->trace(string("! ") + g_limit); g_limit = nullptr; } else report();
    taro_shadow = nullptr; taro_depth = 0; taro_sb_len = 0; taro_roots_len = 0; taro_try = nullptr; return true;
  }
  bool start() override {
    for (u64 i = 0; i < prog->nvars; i++) { VarD& v = prog->vars[i]; if (!v.global) continue; v.slot->set = 1; v.slot->v = v.td->kind == TD_STR ? (u64)new_str("") : v.td->kind == TD_LIST ? (u64)new_list(v.td, 0) : v.td->kind == TD_DICT ? (u64)new_dict(v.td) : 0; }
    for (u64 i = 0; i < prog->nscripts; i++) { u32 o = (u32)prog->scripts[i].obj; Ctx c; ctx_init(&c, o, anchor_for(o, NONE, false), 0, nullptr); if (run(prog->scripts[i].init, &c, nullptr)) return false; }
    return true;
  }
  void begin_event() override { g_steps = g_heap = 0; }
  static u64 walk_tramp(Ctx* c, u64*) { return taro_walk(c); }
  Sent send(u32 target, const string& m, const vector<InputArg>& args) override {
    Sent s; u32 id = msg_id(m.c_str()); u64 a[16];
    bool known = id != NONE && prog->msgs[id].codes[0] != '-';
    if (known) { string t; for (auto& x : args) t += x.t; if (t != prog->msgs[id].codes) { W->trace("! bad arguments for " + m); s.error = true; return s; } }
    if (!known) { W->trace(error_lines("TaroError", "no handler for message '" + m + "'", "engine", 0, "send")); s.error = true; s.engine = true; return s; }
    u64 r0 = taro_roots_len; size_t n = 0;
    for (auto& x : args) if (n < 16) { u64 v = x.t == 'f' ? dbits(x.f) : (u64)x.i; if (x.t == 's') { HStr* q = new_str(x.s); Root r(q); v = (u64)q; } a[n++] = v; }
    Ctx c; ctx_init(&c, target, anchor_for(target, NONE, false), id, a); u8 reached = 0; c.reached = &reached;
    s.error = run((u64)walk_tramp, &c, a); s.engine = reached; taro_roots_len = r0; return s;
  }
  // state dump of script values
  // Containers and instances are written once, as numbered objects in order of discovery.
  std::unordered_map<u64, int> seen; vector<std::pair<u64, TD*>> queue;
  string enc(u64 v, TD* t) {
    switch (t->kind) {
      case TD_NONE: return "None"; case TD_INT: return fmt_int((i64)v); case TD_FLOAT: return float_repr(bitsd(v)); case TD_BOOL: return v ? "True" : "False"; case TD_STR: return str_repr(sv((HStr*)v));
      case TD_OPT: { if (!v) return "None"; TD* i = t->a[0]; if (i->kind == TD_INT || i->kind == TD_FLOAT || i->kind == TD_BOOL) return enc(((HBox*)v)->v, i); return enc(v, i); }
      case TD_OBJ: { u32 i = World::h_idx((i64)v), c = World::h_card((i64)v); return "<" + string(kind_name(W->objs[i].kind)) + " " + W->path(i) + (c == NONE ? "" : "@" + W->objs[c].id) + ">"; }
      case TD_TUPLE: { string o = "("; for (u64 i = 0; i < t->n; i++) o += (i ? ", " : "") + enc(((HTuple*)v)->v[i], t->a[i]); return o + ")"; }
      default: break;
    }
    auto it = seen.find(v); if (it == seen.end()) { it = seen.insert({v, (int)seen.size() + 1}).first; queue.push_back({v, t}); }
    return "@" + std::to_string(it->second);
  }
  string enc_obj(u64 v, TD* t) {
    string o;
    if (t->kind == TD_LIST) { auto* l = (HList*)v; o += "["; for (u64 i = 0; i < l->len; i++) o += (i ? ", " : "") + enc(l->v[i], l->td->a[0]); return o + "]"; }
    if (t->kind == TD_DICT) { auto* d = (HDict*)v; bool f = true; o += "{"; for (u64 i = 0; i < d->used; i++) if (d->e[i].alive) { o += (f ? "" : ", ") + enc(d->e[i].key, d->td->a[0]) + ": " + enc(d->e[i].val, d->td->a[1]); f = false; } return o + "}"; }
    auto* q = (HInst*)v; CD* c = q->cls; o += string(*c->owner ? c->owner : "") + ":" + c->name + "("; bool f = true;
    if (c->is_exc) {
      if (q->msg) { o += "#msg " + str_repr(sv(q->msg)); f = false; }
      if (q->meta & 1) { o += string(f ? "" : ", ") + "#pre"; f = false; }
      if (q->meta & 2) { u32 p = (u32)(q->meta >> 8); if (p < prog->npos) { o += string(f ? "" : ", ") + "#at " + str_repr(string(prog->pos[p].file) + ":" + fmt_int((i64)prog->pos[p].line) + ":" + prog->pos[p].func); f = false; } }
    }
    vector<u64> ord; for (u64 i = 0; i < c->nfields; i++) if (q->mask >> i & 1) ord.push_back(i);
    std::sort(ord.begin(), ord.end(), [&](u64 a, u64 b) { return strcmp(c->fields[a].name, c->fields[b].name) < 0; });
    for (u64 i : ord) { o += string(f ? "" : ", ") + c->fields[i].name + "=" + enc(q->v[i], c->fields[i].type); f = false; }
    return o + ")";
  }
  // ---- restoring values from their text ----
  string_view in; size_t at = 0; bool bad = false; vector<string_view> objtext; vector<u64> made; vector<TD*> made_as; vector<std::pair<size_t, TD*>> todo;
  void ws() { while (at < in.size() && (in[at] == ' ' || in[at] == ',')) at++; }
  bool eat(string_view t) { if (at <= in.size() && in.substr(at, t.size()) == t) { at += t.size(); return true; } return false; }
  string word(const char* stop) { size_t b = at; while (at < in.size() && !strchr(stop, in[at])) at++; return string(in.substr(b, at - b)); }
  string quoted() {
    string o; if (at >= in.size() || (in[at] != '\'' && in[at] != '"')) { bad = true; return o; }
    char q = in[at++];
    while (at < in.size() && in[at] != q) {
      if (in[at] != '\\') { o += in[at++]; continue; }
      char c = at + 1 < in.size() ? in[at + 1] : 0; at += 2;
      if (c == 'n') o += '\n'; else if (c == 'r') o += '\r'; else if (c == 't') o += '\t';
      else if (c == 'x' || c == 'u' || c == 'U') { int n = c == 'x' ? 2 : c == 'u' ? 4 : 8; u32 v = 0; while (n-- && at < in.size()) { char h = in[at++]; v = v * 16 + (u32)(h <= '9' ? h - '0' : h - 'a' + 10); } if (v > 0x10FFFF || (v >= 0xD800 && v < 0xE000)) bad = true; else utf8_append(o, v); }
      else o += c;
    }
    at++; if (!utf8_valid(o)) { bad = true; return ""; }
    return o;
  }
  u64 value(TD* t) {
    ws();
    if (t->kind == TD_OPT) { if (eat("None")) return 0; TD* i = t->a[0]; u64 v = value(i); if (i->kind == TD_INT || i->kind == TD_FLOAT || i->kind == TD_BOOL) { auto* b = (HBox*)rt_alloc(sizeof(HBox), HK_BOX); b->v = v; return (u64)b; } return v; }
    switch (t->kind) {
      case TD_NONE: if (!eat("None")) bad = true; return 0;
      case TD_BOOL: if (eat("True")) return 1; if (!eat("False")) bad = true; return 0;
      case TD_INT: { i64 v = 0; string w = word(",)]}: "); if (parse_int(w, &v) != ParseNum::Ok) bad = true; return (u64)v; }
      case TD_FLOAT: { double d = 0; string w = word(",)]}: "); if (!parse_float(w, &d)) bad = true; return dbits(d); }
      case TD_STR: { string q = quoted(); return (u64)new_str(q); }
      case TD_OBJ: { if (!eat("<")) { bad = true; return 0; } word(" "); at++; string p = word("@>"), c; if (at < in.size() && in[at] == '@') { at++; c = word(">"); } at++; u32 o = W->by_path_any(p); if (o == NONE) { bad = true; return 0; } u32 cd = NONE; if (!c.empty()) { cd = W->by_path_any(W->path(W->stack_of(o)) + "/" + c); if (cd == NONE || W->objs[cd].kind != K_CARD) { bad = true; return 0; } } return (u64)World::handle(o, cd); }
      case TD_TUPLE: { if (!eat("(")) { bad = true; return 0; } auto* q = (HTuple*)rt_alloc(offsetof(HTuple, v) + 8 * (t->n + 1), HK_TUPLE); q->td = t; for (u64 i = 0; i < t->n && !bad; i++) q->v[i] = value(t->a[i]); ws(); if (!eat(")")) bad = true; return (u64)q; }
      default: break;
    }
    i64 n = 0; if (!eat("@")) { bad = true; return 0; }
    string w = word(",)]}: "); if (parse_int(w, &n) != ParseNum::Ok || n < 1 || n > (i64)objtext.size()) { bad = true; return 0; }
    if (!made[n - 1]) { made[n - 1] = shell(objtext[n - 1], t); made_as[n - 1] = t; if (made[n - 1]) todo.push_back({(size_t)n - 1, t}); }
    else if (made_as[n - 1] != t) {      // shared between two places: both must agree on what it is
      bool same = made_as[n - 1]->kind == TD_CLASS && t->kind == TD_CLASS; if (same) { same = false; for (CD* b = ((HInst*)made[n - 1])->cls; b; b = b->parent) if (b == t->cls) same = true; }
      if (!same && !same_type(made_as[n - 1], t)) { bad = true; return 0; }
    }
    return made[n - 1];
  }
  static bool same_type(TD* a, TD* b) { if (a == b) return true; if (a->kind != b->kind || a->cls != b->cls || a->n != b->n) return false; for (u64 i = 0; i < a->n; i++) if (!same_type(a->a[i], b->a[i])) return false; return true; }
  u64 shell(string_view text, TD* t) {
    if (t->kind == TD_LIST) return (u64)new_list(t, 0);
    if (t->kind == TD_DICT) return (u64)new_dict(t);
    size_t p = text.find('('); string name(text.substr(0, p)); if (t->kind != TD_CLASS || p == string_view::npos) { bad = true; return 0; }
    for (u64 i = 0; i < prog->ncds; i++) { CD* c = prog->cds[i]; if (string(c->owner) + ":" + c->name == name) { for (CD* b = c; b; b = b->parent) if (b == t->cls) return (u64)new_inst(c); } }
    bad = true; return 0;
  }
  void fill(size_t i, TD* t) {
    in = objtext[i]; at = 0; u64 v = made[i];
    if (t->kind == TD_LIST) { eat("["); for (;;) { ws(); if (bad || at >= in.size() || eat("]")) return; list_push((HList*)v, value(t->a[0])); } }
    if (t->kind == TD_DICT) { eat("{"); for (;;) { ws(); if (bad || at >= in.size() || eat("}")) return; u64 k = value(t->a[0]); if (!eat(":")) { bad = true; return; } u64 x = value(t->a[1]); g_heap = 0; taro_dict_set((HDict*)v, k, x); } }
    auto* o = (HInst*)v; CD* c = o->cls; word("("); at++;
    for (;;) {
      ws(); if (bad || at >= in.size() || eat(")")) return;
      if (eat("#msg ")) { string q = quoted(); o->msg = new_str(q); continue; }
      if (eat("#pre")) { o->meta |= 1; continue; }
      if (eat("#at ")) { string q = quoted(); for (u64 p = 0; p < prog->npos; p++) if (string(prog->pos[p].file) + ":" + fmt_int((i64)prog->pos[p].line) + ":" + prog->pos[p].func == q) { o->meta |= 2 | p << 8; break; } continue; }
      string f = word("="); at++; u64 k = 0; while (k < c->nfields && f != c->fields[k].name) k++;
      if (k == c->nfields) { bad = true; return; }
      o->v[k] = value(c->fields[k].type); o->mask |= 1ull << k;
    }
  }
  bool restore(const vector<VarOut>& vs, string* err) override {
    bad = false; objtext.clear(); made.clear(); made_as.clear(); todo.clear(); size_t n = 0;
    for (auto& v : vs) if (v.owner == "object") { objtext.push_back(v.value); made.push_back(0); made_as.push_back(nullptr); }
    for (u64 i = 0; i < prog->nvars; i++) {
      VarD& d = prog->vars[i]; const VarOut* hit = nullptr; for (auto& v : vs) if (v.owner == d.owner && v.name == d.name) hit = &v;
      if (!hit) { *err = string("the image has no value for ") + d.name; return false; }
      n++; if (hit->value == "<unset>") { d.slot->set = 0; continue; }
      in = hit->value; at = 0; d.slot->v = value(d.td); d.slot->set = 1; if (at != in.size()) bad = true;
    }
    for (size_t i = 0; i < todo.size() && !bad; i++) fill(todo[i].first, todo[i].second);
    if (bad || n + objtext.size() != vs.size()) { *err = "the image's values do not fit this program"; return false; }
    return true;
  }
  string program_hash() override { return prog->hash; }
  vector<VarOut> vars() override { seen.clear(); queue.clear(); vector<VarOut> o; for (u64 i = 0; i < prog->nvars; i++) { VarD& v = prog->vars[i]; o.push_back({v.owner, v.name, v.slot->set ? enc(v.slot->v, v.td) : "<unset>"}); } for (size_t i = 0; i < queue.size(); i++) { auto q = queue[i]; o.push_back({"object", std::to_string(i + 1), enc_obj(q.first, q.second)}); } return o; }
};
static int rt_main(int argc, char** argv) {
  prog = *(Program**)DATA_BASE;
  if ((u64)prog < DATA_BASE || prog->magic != PROGRAM_MAGIC) { fprintf(stderr, "this is the bare runtime; it holds no stack\n"); return 2; }
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--gc-stress")) g_gc_stress = true;
  }
  static World world; W = &world; heap = new vector<Hdr*>; work = new vector<u64>; script_of = new vector<u32>;
  if (!world.load_blob({prog->blob, prog->blob_len})) { fprintf(stderr, "damaged program\n"); return 2; }
  script_of->assign(world.objs.size(), NONE); for (u64 i = 0; i < prog->nscripts; i++) (*script_of)[prog->scripts[i].obj] = (u32)i;
  static RtEngine e; return app_main(argc, argv, world, e);
}
}  // namespace taro
int main(int argc, char** argv) {
  const size_t SZ = size_t(512) << 20;
  char* st = (char*)mmap(nullptr, SZ, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
  if (st == MAP_FAILED) { fprintf(stderr, "cannot reserve the stack\n"); return 2; }
  return taro::taro_on_stack(st + SZ - 64, taro::rt_main, argc, argv);
}

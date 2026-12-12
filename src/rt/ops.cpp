// Runtime operations: numbers, text, containers, comparison, objects.
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include "rt/rt.h"
namespace taro {
// ---- string builder (nesting safe; TryRec restores its length) ----
static char* sb_buf; static u64 sb_cap;
void sb_add(const char* p, size_t n) {
  if (taro_sb_len + n > sb_cap) { sb_cap = (taro_sb_len + n) * 2 + 256; sb_buf = (char*)realloc(sb_buf, sb_cap); if (!sb_buf) { _Exit(70); } }
  memcpy(sb_buf + taro_sb_len, p, n); taro_sb_len += n;
}
string_view sb_from(u64 m) { return {sb_buf + m, taro_sb_len - m}; }
bool uspace(u32 c) { if (c < 0x80) return c == ' ' || (c >= 9 && c <= 13) || (c >= 28 && c <= 31); return c == 0x85 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000; }
static HStr* sub(const HStr* s, size_t b, size_t e) { return new_str({s->s + b, e - b}); }
static bool ascii(const HStr* s) { return s->cps == s->len; }
static size_t byte_at(const HStr* s, u64 cp) { return ascii(s) ? cp : utf8_offset(sv(s), cp); }
static void need_ascii(const HStr* s, const char* fn) { if (!ascii(s)) RAISE(taro_class_TaroError, string(fn) + "() supports ASCII text only"); }
static HStr* exc_message(HInst* e) { return e->msg; }

// ---- text of values ----
static bool is_key(CD* c) { return c->is_key; }
static void exc_text(HInst* e) { HStr* m = exc_message(e); if (!m) return; if (is_key(e->cls) && !(e->meta & 1)) { string t = str_repr(sv(m)); sb_add(t); } else sb_add(sv(m)); }
void text_of(u64 v, TD* t, int mode) {
  switch (t->kind) {
    case TD_NONE: sb_add("None"); return;
    case TD_INT: { string s = fmt_int((i64)v); sb_add(s); return; }
    case TD_FLOAT: { string s = float_repr(bitsd(v)); sb_add(s); return; }
    case TD_BOOL: sb_add(v ? "True" : "False"); return;
    case TD_STR: if (mode == 0) sb_add(sv((HStr*)v)); else { string s = str_repr(sv((HStr*)v)); sb_add(s); } return;
    case TD_OPT: { if (!v) { sb_add("None"); return; } TD* i = t->a[0]; if (i->kind == TD_INT || i->kind == TD_FLOAT || i->kind == TD_BOOL) v = ((HBox*)v)->v; text_of(v, i, mode); return; }
    case TD_OBJ: { u32 i = World::h_idx((i64)v); string s = "<" + string(kind_name(W->objs[i].kind)) + " " + W->path(i) + ">"; sb_add(s); return; }
    case TD_LIST: { auto* l = (HList*)v; sb_add("["); for (u64 i = 0; i < l->len; i++) { if (i) sb_add(", "); text_of(l->v[i], l->td->a[0], 1); } sb_add("]"); return; }
    case TD_TUPLE: { auto* q = (HTuple*)v; sb_add("("); for (u64 i = 0; i < t->n; i++) { if (i) sb_add(", "); text_of(q->v[i], t->a[i], 1); } sb_add(t->n == 1 ? ",)" : ")"); return; }
    case TD_DICT: { auto* d = (HDict*)v; bool f = true; sb_add("{"); for (u64 i = 0; i < d->used; i++) if (d->e[i].alive) { if (!f) sb_add(", "); f = false; u64 val = d->e[i].val; text_of(d->e[i].key, d->td->a[0], 1); sb_add(": "); text_of(val, d->td->a[1], 1); } sb_add("}"); return; }
    default: break;
  }
  auto* o = (HInst*)v; CD* c = o->cls; u64 args[1] = {v};
  if (mode == 0 && c->f_str) { auto* s = (HStr*)call_script(c->f_str, args); sb_add(sv(s)); return; }
  if (mode == 0 && c->is_exc) { exc_text(o); return; }
  if (c->f_repr) { auto* s = (HStr*)call_script(c->f_repr, args); sb_add(sv(s)); return; }
  if (c->is_exc) { sb_add(c->name); sb_add("("); if (o->msg) { if (o->meta & 1) sb_add(sv(o->msg)); else { string s = str_repr(sv(o->msg)); sb_add(s); } } sb_add(")"); return; }
  sb_add("<"); sb_add(c->name); sb_add(">");
}
// ---- comparison ----
static bool derives(CD* c, CD* b) { for (; c; c = c->parent) if (c == b) return true; return false; }
static u32 dict_find(HDict* d, u64 key);
bool dict_eq(HDict* a, HDict* b) {
  if (a->live != b->live) return false;
  for (u64 i = 0; i < a->used; i++) if (a->e[i].alive) { u32 k = dict_find(b, a->e[i].key); if (k == NONE) return false; if (!eq_val(a->e[i].val, b->e[k].val, a->td->a[1], true)) return false; }
  return true;
}
bool eq_val(u64 a, u64 b, TD* t, bool ident) {
  switch (t->kind) {
    case TD_NONE: return true; case TD_INT: case TD_BOOL: case TD_OBJ: return a == b; case TD_FLOAT: return bitsd(a) == bitsd(b);
    case TD_STR: return sv((HStr*)a) == sv((HStr*)b);
    case TD_OPT: { if (!a || !b) return a == b; TD* i = t->a[0]; if (i->kind == TD_INT || i->kind == TD_FLOAT || i->kind == TD_BOOL) return eq_val(((HBox*)a)->v, ((HBox*)b)->v, i, ident); return eq_val(a, b, i, ident); }
    case TD_LIST: { auto *x = (HList*)a, *y = (HList*)b; if (x->len != y->len) return false; for (u64 i = 0; i < x->len; i++) { if (i >= y->len) return false; if (!eq_val(x->v[i], y->v[i], t->a[0], true)) return false; } return true; }
    case TD_TUPLE: { auto *x = (HTuple*)a, *y = (HTuple*)b; for (u64 i = 0; i < t->n; i++) if (!eq_val(x->v[i], y->v[i], t->a[i], true)) return false; return true; }
    case TD_DICT: return dict_eq((HDict*)a, (HDict*)b);
    default: break;
  }
  auto *x = (HInst*)a, *y = (HInst*)b;
  if (ident && x == y) return true;
  if (x->cls != y->cls && derives(y->cls, x->cls) && y->cls->f_eq) { u64 q[2] = {b, a}; return call_script(y->cls->f_eq, q) & 1; }
  if (x->cls->f_eq) { u64 q[2] = {a, b}; return call_script(x->cls->f_eq, q) & 1; }
  return x == y;
}
int order_val(u64 a, u64 b, TD* t) {
  switch (t->kind) {
    case TD_INT: return (i64)a < (i64)b ? -1 : (i64)a > (i64)b;
    case TD_FLOAT: { double x = bitsd(a), y = bitsd(b); return x < y ? -1 : x > y ? 1 : x == y ? 0 : 2; }
    case TD_STR: { int c = sv((HStr*)a).compare(sv((HStr*)b)); return c < 0 ? -1 : c > 0; }
    case TD_LIST: { auto *x = (HList*)a, *y = (HList*)b; u64 n = std::min(x->len, y->len); for (u64 i = 0; i < n; i++) if (!eq_val(x->v[i], y->v[i], t->a[0], true)) return order_val(x->v[i], y->v[i], t->a[0]); return x->len < y->len ? -1 : x->len > y->len; }
    case TD_TUPLE: { auto *x = (HTuple*)a, *y = (HTuple*)b; for (u64 i = 0; i < t->n; i++) if (!eq_val(x->v[i], y->v[i], t->a[i], true)) return order_val(x->v[i], y->v[i], t->a[i]); return 0; }
    default: return 0;
  }
}
static bool has_nan(u64 v, TD* t) {
  if (t->kind == TD_FLOAT) return bitsd(v) != bitsd(v);
  if (t->kind == TD_LIST) { auto* l = (HList*)v; for (u64 i = 0; i < l->len; i++) if (has_nan(l->v[i], t->a[0])) return true; }
  if (t->kind == TD_TUPLE) { auto* q = (HTuple*)v; for (u64 i = 0; i < t->n; i++) if (has_nan(q->v[i], t->a[i])) return true; }
  return false;
}
static void split_space(const HStr* s, HList* l) {
  size_t i = 0;
  while (i < s->len) {
    int n; u32 c = utf8_decode(s->s + i, &n); if (uspace(c)) { i += n; continue; }
    size_t b = i; while (i < s->len) { c = utf8_decode(s->s + i, &n); if (uspace(c)) break; i += n; }
    list_push(l, (u64)sub(s, b, i));
  }
}
static void split_sep(const HStr* s, string_view sep, i64 mx, HList* l) {
  size_t i = 0; string_view t = sv(s);
  for (;;) { size_t e = mx >= 0 && (i64)l->len >= mx ? string_view::npos : t.find(sep, i); if (e == string_view::npos) { list_push(l, (u64)sub(s, i, s->len)); return; } list_push(l, (u64)sub(s, i, e)); i = e + sep.size(); }
}
// ---- dict internals ----
static u64 hash_key(HDict* d, u64 k) { if (d->td->a[0]->kind == TD_STR) return fnv1a(sv((HStr*)k)); u64 h = k * 0x9E3779B97F4A7C15ull; return h ^ h >> 29; }
static bool key_eq(HDict* d, u64 a, u64 b) { return d->td->a[0]->kind == TD_STR ? sv((HStr*)a) == sv((HStr*)b) : a == b; }
static u32 dict_find(HDict* d, u64 k) {
  if (!d->ixcap) return NONE;
  u64 h = hash_key(d, k);
  for (u64 p = h & (d->ixcap - 1);; p = (p + 1) & (d->ixcap - 1)) { u32 x = d->ix[p]; if (!x) return NONE; DEnt& e = d->e[x - 1]; if (e.alive && e.hash == h && key_eq(d, e.key, k)) return x - 1; }
}
HDict* new_dict(TD* td) { auto* d = (HDict*)rt_alloc(sizeof(HDict), HK_DICT); d->td = td; return d; }
static void dict_put(HDict* d, u64 k, u64 v) {
  u32 i = dict_find(d, k); if (i != NONE) { d->e[i].val = v; return; }
  charge(32);
  if (d->used == d->cap) {
    // compact dead entries, then grow if still crowded
    u64 n = 0; for (u64 q = 0; q < d->used; q++) if (d->e[q].alive) d->e[n++] = d->e[q];
    d->used = n;
    if (d->used * 2 >= d->cap) { d->cap = d->cap ? d->cap * 2 : 8; d->e = (DEnt*)realloc(d->e, d->cap * sizeof(DEnt)); if (!d->e) _Exit(70); }
    d->ixcap = d->cap * 2; u64 c = 16; while (c < d->ixcap) c *= 2; d->ixcap = c; free(d->ix); d->ix = (u32*)calloc(c, 4); if (!d->ix) _Exit(70);
    for (u64 q = 0; q < d->used; q++) { u64 p = d->e[q].hash & (c - 1); while (d->ix[p]) p = (p + 1) & (c - 1); d->ix[p] = (u32)q + 1; }
  }
  u64 h = hash_key(d, k); d->e[d->used] = {k, v, h, 1}; u64 p = h & (d->ixcap - 1); while (d->ix[p]) p = (p + 1) & (d->ixcap - 1); d->ix[p] = (u32)++d->used; d->live++; if (!TARO_FAULT("rt.dict_version")) d->version++;
}
[[noreturn]] static void key_error(HDict* d, u64 k) { if (d->td->a[0]->kind == TD_STR) raise_h(&taro_class_KeyError, (HStr*)k); HStr* m; { string t = fmt_int((i64)k); m = new_str(t); } raise_h(&taro_class_KeyError, m, true); }
static i64 norm(i64 i, u64 n) { if (i < 0) i += (i64)n; return i < 0 || i >= (i64)n ? -1 : i; }
struct Sl { i64 b, e, st; };
static Sl slice_of(i64 n, i64 lo, i64 hi, i64 st, i64 fl) {
  if (!(fl & 4)) st = 1;
  if (!st) raise_lit(&taro_class_ValueError, "slice step cannot be zero");
  auto fix = [&](bool has, i64 x, i64 dflt) { if (!has) return dflt; if (x < 0) { x += n; if (x < 0) x = st < 0 ? -1 : 0; } else if (x >= n) x = st < 0 ? n - 1 : n; return x; };
  return {fix(fl & 1, lo, st < 0 ? n - 1 : 0), fix(fl & 2, hi, st < 0 ? -1 : n), st};
}
template <class F> static void slice_each(const Sl& s, F f) { for (__int128 i = s.b; s.st > 0 ? i < s.e : i > s.e; i += s.st) f((i64)i); }
[[noreturn]] static void ovf() { raise_lit(&taro_class_OverflowError, "integer overflow"); }
static i64 f2i(double d) { if (d != d) raise_lit(&taro_class_ValueError, "cannot convert float NaN to integer"); if (m_isinf(d)) raise_lit(&taro_class_OverflowError, "cannot convert float infinity to integer"); if (d >= 9223372036854775808.0 || d < -9223372036854775808.0) ovf(); return (i64)d; }

extern "C" {
// ---- numbers ----
double taro_idiv(i64 a, i64 b) { if (!b) raise_lit(&taro_class_ZeroDivisionError, "division by zero"); return true_div(a, b); }
i64 taro_ifloor(i64 a, i64 b) { if (!b) raise_lit(&taro_class_ZeroDivisionError, "integer division or modulo by zero"); if (b == -1 && a == INT64_MIN) ovf(); return floor_div(a, b); }
i64 taro_imod(i64 a, i64 b) { if (!b) raise_lit(&taro_class_ZeroDivisionError, "integer modulo by zero"); return floor_mod(a, b); }
i64 taro_ipow(i64 a, i64 b) { i64 r; if (!ipow_ok(a, b, &r)) ovf(); return r; }
i64 taro_shl(i64 a, i64 b) { if (b < 0) raise_lit(&taro_class_ValueError, "negative shift count"); if (!a) return 0; if (b > 63) ovf(); i64 r = (i64)((u64)a << b); if (r >> b != a) ovf(); return r; }
i64 taro_shr(i64 a, i64 b) { if (b < 0) raise_lit(&taro_class_ValueError, "negative shift count"); return a >> (b > 63 ? 63 : b); }
i64 taro_iabs(i64 a) { if (a == INT64_MIN) ovf(); return a < 0 ? -a : a; }
double taro_fdiv(double a, double b) { if (b == 0) raise_lit(&taro_class_ZeroDivisionError, "float division by zero"); return a / b; }
double taro_ffloor(double a, double b) { if (b == 0) raise_lit(&taro_class_ZeroDivisionError, "float floor division by zero"); return float_floor_div(a, b); }
double taro_fmod(double a, double b) { if (b == 0) raise_lit(&taro_class_ZeroDivisionError, "float modulo"); return float_mod(a, b); }
double taro_fpow(double x, double y) {
  if (x == 0 && y < 0) raise_lit(&taro_class_ZeroDivisionError, "0.0 cannot be raised to a negative power");
  if (x < 0 && !m_isinf(x) && !m_isinf(y) && m_floor(y) != y) raise_lit(&taro_class_ValueError, "negative number cannot be raised to a fractional power");
  double r = m_pow(x, y); if (m_isinf(r) && !m_isinf(x) && !m_isinf(y)) raise_h(&taro_class_OverflowError, new_str("(34, 'Numerical result out of range')"), true);
  return r;
}
double taro_fabs(double a) { return m_fabs(a); }
i64 taro_cmp_if(i64 a, double b) { return cmp_int_float(a, b); }
i64 taro_f2i(double d) { return f2i(d); }
i64 taro_round(double d) { if (d != d || m_isinf(d)) f2i(d); i64 v; if (!round_int(d, &v)) ovf(); return v; }
double taro_roundn(double d, i64 n) { if (n < 0 || n > 300) raise_lit(&taro_class_TaroError, "round() digits must be 0 to 300"); return round_ndigits(d, (int)n); }
i64 taro_parse_int(HStr* s) { if (uni_numberish(sv(s))) raise_lit(&taro_class_TaroError, "int() supports ASCII digits only"); i64 v; ParseNum r = parse_int(sv(s), &v); if (r == ParseNum::Bad) RAISE(taro_class_ValueError, "invalid literal for int() with base 10: " + str_repr(sv(s))); if (r == ParseNum::Range) ovf(); return v; }
double taro_parse_float(HStr* s) { if (uni_numberish(sv(s))) raise_lit(&taro_class_TaroError, "float() supports ASCII digits only"); double d; if (!parse_float(sv(s), &d)) RAISE(taro_class_ValueError, "could not convert string to float: " + str_repr(sv(s))); return d; }
[[noreturn]] static void dom() { raise_lit(&taro_class_ValueError, "math domain error"); }
double taro_math1(i64 f, double x) {
  bool inf = m_isinf(x);
  switch (f) {
    case 0: if (x < 0) dom(); return m_sqrt(x);
    case 1: if (inf) dom(); return m_sin(x); case 2: if (inf) dom(); return m_cos(x); case 3: if (inf) dom(); return m_tan(x);
    case 4: if (m_fabs(x) > 1) dom(); return m_asin(x); case 5: if (m_fabs(x) > 1) dom(); return m_acos(x); case 6: return m_atan(x);
    case 7: { double r = m_exp(x); if (m_isinf(r) && !inf) raise_lit(&taro_class_OverflowError, "math range error"); return r; }
    case 8: if (x <= 0) dom(); return m_log(x); case 9: if (x <= 0) dom(); return m_log2(x); case 10: if (x <= 0) dom(); return m_log10(x);
    case 11: return m_fabs(x); case 12: return x * (180.0 / 3.141592653589793); default: return x * (3.141592653589793 / 180.0);
  }
}
double taro_math2(i64 f, double x, double y) {
  switch (f) {
    case 0: return m_atan2(x, y);
    case 1: { if (x <= 0 || y <= 0) dom(); double d = m_log(y); if (d == 0) raise_lit(&taro_class_ZeroDivisionError, "float division by zero"); return m_log(x) / d; }
    case 2: if ((m_isinf(x) && y == y) || (y == 0 && x == x)) dom(); return m_fmod(x, y);
    default: { double r = m_pow(x, y); if (r != r && x == x && y == y) dom(); if (m_isinf(r) && !m_isinf(x) && !m_isinf(y)) { if (x == 0) dom(); raise_lit(&taro_class_OverflowError, "math range error"); } return r; }
  }
}
i64 taro_math_int(i64 f, double x) { if (x != x || m_isinf(x)) return f2i(x); return f2i(f == 0 ? m_floor(x) : f == 1 ? m_ceil(x) : m_trunc(x)); }
i64 taro_math_bool(i64 f, double x) { return f ? m_isinf(x) : x != x; }
HTuple* taro_tuple_new(TD* td) { auto* t = (HTuple*)rt_alloc(offsetof(HTuple, v) + 8 * (td->n + 1), HK_TUPLE); t->td = td; return t; }
HTuple* taro_divmod(i64 a, i64 b, TD* td) { i64 q = taro_ifloor(a, b), r = floor_mod(a, b); HTuple* t = taro_tuple_new(td); t->v[0] = (u64)q; t->v[1] = (u64)r; return t; }
i64 taro_sum_i(HList* l, i64 s) { for (u64 i = 0; i < l->len; i++) if (!add_ok(s, (i64)l->v[i], &s)) ovf(); return s; }
double taro_sum_f(HList* l, double t, i64 fl) {
  double c = 0;
  for (u64 i = 0; i < l->len; i++) {
    if (!fl) { t += (double)(i64)l->v[i]; continue; }
    double y = bitsd(l->v[i]), s = t + y; if (m_fabs(t) >= m_fabs(y)) c += (t - s) + y; else c += (y - s) + t; t = s;
  }
  if (c != 0 && c == c && !m_isinf(c)) t += c;
  return t;
}
u64 taro_minmax(HList* l, i64 mx) {
  if (!l->len) raise_lit(&taro_class_ValueError, mx ? "max() iterable argument is empty" : "min() iterable argument is empty");
  u64 b = l->v[0]; TD* t = l->td->a[0]; for (u64 i = 1; i < l->len; i++) if (mx ? order_val(b, l->v[i], t) == -1 : order_val(l->v[i], b, t) == -1) b = l->v[i];
  return b;
}
// ---- strings ----
HStr* taro_concat(HStr* a, HStr* b) {
  charge((i64)(a->len + b->len)); auto* o = (HStr*)rt_alloc(offsetof(HStr, s) + a->len + b->len + 1, HK_STR); memcpy(o->s, a->s, a->len); memcpy(o->s + a->len, b->s, b->len); o->len = a->len + b->len; o->cps = a->cps + b->cps; return o;
}
static void charge_times(u64 each, i64 n) { __int128 t = (__int128)each * (n < 0 ? 0 : n); charge(t > INT64_MAX / 4 ? INT64_MAX / 4 : (i64)t); }
HStr* taro_repeat(HStr* s, i64 n) {
  charge_times(s->len, n); if (n < 0 || !s->len) n = 0;
  auto* o = (HStr*)rt_alloc(offsetof(HStr, s) + s->len * (u64)n + 1, HK_STR); for (i64 i = 0; i < n; i++) memcpy(o->s + s->len * (u64)i, s->s, s->len); o->len = s->len * (u64)n; o->cps = s->cps * (u64)n; return o;
}
i64 taro_str_eq(HStr* a, HStr* b) { return sv(a) == sv(b); }
i64 taro_str_len(HStr* s) { return TARO_FAULT("rt.len_bytes") ? (i64)s->len : (i64)s->cps; }
HStr* taro_str_get(HStr* s, i64 i) { i64 k = norm(i, s->cps); if (k < 0) raise_lit(&taro_class_IndexError, "string index out of range"); size_t b = byte_at(s, (u64)k); return sub(s, b, b + utf8_len((u8)s->s[b])); }
HStr* taro_str_slice(HStr* s, i64 lo, i64 hi, i64 st, i64 fl) {
  Sl q = slice_of((i64)s->cps, lo, hi, st, fl); HStr* o;
  if (q.st == 1) { if (q.e < q.b) q.e = q.b; size_t b = byte_at(s, (u64)q.b), e = byte_at(s, (u64)q.e); o = sub(s, b, e); }
  else { string t; slice_each(q, [&](i64 i) { size_t b = byte_at(s, (u64)i); t.append(s->s + b, utf8_len((u8)s->s[b])); }); o = new_str(t); }
  charge((i64)o->len); return o;
}
i64 taro_str_in(HStr* a, HStr* b) { return sv(b).find(sv(a)) != string_view::npos; }
HStr* taro_str_at(HStr* s, i64 off) { if ((u64)off >= s->len) return nullptr; return sub(s, (size_t)off, (size_t)off + utf8_len((u8)s->s[off])); }
i64 taro_str_step(HStr* s, i64 off) { return off + utf8_len((u8)s->s[off]); }
HStr* taro_str_rev(HStr* s) { string t; for (size_t i = s->len; i > 0;) { size_t b = i - 1; while (b && ((u8)s->s[b] & 0xC0) == 0x80) b--; t.append(s->s + b, i - b); i = b; } return new_str(t); }
static bool U(char c) { return c >= 'A' && c <= 'Z'; }
static bool L(char c) { return c >= 'a' && c <= 'z'; }
HStr* taro_str_case(HStr* s, i64 f) {
  static const char* n[] = {"upper", "lower", "swapcase", "title", "capitalize"}; need_ascii(s, n[f]); HStr* o = new_str(sv(s)); bool prev = false;
  for (u64 i = 0; i < o->len; i++) {
    char c = o->s[i]; bool up; switch (f) { case 0: up = true; break; case 1: up = false; break; case 2: up = L(c); break; case 3: up = !prev; break; default: up = i == 0; }
    prev = U(c) || L(c); if (up && L(c)) o->s[i] = (char)(c - 32); if (!up && U(c)) o->s[i] = (char)(c + 32);
  }
  return o;
}
i64 taro_str_pred(HStr* s, i64 f) {
  static const char* n[] = {"isdigit", "isalpha", "isalnum", "isspace", "isupper", "islower"}; need_ascii(s, n[f]); if (!s->len) return 0;
  bool cased = false;
  for (u64 i = 0; i < s->len; i++) {
    char c = s->s[i]; bool al = U(c) || L(c), dg = c >= '0' && c <= '9';
    switch (f) { case 0: if (!dg) return 0; break; case 1: if (!al) return 0; break; case 2: if (!al && !dg) return 0; break; case 3: if (!uspace((u8)c)) return 0; break; default: if (al) { cased = true; if ((f == 4) != U(c)) return 0; } }
  }
  return f < 4 || cased;
}
HStr* taro_strip(HStr* s, HStr* set, i64 f) {
  auto drop = [&](const char* p) { int n; u32 c = utf8_decode(p, &n); if (!set) return uspace(c); for (size_t i = 0; i < set->len;) { int m; if (utf8_decode(set->s + i, &m) == c) return true; i += m; } return false; };
  size_t b = 0, e = s->len;
  if (f != 2) while (b < e && drop(s->s + b)) b += utf8_len((u8)s->s[b]);
  if (f != 1) while (e > b) { size_t q = e - 1; while (q && ((u8)s->s[q] & 0xC0) == 0x80) q--; if (!drop(s->s + q)) break; e = q; }
  return sub(s, b, e);
}
HList* taro_split(HStr* s, HStr* sep, i64 mx) { if (sep && !sep->len) raise_lit(&taro_class_ValueError, "empty separator"); HList* l = new_list(prog->td_strlist, 4); if (!sep) split_space(s, l); else split_sep(s, sv(sep), mx, l); return l; }
HList* taro_splitlines(HStr* s) {
  HList* l = new_list(prog->td_strlist, 4); size_t b = 0;
  for (size_t i = 0; i < s->len;) {
    int n; u32 c = utf8_decode(s->s + i, &n); bool br = (c >= 10 && c <= 13) || (c >= 0x1C && c <= 0x1E) || c == 0x85 || c == 0x2028 || c == 0x2029;
    if (!br) { i += n; continue; }
    list_push(l, (u64)sub(s, b, i)); i += n; if (c == 13 && i < s->len && s->s[i] == '\n') i++;
    b = i;
  }
  if (b < s->len) list_push(l, (u64)sub(s, b, s->len));
  return l;
}
HStr* taro_join(HStr* sep, HList* l) { HStr* o; { string t; for (u64 i = 0; i < l->len; i++) { if (i) t += sv(sep); t += sv((HStr*)l->v[i]); } o = new_str(t); } charge((i64)o->len); return o; }
HStr* taro_replace(HStr* s, HStr* f, HStr* t) {
  HStr* o;
  { string r; string_view x = sv(s);
    if (!f->len) { r = sv(t); for (size_t i = 0; i < s->len;) { int n = utf8_len((u8)s->s[i]); r.append(s->s + i, n); r += sv(t); i += n; } }
    else { size_t i = 0; for (;;) { size_t e = x.find(sv(f), i); if (e == string_view::npos) { r += x.substr(i); break; } r += x.substr(i, e - i); r += sv(t); i = e + f->len; } }
    o = new_str(r); }
  charge((i64)o->len); return o;
}
i64 taro_str_find(HStr* s, HStr* n, i64 f) {
  string_view x = sv(s), y = sv(n);
  if (f == 3) { if (y.empty()) return (i64)s->cps + 1; i64 k = 0; for (size_t i = x.find(y); i != string_view::npos; i = x.find(y, i + y.size())) k++; return k; }
  size_t p = f == 1 ? x.rfind(y) : x.find(y);
  if (p == string_view::npos) { if (f == 2) raise_lit(&taro_class_ValueError, "substring not found"); return -1; }
  return (i64)utf8_count(x.substr(0, p));
}
i64 taro_str_affix(HStr* s, HStr* a, i64 f) { return f ? sv(s).ends_with(sv(a)) : sv(s).starts_with(sv(a)); }
HStr* taro_remove_affix(HStr* s, HStr* a, i64 f) { if (!a->len || !taro_str_affix(s, a, f)) return s; return f ? sub(s, 0, s->len - a->len) : sub(s, a->len, s->len); }
static i64 pad_of(HStr* s, i64 w) { i64 p = w > (i64)s->cps ? w - (i64)s->cps : 0; charge(p); return p; }
HStr* taro_zfill(HStr* s, i64 w) { i64 p = pad_of(s, w); bool sg = s->len && (s->s[0] == '+' || s->s[0] == '-'); string t; if (sg) t += s->s[0]; t.append((size_t)p, '0'); t += sv(s).substr(sg); return new_str(t); }
HStr* taro_just(HStr* s, i64 w, HStr* fill, i64 f) {
  i64 p = pad_of(s, w); if (fill && fill->cps != 1) raise_lit(&taro_class_TypeError, "The fill character must be exactly one character long");
  i64 left = f == 0 ? 0 : f == 1 ? p : p / 2 + (p & w & 1); string t; auto put = [&](i64 n) { for (i64 i = 0; i < n; i++) { if (fill) t += sv(fill); else t += ' '; } };
  put(left); t += sv(s); put(p - left); return new_str(t);
}
i64 taro_ord(HStr* s) { if (s->cps != 1) RAISE(taro_class_TypeError, "ord() expected a character, but string of length " + fmt_int((i64)s->cps) + " found"); int n; return utf8_decode(s->s, &n); }
HStr* taro_chr(i64 c) { if (c < 0 || c > 0x10FFFF) raise_lit(&taro_class_ValueError, "chr() arg not in range(0x110000)"); if (c >= 0xD800 && c < 0xE000) raise_lit(&taro_class_TaroError, "chr() does not make surrogates"); string t; utf8_append(t, (u32)c); return new_str(t); }
HList* taro_chunks(HStr* s, i64 f) { HList* l = new_list(prog->td_strlist, 4); if (f == 0) split_space(s, l); else split_sep(s, f == 1 ? "\n" : ",", -1, l); return l; }
HStr* taro_set_chunk(HStr* s, i64 i, HStr* v, i64 f) {
  HStr* o = nullptr; u64 n = 0; size_t b = 0, e = 0; i64 want;
  // first pass counts, second locates
  for (int pass = 0; pass < 2; pass++) {
    u64 k = 0; size_t p = 0; want = pass ? norm(i, n) : -2; if (pass && want < 0) break;
    if (f == 0) { while (p < s->len) { int m; u32 c = utf8_decode(s->s + p, &m); if (uspace(c)) { p += m; continue; } size_t q = p; while (p < s->len) { c = utf8_decode(s->s + p, &m); if (uspace(c)) break; p += m; } if ((i64)k == want) { b = q; e = p; } k++; } }
    else { char sep = f == 1 ? '\n' : ','; for (;;) { size_t q = p; while (p < s->len && s->s[p] != sep) p++; if ((i64)k == want) { b = q; e = p; } k++; if (p >= s->len) break; p++; } }
    n = k;
  }
  if (want < 0) raise_lit(&taro_class_IndexError, f == 0 ? "word index out of range" : f == 1 ? "line index out of range" : "item index out of range");
  { string t(sv(s).substr(0, b)); t += sv(v); t += sv(s).substr(e); o = new_str(t); }
  charge((i64)o->len); return o;
}
// ---- builder ----
i64 taro_sb_begin() { return (i64)taro_sb_len; }
void taro_sb_str(HStr* s) { sb_add(sv(s)); }
void taro_sb_char(i64 c) { char x = (char)c; sb_add(&x, 1); }
void taro_sb_val(u64 v, TD* t, i64 mode) { text_of(v, t, (int)mode); }
void taro_sb_fmt(u64 v, const FmtSpec* f, i64 k) { string s = k == 'i' ? format_int((i64)v, *f) : k == 'f' ? format_float(bitsd(v), *f) : format_str(sv((HStr*)v), *f); sb_add(s); }
void taro_sb_pad(i64 m, const FmtSpec* f) { string t(sb_from((u64)m)); taro_sb_len = (u64)m; string r = format_str(t, *f); sb_add(r); }
HStr* taro_sb_end(i64 m, i64 ch) { HStr* o = new_str(sb_from((u64)m)); taro_sb_len = (u64)m; if (ch) charge((i64)o->len); return o; }
void taro_print(i64 m) { charge((i64)(taro_sb_len - (u64)m)); W->print(sb_from((u64)m)); taro_sb_len = (u64)m; }
// ---- lists ----
HList* taro_list_new(TD* td, i64 cap) { return new_list(td, (u64)cap); }
void taro_list_push(HList* l, u64 v) { list_push(l, v); }
void taro_list_append(HList* l, u64 v) { charge(8); list_push(l, v); }
i64 taro_list_len(HList* l) { return (i64)l->len; }
u64 taro_list_get(HList* l, i64 i) { i64 k = norm(i, l->len); if (k < 0) raise_lit(&taro_class_IndexError, "list index out of range"); return l->v[k]; }
u64 taro_list_raw(HList* l, i64 i) { return l->v[i]; }
void taro_list_set(HList* l, i64 i, u64 v) { i64 k = norm(i, l->len); if (k < 0) raise_lit(&taro_class_IndexError, "list assignment index out of range"); l->v[k] = v; }
static void erase(HList* l, u64 k) { memmove(l->v + k, l->v + k + 1, 8 * (l->len - k - 1)); l->len--; }
void taro_list_del(HList* l, i64 i) { i64 k = norm(i, l->len); if (k < 0) raise_lit(&taro_class_IndexError, "list assignment index out of range"); erase(l, (u64)k); }
u64 taro_list_pop(HList* l, i64 i, i64 has) { if (!l->len) raise_lit(&taro_class_IndexError, "pop from empty list"); i64 k = has ? norm(i, l->len) : (i64)l->len - 1; if (k < 0) raise_lit(&taro_class_IndexError, "pop index out of range"); u64 v = l->v[k]; erase(l, (u64)k); return v; }
void taro_list_insert(HList* l, i64 i, u64 v) { charge(8); i64 n = (i64)l->len; if (i < 0) { i += n; if (i < 0) i = 0; } if (i > n) i = n; list_push(l, 0); memmove(l->v + i + 1, l->v + i, 8 * (u64)(n - i)); l->v[i] = v; }
void taro_list_extend(HList* l, HList* o) { u64 n = o->len; charge(8 * (i64)n); for (u64 i = 0; i < n; i++) list_push(l, o->v[i]); }
static i64 list_find(HList* l, u64 v, TD* t) { for (u64 i = 0; i < l->len; i++) if (eq_val(l->v[i], v, t, true)) return (i64)i; return -1; }
void taro_list_remove(HList* l, u64 v, TD* t) { i64 k = list_find(l, v, t); if (k < 0) raise_lit(&taro_class_ValueError, "list.remove(x): x not in list"); if ((u64)k < l->len) erase(l, (u64)k); }
i64 taro_list_index(HList* l, u64 v, TD* t) {
  i64 k = list_find(l, v, t); if (k >= 0) return k;
  u64 m = taro_sb_len; text_of(v, t, 1); sb_add(" is not in list"); HStr* s = new_str(sb_from(m)); taro_sb_len = m; raise_h(&taro_class_ValueError, s);
}
i64 taro_list_count(HList* l, u64 v, TD* t) { i64 k = 0; for (u64 i = 0; i < l->len; i++) if (eq_val(l->v[i], v, t, true)) k++; return k; }
i64 taro_list_contains(HList* l, u64 v, TD* t) { return list_find(l, v, t) >= 0; }
void taro_list_reverse(HList* l) { std::reverse(l->v, l->v + l->len); }
void taro_list_clear(HList* l) { l->len = 0; }
HList* taro_list_copy(HList* l, TD* td) { HList* o = new_list(td, l->len); if (l->len) memcpy(o->v, l->v, 8 * l->len); o->len = l->len; return o; }
HList* taro_list_take(HList* l, TD* td) { charge(8 * (i64)l->len); return taro_list_copy(l, td); }
void taro_consume() { charge(8); }
void taro_list_sort(HList* l, i64 rev) {
  TD* t = l->td->a[0]; for (u64 i = 0; i < l->len; i++) if (has_nan(l->v[i], t)) raise_lit(&taro_class_ValueError, "cannot sort nan");
  if (rev) std::stable_sort(l->v, l->v + l->len, [&](u64 a, u64 b) { return order_val(b, a, t) == -1; }); else std::stable_sort(l->v, l->v + l->len, [&](u64 a, u64 b) { return TARO_FAULT("rt.sort_unstable") ? order_val(b, a, t) != -1 : order_val(a, b, t) == -1; });
}
HList* taro_list_slice(HList* l, i64 lo, i64 hi, i64 st, i64 fl) { Sl q = slice_of((i64)l->len, lo, hi, st, fl); HList* o = new_list(l->td, 0); slice_each(q, [&](i64 i) { list_push(o, l->v[i]); }); charge(8 * (i64)o->len); return o; }
HList* taro_list_concat(HList* a, HList* b) { charge(8 * (i64)(a->len + b->len)); HList* o = new_list(a->td, a->len + b->len); for (u64 i = 0; i < a->len; i++) list_push(o, a->v[i]); for (u64 i = 0; i < b->len; i++) list_push(o, b->v[i]); return o; }
HList* taro_list_repeat(HList* a, i64 n) { charge_times(8 * a->len, n); if (n < 0) n = 0; HList* o = new_list(a->td, a->len * (u64)(a->len ? n : 0)); for (i64 k = 0; a->len && k < n; k++) for (u64 i = 0; i < a->len; i++) list_push(o, a->v[i]); return o; }
void taro_unpack(HList* l, i64 n) {
  if ((i64)l->len < n) RAISE(taro_class_ValueError, "not enough values to unpack (expected " + fmt_int(n) + ", got " + fmt_int((i64)l->len) + ")");
  if ((i64)l->len > n) RAISE(taro_class_ValueError, "too many values to unpack (expected " + fmt_int(n) + ")");
}
// ---- dicts ----
HDict* taro_dict_new(TD* td) { return new_dict(td); }
u64 taro_dict_get(HDict* d, u64 k) { u32 i = dict_find(d, k); if (i == NONE) key_error(d, k); return d->e[i].val; }
void taro_dict_set(HDict* d, u64 k, u64 v) { dict_put(d, k, v); }
i64 taro_dict_find(HDict* d, u64 k) { u32 i = dict_find(d, k); return i == NONE ? -1 : (i64)i; }
u64 taro_dict_key(HDict* d, i64 i) { return d->e[i].key; }
u64 taro_dict_val(HDict* d, i64 i) { return d->e[i].val; }
void taro_dict_del(HDict* d, u64 k) { u32 i = dict_find(d, k); if (i == NONE) key_error(d, k); d->e[i].alive = 0; d->live--; if (!TARO_FAULT("rt.dict_version")) d->version++; }
u64 taro_dict_pop(HDict* d, u64 k, i64 has, u64 def) { u32 i = dict_find(d, k); if (i == NONE) { if (has) return def; key_error(d, k); } u64 v = d->e[i].val; d->e[i].alive = 0; d->live--; d->version++; return v; }
u64 taro_dict_setdefault(HDict* d, u64 k, u64 v) { u32 i = dict_find(d, k); if (i != NONE) return d->e[i].val; dict_put(d, k, v); return v; }
void taro_dict_clear(HDict* d) { free(d->e); free(d->ix); d->e = nullptr; d->ix = nullptr; d->used = d->cap = d->live = d->ixcap = 0; d->version++; }
HDict* taro_dict_copy(HDict* d) { HDict* o = new_dict(d->td); for (u64 i = 0; i < d->used; i++) if (d->e[i].alive) dict_put(o, d->e[i].key, d->e[i].val); return o; }
void taro_dict_update(HDict* d, HDict* s) { u64 n = s->used; for (u64 i = 0; i < n && i < s->used; i++) if (s->e[i].alive) dict_put(d, s->e[i].key, s->e[i].val); }
i64 taro_dict_len(HDict* d) { return (i64)d->live; }
i64 taro_dict_ver(HDict* d) { return (i64)d->version; }
i64 taro_dict_next(HDict* d, i64 p, i64 live, i64 ver) {
  if ((i64)d->live != live) raise_lit(&taro_class_RuntimeError, "dictionary changed size during iteration");
  if ((i64)d->version != ver) raise_lit(&taro_class_RuntimeError, "dictionary keys changed during iteration");
  while ((u64)p < d->used && !d->e[p].alive) p++;
  return (u64)p < d->used ? p : -1;
}
// ---- objects of classes ----
HInst* taro_new(CD* c) { charge(64); return new_inst(c); }
void taro_exc_set(HInst* e, HStr* m) { e->msg = m; }
i64 taro_isinst(HInst* o, CD* c) { return o && derives(o->cls, c); }
HBox* taro_box(u64 v) { auto* b = (HBox*)rt_alloc(sizeof(HBox), HK_BOX); b->v = v; return b; }
u64 taro_unbox(HBox* b) { if (!b) raise_lit(&taro_class_TypeError, "unexpected None"); return b->v; }
i64 taro_eq(u64 a, u64 b, TD* t) { return eq_val(a, b, t, false); }
i64 taro_eq_id(u64 a, u64 b, TD* t) { return eq_val(a, b, t, true); }
i64 taro_order(u64 a, u64 b, TD* t) { return order_val(a, b, t); }
i64 taro_truth(u64 v, TD* t) {
  switch (t->kind) { case TD_NONE: return 0; case TD_INT: case TD_BOOL: case TD_OBJ: return v != 0; case TD_FLOAT: return bitsd(v) != 0; case TD_STR: return ((HStr*)v)->len != 0; case TD_LIST: return ((HList*)v)->len != 0; case TD_DICT: return ((HDict*)v)->live != 0; case TD_TUPLE: return t->n != 0;
    case TD_OPT: { if (!v) return 0; TD* i = t->a[0]; if (i->kind == TD_INT || i->kind == TD_FLOAT || i->kind == TD_BOOL) return taro_truth(((HBox*)v)->v, i); return taro_truth(v, i); }
    default: return 1; }
}
i64 taro_neg_len(i64 n) { if (n < 0) raise_lit(&taro_class_ValueError, "__len__() should return >= 0"); return n; }
void taro_assert(HStr* m) { raise_h(&taro_class_AssertionError, m); }
i64 taro_range_count(i64 b, i64 e, i64 s) {
  if (!s) raise_lit(&taro_class_ValueError, "range() arg 3 must not be zero");
  __int128 n = s > 0 ? (e > b ? ((__int128)e - b + s - 1) / s : 0) : (b > e ? ((__int128)b - e - s - 1) / -(__int128)s : 0);
  return n > INT64_MAX ? INT64_MAX : (i64)n;
}
// ---- Tarocco objects ----
i64 taro_this(i64 k) { return k == K_CARD ? W->current_card() : k == K_BACKGROUND ? World::handle(W->bg_of(W->cur)) : World::handle(W->cur_stack()); }
i64 taro_find_part(i64 scope, i64 k, HStr* n) { i64 h = W->find_part((char)scope, (Kind)k, sv(n)); if (!h) TARO_ERR(); return h; }
i64 taro_find_part_on(i64 o, i64 k, HStr* n) { i64 h = W->find_part_on(o, (Kind)k, sv(n)); if (!h) TARO_ERR(); return h; }
static u32 stack_arg(i64 h) { if (!h) return W->cur_stack(); if (!W->get(h)) TARO_ERR(); return World::h_idx(h); }
i64 taro_find_card(i64 s, HStr* n) { u32 k = stack_arg(s); i64 h = W->find_card(k, sv(n)); if (!h) TARO_ERR(); return h; }
i64 taro_card_at(i64 s, i64 i) { u32 k = stack_arg(s); i64 h = W->card_at(k, i); if (!h) TARO_ERR(); return h; }
i64 taro_find_bg(i64 s, HStr* n) { u32 k = stack_arg(s); i64 h = W->find_background(k, sv(n)); if (!h) TARO_ERR(); return h; }
i64 taro_find_stack(HStr* n) { i64 h = W->find_stack(sv(n)); if (!h) TARO_ERR(); return h; }
HStr* taro_dialog(HStr* q, HStr* d, i64 ask) { vector<string> opts; if (d) { string_view t = sv(d); for (size_t i = 0; !ask;) { size_t e = t.find('\x1f', i); opts.push_back(string(t.substr(i, e == string_view::npos ? e : e - i))); if (e == string_view::npos) break; i = e + 1; } if (ask) opts.push_back(string(t)); } else if (!ask) opts.push_back("OK"); else opts.push_back("");
  string r = W->next_reply(ask ? "ask" : "answer", string(sv(q)), opts, opts[0]); W->trace(string(ask ? "? ask " : "? answer ") + str_repr(sv(q)) + " -> " + str_repr(r)); return new_str(r); }
void taro_beep() { W->trace("* beep"); }
i64 taro_ticks() { return W->clock; }
HStr* taro_mouse() { return new_str(W->button ? "down" : "up"); }
HTuple* taro_mouse_at(i64 click, TD* td) { HTuple* t = taro_tuple_new(td); t->v[0] = (u64)(click ? W->cx : W->mx); t->v[1] = (u64)(click ? W->cy : W->my); return t; }
HStr* taro_date(i64 f) { string s = f ? W->clock_time() : W->today(); return new_str(s); }
void taro_choose(HStr* t) { if (!W->choose(sv(t))) TARO_ERR(); }
void taro_pen(HStr* c, i64 w, i64 f) { if (!W->pen(sv(c), w, f)) TARO_ERR(); }
void taro_drag(i64 a, i64 b, i64 c, i64 d) { if (!W->drag(a, b, c, d)) TARO_ERR(); charge(W->paint_cost); }
void taro_paint(i64 h, i64 op, HList* v, HStr* color, HStr* text, HStr* font) { if (!W->paint(h, (int)op, (const i64*)v->v, v->len, sv(color), sv(text), sv(font))) TARO_ERR(); charge(W->paint_cost); }
HStr* taro_paint_pixel(i64 h, i64 x, i64 y) { HStr* o = nullptr; { string s; if (W->paint_pixel(h, x, y, &s)) o = new_str(s); } if (!o) TARO_ERR(); return o; }
void taro_flat_points(HList* out, HList* pts, i64 fl) { for (u64 i = 0; i < pts->len; i++) { auto* t = (HTuple*)pts->v[i]; for (int k = 0; k < 2; k++) { i64 n = (i64)t->v[k]; list_push(out, (u64)(fl ? point_fixed(bitsd(t->v[k])) : n < -30000 || n > 30000 ? INT64_MAX : n * 256)); } } }
void taro_wait(i64 n) { if (n < 0 || n > 1000000000) raise_lit(&taro_class_TaroError, "wait() needs 0 to 1000000000 ticks"); W->clock += n; }
i64 taro_random(i64 n) { if (n < 1) raise_lit(&taro_class_TaroError, "random() needs a positive number"); return W->rng.below(n); }
HStr* taro_get_s(i64 h, i64 p) { HStr* o = nullptr; { string s; if (W->get_str(h, (int)p, &s)) o = new_str(s); } if (!o) TARO_ERR(); return o; }
i64 taro_get_i(i64 h, i64 p) { i64 v; if (!W->get_int(h, (int)p, &v)) TARO_ERR(); return v; }
HTuple* taro_get_rect(i64 h) { i64 r[4]; if (!W->get_rect(h, r)) TARO_ERR(); HTuple* t = taro_tuple_new(prog->td_rect); for (int i = 0; i < 4; i++) t->v[i] = (u64)r[i]; return t; }
void taro_set_s(i64 h, i64 p, HStr* s) { if (!W->set_str(h, (int)p, sv(s))) TARO_ERR(); }
void taro_set_i(i64 h, i64 p, i64 v) { if (!W->set_int(h, (int)p, v)) TARO_ERR(); }
void taro_set_rect(i64 h, HTuple* t) { i64 r[4]; for (int i = 0; i < 4; i++) r[i] = (i64)t->v[i]; if (!W->set_rect(h, r)) TARO_ERR(); }
i64 taro_objkind(i64 h, i64 k) { return h && W->objs[World::h_idx(h)].kind == (Kind)k; }
}  // extern C
}  // namespace taro

// Deterministic elementary functions. Double-double arithmetic from IEEE basic operations only, so
// every CPU and compiler gives the same bits. Build flag -ffp-contract=off is required and checked.
#include "base/num.h"
#include "base/math_table.h"

namespace taro {
namespace {
struct DD { double h, l; };
inline DD quick(double a, double b) { double s = a + b; return {s, b - (s - a)}; }
inline DD two_sum(double a, double b) { double s = a + b, t = s - a; return {s, (a - (s - t)) + (b - t)}; }
inline DD two_prod(double a, double b) {
  const double S = 134217729.0;
  double p = a * b, ta = S * a, tb = S * b, ah = ta - (ta - a), al = a - ah, bh = tb - (tb - b), bl = b - bh;
  return {p, ((ah * bh - p) + ah * bl + al * bh) + al * bl};
}
inline DD add(DD a, DD b) { DD s = two_sum(a.h, b.h), t = two_sum(a.l, b.l); s.l += t.h; s = quick(s.h, s.l); s.l += t.l; return quick(s.h, s.l); }
inline DD neg(DD a) { return {-a.h, -a.l}; }
inline DD sub(DD a, DD b) { return add(a, neg(b)); }
inline DD mul(DD a, DD b) { DD p = two_prod(a.h, b.h); p.l += a.h * b.l + a.l * b.h; return quick(p.h, p.l); }
inline DD mul(DD a, double b) { DD p = two_prod(a.h, b); p.l += a.l * b; return quick(p.h, p.l); }
inline DD div(DD a, DD b) {
  double q1 = a.h / b.h; DD r = sub(a, mul(b, q1));
  double q2 = r.h / b.h; r = sub(r, mul(b, q2));
  double q3 = r.h / b.h; DD q = quick(q1, q2);
  return add(q, {q3, 0});
}
inline DD dsqrt(DD a) {
  if (a.h <= 0) return {0, 0};
  double x = 1.0 / __builtin_sqrt(a.h), ax = a.h * x;
  DD p = two_prod(ax, ax); DD e = sub(a, p);
  return quick(ax, e.h * (x * 0.5));
}
double scale2(double v, int k) {
  while (k > 1000) { v *= 0x1p1000; k -= 1000; }
  while (k < -1000) { v *= 0x1p-1000; k += 1000; }
  return v * bitsd((u64)(1023 + (k > -1022 ? k : -1022)) << 52) * (k > -1022 ? 1.0 : 1.0);
}
// frexp: v = m * 2^e with m in [0.5,1)
double frexp_(double v, int* e) {
  u64 b = dbits(v); int x = (int)(b >> 52 & 2047);
  if (x == 0) { v *= 0x1p64; b = dbits(v); x = (int)(b >> 52 & 2047) - 64; }
  *e = x - 1022; return bitsd((b & ~(2047ull << 52)) | 1022ull << 52);
}
DD exp_dd(DD x, int* k_out) {
  double kd = m_floor(x.h * kInvLn2[0] + 0.5);
  DD r = add(x, neg(two_prod(kd, kLn2[0])));
  r = add(r, neg(two_prod(kd, kLn2[1]))); r = add(r, {-kd * kLn2[2], 0});
  r.h /= 256; r.l /= 256;
  DD term = r, p = r;
  for (int n = 2; n <= 11; n++) { term = div(mul(term, r), {(double)n, 0}); p = add(p, term); }
  for (int i = 0; i < 8; i++) p = add(mul(p, 2.0), mul(p, p));
  *k_out = (int)kd; return add({1, 0}, p);
}
DD log_dd(double x) {          // x > 0 finite
  int e; double m = frexp_(x, &e);
  if (m < 0.70710678118654752) { m *= 2; e--; }
  DD s = div(two_sum(m, -1.0), two_sum(m, 1.0)), s2 = mul(s, s), t = s, sum = s;
  for (int n = 3; n <= 61; n += 2) { t = mul(t, s2); sum = add(sum, div(t, {(double)n, 0})); }
  sum = mul(sum, 2.0);
  DD k = add(two_prod((double)e, kLn2[0]), two_prod((double)e, kLn2[1]));
  return add(k, sum);
}
u64 top_bits(long pos) {       // 64 bits of 2/pi starting after bit `pos` (bit 1 has weight 1/2); negative = zeros
  u64 v = 0;
  for (int i = 0; i < 64; i++) {
    long b = pos + i; u64 bit = 0;
    if (b >= 0 && b < 1280) bit = kTwoOverPi[b / 64] >> (63 - b % 64) & 1;
    v = v << 1 | bit;
  }
  return v;
}
// Reduce |x| modulo pi/2: x = k*pi/2 + r, |r| <= pi/4.
DD reduce(double x, int* quad) {
  double a = x < 0 ? -x : x;
  if (a <= 0.78539816339744830) { *quad = 0; return {x, 0}; }
  DD r; int q;
  if (a < 33554432.0) {
    double k = m_floor(a / kPi2[0] + 0.5);
    r = add({a, 0}, neg(two_prod(k, kPi2[0])));
    r = add(r, neg(two_prod(k, kPi2[1]))); r = add(r, {-k * kPi2[2], 0});
    q = (int)((i64)k & 3);
  } else {
    int e; double m = frexp_(a, &e); u64 mi = (u64)(m * 0x1p53); e -= 53;
    u64 w[4]; for (int i = 0; i < 4; i++) w[i] = top_bits((long)e - 2 + 64 * i);   // MSB has weight 2^1 after scaling
    u64 p[4]; unsigned __int128 c = 0;
    for (int i = 3; i >= 0; i--) { c += (unsigned __int128)w[i] * mi; p[i] = (u64)c; c >>= 64; }
    q = (int)(p[0] >> 62); p[0] &= (1ull << 62) - 1;
    bool ng = p[0] >> 61;      // fraction >= 1/2
    if (ng) { q = (q + 1) & 3; u64 car = 1; for (int i = 3; i >= 0; i--) { u64 t = ~p[i]; if (i == 0) t &= (1ull << 62) - 1; t += car; car = (car && t == 0); p[i] = t; } p[0] &= (1ull << 62) - 1; }
    DD f = {0, 0}; double sc = 0x1p-62;
    for (int i = 0; i < 4; i++) { f = add(f, two_sum((double)(p[i] >> 32) * 4294967296.0 * sc, (double)(p[i] & 0xffffffffu) * sc)); sc *= 0x1p-64; }
    if (ng) f = neg(f);
    r = mul(f, DD{kPi2[0], kPi2[1]});
  }
  if (x < 0) { r = neg(r); q = (4 - q) & 3; }
  *quad = q; return r;
}
// 1/n! as double-double, computed once from exact divisions.
struct InvFact { DD v[32]; InvFact() { v[0] = v[1] = {1, 0}; for (int n = 2; n < 32; n++) v[n] = div(v[n - 1], {(double)n, 0}); } };
const InvFact& inv_fact() { static const InvFact f; return f; }
DD series(DD r2, int top) { const InvFact& f = inv_fact(); DD s = f.v[top]; for (int n = top - 2; n >= 0; n -= 2) s = sub(f.v[n], mul(s, r2)); return s; }   // sum of (-r2)^k / (n+2k)!
DD sin_k(DD r) { return mul(series(mul(r, r), 27), r); }
DD cos_k(DD r) { return series(mul(r, r), 28); }
void sincos(double x, DD* s, DD* c) {
  int q; DD r = reduce(x, &q), a = sin_k(r), b = cos_k(r);
  if (q == 0) { *s = a; *c = b; } else if (q == 1) { *s = b; *c = neg(a); } else if (q == 2) { *s = neg(a); *c = neg(b); } else { *s = neg(b); *c = a; }
}
DD atan_pos(DD a) {            // a >= 0
  if (a.h > 1) return sub(DD{kPi2[0], kPi2[1]}, atan_pos(div({1, 0}, a)));
  DD t = a;
  for (int i = 0; i < 3; i++) t = div(t, add({1, 0}, dsqrt(add({1, 0}, mul(t, t)))));
  DD t2 = mul(t, t), p = t, s = t;
  for (int n = 3; n <= 45; n += 2) { p = neg(mul(p, t2)); s = add(s, div(p, {(double)n, 0})); }
  return mul(s, 8.0);
}
double atan2_dd(DD y, DD x) {  // not both zero, finite
  bool ny = y.h < 0, nx = x.h < 0; if (ny) y = neg(y); if (nx) x = neg(x);
  DD r;
  double ratio = x.h == 0 ? __builtin_inf() : y.h / x.h;
  if (ratio > 1e300) r = {kPi2[0], kPi2[1]};
  else if (ratio < 1e-280) { if (!nx) { double v = y.h / x.h; return ny ? -v : v; } r = {0, 0}; }
  else r = atan_pos(div(y, x));
  if (nx) r = sub(DD{kPi[0], kPi[1]}, r);
  return ny ? -r.h : r.h;
}
const double NaN = __builtin_nan(""), Inf = __builtin_inf();
}  // namespace

bool m_isnan(double x) { return x != x; }
bool m_isinf(double x) { return (dbits(x) & ~(1ull << 63)) == 0x7FF0000000000000ull; }
double m_fabs(double x) { return bitsd(dbits(x) & ~(1ull << 63)); }
double m_trunc(double x) { if (!(m_fabs(x) < 4503599627370496.0)) return x; double t = (double)(i64)x; return t == 0 ? bitsd(dbits(x) & 1ull << 63) : t; }
double m_floor(double x) { if (!(m_fabs(x) < 4503599627370496.0)) return x; double t = m_trunc(x); return t > x ? t - 1 : t; }
double m_ceil(double x) { if (!(m_fabs(x) < 4503599627370496.0)) return x; double t = m_trunc(x); return t < x ? t + 1 : t; }
double m_fmod(double x, double y) {
  if (y == 0 || m_isinf(x) || x != x || y != y) return NaN;
  double ax = m_fabs(x), ay = m_fabs(y);
  if (ax < ay || m_isinf(y)) return x;
  // exact: subtract ay scaled by powers of two
  int ex, ey; frexp_(ax, &ex); frexp_(ay, &ey);
  // work on integers: mantissas
  u64 mx = (u64)(frexp_(ax, &ex) * 0x1p53), my = (u64)(frexp_(ay, &ey) * 0x1p53);
  for (int i = ex - ey; ; i--) { if (mx >= my) mx -= my; if (i == 0) break; mx <<= 1; }
  if (mx == 0) return bitsd(dbits(x) & 1ull << 63);
  double r = (double)mx; int e = ey - 53;
  while (e > 0) { int k = e > 1000 ? 1000 : e; r *= scale2(1.0, k); e -= k; }
  while (e < 0) { int k = -e > 1000 ? 1000 : -e; r *= scale2(1.0, -k); e += k; }
  return x < 0 ? -r : r;
}
double m_sqrt(double x) { if (x < 0) return NaN; return __builtin_sqrt(x); }
double m_exp(double x) {
  if (x != x) return x;
  if (x > 709.9) return Inf;
  if (x < -745.5) return 0;
  int k; DD e = exp_dd({x, 0}, &k);
  return scale2(scale2(e.h, k / 2), k - k / 2);
}
double m_log(double x) { if (x != x || x == Inf) return x; if (x < 0) return NaN; if (x == 0) return -Inf; return log_dd(x).h; }
double m_log2(double x) { if (x != x || x == Inf) return x; if (x < 0) return NaN; if (x == 0) return -Inf;
  int e; double m = frexp_(x, &e); if (m == 0.5) return e - 1; return mul(log_dd(x), DD{kInvLn2[0], kInvLn2[1]}).h; }
double m_log10(double x) { if (x != x || x == Inf) return x; if (x < 0) return NaN; if (x == 0) return -Inf; return mul(log_dd(x), DD{kInvLn10[0], kInvLn10[1]}).h; }
double m_sin(double x) { if (x != x || m_isinf(x)) return NaN; if (m_fabs(x) < 1e-150) return x; DD s, c; sincos(x, &s, &c); return s.h; }
double m_cos(double x) { if (x != x || m_isinf(x)) return NaN; if (m_fabs(x) < 1e-150) return 1; DD s, c; sincos(x, &s, &c); return TARO_FAULT("math.cos_sign") ? -c.h : c.h; }
double m_tan(double x) { if (x != x || m_isinf(x)) return NaN; if (m_fabs(x) < 1e-150) return x; DD s, c; sincos(x, &s, &c); return div(s, c).h; }
double m_atan(double x) {
  if (x != x) return x;
  double a = m_fabs(x); if (a < 1e-150) return x;
  double r = a > 1e300 ? kPi2[0] : atan_pos({a, 0}).h;
  return x < 0 ? -r : r;
}
double m_atan2(double y, double x) {
  if (x != x || y != y) return NaN;
  bool ny = dbits(y) >> 63, nx = dbits(x) >> 63;
  double r;
  if (m_isinf(y)) r = m_isinf(x) ? (nx ? 3 * (kPi2[0] / 2) : kPi2[0] / 2) : kPi2[0];
  else if (m_isinf(x)) r = nx ? kPi[0] : 0;
  else if (y == 0) r = nx ? kPi[0] : 0;
  else { double ay = m_fabs(y); return [&] { double v = atan2_dd({ay, 0}, {x, 0}); return ny ? -v : v; }(); }
  return ny ? -r : r;
}
double m_asin(double x) { if (!(m_fabs(x) <= 1)) return NaN; if (m_fabs(x) < 1e-150) return x; DD c = dsqrt(mul(two_sum(1, -x), two_sum(1, x))); return atan2_dd({x, 0}, c); }
double m_acos(double x) { if (!(m_fabs(x) <= 1)) return NaN; if (x == 1) return 0; DD c = dsqrt(mul(two_sum(1, -x), two_sum(1, x))); if (x == 0) return kPi2[0]; return atan2_dd(c, {x, 0}); }
double m_pow(double x, double y) {
  if (y == 0 || x == 1) return 1;
  if (x != x || y != y) return NaN;
  double ax = m_fabs(x), ay = m_fabs(y);
  bool yint = ay >= 9007199254740992.0 || m_floor(y) == y, yodd = yint && ay < 9007199254740992.0 && ((i64)ay & 1);
  bool ng = (dbits(x) >> 63) && yodd;
  double r;
  if (m_isinf(y)) r = ax == 1 ? 1 : (ax > 1) == (y > 0) ? Inf : 0;
  else if (ax == 0 || m_isinf(x)) r = (ax == 0) == (y > 0) ? 0 : Inf;
  else {
    if (x < 0 && !yint) return NaN;
    DD l = ax == 1 ? DD{0, 0} : log_dd(ax);
    double est = l.h * y;
    if (est > 710) r = Inf; else if (est < -746) r = 0;
    else { DD t = mul(l, y); int k; DD e = exp_dd(t, &k); r = scale2(scale2(e.h, k / 2), k - k / 2); }
  }
  return ng ? -r : r;
}
}  // namespace taro

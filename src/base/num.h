// Numbers: exact integer semantics, Python text layout, deterministic maths (no libm).
#pragma once
#include "base/base.h"
namespace taro {
// Checked 64-bit ops: return false on overflow.
inline bool add_ok(i64 a, i64 b, i64* r) { return !__builtin_add_overflow(a, b, r); }
inline bool sub_ok(i64 a, i64 b, i64* r) { return !__builtin_sub_overflow(a, b, r); }
inline bool mul_ok(i64 a, i64 b, i64* r) { return !__builtin_mul_overflow(a, b, r); }
i64 floor_div(i64 a, i64 b);               // b != 0 and not INT64_MIN/-1
i64 floor_mod(i64 a, i64 b);               // b != 0
bool ipow_ok(i64 base, i64 exp, i64* r);   // exp >= 0; false on overflow
double true_div(i64 a, i64 b);             // correctly rounded a/b, b != 0
int cmp_int_float(i64 a, double b);        // exact: -1, 0, 1; 2 if b is NaN
double float_floor_div(double a, double b);  // Python a // b, b != 0
double float_mod(double a, double b);        // Python a % b,  b != 0

// Text (Python layout)
string fmt_int(i64 v);
string float_repr(double v);
string str_repr(string_view s);            // Python repr() of str
bool uni_numberish(string_view s);         // holds non-ASCII digits or white space, which Python would accept in numbers
bool cp_printable(u32 cp);                 // Python str.isprintable for one code point (Unicode 15)
enum class ParseNum { Ok, Bad, Range };
ParseNum parse_int(string_view s, i64* out);     // Python int(str), base 10
bool parse_float(string_view s, double* out);    // Python float(str)
double round_ndigits(double v, int nd);          // Python round(v, nd), 0 <= nd <= 300
bool round_int(double v, i64* out);              // Python round(v): half to even; false if out of range

// f-string format specifications (literal specs only).
struct FmtSpec { u32 fill = ' '; char align = 0, sign = 0, type = 0; bool zero = false, alt = false; char group = 0; int width = 0, prec = -1; };
bool parse_spec(string_view s, FmtSpec* out);
// Static validity: kind 'i' int, 'f' float, 's' str. Empty error = fine.
const char* spec_error(const FmtSpec& f, char kind);
string format_int(i64 v, const FmtSpec& f);
string format_float(double v, const FmtSpec& f);
string format_str(string_view v, const FmtSpec& f);

// Deterministic maths: correctly rounded basic operations only, double-double inside.
double m_sqrt(double), m_exp(double), m_log(double), m_log2(double), m_log10(double);
double m_sin(double), m_cos(double), m_tan(double), m_atan(double), m_atan2(double, double), m_asin(double), m_acos(double);
double m_pow(double, double);              // IEEE special cases; caller handles Python's errors
double m_floor(double), m_ceil(double), m_trunc(double), m_fmod(double, double), m_fabs(double);
bool m_isnan(double), m_isinf(double);
inline u64 dbits(double d) { u64 u; __builtin_memcpy(&u, &d, 8); return u; }
inline double bitsd(u64 u) { double d; __builtin_memcpy(&d, &u, 8); return d; }

// Random numbers: part of the saved state.
struct Rng { u64 s = 1; u64 next(); i64 below(i64 n); };  // SplitMix64; below: unbiased 0..n-1
}  // namespace taro

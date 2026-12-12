#include "base/base.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace taro {
#ifdef TARO_FAULTS
string g_fault;
bool fault_on(const char* name) {        // the fault is chosen by the TARO_FAULT environment variable, in fault builds only
  static const char* env = getenv("TARO_FAULT");
  if (!g_fault.empty()) return g_fault == name;
  return env && !strcmp(env, name);
}
#endif

// ---- UTF-8 ----
bool utf8_valid(string_view s, size_t* bad_at) {
  size_t i = 0, n = s.size();
  auto at = [&](size_t k) { return (unsigned char)s[k]; };
  while (i < n) {
    unsigned c = at(i); int len = 0; u32 min = 0, cp = 0;
    if (c < 0x80) { i++; continue; }
    if (c >= 0xC2 && c <= 0xDF) { len = 2; min = 0x80; cp = c & 0x1F; }
    else if (c >= 0xE0 && c <= 0xEF) { len = 3; min = 0x800; cp = c & 0x0F; }
    else if (c >= 0xF0 && c <= 0xF4) { len = 4; min = 0x10000; cp = c & 0x07; }
    bool ok = len && i + len <= n;
    for (int k = 1; ok && k < len; k++) {
      unsigned d = at(i + k);
      if ((d & 0xC0) != 0x80) ok = false; else cp = (cp << 6) | (d & 0x3F);
    }
    if (ok && (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))) ok = TARO_FAULT("base.utf8_surrogate");
    if (!ok) { if (bad_at) *bad_at = i; return false; }
    i += len;
  }
  return true;
}
size_t utf8_count(string_view s) {
  size_t n = 0;
  for (unsigned char c : s) if ((c & 0xC0) != 0x80) n++;
  return n;
}
u32 utf8_decode(const char* p, int* len) {
  auto* u = (const unsigned char*)p;
  if (u[0] < 0x80) { *len = 1; return u[0]; }
  if (u[0] < 0xE0) { *len = 2; return (u[0] & 0x1F) << 6 | (u[1] & 0x3F); }
  if (u[0] < 0xF0) { *len = 3; return (u[0] & 0x0F) << 12 | (u[1] & 0x3F) << 6 | (u[2] & 0x3F); }
  *len = 4;
  return (u[0] & 0x07) << 18 | (u[1] & 0x3F) << 12 | (u[2] & 0x3F) << 6 | (u[3] & 0x3F);
}
void utf8_append(string& out, u32 c) {
  if (c < 0x80) out += (char)c;
  else if (c < 0x800) { out += (char)(0xC0 | c >> 6); out += (char)(0x80 | (c & 0x3F)); }
  else if (c < 0x10000) { out += (char)(0xE0 | c >> 12); out += (char)(0x80 | (c >> 6 & 0x3F)); out += (char)(0x80 | (c & 0x3F)); }
  else { out += (char)(0xF0 | c >> 18); out += (char)(0x80 | (c >> 12 & 0x3F)); out += (char)(0x80 | (c >> 6 & 0x3F)); out += (char)(0x80 | (c & 0x3F)); }
}
size_t utf8_offset(string_view s, size_t k) {
  size_t i = 0;
  while (k-- && i < s.size()) i += utf8_len((unsigned char)s[i]);
  return i;
}
bool is_ascii(string_view s) {
  for (unsigned char c : s) if (c >= 0x80) return false;
  return true;
}

// ---- SHA-256 (FIPS 180-4) ----
static const u32 K256[64] = {
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
static inline u32 ror(u32 x, int n) { return x >> n | x << (32 - n); }
static void sha_block(u32 h[8], const u8* p) {
  u32 w[64];
  for (int i = 0; i < 16; i++) w[i] = (u32)p[4*i] << 24 | p[4*i+1] << 16 | p[4*i+2] << 8 | p[4*i+3];
  for (int i = 16; i < 64; i++) {
    u32 s0 = ror(w[i-15],7) ^ ror(w[i-15],18) ^ w[i-15] >> 3, s1 = ror(w[i-2],17) ^ ror(w[i-2],19) ^ w[i-2] >> 10;
    w[i] = w[i-16] + s0 + w[i-7] + s1;
  }
  u32 a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],k=h[7];
  for (int i = 0; i < 64; i++) {
    u32 t1 = k + (ror(e,6)^ror(e,11)^ror(e,25)) + ((e&f)^(~e&g)) + K256[i] + w[i];
    u32 t2 = (ror(a,2)^ror(a,13)^ror(a,22)) + ((a&b)^(a&c)^(b&c));
    k=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
  }
  h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=k;
}
Sha256::Sha256() {
  static const u32 init[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
  memcpy(h, init, 32);
}
void Sha256::add(const void* pv, size_t len) {
  auto* p = (const u8*)pv; n += len;
  while (len) {
    size_t k = 64 - fill; if (k > len) k = len;
    memcpy(buf + fill, p, k); fill += (u32)k; p += k; len -= k;
    if (fill == 64) { sha_block(h, buf); fill = 0; }
  }
}
void Sha256::done(u8 out[32]) {
  u64 bits = n * 8; u8 b = 0x80; add(&b, 1); b = 0;
  while (fill != 56) add(&b, 1);
  u8 t[8]; for (int i = 0; i < 8; i++) t[i] = (u8)(bits >> (56 - 8 * i));
  add(t, 8);
  for (int i = 0; i < 8; i++) for (int k = 0; k < 4; k++) out[4*i+k] = (u8)(h[i] >> (24 - 8 * k));
}
string sha256_hex(string_view s) {
  Sha256 c; c.add(s.data(), s.size()); u8 o[32]; c.done(o);
  string r; for (u8 b : o) { r += "0123456789abcdef"[b >> 4]; r += "0123456789abcdef"[b & 15]; }
  return r;
}
u64 fnv1a(string_view s) {
  u64 h = 14695981039346656037ull;
  for (unsigned char c : s) h = (h ^ c) * 1099511628211ull;
  return h;
}

// ---- files ----
bool read_file(const string& path, string& out) {
  FILE* f = fopen(path.c_str(), "rb"); if (!f) return false;
  out.clear(); char b[65536]; size_t n;
  while ((n = fread(b, 1, sizeof b, f)) > 0) out.append(b, n);
  bool ok = !ferror(f); fclose(f); return ok;
}
bool write_file(const string& path, string_view d) {
  FILE* f = fopen(path.c_str(), "wb"); if (!f) return false;
  bool ok = fwrite(d.data(), 1, d.size(), f) == d.size();
  return fclose(f) == 0 && ok;
}
string path_dir(const string& p) { auto i = p.rfind('/'); return i == string::npos ? "" : i == 0 ? "/" : p.substr(0, i); }
string path_base(const string& p) { auto i = p.rfind('/'); return i == string::npos ? p : p.substr(i + 1); }

// ---- diagnostics ----
void Diags::error(const Pos& p, const string& code, const string& msg) {
  if (list.size() < 100) list.push_back({p, code, msg});
}
string Diags::text() const {
  string s;
  for (auto& d : list) s += d.pos.file + ":" + std::to_string(d.pos.line) + ":" + std::to_string(d.pos.col) + ": error " + d.code + ": " + d.msg + "\n";
  return s;
}
}  // namespace taro

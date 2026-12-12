// Minimal PNG: writer (deflate with fixed codes) and reader (all deflate block types, 8-bit RGB/RGBA, no interlace).
#include <algorithm>
#include <cstring>
#include "raster/raster.h"
namespace taro {
static u32 crc32_(string_view s, u32 c = 0) {
  static u32 T[256]; static bool init = false;
  if (!init) { for (u32 i = 0; i < 256; i++) { u32 v = i; for (int k = 0; k < 8; k++) v = v & 1 ? 0xEDB88320u ^ v >> 1 : v >> 1; T[i] = v; } init = true; }
  c = ~c; for (unsigned char b : s) c = T[(c ^ b) & 255] ^ c >> 8; return ~c;
}
static u32 adler(string_view s) { u32 a = 1, b = 0; for (unsigned char c : s) { a = (a + c) % 65521; b = (b + a) % 65521; } return b << 16 | a; }
static void be32(string& o, u32 v) { for (int k = 24; k >= 0; k -= 8) o += (char)(v >> k); }
static const u16 LB[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258}; static const u8 LE[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
static const u16 DB[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577}; static const u8 DE[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
struct BitW { string o; u32 acc = 0; int n = 0; void bits(u32 v, int k) { acc |= v << n; n += k; while (n >= 8) { o += (char)acc; acc >>= 8; n -= 8; } } void code(u32 v, int k) { u32 r = 0; for (int i = 0; i < k; i++) r |= (v >> i & 1) << (k - 1 - i); bits(r, k); } void flush() { if (n) { o += (char)acc; acc = 0; n = 0; } } };
static void lit(BitW& w, int s) { if (s < 144) w.code(0x30 + s, 8); else if (s < 256) w.code(0x190 + s - 144, 9); else if (s < 280) w.code(s - 256, 7); else w.code(0xC0 + s - 280, 8); }
static string zlib(string_view d) {
  BitW w; w.o = "\x78\x01"; w.bits(1, 1); w.bits(1, 2);
  vector<int> head(1 << 15, -1), prev(d.size(), -1); size_t n = d.size();
  for (size_t i = 0; i < n;) {
    int best = 0, dist = 0;
    if (i + 3 <= n) {
      u32 h = ((u8)d[i] * 0x9E5u ^ (u8)d[i+1] * 0x1F3u ^ (u8)d[i+2] * 0x65u) & 32767; int j = head[h];
      for (int tries = 0; j >= 0 && i - j <= 32768 && tries < 64; tries++, j = prev[j]) { size_t m = 0, lim = std::min<size_t>(258, n - i); while (m < lim && d[j + m] == d[i + m]) m++; if ((int)m > best) { best = (int)m; dist = (int)(i - j); if (m == lim) break; } }
    }
    size_t step = best >= 3 ? best : 1;
    if (best >= 3) {
      int k = 28; while (LB[k] > best) k--; lit(w, 257 + k); w.bits(best - LB[k], LE[k]); int q = 29; while (DB[q] > dist) q--; w.code(q, 5); w.bits(dist - DB[q], DE[q]);
    } else lit(w, (u8)d[i]);
    for (size_t z = 0; z < step; z++, i++) if (i + 3 <= n) { u32 h = ((u8)d[i] * 0x9E5u ^ (u8)d[i+1] * 0x1F3u ^ (u8)d[i+2] * 0x65u) & 32767; prev[i] = head[h]; head[h] = (int)i; }
  }
  lit(w, 256); w.flush(); be32(w.o, adler(d)); return w.o;
}
static void chunk(string& o, const char* t, const string& d) { be32(o, (u32)d.size()); string x = t + d; o += x; be32(o, crc32_(x)); }
string png_encode(const Image& im) {
  string raw; int ch = im.alpha ? 4 : 3; raw.reserve((size_t)im.h * (im.w * ch + 1)); string line, up((size_t)im.w * ch, '\0');
  for (int y = 0; y < im.h; y++) { line.clear(); for (int x = 0; x < im.w; x++) { u32 p = im.px[(size_t)y * im.w + x]; line += (char)(p >> 16); line += (char)(p >> 8); line += (char)p; if (im.alpha) line += (char)(p >> 24); } raw += (char)(TARO_FAULT("png.filter") ? 1 : 2); for (size_t i = 0; i < line.size(); i++) raw += (char)(line[i] - up[i]); up = line; }
  string o = "\x89PNG\r\n\x1a\n", h; be32(h, (u32)im.w); be32(h, (u32)im.h); h += (char)8; h += (char)(im.alpha ? 6 : 2); h += string(3, '\0'); chunk(o, "IHDR", h); chunk(o, "IDAT", zlib(raw)); chunk(o, "IEND", ""); return o;
}
// ---- inflate ----
struct BitR { string_view d; size_t p = 0; u32 acc = 0; int n = 0; bool bad = false; int bit() { if (!n) { if (p >= d.size()) { bad = true; return 0; } acc = (u8)d[p++]; n = 8; } int b = acc & 1; acc >>= 1; n--; return b; } u32 bits(int k) { u32 v = 0; for (int i = 0; i < k; i++) v |= (u32)bit() << i; return v; } };
struct Huff { u16 count[16] = {}, sym[320] = {};
  bool build(const u8* len, int n) { memset(count, 0, sizeof count); for (int i = 0; i < n; i++) count[len[i]]++; count[0] = 0; int left = 1; for (int i = 1; i < 16; i++) { left = left * 2 - count[i]; if (left < 0) return false; } u16 off[16]; off[1] = 0; for (int i = 1; i < 15; i++) off[i+1] = off[i] + count[i]; for (int i = 0; i < n; i++) if (len[i]) sym[off[len[i]]++] = (u16)i; return true; }
  int get(BitR& r) const { int code = 0, first = 0, idx = 0; for (int i = 1; i < 16; i++) { code |= r.bit(); if (r.bad) return -1; int c = count[i]; if (code - c < first) return sym[idx + (code - first)]; idx += c; first = (first + c) << 1; code <<= 1; } return -1; } };
static bool inflate(string_view z, string* o, size_t limit) {
  if (z.size() < 6 || (z[0] & 15) != 8 || (((u8)z[0] << 8) + (u8)z[1]) % 31 || (z[1] & 32)) return false;
  BitR r; r.d = z; r.p = 2; bool last;
  do {
    last = r.bit(); int t = (int)r.bits(2);
    if (t == 0) { r.n = 0; if (r.p + 4 > z.size()) return false; u32 n = (u8)z[r.p] | (u8)z[r.p+1] << 8, m = (u8)z[r.p+2] | (u8)z[r.p+3] << 8; r.p += 4; if ((n ^ m) != 0xFFFF || r.p + n > z.size()) return false; o->append(z.substr(r.p, n)); r.p += n; continue; }
    if (t == 3) return false;
    Huff L, D; u8 len[320] = {};
    if (t == 1) { for (int i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; L.build(len, 288); for (int i = 0; i < 30; i++) len[i] = 5; D.build(len, 30); }
    else {
      int nl = (int)r.bits(5) + 257, nd = (int)r.bits(5) + 1, nc = (int)r.bits(4) + 4; static const u8 ord[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15}; u8 cl[19] = {}; for (int i = 0; i < nc; i++) cl[ord[i]] = (u8)r.bits(3);
      Huff C; if (nl > 286 || nd > 30 || !C.build(cl, 19)) return false;
      int i = 0; while (i < nl + nd) { int s = C.get(r); if (s < 0) return false; if (s < 16) { len[i++] = (u8)s; continue; } int rep, v = 0; if (s == 16) { if (!i) return false; v = len[i-1]; rep = 3 + (int)r.bits(2); } else if (s == 17) rep = 3 + (int)r.bits(3); else rep = 11 + (int)r.bits(7); if (i + rep > nl + nd) return false; while (rep--) len[i++] = (u8)v; }
      if (!L.build(len, nl) || !D.build(len + nl, nd)) return false;
    }
    for (;;) {
      int s = L.get(r); if (s < 0 || r.bad) return false;
      if (s < 256) { *o += (char)s; if (o->size() > limit) return false; continue; }
      if (s == 256) break;
      s -= 257; if (s >= 29) return false;
      size_t n = LB[s] + r.bits(LE[s]); int q = D.get(r); if (q < 0 || q >= 30) return false;
      size_t dist = DB[q] + r.bits(DE[q]); if (dist > o->size() || o->size() + n > limit) return false;
      for (size_t k = 0; k < n; k++) *o += (*o)[o->size() - dist];
    }
  } while (!last);
  if (r.p + 4 > z.size()) return false;
  u32 a = 0; for (int k = 0; k < 4; k++) a = a << 8 | (u8)z[r.p + k];
  return !r.bad && a == adler(*o);
}
bool png_decode(string_view d, Image* out, string* err) {
  auto bad = [&](const char* m) { if (err) *err = m; return false; };
  if (d.substr(0, 8) != string_view("\x89PNG\r\n\x1a\n", 8)) return bad("not a PNG file");
  auto u32at = [&](size_t p) { return (u32)(u8)d[p] << 24 | (u8)d[p+1] << 16 | (u8)d[p+2] << 8 | (u8)d[p+3]; };
  size_t p = 8; string z; int ch = 0; u32 w = 0, h = 0; bool end = false;
  while (!end) {
    if (p + 12 > d.size()) return bad("truncated");
    u32 n = u32at(p); if (n > d.size() - p - 12) return bad("truncated");
    string_view t = d.substr(p + 4, 4), b = d.substr(p + 8, n); if (crc32_(d.substr(p + 4, n + 4)) != u32at(p + 8 + n)) return bad("checksum mismatch");
    if (t == "IHDR") { if (n != 13) return bad("bad header"); w = u32at(p + 8); h = u32at(p + 12); if (b[8] != 8 || (b[9] != 2 && b[9] != 6) || b[12] != 0) return bad("unsupported PNG kind"); ch = b[9] == 2 ? 3 : 4; if (!w || !h || w > 16384 || h > 16384) return bad("bad size"); }
    else if (t == "IDAT") z += b;
    else if (t == "IEND") end = true;
    else if (!((u8)t[0] & 32)) return bad("unknown critical chunk");
    p += 12 + n;
  }
  if (!ch) return bad("no header");
  size_t bpl = (size_t)w * ch; string raw; if (!inflate(z, &raw, (bpl + 1) * h) || raw.size() != (bpl + 1) * h) return bad("bad image data");
  vector<u8> cur(bpl), up(bpl); out->init((int)w, (int)h, 0xFF000000u); out->alpha = ch == 4;
  for (u32 y = 0; y < h; y++) {
    const u8* s = (const u8*)raw.data() + y * (bpl + 1); int f = s[0]; s++;
    for (size_t i = 0; i < bpl; i++) {
      int a = i >= (size_t)ch ? cur[i - ch] : 0, b = up[i], c = i >= (size_t)ch ? up[i - ch] : 0, v = s[i];
      switch (f) { case 0: break; case 1: v += a; break; case 2: v += b; break; case 3: v += (a + b) / 2; break; case 4: { int q = a + b - c, pa = q > a ? q - a : a - q, pb = q > b ? q - b : b - q, pc = q > c ? q - c : c - q; v += pa <= pb && pa <= pc ? a : pb <= pc ? b : c; break; } default: return bad("bad filter"); }
      cur[i] = (u8)v;
    }
    for (u32 x = 0; x < w; x++) { const u8* q = &cur[x * ch]; out->px[(size_t)y * w + x] = (ch == 4 ? (u32)q[3] << 24 : 0xFF000000u) | q[0] << 16 | q[1] << 8 | q[2]; }
    up.swap(cur);
  }
  return true;
}
}  // namespace taro

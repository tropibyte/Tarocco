// Foundation shared by every component. No exceptions, no RTTI, no locale.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace taro {
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t;
using i8 = int8_t; using i16 = int16_t; using i32 = int32_t; using i64 = int64_t;
using std::string; using std::string_view; using std::vector;

// ---- planted faults (test builds only; see Architecture 10.5) ----
#ifdef TARO_FAULTS
extern string g_fault;                       // set by tests to override the environment
bool fault_on(const char* name);
#define TARO_FAULT(name) (::taro::fault_on(name))
#else
#define TARO_FAULT(name) (false)
#endif

// ---- UTF-8 ----
bool utf8_valid(string_view s, size_t* bad_at = nullptr);   // strict: no overlongs, surrogates, > 10FFFF
size_t utf8_count(string_view s);                           // code points; s must be valid
u32 utf8_decode(const char* p, int* len);                   // p must be valid
void utf8_append(string& out, u32 cp);
size_t utf8_offset(string_view s, size_t cp_index);         // byte offset of code point cp_index
bool is_ascii(string_view s);
inline int utf8_len(unsigned char c) { return c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; }

// ---- hashing ----
struct Sha256 {
  u32 h[8]; u64 n = 0; u8 buf[64]; u32 fill = 0;
  Sha256();
  void add(const void* p, size_t len);
  void done(u8 out[32]);
};
string sha256_hex(string_view s);
u64 fnv1a(string_view s);

// ---- files ----
bool read_file(const string& path, string& out);
bool write_file(const string& path, string_view data);
string path_dir(const string& p);     // "" if none, otherwise ends without '/'
string path_base(const string& p);

// ---- diagnostics ----
struct Pos { string file; int line = 0; int col = 0; };   // 1-based
struct Diag { Pos pos; string code; string msg; };
struct Diags {
  vector<Diag> list;
  void error(const Pos& p, const string& code, const string& msg);
  bool ok() const { return list.empty(); }
  string text() const;                                    // "file:line:col: error CODE: msg\n"...
};
}  // namespace taro

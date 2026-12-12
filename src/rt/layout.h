// Memory layout shared by the code generator and the runtime. Plain data only.
#pragma once
#include <cstddef>
#include "base/base.h"
namespace taro {
constexpr u64 CODE_BASE = 0x10000000, DATA_BASE = 0x20000000;
enum HKind : u32 { HK_STR = 1, HK_LIST, HK_DICT, HK_TUPLE, HK_INST, HK_BOX };
struct Hdr { u32 kind; u32 mark; };                       // mark 0xFFFFFFFF: static, never freed
constexpr u32 HK_STATIC = 0xFFFFFFFF;
// type descriptors
enum TDKind : u64 { TD_NONE, TD_INT, TD_FLOAT, TD_BOOL, TD_STR, TD_LIST, TD_DICT, TD_TUPLE, TD_OPT, TD_CLASS, TD_OBJ };
struct CD;
struct TD { u64 kind, n, isref; CD* cls; TD* a[1]; };     // a[n]
struct FieldD { const char* name; TD* type; };
struct CD {                                               // class descriptor; vtable follows
  CD* parent; const char* name; const char* owner; u64 nfields, refmask; FieldD* fields; u64 is_exc, is_key;
  u64 f_str, f_repr, f_eq;                                // code addresses or 0
  u64 vt[1];
};
struct HStr { Hdr h; u64 len; u64 cps; char s[8]; };
struct HList { Hdr h; TD* td; u64 len, cap; u64* v; };
struct HDict { Hdr h; TD* td; u64 used, cap, live, version; struct DEnt* e; u32* ix; u64 ixcap; };
struct DEnt { u64 key, val; u64 hash; u64 alive; };
struct HTuple { Hdr h; TD* td; u64 v[1]; };
struct HInst { Hdr h; CD* cls; u64 mask; HStr* msg; u64 meta; u64 v[1]; };   // meta: bit0 preformatted, bit1 position set, bits 8.. position index
struct HBox { Hdr h; u64 v; };
// message context
// start: where the path began; target: what target() reports (the first recipient of the event or of an explicit send)
struct Ctx { u32 start, target, anchor; u32 msg; i32 stage; u64* args; u8* reached; u32 nseen; u32 seen[9]; };
struct Shadow { Shadow* prev; u64 n; Ctx* ctx; u64 v[1]; };
// what a 'try' saves, per processor: the registers a caller may rely on, the landing address, and the runtime's own stacks
struct TryRecX64 { TryRecX64* prev; u64 rsp, rbp, rbx, r12, r13, r14, r15, landing; Shadow* shadow; u64 depth, sb, roots; };
struct TryRecA64 { TryRecA64* prev; u64 sp, fp, x19_28[10], d8_15[8], landing; Shadow* shadow; u64 depth, sb, roots; };
#if defined(__aarch64__)
using TryRec = TryRecA64;
#else
using TryRec = TryRecX64;
#endif
struct VarSlot { u64 set, v; };
struct PosD { const char* file; const char* func; u64 line; };
struct MsgD { const char* name; const char* codes; u64 engine; };
struct ScriptD { u64 obj; u64 init; u64* handlers; };     // handlers[msg] = code address or 0
struct VarD { const char* owner; const char* name; TD* td; VarSlot* slot; u64 global; };
struct Program { u64 magic; const char* blob; u64 blob_len; u64 nmsgs; MsgD* msgs; u64 nscripts; ScriptD* scripts; u64 nvars; VarD* vars; u64 npos; PosD* pos; TD* td_strlist; TD* td_rect; u64 ncds; CD** cds; const char* hash; };
constexpr u64 PROGRAM_MAGIC = 0x31304D4152474F52ull;
using ScriptFn = u64 (*)(Ctx*, u64*);
}  // namespace taro

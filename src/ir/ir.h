// Typed intermediate code: functions of basic blocks over mutable virtual registers (kinds i, f, r).
#pragma once
#include <functional>
#include <map>
#include "lang/sema.h"
#include "rt/layout.h"
namespace taro {
enum class Op : u8 { Mov, Add, Sub, Mul, Neg, And, Or, Xor, Inv, FAdd, FSub, FMul, FNeg, I2F, Cmp, FCmp, Br, Jmp, Ret, Rt, Call, CallV, CallMsg, CallDirect, LoadVar, StoreVar, GetField, SetField, TupGet, TupSet, TryPush, TryPop, Landing, SetPos, Dead };
enum class CC : u8 { Eq, Ne, Lt, Le, Gt, Ge };
enum RtId : int {
#define RT(n, s, f) RT_##n,
#include "rt/api.def"
#undef RT
  RT_COUNT
};
struct RtInfo { const char* name; const char* sig; const char* flags; };
extern const RtInfo kRt[RT_COUNT];
struct Opnd { enum K : u8 { None, V, Imm } k = None; int v = -1; i64 imm = 0; double f = 0; char kind = 'i'; };   // Imm kind i, f or r (r: address of static data or 0)
struct Ins { Op op; int dst = -1; vector<Opnd> a; CC cc = CC::Eq; i64 n = 0, n2 = 0, n3 = 0, n4 = 0; int b1 = -1, b2 = -1; };
struct Block { vector<Ins> ins; };
struct IrFn {
  string name; int id = 0; int nparams = 0; int ctx = -1; vector<int> params;          // vreg of each parameter
  vector<char> kinds; vector<Block> blocks; int ntry = 0; bool direct_ctx = false; size_t max_args = 0;
};
// Static data with absolute addresses known as soon as they are allocated.
struct Data {
  string bytes; std::map<string, u64> strs, cstrs; struct Fix { u64 off; int fn; }; vector<Fix> code_fixups;
  u64 alloc(size_t n, size_t align = 8);
  void put64(u64 addr, u64 v); u64 get64(u64 addr) const;
  void put_code(u64 addr, int fn) { code_fixups.push_back({addr - DATA_BASE, fn}); }
  u64 str(const string& s);            // HStr
  u64 cstr(const string& s);
  u64 blob(const string& s);
};
struct IrProgram { vector<IrFn> fns; Data data; u64 header = 0; std::map<string, u64> rt_classes; };
// rt_symbol: address of a runtime symbol (builtin exception class descriptors).
bool lower(Sema& s, IrProgram* out, const std::function<u64(const string&)>& rt_symbol, Diags& d);
string ir_dump(const IrProgram& p);
string ir_verify(const IrFn& f);        // "" = valid
}  // namespace taro

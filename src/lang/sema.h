// Resolution and whole-project type inference. Decides accept/reject; its types drive code generation only.
#pragma once
#include <deque>
#include <map>
#include <set>
#include "lang/ast.h"
namespace taro {
enum class TK : u8 { Var, None, Int, Float, Bool, Str, List, Dict, Tuple, Opt, Class, Obj, Iter };
struct ClassInfo;
struct Type {
  TK k; vector<Type*> a; ClassInfo* cls = nullptr; int obj = -1;   // Obj: Kind, or -1 for any object
  Type* link = nullptr; Type* bound = nullptr; bool fixed = false;  // Var
};
Type* resolve(Type* t);
string type_text(Type* t);
bool type_eq(Type* a, Type* b);

struct LocalVar { string name; Type* cell; int index; bool is_param = false; };
struct Sig { vector<Type*> params; Type* ret = nullptr; };
struct ScriptInfo;
struct MsgSig;
enum class FK : u8 { Handler, Private, Method, Init };
struct FuncInfo {
  FK kind; string name; Stmt* def = nullptr; ScriptInfo* script = nullptr; ClassInfo* cls = nullptr; MsgSig* msg = nullptr; Sig* sig = nullptr;
  std::deque<LocalVar> locals; std::map<string, LocalVar*> by_name; std::set<string> globals; int id = 0;
  vector<Expr*> defaults;          // per parameter (without self), null if none
  vector<string> pnames;
  int vslot = -1;                  // method slot in the class
};
struct MsgSig { string name; Sig sig; bool engine = false; vector<FuncInfo*> handlers; int id = 0; int arity = -1; bool sent = false; Pos first; };
struct FieldInfo { string name; Type* cell; Expr* def = nullptr; Pos pos; };
struct ClassInfo {
  string name; Stmt* def = nullptr; ScriptInfo* script = nullptr; ClassInfo* base = nullptr; bool builtin = false; int id = 0; bool is_exc = false;
  vector<FieldInfo*> fields;       // own fields only
  std::map<string, FuncInfo*> methods;   // own
  vector<FuncInfo*> vtable;        // all virtual methods by slot
  vector<ClassInfo*> subs;
  FuncInfo* method(const string& n) const;   // own or inherited
  int field_index(const string& n) const;    // slot among all fields, -1 if none
  FieldInfo* field(const string& n) const;
  int field_count() const;
  bool derives(const ClassInfo* b) const;
};
struct VarInfo { string name; string owner; Type* cell; bool global = false; int index = 0; Pos pos; ScriptInfo* script = nullptr; };
struct ScriptInfo {
  const Script* src; Module mod; u32 obj; int index; vector<ScriptInfo*> chain;   // visible scripts: own, background, stack, home
  std::map<string, VarInfo*> vars; std::map<string, FuncInfo*> funcs; std::map<string, ClassInfo*> classes; bool math = false;
  FuncInfo* init = nullptr;
};
enum class Bind : u8 { None, Local, Var, Me, Self, ClassRef, MathConst };
enum class CK : u8 { None, Builtin, Private, Message, Send, Forward, New, Method, SuperMethod, TypeMethod, ObjMethod, MathFn };
struct ExprInfo {
  Type* t = nullptr; Type* decl = nullptr; Bind bind = Bind::None; CK ck = CK::None;
  LocalVar* local = nullptr; VarInfo* var = nullptr; ClassInfo* cls = nullptr; FuncInfo* fn = nullptr; MsgSig* msg = nullptr;
  int prop = -1; int field = -1; vector<Expr*> args; Type* c0 = nullptr; Type* c1 = nullptr; bool cond = false;
};
struct Sema {
  Project& prj; Diags& d; AstIds ids;
  std::deque<Type> types; std::deque<FuncInfo> funcs; std::deque<ClassInfo> classes; std::deque<VarInfo> vars; std::deque<ScriptInfo> scripts; std::deque<Sig> sigs; std::deque<FieldInfo> fields; std::deque<MsgSig> msgs;
  std::map<string, MsgSig*> msg_by_name; std::map<string, VarInfo*> globals; vector<ClassInfo*> builtin_classes;
  vector<ExprInfo> info; std::map<int, Type*> aug_type; std::map<std::pair<int, int>, LocalVar*> exc_var;  // by statement id / (try id, handler line)
  std::map<int, std::map<string, LocalVar*>> comp_vars;   // by comprehension expr id
  Type *tInt, *tFloat, *tBool, *tStr, *tNone;
  Sema(Project& p, Diags& dd);
  bool run();                     // parse + resolve + infer
  string dump_types() const;
  string dump_paths() const;
  ScriptInfo* script_of(u32 obj);
  // Statically provable first handler for a plain call from script s, or null when the path depends on run-time state.
  FuncInfo* static_handler(ScriptInfo* s, MsgSig* m);
  ClassInfo* exc(const char* name);
 private:
  struct Impl; friend struct Impl;
};
bool is_builtin_name(const string& n);
extern const char* const kEngineMessages[];   // null-terminated
}  // namespace taro

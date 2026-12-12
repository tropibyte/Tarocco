// Reference interpreter: walks the syntax tree, dynamically typed. Knows nothing about inferred types.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include "app/app.h"
#include "lang/ast.h"
namespace taro {
struct Interp;
struct IVal; struct IObj;
enum class VK : u8 { None, Bool, Int, Float, Str, List, Dict, Tuple, Inst, Obj, Iter };
struct IVal { VK k = VK::None; i64 i = 0; double f = 0; std::shared_ptr<IObj> p; };
struct ICls;
struct IObj { string s; vector<IVal> v; std::map<string, size_t> index; vector<char> alive; size_t live = 0; u64 version = 0; ICls* cls = nullptr; std::map<string, IVal> attr; string exc_pos_file; int exc_line = 0; string exc_func; bool exc_set = false, exc_pre = false; std::function<bool(IVal*)> next; IObj() {} ~IObj(); IObj(const IObj&) = delete; };
// Dict: v holds key,value pairs; index maps key text to pair number; alive marks deleted pairs.
// observer: called after each expression evaluation (used by --check-types)
using Observer = std::function<void(const Expr*, const IVal&)>;
// asked about every variable read back from a saved image: does the value fit? (the interpreter itself knows no types)
using VarCheck = std::function<bool(const string& owner, const string& name, const IVal&)>;
Engine* make_interp(World& w, const vector<Module*>& mods, const std::map<string, char>& global_defaults, const std::map<string, string>& sigs, Observer obs, VarCheck fits, const string& hash);
string ival_kind(const IVal& v);
const string& icls_name(const IObj& o);
bool icls_is(const IObj& o, const string& name);
}  // namespace taro

#include "lang/reserved.h"
#include <unordered_map>
namespace taro {
static const struct { const char* w; Rw k; } kWords[] = {
#define RW(word, kind) {#word, Rw::kind},
#include "lang/reserved.def"
#undef RW
};
static const char* kKind[] = {"", "a Python keyword", "an object type", "a type", "a language word", "a built-in function", "a built-in exception", "never available in compiled stacks"};
Rw reserved_word(string_view w) {
  static const auto* map = [] { auto* m = new std::unordered_map<string_view, Rw>; for (auto& k : kWords) (*m)[k.w] = k.k; return m; }();
  auto it = map->find(w); return it == map->end() ? Rw::None : it->second;
}
string reserved_message(string_view w, const char* use) { return "'" + string(w) + "' is reserved (" + kKind[(int)reserved_word(w)] + ") and cannot be " + use; }
void reserved_each(void (*f)(const char*, const char*)) { static const char* n[] = {"", "keyword", "object", "type", "special", "function", "exception", "forbidden"}; for (auto& k : kWords) f(k.w, n[(int)k.k]); }
}  // namespace taro

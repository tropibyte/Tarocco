#pragma once
#include "base/base.h"
namespace taro {
enum class Rw : u8 { None, Keyword, Object, Type, Special, Function, Exception, Forbidden };
Rw reserved_word(string_view w);
inline bool reserved_everywhere(string_view w) { Rw k = reserved_word(w); return k == Rw::Keyword || k == Rw::Object; }   // also for names local to one handler
string reserved_message(string_view w, const char* use);      // "'Card' is reserved (an object type) and cannot be the name of a class"
void reserved_each(void (*f)(const char* word, const char* kind));
}  // namespace taro

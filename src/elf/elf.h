// ELF: read the prelinked runtime template, append code and data, write a static executable.
#pragma once
#include <map>
#include "base/base.h"
namespace taro {
enum class Cpu : u8 { X64, A64 };
struct Template { string bytes; std::map<string, u64> syms; Cpu cpu = Cpu::X64; };
bool elf_read(string_view file, Template* t, string* err);
// Points the reserved segments at `code` and `data` (or adds two segments where the template has none) and removes all section and symbol information.
bool elf_link(const Template& t, const string& code, const string& data, string* out, string* err);
}  // namespace taro

#include "elf/elf.h"
#include <elf.h>
#include <algorithm>
#include <cstring>
#include "rt/layout.h"
namespace taro {
bool elf_read(string_view f, Template* t, string* err) {
  auto bad = [&](const char* m) { *err = m; return false; };
  if (f.size() < sizeof(Elf64_Ehdr) || memcmp(f.data(), "\177ELF\2\1", 6)) return bad("not a 64-bit ELF file");
  Elf64_Ehdr h; memcpy(&h, f.data(), sizeof h);
  if ((h.e_machine != EM_X86_64 && h.e_machine != EM_AARCH64) || h.e_type != ET_EXEC) return bad("not a fixed-address x86-64 or ARM executable");
  t->cpu = h.e_machine == EM_AARCH64 ? Cpu::A64 : Cpu::X64;
  if (h.e_shoff > f.size() || (u64)h.e_shnum * h.e_shentsize > f.size() - h.e_shoff || h.e_shentsize != sizeof(Elf64_Shdr)) return bad("bad section table");
  if (!h.e_shnum) return bad("no section table");
  if (!h.e_phnum) return bad("no program headers");
  vector<Elf64_Shdr> sh(h.e_shnum); memcpy(sh.data(), f.data() + h.e_shoff, h.e_shnum * sizeof(Elf64_Shdr));
  u64 keep = 0;
  for (auto& s : sh) if (s.sh_type == SHT_SYMTAB) {
    if (s.sh_link >= sh.size() || s.sh_offset + s.sh_size > f.size()) return bad("bad symbol table");
    auto& st = sh[s.sh_link]; if (st.sh_offset + st.sh_size > f.size()) return bad("bad string table");
    for (u64 k = 0; k + sizeof(Elf64_Sym) <= s.sh_size; k += sizeof(Elf64_Sym)) {
      Elf64_Sym y; memcpy(&y, f.data() + s.sh_offset + k, sizeof y); if (y.st_name >= st.sh_size) return bad("bad symbol name");
      const char* n = f.data() + st.sh_offset + y.st_name; if (y.st_value && !strncmp(n, "taro_", 3)) t->syms[string(n, strnlen(n, st.sh_size - y.st_name))] = y.st_value;
    }
  }
  if (h.e_phoff + (u64)h.e_phnum * sizeof(Elf64_Phdr) > f.size()) return bad("bad program headers");
  for (int i = 0; i < h.e_phnum; i++) { Elf64_Phdr p; memcpy(&p, f.data() + h.e_phoff + i * sizeof p, sizeof p); if (p.p_type == PT_LOAD && p.p_offset + p.p_filesz > keep) keep = p.p_offset + p.p_filesz; }
  if (keep > f.size()) return bad("truncated file");
  t->bytes = string(f.substr(0, keep)); return true;
}
bool elf_link(const Template& t, const string& code, const string& data, string* out, string* err) {
  string b = t.bytes; Elf64_Ehdr h; memcpy(&h, b.data(), sizeof h);
  if (!h.e_phnum) { *err = "runtime template has no reserved segments"; return false; }
  vector<Elf64_Phdr> ph(h.e_phnum); memcpy(ph.data(), &b[h.e_phoff], ph.size() * sizeof(Elf64_Phdr)); u64 align = 4096; int reserved = 0;
  for (auto& p : ph) if (p.p_type == PT_LOAD) { align = std::max<u64>(align, p.p_align); if (p.p_vaddr == CODE_BASE || p.p_vaddr == DATA_BASE) reserved++; }
  if (!reserved) {                       // no reserved segments: two headers nobody reads at run time become ours, and the loadable ones stay in order of address
    int k = 0; for (auto& p : ph) if ((p.p_type == PT_GNU_EH_FRAME || p.p_type == PT_NOTE) && k < 2) { p = Elf64_Phdr(); p.p_type = PT_LOAD; p.p_vaddr = p.p_paddr = k ? DATA_BASE : CODE_BASE; p.p_flags = PF_R | (k ? PF_W : PF_X); k++; }
    std::stable_sort(ph.begin(), ph.end(), [](const Elf64_Phdr& x, const Elf64_Phdr& y) { auto c = [](const Elf64_Phdr& p) { return p.p_type == PT_PHDR ? 0 : p.p_type == PT_LOAD ? 1 : 2; }; return c(x) != c(y) ? c(x) < c(y) : c(x) == 1 && x.p_vaddr < y.p_vaddr; });
  }
  int found = 0;
  auto place = [&](u64 va, const string& x) {
    while (b.size() % align) b += '\0';
    u64 off = b.size(); b += x;
    for (auto& p : ph) if (p.p_type == PT_LOAD && p.p_vaddr == va) { p.p_offset = off; p.p_filesz = p.p_memsz = x.size(); p.p_align = align; if (TARO_FAULT("elf.writable_code")) p.p_flags |= PF_W; found++; }
  };
  place(CODE_BASE, code); place(DATA_BASE, data); memcpy(&b[h.e_phoff], ph.data(), ph.size() * sizeof(Elf64_Phdr));
  if (found != 2) { *err = "runtime template has no reserved segments"; return false; }
  if (!TARO_FAULT("elf.keep_sections")) h.e_shoff = 0, h.e_shnum = 0; h.e_shstrndx = 0; memcpy(&b[0], &h, sizeof h);
  *out = b; return true;
}
}  // namespace taro

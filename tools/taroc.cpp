// Compiler: taroc project.xml -o app   |   taroc --dump=KIND file   (xml c14n tokens ast types path ir asm canonical encoder)
#include <sys/stat.h>
#include <cstdio>
#include <cstring>
#include "elf/elf.h"
#include "front.h"
#include "lang/reserved.h"
#include "a64/a64.h"
#include "x64/x64.h"
using namespace taro;
__asm__(".section .rodata\n.global taroc_rt_begin\n.balign 16\ntaroc_rt_begin:\n.incbin \"" TARO_RT_ELF "\"\n.global taroc_rt_end\ntaroc_rt_end:\n.byte 0\n.previous\n");
extern "C" const char taroc_rt_begin[], taroc_rt_end[];
#define RT(name, file) __asm__(".section .rodata\n.global " #name "_begin\n.balign 16\n" #name "_begin:\n.incbin \"" file "\"\n.global " #name "_end\n" #name "_end:\n.byte 0\n.previous\n"); extern "C" const char name##_begin[], name##_end[];
#ifdef TARO_RT_ANDROID_arm64
RT(taroc_rt_arm64, TARO_RT_ANDROID_arm64)
#endif
#ifdef TARO_RT_ANDROID_x64
RT(taroc_rt_ax64, TARO_RT_ANDROID_x64)
#endif
static const struct { const char* name; const char* begin; const char* end; } kTargets[] = {
  {"linux-x64", taroc_rt_begin, taroc_rt_end},
#ifdef TARO_RT_ANDROID_arm64
  {"android-arm64", taroc_rt_arm64_begin, taroc_rt_arm64_end},
#endif
#ifdef TARO_RT_ANDROID_x64
  {"android-x64", taroc_rt_ax64_begin, taroc_rt_ax64_end},
#endif
};
static int fail(const Diags& d) { fputs(d.text().c_str(), stderr); return 1; }
static int usage() { fprintf(stderr, "usage: taroc project.xml -o app [--target=linux-x64|android-arm64|android-x64]\n       taroc --check project.xml\n       taroc --dump=c14n|tokens|ast|types|path|ir|asm|canonical|scripts|reserved|encoder|encoder-a64 file\n"); return 2; }
int main(int argc, char** argv) {
  string in, out, dump, target = "linux-x64"; bool check = false;
  for (int i = 1; i < argc; i++) {
    string a = argv[i];
    if (a == "-o" && i + 1 < argc) out = argv[++i];
    else if (a.rfind("--dump=", 0) == 0) dump = a.substr(7);
    else if (a == "--check") check = true;
    else if (a.rfind("--target=", 0) == 0) target = a.substr(9);
    else if (a[0] == '-') return usage();
    else if (in.empty()) in = a;
    else return usage();
  }
  Diags d;
  if (dump == "reserved") { reserved_each([](const char* w, const char* k) { printf("%s %s\n", w, k); }); return 0; }
  if (dump == "encoder") { fputs(encoder_selftest().c_str(), stdout); return 0; }
  if (dump == "encoder-a64") { fputs(encoder_selftest_a64().c_str(), stdout); return 0; }
  if (in.empty() || (out.empty() && dump.empty() && !check)) return usage();
  if (dump == "c14n") { string s; if (!read_file(in, s)) { fprintf(stderr, "cannot read %s\n", in.c_str()); return 2; } XNode n; if (!xml_parse(s, in, &n, d)) return fail(d); string o = xml_c14n(n); fwrite(o.data(), 1, o.size(), stdout); return 0; }
  Project p;
  if (dump == "tokens" || dump == "ast" || dump == "scripts" || dump == "canonical") {
    if (!project_load(in, &p, d)) return fail(d);
    if (dump == "canonical") { for (u32 s : p.world.stacks) fputs(stack_canonical(p, s).c_str(), stdout); return 0; }
    AstIds ids;
    for (auto& s : p.scripts) {
      if (dump == "scripts") { printf("# %s\n", p.world.path(s.obj).c_str()); fwrite(s.text.data(), 1, s.text.size(), stdout); continue; }
      if (dump == "tokens") { vector<Token> t; if (!lex(s.text, s, &t, d)) return fail(d); fputs(dump_tokens(t).c_str(), stdout); continue; }
      Module m; if (!parse(s, ids, &m, d)) return fail(d); fputs(dump_ast(m).c_str(), stdout);
    }
    return 0;
  }
  std::unique_ptr<Sema> s;
  if (!front_end(in, p, s, d)) return fail(d);
  if (check) return 0;
  if (dump == "types") { fputs(s->dump_types().c_str(), stdout); return 0; }
  if (dump == "path") { fputs(s->dump_paths().c_str(), stdout); return 0; }
  Template t; string err;
  const char *rb = nullptr, *re = nullptr; for (auto& x : kTargets) if (target == x.name) { rb = x.begin; re = x.end; }
  if (!rb) { bool known = target == "android-arm64" || target == "android-x64"; fprintf(stderr, known ? "taroc: built without the Android runtimes; configure with -DTARO_NDK=/path/to/android-ndk\n" : "taroc: unknown target %s\n", target.c_str()); return 2; }
  if (!elf_read({rb, (size_t)(re - rb)}, &t, &err)) { fprintf(stderr, "taroc: bad runtime: %s\n", err.c_str()); return 3; }
  auto sym = [&](const string& n) -> u64 { auto it = t.syms.find(n); return it == t.syms.end() ? 0 : it->second; };
  IrProgram ir; if (!lower(*s, &ir, sym, d)) return fail(d);
  if (dump == "ir") { fputs(ir_dump(ir).c_str(), stdout); return 0; }
  CodeOut code; if (!(t.cpu == Cpu::A64 ? generate_a64 : generate)(ir, sym, &code, d)) return fail(d);
  for (auto& f : ir.data.code_fixups) ir.data.put64(DATA_BASE + f.off, code.fn_addr[f.fn]);
  ir.data.put64(DATA_BASE, ir.header);
  if (dump == "asm") { fwrite(code.code.data(), 1, code.code.size(), stdout); return 0; }
  string bin; if (!elf_link(t, code.code, ir.data.bytes, &bin, &err)) { fprintf(stderr, "taroc: %s\n", err.c_str()); return 3; }
  if (out.empty()) return usage();
  remove(out.c_str());
  if (!write_file(out, bin) || chmod(out.c_str(), 0755)) { fprintf(stderr, "taroc: cannot write %s\n", out.c_str()); return 3; }
  return 0;
}

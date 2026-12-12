// Shared by taroc and taroi: load, parse and check a project.
#pragma once
#include <cstdio>
#include "lang/sema.h"
namespace taro {
inline bool front_end(const string& path, Project& p, std::unique_ptr<Sema>& s, Diags& d) {
  if (!project_load(path, &p, d)) return false;
  s = std::make_unique<Sema>(p, d); return s->run() && d.ok();
}
inline char type_code(Type* t) { t = resolve(t); switch (t->k) { case TK::Int: return 'i'; case TK::Float: return 'f'; case TK::Bool: return 'b'; case TK::Str: return 's'; default: return '?'; } }
inline std::map<string, string> msg_sigs(Sema& s) { std::map<string, string> o; for (auto& m : s.msgs) if (!m.handlers.empty() || m.engine) { string c; for (auto* p : m.sig.params) c += type_code(p); o[m.name] = c; } return o; }
}

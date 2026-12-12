#include "ir/ir.h"
#include <cstring>
#include <set>
namespace taro {
const RtInfo kRt[RT_COUNT] = {
#define RT(n, s, f) {#n, s, f},
#include "rt/api.def"
#undef RT
};
u64 Data::alloc(size_t n, size_t al) { while (bytes.size() % al) bytes += '\0'; u64 a = DATA_BASE + bytes.size(); bytes.append(n, '\0'); return a; }
void Data::put64(u64 a, u64 v) { memcpy(&bytes[a - DATA_BASE], &v, 8); }
u64 Data::get64(u64 a) const { u64 v; memcpy(&v, &bytes[a - DATA_BASE], 8); return v; }
u64 Data::str(const string& s) {
  auto it = strs.find(s); if (it != strs.end()) return it->second;
  u64 a = alloc(offsetof(HStr, s) + s.size() + 1); HStr h{{HK_STR, HK_STATIC}, s.size(), utf8_count(s), {}};
  memcpy(&bytes[a - DATA_BASE], &h, offsetof(HStr, s)); memcpy(&bytes[a - DATA_BASE + offsetof(HStr, s)], s.data(), s.size());
  return strs[s] = a;
}
u64 Data::cstr(const string& s) { auto it = cstrs.find(s); if (it != cstrs.end()) return it->second; u64 a = alloc(s.size() + 1, 1); memcpy(&bytes[a - DATA_BASE], s.data(), s.size()); return cstrs[s] = a; }
u64 Data::blob(const string& s) { u64 a = alloc(s.size() + 8, 16); memcpy(&bytes[a - DATA_BASE], s.data(), s.size()); return a; }

static const char* kOps[] = {"mov","add","sub","mul","neg","and","or","xor","inv","fadd","fsub","fmul","fneg","i2f","cmp","fcmp","br","jmp","ret","rt","call","callv","callmsg","calldirect","loadvar","storevar","getfield","setfield","tupget","tupset","trypush","trypop","landing","setpos","dead"};
static const char* kCC[] = {"eq", "ne", "lt", "le", "gt", "ge"};
static string opn(const Opnd& o) { if (o.k == Opnd::V) return "v" + std::to_string(o.v); if (o.kind == 'f') return float_repr(o.f); if (o.kind == 'r') return o.imm ? "&" + std::to_string(o.imm - (i64)DATA_BASE) : "null"; return std::to_string(o.imm); }
static string ins_text(const Ins& i) {
  string s; if (i.dst >= 0) s += "v" + std::to_string(i.dst) + " = ";
  s += kOps[(int)i.op];
  if (i.op == Op::Cmp || i.op == Op::FCmp) s += string(".") + kCC[(int)i.cc];
  if (i.op == Op::Rt) s += string(" ") + kRt[i.n].name;
  else if (i.op == Op::Call || i.op == Op::CallDirect) s += " fn" + std::to_string(i.n);
  else if (i.op != Op::Br && i.op != Op::Jmp && (i.n || i.op == Op::SetPos || i.op == Op::GetField || i.op == Op::TupGet || i.op == Op::TryPush)) s += " #" + std::to_string(i.n);
  for (auto& a : i.a) s += " " + opn(a);
  if (i.b1 >= 0) s += " b" + std::to_string(i.b1);
  if (i.b2 >= 0) s += " b" + std::to_string(i.b2);
  return s;
}
string ir_dump(const IrProgram& p) {
  string o;
  for (auto& f : p.fns) {
    o += "fn" + std::to_string(f.id) + " " + f.name + " params " + std::to_string(f.nparams) + " regs " + string(f.kinds.begin(), f.kinds.end()) + "\n";
    for (size_t b = 0; b < f.blocks.size(); b++) { if (f.blocks[b].ins.empty()) continue; o += " b" + std::to_string(b) + ":\n"; for (auto& i : f.blocks[b].ins) o += "   " + ins_text(i) + "\n"; }
  }
  return o;
}
string ir_verify(const IrFn& f) {
  auto bad = [&](size_t b, size_t k, const string& m) { return f.name + " b" + std::to_string(b) + ":" + std::to_string(k) + " '" + ins_text(f.blocks[b].ins[k]) + "': " + m; };
  int nv = (int)f.kinds.size(), nb = (int)f.blocks.size();
  for (char c : f.kinds) if (!strchr("ifr", c)) return f.name + ": bad register kind";
  if (f.blocks.empty()) return f.name + ": no blocks";
  // reachable blocks
  vector<char> reach(nb); vector<int> todo{0}; reach[0] = 1;
  auto go = [&](int t) { if (t >= 0 && t < nb && !reach[t]) { reach[t] = 1; todo.push_back(t); } };
  for (size_t q = 0; q < todo.size(); q++) for (auto& i : f.blocks[todo[q]].ins) { if (i.b1 >= nb || i.b2 >= nb) return f.name + ": branch to a missing block"; go(i.b1); go(i.b2); }
  for (int b = 0; b < nb; b++) {
    auto& L = f.blocks[b].ins;
    if (!reach[b]) continue;
    if (L.empty()) return f.name + " b" + std::to_string(b) + ": empty block";
    for (size_t k = 0; k < L.size(); k++) {
      const Ins& i = L[k]; bool last = k + 1 == L.size();
      bool term = i.op == Op::Br || i.op == Op::Jmp || i.op == Op::Ret || i.op == Op::Dead || (i.op == Op::Rt && strchr(kRt[i.n].flags, 'n'));
      if (term != last) return bad(b, k, last ? "block does not end with a terminator" : "terminator in the middle of a block");
      if (i.dst >= nv) return bad(b, k, "destination out of range");
      auto kd = [&](const Opnd& o) { return o.k == Opnd::V ? (o.v >= 0 && o.v < nv ? f.kinds[o.v] : '?') : o.kind; };
      for (auto& o : i.a) { if (o.k == Opnd::None) return bad(b, k, "missing operand"); if (kd(o) == '?') return bad(b, k, "operand out of range"); }
      char dk = i.dst >= 0 ? f.kinds[i.dst] : 0;
      auto need = [&](size_t n, char d, const char* ks) { if (i.a.size() != n) return string("wrong operand count"); if (d && dk != d) return string("destination must be ") + d; if (!d && i.dst >= 0) return string("no destination expected"); for (size_t j = 0; j < n; j++) if (ks[j] != '*' && kd(i.a[j]) != ks[j]) return string("operand ") + std::to_string(j) + " must be " + ks[j]; return string(); };
      string e;
      switch (i.op) {
        case Op::Mov: e = i.a.size() != 1 || i.dst < 0 ? "bad mov" : kd(i.a[0]) != dk ? "kind mismatch" : ""; break;
        case Op::Add: case Op::Sub: case Op::Mul: case Op::And: case Op::Or: case Op::Xor: e = need(2, 'i', "ii"); break;
        case Op::Neg: case Op::Inv: e = need(1, 'i', "i"); break;
        case Op::FAdd: case Op::FSub: case Op::FMul: e = need(2, 'f', "ff"); break;
        case Op::FNeg: e = need(1, 'f', "f"); break;
        case Op::I2F: e = need(1, 'f', "i"); break;
        case Op::Cmp: e = i.a.size() != 2 || dk != 'i' ? "bad cmp" : kd(i.a[0]) != kd(i.a[1]) || kd(i.a[0]) == 'f' ? "operand kinds" : ""; break;
        case Op::FCmp: e = need(2, 'i', "ff"); break;
        case Op::Br: e = need(1, 0, "i"); if (e.empty() && (i.b1 < 0 || i.b2 < 0)) e = "two targets needed"; break;
        case Op::Jmp: if (i.b1 < 0) e = "target needed"; break;
        case Op::Ret: e = i.a.size() > 1 ? "too many operands" : ""; break;
        case Op::Rt: {
          const char* s = kRt[i.n].sig; char rk = s[0]; const char* as = s + 2;
          if (strlen(as) != i.a.size()) { e = "wrong operand count"; break; }
          if (rk == 'v' && i.dst >= 0) e = "helper returns nothing";
          else if (rk != 'v' && rk != 'x' && i.dst >= 0 && dk != rk) e = "result kind";
          for (size_t j = 0; j < i.a.size() && e.empty(); j++) if (as[j] != 'x' && kd(i.a[j]) != as[j]) e = "operand " + std::to_string(j) + " must be " + as[j];
          break;
        }
        case Op::GetField: case Op::TupGet: if (i.a.size() != 1 || kd(i.a[0]) != 'r' || i.dst < 0) e = "bad access"; break;
        case Op::SetField: case Op::TupSet: if (i.a.size() != 2 || kd(i.a[0]) != 'r') e = "bad access"; break;
        case Op::CallV: if (i.a.empty() || kd(i.a[0]) != 'r') e = "receiver must be r"; break;
        case Op::TryPush: if (i.b1 < 0 || i.n >= f.ntry) e = "bad try"; break;
        case Op::Landing: if (dk != 'r') e = "landing needs r"; else if (k != 0) e = "landing must come first"; break;
        default: break;
      }
      if (!e.empty()) return bad(b, k, e);
    }
  }
  // every register is written before it is read, on every path
  vector<vector<char>> in(nb); vector<char> have(nb); vector<char> start(nv); if (f.ctx >= 0) start[f.ctx] = 1;
  for (int p : f.params) { if (p < 0 || p >= nv) return f.name + ": bad parameter"; start[p] = 1; }
  in[0] = start; have[0] = 1; vector<int> wl{0};
  auto flow = [&](int t, const vector<char>& d) { if (!have[t]) { have[t] = 1; in[t] = d; wl.push_back(t); return; } bool ch = false; for (int v = 0; v < nv; v++) if (in[t][v] && !d[v]) { in[t][v] = 0; ch = true; } if (ch) wl.push_back(t); };
  while (!wl.empty()) {
    int b = wl.back(); wl.pop_back(); vector<char> d = in[b];
    for (auto& i : f.blocks[b].ins) {
      if (i.dst >= 0) { if (i.op != Op::TryPush) d[i.dst] = 1; }
      if (i.b1 >= 0) flow(i.b1, i.op == Op::TryPush ? d : d);
      if (i.b2 >= 0) flow(i.b2, d);
    }
  }
  for (int b = 0; b < nb; b++) if (have[b]) {
    vector<char> d = in[b];
    for (size_t k = 0; k < f.blocks[b].ins.size(); k++) { auto& i = f.blocks[b].ins[k]; for (auto& o : i.a) if (o.k == Opnd::V && !d[o.v] && !TARO_FAULT("ir.no_definite_check")) return bad(b, k, "v" + std::to_string(o.v) + " may be read before it is written"); if (i.dst >= 0) d[i.dst] = 1; }
  }
  return "";
}
}  // namespace taro

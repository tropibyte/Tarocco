// Unit-test framework: self-registering tests, each naming the feature IDs it covers.
#pragma once
#include <cstdio>
#include <functional>
#include <string>
#include <vector>
#include "base/base.h"
namespace tarotest {
struct Test { const char* name; const char* feats; void (*fn)(); };
std::vector<Test>& all();
struct Reg { Reg(const char* n, const char* f, void (*fn)()) { all().push_back({n, f, fn}); } };
void fail(const char* file, int line, const std::string& msg);
std::string show(const std::string& s); std::string show(const char* s); std::string show(double v);
template <class T> std::string show(const T& v) { if constexpr (std::is_same_v<T, bool>) return v ? "true" : "false"; else if constexpr (std::is_enum_v<T>) return std::to_string((long long)v); else return std::to_string(v); }
template <class A, class B> void eq(const char* f, int l, const char* ea, const A& a, const B& b) { if (!(a == b)) fail(f, l, std::string(ea) + " is " + show(a) + ", expected " + show(b)); }
}  // namespace tarotest
#define TEST(name, feats) static void t_##name(); static tarotest::Reg r_##name(#name, feats, t_##name); static void t_##name()
#define CHECK(c) do { if (!(c)) tarotest::fail(__FILE__, __LINE__, #c); } while (0)
#define EQ(a, b) tarotest::eq(__FILE__, __LINE__, #a, a, b)

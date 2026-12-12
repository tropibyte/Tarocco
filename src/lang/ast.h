// Tokens, syntax tree and parser for the typed Python subset. Positions: line 1-based, col 0-based (UTF-8 bytes) inside the script.
#pragma once
#include <memory>
#include "base/base.h"
#include "stack/stack.h"
namespace taro {
enum class T : u8 { Name, Number, String, FString, Op, Newline, Indent, Dedent, End };
struct Token { T t; string s; int line, col; size_t off, end; };     // s: exact source text
bool lex(const string& src, const Script& sc, vector<Token>* out, Diags& d, bool in_expr = false, int line0 = 1, int col0 = 0);
string dump_tokens(const vector<Token>& t);

enum class EK : u8 { None_, Bool, Int, Float, Str, Name, BinOp, UnaryOp, BoolOp, Compare, Call, Attribute, Subscript, Slice, IfExp, List, Tuple, Dict, ListComp, DictComp, JoinedStr, Formatted };
struct Expr;
struct Keyword { string name; Expr* value; int line, col; };
struct Comp { Expr* target; Expr* iter; vector<Expr*> ifs; };
struct Expr {
  EK k; int id; int line, col;
  string s;                  // name, attribute, string value, operator; Formatted: conversion ("", "r", "s")
  i64 i = 0; double f = 0;   // constants; Bool uses i; Int: big=true means 2**63 (only legal under unary minus)
  bool big = false;
  vector<Expr*> a;           // children. Call: a[0] = callee, rest args. Dict: k,v,k,v. Slice: lo,hi,step (may be null). IfExp: test, body, orelse
  vector<string> ops;        // Compare
  vector<Keyword> kw;        // Call
  vector<Comp> comps;        // ListComp a[0]=elt; DictComp a[0]=key a[1]=value
  string spec; bool has_spec = false;   // Formatted
};
enum class SK : u8 { Expr, Assign, AugAssign, AnnAssign, If, While, For, Break, Continue, Return, Pass, Global, FunctionDef, ClassDef, Try, Raise, Assert, Delete, Import };
struct Stmt;
struct Param { string name; Expr* ann; Expr* def; int line, col; };
struct Except { Expr* type; string name; vector<Stmt*> body; int line, col; int nline = 0, ncol = 0; };
struct Stmt {
  SK k; int id; int line, col;
  string name;               // def/class name, AugAssign operator, Import module
  int nline = 0, ncol = 0; vector<std::pair<int, int>> npos;   // where the name stands; Global: one per name
  vector<Expr*> targets;     // Assign, Delete; ClassDef bases
  Expr* target = nullptr; Expr* value = nullptr; Expr* ann = nullptr;   // If/While/Assert test, For iter, Return, Raise: value. FunctionDef returns: ann. Assert message: ann
  vector<Stmt*> body, orelse, finally; vector<Except> handlers; vector<Param> params; vector<string> names;
};
struct Module {
  const Script* script = nullptr; vector<Stmt*> body;
  vector<std::unique_ptr<Expr>> exprs; vector<std::unique_ptr<Stmt>> stmts;
  Pos pos(int line, int col) const;
};
struct AstIds { int expr = 0, stmt = 0; };    // ids are unique across the whole project
bool parse(const Script& sc, AstIds& ids, Module* m, Diags& d);
string dump_ast(const Module& m);
Expr* parse_type_text(const string& text, const Script& sc, int line, int col, AstIds& ids, Module& m, Diags& d);   // string annotation
Pos script_pos(const Script& s, int line, int col);
}  // namespace taro

// XML subset: UTF-8, elements, attributes, text, CDATA, comments, character references.
// No DTD, no entities beyond the five predefined, no namespaces, no processing instructions.
#pragma once
#include "base/base.h"
namespace taro {
struct XAttr { string name, value; Pos pos; };
struct XSeg { size_t off; int line, col; };     // text offset -> source position (runs until next segment)
struct XNode {
  string name; Pos pos;
  vector<XAttr> attrs;
  vector<XNode> kids;                           // element children
  string text;                                  // all character data directly inside, concatenated
  vector<XSeg> segs;
  // Order of children relative to text, for canonical output: text split points. mixed[i] = offset in text before kid i.
  vector<size_t> at;
  const XAttr* attr(string_view n) const { for (auto& a : attrs) if (a.name == n) return &a; return nullptr; }
  Pos text_pos(size_t off) const;               // source position of text byte
};
struct XLimits { size_t bytes = 64u << 20; int depth = 64; int attrs = 64; size_t nodes = 2000000; };
bool xml_parse(string_view src, const string& file, XNode* root, Diags& d, XLimits lim = {});
string xml_c14n(const XNode& n);                // canonical XML 1.0 (attributes sorted), for conformance tests

// Canonical writer used for stacks, state dumps and results: fixed indentation, given attribute order.
struct XWriter {
  string out;
  void open(const string& name);
  void attr(const string& name, const string& value);
  void attr(const string& name, i64 v);
  void text(const string& value);               // element holds text only
  void close();
 private:
  vector<string> st; bool tag_open = false, had_text = false;
  void seal();
};
string xml_escape_text(string_view s);
string xml_escape_attr(string_view s);
bool xml_char_ok(u32 cp);
// Reversible escaping for characters XML 1.0 cannot hold: \\ and \u{hex}.
string taro_escape(string_view s);
bool taro_unescape(string_view s, string* out);
}  // namespace taro

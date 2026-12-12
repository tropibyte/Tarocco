#include "xml/xml.h"
#include <algorithm>
namespace taro {
Pos XNode::text_pos(size_t off) const {
  Pos p{pos.file, pos.line, pos.col};
  const XSeg* best = nullptr;
  for (auto& s : segs) if (s.off <= off) best = &s;
  if (!best) return p;
  p.line = best->line; p.col = best->col;
  for (size_t i = best->off; i < off && i < text.size(); i++) { if (text[i] == '\n') { p.line++; p.col = 1; } else p.col++; }
  return p;
}
bool xml_char_ok(u32 c) { return c == 9 || c == 10 || c == 13 || (c >= 0x20 && c <= 0xD7FF) || (c >= 0xE000 && c <= 0xFFFD) || (c >= 0x10000 && c <= 0x10FFFF); }

namespace {
bool name_start(u32 c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || (c >= 0xC0 && c <= 0xD6) || (c >= 0xD8 && c <= 0xF6) || (c >= 0xF8 && c <= 0x2FF) ||
         (c >= 0x370 && c <= 0x37D) || (c >= 0x37F && c <= 0x1FFF) || (c >= 0x200C && c <= 0x200D) || (c >= 0x2070 && c <= 0x218F) || (c >= 0x2C00 && c <= 0x2FEF) ||
         (c >= 0x3001 && c <= 0xD7FF) || (c >= 0xF900 && c <= 0xFDCF) || (c >= 0xFDF0 && c <= 0xFFFD) || (c >= 0x10000 && c <= 0xEFFFF);
}
bool name_char(u32 c) { return name_start(c) || c == '-' || c == '.' || (c >= '0' && c <= '9') || c == 0xB7 || (c >= 0x300 && c <= 0x36F) || (c >= 0x203F && c <= 0x2040); }

struct P {
  string s; string file; Diags& d; XLimits lim; size_t i = 0; int line = 1, col = 1; size_t nodes = 0; bool bad = false;
  P(Diags& dd) : d(dd) {}
  Pos pos() const { return {file, line, col}; }
  bool fail(const string& code, const string& m) { if (!bad) d.error(pos(), code, m); bad = true; return false; }
  bool fail(const Pos& p, const string& code, const string& m) { if (!bad) d.error(p, code, m); bad = true; return false; }
  bool end() const { return i >= s.size(); }
  char c() const { return i < s.size() ? s[i] : 0; }
  bool at(const char* t) const { return s.compare(i, strlen_(t), t) == 0; }
  static size_t strlen_(const char* t) { size_t n = 0; while (t[n]) n++; return n; }
  void adv(size_t n = 1) { while (n-- && i < s.size()) { if (s[i] == '\n') { line++; col = 1; } else col++; i++; } }
  static bool ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
  bool skip_ws() { bool any = false; while (!end() && ws(c())) { adv(); any = true; } return any; }
  bool name(string& out) {
    out.clear();
    while (!end()) {
      int n; u32 cp = utf8_decode(s.data() + i, &n);
      if (cp == ':') return fail("X010", "':' in names (namespaces) is not supported");
      if (!(out.empty() ? name_start(cp) : name_char(cp))) break;
      out.append(s, i, n); adv(n);
    }
    return out.empty() ? fail("X011", "expected a name") : true;
  }
  // At '&'. Appends the referenced character.
  bool reference(string& out) {
    Pos p0 = pos(); size_t e = s.find(';', i); 
    if (e == string::npos || e - i > 12) return fail("X020", "'&' must start a reference such as &amp; (write &amp; for a plain '&')");
    string r = s.substr(i + 1, e - i - 1);
    if (r == "lt") out += '<'; else if (r == "gt") out += '>'; else if (r == "amp") out += '&'; else if (r == "quot") out += '"'; else if (r == "apos") out += '\'';
    else if (r.size() > 1 && r[0] == '#') {
      bool hex = r[1] == 'x'; u32 v = 0; size_t k = hex ? 2 : 1; if (k >= r.size()) return fail(p0, "X021", "bad character reference");
      for (; k < r.size(); k++) {
        char h = r[k]; int dgt = h >= '0' && h <= '9' ? h - '0' : hex && h >= 'a' && h <= 'f' ? h - 'a' + 10 : hex && h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
        if (dgt < 0) return fail(p0, "X021", "bad character reference");
        v = v * (hex ? 16 : 10) + dgt; if (v > 0x10FFFF) return fail(p0, "X021", "character reference out of range");
      }
      if (!xml_char_ok(v)) return fail(p0, "X022", "character U+" + hexs(v) + " is not allowed in XML 1.0, even as a reference");
      utf8_append(out, v);
    } else return fail(p0, "X023", "unknown entity '&" + r + ";' (only lt gt amp quot apos exist)");
    adv(e + 1 - i); return true;
  }
  static string hexs(u32 v) { string o; do { o.insert(o.begin(), "0123456789ABCDEF"[v & 15]); v >>= 4; } while (v); while (o.size() < 4) o.insert(o.begin(), '0'); return o; }
  bool comment() {   // at "<!--"
    Pos p0 = pos(); adv(4);
    for (;;) {
      if (end()) return fail(p0, "X030", "comment is never closed");
      if (at("--")) { if (at("-->")) { adv(3); return true; } return fail("X031", "'--' is not allowed inside a comment"); }
      adv();
    }
  }
  bool misc() { for (;;) { skip_ws(); if (at("<!--")) { if (!comment()) return false; } else return true; } }
  bool reject_markup() {
    if (at("<!DOCTYPE")) return fail("X040", "DOCTYPE is not supported");
    if (at("<?")) return fail("X041", "processing instructions are not supported");
    return true;
  }
  bool element(XNode& n, int depth) {
    if (depth > lim.depth) return fail("X050", "elements are nested more than " + std::to_string(lim.depth) + " deep");
    if (++nodes > lim.nodes) return fail("X051", "too many elements");
    n.pos = pos(); adv();
    if (!name(n.name)) return false;
    for (;;) {
      bool sp = skip_ws();
      if (at("/>")) { adv(2); return true; }
      if (c() == '>') { adv(); break; }
      if (end()) return fail(n.pos, "X052", "start tag <" + n.name + "> is never closed");
      if (!sp) return fail("X053", "expected a space, '>' or '/>'");
      XAttr a; a.pos = pos();
      if (!name(a.name)) return false;
      skip_ws(); if (c() != '=') return fail("X054", "expected '=' after attribute '" + a.name + "'");
      adv(); skip_ws();
      char q = c(); if (q != '"' && q != '\'') return fail("X055", "attribute values must be quoted");
      adv();
      for (;;) {
        if (end()) return fail(a.pos, "X056", "attribute value is never closed");
        char ch = c();
        if (ch == q) { adv(); break; }
        if (ch == '<') return fail("X057", "'<' is not allowed in an attribute value (write &lt;)");
        if (ch == '&') { if (!reference(a.value)) return false; continue; }
        a.value += (ch == '\n' || ch == '\t' || ch == '\r') && !TARO_FAULT("xml.attr_newline") ? ' ' : ch; adv();
      }
      if (n.attr(a.name) && !TARO_FAULT("xml.duplicate_attr")) return fail(a.pos, "X058", "attribute '" + a.name + "' appears twice");
      if ((int)n.attrs.size() >= lim.attrs) return fail(a.pos, "X059", "too many attributes");
      n.attrs.push_back(a);
    }
    bool need_seg = true, after_cdata = false;
    auto put = [&](int l, int co, string_view t) {
      if (need_seg && !(TARO_FAULT("xml.positions") && !n.segs.empty())) { n.segs.push_back({n.text.size(), l, co}); need_seg = false; }
      n.text.append(t);
    };
    for (;;) {
      if (end()) return fail(n.pos, "X060", "<" + n.name + "> is never closed");
      if (at("</")) {
        Pos p0 = pos(); adv(2); string e; if (!name(e)) return false;
        if (e != n.name && !TARO_FAULT("xml.any_end_tag")) return fail(p0, "X061", "</" + e + "> does not match <" + n.name + "> at line " + std::to_string(n.pos.line));
        skip_ws(); if (c() != '>') return fail("X062", "expected '>'"); adv(); return true;
      }
      if (at("<!--")) { if (!comment()) return false; need_seg = true; continue; }
      if (at("<![CDATA[")) {
        Pos p0 = pos(); adv(9); size_t e = s.find("]]>", i);
        if (e == string::npos) return fail(p0, "X063", "CDATA section is never closed");
        need_seg = true;
        if (e > i) put(line, col, string_view(s).substr(i, e - i));
        adv(e + 3 - i); need_seg = true; after_cdata = true; continue;
      }
      if (c() == '<') {
        if (!reject_markup()) return false;
        if (at("<!")) return fail("X042", "unexpected markup declaration");
        n.at.push_back(n.text.size()); n.kids.emplace_back(); XNode k;
        if (!element(k, depth + 1)) return false;
        n.kids.back() = std::move(k); need_seg = true; after_cdata = false; continue;
      }
      if (at("]]>"))
        return fail("X064", after_cdata ? "']]>' here: an earlier ']]>' (as in a[b[0]]>1) already ended the CDATA section; write a[b[0]] > 1 with a space, or use src="
                                        : "']]>' is not allowed in text");
      if (c() == '&') { int l = line, co = col; string r; if (!reference(r)) return false; need_seg = true; put(l, co, r); need_seg = true; continue; }
      size_t e = i; while (e < s.size() && s[e] != '<' && s[e] != '&' && !(s[e] == ']' && s.compare(e, 3, "]]>") == 0)) e++;
      put(line, col, string_view(s).substr(i, e - i)); adv(e - i);
    }
  }
};
}  // namespace

bool xml_parse(string_view src, const string& file, XNode* root, Diags& d, XLimits lim) {
  P p(d); p.file = file; p.lim = lim;
  if (src.size() > lim.bytes) { d.error({file, 1, 1}, "X001", "file is too large"); return false; }
  if (src.substr(0, 3) == "\xEF\xBB\xBF") src.remove_prefix(3);
  size_t bad;
  if (!utf8_valid(src, &bad)) {
    int l = 1, c = 1; for (size_t k = 0; k < bad; k++) { if (src[k] == '\n') { l++; c = 1; } else c++; }
    d.error({file, l, c}, "X002", "not valid UTF-8"); return false;
  }
  p.s.reserve(src.size());
  for (size_t k = 0; k < src.size(); k++) {       // line endings
    if (src[k] == '\r') { p.s += '\n'; if (k + 1 < src.size() && src[k+1] == '\n') k++; }
    else p.s += src[k];
  }
  { int l = 1, c = 1;
    for (size_t k = 0; k < p.s.size();) {
      int n; u32 cp = utf8_decode(p.s.data() + k, &n);
      if (!xml_char_ok(cp)) { d.error({file, l, c}, "X003", "character U+" + P::hexs(cp) + " is not allowed in XML 1.0"); return false; }
      if (cp == '\n') { l++; c = 1; } else c += n;
      k += n;
    } }
  if (p.at("<?xml") && p.s.size() > 5 && P::ws(p.s[5])) {
    size_t e = p.s.find("?>"); if (e == string::npos) return p.fail("X004", "XML declaration is never closed");
    string decl = p.s.substr(5, e - 5);
    // version="1.0" [encoding="UTF-8"] [standalone="yes|no"], strictly in that order
    size_t k = 0; auto sp = [&] { bool a = false; while (k < decl.size() && P::ws(decl[k])) { k++; a = true; } return a; };
    auto kv = [&](const char* nm, string& v) -> bool {
      size_t k0 = k; if (!sp()) { k = k0; return false; }
      size_t n = P::strlen_(nm); if (decl.compare(k, n, nm) != 0) { k = k0; return false; }
      k += n; sp(); if (k >= decl.size() || decl[k] != '=') { k = k0; return false; }
      k++; sp(); if (k >= decl.size() || (decl[k] != '"' && decl[k] != '\'')) { k = k0; return false; }
      char q = decl[k++]; size_t z = decl.find(q, k); if (z == string::npos) { k = k0; return false; }
      v = decl.substr(k, z - k); k = z + 1; return true;
    };
    string v, enc, sa; bool ok = kv("version", v) && v == "1.0";
    if (ok && kv("encoding", enc)) { for (char& ch : enc) if (ch >= 'a' && ch <= 'z') ch -= 32; if (enc != "UTF-8") return p.fail("X005", "only UTF-8 is supported"); }
    if (ok && kv("standalone", sa)) ok = sa == "yes" || sa == "no";
    sp(); if (!ok || k != decl.size()) return p.fail("X004", "bad XML declaration");
    p.adv(e + 2);
  }
  if (!p.misc()) return false;
  if (!p.reject_markup()) return false;
  if (p.end() || p.c() != '<') return p.fail("X006", "expected a root element");
  if (!p.element(*root, 1)) return false;
  if (!p.misc()) return false;
  if (!p.reject_markup()) return false;
  if (!p.end()) return p.fail("X007", "content after the root element");
  return true;
}

string xml_escape_text(string_view s) {
  string o; for (char c : s) { if (c == '&') o += "&amp;"; else if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '\r') o += "&#xD;"; else o += c; } return o;
}
string xml_escape_attr(string_view s) {
  string o; for (char c : s) { if (c == '&') o += "&amp;"; else if (c == '<') o += "&lt;"; else if (c == '"') o += "&quot;"; else if (c == '\t') o += "&#x9;"; else if (c == '\n') o += "&#xA;"; else if (c == '\r') o += "&#xD;"; else o += c; } return o;
}
static void c14n(const XNode& n, string& o) {
  o += '<'; o += n.name;
  vector<const XAttr*> as; for (auto& a : n.attrs) as.push_back(&a);
  std::sort(as.begin(), as.end(), [](auto* a, auto* b) { return a->name < b->name; });
  for (auto* a : as) o += " " + a->name + "=\"" + xml_escape_attr(a->value) + "\"";
  o += '>';
  size_t k = 0;
  for (size_t i = 0; i < n.kids.size(); i++) { o += xml_escape_text(string_view(n.text).substr(k, n.at[i] - k)); k = n.at[i]; c14n(n.kids[i], o); }
  o += xml_escape_text(string_view(n.text).substr(k));
  o += "</" + n.name + ">";
}
string xml_c14n(const XNode& n) { string o; c14n(n, o); return o; }

void XWriter::seal() { if (tag_open) { out += '>'; tag_open = false; } }
void XWriter::open(const string& name) {
  if (tag_open) { out += ">\n"; tag_open = false; }
  out.append(st.size() * 2, ' '); out += '<'; out += name; st.push_back(name); tag_open = true; had_text = false;
}
void XWriter::attr(const string& n, const string& v) { out += ' '; out += n; out += "=\""; out += xml_escape_attr(v); out += '"'; }
void XWriter::attr(const string& n, i64 v) { attr(n, std::to_string(v)); }
void XWriter::text(const string& v) { if (v.empty()) return; seal(); out += xml_escape_text(v); had_text = true; }
void XWriter::close() {
  string n = st.back(); st.pop_back();
  if (tag_open) { out += "/>\n"; tag_open = false; }
  else { if (!had_text) out.append(st.size() * 2, ' '); out += "</" + n + ">\n"; }
  had_text = false;
}
string taro_escape(string_view s) {
  string o;
  for (size_t i = 0; i < s.size();) {
    int n; u32 c = utf8_decode(s.data() + i, &n);
    if (c == '\\') o += "\\\\";
    else if (!xml_char_ok(c) || c == '\r') { o += "\\u{"; const char* h = "0123456789abcdef"; string t; u32 v = c; do { t.insert(t.begin(), h[v & 15]); v >>= 4; } while (v); o += t + "}"; }
    else o.append(s.data() + i, n);
    i += n;
  }
  return o;
}
bool taro_unescape(string_view s, string* out) {
  out->clear();
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] != '\\') { *out += s[i]; continue; }
    if (i + 1 < s.size() && s[i+1] == '\\') { *out += '\\'; i++; continue; }
    if (i + 3 >= s.size() || s[i+1] != 'u' || s[i+2] != '{') return false;
    u32 v = 0; size_t k = i + 3; int nd = 0;
    for (; k < s.size() && s[k] != '}'; k++, nd++) { char h = s[k]; int g = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : -1; if (g < 0 || nd > 5) return false; v = v * 16 + g; }
    if (k >= s.size() || !nd || v > 0x10FFFF || (v >= 0xD800 && v < 0xE000)) return false;
    utf8_append(*out, v); i = k;
  }
  return true;
}
}  // namespace taro

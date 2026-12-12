#include "tarotest.h"
#include "base/num.h"
#include "xml/xml.h"
using namespace taro;
static string parse(const string& s, XNode* n = nullptr) { XNode t; Diags d; if (xml_parse(s, "t.xml", n ? n : &t, d)) return "ok"; return std::to_string(d.list[0].pos.line) + ":" + std::to_string(d.list[0].pos.col) + " " + d.list[0].code; }
TEST(xml_positions_of_errors, "XML-POS XML-REJECT") {
  struct { const char* s; const char* e; } t[] = {
    {"", "1:1 X006"}, {"<a>", "1:1 X060"}, {"<a></b>", "1:4 X061"}, {"<a x=1/>", "1:6 X055"}, {"<a x='1' x='2'/>", "1:10 X058"}, {"<a>&foo;</a>", "1:4 X023"}, {"<a>&#1;</a>", "1:4 X022"}, {"<a>&#xD800;</a>", "1:4 X022"}, {"<a>&#xZ;</a>", "1:4 X021"}, {"<a>& b</a>", "1:4 X020"},
    {"<a><!-- x -- y --></a>", "1:11 X031"}, {"<a><!-- x", "1:4 X030"}, {"<!DOCTYPE a><a/>", "1:1 X040"}, {"<a><?php x?></a>", "1:4 X041"}, {"<a>]]></a>", "1:4 X064"}, {"<a x='<'/>", "1:7 X057"}, {"<a x='1/>", "1:4 X056"}, {"<a x='1'y='2'/>", "1:9 X053"}, {"<a x/>", "1:5 X054"}, {"<a:b/>", "1:3 X010"}, {"<a/><b/>", "1:5 X007"}, {"<a/>x", "1:5 X007"}, {"x<a/>", "1:1 X006"},
    {"<a>\n\n  <b></a>", "3:6 X061"}, {"<a><![CDATA[x</a>", "1:4 X063"}, {"<a \n b='1'\n", "1:1 X052"}, {"<?xml version='1.1'?><a/>", "1:1 X004"}, {"<?xml version='1.0' encoding='latin1'?><a/>", "1:1 X005"}, {"<1a/>", "1:2 X011"}, {"<a>\x01</a>", "1:4 X003"}, {"<a>\xFF</a>", "1:4 X002"}, {"<a><!ELEMENT x></a>", "1:4 X042"}, {"<a></a", "1:7 X062"}};
  for (auto& x : t) EQ(parse(x.s), string(x.e));
}
TEST(xml_accepts, "XML-ELEM XML-ATTR XML-TEXT") { for (const char* s : {"<a/>", "<a></a>", "<?xml version=\"1.0\"?>\n<a/>", "<?xml version='1.0' encoding='utf-8' standalone='yes'?><a/>", "<!-- c --><a/><!-- d -->", "<a b = '1' c=\"2\" />", "<a>x<b/>y</a >", "<é_1.-·/>", "\xEF\xBB\xBF<a/>", "<a>></a>", "<a x='>'/>"}) EQ(parse(s), string("ok")); }
TEST(xml_text_and_references, "XML-TEXT XML-REF XML-CDATA") {
  XNode n; EQ(parse("<a>x &lt;&#65;&#x263A;&amp;<![CDATA[<raw> & ]] ]]>end</a>", &n), string("ok")); EQ(n.text, string("x <A\xE2\x98\xBA&<raw> & ]] end"));
  XNode m; parse("<a>1\r\n2\r3</a>", &m); EQ(m.text, string("1\n2\n3")); XNode k; parse("<a t='x\ny\tz&#10;w'/>", &k); EQ(k.attr("t")->value, string("x y z\nw")); CHECK(!k.attr("q"));
}
TEST(xml_text_positions, "XML-POS") { XNode n; parse("<a>\n <![CDATA[\n  if x:\n    y]]> &amp; z</a>", &n); Pos p = n.text_pos(n.text.find("if")); EQ(p.line, 3); EQ(p.col, 3); p = n.text_pos(n.text.find("y")); EQ(p.line, 4); EQ(p.col, 5); p = n.text_pos(n.text.find("&")); EQ(p.line, 4); EQ(p.col, 10); p = n.text_pos(n.text.find("z")); EQ(p.col, 16); }
TEST(xml_limits, "XML-LIMIT") { string deep; for (int i = 0; i < 64; i++) deep += "<a>"; string ok = deep; for (int i = 0; i < 64; i++) ok += "</a>"; EQ(parse(ok), string("ok")); EQ(parse("<a>" + ok + "</a>"), string("1:193 X050")); string at = "<a"; for (int i = 0; i < 65; i++) at += " x" + std::to_string(i) + "='1'"; CHECK(parse(at + "/>").find("X059") != string::npos); XNode n; Diags d; XLimits l; l.bytes = 10; CHECK(!xml_parse("<abcdefghijk/>", "t", &n, d, l)); EQ(d.list[0].code, string("X001")); Diags e; XNode m; XLimits q; q.nodes = 2; CHECK(!xml_parse("<a><b/><c/></a>", "t", &m, e, q)); EQ(e.list[0].code, string("X051")); }
TEST(xml_cdata_trap_hint, "XML-CDATA") { XNode n; Diags d; xml_parse("<s><![CDATA[\nif a[b[0]]>1:\n  pass\n]]></s>", "t", &n, d); EQ(d.list[0].code, string("X064")); CHECK(d.list[0].msg.find("a[b[0]] > 1") != string::npos); }
static void gen(Rng& r, XWriter& w, int depth) {
  static const char* names[] = {"a", "bb", "c-d", "e_f", "g.h"}; auto text = [&] { string s; int n = (int)r.below(12); for (int i = 0; i < n; i++) { static const u32 cs[] = {'a', '<', '>', '&', '"', '\'', '\n', '\t', '\r', ' ', ']', 0xE9, 0x2713, 0x1F600, 0xFFFD}; utf8_append(s, cs[r.below(15)]); } return s; };
  w.open(names[r.below(5)]); int n = (int)r.below(4); for (int i = 0; i < n; i++) w.attr("k" + std::to_string(i), text());
  if (depth < 4 && r.below(3)) { int k = (int)r.below(4); for (int i = 0; i < k; i++) gen(r, w, depth + 1); } else if (r.below(2)) w.text(text());
  w.close();
}
static void rewrite(const XNode& n, XWriter& w) { w.open(n.name); for (auto& a : n.attrs) w.attr(a.name, a.value); if (!n.kids.empty()) for (auto& k : n.kids) rewrite(k, w); else if (!n.text.empty()) w.text(n.text); w.close(); }
TEST(xml_writer_roundtrip_10000, "XML-C14N XML-WRITE") { Rng r; r.s = 7; for (int i = 0; i < 10000; i++) { XWriter w; gen(r, w, 0); XNode n; Diags d; if (!xml_parse(w.out, "g", &n, d)) { tarotest::fail(__FILE__, __LINE__, d.text() + w.out); return; } XWriter v; rewrite(n, v); if (v.out != w.out) { tarotest::fail(__FILE__, __LINE__, "not identical:\n" + w.out + v.out); return; } } }
TEST(escape_roundtrip, "XML-ESCAPE") { string all; for (u32 c = 0; c < 0x300; c++) utf8_append(all, c); all += "\\u{41}\\"; string e = taro_escape(all), b; CHECK(taro_unescape(e, &b)); CHECK(b == all); for (unsigned char c : e) CHECK(c >= 0x20 || c == '\t' || c == '\n'); for (const char* bad : {"\\", "\\x", "\\u{}", "\\u{110000}", "\\u{d800}", "\\u{12", "\\u{ABC}"}) CHECK(!taro_unescape(bad, &b)); }

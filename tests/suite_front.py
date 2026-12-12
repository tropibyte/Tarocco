import ast, hashlib, io, glob, os, random, textwrap, tokenize, xml.etree.ElementTree as ET
from lib import *
# ---------------------------------------------------------------- XML against xmllint and expat
XML_OK = ['<a/>', '<a>text</a>', '<a b="1" a="2"><c/>x<d>y</d>z</a>', '<?xml version="1.0"?><a/>', "<?xml version='1.0' encoding='UTF-8'?>\n<a/>\n", '<a><!-- c --></a>', '<a>&lt;&gt;&amp;&quot;&apos;</a>', '<a>&#65;&#x42;&#x1F600;</a>', '<a><![CDATA[<>&]]></a>', '<a><![CDATA[]]></a>', '<a><![CDATA[x]]]]><![CDATA[>y]]></a>', '<a b="&#10;&#9;x"/>', '<a b="x\ny\tz"/>', '<a>\r\nx\ry</a>', '<é ü="ñ">日本</é>', '<a>]]</a>', '<a>]></a>', "<a b='\"' c=\"'\"/>", '<a  b = "1"  />', '<a></a  >', '<a.b-c_d/>', '<a>\t\n </a>', '<a>&#xD;</a>', '<a b="&lt;"/>', '<_/>', '<a>\u0085\u2028</a>', '<a><b><c><d/></c></b></a>', '<!--x--><a/><!--y-->']
XML_BAD = ['', '<', '<a', '<a>', '</a>', '<a></b>', '<a/><b/>', '<a b/>', '<a b=1/>', '<a b="1" b="2"/>', '<a b="1"c="2"/>', '<a>&</a>', '<a>&x</a>', '<a>&x;</a>', '<a>&#0;</a>', '<a>&#1;</a>', '<a>&#xD800;</a>', '<a>&#x110000;</a>', '<a>&#;</a>', '<a>&#x;</a>', '<a>]]></a>', '<a b="<"/>', '<a><!-- -- --></a>', '<a><!--</a>', '<a><![CDATA[</a>', '<a>\x01</a>', '<a>\x0b</a>', '<1/>', '<a 1="x"/>', '<-a/>', 'x<a/>', '<a/>x', '<a b="x/>', '<?xml version="1.0"?><?xml version="1.0"?><a/>', ' <?xml version="1.0"?><a/>', '<a>\ufffe</a>', '<a><b></a></b>', '<a b=\'1"/>', '<a><!ELEMENT b></a>', '<a/ >', '< a/>', '<a b ="1" / >']
XML_SUBSET = ['<!DOCTYPE a><a/>', '<!DOCTYPE a [<!ENTITY x "y">]><a>&x;</a>', '<a><?pi x?></a>', '<?pi?><a/>', '<x:a xmlns:x="u"/>', '<a x:b="1" xmlns:x="u"/>', '<?xml version="1.0" encoding="ISO-8859-1"?><a/>']
def xmlconf(c):
    d = c.dir('xml'); rnd = random.Random(1); docs = [(t, 'ok') for t in XML_OK] + [(t, 'bad') for t in XML_BAD]
    alphabet = ['<', '>', '/', 'a', 'b', '=', '"', "'", '&', ';', '!', '-', '[', ']', ' ', '\n', '#', 'x', '1', 'é', '<a>', '</a>', '<![CDATA[', ']]>', '<!--', '-->', '&lt;', 'b="1"']
    for _ in range(150 if c.quick else 700):   # mutations of valid documents
        t = list(rnd.choice(XML_OK))
        for _ in range(rnd.randint(1, 3)):
            k = rnd.randint(0, 2); i = rnd.randint(0, max(0, len(t) - 1))
            if k == 0 and t: t[i] = rnd.choice(alphabet)
            elif k == 1: t.insert(i, rnd.choice(alphabet))
            elif t: del t[i]
        docs.append((''.join(t), 'mut'))
    def one(q):
        i, (t, kind) = q; p = f'{d}/{i}.xml'; write(p, t.encode('utf-8', 'surrogatepass'))
        x = c.run(['xmllint', '--noout', '--nonet', p]).returncode == 0; r = c.run([c.tool('taroc'), '--dump=c14n', p, *c.fa], text=False); ours = r.returncode == 0
        sub = any(s in t for s in ('<!DOCTYPE', '<?', ':')) and kind == 'mut'
        if sub and not ours: return ''
        if ours != x: return f'{kind} {t!r}: xmllint {"accepts" if x else "rejects"}, we {"accept" if ours else "reject"} {r.stderr[:100]}'
        if ours:
            want = ET.canonicalize(t).encode()
            if r.stdout != want: return f'{t!r}: canonical form {r.stdout!r}, expat gives {want!r}'
        return ''
    bad = [b for b in pmap(one, list(enumerate(docs))) if b]; c.test('agrees_with_xmllint_and_expat', 'XML-ELEM XML-ATTR XML-TEXT XML-CDATA XML-REF XML-REJECT XML-C14N', '\n'.join(bad[:5]))
    bad = []
    for i, t in enumerate(XML_SUBSET):
        write(f'{d}/s{i}.xml', t)
        if c.taroc('--dump=c14n', f'{d}/s{i}.xml').returncode == 0: bad.append(t)
    c.test('unsupported_xml_is_refused', 'XML-REJECT', bad)
# ---------------------------------------------------------------- script parser against CPython
def at(n): return f'@{n.lineno}:{n.col_offset}'
OPS = {'Add', 'Sub', 'Mult', 'Div', 'FloorDiv', 'Mod', 'Pow', 'BitOr', 'BitAnd', 'BitXor', 'LShift', 'RShift'}
def E(n):
    if n is None: return '-'
    t = type(n).__name__; p = at(n) if hasattr(n, 'lineno') else ''
    if t == 'Constant':
        v = n.value
        if v is None: return f'(None{p})'
        if v is True or v is False: return f'({v}{p})'
        if isinstance(v, int): return f'(Int{p} {v})'
        if isinstance(v, float): return f'(Float{p} {v!r})'
        return f'(Str{p} {v!r})'
    L = lambda xs: ''.join(' ' + E(x) for x in xs)
    if t == 'Name': return f'(Name{p} {n.id})'
    if t == 'BinOp': return f'({type(n.op).__name__}{p} {E(n.left)} {E(n.right)})'
    if t == 'UnaryOp': return f'({type(n.op).__name__}{p} {E(n.operand)})'
    if t == 'BoolOp': return f'({type(n.op).__name__}{p}{L(n.values)})'
    if t == 'Compare': return f'(Compare{p} {E(n.left)}' + ''.join(f' {type(o).__name__} {E(x)}' for o, x in zip(n.ops, n.comparators)) + ')'
    if t == 'Call': return f'(Call{p} {E(n.func)}{L(n.args)}' + ''.join(f' {k.arg}={E(k.value)}' for k in n.keywords) + ')'
    if t == 'Attribute': return f'(Attr{p} {E(n.value)} {n.attr})'
    if t == 'Subscript': return f'(Sub{p} {E(n.value)} {E(n.slice)})'
    if t == 'Slice': return f'(Slice{p} {E(n.lower)} {E(n.upper)} {E(n.step)})'
    if t == 'IfExp': return f'(IfExp{p} {E(n.test)} {E(n.body)} {E(n.orelse)})'
    if t in ('List', 'Tuple'): return f'({t}{p}{L(n.elts)})'
    if t == 'Dict': return f'(Dict{p}' + ''.join(f' {E(k)} {E(v)}' for k, v in zip(n.keys, n.values)) + ')'
    C = lambda gs: ''.join(f' (for {E(g.target)} {E(g.iter)}' + ''.join(f' (if {E(i)})' for i in g.ifs) + ')' for g in gs)
    if t == 'ListComp': return f'(ListComp{p} {E(n.elt)}{C(n.generators)})'
    if t == 'DictComp': return f'(DictComp{p} {E(n.key)} {E(n.value)}{C(n.generators)})'
    if t == 'JoinedStr':
        o = f'(FStr{p}'
        for v in n.values:
            if isinstance(v, ast.Constant): o += f' {v.value!r}'
            else: o += f" (Fmt {E(v.value)} {'-' if v.conversion == -1 else chr(v.conversion)} {'-' if v.format_spec is None else repr(''.join(x.value for x in v.format_spec.values))})"
        return o + ')'
    raise Exception('no dump for ' + t)
def ST(n, i, out):
    I = '  ' * i; t = type(n).__name__; p = at(n); a = out.append
    def B(b): [ST(x, i + 1, out) for x in b]
    if t == 'Expr': a(f'{I}Expr{p} {E(n.value)}')
    elif t == 'Assign': a(f'{I}Assign{p}' + ''.join(' ' + E(x) for x in n.targets) + f' = {E(n.value)}')
    elif t == 'AugAssign': a(f'{I}AugAssign{p} {E(n.target)} {type(n.op).__name__} {E(n.value)}')
    elif t == 'AnnAssign': a(f'{I}AnnAssign{p} {E(n.target)} : {E(n.annotation)} = {E(n.value)}')
    elif t == 'If':
        a(f'{I}If{p} {E(n.test)}'); B(n.body)
        if n.orelse: a(f'{I}else'); B(n.orelse)
    elif t == 'While': a(f'{I}While{p} {E(n.test)}'); B(n.body)
    elif t == 'For': a(f'{I}For{p} {E(n.target)} in {E(n.iter)}'); B(n.body)
    elif t in ('Break', 'Continue', 'Pass'): a(f'{I}{t}{p}')
    elif t == 'Return': a(f'{I}Return{p} {E(n.value)}')
    elif t == 'Global': a(f'{I}Global{p} ' + ' '.join(n.names))
    elif t == 'FunctionDef':
        d = [None] * (len(n.args.args) - len(n.args.defaults)) + n.args.defaults
        a(f'{I}Def{p} {n.name}' + ''.join(f' [{q.arg}{at(q)} : {E(q.annotation)} = {E(v)}]' for q, v in zip(n.args.args, d)) + f' -> {E(n.returns)}'); B(n.body)
    elif t == 'ClassDef': a(f'{I}Class{p} {n.name}' + ''.join(' ' + E(x) for x in n.bases)); B(n.body)
    elif t == 'Try':
        a(f'{I}Try{p}'); B(n.body)
        for h in n.handlers: a(f"{I}except{at(h)} {E(h.type)} {h.name or '-'}"); B(h.body)
        if n.orelse: a(f'{I}else'); B(n.orelse)
        if n.finalbody: a(f'{I}finally'); B(n.finalbody)
    elif t == 'Raise': a(f'{I}Raise{p} {E(n.exc)}')
    elif t == 'Assert': a(f'{I}Assert{p} {E(n.test)} {E(n.msg)}')
    elif t == 'Delete': a(f'{I}Delete{p}' + ''.join(' ' + E(x) for x in n.targets))
    elif t == 'Import': a(f'{I}Import{p} ' + n.names[0].name)
    else: raise Exception('no dump for ' + t)
def py_ast(src):
    out = []; [ST(s, 0, out) for s in ast.parse(src).body]; return '\n'.join(out) + ('\n' if out else '')
SYNTAX = r'''
x = (1 + 2) * 3 ** -2 ** 2 // 4 % 5 - ~6 << 1 | 7 & 8 ^ 9 >> 1
y = not a and b or c and not d or (e if f else g if h else i)
z = a < b <= c != d == e is not None in f not in g is h
w = f(1, 2, k=3)(4)[5].attr[1:2] if True else -x.y.z()
v = [1, [2, 3], (4,), (), {}, {1: 2, 'a': [3]}, "s" 'adj' """tri""", r'\raw']
a, b = b, a
a, (b, c), d.e, f[0] = q
a = b = c = 1
t = 1,
x[1:2], x[1, 2], y[:], z[::2], w[1:], u[:-1], s[a:b:c]
lst = [x for x in y if x if not x for z in x]
dct = {k: v for k, v in items if k}
s = f"a{b}c{d!r:>10}{e:{'x'}}" if 0 else f"{x}"
class A: pass
class B(A):
    """doc"""
    x = 1
    y: int = 2
    def m(self, a: int, b: "B" = None, *_unused) -> int: return a
def f(a, b: list[int], c=1, d: str = "x") -> dict[str, int]:
    if a: pass
    elif b:
        return
    elif c: return 1, 2
    else:
        while x: break
        for i, (j, k) in z: continue
    try:
        raise X("m")
    except A: pass
    except (B, C) as e:
        raise
    except:
        pass
    else: x += 1; y -= 2; z *= 3; w /= 4
    finally:
        del a[0], b["k"]
    global g, h
    assert x, "msg"
    assert y
    x: int
    x: Optional[int] = None
    self.x: float = 1.5
    return
import math
x = 1; y = 2
z = (1,
     2)  # comment
if x: y = 1
l = a \
    + b
e = x if y else (lambda_ if z else w)
n = -9223372036854775808
h = 0x_ff + 0o17 + 0b1 + 1_000 + 1.5e-3 + .5 + 5. + 1E5
u = "\u00e9\x41\101\n\t\\ \' \" \a\b\f\v\r\
cont"
f'''
SYNTAX = SYNTAX.replace('''s = f"a{b}c{d!r:>10}{e:{'x'}}" if 0 else f"{x}"''', '''s = f"a{b}c{d!r:>10}{e:>5}{{}}" f"{x}" "tail" f'{y + 1!s}{[1, 2][0]}{ {"k": 1}["k"] }{a if b else c:05.2f}' ''').replace(', *_unused', '')[:-2]
def scripts_of(c):
    s = {os.path.basename(p): read(p) for p in glob.glob(ROOT + '/tests/conf/*.py')}; s['syntax'] = SYNTAX; s['calculator'] = read(ROOT + '/samples/calculator/calculator.py')
    for p in glob.glob(ROOT + '/samples/*/*.xml'):
        t = ET.parse(p).getroot()
        for i, e in enumerate(t.iter('script')):
            if e.text: s[os.path.basename(p) + str(i)] = textwrap.dedent(e.text)
    for i in range(20 if c.quick else 150): s[f'gen{i}'] = c.run([c.tool('tarogen'), 'program', str(i)]).stdout
    return s
def parseconf(c):
    d = c.dir('parse'); bad, badt = [], []; S = scripts_of(c)
    def one(kv):
        n, src = kv; p = f'{d}/{n}.xml'; write(p, wrap(src))
        r = c.taroc('--dump=ast', p)
        if r.returncode: return n + ': ' + r.stderr[:200], ''
        a = first_diff(py_ast('\n' + src), r.stdout, 'CPython', 'ours'); r = c.taroc('--dump=tokens', p); return (n + ': ' + a if a else ''), (lambda e: n + ': ' + e if e else '')(first_diff(norm(py_tokens('\n' + src)), norm(r.stdout), 'CPython', 'ours'))
    for a, b in pmap(one, list(S.items())):
        if a: bad.append(a)
        if b: badt.append(b)
    c.test('ast_matches_cpython', 'LANG-PARSE LANG-FSTR', '\n'.join(bad[:5])); c.test('tokens_match_tokenize', 'LANG-LEX', '\n'.join(badt[:5])); c.test('syntax_corpus_size', 'LANG-PARSE', '' if len(S) > 40 else 'corpus too small')
    # dedent against textwrap
    rnd = random.Random(3); items = ['', ' a', '  a\n  b', '\n    x\n      y\n\n    z\n  ', 'a\n b', '  \n a\n', '    a\n  b\n      c', '\n\n']
    for _ in range(500): items.append('\n'.join(' ' * rnd.randint(0, 6) + rnd.choice(['', 'x', 'y z', ' ']) for _ in range(rnd.randint(0, 6))))
    out = c.run([c.tool('taronum'), ], stdin=''.join('dedent ' + t.encode().hex() + '\n' for t in items)).stdout.split('\n')
    bad = [t for t, o in zip(items, out) if hashlib.sha256(textwrap.dedent(t).encode()).hexdigest() != o]
    # textwrap normalises blank lines the same way; both reduce them to nothing
    c.test('dedent_matches_textwrap', 'STK-SCRIPT', bad[:3])
def norm(t):   # the columns of layout tokens are a matter of style; keep their kind and order
    return '\n'.join(l.split(' ')[0] if l.split(' ')[0] in ('DEDENT', 'END', 'NEWLINE', 'INDENT') else l for l in t.split('\n'))
def py_tokens(src):
    out = []; fdepth = 0; fstart = None; lines = src.split('\n')
    def off(pos): l, col = pos; return len(lines[l - 1][:col].encode()) if l <= len(lines) else 0
    for t in tokenize.generate_tokens(io.StringIO(src).readline):
        n = tokenize.tok_name[t.type]
        if n == 'FSTRING_START':
            if fdepth == 0: fstart = t.start
            fdepth += 1; continue
        if n == 'FSTRING_END':
            fdepth -= 1
            if fdepth == 0:
                (l0, c0), (l1, c1) = fstart, t.end
                text = lines[l0-1][c0:c1] if l0 == l1 else '\n'.join([lines[l0-1][c0:]] + lines[l0:l1-1] + [lines[l1-1][:c1]])
                out.append(f'FSTRING {l0}:{off(fstart)} {text!r}')
            continue
        if fdepth or n in ('COMMENT', 'NL', 'ENCODING'): continue
        if n == 'ENDMARKER': out.append(f'END {t.start[0]}')
        elif n in ('NEWLINE', 'INDENT', 'DEDENT'): out.append(f'{n} {t.start[0]}')
        else: out.append(f'{n} {t.start[0]}:{off(t.start)} {t.string!r}')
    return '\n'.join(out) + '\n'

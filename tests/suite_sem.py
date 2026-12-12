import glob, os, re
from lib import *
from reject_cases import SCRIPT, STACK
def unmark(s):
    i = s.find('«')
    if i < 0: return s, None
    return s.replace('«', ''), (s.count('\n', 0, i) + 1, len(s[s.rfind('\n', 0, i) + 1:i].encode()) + 1)
def reject(c):
    d = c.dir('reject'); seen = set()
    def one(q):
        i, (code, src, kind) = q; text, pos = unmark(src); p = f'{d}/{i}'
        os.makedirs(p)
        if kind == 'script':
            write(p + '/s.py', text); write(p + '/t.xml', '<stack format="1" name="T"><script src="s.py"/><background id="b"/><card id="c" background="b"/></stack>'); f = 's.py'
        else: write(p + '/t.xml', text); write(p + '/s.py', 'not a png'); shutil.copy(ROOT + '/tests/golden/counter/start.png', p + '/ok.png'); f = 't.xml'
        r = c.taroc('--check', p + '/t.xml'); L = r.stderr.strip().split('\n')
        if r.returncode != 1: return code, f'{code}: exit {r.returncode}, not rejected: {text!r}'
        m = [re.match(r'(.*):(\d+):(\d+): error ([A-Z]\d+): (.+)', l) for l in L]
        if any(x is None for x in m): return code, f'{code}: badly formed diagnostics {L}'
        hit = [x for x in m if x[4] == code and os.path.basename(x[1]) == f and (pos is None or (int(x[2]), int(x[3])) == pos)]
        return code, '' if hit else f'{code} at {pos} expected, got {L[:3]} for {text!r}'
    cases = [(a, b, 'script') for a, b in SCRIPT] + [(a, b, 'stack') for a, b in STACK]
    by = {}
    for code, bad in pmap(one, list(enumerate(cases))): by.setdefault(code, []).append(bad); seen.add(code)
    for code, bads in sorted(by.items()):
        feat = {'L': 'LANG-LEX', 'P': 'LANG-REJECT', 'N': 'SEM-RESOLVE', 'T': 'SEM-TYPES', 'C': 'SEM-CALLS', 'F': 'SEM-FLOW', 'M': 'SEM-MSG', 'R': 'LANG-RESERVED', 'S': 'STK-VALID'}[code[0]]
        c.test('code_' + code, feat + ' DIAG-POS', '\n'.join(b for b in bads if b)[:900])
    # every diagnostic in the sources has a case, except those that cannot be triggered from a file
    src = ''.join(read(p) for p in glob.glob(ROOT + '/src/lang/*.cpp') + [ROOT + '/src/stack/stack.cpp']); codes = set(re.findall(r'"([LPNTCFMSR]\d{3})"', src)); unreachable = {'L001', 'T013', 'T099', 'S024', 'S029', 'S031', 'S044'}
    extra = multi_stack_rejects(c, d)
    c.test('project_level_rejects', 'STK-PROJECT STK-VALID', extra); c.test('every_diagnostic_has_a_case', 'LANG-REJECT', sorted(codes - seen - unreachable))
def multi_stack_rejects(c, d):
    A = lambda n, x='': f'<stack format="1" name="{n}"{x}><background id="b"/><card id="c" background="b"/></stack>'; bad = []
    def case(code, files, proj):
        p = f'{d}/m{code}{len(bad)}'; os.makedirs(p, exist_ok=True)
        for k, v in files.items(): write(f'{p}/{k}', v)
        write(p + '/p.xml', proj); r = c.taroc('--check', p + '/p.xml')
        if code not in r.stderr: bad.append(f'{code}: {r.stderr[:200]}')
    two = '<project format="1" name="P"><stack src="a.xml"/><stack src="b.xml"/></project>'
    case('S029', {'a.xml': A('X'), 'b.xml': A('X')}, two); case('S031', {'a.xml': A('X', ' home="true"'), 'b.xml': A('Y', ' home="true"')}, two); case('S044', {'a.xml': A('X'), 'b.xml': A('Y')}, two.replace('name="P"', 'name="P" start="Z"'))
    case('S024', {'s.py': b'x = "\xff"\n', 'a.xml': '<stack format="1" name="X"><script src="s.py"/><background id="b"/><card id="c" background="b"/></stack>', 'b.xml': A('Y')}, two)
    case('M001', {'a.xml': A('X').replace('<background', '<script>def f(a: int): pass</script><background', 1), 'b.xml': A('Y').replace('<background', '<script>def f(): pass</script><background', 1)}, two)
    return '; '.join(bad)
INFER = [
 ('numbers', 'def main():\n    a = 1\n    b = a / 2\n    c = a + b\n    d = a // 2\n    e = 2 ** 3\n    f = 2.0 ** 3\n    g = a < b\n    h = not a\n', ['a: int', 'b: float', 'c: float', 'd: int', 'e: int', 'f: float', 'g: bool', 'h: bool']),
 ('containers', 'def main():\n    a = []\n    a.append(1)\n    b = {}\n    b["x"] = a\n    c = (1, "a", a)\n    d = [x for x in "abc"]\n    e = {k: len(k) for k in d}\n    f = a[0:2]\n    g = [[]]\n    g[0].append(2.5)\n    h = sorted(b)\n', ['a: list[int]', 'b: dict[str, list[int]]', 'c: tuple[int, str, list[int]]', 'd: list[str]', 'e: dict[str, int]', 'f: list[int]', 'g: list[list[float]]', 'h: list[str]']),
 ('optional', 'def main():\n    a = None\n    if ticks() > 0:\n        a = 5\n    b = {"x": 1.5}.get("y")\n    c = a if a is not None else 0\n    d = [None, "s"]\n    e = None\n', ['a: int | None', 'b: float | None', 'c: int', 'd: list[str | None]', 'e: None']),
 ('functions', 'def f(a, b):\n    return a + b\ndef g(n):\n    if n > 0:\n        return n\n    return None\ndef h(x):\n    print(x)\ndef main():\n    print(f(1, 2), g(3))\n    h("s")\n', ['def f(a: int, b: int) -> int', 'def g(n: int) -> int | None', 'def h(x: str) -> None', 'message f(int, int) -> int']),
 ('recursion', 'def fact(n):\n    if n < 2:\n        return 1\n    return n * fact(n - 1)\ndef main():\n    print(fact(3))\n', ['def fact(n: int) -> int']),
 ('classes', 'class A:\n    k = 1\n    def __init__(self, v):\n        self.v = v\n        self.kids = []\n    def add(self, o):\n        self.kids.append(o)\n        return self\nclass B(A):\n    def only(self):\n        return self.v * 2.0\ndef main():\n    a = A(5)\n    b = B(6)\n    a.add(b)\n    c = [a, b]\n    d = b.only()\n    e = a.add(a)\n', ['attr k: int', 'attr v: int', 'attr kids: list[A]', 'def A.add(o: A) -> A', 'a: A', 'b: B', 'c: list[A]', 'd: float']),
 ('join_base', 'class S:\n    def area(self) -> float:\n        return 0.0\nclass Q(S):\n    pass\nclass R(S):\n    pass\ndef pick(n):\n    if n:\n        return Q()\n    return R()\ndef main():\n    x = pick(1)\n', ['def pick(n: int) -> S', 'x: S']),
 ('globals', 'total = 0\nnames: dict[str, int] = {}\ndef main():\n    global total, tally, seen\n    total += 1\n    tally += 2\n    seen = ["a"]\n', ['var total: int', 'var names: dict[str, int]', 'global tally: int', 'global seen: list[str]']),
 ('objects', 'def main():\n    a = this_card()\n    b = target()\n    c = a.name\n    d = a.index\n    e = me\n    r = this_stack().card_at(0)\n', ['a: Card', 'b: Object', 'c: str', 'd: int', 'e: Stack', 'r: Card']),
 ('exceptions', 'class E(ValueError):\n    pass\ndef main():\n    try:\n        pass\n    except (KeyError, E) as x:\n        print(x)\n    except E as y:\n        print(y)\n', ['x: Exception', 'y: E']),
 ('loops', 'def main():\n    for i, (a, b) in enumerate(zip([1], ["x"])):\n        pass\n    for k, v in {"a": 2.5}.items():\n        pass\n    for c in reversed("abc"):\n        pass\n    t = sum([1, 2])\n    m = max(2.5, 3.5)\n', ['i: int', 'a: int', 'b: str', 'k: str', 'v: float', 'c: str', 't: int', 'm: float']),
 ('narrowing', 'class N:\n    def __init__(self):\n        self.next: N | None = None\n        self.v = 1\ndef main():\n    n = N()\n    m = n.next\n    if m is not None:\n        a = m.v\n    if n.next is None:\n        n.next = N()\n        b = n.next.v\n    q: N | None = n\n    while q is not None:\n        c = q.v\n        q = q.next\n', ['m: N | None', 'a: int', 'b: int', 'c: int']),
 ('engine_messages', 'def key_down(k):\n    print(k)\ndef mouse_up():\n    pass\n', ['def key_down(k: str) -> None', 'message key_down(str) -> None', 'message mouse_up() -> None']),
 ('empty_containers', 'def main():\n    a = []\n    b = {}\n    print(len(a), len(b))\n', ['a: list[None]', 'b: dict[str, None]']),
]
def infer(c):
    d = c.dir('infer')
    for n, src, want in INFER:
        p = f'{d}/{n}.xml'; write(p, wrap(src)); r = c.taroc('--dump=types', p); have = [l.strip() for l in r.stdout.split('\n')]
        miss = [w for w in want if w not in have]; c.test(n, 'SEM-TYPES' + (' SEM-CLASS' if 'class' in src else '') + (' SEM-OPT' if 'None' in src else '') + (' SEM-MSG' if 'message' in ''.join(want) else ''), r.stderr[:300] or (f'missing {miss} in {have[:60]}' if miss else ''))
    p = d + '/paths'; os.makedirs(p); shutil.copytree(ROOT + '/samples/museum', p + '/museum'); r = c.taroc('--dump=path', p + '/museum/museum.xml')
    want = ['call Lobby/exit:3 note -> Lobby', 'call Lobby/dino:5 where_am_i -> walk', 'call Lobby/sw:5 greet -> Lobby/b', 'call Dinosaurs/odd:7 mouse_up_again -> Dinosaurs/odd', 'call Dinosaurs:24 where_am_i -> walk']; miss = [w for w in want if w not in r.stdout.split('\n')]; c.test('static_handler_resolution', 'SEM-MSG MSG-DIRECT', str(miss) if miss else '')
# where a name can stand: what other scripts can see (always checked), and what only one handler can see (keywords and object types only)
SEEN = [('script variable', '«W = 1\n'), ('script variable, annotated', '«W: int = 1\n'), ('handler', 'def «W(): pass\n'), ('class', 'class «W: pass\n'), ('script loop', 'for «W in [1]: pass\n'), ('global', 'def main():\n    global a, «W\n')]
OWN = [('variable', 'def main():\n    «W = 1\n'), ('augmented', 'def main():\n    «W += 1\n'), ('unpacking', 'def main():\n    a, «W = 1, 2\n'), ('unpacking first', 'def main():\n    «W, a = 1, 2\n'), ('parameter', 'def f(a: int, «W: int): pass\n'), ('loop', 'def main():\n    for «W in [1]: pass\n'), ('loop unpacking', 'def main():\n    for a, «W in [(1, 2)]: pass\n'), ('comprehension', 'def main():\n    x = [1 for «W in [1]]\n'), ('exception variable', 'def main():\n    try:\n        pass\n    except ValueError as «W:\n        pass\n'), ('method parameter', 'class A:\n    def m(self, «W: int): pass\n')]
USES = SEEN + OWN
# every way of using a name inside one handler, as plain Python; CPython says what it must print
REUSE = """import math
class Oops(Exception):
    pass
class Box:
    def __init__(self, W: int):
        self.W = W
    def twice(self, W: int) -> int:
        return W * 2 + self.W
def _private(W: int, other: int = 3) -> int:
    W += other
    return W
def handler(W: list[str]) -> list[str]:
    W.append("z")
    return W[1:] + [W[0]]
def in_loops() -> list[int]:
    t = [0]
    for W in [5, 6, 7]:
        t.append(W)
    for a, W in [(1, 2), (3, 4)]:
        t.append(a * W)
    return t + [W * 2 for W in [1, 2, 3] if W != 2]
def in_except() -> str:
    said = ""
    try:
        raise Oops("oh")
    except Oops as W:
        said = f"caught {W}"
    return said
def in_comprehension_only():
    print([W for W in [4, 5]], {W: 1 for W in "xy"})
    print(len("four"), str(1.5), max(2, 3), abs(-4), sorted([2, 1]), repr("r"), list("ab"), sum([1, 2]), int("7"))
def captured() -> tuple[int, int, str]:
    a, W = 1, 2
    W, a = a, W
    W *= 10
    W += a
    if W > 5:
        W = W - 1
    while W > 8:
        W -= 3
    text = f"{W:>4} {-W} {W == 8}"
    W = 0 if W else 1
    return a, W, text
def annotated() -> int:
    W: dict[str, list[int]] = {"a": [1]}
    W["b"] = [2, 3]
    return W["b"][1]
def main():
    print(captured(), in_loops(), in_except(), annotated())
    in_comprehension_only()
    print(handler(["x", "y"]), _private(1), _private(W=5), _private(2, other=1))
    b = Box(7)
    print(b.W, b.twice(W=4))
    print(len("after"), str(2), isinstance(b, Box), math.floor(2.5), round(2.6), ord("a"), chr(98))
"""
OBJECTS = ['Stack', 'Background', 'Card', 'Button', 'Field', 'Object']
def reserved(c):
    import keyword
    d = c.dir('reserved'); words = dict(l.split(' ') for l in c.taroc('--dump=reserved').stdout.strip().split('\n'))
    kind = lambda k: sorted(w for w, x in words.items() if x == k)
    c.test('keywords_are_pythons', 'LANG-RESERVED', sorted(set(keyword.kwlist) ^ set(kind('keyword')))); c.test('object_types', 'LANG-RESERVED', sorted(set(OBJECTS) ^ set(kind('object'))))
    def check(i, src, word):
        text, pos = unmark(src.replace('W', word) if word else src); p = f'{d}/{i}'; write(p + '/s.py', text); write(p + '/t.xml', '<stack format="1" name="T"><script src="s.py"/><background id="b"/><card id="c" background="b"/></stack>'); r = c.taroc('--check', p + '/t.xml'); return text, pos, r
    from suite_run import against_cpython
    def one(w):
        bad = []; local_too = words[w] in ('keyword', 'object')
        for k, (use, t) in enumerate(USES):
            if w == 'try' and use.endswith('annotated'): continue       # 'try: x = 1' is a try statement
            text, pos, r = check(f'{w}_{k}', t.replace('ValueError', 'KeyError' if w == 'ValueError' else 'ValueError').replace('W', w), None); m = re.match(r'(.*):(\d+):(\d+): error (\w+): (.+)', r.stderr)
            if local_too or (use, t) in SEEN:
                if r.returncode != 1 or not m or m[4] != 'R001' or (int(m[2]), int(m[3])) != pos or f"'{w}' is reserved (" not in m[5]: bad.append(f'{use}: expected R001 at {pos}, got {r.stderr.strip()[:160]!r}')
            elif 'R001' in r.stderr or (r.returncode and use != 'augmented'): bad.append(f'{use}: must be allowed, got {r.stderr.strip()[:160]!r}')
        if not local_too:                # allowed inside a handler, and then it behaves as CPython says, in every engine
            src = re.sub(r'\bW\b', w, REUSE); e = against_cpython(c, w, src, f'{d}/run_{w}')
            if e: bad.append('reused: ' + e)
            # the word means the variable in the whole handler: calling it is an error that says so
            text, pos, r = check(w + '_call', f'def main():\n    {w} = 1\n    print({w})\n    «{w}(2)\n', None)
            if r.returncode != 1 or f"C005: '{w}' is a variable in this whole handler" not in r.stderr: bad.append('called after reuse: ' + r.stderr[:200])
        if words[w] != 'keyword':        # attributes and methods have their own namespace
            text, pos, r = check(w + '_ok', f'class A:\n    def __init__(self): self.{w} = 1\n    def show(self): return self.{w}\nclass B:\n    def {w}(self): return 2\ndef main():\n    print(A().{w}, A().show(), B().{w}())\n', None)
            if r.returncode: bad.append('as an attribute or method: ' + r.stderr[:200])
        return w, bad
    for w, bad in pmap(one, sorted(words)): c.test('word_' + w, 'LANG-RESERVED', '\n'.join(bad[:3]))
    bad = []
    for src, want in (('def main():\n    text = "a\\nb"\n    lines = text.splitlines()\n    for items in lines:\n        print(items)\n', ''), ('def main():\n    lines = «lines("a")\n    print(lines)\n', "error C005: 'lines' is a variable in this whole handler, so lines(...) cannot be called here"), ('def f() -> list[str]:\n    return lines("a\\nb")\ndef main():\n    lines = f()\n    print(lines)\n', ''), ('def main():\n    try:\n        pass\n    except «KeyError as KeyError:\n        pass\n', 'is a variable in this whole handler, not an exception class'), ('def main():\n    me = 3\n    print(me + 1)\ndef g():\n    print(me.name)\n', ''), ('def main():\n    target = target_of(3)\n    print(target)\ndef target_of(card: int) -> int:\n    return card\n', '')):
        text, pos, r = check(f'say{len(bad)}{hash(src) % 999}', src, None)
        if (r.returncode == 0) != (want == '') or want not in r.stderr or (want and f':{pos[0]}:{pos[1]}:' not in r.stderr): bad.append(f'{src!r}: {r.stderr[:200]}')
    c.test('everyday_python_compiles', 'LANG-RESERVED', bad); bad = []
    for w in ['name', 'text', 'cards', 'names', 'input', 'open', 'id', 'type', 'value', 'match', 'case', 'Stacker', 'items2', 'Math', 'self_', 'x']:
        text, pos, r = check('free_' + w, f'{w} = 1\ndef main():\n    global {w}\n    {w} = 2\n    print({w})\n', None)
        if r.returncode: bad.append(w + ': ' + r.stderr[:120])
    c.test('other_words_are_free', 'LANG-RESERVED', bad)
    # every word the compiler gives a meaning is on the list, and nothing else keeps a list of its own
    used = set(re.findall(r'\bn == "(\w+)"', ''.join(re.findall(r'  Type\* builtin\(.*?\n  }\n', read(ROOT + '/src/lang/sema.cpp'), re.S) + re.findall(r'  IVal builtin\(.*?\n  }\n', read(ROOT + '/src/interp/interp.cpp'), re.S) + re.findall(r'  Opnd builtin\(.*?\n  }\n', read(ROOT + '/src/ir/lower.cpp'), re.S)))); c.test('every_builtin_is_listed', 'LANG-RESERVED', sorted(used - set(words)) or ('' if len(used) > 60 else f'only {len(used)} found'))
    exc = set(re.findall(r'taro_class_(\w+)', read(ROOT + '/src/rt/rt.h'))); c.test('every_exception_is_listed', 'LANG-RESERVED', sorted(exc ^ set(kind('exception'))))
    ml = [os.path.relpath(f, ROOT) for f in glob.glob(ROOT + '/src/**/*.cpp', recursive=True) + glob.glob(ROOT + '/src/**/*.h', recursive=True) if sum(f'"{w}"' in read(f) for w in ('lambda', 'nonlocal', 'elif', 'yield', 'while', 'del', 'pass')) >= 7 and 'parser' not in f]; c.test('one_list_only', 'LANG-RESERVED', ml or ('' if 'set<string> k' not in read(ROOT + '/src/lang/parser.cpp') else 'the parser keeps a list'))
SUITES = {'reject': reject, 'infer': infer, 'reserved': reserved}

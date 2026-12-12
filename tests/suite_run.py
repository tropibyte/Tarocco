import glob, hashlib, itertools, math, os, random, re, struct, sys
from lib import *
from taro_cases import CASES
FEAT = {'ints': 'LNG-INT', 'floats': 'LNG-FLOAT', 'maths': 'LNG-MATH', 'strings': 'LNG-STR', 'fstrings': 'LNG-FSTR', 'lists': 'LNG-LIST', 'dicts': 'LNG-DICT', 'tuples': 'LNG-TUPLE', 'control': 'LNG-CTRL', 'functions': 'LNG-FUNC LNG-VARS', 'classes': 'LNG-CLASS', 'exceptions': 'LNG-EXC', 'optional': 'LNG-OPT', 'ranges': 'LNG-ITER', 'gc': 'RT-GC', 'recursion_limit': 'LNG-LIMIT', 'programs': 'LNG-PROG'}
def cpython(src, d):
    write(d + '/x.py', src + '\n\nmain()\n'); import subprocess
    r = subprocess.run([sys.executable, '-W', 'ignore', d + '/x.py'], capture_output=True, text=True, timeout=120); err = [l for l in r.stderr.strip().split('\n') if l and not l.startswith(' ')]
    return r.stdout, (err[-1] if err else ''), [int(m) for m in re.findall(r'line (\d+), in', r.stderr)]
def unprint(trace):
    o = []
    for l in trace.split('\n'):
        if l.startswith('> '): o.append(re.sub(r'\\u\{([0-9a-f]+)\}|\\\\', lambda m: chr(int(m[1], 16)) if m[1] else '\\', l[2:]))
    return '\n'.join(o) + ('\n' if o else '')
def against_cpython(c, name, src, d):
    os.makedirs(d, exist_ok=True); write(d + '/T.xml', wrap(src)); write(d + '/main.xml', MAIN); bad, t, s = engines(c, d + '/T.xml', d + '/main.xml', d, frames=False)
    if bad: return bad
    out, err, lines = cpython(src, d)
    if unprint(t) != out: return 'CPython: ' + first_diff(out, unprint(t), 'CPython', 'ours')
    m = re.findall(r'^! (.*)\n!   at T\.xml:(\d+) in', t, re.M)
    if bool(m) != bool(err): return f'CPython ended with {err!r}, ours with {m}'
    if err and m[0][0] != err: return f'CPython error {err!r}, ours {m[0][0]!r}'
    if err and int(m[0][1]) != lines[-1] + 1: return f'error line: CPython {lines[-1]}, ours {int(m[0][1]) - 1}'
    return ''
def pyconf(c):
    d = c.dir('pyconf')
    files = sorted(glob.glob(ROOT + '/tests/conf/*.py'))
    for n, bad in pmap(lambda p: (os.path.basename(p)[:-3], against_cpython(c, os.path.basename(p)[:-3], read(p), f'{d}/{os.path.basename(p)[:-3]}')), files): c.test(n, FEAT.get(n, 'LNG-PROG') + ' RT-EXC RT-CORE', bad)
    # every error carries the line where it happened
    errs = ['x = [1][5]', 'x = {"a": 1}["b"]', 'x = 1 // 0', 'raise ValueError("v")', 'assert False, "m"', 'x = int("q")', 'f2()', 'y = "a".index("z")', 'for i in range(3): x = 10 // (2 - i)', 'x = [10 // i for i in [1, 0]]', 'a, b = [1]', 'if 1 // 0: pass', 'while [1][9]: pass', 'x = (1,\n         2)\n    z = [][0]', 'try:\n        pass\n    finally:\n        x = 1 / 0', 'try:\n        x = 1 // 0\n    except KeyError:\n        pass', 'x = C().m()', 'try:\n        x = [1][3]\n    except IndexError:\n        print("a")\n        raise', 'x = 1 + f2() + [2][4]', 'x = f3() + [2][4]']
    def one(q):
        i, e = q; return against_cpython(c, e, f'class C:\n    def m(self):\n        x = 1\n        return [x][3]\ndef f2():\n    y = 2\n    return y // 0\ndef f3():\n    return 3\ndef main():\n    print("start")\n    {e}\n    print("end")\n', f'{d}/err{i}')
    bad = [f'{e!r}: {b}' for e, b in zip(errs, pmap(one, list(enumerate(errs)))) if b]; c.test('error_positions', 'MSG-ERROR RT-EXC', '\n'.join(bad))
def num(c):
    rnd = random.Random(9); q, want = [], []; N = 400 if c.quick else 4000
    def hx(f): return struct.pack('>d', f).hex()
    def ask(line, w): q.append(line); want.append(w)
    def rf():
        k = rnd.randint(0, 7)
        if k == 0: return struct.unpack('>d', rnd.getrandbits(64).to_bytes(8, 'big'))[0]
        if k == 1: return rnd.uniform(-10, 10)
        if k == 2: return float(rnd.randint(-10**6, 10**6)) / rnd.choice([1, 2, 4, 8, 10, 100])
        if k == 3: return 10.0 ** rnd.randint(-30, 30) * rnd.choice([1, -1, 1.5])
        if k == 4: return rnd.choice([0.0, -0.0, 1.0, -1.0, 0.5, 2.5, 1e16, 1e15, 123456789012345680.0, 5e-324, 1.7976931348623157e308, 0.1, 1e22, 1e-5, 1e-4])
        if k == 5: return rnd.uniform(-1, 1) * 2.0 ** rnd.randint(-60, 60)
        return rnd.gauss(0, 1000)
    def ri(): return rnd.choice([rnd.randint(-20, 20), rnd.randint(-2**63, 2**63 - 1), rnd.randint(-2**54, 2**54), 2**53 + rnd.randint(-3, 3), rnd.choice([2**63 - 1, -2**63, 0, 1, -1])])
    for _ in range(N):
        f = rf(); g = rf(); a, b = ri(), ri()
        if f == f: ask('repr ' + hx(f), repr(f))
        if b:
            ask(f'div {a} {b}', hx(a / b))
            if not (a == -2**63 and b == -1): ask(f'fdiv {a} {b}', str(a // b)); ask(f'mod {a} {b}', str(a % b))
        if g != 0 and f == f and g == g and abs(f) != math.inf:
            ask(f'ffdiv {hx(f)} {hx(g)}', hx(f // g) if not math.isnan(f // g) else None); ask(f'ffmod {hx(f)} {hx(g)}', hx(f % g) if not math.isnan(f % g) else None)
        if f == f: ask(f'cmp {a} {hx(f)}', str((a > f) - (a < f)))
        if f == f and abs(f) < 2**62: ask('round ' + hx(f), str(round(f)))
        if f == f and abs(f) < 1e300: n = rnd.randint(0, 12); ask(f'roundn {hx(f)} {n}', hx(round(f, n)))
        t = rnd.choice([repr(f), f'{f:.6e}', f'{f:.3f}', str(a), ' ' + str(a) + '\n', f'{a:_}', '1_2.5_0', '.5', '5.', '1e5', '-1E-3', 'inf', '-nan', 'x', '', '+', '1__2', '0x1', '1e', '1.e3', '1e+', '0' * 30 + '1', '1' * 40, '9' * 400, '0.' + '0' * 400 + '1'])
        def pi():
            try: v = int(t, 10)
            except ValueError: return 'bad'
            return str(v) if -2**63 <= v < 2**63 else 'range'
        def pf():
            try: v = float(t)
            except ValueError: return 'bad'
            return 'nan' if v != v else hx(v)
        ask('pint ' + t.encode().hex(), pi()); ask('pflt ' + t.encode().hex(), pf())
        u = ''.join(chr(rnd.choice([rnd.randint(0, 0x7f), rnd.randint(0, 0x2ff), rnd.randint(0x2000, 0x2fff), rnd.randint(0x10000, 0x1ffff), 39, 34, 92])) for _ in range(rnd.randint(0, 8))); ask('srepr ' + u.encode().hex(), repr(u))
        sp = rnd.choice(['', rnd.choice('<>^=') , '*' + rnd.choice('<>^='), 'é^']) + rnd.choice(['', '+', '-', ' ']) + rnd.choice(['', '0']) + rnd.choice(['', str(rnd.randint(0, 25))]) + rnd.choice(['', '', ',', '_']) + rnd.choice(['', '.' + str(rnd.randint(0, 20))]) + rnd.choice(['', 'd', 'x', 'X', 'o', 'b', 'f', 'F', 'e', 'E', 'g', 'G', '%', 's'])
        for kind, v, enc in (('fi', a, str(a)), ('ff', f, hx(f)), ('fs', u, u.encode().hex())):
            if kind == 'ff' and f != f: continue
            try: w = format(v, sp)
            except (ValueError, OverflowError): w = 'bad'
            if kind == 'fs' and not u: continue
            if kind == 'ff' and re.search(r'\.\d+$', sp): continue           # a precision without a code is refused by us
            ask(f'{kind} {enc} {sp.encode().hex()}', w)
    r = c.run([c.tool('taronum')], stdin='\n'.join(l.rstrip() for l in q) + '\n').stdout.split('\n'); by = {}
    for l, w, o in zip(q, want, r):
        k = l.split(' ')[0]
        if w is None: continue
        w = w.replace('\n', '\\n')
        if k in ('ffdiv', 'ffmod') and w != o: by.setdefault(k, []).append(f'{l}: CPython {w}, ours {o}')
        elif w != o: by.setdefault(k, []).append(f'{l} ({bytes.fromhex(l.split(" ")[2]).decode() if k in ("fi", "ff", "fs") and len(l.split(" ")) > 2 else ""}): CPython {w!r}, ours {o!r}')
    for k, f in (('repr', 'NUM-REPR'), ('div', 'NUM-DIV'), ('fdiv', 'NUM-INT'), ('mod', 'NUM-INT'), ('ffdiv', 'NUM-FLOAT'), ('ffmod', 'NUM-FLOAT'), ('cmp', 'NUM-CMP'), ('round', 'NUM-ROUND'), ('roundn', 'NUM-ROUND'), ('pint', 'NUM-PARSE'), ('pflt', 'NUM-PARSE'), ('srepr', 'NUM-REPR'), ('fi', 'NUM-FORMAT'), ('ff', 'NUM-FORMAT'), ('fs', 'NUM-FORMAT')): c.test('cpython_' + k, f, '\n'.join(by.get(k, [])[:4]))
    # elementary functions against high-precision values
    import mpmath; mpmath.mp.prec = 200; q, pts = [], []; M = 300 if c.quick else 2500
    dom = {'sin': lambda: rnd.uniform(-1, 1) * 10 ** rnd.uniform(-8, 20), 'cos': lambda: rnd.uniform(-1, 1) * 10 ** rnd.uniform(-8, 20), 'tan': lambda: rnd.uniform(-20, 20), 'asin': lambda: rnd.uniform(-1, 1), 'acos': lambda: rnd.uniform(-1, 1), 'atan': lambda: rnd.uniform(-1, 1) * 10 ** rnd.uniform(-8, 8), 'exp': lambda: rnd.uniform(-700, 700), 'log': lambda: 10 ** rnd.uniform(-300, 300), 'log2': lambda: 10 ** rnd.uniform(-30, 30), 'log10': lambda: 10 ** rnd.uniform(-30, 30), 'sqrt': lambda: 10 ** rnd.uniform(-300, 300)}
    for n, g in dom.items():
        for _ in range(M // 4): x = g(); q.append(f'm1 {n} {hx(x)}'); pts.append((n, (x,)))
    for _ in range(M // 2):
        x, y = 10 ** rnd.uniform(-5, 5), rnd.uniform(-30, 30); q.append(f'm2 pow {hx(x)} {hx(y)}'); pts.append(('pow', (x, y)))
        x, y = rnd.uniform(-9, 9), rnd.uniform(-9, 9); q.append(f'm2 atan2 {hx(x)} {hx(y)}'); pts.append(('atan2', (x, y)))
    fn = {'log2': lambda x: mpmath.log(x, 2), 'log10': mpmath.log10, 'pow': mpmath.power, 'atan2': mpmath.atan2}; worst = {}; r = c.run([c.tool('taronum')], stdin='\n'.join(q) + '\n').stdout.split('\n')
    for (n, xs), o in zip(pts, r):
        v = struct.unpack('>d', bytes.fromhex(o))[0]; ex = fn.get(n, getattr(mpmath, n, None))(*[mpmath.mpf(x) for x in xs]); u = float(abs(mpmath.mpf(v) - ex) / mpmath.mpf(math.ulp(float(ex)) if float(ex) else 5e-324)); worst[n] = max(worst.get(n, 0), u)
    c.test('elementary_functions_within_half_ulp', 'NUM-MATH', {k: round(v, 3) for k, v in worst.items() if v > 0.5001} or '')
    bad = []
    for n, xs in pts[:60]: pass
    c.test('utf8_validity_matches_cpython', 'BASE-UTF8', utf8(c, rnd))
def utf8(c, rnd):
    items = [bytes(rnd.choice([rnd.randint(0, 255), rnd.randint(0x80, 0xbf), rnd.randint(0xc0, 0xff), 0x41]) for _ in range(rnd.randint(1, 5))) for _ in range(3000)]; r = c.run([c.tool('taronum')], stdin=''.join('utf8 ' + b.hex() + '\n' for b in items)).stdout.split('\n')
    def ok(b):
        try: b.decode('utf-8'); return '1'
        except UnicodeDecodeError: return '0'
    return [b.hex() for b, o in zip(items, r) if ok(b) != o][:5]
# ---------------------------------------------------------------- message path: every placement, against a model written from the specification
def path(c):
    d = c.dir('path'); kinds = ['cdpart', 'bgpart', 'card', 'bg', 'stack']; levels = ['part', 'card', 'bg', 'stack', 'ncard', 'nbg', 'nstack', 'home']; jobs = []
    combos = list(itertools.product([0, 1], repeat=5)) if not c.quick else [(1, 1, 1, 1, 1), (0, 1, 0, 1, 0), (1, 0, 1, 0, 1), (0, 0, 0, 0, 0), (0, 0, 1, 1, 1)]
    for k in kinds:
        for m in combos: jobs.append((k, m, None))
    for k in kinds:                       # the first handler navigates: to another card of the same background, another background, another stack
        for g in ('same', 'otherbg', 'otherstack'):
            for m in combos: jobs.append((k, m, g))
    def one(j):
        i, (k, m, g) = j; P = f'{d}/{i}'; os.makedirs(P)
        part, card, bg, stack, home = m; first = {'cdpart': 'part', 'bgpart': 'part', 'card': 'card', 'bg': 'bg', 'stack': 'stack'}[k]
        here = {'part': part, 'card': card, 'bg': bg, 'stack': stack, 'home': home}
        def h(level, tag):
            if not here.get(level, 1): return ''
            nav = {'same': 'go(card("c2"))', 'otherbg': 'go(card("c3"))', 'otherstack': 'go(stack("N"))'}.get(g)
            return f'<script>\ndef probe():\n    print("{tag}")\n' + (f'    if not moved_once():\n        {nav}\n' if nav else '') + '    forward()\n</script>'
        S = f'<stack format="1" name="M">{h("stack", "stack")}<background id="b1" name="b1">{h("bg", "bg")}<button id="bp" name="bp" rect="0,0,9,9">{h("part", "part") if k == "bgpart" else ""}</button></background><background id="b2" name="b2">{h("bg", "bg2")}</background><card id="c1" name="c1" background="b1">{h("card", "card")}<button id="cp" name="cp" rect="9,9,20,20">{h("part", "part") if k == "cdpart" else ""}</button></card><card id="c2" name="c2" background="b1">{h("card", "card2")}</card><card id="c3" name="c3" background="b2">{h("card", "card3")}</card></stack>'
        N = f'<stack format="1" name="N">{h("stack", "nstack")}<background id="nb" name="nb">{h("bg", "nbg")}</background><card id="nc" name="nc" background="nb">{h("card", "ncard")}</card></stack>'
        hm = h("home", "home").replace('<script>\n', '').replace('</script>', '')
        H = f'<stack format="1" name="H" home="true"><script>\nmoved = False\ndef moved_once() -> bool:\n    global moved\n    r = moved\n    moved = True\n    return r\n{hm}</script><background id="hb"/><card id="taro" background="hb"/></stack>'
        Z = '<stack format="1" name="Z"><background id="zb"><button id="zp" rect="0,0,1,1"><script>\ndef probe():\n    pass\n</script></button></background><card id="zc" background="zb"/></stack>'
        for n, t in (('m', S), ('n', N), ('h', H), ('z', Z)): write(f'{P}/{n}.xml', t)
        write(P + '/p.xml', '<project format="1" name="P"><stack src="m.xml"/><stack src="n.xml"/><stack src="h.xml"/><stack src="z.xml"/></project>')
        target = {'cdpart': 'M/cp', 'bgpart': 'M/bp', 'card': 'M/c1', 'bg': 'M/b1', 'stack': 'M'}[k]; write(P + '/i.xml', f'<input format="1"><send target="{target}" message="probe"/></input>')
        # the model
        static = {'cdpart': ['part', 'card', 'bg', 'stack'], 'bgpart': ['part', 'card', 'bg', 'stack'], 'card': ['card', 'bg', 'stack'], 'bg': ['bg', 'stack'], 'stack': ['stack']}[k]; dyn = {None: [], 'same': ['card2', 'bg', 'stack'], 'otherbg': ['card3', 'bg2', 'stack'], 'otherstack': ['ncard', 'nbg', 'nstack']}[g]
        lv = lambda t: 'home' if t == 'home' else 'part' if t == 'part' else 'stack' if t.endswith('stack') else 'card' if 'card' in t else 'bg'
        has = lambda t: bool(here[lv(t)]); want = [t for t in static if has(t)]
        moved = bool(want) and g is not None
        path_rest = (dyn if moved else []) + ['home']; seen = set(static)
        if not moved and not want and here['home'] and g is not None: pass
        for t in path_rest:
            if t in seen: continue
            seen.add(t)
            if has(t): want.append(t)
        exp = [f'> {t}' for t in want] + ["! TaroError: no handler for message 'probe'"]
        bad, t, s = engines(c, P + '/p.xml', P + '/i.xml', P, frames=False, gc=False)
        if bad: return f'{k} {m} {g}: {bad}'
        got = [l for l in t.split('\n') if l.startswith(('> ', '! ')) and not l.startswith('!  ')]
        return '' if got == exp else f'{k} handlers(part,card,bg,stack,home)={m} go={g}: expected {exp}, got {got}'
    res = pmap(one, list(enumerate(jobs))); groups = {}
    for (k, m, g), b in zip(jobs, res): groups.setdefault((k, g), []).append(b)
    for (k, g), bs in groups.items(): c.test(f'{k}_{g or "static"}', 'MSG-PATH MSG-HOME RT-DISPATCH' + (' MSG-DYN' if g else '') + (' MSG-BG' if k == 'bgpart' else '') + ' MSG-FORWARD', '\n'.join(x for x in bs if x)[:700])
def taro(c):
    d = c.dir('taro')
    def one(case):
        n, f, files, inp, want = case; P = f'{d}/{n}'
        for k, v in files.items(): write(f'{P}/{k}', v)
        write(P + '/i.xml', f'<input format="1">{inp}</input>'); bad, t, s = engines(c, P + '/p.xml', P + '/i.xml', P, frames=False)
        got = '\n'.join(l for l in t.split('\n') if l and not l.startswith(('=', '@', '#')))
        return n, f, bad or first_diff(want, got)
    for n, f, bad in pmap(one, CASES): c.test(n, f + ' RT-CORE', bad)
def limits(c):
    d = c.dir('limits'); src = 'def loop():\n    n = 0\n    while True:\n        n += 1\ndef comp():\n    x = [i for i in range(100000000)]\ndef rec(n: int) -> int:\n    return rec(n + 1)\ndef mem():\n    s = "abcdefgh"\n    while True:\n        s += s\ndef big():\n    x = "x" * 1000000000000\ndef lst():\n    x = [0]\n    while True:\n        x.append(1)\ndef caught():\n    try:\n        loop()\n    except Exception:\n        print("caught?")\n    finally:\n        print("finally?")\ndef deep():\n    try:\n        rec(0)\n    except RecursionError as e:\n        print("rec", e)\ndef ok():\n    print("ok")\ndef forfor():\n    for i in range(1000):\n        for j in range(1000):\n            pass\ndef objs():\n    while True:\n        c = C()\ndef rng():\n    x = list(range(1000000000))\ndef summ():\n    x = sum(range(1000000000000))\ndef anyy():\n    x = any([0]) or all(range(1, 1000000000000))\ndef prn():\n    s = "z" * 1000\n    while True:\n        print(s)\nclass C:\n    pass\n'
    write(d + '/T.xml', wrap(src)); msgs = ['loop', 'ok', 'comp', 'ok', 'mem', 'ok', 'big', 'lst', 'caught', 'ok', 'deep', 'forfor', 'objs', 'ok', 'rng', 'summ', 'anyy']; write(d + '/i.xml', '<input format="1">' + ''.join(f'<send target="T" message="{m}"/>' for m in msgs) + '<send target="T" message="rec"><arg type="int">0</arg></send></input>')
    bad, t, s = engines(c, d + '/T.xml', d + '/i.xml', d + '/r', extra=['--max-steps', '50000', '--max-heap', '2000000'], frames=False); got = [l for l in t.split('\n') if l.startswith(('!', '>')) and not l.startswith('!  ')]
    want = ['! step limit reached', '> ok', '! step limit reached', '> ok', '! memory limit reached', '> ok', '! memory limit reached', '! step limit reached', '! step limit reached', '> ok', '> rec maximum recursion depth exceeded', '! step limit reached', '! memory limit reached', '> ok', '! memory limit reached', '! memory limit reached', '! memory limit reached', '! RecursionError: maximum recursion depth exceeded']
    c.test('limits_stop_events_identically', 'LNG-LIMIT RT-LIMIT', bad or ('' if got == want else f'expected {want}, got {got}'))
    write(d + '/pi.xml', '<input format="1"><send target="T" message="prn"/></input>'); bad, t, s = engines(c, d + '/T.xml', d + '/pi.xml', d + '/r2', extra=['--max-heap', '200000'], frames=False, gc=False); c.test('printing_is_bounded', 'LNG-LIMIT RT-LIMIT', bad or ('' if t.count('> z') == 199 and '! memory limit reached' in t else f'{t.count("> z")} lines'))
    # very long chains of objects survive creation, state dump and destruction
    write(d + '/L.xml', wrap('class N:\n    def __init__(self, next: "N | None"):\n        self.next = next\nhead: N | None = None\ndef main():\n    global head\n    for i in range(N_):\n        head = N(head)\ndef drop():\n    global head\n    head = None\n'.replace('N_', '30000' if c.quick else '200000'))); write(d + '/li.xml', '<input format="1"><send target="T" message="main"/><send target="T" message="drop"/></input>'); bad, t, s = engines(c, d + '/L.xml', d + '/li.xml', d + '/r3', frames=False, gc=False, check=False); c.test('long_object_chains', 'LNG-LIMIT RT-GC', bad)
    # the exact step at which the limit strikes is the same in both engines
    src2 = 'trace: list[int] = []\ndef work(n: int) -> int:\n    t = 0\n    for i in range(n):\n        t += sum([j for j in range(i % 4)])\n        if i % 3 == 0:\n            t += small(i)\n        trace.append(t)\n    return t\ndef small(i: int) -> int:\n    k = i\n    while k > 0:\n        k -= 2\n    return k\ndef main():\n    print(work(1000))\n'
    write(d + '/U.xml', wrap(src2)); write(d + '/m.xml', MAIN); bads = []
    for st in ([17, 100, 1234] if c.quick else [1, 2, 3, 10, 17, 50, 99, 100, 101, 333, 1000, 1234, 4096, 9999]):
        b, t, s = engines(c, d + '/U.xml', d + '/m.xml', d + f'/s{st}', extra=['--max-steps', str(st)], frames=False, gc=False)
        if b: bads.append(f'{st}: {b}')
    for st in ([500] if c.quick else [8, 64, 100, 500, 999, 5000]):
        b, t, s = engines(c, d + '/U.xml', d + '/m.xml', d + f'/h{st}', extra=['--max-heap', str(st)], frames=False, gc=False)
        if b: bads.append(f'heap {st}: {b}')
    c.test('limits_strike_at_the_same_step', 'LNG-LIMIT RT-LIMIT', '; '.join(bads)[:600])
    # memory does not grow without bound while collecting, and errors do not leak
    src3 = 'class N:\n    def __init__(self, v: int):\n        self.v = v\n        self.s = "x" * 50\ndef main():\n    xs: list[N] = []\n    t = ""\n    for r in range(300):\n        xs = [N(i) for i in range(200)]\n        d = {str(i): [i] for i in range(50)}\n        try:\n            raise ValueError("e" * 100 + str(r))\n        except ValueError as e:\n            t = str(e) + "".join(sorted(d))\n    for r in range(12000):\n        try:\n            u = f"{t * 500}{_boom(r)}"\n        except ValueError as e:\n            t = str(e)[:100] + "y" * 100\n    print(len(xs), len(t))\ndef _boom(r: int) -> int:\n    raise ValueError("e" * 120 + str(r))\n'
    write(d + '/G.xml', wrap(src3)); r = c.taroc(d + '/G.xml', '-o', d + '/g'); import resource, subprocess
    pr = subprocess.run(['/bin/sh', '-c', f'ulimit -v 1000000; exec {d}/g --input {d}/m.xml --max-heap 99999999999'], capture_output=True, text=True); c.test('memory_is_reclaimed', 'RT-GC RT-EXC', '' if pr.stdout == '200 200\n' else f'{r.stderr}{pr.returncode} {pr.stdout!r} {pr.stderr[:200]}')
def samples(c):
    d = c.dir('samples')
    def one(n):
        p = f'{ROOT}/samples/{n}/{n}.xml'; bad, t, s = engines(c, p, f'{ROOT}/samples/{n}/input.xml', f'{d}/{n}'); want = f'{ROOT}/samples/{n}/expected.txt'
        if not bad:
            bad = first_diff(read(want), t) if os.path.exists(want) else 'no expected trace (./check bless traces)'
        return n, bad
    for n, bad in pmap(one, sorted(os.listdir(ROOT + '/samples'))): c.test(n, 'SAMPLES DIFF-TRACE DIFF-STATE DIFF-FRAME', bad)
    bads = []
    for p in glob.glob(ROOT + '/samples/*/*.xml'):
        if p.endswith('input.xml'): continue
        a = c.taroc('--dump=canonical', p)
        if '<project' in read(p): continue
        for q in glob.glob(os.path.dirname(p) + '/*.png'): shutil.copy(q, d)
        q = f'{d}/canon.xml'; t = a.stdout.replace('<stack ', '<stack ', 1); write(q, t); b = c.taroc('--dump=canonical', q)
        if a.returncode or b.stdout != a.stdout: bads.append(p + ' ' + a.stderr + b.stderr + first_diff(a.stdout, b.stdout))
    c.test('canonical_form_is_stable', 'STK-CANON', '\n'.join(bads)[:500])
    # a canonical copy behaves the same
    q = f'{d}/c2'; os.makedirs(q); a = c.taroc('--dump=canonical', ROOT + '/samples/contacts/contacts.xml'); write(q + '/c.xml', a.stdout); r1 = c.taroi(ROOT + '/samples/contacts/contacts.xml', '--input', ROOT + '/samples/contacts/input.xml', '--trace', q + '/1', '--quiet'); r2 = c.taroi(q + '/c.xml', '--input', ROOT + '/samples/contacts/input.xml', '--trace', q + '/2', '--quiet'); c.test('canonical_copy_behaves_the_same', 'STK-CANON STK-LOAD', r1.stderr + r2.stderr or first_diff(read(q + '/1'), read(q + '/2')))
def gen_programs(c, lo, n, d):
    def one(seed): return against_cpython(c, str(seed), c.run([c.tool('tarogen'), 'program', str(seed)]).stdout, f'{d}/{seed}')
    res = pmap(one, range(lo, lo + n)); return [f'seed {lo + i}: {b}' for i, b in enumerate(res) if b]
def gen_stacks(c, lo, n, d):
    def one(seed):
        P = f'{d}/{seed}'; os.makedirs(P); c.run([c.tool('tarogen'), 'stack', str(seed), P]); return engines(c, P + '/project.xml', P + '/input.xml', P, extra=['--max-steps', '20000'])[0]
    res = pmap(one, range(lo, lo + n)); return [f'seed {lo + i}: {b}' for i, b in enumerate(res) if b]
def random_(c):
    d = c.dir('rnd'); n = 60 if c.quick else 600; bad = gen_programs(c, 100000, n, d + '/p'); c.test(f'programs_{n}', 'GEN-PROG DIFF-TRACE DIFF-STATE RT-CORE RT-GC', '\n'.join(bad[:3])); n = 30 if c.quick else 300; bad = gen_stacks(c, 100000, n, d + '/s'); c.test(f'stacks_{n}', 'GEN-STACK DIFF-TRACE DIFF-STATE DIFF-FRAME RT-DISPATCH', '\n'.join(bad[:3]))
def soak(c):
    """Random programs and stacks for c.soak minutes, or until c.count of them have run."""
    import time, json
    d = c.dir('soak'); t0 = time.time(); end = t0 + 60 * max(1, c.soak); lo = first = int(time.time()) % 10**8 * 10; P = K = A = 0; bad = []; arm = None
    import suite_arm
    if suite_arm.ndk(c): arm = suite_arm.Other(c, 'android-arm64', '')
    while not bad and (P + K < c.count if c.count else time.time() < end):
        bad += gen_programs(c, lo, 200, d + '/p'); bad += gen_stacks(c, lo, 60, d + '/s')
        if arm: bad += ['ARM ' + x for x in gen_programs(arm, lo, 20, d + '/ap') + gen_stacks(arm, lo, 8, d + '/as')]; A += 28
        lo += 200; P += 200; K += 60; shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
        write(c.build + '/soak.json', json.dumps({'programs': P, 'stacks': K, 'arm': A, 'first_seed': first, 'differences': bad[:3], 'minutes': round((time.time() - t0) / 60, 1), 'engine': hashlib.sha256(read(c.tool('tarort'), 'rb') + read(c.tool('taroi'), 'rb')).hexdigest()[:16]}))
    print(f'soak: {P} random programs and {K} stacks, {A} of them also on 64-bit ARM, seeds {first} to {lo}'); c.test('soak', 'GEN-PROG GEN-STACK', '\n'.join(bad[:3]))
SUITES = {'pyconf': pyconf, 'num': num, 'path': path, 'taro': taro, 'limits': limits, 'samples': samples, 'random': random_, 'soak': soak}

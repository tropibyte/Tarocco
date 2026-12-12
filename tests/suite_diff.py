"""Session 5 tools: tarodiff, the generator, the shrinker, forged images."""
import collections, hashlib, os, random, re, subprocess, sys
from lib import *
import constructs as K
def differ(c):
    """tarodiff must find, and correctly locate, differences planted in every kind of output."""
    d = c.dir('differ'); D = c.tool('tarodiff'); p, i = f'{ROOT}/samples/paintbox/paintbox.xml', f'{ROOT}/samples/paintbox/input.xml'; r = c.run([D, 'run', p, i, d + '/run']); A, B = d + '/run/interpreter', d + '/run/binary'; n = len(read(A + '/trace').strip().split('\n'))
    c.test('two_equal_runs_are_the_same', 'DIFF-TOOL', '' if r.returncode == 0 and r.stdout == f'the same: {n} trace lines, 8 frames\n' else r.stdout + r.stderr); r = c.run([D, A, B]); c.test('two_folders_can_be_compared', 'DIFF-TOOL', '' if r.returncode == 0 else r.stdout)
    T = read(A + '/trace').split('\n'); k = next(j for j, l in enumerate(T) if l.startswith('@5 ')) + 1
    def plant(name, change, *want):
        b = f'{d}/{name}'; shutil.copytree(B, b); change(b); r = c.run([D, A, b]); c.test('planted_' + name, 'DIFF-TOOL TEST-SELF', '' if r.returncode == 1 and all(w in r.stdout for w in want) else f'wanted {want}, got exit {r.returncode}: {r.stdout}{r.stderr}')
    def edit(f, a, b, count=1):
        def go(base): t = read(f'{base}/{f}'); assert a in t, a; write(f'{base}/{f}', t.replace(a, b, count))
        return go
    def both(*fs): return lambda b: [f(b) for f in fs]
    def line(j, text): return lambda b: write(b + '/trace', '\n'.join(T[:j] + [text] + T[j + 1:]))
    from PIL import Image
    def pixel(b): im = Image.open(b + '/frames/drawn.png').convert('RGB'); v = im.getpixel((321, 123)); im.putpixel((321, 123), (v[0] ^ 1, v[1], v[2])); im.save(b + '/frames/drawn.png')
    plant('trace_line', line(k, '> planted'), f'trace line {k + 1}, during event @5 ', '> planted', T[k])
    plant('state_in_the_middle', both(line(k, '= 0000'), edit('states/5.xml', 'name="pencil"', 'name="pensil"')), 'state after event 5, line ', 'stack Paintbox > card c1 > button t1, attribute name', 'pensil')
    plant('final_state', edit('state.xml', 'pen="', 'pen="#123456'), 'final state, line 1, in state, attribute pen'); plant('final_state_text', edit('state.xml', '<text>hidden</text>', '<text>hiddem</text>'), 'background scene > field hidden > text', 'hiddem'); plant('pixel', pixel, 'frame drawn.png, 1 pixels, first at 321,123'); plant('missing_frame', lambda b: os.remove(b + '/frames/tree.png'), 'frame tree.png is missing on one side'); plant('extra_frame', lambda b: shutil.copy(b + '/frames/tree.png', b + '/frames/zzz.png'), 'frame zzz.png is missing on one side'); plant('frame_size', lambda b: Image.new('RGB', (9, 9)).save(b + '/frames/canvas.png'), 'frame canvas.png, size', '640x450', '9x9'); plant('truncated_trace', lambda b: write(b + '/trace', '\n'.join(T[:k]) + '\n'), f'trace line {k + 1}', '<end>'); plant('missing_state', lambda b: os.remove(b + '/state.xml'), 'final state is missing on one side')
    # the same pixels in another encoding are the same frame
    b = d + '/recoded'; shutil.copytree(B, b); Image.open(b + '/frames/drawn.png').save(b + '/frames/drawn.png', compress_level=1); r = c.run([D, A, b]); c.test('encoding_does_not_matter', 'DIFF-TOOL', '' if r.returncode == 0 else r.stdout)
    cases = [('no_trace', [D, d, d], 'no trace in'), ('usage', [D], 'usage'), ('compile_error', [D, 'run', ROOT + '/README.md', i, d + '/q'], 'the compiler refused it'), ('bad_input', [D, 'run', p, ROOT + '/README.md', d + '/q'], 'the interpreter stopped')]
    for n, cmd, want in cases: r = c.run(cmd); c.test('refuses_' + n, 'DIFF-TOOL CLI', '' if r.returncode == 2 and want in r.stderr else f'{r.returncode} {r.stderr}')
def generator(c):
    """Step 5.2, measured: everything the language, the stacks and the inputs offer appears in generated code, and generated code is valid."""
    d = c.dir('generator'); N = 250; n = 60 if c.quick else N; os.makedirs(d + '/p'); c.run([c.tool('tarogen'), 'programs', '1', str(N), d + '/p']); seen = collections.Counter(); kinds = collections.Counter(); lens = []
    for i in range(1, N + 1): t = read(f'{d}/p/p{i}.py'); seen.update(K.of_script(t)); lens.append(t.count('\n'))
    for i in range(1, N + 1):
        q = f'{d}/s{i}'; os.makedirs(q); c.run([c.tool('tarogen'), 'stack', str(i), q]); s = set()
        for f in os.listdir(q):
            if f.endswith('.xml'): s |= K.of_stack_file(f'{q}/{f}')
        seen.update(s)
    u = K.universe(d + '/u'); miss = sorted(set(u) - set(seen)); c.test('every_construct_is_generated', 'GEN-COVER', '' if not miss else f'{len(miss)} of {len(u)} never generated: {miss[:20]}'); write(c.build + '/generator-coverage.txt', f'{len(u)} constructs, in {N} programs and {N} stacks\n' + ''.join(f'{seen[k]:4} {k}\n' for k in sorted(u, key=lambda k: (seen[k], k))))
    bad = [p for p in pmap(lambda i: (lambda r: '' if r.returncode == 0 else f'seed {i}: {r.stderr[:200]}')(c.taroc('--check', f'{d}/s{i}/project.xml')), range(1, n + 1)) if p]; c.test('every_generated_stack_compiles', 'GEN-STACK', bad[:3]); a, b = d + '/x1', d + '/x2'; [os.makedirs(x) or c.run([c.tool('tarogen'), 'stack', '77', x]) for x in (a, b)]; c.test('same_seed_same_stack', 'GEN-STACK DET-RUN', [f for f in os.listdir(a) if read(f'{a}/{f}', 'rb') != read(f'{b}/{f}', 'rb')] or ('' if sorted(os.listdir(a)) == sorted(os.listdir(b)) else 'files differ')); c.test('same_seed_same_program', 'GEN-PROG DET-RUN', '' if c.run([c.tool('tarogen'), 'program', '9']).stdout == read(d + '/p/p9.py') else 'differs')
    # what generated stacks do when they run: events must produce output, script errors and navigation, not just silence
    for i in range(1, n + 1):
        r = c.taroi(f'{d}/s{i}/project.xml', '--input', f'{d}/s{i}/input.xml', '--trace', f'{d}/s{i}/t', '--quiet', '--max-steps', '20000')
        for l in read(f'{d}/s{i}/t').split('\n'): kinds[l[:1]] += 1; kinds['refused'] += l.startswith('> refused'); kinds['cards'] += bool(re.search(r'even \d', l))
    c.test('generated_stacks_do_something', 'GEN-STACK', '' if kinds['>'] > 20 * n and kinds['!'] > n // 4 and kinds['#'] > n and kinds['refused'] > n else dict(kinds))
PLANTS = [('lower.sub_swap', 'program'), ('x64.cmp_le', 'program'), ('rt.sort_unstable', 'program'), ('lower.skip_finally', 'program'), ('rt.call_changes_target', 'stack'), ('rt.no_dynamic_path', 'stack'), ('rt.path_skip_bg', 'stack')]
def shrink(c):
    """Step 5.3: a planted bug is found by random programs and shrinks to a handful of lines."""
    from suite_meta import configure
    import shrink as S
    d = c.dir('shrink'); b, err = configure('faults')
    if err: return c.test('build', 'SHRINK', err)
    def hunt(job):
        f, mode = job; w = f'{d}/{f}'; env = {**os.environ, 'TARO_FAULT': f}
        class Sh(S.Shrinker):
            def verdict(s, case):
                s.tries += 1; q = s.work + '/try'; case.write(q); r = subprocess.run([b + '/tarodiff', 'run', q + '/project.xml', q + '/input.xml', q + '/run', *s.options], capture_output=True, text=True, env=env, timeout=120); return '' if r.returncode != 1 else re.match(r'[a-z ]+', r.stdout)[0].split(' line')[0].strip()
        for seed in range(1, 500):
            src = f'{w}/src'; shutil.rmtree(src, ignore_errors=True); os.makedirs(src)
            if mode == 'program': write(src + '/project.xml', wrap(c.run([b + '/tarogen', 'program', str(seed)]).stdout)); write(src + '/input.xml', MAIN)
            else: c.run([b + '/tarogen', 'stack', str(seed), src])
            s = Sh(S.Case.load(src + '/project.xml', src + '/input.xml'), b, w)
            if s.kind:
                before = s.case.size(); s.go(); s.case.write(w + '/small'); again = s.verdict(s.case); clean = subprocess.run([b + '/tarodiff', 'run', w + '/small/project.xml', w + '/small/input.xml', w + '/clean'], capture_output=True, text=True); text = '\n'.join(e.text for r in s.case.stacks for e in r.iter('script')); write(w + '/small.txt', text)
                bad = '' if s.case.size() < 20 and before > 30 and again == s.kind and clean.returncode == 0 else f'seed {seed}: {before} lines to {s.case.size()}, again {again!r}, without the fault exit {clean.returncode}\n{text}'; return f, bad, f'{f:26} seed {seed}: {before} lines and events -> {s.case.size()} ({s.tries} tries, {s.kind})'
        return f, 'no random program shows this fault', f'{f:26} not found'
    res = pmap(hunt, PLANTS[:2] if c.quick else PLANTS); write(c.build + '/shrink.txt', '\n'.join(x[2] for x in res) + '\n')
    for f, bad, _ in res: c.test('shrinks_' + f, 'SHRINK', bad)
    src = d + '/agree'; os.makedirs(src); write(src + '/p.xml', wrap('def main():\n    print(1)\n')); write(src + '/i.xml', MAIN); r = c.run([sys.executable, ROOT + '/tests/shrink.py', src + '/p.xml', src + '/i.xml', src + '/o', '--build', b]); c.test('nothing_to_shrink', 'SHRINK', '' if r.returncode == 1 and 'the engines agree' in r.stdout else r.stdout + r.stderr)
def forge(c):
    """Images that were edited and then given a fresh checksum: refused or run, never a crash, and both engines alike when both accept."""
    from suite_meta import asan_build
    b, err = asan_build()
    if err: return c.test('build', 'IMG-FORGED', err)
    d = c.dir('forge'); os.environ['ASAN_OPTIONS'] = 'detect_leaks=0'; rnd = random.Random(5); N = 25 if c.quick else 200; seal = lambda x: x + hashlib.sha256(x).hexdigest().encode(); jobs = []
    for s in ('tour', 'counter', 'paintbox', 'adventure', 'contacts'):
        p, i = f'{ROOT}/samples/{s}/{s}.xml', f'{ROOT}/samples/{s}/input.xml'; c.taroc(p, '-o', f'{d}/{s}'); c.run([f'{d}/{s}', *(['--input', i] if s != 'paintbox' else []), '--save', f'{d}/{s}.img', '--quiet']); img = read(f'{d}/{s}.img', 'rb')[:-64]; write(f'{d}/{s}.in', '<input format="1"><click x="60" y="388"/><key name="tab"/><type>a</type><tick n="3"/><key name="right"/><key name="left"/><wheel x="50" y="50" n="5"/><snap name="q"/></input>')
        for k in range(N):
            x = bytearray(img); lo = 80 if k % 2 else max(80, len(img) - 2500)
            for _ in range(rnd.randint(1, 3)):
                at = rnd.randrange(lo, min(len(x), lo + 6000)); m = rnd.randint(0, 4)
                if m == 0: x[at] = rnd.randrange(256)
                elif m == 1: x[at] ^= 1 << rnd.randrange(8)
                elif m == 2: x[at] = rnd.choice([0, 1, 255, 127, 128])
                elif m == 3: x[at:at + 1] = b''
                else: x[at:at] = bytes([rnd.randrange(256)])
            jobs.append((s, k, seal(bytes(x))))
    def one(j):
        s, k, x = j; f = f'{d}/{s}{k}.f'; write(f, x); r = c.run([b + '/taroi', f'{ROOT}/samples/{s}/{s}.xml', '--load', f, '--input', f'{d}/{s}.in', '--trace', f + '1', '--quiet', '--max-steps', '200000'], timeout=60); q = c.run([f'{d}/{s}', '--load', f, '--input', f'{d}/{s}.in', '--trace', f + '2', '--quiet', '--max-steps', '200000'], timeout=60); o = ''
        if r.returncode not in (0, 5): o = f'{f}: interpreter under sanitizers, exit {r.returncode} {r.stderr[:300]}'
        elif q.returncode not in (0, 5): o = f'{f}: binary, exit {q.returncode} {q.stderr[:200]}'
        elif r.returncode == q.returncode == 0 and read(f + '1') != read(f + '2'): o = f'{f}: ' + first_diff(read(f + '1'), read(f + '2'))
        return r.returncode, o
    res = pmap(one, jobs); bad = [o for _, o in res if o]; acc = sum(1 for k, o in res if k == 0); c.test('forged_images_never_crash', 'IMG-FORGED', bad[:3]); c.test('some_are_refused_and_some_run', 'IMG-FORGED TEST-SELF', '' if 0 < acc < len(res) else f'{acc} of {len(res)}')
SUITES = {'differ': differ, 'generator': generator, 'shrink': shrink, 'forge': forge}

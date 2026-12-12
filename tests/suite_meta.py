import glob, os, re, subprocess, sys, time
from lib import *
BUILD = ROOT + '/build'
def configure(mode, *extra, name=None):
    b = f'{BUILD}/{name or mode}'; r = subprocess.run(['cmake', '-S', ROOT, '-B', b, '-G', 'Ninja', '-DTARO_MODE=' + mode, *extra], capture_output=True, text=True)
    if r.returncode: return b, r.stdout + r.stderr
    r = subprocess.run(['ninja', '-C', b], capture_output=True, text=True); return b, '' if r.returncode == 0 else '\n'.join(l for l in r.stdout.split('\n') if 'error' in l or 'FAILED' in l)[:1500]
def trace(c):
    """The gate and the test frameworks must themselves be able to fail."""
    d = c.dir('trace'); T = c.tool('tarotrace'); F = '<features><feature id="A-1" session="1">first</feature><feature id="B-2" session="2">second</feature><feature id="C-3" session="9">later</feature></features>'; write(d + '/f.xml', F)
    def gate(res, session='2', feats='f.xml'): write(d + '/r.txt', res); return c.run([T, f'{d}/{feats}', session, d + '/r.txt'])
    ok = 'PASS s.a A-1\nPASS s.b B-2\n'
    cases = [('accepts_full_coverage', ok, 0, '3 tests' if False else '2 of 2 features'), ('uncovered_feature', 'PASS s.a A-1\n', 1, 'B-2'), ('failed_test', ok + 'FAIL s.c A-1\n', 1, 's.c failed'), ('skipped_test', ok + 'SKIP s.c A-1\n', 1, 's.c was skipped'), ('unknown_feature', ok + 'PASS s.c Z-9\n', 1, 'unknown feature Z-9'), ('only_failing_coverage', 'PASS s.a A-1\nFAIL s.b B-2\n', 1, 'B-2'), ('duplicate_test', ok + 'PASS s.a A-1\n', 1, 'twice'), ('garbled_results', ok + 'hello\n', 1, 'bad result line')]
    for n, res, code, text in cases: r = gate(res); c.test('gate_' + n, 'TRACE-GATE TEST-SELF', '' if r.returncode == code and text in r.stdout + r.stderr else f'{r.returncode} {r.stdout} {r.stderr}')
    write(d + '/dup.xml', F.replace('B-2', 'A-1')); r = gate(ok, feats='dup.xml'); c.test('gate_duplicate_feature', 'TRACE-GATE', '' if r.returncode == 1 and 'listed twice' in r.stderr else r.stderr); r = gate(ok, '9'); c.test('gate_later_session_due', 'TRACE-GATE', '' if r.returncode == 1 and 'C-3' in r.stderr else r.stderr); r = c.run([T, d + '/f.xml', '2', d + '/none']); c.test('gate_missing_results', 'TRACE-GATE', '' if r.returncode else 'accepted')
    write(d + '/t.cpp', '#include "tarotest.h"\nTEST(good, "X") { CHECK(1 + 1 == 2); EQ(std::string("a"), std::string("a")); }\nTEST(bad_check, "X") { CHECK(false); }\nTEST(bad_eq, "X") { EQ(1, 2); }\n'); r = c.run(['g++', '-std=c++20', '-I' + ROOT + '/src', '-I' + ROOT + '/tests/unit', d + '/t.cpp', ROOT + '/tests/unit/main.cpp', c.tool('libtarobase.a'), '-o', d + '/t']); q = c.run([d + '/t', '--results', d + '/tr.txt']); res = read(d + '/tr.txt') if os.path.exists(d + '/tr.txt') else r.stderr
    c.test('unit_framework_reports_failures', 'TEST-FRAME TEST-SELF', '' if q.returncode == 1 and 'PASS unit.good X' in res and 'FAIL unit.bad_check X' in res and 'FAIL unit.bad_eq X' in res and '3 tests, 2 failed' in q.stdout else f'{q.returncode} {q.stdout} {q.stderr} {res}')
    q = c.run([d + '/t', 'good']); c.test('unit_framework_filter_and_success', 'TEST-FRAME', '' if q.returncode == 0 and '1 tests, 0 failed' in q.stdout else q.stdout)
    # the differential harness notices differences in trace, state and frames
    write(d + '/T.xml', wrap('def main():\n    print("a")\n')); write(d + '/m.xml', '<input format="1"><send target="T" message="main"/><snap name="s"/></input>'); miss = []
    class Fake(Ctx):
        def __init__(s, o, what): s.__dict__.update(o.__dict__); s.what = what
        def app(s, p, *a, **k):
            r = super().app(p, *a, **k); a = list(a); t = a[a.index('--trace') + 1]; st = a[a.index('--state') + 1]; fr = a[a.index('--frames') + 1]
            if s.what == 'trace': write(t, read(t).replace('> a', '> b'))
            if s.what == 'state': write(st, read(st).replace('width="200"', 'width="201"'))
            if s.what == 'frame': b = bytearray(read(fr + '/s.png', 'rb')); b[-20] ^= 1; write(fr + '/s.png', bytes(b))
            return r
    for w in ('trace', 'state', 'frame'):
        p = engines(Fake(c, w), d + '/T.xml', d + '/m.xml', d + '/x')[0]
        if w not in p: miss.append(f'{w}: {p!r}')
    if engines(Fake(c, ''), d + '/T.xml', d + '/m.xml', d + '/x')[0]: miss.append('false alarm')
    c.test('differential_harness_notices_differences', 'DIFF-TRACE DIFF-STATE DIFF-FRAME TEST-SELF', miss)
FAULT_SUITES = {'base': 'unit,num', 'num': 'unit,num,pyconf', 'math': 'unit,num', 'xml': 'unit,xmlconf,reject', 'stack': 'parseconf,reject', 'lex': 'parseconf,pyconf,reject', 'parse': 'parseconf', 'sema': 'reject,infer', 'world': 'unit,taro,samples', 'edit': 'unit', 'app': 'unit,taro', 'interp': 'pyconf,limits,taro', 'ir': 'unit', 'lower': 'pyconf', 'x64': 'pyconf,taro', 'enc': 'encode', 'elf': 'audit', 'rt': 'pyconf,taro,path,limits', 'render': 'unit,golden', 'raster': 'unit', 'draw': 'golden', 'png': 'unit', 'text': 'unit,fonts,taro,golden', 'paint': 'unit,taro,image', 'image': 'image', 'a64': 'armlang'}
def all_faults(): return sorted(set(re.findall(r'TARO_FAULT\("([a-z0-9_.]+)"\)', ''.join(read(f) for f in glob.glob(ROOT + '/src/**/*.*', recursive=True)))) - {'rt.gc_poison', 'anything'})
def faults(c):
    b, err = configure('faults')
    if err: return c.test('build', 'FAULT-SWITCH', err)
    run = lambda f, s: subprocess.run([sys.executable, ROOT + '/tests/run.py', '--build', b, '--quick', '--suites', s] + (['--fault', f] if f else []), capture_output=True, text=True, timeout=900)
    base = ','.join(sorted(set(','.join(FAULT_SUITES.values()).split(',')))); r = run(None, base); c.test('clean_without_a_fault', 'FAULT-SWITCH FAULT-ALL', '' if r.returncode == 0 else r.stdout[-1500:])
    fs = all_faults(); caught = {}
    def hunt(f):
        for s in FAULT_SUITES[f.split('.')[0]].split(','):       # quickest first; stop at the first suite that notices
            r = run(f, s); m = re.findall(r'FAIL (unit\.\S+)|FAIL (\S+):', r.stdout)
            if r.returncode: caught[f] = (m[0][0] or m[0][1]) if m else s; return
    pmap(hunt, fs, 4)
    for f in fs: c.test('caught_' + f, 'FAULT-ALL', '' if f in caught else f'no suite noticed planted fault {f} (tried {FAULT_SUITES[f.split(".")[0]]})')
    write(c.build + '/faults.txt', ''.join(f'{f:28} {caught.get(f, "NOT CAUGHT")}\n' for f in fs)); c.test('every_component_has_a_fault', 'FAULT-ALL', sorted(set(FAULT_SUITES) - {f.split('.')[0] for f in fs}))
def unit(c):
    slow = ['--skip', 'fast_equals'] if c.fault and c.fault.split('.')[0] not in ('render', 'raster', 'text') else []; out = c.work + '/unit.txt'
    if os.path.exists(out): os.remove(out)
    r = c.run([c.tool('tarotest'), '--results', out, *slow])
    if not os.path.exists(out): return c.test('run', 'TEST-FRAME', f'the unit tests crashed (exit {r.returncode}) {r.stderr[-600:]}')
    lines = read(out).strip().split('\n'); c.results['unit'] = lines
    if r.returncode: c.fails += 1; print(r.stderr[:1500])
def asan_build(): return configure('asan', '-DTARO_RT_FROM=' + BUILD + '/release/tarort')
def fuzz(c):
    b, err = asan_build()
    if err: return c.test('build', 'FUZZ-XML', err)
    os.environ['ASAN_OPTIONS'] = 'detect_leaks=0'; d = c.dir('fuzz'); N = 20000 if c.quick else 1000000 if c.soak else 60000
    for i in range(12): write(f'{d}/g{i}.py', c.run([c.tool('tarogen'), 'program', str(i + 1)]).stdout)
    S = glob.glob(ROOT + '/samples/*/*.xml'); I = glob.glob(ROOT + '/samples/*/input.xml'); P = glob.glob(ROOT + '/tests/conf/*.py'); G = glob.glob(ROOT + '/tests/golden/counter/*.png'); blob = d + '/blob'; c.taroc(ROOT + '/samples/counter/counter.xml', '-o', d + '/app'); b0 = read(d + '/app', 'rb'); i = b0.find(b'\x04TRW1'); write(blob, b0[i:i + 700]); write(d + '/tiny.elf', read(c.tool('tarort'), 'rb')[:3000]); write(d + '/specs', '\n'.join(['>10', '05', '+.3f', ',', '^8', '*<6x', '010.2f', '_', '%', 'e', 'g', '-5d']))
    jobs = [('xml', N, S, 'FUZZ-XML'), ('script', N, P + glob.glob(d + '/*.py'), 'FUZZ-SCRIPT'), ('front', N // 6, glob.glob(d + '/*.py'), 'FUZZ-SCRIPT'), ('input', N // 2, I, 'FUZZ-INPUT'), ('png', N // 20, G[:3], 'FUZZ-BINARY'), ('blob', N // 4, [blob], 'FUZZ-BINARY'), ('elf', N // 20, [d + '/tiny.elf', c.tool('taroimg')], 'FUZZ-BINARY'), ('spec', N // 4, [d + '/specs'], 'FUZZ-SPEC')]
    def one(j): n, k, fs, feat = j; r = c.run([b + '/tarofuzz', n, '20241', str(k), *fs], timeout=3000); return n, feat, '' if r.returncode == 0 and 'inputs' in r.stdout else (r.stderr[:900] or r.stdout)
    for n, feat, bad in pmap(one, jobs): c.test(n, feat, bad)
def builds(c):
    b, err = configure('debug'); c.test('gcc_debug', 'BUILD', err)
    b, err = configure('release', '-DCMAKE_CXX_COMPILER=clang++', name='clang'); c.test('clang_release', 'BUILD', err)
    if not err:
        r = subprocess.run([b + '/tarotest'], capture_output=True, text=True); c.test('clang_unit_tests', 'BUILD', '' if r.returncode == 0 else r.stderr[:800]); d = c.dir('clang'); bad = []
        for n in sorted(os.listdir(ROOT + '/samples')):
            p, i = f'{ROOT}/samples/{n}/{n}.xml', f'{ROOT}/samples/{n}/input.xml'; out = []
            for tag, t in (('g', c.build), ('c', b)):
                os.makedirs(f'{d}/{n}{tag}'); subprocess.run([t + '/taroc', p, '-o', f'{d}/{n}{tag}/app']); subprocess.run([f'{d}/{n}{tag}/app', '--input', i, '--trace', f'{d}/{n}{tag}/t', '--state', f'{d}/{n}{tag}/s', '--frames', f'{d}/{n}{tag}', '--quiet']); out.append((read(f'{d}/{n}{tag}/t'), read(f'{d}/{n}{tag}/s'), [(f, read(f'{d}/{n}{tag}/{f}', 'rb')) for f in sorted(os.listdir(f'{d}/{n}{tag}')) if f.endswith('.png')]))
            if out[0] != out[1]: bad.append(n)
        c.test('gcc_and_clang_builds_give_the_same_results', 'BUILD DET-RUN', bad)
    b, err = asan_build(); c.test('sanitizer_build', 'BUILD', err)
    if not err:
        os.environ['ASAN_OPTIONS'] = 'detect_leaks=0'; r = subprocess.run([b + '/tarotest'], capture_output=True, text=True); c.test('unit_tests_under_sanitizers', 'SANITIZE', '' if r.returncode == 0 else r.stderr[:900])
        d = c.dir('asan'); bad = []; write(f'{d}/m.xml', MAIN)
        def one(p):
            n = os.path.basename(p)[:-3]; write(f'{d}/{n}.xml', wrap(read(p))); o = []
            for x in ([b + '/taroi', f'{d}/{n}.xml', '--input', d + '/m.xml', '--quiet'], [b + '/taroc', f'{d}/{n}.xml', '-o', f'{d}/{n}.app']):
                r = subprocess.run(x, capture_output=True, text=True, timeout=600)
                if r.returncode: o.append(f'{n}: {r.stderr[:400]}')
            return o
        for o in pmap(one, sorted(glob.glob(ROOT + '/tests/conf/*.py'))): bad += o
        for n in sorted(os.listdir(ROOT + '/samples')):
            r = subprocess.run([b + '/taroi', f'{ROOT}/samples/{n}/{n}.xml', '--input', f'{ROOT}/samples/{n}/input.xml', '--frames', d, '--quiet'], capture_output=True, text=True)
            if r.returncode: bad.append(f'{n}: {r.stderr[:400]}')
        c.test('compiler_and_interpreter_under_sanitizers', 'SANITIZE', '\n'.join(bad[:3]))
def coverage(c):
    b, err = configure('cov')
    if err: return c.test('build', 'COVERAGE', err)
    for f in glob.glob(b + '/**/*.gcda', recursive=True): os.remove(f)
    r = subprocess.run([sys.executable, ROOT + '/tests/run.py', '--build', b, '--quick', '--suites', 'unit,xmlconf,parseconf,reject,infer,pyconf,num,path,taro,limits,samples,random,encode,cli,golden,fonts,reserved,image,replay,live,differ,arm,armlang,scientific,calendar,life,addressbook'], capture_output=True, text=True, timeout=9000); by = {}
    for g in glob.glob(b + '/CMakeFiles/taro*.dir/src/**/*.gcda', recursive=True):
        m = re.search(r'\.dir/src/(\w+)/([\w]+)\.cpp\.gcda', g); o = subprocess.run(['gcov', '-bn', g], capture_output=True, text=True, cwd=b).stdout
        q = re.search(r"File '[^']*src/%s/%s\.cpp'\nLines executed:([\d.]+)%% of (\d+)\nBranches executed:[\d.]+%% of (\d+)\nTaken at least once:([\d.]+)%%" % (m[1], m[2]), o)
        if q: by.setdefault(m[1], {}).setdefault(m[2], []).append((float(q[1]), int(q[2]), float(q[4]), int(q[3])))
    rep = []; low = []
    for comp, fs in sorted(by.items()):
        best = [max(v) for v in fs.values()]; tot = sum(x[1] for x in best); cov = sum(x[0] * x[1] for x in best) / max(1, tot); br = sum(x[2] * x[3] for x in best) / max(1, sum(x[3] for x in best)); rep.append(f'{comp:8} {cov:5.1f}% of {tot} lines, {br:5.1f}% of branches')
        c.test('component_' + comp, 'COVERAGE', '' if cov >= 90 else f'{cov:.1f}% of lines, below 90%')
    write(c.build + '/coverage.txt', '\n'.join(rep) + '\n'); c.test('every_component_measured', 'COVERAGE', sorted(set(os.listdir(ROOT + '/src')) - set(by))); c.test('suites_pass_in_the_coverage_build', 'COVERAGE', '' if r.returncode == 0 else r.stdout[-800:])
SUITES = {'unit': unit, 'trace': trace, 'faults': faults, 'fuzz': fuzz, 'builds': builds, 'coverage': coverage}

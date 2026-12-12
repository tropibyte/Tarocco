"""Shared plumbing for the test suites. Python is used by tests only, as an independent oracle and driver."""
import concurrent.futures as cf, os, shutil, subprocess, sys, time
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
class Ctx:
    def __init__(s, build, quick=False, fault=None, soak=0):
        s.build = os.path.abspath(build); s.quick = quick; s.fault = fault; s.soak = soak; s.count = 0
        s.work = os.path.join(s.build, 'work' + ('-' + fault if fault else '')); os.makedirs(s.work, exist_ok=True); s.results = {}; s.fails = 0; s.suite = ''
        s.fa = []
        if fault: os.environ['TARO_FAULT'] = fault
    def tool(s, n): return os.path.join(s.build, n)
    def run(s, args, stdin=None, timeout=0, env=None, cwd=None, text=True):
        limit = timeout or (30 if s.fault else 300)
        try: return subprocess.run(args, input=stdin, capture_output=True, text=text, timeout=limit, env=env, cwd=cwd)
        except subprocess.TimeoutExpired: return subprocess.CompletedProcess(args, 124, '' if text else b'', f'timed out after {limit} s' if text else b'')
    def taroc(s, *a): return s.run([s.tool('taroc'), *a, *s.fa])
    def taroi(s, *a): return s.run([s.tool('taroi'), *a, *s.fa])
    def app(s, path, *a, **k): return s.run([path, *a, *s.fa], **k)
    def dir(s, name):
        d = os.path.join(s.work, name); shutil.rmtree(d, ignore_errors=True); os.makedirs(d); return d
    def test(s, name, feats, problem):
        """problem: '' or None when the test passes, otherwise the reason."""
        ok = not problem; s.results.setdefault(s.suite, []).append(f"{'PASS' if ok else 'FAIL'} {s.suite}.{name} {feats}")
        if not ok:
            s.fails += 1
            print(f'FAIL {s.suite}.{name}: {str(problem)[:1500]}', flush=True)
    def save(s):
        d = os.path.join(s.build, 'results'); os.makedirs(d, exist_ok=True)
        for k, v in s.results.items(): open(os.path.join(d, k + '.txt'), 'w').write('\n'.join(v) + '\n')
def pmap(f, xs, n=4):
    with cf.ThreadPoolExecutor(n) as ex: return list(ex.map(f, xs))
def read(p, mode='r'):
    with open(p, mode) as f: return f.read()
def write(p, t):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'wb' if isinstance(t, bytes) else 'w') as f: f.write(t)
def esc(s): return s.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')
def wrap(script): return f'<stack format="1" name="T" width="200" height="100"><script>\n{esc(script)}</script><background id="b"/><card id="c" name="c" background="b"/></stack>'
MAIN = '<input format="1"><send target="T" message="main"/></input>'
def no_hash(t): return '\n'.join(l for l in t.split('\n') if not l.startswith('= '))
def first_diff(a, b, la='expected', lb='actual'):
    A, B = a.split('\n'), b.split('\n')
    for i in range(max(len(A), len(B))):
        x = A[i] if i < len(A) else '<end>'; y = B[i] if i < len(B) else '<end>'
        if x != y: return f'line {i+1}: {la} {x!r}, {lb} {y!r}'
    return ''
def engines(c, project, inp, d, extra=(), gc=True, frames=True, check=True):
    """Run interpreter, compiled binary and GC-stress binary. Returns (problem, trace, state)."""
    os.makedirs(d, exist_ok=True); opts = ['--input', inp, '--quiet', *extra]
    fi, fb = os.path.join(d, 'fi'), os.path.join(d, 'fb')
    for f in (fi, fb): shutil.rmtree(f, ignore_errors=True); os.makedirs(f)
    r = c.taroi(project, *opts, '--trace', d + '/i.t', '--state', d + '/i.s', '--frames', fi, *(['--check-types'] if check else []))
    if r.returncode: return 'interpreter: ' + r.stderr[:600], '', ''
    r = c.taroc(project, '-o', d + '/app')
    if r.returncode: return 'compiler: ' + r.stderr[:600], '', ''
    runs = [('b', [])] + ([('g', ['--gc-stress'])] if gc else [])
    t, s = read(d + '/i.t'), read(d + '/i.s')
    for tag, more in runs:
        r = c.app(d + '/app', *opts, '--trace', f'{d}/{tag}.t', '--state', f'{d}/{tag}.s', '--frames', fb, *more)
        if r.returncode: return f'binary ({tag}) exit {r.returncode}: {r.stderr[:300]}', t, s
        if read(f'{d}/{tag}.t') != t: return f'trace ({tag}): ' + first_diff(t, read(f'{d}/{tag}.t'), 'interpreter', 'binary'), t, s
        if read(f'{d}/{tag}.s') != s: return f'state ({tag}): ' + first_diff(s, read(f'{d}/{tag}.s'), 'interpreter', 'binary'), t, s
        if frames:
            for f in os.listdir(fi):
                if read(fi + '/' + f, 'rb') != read(fb + '/' + f, 'rb'): return f'frame {f} differs between engines', t, s
    os.remove(d + '/app'); return '', t, s

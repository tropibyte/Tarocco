import glob, os, random, re, struct, subprocess, sys
from lib import *
def encode(c):
    t = c.taroc('--dump=encoder').stdout.strip().split('\n'); d = c.dir('encode'); code = b''; want = []
    for l in t: h, w = l.split('\t'); want.append((len(code), len(h) // 2, w)); code += bytes.fromhex(h)
    write(d + '/c.bin', code); r = c.run(['objdump', '-D', '-b', 'binary', '-m', 'i386:x86-64', '-M', 'intel', '--insn-width=16', d + '/c.bin']); got = {}
    for l in r.stdout.split('\n'):
        m = re.match(r'\s*([0-9a-f]+):\t([0-9a-f ]+)\t(.*)', l)
        if m: got[int(m[1], 16)] = (len(m[2].split()), re.sub(r'\s+', ' ', m[3].split('#')[0]).strip())
    bad = []
    for off, n, w in want:
        g = got.get(off)
        w2 = re.sub(r'^(jmp|call|j\w+) 0x(\d+)$', lambda m: f'{m[1]} 0x{off + n:x}', w); neg = re.match(r'(add|or|and|sub|xor|cmp) (\w+),0xffff', w)
        if g is None or g[0] != n or g[1] != w2: bad.append(f'at {off}: wanted {w2!r} ({n} bytes), objdump says {g}')
    c.test('every_form_matches_objdump', 'X64-ENC', '\n'.join(bad[:6])); c.test('form_count', 'X64-ENC', '' if len(want) > 8000 else f'only {len(want)} forms')
AUDIT_SRC = '''# zebra_comment_marker
import math
quokka_script_var = 3
class Wombat:
    """aardvark_docstring"""
    def __init__(self, numbat_param: int):
        self.v = numbat_param
def main():
    platypus_local = quokka_script_var + 1
    w = Wombat(platypus_local)
    echidna_other = [w.v * i for i in range(3)]
    print("visible_text", echidna_other, platypus_local OP 2)
'''
def elf_of(p):
    b = read(p, 'rb'); phoff = struct.unpack_from('<Q', b, 32)[0]; n = struct.unpack_from('<H', b, 56)[0]; shnum = struct.unpack_from('<H', b, 60)[0]; ph = [struct.unpack_from('<IIQQQQQQ', b, phoff + 56 * i) for i in range(n)]; return b, ph, shnum
PT_LOAD, PT_DYNAMIC, PT_INTERP = 1, 2, 3
def check_static(p):
    b, ph, shnum = elf_of(p); bad = []
    if any(x[0] == PT_INTERP for x in ph): bad.append('has PT_INTERP')
    if any(x[0] == PT_DYNAMIC for x in ph): bad.append('has a dynamic section')
    if any(x[0] == PT_LOAD and x[1] & 3 == 3 for x in ph): bad.append('has a segment that is both writable and executable')
    if any(x[0] == 0x6474e551 and x[1] & 1 for x in ph): bad.append('executable stack')
    if shnum: bad.append('has section headers or symbols')
    return bad
def check_text(p, words): b = read(p, 'rb'); return [w for w in words if w.encode() in b]
def segment(p, va): b, ph, _ = elf_of(p); return next(b[x[2]:x[2] + x[5]] for x in ph if x[0] == PT_LOAD and x[3] == va)
ALLOWED = {'execve', 'arch_prctl', 'brk', 'close', 'exit_group', 'fstat', 'newfstatat', 'getrandom', 'mmap', 'mprotect', 'munmap', 'mremap', 'open', 'openat', 'prlimit64', 'read', 'readlinkat', 'readlink', 'rseq', 'set_robust_list', 'set_tid_address', 'write', 'lseek', 'madvise', 'rt_sigprocmask', 'futex', 'exit'}
def check_syscalls(c, cmd, d):
    r = c.run(['strace', '-f', '-o', d + '/st', *cmd]); bad = []; ex = 0
    for l in read(d + '/st').split('\n'):
        m = re.match(r'\d+\s+(\w+)\((.*)', l)
        if not m: continue
        if m[1] not in ALLOWED: bad.append(m[1])
        if m[1] == 'execve': ex += 1
        if m[1] in ('mmap', 'mprotect') and 'PROT_EXEC' in m[2]: bad.append('executable ' + m[1])
    if ex != 1: bad.append(f'{ex} execve calls')
    return sorted(set(bad))
WORDS = ['zebra_comment_marker', 'platypus_local', 'echidna_other', 'aardvark_docstring', 'numbat_param', 'def main', 'import math', 'for i in range']
def audit(c):
    d = c.dir('audit'); write(d + '/T.xml', wrap(AUDIT_SRC.replace('OP', '+'))); write(d + '/U.xml', wrap(AUDIT_SRC.replace('OP', '-'))); write(d + '/m.xml', MAIN); r = c.taroc(d + '/T.xml', '-o', d + '/app'); r2 = c.taroc(d + '/U.xml', '-o', d + '/app2')
    if r.returncode: return c.test('builds', 'AUDIT-1', r.stderr)
    c.test('static_and_write_xor_execute', 'AUDIT-1', check_static(d + '/app'))
    mp = read(c.tool('tarort.map')) if os.path.exists(c.tool('tarort.map')) else ''; objs = set(re.findall(r'(lib\w+\.a)\(', mp)); bad = sorted(o for o in objs if o in ('libtarolang.a', 'libtarointerp.a', 'libtaroback.a', 'libtarostack.a')); c.test('no_front_end_or_interpreter_linked', 'AUDIT-2', bad or ('' if 'libtaroworld.a' in objs else 'link map not understood'))
    c.test('no_script_text', 'AUDIT-3', check_text(d + '/app', WORDS)); c.test('literals_are_present', 'AUDIT-3', '' if check_text(d + '/app', ['visible_text']) else 'string literal missing: the check above would prove nothing')
    j = d + '/jail'; os.makedirs(j); shutil.copy(d + '/app', j + '/app'); shutil.copy(d + '/m.xml', j + '/m.xml'); r = c.run(['bwrap', '--unshare-all', '--bind', j, '/', '/app', '--input', '/m.xml']); c.test('runs_in_an_empty_filesystem', 'AUDIT-4', '' if r.stdout == 'visible_text [0, 4, 8] 6\n' else f'{r.returncode} {r.stdout!r} {r.stderr[:200]}')
    c.test('system_calls_on_allow_list', 'AUDIT-5', check_syscalls(c, [d + '/app', '--input', d + '/m.xml', '--trace', d + '/t', '--state', d + '/s'], d))
    c.test('operator_changes_code_not_only_data', 'AUDIT-6', '' if segment(d + '/app', 0x10000000) != segment(d + '/app2', 0x10000000) else 'code segments identical')
    # each check must be able to fail: feed it deliberately bad programs
    write(d + '/bad.cpp', '#include <cstdio>\n#include <cstdlib>\n#include <sys/mman.h>\nconst char* script = "def main(): platypus_local = 1";\nint main(){ puts(script); void* p = mmap(0, 4096, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0); (void)p; return system("true"); }\n'); c.run(['g++', d + '/bad.cpp', '-o', d + '/bad']); miss = []
    if not check_static(d + '/bad'): miss.append('static')
    if not check_text(d + '/bad', WORDS): miss.append('text')
    if not check_syscalls(c, [d + '/bad'], d): miss.append('syscalls')
    os.remove(j + '/app'); shutil.copy(d + '/bad', j + '/app')
    if c.run(['bwrap', '--unshare-all', '--bind', j, '/', '/app']).returncode == 0: miss.append('jail')
    b = bytearray(read(d + '/app', 'rb')); phoff = struct.unpack_from('<Q', b, 32)[0]
    for i in range(struct.unpack_from('<H', b, 56)[0]):
        if struct.unpack_from('<IIQQ', b, phoff + 56 * i)[3] == 0x10000000: struct.pack_into('<I', b, phoff + 56 * i + 4, 7)
    write(d + '/wx', bytes(b))
    if not any('writable' in x for x in check_static(d + '/wx')): miss.append('w^x')
    c.test('the_audit_catches_bad_binaries', 'AUDIT-1 AUDIT-3 AUDIT-4 AUDIT-5 TEST-SELF', miss)
    r = c.run([c.tool('tarort')]); c.test('bare_runtime_explains_itself', 'ELF-LINK CLI', '' if r.returncode == 2 and 'bare runtime' in r.stderr else f'{r.returncode} {r.stderr}')
def determinism(c):
    d = c.dir('det'); n = 'museum'; p = f'{ROOT}/samples/{n}/{n}.xml'; inp = f'{ROOT}/samples/{n}/input.xml'; c.taroc(p, '-o', d + '/a1'); os.makedirs(d + '/sub/dir'); shutil.copytree(f'{ROOT}/samples/{n}', d + '/sub/dir/' + n); r = c.run([c.tool('taroc'), n + '/' + n + '.xml', '-o', d + '/a2', *c.fa], cwd=d + '/sub/dir'); c.taroc(p, '-o', d + '/a3')
    c.test('same_input_same_binary', 'ELF-REPRO', '' if read(d + '/a1', 'rb') == read(d + '/a3', 'rb') else 'differs'); c.test('path_of_the_project_does_not_matter', 'ELF-REPRO', '' if read(d + '/a1', 'rb') == read(d + '/a2', 'rb') else 'differs')
    def go(tag, cmd, env=None, cwd=None):
        os.makedirs(f'{d}/f{tag}', exist_ok=True); r = c.run([*cmd, '--input', inp, '--trace', f'{d}/t{tag}', '--state', f'{d}/s{tag}', '--frames', f'{d}/f{tag}', '--quiet'], env=env, cwd=cwd); return (r.returncode, read(f'{d}/t{tag}') if os.path.exists(f'{d}/t{tag}') else r.stderr, read(f'{d}/s{tag}') if os.path.exists(f'{d}/s{tag}') else '', {f: read(f'{d}/f{tag}/{f}', 'rb') for f in sorted(os.listdir(f'{d}/f{tag}'))})
    base = go('0', [d + '/a1']); E = dict(os.environ); var = {
        'empty_environment': ([d + '/a1'], {}, None), 'odd_environment': ([d + '/a1'], {**E, 'LANG': 'de_DE.UTF-8', 'LC_ALL': 'tr_TR.UTF-8', 'TZ': 'Asia/Tokyo', 'HOME': '/nowhere', 'X' * 100: 'y' * 5000}, None), 'no_address_randomisation': (['setarch', '-R', d + '/a1'], None, None), 'cpu_features_off': ([d + '/a1'], {**E, 'GLIBC_TUNABLES': 'glibc.cpu.hwcaps=-AVX,-AVX2,-AVX512F,-FMA,-FMA4,-SSE4_1,-SSE4_2,-SSSE3,-BMI1,-BMI2,-ERMS,-MOVBE,-AVX_Usable,-AVX2_Usable,-FMA_Usable'}, None), 'other_folder': ([d + '/a1'], None, '/'), 'second_run': ([d + '/a1'], None, None), 'interpreter': ([c.tool('taroi'), p, *c.fa], None, None), 'interpreter_odd_environment': ([c.tool('taroi'), p, *c.fa], {'LC_ALL': 'tr_TR.UTF-8'}, None)}
    for k, (cmd, env, cwd) in var.items(): c.test(k, 'DET-RUN', '' if go(k, cmd, env, cwd) == base and base[0] == 0 else 'result differs')
    # the same variations for samples that paint, compute and use dates
    for n in ('paintbox', 'calendar', 'scientific', 'addressbook'):
        p2 = f'{ROOT}/samples/{n}/{n}.xml'; inp = f'{ROOT}/samples/{n}/input.xml'; c.taroc(p2, '-o', d + '/b1'); b0 = go(n, [d + '/b1']); bad = []
        for k, (cmd, env, cwd) in var.items():
            if go(n + k, [x if x != d + '/a1' else d + '/b1' for x in [q if q != p else p2 for q in cmd]], env, cwd) != b0 or b0[0]: bad.append(k)
        c.test('every_variation_of_' + n, 'DET-RUN', bad)
    # mathematics gives the same bits with CPU features masked
    src = 'import math\nout: list[float] = []\ndef main():\n    h = 0\n    for i in range(1, 3000):\n        x = i * 0.717\n        out.append(math.sin(x) + math.exp(x / 100) * math.log(x) + math.atan(x) ** 1.37 + math.cos(x * 1e10))\n    print(out[-1], sum(out, 0.0))\n'; write(d + '/M.xml', wrap(src)); write(d + '/m.xml', MAIN); c.taroc(d + '/M.xml', '-o', d + '/mm'); a = c.app(d + '/mm', '--input', d + '/m.xml').stdout; b = c.app(d + '/mm', '--input', d + '/m.xml', env={'GLIBC_TUNABLES': 'glibc.cpu.hwcaps=-FMA,-AVX2,-FMA4,-AVX2_Usable,-FMA_Usable'}).stdout; c.test('mathematics_ignores_cpu_features', 'NUM-MATH DET-RUN', '' if a and a == b else f'{a!r} {b!r}')
    r = c.run(['objdump', '-d', '--no-show-raw-insn', c.tool('libtarobase.a')]); c.test('no_fused_multiply_add', 'DET-RUN NUM-MATH', 'fma instruction found' if re.search(r'vfn?m(add|sub)', r.stdout) else ('' if 'mulsd' in r.stdout else 'disassembly not understood'))
def cli(c):
    d = c.dir('cli'); write(d + '/T.xml', wrap('def main():\n    print("hi")\n')); write(d + '/m.xml', MAIN); write(d + '/bad.xml', '<stack/>'); write(d + '/badin.xml', '<input format="1"><zap/></input>'); c.taroc(d + '/T.xml', '-o', d + '/app'); H, I, A = c.tool('taroc'), c.tool('taroi'), d + '/app'
    cases = [('taroc no arguments', [H], 2, 'usage'), ('taroc unknown option', [H, '--zap'], 2, 'usage'), ('taroc no output', [H, d + '/T.xml'], 2, 'usage'), ('taroc two inputs', [H, 'a', 'b', '-o', 'c'], 2, 'usage'), ('taroc missing file', [H, d + '/none.xml', '-o', d + '/x'], 1, 'S040'), ('taroc bad stack', [H, d + '/bad.xml', '-o', d + '/x'], 1, 'S009'), ('taroc unwritable', [H, d + '/T.xml', '-o', '/nonexistent/x'], 3, 'cannot write'), ('taroc check', [H, '--check', d + '/T.xml'], 0, ''), ('taroi no arguments', [I], 2, 'usage'), ('taroi bad stack', [I, d + '/bad.xml'], 1, 'S009'), ('taroi unknown option', [I, d + '/T.xml', '--zap'], 2, 'unknown option'), ('app unknown option', [A, '--zap'], 2, 'unknown option'), ('app missing input', [A, '--input', d + '/none.xml'], 2, 'cannot read'), ('app bad input', [A, '--input', d + '/badin.xml'], 2, 'I003'), ('app bad scale', [A, '--scale', '9'], 2, '--scale'), ('app bad steps', [A, '--max-steps', 'x'], 2, '--max-steps'), ('app unwritable trace', [A, '--trace', '/nonexistent/t'], 2, 'cannot write'), ('app runs without input', [A], 0, ''), ('app prints', [A, '--input', d + '/m.xml'], 0, 'hi'), ('app quiet', [A, '--input', d + '/m.xml', '--quiet'], 0, ''), ('taroi prints', [I, d + '/T.xml', '--input', d + '/m.xml'], 0, 'hi')]
    for n, cmd, code, text in cases:
        r = c.run(cmd); o = r.stdout + r.stderr; c.test(n.replace(' ', '_'), 'CLI', '' if r.returncode == code and (text in o if text else True) and not (n.endswith('quiet') and o) else f'exit {r.returncode}, output {o[:200]!r}')
    for k in ('tokens', 'ast', 'types', 'path', 'ir', 'asm', 'canonical', 'scripts', 'c14n', 'encoder', 'encoder-a64'): r = c.run([H, '--dump=' + k, d + '/T.xml'], text=False); c.test('dump_' + k, 'CLI IR-LOWER' if k == 'ir' else 'CLI', '' if r.returncode == 0 and (r.stdout or k == 'path') else f'{r.returncode} {r.stderr[:200]}')
    t = c.taroc(d + '/T.xml', '-o', d + '/app'); os.chmod(d + '/app', 0o644); c.taroc(d + '/T.xml', '-o', d + '/app'); c.test('output_is_executable_again', 'CLI', '' if os.access(d + '/app', os.X_OK) else 'not executable')
    ex = re.findall(r'```xml\n(.*?)```', read(ROOT + '/Architecture.MD'), re.S); write(d + '/doc.xml', ex[0]); r = c.taroc(d + '/doc.xml', '-o', d + '/doc'); write(d + '/docin.xml', '<input format="1"><click x="70" y="140"/><click x="400" y="260"/></input>'); q = c.app(d + '/doc', '--input', d + '/docin.xml', '--state', d + '/docs.xml') if r.returncode == 0 else None; c.test('example_in_the_architecture_document_works', 'STK-LOAD CLI', r.stderr or ('' if '<text card="c1">1</text>' in read(d + '/docs.xml') and 'card="Counter/c2"' in read(d + '/docs.xml') else 'unexpected state'))
    r = c.taroc('--dump=ir', ROOT + '/samples/calculator/calculator.xml').stdout; want = ['trypush', 'landing', 'callv', 'calldirect', 'getfield', 'setfield', 'loadvar', 'storevar', 'setpos', 'taro_raise', 'taro_list_append']; c.test('ir_of_a_real_program', 'IR-LOWER', [w for w in want if w not in r])
def deps(c):
    bad = []; rules = {'rt': ['lang', 'ir', 'x64', 'elf', 'interp', 'stack'], 'world': ['lang', 'ir', 'x64', 'elf', 'interp', 'stack', 'rt', 'render', 'app'], 'render': ['lang', 'ir', 'x64', 'elf', 'interp', 'stack', 'rt', 'app'], 'app': ['lang', 'ir', 'x64', 'elf', 'interp', 'stack', 'rt'], 'interp': ['ir', 'x64', 'elf', 'rt'], 'raster': ['xml', 'world', 'lang', 'stack', 'rt', 'app', 'render'], 'xml': ['world', 'lang', 'stack'], 'base': ['xml', 'world', 'lang', 'stack', 'text'], 'text': ['world', 'lang', 'stack', 'xml']}
    for k, no in rules.items():
        for f in glob.glob(f'{ROOT}/src/{k}/*'):
            for m in re.findall(r'#include "(\w+)/([\w.]+)"', read(f)):
                if m[0] in no: bad.append(f'{os.path.relpath(f, ROOT)} includes {m[0]}/{m[1]}')
    if any('sema.h' in read(f) for f in glob.glob(ROOT + '/src/interp/*')): bad.append('the interpreter sees inferred types')
    c.test('layers_do_not_leak', 'DEP-RULES', bad)
    ext = [os.path.relpath(f, ROOT) for f in glob.glob(ROOT + '/src/**/*', recursive=True) + glob.glob(ROOT + '/tools/*') if os.path.isfile(f) and not f.endswith(('.cpp', '.h', '.def'))]; c.test('product_sources_are_cpp', 'DEP-RULES', ext)
    inc = set(); [inc.update(re.findall(r'#include <([\w./]+)>', read(f))) for f in glob.glob(ROOT + '/src/**/*.*', recursive=True) + glob.glob(ROOT + '/tools/*')]; std = {'algorithm', 'charconv', 'cstddef', 'cstdint', 'cstdio', 'cstdlib', 'cstring', 'deque', 'functional', 'map', 'memory', 'set', 'string', 'string_view', 'unordered_map', 'vector', 'elf.h', 'sys/mman.h', 'sys/stat.h', 'pthread.h', 'unistd.h', 'dirent.h', 'csignal', 'ctime', 'cerrno', 'cmath', 'sys/auxv.h', 'sys/syscall.h', 'iostream', 'fcntl.h', 'poll.h', 'signal.h', 'sys/socket.h', 'sys/un.h', 'sys/wait.h', 'time.h'}; c.test('only_standard_headers', 'DEP-RULES', sorted(inc - std))
    r = c.run(['ldd', c.tool('taroc')]).stdout; libs = set(re.findall(r'(lib[\w+]+)', r)); c.test('compiler_links_only_the_standard_library', 'DEP-RULES', sorted(libs - {'libstdc++', 'libm', 'libgcc_s', 'libc', 'lib64', 'lib'} - {'ld'}))
SUITES = {'encode': encode, 'audit': audit, 'determinism': determinism, 'cli': cli, 'deps': deps}

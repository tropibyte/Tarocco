"""Android: the same suites again, with the compiler producing Android programs. 64-bit ARM runs in our own emulator (taroarm), x86-64 directly on this machine."""
import glob, os, random, re, struct, subprocess, sys
from lib import *
import suite_run, suite_image, suite_bin
def ndk(c):
    m = re.search(r'^TARO_NDK:PATH=(.+)$', read(c.build + '/CMakeCache.txt'), re.M) if os.path.exists(c.build + '/CMakeCache.txt') else None; return m[1] if m and os.path.isdir(m[1]) else ''
def llvm(c, tool): return f'{ndk(c)}/toolchains/llvm/prebuilt/linux-x86_64/bin/{tool}'
def machine(p):
    try:
        with open(p, 'rb') as f: b = f.read(20)
        return struct.unpack_from('<H', b, 18)[0] if b[:4] == b'\x7fELF' and len(b) == 20 else 0
    except OSError: return 0
class Other(Ctx):
    """A context whose compiler builds for another target. Programs for ARM are started through the emulator."""
    def __init__(s, c, target, feat, quick=True):
        s.__dict__.update(c.__dict__); s.base = c; s.target = target; s.feat = feat; s.work = f'{c.work}/{target}'; os.makedirs(s.work, exist_ok=True); s.quick = quick; s.prefix = ''; s.n = 0
    def taroc(s, *a): return super().taroc(*a, *([f'--target={s.target}'] if '-o' in a else []))
    def run(s, args, stdin=None, timeout=0, env=None, cwd=None, text=True):
        if machine(args[0]) == 183: args = [s.tool('taroarm'), *args]
        if args[0] == s.tool('taroc') and '-o' in args and not any(str(x).startswith('--target') for x in args): args = [*args, f'--target={s.target}']
        return super().run(args, stdin, timeout or 1200, env, cwd, text)
    def test(s, name, feats, problem): s.base.test(f'{s.prefix}_{name}', s.feat, problem); s.n += 1
    def also(s, name, fn, quick=None):
        s.prefix = name; q = s.quick; s.quick = q if quick is None else quick; fn(s); s.quick = q
def arm(c):
    """Encoder, emulator and our own C++ on 64-bit ARM, each against something that is not ours."""
    d = c.dir('arm'); D = llvm(c, 'llvm-objdump'); cc = llvm(c, 'clang'); r = c.run(['ninja', '-C', c.build, 'android_tests'], timeout=900); c.test('our_tests_build_for_arm', 'A64-RT BUILD', '' if r.returncode == 0 else r.stdout[-900:])
    # every instruction form the compiler can emit, read back by LLVM
    t = [l.split('\t') for l in c.taroc('--dump=encoder-a64').stdout.strip().split('\n')]; code = b''.join(bytes.fromhex(h) for h, _ in t); write(d + '/c.s', '.text\n' + ''.join(f'.inst {int.from_bytes(code[k:k + 4], "little"):#x}\n' for k in range(0, len(code), 4))); c.run([cc, '--target=aarch64-linux-android26', '-c', d + '/c.s', '-o', d + '/c.o']); got = {}
    for l in c.run([D, '-d', d + '/c.o']).stdout.split('\n'):
        m = re.match(r'\s*([0-9a-f]+): ([0-9a-f]{8})\s+(.*)', l)
        if m: got[int(m[1], 16)] = re.sub(r'\s+', ' ', re.split(r'\s+(?://|<)', m[3])[0]).strip()
    bad = []; at = 0
    for h, w in t:
        n = len(h) // 8; g = [got.get(at + 4 * k, '?') for k in range(n)]
        if w[0] == '=':                # a constant: run the moves
            v = 0
            for q in g:
                m = re.match(r'mov x4, #(-?0x[0-9a-f]+|-?\d+)$', q); k = re.match(r'movk x4, #(0x[0-9a-f]+)(?:, lsl #(\d+))?$', q)
                if m: v = int(m[1], 0) & (1 << 64) - 1
                elif k: s = int(k[2] or 0); v = v & ~(0xFFFF << s) | int(k[1], 0) << s
                else: v = -1
            if v != int(w[1:]) & (1 << 64) - 1: bad.append(f'{w}: {g}')
        else:
            w2 = re.sub(r'@(-?0x[0-9a-f]+)', lambda m: hex(at + int(m[1], 0) & (1 << 64) - 1), w); g2 = g[0]
            if n != 1 or g2 != w2: bad.append(f'wanted {w2!r}, LLVM says {g2!r}')
        at += len(h) // 2
    c.test('every_form_matches_llvm', 'A64-ENC', bad[:5]); c.test('form_count', 'A64-ENC', '' if len(t) > 12000 else f'only {len(t)} forms')
    # the emulator names every instruction of a whole program as LLVM does
    alias = {'ror': {'extr', 'rorv'}, 'lsl': {'ubfm', 'lslv'}, 'lsr': {'ubfm', 'lsrv'}, 'asr': {'sbfm', 'asrv'}, 'ubfx': {'ubfm'}, 'ubfiz': {'ubfm'}, 'sbfx': {'sbfm'}, 'sbfiz': {'sbfm'}, 'sxtb': {'sbfm'}, 'sxth': {'sbfm'}, 'sxtw': {'sbfm'}, 'uxtb': {'ubfm'}, 'uxth': {'ubfm'}, 'bfi': {'bfm'}, 'bfxil': {'bfm'}, 'mov': {'movz', 'movn', 'orr', 'dup', 'ins', 'umov'}}
    f = c.tool('tarotest-arm64'); ref = {}
    for l in c.run([D, '-d', '--no-show-raw-insn', '-M', 'no-aliases', '--mattr=+all', f]).stdout.split('\n'):
        m = re.match(r'\s*([0-9a-f]+):\s+(\S+)', l)
        if m: ref[int(m[1], 16)] = m[2]
    n = 0; bad = {}; rest = set()
    for l in c.run([c.tool('taroarm'), '--decode', f]).stdout.split('\n'):
        p = l.split()
        if len(p) != 2 or int(p[0], 16) not in ref: continue
        r = ref[int(p[0], 16)]; n += 1
        if p[1][0] == '!' or p[1] == 'udf': rest.add(r); continue            # not implemented, or not defined: it would stop there and say so
        if p[1] != r and p[1] not in alias.get(r, ()): bad[p[1], r] = l
    c.test('emulator_decodes_like_llvm', 'A64-EMU', [f'{v}: LLVM {k[1]}' for k, v in list(bad.items())[:5]] or ('' if n > 200000 else f'only {n} instructions')); c.test('what_is_missing_is_exotic', 'A64-EMU', sorted(rest & {'add', 'sub', 'adds', 'subs', 'ldp', 'stp', 'mul', 'madd', 'fadd', 'fmul', 'b', 'bl', 'csel', 'and', 'orr', 'fcmp', 'ubfm', 'sbfm', 'cbz', 'tbz', 'adrp'}))
    # our unit tests, built by the NDK: they check the emulator and the code against published values and reference routines at once
    r = c.run([c.tool('taroarm'), f, '--skip', 'fast_equals', '--skip', 'segments_are_round', '--skip', 'roundtrip_10000'], timeout=1200); m = re.search(r'unit: (\d+) tests, (\d+) failed', r.stdout); c.test('unit_tests_pass_on_arm', 'A64-EMU A64-RT', '' if r.returncode == 0 and m and int(m[1]) > 75 and m[2] == '0' else (r.stdout + r.stderr)[-900:])
    # number routines: the questions of the num suite, whose answers CPython has confirmed
    class Spy(Ctx):
        def __init__(s): s.__dict__.update(c.__dict__); s.asked = []; s.quick = True
        def run(s, args, stdin=None, **k):
            if args[0].endswith('taronum'): s.asked.append(stdin)
            return super().run(args, stdin, **k)
        def test(s, *a): pass
    spy = Spy(); suite_run.num(spy); bad = []; lines = 0
    for q in spy.asked:
        a = c.run([c.tool('taronum')], stdin=q, text=not isinstance(q, bytes)).stdout; b = c.run([c.tool('taroarm'), c.tool('taronum-arm64')], stdin=q, text=not isinstance(q, bytes)).stdout; lines += a.count('\n' if isinstance(a, str) else b'\n')
        if a != b: bad.append(first_diff(a, b, 'x86', 'ARM') if isinstance(a, str) else 'differ')
    c.test('numbers_are_the_same_bits_on_arm', 'A64-RT NUM-MATH', bad[:3] or ('' if lines > 5000 else f'only {lines} answers'))
    # the emulator refuses instead of guessing
    for n, src, want in (('undefined', '.word 0x00000000', 'undefined instruction'), ('exotic', 'casal x0, x1, [x2]', 'not implemented'), ('wild_jump', 'mov x0, #0x5000\nbr x0', 'which is not code'), ('wild_read', 'ldr x0, [xzr_]', 'touched'), ('system_call', 'mov x8, #9999\nsvc #0', 'system call 9999 not implemented')):
        write(f'{d}/{n}.s', '.arch armv8.1-a\n.global _start\n_start:\n' + src.replace('ldr x0, [xzr_]', 'mov x1, #16\nldr x0, [x1]') + '\n'); q = c.run([cc, '--target=aarch64-linux-android26', '-static', '-nostdlib', f'{d}/{n}.s', '-o', f'{d}/{n}']); r = c.run([c.tool('taroarm'), f'{d}/{n}']); c.test('stops_at_' + n, 'A64-EMU TEST-SELF', '' if r.returncode >= 97 and want in r.stderr else f'{q.stderr} {r.returncode} {r.stderr}')
    r = c.run([c.tool('taroarm'), c.tool('taroc')]); c.test('refuses_other_programs', 'A64-EMU CLI', '' if r.returncode == 2 and 'not a static 64-bit ARM' in r.stderr else r.stderr)
def layout(c, p, cpu):
    """What Android asks of a program: 64-bit, static, pages of 16 KB, nothing writable and executable."""
    bad = suite_bin.check_static(p); b, ph, _ = suite_bin.elf_of(p); L = [x for x in ph if x[0] == 1]
    if machine(p) != cpu: bad.append(f'processor {machine(p)}')
    for x in L:
        if x[7] < 16384 or x[2] % 16384 != x[3] % 16384: bad.append(f'segment at {x[3]:#x} is not aligned to 16 KB')
    if [x[3] for x in L] != sorted(x[3] for x in L): bad.append('segments are not in order of address')
    for u, v in zip(L, L[1:]):
        if (u[3] + u[6] + 16383) // 16384 * 16384 > v[3] // 16384 * 16384: bad.append(f'segments {u[3]:#x} and {v[3]:#x} share a 16 KB page')
    return bad
def armlang(c):
    """The language and the Tarocco cases on 64-bit ARM: every instruction the generator can emit."""
    o = Other(c, 'android-arm64', 'A64-GEN'); o.also('language', suite_run.pyconf); o.also('tarocco', suite_run.taro)
def android(c):
    """Both Android targets behave like the interpreter: same traces, states and frames."""
    for target, feat, cpu in (('android-arm64', 'A64-GEN', 183), ('android-x64', 'AND-X64', 62)):
        o = Other(c, target, feat); short = target[8:]; arm_ = short == 'arm64'; (arm_ or (o.also(short + '_language', suite_run.pyconf), o.also(short + '_tarocco', suite_run.taro))); o.also(short + '_path', suite_run.path); o.also(short + '_sample', lambda q: one_by_one(q)); o.also(short + '_random', suite_run.random_, quick=True if arm_ else c.quick); some = suite_image.samples; suite_image.samples = lambda: [n for n in some() if not arm_ or n in ('counter', 'museum', 'adventure')]; o.also(short + '_replay', suite_image.replay); suite_image.samples = some
        d = c.dir('and-' + short); app = d + '/app'; c.taroc(f'{ROOT}/samples/paintbox/paintbox.xml', '-o', app, '--target=' + target); c.test(short + '_layout', feat + ' AUDIT-1', layout(c, app, cpu)); a2 = d + '/app2'; c.taroc(f'{ROOT}/samples/paintbox/paintbox.xml', '-o', a2, '--target=' + target); c.test(short + '_reproducible', feat + ' ELF-REPRO', '' if read(app, 'rb') == read(a2, 'rb') else 'differs')
        m = read(c.tool(f'tarort-{target}.map')); c.test(short + '_holds_no_compiler', feat + ' AUDIT-2', [w for w in ('lang_', 'interp_', 'ir_', 'x64_', 'a64_', 'elf_') if f'src_{w}' in m] or ('' if 'src_rt_core' in m else 'the map is not understood'))
        run = [c.tool('taroarm')] if arm_ else []; r = c.run([*run, app, '--input', f'{ROOT}/samples/paintbox/input.xml', '--frames', d, '--quiet']); import suite_render as SR; man = SR.manifest(); bad = [k for k, v in man.items() if k.startswith('paintbox/') and SR.sha(f'{d}/{k.split("/")[1]}') != v] if r.returncode == 0 else r.stderr[:300]; c.test(short + '_golden_frames', feat + ' GOLDEN', bad)
    # images travel between Linux, both Android processors and the interpreter
    d = c.dir('and-img'); bad = []; eng = {}
    for n in ('adventure', 'tour'):
        p = f'{ROOT}/samples/{n}/{n}.xml'; i = f'{ROOT}/samples/{n}/input.xml'
        for t in ('linux-x64', 'android-x64', 'android-arm64'): c.taroc(p, '-o', f'{d}/{n}-{t}', '--target=' + t)
        E = {'interpreter': [c.tool('taroi'), p], 'linux': [f'{d}/{n}-linux-x64'], 'android-x64': [f'{d}/{n}-android-x64'], 'android-arm64': [c.tool('taroarm'), f'{d}/{n}-android-arm64']}; im = {}
        for k, cmd in E.items(): r = c.run([*cmd, '--input', i, '--save', f'{d}/{n}-{k}.img', '--quiet']); im[k] = read(f'{d}/{n}-{k}.img', 'rb') if r.returncode == 0 else r.stderr
        if len(set(im.values())) != 1: bad.append(f'{n}: images differ'); continue
        tr = {}
        for k, cmd in E.items(): c.run([*cmd, '--load', f'{d}/{n}-linux.img', '--trace', f'{d}/{k}.t', '--quiet']); tr[k] = read(f'{d}/{k}.t')
        if len(set(tr.values())) != 1: bad.append(f'{n}: loaded images differ')
    c.test('images_are_the_same_everywhere', 'A64-GEN AND-X64 IMG-CROSS', bad)
    r = c.taroc(f'{ROOT}/samples/counter/counter.xml', '-o', d + '/x', '--target=amiga'); c.test('unknown_target', 'CLI A64-GEN', '' if r.returncode == 2 and 'unknown target amiga' in r.stderr else r.stderr)
def one_by_one(c):
    """The samples: trace against the recorded one, then state and frames against the interpreter."""
    d = c.dir('samples')
    def one(n):
        p, i = f'{ROOT}/samples/{n}/{n}.xml', f'{ROOT}/samples/{n}/input.xml'; bad, t, s = engines(c, p, i, f'{d}/{n}', gc=False, check=False); return n, bad or first_diff(read(f'{ROOT}/samples/{n}/expected.txt'), t)
    for n, bad in pmap(one, sorted(os.listdir(ROOT + '/samples'))): c.test(n, '', bad)
# ---------------------------------------------------------------- the app around a stack
def sdk():
    r = next((x for x in (os.environ.get('ANDROID_HOME'), os.environ.get('ANDROID_SDK_ROOT'), '/opt/android-sdk') if x and glob.glob(x + '/build-tools/*') and glob.glob(x + '/platforms/android-*')), ''); key = lambda p: [int(q) for q in re.findall(r'\d+', os.path.basename(p))]
    return (max(glob.glob(r + '/build-tools/*'), key=key), max(glob.glob(r + '/platforms/android-*'), key=key)) if r else ('', '')
class Phone:
    """The real StackActivity, compiled against a small stand-in for Android, with Android x86-64 programs as its stacks."""
    def __init__(s, c, d, w, h, stacks):
        s.c, s.d = c, d; s.cls = d + '/classes'; s.lib = d + '/lib'; s.files = d + '/files'; [os.makedirs(x, exist_ok=True) for x in (s.cls, s.lib, s.files)]; s.size = f'{w}x{h}'; s.res = []
        r = c.run(['javac', '-nowarn', '-d', s.cls, *glob.glob(ROOT + '/android/**/*.java', recursive=True)]); s.err = r.stderr if r.returncode else ''
        for n, (p, size) in stacks.items(): r = c.taroc(p, '-o', f'{s.lib}/libstack_{n}.so', '--target=android-x64'); s.err += r.stderr; s.res.append(f'size_{n}={size}')
        s.res.insert(0, 'first_stack=' + next(iter(stacks)))
    def play(s, script): r = s.c.run(['java', '-cp', s.cls, 'tarocco.shell.Drive', s.lib, s.files, s.size, *s.res], stdin=script, timeout=240); return (r.stdout + ('' if r.returncode == 0 else f'!! exit {r.returncode} {r.stderr[-600:]}')).strip().split('\n')
def headless(c, p, events, scale, d, name, date=None):
    write(f'{d}/{name}.xml', f'<input format="1"{" date=" + chr(34) + date + chr(34) if date else ""}>{events}<snap name="{name}"/></input>'); r = c.taroi(p, '--input', f'{d}/{name}.xml', '--scale', str(scale), '--frames', d, '--trace', f'{d}/{name}.t', '--quiet'); c.run([c.tool('taroimg'), 'raw', f'{d}/{name}.png', f'{d}/{name}.raw']); return read(f'{d}/{name}.raw', 'rb') if r.returncode == 0 else r.stderr
PROBE = """said: list[str] = []
def key_down(key):
    said.append(key)
    forward()
def mouse_down():
    print("down", mouse_loc())
def mouse_up():
    print("up", target().name, mouse_loc())
    if target().name == "ask":
        print(ask("Your <name>?", "Ann & Bo"), answer("Pick", "One", "Two"), answer("Many", "a", "b", "c"))
    elif target().name == "boom":
        while True:
            pass
def mouse_leave():
    print("leave", target().name)
def close_field():
    print("text", repr(cd_field("F").text), len(said))
"""
def shell(c):
    d = c.dir('shell'); write(d + '/probe.xml', f'<stack format="1" name="Probe" width="300" height="200"><script>\n{esc(PROBE)}</script><background id="b"/><card id="c" name="c" background="b"><field id="f" name="F" rect="10,10,290,70" style="scrolling"/><button id="a" name="ask" rect="10,80,90,110"/><button id="x" name="plain" rect="100,80,190,110"/><field id="l" name="L" rect="10,120,290,190" style="scrolling" lock_text="true"><text>' + '\n'.join(f'line {k}' for k in range(30)) + '</text></field></card></stack>')
    S = lambda n: f'{ROOT}/samples/{n}/{n}.xml'; ph = Phone(c, d, 1280, 720, {'shelf': (S('shelf'), '860x640'), 'counter': (S('counter'), '480x300'), 'probe': (d + '/probe.xml', '300x200'), 'calendar': (S('calendar'), '960x640')}); c.test('builds', 'AND-SHELL', ph.err)
    if ph.err: return
    def tap(x, y, s, l, t): return f'tap {l + (x + .5) * s} {t + (y + .5) * s}\n'
    # 480x300 on 1280x720: scale 2.4, 64 pixels of margin left and right; the stack draws at twice its size
    T = lambda x, y: tap(x, y, 2.4, 64, 0); touch = lambda x, y: f'<mouse_down x="{x}" y="{y}"/><mouse_up x="{x}" y="{y}"/><mouse_move x="-1" y="-1"/>'
    o = ph.play('open counter\nsettle\n' + T(60, 140) * 3 + T(180, 140) + f'screen {d}/a.raw\n' + T(400, 260) + f'screen {d}/b.raw\ndestroy\n'); bad = [l for l in o if l.startswith('!!')]; want = headless(c, S('counter'), touch(60, 140) * 3 + touch(180, 140), 2, d, 'wa'); want2 = headless(c, S('counter'), touch(60, 140) * 3 + touch(180, 140) + touch(400, 260), 2, d, 'wb'); c.test('touches_show_the_headless_picture', 'AND-SHELL', bad or ('' if read(d + '/a.raw', 'rb') == want and read(d + '/b.raw', 'rb') == want2 and 'screen 960x600 at 64,0,1216,720' in o else o))
    # typing: the soft keyboard appears with the field, text goes in character by character, dialogs come back
    P = lambda x, y: tap(x, y, 3.6, 100, 0); o = ph.play('open probe\nsettle\n' + P(20, 20) + 'await keyboard on\ncommit Zoë & <co> "x" \\ 漢\ncommit \\nend😀\nerase 1\nkey 21 0\nkey 29 97\nkey 59 65 shift\nkey 29 97 ctrl\nkey 19 0 shift\nsettle\n' + P(295, 195) + 'await keyboard off\nawait probe: > text\nsettle\ndestroy\n'); line = next((l for l in o if '> text' in l), ''); w = "> text 'Zoë & <co> \"x\" \\\\ 漢\\nenaAd' "; c.test('typing_reaches_the_field', 'AND-SHELL', [l for l in o if l.startswith('!!')] or ('' if w in line else f'wanted {w}, got {line} {o}'))
    o = ph.play('open probe\nsettle\n' + P(20, 90) + 'await dialog Your\nfill Eve > "Z"\npress OK\nawait dialog Pick\npress Two\nawait dialog Many\npress c\nawait probe: > Eve\nsettle\ndestroy\n'); c.test('dialogs_are_answered', 'AND-SHELL', '' if '- dialog Your <name>? [OK]' in o and '- dialog Pick [One, Two]' in o and '- dialog Many [a, b, c]' in o and '- probe: > Eve > "Z" Two c' in o and not any(l.startswith('!!') for l in o) else o)
    # touches: a press that leaves is not a click, a cancelled one neither; two fingers scroll; outside the card is its edge
    o = ph.play('open probe\nsettle\n' + f'down {100 + 150 * 3.6} {95 * 3.6}\nmove {100 + 20 * 3.6} {95 * 3.6}\nup {100 + 20 * 3.6} {95 * 3.6}\nsettle\n' + f'down {100 + 150 * 3.6} {95 * 3.6}\ncancel 0 0\nsettle\n' + P(150, 95) + f'settle\ntap 3 700\nsettle\ndown {100 + 50 * 3.6} {150 * 3.6}\nsecond {100 + 50 * 3.6} {150 * 3.6}\nmove {100 + 50 * 3.6} {130 * 3.6}\nup {100 + 50 * 3.6} {130 * 3.6}\nscreen {d}/s.raw\ndestroy\n'); ups = [l for l in o if '> up' in l]; ev = touch(150, 95) + '<mouse_down x="50" y="150"/><mouse_up x="-1" y="-1"/><wheel x="50" y="130" n="20"/><mouse_move x="-1" y="-1"/>'; c.test('drags_cancels_and_edges', 'AND-SHELL', '' if ups == ['- probe: > up plain (150, 95)', '- probe: > up c (0, 194)'] and not any(l.startswith('!!') for l in o) else o); c.test('two_fingers_scroll', 'AND-SHELL', '' if read(d + '/s.raw', 'rb') == headless(c, d + '/probe.xml', ev, 3, d, 'ws') else 'the picture differs')
    # leaving the app saves an image, coming back goes on from it; an updated stack starts afresh
    o = ph.play('open counter\nsettle\n' + T(60, 140) * 4 + f'settle\npause\ndestroy\nopen counter\nsettle\nscreen {d}/c.raw\ndestroy\n'); want = headless(c, S('counter'), touch(60, 140) * 4, 2, d, 'wc'); c.test('leaving_and_coming_back', 'AND-SHELL', [l for l in o if l.startswith('!!')] or ('' if read(d + '/c.raw', 'rb') == want and os.path.exists(ph.files + '/counter/auto.taroimage') else 'the picture differs'))
    write(d + '/counter2.xml', read(S('counter')).replace('bump(10)', 'bump(100)')); c.taroc(d + '/counter2.xml', '-o', ph.lib + '/libstack_counter.so', '--target=android-x64'); o = ph.play(f'open counter\nawait counter: the saved image does not fit\nsleep 300\n' + T(180, 140) + f'screen {d}/e.raw\ndestroy\n'); c.test('an_update_starts_afresh', 'AND-SHELL', [l for l in o if l.startswith('!!')] or ('' if read(d + '/e.raw', 'rb') == headless(c, d + '/counter2.xml', touch(180, 140), 2, d, 'we') else 'the picture differs'))
    # the shelf opens another stack of the same app; time passes; a stack that dies is reported
    k = 720 / 640; left = (1280 - round(860 * k)) // 2; o = ph.play('open\nsettle\n' + tap(330, 160, k, left, 0) + 'await startActivity\n' + tap(120, 520, k, left, 0) + 'settle\nsleep 300\ndestroy\n'); c.test('the_shelf_opens_stacks', 'AND-SHELL', '' if '- startActivity {stack=calendar}' in o and sum('startActivity' in l for l in o) == 1 and '- shelf: > open contacts' in o else o)
    write(d + '/clock.xml', '<stack format="1" name="Clock" width="300" height="200"><script>\nsaid = False\ndef idle():\n    global said\n    if ticks() >= 30 and not said:\n        said = True\n        print("half a second", clock_time()[:2].isdigit(), today()[:2])\n</script><background id="b"/><card id="c" background="b"/></stack>'); ph2 = Phone(c, d + '/2', 700, 900, {'clock': (d + '/clock.xml', '300x200')}); o = ph2.play(f'open\nawait clock: > half\nscreen {d}/k.raw\npause\nsleep 300\nresume\ndestroy\n'); c.test('time_passes', 'AND-SHELL', '' if '- clock: > half a second True 20' in o and 'screen 600x400 at 0,216,700,683' in o and not any(l.startswith('!!') for l in o) else o)
    write(ph2.lib + '/libstack_bad.so', '#!/bin/sh\necho "FRAME 2 1"\nprintf abcdef\nexit 7\n'); os.chmod(ph2.lib + '/libstack_bad.so', 0o755); o = ph2.play('open bad\nawait dialog\nopen nothing\nawait dialog The stack cannot\n'); c.test('a_stack_that_dies_is_reported', 'AND-SHELL', '' if '- dialog The stack has stopped (7). [OK]' in o and any(l.startswith('- dialog The stack cannot be started') for l in o) else o)
def apk(c):
    d = c.dir('apk'); tools, plat = sdk(); env = {**os.environ}; q = f'{d}/q.apk'; r = c.run([ROOT + '/apk', '-o', q, '-n', "Ada's <Apps>", '-i', 'com.example.two', f'{ROOT}/samples/counter/counter.xml', f'{ROOT}/samples/museum/museum.xml']); c.test('packs', 'AND-APK', '' if r.returncode == 0 and os.path.exists(q) else r.stdout[-500:] + r.stderr[-900:])
    if r.returncode: return
    t = c.run([tools + '/aapt2', 'dump', 'badging', q]).stdout; want = ["package: name='com.example.two'", "minSdkVersion:'26'", "targetSdkVersion:'35'", "application-label:'Ada's <Apps>'", "launchable-activity: name='tarocco.shell.StackActivity'"]; c.test('describes_itself', 'AND-APK', [w for w in want if w not in t] + ['asks for ' + l for l in t.split('\n') if l.startswith('uses-permission')]); r = c.run([tools + '/apksigner', 'verify', '--min-sdk-version', '26', q]); c.test('is_signed', 'AND-APK', '' if r.returncode == 0 else r.stdout + r.stderr); r = c.run([tools + '/zipalign', '-c', '-P', '16', '4', q]); c.test('is_aligned', 'AND-APK', '' if r.returncode == 0 else r.stdout[-400:])
    import zipfile, hashlib
    z = zipfile.ZipFile(q); bad = []; os.makedirs(d + '/x'); z.extractall(d + '/x'); n = [x for x in z.namelist() if x.startswith('lib/')]; 
    if sorted(n) != ['lib/arm64-v8a/libstack_counter.so', 'lib/arm64-v8a/libstack_museum.so', 'lib/x86_64/libstack_counter.so', 'lib/x86_64/libstack_museum.so']: bad.append(n)
    for x in n:
        t = 'android-arm64' if 'arm64' in x else 'android-x64'; s = re.search(r'_(\w+)\.so', x)[1]; c.taroc(f'{ROOT}/samples/{s}/{s}.xml', '-o', d + '/cmp', '--target=' + t); bad += [f'{x}: {e}' for e in layout(c, f'{d}/x/{x}', 183 if 'arm64' in x else 62)]
        if read(d + '/cmp', 'rb') != read(f'{d}/x/{x}', 'rb'): bad.append(x + ' is not what the compiler makes')
    c.test('holds_the_compiled_stacks', 'AND-APK', bad); r = c.run([tools + '/aapt2', 'dump', 'xmltree', '--file', 'AndroidManifest.xml', q]).stdout; c.test('programs_are_unpacked_so_they_can_start', 'AND-APK', '' if re.search(r'extractNativeLibs\(0x[0-9a-f]+\)=true', r) else r[:600])
    # nothing newer than the oldest Android it claims to support
    import xml.etree.ElementTree as ET
    since = {}; sup = {}
    for k in ET.parse(plat + '/data/api-versions.xml').getroot().iter('class'):
        n = k.get('name'); since[n] = int(k.get('since', '1').split('.')[0]); sup[n] = [e.get('name') for e in k if e.tag in ('extends', 'implements')]
        for e in k:
            if e.tag in ('method', 'field'): since[n, e.get('name')] = int(e.get('since', str(since[n])).split('.')[0])
    x = c.run([tools + '/dexdump', '-d', d + '/x/classes.dex']).stdout; refs = set(re.findall(r'L(android/[\w/$]+);\.([\w<>$]+:\([^)]*\)\S+)', x)); new = []; known = 0
    def look(k, m):
        if (k, m) in since: return since[k, m]
        return min([v for p in sup.get(k, []) for v in [look(p, m)] if v], default=None)
    for k, m in refs:
        v = look(k, m.replace(':', '', 1)); known += v is not None
        if k not in since or since[k] > 26 or (v or 0) > 26: new.append(f'{k}.{m} needs API {v or since.get(k)}')
    c.test('calls_nothing_newer_than_its_oldest_android', 'AND-APK', new or ('' if known > 40 else f'only {known} of {len(refs)} calls understood')); cl = set(re.findall(r"Class descriptor  : '(\S+)'", x)); c.test('holds_only_the_shell', 'AND-APK', sorted(k for k in cl if not k.startswith('Ltarocco/shell/')) or ('' if cl else 'no classes'))
    for a, w in ((['-i', 'Bad Id', 'x'], 'not an application id'), (['--zap'], 'unknown option'), ([d + '/Upper.xml'], 'must be lower case')): write(d + '/Upper.xml', wrap('')); r = c.run([ROOT + '/apk', '-o', d + '/no.apk', *a]); c.test('refuses_' + w.split()[-1], 'AND-APK CLI', '' if r.returncode and w in r.stdout + r.stderr else f'{r.returncode} {r.stdout} {r.stderr}')
SUITES = {'arm': arm, 'armlang': armlang, 'android': android, 'shell': shell, 'apk': apk}

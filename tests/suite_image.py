"""Saved images, recording, replay and live mode."""
import glob, os, random, re, subprocess, xml.etree.ElementTree as ET
from lib import *
from suite_run import unprint
def events_of(inp): return [ET.tostring(k, encoding='unicode').strip().replace('\n', '&#10;') for k in ET.parse(inp).getroot()]
def tails(events, trace):
    """For every event number: the input that is still to come, and the trace that must follow."""
    parts = re.split(r'^(?=@\d+ )', trace, flags=re.M)[1:]; pos = 0; out = {}
    for i, p in enumerate(parts):
        if i: pos += 1
        for l in p.split('\n'):
            if l.startswith(('? ask', '? answer')) and pos < len(events) and events[pos].startswith('<reply'): pos += 1
        out[i] = (events[pos:], parts[i + 1:], [l for l in p.split('\n') if l.startswith('= ')][0])
    return out
def renumber(parts, n): return [re.sub(r'^@\d+', f'@{i + 1}', p, count=1) for i, p in enumerate(parts)]
def samples(): return sorted(os.listdir(ROOT + '/samples'))
def check_images(c, project, inp, d, points, extra=()):
    os.makedirs(d, exist_ok=True); r = c.taroc(project, '-o', d + '/app')
    if r.returncode: return 'compiler: ' + r.stderr[:300]
    eng = {'i': [c.tool('taroi'), project], 'b': [d + '/app'], 'g': [d + '/app', '--gc-stress']}; tr = {}
    for k in ('i', 'b'):
        os.makedirs(f'{d}/img{k}', exist_ok=True); r = c.run([*eng[k], '--input', inp, '--trace', f'{d}/{k}.t', '--images', f'{d}/img{k}', '--save-each', '--frames', d, '--quiet', *extra])
        if r.returncode: return f'{k}: {r.stderr[:300]}'
        tr[k] = read(f'{d}/{k}.t')
    if tr['i'] != tr['b']: return 'engines differ: ' + first_diff(tr['i'], tr['b'])
    T = tails(events_of(inp), tr['i']); n = len(T); ks = [k for k in points(n) if k in T]
    def one(job):
        k, src, dst = job; rest, want, h = T[k]; q = f'{d}/r{k}{src}{dst}'; write(q + '.xml', '<input format="1">' + ''.join(rest) + '</input>'); os.makedirs(q, exist_ok=True); r = c.run([*eng[dst], '--load', f'{d}/img{src}/{k}.taroimage', '--input', q + '.xml', '--trace', q + '.t', '--frames', q, '--quiet', *extra])
        if r.returncode: return f'image {k} of {src} in {dst}: exit {r.returncode} {r.stderr[:200]}'
        got = re.split(r'^(?=@\d+ )', read(q + '.t'), flags=re.M)[1:]
        if h not in got[0]: return f'image {k} of {src} in {dst}: state after loading is not the state that was saved'
        if got[1:] != renumber(want, k): return f'image {k} of {src} in {dst}: ' + first_diff(''.join(renumber(want, k)), ''.join(got[1:]))
        for f in os.listdir(q):
            if f.endswith('.png') and read(f'{q}/{f}', 'rb') != read(f'{d}/{f}', 'rb'): return f'image {k}: frame {f} differs'
        return ''
    bad = [b for b in pmap(one, [(k, s, t) for k in ks for s, t in (('i', 'i'), ('b', 'b'), ('i', 'b'), ('b', 'i'), ('b', 'g'))]) if b]
    same = [k for k in ks if read(f'{d}/imgi/{k}.taroimage', 'rb') != read(f'{d}/imgb/{k}.taroimage', 'rb')]
    return '\n'.join(bad[:3]) or (f'the engines save different images after events {same[:5]}' if same else '')
VALUES = '''import math
class Node:
    def __init__(self, v: int, next: "Node | None" = None):
        self.v = v
        self.next = next
        self.extra: list[float] = []
class Kid(Node):
    def __init__(self, v: int):
        super().__init__(v)
        self.name = "kid 'quoted' \\"both\\" \\n\\t\\\\ é✓😀 \\x00\\u200b"
class Oops(Exception):
    def __init__(self, code: int):
        super().__init__("oops " + str(code))
        self.code = code
class Late:
    def __init__(self, go_on: bool):
        if go_on:
            self.set_it = 1
i = -9223372036854775808
f = [0.1, -0.0, 1e300, 5e-324, math.inf, -math.inf, 3.0]
b = True
s = "text, with: odd (things) [in] {it} <and> @1 = 'x'"
ls = ["a", "b'c", 'd"e', ""]
t = (1, "two", (3.5, None), [4])
d = {"k": [1, 2], "": [], "x: y, z": [3]}
di = {5: "five", -1: "minus"}
o: int | None = 7
on: int | None = None
of: float | None = 2.5
os_: str | None = None
lo: list[int | None] = [1, None, 3]
ring: Node | None = None
shared = [1]
alias = [shared, shared]
kid: Node = Kid(3)
err: Exception | None = None
errs: list[Exception] = []
late = Late(False)
btn: Button | None = None
cards: list[Card] = []
fld: Field | None = None
deleted: Card | None = None
def main():
    global ring, err, btn, fld, o, deleted, g_num, g_list
    ring = Node(1, Node(2))
    ring.next.next = ring
    ring.extra.append(1.5)
    g_num += 4
    g_list += [ring.v]
    btn = cd_button("K")
    fld = card("one").field("per")
    cards.append(this_card())
    cards.append(card("two"))
    try:
        raise Oops(5)
    except Oops as e:
        err = e
        errs.append(e)
    try:
        print({1: 2}[9])
    except KeyError as e2:
        errs.append(e2)
    errs.append(ValueError("plain"))
    deleted = make_card()
    deleted.name = "gone"
    remove_card()
    d["k"].append(9)
def show():
    global g_num, g_list
    print(i, f, b, s, ls, t, d, di, o, on, of, os_, lo, shared, alias, alias[0] is_same if False else len(alias))
    alias[0].append(len(shared))
    print(shared, alias, kid.v, isinstance(kid, Kid), g_num, g_list)
    if isinstance(kid, Kid):
        print(kid.name)
    if ring is not None and ring.next is not None and ring.next.next is not None:
        ring.next.next.v += 100
        print(ring.v, ring.extra, ring.next.next is ring)
    print([str(e) for e in errs], [repr(e) for e in errs], err is errs[0] if errs else None)
    if btn is not None:
        print(btn.name, [c.name for c in cards])
    if fld is not None:
        print(fld.text)
    try:
        print(late.set_it)
    except AttributeError as e3:
        print(e3)
    if deleted is not None:
        try:
            print(deleted.name)
        except TaroError as e4:
            print(e4)
    c = make_card()
    print(c.id, random(1000), ticks(), today())
    if err is not None:
        raise err
'''.replace(", alias[0] is_same if False else len(alias))", ", len(alias))").replace(", err is errs[0] if errs else None)", ", len(errs))")
def image(c):
    d = c.dir('image')
    for n in samples(): c.test('sample_' + n, 'IMG-SAVE IMG-CROSS', check_images(c, f'{ROOT}/samples/{n}/{n}.xml', f'{ROOT}/samples/{n}/input.xml', f'{d}/{n}', lambda m: range(0, m, max(1, m // (4 if c.quick else 30)))))
    from taro_cases import PARTS
    write(d + '/v/T.xml', '<stack format="1" name="T" width="300" height="200"><script>\n' + esc(VALUES) + '</script>' + PARTS + '</stack>'); ev = '<send target="T" message="main"/><tick n="3"/>' + '<send target="T" message="show"/>' * 3 + '<click x="30" y="60"/><type>abc</type><tool name="brush" color="red"/><mouse_down x="150" y="100"/><mouse_move x="180" y="120"/><snap name="mid"/><mouse_up x="200" y="150"/><tool name="browse"/><key name="left" shift="true"/><send target="T" message="show"/><snap name="end"/>'
    write(d + '/v/i.xml', '<input format="1" date="2031-05-06T07:08:09">' + ev + '</input>'); c.test('every_kind_of_value', 'IMG-VALUES IMG-CROSS', check_images(c, d + '/v/T.xml', d + '/v/i.xml', d + '/v/r', lambda m: range(m)))
    bad = []
    for seed in range(500, 504 if c.quick else 525):
        P = f'{d}/g{seed}'; os.makedirs(P); c.run([c.tool('tarogen'), 'stack', str(seed), P]); e = check_images(c, P + '/project.xml', P + '/input.xml', P + '/r', lambda m: range(0, m, 5), ['--max-steps', '20000'])
        if e: bad.append(f'seed {seed}: {e}')
    c.test('random_stacks', 'IMG-SAVE IMG-CROSS', '\n'.join(bad[:2]))
    # refusal
    p = f'{ROOT}/samples/counter/counter.xml'; c.taroc(p, '-o', d + '/app'); app = d + '/app'; c.run([app, '--input', f'{ROOT}/samples/counter/input.xml', '--save', d + '/ok.taroimage', '--quiet']); img = read(d + '/ok.taroimage', 'rb'); rnd = random.Random(4); res = []
    def load(data, tool, i):
        q = f'{d}/bad{i}'; write(q, data); r = c.run(tool + ['--load', q, '--quiet']); return r.returncode, r.stderr
    c.test('a_good_image_loads', 'IMG-REFUSE', '' if load(img, [app], 'g')[0] == 0 and load(img, [c.tool('taroi'), p], 'g')[0] == 0 else 'refused')
    at = range(0, len(img), 1) if not c.quick else range(0, len(img), 37)
    def flip(i): b = bytearray(img); b[i] ^= 1 << rnd.randint(0, 7); return i, load(bytes(b), [app], f'{i}')
    bad = [f'byte {i}: exit {r[0]} {r[1][:80]}' for i, r in pmap(flip, at) if r[0] != 5 or not r[1].strip()]; c.test('every_single_byte_corruption_is_refused', 'IMG-REFUSE', bad[:3])
    bad = [f'{n} bytes: {r}' for n, r in ((n, load(img[:n], [app], f't{n}')) for n in list(range(0, 90, 9)) + list(range(90, len(img), max(1, len(img) // 40)))) if r[0] != 5]; c.test('truncated_images_are_refused', 'IMG-REFUSE', bad[:3])
    import hashlib
    def seal(b): return b + hashlib.sha256(b).hexdigest().encode()
    body = img[:-64]; c.run([c.tool('taroi'), f'{ROOT}/samples/contacts/contacts.xml', '--save', d + '/other', '--quiet'])
    cases = [('another_program', read(d + '/other', 'rb'), 'different program'), ('another_format', seal(b'TAROIMG1' + body[8:]), 'different format'), ('not_an_image', b'hello', 'not a saved image'), ('empty', b'', 'not a saved image'), ('extra_bytes', seal(body + b'xx'), 'damaged'), ('huge_length', seal(body[:8] + b'\xff' * 8 + body[16:]), 'damaged'), ('value_of_the_wrong_type', seal(body.replace(b'\x02\0\0\0\0\0\0\x0012', b'\x02\0\0\0\0\0\0\x00xy')), 'do not fit')]
    for n, b, t in cases:
        for tool in ([app], [c.tool('taroi'), p]): r = load(b, tool, n); c.test(f'{n}_{"binary" if tool == [app] else "interpreter"}', 'IMG-REFUSE', '' if r[0] == 5 and t in r[1] else f'{r}')
    # a changed script is a different program
    write(d + '/c2.xml', read(p).replace('bump(1)', 'bump(2)')); r = c.taroi(d + '/c2.xml', '--load', d + '/ok.taroimage', '--quiet'); c.test('a_changed_script_is_a_different_program', 'IMG-REFUSE', '' if r.returncode == 5 and 'different program' in r.stderr else f'{r.returncode} {r.stderr}')
class Live:
    """A scripted person at the other end of the live protocol."""
    def __init__(s, cmd): s.p = subprocess.Popen(cmd + ['--live'], stdin=subprocess.PIPE, stdout=subprocess.PIPE); s.frames = []; s.notes = []; s.asked = []
    def line(s): return s.p.stdout.readline().decode().rstrip('\n')
    def until_ready(s, replies):
        while True:
            l = s.line()
            if l.startswith('FRAME '): w, h = map(int, l.split()[1:]); s.frames.append((w, h, s.p.stdout.read(w * h * 3)))
            elif l.startswith('NOTE '): s.notes.append(l[5:])
            elif l.startswith(('ASK ', 'ANSWER ')): s.asked.append(l); s.send(f'<reply>{esc(replies.pop(0))}</reply>' if replies else '<reply/>')
            elif l == 'READY' or l == '': return l == 'READY'
    def send(s, t): s.p.stdin.write((t + '\n').encode()); s.p.stdin.flush()
    def close(s): s.send('quit'); s.p.stdin.close(); s.p.wait(20); return s.p.returncode
def replay(c):
    d = c.dir('replay')
    for n in samples():
        p = f'{ROOT}/samples/{n}/{n}.xml'; inp = f'{ROOT}/samples/{n}/input.xml'; c.taroc(p, '-o', f'{d}/{n}'); c.run([f'{d}/{n}', '--input', inp, '--trace', f'{d}/{n}.1', '--record', f'{d}/{n}.rec', '--quiet'])
        # replies stay where they were; the recording replays to the same trace in both engines, and records to itself
        bad = ''
        r = c.run([f'{d}/{n}', '--input', f'{d}/{n}.rec', '--trace', f'{d}/{n}.2', '--record', f'{d}/{n}.rec2', '--quiet']); r2 = c.taroi(p, '--input', f'{d}/{n}.rec', '--trace', f'{d}/{n}.3', '--record', f'{d}/{n}.rec3', '--quiet')
        if r.returncode or r2.returncode: bad = r.stderr + r2.stderr
        elif not (read(f'{d}/{n}.1') == read(f'{d}/{n}.2') == read(f'{d}/{n}.3')): bad = 'replay: ' + first_diff(read(f'{d}/{n}.1'), read(f'{d}/{n}.2'))
        elif not (read(f'{d}/{n}.rec') == read(f'{d}/{n}.rec2') == read(f'{d}/{n}.rec3')): bad = 'the recording of the replay differs: ' + first_diff(read(f'{d}/{n}.rec'), read(f'{d}/{n}.rec2'))
        c.test('record_and_replay_' + n, 'RPL-RECORD', bad)
def strip_snaps(t): return re.sub(r'^@\d+ snap .*\n# snap .*\n= .*\n', '', t, flags=re.M)
def live(c):
    d = c.dir('live')
    for n in samples():
        p = f'{ROOT}/samples/{n}/{n}.xml'; inp = f'{ROOT}/samples/{n}/input.xml'; c.taroc(p, '-o', f'{d}/{n}'); base = c.run([f'{d}/{n}', '--input', inp, '--trace', f'{d}/{n}.0', '--frames', d, '--quiet']); evs = events_of(inp); replies = [ET.fromstring(e).text or '' for e in evs if e.startswith('<reply')]; t0 = read(f'{d}/{n}.0'); unused = t0.count('? unused reply')
        for tag, cmd in (('binary', [f'{d}/{n}']), ('interpreter', [c.tool('taroi'), p])):
            q = f'{d}/{n}-{tag}'; L = Live(cmd + ['--trace', q + '.t', '--record', q + '.rec', '--frames', d, *(['--date', ET.parse(inp).getroot().get('date')] if ET.parse(inp).getroot().get('date') else [])]); ok = L.until_ready(replies); rs = list(replies)
            for e in evs:
                if e.startswith('<reply'): continue
                L.send(e); ok = ok and L.until_ready(rs)
            rc = L.close(); bad = '' if ok and rc == 0 else f'exit {rc}'
            r = c.run([f'{d}/{n}', '--input', q + '.rec', '--trace', q + '.r', '--quiet'])           # replayed headless
            if not bad and read(q + '.t') != read(q + '.r'): bad = 'replay of the live session: ' + first_diff(read(q + '.t'), read(q + '.r'))
            if not bad and unused == 0 and [l for l in read(q + '.t').split('\n') if l.startswith('= ')] != [l for l in t0.split('\n') if l.startswith('= ')]: bad = 'live session differs from the headless run'
            if not bad and not L.frames: bad = 'no frames'
            c.test(f'{n}_{tag}', 'LIVE-PROTO RPL-RECORD RPL-LIVE', bad)
            if tag == 'binary' and not bad:        # every frame shown live is the frame a headless run draws
                from PIL import Image
                snaps = {tuple([*Image.open(f).size]) + (Image.open(f).convert('RGB').tobytes(),) for f in glob.glob(f'{d}/*.png')}; shown = set(L.frames); miss = [f for f in glob.glob(f'{d}/*.png') if (*Image.open(f).size, Image.open(f).convert('RGB').tobytes()) not in shown]; c.test(f'{n}_frames', 'LIVE-PROTO', miss[:3])
        for f in glob.glob(d + '/*.png'): os.remove(f)
    p = f'{ROOT}/samples/counter/counter.xml'; L = Live([c.tool('taroi'), p, '--trace', d + '/x.t']); L.until_ready([]); L.send('<zap/>'); a = L.until_ready([]); L.send('garbage <'); b = L.until_ready([]); L.send('<click x="60" y="140"/><click x="60" y="140"/>'); e = L.until_ready([]); L.send('<click x="60" y="140"/>'); g = L.until_ready([]); rc = L.close(); c.test('bad_live_events_are_refused', 'LIVE-PROTO', '' if a and b and e and g and rc == 0 and len([x for x in L.notes if x.startswith('bad event')]) == 3 and '@1 click 60,140' in read(d + '/x.t') and '@2' not in read(d + '/x.t') else f'{L.notes}')
    # a dialog insists on a reply; when the other end goes away it gets the default, and the recording says so
    q = f'{ROOT}/samples/contacts/contacts.xml'; probe = wrap('def mouse_up():\n    print(answer("Sure?", "Yes", "No"), ask("Name?", "Ann"))\n'); write(d + '/T.xml', probe); L = Live([c.tool('taroi'), d + '/T.xml', '--trace', d + '/q.t', '--record', d + '/q.rec']); L.until_ready([]); L.send('<click x="5" y="5"/>'); L.line(); L.send('<click x="6" y="6"/>'); n1 = L.line(); L.send('<reply>No</reply>'); n2 = L.line(); L.p.stdin.close(); L.p.wait(20); c.taroi(d + '/T.xml', '--input', d + '/q.rec', '--trace', d + '/q.r', '--quiet'); c.test('dialogs_insist_on_a_reply', 'LIVE-PROTO RPL-LIVE', '' if n1.startswith('NOTE expected a reply') and n2.startswith('ASK') and '> No Ann' in read(d + '/q.t') else f'{n1!r} {n2!r} {read(d + "/q.t")}'); c.test('a_broken_off_dialog_replays', 'RPL-LIVE', first_diff(read(d + '/q.t'), read(d + '/q.r')))
    r = c.taroi(p, '--date', '2026-02-30'); c.test('bad_date_option', 'CLI', '' if r.returncode == 2 and '--date must be' in r.stderr else r.stderr)
    # record live from a saved image
    c.run([c.tool('taroi'), p, '--input', f'{ROOT}/samples/counter/input.xml', '--save', d + '/s.taroimage', '--quiet']); L = Live([c.tool('taroi'), p, '--load', d + '/s.taroimage', '--trace', d + '/l.t', '--record', d + '/l.rec']); L.until_ready([]); L.send('<click x="60" y="140"/>'); L.until_ready([]); L.close(); c.taroc(p, '-o', d + '/app'); c.run([d + '/app', '--load', d + '/s.taroimage', '--input', d + '/l.rec', '--trace', d + '/m.t', '--quiet']); c.test('live_from_an_image', 'LIVE-PROTO IMG-SAVE RPL-RECORD', first_diff(read(d + '/l.t'), read(d + '/m.t')))
class Screen:
    def __enter__(s):
        for n in range(70, 99):
            if not os.path.exists(f'/tmp/.X11-unix/X{n}') and not os.path.exists(f'/tmp/.X{n}-lock'): break
        s.n = n; s.p = subprocess.Popen(['Xvfb', f':{n}', '-screen', '0', '1000x760x24', '-nolisten', 'tcp'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); import time
        for _ in range(100):
            if os.path.exists(f'/tmp/.X11-unix/X{n}'): break
            time.sleep(0.05)
        time.sleep(0.3); s.env = {**os.environ, 'DISPLAY': f':{n}'}; return s
    def __exit__(s, *a): s.p.terminate(); s.p.wait(10)
    def do(s, *a): subprocess.run(['xdotool', *map(str, a)], env=s.env, check=True, stdout=subprocess.DEVNULL); __import__('time').sleep(0.12)
    def grab(s, w, h):
        from PIL import ImageGrab
        return ImageGrab.grab(bbox=(0, 0, w, h), xdisplay=f':{s.n}').convert('RGB')
    def settled(s, w, h):
        """The screen once it has stopped changing; a busy machine may need a while to draw."""
        import time; same, last = 0, None
        time.sleep(0.4)
        for _ in range(60):
            g = s.grab(w, h); same = same + 1 if last is not None and g.tobytes() == last.tobytes() else 0; last = g
            if same >= 4: break
            time.sleep(0.12)
        return last
def window(c):
    """The live window on a virtual screen, driven by real X input, compared with headless frames."""
    import time; from PIL import Image
    d = c.dir('window'); p = f'{ROOT}/samples/counter/counter.xml'; c.taroc(p, '-o', d + '/app')
    with Screen() as s:
        v = subprocess.Popen([c.tool('taroview'), d + '/app', '--no-ticks', '--record', d + '/rec.xml', '--trace', d + '/t', '--save', d + '/img'], env=s.env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        for _ in range(60):
            time.sleep(0.1)
            if s.grab(480, 300).getpixel((10, 10)) != (0, 0, 0): break
        shots = [s.settled(480, 300)]
        for x, y in ((60, 140), (180, 140), (60, 140)): s.do('mousemove', x, y); s.do('click', 1)
        shots.append(s.settled(480, 300)); s.do('mousemove', 400, 260); s.do('click', 1); s.do('mousemove', 200, 150); s.do('click', 1); s.do('key', 'End')
        # the keyboard changes while the window is open; é is then a key of its own (xdotool would otherwise remap one for an instant, which races)
        subprocess.run(['setxkbmap', 'fr'], env=s.env, capture_output=True); time.sleep(0.8); s.do('type', '--delay', '30', 'Hi é!'); s.do('key', 'shift+Left'); time.sleep(0.2); shots.append(s.settled(480, 300)); s.do('key', 'ctrl+q')
        try: v.wait(10)
        except subprocess.TimeoutExpired: v.kill()
        err = v.stderr.read().decode(); c.test('closes_cleanly', 'LIVE-WINDOW', '' if v.returncode == 0 and 'X error' not in err else f'exit {v.returncode} {err[:300]}')
        rec = read(d + '/rec.xml') if os.path.exists(d + '/rec.xml') else '<input format="1"/>'; evs = events_of(d + '/rec.xml') if os.path.exists(d + '/rec.xml') else []; c.test('real_input_arrives', 'LIVE-WINDOW', '' if sum('mouse_down' in e for e in evs) == 5 and sum('mouse_up' in e for e in evs) == 5 and any('name="é"' in e for e in evs) and any('name="left"' in e and 'shift' in e for e in evs) else evs[-12:])
        r = c.run([d + '/app', '--input', d + '/rec.xml', '--trace', d + '/t2', '--save', d + '/img2', '--quiet']); c.test('the_session_replays_headless', 'LIVE-WINDOW RPL-LIVE', first_diff(read(d + '/t'), read(d + '/t2')) or ('' if read(d + '/img', 'rb') == read(d + '/img2', 'rb') else 'images differ'))
        # what was on the screen is what a headless run draws at the same points
        idx = [0] + [i + 1 for i, e in enumerate(evs) if 'mouse_up' in e][2:3] + [len(evs)]; body = []
        for i, e in enumerate(evs, 1): body.append(e); body += [f'<snap name="s{i}"/>'] if i in idx else []
        write(d + '/snap.xml', '<input format="1"><snap name="s0"/>' + ''.join(body) + '</input>'); os.makedirs(d + '/f'); c.run([d + '/app', '--input', d + '/snap.xml', '--frames', d + '/f', '--quiet']); bad = [i for i, k in enumerate(idx) if not os.path.exists(f'{d}/f/s{k}.png') or Image.open(f'{d}/f/s{k}.png').convert('RGB').tobytes() != shots[i].tobytes()]; c.test('screen_equals_headless_frames', 'LIVE-WINDOW', bad)
        # dialogs, wheel and scaling, with a project run through the interpreter
        v = subprocess.Popen([c.tool('taroview'), f'{ROOT}/samples/contacts/contacts.xml', '--no-ticks', '--record', d + '/r2.xml', '--trace', d + '/tt'], env=s.env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE); time.sleep(1.2); before = s.settled(640, 400)
        s.do('mousemove', 560, 240); s.do('click', 1); time.sleep(0.3); dialog = s.settled(640, 400); s.do('type', '--delay', '30', 'mothx'); s.do('key', 'BackSpace'); s.do('key', 'Return'); time.sleep(0.4); s.do('mousemove', 560, 180); s.do('click', 1); time.sleep(0.3); s.do('key', 'Return'); time.sleep(0.3); s.do('key', 'ctrl+q')
        try: v.wait(10)
        except subprocess.TimeoutExpired: v.kill()
        t = read(d + '/tt') if os.path.exists(d + '/tt') else ''; c.test('dialogs_in_the_window', 'LIVE-WINDOW TARO-DIALOG', '' if v.returncode == 0 and "? ask 'Find what?' -> 'moth'" in t and "? answer 'Delete this card?' -> 'Delete'" in t and before.tobytes() != dialog.tobytes() else f'{v.returncode} {t[-500:]}')
        r = c.run([c.tool('taroi'), f'{ROOT}/samples/contacts/contacts.xml', '--input', d + '/r2.xml', '--trace', d + '/t3', '--quiet']); c.test('a_session_with_dialogs_replays', 'LIVE-WINDOW RPL-LIVE', first_diff(t, read(d + '/t3')))
        v = subprocess.Popen([c.tool('taroview'), d + '/app', '--scale', '2', '--trace', d + '/t4'], env=s.env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE); time.sleep(1.5); s.do('mousemove', 120, 280); s.do('click', 1); time.sleep(0.5); big = s.settled(960, 600); s.do('key', 'ctrl+q')
        try: v.wait(10)
        except subprocess.TimeoutExpired: v.kill()
        t = read(d + '/t4') if os.path.exists(d + '/t4') else ''; c.test('scaled_window_and_ticks', 'LIVE-WINDOW', '' if 'mouse_down 60,140' in t and '@' in t and ' tick ' in t else t[-300:])
    r = subprocess.run([c.tool('taroview'), d + '/app'], env={**os.environ, 'DISPLAY': ':4242'}, capture_output=True, text=True); c.test('no_display_is_an_error', 'LIVE-WINDOW CLI', '' if r.returncode == 1 and 'cannot reach the X server' in r.stderr else r.stderr); r = subprocess.run([c.tool('taroview')], capture_output=True, text=True); c.test('usage', 'LIVE-WINDOW CLI', '' if r.returncode == 2 and 'usage' in r.stderr else r.stderr)
def play(c):
    """./play as a person uses it: the shelf, a click on a picture, a second window; a sample by name; keeping changes."""
    import time; from PIL import Image
    d = c.dir('play'); P = ROOT + '/play'; r = c.run([P, 'list']); c.test('lists_the_samples', 'PLAY', '' if r.returncode == 0 and r.stdout.split() == samples() else r.stdout); r = c.run([P, 'no_such_stack']); c.test('explains_a_wrong_name', 'PLAY CLI', '' if r.returncode == 1 and "no sample and no file called 'no_such_stack'" in r.stdout and 'calendar' in r.stdout else r.stdout + r.stderr)
    with Screen() as s:
        def windows(): return set(subprocess.run(['xdotool', 'search', '--name', '.'], env=s.env, capture_output=True, text=True).stdout.split())
        def named(n, secs=20):
            for _ in range(secs * 10):
                w = subprocess.run(['xdotool', 'search', '--name', f'^{n}$'], env=s.env, capture_output=True, text=True).stdout.split()
                if w: return w[0]
                time.sleep(0.1)
            return ''
        v = subprocess.Popen([P], env=s.env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT); w = named('Shelf'); shelf = s.settled(860, 640); want = Image.open(f'{ROOT}/tests/golden/shelf/shelf.png').convert('RGB'); c.test('shows_the_shelf', 'PLAY LIVE-WINDOW', '' if w and shelf.tobytes() == want.tobytes() else f'window {w!r}')
        s.do('mousemove', 530, 520); s.do('click', 1); w2 = named('Counter'); c.test('a_click_on_a_picture_opens_that_stack', 'PLAY LIVE-WINDOW', '' if w2 else 'no second window')
        if w2: s.settled(480, 300); s.do('mousemove', 60, 140); s.do('click', 1); got = s.settled(480, 300); wnt = c.taroi(f'{ROOT}/samples/counter/counter.xml', '--input', ev(d + '/k.xml', '<mouse_move x="60" y="140"/><mouse_down x="60" y="140"/><mouse_up x="60" y="140"/><snap name="k"/>'), '--frames', d, '--quiet'); c.test('and_it_can_be_clicked', 'PLAY LIVE-WINDOW', '' if got.tobytes() == Image.open(d + '/k.png').convert('RGB').tobytes() else 'the picture differs'); subprocess.run(['xdotool', 'key', '--window', w2, 'ctrl+q'], env=s.env, capture_output=True); time.sleep(0.4)
        subprocess.run(['xdotool', 'key', '--window', w, 'ctrl+q'], env=s.env, capture_output=True)
        try: v.wait(15)
        except subprocess.TimeoutExpired: v.kill()
        keep = f'{ROOT}/build/play/counter.taroimage'; old = read(keep, 'rb') if os.path.exists(keep) else None
        if old: os.remove(keep)
        shots = []
        for k in range(2):
            v = subprocess.Popen([P, '--keep', 'counter'], env=s.env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT); w = named('Counter'); s.settled(480, 300); s.do('mousemove', 180, 140); s.do('click', 1); shots.append(s.settled(480, 300).tobytes()); subprocess.run(['xdotool', 'key', '--window', w, 'ctrl+q'], env=s.env, capture_output=True)
            try: v.wait(15)
            except subprocess.TimeoutExpired: v.kill()
            time.sleep(0.3)
        if os.path.exists(keep): os.remove(keep)
        if old: write(keep, old)
        c.taroi(f'{ROOT}/samples/counter/counter.xml', '--input', ev(d + '/t.xml', '<mouse_move x="180" y="140"/><click x="180" y="140"/><snap name="one"/><click x="180" y="140"/><snap name="two"/>'), '--frames', d, '--quiet'); c.test('keep_remembers', 'PLAY IMG-SAVE', '' if [Image.open(f'{d}/{n}.png').convert('RGB').tobytes() for n in ('one', 'two')] == shots else 'the second run does not go on from the first')
def ev(p, body): write(p, f'<input format="1">{body}</input>'); return p
SUITES = {'play': play, 'window': window, 'image': image, 'replay': replay, 'live': live}

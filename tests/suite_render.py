import glob, hashlib, os, random, re
from lib import *
GOLD = ROOT + '/tests/golden'
RUNS = [('counter', 'counter/counter.xml', 'counter/input.xml', []), ('counter2x', 'counter/counter.xml', 'counter/input.xml', ['--scale', '2']), ('gallery_light', 'gallery/light.xml', 'gallery/input.xml', []), ('gallery_dark', 'gallery/dark.xml', 'gallery/input.xml', []), ('gallery_classic', 'gallery/classic.xml', 'gallery/input.xml', []), ('contacts', 'contacts/contacts.xml', 'contacts/input.xml', []), ('calculator', 'calculator/calculator.xml', 'calculator/input.xml', []), *[(n, f'{n}/{n}.xml', f'{n}/input.xml', []) for n in ('museum', 'calendar', 'scientific', 'addressbook', 'life', 'paintbox', 'adventure', 'tour', 'shelf')]]
def frames(c, d, only=None):
    o = {}
    def one(r):
        n, p, i, x = r; f = f'{d}/{n}'; os.makedirs(f); q = c.taroi(f'{ROOT}/samples/{p}', '--input', f'{ROOT}/samples/{i}', '--frames', f, '--quiet', *x); return n, f, q.stderr
    for n, f, e in pmap(one, [r for r in RUNS if only is None or r[0] == only]): o[n] = (f, e)
    return o
def manifest(): return dict(reversed(l.split('  ')) for l in read(GOLD + '/SHA256SUMS').strip().split('\n')) if os.path.exists(GOLD + '/SHA256SUMS') else {}
def sha(p): return hashlib.sha256(read(p, 'rb')).hexdigest()
def golden(c):
    d = c.dir('golden'); out = frames(c, d); man = manifest()
    for n, (f, err) in out.items():
        bad = [err] if err else []; have = set(os.listdir(f)); want = set(os.path.basename(p) for p in glob.glob(f'{GOLD}/{n}/*.png'))
        if have != want: bad.append(f'frames {sorted(have)} but goldens {sorted(want)}')
        for k in sorted(have & want):
            g = f'{GOLD}/{n}/{k}'
            if man.get(f'{n}/{k}') != sha(g): bad.append(f'{n}/{k}: golden does not match its recorded checksum')
            r = c.run([c.tool('taroimg'), 'cmp', g, f'{f}/{k}', f'{d}/{n}-{k}-diff.png'])
            if r.returncode: bad.append(f'{k}: {r.stdout.strip()} {r.stderr.strip()} (actual {f}/{k}, difference {d}/{n}-{k}-diff.png)')
        feat = 'GOLDEN RND-BUTTON RND-FIELD RND-THEME RND-TEXT' if 'gallery' in n else 'GOLDEN RND-CARD RND-SCALE' if '2x' in n else 'GOLDEN RND-CARD RND-FOCUS' if n == 'counter' else 'GOLDEN RND-CARD'; c.test(n, feat, '\n'.join(bad))
    # the workflow itself: one changed pixel is found and located
    from PIL import Image
    g = f'{GOLD}/counter/start.png'; im = Image.open(g).convert('RGB'); px = im.getpixel((123, 45)); im.putpixel((123, 45), (px[0] ^ 1, px[1], px[2])); im.save(d + '/one.png'); r = c.run([c.tool('taroimg'), 'cmp', g, d + '/one.png', d + '/one-diff.png']); c.test('one_pixel_is_noticed', 'GOLD-WORKFLOW TEST-SELF', '' if r.returncode == 1 and r.stdout.startswith('1 pixels differ, first at 123,45:') and os.path.exists(d + '/one-diff.png') else r.stdout + r.stderr)
    im.crop((0, 0, 10, 10)).save(d + '/small.png'); r = c.run([c.tool('taroimg'), 'cmp', g, d + '/small.png']); c.test('size_change_is_noticed', 'GOLD-WORKFLOW TEST-SELF', '' if r.returncode == 1 and 'size differs' in r.stdout else r.stdout)
    # our PNG files mean the same to an independent decoder, and we can read its files
    bad = []
    for p in glob.glob(GOLD + '/*/*.png'):
        c.run([c.tool('taroimg'), 'raw', p, d + '/raw']); a = read(d + '/raw', 'rb'); b = Image.open(p).convert('RGB').tobytes()
        if a != b: bad.append(p)
    rnd = random.Random(2)
    for k in range(12):
        w, h = rnd.randint(1, 60), rnd.randint(1, 60); q = Image.frombytes('RGB', (w, h), bytes(rnd.choice([0, 255, rnd.randint(0, 255)]) for _ in range(w * h * 3))); q.save(d + '/p.png', compress_level=rnd.choice([0, 1, 6, 9]), optimize=k % 2 == 0); r = c.run([c.tool('taroimg'), 'raw', d + '/p.png', d + '/raw'])
        if r.returncode or read(d + '/raw', 'rb') != q.tobytes(): bad.append(f'PIL image {k}: {r.stderr}')
    c.test('png_agrees_with_pillow', 'RND-PNG', bad[:3])
    al = sorted(glob.glob(GOLD + '/*/*.png')); s = c.build + '/contact-sheet.png'; r = c.run([c.tool('taroimg'), 'sheet', s, *al]); c.test('contact_sheet_shows_every_golden', 'RND-SHEET', r.stderr or ('' if r.returncode == 0 and len(al) == len(man) else f'{len(al)} images, {len(man)} in the manifest'))
def fonts(c):
    from fontTools.ttLib import TTFont
    from fontTools.pens.recordingPen import DecomposingRecordingPen
    names = {(0, 0): 'Carlito-Regular', (0, 1): 'Carlito-Bold', (0, 2): 'Carlito-Italic', (0, 3): 'Carlito-BoldItalic', (1, 0): 'Caladea-Regular', (1, 1): 'Caladea-Bold', (1, 2): 'Caladea-Italic', (1, 3): 'Caladea-BoldItalic', (2, 0): 'DejaVuSansMono', (2, 1): 'DejaVuSansMono-Bold'}; bad, badm, badr = [], [], []
    import numpy as np; from PIL import Image, ImageDraw, ImageFont
    d = c.dir('fonts'); cps = [0x41, 0x67, 0x40, 0x26, 0xE9, 0xDF, 0x42F if False else 0x51, 0x25, 0x2014, 0x7E, 0xD1, 0x66, 0x38, 0x2E] + ([] if c.quick else list(range(0x21, 0x7F)) + list(range(0xA1, 0x100)))
    for (f, s), n in names.items():
        t = TTFont(f'{ROOT}/assets/fonts/{n}.ttf'); cm = t.getBestCmap(); gs = t['glyf']; up = t['head'].unitsPerEm
        r = c.run([c.tool('taroimg'), 'glyphs', str(f), str(s), '16']); adv = {int(m[0], 16): int(m[1]) for m in re.findall(r'U\+([0-9A-F]+) adv=(\d+) missing=0', r.stdout)}
        for cp, g in cm.items():
            if cp in adv:
                w = (t['hmtx'][g][0] * 16 * 64 + up // 2) // up
                if w != adv[cp]: badm.append(f'{n} U+{cp:04X}: advance {adv[cp]}, font says {w}')
        for cp in cps:
            if cp not in cm: continue
            o = c.run([c.tool('taroimg'), 'outline', str(f), str(s), str(cp)]).stdout.strip().split('\n')[1:]; got = [[tuple(map(int, p.split(','))) for p in l.split()] for l in o]
            co, ends, fl = gs[cm[cp]].getCoordinates(gs); want, st = [], 0
            for e in ends: want.append([(x, y, k & 1) for (x, y), k in zip(co[st:e+1], fl[st:e+1])]); st = e + 1
            if not all(len(a) == len(b) and all(abs(p[0] - q[0]) <= 1 and abs(p[1] - q[1]) <= 1 and p[2] == q[2] for p, q in zip(a, b)) for a, b in zip(got, want)) or len(got) != len(want): bad.append(f'{n} U+{cp:04X}')
        # our coverage against FreeType without hinting, at a large size
        z = 40; ft = ImageFont.truetype(f'{ROOT}/assets/fonts/{n}.ttf', z, layout_engine=ImageFont.Layout.BASIC)
        for cp in cps[:14]:
            if cp not in cm: continue
            rows = c.run([c.tool('taroimg'), 'cover', str(f), str(s), str(z), str(cp)]).stdout.split(); a = np.array([list(bytes.fromhex(r)) for r in rows], float); from fontTools.pens.freetypePen import FreeTypePen
            pen = FreeTypePen(t.getGlyphSet()); t.getGlyphSet()[cm[cp]].draw(pen); b = pen.array(width=2 * z, height=2 * z, transform=(z / up, 0, 0, z / up, z // 2, z // 2 ), evenOdd=False) * 255
            if b.shape != a.shape: badr.append(f'{n} U+{cp:04X}: shape'); continue
            df = np.abs(a - b); 
            if df.mean() > 0.6 or df.max() > 90: badr.append(f'{n} U+{cp:04X}: mean difference {df.mean():.2f}, largest {df.max():.0f}')
    c.test('advances_match_the_font_files', 'FONT-METRICS', badm[:5]); c.test('outlines_match_fonttools', 'FONT-OUTLINE', bad[:8]); c.test('coverage_close_to_freetype', 'FONT-RASTER RND-PATH', badr[:6])
    # the fallback chain, computed independently from the font files
    rng = [tuple(int(x, 16) for x in m) for m in re.findall(r'\{0x([0-9A-F]+),0x([0-9A-F]+)\}', read(ROOT + '/tools/tarofont.cpp'))]; order = [names[k] for k in sorted(names)]; cov = [set(k for k in TTFont(f'{ROOT}/assets/fonts/{n}.ttf').getBestCmap() if any(a <= k <= b for a, b in rng)) for n in order]; face = lambda fam, st: 8 + (st & 1) if fam == 2 else fam * 4 + (st & 3); bad = []; fl = [re.match(r'(\d+) (.*)\|(\d+)\|(\d+)', l) for l in c.run([c.tool('taroimg'), 'fonts']).stdout.strip().split('\n')]
    for m in fl:
        for st in range(4):
            fam, sty = int(m[3]), st | int(m[4]); got = {int(a, 16): int(b) for a, b in (l.split() for l in c.run([c.tool('taroimg'), 'chain', m[1], str(st)]).stdout.strip().split('\n'))}; want = {}
            for f in reversed([face(fam, sty)] + [face(x, sty) for x in (0, 2, 1)]): want.update({k: f for k in cov[f]})
            if got != want: bad.append(f'{m[2]} style {st}: {[(hex(k), want.get(k), got.get(k)) for k in sorted(set(want) | set(got)) if want.get(k) != got.get(k)][:4]}')
    c.test('fallback_chain_matches_the_font_files', 'FONT-FALLBACK', bad[:4] or ('' if len(fl) == 10 else 'font table not understood'))
    want = {'Chicago': (0, 1), 'Geneva': (0, 0), 'New York': (1, 0), 'Times': (1, 0), 'Helvetica': (0, 0), 'Courier': (2, 0), 'Monaco': (2, 0)}; c.test('classic_font_table', 'FONT-CLASSIC', [k for k, v in want.items() if v not in [(int(m[3]), int(m[4])) for m in fl if m[2] == k]])
    for f, s, n in ((0, 0, 'sans'), (0, 1, 'sans-bold'), (1, 0, 'serif'), (1, 2, 'serif-italic'), (2, 0, 'mono')):
        t = c.run([c.tool('taroimg'), 'glyphs', str(f), str(s), '16']).stdout; p = f'{GOLD}/glyphs/{n}.txt'; c.test('ascii_glyphs_' + n, 'FONT-ASCII', first_diff(read(p), t) if os.path.exists(p) else 'no golden (./check bless glyphs)')
def purity(c):
    for lib, feat in (('libtarorender.a', 'RND-PURE'), ('libtarotext.a', 'RND-PURE'), ('libtaroraster.a', 'RND-PURE')):
        r = c.run(['objdump', '-d', '--no-show-raw-insn', c.tool(lib)]).stdout; fp = set(re.findall(r'\t(v?(?:add|sub|mul|div|sqrt|min|max|cmp|ucomi|comi|cvt\w*|round|f[a-z]+)[sp][sd]\w*|v?cvt\w+|f(?:ld|st|add|mul|div|sub)\w*)\b', r)); c.test('no_floating_point_' + lib[5:-2], feat, sorted(fp) or ('' if 'imul' in r or 'call' in r else 'disassembly not understood'))
        u = c.run(['nm', '-uC', c.tool(lib)]).stdout; bad = [l.split()[-1] for l in u.split('\n') if re.search(r' (open|read|write|fopen|fread|fwrite|time|clock|rand|getenv|gettimeofday|syscall|printf|malloc_usable)$', l)]; c.test('no_outside_world_' + lib[5:-2], feat, bad)
    r = c.run(['objdump', '-d', '--no-show-raw-insn', c.tool('libtarobase.a')]).stdout; c.test('the_float_check_can_see_floats', 'TEST-SELF RND-PURE', '' if re.search(r'\tmulsd', r) else 'nothing found even in the maths library')
def bless(c, name):
    d = c.dir('bless')
    if name == 'glyphs':
        for f, s, n in ((0, 0, 'sans'), (0, 1, 'sans-bold'), (1, 0, 'serif'), (1, 2, 'serif-italic'), (2, 0, 'mono')): write(f'{GOLD}/glyphs/{n}.txt', c.run([c.tool('taroimg'), 'glyphs', str(f), str(s), '16']).stdout)
        print('blessed glyphs'); return 0
    if name == 'traces':
        for n in sorted(os.listdir(ROOT + '/samples')): c.taroi(f'{ROOT}/samples/{n}/{n}.xml', '--input', f'{ROOT}/samples/{n}/input.xml', '--trace', f'{ROOT}/samples/{n}/expected.txt', '--quiet')
        print('blessed sample traces'); return 0
    if name not in [r[0] for r in RUNS]: print('unknown golden', name, 'choose from', [r[0] for r in RUNS] + ['glyphs', 'traces']); return 2
    out = frames(c, d, name); f = out[name][0]; shutil.rmtree(f'{GOLD}/{name}', ignore_errors=True); shutil.copytree(f, f'{GOLD}/{name}'); man = {k: v for k, v in manifest().items() if not k.startswith(name + '/')}
    for k in os.listdir(f'{GOLD}/{name}'): man[f'{name}/{k}'] = sha(f'{GOLD}/{name}/{k}')
    write(GOLD + '/SHA256SUMS', ''.join(f'{v}  {k}\n' for k, v in sorted(man.items()))); print(f'blessed {name}: {len(os.listdir(f))} frames. Look at them before committing.'); return 0
SUITES = {'golden': golden, 'fonts': fonts, 'purity': purity}

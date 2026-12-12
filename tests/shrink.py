"""Shrinks a project on which the two engines differ:  shrink.py PROJECT.xml INPUT.xml OUTDIR [--build build/release]
Removes events, stacks, parts, scripts, statements and parts of expressions while tarodiff still reports the same kind of difference."""
import argparse, ast, copy, os, re, shutil, subprocess, sys, textwrap, warnings, xml.etree.ElementTree as ET
warnings.simplefilter('ignore')
class Case:
    """A project in memory: stacks as trees (scripts inline), pictures, and the events."""
    def __init__(s): s.stacks, s.home, s.events, s.attrs, s.extra, s.pattr = [], None, [], {}, {}, {}
    @staticmethod
    def load(project, inp):
        s = Case(); d = os.path.dirname(os.path.abspath(project)); t = ET.parse(project).getroot(); files = [(project, t)] if t.tag == 'stack' else [(os.path.join(d, e.get('src')), ET.parse(os.path.join(d, e.get('src'))).getroot()) for e in t.iter('stack')]
        s.pattr = dict(t.attrib) if t.tag == 'project' else {}
        for f, r in files:
            for e in r.iter('script'):
                if e.get('src'): e.text = open(os.path.join(os.path.dirname(f), e.get('src'))).read(); del e.attrib['src']
                else: e.text = textwrap.dedent(e.text or '')
            s.stacks.append(r)
        for f in os.listdir(d):
            if f.endswith('.png'): s.extra[f] = open(os.path.join(d, f), 'rb').read()
        i = ET.parse(inp).getroot(); s.attrs = dict(i.attrib); s.events = list(i); return s
    def copy(s): return copy.deepcopy(s)
    def write(s, d):
        shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
        for f, b in s.extra.items(): open(f'{d}/{f}', 'wb').write(b)
        for k, r in enumerate(s.stacks): ET.ElementTree(r).write(f'{d}/s{k}.xml', encoding='unicode')
        p = ET.Element('project', {**s.pattr, 'format': '1', 'name': s.pattr.get('name', 'P'), 'start': s.pattr.get('start', s.stacks[0].get('name'))}); [ET.SubElement(p, 'stack', src=f's{k}.xml') for k in range(len(s.stacks))]; ET.ElementTree(p).write(d + '/project.xml', encoding='unicode')
        i = ET.Element('input', s.attrs); i.extend(s.events); ET.ElementTree(i).write(d + '/input.xml', encoding='unicode')
    def size(s): return sum(1 for r in s.stacks for e in r.iter('script') for l in (e.text or '').split('\n') if l.strip()) + len(s.events)
    def weight(s): return (s.size(), sum(len(ET.tostring(r)) for r in s.stacks), sum(len(ET.tostring(e)) for e in s.events))
class Shrinker:
    def __init__(s, case, build, work, options=('--max-steps', '100000'), kind=None):      # a removed line often leaves a loop that never ends
         s.case, s.build, s.work, s.options, s.tries, s.kind = case, build, work, list(options), 0, None; s.kind = kind or s.verdict(case); s.budget = 6000
    def verdict(s, case):
        """'' when the engines agree or the project is not valid, otherwise the kind of difference."""
        s.tries += 1; d = s.work + '/try'; case.write(d); r = subprocess.run([s.build + '/tarodiff', 'run', d + '/project.xml', d + '/input.xml', d + '/run', *s.options], capture_output=True, text=True, timeout=120)
        if r.returncode != 1: return ''
        return re.match(r'[a-z ]+', r.stdout)[0].split(' line')[0].strip()
    def attempt(s, cand):
        if s.tries >= s.budget: return False
        try: ok = s.verdict(cand) == s.kind
        except Exception: ok = False
        if ok: s.case = cand
        return ok
    def ddmin(s, get, put):
        """Removes chunks of a list, large ones first."""
        n = max(1, len(get(s.case)) // 2)
        while n:
            i = 0
            while i < len(get(s.case)):
                c = s.case.copy(); l = get(c); put(c, l[:i] + l[i + n:])
                if not s.attempt(c): i += n
            n //= 2
    def elements(s):
        i = 0
        while True:
            spots = [(k, q, j) for k in range(len(s.case.stacks)) for q, e in enumerate(s.case.stacks[k].iter()) for j in range(len(e))]
            if i >= len(spots): return
            k, q, j = spots[i]; c = s.case.copy(); e = list(c.stacks[k].iter())[q]; e.remove(e[j])
            if not s.attempt(c): i += 1
    def attributes(s):
        for k in range(len(s.case.stacks)):
            for q in range(len(list(s.case.stacks[k].iter()))):
                for a in list(list(s.case.stacks[k].iter())[q].attrib):
                    if a not in ('id', 'name', 'rect', 'format', 'width', 'height', 'background', 'src', 'field', 'home'): c = s.case.copy(); del list(c.stacks[k].iter())[q].attrib[a]; s.attempt(c)
    def script(s, n):
        def el(c): return [e for r in c.stacks for e in r.iter('script')][n]
        def lines(c): return [l for l in (el(c).text or '').split('\n') if l.strip()]
        def put(c, ls): el(c).text = '\n'.join(ls) + '\n'
        ind = lambda l: len(l) - len(l.lstrip())
        def block(ls, i):
            j = i + 1
            while j < len(ls) and ind(ls[j]) > ind(ls[i]): j += 1
            return j
        # whole blocks, largest first; then a block replaced by its body; then pass
        changed = True
        while changed and s.tries < s.budget:
            changed = False; i = 0
            while i < len(lines(s.case)):
                ls = lines(s.case); j = block(ls, i); e = j
                while e < len(ls) and ind(ls[e]) == ind(ls[i]) and re.match(r'\s*(elif|else|except|finally)\b', ls[e]): e = block(ls, e)
                tries = [ls[:i] + ls[e:], ls[:i] + ls[j:]] if e != j else [ls[:i] + ls[j:]]
                if j > i + 1: d = ind(ls[i + 1]) - ind(ls[i]); body = [l[d:] for l in ls[i + 1:j]]; tries += [ls[:i] + body + ls[e:], ls[:i + 1] + [' ' * ind(ls[i + 1]) + 'pass'] + ls[j:]]
                elif ls[i].strip() != 'pass': tries += [ls[:i] + [' ' * ind(ls[i]) + 'pass'] + ls[j:]]
                for t in tries:
                    c = s.case.copy(); put(c, t)
                    if len(t) <= len(ls) and t != ls and s.attempt(c): changed = changed or len(t) < len(ls); break
                else: i += 1; continue
                if len(lines(s.case)) == len(ls): i += 1
    def expressions(s, n):
        def el(c): return [e for r in c.stacks for e in r.iter('script')][n]
        i = 0
        while s.tries < s.budget:
            try: t = ast.parse(el(s.case).text or '')
            except SyntaxError: return
            spots = [(p, f, k) for p in ast.walk(t) for f, v in ast.iter_fields(p) for k in (range(len(v)) if isinstance(v, list) else [None]) if isinstance(v[k] if k is not None else v, ast.expr) and not (isinstance(p, ast.AnnAssign) and f == 'annotation') and f not in ('returns', 'annotation', 'bases', 'targets', 'target')]
            if i >= len(spots): return
            p, f, k = spots[i]; old = getattr(p, f)[k] if k is not None else getattr(p, f); kids = [x for x in ast.iter_child_nodes(old) if isinstance(x, ast.expr)] if not isinstance(old, ast.Constant) else []; done = False
            for new in kids + ([ast.Constant(v) for v in (0, '', 1)] if not isinstance(old, (ast.Constant, ast.Name)) else []) + (['drop'] if k is not None and isinstance(p, (ast.Call, ast.List)) and f in ('args', 'elts') else []):
                if new == 'drop':
                    if len(getattr(p, f)) < 2: continue
                    getattr(p, f).pop(k)
                elif k is not None: getattr(p, f)[k] = new
                else: setattr(p, f, new)
                try: text = ast.unparse(t)
                except Exception: text = None
                if text and len(text) <= len(el(s.case).text):
                    c = s.case.copy(); el(c).text = text + '\n'
                    if s.attempt(c): done = True; break
                if new == 'drop': getattr(p, f).insert(k, old)
                elif k is not None: getattr(p, f)[k] = old
                else: setattr(p, f, old)
            if not done: i += 1
    def go(s):
        if not s.kind: return s.case
        last = None
        while last != s.case.weight() and s.tries < s.budget:
            last = s.case.weight(); s.ddmin(lambda c: c.events, lambda c, l: setattr(c, 'events', l)); s.ddmin(lambda c: c.stacks, lambda c, l: setattr(c, 'stacks', l)); s.elements()
            for n in range(len([e for r in s.case.stacks for e in r.iter('script')])): s.script(n); s.expressions(n); s.script(n)
            s.attributes()
        return s.case
def shrink(project, inp, out, build, options=('--max-steps', '100000')):
    s = Shrinker(Case.load(project, inp), build, out, options); before = s.case.size(); case = s.go(); case.write(out + '/small'); return s, before
def main():
    a = argparse.ArgumentParser(); a.add_argument('project'); a.add_argument('input'); a.add_argument('out'); a.add_argument('--build', default='build/release'); o = a.parse_args(); os.makedirs(o.out, exist_ok=True)
    s, before = shrink(o.project, o.input, o.out, os.path.abspath(o.build))
    if not s.kind: print('the engines agree on this project'); return 1
    print(f'{s.kind}: {before} lines and events down to {s.case.size()} in {s.tries} tries, see {o.out}/small')
    for r in s.case.stacks:
        for e in r.iter('script'): print(e.text)
    return 0
if __name__ == '__main__': sys.exit(main())

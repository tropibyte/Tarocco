"""What a script, a stack or an input file uses, as a set of short names. The universe is everything the compiler's own conformance corpora use."""
import ast, glob, os, re, textwrap, warnings, xml.etree.ElementTree as ET
from lib import ROOT, read
warnings.simplefilter('ignore')
SKIP = {'Load', 'Store', 'Del', 'Module', 'arguments', 'arg', 'Constant', 'alias', 'comprehension', 'ExceptHandler', 'withitem', 'keyword', 'Import'}
RESERVED = None
def reserved():
    global RESERVED
    if RESERVED is None: RESERVED = dict(re.findall(r'RW\((\w+), (\w+)\)', read(ROOT + '/src/lang/reserved.def')))
    return RESERVED
def of_script(src):
    o = set(); t = ast.parse(src); words = reserved()
    own_m = {f.name for c in ast.walk(t) if isinstance(c, ast.ClassDef) for f in c.body if isinstance(f, ast.FunctionDef)}
    own_a = {n.attr for n in ast.walk(t) if isinstance(n, ast.Attribute) and isinstance(n.value, ast.Name) and n.value.id == 'self'} | {n.target.id for c in ast.walk(t) if isinstance(c, ast.ClassDef) for n in c.body if isinstance(n, ast.AnnAssign)} | {q.id for c in ast.walk(t) if isinstance(c, ast.ClassDef) for n in c.body if isinstance(n, ast.Assign) for q in n.targets}
    called = {id(n.func) for n in ast.walk(t) if isinstance(n, ast.Call)}
    for n in ast.walk(t):
        k = type(n).__name__
        if k not in SKIP: o.add(k)
        if isinstance(n, ast.Constant): o.add('const:' + type(n.value).__name__)
        elif isinstance(n, ast.AugAssign): o.add('aug:' + type(n.op).__name__)
        elif isinstance(n, ast.Name) and words.get(n.id) in ('Object', 'Function', 'Special', 'Exception', 'Type'): o.add('word:' + n.id)
        elif isinstance(n, ast.Attribute):
            if isinstance(n.value, ast.Name) and n.value.id == 'math': o.add('math.' + n.attr)
            elif id(n) in called:
                if n.attr not in own_m and n.attr not in own_a: o.add('method:' + n.attr)
            elif n.attr not in own_a and n.attr not in own_m: o.add('attribute:' + n.attr)
        elif isinstance(n, ast.Compare) and len(n.ops) > 1: o.add('chained comparison')
        elif isinstance(n, ast.Assign):
            if len(n.targets) > 1: o.add('several assignment targets')
            for x in n.targets:
                if isinstance(x, ast.Tuple): o.add('unpacking')
                if isinstance(x, ast.Subscript): o.add('store to slice' if isinstance(x.slice, ast.Slice) else 'store to item')
                if isinstance(x, ast.Attribute): o.add('store to attribute')
        elif isinstance(n, (ast.For, ast.While)) and n.orelse: o.add(k + ' else')
        elif isinstance(n, ast.If) and n.orelse: o.add('if else')
        elif isinstance(n, ast.Try):
            if n.orelse: o.add('try else')
            if n.finalbody: o.add('try finally')
            for h in n.handlers: o.add('except all' if h.type is None else 'except tuple' if isinstance(h.type, ast.Tuple) else 'except name'); h.name and o.add('except as')
        elif isinstance(n, ast.Raise): o.add('raise again' if n.exc is None else 'raise')
        elif isinstance(n, ast.FunctionDef):
            if n.args.defaults: o.add('default value')
            if n.returns: o.add('return annotation')
            if any(a.annotation for a in n.args.args): o.add('parameter annotation')
            if n.name.startswith('_') and not n.name.startswith('__'): o.add('private function')
        elif isinstance(n, ast.ClassDef): o.add('derived class' if n.bases else 'class'); n.name != '' and any(isinstance(b, ast.Name) and b.id == 'Exception' for b in n.bases) and o.add('own exception')
        elif isinstance(n, ast.Slice): o.add('slice step' if n.step else 'slice')
        elif isinstance(n, ast.comprehension): n.ifs and o.add('comprehension if'); isinstance(n.target, ast.Tuple) and o.add('comprehension unpacking')
        elif isinstance(n, (ast.ListComp, ast.DictComp)) and len(n.generators) > 1: o.add('nested comprehension')
        elif isinstance(n, ast.FormattedValue): n.conversion > 0 and o.add('conversion !' + chr(n.conversion)); n.format_spec and o.add('format')
        elif isinstance(n, ast.Call) and n.keywords: o.update('keyword ' + q.arg if q.arg in ('reverse', 'sep', 'end') else 'keyword argument' for q in n.keywords)
        elif isinstance(n, ast.Return) and n.value is None: o.add('return nothing')
        elif isinstance(n, ast.AnnAssign) and n.value is None: o.add('declared attribute')
    return o
def scripts_of(path):
    """Every script of a stack file, inline or beside it."""
    o = []
    for e in ET.parse(path).iter('script'): o.append(read(os.path.join(os.path.dirname(path), e.get('src'))) if e.get('src') else textwrap.dedent(e.text or ''))
    return o
def of_xml(path):
    o = set()
    for e in ET.parse(path).iter():
        o.add('<' + e.tag + '>')
        for k, v in e.attrib.items():
            o.add(f'<{e.tag} {k}>')
            if k in ('style', 'theme', 'align', 'font') or (e.tag == 'tool' and k == 'name') or (e.tag == 'key' and k == 'name') or (e.tag == 'arg' and k == 'type'): o.add(f'<{e.tag} {k}={v.lower()}>')
    return o
def of_stack_file(path):
    o = of_xml(path)
    for t in scripts_of(path): o |= of_script(t)
    return o
def of_samples():
    """Per sample folder: everything its stacks, scripts and recorded inputs use."""
    o = {}
    for d in sorted(glob.glob(ROOT + '/samples/*/')):
        o[os.path.basename(d[:-1])] = set().union(*(of_stack_file(p) for p in glob.glob(d + '*.xml')))
    return o
def universe(work):
    """What the hand-written cases use: the conformance programs and the Tarocco cases. Returns {construct: first place seen}."""
    from taro_cases import CASES
    o = {}
    for p in sorted(glob.glob(ROOT + '/tests/conf/*.py')):
        for k in of_script(read(p)): o.setdefault(k, os.path.basename(p))
    for name, _, files, inp, _ in [c[:5] for c in CASES]:
        d = f'{work}/{name}'; os.makedirs(d, exist_ok=True)
        for f, t in files.items(): open(f'{d}/{f}', 'wb' if isinstance(t, bytes) else 'w').write(t)
        open(d + '/in.xml', 'w').write(inp if inp.startswith('<input') else f'<input format="1">{inp}</input>')
        for f in files:
            if f.endswith('.xml'):
                for k in of_stack_file(f'{d}/{f}'): o.setdefault(k, 'case ' + name)
        for k in of_xml(d + '/in.xml'): o.setdefault(k, 'case ' + name)
    for w, k in reserved().items():
        if k in ('Object', 'Type', 'Special', 'Function', 'Exception'): o.setdefault('word:' + w, 'the reserved word list')
    for k in vocabulary(): o.setdefault(k, 'the stack and input formats')
    return o
EVENTS = [(t, k) for t, ks, ko in re.findall(r'\{"(\w+)", "([\w ]*)", "([\w ]*)", \w+\}', read(ROOT + '/src/world/edit.cpp')) for k in [''] + ks.split() + ko.split()]
def names(path, var): return re.findall(r'"([^"]+)"', re.search(var + r'\[\] = \{([^}]*)\}', read(ROOT + path))[1])
LOOKS = 'id name rect visible fill color border radius border_width font text_size text_style align style'.split()
XML = {'stack': 'format name width height theme fill home'.split(), 'background': 'id name fill'.split(), 'card': 'id name background fill'.split(), 'button': LOOKS + 'label enabled hilite auto_hilite palette family'.split(), 'field': LOOKS + 'lock_text wrap shared'.split(), 'fieldtext': ['field'], 'script': ['src'], 'image': ['id', 'src'], 'paint': ['src'], 'project': 'format name start'.split(), 'text': [], 'input': ['format', 'date'], 'arg': ['type']}
def vocabulary():
    """Every element, attribute and listed value of the stack and input formats."""
    o = {f'<{t}>' for t in XML} | {f'<{t} {a}>' for t, l in XML.items() for a in l} | {f'<{t} {k}>' if k else f'<{t}>' for t, k in EVENTS}
    st = names('/src/world/world.cpp', 'kStyles'); o |= {f'<button style={x}>' for x in st if x != 'scrolling'} | {f'<field style={x}>' for x in st if x not in ('checkbox', 'radio', 'default', 'link')} | {f'<stack theme={x}>' for x in names('/src/world/world.cpp', 'kThemes')} | {f'<field align={x}>' for x in names('/src/world/world.cpp', 'kAligns')}
    o |= {f'<field font={x.lower()}>' for x in re.findall(r'^FONT\(\w+, "([^"]+)"', read(ROOT + '/src/text/fonts.def'), re.M)} | {f'<tool name={x}>' for x in names('/src/world/paint.cpp', 'kTools')} | {f'<arg type={x}>' for x in ('int', 'float', 'bool', 'str')}
    return o | {f'<key name={x}>' for x in re.search(r'keys = "([^"]+)"', read(ROOT + '/src/world/edit.cpp'))[1].split()}

class Node:
    def __init__(self, v: int, next: "Node | None" = None):
        self.v = v
        self.next = next
        self.tag: str | None = None

class Base:
    def who(self):
        return "base"

class Kid(Base):
    def __init__(self, n: int):
        self.n = n
    def who(self):
        return "kid" + str(self.n)
    def only(self):
        return self.n * 2

g: int | None = 5
box: Node | None = None
opts: dict[str, int | None] = {"a": 1, "b": None}

def clear():
    global g
    g = None
    return 0

def loop1(xs: list[int | None]):
    x: int | None = xs[0]
    out: list[str] = []
    for y in xs:
        if x is not None:
            out.append(str(x + 1))
            x = y
            out.append(str(x))
        else:
            out.append("was none")
            x = y
    return out

def loop2(n: Node | None):
    t = 0
    while n is not None and t < 100:
        t += n.v
        m = n.next
        if m is None:
            break
        n = m
    if n is None:
        return -1
    return t * 1000 + n.v

def tries(k: int):
    x: int | None = 1
    try:
        if k == 0:
            x = None
            raise ValueError("a")
        x = 5 // k
    except ValueError:
        if x is None:
            x = 77
    finally:
        y = x
    return x, y

def two(a: int | None, b: int | None):
    if a is None or b is None:
        return "one missing"
    return str(a * b)

def early(a: Node | None, b: str | None):
    if not a:
        return "no node"
    if b is None:
        b = "dflt"
    a.tag = b
    if a.tag is not None:
        n = len(a.tag)
        a.tag = None
        return b + str(n) + str(a.tag)
    return "never"

def kinds(xs: list[Base]):
    out: list[str] = []
    for x in xs:
        if isinstance(x, Kid):
            out.append(f"{x.who()} {x.only()}")
        elif not isinstance(x, Kid):
            out.append(x.who())
    k: Base = Kid(9)
    if isinstance(k, Kid) and k.only() > 10:
        out.append("big " + str(k.n))
    k = Base()
    out.append(k.who())
    return out

def reassign(x: int | None):
    if x is None:
        x = 3
    y = x + 1
    x = None
    z = x
    if x is None:
        x = y
    return x + y, z

def globs():
    global g, box
    r: list[str] = []
    if g is not None:
        r.append(str(g + 1))
        clear()
        r.append(str(g))
    if g is None:
        g = 10
        r.append(str(g * 2))
    box = Node(1, Node(2))
    if box.next is not None:
        r.append(str(box.next.v))
        box.next = None
    r.append(str(box.next is None))
    return r

def multi():
    a = b = None
    c, d = None, 5
    if d > 3:
        a = 1
        c = "s"
    return a, b, c, d, a is None, c == "s"

def dicts():
    v = opts.get("a")
    w = opts["b"]
    out = [v, w, opts.get("zz")]
    if v is not None:
        out.append(v + 1)
    opts["b"] = 7
    q = opts["b"]
    return out, q if q is not None else 0, [k for k, o in opts.items() if o], [o + 1 for o in opts.values() if o is not None]

def boxed():
    xs: list[int | None] = []
    xs.append(1)
    xs.append(None)
    xs += [3]
    xs.insert(1, 8)
    xs[0] = None
    f: list[float | None] = [1.5, None]
    b = [True, None]
    t = (1, None, 2.5)
    u: tuple[int | None, str | None] = (None, "x")
    return xs, xs.index(3), xs.count(None), 8 in xs, f, b, t, u, xs == [None, 8, None, 3], [x if x is not None else -1 for x in xs]

def chain(n: Node):
    return n.next.next.v if n.next and n.next.next else -1

def bools(f: bool | None, s: str | None, l: list[int] | None, z: float | None):
    return [("t" if f else "f"), ("t" if s else "f"), ("t" if l else "f"), ("t" if z else "f"), str(not f), s or "none", str(l or [0]), str(z or 1.5)]

def cond_expr(a: int | None):
    b = a + 1 if a is not None else None
    c = b if b else 0
    return c if c > 0 and a is not None and a > 1 else -c

def opt_param(a: int | None, n: Node | None):
    return _inner(a, n=n)

def _inner(a: int | None = None, n: Node | None = None, s: str = "d"):
    return f"{a}{'node' if n else 'none'}{s}"

def main():
    print(loop1([1, None, 2, 3]), loop1([None, 1]))
    print(loop2(None), loop2(Node(1)), loop2(Node(1, Node(2, Node(3)))))
    print(tries(0), tries(2), two(1, None), two(3, 4))
    try:
        print(tries(6), tries(-1))
        tries(10 ** 3 - 1000)
    except ZeroDivisionError as e:
        print(e)
    print(early(None, "x"), early(Node(1), None), early(Node(1), "abc"))
    print(kinds([Base(), Kid(1), Kid(2)]), reassign(None), reassign(5))
    print(globs(), globs(), multi(), dicts())
    print(boxed(), chain(Node(1)), chain(Node(1, Node(2, Node(3)))))
    print(bools(None, None, None, None), bools(True, "s", [1], 2.5), bools(False, "", [], 0.0))
    print(cond_expr(None), cond_expr(0), cond_expr(5), cond_expr(-1), opt_param(None, None), opt_param(3, Node(1)))
    for v in [None, 0, 4]:
        if v:
            print("truthy", v + 1)
        elif v is None:
            print("none")
        else:
            print("zero", v)

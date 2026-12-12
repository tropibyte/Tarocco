def lookup(d: dict[str, int], k: str) -> int | None:
    return d.get(k)

def half(n: int):
    if n % 2:
        return None
    return n / 2

def first(xs: list[str]):
    for x in xs:
        return x
    return None

def label(n: int | None):
    if n is None:
        return "none"
    return "n=" + str(n + 1)

def flag(b: bool | None):
    if b:
        return "true"
    if b is None:
        return "unset"
    return "false"

def pick(a: str | None, b: str | None):
    return a or b or "default"

def both(a: int | None, b: int | None):
    if a is not None and b is not None:
        return a + b
    if a is None and b is None:
        return -1
    return 0

def early(s: str | None):
    if s is None:
        return 0
    return len(s)

def not_form(s: str | None):
    if not s:
        return "empty"
    return s.upper()

def loop_narrow(xs: list[int | None]):
    t = 0
    for x in xs:
        if x is None:
            continue
        t += x
    return t

def _cond(x: int | None):
    return x if x is not None else 0

def _while(n: int | None):
    steps = 0
    while n is not None and n < 5:
        n = n + 2 if n != 3 else None
        steps += 1
    return steps, n

def main():
    d = {"a": 1}
    print(lookup(d, "a"), lookup(d, "b"), half(4), half(3), first(["q"]), first([]))
    print(label_(None), label_(4), flag(True), flag(False), flag(None))
    print(pick(None, None), pick("", "b"), pick("a", None), both(1, 2), both(None, 2), both(None, None))
    print(early(None), early("four"), not_form(None), not_form(""), not_form("x"), loop_narrow([1, None, 3]))
    print(_cond(None), _cond(7), _while(0), _while(1), _while(None))
    x: int | None = None
    for i in range(4):
        if x is None:
            x = i
        else:
            x += 10
        print(x)
    y = None
    if len(d) > 0:
        y = 2.5
    print(y, y == 2.5, y == None, y != None, None is None, None == y)
    z: list[int] | None = None
    if z is None:
        z = []
    z.append(1)
    print(z)
    print([None, 1] == [None, 1], {"a": None} == {"a": None}, (1, None) == (1, None), [None] != [None])
    w: str | None = "abc"
    print(w, w.upper(), w == "abc", "b" in w, len(w), f"{w}", w is not None)
    try:
        w = None
        u: str | None = first([])
        print(u.upper())
    except AttributeError as e:
        print(e)
    v = lookup(d, "zz")
    print(v if v else -7, not v, bool(v), v or 9)
    try:
        q: list[int] | None = None if d else [1]
        print(q[0])
    except TypeError as e:
        print(e)
    try:
        q2: list[int] | None = None if d else [1]
        print(len(q2))
    except TypeError as e:
        print(e)
    try:
        q3: list[int] | None = None if d else [1]
        for k in list_(q3):
            print(k)
    except TypeError as e:
        print(e)
    try:
        q4: list[int] | None = None if d else [1]
        q4[0] = 5
    except TypeError as e:
        print(e)

def label_(n: int | None):
    return label(n)

def list_(q: list[int] | None) -> list[int]:
    if q is None:
        raise TypeError("'NoneType' object is not iterable")
    return q

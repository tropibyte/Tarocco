class N:
    def __init__(self, v: int, next: "N | None" = None):
        self.v = v
        self.next = next
        self.data = [str(v)] * 3
        self.map = {v: "v" + str(v)}

keep: list[N] = []
cache: dict[str, list[int]] = {}

def build(n: int):
    head: N | None = None
    for i in range(n):
        head = N(i, head)
    return head

def length(h: N | None):
    c = 0
    while h is not None:
        c += h.v + len(h.data) + len(h.map[h.v])
        h = h.next
    return c

def churn(k: int):
    s = ""
    parts: list[str] = []
    for i in range(k):
        s = s + chr(97 + i % 26)
        if len(s) > 40:
            parts.append(s)
            s = ""
    return len(parts), parts[-1]

def strings(n: int):
    acc: list[tuple[int, str, list[float]]] = []
    for i in range(n):
        acc.append((i, f"item {i}", [i / 2, i * 1.5]))
    return acc

def throws(n: int):
    ok = 0
    for i in range(n):
        try:
            xs = [str(i)] * 4
            if i % 2:
                raise ValueError("no " + xs[3])
            ok += len(xs)
        except ValueError as e:
            ok += len(str(e))
    return ok

def main():
    h = build(200)
    keep.append(build(50) or N(0))
    print(length(h), churn(3000))
    for r in range(20):
        g = build(50)
        cache[str(r % 5)] = [len(keep), length(g)]
    print(cache, length(keep[0]))
    a = strings(100)
    print(a[7], a[99], len(a), throws(200))
    m: dict[str, list[str]] = {}
    for i in range(300):
        m.setdefault(str(i % 7), []).append("x" * (i % 5))
    print([len(m[k]) for k in m], m["3"][:4])
    cyc = N(1)
    cyc.next = cyc
    print(cyc.next.next.v)
    o: list[int | None] = [i if i % 3 else None for i in range(50)]
    print(o[:7], sum([q for q in o if q is not None]))

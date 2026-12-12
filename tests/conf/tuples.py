def swap(p: tuple[int, str]):
    a, b = p
    return (b, a)

def minmax(xs: list[int]):
    return min(xs), max(xs)

def main():
    t = (1, "two", 3.0)
    print(t, t[0], t[1], t[-1], len(t), (1,), (1, 2) == (1, 2), (1, 2) < (1, 3), (1, "a") < (1, "b"), (2, 0) > (1, 9))
    a, b, c = t
    print(a, b, c, swap((5, "x")))
    x, y = 1, 2
    x, y = y, x
    print(x, y)
    lo, hi = minmax([3, 1, 2])
    print(lo, hi, minmax([7]))
    (p, q), r = (1, 2), 3
    print(p, q, r)
    pts = [(1, 2), (3, 4)]
    for px, py in pts:
        print(px + py)
    for i, (m, n) in enumerate(pts):
        print(i, m, n)
    print(pts, [v for v, _ in pts], sum([u * v for u, v in pts]), (3, 4) in pts, pts.index((3, 4)))
    print(1 in (1, 2, 3), 5 in (1, 2, 3), "a" in ("a", "b"), 1.5 not in (1.5, 2.5))
    for z in (10, 20, 30):
        print(z)
    d = {"k": (1, [2])}
    d["k"][1].append(3)
    print(d, ((1, 2), (3, (4, 5))), (), (None, 1))
    i = j = 5
    i += 1
    print(i, j)
    e = [0, 0, 0]
    k = 0
    k, e[k] = 1, 9
    print(k, e)
    o = (1, None)
    print(o, o[1] is None, divmod(17, 5), divmod(-17, 5))
    g = 1, 2
    print(g)
    fib = [0, 1]
    aa, bb = 0, 1
    while bb < 50:
        aa, bb = bb, aa + bb
        fib.append(aa)
    print(fib)

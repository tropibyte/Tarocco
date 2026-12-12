def get(xs: list[int], i: int):
    try:
        return str(xs[i])
    except IndexError as e:
        return str(e)

def main():
    a = [3, 1, 2]
    b = a
    a.append(4)
    print(a, b, len(a), a == b)
    a.extend([5, 6])
    a.insert(0, 0)
    a.insert(-1, 99)
    a.insert(100, 100)
    a.insert(-100, -100)
    print(a, a.index(99), a.count(1), 99 in a, 77 in a, 77 not in a)
    print(a.pop(), a.pop(0), a.pop(-2), a)
    a.remove(3)
    a.reverse()
    print(a, a[::-1], a[1:3], a[-2:], a[::2], a[::-2], a[5:1:-1], a[:], a[10:], a[3:0:-1])
    a.sort()
    print(a, sorted(a, reverse=True))
    a.sort(reverse=True)
    print(a, get(a, 0), get(a, -1), get(a, 50), get(a, -50))
    a[0] = 7
    a[-1] = 8
    a[1] += 100
    del a[0]
    del a[-1]
    print(a)
    for act in range(8):
        try:
            if act == 0:
                a[99] = 1
            elif act == 1:
                del a[99]
            elif act == 2:
                e: list[int] = []
                e.pop()
            elif act == 3:
                a.pop(99)
            elif act == 4:
                a.remove(12345)
            elif act == 5:
                print(a.index(12345))
            elif act == 6:
                print(a[::0])
            else:
                print(max(a[0:0]))
        except (IndexError, ValueError) as err:
            print(act, err)
    print([1] + [2, 3], [0] * 3, 2 * ["x"], [1][0:0] * 5 == [1][0:0], [1, 2] * -1)
    c = [[1, 2], [3]]
    d = c.copy()
    d[0].append(9)
    d.append([4])
    print(c, d)
    g = [[0] * 2 for _ in range(3)]
    g[1][1] = 5
    print(g, [x for row in g for x in row], [[j * i for j in range(3)] for i in range(3)])
    print([x * x for x in range(10) if x % 2 == 0], [(x, y) for x in range(3) for y in range(x)], [s.upper() for s in ["a", "b"]], [x for x in [1, 2, 3, 4] if x > 1 if x < 4])
    print([1, 2] == [1, 2], [1, 2] < [1, 3], [1] < [1, 0], [2] > [1, 9], [] < [1], [1, 2] != [2, 1], ["a"] <= ["a"])
    q = [1, 2]
    r = q
    q += [3]
    print(q, r)
    r = r + [4]
    print(q, r)
    s = ["b", "C", "a"]
    s.sort()
    print(s, sorted(s), max(s), min(s))
    fl = [2.5, -1.0, 2.5]
    fl.sort()
    print(fl, sorted([(2, "b"), (1, "z"), (2, "a")]), sorted([[2], [1, 5], [1]]))
    x, y = [10, 20]
    print(x, y)
    try:
        x, y = [1, 2, 3]
    except ValueError as err:
        print(err)
    try:
        x, y = [1]
    except ValueError as err:
        print(err)
    w: list[int] = []
    for i in range(5):
        w.append(i)
        if len(w) > 3:
            w.clear()
    print(w, bool(w), not w, not [1][1:])
    ms = [1, 2, 3]
    for m in ms:
        if m < 10:
            ms.append(m + 10)
    print(ms)
    it = [5, 6, 7]
    for i, v in enumerate(it):
        print(i, v)
    for i, vv in enumerate("ab", 10):
        print(i, vv)
    for p, o in zip([1, 2, 3], "ab"):
        print(p, o)
    print(list(range(5)), list(range(2, 10, 3)), list(range(5, 0, -2)), list(reversed([1, 2])), list(enumerate(["a"])), list(zip([1], [2.5])), list(reversed(range(1, 10, 4))), list(range(0)), list("hey"))
    print(sum([1, 2, 3]), any([0, 0, 1]), all([1, 1, 0]), any([]), all([]), any([""]), all(["a"]))
    n = [None, 1, 2]
    print(n, None in n, n.index(None), n.count(1), 1 in n, [k for k in n if k is not None])
    nested = [[1, [2, 3][0]], [4]]
    print(nested, str(nested), repr(["it's"]))

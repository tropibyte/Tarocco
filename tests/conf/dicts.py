def get(d: dict[str, int], k: str):
    try:
        return d[k]
    except KeyError as e:
        print("missing", e, repr(e))
        return -1

def main():
    d = {"a": 1, "b": 2}
    d["c"] = 3
    d["a"] = 10
    print(d, len(d), "a" in d, "z" in d, "z" not in d, get(d, "b"), get(d, "q"))
    print(d.get("a"), d.get("zz"), d.get("zz", 5), d.pop("b"), d.pop("zz", 99), d)
    try:
        d.pop("nope")
    except KeyError as e:
        print(e)
    for k in d:
        print(k, d[k])
    for k, v in d.items():
        print(k, v)
    print(list(d.keys()), list(d.values()), list(d.items()), list(d), sorted(d))
    d["b"] = 7
    del d["a"]
    print(d)
    try:
        del d["a"]
    except KeyError as e:
        print(e)
    n: dict[int, str] = {}
    for i in range(20):
        n[i * 7 % 20] = str(i)
    print(n)
    for i in range(0, 20, 2):
        del n[i]
    for i in range(100, 110):
        n[i] = "x" + str(i)
    print(n, len(n))
    try:
        print(n[55])
    except KeyError as e:
        print(e, repr(e))
    c = n.copy()
    c.clear()
    c[1] = "one"
    print(len(n), c, c == {1: "one"}, c != {1: "two"}, {"a": 1, "b": 2} == {"b": 2, "a": 1})
    u = {"x": 1}
    u.update({"y": 2, "x": 5})
    print(u, u.setdefault("x", 100), u.setdefault("z", 100), u)
    sq = {i: i * i for i in range(5)}
    inv = {v: k for k, v in sq.items() if v % 2 == 0}
    print(sq, inv)
    counts: dict[str, int] = {}
    for w in "the cat the dog the end".split():
        counts[w] = counts.get(w, 0) + 1
    print(counts)
    counts["the"] += 10
    print(counts, sum(counts.values()), max(counts.values()), bool(counts), not counts)
    try:
        for k in counts:
            counts[k + "!"] = 1
    except RuntimeError as e:
        print(e)
    try:
        for k in counts:
            del counts[k]
    except RuntimeError as e:
        print(e)
    print(counts)
    groups: dict[str, list[str]] = {}
    for name in ["ann", "bob", "al", "cy", "bea"]:
        groups.setdefault(name[0], []).append(name)
    print(groups)
    m = {1: {"in": [1, 2]}, 2: {}}
    m[1]["in"].append(3)
    print(m)
    nn = {"k": None, "v": 5}
    print(nn, nn["k"], nn.get("k"), nn.get("v"))
    keys = []
    for k, v in {"one": 1, "two": 2}.items():
        keys.append(f"{k}={v}")
    print(", ".join(keys), {"a": 1.5}, {"t": (1, "x")})
    emp: dict[str, int] = {}
    print(emp, len(emp), list(emp))

def demo() -> list[str]:
    a = [5, 3, 8, 1]
    a.sort()
    b = list(a)
    b.reverse()
    b.insert(1, 99)
    b.extend([7, 7])
    last = b.pop()
    b.remove(7)
    del b[0]
    out = [f"lists: {a} {b} {last} {b.index(99)} {b.count(3)} {a[1:3]} {a[::-2]} {sorted(a, reverse=True)} {a + [0] * 2}"]
    table = [[r * c for c in range(1, 4)] for r in range(1, 4)]
    flat = [x for row in table for x in row if x % 2 == 0]
    out.append(f"nested: {table} {flat} {sum(flat)} {min(flat)} {max(flat)} {any([x > 8 for x in flat])} {all([x > 1 for x in flat])}")
    groups: dict[int, list[str]] = {}
    for w in ["pear", "fig", "plum", "kiwi", "nut"]:
        groups.setdefault(len(w), []).append(w)
    out.append(f"dicts: {groups} {list(groups.keys())} {list(groups.values())} {4 in groups} {groups.get(9, ['none'])}")
    ages = {"Ada": 36, "Alan": 41}
    ages.update({"Grace": 85})
    older = {k: v + 1 for k, v in ages.items() if v > 40}
    older.pop("Alan")
    out.append(f"{older} {ages} {len(ages)}")
    ages.clear()
    pair = (3, "three")
    n, name = pair
    first, second = second_first(1, 2)
    x = y = n
    out.append(f"tuples: {pair} {name} {first} {second} {(1, 2) < (1, 3)} {x} {y} {list(enumerate(['a', 'b']))} {list(zip([1, 2], ['x', 'y']))} {ages}")
    return out

def second_first(a: int, b: int) -> tuple[int, int]:
    return b, a

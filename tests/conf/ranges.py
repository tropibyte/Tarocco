def main():
    for a, b, c in [(0, 5, 1), (5, 0, -1), (0, 10, 3), (10, 0, -3), (3, 3, 1), (0, 5, -1), (-5, 5, 5), (9223372036854775800, 9223372036854775807, 3), (-9223372036854775800, -9223372036854775808, -5)]:
        print([i for i in range(a, b, c)], [i for i in reversed(range(a, b, c))])
    try:
        for i in range(0, 1, 0):
            print(i)
    except ValueError as e:
        print(e)
    n = 3
    for i in range(n):
        n += 10
        print(i)
    for i in range(3):
        for i in range(2):
            print("in", i)
        print("out", i)
    print(sum(range(101)), max(range(5)), min(range(3, 9)), list(enumerate(range(3), 1)), list(zip(range(3), range(9, 0, -1))), sorted(range(5, 0, -1)), any(range(1)), all(range(1, 3)))
    print([x + y for x, y in zip([1, 2], [3, 4])], [(i, j) for i, (j, _) in enumerate(zip("ab", "cd"))])
    for i, (a1, b1) in enumerate(zip([1, 2], ["x", "y"])):
        print(i, a1, b1)
    for k, (i, v) in {"a": (1, 2)}.items():
        print(k, i, v)
    for ch in reversed("xyz"):
        print(ch)
    xs = [1, 2, 3]
    for x in reversed(xs):
        print(x)
        if x == 3:
            xs.append(9)
    i = 100
    for i in range(0):
        pass
    print(i, "ok")
    print({k: v for k, v in zip("abc", range(3))}, [c for c in reversed([1, 2])], list(enumerate({"x": 1})))
    for a2, b2 in [[1, 2], [3, 4]]:
        print(a2, b2)
    print([y for x in [[1], [2, 3]] for y in x], [i * j for i in range(3) if i for j in range(i)])

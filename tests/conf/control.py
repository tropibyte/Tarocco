def classify(n: int):
    if n < 0:
        return "neg"
    elif n == 0:
        return "zero"
    elif n < 10:
        return "small"
    else:
        return "big"

def search(xs: list[int], t: int):
    i = 0
    while True:
        if i >= len(xs):
            return -1
        if xs[i] == t:
            break
        i += 1
    return i

def side(s: str, v: bool):
    print(s, end_(v))
    return v

def end_(v: bool):
    return "T" if v else "F"

def nothing():
    pass

def main():
    for n in [-5, 0, 5, 50]:
        print(classify(n))
    print(find_([4, 5, 6], 5), find_([4], 9))
    for i in range(5):
        if i == 1:
            continue
        if i == 4:
            break
        for j in range(3):
            if j == 2:
                break
            print(i, j)
    n = 10
    while n > 0:
        n -= 3
        if n == 4:
            continue
        print(n)
    print(side("a", True) and side("b", False), side("c", False) and side("d", True), side("e", True) or side("f", False), side("g", False) or side("h", False))
    print(not side("i", True), side("j", False) or (side("k", True) and side("l", True)))
    if side("m", True) and not side("n", False):
        print("taken")
    x = 5
    y = 0
    print(x and y, x or y, y or x, y and x, x and 7 or 9, "" or "dflt", "s" and "t", [] or [1], 0.0 or 1.5)
    print("yes" if x > 3 else "no", ("a" if x else "b") + "c", 1 if not y else 2)
    print(nothing())
    z = nothing()
    print(z)
    total = 0
    for a in range(10):
        for b in range(a, 10):
            if (a + b) % 7 == 0:
                continue
            total += a * b
            if total > 500:
                break
        else_ = total
        if else_ > 400:
            break
    print(total)
    k = 0
    while k < 3: k += 1
    print(k); print("semi"); k = 9; print(k)
    for c in "ab": print(c)
    q = 0
    for q in range(3): pass
    print(q)
    for i in range(3):
        i = i * 10
        print(i)
    print(1 < 2 and 2 < 3, 1 if True else 2, not not 5, not 0)
    assert x == 5
    assert x, "never"
    try:
        assert x == 6, "x is " + str(x)
    except AssertionError as e:
        print("assert", e)
    try:
        assert not x
    except AssertionError as e:
        print("assert", e, repr(e))

def find_(xs: list[int], t: int):
    return search(xs, t)

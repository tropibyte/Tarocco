class NumStack:
    def __init__(self):
        self.items: list[float] = []
    def push(self, v: float):
        self.items.append(v)
    def pop(self):
        if not self.items:
            raise IndexError("stack empty")
        return self.items.pop()

def rpn(src: str):
    st = NumStack()
    for tok in src.split():
        if tok in ("+", "-", "*", "/"):
            b = st.pop()
            a = st.pop()
            if tok == "+":
                st.push(a + b)
            elif tok == "-":
                st.push(a - b)
            elif tok == "*":
                st.push(a * b)
            else:
                st.push(a / b)
        else:
            st.push(float(tok))
    return st.pop()

def primes(n: int):
    sieve = [True] * (n + 1)
    out: list[int] = []
    for i in range(2, n + 1):
        if sieve[i]:
            out.append(i)
            for j in range(i * i, n + 1, i):
                sieve[j] = False
    return out

def life(rows: list[str], gens: int):
    h = len(rows)
    w = len(rows[0])
    g = [[c == "#" for c in r] for r in rows]
    for _ in range(gens):
        ng = [[False] * w for _ in range(h)]
        for y in range(h):
            for x in range(w):
                n = 0
                for dy in (-1, 0, 1):
                    for dx in (-1, 0, 1):
                        if (dx or dy) and g[(y + dy) % h][(x + dx) % w]:
                            n += 1
                ng[y][x] = n == 3 or (n == 2 and g[y][x])
        g = ng
    return ["".join(["#" if c else "." for c in r]) for r in g]

def qsort(a: list[int]) -> list[int]:
    if len(a) <= 1:
        return a
    p = a[len(a) // 2]
    return qsort([x for x in a if x < p]) + [x for x in a if x == p] + qsort([x for x in a if x > p])

def lev(a: str, b: str):
    prev = list(range(len(b) + 1))
    for i, ca in enumerate(a):
        cur = [i + 1]
        for j, cb in enumerate(b):
            cur.append(min(prev[j + 1] + 1, cur[j] + 1, prev[j] + (0 if ca == cb else 1)))
        prev = cur
    return prev[-1]

def queens(n: int):
    cols: list[int] = []
    return place(cols, 0, n)

def place(cols: list[int], row: int, n: int) -> int:
    if row == n:
        return 1
    t = 0
    for c in range(n):
        ok = True
        for r, cc in enumerate(cols):
            if cc == c or abs(cc - c) == row - r:
                ok = False
                break
        if ok:
            cols.append(c)
            t += place(cols, row + 1, n)
            cols.pop()
    return t

def matmul(a: list[list[float]], b: list[list[float]]):
    return [[sum([a[i][k] * b[k][j] for k in range(len(b))], 0.0) for j in range(len(b[0]))] for i in range(len(a))]

def caesar(s: str, k: int):
    out = ""
    for c in s:
        if c.isupper():
            out += chr((ord(c) - 65 + k) % 26 + 65)
        elif c.islower():
            out += chr((ord(c) - 97 + k) % 26 + 97)
        else:
            out += c
    return out

def roman(n: int):
    r = ""
    for v, s in [(1000, "M"), (900, "CM"), (500, "D"), (400, "CD"), (100, "C"), (90, "XC"), (50, "L"), (40, "XL"), (10, "X"), (9, "IX"), (5, "V"), (4, "IV"), (1, "I")]:
        while n >= v:
            r += s
            n -= v
    return r

def main():
    print(rpn("3 4 + 2 * 7 /"), rpn("1 2 3 4 5 + + + +"))
    try:
        rpn("+")
    except IndexError as e:
        print(e)
    print(primes(60))
    for row in life([".....", "..#..", "..#..", "..#..", "....."], 3):
        print(row)
    print(qsort([5, 3, 9, 1, 5, 0, 7]), lev("kitten", "sitting"), count_words("The cat. The dog! the END"))
    print(queens(6), matmul([[1.0, 2.0], [3.0, 4.0]], [[5.0, 6.0], [7.0, 8.0]]))
    print(caesar("Hello, World!", 3), caesar(caesar("Hello", 3), -3), roman(1994), roman(2024))
    seed = 12345
    hist = [0] * 5
    for _ in range(1000):
        seed = (seed * 1103515245 + 12345) % 2147483648
        hist[seed % 5] += 1
    print(hist)

def count_words(t: str):
    return tally(t)

def tally(t: str):
    c: dict[str, int] = {}
    for w in t.lower().replace(".", "").replace("!", "").split():
        c[w] = c.get(w, 0) + 1
    return sorted([(-n, k) for k, n in c.items()])

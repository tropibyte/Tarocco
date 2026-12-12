def fact(n: int):
    return 1 if n <= 1 else n * fact(n - 1)

def fib(n: int):
    if n < 2:
        return n
    return fib(n - 1) + fib(n - 2)

def is_even(n: int):
    if n == 0:
        return True
    return is_odd(n - 1)

def is_odd(n: int):
    if n == 0:
        return False
    return is_even(n - 1)

def _helper(a, b=10, c="x", d=None):
    return f"{a} {b} {c} {d}"

def _opt(n):
    if n > 0:
        return n
    return None

def _mut(xs, x):
    xs.append(x)
    x = 100
    return len(xs)

def ack(m: int, n: int):
    if m == 0:
        return n + 1
    if n == 0:
        return ack(m - 1, 1)
    return ack(m - 1, ack(m, n - 1))

class Pair:
    def __init__(self, a, b):
        self.a = a
        self.b = b
    def show(self, x, y):
        return f"{self.a}{self.b}{x}{y}"

counter = 0
log = []
names: dict[str, int] = {"start": 1}
PI2 = 3.25 * 2
neg = -5
table = [[0] * 3 for _ in range(2)]
pair, other = 1, "two"
chain = alias = [1]

def bump(by):
    global counter, pair
    counter += by
    pair = counter * 2
    log.append(f"bump {by}")
    return counter

def read_only():
    return counter + len(log)

def order(n):
    log.append(str(n))
    return n

def hanoi(n: int, a: str, b: str, c: str, moves: list[str]):
    if n == 0:
        return
    hanoi(n - 1, a, c, b, moves)
    moves.append(a + c)
    hanoi(n - 1, b, a, c, moves)

def deep(n):
    if n == 0:
        return 0
    return 1 + deep(n - 1)

def collatz(n: int) -> int:
    steps = 0
    while n != 1:
        n = n // 2 if n % 2 == 0 else 3 * n + 1
        steps += 1
    return steps

def main():
    print(fact(10), fib(15), is_even(10), is_odd(7), ack(2, 3), collatz(27))
    print(_helper(1), _helper(1, 2), _helper(1, c="y"), _helper(1, d="z", b=3), _helper(c="q", a=0))
    for n in [5, -5]:
        r = _opt(n)
        if r is None:
            print("none")
        else:
            print(r + 1)
        print(r, r is None, r == 5, r != None)
    xs = [1]
    x = 5
    print(_mut(xs, x), xs, x)
    print(bump(5), bump(2), counter, log, read_only(), pair, other)
    log.clear()
    order(1) + order(2) * order(3)
    print(log, [order(7), order(8)], {order(1): order(2)}, order(3) if order(0) else order(4))
    print(order(1) < order(2) < order(0) < order(99), log)
    log.clear()
    print(_helper(order(1), order(2), d=str(order(3)), c=str(order(4))), Pair(order(5), b=order(6)).show(order(7), order(8)), log)
    moves: list[str] = []
    hanoi(4, "A", "B", "C", moves)
    print(len(moves), moves[:5], deep(400))
    names["end"] = 2
    table[1][2] = 7
    alias.append(2)
    print(names, PI2, neg, table, chain, alias)
    local = counter
    print(local)

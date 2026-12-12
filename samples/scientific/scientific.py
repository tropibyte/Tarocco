# A scientific calculator: expressions, trigonometry, symbolic algebra, equation solving, plotting.
import math

class CalcError(Exception):
    pass

degrees_mode = True
values: dict[str, float] = {"ans": 0.0, "mem": 0.0}

FUNCTIONS = ["sin", "cos", "tan", "asin", "acos", "atan", "sinh", "cosh", "tanh", "ln", "log", "exp", "sqrt", "cbrt", "abs", "fact", "floor", "ceil"]
TWO_ARGS = ["ncr", "npr", "gcd", "lcm", "mod", "root"]

# ---- expression trees ----
class Node:
    def ev(self, env: dict[str, float]) -> float:
        raise NotImplementedError
    def d(self, v: str) -> "Node":
        raise NotImplementedError
    def simp(self) -> "Node":
        return self
    def show(self, level: int) -> str:
        raise NotImplementedError
    def uses(self, v: str) -> bool:
        return False
    def poly(self, v: str) -> list[float] | None:
        """Coefficients, lowest power first, when this is a polynomial in v."""
        return None

class Num(Node):
    def __init__(self, v: float):
        self.v = v
    def ev(self, env):
        return self.v
    def d(self, v):
        return Num(0.0)
    def show(self, level):
        s = num_text(self.v)
        return "(" + s + ")" if s[0] == "-" and level > 1 else s
    def poly(self, v):
        return [self.v]

class Var(Node):
    def __init__(self, name: str):
        self.name = name
    def ev(self, env):
        if self.name == "pi":
            return math.pi
        if self.name == "e":
            return math.e
        if self.name in env:
            return env[self.name]
        raise CalcError(self.name + " has no value")
    def d(self, v):
        return Num(1.0 if self.name == v else 0.0)
    def show(self, level):
        return self.name
    def uses(self, v):
        return self.name == v
    def poly(self, v):
        if self.name == v:
            return [0.0, 1.0]
        if self.name == "pi":
            return [math.pi]
        if self.name == "e":
            return [math.e]
        return None

class Bin(Node):
    def __init__(self, op: str, a: Node, b: Node):
        self.op = op
        self.a = a
        self.b = b
    def ev(self, env):
        x = self.a.ev(env)
        y = self.b.ev(env)
        if self.op == "+":
            return x + y
        if self.op == "-":
            return x - y
        if self.op == "*":
            return x * y
        if self.op == "/":
            if y == 0.0:
                raise CalcError("division by zero")
            return x / y
        return power(x, y)
    def d(self, v):
        a = self.a
        b = self.b
        if self.op == "+" or self.op == "-":
            return Bin(self.op, a.d(v), b.d(v))
        if self.op == "*":
            return Bin("+", Bin("*", a.d(v), b), Bin("*", a, b.d(v)))
        if self.op == "/":
            return Bin("/", Bin("-", Bin("*", a.d(v), b), Bin("*", a, b.d(v))), Bin("^", b, Num(2.0)))
        if not b.uses(v):
            return Bin("*", Bin("*", b, Bin("^", a, Bin("-", b, Num(1.0)))), a.d(v))
        return Bin("*", Bin("^", a, b), Bin("+", Bin("*", b.d(v), Fn("ln", [a])), Bin("/", Bin("*", b, a.d(v)), a)))
    def simp_sign(self) -> Node:
        x = const_of(self.b)
        return Num(-x) if x is not None else self
    def simp(self):
        a = self.a.simp()
        b = self.b.simp()
        x = const_of(a)
        y = const_of(b)
        op = self.op
        if x is not None and y is not None:
            try:
                r = Bin(op, Num(x), Num(y)).ev({})
                if abs(r) < 1e15:
                    return Num(r)
            except CalcError:
                pass
        if op == "+":
            if x == 0.0:
                return b
            if y == 0.0:
                return a
            if y is not None and y < 0.0:
                return Bin("-", a, Num(-y))
            if a.show(0) == b.show(0):
                return Bin("*", Num(2.0), a).simp()
        elif op == "-":
            if y == 0.0:
                return a
            if a.show(0) == b.show(0):
                return Num(0.0)
            if x == 0.0:
                return Bin("*", Num(-1.0), b).simp()
        elif op == "*":
            if x == 0.0 or y == 0.0:
                return Num(0.0)
            if x == 1.0:
                return b
            if y == 1.0:
                return a
            if y is not None:
                return Bin("*", b, a).simp()
            if x is not None and isinstance(b, Bin) and b.op == "*":
                z = const_of(b.a)
                if z is not None:
                    return Bin("*", Num(x * z), b.b).simp()
            if isinstance(b, Bin) and b.op == "*":
                w = const_of(b.a)
                if w is not None:
                    return Bin("*", Num(w), Bin("*", a, b.b)).simp()
            if a.show(0) == b.show(0):
                return Bin("^", a, Num(2.0))
        elif op == "/":
            if x == 0.0:
                return Num(0.0)
            if y == 1.0:
                return a
            if a.show(0) == b.show(0):
                return Num(1.0)
        elif op == "^":
            if y == 0.0:
                return Num(1.0)
            if y == 1.0:
                return a
            if x == 1.0:
                return Num(1.0)
        return Bin(op, a, b)
    def show(self, level):
        p = 1 if self.op in "+-" else 2 if self.op in "*/" else 3
        left = self.a.show(p if self.op != "^" else 4)
        right = self.b.show(p + 1 if self.op in "-/" else p)
        if self.op == "*":
            x = const_of(self.a)
            tight = x is not None and x >= 0.0 and (isinstance(self.b, Var) or isinstance(self.b, Fn) or right[0] == "(" or (isinstance(self.b, Bin) and self.b.op == "^" and right[0].isalpha()))
            s = left + ("" if tight else "*") + right
        elif self.op in "+-":
            s = left + " " + self.op + " " + right
        else:
            s = left + self.op + right
        return "(" + s + ")" if p < level else s
    def uses(self, v):
        return self.a.uses(v) or self.b.uses(v)
    def poly(self, v):
        p = self.a.poly(v)
        q = self.b.poly(v)
        if p is None or q is None:
            return None
        if self.op == "+":
            return trim([at(p, i) + at(q, i) for i in range(max(len(p), len(q)))])
        if self.op == "-":
            return trim([at(p, i) - at(q, i) for i in range(max(len(p), len(q)))])
        if self.op == "*":
            return mul_poly(p, q)
        if self.op == "/":
            if len(q) == 1 and q[0] != 0.0:
                return trim([c / q[0] for c in p])
            return None
        if len(q) == 1 and q[0] >= 0.0 and q[0] == math.floor(q[0]) and q[0] <= 40.0:
            r = [1.0]
            for _ in range(int(q[0])):
                r = mul_poly(r, p)
            return r
        if len(p) == 1 and len(q) == 1:
            return [power(p[0], q[0])]
        return None

class Fn(Node):
    def __init__(self, name: str, args: list[Node]):
        self.name = name
        self.args = args
    def ev(self, env):
        xs = [a.ev(env) for a in self.args]
        return apply_two(self.name, xs[0], xs[1]) if len(xs) == 2 else apply(self.name, xs[0])
    def d(self, v):
        if not self.uses(v):
            return Num(0.0)
        if len(self.args) == 2:
            raise CalcError("cannot differentiate " + self.name)
        a = self.args[0]
        n = self.name
        one = Num(1.0)
        sq = Bin("^", a, Num(2.0))
        if n == "sin":
            r: Node = Bin("*", turn(), Fn("cos", [a]))
        elif n == "cos":
            r = Bin("*", Bin("*", Num(-1.0), turn()), Fn("sin", [a]))
        elif n == "tan":
            r = Bin("/", turn(), Bin("^", Fn("cos", [a]), Num(2.0)))
        elif n == "asin":
            r = Bin("/", unturn(), Fn("sqrt", [Bin("-", one, sq)]))
        elif n == "acos":
            r = Bin("/", Bin("*", Num(-1.0), unturn()), Fn("sqrt", [Bin("-", one, sq)]))
        elif n == "atan":
            r = Bin("/", unturn(), Bin("+", one, sq))
        elif n == "sinh":
            r = Fn("cosh", [a])
        elif n == "cosh":
            r = Fn("sinh", [a])
        elif n == "tanh":
            r = Bin("/", one, Bin("^", Fn("cosh", [a]), Num(2.0)))
        elif n == "ln":
            r = Bin("/", one, a)
        elif n == "log":
            r = Bin("/", one, Bin("*", a, Num(math.log(10.0))))
        elif n == "exp":
            r = Fn("exp", [a])
        elif n == "sqrt":
            r = Bin("/", one, Bin("*", Num(2.0), Fn("sqrt", [a])))
        elif n == "cbrt":
            r = Bin("/", one, Bin("*", Num(3.0), Bin("^", Fn("cbrt", [a]), Num(2.0))))
        elif n == "abs":
            r = Bin("/", a, Fn("abs", [a]))
        else:
            raise CalcError("cannot differentiate " + n)
        return Bin("*", r, a.d(v))
    def simp(self):
        xs = [a.simp() for a in self.args]
        if len(xs) == 1:
            x = const_of(xs[0])
            if x is not None:
                try:
                    r = apply(self.name, x)
                    if r == math.floor(r) and abs(r) < 1e9:
                        return Num(r)
                except CalcError:
                    pass
        return Fn(self.name, xs)
    def show(self, level):
        return self.name + "(" + ", ".join([a.show(0) for a in self.args]) + ")"
    def uses(self, v):
        return any([a.uses(v) for a in self.args])
    def poly(self, v):
        if self.uses(v) or self.uses("ans") or self.uses("mem"):
            return None
        try:
            return [self.ev({})]
        except CalcError:
            return None

# ---- numbers ----
def num_text(v: float) -> str:
    if v != v:
        return "not a number"
    if v == 0.0:
        return "0"
    if v == math.floor(v) and abs(v) < 1e15:
        return f"{v:.0f}"
    return f"{v:.12g}"

def const_of(n: Node) -> float | None:
    if isinstance(n, Num):
        return n.v
    return None

def turn() -> Node:
    """Derivative factor of the angle unit."""
    return Num(math.pi / 180.0) if degrees_mode else Num(1.0)

def unturn() -> Node:
    return Num(180.0 / math.pi) if degrees_mode else Num(1.0)

def power(x: float, y: float) -> float:
    try:
        return x ** y
    except ZeroDivisionError:
        raise CalcError("division by zero")
    except ValueError:
        k = round(1.0 / y)
        if k % 2 == 1 and abs(1.0 / y - k) < 1e-9:
            return -((-x) ** y)
        raise CalcError("not a real number")
    except OverflowError:
        raise CalcError("too large")

def to_rad(x: float) -> float:
    return x * math.pi / 180.0 if degrees_mode else x

def from_rad(x: float) -> float:
    return x * 180.0 / math.pi if degrees_mode else x

def exact_angle(x: float) -> int | None:
    """Whole multiples of 30 and 45 degrees give exact results."""
    if degrees_mode and x == math.floor(x) and abs(x) < 1e9:
        return int(x) % 360
    return None

def sine(x: float) -> float:
    k = exact_angle(x)
    if k is not None:
        if k % 180 == 0:
            return 0.0
        if k == 90:
            return 1.0
        if k == 270:
            return -1.0
        if k == 30 or k == 150:
            return 0.5
        if k == 210 or k == 330:
            return -0.5
    return math.sin(to_rad(x))

def cosine(x: float) -> float:
    return sine(x + 90.0) if exact_angle(x) is not None else math.cos(to_rad(x))

def factorial(x: float) -> float:
    if x < 0.0 or x != math.floor(x):
        raise CalcError("factorial needs a whole number")
    if x > 170.0:
        raise CalcError("too large")
    r = 1.0
    for i in range(2, int(x) + 1):
        r *= i
    return r

def apply(n: str, x: float) -> float:
    try:
        if n == "sin":
            return sine(x)
        if n == "cos":
            return cosine(x)
        if n == "tan":
            c = cosine(x)
            if c == 0.0:
                raise CalcError("tan is infinite here")
            return sine(x) / c
        if n == "asin":
            return from_rad(math.asin(x))
        if n == "acos":
            return from_rad(math.acos(x))
        if n == "atan":
            return from_rad(math.atan(x))
        if n == "sinh":
            return (math.exp(x) - math.exp(-x)) / 2.0
        if n == "cosh":
            return (math.exp(x) + math.exp(-x)) / 2.0
        if n == "tanh":
            return 1.0 if x > 20.0 else -1.0 if x < -20.0 else (math.exp(2.0 * x) - 1.0) / (math.exp(2.0 * x) + 1.0)
        if n == "ln":
            return math.log(x)
        if n == "log":
            return math.log10(x)
        if n == "exp":
            return math.exp(x)
        if n == "sqrt":
            return math.sqrt(x)
        if n == "cbrt":
            return -((-x) ** (1.0 / 3.0)) if x < 0.0 else nearest_root(x, 3)
        if n == "abs":
            return abs(x)
        if n == "fact":
            return factorial(x)
        if n == "floor":
            return float(math.floor(x))
        return float(math.ceil(x))
    except ValueError:
        raise CalcError(n + " is not defined here")
    except OverflowError:
        raise CalcError("too large")

def nearest_root(x: float, k: int) -> float:
    r = x ** (1.0 / k)
    whole = float(round(r)) if r < 1e9 else r
    return whole if whole ** k == x else r

def whole(x: float, what: str) -> int:
    if x != math.floor(x) or abs(x) > 1e15:
        raise CalcError(what + " needs whole numbers")
    return int(x)

def gcd_of(a: int, b: int) -> int:
    while b != 0:
        a, b = b, a % b
    return abs(a)

def apply_two(n: str, x: float, y: float) -> float:
    if n == "mod":
        if y == 0.0:
            raise CalcError("division by zero")
        return x % y
    if n == "root":
        if y == 0.0:
            raise CalcError("division by zero")
        return power(x, 1.0 / y)
    a = whole(x, n)
    b = whole(y, n)
    if n == "gcd":
        return float(gcd_of(a, b))
    if n == "lcm":
        return float(abs(a // gcd_of(a, b) * b)) if a != 0 and b != 0 else 0.0
    if b < 0 or a < 0:
        raise CalcError(n + " needs positive numbers")
    if b > a:
        return 0.0
    r = 1.0
    for i in range(b):
        r *= a - i
    if n == "ncr":
        for i in range(2, b + 1):
            r /= i
        return float(round(r)) if r < 1e15 else r
    return r

# ---- polynomials ----
def at(p: list[float], i: int) -> float:
    return p[i] if i < len(p) else 0.0

def trim(p: list[float]) -> list[float]:
    q = p.copy()
    while len(q) > 1 and q[-1] == 0.0:
        q.pop()
    return q

def mul_poly(p: list[float], q: list[float]) -> list[float]:
    r = [0.0] * (len(p) + len(q) - 1)
    for i, a in enumerate(p):
        for j, b in enumerate(q):
            r[i + j] += a * b
    return trim(r)

def poly_text(p: list[float], v: str) -> str:
    out = ""
    for k in range(len(p) - 1, -1, -1):
        c = p[k]
        if c == 0.0 and not (k == 0 and out == ""):
            continue
        size = abs(c)
        coef = "" if size == 1.0 and k > 0 else num_text(size)
        term = coef + ("" if k == 0 else v if k == 1 else f"{v}^{k}")
        if out == "":
            out = ("-" if c < 0.0 else "") + term
        else:
            out += (" - " if c < 0.0 else " + ") + term
    return out

def poly_at(p: list[float], re: float, im: float) -> tuple[float, float]:
    a = 0.0
    b = 0.0
    for k in range(len(p) - 1, -1, -1):
        a, b = a * re - b * im + p[k], a * im + b * re
    return a, b

def roots_of(p: list[float]) -> list[tuple[float, float]]:
    """All complex roots: Durand and Kerner's simultaneous iteration."""
    n = len(p) - 1
    q = [c / p[n] for c in p]
    size = 1.0 + max([abs(c) for c in q])
    z: list[tuple[float, float]] = []
    for k in range(n):
        t = 2.0 * math.pi * k / n + 0.4
        z.append((size * 0.5 * math.cos(t), size * 0.5 * math.sin(t)))
    for _ in range(500):
        change = 0.0
        for i in range(n):
            x, y = z[i]
            a, b = poly_at(q, x, y)
            for j in range(n):
                if j != i:
                    u, w = z[j]
                    dx = x - u
                    dy = y - w
                    m = dx * dx + dy * dy
                    if m == 0.0:
                        dx = 1e-9
                        m = dx * dx + dy * dy
                    a, b = (a * dx + b * dy) / m, (b * dx - a * dy) / m
            z[i] = (x - a, y - b)
            change = max(change, abs(a) + abs(b))
        if change < 1e-14 * size:
            break
    out: list[tuple[float, float]] = []
    for x, y in z:
        x, y = tidy(x), tidy(y)
        # a real root is polished with Newton's method on the real line
        if abs(y) < 1e-6 * (1.0 + abs(x)):
            y = 0.0
            for _ in range(4):
                f, g = poly_at(p, x, 0.0)
                h = 0.0
                for k in range(n, 0, -1):
                    h = h * x + k * p[k]
                if h == 0.0 or abs(f / h) > 0.001 * (1.0 + abs(x)):
                    break
                x -= f / h
            x = tidy(x)
        out.append((x, y))
    return sorted(out)

def merged(zs: list[tuple[float, float]]) -> list[tuple[float, float]]:
    """Roots that coincide within the accuracy of multiple roots become one."""
    out: list[tuple[float, float]] = []
    used = [False] * len(zs)
    for i, (x, y) in enumerate(zs):
        if used[i]:
            continue
        sx = 0.0
        sy = 0.0
        n = 0
        for j, (u, w) in enumerate(zs):
            if not used[j] and abs(u - x) + abs(w - y) < 0.0001 * (1.0 + abs(x) + abs(y)):
                used[j] = True
                sx += u
                sy += w
                n += 1
        a = sx / n
        b = sy / n
        if n > 1:
            k = float(round(a * 1000000.0)) / 1000000.0
            a = k if abs(a - k) < 0.0000005 else a
            b = 0.0 if abs(b) < 0.0001 * (1.0 + abs(a)) else b
        out.append((tidy(a), tidy(b)))
    return sorted(out)

def tidy(x: float) -> float:
    r = float(round(x)) if abs(x) < 1e12 else x
    if abs(x - r) < 1e-9 * max(1.0, abs(x)):
        return r + 0.0
    return x

def root_text(x: float, y: float) -> str:
    if y == 0.0:
        return num_text(x)
    im = "" if abs(abs(y) - 1.0) < 1e-12 else f"{abs(y):.10g}"
    re = "" if abs(x) < 1e-10 else f"{x:.10g}"
    if re == "":
        return ("-" if y < 0.0 else "") + im + "i"
    return re + (" - " if y < 0.0 else " + ") + im + "i"

# ---- parser ----
class Parser:
    def __init__(self, text: str):
        self.t = tokens(text)
        self.i = 0
    def peek(self):
        return self.t[self.i] if self.i < len(self.t) else ""
    def take(self):
        s = self.peek()
        self.i += 1
        return s
    def need(self, s: str):
        if self.take() != s:
            raise CalcError("expected " + s)
    def expr(self) -> Node:
        if self.peek() == "-":
            self.take()
            n: Node = Bin("*", Num(-1.0), self.term()).simp_sign()
        else:
            n = self.term()
        while self.peek() in ("+", "-"):
            op = self.take()
            n = Bin(op, n, self.term())
        return n
    def term(self) -> Node:
        n = self.factor()
        while True:
            s = self.peek()
            if s == "*" or s == "/":
                self.take()
                n = Bin(s, n, self.factor())
            elif s != "" and (s[0].isalpha() or s == "(" or s[0].isdigit()):
                n = Bin("*", n, self.factor())
            else:
                return n
    def factor(self) -> Node:
        if self.peek() == "-":
            self.take()
            return Bin("*", Num(-1.0), self.factor()).simp_sign()
        n = self.atom()
        while self.peek() == "!":
            self.take()
            n = Fn("fact", [n])
        if self.peek() == "^":
            self.take()
            n = Bin("^", n, self.factor())
        return n
    def atom(self) -> Node:
        s = self.take()
        if s == "":
            raise CalcError("something is missing at the end")
        if s == "(":
            n = self.expr()
            self.need(")")
            return n
        if s[0].isdigit() or s[0] == ".":
            try:
                return Num(float(s))
            except ValueError:
                raise CalcError("bad number " + s)
        if s in FUNCTIONS:
            self.need("(")
            a = self.expr()
            self.need(")")
            return Fn(s, [a])
        if s in TWO_ARGS:
            self.need("(")
            a = self.expr()
            self.need(",")
            b = self.expr()
            self.need(")")
            return Fn(s, [a, b])
        if s[0].isalpha():
            return Var(s)
        raise CalcError("unexpected " + s)

def tokens(text: str) -> list[str]:
    out: list[str] = []
    i = 0
    t = text.replace("×", "*").replace("÷", "/").replace("−", "-").replace("π", "pi").replace("√", "sqrt")
    while i < len(t):
        c = t[i]
        if c == " ":
            i += 1
        elif c in "0123456789.":
            j = i
            while j < len(t) and t[j] in "0123456789.":
                j += 1
            if j < len(t) and t[j] == "E":
                j += 2
                while j < len(t) and t[j] in "0123456789":
                    j += 1
            out.append(t[i:j])
            i = j
        elif c in "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ":
            j = i
            while j < len(t) and t[j] in "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ":
                j += 1
            out.append(t[i:j])
            i = j
        elif c in "+-*/^(),=!":
            out.append(c)
            i += 1
        else:
            raise CalcError("unexpected " + c)
    return out

def parse_all(text: str) -> Node:
    p = Parser(text)
    n = p.expr()
    if p.peek() != "":
        raise CalcError("unexpected " + p.peek())
    return n

def variable_of(n: Node) -> str:
    for v in "xyztabcdfghkmnpqrsuvw":
        if n.uses(v) and v not in values:
            return v
    return "x"

# ---- commands ----
def inside(s: str, name: str) -> str | None:
    if s.startswith(name + "(") and s.endswith(")"):
        return s[len(name) + 1:-1]
    return None

def solve_text(s: str) -> str:
    sides = s.split("=")
    if len(sides) > 2:
        raise CalcError("one = only")
    n = parse_all(sides[0])
    if len(sides) == 2:
        n = Bin("-", n, parse_all(sides[1]))
    v = variable_of(n)
    p = n.poly(v)
    if p is not None:
        if len(p) == 1:
            return "always true" if p[0] == 0.0 else "no solution"
        seen: list[str] = []
        for x, y in merged(roots_of(p)):
            t = root_text(x, y)
            if t not in seen:
                seen.append(t)
        return v + " = " + " or ".join(seen)
    found: list[float] = []
    der = n.d(v).simp()
    for k in range(-40, 41):
        x = k * (45.0 if degrees_mode else 0.5) / 2.0
        done = False
        try:
            for _ in range(60):
                f = n.ev(with_value(v, x))
                g = der.ev(with_value(v, x))
                if g == 0.0:
                    break
                step = f / g
                x -= step
                if abs(step) < 1e-13 * max(1.0, abs(x)):
                    done = True
                    break
            if done and abs(n.ev(with_value(v, x))) < 1e-9 and abs(x) < 1e6:
                x = tidy(x)
                if all([abs(x - q) > 1e-6 for q in found]):
                    found.append(x)
        except CalcError:
            continue
    if not found:
        raise CalcError("no real solution found")
    near = sorted([(abs(q), q) for q in found])[:4]
    more = " …" if len(found) > 4 else ""
    return v + " = " + " or ".join([num_text(q) for q in sorted([b for a, b in near])]) + more

def with_value(v: str, x: float) -> dict[str, float]:
    env = values.copy()
    env[v] = x
    return env

def factor_text(n: int) -> str:
    if n < 2:
        return str(n)
    out: list[str] = []
    k = 2
    m = n
    while k * k <= m:
        c = 0
        while m % k == 0:
            m //= k
            c += 1
        if c > 0:
            out.append(str(k) if c == 1 else f"{k}^{c}")
        k += 1 if k == 2 else 2
    if m > 1:
        out.append(str(m))
    return " × ".join(out)

def integral(n: Node, v: str, a: float, b: float) -> float:
    """Simpson's rule with 400 intervals."""
    h = (b - a) / 400
    t = n.ev(with_value(v, a)) + n.ev(with_value(v, b))
    for k in range(1, 400):
        t += n.ev(with_value(v, a + k * h)) * (4.0 if k % 2 == 1 else 2.0)
    return t * h / 3.0

def split_top(s: str) -> list[str]:
    out: list[str] = []
    depth = 0
    cur = ""
    for c in s:
        if c == "," and depth == 0:
            out.append(cur)
            cur = ""
            continue
        if c == "(":
            depth += 1
        if c == ")":
            depth -= 1
        cur += c
    out.append(cur)
    return out

def compute(text: str) -> str:
    """The answer to one line, as text."""
    s = text.strip()
    if s == "":
        raise CalcError("nothing to do")
    q = inside(s, "solve")
    if q is not None:
        return solve_text(q)
    q = inside(s, "diff")
    if q is not None:
        n = parse_all(q)
        v = variable_of(n)
        p = n.poly(v)
        if p is not None:
            return poly_text(trim([k * p[k] for k in range(1, len(p))] if len(p) > 1 else [0.0]), v)
        return n.d(v).simp().show(0)
    q = inside(s, "expand")
    if q is not None:
        n = parse_all(q)
        p = n.poly(variable_of(n))
        if p is None:
            raise CalcError("only polynomials can be expanded")
        return poly_text(p, variable_of(n))
    q = inside(s, "simplify")
    if q is not None:
        n = parse_all(q)
        p = n.poly(variable_of(n))
        return poly_text(p, variable_of(n)) if p is not None else n.simp().show(0)
    q = inside(s, "integrate")
    if q is not None:
        parts = split_top(q)
        n = parse_all(parts[0])
        v = variable_of(n)
        if len(parts) == 3:
            return num_text(tidy(integral(n, v, parse_all(parts[1]).ev(values), parse_all(parts[2]).ev(values))))
        p = n.poly(v)
        if p is None:
            raise CalcError("give limits: integrate(f, a, b)")
        return poly_text([0.0] + [c / (k + 1) for k, c in enumerate(p)], v) + " + C"
    q = inside(s, "factor")
    if q is not None:
        return factor_text(whole(parse_all(q).ev(values), "factor"))
    if "=" in s:
        name, rest = s.split("=", 1)
        name = name.strip()
        if not name.isalpha() or name in FUNCTIONS or name in TWO_ARGS or name in ("pi", "e", "ans", "mem"):
            raise CalcError("cannot store into " + name)
        values[name] = parse_all(rest).ev(values)
        return name + " = " + num_text(values[name])
    r = parse_all(s).ev(values)
    if r != r or abs(r) > 1e308:
        raise CalcError("too large")
    values["ans"] = r
    return num_text(r)

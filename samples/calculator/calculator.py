# A small expression calculator: tokenizer, recursive-descent parser, class hierarchy, exceptions.

class CalcError(Exception):
    pass

class Node:
    def value(self) -> float:
        raise NotImplementedError

class Num(Node):
    def __init__(self, v: float):
        self.v = v

    def value(self):
        return self.v

    def __repr__(self):
        return f"{self.v:g}"

class Bin(Node):
    def __init__(self, op: str, a: Node, b: Node):
        self.op = op
        self.a = a
        self.b = b

    def value(self):
        x = self.a.value()
        y = self.b.value()
        if self.op == "+":
            return x + y
        if self.op == "-":
            return x - y
        if self.op == "*":
            return x * y
        if y == 0:
            raise CalcError("cannot divide by zero")
        return x / y

class Parser:
    def __init__(self, text: str):
        self.toks = _tokens(text)
        self.i = 0

    def peek(self):
        return self.toks[self.i] if self.i < len(self.toks) else ""

    def take(self):
        t = self.peek()
        self.i += 1
        return t

    def expr(self) -> Node:
        n = self.term()
        while self.peek() in ("+", "-"):
            op = self.take()
            n = Bin(op, n, self.term())
        return n

    def term(self) -> Node:
        n = self.atom()
        while self.peek() in ("*", "/"):
            op = self.take()
            n = Bin(op, n, self.atom())
        return n

    def atom(self) -> Node:
        t = self.take()
        if t == "(":
            n = self.expr()
            if self.take() != ")":
                raise CalcError("missing )")
            return n
        if t == "-":
            return Bin("-", Num(0.0), self.atom())
        try:
            return Num(float(t))
        except ValueError:
            raise CalcError("expected a number, found " + (repr(t) if t else "the end"))

def _tokens(s: str):
    out: list[str] = []
    num = ""
    for c in s:
        if c.isdigit() or c == ".":
            num += c
            continue
        if num:
            out.append(num)
            num = ""
        if c != " ":
            out.append(c)
    if num:
        out.append(num)
    return out

entry = ""
done: list[tuple[str, float]] = []

def _show():
    bg_field("display").text_size = 30
    bg_field("display").text = entry if entry else "0"

def press(key: str):
    global entry
    entry += key
    _show()

def clear():
    global entry
    entry = ""
    _show()

def evaluate():
    global entry
    if not entry:
        return
    try:
        p = Parser(entry)
        n = p.expr()
        if p.peek():
            raise CalcError("unexpected " + repr(p.peek()))
        v = n.value()
        done.append((entry, v))
        bg_field("history").text = "\n".join([f"{e} = {r:g}" for e, r in reversed(done)])
        entry = f"{v:g}"
    except CalcError as e:
        print("error:", e)
        bg_field("display").text_size = 15
        bg_field("display").text = "Error: " + str(e)
        entry = ""
        return
    _show()

def mouse_up():
    t = target()
    if isinstance(t, Button):
        press(t.name)

def key_down(key):
    if key in "0123456789.+-*/()":
        press(key)
    elif key == "backspace":
        clear()
    else:
        forward()

def return_key():
    evaluate()

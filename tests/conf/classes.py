class Empty:
    pass

class Point:
    dims = 2
    label: str = "pt"

    def __init__(self, x: int, y: int = 0):
        self.x = x
        self.y = y

    def __repr__(self):
        return f"Point({self.x}, {self.y})"

    def __eq__(self, other):
        return self.x == other.x and self.y == other.y

    def __add__(self, other):
        return Point(self.x + other.x, self.y + other.y)

    def __sub__(self, o):
        return Point(self.x - o.x, self.y - o.y)

    def __mul__(self, k: int):
        return Point(self.x * k, self.y * k)

    def __neg__(self):
        return Point(-self.x, -self.y)

    def __lt__(self, o):
        return (self.x, self.y) < (o.x, o.y)

    def move(self, dx: int = 1, dy: int = 1):
        self.x += dx
        self.y += dy
        return self

class Shape:
    count = 0

    def __init__(self, name: str):
        self.name = name
        self.tags: list[str] = []

    def area(self) -> float:
        raise NotImplementedError("area")

    def describe(self):
        return f"{self.name} {self.area():.2f}"

    def __str__(self):
        return "<" + self.describe() + ">"

class Square(Shape):
    def __init__(self, side: float):
        super().__init__("square")
        self.side = side

    def area(self):
        return self.side * self.side

class Circle(Shape):
    def __init__(self, r: float):
        super().__init__("circle")
        self.r = r

    def area(self):
        return 3.0 * self.r ** 2

    def describe(self):
        return "round " + super().describe()

class Unit(Square):
    def __init__(self):
        super().__init__(1.0)
        self.tags.append("unit")

class Node:
    def __init__(self, key: int):
        self.key = key
        self.left: Node | None = None
        self.right: Node | None = None

class Tree:
    def __init__(self):
        self.root: Node | None = None
        self.size = 0

    def insert(self, k: int):
        self.size += 1
        if self.root is None:
            self.root = Node(k)
            return
        n = self.root
        while True:
            if k < n.key:
                if n.left is None:
                    n.left = Node(k)
                    return
                n = n.left
            else:
                if n.right is None:
                    n.right = Node(k)
                    return
                n = n.right

    def walk(self):
        out: list[int] = []
        self._walk(self.root, out)
        return out

    def _walk(self, n: Node | None, out: list[int]):
        if n is not None:
            self._walk(n.left, out)
            out.append(n.key)
            self._walk(n.right, out)

    def __len__(self):
        return self.size

    def __contains__(self, k: int):
        n = self.root
        while n:
            if n.key == k:
                return True
            n = n.left if k < n.key else n.right
        return False

    def __getitem__(self, i: int):
        return self.walk()[i]

class Grid:
    def __init__(self, w: int, h: int):
        self.w = w
        self.cells = [0] * (w * h)

    def __getitem__(self, p: tuple[int, int]):
        return self.cells[p[1] * self.w + p[0]]

    def __setitem__(self, p: tuple[int, int], v: int):
        self.cells[p[1] * self.w + p[0]] = v

class Late:
    def __init__(self, ready: bool):
        if ready:
            self.v = 1

class Counter:
    def __init__(self):
        self.n: int | None = None

    def hit(self):
        if self.n is None:
            self.n = 0
        self.n += 1
        return self.n

def total(shapes: list[Shape]):
    t = 0.0
    for s in shapes:
        t += s.area()
    return t

def kind(s: Shape):
    if isinstance(s, Unit):
        return "unit"
    if isinstance(s, Square):
        return f"square side {s.side}"
    if isinstance(s, Circle):
        return f"circle r {s.r}"
    return "shape"

def main():
    p = Point(1, 2)
    q = Point(y=5, x=3)
    print(p, q, p + q, q - p, p * 3, -p, p == Point(1, 2), p != q, p < q, Point(7), p.dims, p.label)
    p.x = 10
    p.y += 5
    print(p, p.move(), p.move(dy=0), p.move(2, 3), [p, q], {"k": p}, (p,), p in [q, Point(14, 12)], [q, p].index(p))
    p.label = "mine"
    print(p.label, q.label, p is p, p is q, p is not q)
    shapes = [Square(2.0), Circle(1.5), Unit()]
    for s in shapes:
        print(s, s.area(), kind(s), s.tags, str(s), f"{s}")
    print(total(shapes), shapes[0].name)
    try:
        Shape("abstract").area()
    except NotImplementedError as e:
        print("abstract", e)
    t = Tree()
    for k in [5, 2, 8, 1, 9, 3]:
        t.insert(k)
    print(t.walk(), len(t), 8 in t, 7 in t, t[0], t[-1], bool(t.walk()))
    g = Grid(3, 2)
    g[(1, 1)] = 5
    g[2, 0] = 7
    g[(1, 1)] += 10
    print(g[(1, 1)], g[2, 0], g.cells)
    print(Late(True).v)
    try:
        print(Late(False).v)
    except AttributeError as e:
        print(e)
    c = Counter()
    print(c.n, c.hit(), c.hit(), c.n)
    n: Node | None = t.root
    try:
        while True:
            print(n.key)
            n = n.right
    except AttributeError as e:
        print(e)
    a = Node(1)
    a.left = a
    print(a.left.left.left.key, a.left is a)
    if t.root is not None and t.root.left is not None:
        print(t.root.left.key)
    e1 = Empty()
    e2 = Empty()
    print(e1 == e1, e1 == e2, e1 != e2, e1 is e1)
    points = [Point(3, 1), Point(1, 2), Point(2, 0)]
    best = points[0]
    for it in points:
        if it < best:
            best = it
    print(best, Point(1, 1) != Point(1, 1))
    node_list: list[Node | None] = [None, Node(4)]
    for m in node_list:
        if m:
            print(m.key)
        else:
            print("none")

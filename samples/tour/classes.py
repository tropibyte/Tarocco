import math

class Shape:
    UNIT = "cm2"

    def __init__(self, name: str):
        self.name = name
        self.sides = 0

    def area(self) -> float:
        return 0.0

    def __repr__(self) -> str:
        return f"{self.name}({self.area():.2f} {self.UNIT})"

    def smaller(self, other: "Shape") -> bool:
        return self.area() < other.area()

class Circle(Shape):
    def __init__(self, r: float):
        super().__init__("circle")
        self.r = r

    def area(self) -> float:
        return math.pi * self.r ** 2

class Box(Shape):
    def __init__(self, w: float, h: float = 1.0):
        super().__init__("box")
        self.sides = 4
        self.w = w
        self.h = h

    def area(self) -> float:
        return self.w * self.h

class Vec:
    def __init__(self, x: int, y: int):
        self.x = x
        self.y = y

    def __add__(self, o: "Vec") -> "Vec":
        return Vec(self.x + o.x, self.y + o.y)

    def __mul__(self, k: int) -> "Vec":
        return Vec(self.x * k, self.y * k)

    def __neg__(self) -> "Vec":
        return Vec(-self.x, -self.y)

    def __eq__(self, o: "Vec") -> bool:
        return self.x == o.x and self.y == o.y

    def __len__(self) -> int:
        return 2

    def __getitem__(self, i: int) -> int:
        return self.x if i == 0 else self.y

    def __lt__(self, o: "Vec") -> bool:
        return self.x * self.x + self.y * self.y < o.x * o.x + o.y * o.y

    def __str__(self) -> str:
        return f"<{self.x}, {self.y}>"

def biggest(shapes: list[Shape]) -> Shape | None:
    best: Shape | None = None
    for s in shapes:
        if best is None or best.smaller(s):
            best = s
    return best

def demo() -> list[str]:
    shapes: list[Shape] = [Circle(1.5), Box(2.0, 3.0), Box(w=4.0), Shape("dot")]
    out = [f"{shapes} {biggest(shapes)} {biggest([])}"]
    out.append(" ".join([f"{s.name}:{s.sides}" + (" round" if isinstance(s, Circle) else "") for s in shapes]))
    v = Vec(1, 2) + Vec(3, 4) * 2
    out.append(f"{v} {-v} {v == Vec(7, 10)} {v != Vec(0, 0)} {v < -v} {len(v)} {v[0]} {v[1]} {_private(3)}")
    return out

def _private(n: int) -> str:
    return "private" + "!" * n

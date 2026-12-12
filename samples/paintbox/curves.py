import math

def spiro(r1: float, r2: float, offset: float, n: int) -> list[tuple[float, float]]:
    """The curve of a pen in a wheel that rolls inside a ring."""
    out: list[tuple[float, float]] = []
    for k in range(n):
        a = math.radians(k * 360.0 * 7 / n)
        b = a * (r1 - r2) / r2
        out.append((230 + (r1 - r2) * math.cos(a) + offset * math.cos(b), 210 + (r1 - r2) * math.sin(a) - offset * math.sin(b)))
    return out

def star(cx: float, cy: float, r: float, points: int, tint: str):
    p: list[tuple[float, float]] = []
    for k in range(2 * points):
        a = math.pi * k / points - math.pi / 2
        d = r if k % 2 == 0 else r * 0.45
        p.append((cx + d * math.cos(a), cy + d * math.sin(a)))
    this_card().paint_poly(p, tint)

def paint_yourself():
    c = this_card()
    pts = spiro(170.0, 72.0, 60.0, 420)
    for k, (x, y) in enumerate(pts):
        px, py = pts[k - 1]
        c.paint_line(round(px), round(py), round(x), round(y), f"#{40 + k // 3:02x}50{220 - k // 3:02x}", 2)
    star(520.0, 130.0, 60.0, 5, "#e8a600")
    star(520.0, 290.0, 48.0, 8, "#c0362c")
    c.paint_fill(230, 210, "#fff0c2")
    c.paint_text(450, 360, "curves", "#56607a", 24, "New York")

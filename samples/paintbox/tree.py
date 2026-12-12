import math

def branch(x: float, y: float, length: float, angle: float, depth: int):
    if depth == 0:
        this_card().paint_oval(round(x) - 4, round(y) - 4, round(x) + 5, round(y) + 5, ["#2f9e44", "#49b45c", "#238636"][random(3)])
        return
    x2 = x + length * math.cos(angle)
    y2 = y - length * math.sin(angle)
    this_card().paint_line(round(x), round(y), round(x2), round(y2), "#6b4a2b", depth + 1)
    spread = 0.35 + random(30) / 100
    branch(x2, y2, length * 0.76, angle + spread, depth - 1)
    branch(x2, y2, length * 0.76, angle - spread, depth - 1)

def paint_yourself():
    b = this_background()
    b.paint_oval(500, 80, 560, 140, "#ffd34d")
    b.paint_round(20, 372, 300, 402, 10, "white")
    branch(300.0, 350.0, 74.0, math.pi / 2, 7)
    this_card().paint_image("tree", 60, 290)
    this_card().paint_image("tree", 110, 296)
    this_card().paint_text(28, 378, "sky " + b.paint_pixel(10, 70) + ", trunk " + this_card().paint_pixel(300, 340), "#333333", 16)

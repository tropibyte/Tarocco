# Conway's Life on a wrapping board. Each row is one integer, one bit per cell; a whole row of neighbours is counted at once.
WIDE = 40
HIGH = 24
CELL = 14
rows: list[int] = [0] * 24
drawn: list[int] = [0] * 24
generation = 0
running = False
cx = 20
cy = 12
PATTERNS: dict[str, list[str]] = {
    "glider": [".O.", "..O", "OOO"],
    "rpent": [".OO", "OO.", ".O."],
    "pulsar": ["..OOO...OOO..", ".............", "O....O.O....O", "O....O.O....O", "O....O.O....O", "..OOO...OOO..", ".............",
               "..OOO...OOO..", "O....O.O....O", "O....O.O....O", "O....O.O....O", ".............", "..OOO...OOO.."],
    "gun": ["........................O...........", "......................O.O...........", "............OO......OO............OO",
            "...........O...O....OO............OO", "OO........O.....O...OO..............", "OO........O...O.OO....O.O...........",
            "..........O.....O.......O...........", "...........O...O....................", "............OO......................"],
}

def mask() -> int:
    return (1 << WIDE) - 1

def turn_left(r: int) -> int:
    return (r << 1 | r >> WIDE - 1) & mask()

def turn_right(r: int) -> int:
    return (r >> 1 | (r & 1) << WIDE - 1) & mask()

def next_rows(old: list[int]) -> list[int]:
    """One generation. ones, twos and fours are the bits of a counter that every column has to itself."""
    new: list[int] = []
    for y, mid in enumerate(old):
        up = old[y - 1]
        down = old[(y + 1) % HIGH]
        ones = twos = fours = 0
        for n in [turn_left(up), up, turn_right(up), turn_left(mid), turn_right(mid), turn_left(down), down, turn_right(down)]:
            carry = ones & n
            ones ^= n
            more = twos & carry
            twos ^= carry
            fours |= more
        alive = twos & ~fours
        alive &= ones | mid
        new.append(alive & mask())
    return new

def count_bits(n: int) -> int:
    k = 0
    while n:
        n &= n - 1
        k += 1
    return k

def population() -> int:
    return sum([count_bits(r) for r in rows])

def cell_at(x: int, y: int) -> bool:
    return rows[y] >> x & 1 == 1

def draw(everything: bool):
    c = card("board")
    if everything:
        c.paint_clear()
    for y, r in enumerate(rows):
        changed = r ^ (0 if everything else drawn[y])
        x = 0
        while changed:
            if changed & 1:
                c.paint_rect(20 + x * CELL, 60 + y * CELL, 34 + x * CELL, 74 + y * CELL, "none")
                if r >> x & 1:
                    c.paint_oval(20 + x * CELL, 60 + y * CELL, 33 + x * CELL, 73 + y * CELL, "#35c46a")
            changed >>= 1
            x += 1
        drawn[y] = r
    bg_field("note").text = f"generation {generation}   population {population()}   cursor {cx},{cy}"
    b = bg_button("cursor")
    b.left = 18 + cx * CELL
    b.top = 58 + cy * CELL

def step(n: int):
    global rows, generation
    for _ in range(n):
        rows = next_rows(rows)
        generation += 1
    draw(False)

def place(name: str, x: int, y: int):
    for dy, line in enumerate(PATTERNS[name]):
        for dx, ch in enumerate(line):
            bit = 1 << (x + dx) % WIDE
            k = (y + dy) % HIGH
            if ch == "O":
                rows[k] |= bit
            else:
                rows[k] &= ~bit
    draw(False)

def clear_board():
    global rows, generation, running
    rows = [0] * HIGH
    generation = 0
    running = False
    draw(True)

def scatter():
    global rows
    clear_board()
    rows = [random(1 << 20) ^ random(1 << 20) << 20 for _ in range(HIGH)]
    draw(False)

def open_card():
    draw(True)

def idle():
    if running and mouse() == "up" and ticks() % 6 == 0:       # life stands still while you draw
        step(1)

def key_down(key):
    global cx, cy
    moves: dict[str, tuple[int, int]] = {"left": (-1, 0), "right": (1, 0), "up": (0, -1), "down": (0, 1)}
    if key in moves:
        dx, dy = moves[key]
        cx = (cx + dx) % WIDE
        cy = (cy + dy) % HIGH
        draw(False)
    elif key == " ":
        rows[cy] ^= 1 << cx
        draw(False)
    elif key == "s":
        step(1)
    else:
        forward()

def cell_of(at: tuple[int, int]) -> tuple[int, int] | None:
    """The cell under a position on the card, or None outside the board."""
    x = (at[0] - 20) // CELL
    y = (at[1] - 60) // CELL
    return (x, y) if 0 <= x < WIDE and 0 <= y < HIGH else None

def mouse_down():
    global cx, cy
    cell = cell_of(click_loc())
    if cell is not None and not isinstance(target(), Field):
        cx, cy = cell
        rows[cy] ^= 1 << cx
        draw(False)

def mouse_still_down():
    """Dragging draws: every cell the pointer crosses comes alive."""
    global cx, cy
    cell = cell_of(mouse_loc())
    if cell is not None and cell != (cx, cy):
        cx, cy = cell
        rows[cy] |= 1 << cx
        draw(False)

def mouse_up():
    global running
    t = target()
    if not isinstance(t, Button):
        return
    match_name = t.name
    if match_name == "step":
        step(1)
    elif match_name == "ten":
        step(10)
    elif match_name == "run":
        running = not running
        t.label = "Stop" if running else "Run"
    elif match_name == "clear":
        clear_board()
    elif match_name == "random":
        scatter()
    elif match_name in PATTERNS:
        place(match_name, cx - len(PATTERNS[match_name][0]) // 2, cy - len(PATTERNS[match_name]) // 2)

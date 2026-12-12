# Paintbox: a drawing card worked with tools and keys, and three cards that paint themselves.
# The tool buttons are palette="true": they answer clicks while a tool is chosen; everything else is painted on.
TOOLS = ["browse", "pencil", "brush", "eraser", "line", "rect", "round", "oval", "bucket"]
COLORS = ["black", "#c0362c", "#d98a00", "#2f9e44", "#1c6fd4", "#7a3fc4", "white"]
tool_name = "browse"
ink = 0
size = 4
solid = False
strokes = 0

def show_state():
    cd_button("solid").hilite = solid
    cd_field("state").text = f"{tool_name}   {COLORS[ink]}   {size} px   {'filled' if solid else 'outline'}"

def open_card():
    if this_card().name == "canvas":
        for t in TOOLS:
            cd_button(t).palette = True        # the file says so too; a script can switch it

def pick(name: str):
    global tool_name
    tool_name = name
    pen(COLORS[ink], size, solid)
    choose(name)
    for t in TOOLS:
        cd_button(t).hilite = t == name
    show_state()

def key_down(key):
    global ink, size, solid
    if this_card().name != "canvas":
        forward()
    n = "bpelrovf".find(key)
    if key == "escape":
        pick("browse")
    elif len(key) == 1 and n >= 0:
        pick(["bucket", "pencil", "eraser", "line", "rect", "oval", "round", "brush"][n])
    elif key.isdigit() and 1 <= int(key) <= len(COLORS):
        ink = int(key) - 1
        pick(tool_name)
    elif key == "+" or key == "-":
        size = max(1, min(40, size + (2 if key == "+" else -2)))
        pick(tool_name)
    elif key == "s":
        solid = not solid
        pick(tool_name)
    elif key == "w":
        this_card().paint_clear()
    elif key == "t":
        c = this_card()
        c.paint_image("tree", 330 + 50 * (ticks() % 3), 260)
    else:
        forward()

def mouse_up():
    t = target()
    if not isinstance(t, Button):
        return
    if t.name in TOOLS:
        pick(t.name)
    elif t.name.startswith("ink"):
        key_down(t.name[3:])
    elif t.name == "thinner" or t.name == "thicker":
        key_down("-" if t.name == "thinner" else "+")
    elif t.name == "solid" or t.name == "wipe":
        key_down(t.name[0])
    elif t.name == "go":
        go_next()
    elif t.name == "draw":
        this_card().paint_clear()
        send(this_card(), "paint_yourself")

def paint_yourself():
    pass

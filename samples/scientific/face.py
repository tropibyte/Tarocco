# The calculator's face: keys, display, history, plot.
entry = ""
fresh = False
history: list[str] = []

def show_entry():
    bg_field("entry").text = entry

def note_mode():
    bg_button("mode").label = "DEG" if degrees_mode else "RAD"

def say_result(t: str, bad: bool):
    f = bg_field("result")
    f.color = "#c0362c" if bad else "auto"
    f.text_size = 15 if len(t) > 40 else 20 if len(t) > 22 else 26
    f.text = t

def enter(s: str):
    global entry, fresh
    if fresh:
        if s in ("+", "-", "×", "÷", "^", "!"):
            entry = "ans"
        else:
            entry = ""
        fresh = False
    entry += s
    show_entry()

def equals():
    global fresh
    if entry == "":
        return
    try:
        q = inside(entry.strip(), "plot")
        if q is not None:
            plot(parse_all(q), entry)
            say_result("plotted", False)
            history.append(entry)
        else:
            this_card().paint_clear()
            t = compute(entry)
            say_result(t, False)
            history.append(entry + "  →  " + t)
        bg_field("history").text = "\n".join([h for h in reversed(history)])
        fresh = True
    except CalcError as e:
        say_result(str(e), True)

def plot(n: Node, title: str):
    c = this_card()
    c.paint_clear()
    l = 470
    t = 96
    w = 300
    h = 220
    v = variable_of(n)
    span = 360.0 if degrees_mode and has_angle(n) else 10.0
    pts: list[tuple[int, float]] = []
    lo = 1e300
    hi = -1e300
    for k in range(w + 1):
        x = (k / w - 0.5) * 2.0 * span
        try:
            y = n.ev(with_value(v, x))
            if abs(y) < 1e6:
                pts.append((k, y))
                lo = min(lo, y)
                hi = max(hi, y)
        except CalcError:
            continue
    if not pts:
        raise CalcError("nothing to plot")
    if hi - lo < 1e-9:
        lo -= 1.0
        hi += 1.0
    lo = max(lo, -50.0 * span)
    hi = min(hi, 50.0 * span)
    c.paint_rect(l, t, l + w, t + h, "#ffffff")
    c.paint_rect(l, t, l + w, t + h, "#8a93a6", 1)
    c.paint_line(l + w // 2, t, l + w // 2, t + h, "#d5dae4", 1)
    zero = round(t + h * (hi - 0.0) / (hi - lo))
    if zero > t and zero < t + h:
        c.paint_line(l, zero, l + w, zero, "#d5dae4", 1)
    last_k = -5
    last_y = 0
    for k, y in pts:
        py = round(t + h * (hi - y) / (hi - lo))
        if k == last_k + 1 and py >= t and py <= t + h and abs(py - last_y) < h:
            c.paint_line(l + last_k, last_y, l + k, py, "#2f6fed", 2)
        last_k = k
        last_y = py
    c.paint_text(l + 6, t + h + 6, f"{title}   y: {num_text(tidy(lo))} to {num_text(tidy(hi))}", "#56607a", 13)

def has_angle(n: Node) -> bool:
    s = n.show(0)
    return "sin(" in s or "cos(" in s or "tan(" in s

def key_press(name: str):
    global entry, fresh, degrees_mode
    if name == "=":
        equals()
    elif name == "C":
        entry = ""
        fresh = False
        say_result("", False)
        show_entry()
    elif name == "del":
        entry = entry[:-1]
        fresh = False
        show_entry()
    elif name == "mode":
        degrees_mode = not degrees_mode
        note_mode()
    elif name == "M+":
        values["mem"] += values["ans"]
        say_result("memory " + num_text(values["mem"]), False)
    elif name == "MC":
        values["mem"] = 0.0
        say_result("memory cleared", False)
    elif name == "MR":
        enter("mem")
    elif name == "x²":
        enter("^2")
    elif name == "1/x":
        enter("1/(")
    elif name in FUNCTIONS or name in ["solve", "diff", "expand", "simplify", "integrate", "factor", "plot", "ncr", "npr", "gcd", "lcm"]:
        enter(name + "(")
    else:
        enter(name)

def mouse_up():
    t = target()
    if isinstance(t, Button):
        key_press(t.name)

def key_down(key):
    if key == "backspace":
        key_press("del")
    elif key == "escape":
        key_press("C")
    elif key == "=" and not entry.startswith("solve(") and not (len(entry) > 0 and entry.isalpha()):
        equals()
    elif len(key) == 1:
        enter("×" if key == "*" else "÷" if key == "/" else key)
    else:
        forward()

def return_key():
    equals()

def open_background():
    note_mode()
    show_entry()

class Holder:
    def __init__(self, f: Field | None):
        self.f = f

def demo() -> list[str]:
    b = cd_button("star")
    f = field("output")
    out = [f"{b.kind} {b.id} {b.name} {b.rect} {b.left} {b.top} {b.width} {b.height} {b.style} {b.enabled} {b.visible} {b.hilite}"]
    l, t, r, bottom = b.rect
    b.rect = (l, t, r, bottom)
    b.style = "shadow" if b.style != "shadow" else "roundrect"
    b.font = "Chicago"
    b.fill = "#fff0c2"
    b.enabled = not b.enabled
    f.align = "left"
    out.append(f"{b.style} {b.font} {b.fill} {b.enabled} {f.align} {f.font} {f.text_size}")
    things: list[Object] = [this_card(), this_stack(), this_background(), b, f]
    out.append(" ".join([t.kind for t in things]))
    s = things[1]
    if isinstance(s, Stack):
        out.append(f"{s.name} {s.width}x{s.height} {s.card_at(0).name} {card_at(1).name} {s.theme}")
    g2 = things[2]
    if isinstance(g2, Background):
        out.append(f"{g2.name} {g2 == background('page')} {button('run').label} {maybe('star')} {maybe('moon')}")
    h = Holder(None)
    try:
        g = h.f
        out.append(g.text)
    except AttributeError as e:
        out.append(str(e))
    c = card("Errors")
    out.append(f"{c.name} {c.index} {c == this_card()} {c != this_card()}")
    return out

def maybe(name: str) -> Optional[str]:
    return cd_button(name).label if name == "star" else None

def visit():
    here = this_card().name
    go_first()
    print(this_card().name)
    go_last()
    go_back()
    go(card(here))
    wait(90)
    print(today(), clock_time(), ticks())

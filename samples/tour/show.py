# The stack script of the tour: every card has a demo() handler; Run shows what it returns.
total = 0

def demo() -> list[str]:
    return ["nothing to show here"]

def run_demo():
    global total
    out = send(this_card(), "demo")
    total += len(out)
    bg_field("output").text = "\n".join(out)
    for l in out:
        print(l)

def open_card():
    bg_field("title").text = this_card().name
    bg_field("count").text = f"card {this_card().index + 1} of {this_stack().card_count}"

def mouse_up():
    t = target()
    if isinstance(t, Button) and t.name == "run":
        run_demo()
    elif isinstance(t, Button) and t.name == "next":
        go_next()
    else:
        forward()

def trail(where: list[str]):
    where.append(f"{me.kind} {me.name!r}, target {target().kind}")
    print(" > ".join(where))

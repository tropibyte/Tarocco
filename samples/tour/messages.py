def demo() -> list[str]:
    send(cd_button("inner"), "trail", ["demo"])
    scaled(2.5)
    return ["The trail is in the trace: button, card, background, stack.", f"me is {me.name!r}"]

def trail(where: list[str]):
    where.append(f"{me.kind} {me.name!r}, target {target().kind}")
    forward()

def scaled(by: float):
    print(f"scaled by {by}: {me.kind}, target {target().name}")

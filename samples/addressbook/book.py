# Address Book: an index card with search and letter tabs, and one card per person.
ROWS = 12
page = 0
letter = ""
query = ""
order = "last"
shown: list[Card] = []
undo: list[dict[str, str]] = []
PARTS = ["first", "last", "company", "phone", "mobile", "email", "street", "city", "birthday", "notes"]
MONTHS = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"]
TINTS = ["#2f6fed", "#c0362c", "#1f8a5b", "#8a4fd0", "#c77700", "#0f7f93"]

class BadEntry(Exception):
    pass

def part(c: Card, name: str) -> str:
    return c.field(name).text.strip()

def is_person(c: Card) -> bool:
    return c.name != "index"

def people() -> list[Card]:
    out: list[Card] = []
    for i in range(this_stack().card_count):
        c = this_stack().card_at(i)
        if is_person(c):
            out.append(c)
    return out

def full_name(c: Card) -> str:
    n = (part(c, "first") + " " + part(c, "last")).strip()
    return n if n else part(c, "company") if part(c, "company") else "(no name)"

def sort_name(c: Card) -> str:
    l = part(c, "last")
    f = part(c, "first")
    if order == "first":
        return (f + " " + l).strip().lower() if is_plain(f + l) else f + " " + l
    if order == "company":
        k = part(c, "company") + " " + l + " " + f
    else:
        k = l + " " + f
    return k.strip().lower() if is_plain(k) else k.strip()

def is_plain(s: str) -> bool:
    return all([ord(ch) < 128 for ch in s])

def fold(s: str) -> str:
    """Lower case without accents, for searching and for the letter tabs."""
    out = ""
    for ch in s:
        k = "ÀÁÂÃÄÅàáâãäåÇçÈÉÊËèéêëÌÍÎÏìíîïÑñÒÓÔÕÖØòóôõöøÙÚÛÜùúûüÝýÿ".find(ch)
        ch2 = "AAAAAAaaaaaaCcEEEEeeeeIIIIiiiiNnOOOOOOooooooUUUUuuuuYyy"[k] if k >= 0 else ch
        out += ch2.lower() if ord(ch2) < 128 else ch2
    return out

def matches(c: Card) -> bool:
    if letter != "" and fold(part(c, "last") + part(c, "first") + part(c, "company"))[:1] != letter.lower():
        return False
    if query == "":
        return True
    hay = fold(" ".join([part(c, p) for p in PARTS]))
    return all([w in hay for w in fold(query).split()])

def sorted_people() -> list[Card]:
    keyed: list[tuple[str, int]] = []
    all_cards = people()
    for i, c in enumerate(all_cards):
        if matches(c):
            keyed.append((fold(sort_name(c)), i))
    return [all_cards[i] for _, i in sorted(keyed)]

def refresh():
    global shown, page
    shown = sorted_people()
    last_page = max(0, (len(shown) - 1) // ROWS)
    page = max(0, min(page, last_page))
    for r in range(ROWS):
        b = cd_button(f"row{r}")
        k = page * ROWS + r
        b.visible = k < len(shown)
        if k < len(shown):
            c = shown[k]
            extra = part(c, "phone") if part(c, "phone") else part(c, "mobile") if part(c, "mobile") else part(c, "email")
            b.label = ("★ " if c.field("star").text == "yes" else "") + (full_name(c) + "    " + extra).strip()
    note = f"{len(shown)} of {len(people())}"
    if query:
        note += f' matching "{query}"'
    if letter:
        note += f" under {letter}"
    cd_field("count").text = note + (f"   page {page + 1}/{last_page + 1}" if last_page > 0 else "")
    cd_field("soon").text = "\n".join(birthdays_soon(60))

def open_card():
    if this_card().name == "index":
        refresh()
    else:
        draw_badge()
        bg_button("star").hilite = bg_field("star").text == "yes"

def draw_badge():
    """A round badge with the initials; its colour depends on the name."""
    c = this_card()
    f = part(c, "first")
    l = part(c, "last")
    ini = (f[:1] + l[:1]) if f + l else part(c, "company")[:1]
    n = sum([ord(ch) for ch in f + l + "x"])
    c.paint_clear()
    c.paint_oval(30, 30, 118, 118, TINTS[n % len(TINTS)])
    half = sum([7 if ch in "IJ" else 17 if ch in "MW" else 12 for ch in fold(ini).upper()])
    c.paint_text(74 - half, 48, ini, "white", 42)
    c.name = full_name(c)
    bg_field("heading").text = full_name(c)

def days_between(a: str, b: str) -> int:
    return day_number(b) - day_number(a)

def day_number(iso: str) -> int:
    y, m, d = [int(x) for x in iso.split("-")]
    if m <= 2:
        y -= 1
        m += 12
    return 365 * y + y // 4 - y // 100 + y // 400 + (153 * (m - 3) + 2) // 5 + d

def next_birthday(born: str, now: str) -> str:
    y = int(now[:4])
    for k in range(9):
        day = f"{y + k:04}" + born[4:]
        if born[5:] == "02-29" and not ((y + k) % 4 == 0 and ((y + k) % 100 != 0 or (y + k) % 400 == 0)):
            day = f"{y + k:04}-02-28"
        if day >= now:
            return day
    return now

def birthdays_soon(within: int) -> list[str]:
    found: list[tuple[int, str]] = []
    for c in people():
        b = part(c, "birthday")
        if len(b) == 10:
            when = next_birthday(b, today())
            gap = days_between(today(), when)
            if gap <= within:
                day = "Today" if gap == 0 else "Tomorrow" if gap == 1 else MONTHS[int(when[5:7]) - 1] + f" {int(when[8:])}"
                found.append((gap, f"{day}: {full_name(c)}"))
    return [t for _, t in sorted(found)]

def check_date(s: str):
    p = s.split("-")
    if len(s) != 10 or len(p) != 3 or not all([x.isdigit() for x in p]):
        raise BadEntry("Write the birthday like 1990-12-31")
    m = int(p[1])
    d = int(p[2])
    leap = int(p[0]) % 4 == 0 and (int(p[0]) % 100 != 0 or int(p[0]) % 400 == 0)
    if m < 1 or m > 12 or d < 1 or d > [31, 29 if leap else 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31][m - 1]:
        raise BadEntry("There is no such day: " + s)

def check_entry(name: str, s: str) -> str:
    """The tidied value, or BadEntry."""
    t = " ".join(s.split()) if name != "notes" else s.strip()
    if t == "":
        return ""
    if name == "email":
        at = t.find("@")
        if at < 1 or "." not in t[at:] or " " in t or t.count("@") != 1:
            raise BadEntry("That does not look like an e-mail address: " + t)
        return t
    if name in ("phone", "mobile"):
        digits = "".join([ch for ch in t if ch.isdigit()]) if is_plain(t) else ""
        if len(digits) < 3 or not all([ch in "0123456789+-()/. " for ch in t]):
            raise BadEntry("A phone number has digits, spaces and + - ( ) / .: " + t)
        return t
    if name == "birthday":
        check_date(t)
    return t

def close_field():
    f = target()
    if not isinstance(f, Field) or f.name not in PARTS:
        return
    try:
        f.text = check_entry(f.name, f.text)
        f.border = "auto"
    except BadEntry as e:
        f.border = "#c0362c"
        beep()
        answer(str(e))
    draw_badge()

def snapshot(c: Card) -> dict[str, str]:
    d = {p: c.field(p).text for p in PARTS}
    d["star"] = c.field("star").text
    return d

def fill_in(c: Card, d: dict[str, str]):
    for p, v in d.items():
        c.field(p).text = v

def add_person(d: dict[str, str]) -> Card:
    go(card("index"))
    go_last()
    if not is_person(this_card()):
        go(background("person"))
    c = make_card()
    fill_in(c, d)
    draw_badge()
    return c

def remove_person():
    if len(people()) == 1:
        answer("The last person cannot be deleted.")
        return
    if answer("Delete " + full_name(this_card()) + "?", "Delete", "Cancel") == "Delete":
        undo.append(snapshot(this_card()))
        remove_card()
        go(card("index"))

def restore_last():
    if not undo:
        beep()
        return
    c = add_person(undo.pop())
    print("restored", c.name)

def list_text() -> str:
    """Comma separated values of everybody, in order."""
    out = [",".join(PARTS)]
    for c in sorted_people():
        row: list[str] = []
        for p in PARTS:
            v = c.field(p).text
            row.append('"' + v.replace('"', '""') + '"' if "," in v or '"' in v or "\n" in v else v)
        out.append(",".join(row))
    return "\n".join(out)

def import_line(s: str):
    """One line of comma separated values: the opposite of list_text."""
    cells: list[str] = []
    cur = ""
    inside = False
    i = 0
    while i < len(s):
        ch = s[i]
        if inside:
            if ch == '"' and i + 1 < len(s) and s[i + 1] == '"':
                cur += '"'
                i += 1
            elif ch == '"':
                inside = False
            else:
                cur += ch
        elif ch == '"':
            inside = True
        elif ch == ",":
            cells.append(cur)
            cur = ""
        else:
            cur += ch
        i += 1
    cells.append(cur)
    if len(cells) != len(PARTS):
        raise BadEntry(f"expected {len(PARTS)} values, found {len(cells)}")
    d = {p: check_entry(p, v) for p, v in zip(PARTS, cells)}
    add_person(d)

def set_search(t: str):
    global query, page
    query = " ".join(t.split())
    page = 0
    if this_card().name != "index":
        go(card("index"))
    cd_field("search").text = query
    refresh()

def mouse_up():
    global letter, page, order
    t = target()
    if not isinstance(t, Button):
        return
    n = t.name
    if n.startswith("row"):
        go(shown[page * ROWS + int(n[3:])])
    elif n.startswith("tab"):
        k = n[3:]
        letter = "" if k == "All" or k == letter else k
        page = 0
        refresh()
    elif n == "new":
        add_person({})
    elif n == "delete":
        remove_person()
    elif n == "undo":
        restore_last()
    elif n == "index":
        go(card("index"))
    elif n == "before" or n == "after":
        step(1 if n == "after" else -1)
    elif n == "up" or n == "down":
        page += 1 if n == "down" else -1
        refresh()
    elif n == "sort":
        order = "first" if order == "last" else "company" if order == "first" else "last"
        t.label = "Sort: " + order
        refresh()
    elif n == "star":
        bg_field("star").text = "yes" if t.hilite else ""
    elif n == "export":
        print(list_text())
    elif n == "clear":
        set_search("")

def step(by: int):
    if not shown:
        refresh_list()
    for i, c in enumerate(shown):
        if c == this_card():
            go(shown[(i + by) % len(shown)])
            return
    go(card("index"))

def refresh_list():
    global shown
    shown = sorted_people()

def return_key():
    t = target()
    if isinstance(t, Field) and t.name == "search":
        set_search(t.text)
    else:
        forward()

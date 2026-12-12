import math
# The calendar's face: month grid, selected day, notes, moon pictures.
cities: list[tuple[str, float, float, int, str]] = [("London", 51.5074, -0.1278, 0, "EU"), ("New York", 40.7128, -74.0060, -300, "US"), ("Los Angeles", 34.0522, -118.2437, -480, "US"), ("Berlin", 52.5200, 13.4050, 60, "EU"), ("Tokyo", 35.6762, 139.6503, 540, ""), ("Sydney", -33.8688, 151.2093, 600, "AU"), ("Quito", -0.1807, -78.4678, -300, ""), ("Tromso", 69.6492, 18.9553, 60, "EU")]
month_names = "January February March April May June July August September October November December".split()
day_names = "Monday Tuesday Wednesday Thursday Friday Saturday Sunday".split()
city = 0
year = 2000
month = 1
day = 1
notes: dict[str, str] = {}

def days_in(y: int, m: int) -> int:
    if m == 2:
        return 29 if (y % 4 == 0 and y % 100 != 0) or y % 400 == 0 else 28
    return 30 if m in (4, 6, 9, 11) else 31

def weekday(y: int, m: int, d: int) -> int:
    return int(julian_day(y, m, float(d)) + 1.5) % 7 - 1 if int(julian_day(y, m, float(d)) + 1.5) % 7 > 0 else 6

def nth_sunday(y: int, m: int, n: int) -> int:
    """Day of the nth Sunday of the month; n = -1 for the last."""
    if n < 0:
        last = days_in(y, m)
        return last - (weekday(y, m, last) + 1) % 7
    return 7 - weekday(y, m, 1) + 7 * (n - 1)

def switch_days(rule: str, y: int) -> tuple[float, float]:
    """Julian days (UT) when the clocks go forward and back in year y; for rule "" never."""
    name, lat, lon, off, r = cities[city]
    if rule == "EU":
        return julian_day(y, 3, nth_sunday(y, 3, -1) + 1.0 / 24.0), julian_day(y, 10, nth_sunday(y, 10, -1) + 1.0 / 24.0)
    if rule == "US":
        return julian_day(y, 3, nth_sunday(y, 3, 2) + (120 - off) / 1440.0), julian_day(y, 11, nth_sunday(y, 11, 1) + (60 - off) / 1440.0)
    if rule == "AU":
        return julian_day(y, 10, nth_sunday(y, 10, 1) + (120 - off) / 1440.0), julian_day(y, 4, nth_sunday(y, 4, 1) + (120 - off) / 1440.0)
    return 0.0, 0.0

def offset_at(jd: float) -> int:
    """Local time minus universal time, in minutes, at a moment."""
    name, lat, lon, off, rule = cities[city]
    if rule == "":
        return off
    y = year_of(jd + off / 1440.0)
    forward_at, back_at = switch_days(rule, y)
    t = jd + 0.00001
    summer = forward_at <= t < back_at if forward_at < back_at else t >= forward_at or t < back_at
    return off + (60 if summer else 0)

def year_of(jd: float) -> int:
    y = int((jd - 1721059.5) / 365.2425)
    return y + 1 if jd >= julian_day(y + 1, 1, 1.0) else y

def midnight(y: int, m: int, d: int) -> float:
    """Julian day (UT) of local midnight."""
    name, lat, lon, off, rule = cities[city]
    a = julian_day(y, m, float(d)) - off / 1440.0
    return a - (offset_at(a - 1.0 / 24.0) - off) / 1440.0

def iso(y: int, m: int, d: int) -> str:
    return f"{y:04}-{m:02}-{d:02}"

def clock_text(times: list[float], never: str) -> str:
    out: list[str] = []
    for t in times:
        m = math.floor((t + 0.5) * 1440.0 + 0.5) + offset_at(t)
        out.append(f"{m // 60 % 24:02}:{m % 60:02}")
    return " and ".join(out) if out else never

def day_report(y: int, m: int, d: int) -> list[str]:
    name, lat, lon, off, rule = cities[city]
    start = midnight(y, m, d)
    end = midnight(y, m, d + 1) if d < days_in(y, m) else midnight(y + m // 12, m % 12 + 1, 1)
    s = rise_set(start, end, lat, lon, False)
    q = rise_set(start, end, lat, lon, True)
    out: list[str] = []
    if not s.rises and not s.sets:
        out.append("Sun up all day" if s.up_at_start else "Sun stays below the horizon")
    else:
        out.append("Sunrise " + clock_text(s.rises, "none today"))
        out.append("Sunset " + clock_text(s.sets, "none today"))
        if len(s.rises) == 1 and len(s.sets) == 1 and s.sets[0] > s.rises[0]:
            long = round((s.sets[0] - s.rises[0]) * 1440.0)
            out.append(f"Daylight {long // 60} h {long % 60:02} min")
    if not q.rises and not q.sets:
        out.append("Moon up all day" if q.up_at_start else "Moon stays below the horizon")
    else:
        out.append("Moonrise " + clock_text(q.rises, "none today"))
        out.append("Moonset " + clock_text(q.sets, "none today"))
    noon = start + 0.5
    out.append(f"{phase_name(moon_age(noon))}, {illuminated(noon) * 100.0:.0f}% lit")
    for wanted, label in [(0.0, "New moon"), (180.0, "Full moon")]:
        when = to_minute(next_phase(start, wanted))
        out.append(f"Next {label.lower()} {date_of(when + offset_at(when) / 1440.0)}")
    return out

def date_of(jd: float) -> str:
    """Calendar date and time of a Julian day (Gregorian), to the nearest minute."""
    jd = math.floor((jd + 0.5) * 1440.0 + 0.5) / 1440.0 - 0.5 + 0.00001
    z = int(jd + 0.5)
    f = jd + 0.5 - z
    a = int((z - 1867216.25) / 36524.25)
    b = z + 1 + a - a // 4 + 1524
    c = int((b - 122.1) / 365.25)
    d = int(365.25 * c)
    e = int((b - d) / 30.6001)
    dd = b - d - int(30.6001 * e)
    mm = e - 1 if e < 14 else e - 13
    minute = int(f * 1440.0)
    return f"{dd} {month_names[mm - 1][:3]} {minute // 60:02}:{minute % 60:02}"

def draw_moon(cx: int, cy: int, r: int, age: float, dark: str, light: str):
    """The lit part as seen from the northern hemisphere: right side while waxing."""
    c = this_card()
    c.paint_oval(cx - r, cy - r, cx + r, cy + r, dark)
    lit: list[tuple[float, float]] = []
    edge = math.cos(age * math.pi / 180.0)
    side = 1 if age < 180.0 else -1
    n = 12 + r
    for k in range(n + 1):
        t = math.pi * k / n
        lit.append((cx + side * r * math.sin(t), cy - r * math.cos(t)))
    for k in range(n, -1, -1):
        t = math.pi * k / n
        lit.append((cx + side * edge * r * math.sin(t), cy - r * math.cos(t)))
    c.paint_poly(lit, light)

def first_cell() -> int:
    return weekday(year, month, 1)

def show_all():
    this_card().paint_clear()
    bg_field("title").text = f"{month_names[month - 1]} {year}"
    name, lat, lon, off, rule = cities[city]
    bg_field("place").text = f"{name}   {abs(lat):.2f}°{'N' if lat >= 0 else 'S'} {abs(lon):.2f}°{'E' if lon >= 0 else 'W'}"
    lead = first_cell()
    count = days_in(year, month)
    for k in range(42):
        b = bg_button(f"d{k}")
        n = k - lead + 1
        inside = n >= 1 and n <= count
        b.visible = inside
        if inside:
            b.label = str(n)
            b.hilite = n == day
            b.text_style = "bold" if iso(year, month, n) in notes else "plain"
            draw_moon(24 + k % 7 * 86 + 62, 128 + k // 7 * 78 + 50, 9, moon_age(midnight(year, month, n) + 0.5), "#56607a", "#f7e7a6")
    show_day()

def show_day():
    bg_field("date").text = f"{day_names[weekday(year, month, day)]}, {day} {month_names[month - 1]} {year}"
    bg_field("report").text = "\n".join(day_report(year, month, day))
    bg_field("note").text = notes.get(iso(year, month, day), "")
    draw_moon(790, 420, 46, moon_age(midnight(year, month, day) + 0.5), "#39415a", "#fff3c4")

def keep_note():
    t = bg_field("note").text.strip()
    key = iso(year, month, day)
    if t:
        notes[key] = t
    elif key in notes:
        del notes[key]

def pick(y: int, m: int, d: int):
    global year, month, day
    keep_note()
    same = y == year and m == month
    if same and day >= 1:
        bg_button(f"d{first_cell() + day - 1}").hilite = False
    year = y
    month = m
    day = min(d, days_in(y, m))
    if same:
        bg_button(f"d{first_cell() + day - 1}").hilite = True
        show_day()
    else:
        show_all()

def turn(by: int):
    k = year * 12 + month - 1 + by
    pick(k // 12, k % 12 + 1, day)

def go_today():
    y, m, d = today().split("-")
    pick(int(y), int(m), int(d))

def move_day(by: int):
    d = day + by
    if d < 1:
        k = year * 12 + month - 2
        pick(k // 12, k % 12 + 1, days_in(k // 12, k % 12 + 1) + d)
    elif d > days_in(year, month):
        k = year * 12 + month
        pick(k // 12, k % 12 + 1, d - days_in(year, month))
    else:
        pick(year, month, d)

def open_background():
    global year, month, day
    y, m, d = today().split("-")
    year = int(y)
    month = int(m)
    day = int(d)
    show_all()

def close_field():
    keep_note()
    bg_button(f"d{first_cell() + day - 1}").text_style = "bold" if iso(year, month, day) in notes else "plain"

def mouse_up():
    global city
    t = target()
    if not isinstance(t, Button):
        return
    if t.name == "prev":
        turn(-1)
    elif t.name == "next":
        turn(1)
    elif t.name == "today":
        go_today()
    elif t.name == "city":
        keep_note()
        city = (city + 1) % len(cities)
        show_all()
    elif t.name[0] == "d":
        pick(year, month, int(t.name[1:]) - first_cell() + 1)

def key_down(key):
    if isinstance(target(), Field):
        forward()
    if key == "left":
        move_day(-1)
    elif key == "right":
        move_day(1)
    elif key == "up":
        move_day(-7)
    elif key == "down":
        move_day(7)
    elif key == "home":
        pick(year, month, 1)
    elif key == "end":
        pick(year, month, days_in(year, month))

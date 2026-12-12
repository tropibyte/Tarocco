"""The larger samples against independent oracles: Scientific (sympy), Calendar (published almanac values, a second algorithm, datetime, zoneinfo), Address Book (a model in Python)."""
import datetime, math, os, random, re, sys, zoneinfo
from lib import *
def lines_of(trace): return [re.sub(r'\\u\{([0-9a-f]+)\}|\\\\', lambda m: chr(int(m[1], 16)) if m[1] else '\\', l[2:]) for l in trace.split('\n') if l.startswith('> ')]
def with_card_script(sample, script):
    """The sample's own files with one extra card script, so that its functions can be called and printed."""
    d = f'{ROOT}/samples/{sample}'; x = read(f'{d}/{sample}.xml'); return re.sub(r'<card id="c" name="(\w+)" background="b"/>', lambda m: f'<card id="c" name="{m[1]}" background="b"><script>\n{esc(script)}</script></card>', x)
def run_probe(c, sample, script, d, date='2026-01-01', target=None, message='probe'):
    os.makedirs(d, exist_ok=True)
    for f in os.listdir(f'{ROOT}/samples/{sample}'):
        if f.endswith('.py'): shutil.copy(f'{ROOT}/samples/{sample}/{f}', d)
    write(d + '/p.xml', with_card_script(sample, script)); stack = re.search(r'name="(\w+)"', read(d + '/p.xml'))[1]; write(d + '/i.xml', f'<input format="1" date="{date}"><send target="{target or stack + "/c"}" message="{message}"/></input>'); bad, t, s = engines(c, d + '/p.xml', d + '/i.xml', d, extra=['--max-steps', '200000000', '--max-heap', '20000000000'], frames=False, gc=False, check=False); errs = [l for l in t.split('\n') if l.startswith('! ')]; return bad or '; '.join(errs), lines_of(t)
# ---------------------------------------------------------------- scientific calculator
def scientific(c):
    import sympy as S
    d = c.dir('scientific'); x = S.Symbol('x'); rnd = random.Random(12)
    ev = [('2+3*4', 14), ('2^3^2', 512), ('-2^2', -4), ('(1+2)(3+4)', 21), ('2pi', 2 * math.pi), ('10/4/5', .5), ('5!', 120), ('3!!', 720), ('sqrt(2)^2', 2), ('cbrt(27)', 3), ('cbrt(-8)', -2), ('exp(1)', math.e), ('ln(e^3)', 3), ('log(1000)', 3), ('abs(-7.5)', 7.5), ('floor(-2.5)', -3), ('ceil(2.1)', 3), ('ncr(10,3)', 120), ('npr(10,3)', 720), ('ncr(50,25)', 126410606437752), ('gcd(84,36)', 12), ('lcm(4,6)', 12), ('mod(17,5)', 2), ('root(32,5)', 2), ('2E3+1', 2001), ('1.5E-2', .015), ('sinh(1)', math.sinh(1)), ('cosh(1)', math.cosh(1)), ('tanh(0.5)', math.tanh(.5)), ('1-2-3', -4), ('2--3', 5), ('4(5)', 20), ('2^-1', .5), ('sin(30)', .5), ('cos(60)', .5), ('tan(45)', 1), ('cos(90)', 0), ('sin(180)', 0), ('sin(-30)', -.5), ('sin(390)', .5), ('asin(1)', 90), ('acos(0.5)', 60), ('atan(1)', 45), ('sin(10)', math.sin(math.radians(10))), ('cos(77.5)', math.cos(math.radians(77.5))), ('0.1+0.2', .3), ('1E15+1', 1e15 + 1), ('100!/98!', 9900)]
    for _ in range(60):                      # random arithmetic, evaluated by sympy
        def g(k): return str(rnd.randint(1, 30)) if k == 0 else f'({g(k-1)}{rnd.choice("+-*/")}{g(k-1)})'
        e = g(3)
        try: v = float(S.sympify(e))
        except Exception: continue
        if v == v and abs(v) < 1e12: ev.append((e, v))
    errs = [('1/0', 'division by zero'), ('sqrt(-1)', 'sqrt is not defined here'), ('ln(0)', 'ln is not defined here'), ('tan(90)', 'tan is infinite here'), ('2+', 'something is missing at the end'), ('(2', 'expected )'), ('2)', 'unexpected )'), ('foo', 'foo has no value'), ('171!', 'too large'), ('2.5!', 'factorial needs a whole number'), ('asin(2)', 'asin is not defined here'), ('$', 'unexpected $'), ('', 'nothing to do'), ('exp(9999)', 'too large'), ('1.2.3', 'bad number 1.2.3'), ('pi=3', 'cannot store into pi'), ('gcd(1.5,2)', 'gcd needs whole numbers'), ('solve(1=2)', 'no solution'), ('solve(2=2)', 'always true'), ('solve(x=1=2)', 'one = only'), ('expand(sin(x))', 'only polynomials can be expanded'), ('integrate(sin(x))', 'give limits: integrate(f, a, b)'), ('solve(exp(x)=0)', 'no real solution found'), ('0^-1', 'division by zero'), ('(-2)^0.5', 'not a real number')]
    polys = ['(x+1)^5', '(2x-3)(x+4)', 'x(x-1)(x+1)', '(x^2+x+1)^3', '3x^4-2x^2+7', '(x/2+1/4)^2', '-x^2+3', '(x+1)^2-(x-1)^2', '5', 'x', '2(x+3)-x']
    diffs = ['x^3*sin(x)', 'exp(x^2)', 'ln(x)/x', 'sqrt(x+1)', 'tan(x)', 'cos(2x)^2', 'x^x', 'atan(3x)', 'asin(x/9)', 'sinh(x)*cosh(x)', '(x^2+1)/(x-5)', 'log(x)', 'acos(x/8)', '2^x', 'exp(-x)*sin(3x)', 'x^5-3x^2+x', 'abs(x)', 'cbrt(x)', 'tanh(x)', '7']
    solves = ['x^2-5x+6=0', 'x^2+1=0', '2x+3=0', 'x^3=8', 'x^3-6x^2+11x-6', 'x^4-1=0', 'x^2=2', '(x-3)^2=0', 'x^5-x=0', 'x^2+2x+5=0', '3x=12', 'x^3-2x-5=0', '0.5x^2-x-1.5=0']
    Q = lambda s: "'" + s + "'"; body = 'def probe():\n    global degrees_mode\n    for t in [' + ', '.join(Q(e) for e, _ in ev) + ']:\n        try:\n            print(compute(t))\n        except CalcError as e:\n            print("ERR", e)\n    for t in [' + ', '.join(Q(e) for e, _ in errs) + ']:\n        try:\n            print(compute(t))\n        except CalcError as e:\n            print(str(e))\n    degrees_mode = False\n    for t in [' + ', '.join(Q(p) for p in polys) + ']:\n        print(compute("expand(" + t + ")"))\n        print(compute("simplify(" + t + ")"))\n        print(compute("integrate(" + t + ")"))\n        print(compute("integrate(" + t + ",1,3)"))\n    for t in [' + ', '.join(Q(p) for p in diffs) + ']:\n        s = compute("diff(" + t + ")")\n        print(s)\n        for v in [0.7, 2.3]:\n            print(repr(parse_all(s).ev(with_value("x", v))))\n    for t in [' + ', '.join(Q(p) for p in solves) + ']:\n        print(compute("solve(" + t + ")"))\n    for n in [1, 2, 97, 360360, 999983, 1000000007, 2 ** 40]:\n        print(compute(f"factor({n})"))\n    print(compute("a=5"), compute("a^2+ans"), compute("ans*2"), compute("sin(pi/6)"), compute("integrate(sin(x),0,pi)"))\n    print(compute("solve(cos(x)=x)"), "|", compute("solve(exp(x)=5)"), "|", compute("solve(ln(x)=1)"))\n    degrees_mode = True\n    print(compute("diff(sin(x))"))\n'
    bad, out = run_probe(c, 'scientific', body, d); c.test('engines_agree', 'APP-CALC', bad)
    if bad: return
    out = iter(out); num = lambda s: float(s)
    b = []
    for e, v in ev:
        o = next(out)
        try: ok = abs(num(o) - v) <= 1e-9 * max(1, abs(v))
        except ValueError: ok = False
        if not ok: b.append(f'{e} = {o}, expected {v}')
    c.test('arithmetic_and_functions', 'APP-CALC', b[:5]); b = [f'{e!r}: {o!r}, expected {m!r}' for e, m in errs for o in [next(out)] if o != m]; c.test('errors_are_explained', 'APP-CALC', b[:5])
    from sympy.parsing.sympy_parser import parse_expr, standard_transformations, implicit_multiplication_application, convert_xor
    sp = lambda t: parse_expr(re.sub(r'\blog\(', 'log10(', t).replace('ln(', 'log(').replace('ans', '0'), transformations=standard_transformations + (implicit_multiplication_application, convert_xor), local_dict={'x': x, 'log10': lambda q: S.log(q, 10), 'log': S.log, 'cbrt': lambda q: q ** S.Rational(1, 3), 'abs': S.Abs, 'e': S.E}); b = []; same = lambda p, q: all(abs(complex((sp(p) if isinstance(p, str) else p).subs(x, v).evalf()) - complex(q.subs(x, v).evalf())) < 1e-7 * (1 + abs(complex(q.subs(x, v).evalf()))) for v in (0.3, 1.7, -2.2))
    for p in polys:
        e1, s1, i1, n1 = next(out), next(out), next(out), next(out); P = S.expand(sp(p))
        if not same(e1, P) or not same(s1, P): b.append(f'{p}: expand {e1}, simplify {s1}, sympy {P}')
        if S.Poly(P, x).degree() > 0 and '(' in e1: b.append(f'{p}: not expanded: {e1}')
        I = S.integrate(P, x)
        if not i1.endswith(' + C') or not same(i1[:-4], I): b.append(f'{p}: integral {i1}, sympy {I}')
        if abs(num(n1) - float(I.subs(x, 3) - I.subs(x, 1))) > 1e-6: b.append(f'{p}: definite integral {n1}')
    c.test('polynomial_algebra_matches_sympy', 'APP-CALC', b[:5]); b = []
    for t in diffs:
        s1, a1, a2 = next(out), next(out), next(out); D = S.diff(sp(t), x)
        for v, a in ((0.7, a1), (2.3, a2)):
            w = complex(D.subs(x, v).evalf()).real if t != 'abs(x)' else 1.0
            if abs(float(a) - w) > 1e-7 * (1 + abs(w)): b.append(f"d/dx {t} = {s1}: {a} at {v}, sympy {w}")
    c.test('derivatives_match_sympy', 'APP-CALC', b[:5]); b = []
    for t in solves:
        o = next(out); L, _, R = t.partition('='); P = S.Poly(S.expand(sp(L) - sp(R or '0')), x); want = sorted(set((round(complex(r).real, 7) + 0.0, round(complex(r).imag, 7) + 0.0) for r in P.nroots(n=20, maxsteps=500)) if S.Poly(P).is_sqf else set((round(complex(r).real, 7) + 0.0, round(complex(r).imag, 7) + 0.0) for r in S.roots(P)))
        got = []
        for r in o.split(' = ', 1)[1].split(' or '):
            z = complex(re.sub(r'(?<![\d.])j', '1j', r.replace(' ', '').replace('i', 'j'))); got.append((round(z.real, 7) + 0.0, round(z.imag, 7) + 0.0))
        if sorted(got) != want: b.append(f'{t}: {o}, sympy {want}')
    c.test('equations_match_sympy', 'APP-CALC', b[:5]); b = []
    for n in [1, 2, 97, 360360, 999983, 1000000007, 2 ** 40]:
        o = next(out); w = ' × '.join(str(p) if k == 1 else f'{p}^{k}' for p, k in sorted(S.factorint(n).items())) or '1'
        if o != w: b.append(f'{n}: {o}, sympy {w}')
    c.test('factorisation_matches_sympy', 'APP-CALC', b); o = next(out); c.test('variables_and_radians', 'APP-CALC', '' if o.split(' ')[:3] == ['a', '=', '5'] and abs(float(o.split(' ')[-1]) - 2) < 1e-9 and abs(float(o.split(' ')[-2]) - .5) < 1e-12 else o); o = next(out); c.test('transcendental_equations', 'APP-CALC', '' if o.startswith('x = 0.73908513321') and '| x = 1.6094379124' in o and '| x = 2.718281828' in o else o); o = next(out); c.test('degrees_in_derivatives', 'APP-CALC', '' if o == '0.0174532925199cos(x)' else o)
# ---------------------------------------------------------------- calendar
CITIES = [('London', 51.5074, -0.1278, 'Europe/London'), ('New York', 40.7128, -74.0060, 'America/New_York'), ('Los Angeles', 34.0522, -118.2437, 'America/Los_Angeles'), ('Berlin', 52.52, 13.405, 'Europe/Berlin'), ('Tokyo', 35.6762, 139.6503, 'Asia/Tokyo'), ('Sydney', -33.8688, 151.2093, 'Australia/Sydney'), ('Quito', -0.1807, -78.4678, 'America/Guayaquil'), ('Tromso', 69.6492, 18.9553, 'Europe/Oslo')]
UTC = datetime.timezone.utc
KNOWN = [('London', '2024-06-20', '04:43', '21:21'), ('London', '2024-12-21', '08:04', '15:53'), ('New York', '2024-06-20', '05:25', '20:31'), ('New York', '2024-12-21', '07:17', '16:32'), ('Sydney', '2024-12-21', '05:41', '20:05')]      # widely quoted, from sources that round differently
def jd_of(t): return 2451545.0 + (t - datetime.datetime(2000, 1, 1, 12, tzinfo=UTC)).total_seconds() / 86400
def when(jd): return datetime.datetime(2000, 1, 1, 12, tzinfo=UTC) + datetime.timedelta(days=jd - 2451545.0)
def calendar(c):
    """Oracles: gravity itself (tests/astro), the JPL ephemeris at moments known to the second, worked examples from Meeus, printed almanacs, datetime and zoneinfo."""
    sys.path.insert(0, ROOT + '/tests/astro'); import gravity as G, numpy as np
    d = c.dir('calendar'); rnd = random.Random(6); b = []; f = G.orbit(G.START, G.T0 - 366, G.T0 + 368)
    r = np.abs(G.residuals(f, G.T0 + np.arange(-364, 366, 3.1))).max(0); c.test('the_series_obey_gravity', 'APP-CAL', '' if r[0] < 1 and r[1] < 1 and r[2] < 15 and r[3] < 10 else f'largest differences in seconds of arc: {r}')
    ok = []                                                   # that comparison must notice one damaged term
    for k, row, col, by, which, lim in (('MOON_L', 9, 4, 4000, 2, 4.0), ('EARTH_L', 5, 1, 250, 0, 0.35)):
        keep = G.A[k]; rows = list(keep); t = list(rows[row]); t[col] += by; rows[row] = tuple(t); ts = G.T0 + np.arange(-364, 366, 9.1); q0 = np.sqrt((G.residuals(f, ts) ** 2).mean(0))[which]; G.A[k] = rows; q = np.sqrt((G.residuals(f, ts) ** 2).mean(0))[which]; G.A[k] = keep; ok += [] if q0 < lim < q else [f'{k}: {q0:.2f} and damaged {q:.2f}']
    c.test('a_damaged_term_is_noticed', 'APP-CAL TEST-SELF', ok)
    phases = [(2000, 1, 1, 0, '2000-01-06 18:14'), (2000, 1, 15, 180, '2000-01-21 04:40'), (2017, 8, 10, 0, '2017-08-21 18:30'), (2024, 4, 1, 0, '2024-04-08 18:21'), (2025, 1, 5, 180, '2025-01-13 22:27'), (2025, 3, 10, 180, '2025-03-14 06:55'), (2025, 3, 20, 0, '2025-03-29 10:58'), (2026, 8, 1, 0, '2026-08-12 17:37'), (2026, 8, 20, 180, '2026-08-28 04:18'), (2015, 9, 20, 180, '2015-09-28 02:51'), (1999, 8, 1, 0, '1999-08-11 11:08'), (2012, 6, 25, 180, '2012-07-03 18:52')]
    rows = [l.split('\t') for l in read(ROOT + '/tests/astro/almanac.txt').split('\n') if l.strip() and not l.startswith('#')]; names = [n for n, *_ in CITIES]
    step = 90 if c.quick else 26; days = [datetime.date(2026, 1, 2) + datetime.timedelta(rnd.randrange(step - 5) + k) for k in range(0, 358 - step // 2, step)]; L = lambda xs: '[' + ', '.join(repr(x) for x in xs) + ']'
    zt = [datetime.datetime(y, m, k, h, mi, tzinfo=UTC) for y in range(2009, 2032) for m, k in ((1, 1), (3, 8), (3, 9), (3, 14), (3, 28), (3, 29), (3, 31), (4, 3), (4, 5), (7, 1), (10, 1), (10, 4), (10, 26), (10, 31), (11, 1), (11, 6)) for h, mi in ((0, 59), (1, 0), (6, 59), (7, 0), (9, 30), (10, 1), (15, 59), (16, 0))]; zt = zt[::9] if c.quick else zt; alld = [datetime.date(2024, 12, 30) + datetime.timedelta(k) for k in range(0, 430, 1)]
    body = f"""def probe():
    global city
    print(moon_geometric(2448724.5), moon_place(2448724.5).ra, moon_place(2448724.5).dec)
    print(sun_geometric(2448908.5), sun_place(2448908.5).lon, sun_place(2448908.5).ra, sun_place(2448908.5).dec, illuminated(2448724.5), sidereal(2446895.5), julian_day(1957, 10, 4.81), julian_day(2000, 1, 1.5))
    print(next_phase(2443180.5, 0.0) + delta_t_days(1977.13), next_phase(2467625.0, 270.0) + delta_t_days(2044.06))
    for y, m, k, w, s in {L(phases)}:
        print(date_of(next_phase(julian_day(y, m, float(k)), float(w))))
    for at, w in {L([(jd_of(datetime.datetime.fromisoformat(s).replace(tzinfo=UTC)), a) for s, k, a in G.EVENTS if k == 'moon'])}:
        print(next_phase(at - 3.0, float(w)))
    for at in {L([jd_of(datetime.datetime.fromisoformat(s).replace(tzinfo=UTC)) for s, k, a in G.EVENTS if k == 'sun'])}:
        print(sun_place(at + delta_t_days(2018.5)).lon)
    for ci in range(8):
        city = ci
        name, lat, lon, off, rule = cities[city]
        for moon in [False, True]:
            print([q for start in {L([2461042.5 + k for k in ((200,) if c.quick else (17, 140, 250))])} for q in crossings(start, 7.0, lat, lon, moon)])
    for ci, y, m, k in {L([(names.index(q[0]), *map(int, q[1].split('-'))) for q in rows + KNOWN])}:
        city = ci
        print("|".join(day_report(y, m, k)))
    for y, m, k in {L([(x.year, x.month, x.day) for x in days])}:
        for ci in range(8):
            city = ci
            print("|".join(day_report(y, m, k)))
    for y, m, k in {L([(x.year, x.month, x.day) for x in alld])}:
        print(weekday(y, m, k), days_in(y, m), date_of(julian_day(y, m, float(k)) + 0.25), iso(y, m, k), year_of(julian_day(y, m, float(k))), moon_age(julian_day(y, m, float(k))), illuminated(julian_day(y, m, float(k))))
    for ci in range(8):
        city = ci
        o: list[int] = []
        for at in {L([jd_of(x) for x in zt])}:
            o.append(offset_at(at))
        print(o)
        print([midnight(y, m, k) for y, m, k in {L([(x.year, x.month, x.day) for x in alld])}])
    print([phase_name(float(a)) for a in range(0, 360, 15)], days_in(1900, 2), days_in(2000, 2), days_in(2024, 2), days_in(2023, 2))
    city = 7
    print(day_report(2026, 6, 21), day_report(2026, 12, 21))
"""
    bad, out = run_probe(c, 'calendar', body, d); c.test('engines_agree', 'APP-CAL', bad)
    if bad: return
    it = iter(out); fl = lambda: [float(q) for q in re.findall(r'-?\d+\.?\d*(?:e-?\d+)?', next(it))]
    a = fl(); w = [133.162655, -3.229126, 368409.7, 134.688470, 13.768368]; c.test('moon_position_meeus_47a', 'APP-CAL', '' if all(abs(p - q) <= t for p, q, t in zip(a, w, (2e-6, 2e-6, .1, 5e-5, 5e-5))) else f'{a} {w}')
    a = fl(); w = [199.907347, 0.000179, 0.99760775, 199.906016, 198.378178, -7.783871, 0.6786, 197.692195, 2436116.31, 2451545.0]; c.test('sun_sidereal_illumination_meeus_25_12_48', 'APP-CAL', '' if all(abs(p - q) <= t for p, q, t in zip(a, w, (2e-5, 2e-5, 1e-6, 1.5e-4, 1.5e-4, 1e-4, 1e-4, 3e-5, 1e-6, 1e-9))) else f'{a} {w}'); a = fl(); w = [2443192.65118, 2467636.49186]; c.test('phases_meeus_49', 'APP-CAL', '' if all(abs(p - q) < 0.0002 for p, q in zip(a, w)) else f'{a} {w}')
    mins = lambda q: int(q[-5:-3]) * 60 + int(q[-2:]); b = [f'{s}: {o}' for (*_, s), o in zip(phases, [next(it) for _ in phases]) if not o.startswith(f'{int(s[8:10])} {datetime.date.fromisoformat(s[:10]):%b} ') or abs(mins(o) - mins(s)) > 1]; c.test('published_moon_phases', 'APP-CAL', b)
    b = [f'{s}: {x:.1f} s' for (s, k, _) in [e for e in G.EVENTS if e[1] == 'moon'] for x in [(when(fl()[0]) - datetime.datetime.fromisoformat(s).replace(tzinfo=UTC)).total_seconds()] if abs(x) > 5]; b += [f'{s}: {x:.1f} s' for (s, k, g) in [e for e in G.EVENTS if e[1] == 'sun'] for x in [G.wrap(fl()[0] - g) / 0.98565 * 86400] if abs(x) > 9]; c.test('jpl_moments_to_a_few_seconds', 'APP-CAL', b)
    # rise and set times of 2026 on the gravity orbit, by the convention of almanacs
    b, stat = [], {}
    for n, la, lo, z in CITIES:
        for moon in (False, True):
            ev = eval(next(it)); q = [(t, G.refine(f, t, la, lo, moon, False)) for t, up in ev]; gaps = [abs(t - x) * 86400 for t, x in q if x]; stat[n, moon] = gaps; lim = (1.0 if not moon else 2.0) if n != 'Tromso' else 30.0
            if len(gaps) != len(ev) or max(gaps) > lim or len(ev) < (12 if c.quick else 38) - (n == 'Tromso') * 30: b.append(f'{n} {"moon" if moon else "sun"}: {len(gaps)} of {len(ev)} events, up to {max(gaps):.1f} s apart')
    c.test('rise_and_set_times_within_two_seconds', 'APP-CAL', b); write(c.build + '/calendar-gap.txt', ''.join(f'{"moon" if m else "sun":5}{n:12} {len(g):4} events, mean {np.mean(g):5.2f} s, largest {max(g):5.2f} s\n' for (n, m), g in sorted(stat.items(), key=lambda x: x[0][1])))
    def clock(n, text): return sorted(re.findall(r'\d\d:\d\d', next((l for l in text.split('|') if l.startswith(n)), '')))
    def against_print(q, o): return [f'{q[0]} {q[1]} {n}: {clock(n, o)}, almanac {w}' for n, w in zip(('Sunrise', 'Sunset', 'Moonrise', 'Moonset'), q[2:]) if w != '-' and clock(n, o) != sorted(x for x in w.split(',') if x != 'none')]
    b = [e for q in rows for e in against_print(q, next(it))]; c.test('printed_almanac_to_the_minute', 'APP-CAL', b); o = 'Sunrise 07:45|Sunset 15:54|Moonrise none today|Moonset 00:05 and 23:59'; c.test('a_wrong_printed_minute_is_noticed', 'APP-CAL TEST-SELF', '' if [len(against_print(('London', '2026-12-02', *t), o)) for t in (('07:45', '15:54', 'none', '00:05,23:59'), ('07:46', '15:54', '-', '-'), ('07:45', '15:53', '00:01', '00:05'))] == [0, 1, 3] else 'not noticed'); b = []
    for (n, x, r_, s_), o in zip(KNOWN, [next(it) for _ in KNOWN]):
        if any(len(clock(k, o)) != 1 or abs(mins(clock(k, o)[0]) - mins(w)) > 1 for k, w in (('Sunrise', r_), ('Sunset', s_))): b.append(f'{n} {x}: {o}')
    c.test('well_known_sun_times_within_a_minute', 'APP-CAL', b)
    # moon phases of 2026 on the gravity orbit
    def lon(jde, k): q = f(jde).reshape(2, 8, 3); C = 299792.458 * 86400; dd = np.linalg.norm(q[0][k] - q[0][3]); v = f(jde - dd / C)[:24].reshape(8, 3)[k] - q[0][3]; v = v + q[1][3] * np.linalg.norm(v) / C; return G.tosph(G.prec(jde).T @ v)[0]
    gp = []
    for k in range(12):
        for a in (0.0, 90.0, 180.0, 270.0):
            j = x = G.A['next_phase'](G.T0 + k * 29.53, a)
            for _ in range(6): je = G.A['_jde'](x); x -= G.wrap(lon(je, 4) - lon(je, 0) - a) / 12.19
            gp.append((j - x) * 86400)
    c.test('moon_phases_within_twenty_seconds_of_gravity', 'APP-CAL', '' if max(map(abs, gp)) < 20 else [round(x, 1) for x in gp]); gapnote = f'moon phases  {len(gp)} events, mean {np.mean(np.abs(gp)):5.2f} s, largest {max(map(abs, gp)):5.2f} s\n'; write(c.build + '/calendar-gap.txt', read(c.build + '/calendar-gap.txt') + gapnote)
    # whole day reports: the minutes shown, the day they belong to and the local clock, worked out again from the gravity orbit
    b, near, cnt = [], 0, 0
    for x in days:
        for n, la, lo, z in CITIES:
            o = next(it); zi = zoneinfo.ZoneInfo(z); t0 = datetime.datetime(x.year, x.month, x.day, tzinfo=zi).astimezone(UTC); y = x + datetime.timedelta(1); t1 = datetime.datetime(y.year, y.month, y.day, tzinfo=zi).astimezone(UTC)
            for moon in (False, True):
                hs = [G.height(f, jd_of(t0) + k / 96 - 1 / 96, la, lo, moon, False) for k in range(0, 96 + 7)]; want = {True: [], False: []}; close = False
                for k in range(len(hs) - 1):
                    if (hs[k] > 0) != (hs[k + 1] > 0):
                        lo_, hi = jd_of(t0) + (k - 1) / 96, jd_of(t0) + k / 96
                        for _ in range(24):
                            mid = (lo_ + hi) / 2; lo_, hi = (mid, hi) if (G.height(f, mid, la, lo, moon, False) > 0) == (hs[k] > 0) else (lo_, mid)
                        s_ = (when(lo_) - datetime.datetime(2000, 1, 1, tzinfo=UTC)).total_seconds(); mi = math.floor(s_ / 60 + .5); close = close or abs(s_ / 60 + .5 - round(s_ / 60 + .5)) * 60 < (2 if n != 'Tromso' else 20); t = datetime.datetime(2000, 1, 1, tzinfo=UTC) + datetime.timedelta(minutes=mi)
                        if t0 <= t < t1: want[hs[k + 1] > 0].append(t.astimezone(zi).strftime('%H:%M'))
                    elif k and abs(hs[k]) < 0.15 and (hs[k] - hs[k - 1]) * (hs[k + 1] - hs[k]) < 0: close = True       # grazing the horizon
                body_ = 'Moon' if moon else 'Sun'; got = {True: clock(body_ + 'rise', o), False: clock(body_ + 'set', o)}; cnt += 1
                if got != {k: sorted(v) for k, v in want.items()}: near += close; (b.append(f'{n} {x} {body_}: shown {got[True]} {got[False]}, gravity {want[True]} {want[False]}') if not close else None)
    c.test('day_reports_show_the_right_minute', 'APP-CAL', b[:4]); c.test('hardly_any_time_is_on_the_edge_of_a_minute', 'APP-CAL TEST-SELF', '' if near <= cnt * 0.05 and cnt >= 60 else f'{near} of {cnt}'); b, bi = [], []
    for x in alld:
        o = next(it).rsplit(' ', 2); nxt = datetime.date(x.year + (x.month == 12), x.month % 12 + 1, 1); want = f'{x.weekday()} {(nxt - x.replace(day=1)).days} {x.day} {x.strftime("%b")} 06:00 {x.isoformat()} {x.year}'; age, ill = float(o[1]), float(o[2])
        if o[0] != want: b.append(f'{o[0]!r}, datetime {want!r}')
        if abs(ill - (1 - math.cos(math.radians(age))) / 2) > 0.012: bi.append(f'{x}: age {age} lit {ill}')
    c.test('weekdays_and_dates_match_datetime', 'APP-CAL', b[:3]); c.test('illumination_follows_age', 'APP-CAL', bi[:3]); b = []
    for n, la, lo, z in CITIES:
        zi = zoneinfo.ZoneInfo(z); o = eval(next(it)); b += [f'{n} {t}: {g}, zoneinfo {w}' for t, g in zip(zt, o) for w in [int(t.astimezone(zi).utcoffset().total_seconds() // 60)] if g != w]; m = eval(next(it)); b += [f'{n}: midnight of {x} is {when(g)}' for x, g in zip(alld, m) if abs((when(g) - datetime.datetime(x.year, x.month, x.day, tzinfo=zi)).total_seconds()) > 1]
    c.test('summer_time_to_the_minute_matches_zoneinfo', 'APP-CAL', b[:4])
    o = next(it); c.test('phase_names', 'APP-CAL', '' if o == "['New moon', 'Waxing crescent', 'Waxing crescent', 'Waxing crescent', 'Waxing crescent', 'Waxing crescent', 'First quarter', 'Waxing gibbous', 'Waxing gibbous', 'Waxing gibbous', 'Waxing gibbous', 'Waxing gibbous', 'Full moon', 'Waning gibbous', 'Waning gibbous', 'Waning gibbous', 'Waning gibbous', 'Waning gibbous', 'Last quarter', 'Waning crescent', 'Waning crescent', 'Waning crescent', 'Waning crescent', 'Waning crescent'] 28 29 29 28" else o); o = next(it); c.test('polar_day_and_night', 'APP-CAL', '' if 'Sun up all day' in o and 'Sun stays below the horizon' in o else o)
# ---------------------------------------------------------------- address book
AB_PARTS = ['first', 'last', 'company', 'phone', 'mobile', 'email', 'street', 'city', 'birthday', 'notes']
class Book:
    """The same address book written straight in Python: what the sample must agree with after every step."""
    def __init__(s, people): s.people = people; s.undo = []; s.letter = s.query = ''; s.order = 'last'
    @staticmethod
    def fold(t):
        import unicodedata
        return ''.join(ch for ch in unicodedata.normalize('NFD', t.translate({0xD8: 'O', 0xF8: 'o'})) if not unicodedata.combining(ch)).lower()
    def key(s, p): return s.fold({'last': f'{p["last"]} {p["first"]}', 'first': f'{p["first"]} {p["last"]}', 'company': f'{p["company"]} {p["last"]} {p["first"]}'}[s.order].strip())
    def name(s, p): return f'{p["first"]} {p["last"]}'.strip() or p['company'] or '(no name)'
    def shown(s):
        def ok(p):
            if s.letter and not s.fold(p['last'] + p['first'] + p['company']).startswith(s.letter.lower()): return False
            hay = s.fold(' '.join(p[k] for k in AB_PARTS)); return all(w in hay for w in s.fold(s.query).split())
        return sorted([p for p in s.people if ok(p)], key=s.key)           # Python's sort is stable: ties stay in card order
    def soon(s, today, within=60):
        out = []
        for i, p in enumerate(s.people):
            if p['birthday']:
                b = datetime.date.fromisoformat(p['birthday'])
                for y in range(today.year, today.year + 9):
                    try: when = b.replace(year=y)
                    except ValueError: when = datetime.date(y, 2, 28)
                    if when >= today: break
                gap = (when - today).days
                if gap <= within: out.append((gap, ('Today' if gap == 0 else 'Tomorrow' if gap == 1 else f'{when:%b} {when.day}') + ': ' + s.name(p)))
        return [t for _, t in sorted(out)]
def addressbook(c):
    import csv, io
    d = c.dir('addressbook'); rnd = random.Random(77); xml = read(f'{ROOT}/samples/addressbook/addressbook.xml'); extra = """
def t_add(s: str):
    try:
        import_line(s)
    except BadEntry as e:
        print("BAD", str(e))
def t_remove(i: int):
    go(people()[i])
    remove_person()
def t_undo():
    restore_last()
def t_letter(n: str):
    go(card("index"))
    send(cd_button("tab" + n), "mouse_up")
def t_sort():
    go(card("index"))
    send(cd_button("sort"), "mouse_up")
def t_show():
    go(card("index"))
    refresh()
    print("COUNT", cd_field("count").text)
    print("SHOWN", "|".join([full_name(c) for c in shown]))
    print("SOON", cd_field("soon").text)
    print("CSV", list_text())
def t_dates():
    for i in range(0, 800):
        n = 719000 + i * 97
        print(day_number("2000-01-01") - day_number("1999-12-31"))
def t_days(a: str, b: str):
    print(days_between(a, b))
def t_check(name: str, s: str):
    try:
        print("OK", repr(check_entry(name, s)))
    except BadEntry as e:
        print("BAD", str(e))
def t_next(b: str, n: str):
    print(next_birthday(b, n))
"""
    write(d + '/book.py', read(f'{ROOT}/samples/addressbook/book.py') + re.sub(r'def t_dates.*?(?=def t_days)', '', extra, flags=re.S)); write(d + '/p.xml', xml); ev = []; want = []
    send = lambda m, *a: ev.append(f'<send target="AddressBook" message="{m}">' + ''.join(f'<arg type="{type(x).__name__}">{esc(str(x))}</arg>' for x in a) + '</send>')
    # the people of the sample, read from its XML by an independent parser
    import xml.etree.ElementTree as ET
    people = []
    for e in ET.fromstring(xml).iter('card'):
        if e.get('id', '').startswith('p') and e.get('id') != 'index': t = {f.get('field'): f.text or '' for f in e.iter('fieldtext')}; people.append({k: t.get('f' + k, '') for k in AB_PARTS})
    b = Book(people); today = datetime.date(2024, 2, 20); first = ['Ada', 'Bo', 'Éva', 'Zoë', 'Çelik', 'Øystein', 'ann', '', 'Ümit', 'Dee']; last = ['Smith', 'ångström', 'de la Cruz', "O'Neil", 'Ñandú', 'smith', '', 'Li', 'Zhou', 'Öz']
    def row(p): o = io.StringIO(); csv.writer(o, lineterminator='').writerow([p[k] for k in AB_PARTS]); return o.getvalue()
    def step_add():
        p = {k: '' for k in AB_PARTS}; p.update(first=rnd.choice(first), last=rnd.choice(last), company=rnd.choice(['', 'Acme, Inc.', 'The "Best"', 'CERN']), phone=rnd.choice(['', '555 0100', '+1 (212) 555-0199']), email=rnd.choice(['', 'x@y.example']), city=rnd.choice(['', 'Málaga', 'Oslo']), birthday=rnd.choice(['', '2000-02-29', '1970-02-20', '1999-02-21', '1984-04-19', '1984-04-20', '1984-04-21', '1960-12-31', '1955-03-01']), notes=rnd.choice(['', 'a, b', 'say "hi"', 'line one\nline two', '1729']))
        if not any(p.values()): p['first'] = 'Solo'
        send('t_add', row(p)); b.people.append(p)
    def show():
        send('t_show'); S = b.shown(); note = f'{len(S)} of {len(b.people)}' + (f' matching "{b.query}"' if b.query else '') + (f' under {b.letter}' if b.letter else '') + (f'   page 1/{(len(S) - 1) // 12 + 1}' if len(S) > 12 else ''); o = '\n'.join([','.join(AB_PARTS)] + [row(p) for p in S]); want.append((note, '|'.join(b.name(p) for p in S), '\n'.join(b.soon(today)), o))
    show()
    for _ in range(40 if c.quick else 160):
        k = rnd.random()
        if k < .30: step_add()
        elif k < .45 and len(b.people) > 1: i = rnd.randrange(len(b.people)); send('t_remove', i); ev.append('<reply>Delete</reply>'); b.undo.append(b.people.pop(i))
        elif k < .50: i = rnd.randrange(len(b.people)); send('t_remove', i); ev.append('<reply>Cancel</reply>')
        elif k < .60:
            send('t_undo')
            if b.undo: b.people.append(b.undo.pop())
        elif k < .75: q = rnd.choice(['smith', 'SMITH', 'eva', 'éva', 'c e', 'malaga', '1729', 'zz', '', '', 'acme inc', 'oz']); send('set_search', q); b.query = q
        elif k < .88: l = rnd.choice(['A', 'S', 'Z', 'O', 'All', 'N']); send('t_letter', l); b.letter = '' if l in ('All', b.letter) else l
        else: send('t_sort'); b.order = {'last': 'first', 'first': 'company', 'company': 'last'}[b.order]
        show()
    dates = []; r = random.Random(5)
    for _ in range(60): dates.append(tuple((datetime.date(1600, 1, 1) + datetime.timedelta(r.randrange(250000))).isoformat() for _ in '12')); send('t_days', *dates[-1])
    nexts = [(r.choice(['2000-02-29', '1990-01-01', '1990-12-31', '1971-07-15']), (datetime.date(1895, 1, 1) + datetime.timedelta(r.randrange(80000))).isoformat()) for _ in range(60)] + [('2000-02-29', '1896-03-01'), ('2000-02-29', '2023-02-28'), ('2000-02-29', '2024-02-28')]
    for x in nexts: send('t_next', *x)
    checks = [('email', v, ok) for v, ok in (('a@b.c', 1), (' a@b.c ', 1), ('ab.c', 0), ('a@bc', 0), ('@b.c', 0), ('a@b@c.d', 0), ('a b@c.d', 0), ('', 1))] + [('phone', v, ok) for v, ok in (('123', 1), ('12', 0), ('+1 (2) 3-4/5.6', 1), ('call me', 0), ('１２３', 0), ('', 1))] + [('mobile', 'x123', 0)] + [('birthday', v, None) for v in ('2000-02-29', '1900-02-29', '2001-13-01', '2001-00-10', '2001-04-31', '2001-04-30', '01-04-2000', '2001-4-3', '2001/04/30', 'someday', '2004-02-30', '2001-12-32', '2001-01-00', '')] + [('first', '  Mary   Ann ', 1), ('notes', '  two\n lines ', 1)]
    for k, v, _ in checks: send('t_check', k, v)
    write(d + '/i.xml', f'<input format="1" date="{today}">' + ''.join(ev) + '</input>'); bad, t, s = engines(c, d + '/p.xml', d + '/i.xml', d, extra=['--max-steps', '200000000', '--max-heap', '20000000000'], frames=False, gc=False, check=False); bad = bad or [l for l in t.split('\n') if l.startswith('! ')]; c.test('engines_agree', 'APP-BOOK', bad)
    if bad: return
    o = [l for l in lines_of(t) if not l.startswith('restored ')]; got = []; i = 0; text = '\n'.join(o)
    blocks = re.findall(r'^COUNT (.*?)\nSHOWN (.*?)\nSOON (.*?)\nCSV (.*?)(?=\nCOUNT |\n-?\d+\n)', text, re.S | re.M); diff = []
    for n, (w, g) in enumerate(zip(want, blocks)):
        if w != g: diff.append(f'step {n}: {[(x, y) for x, y in zip(g, w) if x != y][0]}')
    c.test('every_step_matches_a_python_model', 'APP-BOOK', diff[:2] or ('' if len(blocks) == len(want) else f'{len(blocks)} reports, {len(want)} expected')); c.test('exported_lists_read_back_with_csv', 'APP-BOOK', [w[0] for w, g in zip(want, blocks) if [tuple(r) for r in csv.reader(io.StringIO(g[3]))][1:] != [tuple(r) for r in csv.reader(io.StringIO(w[3]))][1:]][:3]); tail = o[-(len(dates) + len(nexts) + len(checks)):]; bad = [f'{a} {b_}: {g}' for (a, b_), g in zip(dates, tail) if int(g) != (datetime.date.fromisoformat(b_) - datetime.date.fromisoformat(a)).days]; c.test('day_arithmetic_matches_datetime', 'APP-BOOK', bad[:3]); bad = []
    for (bd, now), g in zip(nexts, tail[len(dates):]):
        y0 = datetime.date.fromisoformat(now); x = datetime.date.fromisoformat(bd); w = min(q for q in ((x.replace(year=y) if not (x.month == 2 and x.day == 29) else datetime.date(y, 3, 1) - datetime.timedelta(1)) for y in (y0.year, y0.year + 1)) if q >= y0)
        if g != w.isoformat(): bad.append(f'{bd} from {now}: {g}, expected {w}')
    c.test('next_birthday_matches_datetime', 'APP-BOOK', bad[:3]); bad = []
    for (k, v, ok), g in zip(checks, tail[len(dates) + len(nexts):]):
        if ok is None:
            try: ok = v == '' or (len(v) == 10 and bool(datetime.date.fromisoformat(v)))
            except ValueError: ok = False
        tidy = v.strip() if k == 'notes' else ' '.join(v.split())
        if g.startswith('OK') != bool(ok) or (ok and g != 'OK ' + repr(tidy)): bad.append(f'{k} {v!r}: {g}')
    c.test('entries_are_checked', 'APP-BOOK', bad[:4])
# ---------------------------------------------------------------- life, and what the samples cover
def life(c):
    """The bit-parallel step against the plain rule, cell by cell, with numpy."""
    import numpy as np
    d = c.dir('life'); rnd = random.Random(3); W, H, N = 40, 24, 4 if c.quick else 12; boards = [[rnd.getrandbits(W) for _ in range(H)] for _ in range(N)] + [[0] * H, [(1 << W) - 1] * H, [1 << W - 1 | 1] * H]
    shutil.copy(f'{ROOT}/samples/life/life.py', d + '/life0.py'); write(d + '/life.py', read(d + '/life0.py') + '\ndef probe():\n    for b in [' + ', '.join('[' + ', '.join(map(str, b)) + ']' for b in boards) + ']:\n        r = b\n        for k in range(8):\n            r = next_rows(r)\n            print(r)\n            print(sum([count_bits(q) for q in r]))\n'); shutil.copy(f'{ROOT}/samples/life/life.xml', d + '/p.xml'); write(d + '/i.xml', '<input format="1"><send target="Life" message="probe"/></input>'); bad, t, s = engines(c, d + '/p.xml', d + '/i.xml', d, frames=False); out = lines_of(t); c.test('engines_agree', 'APP-LIFE', bad or [l for l in t.split('\n') if l.startswith('! ')]); b = []; it = iter(out)
    for n, x in enumerate(boards):
        g = np.array([[r >> k & 1 for k in range(W)] for r in x])
        for k in range(8):
            near = sum(np.roll(np.roll(g, dy, 0), dx, 1) for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dx or dy); g = ((near == 3) | (g == 1) & (near == 2)).astype(int); want = [int(sum(int(v) << q for q, v in enumerate(row))) for row in g]
            if next(it, '') != str(want) or next(it, '') != str(int(g.sum())): b.append(f'board {n}, generation {k + 1}')
    c.test('every_generation_matches_numpy', 'APP-LIFE', b[:3])
    # clicks and drags: the cell under every position, worked out here
    rnd = random.Random(8); ev = ''; grid = set(); cur = (20, 12); want = []
    for k in range(60 if c.quick else 250):
        X, Y = rnd.choice([(rnd.randrange(0, 600), rnd.randrange(40, 420)), (20 + 14 * rnd.randrange(40) + rnd.choice([0, 13]), 60 + 14 * rnd.randrange(24) + rnd.choice([0, 13]))]); cell = ((X - 20) // 14, (Y - 60) // 14); ok = 0 <= cell[0] < W and 0 <= cell[1] < H
        if k % 5: ev += f'<click x="{X}" y="{Y}"/>'; grid ^= {cell} if ok else set(); cur = cell if ok else cur
        else:
            X2, Y2 = X + rnd.randrange(-40, 40), Y + rnd.randrange(-40, 40); c2 = ((X2 - 20) // 14, (Y2 - 60) // 14); ok2 = 0 <= c2[0] < W and 0 <= c2[1] < H; ev += f'<mouse_down x="{X}" y="{Y}"/><mouse_move x="{X2}" y="{Y2}"/><tick/><mouse_up x="{X2}" y="{Y2}"/>'; grid ^= {cell} if ok else set(); cur = cell if ok else cur
            if ok2 and c2 != cur and (X > 0 or ok): grid |= {c2}; cur = c2
        ev += '<send target="Life" message="tell"/>'; want += [str([sum(1 << x for x, y in grid if y == q) for q in range(H)]) + f' {cur[0]} {cur[1]}']
    write(d + '/life.py', read(d + '/life0.py') + '\ndef tell():\n    print(rows, cx, cy)\n'); write(d + '/c.xml', f'<input format="1">{ev}</input>'); bad, t, s = engines(c, d + '/p.xml', d + '/c.xml', d, frames=False, gc=False); c.test('clicks_and_drags_hit_the_right_cell', 'APP-LIFE TARO-MOUSE', bad or first_diff('\n'.join(want), '\n'.join(lines_of(t))))
def corpus(c):
    """Step 5.4: at least ten samples, and together they use everything the language, the stack format and the input format offer."""
    import constructs as K
    d = c.dir('corpus'); u = K.universe(d); s = K.of_samples(); used = set().union(*s.values()); miss = sorted(set(u) - used)
    c.test('samples_use_every_construct', 'CORPUS', '' if not miss else f'{len(miss)} of {len(u)} unused: {miss[:20]}'); c.test('at_least_ten_samples', 'CORPUS', '' if len(s) >= 10 and len(u) > 450 else f'{len(s)} samples, {len(u)} constructs')
    # the list itself is alive: taking one sample away must leave something uncovered
    alone = {n for n in s if set(u) - set().union(*(v for k, v in s.items() if k != n))}; c.test('removing_a_sample_is_noticed', 'CORPUS TEST-SELF', '' if len(alone) >= 5 else sorted(alone))
    write(c.build + '/construct-coverage.txt', ''.join(f'{k:34} {" ".join(n for n in s if k in s[n])}\n' for k in sorted(u))); bad = [n for n in s if not os.path.exists(f'{ROOT}/samples/{n}/expected.txt')]; c.test('every_sample_has_an_expected_trace', 'CORPUS', bad); import suite_render; bad = [n for n in s if not any(r[1].startswith(n + '/') for r in suite_render.RUNS)]; c.test('every_sample_has_goldens', 'CORPUS GOLDEN', bad)
SUITES = {'scientific': scientific, 'calendar': calendar, 'addressbook': addressbook, 'life': life, 'corpus': corpus}

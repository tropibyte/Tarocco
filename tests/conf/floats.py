import math

def show(a: float, b: float):
    print(a + b, a - b, a * b)
    try:
        print(a / b)
        print(a // b, a % b)
    except ZeroDivisionError as e:
        print("zde", e)
    print(a < b, a <= b, a > b, a >= b, a == b, a != b)

def floor_div(a: float, b: float):
    try:
        print(a // b)
    except ZeroDivisionError as e:
        print(e)
    try:
        print(a % b)
    except ZeroDivisionError as e:
        print(e)

def power(a: float, b: float):
    try:
        print(a ** b)
    except (ZeroDivisionError, OverflowError) as e:
        print(type_of(e), e)

def type_of(e: Exception):
    if isinstance(e, ZeroDivisionError):
        return "ZeroDivisionError"
    if isinstance(e, OverflowError):
        return "OverflowError"
    return "?"

def main():
    vals = [0.0, -0.0, 1.0, -1.5, 2.5, 1e300, 1e-300, 123456.789, 0.1]
    for a in vals:
        for b in vals:
            show(a, b)
    floor_div(1.0, 0.0)
    for r in [1e22, 1e21, 1e16, 1e15, 123456789012345680.0, 0.0001, 0.00001, 5e-324, 1.7976931348623157e308, 0.1 + 0.2, 100.0, 1.0, 1e100, 2.5e-5, 9007199254740993.0]:
        print(r, -r, repr(r), str(r))
    inf = math.inf
    nan = math.nan
    print(inf, -inf, nan, inf - inf == inf - inf, inf > 1e308, nan < 1.0, nan == nan, nan != nan, not nan == nan)
    power(2.0, 0.5); power(2.0, 10.0); power(0.0, -1.0); power(10.0, 400.0); power(-8.0, 3.0); power(-2.0, -3.0); power(0.0, 0.0); power(1e308, 2.0)
    print(2 ** 0.5, 2.0 ** 3, 9.0 ** 0.5)
    for x in [0.5, 1.5, 2.5, -0.5, -1.5, 2.4999, 2.675, 1e15 + 0.5, -2.5]:
        print(round(x), int(x), abs(x))
    print(round(2.675, 2), round(1.005, 2), round(0.125, 2), round(1234.5678, 1), round(1e20, 2), round(-0.5, 0), round(2.5, 0), round(0.1, 20))
    for s in ["1.5", " -2.5e3 ", "inf", "-Infinity", "nan", "1_0.5", ".5", "5.", "1e400", "1e-400", "0x1p3", "", "abc", "1e", "e5", ".", "1__0", "+.5e-2"]:
        try:
            print(float(s))
        except ValueError as e:
            print(e)
    for f in [inf, -inf, nan]:
        try:
            print(int(f))
        except (OverflowError, ValueError) as e:
            print(e)
        try:
            print(round(f))
        except (OverflowError, ValueError) as e:
            print(e)
    print(1 + 0.5, 0.5 * 2, 7 / 2, 7 // 2.0, 7 % 2.5, -7 // 2.0, -7 % 2.5, 3 - 0.5)
    print(1 == 1.0, 1 < 1.5, 2.5 > 2, 3 >= 3.0, 1 != 1.0)
    print(min(1.5, 0.5), max([1.5, 2.5]), sum([0.1] * 10, 0.0), sum([1e16, 1.0, -1e16], 0.0), sum([1, 2], 0.5))
    print(float(3), float(True), float("7"))
    x = 1.0
    x += 1; x *= 2.5; x -= 0.25; x /= 3; x //= 0.5; x %= 2; x **= 2
    print(x)
    print(bool(0.0), bool(-0.0), bool(0.1), bool(nan))
    print(sorted([0.0, -0.0, 0.0]), sorted([-0.0, 0.0]), sorted([0.0, -0.0, 1.0, -0.0], reverse=True), max(0.0, -0.0), max(-0.0, 0.0), min([0.0, -0.0]))
    print(1e5, 1E5, 1.5e-3, 1_0.0_1, 0.1e1, 3.)

def show(a: int, b: int):
    print(a + b, a - b, a * b)
    try:
        print(a // b, a % b, a / b, divmod(a, b))
    except ZeroDivisionError as e:
        print("zde", e)

def shifts(a: int, n: int):
    try:
        print(a << n, a >> n)
    except ValueError as e:
        print(e)

def main():
    for a in [0, 1, -1, 7, -7, 13, 1000000007, -999999999]:
        for b in [1, -1, 2, -2, 3, -3, 7, 0, 100]:
            show(a, b)
    print(7 ** 0, 2 ** 62, (-3) ** 3, 0 ** 0, 10 ** 18)
    print(5 & 3, 5 | 3, 5 ^ 3, ~5, -5 & 3, -5 | 3, -5 ^ 3)
    for n in [0, 1, 5, 40]:
        shifts(3, n)
        shifts(-3, n)
    shifts(1, -1)
    print(0x1F, 0o17, 0b1011, 1_000_000, 0xdead_beef)
    print(-9223372036854775808, 9223372036854775807)
    x = 5
    x += 3; x -= 1; x *= 4; x //= 3; x %= 7; x **= 2; x <<= 2; x >>= 1; x |= 8; x &= 13; x ^= 3
    print(x)
    print(abs(-5), abs(5), +x, -x, - -x)
    print(1 < 2 < 3, 1 < 3 < 2, 3 > 2 >= 2 != 1, 1 == 1 == 1)
    big = 9007199254740993
    print(big / 1, big / 3, 9223372036854775807 / 9223372036854775806, -9223372036854775807 / 7, 1 / 9223372036854775807)
    print(9007199254740993 == 9007199254740992.0, 9007199254740993 > 9007199254740992.0, 9223372036854775807 < 9223372036854775808.0)
    print(int("42"), int("  -17 "), int("+5"), int("1_000"), int(3.99), int(-3.99), int(True), int(False))
    for s in ["", "abc", "1.5", "0x10", "1__0", "_1", "1_", "- 5", "--5"]:
        try:
            print(int(s))
        except ValueError as e:
            print(e)
    print(round(5), bool(0), bool(-1), str(-0), repr(77))
    print(min(3, 1, 2), max(3, 1, 2), min([5, 4]), max([5, 4]), sum([1, 2, 3]), sum([1, 2], 10), sum([], 3))
    print(9223372036854775807 // -1, -9223372036854775808 % -1, -9223372036854775808 // 2)

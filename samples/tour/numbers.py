import math

def demo() -> list[str]:
    n = 7
    n **= 2
    n <<= 3
    n %= 100
    f = 2.5
    f **= 2.0
    f %= 4.0
    q, r = divmod(-17, 5)
    big = 10.0 ** 20
    out = [f"integers: {n} {q} {r} {-17 // 5} {-17 % 5} {+n} {7 / 2}"]
    out.append(f"floats: {f} {big} {1e16!s} {0.1 + 0.2!r} {round(2.675, 2)} {round(2.5)} {1 / 3:.4f} {12345.678:,.1f} {0.256:.1%}")
    out.append(f"special: {math.inf} {-math.inf} {math.isnan(math.nan)} {math.isinf(big)} {math.fmod(-7.0, 3.0)} {-7.0 % 3.0} {math.trunc(-2.7)}")
    out.append(f"maths: {math.degrees(math.tau):.1f} {math.log2(1024.0)} {math.fabs(-1.5)} {math.pow(2.0, 0.5):.6f} {math.sqrt(2.0)} {math.sin(1.0):.9f}")
    out.append(f"formats: {255:x} {255:b} {255:08o} {n:+} {n:>6}| {n:<6}| {n:^6}| {1234567:_} {3.0e-7:g} {65:5d}")
    try:
        print(9223372036854775807 + n)
    except OverflowError as e:
        out.append("no silent wrapping: " + str(e))
    return out

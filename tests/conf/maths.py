import math

def near(a: float, b: float):
    if a == b:
        return True
    d = abs(a - b)
    return d <= 4e-16 * max(abs(a), abs(b)) 

def main():
    print(math.sqrt(2), math.sqrt(0), math.sqrt(1e300), math.sqrt(16))
    print(math.floor(2.7), math.floor(-2.7), math.ceil(2.1), math.ceil(-2.1), math.trunc(-2.7), math.floor(5), math.ceil(5))
    print(math.fabs(-3), math.fmod(7, 3), math.fmod(-7, 3), math.fmod(5.5, 2.25), math.pi, math.e, math.tau, math.inf, math.nan)
    print(math.isnan(math.nan), math.isnan(1), math.isinf(math.inf), math.isinf(1.0))
    print(math.sin(0), math.cos(0), math.tan(0), math.atan(0), math.exp(0), math.log(1), math.log2(8), math.log10(1000), math.asin(0), math.acos(1), math.atan2(0, 1))
    print(round(math.sin(1), 12), round(math.cos(1), 12), round(math.tan(1), 12), round(math.exp(1.5), 12), round(math.log(10), 12), round(math.log(8, 2), 12))
    print(round(math.sin(1e6), 12), round(math.cos(1e15), 12), round(math.sin(1e22), 12), round(math.atan2(1, -1), 12), round(math.asin(0.5), 12), round(math.acos(-0.5), 12))
    print(math.pow(2, 10), math.pow(2.5, 3), math.degrees(math.pi), math.radians(180))
    print(near(math.sin(0.5) ** 2 + math.cos(0.5) ** 2, 1.0), near(math.exp(math.log(7.5)), 7.5))
    bad(0); bad(1); bad(2); bad(3); bad(4); bad(5); bad(6); bad(7); bad(8)

def bad(k: int):
    try:
        if k == 0:
            print(math.sqrt(-1))
        elif k == 1:
            print(math.log(0))
        elif k == 2:
            print(math.log(-5))
        elif k == 3:
            print(math.exp(1000))
        elif k == 4:
            print(math.sin(math.inf))
        elif k == 5:
            print(math.acos(2))
        elif k == 6:
            print(math.fmod(1, 0))
        elif k == 7:
            print(math.pow(0, -1))
        else:
            print(math.floor(math.inf))
    except (ValueError, OverflowError) as e:
        print(k, e)

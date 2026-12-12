# Sun and moon: positions, phases, rise and set. After J. Meeus, "Astronomical Algorithms" (chapters 7, 12, 15, 22, 25, 47, 48, 49).
# Angles are in degrees unless a name says otherwise; jd is a Julian day in UT, jde in dynamical time.
import math
# The sun follows the VSOP87 theory (main terms), the moon the ELP-2000/82 theory (Meeus's selection). Times are good to a second or two, as tests/astro shows.

# power of time, amplitude in 1e-8, phase, frequency per thousand years
EARTH_L: list[tuple[int, int, float, float]] = [
    (0, 175347046, 0.0, 0.0), (0, 3341656, 4.6692568, 6283.07585), (0, 34894, 4.6261, 12566.1517), (0, 3497, 2.7441, 5753.3849), (0, 3418, 2.8289, 3.5231), (0, 3136, 3.6277, 77713.7715), (0, 2676, 4.4181, 7860.4194), (0, 2343, 6.1352, 3930.2097),
    (0, 1324, 0.7425, 11506.7698), (0, 1273, 2.0371, 529.691), (0, 1199, 1.1096, 1577.3435), (0, 990, 5.233, 5884.927), (0, 902, 2.045, 26.298), (0, 857, 3.508, 398.149), (0, 780, 1.179, 5223.694), (0, 753, 2.533, 5507.553),
    (0, 505, 4.583, 18849.228), (0, 492, 4.205, 775.523), (0, 357, 2.92, 0.067), (0, 317, 5.849, 11790.629), (0, 284, 1.899, 796.298), (0, 271, 0.315, 10977.079), (0, 243, 0.345, 5486.778), (0, 206, 4.806, 2544.314),
    (0, 205, 1.869, 5573.143), (0, 202, 2.458, 6069.777), (0, 156, 0.833, 213.299), (0, 132, 3.411, 2942.463), (0, 126, 1.083, 20.775), (0, 115, 0.645, 0.98), (0, 103, 0.636, 4694.003), (0, 102, 0.976, 15720.839),
    (0, 102, 4.267, 7.114), (0, 99, 6.21, 2146.17), (0, 98, 0.68, 155.42), (0, 86, 5.98, 161000.69), (0, 85, 1.3, 6275.96), (0, 85, 3.67, 71430.7), (0, 80, 1.81, 17260.15), (0, 79, 3.04, 12036.46),
    (0, 75, 1.76, 5088.63), (0, 74, 3.5, 3154.69), (0, 74, 4.68, 801.82), (0, 70, 0.83, 9437.76), (0, 62, 3.98, 8827.39), (0, 61, 1.82, 7084.9), (0, 57, 2.78, 6286.6), (0, 56, 4.39, 14143.5),
    (0, 56, 3.47, 6279.55), (0, 52, 0.19, 12139.55), (0, 52, 1.33, 1748.02), (0, 51, 0.28, 5856.48), (0, 49, 0.49, 1194.45), (1, 628331966747, 0.0, 0.0), (1, 206059, 2.678235, 6283.07585), (1, 4303, 2.6351, 12566.1517),
    (1, 425, 1.59, 3.523), (1, 119, 5.769, 26.298), (1, 109, 2.966, 1577.344), (1, 93, 2.59, 18849.23), (1, 72, 1.14, 529.69), (1, 68, 1.87, 398.15), (1, 67, 4.41, 5507.55), (1, 59, 2.89, 5223.69),
    (1, 56, 2.17, 155.42), (1, 45, 0.4, 796.3), (1, 36, 0.47, 775.52), (1, 29, 2.65, 7.11), (1, 21, 5.34, 0.98), (1, 19, 1.85, 5486.78), (1, 19, 4.97, 213.3), (1, 17, 2.99, 6275.96),
    (1, 16, 0.03, 2544.31), (1, 16, 1.43, 2146.17), (1, 15, 1.21, 10977.08), (1, 12, 2.83, 1748.02), (1, 12, 3.26, 5088.63), (1, 12, 5.27, 1194.45), (1, 12, 2.08, 4694.0), (1, 11, 0.77, 553.57),
    (1, 10, 1.3, 6286.6), (1, 10, 4.24, 1349.87), (2, 52919, 0.0, 0.0), (2, 8720, 1.0721, 6283.0758), (2, 309, 0.867, 12566.152), (2, 27, 0.05, 3.52), (2, 16, 5.19, 26.3), (2, 16, 3.68, 155.42),
    (2, 10, 0.76, 18849.23), (2, 9, 2.06, 77713.77), (3, 289, 5.844, 6283.076), (3, 35, 0.0, 0.0), (3, 17, 5.49, 12566.15), (0, 41, 5.37, 8429.24), (0, 41, 2.4, 19651.05), (0, 39, 6.17, 10447.39), (0, 37, 6.04, 10213.29), (0, 37, 2.57, 1059.38), (0, 36, 1.71, 2352.87), (0, 36, 1.78, 6812.77), (0, 33, 0.59, 17789.85), (0, 30, 0.44, 83996.85), (0, 30, 2.74, 1349.87), (0, 25, 3.16, 4690.48)]
EARTH_B: list[tuple[int, int, float, float]] = [
    (0, 280, 3.199, 84334.662), (0, 102, 5.422, 5507.553), (0, 80, 3.88, 5223.69), (0, 44, 3.7, 2352.87), (0, 32, 4.0, 1577.34)]
EARTH_R: list[tuple[int, int, float, float]] = [
    (0, 100013989, 0.0, 0.0), (0, 1670700, 3.0984635, 6283.07585), (0, 13956, 3.05525, 12566.1517), (0, 3084, 5.1985, 77713.7715), (0, 1628, 1.1739, 5753.3849), (0, 1576, 2.8469, 7860.4194), (0, 925, 5.453, 11506.77), (0, 542, 4.564, 3930.21),
    (0, 472, 3.661, 5884.927), (0, 346, 0.964, 5507.553), (0, 329, 5.9, 5223.694), (0, 307, 0.299, 5573.143), (0, 243, 4.273, 11790.629), (0, 212, 5.847, 1577.344), (0, 186, 5.022, 10977.079), (0, 175, 3.012, 18849.228),
    (0, 110, 5.055, 5486.778), (0, 98, 0.89, 6069.78), (1, 103019, 1.10749, 6283.07585), (1, 1721, 1.0644, 12566.1517), (1, 702, 3.142, 0.0), (2, 4359, 5.7846, 6283.0758), (2, 124, 5.579, 12566.152)]
MOON_L: list[tuple[int, int, int, int, int, int]] = [
    (0, 0, 1, 0, 6288774, -20905355), (2, 0, -1, 0, 1274027, -3699111), (2, 0, 0, 0, 658314, -2955968), (0, 0, 2, 0, 213618, -569925), (0, 1, 0, 0, -185116, 48888), (0, 0, 0, 2, -114332, -3149), (2, 0, -2, 0, 58793, 246158), (2, -1, -1, 0, 57066, -152138), (2, 0, 1, 0, 53322, -170733), (2, -1, 0, 0, 45758, -204586), (0, 1, -1, 0, -40923, -129620), (1, 0, 0, 0, -34720, 108743), (0, 1, 1, 0, -30383, 104755), (2, 0, 0, -2, 15327, 10321), (0, 0, 1, 2, -12528, 0), (0, 0, 1, -2, 10980, 79661), (4, 0, -1, 0, 10675, -34782), (0, 0, 3, 0, 10034, -23210), (4, 0, -2, 0, 8548, -21636), (2, 1, -1, 0, -7888, 24208),
    (2, 1, 0, 0, -6766, 30824), (1, 0, -1, 0, -5163, -8379), (1, 1, 0, 0, 4987, -16675), (2, -1, 1, 0, 4036, -12831), (2, 0, 2, 0, 3994, -10445), (4, 0, 0, 0, 3861, -11650), (2, 0, -3, 0, 3665, 14403), (0, 1, -2, 0, -2689, -7003), (2, 0, -1, 2, -2602, 0), (2, -1, -2, 0, 2390, 10056), (1, 0, 1, 0, -2348, 6322), (2, -2, 0, 0, 2236, -9884), (0, 1, 2, 0, -2120, 5751), (0, 2, 0, 0, -2069, 0), (2, -2, -1, 0, 2048, -4950), (2, 0, 1, -2, -1773, 4130), (2, 0, 0, 2, -1595, 0), (4, -1, -1, 0, 1215, -3958), (0, 0, 2, 2, -1110, 0), (3, 0, -1, 0, -892, 3258),
    (2, 1, 1, 0, -810, 2616), (4, -1, -2, 0, 759, -1897), (0, 2, -1, 0, -713, -2117), (2, 2, -1, 0, -700, 2354), (2, 1, -2, 0, 691, 0), (2, -1, 0, -2, 596, 0), (4, 0, 1, 0, 549, -1423), (0, 0, 4, 0, 537, -1117), (4, -1, 0, 0, 520, -1571), (1, 0, -2, 0, -487, -1739), (2, 1, 0, -2, -399, 0), (0, 0, 2, -2, -381, -4421), (1, 1, 1, 0, 351, 0), (3, 0, -2, 0, -340, 0), (4, 0, -3, 0, 330, 0), (2, -1, 2, 0, 327, 0), (0, 2, 1, 0, -323, 1165), (1, 1, -1, 0, 299, 0), (2, 0, 3, 0, 294, 0), (2, 0, -1, -2, 0, 8752)]
MOON_B: list[tuple[int, int, int, int, int]] = [
    (0, 0, 0, 1, 5128122), (0, 0, 1, 1, 280602), (0, 0, 1, -1, 277693), (2, 0, 0, -1, 173237), (2, 0, -1, 1, 55413), (2, 0, -1, -1, 46271), (2, 0, 0, 1, 32573), (0, 0, 2, 1, 17198), (2, 0, 1, -1, 9266), (0, 0, 2, -1, 8822), (2, -1, 0, -1, 8216), (2, 0, -2, -1, 4324), (2, 0, 1, 1, 4200), (2, 1, 0, -1, -3359), (2, -1, -1, 1, 2463), (2, -1, 0, 1, 2211), (2, -1, -1, -1, 2065), (0, 1, -1, -1, -1870), (4, 0, -1, -1, 1828), (0, 1, 0, 1, -1794),
    (0, 0, 0, 3, -1749), (0, 1, -1, 1, -1565), (1, 0, 0, 1, -1491), (0, 1, 1, 1, -1475), (0, 1, 1, -1, -1410), (0, 1, 0, -1, -1344), (1, 0, 0, -1, -1335), (0, 0, 3, 1, 1107), (4, 0, 0, -1, 1021), (4, 0, -1, 1, 833), (0, 0, 1, -3, 777), (4, 0, -2, 1, 671), (2, 0, 0, -3, 607), (2, 0, 2, -1, 596), (2, -1, 1, -1, 491), (2, 0, -2, 1, -451), (0, 0, 3, -1, 439), (2, 0, 2, 1, 422), (2, 0, -3, -1, 421), (2, 1, -1, 1, -366),
    (2, 1, 0, 1, -351), (4, 0, 0, 1, 331), (2, -1, 1, 1, 315), (2, -2, 0, -1, 302), (0, 0, 1, 3, -283), (2, 1, 1, -1, -229), (1, 1, 0, -1, 223), (1, 1, 0, 1, 223), (0, 1, -2, -1, -220), (2, 1, -1, -1, -220), (1, 0, 1, 1, -185), (2, -1, -2, -1, 181), (0, 1, 2, 1, -177), (4, 0, -2, -1, 176), (4, -1, -1, -1, 166), (1, 0, 1, -1, -164), (4, 0, 1, -1, 132), (1, 0, -1, -1, -119), (4, -1, 0, -1, 115), (2, -2, 0, 1, 107)]

class Place:
    """Where the Earth stands still for us: apparent ecliptic position of a body, and what follows from it."""
    def __init__(self, lon: float, lat: float, dist: float, eps: float):
        self.lon = lon
        self.lat = lat
        self.dist = dist
        l = _rad(lon)
        b = _rad(lat)
        e = _rad(eps)
        self.ra = _mod360(_deg(math.atan2(math.sin(l) * math.cos(e) - math.tan(b) * math.sin(e), math.cos(l))))
        self.dec = _deg(math.asin(math.sin(b) * math.cos(e) + math.cos(b) * math.sin(e) * math.sin(l)))

class RiseSet:
    """Risings and settings of one day as Julian days (UT), rounded to the nearest minute as almanacs do. Near the poles there can be two in a day."""
    def __init__(self, up_at_start: bool):
        self.up_at_start = up_at_start
        self.rises: list[float] = []
        self.sets: list[float] = []

def _rad(d: float) -> float:
    return d * math.pi / 180.0

def _deg(r: float) -> float:
    return r * 180.0 / math.pi

def _mod360(d: float) -> float:
    return d % 360.0

def _sind(d: float) -> float:
    return math.sin(_rad(d % 360.0))

def _cosd(d: float) -> float:
    return math.cos(_rad(d % 360.0))

def julian_day(y: int, m: int, d: float) -> float:
    if m <= 2:
        y -= 1
        m += 12
    a = y // 100
    b = 2 - a + a // 4
    return math.floor(365.25 * (y + 4716)) + math.floor(30.6001 * (m + 1)) + d + b - 1524.5

# Dynamical time minus universal time in seconds, as observed, on 1 January of every fifth year from 1900, and of every year from 2015.
DT_FIVE = [-2.8, 3.9, 10.5, 17.2, 21.2, 23.6, 24.0, 23.9, 24.3, 26.8, 29.1, 31.1, 33.2, 35.7, 40.2, 45.5, 50.5, 54.3, 56.9, 60.8, 63.8, 64.7, 66.1, 67.6]
DT_YEAR = [67.64, 68.10, 68.59, 68.97, 69.22, 69.36, 69.36, 69.29, 69.20, 69.18, 69.14, 69.11]

def delta_t_days(y: float) -> float:
    """Nobody can know it for years to come: the earth's turning is not that regular. 1 second changes a moon time by 0.04 seconds."""
    if y < 1900.0 or y >= 2150.0:
        s = -20.0 + 32.0 * ((y - 1820.0) / 100.0) ** 2
    elif y < 2015.0:
        k = int((y - 1900.0) / 5.0)
        f = (y - 1900.0) / 5.0 - k
        s = DT_FIVE[k] * (1.0 - f) + (DT_FIVE[k + 1] if k < 23 else 67.64) * f
    elif y < 2026.0:
        k = int(y - 2015.0)
        f = y - 2015.0 - k
        s = DT_YEAR[k] * (1.0 - f) + DT_YEAR[k + 1] * f
    else:
        t = y - 2026.0
        s = 69.11 + 0.1 * t + 0.009 * t * t
    return s / 86400.0

def _jde(jd: float) -> float:
    return jd + delta_t_days(2000.0 + (jd - 2451545.0) / 365.25)

def _nutation(t: float) -> tuple[float, float]:
    om = 125.04452 - 1934.136261 * t
    l = 280.4665 + 36000.7698 * t
    m = 218.3165 + 481267.8813 * t
    dpsi = -17.20 * _sind(om) - 1.32 * _sind(2.0 * l) - 0.23 * _sind(2.0 * m) + 0.21 * _sind(2.0 * om)
    deps = 9.20 * _cosd(om) + 0.57 * _cosd(2.0 * l) + 0.10 * _cosd(2.0 * m) - 0.09 * _cosd(2.0 * om)
    return dpsi / 3600.0, deps / 3600.0

def _obliquity(t: float) -> float:
    return 23.4392911 - (46.8150 * t + 0.00059 * t * t - 0.001813 * t * t * t) / 3600.0

def _series(rows: list[tuple[int, int, float, float]], t: float) -> float:
    s = 0.0
    for power, amount, phase, speed in rows:
        v = amount * math.cos((phase + speed * t) % math.tau)
        s += v if power == 0 else v * t ** power
    return s / 100000000.0

def sun_geometric(jde: float) -> tuple[float, float, float]:
    """Longitude, latitude and distance (astronomical units), mean equinox of date."""
    t = (jde - 2451545.0) / 365250.0
    return _mod360(_deg(_series(EARTH_L, t)) + 180.0 - 0.09033 / 3600.0), -_deg(_series(EARTH_B, t)), _series(EARTH_R, t)

def sun_place(jde: float) -> Place:
    t = (jde - 2451545.0) / 36525.0
    lon, lat, r = sun_geometric(jde)
    dpsi, deps = _nutation(t)
    return Place(_mod360(lon + dpsi - 20.4898 / 3600.0 / r), lat, r * 149597870.7, _obliquity(t) + deps)

def moon_geometric(jde: float) -> tuple[float, float, float]:
    t = (jde - 2451545.0) / 36525.0
    lp = 218.3164477 + 481267.88123421 * t - 0.0015786 * t * t + t * t * t / 538841.0 - t ** 4 / 65194000.0
    d = 297.8501921 + 445267.1114034 * t - 0.0018819 * t * t + t * t * t / 545868.0 - t ** 4 / 113065000.0
    m = 357.5291092 + 35999.0502909 * t - 0.0001536 * t * t + t * t * t / 24490000.0
    mp = 134.9633964 + 477198.8675055 * t + 0.0087414 * t * t + t * t * t / 69699.0 - t ** 4 / 14712000.0
    f = 93.2720950 + 483202.0175233 * t - 0.0036539 * t * t - t * t * t / 3526000.0 + t ** 4 / 863310000.0
    a1 = 119.75 + 131.849 * t
    a2 = 53.09 + 479264.290 * t
    a3 = 313.45 + 481266.484 * t
    e = 1.0 - 0.002516 * t - 0.0000074 * t * t
    sl = 0.0
    sr = 0.0
    for cd, cm, cmp_, cf, kl, kr in MOON_L:
        arg = cd * d + cm * m + cmp_ * mp + cf * f
        w = 1.0 if cm == 0 else e if abs(cm) == 1 else e * e
        sl += kl * w * _sind(arg)
        sr += kr * w * _cosd(arg)
    sb = 0.0
    for cd, cm, cmp_, cf, kb in MOON_B:
        w = 1.0 if cm == 0 else e if abs(cm) == 1 else e * e
        sb += kb * w * _sind(cd * d + cm * m + cmp_ * mp + cf * f)
    sl += 3958.0 * _sind(a1) + 1962.0 * _sind(lp - f) + 318.0 * _sind(a2)
    sb += -2235.0 * _sind(lp) + 382.0 * _sind(a3) + 175.0 * _sind(a1 - f) + 175.0 * _sind(a1 + f) + 127.0 * _sind(lp - mp) - 115.0 * _sind(lp + mp)
    return _mod360(lp + sl / 1000000.0), sb / 1000000.0, 385000.56 + sr / 1000.0

def moon_place(jde: float) -> Place:
    t = (jde - 2451545.0) / 36525.0
    lon, lat, dist = moon_geometric(jde)
    dpsi, deps = _nutation(t)
    return Place(_mod360(lon + dpsi), lat, dist, _obliquity(t) + deps)

def sidereal(jd: float) -> float:
    """Apparent sidereal time at Greenwich, in degrees."""
    t = (jd - 2451545.0) / 36525.0
    th = 280.46061837 + 360.98564736629 * (jd - 2451545.0) + 0.000387933 * t * t - t * t * t / 38710000.0
    dpsi, deps = _nutation(t)
    return _mod360(th + dpsi * _cosd(_obliquity(t) + deps))

def _above(jd: float, lat: float, lon: float, moon: bool) -> float:
    """Height above the horizon at which the body counts as up: positive when up. The upper edge touches the horizon; the air lifts it by 34 minutes of arc."""
    p = moon_place(_jde(jd)) if moon else sun_place(_jde(jd))
    h = sidereal(jd) + lon - p.ra
    alt = _deg(math.asin(_sind(lat) * _sind(p.dec) + _cosd(lat) * _cosd(p.dec) * _cosd(h)))
    if moon:
        return alt - (0.7275 * _deg(math.asin(6378.14 / p.dist)) - 34.0 / 60.0)
    return alt + 50.0 / 60.0

def _crossing(lo: float, hi: float, lat: float, lon: float, moon: bool) -> float:
    """The moment between lo and hi when the body crosses its horizon, to a few hundredths of a second."""
    up = _above(lo, lat, lon, moon) > 0.0
    for _ in range(17):
        mid = (lo + hi) / 2.0
        if (_above(mid, lat, lon, moon) > 0.0) == up:
            lo = mid
        else:
            hi = mid
    return (lo + hi) / 2.0

def crossings(jd0: float, days: float, lat: float, lon: float, moon: bool) -> list[tuple[float, bool]]:
    """All risings (True) and settings (False) from jd0 on, in order."""
    out: list[tuple[float, bool]] = []
    n = round(days * 48.0)
    step = days / n
    a = _above(jd0, lat, lon, moon)
    b = a
    for k in range(n):
        c = _above(jd0 + (k + 1) * step, lat, lon, moon)
        lo = jd0 + k * step
        if (b > 0.0) != (c > 0.0):
            out.append((_crossing(lo, lo + step, lat, lon, moon), c > 0.0))
        elif k > 0 and (a > 0.0) == (b > 0.0) and abs(b) <= abs(a) and abs(b) <= abs(c) and a + c - 2.0 * b != 0.0:
            top = lo + 0.5 * step * (a - c) / (a + c - 2.0 * b)       # a shallow dip or hump may cross twice between two steps
            if (_above(top, lat, lon, moon) > 0.0) != (b > 0.0):
                out.append((_crossing(lo - step, top, lat, lon, moon), b <= 0.0))
                out.append((_crossing(top, lo + step, lat, lon, moon), b > 0.0))
        a = b
        b = c
    return out

def to_minute(jd: float) -> float:
    return math.floor(jd * 1440.0 + 0.5) / 1440.0

def rise_set(jd0: float, jd1: float, lat: float, lon: float, moon: bool) -> RiseSet:
    """What an almanac prints for the local day from jd0 to jd1: every time that rounds to a minute of that day."""
    tiny = 0.1 / 1440.0
    r = RiseSet(_above(jd0, lat, lon, moon) > 0.0)
    for when, up in crossings(jd0 - 1.0 / 48.0, jd1 - jd0 + 2.0 / 48.0, lat, lon, moon):
        t = to_minute(when)
        if jd0 - tiny < t < jd1 - tiny:
            (r.rises if up else r.sets).append(t)
    return r

def moon_age(jd: float) -> float:
    """Elongation of the moon from the sun along the ecliptic: 0 new, 90 first quarter, 180 full, 270 last quarter."""
    je = _jde(jd)
    return _mod360(moon_place(je).lon - sun_place(je).lon)

def illuminated(jd: float) -> float:
    """Fraction of the moon's disc that is lit, 0 to 1."""
    je = _jde(jd)
    m = moon_place(je)
    s = sun_place(je)
    psi = math.acos(math.cos(_rad(m.lat)) * _cosd(m.lon - s.lon))
    i = math.atan2(s.dist * math.sin(psi), m.dist - s.dist * math.cos(psi))
    return (1.0 + math.cos(i)) / 2.0

def phase_name(age: float) -> str:
    names = ["New moon", "Waxing crescent", "First quarter", "Waxing gibbous", "Full moon", "Waning gibbous", "Last quarter", "Waning crescent"]
    near = [0.0, 90.0, 180.0, 270.0, 360.0]
    for k, n in enumerate(near):
        if abs(age - n) < 6.1:
            return names[k % 4 * 2]
    return names[int(age / 90.0) * 2 + 1]

def next_phase(jd: float, wanted: float) -> float:
    """First moment after jd (UT) when the elongation equals wanted (0, 90, 180 or 270)."""
    t = jd
    gap = _mod360(wanted - moon_age(t))
    t += gap / 360.0 * 29.530588853
    for _ in range(12):
        d = _mod360(wanted - moon_age(t) + 180.0) - 180.0
        t += d / 360.0 * 29.530588853
        if abs(d) < 0.000001:
            break
    if t <= jd:
        return next_phase(jd + 20.0, wanted)
    return t

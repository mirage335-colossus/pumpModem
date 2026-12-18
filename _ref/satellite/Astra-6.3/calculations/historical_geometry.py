"""Historical element comparison. No RF or orbit truth. See ../historical-replay.md.

Run with Python 3 and sgp4 2.25. All input records below are published
numerical data attributed in that chapter. Units are km, s, Hz and degrees.
"""
from datetime import datetime, timedelta, timezone
from math import asin, cos, degrees, hypot, radians, sin, sqrt
from statistics import mean
from sgp4.api import Satrec, WGS72, jday
from sgp4.propagation import gstime

C = 299792.458
U, D = 145965000, 435640000
DAY = 86400
# Paul Stoetzer quoting Blinov, and Joseph Fitzgerald, AMSAT-BB, 2020-04-30.
RS1 = """1 44909U 19096E   20120.96346743 +.00000010 +00000-0 +00000-0 0  9999
2 44909 082.5239 027.5343 0217449 340.2089 019.0669 12.79706663015985"""
RS2 = """1 44909U 19096E   20121.19801016  .00000010  00000-0  00000+0 0  9993
2 44909  82.5240  27.3787 0217431 339.6534  19.6000 12.79706684 16018"""
# D. Estévez, WSJT-X and linear satellites part II, 2017-10-22.
LS1 = """1 42725U 98067ME  17183.50952476 +.00011042 +00000-0 +16628-3 0  9992
2 42725 051.6406 321.6862 0006959 008.0741 352.0361 15.55338480005862"""
LS2 = """1 42725U 98067ME  17189.87025697 +.00007644 +00000-0 +11689-3 0  9999
2 42725 051.6407 289.9183 0007265 030.1333 330.0075 15.55443398006852"""
# D. Estévez, First FT8 test through FO-29, 2017-11-04.
FO = """1 24278U 96046B   17296.90226955 -.00000046 +00000-0 -99197-5 0  9993
2 24278 098.5410 162.9058 0350559 003.9820 356.3983 13.53079989046036"""


def load(tle):
    a, b = tle.splitlines()
    for line in (a, b):
        assert len(line) == 69
        assert sum(int(x) if x.isdigit() else int(x == "-")
                   for x in line[:68]) % 10 == int(line[68])
    assert a[2:7] == b[2:7]
    return Satrec.twoline2rv(a, b, WGS72)


def dot(a, b):
    return sum(x*y for x, y in zip(a, b))


def sub(a, b):
    return tuple(x-y for x, y in zip(a, b))


def site(lat, lon, height=0.0):
    """WGS84, height in km above ellipsoid."""
    p = radians(lat)
    f = 1 / 298.257223563
    e2 = f*(2-f)
    n = 6378.137/sqrt(1-e2*sin(p)**2)
    return p, radians(lon), (n+height)*cos(p), (n*(1-e2)+height)*sin(p)


def ground(station, jd):
    p, lon, r, z = station
    a = lon + gstime(jd)  # UT1 approximated by UTC. No polar motion.
    x, y = r*cos(a), r*sin(a)
    w = 7.2921151467e-5
    return (x, y, z), (-w*y, w*x, 0), (cos(p)*cos(a), cos(p)*sin(a), sin(p))


class Arc:
    def __init__(self, date, tle):
        self.t0 = datetime.fromisoformat(date).replace(tzinfo=timezone.utc)
        self.day, self.fr = jday(*self.t0.timetuple()[:6])
        self.sat = load(tle)

    def state(self, t):
        code, r, v = self.sat.sgp4(self.day, self.fr+t/DAY)
        assert code == 0
        return r, v

    def look(self, station, t):
        r, v = self.state(t)
        q, w, vertical = ground(station, self.day+(self.fr+t/DAY))
        d = sub(r, q)
        length = hypot(*d)
        elevation = degrees(asin(dot(d, vertical)/length))
        return elevation, length, dot(d, sub(v, w))/length

    def d(self, station, t, f=D):
        return -self.look(station, t)[2]*f/C

    def path(self, a, b, t):
        return self.d(b, t)-self.d(a, t, U)

    def utc(self, t):
        return (self.t0+timedelta(seconds=t)).strftime("%m-%d %H:%M:%S")

    def retarded(self, a, b, t):
        """Hold reception time fixed. Euclidean delay, coordinate-time frequencies."""
        br, bv, _ = ground(b, self.day+(self.fr+t/DAY))
        ts = t
        for _ in range(4):
            sr, sv = self.state(ts)
            ts = t - hypot(*sub(br, sr))/C
        ta = ts
        for _ in range(4):
            ar, av, _ = ground(a, self.day+(self.fr+ta/DAY))
            ta = ts - hypot(*sub(sr, ar))/C

        def factor(r1, v1, r2, v2):
            d = sub(r2, r1)
            k = hypot(*d)*C
            return (k-dot(d, v2))/(k-dot(d, v1))

        qu = factor(ar, av, sr, sv)
        qd = factor(sr, sv, br, bv)
        return (D-U*(qu-1))*qd-D, (t-ta)*1000, (qu*qd-1)*1e6


def root(fn, lo, hi):
    sign = fn(lo)
    assert sign*fn(hi) <= 0
    for _ in range(40):
        mid = (lo+hi)/2
        if fn(mid)*sign > 0:
            lo = mid
        else:
            hi = mid
    return (lo+hi)/2


def windows(arc, a, b, start, stop, mask, stride=10):
    """Bracket transitions on a coarse lattice, then bisect."""
    def margin(t):
        return min(arc.look(st, t)[0] for st in (a, b))-mask
    begin = start if margin(start) >= 0 else None
    for t in range(start+stride, stop+1, stride):
        if (margin(t) >= 0) != (begin is not None):
            boundary = root(margin, t-stride, t)
            if begin is None:
                begin = boundary
            else:
                yield begin, boundary
                begin = None
    if begin is not None:
        yield begin, stop


def rate(fn, t):
    return (fn(t+0.5)-fn(t-0.5))


def peak(xs):
    return max(abs(x) for x in xs)


def rms(xs):
    return sqrt(mean(x*x for x in xs))


def check_controls():
    # FO-29. Compare approximate elevation and Doppler rate with the field report.
    arc = Arc("2017-10-23T20:26:00", FO)
    p = site(40.5962, -3.6963, 0.7)
    t = range(991)
    el = max(arc.look(p, i)[0] for i in t)
    beacon = peak(rate(lambda x: arc.d(p, x, 435795000), i) for i in t)
    echo = peak(rate(lambda x: arc.d(p, x, 435810000-145990000), i) for i in t)
    print(f"FO-29 max elevation {el:.2f} deg, |rate| beacon {beacon:.2f}, echo {echo:.2f} Hz/s")
    assert 38 < el < 42 and beacon > 35 and echo > 20
    # LilacSat-1. A geometry example only, no linear transponder assumed.
    old, new = [Arc("2017-07-09T03:12:00", q) for q in (LS1, LS2)]
    madrid = site(40.6007, -3.7080, 0.7)
    offset = lambda arc, p: root(lambda t: arc.d(p, t), -500, 500)
    delta = offset(old, madrid)-offset(new, madrid)
    print(f"LilacSat-1 Madrid zero range-rate crossing time old minus new {delta:+.4f} s")
    assert abs(abs(delta)-7.38) < 0.15
    print("436.5 MHz | geometry peak, stand-alone shift, max unshifted, max shifted by Madrid, max shifted locally (Hz except s)")
    for name, p in (("Madrid", madrid), ("east", site(40.6, 1.3)), ("north", site(45.6, -3.7))):
        times = [t for t in range(-450, 451) if new.look(p, t)[0] >= 10]
        dt = offset(old, p)-offset(new, p)
        def discrepancy(shift):
            return peak(new.d(p, i, 436500000)-old.d(p, i+shift, 436500000) for i in times)
        print(f"{name:8} {max(new.look(p,i)[0] for i in times):6.2f} deg {dt:+8.4f} s"
              f" {discrepancy(0):8.2f} {discrepancy(delta):8.2f} {discrepancy(dt):8.2f}")


    print("Madrid later passes. Same two sets, both aging. UTC, max elevation, local shift s, peak difference Hz raw / frozen shift / new local shift")
    for start,end in windows(new,madrid,madrid,600,2*DAY,10):
        if new.d(madrid,start)*new.d(madrid,end) >= 0:
            continue
        ta = root(lambda t: old.d(madrid,t),start-90,end+90)
        tb = root(lambda t: new.d(madrid,t),start,end)
        delta_now = ta-tb
        times = range(int(start)+1,int(end)+1)
        def later_peak(shift):
            return peak(new.d(madrid,t,436500000)-old.d(madrid,t+shift,436500000) for t in times)
        print(f"{new.utc(start)} {max(new.look(madrid,t)[0] for t in times):5.1f}"
              f" {delta_now:+8.4f} {later_peak(0):8.2f} {later_peak(delta):8.2f} {later_peak(delta_now):8.2f}")


def rs_replay():
    early, late = [Arc("2020-04-30T17:00:00", q) for q in (RS1, RS2)]
    a, b = site(40, -90), site(40, -78)
    sep = (late.sat.jdsatepoch-early.sat.jdsatepoch +
           late.sat.jdsatepochF-early.sat.jdsatepochF)*24
    print(f"RS-44 epochs separated by {sep:.6f} h. Grid A 40N 90W, B 40N 78W.")
    print("Geometric deadline ceilings. 72 h of integer request seconds, 20 s uninterrupted reservation.")
    print("Mask, count during 72 h*, minutes*, maximum wait (h), % complete by 60 s / 15 min / 1 h / 6 h / 12 h")
    for mask in (0, 10, 25, 45):
        # Extend 36 h to avoid censoring deadlines near the end.
        stop = 3*DAY
        w = list(windows(late, a, b, 0, stop+36*3600, mask))
        w5 = list(windows(late, a, b, 0, stop+36*3600, mask, 5))
        assert len(w) == len(w5) and all(abs(x-y) < 0.001 for u,v in zip(w,w5) for x,y in zip(u,v))
        durations = [min(end, stop)-start for start, end in w if start < stop]
        waits = []
        pos = 0
        for t in range(stop):
            while pos < len(w) and max(t, w[pos][0])+20 > w[pos][1]:
                pos += 1
            assert pos < len(w)
            waits.append(max(0, w[pos][0]-t))
        percentages = [100*sum(x+20 <= limit for x in waits)/stop for limit in (60,900,3600,21600,43200)]
        print(f"{mask:2} {len(durations):3} {sum(durations)/60:7.2f} {max(waits)/3600:7.3f}",
              " ".join(f"{p:6.2f}" for p in percentages))
    print("*clipped to the three-day interval, partial windows included")
    print("10 deg windows. UTC start, duration s, A/B max deg, path peak Hz, |rate| Hz/s, old/new peak and RMS Hz")
    arcs = list(windows(late,a,b,0,3*DAY,10))
    rows = []
    for start, end in arcs:
        times = range(int(start)+1, int(end)+1)
        if not times:
            continue
        elev = [max(late.look(p,t)[0] for t in times) for p in (a,b)]
        path = lambda t: late.path(a,b,t)
        errors = [path(t)-early.path(a,b,t) for t in times]
        slew = peak(rate(path,t) for t in times)
        rows.append((slew,start,end))
        print(f"{late.utc(start)} {end-start:7.2f} {elev[0]:5.1f}/{elev[1]:4.1f}"
              f" {peak(path(t) for t in times):8.1f} {slew:6.2f} {peak(errors):7.3f} {rms(errors):7.3f}")
    _, start, end = max(rows)
    times = range(int(start)+1, int(end)+1)
    print("Largest-slew window. UTC, elevation A/B, one-leg shifts U/D, through path, self A, light-time model minus simultaneous Hz, propagation ms, envelope speed ppm")
    for t in range(times.start, times.stop, 100):
        ret, ms, ppm = late.retarded(a,b,t)
        print(f"{late.utc(t)} {late.look(a,t)[0]:5.1f}/{late.look(b,t)[0]:4.1f}"
              f" {late.d(a,t,U):8.1f} {late.d(b,t):8.1f} {late.path(a,b,t):8.1f}"
              f" {late.path(a,a,t):8.1f} {ret-late.path(a,b,t):+7.3f} {ms:6.2f} {ppm:+6.2f}")
    print("Worst absolute frequency discrepancy on this window, Hz. Common sample-time bias applied to both predictions.")
    for bias in (0.01, 0.1, 1.0):
        print(f"{bias:g} s {peak(late.path(a,b,t+bias)-late.path(a,b,t) for t in times):.3f}")
    print("Max absolute received-path error using own echo instead of remote geometry, Hz",
          f"{peak(late.path(a,a,t)-late.path(a,b,t) for t in times):.2f}")
    print("Max abs retarded vs simultaneous path difference, Hz",
          f"{peak(late.retarded(a,b,t)[0]-late.path(a,b,t) for t in times):.3f}")
    print("Peak required one-leg frequency excursion over sliding intervals (Hz), integer-second starts")
    for duration in (0.16, 5.12, 15.36, 60.0):
        top = []
        for p,f in ((a,U),(b,D)):
            top.append(peak(late.d(p,t+duration,f)-late.d(p,t,f) for t in times if t+duration <= end))
        print(f"{duration:5.2f} s U {top[0]:7.2f} D {top[1]:7.2f}")
    # Independent numerical derivative of range. SGP4 velocity is approximate.
    for st in (a,b):
        assert peak(rate(lambda x: late.look(st,x)[1],t)-late.look(st,t)[2] for t in times) < 0.001
    print("Controls passed: line checksums, FO-29 rates/elevation, LilacSat-1 timing, grid refinement, range derivatives.")


if __name__ == "__main__":
    print("Theoretical geometry on published elements. No tracking truth, RF or decoder data.")
    check_controls()
    rs_replay()

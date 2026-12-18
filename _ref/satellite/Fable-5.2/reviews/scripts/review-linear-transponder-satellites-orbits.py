#!/usr/bin/env python3
"""Orbit, lifetime, footprint, pass and Doppler statistics for the
linear-transponder satellite inventory (review-linear-transponder-satellites.md).

Standard library only.  Run as:  python3 -I review-linear-transponder-satellites-orbits.py

Inputs: mean elements (CelesTrak GP data, fetched 2026-12-17, embedded below).
Method: Kepler orbit with secular J2 drift of node and perigee, spherical
rotating Earth of radius 6378.137 km.  This is a statistics model, not a
tracking model: do not use it to predict a particular pass.
"""
import math

MU = 398600.4418          # km^3/s^2
RE = 6378.137             # km
J2 = 1.08262668e-3
WE = 7.2921150e-5         # rad/s
C = 299792.458            # km/s

# name, NORAD, epoch, n [rev/day], e, i [deg], RAAN, argp, M, ndot/2 [rev/day^2], BSTAR
ELEMENTS = [
    ('AO-7', 7530, '2026-12-17T13:00:00', 12.53701050, 0.0012396, 101.9849, 6.6584, 140.7981, 27.3286, -4.000e-07, 3.87550e-05),
    ('FO-29', 24278, '2026-12-17T07:07:18', 13.53282385, 0.0349532, 98.5090, 175.0040, 341.3370, 17.5213, -3.700e-07, -4.19588e-07),
    ('RS-44', 44909, '2026-12-17T08:05:55', 12.79750825, 0.0218455, 82.5206, 217.9968, 76.1961, 286.3345, 1.600e-07, 1.35190e-05),
    ('HO-113', 50466, '2026-12-17T14:09:35', 14.41498728, 0.0002957, 98.4952, 82.9749, 266.1638, 93.9213, 4.690e-06, 1.57981e-04),
    ('TO-108 (44881)', 44881, '2026-12-17T14:12:17', 14.86748946, 0.0012855, 97.7340, 59.1677, 197.7276, 162.3493, 1.040e-06, 1.76120e-05),
    ('CAS-6 (44879)', 44879, '2026-12-17T13:57:21', 14.96200309, 0.0011556, 97.7699, 74.0801, 155.0675, 205.1107, 2.205e-05, 2.00542e-04),
    ('AO-73', 39444, '2026-12-17T19:21:27', 15.11779130, 0.0032999, 97.8508, 327.6420, 299.9958, 59.7998, 4.113e-05, 2.42130e-04),
    ('JO-97', 43803, '2026-12-17T14:58:28', 15.39509084, 0.0004563, 97.3904, 55.5864, 347.8511, 12.2624, 1.011e-04, 2.59600e-04),
    ('Ten-Koh 2', 68261, '2026-12-16T19:01:29', 15.26030074, 0.0006723, 51.6556, 169.1319, 65.8305, 294.3377, 3.839e-05, 1.60240e-04),
    ('SO-132 HADES-L', 101102, '2026-12-17T04:13:09', 15.19613832, 0.0001378, 97.4348, 59.4784, 38.2715, 321.8618, 6.008e-05, 2.85213e-04),
    ('EO-79 QB50p1', 40025, '2026-12-17T06:58:17', 15.20615185, 0.0007407, 98.0879, 15.5451, 327.3301, 32.7473, 4.307e-05, 1.99940e-04),
    ('UKube-1', 40074, '2026-12-17T00:27:06', 15.15862748, 0.0000102, 98.4191, 13.8342, 348.6382, 11.4845, 4.058e-05, 2.16318e-04),
    ('IO-117 (MEO)', 53109, '2026-12-17T01:22:02', 6.42583699, 0.0008700, 70.1228, 234.6268, 251.6792, 108.2921, -3.000e-08, 0.0),
    ('QO-100 (GEO)', 43700, '2026-12-17T20:55:04', 1.00271566, 0.0002272, 0.0186, 17.3758, 291.8662, 116.8309, 1.710e-06, 0.0),
]

# uplink MHz, downlink MHz (passband centres), inverting?
BANDS = {
    'AO-7': [('mode B U/v', 432.150, 145.950, True), ('mode A V/a', 145.900, 29.450, False)],
    'FO-29': [('V/u', 145.950, 435.850, True)],
    'RS-44': [('V/u', 145.965, 435.640, True)],
    'HO-113': [('V/u', 145.870, 435.180, True)],
    'TO-108 (44881)': [('U/v', 435.280, 145.925, True)],
    'AO-73': [('U/v', 435.140, 145.960, True)],
    'JO-97': [('U/v', 435.110, 145.865, True)],
    'Ten-Koh 2': [('V/u', 145.915, 435.895, True)],
}

SIM = ['AO-7', 'FO-29', 'RS-44', 'HO-113', 'TO-108 (44881)', 'AO-73', 'JO-97', 'Ten-Koh 2', 'IO-117 (MEO)']


def kepler_a(n_rev_day):
    n = n_rev_day * 2.0 * math.pi / 86400.0
    return (MU / (n * n)) ** (1.0 / 3.0), n


def orbit_table():
    print('== Table 1. Orbits from CelesTrak GP mean elements (fetched 2026-12-17) ==')
    print('%-16s %6s %19s %8s %8s %7s %8s %10s %10s' % (
        'satellite', 'NORAD', 'epoch (UTC)', 'perigee', 'apogee', 'incl', 'period', 'da/dt', 'H/|da/dt|'))
    print('%-16s %6s %19s %8s %8s %7s %8s %10s %10s' % (
        '', '', '', 'km', 'km', 'deg', 'min', 'km/yr', 'yr (H=50..75)'))
    for (name, norad, epoch, nrd, e, inc, raan, argp, m0, ndot2, bstar) in ELEMENTS:
        a, n = kepler_a(nrd)
        hp = a * (1 - e) - RE
        ha = a * (1 + e) - RE
        period = 1440.0 / nrd
        ndot = 2.0 * ndot2                       # rev/day^2
        dadt = -(2.0 / 3.0) * a * ndot / nrd     # km/day
        dadt_yr = dadt * 365.25
        if hp < 650.0 and dadt_yr < -0.5:
            life = '%.1f..%.1f' % (50.0 / -dadt_yr, 75.0 / -dadt_yr)
        elif hp < 900.0:
            life = 'decades or more (not estimated)'
        else:
            life = 'n/a (drag negligible or station-kept)'
        print('%-16s %6d %19s %8.0f %8.0f %7.2f %8.2f %10.2f %s' % (
            name, norad, epoch, hp, ha, inc, period, dadt_yr, life))
    print()
    print('da/dt = -(2/3) a (ndot/n), ndot = 2 x the GP MEAN_MOTION_DOT field.  The last column is the')
    print('exponential-atmosphere e-folding time H/|da/dt| for scale heights 50 and 75 km at the')
    print('present drag level.  It is a crude indicator only: the fitted ndot is noisy and thermospheric')
    print('density at 450-550 km changes by roughly an order of magnitude over a solar cycle.')
    print()


def footprint(h, el_deg):
    el = math.radians(el_deg)
    lam = math.acos(RE * math.cos(el) / (RE + h)) - el
    return 2.0 * RE * lam


def footprint_table():
    print('== Table 2. Footprint diameter (great-circle km) ==')
    print('%-16s %10s %12s %12s %12s' % ('satellite', 'alt km', 'el>=0 deg', 'el>=10 deg', 'max range km'))
    for (name, norad, epoch, nrd, e, inc, raan, argp, m0, ndot2, bstar) in ELEMENTS:
        a, n = kepler_a(nrd)
        for label, h in (('perigee', a * (1 - e) - RE), ('apogee', a * (1 + e) - RE)):
            if label == 'apogee' and e < 0.005:
                continue
            tag = name if e < 0.005 else '%s %s' % (name, label)
            slant = math.sqrt((RE + h) ** 2 - RE ** 2)
            print('%-16s %10.0f %12.0f %12.0f %12.0f' % (tag[:16], h, footprint(h, 0), footprint(h, 10), slant))
    print()


class Sat:
    def __init__(self, row):
        (self.name, self.norad, self.epoch, nrd, self.e, inc, raan, argp, m0, ndot2, bstar) = row
        self.a, self.n = kepler_a(nrd)
        self.i = math.radians(inc)
        self.raan0 = math.radians(raan)
        self.argp0 = math.radians(argp)
        self.m0 = math.radians(m0)
        p = self.a * (1 - self.e ** 2)
        k = J2 * (RE / p) ** 2 * self.n
        self.raan_dot = -1.5 * k * math.cos(self.i)
        self.argp_dot = 0.75 * k * (5 * math.cos(self.i) ** 2 - 1)
        self.ci = math.cos(self.i)
        self.si = math.sin(self.i)

    def ecef(self, t):
        """Earth-fixed position (km) at t seconds after epoch (GMST = 0 at t = 0)."""
        e = self.e
        m = self.m0 + self.n * t
        ea = m
        for _ in range(6):
            ea -= (ea - e * math.sin(ea) - m) / (1 - e * math.cos(ea))
        ce = math.cos(ea)
        se = math.sin(ea)
        r = self.a * (1 - e * ce)
        xp = self.a * (ce - e)
        yp = self.a * math.sqrt(1 - e * e) * se
        w = self.argp0 + self.argp_dot * t
        cw = math.cos(w)
        sw = math.sin(w)
        x1 = cw * xp - sw * yp
        y1 = sw * xp + cw * yp
        # node measured in the rotating frame
        o = self.raan0 + self.raan_dot * t - WE * t
        co = math.cos(o)
        so = math.sin(o)
        x = co * x1 - so * self.ci * y1
        y = so * x1 + co * self.ci * y1
        z = self.si * y1
        return x, y, z, r


def unit(lat_deg, lon_deg):
    la = math.radians(lat_deg)
    lo = math.radians(lon_deg)
    return (math.cos(la) * math.cos(lo), math.cos(la) * math.sin(lo), math.sin(la))


def dlon_for_distance(lat_deg, d_km):
    la = math.radians(lat_deg)
    g = d_km / RE
    x = (math.cos(g) - math.sin(la) ** 2) / (math.cos(la) ** 2)
    return math.degrees(math.acos(max(-1.0, min(1.0, x))))


def runs(flags, dt):
    out = []
    k = 0
    for f in flags:
        if f:
            k += 1
        elif k:
            out.append(k * dt)
            k = 0
    if k:
        out.append(k * dt)
    return out


def stats(durs, days):
    if not durs:
        return (0.0, 0.0, 0.0, 0.0)
    s = sorted(durs)
    med = s[len(s) // 2]
    return (len(s) / days, med / 60.0, s[-1] / 60.0, sum(s) / 60.0 / days)


def simulate(sat, days, dt, lats, pair_lat, pair_d, ns_d):
    nstep = int(days * 86400 / dt)
    stations = [unit(la, 0.0) for la in lats]
    base = unit(pair_lat, 0.0)
    partners = [unit(pair_lat, dlon_for_distance(pair_lat, d)) for d in pair_d]
    # north-south pairs on one meridian, midpoint at pair_lat
    ns_pairs = []
    for d in ns_d:
        half = math.degrees(d / RE) / 2.0
        ns_pairs.append((unit(pair_lat - half, 0.0), unit(pair_lat + half, 0.0)))
    n0 = [[False] * nstep for _ in ns_d]
    n10 = [[False] * nstep for _ in ns_d]
    vis0 = [[False] * nstep for _ in lats]
    vis10 = [[False] * nstep for _ in lats]
    b0 = [False] * nstep
    b10 = [False] * nstep
    m0 = [[False] * nstep for _ in pair_d]
    m10 = [[False] * nstep for _ in pair_d]
    c10 = math.cos(math.radians(10.0))
    e10 = math.radians(10.0)
    rng = [None] * nstep            # range from the pair base station when visible
    maxel = 0.0
    for k in range(nstep):
        x, y, z, r = sat.ecef(k * dt)
        ux, uy, uz = x / r, y / r, z / r
        cl0 = RE / r                                         # cos of central angle at el = 0
        cl10 = math.cos(math.acos(RE * c10 / r) - e10)       # at el = 10 deg
        for j, s in enumerate(stations):
            cg = ux * s[0] + uy * s[1] + uz * s[2]
            if cg >= cl0:
                vis0[j][k] = True
                if cg >= cl10:
                    vis10[j][k] = True
        for j, (sa, sb) in enumerate(ns_pairs):
            ca = ux * sa[0] + uy * sa[1] + uz * sa[2]
            if ca >= cl0:
                cb = ux * sb[0] + uy * sb[1] + uz * sb[2]
                if cb >= cl0:
                    n0[j][k] = True
                    if ca >= cl10 and cb >= cl10:
                        n10[j][k] = True
        cg = ux * base[0] + uy * base[1] + uz * base[2]
        if cg >= cl0:
            b0[k] = True
            if cg >= cl10:
                b10[k] = True
            rng[k] = math.sqrt(RE * RE + r * r - 2 * RE * r * cg)
            sg = math.sqrt(max(0.0, 1 - cg * cg))
            el = math.degrees(math.atan2(cg - RE / r, sg))
            if el > maxel:
                maxel = el
            for j, s in enumerate(partners):
                cp = ux * s[0] + uy * s[1] + uz * s[2]
                if cp >= cl0:
                    m0[j][k] = True
                    if cp >= cl10 and b10[k]:
                        m10[j][k] = True
    # Doppler extremes from the base station range series
    vmax = 0.0
    amax = 0.0
    for k in range(1, nstep - 1):
        if rng[k - 1] is not None and rng[k] is not None and rng[k + 1] is not None:
            v = (rng[k + 1] - rng[k - 1]) / (2 * dt)
            acc = (rng[k + 1] - 2 * rng[k] + rng[k - 1]) / (dt * dt)
            if abs(v) > vmax:
                vmax = abs(v)
            if abs(acc) > amax:
                amax = abs(acc)
    res = {
        'single0': [stats(runs(v, dt), days) for v in vis0],
        'single10': [stats(runs(v, dt), days) for v in vis10],
        'mutual0': [stats(runs(v, dt), days) for v in m0],
        'mutual10': [stats(runs(v, dt), days) for v in m10],
        'ns0': [stats(runs(v, dt), days) for v in n0],
        'ns10': [stats(runs(v, dt), days) for v in n10],
        'vmax': vmax, 'amax': amax, 'maxel': maxel,
    }
    return res


def main():
    orbit_table()
    footprint_table()
    lats = [30.0, 45.0, 60.0]
    pair_lat = 45.0
    pair_d = [500, 1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000]
    ns_d = [1000, 2000, 3000, 4000, 5000]
    days = 30.0
    dt = 10.0
    results = {}
    rows = dict((r[0], r) for r in ELEMENTS)
    for name in SIM:
        sat = Sat(rows[name])
        results[name] = simulate(sat, days, dt, lats, pair_lat, pair_d, ns_d)

    print('== Table 3. Single-station passes (30 simulated days, 10 s steps) ==')
    print('per station latitude: passes/day, median min, longest min, total min/day')
    for thr, key in ((0, 'single0'), (10, 'single10')):
        print('-- elevation >= %d deg --' % thr)
        print('%-16s' % 'satellite' + ''.join('   lat %2.0fN: n/day  med  max  tot' % la for la in lats))
        for name in SIM:
            line = '%-16s' % name
            for st in results[name][key]:
                line += '            %5.1f %4.1f %4.1f %4.0f' % st
            print(line)
    print()

    print('== Table 4. Mutual visibility, two stations at 45N separated east-west ==')
    print('each cell: windows/day, median min, longest min, total min/day')
    for thr, key in ((0, 'mutual0'), (10, 'mutual10')):
        print('-- both stations at elevation >= %d deg --' % thr)
        print('%-16s' % 'satellite' + ''.join('%22s' % ('%d km' % d) for d in pair_d))
        for name in SIM:
            line = '%-16s' % name
            for st in results[name][key]:
                if st[0] == 0:
                    line += '%22s' % 'none'
                else:
                    line += '%22s' % ('%.1f/%.1f/%.1f/%.0f' % st)
            print(line)
    print()

    print('== Table 4b. Mutual visibility, two stations on one meridian, midpoint 45N (north-south) ==')
    print('each cell: windows/day, median min, longest min, total min/day')
    for thr, key in ((0, 'ns0'), (10, 'ns10')):
        print('-- both stations at elevation >= %d deg --' % thr)
        print('%-16s' % 'satellite' + ''.join('%22s' % ('%d km' % d) for d in ns_d))
        for name in SIM:
            line = '%-16s' % name
            for st in results[name][key]:
                if st[0] == 0:
                    line += '%22s' % 'none'
                else:
                    line += '%22s' % ('%.1f/%.1f/%.1f/%.0f' % st)
            print(line)
    print()

    print('== Table 5. Doppler extremes seen from 45N in the simulated 30 days ==')
    print('(max |range rate|, max |range acceleration|, highest pass elevation in sample)')
    print('%-16s %10s %10s %8s' % ('satellite', 'km/s', 'm/s^2', 'max el'))
    for name in SIM:
        r = results[name]
        print('%-16s %10.3f %10.1f %8.1f' % (name, r['vmax'], r['amax'] * 1000.0, r['maxel']))
    print()
    print('per transponder: one-way Doppler (kHz) and rate (Hz/s) at uplink and downlink centre,')
    print('and the net shift for a station hearing its own signal (loop):')
    print('inverting  -> (f_up - f_down) v/c ;  non-inverting -> (f_up + f_down) v/c')
    print('%-16s %-12s %9s %9s %9s %9s %10s %10s' % (
        'satellite', 'transponder', 'up kHz', 'down kHz', 'up Hz/s', 'dn Hz/s', 'loop kHz', 'loop Hz/s'))
    for name in SIM:
        if name not in BANDS:
            continue
        r = results[name]
        for (label, fu, fd, inv) in BANDS[name]:
            v = r['vmax'] / C
            acc = r['amax'] / C
            net = abs(fu - fd) if inv else (fu + fd)
            print('%-16s %-12s %9.2f %9.2f %9.1f %9.1f %10.2f %10.1f' % (
                name, label, fu * 1e3 * v, fd * 1e3 * v, fu * 1e6 * acc, fd * 1e6 * acc,
                net * 1e3 * v, net * 1e6 * acc))
    print()
    print('Analytic cross-check for an overhead pass of a circular orbit (non-rotating Earth):')
    print('max range rate = RE*n at the horizon; max range acceleration = RE*(RE+h)*n^2/h at zenith')
    for name in ('AO-7', 'HO-113', 'TO-108 (44881)', 'AO-73', 'JO-97', 'Ten-Koh 2'):
        row = rows[name]
        a, n = kepler_a(row[3])
        h = a - RE
        print('%-16s h=%6.0f km  v_max=%.3f km/s  a_max=%.1f m/s^2' % (name, h, RE * n, RE * a * n * n / h * 1000.0))
    print()
    # QO-100
    a, n = kepler_a(rows['QO-100 (GEO)'][3])
    h = a - RE
    lam0 = math.degrees(math.acos(RE / (RE + h)))
    lam10 = math.degrees(math.acos(RE * math.cos(math.radians(10)) / (RE + h))) - 10.0
    print('QO-100 (GEO): h=%.0f km; central angle to el=0: %.1f deg, to el=10: %.1f deg;' % (h, lam0, lam10))
    print('footprint diameter %.0f km (el>=0), %.0f km (el>=10); two stations share it continuously'
          % (2 * RE * math.radians(lam0), 2 * RE * math.radians(lam10)))
    print('while both lie inside it.  5 ppb peak-to-peak Doppler (EA4GPZ, 2019) = %.0f Hz at 10489.75 MHz,'
          % (5e-9 * 10489.75e6))
    print('%.0f Hz at 2400.25 MHz.' % (5e-9 * 2400.25e6))


if __name__ == '__main__':
    main()

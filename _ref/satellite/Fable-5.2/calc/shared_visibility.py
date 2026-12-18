#!/usr/bin/env python3
"""Theoretical calculation, not a measurement: how often and for how long two
ground stations see the same satellite at once.

What it computes
  For several orbit classes and station separations it simulates 30 days and
  reports, for windows in which the satellite is above a minimum elevation at
  BOTH stations: windows per day, their median and longest duration, total
  minutes per day, and the median, 90th-percentile and longest wait between the
  end of one window and the start of the next. The wait is what a paging-like
  service through one satellite would see as latency before the next
  opportunity.

Assumptions (state them with any figure taken from the output)
  - Keplerian orbit with secular J2 drift of node, perigee and mean anomaly;
    no drag, no manoeuvres; spherical Earth of radius 6371.0 km for geometry
  - stations at sea level with a clear horizon down to the stated elevation;
    no terrain, antenna pattern, satellite schedule, eclipse or power limits
  - a satellite is "usable" whenever it is above the mask at both stations;
    whether a link closes at that elevation is a separate question
  - orbit classes are round-number examples, not current elements
  - one base station at 40 N 10 E; the second is displaced east or north by the
    stated great-circle distance (north displacement moves it to higher
    latitude, where polar orbits pass more often)

Run:  python3 -I shared_visibility.py > shared_visibility.out.txt
Standard library only.
"""

import math

MU = 398600.4418
RE = 6371.0
RE_EQ = 6378.137
J2 = 1.08262668e-3
OMEGA_E = 7.2921159e-5
D2R = math.pi / 180.0


class J2Orbit:
    def __init__(self, hp, ha, inc_deg, raan_deg=40.0, argp_deg=0.0, m0_deg=0.0):
        rp, ra = RE + hp, RE + ha
        self.a = 0.5 * (rp + ra)
        self.e = (ra - rp) / (ra + rp)
        self.inc = inc_deg * D2R
        n0 = math.sqrt(MU / self.a ** 3)
        p = self.a * (1 - self.e ** 2)
        k = 1.5 * J2 * (RE_EQ / p) ** 2 * n0
        ci = math.cos(self.inc)
        self.raan0, self.argp0, self.m0 = raan_deg * D2R, argp_deg * D2R, m0_deg * D2R
        self.raan_dot = -k * ci
        self.argp_dot = 0.5 * k * (5 * ci * ci - 1)
        self.n = n0 + 0.5 * k * math.sqrt(1 - self.e ** 2) * (3 * ci * ci - 1)

    def position(self, t):
        m = self.m0 + self.n * t
        e = self.e
        ecc = m
        if e > 0:
            for _ in range(10):
                d = (ecc - e * math.sin(ecc) - m) / (1 - e * math.cos(ecc))
                ecc -= d
                if abs(d) < 1e-12:
                    break
        xp = self.a * (math.cos(ecc) - e)
        yp = self.a * math.sqrt(1 - e * e) * math.sin(ecc)
        raan = self.raan0 + self.raan_dot * t
        argp = self.argp0 + self.argp_dot * t
        co, so = math.cos(raan), math.sin(raan)
        cw, sw = math.cos(argp), math.sin(argp)
        ci, si = math.cos(self.inc), math.sin(self.inc)
        x = xp * (co * cw - so * sw * ci) + yp * (-co * sw - so * cw * ci)
        y = xp * (so * cw + co * sw * ci) + yp * (-so * sw + co * cw * ci)
        z = xp * (sw * si) + yp * (cw * si)
        return x, y, z


def site_vec(lat, lon, t):
    th = lon + OMEGA_E * t
    cl = math.cos(lat)
    return RE * cl * math.cos(th), RE * cl * math.sin(th), RE * math.sin(lat)


def sin_el(sat, site):
    dx, dy, dz = sat[0] - site[0], sat[1] - site[1], sat[2] - site[2]
    rho = math.sqrt(dx * dx + dy * dy + dz * dz)
    return (dx * site[0] + dy * site[1] + dz * site[2]) / (rho * RE)


def displaced(lat, lon, dist_km, bearing_deg):
    d = dist_km / RE
    b = bearing_deg * D2R
    lat2 = math.asin(math.sin(lat) * math.cos(d) + math.cos(lat) * math.sin(d) * math.cos(b))
    lon2 = lon + math.atan2(math.sin(b) * math.sin(d) * math.cos(lat),
                            math.cos(d) - math.sin(lat) * math.sin(lat2))
    return lat2, lon2


def pct(sorted_vals, q):
    if not sorted_vals:
        return float('nan')
    i = min(len(sorted_vals) - 1, int(q * len(sorted_vals)))
    return sorted_vals[i]


def main():
    print(__doc__)
    days, step = 30.0, 10.0
    nsteps = int(days * 86400.0 / step)
    base = (40.0 * D2R, 10.0 * D2R)
    seps = [(0, 0), (300, 90), (1000, 90), (2000, 90), (3000, 90), (4000, 90), (5000, 90),
            (1000, 0), (2000, 0), (3000, 0), (4000, 0)]
    sites = [displaced(base[0], base[1], d, b) if d else base for d, b in seps]
    orbits = [
        ("500 km circular, 97.4 deg", J2Orbit(500, 500, 97.4)),
        ("600 km circular, 97.8 deg", J2Orbit(600, 600, 97.8)),
        ("800 km circular, 98.6 deg", J2Orbit(800, 800, 98.6)),
        ("800 x 1320 km, 98.5 deg (FO-29-like)", J2Orbit(800, 1320, 98.5)),
        ("1175 x 1510 km, 82.5 deg (RS-44-like)", J2Orbit(1175, 1510, 82.5)),
        ("1450 km circular, 101.9 deg (AO-7-like)", J2Orbit(1450, 1450, 101.9)),
    ]
    masks = (5.0, 10.0, 20.0)
    sins = [math.sin(m * D2R) for m in masks]
    levels = {}
    for name, orb in orbits:
        lev = [bytearray(nsteps) for _ in sites]
        for i in range(nsteps):
            t = i * step
            sat = orb.position(t)
            b = site_vec(base[0], base[1], t)
            rs = math.sqrt(sat[0] ** 2 + sat[1] ** 2 + sat[2] ** 2)
            # skip when the sub-satellite point is more than 85 deg of arc from the base station:
            # no site within 5000 km (45 deg) of the base can then see a satellite below 1600 km
            if (sat[0] * b[0] + sat[1] * b[1] + sat[2] * b[2]) / (rs * RE) < 0.087:
                continue
            for k, (la, lo) in enumerate(sites):
                s = sin_el(sat, site_vec(la, lo, t))
                if s >= sins[0]:
                    lev[k][i] = 1 + (s >= sins[1]) + (s >= sins[2])
        levels[name] = lev
    for mi, mask in enumerate(masks):
        print("=" * 110)
        print(f"Minimum elevation {mask:.0f} deg at both stations; {days:.0f} days at {step:.0f} s steps; base station 40 N 10 E")
        print("=" * 110)
        for name, orb in orbits:
            up = [[v > mi for v in row] for row in levels[name]]
            print(f"\n{name}")
            print("  separation      | windows/day | median min | longest min | min/day | median wait h | 90% wait h | longest wait h")
            for k, (d, b) in enumerate(seps):
                both = [up[0][i] and up[k][i] for i in range(nsteps)]
                wins, gaps, start, last_end = [], [], None, None
                for i, v in enumerate(both):
                    if v and start is None:
                        start = i
                        if last_end is not None:
                            gaps.append((i - last_end) * step / 3600.0)
                    elif not v and start is not None:
                        wins.append((i - start) * step / 60.0)
                        last_end, start = i, None
                lab = "same site" if d == 0 else f"{d:4d} km {'east ' if b == 90 else 'north'}"
                if not wins:
                    print(f"  {lab:15s} | none in {days:.0f} days")
                    continue
                ws, gs = sorted(wins), sorted(gaps)
                print(f"  {lab:15s} | {len(wins)/days:11.2f} | {pct(ws,0.5):10.1f} | {ws[-1]:11.1f} |"
                      f" {sum(wins)/days:7.1f} | {pct(gs,0.5):13.2f} | {pct(gs,0.9):10.2f} | {(gs[-1] if gs else float('nan')):14.2f}")


if __name__ == "__main__":
    main()

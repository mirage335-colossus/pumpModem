#!/usr/bin/env python3
"""Sensitivity of a predicted one-way Doppler shift to implementation shortcuts.

THEORETICAL / [derived].  Stdlib only; run as:  python3 -I <this file>

Purpose: order-of-magnitude sizes for the review
"review-software-and-data-sources.md" (propagator output -> Doppler prediction).

Model and assumptions (deliberately simple; this is NOT SGP4):
  * circular two-body orbit, mu = 398600.4418 km^3/s^2, no J2, no drag;
  * Earth rotating at 7.2921159e-5 rad/s; station on the WGS-84 ellipsoid;
  * one-way Doppler f_d = -f * (range rate) / c unless stated;
  * the pass is built so that the satellite crosses the station zenith at
    t = 0 ("overhead"), and lower passes are made by moving the station in
    longitude.
Each "error" row is the largest absolute difference in predicted Doppler over
the part of the pass above 0 deg elevation, between a reference computation and
the same computation with one simplification or one perturbed input.
Numbers scale linearly with carrier frequency.
"""
import math

MU = 398600.4418          # km^3/s^2
RE = 6378.137             # km, WGS-84 equatorial radius
F_WGS84 = 1.0 / 298.257223563
WE = 7.2921159e-5         # rad/s
C = 299792.458            # km/s
ARCSEC = math.pi / (180.0 * 3600.0)


def station_ecef(lat_deg, lon_deg, h_km=0.0, spherical=False):
    lat = math.radians(lat_deg)
    lon = math.radians(lon_deg)
    if spherical:
        r = RE + h_km
        return (r * math.cos(lat) * math.cos(lon),
                r * math.cos(lat) * math.sin(lon),
                r * math.sin(lat))
    e2 = F_WGS84 * (2.0 - F_WGS84)
    n = RE / math.sqrt(1.0 - e2 * math.sin(lat) ** 2)
    return ((n + h_km) * math.cos(lat) * math.cos(lon),
            (n + h_km) * math.cos(lat) * math.sin(lon),
            (n * (1.0 - e2) + h_km) * math.sin(lat))


def rotz(v, ang):
    c, s = math.cos(ang), math.sin(ang)
    return (c * v[0] - s * v[1], s * v[0] + c * v[1], v[2])


class Case:
    def __init__(self, alt_km, inc_deg, lat_deg, lon_off_deg=0.0):
        self.a = RE + alt_km
        self.n = math.sqrt(MU / self.a ** 3)
        self.inc = math.radians(inc_deg)
        self.lat = lat_deg
        self.lon_off = lon_off_deg
        # geocentric latitude of the geodetic zenith direction is not needed:
        # put the satellite over the station's geocentric position at t = 0.
        st = station_ecef(lat_deg, 0.0)
        glat = math.atan2(st[2], math.hypot(st[0], st[1]))
        su = math.sin(glat) / math.sin(self.inc)
        if abs(su) > 1.0:
            raise ValueError("station latitude above orbit inclination")
        self.u0 = math.asin(su)
        alpha = math.atan2(math.sin(self.u0) * math.cos(self.inc), math.cos(self.u0))
        self.raan = -alpha

    def sat(self, t):
        u = self.u0 + self.n * t
        cu, su = math.cos(u), math.sin(u)
        co, so = math.cos(self.raan), math.sin(self.raan)
        ci, si = math.cos(self.inc), math.sin(self.inc)
        r = (self.a * (co * cu - so * su * ci),
             self.a * (so * cu + co * su * ci),
             self.a * (su * si))
        an = self.a * self.n
        v = (an * (-co * su - so * cu * ci),
             an * (-so * su + co * cu * ci),
             an * (cu * si))
        return r, v

    def obs(self, t, ecef, dtheta=0.0):
        ang = WE * t + dtheta
        r = rotz(ecef, ang)
        v = (-WE * r[1], WE * r[0], 0.0)
        return r, v

    def ecef_nominal(self, **kw):
        return station_ecef(self.lat, self.lon_off, **kw)


def rng_rate(case, t, ecef, dtheta=0.0, tsat=None):
    rs, vs = case.sat(t if tsat is None else tsat)
    ro, vo = case.obs(t, ecef, dtheta)
    d = (rs[0] - ro[0], rs[1] - ro[1], rs[2] - ro[2])
    rho = math.sqrt(d[0] ** 2 + d[1] ** 2 + d[2] ** 2)
    rr = (d[0] * (vs[0] - vo[0]) + d[1] * (vs[1] - vo[1]) + d[2] * (vs[2] - vo[2])) / rho
    # elevation (geocentric up is adequate for selecting the visible arc)
    ron = math.sqrt(ro[0] ** 2 + ro[1] ** 2 + ro[2] ** 2)
    sinel = (d[0] * ro[0] + d[1] * ro[1] + d[2] * ro[2]) / (rho * ron)
    return rho, rr, math.degrees(math.asin(max(-1.0, min(1.0, sinel))))


def light_time_range(case, tr, ecef):
    """Distance from satellite at emission time to station at reception time."""
    ro, _ = case.obs(tr, ecef)
    tau = 0.0
    for _ in range(6):
        rs, _ = case.sat(tr - tau)
        d = math.sqrt(sum((rs[i] - ro[i]) ** 2 for i in range(3)))
        tau = d / C
    return d


def visible_times(case, ecef, step=0.25):
    ts = []
    t = -1500.0
    while t <= 1500.0:
        if rng_rate(case, t, ecef)[2] >= 0.0:
            ts.append(t)
        t += step
    return ts


def maxdiff(ts, fa, fb):
    return max(abs(fa(t) - fb(t)) for t in ts)


def analyse(name, alt, inc, lat, lon_off, freqs_mhz):
    case = Case(alt, inc, lat, lon_off)
    ecef = case.ecef_nominal()
    ts = visible_times(case, ecef)
    if not ts:
        print(name, ": no visible arc")
        return
    els = [rng_rate(case, t, ecef)[2] for t in ts]
    maxel = max(els)
    dur = ts[-1] - ts[0]

    def rr(t):
        return rng_rate(case, t, ecef)[1]

    h = 0.01
    rate = [(rr(t + h) - rr(t - h)) / (2 * h) for t in ts]            # km/s^2
    jerk = [(rr(t + 1.0) - 2 * rr(t) + rr(t - 1.0)) for t in ts]      # km/s^3 (h = 1 s)
    rr_max = max(abs(rr(t)) for t in ts)
    rate_max = max(abs(x) for x in rate)
    jerk_max = max(abs(x) for x in jerk)
    rho_min = min(rng_rate(case, t, ecef)[0] for t in ts)
    rho_max = max(rng_rate(case, t, ecef)[0] for t in ts)

    print("=" * 78)
    print("%s: altitude %.0f km, inclination %.1f deg, station geodetic latitude %.1f deg"
          % (name, alt, inc, lat))
    print("  max elevation %.1f deg, time above horizon %.0f s, slant range %.0f..%.0f km"
          % (maxel, dur, rho_min, rho_max))
    print("  max |range rate| %.3f km/s, max |d(range rate)/dt| %.5f km/s^2, "
          "max |2nd derivative| %.3e km/s^3" % (rr_max, rate_max, jerk_max))

    # --- error sources expressed as range-rate differences (km/s) ---------
    rows = []

    def add(label, fb):
        rows.append((label, maxdiff(ts, rr, fb)))

    for dt in (0.001, 0.01, 0.1, 1.0):
        add("clock / along-track time error %.3f s" % dt,
            lambda t, dt=dt: rng_rate(case, t, ecef, tsat=t + dt)[1])
    # UT1-UTC ignored (|UT1-UTC| < 0.9 s by definition of UTC): Earth angle error
    for dut in (0.1, 0.9):
        add("Earth rotation angle error = %.1f s of time (UT1-UTC ignored)" % dut,
            lambda t, dut=dut: rng_rate(case, t, ecef, dtheta=WE * dut)[1])
    # GAST used instead of GMST (equation of the equinoxes ~ up to 1.15 s of time)
    add("Earth rotation angle error = 1.15 s of time (equation of equinoxes misapplied)",
        lambda t: rng_rate(case, t, ecef, dtheta=WE * 1.15)[1])
    # polar motion neglected: station displaced by up to ~0.5 arcsec of arc
    pm = 0.5 * ARCSEC * RE
    e_n = station_ecef(lat + math.degrees(0.5 * ARCSEC), lon_off)
    add("polar motion neglected (0.5 arcsec = %.1f m station shift)" % (pm * 1000.0),
        lambda t: rng_rate(case, t, e_n)[1])
    # station position errors
    for dkm in (0.01, 0.1, 1.0, 5.0):
        dlat = math.degrees(dkm / RE)
        e_p = station_ecef(lat + dlat, lon_off)
        add("station position error %.2f km (north)" % dkm,
            lambda t, e_p=e_p: rng_rate(case, t, e_p)[1])
    e_h = station_ecef(lat, lon_off, h_km=0.1)
    add("station height error 100 m", lambda t: rng_rate(case, t, e_h)[1])
    e_s = station_ecef(lat, lon_off, spherical=True)
    dsph = math.sqrt(sum((e_s[i] - ecef[i]) ** 2 for i in range(3)))
    add("spherical Earth, geodetic latitude used as geocentric (%.1f km shift)" % dsph,
        lambda t: rng_rate(case, t, e_s)[1])

    # light time: exact one-way received-frequency ratio versus instantaneous
    def rr_lt(t, hh=0.05):
        return (light_time_range(case, t + hh, ecef) - light_time_range(case, t - hh, ecef)) / (2 * hh)
    add("light time neglected (instantaneous geometry at reception time)", rr_lt)

    # finite differences of range instead of analytic range rate
    def rho(t):
        return rng_rate(case, t, ecef)[0]
    for hh in (0.1, 1.0):
        add("range rate by central difference of range, step +-%.1f s" % hh,
            lambda t, hh=hh: (rho(t + hh) - rho(t - hh)) / (2 * hh))
        add("range rate by backward difference of range, step %.1f s" % hh,
            lambda t, hh=hh: (rho(t) - rho(t - hh)) / hh)

    # interpolation of a sampled prediction
    def zoh(T):
        # worst instant of a hold interval: just before the next update
        return lambda t: rr(t - T)

    def lin(T):
        def f(t):
            k = math.floor(t / T)
            a, b = rr(k * T), rr((k + 1) * T)
            return a + (b - a) * (t / T - k)
        return f

    def cub(T):
        def f(t):
            k = math.floor(t / T)
            x = t / T - k
            p = [rr((k + j) * T) for j in (-1, 0, 1, 2)]
            # Catmull-Rom cubic through four samples
            return 0.5 * ((2 * p[1]) + (-p[0] + p[2]) * x
                          + (2 * p[0] - 5 * p[1] + 4 * p[2] - p[3]) * x * x
                          + (-p[0] + 3 * p[1] - 3 * p[2] + p[3]) * x ** 3)
        return f

    for T in (0.1, 1.0, 5.0, 10.0):
        add("prediction held constant for %.1f s (stepped tuning), end of hold" % T, zoh(T))
    for T in (1.0, 5.0, 10.0):
        add("prediction linearly interpolated between %.0f s samples" % T, lin(T))
    for T in (1.0, 5.0, 10.0, 30.0):
        add("prediction cubic (Catmull-Rom) through %.0f s samples" % T, cub(T))

    hdr = "  %-78s" % "largest Doppler difference over the visible arc, Hz, at carrier (MHz):"
    print(hdr + "".join("%12.1f" % f for f in freqs_mhz))
    print("  %-78s" % "max |Doppler| (Hz)" +
          "".join("%12.1f" % (f * 1e6 * rr_max / C) for f in freqs_mhz))
    print("  %-78s" % "max |Doppler rate| (Hz/s)" +
          "".join("%12.2f" % (f * 1e6 * rate_max / C) for f in freqs_mhz))
    print("  %-78s" % "max |Doppler 2nd derivative| (Hz/s^2)" +
          "".join("%12.3f" % (f * 1e6 * jerk_max / C) for f in freqs_mhz))
    for label, dv in rows:
        print("  %-78s" % label + "".join("%12.4f" % (f * 1e6 * dv / C) for f in freqs_mhz))

    # second-order (relativistic) constant-like terms, for scale only
    v = case.a * case.n
    td = 0.5 * (v / C) ** 2
    gr = MU / (C * C) * (1.0 / RE - 1.0 / case.a)
    print("  %-78s" % "for scale: transverse Doppler v^2/2c^2 (fractional %.2e)" % td +
          "".join("%12.4f" % (f * 1e6 * td) for f in freqs_mhz))
    print("  %-78s" % "for scale: gravitational shift GM/c^2(1/R-1/r) (fractional %.2e)" % gr +
          "".join("%12.4f" % (f * 1e6 * gr) for f in freqs_mhz))


def main():
    freqs = (29.45, 145.9, 435.1, 1268.0, 2400.0)
    print(__doc__)
    analyse("LEO 400 km overhead", 400.0, 51.6, 45.0, 0.0, freqs)
    analyse("LEO 400 km low pass", 400.0, 51.6, 45.0, 14.0, freqs)
    analyse("LEO 800 km overhead", 800.0, 98.6, 45.0, 0.0, freqs)
    analyse("LEO 800 km low pass", 800.0, 98.6, 45.0, 20.0, freqs)
    analyse("LEO 1450 km overhead (AO-7-like altitude)", 1450.0, 101.7, 45.0, 0.0, freqs)
    analyse("LEO 1450 km low pass", 1450.0, 101.7, 45.0, 28.0, freqs)


if __name__ == "__main__":
    main()

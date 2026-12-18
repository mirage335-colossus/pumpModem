#!/usr/bin/env python3
"""Theoretical calculation, not a measurement: Doppler kinematics of satellite passes.

What it computes
  For several orbit classes and observer latitudes it simulates a week of
  passes and tabulates range-rate, range acceleration and its rate of change,
  then converts them to Doppler shift, rate and second derivative on the
  amateur satellite bands and for linear-transponder band pairs. It then takes
  representative passes and computes
    - what an uncompensated receiver would see inside one word of a given
      length (total excursion, departure from a straight line, departure from
      a parabola), and
    - what remains after an open-loop prediction whose timing is wrong by dt
      (the residual offset, drift and curvature inside one word), and
    - how far the predicted curve moves for 1 km errors in station position and
      satellite position.

Assumptions (state them with any figure taken from the output)
  - two-body Keplerian orbit: no J2, drag, or third bodies
  - spherical Earth of radius 6371.0 km rotating at the sidereal rate
  - observer at sea level, no terrain, no atmosphere (no refraction, no
    ionospheric or tropospheric Doppler)
  - first-order Doppler, shift = -f * range_rate / c; no relativistic terms
  - no light-time correction (range and range-rate taken at a common instant)
  - orbit classes are round-number examples; the "-like" names are not the
    current elements of any satellite

Run:  python3 -I doppler_pass_kinematics.py > doppler_pass_kinematics.out.txt
Standard library only.
"""

import math

MU = 398600.4418          # km^3/s^2
RE = 6371.0               # km, spherical
OMEGA_E = 7.2921159e-5    # rad/s
C = 299792.458            # km/s
D2R = math.pi / 180.0

BANDS_MHZ = [29.45, 145.9, 435.1, 1268.0, 2400.0]


class Orbit:
    def __init__(self, name, hp, ha, inc_deg, raan_deg=0.0, argp_deg=0.0, m0_deg=0.0):
        self.name = name
        self.hp, self.ha = hp, ha
        rp, ra = RE + hp, RE + ha
        self.a = 0.5 * (rp + ra)
        self.e = (ra - rp) / (ra + rp)
        self.inc = inc_deg * D2R
        self.raan = raan_deg * D2R
        self.argp = argp_deg * D2R
        self.m0 = m0_deg * D2R
        self.n = math.sqrt(MU / self.a ** 3)
        self.period = 2.0 * math.pi / self.n
        ci, si = math.cos(self.inc), math.sin(self.inc)
        co, so = math.cos(self.raan), math.sin(self.raan)
        cw, sw = math.cos(self.argp), math.sin(self.argp)
        # perifocal -> inertial
        self.px = (co * cw - so * sw * ci, so * cw + co * sw * ci, sw * si)
        self.qx = (-co * sw - so * cw * ci, -so * sw + co * cw * ci, cw * si)
        self.sq = math.sqrt(1.0 - self.e * self.e)
        self.sma = math.sqrt(MU * self.a)

    def state(self, t):
        m = self.m0 + self.n * t
        e = self.e
        ecc = m
        if e > 0.0:
            for _ in range(12):
                d = (ecc - e * math.sin(ecc) - m) / (1.0 - e * math.cos(ecc))
                ecc -= d
                if abs(d) < 1e-14:
                    break
        ce, se = math.cos(ecc), math.sin(ecc)
        r = self.a * (1.0 - e * ce)
        xp, yp = self.a * (ce - e), self.a * self.sq * se
        vxp, vyp = -self.sma / r * se, self.sma / r * self.sq * ce
        p, q = self.px, self.qx
        return ((xp * p[0] + yp * q[0], xp * p[1] + yp * q[1], xp * p[2] + yp * q[2]),
                (vxp * p[0] + vyp * q[0], vxp * p[1] + vyp * q[1], vxp * p[2] + vyp * q[2]))


class Site:
    def __init__(self, lat_deg, lon_deg):
        self.lat, self.lon = lat_deg * D2R, lon_deg * D2R
        self.cl, self.sl = math.cos(self.lat), math.sin(self.lat)

    def state(self, t):
        th = self.lon + OMEGA_E * t
        ct, st = math.cos(th), math.sin(th)
        r = (RE * self.cl * ct, RE * self.cl * st, RE * self.sl)
        v = (-OMEGA_E * r[1], OMEGA_E * r[0], 0.0)
        return r, v


def look(orbit, site, t):
    """elevation (deg), range (km), range-rate (km/s)"""
    rs, vs = orbit.state(t)
    ro, vo = site.state(t)
    dx, dy, dz = rs[0] - ro[0], rs[1] - ro[1], rs[2] - ro[2]
    rho = math.sqrt(dx * dx + dy * dy + dz * dz)
    rd = (dx * (vs[0] - vo[0]) + dy * (vs[1] - vo[1]) + dz * (vs[2] - vo[2])) / rho
    sin_el = (dx * ro[0] + dy * ro[1] + dz * ro[2]) / (rho * RE)
    return math.asin(max(-1.0, min(1.0, sin_el))) / D2R, rho, rd


def find_passes(orbit, site, t_total, coarse=20.0):
    passes, t, up, t_rise = [], 0.0, False, None
    el_prev = look(orbit, site, 0.0)[0]
    up = el_prev > 0.0
    skip_first = up
    while t < t_total:
        t += coarse
        el = look(orbit, site, t)[0]
        if not up and el > 0.0:
            up, t_rise = True, t - coarse
        elif up and el <= 0.0:
            up = False
            if skip_first:
                skip_first = False
            else:
                passes.append((t_rise, t))
        el_prev = el
    return passes


def sample_pass(orbit, site, t0, t1, dt):
    n = int((t1 - t0) / dt) + 1
    ts = [t0 + i * dt for i in range(n)]
    el, rho, rd = [], [], []
    for t in ts:
        a, b, c = look(orbit, site, t)
        el.append(a); rho.append(b); rd.append(c)
    rdd = [0.0] * n
    rddd = [0.0] * n
    for i in range(1, n - 1):
        rdd[i] = (rd[i + 1] - rd[i - 1]) / (2.0 * dt)
        rddd[i] = (rd[i + 1] - 2.0 * rd[i] + rd[i - 1]) / (dt * dt)
    return ts, el, rho, rd, rdd, rddd


def pass_summary(orbit, site, t0, t1, dt=0.5):
    ts, el, rho, rd, rdd, rddd = sample_pass(orbit, site, t0 - 2 * dt, t1 + 2 * dt, dt)
    idx = [i for i in range(1, len(ts) - 1) if el[i] > 0.0]
    if len(idx) < 3:
        return None
    imax = max(idx, key=lambda i: el[i])
    i_tca = min(idx, key=lambda i: rho[i])
    return {
        't0': ts[idx[0]], 't1': ts[idx[-1]], 't_tca': ts[i_tca],
        'el_max': el[imax],
        'dur0': len(idx) * dt,
        'dur10': sum(1 for i in idx if el[i] >= 10.0) * dt,
        'rho_min': min(rho[i] for i in idx),
        'rho_max': max(rho[i] for i in idx),
        'rd_max': max(abs(rd[i]) for i in idx),
        'rdd_max': max(abs(rdd[i]) for i in idx),
        'rddd_max': max(abs(rddd[i]) for i in idx),
    }


CLASSES = [(0, 10), (10, 20), (20, 40), (40, 70), (70, 90.01)]


def cls_of(el):
    for k, (lo, hi) in enumerate(CLASSES):
        if lo <= el < hi:
            return k
    return len(CLASSES) - 1


def hz(f_mhz, kms):
    """first-order Doppler magnitude in Hz for a range-rate (or derivative) in km/s(/s...)"""
    return f_mhz * 1e6 * kms / C


def ensemble(orbit_variants, site, days):
    out = []
    for orb in orbit_variants:
        for (t0, t1) in find_passes(orb, site, days * 86400.0):
            s = pass_summary(orb, site, t0 - 20.0, t1 + 20.0)
            if s:
                s['orbit'] = orb
                out.append(s)
    return out


def lsq_resid(vals, order):
    """max |residual| after least-squares fit of polynomial order 0, 1 or 2 on a uniform grid;
    also returns the fitted mean and slope per sample."""
    n = len(vals)
    xs = [i - (n - 1) / 2.0 for i in range(n)]
    mean = sum(vals) / n
    sxx = sum(x * x for x in xs)
    slope = sum(x * v for x, v in zip(xs, vals)) / sxx if order >= 1 and sxx > 0 else 0.0
    if order >= 2:
        m2 = sxx / n
        p2 = [x * x - m2 for x in xs]
        s22 = sum(p * p for p in p2)
        c2 = sum(p * v for p, v in zip(p2, vals)) / s22 if s22 > 0 else 0.0
    else:
        p2, c2 = [0.0] * n, 0.0
    res = max(abs(v - mean - slope * x - c2 * p) for v, x, p in zip(vals, xs, p2))
    return res, mean, slope


def word_tables(orb, site, summ, f_mhz, label):
    """Uncompensated and time-biased residuals inside words, for one pass."""
    dt = 0.16
    pad = 45.0
    ts, el, rho, rd, rdd, rddd = sample_pass(orb, site, summ['t0'] - pad, summ['t1'] + pad, dt)
    f = [-hz(f_mhz, v) for v in rd]
    lo = next(i for i, e in enumerate(el) if e > 0.0)
    hi = len(el) - 1 - next(i for i, e in enumerate(reversed(el)) if e > 0.0)
    print(f"\n  {label}: {orb.name}, max elevation {summ['el_max']:.1f} deg, carrier {f_mhz} MHz (one way)")
    print("    Uncompensated signal inside one word (worst word position in the pass):")
    print("      word s | total excursion Hz | max dev. from best line Hz | max dev. from best parabola Hz")
    stride = 5  # word start positions every 0.8 s
    for w in (0.16, 1.28, 5.12, 10.24, 12.8, 40.0, 120.0):
        nw = max(2, int(round(w / dt)) + 1)
        ex = l1 = l2 = 0.0
        for i in range(lo, hi - nw + 1, stride):
            seg = f[i:i + nw]
            ex = max(ex, max(seg) - min(seg))
            if nw >= 3:
                l1 = max(l1, lsq_resid(seg, 1)[0])
            if nw >= 4:
                l2 = max(l2, lsq_resid(seg, 2)[0])
        print(f"      {w:6.2f} | {ex:18.1f} | {l1:26.2f} | {l2:28.3f}")
    print("    After open-loop prediction with a timing error dt (prediction evaluated dt late):")
    print("      dt s | word s | max |offset| Hz | max |drift| Hz/s | max dev. if only an offset is searched Hz |"
          " max dev. if offset and drift are searched Hz")
    for dts in (0.02, 0.1, 0.3, 1.0, 3.0, 10.0):
        e = [-hz(f_mhz, look(orb, site, t + dts)[2]) - f0 for t, f0 in zip(ts, f)]
        for w in (5.12, 12.8, 40.0):
            nw = int(round(w / dt)) + 1
            mo = md = r0 = r1 = 0.0
            for i in range(lo, hi - nw + 1, stride):
                seg = e[i:i + nw]
                a0, mean, slope = lsq_resid(seg, 0)
                a1, _, slope = lsq_resid(seg, 1)
                mo = max(mo, abs(mean)); md = max(md, abs(slope) / dt)
                r0 = max(r0, a0); r1 = max(r1, a1)
            print(f"      {dts:4.2f} | {w:6.2f} | {mo:15.2f} | {md:16.3f} | {r0:41.2f} | {r1:44.3f}")


def sensitivity(orb, site, summ, f_mhz):
    """max change of the predicted one-way Doppler curve for unit errors."""
    dt = 0.5
    ts = [summ['t0'] + i * dt for i in range(int((summ['t1'] - summ['t0']) / dt) + 1)]
    base = [look(orb, site, t)[2] for t in ts]
    out = {}
    out['clock/along-track 1 s'] = max(abs(look(orb, site, t + 1.0)[2] - b) for t, b in zip(ts, base))
    lat, lon = site.lat / D2R, site.lon / D2R
    dlat = 1.0 / RE / D2R
    dlon = 1.0 / (RE * math.cos(site.lat)) / D2R
    s_n = Site(lat + dlat, lon)
    s_e = Site(lat, lon + dlon)
    out['station 1 km north'] = max(abs(look(orb, s_n, t)[2] - b) for t, b in zip(ts, base))
    out['station 1 km east'] = max(abs(look(orb, s_e, t)[2] - b) for t, b in zip(ts, base))
    # satellite 1 km higher at the same anomaly at closest approach
    o2 = Orbit(orb.name, orb.hp + 1.0, orb.ha + 1.0, orb.inc / D2R, orb.raan / D2R, orb.argp / D2R, 0.0)
    o2.m0 = (orb.m0 + orb.n * summ['t_tca']) - o2.n * summ['t_tca']
    out['orbit 1 km higher'] = max(abs(look(o2, site, t)[2] - b) for t, b in zip(ts, base))
    # orbit plane rotated: node moved by 1 km of arc at the Earth's surface
    o3 = Orbit(orb.name, orb.hp, orb.ha, orb.inc / D2R, orb.raan / D2R + 1.0 / RE / D2R, orb.argp / D2R, orb.m0 / D2R)
    out['node moved 1 km'] = max(abs(look(o3, site, t)[2] - b) for t, b in zip(ts, base))
    return {k: hz(f_mhz, v) for k, v in out.items()}


def main():
    days = 7.0
    lon = 10.0
    orbit_defs = [
        ("400 km circular, 51.6 deg (space-station-like)", 400, 400, 51.6),
        ("500 km circular, 97.4 deg (low CubeSat)", 500, 500, 97.4),
        ("600 km circular, 97.8 deg (CubeSat)", 600, 600, 97.8),
        ("800 km circular, 98.6 deg", 800, 800, 98.6),
        ("800 x 1320 km, 98.5 deg (FO-29-like)", 800, 1320, 98.5),
        ("1175 x 1510 km, 82.5 deg (RS-44-like)", 1175, 1510, 82.5),
        ("1450 km circular, 101.9 deg (AO-7-like)", 1450, 1450, 101.9),
        ("5800 km circular, 70.2 deg (MEO, IO-117-like)", 5800, 5800, 70.2),
        # Low-perigee elliptical examples: the kind of self-disposing orbit the project's
        # future-work notes imagine for simple transponder satellites. No amateur linear
        # transponder flies in such an orbit today; these bound the dynamics.
        ("300 x 2000 km, 63.4 deg (low-perigee elliptical example)", 300, 2000, 63.4),
        ("250 x 6000 km, 63.4 deg (low-perigee elliptical example)", 250, 6000, 63.4),
    ]
    print(__doc__)
    print("=" * 100)
    print("TABLE 1. Pass ensemble over %.0f days, observer longitude %.0f E; elliptical orbits sampled at four" % (days, lon))
    print("arguments of perigee. Two-body motion: the ensemble is a sample of geometries, not a pass forecast.")
    print("=" * 100)
    keep = {}
    for (name, hp, ha, inc) in orbit_defs:
        argps = [0.0] if hp == ha else [0.0, 90.0, 180.0, 270.0]
        variants = [Orbit(name, hp, ha, inc, raan_deg=17.0 * k, argp_deg=w, m0_deg=31.0 * k)
                    for k, w in enumerate(argps)]
        o = variants[0]
        v_circ_p = math.sqrt(MU * (2.0 / (RE + hp) - 1.0 / o.a))
        print(f"\n{name}: period {o.period/60.0:.1f} min, speed at perigee {v_circ_p:.3f} km/s")
        for lat in (0.0, 40.0, 65.0):
            site = Site(lat, lon)
            ens = ensemble(variants, site, days)
            keep[(name, lat)] = (variants, site, ens)
            nd = days * len(variants)
            if not ens:
                print(f"  latitude {lat:4.1f}: no passes")
                continue
            print(f"  latitude {lat:4.1f} N: {len(ens)/nd:5.2f} passes/day above 0 deg; "
                  f"{sum(1 for s in ens if s['el_max']>=10)/nd:5.2f}/day reaching 10 deg; "
                  f"time above 10 deg {sum(s['dur10'] for s in ens)/nd/60.0:6.1f} min/day; "
                  f"longest pass {max(s['dur0'] for s in ens)/60.0:5.1f} min (0 deg), "
                  f"{max(s['dur10'] for s in ens)/60.0:5.1f} min (10 deg)")
            print("    max-elev class | share of passes | median dur>0deg min | min range km | max range km |"
                  " max |range-rate| km/s | max range accel m/s^2 | max |d(accel)/dt| m/s^3")
            for k, (lo, hi) in enumerate(CLASSES):
                sel = [s for s in ens if cls_of(s['el_max']) == k]
                if not sel:
                    print(f"    {lo:3.0f}-{min(hi,90):2.0f} deg      |      none")
                    continue
                durs = sorted(s['dur0'] for s in sel)
                print(f"    {lo:3.0f}-{min(hi,90):2.0f} deg      | {100.0*len(sel)/len(ens):14.1f}% | {durs[len(durs)//2]/60.0:19.1f} |"
                      f" {min(s['rho_min'] for s in sel):12.0f} | {max(s['rho_max'] for s in sel):12.0f} |"
                      f" {max(s['rd_max'] for s in sel):21.3f} | {1e3*max(s['rdd_max'] for s in sel):21.1f} |"
                      f" {1e3*max(s['rddd_max'] for s in sel):22.3f}")

    print("\n" + "=" * 100)
    print("TABLE 2. Largest one-way Doppler shift, rate and second derivative found in each ensemble")
    print("(observer 40 N; all passes, whole pass above the horizon). Hz, Hz/s, Hz/s^2.")
    print("=" * 100)
    for (name, hp, ha, inc) in orbit_defs:
        variants, site, ens = keep[(name, 40.0)]
        if not ens:
            continue
        rd = max(s['rd_max'] for s in ens)
        rdd = max(s['rdd_max'] for s in ens)
        rddd = max(s['rddd_max'] for s in ens)
        print(f"\n{name}:  range-rate {rd:.3f} km/s = {1e6*rd/C:.2f} ppm; accel {1e3*rdd:.1f} m/s^2 = {1e6*rdd/C:.4f} ppm/s;"
              f" jerk {1e3*rddd:.3f} m/s^3 = {1e6*rddd/C:.6f} ppm/s^2")
        print("    MHz     | +/- shift Hz | max rate Hz/s | max 2nd derivative Hz/s^2")
        for fm in BANDS_MHZ:
            print(f"    {fm:7.2f} | {hz(fm, rd):12.0f} | {hz(fm, rdd):13.2f} | {hz(fm, rddd):12.4f}")
        print("    Linear transponder, both stations at the same place (effective carrier = downlink -/+ uplink):")
        for (lab, fe) in (("V/U or U/V inverting, |435.1 - 145.9| MHz", 435.1 - 145.9),
                          ("V/U non-inverting, 435.1 + 145.9 MHz", 435.1 + 145.9),
                          ("2 m up / 10 m down non-inverting, 145.9 + 29.45 MHz", 145.9 + 29.45)):
            print(f"      {lab:52s}: +/-{hz(fe, rd):7.0f} Hz, {hz(fe, rdd):7.2f} Hz/s, {hz(fe, rddd):7.4f} Hz/s^2")
        print(f"    Time scale: +/-{1e6*rd/C:.2f} ppm one way, +/-{2e6*rd/C:.2f} ppm through a transponder (co-located);"
              f" delay one way {1e3*min(s['rho_min'] for s in ens)/C:.2f} to {1e3*max(s['rho_max'] for s in ens)/C:.2f} ms")

    print("\n" + "=" * 100)
    print("TABLE 2b. Constructed worst geometry: an exactly overhead pass, at perigee for the elliptical")
    print("examples. A week's ensemble need not contain it (the 400 km ensemble above peaks at 74.5 deg),")
    print("so the observer is placed under the satellite at perigee (at 40 N where the inclination allows,")
    print("otherwise at the perigee's highest latitude).")
    print("Closed form for comparison, Earth rotation ignored: accel = v_p^2/h_p - mu/r_p^2.")
    print("=" * 100)
    perigee_cases = []
    for (name, hp, ha, inc) in orbit_defs:
        si = math.sin(inc * D2R)
        argp = math.asin(min(1.0, math.sin(40.0 * D2R) / si)) / D2R
        orb = Orbit(name, hp, ha, inc, raan_deg=0.0, argp_deg=argp, m0_deg=0.0)
        px = orb.px
        site = Site(math.asin(px[2]) / D2R, math.atan2(px[1], px[0]) / D2R)
        s = pass_summary(orb, site, -1500.0, 1500.0, dt=0.25)
        s['orbit'] = orb
        perigee_cases.append((name, orb, site, s))
        vp = math.sqrt(MU * (2.0 / (RE + hp) - 1.0 / orb.a))
        closed = vp * vp / hp - MU / (RE + hp) ** 2
        print(f"\n{name}: observer latitude {site.lat/D2R:.1f} N, max elevation {s['el_max']:.1f} deg")
        print(f"    range-rate {s['rd_max']:.3f} km/s = {1e6*s['rd_max']/C:.2f} ppm; accel {1e3*s['rdd_max']:.1f} m/s^2"
              f" (closed form {1e3*closed:.1f}) = {1e6*s['rdd_max']/C:.4f} ppm/s; jerk {1e3*s['rddd_max']:.3f} m/s^3")
        for fm in (145.9, 435.1):
            print(f"    {fm:7.2f} MHz: +/-{hz(fm, s['rd_max']):6.0f} Hz, {hz(fm, s['rdd_max']):7.2f} Hz/s, {hz(fm, s['rddd_max']):7.4f} Hz/s^2")
        sens = sensitivity(orb, site, s, 435.1)
        print("    unit errors at 435.1 MHz (Hz): " + "; ".join(f"{k}: {v:.1f}" for k, v in sens.items()))

    print("\n" + "=" * 100)
    print("TABLE 3. Inside one word: uncompensated motion, and what a timing error leaves behind.")
    print("Observer 40 N. 'High' = the pass with the largest range acceleration in the ensemble (near overhead, and near")
    print("perigee for the elliptical orbits); 'mid' = pass nearest 30 deg; 'low' = nearest 12 deg.")
    print("One-way figures; for a transponder scale by (effective carrier)/(carrier) for co-located stations.")
    print("=" * 100)
    for (name, hp, ha, inc) in orbit_defs:
        if "5800" in name or "400 km" in name or "600 km" in name or "800 km circular" in name:
            continue
        variants, site, ens = keep[(name, 40.0)]
        picks = [("high", max(ens, key=lambda s: s['rdd_max'])),
                 ("mid", min(ens, key=lambda s: abs(s['el_max'] - 30.0))),
                 ("low", min(ens, key=lambda s: abs(s['el_max'] - 12.0)))]
        for lab, s in picks:
            for fm in (435.1, 145.9):
                if lab != "high" and fm == 145.9:
                    continue
                word_tables(s['orbit'], site, s, fm, lab)

    for (name, orb, site, s) in perigee_cases:
        if "low-perigee" in name:
            word_tables(orb, site, s, 435.1, "overhead at perigee (Table 2b geometry)")

    print("\n" + "=" * 100)
    print("TABLE 4. Largest change of the predicted one-way Doppler curve at 435.1 MHz for unit errors (Hz).")
    print("Observer 40 N. Scale linearly for other carriers and (for small errors) other error sizes.")
    print("'High' = the pass with the largest range acceleration in the ensemble, as in Table 3.")
    print("=" * 100)
    for (name, hp, ha, inc) in orbit_defs:
        variants, site, ens = keep[(name, 40.0)]
        if not ens:
            continue
        print(f"\n{name}")
        for lab, s in (("high", max(ens, key=lambda s: s['rdd_max'])),
                       ("mid", min(ens, key=lambda s: abs(s['el_max'] - 30.0))),
                       ("low", min(ens, key=lambda s: abs(s['el_max'] - 12.0)))):
            sens = sensitivity(s['orbit'], site, s, 435.1)
            print(f"  {lab:4s} pass ({s['el_max']:4.1f} deg): " + "; ".join(f"{k}: {v:.1f}" for k, v in sens.items()))


if __name__ == "__main__":
    main()

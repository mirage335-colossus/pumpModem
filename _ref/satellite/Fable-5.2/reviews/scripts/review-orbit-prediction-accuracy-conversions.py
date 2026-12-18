#!/usr/bin/env python3
"""Derived conversions for review-orbit-prediction-accuracy.md.

Standard library only; run as:  python3 -I review-orbit-prediction-accuracy-conversions.py

Everything here is [derived] from the stated inputs with a spherical,
non-rotating Earth and circular orbits unless a line says otherwise.  Earth
rotation changes the relative velocity by a few percent and is ignored, so
treat all results as two-significant-figure planning numbers, not as a
prediction of any particular pass.
"""
import math

MU = 398600.4418      # km^3/s^2, Earth GM (WGS-84 value; WGS-72 differs in the 7th digit)
RE = 6378.137         # km, equatorial radius
C = 299792.458        # km/s
DAY = 86400.0
ARCSEC = math.pi / (180.0 * 3600.0)


def circ(h_km):
    """Return (speed km/s, mean motion rad/s, period min, sub-satellite ground speed km/s)."""
    r = RE + h_km
    n = math.sqrt(MU / r ** 3)
    return r * n, n, 2 * math.pi / n / 60.0, RE * n


def gamma_for_max_el(h_km, el_deg):
    """Earth-central angle between station and orbit plane for a given maximum elevation."""
    r = RE + h_km
    el = math.radians(el_deg)
    return math.acos(RE / r * math.cos(el)) - el


def doppler(f_hz, h_km, gamma, t):
    """One-way Doppler (Hz) at time t (s) from closest approach."""
    r = RE + h_km
    n = math.sqrt(MU / r ** 3)
    th = n * t
    cospsi = math.cos(gamma) * math.cos(th)
    d = math.sqrt(RE * RE + r * r - 2 * RE * r * cospsi)
    rr = RE * r * n * math.cos(gamma) * math.sin(th) / d   # range rate km/s
    return -f_hz * rr / C


def peak_rate(f_hz, h_km, gamma):
    """Maximum Doppler rate (Hz/s), at closest approach."""
    r = RE + h_km
    n = math.sqrt(MU / r ** 3)
    d0 = math.sqrt(RE * RE + r * r - 2 * RE * r * math.cos(gamma))
    return f_hz * RE * r * n * n * math.cos(gamma) / (C * d0)


def peak_shift_error(f_hz, h_km, gamma, dt):
    """Largest |f(t+dt) - f(t)| over the pass, by direct search."""
    worst = 0.0
    t = -900.0
    while t <= 900.0:
        e = abs(doppler(f_hz, h_km, gamma, t + dt) - doppler(f_hz, h_km, gamma, t))
        worst = max(worst, e)
        t += 0.25
    return worst


print("=" * 78)
print("1. Along-track distance <-> time, circular orbits")
print("   v = sqrt(mu/r); time shift = along-track error / v")
print("=" * 78)
print(f"{'alt km':>7} {'v km/s':>8} {'period min':>11} {'ground km/s':>12} {'s per km':>9} {'km per s':>9}")
for h in (300, 400, 500, 600, 800, 1000, 1200, 1450, 1500):
    v, n, p, vg = circ(h)
    print(f"{h:7d} {v:8.3f} {p:11.2f} {vg:12.3f} {1 / v:9.4f} {v:9.3f}")

print()
print("   Along-track error (km) -> time-of-closest-approach shift (s)")
errs = (0.5, 1, 2, 5, 10, 20, 30, 50, 70, 100, 200, 500, 1000)
print("   alt km | " + " ".join(f"{e:>7g}" for e in errs))
for h in (400, 500, 800, 1450):
    v = circ(h)[0]
    print(f"   {h:6d} | " + " ".join(f"{e / v:7.2f}" for e in errs))

print()
print("=" * 78)
print("2. Peak one-way Doppler rate at closest approach (Hz/s) and the frequency")
print("   error caused by a pure time shift of the whole curve")
print("   rate_max = f*RE*r*n^2*cos(gamma)/(c*d0)")
print("=" * 78)
for f, name in ((145.9e6, "145.9 MHz"), (435.6e6, "435.6 MHz")):
    print(f"   {name}: rows = altitude, columns = maximum elevation of the pass")
    els = (90, 60, 45, 30, 20, 10, 5)
    print("   alt km | " + " ".join(f"{e:>6d}d" for e in els) + "   (Hz/s)")
    for h in (400, 500, 800, 1200, 1450):
        row = []
        for el in els:
            g = gamma_for_max_el(h, el)
            row.append(peak_rate(f, h, g))
        print(f"   {h:6d} | " + " ".join(f"{x:7.1f}" for x in row))
    print()

print("   Largest frequency error over a pass for a time shift dt (direct search),")
print("   500 km altitude, columns = max elevation 90/45/20/10 deg")
for f, name in ((145.9e6, "145.9 MHz"), (435.6e6, "435.6 MHz")):
    print(f"   {name}")
    for dt in (0.02, 0.05, 0.13, 0.5, 1.0, 2.0, 5.0, 10.0, 30.0):
        row = [peak_shift_error(f, 500, gamma_for_max_el(500, el), dt) for el in (90, 45, 20, 10)]
        print(f"     dt={dt:6.2f} s -> " + " ".join(f"{x:8.1f}" for x in row) + "  Hz")

print()
print("   Peak Doppler itself (500 km, overhead), for scale:")
for f, name in ((145.9e6, "145.9 MHz"), (435.6e6, "435.6 MHz")):
    g = gamma_for_max_el(500, 90)
    print(f"     {name}: +/-{abs(doppler(f, 500, g, -600)):.0f} Hz at the horizon side (t=-600 s)")

print()
print("   Along-track error that keeps the peak one-way error under a target,")
print("   overhead pass: ds = target / rate_max * v")
for f, name in ((145.9e6, "145.9 MHz"), (435.6e6, "435.6 MHz")):
    for h in (500, 800, 1450):
        v = circ(h)[0]
        rate = peak_rate(f, h, 0.0)
        cells = []
        for target in (3.125, 6.25, 15.625, 31.25, 62.5):
            dt = target / rate
            cells.append(f"{target:g} Hz: {dt * 1000:5.0f} ms = {dt * v:5.2f} km")
        print(f"     {name} {h:4d} km: " + "; ".join(cells))

print()
print("=" * 78)
print("3. Observer position and clock")
print("=" * 78)
print("   A station displacement ds along the ground track is equivalent to a time")
print("   shift ds / (RE*n) (speed of the sub-satellite point).")
for h in (400, 500, 800, 1450):
    v, n, p, vg = circ(h)
    print(f"     {h:4d} km: sub-satellite speed {vg:.3f} km/s -> 1 km = {1000 / vg:.0f} ms")
print()
print("   Maidenhead cell sizes and worst-case error when the cell centre is used")
print("   (6 char: 5' lon x 2.5' lat; 8 char: 30\" x 15\"; 10 char: 1.25\" x 0.625\")")
km_per_deg = 2 * math.pi * RE / 360.0
vg500 = circ(500)[3]
rate435 = peak_rate(435.6e6, 500, 0.0)
rate145 = peak_rate(145.9e6, 500, 0.0)
print(f"   (time equivalents use the 500 km sub-satellite speed {vg500:.2f} km/s; Hz values are the")
print(f"    overhead-pass peak rates {rate145:.1f} Hz/s at 145.9 MHz and {rate435:.1f} Hz/s at 435.6 MHz)")
for name, lon_deg, lat_deg in (("6-char", 5 / 60, 2.5 / 60), ("8-char", 30 / 3600, 15 / 3600), ("10-char", 1.25 / 3600, 0.625 / 3600)):
    for lat in (0, 30, 45, 60):
        ew = lon_deg * km_per_deg * math.cos(math.radians(lat))
        ns = lat_deg * km_per_deg
        half_diag = 0.5 * math.hypot(ew, ns)
        rms = math.hypot(ew, ns) / math.sqrt(12.0)
        dt = half_diag / vg500
        print(f"     {name:7s} lat {lat:2d}: cell {ew:7.3f} x {ns:6.3f} km, worst {half_diag:6.3f} km, "
              f"rms {rms:6.3f} km -> worst {dt * 1000:7.1f} ms = {dt * rate145:6.2f} / {dt * rate435:6.2f} Hz")
print()
print("   Other position sources (assumed error -> equivalent time, 500 km):")
for name, e in (("GNSS fix, 5 m", 0.005), ("GNSS fix, 10 m", 0.010), ("phone/map click, 50 m", 0.05), ("town centre, 5 km", 5.0)):
    dt = e / vg500
    print(f"     {name:24s}: {dt * 1000:8.2f} ms = {dt * rate435:7.3f} Hz at 435.6 MHz overhead")
print()
print("   Clock error is a time shift one-for-one.  Free-running quartz at X ppm:")
for ppm in (1, 10, 20, 50):
    print(f"     {ppm:3d} ppm -> {ppm * 1e-6 * DAY:6.3f} s/day -> {ppm * 1e-6 * DAY * 7:6.2f} s/week")

print()
print("=" * 78)
print("4. Frames and Earth orientation")
print("=" * 78)
p_per_yr = 5028.796195 / 100.0      # arcsec/yr, IAU general precession in longitude at J2000
eps = math.radians(23.4393)
years = 26.96                        # J2000.0 -> 2026-12-17
m = p_per_yr * math.cos(eps)         # approx. RA component (ignores ~0.1"/yr planetary term)
nn = p_per_yr * math.sin(eps)        # approx. declination component
print(f"   general precession {p_per_yr:.3f}\"/yr x {years} yr = {p_per_yr * years:.0f}\" = {p_per_yr * years / 3600:.3f} deg")
print(f"   RA part ~{m:.2f}\"/yr -> {m * years / 3600:.3f} deg ; Dec part ~{nn:.2f}\"/yr -> {nn * years / 3600:.3f} deg")
for r, label in ((RE + 500, "satellite at 500 km"), (RE, "ground station (equator)")):
    d = r * m * years * ARCSEC
    print(f"     treating TEME as J2000/GCRF: up to {d:5.1f} km displacement for {label}")
print(f"     as a time shift if fully along-track: up to {RE * m * years * ARCSEC / vg500:.1f} s")
yrs21 = 21.6
print(f"   check against a 2021 data set (J2000 -> 2021.6): {m * yrs21 / 3600:.3f} deg -> "
      f"{(RE + 520) * m * yrs21 * ARCSEC:.1f} km at 520 km altitude, equator")
eqeq = 17.2 * math.cos(eps)
print(f"   equation of the equinoxes: up to ~{eqeq:.1f}\" -> {RE * eqeq * ARCSEC * 1000:.0f} m on the ground "
      f"-> {RE * eqeq * ARCSEC / vg500 * 1000:.0f} ms (GAST used in place of GMST)")
omega = 7.2921159e-5
for dut in (0.1, 0.5, 0.9):
    d = RE * omega * dut
    print(f"   UT1-UTC = {dut} s ignored: {d * 1000:5.0f} m at the equator -> up to {d / vg500 * 1000:5.1f} ms"
          f" -> up to {d / vg500 * rate435:5.2f} Hz at 435.6 MHz overhead")
for pm in (0.1, 0.3, 0.5):
    d = RE * pm * ARCSEC
    print(f"   polar motion {pm}\" ignored: {d * 1000:4.1f} m -> {d / vg500 * 1000:4.2f} ms")
print(f"   one mishandled leap second: 1 s = {circ(500)[0]:.2f} km along-track at 500 km")
print("   TLE field quantisation (500 km):")
r500 = RE + 500
print(f"     epoch 1e-8 day = {1e-8 * DAY * 1000:.3f} ms -> {1e-8 * DAY * circ(500)[0] * 1000:.1f} m")
print(f"     angles 1e-4 deg -> {r500 * math.radians(1e-4) * 1000:.1f} m")
print(f"     mean motion 1e-8 rev/day -> {1e-8 * 2 * math.pi * r500 * 1000:.2f} m/day along-track")

print()
print("=" * 78)
print("5. Drag: along-track displacement from a decay rate, and from an unmodelled change")
print("   ds = (3/4) * (adot/a) * v * t^2   (adot = decay of mean altitude, t since epoch)")
print("   after the disturbance ends the accumulated da leaves a drift (3/2)*(da/a)*v")
print("=" * 78)
for h, adot_m in ((510, 38.0), (510, 180.0), (400, 100.0), (400, 500.0), (300, 2000.0)):
    v = circ(h)[0]
    a = RE + h
    k = 0.75 * (adot_m / 1000.0 / a) * v * DAY       # km per day^2
    print(f"   {h} km, decay {adot_m:6.0f} m/day: ds = {k:7.2f} km x t_days^2 "
          f"-> 1 d {k:7.1f} km, 3 d {k * 9:8.1f} km, 7 d {k * 49:9.1f} km")
print()
print("   Storm example (decay 38 -> 180 m/day, one satellite, Parker & Linares 2024; 510 km assumed):")
h = 510
v = circ(h)[0]
a = RE + h
dadot = (180.0 - 38.0) / 1000.0
k = 0.75 * (dadot / a) * v * DAY
for t in (0.5, 1.0, 1.5, 2.0):
    print(f"     unmodelled part after {t:3.1f} d of storm: {k * t * t:6.1f} km = {k * t * t / v:5.2f} s")
da = dadot * 2.0
drift = 1.5 * (da / a) * v * DAY
print(f"     after a 2-day storm: da = {da * 1000:.0f} m -> continuing drift {drift:.1f} km/day = {drift / v:.1f} s/day")
print()
print("   Fractional density error eps over the prediction span scales the drag term:")
print("   error = eps * (ndot/2 [rev/day^2]) * 2*pi*a * t^2")
# Round illustrative values; the measured per-satellite values are in the element-ages output.
for name, h, nd2 in (("417 km, ndot/2 = 1.0e-4", 417, 1.0e-4), ("450 km, 3.0e-4", 450, 3.0e-4),
                     ("550 km, 5.0e-5", 550, 5.0e-5), ("800 km, 3.0e-6", 800, 3.0e-6),
                     ("1450 km, 4.0e-7", 1450, 4.0e-7)):
    a = RE + h
    v = circ(h)[0]
    base = nd2 * 2 * math.pi * a
    cells = []
    for eps_ in (0.15, 0.5, 1.0):
        cells.append(f"eps={eps_:4.2f}: " + "/".join(f"{eps_ * base * t * t:.1f}" for t in (1, 3, 7, 14)))
    print(f"     {name:28s} drag term {base:6.2f} km/day^2 | " + " | ".join(cells) + "  km at 1/3/7/14 d")

print()
print("=" * 78)
print("6. Manoeuvres: along-track drift after an in-track velocity change dv")
print("   drift = 3 * dv * t  (secular term of the Clohessy-Wiltshire solution)")
print("=" * 78)
for dv in (0.001, 0.01, 0.1, 0.5, 1.0, 2.0):
    d = 3 * dv / 1000.0 * DAY
    print(f"   dv = {dv:5.3f} m/s -> {d:8.2f} km/day = {d / 7.66:7.2f} s/day (400 km)")

print()
print("=" * 78)
print("7. Geostationary (QO-100 / Es'hail-2): range-rate scale from small e and i")
print("   radial velocity amplitude ~ e*a*n ; N-S velocity amplitude ~ i*a*n,")
print("   projected on the line of sight by ~ RE*sin(lat)/range")
print("=" * 78)
a_geo = 42164.0
n_geo = 7.2921159e-5
f_up, f_dn = 2400.25e6, 10489.75e6
for e in (0.0002, 0.0005, 0.0008):
    vr = e * a_geo * n_geo * 1000.0
    print(f"   e = {e:.4f}: radial +/-{vr:4.2f} m/s -> {vr / (C * 1000) * f_up:5.1f} Hz up, "
          f"{vr / (C * 1000) * f_dn:5.1f} Hz down, {vr / (C * 1000) * (f_up + f_dn):5.1f} Hz both legs")
lat = 50.0
rng = 38500.0
proj = RE * math.sin(math.radians(lat)) / rng
for inc in (0.02, 0.1, 0.33):
    vns = math.radians(inc) * a_geo * n_geo * 1000.0
    vl = vns * proj
    print(f"   i = {inc:4.2f} deg: N-S +/-{vns:5.2f} m/s, line of sight at {lat:.0f} deg lat +/-{vl:4.2f} m/s -> "
          f"{vl / (C * 1000) * (f_up + f_dn):5.1f} Hz both legs")
for ds in (5.0, 20.0, 50.0):
    dv = ds * n_geo * 1000.0
    print(f"   element error giving a {ds:4.0f} km diurnal position oscillation -> ~{dv:4.2f} m/s -> "
          f"{dv / (C * 1000) * (f_up + f_dn):5.1f} Hz both legs (upper bound: full projection on the line of sight)")
print(f"   peak diurnal Doppler rate for a 100 Hz amplitude: {2 * math.pi / 86164.0 * 100:.4f} Hz/s")

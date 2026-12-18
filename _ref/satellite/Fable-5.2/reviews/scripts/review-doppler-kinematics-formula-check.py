#!/usr/bin/env python3
"""Cross-check of the Doppler formulas cited in review-doppler-kinematics.md.

THEORETICAL calculation, standard library only.  Run:  python3 -I <this file>

Purpose: tabulate the closed-form expressions quoted from the literature and
check them against each other and against published tables.  It is NOT an orbit
propagator and is not the coordinator's full theoretical table.

Assumptions (every number below inherits them unless a section says otherwise):
  * circular orbit, two-body motion, GM = 398600.4418 km^3/s^2
  * spherical Earth, R = 6371.0 km; station at sea level
  * sections A-D, F-J: great-circle pass at constant angular rate w (the
    Ali/Al-Dhahir/Hershey 1998 geometry); Earth rotation ignored (w = w_s)
    unless stated
  * section E: circular orbit in an inertial frame plus a rotating station
    (Earth rotation exact, still spherical Earth, no J2, no drag)
  * first-order (v/c) Doppler unless stated; no atmosphere except section I
"""
import math

GM = 398600.4418      # km^3/s^2
RE = 6371.0           # km
C = 299792.458        # km/s
WE = 7.2921159e-5     # rad/s
K_IONO = 40.3         # m^3/s^2  (phase-path change = -K*STEC/f^2)


def circ(h):
    r = RE + h
    v = math.sqrt(GM / r)
    return r, v, v / r


def gamma_min(h, elmax_deg):
    """Earth-central angle at closest approach for a pass of max elevation."""
    r = RE + h
    th = math.radians(elmax_deg)
    return math.acos(RE / r * math.cos(th)) - th


def gamma_at_el(h, el_deg):
    return gamma_min(h, el_deg)


def derivs(h, gmin, w, t):
    """Slant range and its first three time derivatives, t measured from TCA."""
    r = RE + h
    psi = w * t
    a = RE * r * w * math.cos(gmin)
    rho = math.sqrt(RE * RE + r * r - 2 * RE * r * math.cos(psi) * math.cos(gmin))
    d1 = a * math.sin(psi) / rho
    d2 = a * w * math.cos(psi) / rho - d1 * d1 / rho
    d3 = (-a * w * w * math.sin(psi) / rho - a * w * math.cos(psi) * d1 / rho ** 2
          - 2 * d1 * d2 / rho + d1 ** 3 / rho ** 2)
    return rho, d1, d2, d3


def elev(h, gmin, w, t):
    r = RE + h
    cg = math.cos(w * t) * math.cos(gmin)
    g = math.acos(max(-1.0, min(1.0, cg)))
    return math.degrees(math.atan2(cg - RE / r, math.sin(g)))


def half_duration(h, gmin, w, el_mask_deg):
    g0 = gamma_at_el(h, el_mask_deg)
    x = math.cos(g0) / math.cos(gmin)
    if x > 1.0:
        return 0.0
    return math.acos(x) / w


def pass_extremes(h, elmax_deg, w=None, mask=0.0, step=0.05):
    """max |range-rate|, |accel|, |jerk|, |snap| inside the elevation mask."""
    r, v, ws = circ(h)
    if w is None:
        w = ws
    gmin = gamma_min(h, elmax_deg)
    th = half_duration(h, gmin, w, mask)
    m1 = m2 = m3 = m4 = 0.0
    t3 = 0.0
    n = max(1, int(th / step))
    prev3 = None
    for i in range(n + 1):
        t = i * step
        _, d1, d2, d3 = derivs(h, gmin, w, t)
        m1 = max(m1, abs(d1))
        m2 = max(m2, abs(d2))
        if abs(d3) > m3:
            m3, t3 = abs(d3), t
        if prev3 is not None:
            m4 = max(m4, abs(d3 - prev3) / step)
        prev3 = d3
    return dict(half=th, v1=m1, a=m2, j=m3, tj=t3, s=m4)


def section(title):
    print()
    print("=" * 78)
    print(title)
    print("=" * 78)


# ----------------------------------------------------------------------------
section("A. Circular-orbit basics (no Earth rotation).  beta = range-rate/c.\n"
        "   beta_max(E) = (v/c)(R/r) cos E   [in-plane pass, elevation E]\n"
        "   rate_max    = R v^2 / (r h c)    [overhead pass, at closest approach]")
print("%7s %8s %8s %9s %9s %9s %10s %9s %9s" % (
    "h km", "v km/s", "T min", "ppm@0deg", "ppm@5deg", "ppm@10deg", "ppm/s ovh",
    "vis0 s", "vis10 s"))
ALTS = [400, 500, 550, 600, 800, 1000, 1200, 1500, 5800, 8000, 10000, 35786]
for h in ALTS:
    r, v, ws = circ(h)
    b0 = v * RE / r / C * 1e6
    rate = RE * v * v / (r * h * C) * 1e6
    d0 = 2 * half_duration(h, 0.0, ws, 0.0)
    d10 = 2 * half_duration(h, 0.0, ws, 10.0)
    print("%7d %8.4f %8.2f %9.3f %9.3f %9.3f %10.5f %9.0f %9.0f" % (
        h, v, 2 * math.pi / ws / 60, b0, b0 * math.cos(math.radians(5)),
        b0 * math.cos(math.radians(10)), rate, d0, d10))
print("(35786 km row is a non-rotating-Earth formality only; a geostationary\n"
      " satellite has ~zero range-rate.  MEO rows: Earth rotation is not small.)")

# ----------------------------------------------------------------------------
section("B. Pass extremes against maximum elevation (no Earth rotation).\n"
        "   ppm = 1e-6 of carrier; ppb/s^2 and ppb/s^3 = 1e-9 of carrier.\n"
        "   Multiply ppm by f[MHz] for Hz; ppb by f[MHz]/1000.\n"
        "   'tj' = time from closest approach at which |jerk| peaks.")
print("%6s %6s %8s %8s %9s %10s %7s %10s" % (
    "h km", "elmax", "vis0 s", "ppm max", "ppm/s", "ppb/s^2", "tj s", "ppb/s^3"))
for h in (400, 500, 600, 800, 1000, 1200, 1500):
    for el in (10, 20, 30, 45, 60, 90):
        e = pass_extremes(h, el)
        print("%6d %6d %8.0f %8.3f %9.5f %10.4f %7.1f %10.5f" % (
            h, el, 2 * e["half"], e["v1"] / C * 1e6, e["a"] / C * 1e6,
            e["j"] / C * 1e9, e["tj"], e["s"] / C * 1e9))

print()
print("B2. Same, in Hz for an overhead (90 deg) pass, one hop:")
print("%6s %9s | %9s %9s %10s %11s" % ("h km", "f MHz", "max Hz", "Hz/s", "Hz/s^2", "Hz/s^3"))
for h in (400, 500, 800, 1200, 1500):
    e = pass_extremes(h, 90)
    for f in (145.9, 435.0):
        print("%6d %9.1f | %9.0f %9.2f %10.4f %11.5f" % (
            h, f, e["v1"] / C * f * 1e6, e["a"] / C * f * 1e6,
            e["j"] / C * f * 1e6, e["s"] / C * f * 1e6))

# ----------------------------------------------------------------------------
section("C. Magnitude table: max one-hop Doppler (kHz, at 0 deg elevation,\n"
        "   in-plane pass) and max rate (Hz/s, overhead pass).  No rotation.")
FREQS = [29.45, 145.9, 435.0, 1268.0, 2400.0, 10490.0]
print("%7s " % "h km" + " ".join("%13s" % ("%.2f MHz" % f) for f in FREQS))
for h in (400, 550, 800, 1200, 1500, 5800, 8000, 10000):
    r, v, ws = circ(h)
    b0 = v * RE / r / C
    rate = RE * v * v / (r * h * C)
    print("%7d " % h + " ".join("%6.2f/%6.1f" % (b0 * f * 1e3, rate * f * 1e6) for f in FREQS))
print("(each cell: +-kHz / Hz/s)")

# ----------------------------------------------------------------------------
section("D. Comparison with published tables")
print("3GPP TR 38.811 V15.1.0 Table 5.3.4.3.2-7 (2 GHz, UE in orbital plane):")
for h, pk, pr in ((600, 48.0, 544.0), (1500, 40.0, 180.0), (10000, 15.0, 6.0)):
    r, v, ws = circ(h)
    mk = v * RE / r / C * 2e9 / 1e3
    mk10 = mk * math.cos(math.radians(10))
    mr = RE * v * v / (r * h * C) * 2e9
    print("  h=%5d km: published +-%.0f kHz, %.0f Hz/s | formula %.2f kHz @0deg, "
          "%.2f kHz @10deg, %.1f Hz/s  (ratio %.3f, %.3f)" % (
              h, pk, pr, mk, mk10, mr, pk / mk, pr / mr))
print("3GPP TR 38.821 figures as quoted second-hand (24 ppm, 0.27 ppm/s at 600 km;"
      " 21 ppm, 0.13 ppm/s at 1200 km):")
for h, pp, pr in ((600, 24.0, 0.27), (1200, 21.0, 0.13)):
    r, v, ws = circ(h)
    print("  h=%5d km: formula %.2f ppm @0deg, %.2f ppm @10deg, %.4f ppm/s" % (
        h, v * RE / r / C * 1e6, v * RE / r / C * 1e6 * math.cos(math.radians(10)),
        RE * v * v / (r * h * C) * 1e6))
print("VK3JED 'A Closeup of Doppler Shift' Table 1 (800 km):")
r, v, ws = circ(800)
b0 = v * RE / r / C
for f, pub in ((21.28, 0.477), (29.4, 0.659), (145.9, 3.27), (435.07, 9.76),
               (1269.0, 28.5), (2401.0, 53.8), (10250.0, 230.0)):
    print("  %9.2f MHz: published +-%.3f kHz | formula %.3f kHz (ratio %.3f)" % (
        f, pub, b0 * f * 1e3, pub / (b0 * f * 1e3)))
print("WA4SCA, AMSAT Journal Jul/Aug 2010, Table 1 (circular orbits):")
for h, row in ((800, (3.0, 9.0, 26.2, 49.6)), (1500, (2.9, 8.6, 25.0, 47.3)),
               (8000, (2.1, 6.4, 18.5, 35.0))):
    r, v, ws = circ(h)
    b0 = v * RE / r / C
    out = []
    for f, pub in zip((145.9, 436.0, 1280.0, 2401.0), row):
        out.append("%.1f vs %.2f" % (pub, b0 * f * 1e3))
    print("  h=%5d km (published vs formula, kHz): %s ; published/(v/c*f) = %.3f, R/r = %.3f" % (
        h, "; ".join(out), row[0] / (v / C * 145.9 * 1e3), RE / r))
print("Sputnik 1 (Guier & Weiffenbach): audio tone ~1500 -> ~500 Hz at 20 MHz "
      "= +-500 Hz = +-%.1f ppm" % (500 / 20e6 * 1e6))

# ----------------------------------------------------------------------------
section("E. Earth rotation: exact circular-orbit/rotating-station simulation\n"
        "   against the Ali et al. closed form with w_F = w_s - w_E cos(i).\n"
        "   errA  = max |beta_true - beta_Ali| over elevation >= 0 (ppm)\n"
        "   errA10= same over elevation >= 10 deg\n"
        "   asym  = max |beta_true(+tau) + beta_true(-tau)| about TCA (ppm)\n"
        "   'wTCA' variants use w = |v_ECEF|/r evaluated at closest approach.")


def sim_case(name, h, inc_deg, lat_deg, targets=(15, 30, 60, 85), raan_step=1.0):
    r, v, ws = circ(h)
    inc = math.radians(inc_deg)
    lat = math.radians(lat_deg)
    ci, si = math.cos(inc), math.sin(inc)
    cl, sl = math.cos(lat), math.sin(lat)
    period = 2 * math.pi / ws
    dt = 2.0 if h < 3000 else 10.0

    def state(t, raan):
        u = ws * t
        cu, su = math.cos(u), math.sin(u)
        co, so = math.cos(raan), math.sin(raan)
        x = r * (cu * co - su * so * ci)
        y = r * (cu * so + su * co * ci)
        z = r * su * si
        vx = r * ws * (-su * co - cu * so * ci)
        vy = r * ws * (-su * so + cu * co * ci)
        vz = r * ws * cu * si
        lam = WE * t
        sx, sy, sz = RE * cl * math.cos(lam), RE * cl * math.sin(lam), RE * sl
        dx, dy, dz = x - sx, y - sy, z - sz
        rho = math.sqrt(dx * dx + dy * dy + dz * dz)
        rdot = (dx * (vx + WE * sy) + dy * (vy - WE * sx) + dz * vz) / rho
        sinel = (dx * sx + dy * sy + dz * sz) / (rho * RE)
        vex, vey, vez = vx + WE * y, vy - WE * x, vz
        vecef = math.sqrt(vex * vex + vey * vey + vez * vez)
        return rho, rdot, math.degrees(math.asin(sinel)), vecef

    passes = []
    nra = int(360 / raan_step)
    for k in range(nra):
        raan = math.radians(k * raan_step)
        t = 0.0
        _, prev, _, _ = state(t, raan)
        while t < period:
            t2 = t + dt
            _, cur, el, _ = state(t2, raan)
            if prev < 0.0 <= cur and el > 8.0:
                lo, hi = t, t2
                for _ in range(50):
                    mid = 0.5 * (lo + hi)
                    if state(mid, raan)[1] < 0:
                        lo = mid
                    else:
                        hi = mid
                tca = 0.5 * (lo + hi)
                passes.append((state(tca, raan)[2], raan, tca))
            prev = cur
            t = t2
    wf = ws - WE * ci
    print()
    print("%s: h=%g km, i=%g deg, station lat %g deg; w_E/w_s=%.4f; Ali w_F/w_s=%.4f; "
          "%d passes found" % (name, h, inc_deg, lat_deg, WE / ws, wf / ws, len(passes)))
    print("  %6s %8s %8s %8s %8s %8s %9s %9s %9s %9s" % (
        "elmax", "errA", "errA10", "errTCA", "asym", "ppm max", "rate true", "rate Ali",
        "rate wTCA", "rate w_s"))
    worst = dict(errA=0.0, errA10=0.0, asym=0.0, bmax=0.0, rate=0.0, errT=0.0)
    chosen = {}
    for tg in targets:
        best = min(passes, key=lambda p: abs(p[0] - tg)) if passes else None
        if best:
            chosen[tg] = best
    rows = []
    for p in passes:
        elmax, raan, tca = p
        gmin = gamma_min(h, elmax)
        vecef = state(tca, raan)[3]
        wt = vecef / r
        errA = errA10 = asym = bmax = errT = 0.0
        tau = 0.0
        step = 2.0 if h < 3000 else 10.0
        while True:
            rp = state(tca + tau, raan)
            rm = state(tca - tau, raan)
            if rp[2] < 0.0 and rm[2] < 0.0:
                break
            bA = derivs(h, gmin, wf, tau)[1] / C * 1e6
            bT = derivs(h, gmin, wt, tau)[1] / C * 1e6
            for sgn, st in ((1, rp), (-1, rm)):
                if st[2] >= 0.0:
                    bt = st[1] / C * 1e6
                    errA = max(errA, abs(bt - sgn * bA))
                    errT = max(errT, abs(bt - sgn * bT))
                    bmax = max(bmax, abs(bt))
                    if st[2] >= 10.0:
                        errA10 = max(errA10, abs(bt - sgn * bA))
            if rp[2] >= 0.0 and rm[2] >= 0.0:
                asym = max(asym, abs(rp[1] + rm[1]) / C * 1e6)
            tau += step
            if tau > period:
                break
        rate_true = (state(tca + 0.5, raan)[1] - state(tca - 0.5, raan)[1]) / C * 1e6
        rate_ali = derivs(h, gmin, wf, 0.0)[2] / C * 1e6
        rate_wt = derivs(h, gmin, wt, 0.0)[2] / C * 1e6
        rate_ws = derivs(h, gmin, ws, 0.0)[2] / C * 1e6
        worst["errA"] = max(worst["errA"], errA)
        worst["errA10"] = max(worst["errA10"], errA10)
        worst["errT"] = max(worst["errT"], errT)
        worst["asym"] = max(worst["asym"], asym)
        worst["bmax"] = max(worst["bmax"], bmax)
        worst["rate"] = max(worst["rate"], rate_true)
        rows.append((p, errA, errA10, errT, asym, bmax, rate_true, rate_ali, rate_wt, rate_ws))
    for tg in targets:
        if tg not in chosen:
            continue
        for row in rows:
            if row[0] is chosen[tg]:
                print("  %6.1f %8.4f %8.4f %8.4f %8.4f %8.3f %9.5f %9.5f %9.5f %9.5f" % (
                    (row[0][0],) + row[1:]))
    print("  worst over all passes: errA=%.4f ppm, errA10=%.4f ppm, errTCA=%.4f ppm, "
          "asym=%.4f ppm, max beta=%.3f ppm, max rate=%.5f ppm/s" % (
              worst["errA"], worst["errA10"], worst["errT"], worst["asym"],
              worst["bmax"], worst["rate"]))
    print("  (1 ppm = 145.9 Hz at 145.9 MHz, 435 Hz at 435 MHz)")


sim_case("Ali et al. example", 1000, 53.0, 39.0)
sim_case("ISS-like", 420, 51.6, 45.0)
sim_case("Sun-synchronous 500", 500, 97.4, 45.0)
sim_case("Sun-synchronous 800", 800, 98.6, 45.0)
sim_case("Sun-synchronous 600 (3GPP altitude)", 600, 97.8, 0.0)
sim_case("LEO 1450 (AO-7-like)", 1450, 101.7, 45.0)
sim_case("MEO 5800 (GreenCube-like)", 5800, 70.2, 45.0, raan_step=2.0)

# ----------------------------------------------------------------------------
section("F. Linear (bent-pipe) transponder, first order.\n"
        "   bA = uplink range-rate/c (station A -> satellite), bB = downlink.\n"
        "   non-inverting: f_rx = f_d0 - (f_u bA + f_d0 bB)\n"
        "   inverting:     f_rx = f_d0 + (f_u bA - f_d0 bB)\n"
        "   'loop' = same station hears itself (bA = bB); 'bound' = bA, bB of\n"
        "   worst signs, both at the 0 deg horizon value (limit of mutual\n"
        "   visibility, not a typical case).\n"
        "   Rates: the range acceleration is >= 0 on both hops while the\n"
        "   satellite is above the horizon, so the two hop rates have the same\n"
        "   sign.  Non-inverting: rates add, bound (f_u+f_d)*rate_max (stations\n"
        "   co-located).  Inverting: rates subtract, bound max(f_u,f_d)*rate_max\n"
        "   (one station at closest approach, the other far from it).")
MODES = [("V/U inverting", 145.9, 435.0, True),
         ("U/V inverting", 435.0, 145.9, True),
         ("AO-7 Mode A 2m/10m non-inv", 145.9, 29.45, False),
         ("L/U inverting (assumed)", 1268.0, 435.0, True)]
print("%-28s %6s %10s %10s %11s %12s" % ("mode", "h km", "loop kHz", "bound kHz",
                                         "loop Hz/s", "bound Hz/s"))
for name, fu, fd, inv in MODES:
    for h in (500, 800, 1200, 1450):
        r, v, ws = circ(h)
        b0 = v * RE / r / C
        rate = RE * v * v / (r * h * C)
        loop = abs(fd - fu) if inv else (fd + fu)
        rbound = max(fu, fd) if inv else (fu + fd)
        print("%-28s %6d %10.2f %10.2f %11.1f %12.1f" % (
            name, h, loop * b0 * 1e3, (fu + fd) * b0 * 1e3, loop * rate * 1e6,
            rbound * rate * 1e6))

print()
print("F2. Two stations on the same ground track, B ahead of A by D km "
      "(both overhead passes), h = 800 km, V/U inverting (145.9 up, 435.0 down).")
print("    Mutual window: both elevations >= 5 deg.  dT0 = time of zero net "
      "Doppler minus TCA of A; TCA_B - TCA_A also shown.")
print("%8s %10s %12s %12s %12s %10s %10s" % (
    "D km", "window s", "net min Hz", "net max Hz", "max |Hz/s|", "dT0 s", "TCA_B-A"))
h = 800
r, v, ws = circ(h)
for inv, fu, fd, label in ((True, 145.9e6, 435.0e6, "V/U inv"),
                           (True, 435.0e6, 145.9e6, "U/V inv"),
                           (False, 145.9e6, 29.45e6, "2m/10m non-inv")):
    print("  -- %s" % label)
    for dkm in (0, 250, 500, 1000, 2000, 3000, 4000):
        off = dkm / RE / ws
        t = -1200.0
        lo = hi = None
        mxr = 0.0
        t0 = None
        prev = None
        n = 0
        while t <= 1200.0 + off:
            ea = elev(h, 0.0, ws, t)
            eb = elev(h, 0.0, ws, t - off)
            if ea >= 5.0 and eb >= 5.0:
                ba = derivs(h, 0.0, ws, t)[1] / C
                bb = derivs(h, 0.0, ws, t - off)[1] / C
                net = (fu * ba - fd * bb) if inv else -(fu * ba + fd * bb)
                lo = net if lo is None else min(lo, net)
                hi = net if hi is None else max(hi, net)
                if prev is not None:
                    mxr = max(mxr, abs(net - prev[1]) / (t - prev[0]))
                    if prev[1] * net <= 0 and t0 is None:
                        t0 = t
                prev = (t, net)
                n += 1
            else:
                prev = None
            t += 0.5
        if n == 0:
            print("%8d %10s" % (dkm, "none"))
        else:
            print("%8d %10.0f %12.0f %12.0f %12.1f %10s %10.1f" % (
                dkm, n * 0.5, lo, hi, mxr, ("%.1f" % t0) if t0 is not None else "-", off))

print()
print("F3. QO-100 (geostationary, non-inverting, 2400.25 up / 10489.75 down).")
for ppb_pp in (5.0,):
    print("  measured beacon Doppler %.1f ppb peak-to-peak (Estevez 2019, one "
          "station): %.1f Hz p-p at 10489.75 MHz; if a user path had the same "
          "range-rate amplitude on both hops: +-%.1f Hz net, max slew %.2e Hz/s "
          "(24 h sinusoid)" % (
              ppb_pp, ppb_pp * 1e-9 * 10489.75e6,
              ppb_pp / 2 * 1e-9 * (2400.25e6 + 10489.75e6),
              ppb_pp / 2 * 1e-9 * (2400.25e6 + 10489.75e6) * 2 * math.pi / 86164.0))
print("  TR 38.811 GEO examples scale: 0.25-2.25 Hz at 2 GHz = %.2f-%.2f ppb" % (
    0.25 / 2e9 * 1e9, 2.25 / 2e9 * 1e9))

# ----------------------------------------------------------------------------
section("G. Time-scale (signal compression/stretch) and delay.\n"
        "   Received time scale = (1 - range-rate/c) per hop; the audio tone\n"
        "   lattice and the symbol clock scale by the same factor.")
print("%6s %10s %10s %11s %11s %11s" % (
    "h km", "delay ovh", "delay 0deg", "ms change", "us/s max", "Hz/3kHz"))
for h in (400, 500, 800, 1200, 1500):
    r, v, ws = circ(h)
    smax = math.sqrt(r * r - RE * RE)
    b0 = v * RE / r / C
    print("%6d %8.2f ms %8.2f ms %11.2f %11.2f %11.4f" % (
        h, h / C * 1e3, smax / C * 1e3, (smax - h) / C * 1e3, b0 * 1e6, 3000 * b0))
print("(two hops: delays and their changes add; the time-scale factors multiply,"
      " i.e. bA + bB for both transponder types to first order.)")
print()
print("Timing slip of a signal of duration T at constant beta (worst case, 800 km):")
r, v, ws = circ(800)
b0 = v * RE / r / C
for T in (0.16, 5.0, 13.0, 60.0, 300.0):
    print("  T=%6.2f s: slip %8.1f us one hop, %8.1f us two hops (bound)" % (
        T, b0 * T * 1e6, 2 * b0 * T * 1e6))
print("Narrowband (pure frequency shift) criterion |beta|*B*T << 1:")
for B in (6.25, 62.5, 500.0, 3000.0):
    print("  B=%7.2f Hz: beta*B*T = 0.1 at T = %9.1f s (one hop, beta=%.1f ppm)" % (
        B, 0.1 / (b0 * B), b0 * 1e6))
print("Differential Doppler across a passband (one hop, beta max at 800 km):")
for B in (6.25, 3000.0, 30000.0, 60000.0, 250000.0):
    print("  %9.2f Hz wide: %8.4f Hz" % (B, B * b0))

# ----------------------------------------------------------------------------
section("H. Second-order and relativistic terms (fractional, and Hz).")
PHI0 = 6.969290134e-10   # geoid potential / c^2 (Ashby 2003; IAU value)
GMm = GM * 1e9           # m^3/s^2
cm = C * 1e3
print("%6s %12s %12s %12s | %9s %9s | %10s %10s" % (
    "h km", "v^2/2c^2", "grav", "net clock", "Hz@145.9", "Hz@435", "beta^2", "Hz@435"))
for h in (400, 500, 800, 1200, 1500, 5800, 20200):
    r, v, ws = circ(h)
    td = (v / C) ** 2 / 2
    net = PHI0 - 1.5 * GMm / ((r * 1e3) * cm * cm)   # Ashby: -3GM/2ac^2 + Phi0/c^2
    grav = net + td
    b0 = v * RE / r / C
    print("%6d %12.3e %12.3e %12.3e | %9.4f %9.4f | %10.3e %10.4f" % (
        h, td, grav, net, net * 145.9e6, net * 435e6, b0 * b0, b0 * b0 * 435e6))
print("(net clock = fractional offset of an orbiting oscillator seen from the"
      " geoid, circular orbit, negative = runs slow; beta^2 = size of the"
      " second-order kinematic term at the horizon, which is also the size of the"
      " two-hop cross term bA*bB.)")

# ----------------------------------------------------------------------------
section("I. Atmospheric contributions (single hop).\n"
        "   Ionosphere: df = +K/(c f) * dSTEC/dt, K = 40.3 m^3/s^2 (first order).\n"
        "   Geometric part: thin shell at 350 km, STEC = VTEC*M(E),\n"
        "   M = 1/sqrt(1-(R cosE/(R+350))^2); satellite assumed above the shell\n"
        "   and VTEC taken as the content below the satellite (an assumption).")
for f in (29.45e6, 145.9e6, 435e6, 1268e6, 2400e6):
    print("  %8.2f MHz: %8.4f Hz per (TECU/s); phase-path %9.2f m per TECU" % (
        f / 1e6, K_IONO * 1e16 / (cm * f), K_IONO * 1e16 / f ** 2))
print("  check (Ohta et al. 1998): 150/400 MHz differential constant = %.3e "
      "cycles per el/m^2" % (K_IONO / (cm * 149.988e6) * (1 - (149.988 / 399.968) ** 2)))
print("  check (ITU-R P.531-14, 0.7e16 el/m^2/s <-> 0.11 m/s): implies f = %.2f GHz" % (
    math.sqrt(K_IONO * 0.7e16 / 0.11) / 1e9))


def mshell(el_deg, hs=350.0):
    x = RE * math.cos(math.radians(el_deg)) / (RE + hs)
    return 1.0 / math.sqrt(1 - x * x)


print()
print("  Geometric dSTEC/dt per unit VTEC over a pass (elevation >= 5 deg):")
print("  %6s %6s %14s %16s" % ("h km", "elmax", "max 1/s (x1e-3)", "max 1/s^2 (x1e-5)"))
geo = {}
for h in (500, 800, 1200):
    r, v, ws = circ(h)
    for el in (30, 90):
        gmin = gamma_min(h, el)
        th = half_duration(h, gmin, ws, 5.0)
        step = 0.5
        ms = [mshell(elev(h, gmin, ws, i * step)) for i in range(int(th / step) + 1)]
        d1 = [(ms[i + 1] - ms[i - 1]) / (2 * step) for i in range(1, len(ms) - 1)]
        d2 = [(ms[i + 1] - 2 * ms[i] + ms[i - 1]) / step ** 2 for i in range(1, len(ms) - 1)]
        geo[(h, el)] = (max(abs(x) for x in d1), max(abs(x) for x in d2))
        print("  %6d %6d %14.3f %16.3f" % (h, el, geo[(h, el)][0] * 1e3, geo[(h, el)][1] * 1e5))
print()
print("  Resulting geometric ionospheric Doppler, 800 km overhead pass:")
print("  %10s %12s %10s %10s %12s %12s" % (
    "VTEC TECU", "TECU/s", "Hz@145.9", "Hz@435", "Hz/s@145.9", "Hz/s@435"))
g1, g2 = geo[(800, 90)]
for vt in (5, 10, 30, 60, 100):
    print("  %10d %12.4f %10.3f %10.3f %12.5f %12.5f" % (
        vt, vt * g1, vt * g1 * K_IONO * 1e16 / (cm * 145.9e6),
        vt * g1 * K_IONO * 1e16 / (cm * 435e6),
        vt * g2 * K_IONO * 1e16 / (cm * 145.9e6), vt * g2 * K_IONO * 1e16 / (cm * 435e6)))
print()
print("  Structure crossed by the moving ray (assumed inputs, see review text):")
print("  pierce-point speed ~ v*350/h: 500 km %.1f km/s, 800 km %.1f km/s, 1200 km %.1f km/s" % (
    circ(500)[1] * 350 / 500, circ(800)[1] * 350 / 800, circ(1200)[1] * 350 / 1200))
vip = circ(800)[1] * 350 / 800
print("  %-44s %9s %9s %9s %11s" % ("case (800 km satellite)", "TECU/s", "Hz@145.9", "Hz@435", "Hz/s@145.9"))
for label, amp, lam in (("MSTID, 0.5 TECU amplitude, 200 km wavelength", 0.5, 200.0),
                        ("TID per Ohta 1998: 3 TECU, 750 km wavelength", 3.0, 750.0),
                        ("LSTID storm, 10 TECU, 1500 km wavelength", 10.0, 1500.0)):
    k = 2 * math.pi * vip / lam
    print("  %-44s %9.3f %9.2f %9.2f %11.4f" % (
        label, amp * k, amp * k * K_IONO * 1e16 / (cm * 145.9e6),
        amp * k * K_IONO * 1e16 / (cm * 435e6), amp * k * k * K_IONO * 1e16 / (cm * 145.9e6)))
for label, grad in (("gradient 2 TECU/100 km (quiet mid-latitude)", 0.02),
                    ("gradient 10 TECU/100 km (anomaly crest/storm)", 0.10),
                    ("gradient 50 TECU/100 km (depletion wall)", 0.50)):
    rate = grad * vip
    print("  %-44s %9.3f %9.2f %9.2f %11s" % (
        label, rate, rate * K_IONO * 1e16 / (cm * 145.9e6),
        rate * K_IONO * 1e16 / (cm * 435e6), "-"))
print("  ITU-R P.531-14 observed maximum 0.7 TECU/s: %.2f Hz at 145.9 MHz, %.2f Hz at 435 MHz" % (
    0.7 * K_IONO * 1e16 / (cm * 145.9e6), 0.7 * K_IONO * 1e16 / (cm * 435e6)))

print()
print("  Troposphere (non-dispersive): excess path = ZTD * m(E),"
      " m(E) = 1.001/sqrt(0.002001 + sin^2 E) (assumed mapping form),"
      " ZTD = 2.3 m (Hopfield 1972 dry zenith value) and 2.6 m (with a wet allowance).")
print("  %6s %6s %12s %12s %10s %10s" % ("h km", "E deg", "m/s (2.3 m)", "x1e-9", "Hz@145.9", "Hz@435"))


def mtrop(el_deg):
    s = math.sin(math.radians(el_deg))
    return 1.001 / math.sqrt(0.002001 + s * s)


for h in (500, 800):
    r, v, ws = circ(h)
    th = half_duration(h, 0.0, ws, 1.0)
    for etg in (2, 5, 10, 20, 45):
        # find time at which elevation = etg on the overhead pass
        lo, hi = 0.0, th
        for _ in range(60):
            mid = 0.5 * (lo + hi)
            if elev(h, 0.0, ws, mid) > etg:
                lo = mid
            else:
                hi = mid
        t = 0.5 * (lo + hi)
        de = 0.25
        dm = (mtrop(elev(h, 0.0, ws, t + de)) - mtrop(elev(h, 0.0, ws, t - de))) / (2 * de)
        vel = 2.3 * dm
        print("  %6d %6d %12.4f %12.3f %10.4f %10.4f" % (
            h, etg, vel, vel / (cm) * 1e9, vel / cm * 145.9e6, vel / cm * 435e6))
print("  (sign: the troposphere steepens the S-curve; the ionosphere flattens it.)")

# ----------------------------------------------------------------------------
section("J. Sensitivity of a predicted one-hop Doppler curve (no rotation).\n"
        "   dt  : timing/along-track error, error = rate * dt (max at TCA)\n"
        "   dx  : cross-track shift of the ground track by dx km\n"
        "   dh  : altitude error (geometry only, same angular rate)\n"
        "   Values are max |error| over elevation >= 5 deg, in ppm and Hz.")
print("%6s %6s | %10s %10s | %10s %10s | %10s %10s" % (
    "h km", "elmax", "1 s: ppm", "Hz@435", "1 km x:ppm", "Hz@435", "1 km h:ppm", "Hz@435"))
for h in (500, 800, 1200):
    r, v, ws = circ(h)
    for el in (15, 30, 60, 90):
        gmin = gamma_min(h, el)
        th = half_duration(h, gmin, ws, 5.0)
        e_t = e_x = e_h = 0.0
        t = -th
        while t <= th:
            b = derivs(h, gmin, ws, t)[1]
            e_t = max(e_t, abs(derivs(h, gmin, ws, t + 1.0)[1] - b))
            e_x = max(e_x, abs(derivs(h, abs(gmin + 1.0 / RE), ws, t)[1] - b),
                      abs(derivs(h, abs(gmin - 1.0 / RE), ws, t)[1] - b))
            e_h = max(e_h, abs(derivs(h + 1.0, gmin, ws, t)[1] - b))
            t += 0.5
        print("%6d %6d | %10.4f %10.1f | %10.4f %10.2f | %10.4f %10.2f" % (
            h, el, e_t / C * 1e6, e_t / C * 435e6, e_x / C * 1e6, e_x / C * 435e6,
            e_h / C * 1e6, e_h / C * 435e6))
print()
print("Along-track position error equivalent: 1 s = %.2f km (500 km), %.2f km (800 km) "
      "along the orbit" % (circ(500)[1], circ(800)[1]))
print("Frequency reference: 0.5 ppm = %.0f Hz at 145.9 MHz, %.0f Hz at 435 MHz; "
      "two independent +-0.5 ppm stations through a V/U transponder: up to %.0f Hz" % (
          0.5 * 145.9, 0.5 * 435.0, 0.5 * (145.9 + 435.0)))
print("Hopfield 1972 Fig. 8 check (residuals scaled to 300 MHz): section I value at "
      "5 deg, 800 km -> %.2f Hz at 300 MHz" % (0.2652 / cm * 300e6))
print("Light-time: evaluating range-rate at reception instead of emission time "
      "shifts the curve by <= %.1f ms (800 km, horizon), i.e. <= %.2f Hz at 435 MHz "
      "at the peak rate" % (
          math.sqrt((RE + 800) ** 2 - RE ** 2) / C * 1e3,
          math.sqrt((RE + 800) ** 2 - RE ** 2) / C *
          RE * circ(800)[1] ** 2 / ((RE + 800) * 800 * C) * 435e6))

# ----------------------------------------------------------------------------
section("K. Elliptical (HEO, Molniya-type) illustration.  ASSUMED apsides, not a\n"
        "   specific satellite's published elements.  Two-body, no Earth rotation.\n"
        "   v_r = sqrt(GM/p) e sin(nu), v_t = sqrt(GM/p)(1 + e cos(nu)).\n"
        "   'sub' = station at the sub-satellite point (range-rate = v_r);\n"
        "   'limb' = in-plane station on the horizon, worst sign:\n"
        "            |v_r| cos(eta) + v_t sin(eta), sin(eta) = R/r.")
for label, hp, ha in (("1000 x 58800 km (assumed)", 1000.0, 58800.0),
                      ("2500 x 36300 km (assumed)", 2500.0, 36300.0),
                      ("4000 x 35500 km (assumed)", 4000.0, 35500.0)):
    rp, ra = RE + hp, RE + ha
    a = 0.5 * (rp + ra)
    e = (ra - rp) / (ra + rp)
    p = a * (1 - e * e)
    k = math.sqrt(GM / p)
    print()
    print("%s: a=%.0f km, e=%.4f, period %.2f h, v_perigee=%.3f km/s, v_apogee=%.3f km/s" % (
        label, a, e, 2 * math.pi * math.sqrt(a ** 3 / GM) / 3600, k * (1 + e), k * (1 - e)))
    print("  %6s %9s %9s %9s %10s %10s %11s %11s" % (
        "nu deg", "alt km", "sub ppm", "limb ppm", "limb@145.9", "limb@435", "limb@2400", "sub@435"))
    for nu in (0, 30, 60, 90, 120, 150, 170, 180):
        x = math.radians(nu)
        rr = p / (1 + e * math.cos(x))
        vr = k * e * math.sin(x)
        vt = k * (1 + e * math.cos(x))
        se = RE / rr
        limb = abs(vr) * math.sqrt(1 - se * se) + vt * se
        print("  %6d %9.0f %9.3f %9.3f %8.2fkHz %8.2fkHz %9.2fkHz %9.2fkHz" % (
            nu, rr - RE, vr / C * 1e6, limb / C * 1e6, limb / C * 145.9e3,
            limb / C * 435e3, limb / C * 2400e3, vr / C * 435e3))
print()
print("(Earth rotation adds up to +-%.2f ppm for an equatorial station and matters"
      " most near apogee, where the other terms are small.)" % (WE * RE / C * 1e6))

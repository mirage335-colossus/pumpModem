#!/usr/bin/env python3
"""THEORETICAL sensitivity calculation for the review
"review-orbit-refinement-from-measurements.md".

What it computes (all values are [derived] from the stated inputs, not
measurements):

 1. Pass geometry for a circular orbit over a spherical Earth: slant range,
    range rate, range acceleration, Doppler and Doppler rate at the amateur
    satellite bands, and the round-trip delay.
 2. Cramer-Rao style covariance of a small parameter set fitted to one pass of
    one-way (beacon) Doppler at one station:
        t0  along-track time bias of the prediction            [s]
        f0  constant frequency offset (beacon + receiver)      [Hz]
        x   cross-track ground offset of the track             [km]
        f1  linear frequency drift over the pass               [Hz/s]
        h   orbit height (radial error)                        [km]
    for several observation windows, so that "how much of a pass fixes the
    time bias" can be read off.
 3. The single-tone frequency Cramer-Rao bound against C/N0 and coherent
    time (Rife & Boorstyn 1974 form, written for continuous observation).
 4. Tone-ranging thermal-noise error from DSN 810-005 module 214 eq. (85)
    with A_c = R_1 = 1, applied to audio-band tones, and the time-bias
    information carried by one range measurement.
 5. Net Doppler of a signal looped through a frequency-translating
    transponder (inverting and non-inverting).

Assumptions and limits:
  * circular orbit, spherical Earth of radius 6371 km, Earth rotation and
    station motion ignored (changes pass duration and Doppler by a few per
    cent and removes the weak left/right asymmetry; adequate for
    sensitivities, not for prediction);
  * no ionosphere or troposphere;
  * white Gaussian frequency noise of standard deviation sigma_f on
    independent samples at 1 sample per second.  Results scale linearly with
    sigma_f and with 1/sqrt(sample rate);
  * the covariance is the local linear (Fisher) bound.  It says nothing about
    acquisition, outliers, or a real estimator's threshold.

Standard library only.  Run:  python3 -I <this file>
"""
import math

MU = 398600.4418      # km^3/s^2
RE = 6371.0           # km
C = 299792.458        # km/s


# ---------------------------------------------------------------- geometry
def mean_motion(h):
    a = RE + h
    return math.sqrt(MU / a ** 3)


def psi_for_max_el(h, el_deg):
    """Central angle between station and orbit plane giving this max elevation."""
    a = RE + h
    el = math.radians(el_deg)
    return math.acos(RE * math.cos(el) / a) - el


def state(t, h, psi0, t0=0.0):
    """Return (range km, range rate km/s, elevation deg) at time t [s]."""
    a = RE + h
    n = mean_motion(h)
    th = n * (t - t0)
    cosg = math.cos(psi0) * math.cos(th)
    rho = math.sqrt(RE * RE + a * a - 2.0 * RE * a * cosg)
    rdot = RE * a * math.cos(psi0) * math.sin(th) * n / rho
    el = math.degrees(math.asin((a * cosg - RE) / rho))
    return rho, rdot, el


def half_duration(h, psi0, el_min_deg):
    """Time from TCA to the el_min crossing (bisection)."""
    lo, hi = 0.0, math.pi / mean_motion(h) / 2.0
    if state(0.0, h, psi0)[2] < el_min_deg:
        return 0.0
    for _ in range(80):
        mid = 0.5 * (lo + hi)
        if state(mid, h, psi0)[2] > el_min_deg:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi)


def range_accel(t, h, psi0):
    d = 0.05
    return (state(t + d, h, psi0)[1] - state(t - d, h, psi0)[1]) / (2 * d)


# ---------------------------------------------------------------- linear algebra
def invert(m):
    n = len(m)
    a = [row[:] + [1.0 if i == j else 0.0 for j in range(n)] for i, row in enumerate(m)]
    for c in range(n):
        p = max(range(c, n), key=lambda r: abs(a[r][c]))
        a[c], a[p] = a[p], a[c]
        piv = a[c][c]
        a[c] = [v / piv for v in a[c]]
        for r in range(n):
            if r != c:
                f = a[r][c]
                if f != 0.0:
                    a[r] = [v - f * w for v, w in zip(a[r], a[c])]
    return [row[n:] for row in a]


# ---------------------------------------------------------------- Fisher analysis
PAR = ("t0", "f0", "x", "f1", "h")


def model(t, fc_hz, h, psi0, p):
    """One-way received frequency offset [Hz] for parameter dict p."""
    psi = psi0 + p["x"] / RE
    _, rdot, _ = state(t, h + p["h"], psi, p["t0"])
    return -fc_hz * rdot / C + p["f0"] + p["f1"] * t


def gradient(t, fc_hz, h, psi0, names):
    steps = {"t0": 1e-3, "f0": 1.0, "x": 1e-2, "f1": 1e-3, "h": 1e-2}
    g = []
    for nm in names:
        pp = dict.fromkeys(PAR, 0.0)
        pm = dict.fromkeys(PAR, 0.0)
        pp[nm] = steps[nm]
        pm[nm] = -steps[nm]
        g.append((model(t, fc_hz, h, psi0, pp) - model(t, fc_hz, h, psi0, pm)) / (2 * steps[nm]))
    return g


def covariance(times, fc_hz, h, psi0, names, sigma_f=1.0):
    k = len(names)
    J = [[0.0] * k for _ in range(k)]
    for t in times:
        g = gradient(t, fc_hz, h, psi0, names)
        for i in range(k):
            for j in range(k):
                J[i][j] += g[i] * g[j] / sigma_f ** 2
    return invert(J)


def frange(a, b, step=1.0):
    out = []
    t = a
    while t <= b + 1e-9:
        out.append(t)
        t += step
    return out


# ---------------------------------------------------------------- report
def table_geometry():
    print("TABLE 1  Pass geometry and Doppler (circular orbit, non-rotating spherical Earth)")
    print("  el_min for AOS/LOS = 5 deg.  f_D = -f * rdot / c.")
    print("  h_km maxEl  rho_TCA  dur_s  |rdot|max  acc_TCA  2-way delay ms   145.95 MHz        435.65 MHz       Hz per 0.1 s bias at TCA")
    print("        deg     km           km/s      m/s^2    TCA    AOS      +-Hz   Hz/s      +-Hz    Hz/s      145.95   435.65")
    for h in (500.0, 800.0, 1400.0):
        for el in (10.0, 30.0, 60.0, 85.0):
            psi0 = psi_for_max_el(h, el)
            T = half_duration(h, psi0, 5.0)
            rho0 = state(0.0, h, psi0)[0]
            rho_aos, rdot_aos, _ = state(-T, h, psi0)
            rmax = max(abs(state(t, h, psi0)[1]) for t in frange(-T, T, 1.0))
            acc = range_accel(0.0, h, psi0)          # km/s^2
            row = "  %4.0f  %3.0f  %7.0f  %5.0f   %6.3f   %7.1f  %5.1f  %5.1f" % (
                h, el, rho0, 2 * T, rmax, acc * 1e3, 2e3 * rho0 / C, 2e3 * rho_aos / C)
            for f in (145.95e6, 435.65e6):
                row += "   %6.0f %6.1f " % (f * rmax / C, f * acc / C)
            row += "    %6.2f  %6.2f" % (145.95e6 * acc / C * 0.1, 435.65e6 * acc / C * 0.1)
            print(row)
    print()


def table_fisher():
    print("TABLE 2  One-pass, one-station beacon Doppler: 1-sigma of the time bias t0 [s]")
    print("  for sigma_f = 1 Hz per independent 1-s sample (scale linearly with sigma_f).")
    print("  Columns are the parameters solved for together with t0:")
    print("    A: t0 only   B: t0,f0   C: t0,f0,x   D: t0,f0,x,f1   E: t0,f0,x,f1,h")
    print("  'need' = sigma_f [Hz] that would give sigma(t0) = 0.1 s in case D.")
    sets = {"A": ("t0",), "B": ("t0", "f0"), "C": ("t0", "f0", "x"),
            "D": ("t0", "f0", "x", "f1"), "E": ("t0", "f0", "x", "f1", "h")}
    for fc in (145.95e6, 435.65e6):
        for h in (500.0, 800.0, 1400.0):
            for el in (15.0, 45.0, 80.0):
                psi0 = psi_for_max_el(h, el)
                T = half_duration(h, psi0, 5.0)
                windows = [
                    ("whole pass (el>5)", frange(-T, T)),
                    ("AOS .. TCA-60 s", frange(-T, -60.0)),
                    ("AOS .. TCA", frange(-T, 0.0)),
                    ("AOS .. TCA+60 s", frange(-T, 60.0)),
                    ("TCA +-60 s", frange(-60.0, 60.0)),
                    ("TCA +-30 s", frange(-30.0, 30.0)),
                    ("first 120 s", frange(-T, -T + 120.0)),
                ]
                print("  f=%.2f MHz  h=%4.0f km  max el=%2.0f deg  half-duration=%4.0f s" % (fc / 1e6, h, el, T))
                print("    window                 n      A         B         C         D         E       need(D) Hz")
                for name, ts in windows:
                    if len(ts) < 8:
                        continue
                    row = "    %-20s %4d" % (name, len(ts))
                    sd = None
                    for key in "ABCDE":
                        try:
                            cov = covariance(ts, fc, h, psi0, sets[key])
                            s = math.sqrt(cov[0][0]) if cov[0][0] > 0 else float("nan")
                        except ZeroDivisionError:
                            s = float("nan")
                        if key == "D":
                            sd = s
                        row += "  %8.4f" % s
                    row += "    %8.2f" % (0.1 / sd if sd and sd == sd else float("nan"))
                    print(row)
    print()
    print("TABLE 2b  Correlation structure, whole pass, set E (t0,f0,x,f1,h), 435.65 MHz, h=800 km")
    for el in (15.0, 45.0, 80.0):
        psi0 = psi_for_max_el(800.0, el)
        T = half_duration(800.0, psi0, 5.0)
        cov = covariance(frange(-T, T), 435.65e6, 800.0, psi0, sets["E"])
        sd = [math.sqrt(cov[i][i]) for i in range(5)]
        def cc(i, j):
            return cov[i][j] / (sd[i] * sd[j])
        print("  max el=%2.0f: sigma t0=%.4f s  f0=%.3f Hz  x=%.3f km  f1=%.5f Hz/s  h=%.3f km  (per 1 Hz noise)" % (
            el, sd[0], sd[1], sd[2], sd[3], sd[4]))
        print("            corr(t0,f0)=%+.3f corr(t0,x)=%+.3f corr(x,f1)=%+.3f corr(x,h)=%+.3f corr(f1,h)=%+.3f corr(f0,x)=%+.3f" % (
            cc(0, 1), cc(0, 2), cc(2, 3), cc(2, 4), cc(3, 4), cc(1, 2)))
    print()
    print("TABLE 2c  1-sigma of the cross-track offset x [km] per 1 Hz noise, whole pass, by what else is free")
    print("  (h fixed means the height / mean motion is taken from the prediction)")
    print("  f MHz    h_km maxEl   t0,f0,x    t0,f0,x,f1   t0,f0,x,f1,h   and sigma(f1) Hz/s in the 4-parameter fit")
    for fc in (145.95e6, 435.65e6):
        for h in (500.0, 800.0, 1400.0):
            for el in (15.0, 45.0, 80.0):
                psi0 = psi_for_max_el(h, el)
                T = half_duration(h, psi0, 5.0)
                ts = frange(-T, T)
                c3 = covariance(ts, fc, h, psi0, sets["C"])
                c4 = covariance(ts, fc, h, psi0, sets["D"])
                c5 = covariance(ts, fc, h, psi0, sets["E"])
                print("  %6.2f  %4.0f  %3.0f   %8.3f   %8.3f     %8.3f        %.5f" % (
                    fc / 1e6, h, el, math.sqrt(c3[2][2]), math.sqrt(c4[2][2]), math.sqrt(c5[2][2]), math.sqrt(c4[3][3])))
    print()


def table_crlb_freq():
    print("TABLE 3  Single-tone frequency Cramer-Rao bound, continuous observation of length T:")
    print("  sigma_f = sqrt( 3 / (2 pi^2 (C/N0) T^3) )   [Hz]   (unknown amplitude, phase, frequency)")
    print("  '*' marks C/N0*T below 10 dB, where a real estimator is not expected to reach the bound")
    print("  (reviewer's conservative flag, not a sourced threshold).")
    Ts = (0.1, 0.25, 0.5, 1.0, 2.0, 5.0, 10.0)
    print("  C/N0 dBHz " + "".join("   T=%-6g" % T for T in Ts))
    for cn0_db in (15, 20, 25, 30, 35, 40, 45, 50):
        cn0 = 10 ** (cn0_db / 10.0)
        row = "   %3d     " % cn0_db
        for T in Ts:
            s = math.sqrt(3.0 / (2 * math.pi ** 2 * cn0 * T ** 3))
            flag = "*" if cn0 * T < 10.0 else " "
            row += " %8.4f%s" % (s, flag)
        print(row)
    print("  Longest coherent time before an uncompensated Doppler rate R smears one FFT bin: T < 1/sqrt(R)")
    for R in (1.0, 5.0, 20.0, 60.0, 170.0):
        print("    R = %5.0f Hz/s  ->  T < %.3f s" % (R, 1 / math.sqrt(R)))
    print()


def table_range():
    print("TABLE 4  Tone ranging thermal error, DSN 810-005 module 214 eq. (85) with A_c = R_1 = 1:")
    print("  sigma_rho = c / ( f_RC * sqrt(32 pi^2 T P_R/N0) )   one-way range, metres")
    print("  f_RC Hz  P/N0 dBHz   T=1 s     T=10 s    T=60 s")
    for frc in (300.0, 1000.0, 2400.0):
        for cn0_db in (20, 30, 40):
            cn0 = 10 ** (cn0_db / 10.0)
            row = "  %6.0f   %3d     " % (frc, cn0_db)
            for T in (1.0, 10.0, 60.0):
                row += " %9.1f" % (C * 1e3 / (frc * math.sqrt(32 * math.pi ** 2 * T * cn0)))
            print(row)
    print("  Timing calibration needed in the loop (TX audio -> RF -> RX audio): one-way range error = c*dt/2")
    for dt in (1e-6, 20.8e-6, 100e-6, 1e-3, 10e-3):
        print("    dt = %9.1f us  ->  %9.2f km" % (dt * 1e6, C * dt / 2))
    print("  Time bias from ONE range measurement of accuracy sigma_rho: sigma_t = sigma_rho / |rdot|")
    print("  h_km maxEl   el at meas   |rdot| km/s   sigma_t for sigma_rho = 1 km   5 km   20 km")
    for h in (500.0, 800.0, 1400.0):
        for el in (15.0, 45.0, 80.0):
            psi0 = psi_for_max_el(h, el)
            T = half_duration(h, psi0, 5.0)
            for frac, lab in ((1.0, "AOS(5 deg)"), (0.5, "mid-rise")):
                rho, rdot, e = state(-T * frac, h, psi0)
                print("  %4.0f  %3.0f   %-10s %4.1f deg  %6.3f        %6.3f s   %6.3f s   %6.3f s" % (
                    h, el, lab, e, abs(rdot), 1 / abs(rdot), 5 / abs(rdot), 20 / abs(rdot)))
    print()


def table_loop():
    print("TABLE 5  Net Doppler of one's own signal returned by a translating transponder")
    print("  inverting:      f_rx - f_d0 = -(rdot/c) * (f_d0 - f_u) + dF*(1 - rdot/c)")
    print("  non-inverting:  f_rx - f_d0 = -(rdot/c) * (f_d0 + f_u) + dF*(1 - rdot/c)")
    print("  (same station up and down, first order in rdot/c; dF = translation-oscillator error)")
    print("  case                         f_u MHz   f_d MHz   equivalent one-way carrier MHz   loop/beacon leverage")
    cases = (
        ("U/v inverting (AO-73 mid-band)", 435.14, 145.96, True),
        ("V/u inverting (RS-44 mid-band)", 145.965, 435.64, True),
        ("V/a non-inv. (AO-7 mode A)", 145.90, 29.45, False),
        ("S/X non-inv. (QO-100 NB)", 2400.25, 10489.75, False),
    )
    for name, fu, fd, inv in cases:
        eq = (fd - fu) if inv else (fd + fu)
        print("  %-30s %8.3f  %9.3f   %+10.3f                      %+.3f" % (name, fu, fd, eq, eq / fd))
    print("  Example, |rdot| = 6.5 km/s (low-elevation LEO):")
    for name, fu, fd, inv in cases[:3]:
        eq = (fd - fu) if inv else (fd + fu)
        print("    %-30s beacon-like downlink %+8.0f Hz, loop %+8.0f Hz" % (
            name, -fd * 1e6 * 6.5 / C, -eq * 1e6 * 6.5 / C))
    print("  Two probe tones df apart through the same transponder: differential Doppler = -(rdot/c)*df")
    for df in (1000.0, 2400.0):
        print("    df = %5.0f Hz, |rdot| = 6.5 km/s -> %.4f Hz (far too small to use; the pair measures group delay instead)" % (
            df, df * 6.5 / C))
    print()


def table_slr_timebias():
    print("TABLE 6  Time bias of laser-ranging predictions, transcribed from Kim et al. (2015), Table 3")
    print("  (STSAT-2C, 300 x 1500 km orbit, 52 passes in 2015; KAI = TLE-based predictions,")
    print("   KAS = predictions from laser-ranging orbit determination).  Values in ms.")
    kai = [580, 164, 196, 138, 634, -62, 102, -108, -268, -124, -600, 40, 210, 144, 144, 54, 160,
           -20, 1256, 1774, 1898, -46, 106, -4, -324, -466, -530, -754, -1954, 74, 12, 216, 446,
           -12, -98, 450, -170, -124, -52, -124, -174, 1464, 34, 632, 376, 188, 960, 222, 490,
           624, 246, 396]
    kas = [-11780, -560, -164, -142, -174, -746, -392, -398, -872, -502, -888, -346, -598, 1426,
           -310, -1468, -126, -1946, -398, -1528, -1700, -992, 62, 782, 904, 2906, 2752, 3246,
           2050, -28, -178, 24, 2, -646, -852, -410, -4, -676, -1088, -2, 0, -4, -2026, 174, 206,
           288, 374, -32, -302, -370, -344, 378]
    for name, v in (("KAI", kai), ("KAS", kas)):
        a = sorted(abs(x) for x in v)
        n = len(a)
        med = 0.5 * (a[n // 2 - 1] + a[n // 2])
        p90 = a[int(math.ceil(0.9 * n)) - 1]
        print("  %s: n=%d  min=%d  max=%d  median|TB|=%.0f  90th pct|TB|=%d  count |TB|>100 ms: %d  >1000 ms: %d" % (
            name, n, min(v), max(v), med, p90, sum(1 for x in a if x > 100), sum(1 for x in a if x > 1000)))
    print("  Along-track equivalent at 7.5 km/s: 100 ms = 0.75 km, 1000 ms = 7.5 km")
    print()


def table_iono():
    print("TABLE 7  Order of magnitude of ionospheric range-rate on a pass (from the delay figures in")
    print("  Miller G3RUH, 'Phase III Ranging System': 145 MHz zenith delay 0.4 km night, 2 km day,")
    print("  about three times that at the horizon; delay scales as 1/f^2)")
    for label, zen in (("night", 0.4), ("day", 2.0)):
        for f in (145.95e6, 435.65e6):
            scale = (145.0e6 / f) ** 2
            d_zen = zen * scale
            d_hor = 3 * zen * scale
            for rise in (200.0, 400.0):
                rr = (d_hor - d_zen) / rise      # km/s, horizon -> overhead
                print("  %-5s f=%.2f MHz  delay %.3f -> %.3f km over %3.0f s: %.2f m/s  = %.2f Hz" % (
                    label, f / 1e6, d_hor, d_zen, rise, rr * 1e3, f * rr / C))
    print("  (magnitude only; the phase path changes with the opposite sign to the group delay, and the")
    print("   effect is antisymmetric about closest approach, like a cross-track or drift error)")
    print()


if __name__ == "__main__":
    table_geometry()
    table_fisher()
    table_crlb_freq()
    table_range()
    table_loop()
    table_slr_timebias()
    table_iono()

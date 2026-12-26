#!/usr/bin/env python3
"""Arithmetic for review-vegetation-wind-and-forest-paths.md.

THEORETICAL / DERIVED VALUES ONLY.  Nothing here is a measurement.  Every
table applies a formula or a constant that the review quotes from a named
source, and the review says where each input came from and how far outside
the source's tested range the result lies.

Run:  python3 -I review-vegetation-wind-and-forest-paths.py \
          > review-vegetation-wind-and-forest-paths.out.txt

Standard library only.  26 December 2026.
"""
import math

C = 299.792458  # speed of light in m/s divided by 1e6: wavelength_m = C / f_MHz

BANDS_MHZ = [3.6, 7.1, 14.1, 28.5, 50.2, 145.9, 435.5]
USER_MHZ = [14.1, 145.9, 435.5]


def wavelength(f_mhz):
    return C / f_mhz


def hdr(title):
    print()
    print("=" * 78)
    print(title)
    print("=" * 78)


# ---------------------------------------------------------------------------
# 1. Rec. ITU-R P.833-10, Figure 2 (specific attenuation in woodland).
#    End points READ FROM THE PLOT by the reviewer: V curve 0.02 dB/m at
#    30 MHz, H curve 0.006 dB/m at 30 MHz, both 0.2 dB/m at 1 GHz, straight
#    lines on log-log axes.  Reading error of the end points is about +/-20 %.
# ---------------------------------------------------------------------------
def gamma_fig2(f_mhz, pol):
    g30 = {"V": 0.02, "H": 0.006}[pol]
    slope = math.log10(0.2 / g30) / math.log10(1000.0 / 30.0)
    return 0.2 * (f_mhz / 1000.0) ** slope


def section_1():
    hdr("1. P.833-10 Figure 2: specific attenuation in woodland, dB/m "
        "[standard, read from plot, log-log interpolation derived]")
    sv = math.log10(0.2 / 0.02) / math.log10(1000.0 / 30.0)
    sh = math.log10(0.2 / 0.006) / math.log10(1000.0 / 30.0)
    print("fitted log-log slopes: vertical %.3f, horizontal %.3f" % (sv, sh))
    print("%10s %12s %12s   note" % ("f (MHz)", "V (dB/m)", "H (dB/m)"))
    for f in [14.1, 30, 50.2, 105.9, 145.9, 240, 435.5, 466.475, 700, 1000]:
        note = ""
        if f < 30:
            note = "BELOW the 30 MHz start of the figure: extrapolation"
        if f == 105.9:
            note = "Table 1 measured 0.04 (horizontal)"
        if f == 466.475:
            note = "Table 1 measured 0.12 (slant)"
        print("%10.1f %12.4f %12.4f   %s" % (f, gamma_fig2(f, "V"),
                                             gamma_fig2(f, "H"), note))


# ---------------------------------------------------------------------------
# 2. P.833-10 equation (2): maximum attenuation Am = A1 * f^alpha (f in MHz)
# ---------------------------------------------------------------------------
AM_SETS = [
    ("St Petersburg mixed forest", 1.37, 0.42, 105.9, 2117.5),
    ("Mulhouse forest (France)", 1.15, 0.43, 900.0, 2200.0),
    ("Rio de Janeiro tropical park", 0.18, 0.752, 900.0, 1800.0),
]


def am(a1, alpha, f_mhz):
    return a1 * f_mhz ** alpha


def section_2():
    hdr("2. P.833-10 eq. (2): maximum excess attenuation Am = A1 f^alpha, dB "
        "[standard constants; values outside the fitted range are extrapolated]")
    print("%-30s %6s %6s %14s" % ("data set", "A1", "alpha", "fitted range"))
    for name, a1, al, lo, hi in AM_SETS:
        print("%-30s %6.2f %6.3f %6.1f-%6.1f MHz" % (name, a1, al, lo, hi))
    print()
    print("%10s" % "f (MHz)", end="")
    for name, *_ in AM_SETS:
        print(" %30s" % name, end="")
    print()
    for f in [14.1, 30, 50.2, 105.9, 145.9, 435.5, 870, 1500]:
        print("%10.1f" % f, end="")
        for name, a1, al, lo, hi in AM_SETS:
            flag = "" if lo <= f <= hi else " (extrap.)"
            print(" %20.1f%-10s" % (am(a1, al, f), flag), end="")
        print()
    print("Table 1 measured Am: 9.4 dB at 105.9 MHz, 18.0 dB at 466.475 MHz, "
          "26.5 dB at 949 MHz")


# ---------------------------------------------------------------------------
# 3. P.833-10 equation (1): Aev = Am [1 - exp(-d gamma / Am)]
# ---------------------------------------------------------------------------
def aev(d, gamma, a_m):
    return a_m * (1.0 - math.exp(-d * gamma / a_m))


def section_3():
    hdr("3. P.833-10 eq. (1): excess loss with one terminal d metres inside "
        "woodland, dB [modelled from standard constants]")
    cases = [
        ("105.9 MHz, Table 1 (gamma 0.04, Am 9.4)", 0.04, 9.4),
        ("145.9 MHz, gamma V Fig.2, Am St Petersburg law",
         gamma_fig2(145.9, "V"), am(1.37, 0.42, 145.9)),
        ("145.9 MHz, gamma H Fig.2, Am St Petersburg law",
         gamma_fig2(145.9, "H"), am(1.37, 0.42, 145.9)),
        ("435.5 MHz, gamma V Fig.2, Am St Petersburg law",
         gamma_fig2(435.5, "V"), am(1.37, 0.42, 435.5)),
        ("466.475 MHz, Table 1 (gamma 0.12, Am 18.0)", 0.12, 18.0),
    ]
    depths = [5, 10, 20, 50, 100, 200, 400, 500, 1000]
    print("%-50s" % "case", end="")
    for d in depths:
        print("%7d" % d, end="")
    print("  (depth m)")
    for name, g, a in cases:
        print("%-50s" % name, end="")
        for d in depths:
            print("%7.1f" % aev(d, g, a), end="")
        print()
    print("depth at which 90 % of Am is reached (2.303 Am / gamma):")
    for name, g, a in cases:
        print("  %-50s %6.0f m" % (name, 2.302585 * a / g))


# ---------------------------------------------------------------------------
# 4. Modified-exponential-decay models as tabulated by Meng and Lee (2010)
# ---------------------------------------------------------------------------
def weissberger(f_mhz, d):
    f = f_mhz / 1000.0
    if d <= 14.0:
        return 0.45 * f ** 0.284 * d
    return 1.33 * f ** 0.284 * d ** 0.588


def ccir(f_mhz, d):
    return 0.2 * f_mhz ** 0.3 * d ** 0.6


def cost235(f_mhz, d, leaf):
    if leaf:
        return 15.6 * f_mhz ** -0.009 * d ** 0.26
    return 26.6 * f_mhz ** -0.2 * d ** 0.5


def fitur(f_mhz, d, leaf):
    if leaf:
        return 0.39 * f_mhz ** 0.39 * d ** 0.25
    return 0.37 * f_mhz ** 0.18 * d ** 0.59


def section_4():
    hdr("4. Empirical through-foliage loss models, dB [modelled; formulas as "
        "tabulated by Meng and Lee 2010]")
    print("COST235 was fitted at 9.6-57.6 GHz and FITU-R at 11.2 and 20 GHz: "
          "their VHF/UHF values are far outside the fit and are shown only to")
    print("demonstrate the disagreement between formulas when they are "
          "carried down in frequency.")
    print("%8s %6s %12s %10s %12s %12s %10s %10s" % (
        "f (MHz)", "d (m)", "Weissberger", "CCIR/ITU", "COST leaf",
        "COST bare", "FITU leaf", "FITU bare"))
    for f in [145.9, 435.5]:
        for d in [10, 30, 100, 400]:
            print("%8.1f %6d %12.1f %10.1f %12.1f %12.1f %10.1f %10.1f" % (
                f, d, weissberger(f, d), ccir(f, d), cost235(f, d, True),
                cost235(f, d, False), fitur(f, d, True), fitur(f, d, False)))


# ---------------------------------------------------------------------------
# 5. Single tree on a slant path (Goldhirsh and Vogel handbook, chapter 2)
# ---------------------------------------------------------------------------
def scale_sqrt(a1, f1, f2):
    return a1 * math.sqrt(f2 / f1)


def scale_exp(a1, f1_ghz, f2_ghz, b=1.5):
    return a1 * math.exp(b * (f1_ghz ** -0.5 - f2_ghz ** -0.5))


def section_5():
    hdr("5. Single tree on a slant path [measured at 870 MHz; scaled values "
        "derived and OUTSIDE the tested 870 MHz - 20 GHz range]")
    print("Callery pear, 870 MHz, attenuation against elevation "
          "(handbook eqs 2-1 and 2-2, valid 15-40 degrees):")
    print("%10s %14s %12s %8s" % ("elev (deg)", "full foliage", "bare tree",
                                  "ratio"))
    for th in [15, 20, 25, 30, 35, 40]:
        full = -0.48 * th + 26.2
        bare = -0.35 * th + 19.2
        print("%10d %14.1f %12.1f %8.2f" % (th, full, bare, full / bare))
    print()
    print("Scaling of the 870 MHz single-tree values to lower frequencies:")
    print("%-30s %-16s %8s %10s %10s %10s" % (
        "870 MHz value (dB)", "scaling law", "870", "435.5", "145.9", "50.2"))
    for label, a in [("average of ten trees", 10.6),
                     ("average of the largest values", 14.3),
                     ("largest single value", 19.9)]:
        print("%-30s %-16s %8.1f" % (label, "square root", a), end="")
        for f in [435.5, 145.9, 50.2]:
            print(" %10.1f" % scale_sqrt(a, 870.0, f), end="")
        print()
        print("%-30s %-16s %8.1f" % (label, "exponential 1.5", a), end="")
        for f in [435.5, 145.9, 50.2]:
            print(" %10.1f" % scale_exp(a, 0.870, f / 1000.0), end="")
        print()
    print()
    print("Vogel and Hagn (1999 abstract): median slant-path attenuation "
          "constant about 0.05 to 0.5 dB/m from 50 to 400 MHz.")
    print("Loss through a crown path of length L at those two constants:")
    print("%8s %14s %14s" % ("L (m)", "0.05 dB/m", "0.5 dB/m"))
    for L in [3, 5, 10, 20]:
        print("%8d %14.2f %14.1f" % (L, 0.05 * L, 0.5 * L))


# ---------------------------------------------------------------------------
# 6. First Fresnel zone radius at an obstacle d metres from the receiver
#    for a source at very large distance: r1 = sqrt(lambda d)
# ---------------------------------------------------------------------------
def section_6():
    hdr("6. First Fresnel zone radius at a tree d metres from the receiver, "
        "distant source, r1 = sqrt(lambda d), metres [derived]")
    ds = [3, 5, 10, 20, 50]
    print("%10s %10s" % ("f (MHz)", "lambda"), end="")
    for d in ds:
        print("%8d" % d, end="")
    print("  (d m)")
    for f in [14.1, 50.2, 145.9, 435.5, 870, 1500, 1575.42]:
        lam = wavelength(f)
        print("%10.1f %10.3f" % (f, lam), end="")
        for d in ds:
            print("%8.2f" % math.sqrt(lam * d), end="")
        print()


# ---------------------------------------------------------------------------
# 7-8. Rician statistics.  Envelope r normalised so that E[r^2] = 1.
#     pdf(r) = 2(K+1) r exp(-K-(K+1) r^2) I0(2 r sqrt(K(K+1)))
#     LCR  = sqrt(2 pi (K+1)) fd rho exp(-K-(K+1) rho^2) I0(2 rho sqrt(K(K+1)))
#     AFD  = P(r < rho) / LCR
#     (the forms used by Sivertsen, Liou and Michelson 2010, eqs 1, 4, 5)
# ---------------------------------------------------------------------------
def i0e(x):
    """exp(-x) * I0(x) for x >= 0."""
    if x < 25.0:
        term = 1.0
        total = 1.0
        q = x * x / 4.0
        k = 1
        while True:
            term *= q / (k * k)
            total += term
            if term < 1e-17 * total:
                break
            k += 1
        return total * math.exp(-x)
    t = 1.0 / (8.0 * x)
    series = 1.0 + t * (1.0 + t * (4.5 + t * (37.5 + t * 459.375)))
    return series / math.sqrt(2.0 * math.pi * x)


def rice_pdf(r, k):
    if r <= 0.0:
        return 0.0
    a = math.sqrt(k + 1.0) * r
    b = math.sqrt(k)
    return 2.0 * (k + 1.0) * r * math.exp(-(a - b) ** 2) * i0e(2.0 * a * b)


def rice_tables(k, n=200000):
    """Return (r grid, cdf grid) by trapezoidal integration."""
    b = math.sqrt(k)
    r_max = (b + 9.0) / math.sqrt(k + 1.0)
    h = r_max / n
    rs = [0.0] * (n + 1)
    cdf = [0.0] * (n + 1)
    prev = 0.0
    acc = 0.0
    for i in range(1, n + 1):
        r = i * h
        p = rice_pdf(r, k)
        acc += 0.5 * (prev + p) * h
        prev = p
        rs[i] = r
        cdf[i] = acc
    return rs, cdf


def interp_quantile(rs, cdf, p):
    lo, hi = 0, len(rs) - 1
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if cdf[mid] < p:
            lo = mid
        else:
            hi = mid
    if cdf[hi] == cdf[lo]:
        return rs[lo]
    return rs[lo] + (rs[hi] - rs[lo]) * (p - cdf[lo]) / (cdf[hi] - cdf[lo])


def interp_cdf(rs, cdf, r):
    h = rs[1] - rs[0]
    x = r / h
    i = int(x)
    if i >= len(rs) - 1:
        return 1.0
    return cdf[i] + (cdf[i + 1] - cdf[i]) * (x - i)


def rice_lcr(rho, k, fd):
    a = math.sqrt(k + 1.0) * rho
    b = math.sqrt(k)
    return (math.sqrt(2.0 * math.pi * (k + 1.0)) * fd * rho
            * math.exp(-(a - b) ** 2) * i0e(2.0 * a * b))


K_CASES = [
    ("220 MHz mean (Sivertsen 2010)", 31.4),
    ("220 MHz mean minus 1 sigma", 31.4 - 6.8),
    ("220 MHz mean minus 2 sigma", 31.4 - 13.6),
    ("850 MHz mean (Sivertsen 2010)", 19.3),
    ("850 MHz mean minus 1 sigma", 19.3 - 7.2),
    ("1900 MHz mean (Sivertsen 2010)", 15.2),
    ("240 MHz fair weather, implied (Meng 2009)", -3.19 + 29.5),
    ("700 MHz fair weather, implied (Meng 2009)", -1.99 + 22.5),
    ("850 MHz example site", 7.9),
    ("K = 0 dB", 0.0),
    ("700 MHz heavy rain+strong wind (Meng 2009)", -1.99),
    ("240 MHz heavy rain+strong wind (Meng 2009)", -3.19),
    ("Rayleigh (K = 0 linear)", None),
]


def section_7():
    hdr("7. Rician fading: fade depth below the mean power not exceeded for "
        "the stated share of time, dB [derived from the K factors the "
        "sources measured]")
    print("%-46s %7s %8s %8s %8s %8s %10s" % (
        "case", "K (dB)", "50 %", "10 %", "1 %", "0.1 %", "p-p 1-99%"))
    tables = {}
    for name, kdb in K_CASES:
        k = 0.0 if kdb is None else 10.0 ** (kdb / 10.0)
        rs, cdf = rice_tables(k)
        tables[name] = (k, rs, cdf)
        q = [interp_quantile(rs, cdf, p) for p in (0.5, 0.1, 0.01, 0.001)]
        hi = interp_quantile(rs, cdf, 0.99)
        d = [-20.0 * math.log10(x) for x in q]
        pp = 20.0 * math.log10(hi / q[2])
        print("%-46s %7s %8.2f %8.2f %8.2f %8.2f %10.2f" % (
            name, "-inf" if kdb is None else "%.1f" % kdb,
            d[0], d[1], d[2], d[3], pp))
    print()
    print("Share of time the power is more than X dB below its mean:")
    xs = [1, 3, 6, 10, 13, 20]
    print("%-46s" % "case", end="")
    for x in xs:
        print("%9s" % ("%d dB" % x), end="")
    print()
    for name, kdb in K_CASES:
        k, rs, cdf = tables[name]
        print("%-46s" % name, end="")
        for x in xs:
            rho = 10.0 ** (-x / 20.0)
            print("%9.4f" % interp_cdf(rs, cdf, rho), end="")
        print()
    return tables


def section_8(tables):
    hdr("8. Wind-blown foliage on a fixed link: crossings per second and mean "
        "fade duration from K and the effective maximum Doppler frequency "
        "[derived from measured K and fd]")
    print("fd means measured by Sivertsen et al. 2010: 1.45 Hz (220 MHz), "
          "1.76 Hz (850 MHz), 1.08 Hz (1900 MHz); lognormal, sigma 2-3 dB.")
    cases = [
        ("220 MHz mean K, fd 1.45 Hz", "220 MHz mean (Sivertsen 2010)", 1.45),
        ("220 MHz K -2 sigma, fd 1.45 Hz", "220 MHz mean minus 2 sigma", 1.45),
        ("850 MHz mean K, fd 1.76 Hz", "850 MHz mean (Sivertsen 2010)", 1.76),
        ("850 MHz K -1 sigma, fd 1.76 Hz", "850 MHz mean minus 1 sigma", 1.76),
        ("850 MHz example K 7.9 dB, fd 0.47 Hz", "850 MHz example site", 0.47),
        ("K -3.19 dB (Meng 240 MHz storm), fd 1.45 Hz ASSUMED",
         "240 MHz heavy rain+strong wind (Meng 2009)", 1.45),
        ("Rayleigh, fd 1.45 Hz ASSUMED", "Rayleigh (K = 0 linear)", 1.45),
    ]
    xs = [1, 3, 6, 10]
    print("'none' = the level is below the threshold for less than one "
          "millionth of the time.")
    for label, key, fd in cases:
        k, rs, cdf = tables[key]
        print(label)
        print("    %-22s" % "threshold below mean", end="")
        for x in xs:
            print("%12s" % ("%d dB" % x), end="")
        print()
        print("    %-22s" % "share of time below", end="")
        for x in xs:
            print("%12.2e" % interp_cdf(rs, cdf, 10.0 ** (-x / 20.0)), end="")
        print()
        print("    %-22s" % "crossings per second", end="")
        for x in xs:
            print("%12.2e" % rice_lcr(10.0 ** (-x / 20.0), k, fd), end="")
        print()
        print("    %-22s" % "mean fade length (s)", end="")
        for x in xs:
            rho = 10.0 ** (-x / 20.0)
            l = rice_lcr(rho, k, fd)
            p = interp_cdf(rs, cdf, rho)
            print("%12s" % ("%.3f" % (p / l) if l > 1e-30 and p > 1e-6
                            else "none"), end="")
        print()


# ---------------------------------------------------------------------------
# 9. A walker in a multipath field: Doppler and classical Rayleigh fade lengths
#    fD = v / lambda;  LCR = sqrt(2 pi) fD rho exp(-rho^2)
#    AFD = (exp(rho^2) - 1) / (rho fD sqrt(2 pi));  P(below) = 1 - exp(-rho^2)
# ---------------------------------------------------------------------------
def section_9():
    hdr("9. Walking through a standing multipath pattern (Rayleigh, "
        "isotropic scattering) [derived, classical formulas]")
    speeds = [1.0, 1.25, 1.5]
    print("%8s %9s" % ("f (MHz)", "lambda m"), end="")
    for v in speeds:
        print("   fD@%.2f Hz" % v, end="")
    for v in speeds:
        print("  l/2 @%.2f s" % v, end="")
    print("   spread@1.5 Hz")
    for f in BANDS_MHZ:
        lam = wavelength(f)
        print("%8.1f %9.3f" % (f, lam), end="")
        for v in speeds:
            print("   %10.3f" % (v / lam), end="")
        for v in speeds:
            print("  %10.2f" % (lam / 2.0 / v), end="")
        print("   %12.3f" % (2.0 * 1.5 / lam))
    print()
    print("Rayleigh fades for a walker at 1.25 m/s (threshold relative to the "
          "rms level):")
    xs = [3, 6, 10, 20]
    print("%8s %7s" % ("f (MHz)", "fD Hz"), end="")
    for x in xs:
        print("  %21s" % ("-%d dB: per s / mean s" % x), end="")
    print()
    for f in BANDS_MHZ:
        fd = 1.25 / wavelength(f)
        print("%8.1f %7.3f" % (f, fd), end="")
        for x in xs:
            rho = 10.0 ** (-x / 20.0)
            lcr = math.sqrt(2.0 * math.pi) * fd * rho * math.exp(-rho * rho)
            afd = (math.exp(rho * rho) - 1.0) / (rho * fd
                                                 * math.sqrt(2.0 * math.pi))
            print("  %10.4f / %8.3f" % (lcr, afd), end="")
        print()
    print("Share of time below threshold (any speed, any band): ", end="")
    for x in xs:
        rho = 10.0 ** (-x / 20.0)
        print("-%d dB %.3f;  " % (x, 1.0 - math.exp(-rho * rho)), end="")
    print()
    print()
    print("Half-wavelength cells crossed at 1.25 m/s during one tone and one "
          "word:")
    durs = [("tone 16 ms", 0.016), ("tone 1.28 s", 1.28), ("word 5 s", 5.0),
            ("word 20 s", 20.0), ("word 123 s", 123.0),
            ("word 1024 s", 1024.0)]
    print("%8s" % "f (MHz)", end="")
    for n, _ in durs:
        print("%13s" % n, end="")
    print()
    for f in BANDS_MHZ:
        lam = wavelength(f)
        print("%8.1f" % f, end="")
        for _, t in durs:
            print("%13.3f" % (1.25 * t / (lam / 2.0)), end="")
        print()


# ---------------------------------------------------------------------------
# 10. Shadowing along a walk: 40-wavelength averaging window of P.1406-2
# ---------------------------------------------------------------------------
def section_10():
    hdr("10. P.1406-2 measurement scales turned into walking times "
        "[standard distances; times derived]")
    print("0.8 wavelength = spacing at which adjacent samples are "
          "uncorrelated; 40 wavelengths = window over which multipath is "
          "averaged to expose shadowing.")
    print("%8s %10s %14s %14s %14s %14s" % (
        "f (MHz)", "lambda m", "0.8 lam (m)", "s at 1.25", "40 lam (m)",
        "s at 1.25"))
    for f in BANDS_MHZ:
        lam = wavelength(f)
        print("%8.1f %10.3f %14.2f %14.2f %14.1f %14.1f" % (
            f, lam, 0.8 * lam, 0.8 * lam / 1.25, 40 * lam, 40 * lam / 1.25))
    print()
    print("Typical forest dimensions crossed at walking speed "
          "[review inference: dimensions are illustrative, times derived]:")
    print("%-42s %8s %10s %10s" % ("feature", "size m", "s at 1.0", "s at 1.5"))
    for name, size in [("trunk diameter", 0.4),
                       ("trunk spacing, dense stand (P.833 2-3 m)", 2.5),
                       ("trunk spacing, plantation (Meng 7 m)", 7.0),
                       ("single crown width", 8.0),
                       ("gap or clearing", 30.0),
                       ("stand or woodlot", 300.0)]:
        print("%-42s %8.1f %10.1f %10.1f" % (name, size, size / 1.0,
                                             size / 1.5))


# ---------------------------------------------------------------------------
# 11. Roadside-tree fade and non-fade lengths (Goldhirsh and Vogel handbook,
#     chapter 5; 1.5 GHz, 51 degrees, 5 dB threshold) converted to walking
# ---------------------------------------------------------------------------
def inv_norm_tail(p):
    """z such that P(Z > z) = p, by bisection on erfc."""
    lo, hi = -8.0, 8.0
    for _ in range(200):
        mid = 0.5 * (lo + hi)
        if 0.5 * math.erfc(mid / math.sqrt(2.0)) > p:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi)


def section_11():
    hdr("11. Tree-shadow fade lengths measured at 1.5 GHz (lognormal, "
        "alpha 0.22 m, sigma 1.215, 5 dB threshold) converted to a walker "
        "[measured distances; times and wavelength scaling derived]")
    alpha, sigma = 0.22, 1.215
    probs = [0.9, 0.5, 0.1, 0.01, 0.001]
    lam_l = wavelength(1500.0)
    print("%-36s" % "share of fades longer than", end="")
    for p in probs:
        print("%10s" % ("%.1f %%" % (100 * p)), end="")
    print()
    dist = [alpha * math.exp(sigma * inv_norm_tail(p)) for p in probs]
    print("%-36s" % "distance at 1.5 GHz (m)", end="")
    for d in dist:
        print("%10.3f" % d, end="")
    print()
    for v in (1.0, 1.5):
        print("%-36s" % ("time at %.1f m/s, unscaled (s)" % v), end="")
        for d in dist:
            print("%10.2f" % (d / v), end="")
        print()
    for f in (435.5, 145.9):
        s = wavelength(f) / lam_l
        print("%-36s" % ("distance x%.2f for %.1f MHz (m)" % (s, f)), end="")
        for d in dist:
            print("%10.2f" % (d * s), end="")
        print()
        print("%-36s" % "  time at 1.25 m/s (s)", end="")
        for d in dist:
            print("%10.2f" % (d * s / 1.25), end="")
        print()
    print()
    print("Non-fade lengths, power law P(NFD > dd) = beta dd^-gamma (percent), "
          "5 dB threshold, 1.5 GHz, 51 degrees:")
    for name, beta, gam in [("moderate shadowing", 20.54, 0.58),
                            ("extreme shadowing", 11.71, 0.8371)]:
        print("  %-20s" % name, end="")
        for p in (90.0, 50.0, 10.0, 1.0):
            dd = (beta / p) ** (1.0 / gam)
            print("  %2.0f %%: %7.2f m (%6.1f s at 1.25 m/s)" % (
                p, dd, dd / 1.25), end="")
        print()
    print("  Note: the handbook text gives 0.22 m and 0.18 m as the '90 %' "
          "points; by its own equation (5-6) they are the 50 % points.")
    print("  The power law passes 100 %% at %.3f m (moderate) and %.3f m "
          "(extreme), so it cannot hold below those lengths;" % (
              (20.54 / 100.0) ** (1.0 / 0.58),
              (11.71 / 100.0) ** (1.0 / 0.8371)))
    print("  the 1 % points lie beyond anything the source states and are "
          "extrapolations of the fitted curve.")
    print("Share of distance with fade deeper than A dB, P = u exp(-v A) "
          "(percent), 1.5 GHz, 51 degrees:")
    for name, u, v, top in [("moderate", 17.57, 0.2184, 13),
                            ("extreme", 95.78, 0.1951, 15)]:
        print("  %-10s" % name, end="")
        for a in (2, 3, 5, 10, top):
            print("  %2d dB: %5.1f %%" % (a, u * math.exp(-v * a)), end="")
        print()


# ---------------------------------------------------------------------------
# 12. Tropospheric scintillation
# ---------------------------------------------------------------------------
def es_water(t_c, p_hpa=1013.25):
    ef = 1.0 + 1e-4 * (7.2 + p_hpa * (0.0320 + 5.9e-6 * t_c * t_c))
    return ef * 6.1121 * math.exp((18.678 - t_c / 234.5) * t_c
                                  / (t_c + 257.14))


def nwet(t_c, rh):
    e = rh / 100.0 * es_water(t_c)
    t = t_c + 273.15
    return 72.0 * e / t + 3.75e5 * e / (t * t)


def p618_sigma(f_ghz, elev_deg, n_wet, d_m=0.5, eta=0.5):
    s = math.sin(math.radians(elev_deg))
    sigma_ref = 3.6e-3 + 1e-4 * n_wet
    L = 2.0 * 1000.0 / (math.sqrt(s * s + 2.35e-4) + s)
    deff = math.sqrt(eta) * d_m
    x = 1.22 * deff * deff * (f_ghz / L)
    g2 = (3.86 * (x * x + 1.0) ** (11.0 / 12.0)
          * math.sin(11.0 / 6.0 * math.atan(1.0 / x)) - 7.08 * x ** (5.0 / 6.0))
    g = math.sqrt(max(g2, 0.0))
    return sigma_ref * f_ghz ** (7.0 / 12.0) * g / s ** 1.2


def a_p(p):
    lp = math.log10(p)
    return -0.061 * lp ** 3 + 0.072 * lp ** 2 - 1.71 * lp + 3.0


def section_12():
    hdr("12. Tropospheric scintillation [standard formula applied OUTSIDE its "
        "4-55 GHz validity; and measured 400 MHz values scaled by f^(7/12)]")
    print("Wet refractivity term from P.453-14 eqs (4), (8), (9):")
    for t, rh in [(0, 60), (15, 60), (25, 75), (30, 85)]:
        print("  t = %2d C, RH = %2d %%: Nwet = %6.1f" % (t, rh, nwet(t, rh)))
    print()
    print("P.618-14 section 2.4.1, small antenna (0.5 m, efficiency 0.5); "
          "sigma in dB and fade exceeded for 1 % and 0.01 % of time:")
    print("%9s %6s %6s %10s %10s %12s" % ("f (MHz)", "Nwet", "elev",
                                          "sigma dB", "A(1 %)", "A(0.01 %)"))
    for f in [145.9, 435.5, 4000.0, 12000.0]:
        for nw in [50.0, 150.0]:
            for el in [5.0, 10.0, 30.0]:
                s = p618_sigma(f / 1000.0, el, nw)
                tag = "" if f >= 4000 else "  (outside validity)"
                print("%9.1f %6.0f %6.0f %10.3f %10.2f %12.2f%s" % (
                    f, nw, el, s, a_p(1.0) * s, a_p(0.01) * s, tag))
    print()
    print("Crane 1976 (Millstone 400 MHz, antenna beamwidth 2.5 degrees, "
          "5-minute rms of log power, values read by the reviewer from "
          "Figs III-4 and IV-17):")
    print("  frequency ratio (7300/400)^(7/12) = %.2f" % (
        (7300.0 / 400.0) ** (7.0 / 12.0)))
    print("%-34s %12s %12s %12s" % ("elevation band", "400 MHz", "435.5 MHz",
                                    "145.9 MHz"))
    for name, lo, hi in [("0.25-1 deg (ground multipath too)", 0.14, 0.55),
                         ("1-2 deg", 0.13, 0.40),
                         ("2-4.5 deg", 0.075, 0.20),
                         ("33-37 deg (receiver noise floor)", 0.06, 0.075)]:
        r435 = (435.5 / 400.0) ** (7.0 / 12.0)
        r145 = (145.9 / 400.0) ** (7.0 / 12.0)
        if name.startswith("33-37"):
            print("%-34s %5.3f-%-6.3f %s" % (
                name, lo, hi, "upper bound on scintillation; a noise floor "
                "is not scaled"))
            continue
        print("%-34s %5.2f-%-6.2f %5.2f-%-6.2f %5.2f-%-6.2f" % (
            name, lo, hi, lo * r435, hi * r435, lo * r145, hi * r145))


# ---------------------------------------------------------------------------
# 13. Moving branches: displacement needed to turn a scattered path by half a
#     cycle, and the Doppler a moving scatterer can impose
# ---------------------------------------------------------------------------
def section_13():
    hdr("13. Swaying vegetation: geometry of the phase change "
        "[review inference from wavelength alone]")
    print("A scatterer displaced by s changes its path length by at most 2 s "
          "(source and receiver on the same side) and by about s^2/(2 d)-like")
    print("second-order amounts in pure forward scatter.  Displacement for a "
          "half-cycle change at the 2 s upper limit is lambda/4.")
    print("%8s %10s %12s" % ("f (MHz)", "lambda m", "lambda/4 m"), end="")
    vs = [0.05, 0.2, 1.0, 3.0]
    for v in vs:
        print("  2v/lam @%.2f" % v, end="")
    print("   (Hz, scatterer speed m/s)")
    for f in [14.1, 50.2, 145.9, 220.0, 240.0, 435.5, 700.0, 850.0, 1900.0,
              2500.0, 40000.0]:
        lam = wavelength(f)
        print("%8.1f %10.4f %12.4f" % (f, lam, lam / 4.0), end="")
        for v in vs:
            print("  %12.3f" % (2.0 * v / lam), end="")
        print()
    print("P.833-10 eq. (57), 40 GHz only: standard deviation = v/4 dB:")
    for v in [2, 5, 10, 15, 20]:
        print("  wind %2d m/s: %.2f dB" % (v, v / 4.0))


# ---------------------------------------------------------------------------
# 14. Rain and wet foliage: per-metre equivalents of the reported totals
# ---------------------------------------------------------------------------
def section_14():
    hdr("14. Wet-foliage and seasonal figures expressed per metre "
        "[derived from the totals the sources report]")
    rows = [
        ("Meng 2009, 240 MHz, heavy rain + strong wind", 17.5, 17.5,
         400.0, 400.0),
        ("Meng 2009, 700 MHz, heavy rain + strong wind", 24.9, 24.9,
         400.0, 400.0),
        ("Joshi 2005 via Meng 2009b, 1900 MHz, wet against dry", 29.0, 32.0,
         50.0, 150.0),
        ("Evans 1995 via Meng 2009b, 462 MHz, winter to late summer", 8.0,
         8.0, 150.0, 150.0),
        ("Evans 1995 via Meng 2009b, 462 MHz, wet to dry in a day", 1.0, 1.5,
         150.0, 150.0),
    ]
    print("%-58s %11s %11s %15s" % ("case", "total dB", "depth m",
                                    "dB/m (range)"))
    for name, t_lo, t_hi, d_lo, d_hi in rows:
        print("%-58s %5.1f-%-5.1f %5.0f-%-5.0f %7.4f-%-7.4f" % (
            name, t_lo, t_hi, d_lo, d_hi, t_lo / d_hi, t_hi / d_lo))
    print()
    print("NASA Langley 2023 GPS L1/L2: 60 %% of signal lost at 10 m of "
          "foliage = %.1f dB; 90 %% lost at 20 m = %.1f dB "
          "(if 'signal' is power);" % (-10 * math.log10(0.4),
                                       -10 * math.log10(0.1)))
    print("if the percentages are of C/N0 in dB-Hz from an ASSUMED clear-sky "
          "45 dB-Hz, they are %.0f dB and %.0f dB instead.  The slides do not "
          "say which." % (0.6 * 45, 0.9 * 45))


# ---------------------------------------------------------------------------
# 15. A slant (satellite or skywave) path through a closed canopy layer
# ---------------------------------------------------------------------------
def section_15():
    hdr("15. Slant path through a canopy layer of thickness h: path length "
        "h / sin(elevation) and loss [derived; inputs standard or abstract "
        "only, see the review]")
    print("(a) Path length in vegetation, metres:")
    elevs = [5, 10, 20, 30, 45, 60, 90]
    print("%10s" % "h (m)", end="")
    for e in elevs:
        print("%8d" % e, end="")
    print("  (elevation, degrees)")
    for h in [5.0, 10.0, 15.0]:
        print("%10.0f" % h, end="")
        for e in elevs:
            print("%8.1f" % (h / math.sin(math.radians(e))), end="")
        print()
    print()
    print("(b) Loss in dB for h = 10 m with a constant dB/m (no saturation):")
    gam = [
        ("14.1 MHz, P.833 Fig.2 V extrapolated", gamma_fig2(14.1, "V")),
        ("14.1 MHz, P.833 Fig.2 H extrapolated", gamma_fig2(14.1, "H")),
        ("145.9 MHz, P.833 Fig.2 H", gamma_fig2(145.9, "H")),
        ("145.9 MHz, P.833 Fig.2 V", gamma_fig2(145.9, "V")),
        ("435.5 MHz, P.833 Fig.2 H", gamma_fig2(435.5, "H")),
        ("435.5 MHz, P.833 Fig.2 V", gamma_fig2(435.5, "V")),
        ("50-400 MHz slant, Vogel-Hagn low 0.05", 0.05),
        ("50-400 MHz slant, Vogel-Hagn high 0.5", 0.5),
    ]
    print("%-40s %7s" % ("constant", "dB/m"), end="")
    for e in elevs:
        print("%8d" % e, end="")
    print()
    for name, g in gam:
        print("%-40s %7.4f" % (name, g), end="")
        for e in elevs:
            print("%8.2f" % (g * 10.0 / math.sin(math.radians(e))), end="")
        print()
    print()
    print("(c) P.833-10 eq. (4), Austria pine woodland, "
          "L = 0.25 f^0.39 d^0.25 theta^0.05 (frequency range of the fit is "
          "not stated in the text read):")
    print("%10s %8s" % ("f (MHz)", "h (m)"), end="")
    for e in elevs:
        print("%8d" % e, end="")
    print()
    for f in [145.9, 435.5, 2000.0]:
        for h in [5.0, 10.0, 15.0]:
            print("%10.1f %8.0f" % (f, h), end="")
            for e in elevs:
                d = h / math.sin(math.radians(e))
                print("%8.1f" % (0.25 * f ** 0.39 * d ** 0.25 * e ** 0.05),
                      end="")
            print()


# ---------------------------------------------------------------------------
# 16. P.1406-2 location variability (standard deviation of the local mean)
# ---------------------------------------------------------------------------
def section_16():
    hdr("16. P.1406-2 standard deviation of the local mean over an area, dB "
        "[standard formulas evaluated; stated for 100-3000 MHz]")
    print("small area (UHF, all land cover): 2.7 + 0.42 log(f/100) + "
          "1.01 log^2(f/100);  flat urban: 5.25 + the same two terms")
    print("%10s %14s %14s" % ("f (MHz)", "small area", "flat urban"))
    for f in [145.9, 435.5, 900.0, 2000.0]:
        lg = math.log10(f / 100.0)
        t = 0.42 * lg + 1.01 * lg * lg
        print("%10.1f %14.2f %14.2f" % (f, 2.7 + t, 5.25 + t))
    print("P.833-10 reports a standard deviation of 8.7 dB for the Mulhouse "
          "forest measurements (900-2200 MHz, paths to 6 km).")
    print()
    print("Time between fades = 1 / (crossings per second); examples from "
          "sections 8 and 9:")
    for label, lcr, afd in [
            ("wind, K 7.9 dB, fd 0.47 Hz, 3 dB below mean", 0.208, 0.765),
            ("wind, K 12.1 dB, fd 1.76 Hz, 3 dB below mean", 0.326, 0.154),
            ("wind, K -3.19 dB, fd 1.45 Hz assumed, 10 dB", 0.800, 0.110),
            ("walker 145.9 MHz, Rayleigh, 10 dB below rms", 0.4363, 0.218),
            ("walker 435.5 MHz, Rayleigh, 10 dB below rms", 1.3024, 0.073),
            ("walker 14.1 MHz, Rayleigh, 10 dB below rms", 0.0422, 2.257)]:
        print("  %-46s one fade every %7.2f s, mean length %6.3f s, mean gap "
              "%7.2f s" % (label, 1.0 / lcr, afd, 1.0 / lcr - afd))


def main():
    print("review-vegetation-wind-and-forest-paths: derived and modelled "
          "values (not measurements)")
    print("wavelength = 299.792458 / f(MHz) metres")
    section_1()
    section_2()
    section_3()
    section_4()
    section_5()
    section_6()
    tables = section_7()
    section_8(tables)
    section_9()
    section_10()
    section_11()
    section_12()
    section_13()
    section_14()
    section_15()
    section_16()


if __name__ == "__main__":
    main()

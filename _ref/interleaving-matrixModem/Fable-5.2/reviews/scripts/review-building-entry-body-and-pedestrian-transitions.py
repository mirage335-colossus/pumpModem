#!/usr/bin/env python3
"""Arithmetic for review-building-entry-body-and-pedestrian-transitions.md.

THEORETICAL / DERIVED ARITHMETIC ONLY.  Nothing here is a measurement and
nothing here runs or models the modem.  The script evaluates published
models (ITU-R P.2109-2, P.2040-4, P.372-13, NTIA TM 92-155) and converts
published measured numbers (quoted in the review with their sources and
reading status) into percentages, seconds and decibels.

Standard library only.  Run from any directory:

    python3 -I review-building-entry-body-and-pedestrian-transitions.py \
        > review-building-entry-body-and-pedestrian-transitions.out.txt

Evidence labels used in the output follow the research brief:
[standard] [modelled] [derived] [measured] [review inference].
"""

import cmath
import math
from statistics import NormalDist, median

ND = NormalDist()
C_LIGHT = 299_792_458.0

F_VHF = 145.865   # MHz, same frequencies as _ref/satellite/Astra-6.3/one-way-link-margin.md
F_UHF = 435.640   # MHz
HF_SET = (3.5, 7.0, 14.0, 28.0)  # MHz
WALK = (1.0, 1.25, 1.5)          # m/s, the brief's walking-speed range
WORDS = (5.0, 20.0, 123.0, 1024.0)       # s, word durations named in the brief
TONES = (0.016, 0.08, 0.32, 1.28)        # s, tone durations spanning the brief's 16 ms to 1.28 s
MARGINS = (3.0, 6.0, 10.0, 13.0, 20.0, 30.0)  # dB


def hdr(title):
    print()
    print("=" * 78)
    print(title)
    print("=" * 78)


def q_exceed(x_db, median_db, sigma_db):
    """P(loss > x) for a loss that is normal in decibels."""
    return 1.0 - ND.cdf((x_db - median_db) / sigma_db)


# ---------------------------------------------------------------------------
# 1. Recommendation ITU-R P.2109-2 building entry loss
# ---------------------------------------------------------------------------
P2109 = {
    "traditional": dict(r=12.64, s=3.72, t=0.96, u=9.6, v=2.0,
                        w=9.1, x=-3.0, y=4.5, z=-2.0),
    "thermally-efficient": dict(r=28.19, s=-3.00, t=8.48, u=13.5, v=3.8,
                                w=27.8, x=-2.9, y=9.4, z=-2.1),
}


def p2109_parts(f_mhz, elev_deg, cls):
    c = P2109[cls]
    lf = math.log10(f_mhz / 1000.0)
    lh = c["r"] + c["s"] * lf + c["t"] * lf * lf
    le = 0.212 * abs(elev_deg)
    mu1 = lh + le
    mu2 = c["w"] + c["x"] * lf
    s1 = c["u"] + c["v"] * lf
    s2 = c["y"] + c["z"] * lf
    return lh, le, mu1, mu2, s1, s2


def p2109(f_mhz, elev_deg, prob, cls):
    """Loss not exceeded for probability `prob` (P.2109-2 equations 1 to 10)."""
    _, _, mu1, mu2, s1, s2 = p2109_parts(f_mhz, elev_deg, cls)
    k = ND.inv_cdf(prob)
    a = k * s1 + mu1
    b = k * s2 + mu2
    c = -3.0
    return 10.0 * math.log10(10 ** (0.1 * a) + 10 ** (0.1 * b) + 10 ** (0.1 * c))


def p2109_exceed(f_mhz, elev_deg, cls, margin_db):
    """Probability that the modelled loss exceeds margin_db (bisection).

    The Recommendation is stated as validated only for 0.01 <= P <= 0.99,
    so results outside that range are reported as bounds.
    """
    lo, hi = 0.01, 0.99
    if p2109(f_mhz, elev_deg, lo, cls) >= margin_db:
        return ">99%"
    if p2109(f_mhz, elev_deg, hi, cls) <= margin_db:
        return "<1%"
    for _ in range(60):
        mid = 0.5 * (lo + hi)
        if p2109(f_mhz, elev_deg, mid, cls) < margin_db:
            lo = mid
        else:
            hi = mid
    return "%4.0f%%" % (100.0 * (1.0 - 0.5 * (lo + hi)))


def section_p2109():
    hdr("1. ITU-R P.2109-2 building entry loss  [standard] [modelled]\n"
        "   Statistical model for sharing studies, stated range about 80 MHz to\n"
        "   100 GHz, probabilities 0.01 to 0.99.  Not a measurement at 145/435 MHz.")
    probs = (0.01, 0.10, 0.25, 0.50, 0.75, 0.90, 0.99)
    for f in (F_VHF, F_UHF):
        for cls in ("traditional", "thermally-efficient"):
            lh, _, _, mu2, s1, s2 = p2109_parts(f, 0.0, cls)
            print()
            print("f = %.3f MHz, %s: Lh = %.2f dB, mu2 = %.2f dB, "
                  "sigma1 = %.2f dB, sigma2 = %.2f dB" % (f, cls, lh, mu2, s1, s2))
            print("  elev   " + "".join("  P=%4.2f" % p for p in probs) + "   (dB not exceeded)")
            for el in (0, 10, 30, 60, 90):
                row = "".join("%8.1f" % p2109(f, el, p, cls) for p in probs)
                print("  %3d deg%s" % (el, row))
    print()
    print("Cross-check against _ref/satellite/Astra-6.3/one-way-link-margin.md "
          "(median / 90th percentile):")
    checks = (
        (F_VHF, 10, "traditional", 15.1, 24.3),
        (F_VHF, 10, "thermally-efficient", 39.3, 52.7),
        (F_VHF, 30, "traditional", 17.8, 27.5),
        (F_VHF, 60, "traditional", 23.2, 33.3),
        (F_VHF, 90, "traditional", 29.4, 39.5),
        (F_VHF, 90, "thermally-efficient", 55.7, 69.0),
        (F_UHF, 10, "traditional", 15.3, 25.6),
        (F_UHF, 10, "thermally-efficient", 34.1, 49.0),
        (F_UHF, 30, "traditional", 18.5, 29.4),
        (F_UHF, 30, "thermally-efficient", 37.4, 52.7),
    )
    worst = 0.0
    for f, el, cls, m_ref, p90_ref in checks:
        m = p2109(f, el, 0.5, cls)
        p90 = p2109(f, el, 0.9, cls)
        worst = max(worst, abs(m - m_ref), abs(p90 - p90_ref))
        print("  %.3f MHz %2d deg %-20s here %5.1f / %5.1f   existing %5.1f / %5.1f"
              % (f, el, cls, m, p90, m_ref, p90_ref))
    print("  largest difference from the existing table: %.2f dB" % worst)

    print()
    print("Modelled probability that entry loss EXCEEDS a margin "
          "(fraction of building/location draws):")
    print("  case                                   " +
          "".join("  >%2.0f dB" % m for m in MARGINS))
    for f in (F_VHF, F_UHF):
        for cls in ("traditional", "thermally-efficient"):
            for el in (0, 30, 60):
                row = "".join("%8s" % p2109_exceed(f, el, cls, m) for m in MARGINS)
                print("  %.3f MHz %-20s %2d deg%s" % (f, cls, el, row))
    print()
    print("Elevation term Le = 0.212 dB per degree: +%.1f dB at 30 deg, +%.1f dB at 60 deg,"
          " +%.1f dB at 90 deg in mu1" % (0.212 * 30, 0.212 * 60, 0.212 * 90))


# ---------------------------------------------------------------------------
# 2. Normal-in-decibel arithmetic on published measured medians and spreads
# ---------------------------------------------------------------------------
def section_lognormal():
    hdr("2. Fraction of indoor positions beyond a margin, from published medians\n"
        "   and standard deviations, ASSUMING the loss is normal in decibels\n"
        "   [derived]; the medians and sigmas are [measured] or [standard] as noted")
    cases = (
        ("P.2346-1 Annex 1 planning value, <=200 MHz", 9.0, 3.0, "[standard]"),
        ("P.2346-1 Annex 1 planning value, 600 MHz", 11.0, 6.0, "[standard]"),
        ("P.2346-1 UK houses, UHF", 8.1, 4.7, "[measured]"),
        ("P.2346-1 Germany, 220 MHz (sigma of location)", 9.1, 3.5, "[measured]"),
        ("Rice 1959 via NTIA 92-155, 150 MHz main floor", 22.0, 11.7, "[measured, read from plot]"),
        ("Rice 1959 via NTIA 92-155, 35 MHz main floor", 24.5, 13.7, "[measured, read from plot]"),
        ("Stockholm 460 MHz in-building excess loss", 30.0, 8.0, "[measured]"),
        ("NIST TN 1545 apartment, 162 MHz (below LOS ref.)", 25.9, 10.4, "[measured]"),
        ("NIST TN 1545 ten-storey office, 162 MHz", 42.8, 12.5, "[measured]"),
        ("NIST TN 1545 apartment, 439 MHz", 27.2, 11.0, "[measured]"),
        ("NIST TN 1545 ten-storey office, 448 MHz", 46.7, 14.1, "[measured]"),
        ("Vogel and Torrence 1993, 5 sites, 0.7-1.8 GHz", 10.2, 5.8, "[measured]"),
    )
    print("  %-52s med  sig " % "source" + "".join("  >%2.0f dB" % m for m in MARGINS))
    for name, med, sig, lab in cases:
        row = "".join("%7.0f%%" % (100 * q_exceed(m, med, sig)) for m in MARGINS)
        print("  %-52s %4.1f %4.1f%s  %s" % (name, med, sig, row, lab))
    print()
    print("Rice 1959 standard deviation recovered from the 10/50/90 % points read from the")
    print("reproduced plot (NTIA TM 92-155), sigma = (L90 - L10) / (2 * 1.2816):")
    for name, l10, l50, l90 in (("150 MHz", 8.0, 22.0, 38.0), ("35 MHz", 9.0, 24.5, 44.0)):
        print("  %-8s L10 %.0f, L50 %.1f, L90 %.0f dB -> sigma about %.1f dB"
              % (name, l10, l50, l90, (l90 - l10) / (2 * 1.2816)))
    print("  (NTIA TM 92-155 Table 6A prints 22 dB for 150 MHz, which does not fit its own plot.)")
    print()
    print("  Caution: NIST TN 1545 states that its histograms follow no single standard")
    print("  density, so the NIST rows above are indicative only.")


# ---------------------------------------------------------------------------
# 3. NIST TN 1545 walk-through medians
# ---------------------------------------------------------------------------
def section_nist():
    hdr("3. NIST TN 1545 walk-through statistics (decibels below a line-of-sight\n"
        "   reference outside; includes extra path length; some walks reach the\n"
        "   instrument noise floor, so the largest values are lower bounds) [measured]")
    med150 = [28.2, 37.4, 34.3, 42.5, 62.3, 39.5, 41.4, 17.5, 48.2, 38.6, 42.8, 48.6,
              38.0, 57.9, 61.9, 65.0, 68.9, 25.9, 27.8, 51.2, 35.5, 73.1, 59.9]
    sig150 = [11.8, 15.0, 10.6, 15.8, 18.4, 15.5, 8.7, 7.8, 11.8, 11.8, 12.5, 5.8,
              8.1, 10.3, 12.1, 15.3, 14.4, 10.4, 10.1, 13.8, 13.9, 33.7, 14.6]
    med450 = [42.6, 35.9, 35.7, 29.8, 31.9, 37.8, 22.7, 38.7, 30.7, 46.7, 54.7, 39.9,
              52.6, 56.2, 58.1, 58.9, 27.2, 17.9, 47.6, 38.5, 48.4, 37.1]
    sig450 = [10.3, 15.1, 8.9, 11.3, 17.6, 10.3, 8.4, 12.1, 11.7, 14.1, 5.6, 12.2,
              11.2, 14.0, 13.4, 15.1, 11.0, 9.6, 14.6, 14.6, 28.2, 13.9]

    def quart(v):
        s = sorted(v)
        n = len(s)

        def at(p):
            x = p * (n - 1)
            i = int(math.floor(x))
            j = min(i + 1, n - 1)
            return s[i] + (x - i) * (s[j] - s[i])
        return s[0], at(0.25), at(0.5), at(0.75), s[-1]

    for name, med, sig in (("150 MHz band (154-162 MHz)", med150, sig150),
                           ("450 MHz band (439-449 MHz)", med450, sig450)):
        mn, q1, q2, q3, mx = quart(med)
        print("  %s: %d walks" % (name, len(med)))
        print("     walk medians: min %.1f, quartile %.1f, median %.1f, quartile %.1f, max %.1f dB"
              % (mn, q1, q2, q3, mx))
        print("     walk standard deviations: min %.1f, median %.1f, max %.1f dB"
              % (min(sig), median(sig), max(sig)))
        for m in (13.0, 20.0, 30.0):
            n = sum(1 for x in med if x > m)
            print("     walks whose median exceeds %2.0f dB: %d of %d" % (m, n, len(med)))
    print()
    print("  Entry ramps read from the plotted walks (sample numbers read from plot):")
    ramps = (
        ("Gaithersburg office 162 MHz (Fig. 139)", 50.0, 100),
        ("Gaithersburg office 49.6 MHz (Fig. 138)", 60.0, 150),
        ("Boulder apartment 162-439 MHz (Figs 194-196)", 20.0, 100),
    )
    print("  The report gives 0.5 s to 7 s per sample over the whole campaign and does not")
    print("  state the value for these walks, so the ramp time is only bounded:")
    for name, drop, nsamp in ramps:
        print("     %-46s about %2.0f dB over about %3d samples -> %4.0f s to %4.0f s"
              % (name, drop, nsamp, 0.5 * nsamp, 7.0 * nsamp))
    print("  These walks were single-frequency walks of about 2,500 to 3,800 samples.  At 7 s")
    print("  per sample one walk would last %.1f h to %.1f h, at 0.5 s per sample %.0f min to"
          % (2500 * 7 / 3600.0, 3800 * 7 / 3600.0, 2500 * 0.5 / 60.0))
    print("  %.0f min.  The short interval is therefore the likely one  [review inference],"
          % (3800 * 0.5 / 60.0))
    print("  which puts these ramps near the lower bound: of the order of one minute.")


# ---------------------------------------------------------------------------
# 4. NTIA TM 92-155 preliminary building attenuation model
# ---------------------------------------------------------------------------
def ntia_commercial(f_mhz):
    lf = math.log10(f_mhz)
    return -(-28.6 + 14.9 * lf) if f_mhz < 60.0 else -(1.3 - 1.7 * lf)


def ntia_residential(f_mhz):
    lf = math.log10(f_mhz)
    return -(-23.7 + 8.9 * lf) if f_mhz < 200.0 else -(4.0 - 3.1 * lf)


def section_ntia():
    hdr("4. NTIA TM 92-155 preliminary model (Kobayashi and Patrick 1992)  [modelled]\n"
        "   Curve fits to a literature review; positions about 1 m to 2 m inside the\n"
        "   outer wall; the residential curve rests on ONE house (Smith 1978).")
    print("  f (MHz)   commercial (dB)   residential (dB)")
    for f in (1.0,) + HF_SET + (50.0, F_VHF, F_UHF):
        print("  %7.3f   %10.1f   %14.1f" % (f, ntia_commercial(f), ntia_residential(f)))
    print("  The formulas are as printed (attenuation expressed as a negative gain); the")
    print("  signs are reversed here so that a positive number is a loss.")


# ---------------------------------------------------------------------------
# 5. P.2040-4 single slab at normal incidence
# ---------------------------------------------------------------------------
P2040 = {
    # material: (a, b, c, d, indicative range in GHz as printed in Table 3)
    "concrete": (5.24, 0.0, 0.0462, 0.7822, "1-100"),
    "brick": (3.91, 0.0, 0.0238, 0.16, "1-40"),
    "plasterboard": (2.73, 0.0, 0.0085, 0.9395, "1-100"),
    "wood": (1.99, 0.0, 0.0047, 1.0718, "0.001-100"),
    "glass": (6.31, 0.0, 0.0036, 1.3394, "0.1-100"),
}


def slab_loss_db(material, f_mhz, d_m):
    a, b, c, d, _ = P2040[material]
    fg = f_mhz / 1000.0
    eps = a * fg ** b
    sigma = c * fg ** d
    erc = complex(eps, -17.98 * sigma / fg)
    lam = C_LIGHT / (f_mhz * 1e6)
    root = cmath.sqrt(erc)
    rp = (1 - root) / (1 + root)                 # normal incidence
    q = 2 * math.pi * d_m / lam * root
    t = (1 - rp * rp) * cmath.exp(-1j * q) / (1 - rp * rp * cmath.exp(-2j * q))
    bulk = 1636.0 * sigma / math.sqrt(eps) * d_m  # eq. (27a) dielectric limit
    return -20 * math.log10(abs(t)), bulk, sigma


def section_p2040():
    hdr("5. ITU-R P.2040-4 single homogeneous slab, normal incidence (eq. 43b, 44,\n"
        "   57-59 and Table 3)  [modelled]\n"
        "   Table 3 gives concrete, brick and plasterboard only for about 1 GHz and\n"
        "   above, so the 145 and 435 MHz rows EXTRAPOLATE the fit.  A real wall has\n"
        "   reinforcement, cavities, foil, pipes and openings that this ignores.")
    slabs = (("concrete", 0.20), ("concrete", 0.30), ("brick", 0.22), ("brick", 0.44),
             ("plasterboard", 0.025), ("wood", 0.05), ("glass", 0.012))
    print("  material      thickness   range(GHz)  " +
          "".join("  %7.3f MHz" % f for f in (F_VHF, F_UHF, 1000.0)))
    for mat, d in slabs:
        row = ""
        for f in (F_VHF, F_UHF, 1000.0):
            loss, _, _ = slab_loss_db(mat, f, d)
            row += "  %8.1f dB " % loss
        print("  %-12s  %5.3f m     %-10s%s" % (mat, d, P2040[mat][4], row))
    print("  Homogeneous dielectric slabs give only a few decibels at these frequencies;")
    print("  the measured tens of decibels in section 3 therefore come from metal,")
    print("  reinforcement, several walls and floors in series, and distance.")


# ---------------------------------------------------------------------------
# 6. Space-to-time conversion at walking speed
# ---------------------------------------------------------------------------
def section_space_time():
    hdr("6. Spatial structure converted to time at walking speed  [derived]")
    print("  Half-wavelength spacing of successive minima (P.1406-2 section 3.3 and")
    print("  Turkmani and de Toledo 1991 both state about half a wavelength):")
    print("  f (MHz)    lambda (m)  lambda/2 (m)" + "".join("   @%.2f m/s" % v for v in WALK))
    for f in HF_SET + (50.0, F_VHF, F_UHF, 900.0, 1600.0):
        lam = C_LIGHT / (f * 1e6)
        row = "".join("   %7.2f s" % (0.5 * lam / v) for v in WALK)
        print("  %8.3f   %8.3f   %8.3f   %s" % (f, lam, 0.5 * lam, row))
    print()
    print("  Measured indoor spatial scales (0.5 GHz to 3 GHz, Vogel and Torrence) as time:")
    scales = (
        ("crest-to-trough median, low end", 0.35),
        ("crest-to-trough mean", 0.41),
        ("crest-to-trough median, high end", 0.45),
        ("decorrelation distance, low end", 0.50),
        ("decorrelation distance, average", 0.71),
        ("decorrelation distance, high end", 1.10),
        ("wall-shadow to window/door region (read from scan)", 1.5),
        ("room depth", 4.0),
        ("front room to far-side room", 10.0),
    )
    print("  %-52s  dist (m)" % "scale" + "".join("   @%.2f m/s" % v for v in WALK))
    for name, d in scales:
        row = "".join("   %7.2f s" % (d / v) for v in WALK)
        print("  %-52s  %6.2f  %s" % (name, d, row))
    print()
    print("  Loss gradient with depth behind the outer wall, from the two-distance")
    print("  measurements reproduced in NTIA TM 92-155 (second-hand)  [derived]:")
    grads = (
        ("Mir and White 1974, 0.5 MHz, 1.8 m -> 13.7 m", 55.0, 64.0, 11.9),
        ("Mir and White 1974, 10 MHz, 1.8 m -> 13.7 m", 25.0, 40.0, 11.9),
        ("Mir and White 1974, 70 MHz, 1.8 m -> 13.7 m", 5.0, 16.0, 11.9),
        ("Mir and White 1974, 500 MHz, 1.8 m -> 13.7 m", 8.0, 30.0, 11.9),
        ("Smith 1978 office, 1.0 MHz, 1 m -> 5 m", 28.0, 43.0, 4.0),
        ("Smith 1978 office, 1.5 MHz, 1 m -> 5 m", 24.0, 40.0, 4.0),
        ("Smith 1978 office, 90 MHz, 1 m -> 5 m", 0.0, 2.0, 4.0),
        ("Smith 1978 office, 500 MHz, 1 m -> 5 m", 3.0, 14.0, 4.0),
    )
    print("  %-46s  near   far   dB/m " % "measurement" +
          "".join("  dB/s@%.2f" % v for v in WALK))
    for name, near, far, dist in grads:
        g = (far - near) / dist
        row = "".join("  %9.2f" % (g * v) for v in WALK)
        print("  %-46s  %4.0f  %4.0f  %5.2f %s" % (name, near, far, g, row))
    print("  A straight line between two depths is the only shape these data support.")
    print()
    print("  First Fresnel-zone radius compared with a person (0.3 m to 0.45 m wide),")
    print("  r = sqrt(lambda d1 d2 / (d1 + d2))  [derived]:")
    print("  f (MHz)    person 0.5 m from antenna, 10 m path   person at middle of 10 m path")
    for f in (14.0, F_VHF, F_UHF, 900.0, 1700.0):
        lam = C_LIGHT / (f * 1e6)
        r_near = math.sqrt(lam * 0.5 * 9.5 / 10.0)
        r_mid = math.sqrt(lam * 5.0 * 5.0 / 10.0)
        print("  %8.3f   %10.2f m %28.2f m" % (f, r_near, r_mid))
    print("  The person-blocking measurements (6 dB to 10 dB) are at 0.7 GHz to 1.8 GHz,")
    print("  where a body is comparable with the zone; at 145 MHz it is several times smaller.")
    print()
    print("  Transition time as a fraction of one word, for a transition path of 1.5 m and")
    print("  of 5 m at 1.25 m/s (1.2 s and 4.0 s):")
    for w in WORDS:
        print("     word %6.0f s: %6.2f %%  and %6.2f %%" % (w, 100 * 1.2 / w, 100 * 4.0 / w))


# ---------------------------------------------------------------------------
# 7. Classical Rayleigh fade statistics for a walking terminal
# ---------------------------------------------------------------------------
def rayleigh_stats(rho_db, fd):
    rho = 10 ** (rho_db / 20.0)
    frac = 1.0 - math.exp(-rho * rho)
    lcr = math.sqrt(2 * math.pi) * fd * rho * math.exp(-rho * rho)
    afd = frac / lcr if lcr > 0 else float("inf")
    return frac, lcr, afd


def section_rayleigh():
    hdr("7. Classical Rayleigh (Clarke/Jakes isotropic scattering) fade statistics for\n"
        "   a terminal carried at walking speed  [modelled]\n"
        "   Rayleigh small-scale statistics indoors are reported at 900 MHz and\n"
        "   1800 MHz (Hoffman and Cox 1982; Turkmani and de Toledo 1991); their use\n"
        "   at 145 MHz and at HF, where a room is only a few wavelengths or less,\n"
        "   is an assumption of this script, not a finding.")
    for f in (14.0, F_VHF, F_UHF):
        lam = C_LIGHT / (f * 1e6)
        for v in (1.0, 1.5):
            fd = v / lam
            print()
            print("  f = %.3f MHz, v = %.1f m/s, maximum Doppler %.3f Hz" % (f, v, fd))
            print("    depth re rms   time below   fades per minute   mean fade   mean gap")
            for rho_db in (-3.0, -6.0, -10.0, -13.0, -20.0, -30.0):
                frac, lcr, afd = rayleigh_stats(rho_db, fd)
                gap = 1.0 / lcr - afd
                print("    %6.0f dB     %7.2f %%   %12.2f      %7.3f s  %8.1f s"
                      % (rho_db, 100 * frac, 60 * lcr, afd, gap))
    print()
    print("  Mean fade duration at -10 dB compared with tone durations (ratio fade/tone):")
    print("    f (MHz)   v     fade (s) " + "".join("  tone %5.3f s" % t for t in TONES))
    for f in (14.0, F_VHF, F_UHF):
        lam = C_LIGHT / (f * 1e6)
        for v in (1.0, 1.5):
            _, _, afd = rayleigh_stats(-10.0, v / lam)
            row = "".join("  %12.2f" % (afd / t) for t in TONES)
            print("    %7.3f  %3.1f  %8.3f %s" % (f, v, afd, row))


# ---------------------------------------------------------------------------
# 8. Man-made noise
# ---------------------------------------------------------------------------
P372 = {  # category: (c, d) with Fam = c - d log10(f MHz), stated for 0.3 to 250 MHz
    "city": (76.8, 27.7),
    "residential": (72.5, 27.7),
    "rural": (67.2, 27.7),
    "quiet rural": (53.6, 28.6),
    "galactic": (52.0, 23.0),
}


def fam(cat, f_mhz):
    c, d = P372[cat]
    return c - d * math.log10(f_mhz)


def snr_loss(fa_out_db, rise_db, nf_db):
    """Loss of signal-to-noise ratio when external noise rises by rise_db.

    Operating noise factor f = fa + fr - 1 for a lossless antenna (P.372).
    """
    fr = 10 ** (nf_db / 10.0)
    fo = 10 ** (fa_out_db / 10.0) + fr - 1.0
    fi = 10 ** ((fa_out_db + rise_db) / 10.0) + fr - 1.0
    return 10 * math.log10(fi / fo)


def section_noise():
    hdr("8. Man-made noise: ITU-R P.372-13 median outdoor Fam = c - d log f\n"
        "   (decibels above kT0b)  [standard]; formula stated for 0.3 MHz to 250 MHz,\n"
        "   so 435 MHz is not covered by it")
    cats = ("city", "residential", "rural", "quiet rural", "galactic")
    print("  f (MHz)   " + "".join("%13s" % c for c in cats))
    for f in HF_SET + (50.0, F_VHF):
        print("  %7.3f   " % f + "".join("%13.1f" % fam(c, f) for c in cats))
    print()
    print("  P.372-13 measured medians, Europe 2006-07 (Tables 3 and 5)  [measured]")
    print("    210 MHz city: outdoor 16, indoor 14 -> indoor minus outdoor %+d dB" % (14 - 16))
    print("    210 MHz residential: outdoor 8, indoor 5 -> %+d dB" % (5 - 8))
    print("    425 MHz city: outdoor 6, indoor 16 -> %+d dB" % (16 - 6))
    print("    425 MHz residential: outdoor 4, indoor 3 -> %+d dB" % (3 - 4))
    print()
    print("  Loss of signal-to-noise ratio when the external noise rises indoors,")
    print("  for a receiver of noise figure NF  [derived]")
    print("    outdoor Fa   rise    NF 2 dB   NF 5 dB   NF 10 dB")
    for fa_out, lab in ((fam("residential", 14.0), "14 MHz residential"),
                        (fam("residential", F_VHF), "145.865 MHz residential"),
                        (fam("rural", F_VHF), "145.865 MHz rural"),
                        (4.0, "425 MHz residential (measured 4 dB)"),
                        (6.0, "425 MHz city (measured 6 dB)")):
        for rise in (10.0, 20.0, 40.0):
            row = "".join("%9.1f " % snr_loss(fa_out, rise, nf) for nf in (2.0, 5.0, 10.0))
            print("    %6.1f dB  %4.0f dB %s  %s" % (fa_out, rise, row, lab))
    print("  Rises of 10 dB are the measured 425 MHz city indoor value (P.372-13); 20 dB to")
    print("  40 dB is the range Leferink et al. 2010 report for semi-enclosed environments.")


# ---------------------------------------------------------------------------
# 9. Energy left when a loss covers part of a word
# ---------------------------------------------------------------------------
def section_energy():
    hdr("9. Total received energy left when a loss of L dB covers a fraction p of a\n"
        "   word, relative to no loss: 10 log10(1 - p (1 - 10^(-L/10)))  [derived]\n"
        "   Plain arithmetic on energy; it says nothing about what any code recovers.")
    fr = (0.1, 0.25, 0.5, 0.75, 0.9, 1.0)
    print("   L (dB)  " + "".join("   p=%4.2f" % p for p in fr))
    for loss in (3.0, 6.0, 10.0, 15.0, 20.0, 30.0, 60.0):
        row = ""
        for p in fr:
            rem = 1.0 - p * (1.0 - 10 ** (-loss / 10.0))
            row += "%9.2f" % (10 * math.log10(rem))
        print("   %5.0f   %s" % (loss, row))
    print()
    print("  Fraction of a word that may sit behind a deep loss (L -> infinity) before")
    print("  the total energy falls by a given margin: p = 1 - 10^(-M/10)")
    for m in MARGINS:
        print("     margin %4.1f dB -> %5.1f %% of the word" % (m, 100 * (1 - 10 ** (-m / 10.0))))


# ---------------------------------------------------------------------------
# 10. Sums used in the review's summary table
# ---------------------------------------------------------------------------
def section_sums():
    hdr("10. Level below an unobstructed outdoor reference antenna: entry loss plus\n"
        "    body/carry loss  [derived]; each addend is labelled in the review.  Adding\n"
        "    median values in decibels assumes the effects are independent.  The body\n"
        "    term is a standing offset that is present outdoors as well; only the\n"
        "    entry term (and any change of carry position or heading) is the CHANGE\n"
        "    that happens when the person walks through the door.")
    rows = (
        ("145 MHz moderate: house 5..10 + radio at head height 10", 5, 10, 10, 10),
        ("145 MHz severe: large building 22..38 + radio at waist 19", 22, 38, 19, 19),
        ("145 MHz worst: deep interior 58..73 + waist/null 19..30", 58, 73, 19, 30),
        ("435 MHz moderate: house 5..9 + head height 4.5", 5, 9, 4.5, 4.5),
        ("435 MHz severe: large building 27..47 + waist 13", 27, 47, 13, 13),
        ("435 MHz worst: deep interior 53..59 + hip pager/reverse heading 20..22", 53, 59, 20, 22),
        ("HF moderate: house 7 (7 MHz point) .. 17 (30 MHz point), no body figure", 7, 17, 0, 0),
        ("HF severe: steel/concrete near wall 15..27, no body figure", 15, 27, 0, 0),
        ("HF worst: deep interior 34..40, no body figure", 34, 40, 0, 0),
    )
    for name, e_lo, e_hi, b_lo, b_hi in rows:
        print("  %-72s -> %5.1f .. %5.1f dB" % (name, e_lo + b_lo, e_hi + b_hi))
    print()
    print("  For comparison, operator margins named in the brief: 13 dB (satellite default).")
    print("  Every severe and worst row above exceeds 13 dB before any small-scale fading,")
    print("  and does so on the entry term alone.")


def main():
    print("review-building-entry-body-and-pedestrian-transitions: arithmetic output")
    print("Theoretical and derived values only; see the review for sources and labels.")
    section_p2109()
    section_lognormal()
    section_nist()
    section_ntia()
    section_p2040()
    section_space_time()
    section_rayleigh()
    section_noise()
    section_energy()
    section_sums()


if __name__ == "__main__":
    main()

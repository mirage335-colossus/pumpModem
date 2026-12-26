#!/usr/bin/env python3
"""Arithmetic for review-blockage-shadowing-state-statistics.md.

THEORETICAL / DERIVED VALUES ONLY.  Nothing here is a measurement.  Every
table converts or combines numbers that a cited source states (labelled in
the review as [standard], [measured], [modelled] or [documentation]) and the
results carry the label [derived] or [review inference] in the review.

Run:  python3 -I review-blockage-shadowing-state-statistics.py \
          > review-blockage-shadowing-state-statistics.out.txt

Standard library only.  Assumptions are printed with each section.

Sources of the input numbers (see the review for full citations):
  P681-11  Rec. ITU-R P.681-11 (08/2019), Annex 1 section 4 and 6, Annex 2
  P681-6   Rec. ITU-R P.681-6 (04/2003, superseded), section 6.2, Table 5
  P526-16  Rec. ITU-R P.526-16 (11/2025), section 4.1, equations (26)-(31)
  GV98     Goldhirsh and Vogel, Handbook (December 1998), Tables 5-3, 5-4,
           10-1, 10-4, 11-4, 11-6
  ETSI     ETSI TS 102 584 V1.1.1 (2008-12), Tables A.11 and A.12
           (three-state parameters attributed there to Perez-Fontan et al.)
  P2145-2  Report ITU-R P.2145-2 (2017), section 4.3 geometric parameters
"""

import math
from statistics import NormalDist

ND = NormalDist()
C0 = 299792458.0
RE = 6371.0          # km, mean Earth radius
MU = 398600.4418     # km^3/s^2

SPEEDS = [            # label, m/s
    ("walk 1.0 m/s", 1.0),
    ("walk 1.5 m/s", 1.5),
    ("vehicle 50 km/h", 50 / 3.6),
    ("vehicle 90 km/h", 25.0),
]


def hdr(title):
    print()
    print("=" * 78)
    print(title)
    print("=" * 78)


def fmt_t(seconds):
    """Human-readable duration."""
    if seconds != seconds or seconds == float("inf"):
        return "inf"
    if seconds < 1.0:
        return "%.0f ms" % (seconds * 1000.0)
    if seconds < 120.0:
        return "%.1f s" % seconds
    if seconds < 7200.0:
        return "%.1f min" % (seconds / 60.0)
    return "%.1f h" % (seconds / 3600.0)


# ---------------------------------------------------------------------------
# lognormal helpers (natural-log parameters, lengths in metres)
# ---------------------------------------------------------------------------

def logn_mean(mu, sigma):
    return math.exp(mu + sigma * sigma / 2.0)


def logn_quantile(mu, sigma, p):
    return math.exp(mu + sigma * ND.inv_cdf(p))


def logn_trunc_mean(mu, sigma, dmin):
    """Mean of a lognormal truncated below at dmin: P.681-11 equation (17a)."""
    a = (math.log(dmin) - (mu + sigma * sigma)) / (sigma * math.sqrt(2.0))
    b = (math.log(dmin) - mu) / (sigma * math.sqrt(2.0))
    return logn_mean(mu, sigma) * (1.0 - math.erf(a)) / (1.0 - math.erf(b))


def logn_trunc_quantile(mu, sigma, dmin, p):
    """Quantile p of the event-count distribution truncated below at dmin."""
    f0 = ND.cdf((math.log(dmin) - mu) / sigma)
    return math.exp(mu + sigma * ND.inv_cdf(f0 + p * (1.0 - f0)))


def logn_trunc_length_share_above(mu, sigma, dmin, d):
    """Share of total state LENGTH (not of event count) that lies in events
    longer than d, for a lognormal truncated below at dmin.  The
    length-weighted lognormal has location mu + sigma^2."""
    d = max(d, dmin)
    num = 1.0 - ND.cdf((math.log(d) - mu - sigma * sigma) / sigma)
    den = 1.0 - ND.cdf((math.log(dmin) - mu - sigma * sigma) / sigma)
    return num / den


# ---------------------------------------------------------------------------
# 1. Two-state good/bad lengths quoted by GV98 Table 11-6 (Cygan et al. 1988)
# ---------------------------------------------------------------------------

def section_1():
    hdr("1. Two-state (Gilbert-Elliott) mean lengths, GV98 Table 11-6\n"
        "   L band, elevation 21-24 deg, DLR MARECS data (Cygan et al. 1988,\n"
        "   read second-hand in GV98).  Mean lengths in metres; a first-order\n"
        "   Markov chain implies GEOMETRIC (exponential) run lengths, so\n"
        "   P(run > x) = exp(-x/mean).")
    rows = [("urban", 24.0, 88.0), ("suburban", 45.0, 60.0),
            ("highway", 704.0, 161.0)]
    print("%-9s %8s %8s %9s" % ("env", "good m", "bad m", "bad share"))
    for env, lg, lb in rows:
        print("%-9s %8.0f %8.0f %9.2f" % (env, lg, lb, lb / (lg + lb)))
    print()
    print("Mean durations by speed (good / bad):")
    for env, lg, lb in rows:
        for lab, v in SPEEDS:
            print("  %-9s %-16s good %-9s bad %-9s" %
                  (env, lab, fmt_t(lg / v), fmt_t(lb / v)))
    print()
    print("Exponential tail implied by the first-order chain, bad state:")
    print("  %-9s %12s %12s %12s" % ("env", "P(bad>100m)", "P(bad>300m)",
                                     "P(bad>1km)"))
    for env, lg, lb in rows:
        print("  %-9s %12.3f %12.4f %12.2e" %
              (env, math.exp(-100 / lb), math.exp(-300 / lb),
               math.exp(-1000 / lb)))


# ---------------------------------------------------------------------------
# 2. P.681-11 two-state semi-Markov model, Annex 2, 2.2 GHz
# ---------------------------------------------------------------------------
# env, elev, (muG, sigG, dminG), (muB, sigB, dminB), muMA_G, muMA_B, f1, f2
P681 = [
    ("urban", 20, (2.0042, 1.2049, 3.9889), (3.689, 0.9796, 10.3114), -3.3681, -18.1771, 0.0870, 2.8469),
    ("urban", 30, (2.7332, 1.1030, 7.3174), (2.7582, 1.2210, 5.7276), -2.3773, -17.4276, 0.1378, 3.3733),
    ("urban", 45, (3.0639, 1.6980, 10.0), (2.9108, 1.2602, 6.0), -1.8225, -15.4844, 0.0744, 2.1423),
    ("urban", 60, (2.8135, 1.5962, 10.0), (2.0211, 0.6568, 1.9126), -1.5872, -14.1435, -0.1285, 5.4991),
    ("urban", 70, (4.2919, 2.4703, 118.3312), (2.1012, 1.0341, 4.8569), -1.8434, -12.9383, -0.0826, 2.8824),
    ("suburban", 20, (2.2201, 1.2767, 2.2914), (2.2657, 1.3812, 2.5585), -2.7191, -13.8808, 0.2904, 1.0324),
    ("suburban", 30, (3.0138, 1.4161, 8.3214), (2.4521, 0.7637, 5.9087), -0.7018, -11.9823, 0.1091, 3.3000),
    ("suburban", 45, (4.5857, 1.3918, 126.8375), (2.2414, 0.7884, 4.3132), -1.1496, -10.3806, 0.5766, 0.7163),
    ("suburban", 60, (3.4124, 1.4331, 19.5431), (1.9922, 0.7132, 3.1213), -0.7811, -12.1436, -0.4097, 8.7440),
    ("suburban", 70, (4.2919, 2.4703, 118.3312), (2.1012, 1.0341, 4.8569), -1.8434, -12.9383, -0.0826, 2.8824),
    ("village", 20, (2.7663, 1.1211, 6.5373), (2.2328, 1.3788, 2.8174), -2.5017, -15.2300, 0.0644, 2.6740),
    ("village", 30, (2.4246, 1.3025, 5.4326), (1.8980, 1.0505, 2.4696), -2.2284, -15.1583, -0.0576, 3.3977),
    ("village", 45, (2.8402, 1.4563, 10.4906), (1.8509, 0.8736, 2.6515), -1.2871, -12.6718, -0.0493, 5.3952),
    ("village", 60, (3.7630, 1.2854, 17.6726), (1.7192, 1.1420, 2.5981), -0.5364, -9.5399, -0.8818, 10.1610),
    ("village", 70, (4.0717, 1.2475, 30.8829), (1.5673, 0.5948, 2.1609), -0.3340, -8.3686, -0.3483, 5.1244),
    ("rural wooded", 20, (2.1597, 1.3766, 2.0744), (1.9587, 1.5465, 1.3934), -0.8065, -10.6615, 0.0550, 2.6383),
    ("rural wooded", 30, (2.5579, 1.2444, 3.5947), (2.3791, 1.1778, 2.2800), -1.3214, -10.4240, 0.0256, 3.8527),
    ("rural wooded", 45, (3.1803, 1.3427, 6.7673), (2.5382, 1.1291, 3.3683), -0.9902, -10.2891, 0.2803, 4.0004),
    ("rural wooded", 60, (2.9322, 1.3234, 5.7209), (2.1955, 1.1115, 1.6512), -0.6153, -9.9595, 0.1099, 4.2183),
    ("rural wooded", 70, (3.8768, 1.4738, 16.0855), (1.8445, 0.8874, 2.9629), -0.7818, -6.7769, -0.3914, 6.6931),
    ("residential", 20, (2.5818, 1.7310, 9.2291), (1.7136, 1.1421, 1.6385), -0.8449, -10.8315, 0.0994, 2.4200),
    ("residential", 30, (3.2810, 1.4200, 14.4825), (1.8414, 0.9697, 2.7681), -1.3799, -11.1669, 0.0196, 3.9374),
    ("residential", 60, (3.255, 1.287, 6.47), (3.277, 1.260, 7.81), 0.0, -2.32, -1.591, 12.274),
    ("residential", 70, (4.3291, 0.7249, 27.3637), (3.4534, 0.9763, 8.9481), -0.1625, -1.6084, 3.0127, 6.2345),
]


def section_2():
    hdr("2. P.681-11 two-state semi-Markov model, Annex 2, 2.2 GHz tables\n"
        "   (helicopter measurements, medium-sized city in France, antenna\n"
        "   gain < 5 dBi).  Durations are lognormal in METRES of terminal\n"
        "   travel, truncated below at durmin.  Mean by equation (17a).\n"
        "   Mean transition length <dur>T = f1*(muMA_G - muMA_B) + f2 (the\n"
        "   truncation range [0.1, 0.9] is symmetric, so equation (17b)\n"
        "   reduces to this).  pB by equation (19b).")
    print("%-13s %3s | %6s %6s %6s %7s | %6s %6s %6s %7s | %5s %5s | %5s" % (
        "env", "el", "G med", "G mean", "G p90", "G p99",
        "B med", "B mean", "B p90", "B p99", "trans", "pB", "MA_B"))
    out = []
    for env, el, g, b, mag, mab, f1, f2 in P681:
        gmed = logn_trunc_quantile(g[0], g[1], g[2], 0.5)
        gmean = logn_trunc_mean(*g)
        g90 = logn_trunc_quantile(g[0], g[1], g[2], 0.9)
        g99 = logn_trunc_quantile(g[0], g[1], g[2], 0.99)
        bmed = logn_trunc_quantile(b[0], b[1], b[2], 0.5)
        bmean = logn_trunc_mean(*b)
        b90 = logn_trunc_quantile(b[0], b[1], b[2], 0.9)
        b99 = logn_trunc_quantile(b[0], b[1], b[2], 0.99)
        dt = f1 * (mag - mab) + f2
        pb = (bmean + dt) / (gmean + bmean + 2.0 * dt)
        out.append((env, el, gmean, bmean, b90, b99, pb, b, g))
        print("%-13s %3d | %6.1f %6.1f %6.0f %7.0f | %6.1f %6.1f %6.0f %7.0f | %5.1f %5.2f | %5.1f" % (
            env, el, gmed, gmean, g90, g99, bmed, bmean, b90, b99, dt, pb, mab))
    print()
    print("Columns: median, mean, 90th and 99th percentile of EVENT lengths (m);")
    print("trans = mean transition length (m); pB = share of distance in BAD;")
    print("MA_B = mean direct-signal level in BAD events (dB relative to LOS).")

    print()
    print("Share of BAD-state DISTANCE (i.e. of blocked time at constant speed)")
    print("contained in BAD events longer than 10, 30, 100, 300 m:")
    print("%-13s %3s | %6s %6s %6s %6s" % ("env", "el", ">10m", ">30m",
                                            ">100m", ">300m"))
    for env, el, gmean, bmean, b90, b99, pb, b, g in out:
        print("%-13s %3d | %6.2f %6.2f %6.2f %6.3f" % (
            env, el,
            logn_trunc_length_share_above(b[0], b[1], b[2], 10.0),
            logn_trunc_length_share_above(b[0], b[1], b[2], 30.0),
            logn_trunc_length_share_above(b[0], b[1], b[2], 100.0),
            logn_trunc_length_share_above(b[0], b[1], b[2], 300.0)))

    print()
    print("BAD event duration in TIME (mean / 90th / 99th percentile of events):")
    for lab, v in SPEEDS:
        print("  -- %s" % lab)
        for env, el, gmean, bmean, b90, b99, pb, b, g in out:
            if el in (20, 30, 45):
                print("     %-13s %3d deg  mean %-9s p90 %-9s p99 %-9s good mean %-9s" % (
                    env, el, fmt_t(bmean / v), fmt_t(b90 / v),
                    fmt_t(b99 / v), fmt_t(gmean / v)))


# ---------------------------------------------------------------------------
# 3. Fade / non-fade duration models (P.681-11 4.1.2, 4.1.3; GV98 ch. 5)
# ---------------------------------------------------------------------------

def section_3():
    hdr("3. Roadside-tree fade and non-fade duration models (5 dB threshold,\n"
        "   1.5 GHz, 51 deg elevation; P.681-11 equations (6), (7); GV98\n"
        "   equations (5-1), (5-6)).  Fade duration lognormal, alpha = 0.22 m,\n"
        "   sigma = 1.215.  Non-fade duration P(NFD > d) = beta * d^-gamma\n"
        "   percent.")
    a, s = 0.22, 1.215
    print("Fade duration (m): median %.3f, mean %.3f, p90 %.2f, p99 %.2f, p99.9 %.2f" % (
        a, a * math.exp(s * s / 2), a * math.exp(ND.inv_cdf(0.9) * s),
        a * math.exp(ND.inv_cdf(0.99) * s), a * math.exp(ND.inv_cdf(0.999) * s)))
    print("Share of faded DISTANCE in fades longer than 1 m: %.2f ; 3 m: %.2f ; 10 m: %.3f" % tuple(
        1.0 - ND.cdf((math.log(d) - math.log(a) - s * s) / s) for d in (1.0, 3.0, 10.0)))
    for lab, v in SPEEDS:
        print("  %-16s median %-8s p90 %-8s p99 %-8s" % (
            lab, fmt_t(a / v), fmt_t(a * math.exp(ND.inv_cdf(0.9) * s) / v),
            fmt_t(a * math.exp(ND.inv_cdf(0.99) * s) / v)))
    print()
    for name, beta, gamma in (("moderate", 20.54, 0.58), ("extreme", 11.71, 0.8371)):
        d10 = (beta / 10.0) ** (1.0 / gamma)
        d50 = (beta / 50.0) ** (1.0 / gamma)
        d90 = (beta / 90.0) ** (1.0 / gamma)
        d100 = (beta / 100.0) ** (1.0 / gamma)
        d1 = (beta / 1.0) ** (1.0 / gamma)
        print("Non-fade, %-8s beta %.2f gamma %.4f: exceeded by 90%% of events %.3f m, "
              "50%% %.3f m, 10%% %.2f m, 1%% %.1f m; formula reaches 100%% at %.3f m" % (
                  name, beta, gamma, d90, d50, d10, d1, d100))
        print("   gamma < 1, so the mean of an untruncated power law diverges: the mean")
        print("   clear length is set by the longest clear stretch in the record.")
    print()
    print("Share of distance on which the fade exceeds a threshold, Australian tree-")
    print("lined roads, 1.5 GHz, 51 deg (GV98 equation (5-3): P = u*exp(-v*A) percent;")
    print("moderate u 17.57 v 0.2184 for 2-13 dB, extreme u 95.78 v 0.1951 for 2-15 dB):")
    for name, u, v, top in (("moderate", 17.57, 0.2184, 13), ("extreme", 95.78, 0.1951, 15)):
        print("   %-8s " % name + ", ".join("%2d dB: %5.1f%%" % (a, u * math.exp(-v * a))
                                         for a in (3, 5, 10, 13, 15) if a <= top))
    print()
    print("GV98 section 5.7 quotes non-fade distances of 0.22 m (moderate) and 0.18 m")
    print("(extreme) at the '90%' level, and its section 5.10 quotes the same two")
    print("distances at the 50% level.  The fitted formula above gives them at 50%,")
    print("so the '90%' in section 5.7 is taken to be a misprint.")


# ---------------------------------------------------------------------------
# 4. P.681-6 (superseded) three-state duration model, Table 5
# ---------------------------------------------------------------------------

def section_4():
    hdr("4. P.681-6 (2003, superseded) three-state durations, Table 5\n"
        "   1.5 GHz, GSO satellite, London suburbs in winter, van, omni antenna;\n"
        "   states by 5 and 10 dB thresholds on local mean power.\n"
        "   State A (clear): P(D > d) = beta * d^-gamma; states B (shadowed) and\n"
        "   C (blocked): lognormal with median alpha (m), sigma.")
    rows = [  # env, elev, betaA, gammaA, aB, sB, aC, sC, pBA, pBC
        ("Suburban (I)", 29, 0.88, 0.61, 1.73, 1.11, 2.62, 0.98, 0.65, 0.35),
        ("Suburban (II)", 13, 0.83, 0.66, 1.89, 0.93, 3.28, 1.04, 0.65, 0.35),
        ("Wooded", 29, 0.60, 0.84, 2.05, 1.05, 1.55, 1.02, 0.42, 0.58),
    ]
    print("State occurrence probabilities of P.681-6 section 6.1 (1.5-2.5 GHz):")
    print("P_A = 1 - a*(90-el)^2, P_C = (1-P_A)/(1+b), P_B = b*P_C; urban a 1.43e-4,")
    print("b 1/4; suburban a 6.0e-5, b 4.  Stated range 10 to 90 deg.")
    print("   el  | urban  A     B     C   | suburban A     B     C")
    for el in (10, 20, 30, 45, 60, 80):
        cells = []
        for a, b in ((1.43e-4, 0.25), (6.0e-5, 4.0)):
            pa = 1.0 - a * (90 - el) ** 2
            pc = (1.0 - pa) / (1.0 + b)
            cells.append("%5.2f %5.2f %5.2f" % (pa, b * pc, pc))
        print("   %2d  |     %s |       %s" % (el, cells[0], cells[1]))
    print()
    for env, el, bA, gA, aB, sB, aC, sC, pBA, pBC in rows:
        mB = aB * math.exp(sB * sB / 2)
        mC = aC * math.exp(sC * sC / 2)
        pairs = pBC / pBA           # expected number of (C,B) pairs per episode
        episode = mB * (1 + pairs) + mC * pairs
        print("%-14s el %2d: clear P(D>10 m) %.3f, P(D>100 m) %.3f, P(D>1 km) %.4f" % (
            env, el, bA * 10 ** -gA, bA * 100 ** -gA, bA * 1000 ** -gA))
        print("   shadowed B: median %.2f mean %.2f p99 %.1f m | blocked C: median %.2f "
              "mean %.2f p99 %.1f m" % (
                  aB, mB, aB * math.exp(ND.inv_cdf(0.99) * sB),
                  aC, mC, aC * math.exp(ND.inv_cdf(0.99) * sC)))
        print("   mean non-clear episode B(CB)^k: %.1f m  -> %s at 1.0 m/s, %s at 1.5 m/s, "
              "%s at 50 km/h" % (episode, fmt_t(episode / 1.0),
                                 fmt_t(episode / 1.5), fmt_t(episode / (50 / 3.6))))


# ---------------------------------------------------------------------------
# 5. Three-state first-order Markov model (ETSI TS 102 584 Table A.12)
# ---------------------------------------------------------------------------

def stationary3(P):
    # power iteration
    w = [1 / 3.0] * 3
    for _ in range(5000):
        w = [sum(w[i] * P[i][j] for i in range(3)) for j in range(3)]
    return w


def section_5():
    hdr("5. Three-state first-order Markov model, S band, 40 deg elevation\n"
        "   (ETSI TS 102 584 V1.1.1 Table A.12, attributed there to\n"
        "   Perez-Fontan et al.).  State 1 LOS, 2 shadowing, 3 deep shadow.\n"
        "   The chain steps once per minimum state length Lframe (m), so the\n"
        "   run length of state i is geometric with mean Lframe_i/(1-Pii).")
    envs = [
        ("Open", [[0.9530, 0.0431, 0.0039], [0.0515, 0.9347, 0.0138], [0.0334, 0.0238, 0.9428]],
         [0.5, 0.375, 0.125], [8.9, 7.5, 4.0], 2.5),
        ("Suburban", [[0.8177, 0.1715, 0.0108], [0.1544, 0.7997, 0.0459], [0.1400, 0.1433, 0.7167]],
         [0.4545, 0.4545, 0.091], [5.2, 3.7, 3.0], 1.7),
        ("Intermediate tree shadow", [[0.7193, 0.1865, 0.0942], [0.1848, 0.7269, 0.0883], [0.1771, 0.0971, 0.7258]],
         [0.3929, 0.3571, 0.25], [6.3, 6.3, 4.5], 1.5),
    ]
    for name, P, W, L, dcorr in envs:
        w = stationary3(P)
        means = [L[i] / (1.0 - P[i][i]) for i in range(3)]
        # distance-weighted occupancy implied by the chain and frame lengths
        tot = sum(w[i] * L[i] for i in range(3))
        occ = [w[i] * L[i] / tot for i in range(3)]
        # mean non-LOS episode (states 2,3 merged)
        # E2 = L2 + P22 E2 + P23 E3 ; E3 = L3 + P32 E2 + P33 E3
        a11, a12, b1 = 1 - P[1][1], -P[1][2], L[1]
        a21, a22, b2 = -P[2][1], 1 - P[2][2], L[2]
        det = a11 * a22 - a12 * a21
        E2 = (b1 * a22 - a12 * b2) / det
        E3 = (a11 * b2 - a21 * b1) / det
        q2 = P[0][1] / (P[0][1] + P[0][2])
        epi = q2 * E2 + (1 - q2) * E3
        print("%s (correlation distance %.1f m)" % (name, dcorr))
        print("   table state probabilities W      : %.3f %.3f %.3f" % tuple(W))
        print("   chain stationary (per frame)     : %.3f %.3f %.3f" % tuple(w))
        print("   chain occupancy by distance      : %.3f %.3f %.3f" % tuple(occ))
        print("   mean run length (m) LOS/shad/deep: %.1f %.1f %.1f" % tuple(means))
        print("   mean non-LOS episode (2 or 3)    : %.1f m ; mean LOS run %.1f m" % (epi, means[0]))
        for i, lab in ((0, "LOS"), (2, "deep")):
            print("   P(%s run > 50 m) %.3f ; > 100 m %.4f ; > 300 m %.2e" % (
                lab, P[i][i] ** (50.0 / L[i]), P[i][i] ** (100.0 / L[i]),
                P[i][i] ** (300.0 / L[i])))
        for lab, v in SPEEDS:
            print("   %-16s LOS run %-8s non-LOS episode %-8s deep run %-8s" % (
                lab, fmt_t(means[0] / v), fmt_t(epi / v), fmt_t(means[2] / v)))


# ---------------------------------------------------------------------------
# 6. Knife-edge diffraction (P.526-16 4.1): depth and width of a shadow edge
# ---------------------------------------------------------------------------

def fresnel_cs(v, n=4000):
    """C(v), S(v) = integral_0^v cos/sin(pi t^2 / 2) dt, Simpson rule."""
    if v == 0.0:
        return 0.0, 0.0
    sign = 1.0 if v > 0 else -1.0
    x = abs(v)
    n = max(n, int(x * 2000)) // 2 * 2
    h = x / n
    c = s = 0.0
    for i in range(n + 1):
        t = i * h
        wgt = 1.0 if i in (0, n) else (4.0 if i % 2 else 2.0)
        ph = math.pi * t * t / 2.0
        c += wgt * math.cos(ph)
        s += wgt * math.sin(ph)
    return sign * c * h / 3.0, sign * s * h / 3.0


def J_exact(v):
    c, s = fresnel_cs(v)
    amp = math.sqrt((1 - c - s) ** 2 + (c - s) ** 2) / 2.0
    return -20.0 * math.log10(amp)


def J_approx(v):
    return 6.9 + 20.0 * math.log10(math.sqrt((v - 0.1) ** 2 + 1.0) + v - 0.1)


def nu_for_loss(target):
    lo, hi = -0.75, 40.0
    for _ in range(60):
        mid = (lo + hi) / 2.0
        if J_exact(mid) < target:
            lo = mid
        else:
            hi = mid
    return (lo + hi) / 2.0


def section_6():
    hdr("6. Knife-edge shadow boundary (P.526-16 equations (26)-(31)), source at\n"
        "   infinity (satellite): nu = h*sqrt(2/(lambda*d1)) = theta*sqrt(2*d1/lambda)\n"
        "   where d1 is the distance from terminal to obstacle, h the height of\n"
        "   the edge above the ray and theta = h/d1 the angle by which the ray\n"
        "   is below the edge (small angles; P.526 states theta < about 0.2 rad).")
    print("nu     J exact (dB)   J approx eq.(31) (dB)")
    for v in (-0.78, -0.5, 0.0, 0.5, 1.0, 1.5, 2.0, 3.0, 5.0, 7.0, 10.0):
        print("%5.2f  %8.2f       %8.2f" % (v, J_exact(v), J_approx(v)))
    levels = [1.0, 3.0, 6.0, 10.0, 13.0, 16.0, 20.0, 25.0, 30.0]
    nus = {L: nu_for_loss(L) for L in levels}
    print()
    print("nu at which the loss reaches a level: " +
          ", ".join("%g dB: %.2f" % (L, nus[L]) for L in levels))
    print()
    print("First Fresnel-zone radius at the obstacle, sqrt(lambda*d1) (m), and")
    print("angular width of the transition between loss levels (degrees):")
    freqs = [("145 MHz", 145e6), ("435 MHz", 435e6), ("1.5 GHz", 1.5e9)]
    dists = [20.0, 100.0, 1000.0, 10000.0, 30000.0]
    print("%-8s %8s | %7s | %10s %10s %10s" % (
        "freq", "d1 (m)", "r1 (m)", "1->20 dB", "3->13 dB", "6->30 dB"))
    table = {}
    for fl, f in freqs:
        lam = C0 / f
        for d in dists:
            k = math.sqrt(lam / (2.0 * d))      # radians per unit nu
            w1 = math.degrees((nus[20.0] - nus[1.0]) * k)
            w2 = math.degrees((nus[13.0] - nus[3.0]) * k)
            w3 = math.degrees((nus[30.0] - nus[6.0]) * k)
            table[(fl, d)] = (w1, w2, w3)
            flag = " (beyond small-angle validity)" if max(w1, w3) > 11.5 else ""
            print("%-8s %8.0f | %7.1f | %10.2f %10.2f %10.2f%s" % (
                fl, d, math.sqrt(lam * d), w1, w2, w3, flag))
    print()
    print("Time for the loss to fall from 20 dB to 1 dB as a satellite rises")
    print("squarely over the edge, for elevation rates 0.02, 0.05, 0.07, 0.3 deg/s:")
    rates = [0.02, 0.05, 0.07, 0.3]
    print("%-8s %8s | %s" % ("freq", "d1 (m)", "  ".join("%9s" % ("%.2f d/s" % r) for r in rates)))
    for fl, f in freqs:
        for d in dists:
            w1 = table[(fl, d)][0]
            print("%-8s %8.0f | %s" % (fl, d, "  ".join("%9s" % fmt_t(w1 / r) for r in rates)))
    print()
    print("Angle BELOW the geometric skyline at which the knife-edge loss equals a")
    print("margin of 10, 13 or 20 dB (the loss is 6.0 dB exactly at the skyline), and")
    print("the time by which a satellite rising at 0.05 deg/s is usable before it")
    print("clears the skyline geometrically:")
    print("%-8s %8s | %18s %18s %18s" % ("freq", "d1 (m)", "10 dB", "13 dB", "20 dB"))
    for fl, f in freqs:
        lam = C0 / f
        for d in (1000.0, 10000.0, 30000.0):
            k = math.degrees(math.sqrt(lam / (2.0 * d)))
            print("%-8s %8.0f | %s" % (fl, d, " ".join(
                "%7.2f deg %7s" % (nus[L] * k, fmt_t(nus[L] * k / 0.05))
                for L in (10.0, 13.0, 20.0))))
    print("Angle ABOVE the geometric skyline at which the loss has fallen to 1 dB:")
    for fl, f in freqs:
        lam = C0 / f
        print("%-8s " % fl + ", ".join("d1 %5.0f m: %.2f deg" % (
            d, -nus[1.0] * math.degrees(math.sqrt(lam / (2.0 * d))))
            for d in (1000.0, 10000.0, 30000.0)))
    print()
    print("Depth of the geometric shadow 'h' metres below an edge at d1 = 20 m")
    print("(a roof line across a street) and d1 = 1 km (a ridge):")
    print("%-8s | %s" % ("freq", "  ".join("%14s" % s for s in (
        "20m, h=2", "20m, h=5", "20m, h=15", "1km, h=10", "1km, h=50", "1km, h=200"))))
    for fl, f in freqs:
        lam = C0 / f
        vals = []
        for d, h in ((20, 2), (20, 5), (20, 15), (1000, 10), (1000, 50), (1000, 200)):
            v = h * math.sqrt(2.0 / (lam * d))
            vals.append("%5.1f dB (v%4.1f)" % (J_exact(v), v))
        print("%-8s | %s" % (fl, "  ".join("%14s" % s for s in vals)))


# ---------------------------------------------------------------------------
# 7. Low-orbit pass geometry: rates, pass time, time lost to a horizon mask
# ---------------------------------------------------------------------------

def gamma_of_elev(el_deg, k):
    """Earth-central angle (rad) at which the elevation is el_deg; k = Re/r."""
    e = math.radians(el_deg)
    return math.acos(k * math.cos(e)) - e


def dE_dgamma(g, k):
    return (1.0 - k * math.cos(g)) / (1.0 - 2.0 * k * math.cos(g) + k * k)


def section_7():
    hdr("7. Circular low orbit over a non-rotating spherical Earth (Earth\n"
        "   rotation changes the rates by up to several percent; refraction and\n"
        "   orbit eccentricity ignored).  THEORETICAL geometry.\n"
        "   'All in-view time' assumes the sub-satellite point is uniformly\n"
        "   distributed over the visibility cap; 'in-view passes' assumes an\n"
        "   isotropic ensemble of ground tracks.  A real orbit of given\n"
        "   inclination seen from a given latitude departs from both.")
    alts = [420.0, 800.0, 1200.0, 1500.0]
    for h in alts:
        r = RE + h
        k = RE / r
        n = math.sqrt(MU / r ** 3)          # rad/s
        period = 2 * math.pi / n
        g0 = gamma_of_elev(0.0, k)
        print()
        print("Altitude %.0f km: period %.1f min, orbital rate %.4f deg/s, "
              "horizon central angle %.2f deg" % (h, period / 60, math.degrees(n), math.degrees(g0)))
        print("  Overhead pass: elevation rate (deg/s) at el 0/5/10/20/45/90: " + " ".join(
            "%.3f" % math.degrees(n * dE_dgamma(gamma_of_elev(e, k) if e < 90 else 0.0, k))
            for e in (0, 5, 10, 20, 45, 90)))
        print("  Overhead pass: time above el 0/5/10/20/30 deg: " + " ".join(
            fmt_t(2 * gamma_of_elev(e, k) / n) for e in (0, 5, 10, 20, 30)))
        print("  mask  | overhead pass  | all in-view time | in-view passes that")
        print("  (deg) | share lost     | share below mask | never clear the mask")
        for m in (3, 5, 10, 15, 20, 30):
            gm = gamma_of_elev(m, k)
            lost_over = 1.0 - gm / g0
            lost_all = 1.0 - (1 - math.cos(gm)) / (1 - math.cos(g0))
            # isotropic ensemble of great-circle ground tracks: the sine of
            # the closest-approach central angle is uniformly distributed
            never = 1.0 - math.sin(gm) / math.sin(g0)
            print("  %5d | %13.1f%% | %15.1f%% | %15.1f%%" % (
                m, 100 * lost_over, 100 * lost_all, 100 * never))
        print("  Pass of maximum elevation Emax crossing a mask at Em: time above the")
        print("  mask, and elevation rate at the crossing (deg/s):")
        for emax in (12, 15, 20, 30, 60, 90):
            gmin = gamma_of_elev(emax, k) if emax < 90 else 0.0
            cells = []
            for m in (5, 10):
                gm = gamma_of_elev(m, k)
                if gmin >= gm:
                    cells.append("Em %2d: never" % m)
                    continue
                tt = math.acos(math.cos(gm) / math.cos(gmin)) / n   # half pass
                dgdt = n * math.cos(gmin) * math.sin(n * tt) / math.sin(gm)
                rate = math.degrees(dgdt * dE_dgamma(gm, k))
                cells.append("Em %2d: %-8s rate %.3f" % (m, fmt_t(2 * tt), rate))
            print("    Emax %2d deg | %s" % (emax, " | ".join(cells)))


# ---------------------------------------------------------------------------
# 8. Urban sky states (GV98 Table 10-4) weighted by low-orbit dwell time
# ---------------------------------------------------------------------------
CSB = [  # elevation band lower edge, C, S, B  (urban Japan, L band, azimuth mean)
    (0, 0.02, 0.03, 0.95), (5, 0.07, 0.06, 0.86), (10, 0.17, 0.08, 0.75),
    (15, 0.28, 0.08, 0.64), (20, 0.37, 0.08, 0.56), (25, 0.44, 0.07, 0.48),
    (30, 0.51, 0.07, 0.42), (35, 0.58, 0.06, 0.36), (40, 0.63, 0.06, 0.31),
    (45, 0.67, 0.05, 0.27), (50, 0.72, 0.05, 0.23), (55, 0.76, 0.04, 0.20),
    (60, 0.80, 0.03, 0.17), (65, 0.83, 0.03, 0.14), (70, 0.86, 0.03, 0.11),
    (75, 0.89, 0.02, 0.09), (80, 0.92, 0.02, 0.06), (85, 0.93, 0.02, 0.06),
]


def section_8():
    hdr("8. Urban Japan clear/shadowed/blocked sky fractions (GV98 Table 10-4,\n"
        "   photographs at the sidewalk edge, 1.5 GHz fade model) weighted by\n"
        "   the time a low-orbit satellite spends in each elevation band,\n"
        "   averaged over all passes (sub-satellite point uniform over the\n"
        "   visibility cap).  [review inference]: applies an L-band optical\n"
        "   classification to a different orbit; azimuth-averaged.")
    for h in (420.0, 800.0, 1200.0, 1500.0):
        k = RE / (RE + h)
        g0 = gamma_of_elev(0.0, k)

        def above(e):
            if e >= 90:
                return 0.0
            return (1 - math.cos(gamma_of_elev(e, k))) / (1 - math.cos(g0))
        for floor in (0, 10):
            c = s = b = w = 0.0
            for lo, cc, ss, bb in CSB:
                if lo < floor:
                    continue
                p = above(lo) - above(lo + 5)
                c += p * cc
                s += p * ss
                b += p * bb
                w += p
            print("  alt %4.0f km, elevations above %2d deg: clear %.2f shadowed %.2f "
                  "blocked %.2f (band weights sum %.3f of in-view time)" % (
                      h, floor, c / w, s / w, b / w, w))


# ---------------------------------------------------------------------------
# 9. P.681-11 roadside building shadowing (4.2) and masking angle (4.4)
# ---------------------------------------------------------------------------

def section_9():
    hdr("9. P.681-11 equation (8) roadside-building blockage probability,\n"
        "   Rayleigh building heights; Recommendation example hb = 15 m,\n"
        "   hm = 1.5 m, dm = 17.5 m.  Cf = 0 (line of sight only) and Cf = 0.7\n"
        "   (0.7 first-Fresnel-zone clearance).  The Recommendation's example is\n"
        "   at 1.6 GHz; the 145 and 435 MHz columns apply the same formula\n"
        "   outside the example [review inference].")
    hb, hm, dm = 15.0, 1.5, 17.5
    print("az  el | LOS only | Cf=0.7: 1.6 GHz  435 MHz  145 MHz   (percent blocked)")
    for az in (90.0, 45.0):
        for el in (10, 20, 30, 40, 50, 60, 70):
            e, a = math.radians(el), math.radians(az)
            h1 = hm + dm * math.tan(e) / math.sin(a)
            dr = dm / (math.sin(a) * math.cos(e))
            cells = []
            for f in (None, 1.6e9, 435e6, 145e6):
                h2 = 0.0 if f is None else 0.7 * math.sqrt((C0 / f) * dr)
                p = 100.0 if h1 <= h2 else 100.0 * math.exp(-((h1 - h2) ** 2) / (2 * hb * hb))
                cells.append(p)
            print("%2.0f  %2d | %7.1f  | %14.1f %8.1f %8.1f" % (az, el, *cells))
    print()
    print("Masking angle MKA = arctan(h/(w/2)) (P.681-11 equation (9)) for the")
    print("Munich scenery of Report P.2145-2 (mean house height, row positions):")
    for name, hh, half in (("urban (rows at +/-12 m, vehicle)", 16.0, 12.0),
                           ("urban (rows at +/-8 m, pedestrian)", 16.0, 8.0),
                           ("suburban (rows at +/-7 m)", 10.0, 7.0)):
        print("   %-36s MKA %.0f deg" % (name, math.degrees(math.atan(hh / half))))
    print("Pedestrian 1.5 m from the near row (urban pedestrian, antenna 1.5 m,")
    print("house 16 m): near-side mask %.0f deg, far-side mask (14.5 m away) %.0f deg" % (
        math.degrees(math.atan((16 - 1.5) / 1.5)), math.degrees(math.atan((16 - 1.5) / 14.5))))


# ---------------------------------------------------------------------------
# 10. Walking along a house row (Report P.2145-2 scenery parameters)
# ---------------------------------------------------------------------------

def section_10():
    hdr("10. Walking along a row of houses whose roofs are above the ray\n"
        "    (Report P.2145-2 section 4.3.2 Munich scenery).  ASSUMPTION: 'Gap\n"
        "    Likelihood' is the probability that a gap follows a house, so the\n"
        "    number of houses in an unbroken run is geometric with mean 1/p.\n"
        "    The Report text read for this review does not define the term.\n"
        "    Mean widths only; [review inference].")
    for name, hw, gw, p in (("urban", 22.0, 27.0, 0.18), ("suburban", 16.0, 15.0, 0.28)):
        run = hw / p
        print("%-9s mean blocked run %.0f m, mean gap %.0f m, blocked share %.2f" % (
            name, run, gw, run / (run + gw)))
        for lab, v in SPEEDS:
            print("    %-16s blocked %-9s clear %-9s" % (lab, fmt_t(run / v), fmt_t(gw / v)))
        print("    P(run of houses longer than 5 / 10 / 20 houses) = %.2f / %.2f / %.3f" % (
            (1 - p) ** 5, (1 - p) ** 10, (1 - p) ** 20))


# ---------------------------------------------------------------------------
# 11. Stationary terminal, moving satellite: shadow sweep speed and durations
# ---------------------------------------------------------------------------

def section_11():
    hdr("11. Stationary terminal watching a moving satellite.  The line of sight\n"
        "    turns at angular rate w; the shadow edge of an obstacle at distance\n"
        "    d crosses the terminal at d*w.  A distance-based model measured with\n"
        "    a moving terminal and a fixed satellite does not apply directly;\n"
        "    this table gives the equivalent ground speed [review inference].")
    rates = [0.02, 0.05, 0.1, 0.3, 0.9]
    dists = [5.0, 20.0, 100.0, 1000.0, 10000.0]
    print("d (m)   | equivalent speed (m/s) at w = " + ", ".join("%.2f" % r for r in rates) + " deg/s")
    for d in dists:
        print("%7.0f | %s" % (d, "  ".join("%8.4f" % (d * math.radians(r)) for r in rates)))
    print()
    print("First Fresnel-zone radius sqrt(lambda*d) (m) at an obstacle d metres from")
    print("the terminal (source at infinity).  An object much narrower than this")
    print("cannot cast a deep shadow:")
    print("%-8s | %s" % ("freq", "  ".join("d=%4.0f m" % d for d in (5.0, 10.0, 20.0, 50.0, 100.0))))
    for fl, f in (("145 MHz", 145e6), ("435 MHz", 435e6), ("1.5 GHz", 1.5e9)):
        print("%-8s | %s" % (fl, "  ".join("%8.1f" % math.sqrt((C0 / f) * d)
                                            for d in (5.0, 10.0, 20.0, 50.0, 100.0))))
    print()
    print("Time a satellite spends behind an obstacle of given angular width")
    print("(crossing it squarely; a real track crosses obliquely and takes longer):")
    obst = [("lamp post 0.2 m at 5 m", 2 * math.degrees(math.atan(0.1 / 5.0))),
            ("tree trunk 0.5 m at 10 m", 2 * math.degrees(math.atan(0.25 / 10.0))),
            ("tree crown 5 m at 10 m", 2 * math.degrees(math.atan(2.5 / 10.0))),
            ("house 16 m wide at 15 m", 2 * math.degrees(math.atan(8.0 / 15.0))),
            ("house 22 m wide at 20 m", 2 * math.degrees(math.atan(11.0 / 20.0))),
            ("building 60 m wide at 30 m", 2 * math.degrees(math.atan(30.0 / 30.0))),
            ("hill 2 km wide at 5 km", 2 * math.degrees(math.atan(1.0 / 5.0)))]
    print("%-28s %7s | %s" % ("obstacle", "width", "  ".join("%9s" % ("%.2f d/s" % r) for r in rates)))
    for name, wdeg in obst:
        print("%-28s %6.1fd | %s" % (name, wdeg, "  ".join("%9s" % fmt_t(wdeg / r) for r in rates)))


# ---------------------------------------------------------------------------
# 12. Roadside-tree fade depth and frequency scaling (P.681-11 4.1.1)
# ---------------------------------------------------------------------------

def eers_L(p, el):
    el = max(20.0, min(60.0, el))
    M = 3.44 + 0.0975 * el - 0.002 * el * el
    N = -0.443 * el + 34.76
    if p <= 20.0:
        return -M * math.log(p) + N
    a20 = -M * math.log(20.0) + N
    return a20 * math.log(80.0 / p) / math.log(4.0)


def section_12():
    hdr("12. P.681-11 roadside tree shadowing (equations (1)-(5)): fade exceeded\n"
        "    for p percent of DISTANCE at 1.5 GHz, valid 0.8-20 GHz, 7-60 deg,\n"
        "    55-75 percent optical shadowing.  Frequency factor\n"
        "    exp(1.5*(1/sqrt(1.5) - 1/sqrt(f))).  The 435 and 145 MHz columns\n"
        "    are OUTSIDE the stated validity and are shown only to expose what\n"
        "    the two published scaling laws would imply [review inference].")
    print("el  p(%) | 1.5 GHz | 0.87 GHz | 0.435 GHz(extrap) | 0.145 GHz(extrap) | sqrt(f) law 0.435 / 0.145")
    for el in (20, 30, 45, 60):
        for p in (1, 5, 10, 20, 50):
            a = eers_L(p, el)

            def fac(f):
                return math.exp(1.5 * (1 / math.sqrt(1.5) - 1 / math.sqrt(f)))
            print("%2d  %3d | %6.1f  | %7.1f  | %12.1f      | %12.1f      | %9.1f / %.1f" % (
                el, p, a, a * fac(0.87), a * fac(0.435), a * fac(0.145),
                a * math.sqrt(0.435 / 1.5), a * math.sqrt(0.145 / 1.5)))
    print("Scaling factors relative to 1.5 GHz: exponential law 0.87 GHz %.3f, 0.435 GHz %.3f, "
          "0.145 GHz %.3f; square-root law %.3f, %.3f, %.3f" % (
              math.exp(1.5 * (1 / math.sqrt(1.5) - 1 / math.sqrt(0.87))),
              math.exp(1.5 * (1 / math.sqrt(1.5) - 1 / math.sqrt(0.435))),
              math.exp(1.5 * (1 / math.sqrt(1.5) - 1 / math.sqrt(0.145))),
              math.sqrt(0.87 / 1.5), math.sqrt(0.435 / 1.5), math.sqrt(0.145 / 1.5)))


# ---------------------------------------------------------------------------
# 13. Small checks
# ---------------------------------------------------------------------------

def section_13():
    hdr("13. Checks")
    v = 2.8538 * C0 / 1.54e9
    print("Speed implied by a 2.8538 Hz maximum Doppler shift at 1.54 GHz: %.3f m/s = %.2f km/h" % (v, v * 3.6))
    print("Lengths implied by mean state durations 21 s and 24.5 s at that speed: %.1f m and %.1f m;"
          " at 2 m/s: %.0f m and %.0f m" % (21 * v, 24.5 * v, 42.0, 49.0))
    print("GV98 Table 5-3 check, lognormal fade duration 10%% value: %.2f m (table 1.04 m)" % (
        0.22 * math.exp(ND.inv_cdf(0.9) * 1.215)))
    print("GV98 Table 10-2 lognormal skyline parameters are NOT evaluated here: read as")
    print("a lognormal in theta/c they give medians that contradict GV98 Table 10-1,")
    print("so the review uses only the directly tabulated Table 10-1 statistics.")

if __name__ == "__main__":
    print("review-blockage-shadowing-state-statistics: derived tables")
    print("All values are arithmetic on cited inputs; none is a measurement.")
    section_1()
    section_2()
    section_3()
    section_4()
    section_5()
    section_6()
    section_7()
    section_8()
    section_9()
    section_10()
    section_11()
    section_12()
    section_13()

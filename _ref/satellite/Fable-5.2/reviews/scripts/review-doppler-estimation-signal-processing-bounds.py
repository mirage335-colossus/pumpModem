#!/usr/bin/env python3
"""Theoretical reference calculations for the review
'review-doppler-estimation-signal-processing.md'.

THEORETICAL. Standard-library Python only; run as:  python3 -I <this file>

Everything here is computed from stated textbook models, not measured:

  A. Cramer-Rao bounds for frequency, frequency rate and "jerk" (second
     derivative of frequency) of a constant-amplitude complex tone with
     polynomial phase in complex white Gaussian noise (model of Rife &
     Boorstyn 1974; Peleg & Porat 1991), continuous-time limit on a centred
     interval [-T/2, T/2].
  B. Probability that the largest of N noise-only cells beats the signal
     cell (the "outlier" event that sets the maximum-likelihood threshold),
     for one coherent cell and for K non-coherently summed cells.  Checked
     against two numbers printed in JPL IPN Progress Report 42-153
     (Satorius et al. 2003).
  C. Coherent-integration loss from frequency, frequency-rate and jerk
     mismatch, and the grid spacing that keeps the worst-case loss below a
     target.
  D. Non-coherent orthogonal M-FSK symbol-error rate with a frequency offset
     (signal model of Hinedi, Simon & Raphaeli 1995, eq. 7-16) and, as an
     extension made for this review, with a linear drift inside the symbol.
  E. Doppler, Doppler rate and Doppler second derivative for circular LEO
     passes (spherical NON-rotating Earth, one-way path), the residual left
     by an along-track timing error dt, a bound on how well dt can be
     estimated from the Doppler curve, and time-scale (delay-slip) numbers.

Assumptions are repeated in each section header of the output.
"""
import math
from fractions import Fraction

C_LIGHT = 299792458.0
MU = 398600.4418e9      # m^3/s^2
RE = 6371.0e3           # m, mean Earth radius


def db(x):
    return 10.0 * math.log10(x) if x > 0 else float("-inf")


def undb(x):
    return 10.0 ** (x / 10.0)


# ---------------------------------------------------------------------------
# A. Cramer-Rao bounds, polynomial phase
# ---------------------------------------------------------------------------
def mat_inv_fraction(m):
    n = len(m)
    a = [[Fraction(x) for x in row] + [Fraction(int(i == j)) for j in range(n)]
         for i, row in enumerate(m)]
    for c in range(n):
        p = next(r for r in range(c, n) if a[r][c] != 0)
        a[c], a[p] = a[p], a[c]
        d = a[c][c]
        a[c] = [x / d for x in a[c]]
        for r in range(n):
            if r != c and a[r][c] != 0:
                f = a[r][c]
                a[r] = [x - f * y for x, y in zip(a[r], a[c])]
    return [row[n:] for row in a]


def crb_constants(order):
    """Phase phi(t) = sum_k a_k t^k, k = 0..order, t in [-T/2, T/2].
    Fisher J_kl = 2 (C/N0) * integral t^(k+l) dt.  Returned: var(a_k) for
    T = 1 and C/N0 = 1 (so E/N0 = 1); scaling is var(a_k) ~ 1/(E/N0 T^(2k))."""
    n = order + 1
    J = [[Fraction(0)] * n for _ in range(n)]
    for k in range(n):
        for l in range(n):
            p = k + l
            if p % 2 == 0:
                J[k][l] = 2 * Fraction(2, p + 1) * Fraction(1, 2) ** (p + 1)
    inv = mat_inv_fraction(J)
    return [inv[k][k] for k in range(n)]


def section_a():
    print("=" * 78)
    print("A. CRAMER-RAO BOUNDS (THEORETICAL)")
    print("   Model: z(t) = A exp(j phi(t)) + w(t), complex white noise N0,")
    print("   C/N0 = A^2/N0, E/N0 = (C/N0) T, phi = 2pi(f0 t + r t^2/2 + j t^3/6) + phase,")
    print("   t in [-T/2, T/2] (f0 is the frequency at mid-interval).")
    print("   Bounds hold only above the estimator threshold (section B).")
    print("-" * 78)
    print("   Normalised constants: sigma * T^k * sqrt(E/N0)")
    print("   unknowns in the model       sigma_f*T   sigma_r*T^2   sigma_j*T^3")
    consts = {}
    for order, label in ((1, "phase, f"), (2, "phase, f, r"), (3, "phase, f, r, j")):
        v = crb_constants(order)
        sf = math.sqrt(float(v[1])) / (2 * math.pi)
        sr = math.sqrt(float(v[2])) / math.pi if order >= 2 else None
        sj = 3 * math.sqrt(float(v[3])) / math.pi if order >= 3 else None
        consts[order] = (sf, sr, sj)
        print("   %-26s %9.4f   %11s   %11s" % (
            label, sf,
            "%.4f" % sr if sr else "-", "%.3f" % sj if sj else "-"))
    print("   (closed forms: sqrt(6)/2pi = %.4f, sqrt(90)/pi = %.4f, 3 sqrt(1400)/pi = %.3f,"
          % (math.sqrt(6) / (2 * math.pi), math.sqrt(90) / math.pi,
             3 * math.sqrt(1400) / math.pi))
    print("    sqrt(37.5)/2pi = %.4f when jerk is also unknown)" % (math.sqrt(37.5) / (2 * math.pi)))
    print()
    print("   Table A1. 1-sigma bounds, model with phase, f and r unknown")
    print("   C/N0   T      E/N0    sigma_f      sigma_r       note")
    print("   dB-Hz  s      dB      Hz           Hz/s")
    sf, sr, _ = consts[2]
    for cn0 in (10, 14, 17, 20, 25, 30):
        for T in (0.16, 1.0, 5.0, 13.0, 60.0):
            en0 = undb(cn0) * T
            note = "" if db(en0) >= 15 else "below ~15 dB: bound not attained (B)"
            print("   %-6d %-6g %5.1f   %-11.4g  %-12.4g  %s" % (
                cn0, T, db(en0), sf / (T * math.sqrt(en0)),
                sr / (T * T * math.sqrt(en0)), note))
    print()
    print("   Table A2. Same, jerk also unknown (sigma_f inflates by %.2fx)" % (consts[3][0] / consts[2][0]))
    print("   C/N0   T      sigma_f      sigma_r      sigma_j")
    print("   dB-Hz  s      Hz           Hz/s         Hz/s^2")
    sf, sr, sj = consts[3]
    for cn0 in (14, 20, 30):
        for T in (1.0, 5.0, 13.0, 60.0):
            en0 = undb(cn0) * T
            print("   %-6d %-6g %-11.4g  %-11.4g  %-11.4g" % (
                cn0, T, sf / (T * math.sqrt(en0)), sr / (T * T * math.sqrt(en0)),
                sj / (T ** 3 * math.sqrt(en0))))
    print()
    return consts


# ---------------------------------------------------------------------------
# B. Outlier probability / ML threshold
# ---------------------------------------------------------------------------
def noise_upper_tail(K, y):
    """P(Gamma(K,1) > y) = exp(-y) sum_{m<K} y^m/m!  (y = chi-square/2)."""
    if y <= 0:
        return 1.0
    t = math.exp(-y)
    s = t
    for m in range(1, K):
        t *= y / m
        s += t
    return min(1.0, s)


def signal_pdf(K, half_lambda, y):
    """pdf of (non-central chi-square with 2K dof, non-centrality lambda)/2
    as a Poisson(lambda/2) mixture of Gamma(K+j, 1)."""
    if y <= 0:
        return 0.0
    if half_lambda <= 0:
        return math.exp((K - 1) * math.log(y) - y - math.lgamma(K))
    spread = 8.0 * math.sqrt(half_lambda) + 30.0
    j0 = max(0, int(half_lambda - spread))
    j1 = int(half_lambda + spread)
    ly = math.log(y)
    ll = math.log(half_lambda)
    tot = 0.0
    for j in range(j0, j1 + 1):
        tot += math.exp(-half_lambda + j * ll - math.lgamma(j + 1)
                        + (K + j - 1) * ly - y - math.lgamma(K + j))
    return tot


def p_miss(K, lam, ncells, npts=1200):
    """Probability that at least one of (ncells-1) noise-only statistics
    exceeds the signal statistic.  K non-coherently summed complex cells,
    total non-centrality lam (= 2 * total E/N0 in the signal cells)."""
    hl = lam / 2.0
    mean = K + hl
    sd = math.sqrt(K + 2.0 * hl)
    lo = max(1e-9, mean - 10.0 * sd)
    hi = mean + 12.0 * sd
    h = (hi - lo) / npts
    acc = 0.0
    for i in range(npts + 1):
        y = lo + i * h
        q = noise_upper_tail(K, y)
        if q >= 1.0:
            pc = 0.0
        else:
            pc = math.exp((ncells - 1) * math.log1p(-q))
        w = 1.0 if i in (0, npts) else (4.0 if i % 2 else 2.0)
        acc += w * signal_pdf(K, hl, y) * pc
    pc_total = acc * h / 3.0
    return max(0.0, 1.0 - pc_total)


def required_en0_db(K, ncells, target):
    lo, hi = -5.0, 40.0
    if p_miss(K, 2.0 * undb(lo), ncells) <= target:
        return float("nan")          # target met even with (almost) no signal
    for _ in range(28):
        mid = 0.5 * (lo + hi)
        if p_miss(K, 2.0 * undb(mid), ncells) > target:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi)


def section_b():
    print("=" * 78)
    print("B. OUTLIER PROBABILITY AND SEARCH THRESHOLD (THEORETICAL)")
    print("   Peak-pick over N independent cells; signal in exactly one cell; no")
    print("   straddling or mismatch loss; K = number of non-coherently summed")
    print("   complex cells; E/N0 = total signal energy in the K cells over N0.")
    print("-" * 78)
    print("   Check 1 (IPN PR 42-153, Fig. 6 text): K=10, T=1 s, CNR=15.5 dB-Hz,")
    lam = 2.0 * 1.0 * undb(15.5)
    print("     N=570000 cells, no threshold -> paper: about 7 percent missed.")
    print("     this script: %.1f percent" % (100 * p_miss(10, lam, 570000)))
    prnr = undb(13.0)
    lam_d = 4.0 * 10.0 * (math.sin(math.radians(48.0)) ** 2 * prnr * 8 / math.pi ** 2) / 2.0
    print("   Check 2 (same report, Fig. 9 text): 256 tones, Tsym=10 s, 10 Hz bins")
    print("     folded (K=200), mod index 48 deg, PRNR=13 dB-Hz -> paper: about 99")
    print("     percent tone detectability.  this script: %.2f percent"
          % (100 * (1 - p_miss(200, lam_d, 256))))
    print()
    print("   Table B1. E/N0 (dB) needed in ONE coherent cell (K=1) for the stated")
    print("   probability that a noise cell wins")
    print("   N cells     P=0.5    P=0.1    P=0.01   P=0.001")
    for n in (2, 16, 64, 256, 1000, 10 ** 4, 10 ** 5, 10 ** 6, 10 ** 7, 10 ** 8):
        row = [required_en0_db(1, n, p) for p in (0.5, 0.1, 0.01, 0.001)]
        print("   %-10d  " % n + "   ".join(
            "%6.2f" % x if x == x else "   n/a" for x in row))
    print()
    print("   Table B2. Total E/N0 (dB) needed for P(noise wins)=0.01 when the same")
    print("   energy is split over K non-coherently summed cells (combining loss)")
    print("   K        N=256    N=1e4    N=1e6")
    base = {}
    for K in (1, 2, 4, 10, 20, 50, 100, 200):
        row = [required_en0_db(K, n, 0.01) for n in (256, 10 ** 4, 10 ** 6)]
        if K == 1:
            base = row
        print("   %-7d  %6.2f   %6.2f   %6.2f   (loss vs K=1: %4.1f / %4.1f / %4.1f dB)" % (
            K, row[0], row[1], row[2], row[0] - base[0], row[1] - base[1], row[2] - base[2]))
    print()


# ---------------------------------------------------------------------------
# C. Mismatch losses
# ---------------------------------------------------------------------------
def coh_gain(phase_fn, n=4000):
    """|integral_{-1/2}^{1/2} exp(j phase_fn(u)) du|^2 by Simpson."""
    h = 1.0 / n
    re = im = 0.0
    for i in range(n + 1):
        u = -0.5 + i * h
        w = 1.0 if i in (0, n) else (4.0 if i % 2 else 2.0)
        p = phase_fn(u)
        re += w * math.cos(p)
        im += w * math.sin(p)
    re *= h / 3.0
    im *= h / 3.0
    return re * re + im * im


def loss_freq_db(x):
    return -db(coh_gain(lambda u: 2 * math.pi * x * u))


def loss_rate_db(beta):
    return -db(coh_gain(lambda u: math.pi * beta * u * u))


def loss_jerk_db(gamma, recentre):
    if not recentre:
        return -db(coh_gain(lambda u: math.pi * gamma * u ** 3 / 3.0))
    best = 0.0
    # search the frequency offset (in bins) that maximises the gain
    for k in range(-200, 201):
        x = k * gamma / 2000.0
        g = coh_gain(lambda u: math.pi * gamma * u ** 3 / 3.0 + 2 * math.pi * x * u, n=600)
        best = max(best, g)
    return -db(best)


def solve(fn, target, lo, hi):
    for _ in range(50):
        mid = 0.5 * (lo + hi)
        if fn(mid) < target:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi)


def section_c():
    print("=" * 78)
    print("C. COHERENT-INTEGRATION LOSS FROM MISMATCH (THEORETICAL)")
    print("   Rectangular window of length T, signal centred in the window.")
    print("   x = df*T (frequency error in bins); beta = dr*T^2 (frequency sweep")
    print("   across the window, in bins); gamma = dj*T^3.")
    print("-" * 78)
    print("   Table C1. loss in dB")
    print("   x or beta or gamma:   0.25   0.5    1      1.5    2      3      4      6")
    vals = (0.25, 0.5, 1, 1.5, 2, 3, 4, 6)
    print("   frequency  sinc^2(x): " + " ".join(
        "%6.2f" % loss_freq_db(v) if abs(v - round(v)) > 1e-9 else "   inf" for v in vals))
    print("   rate (beta):          " + " ".join("%6.2f" % loss_rate_db(v) for v in vals))
    print("   jerk, f fixed:        " + " ".join("%6.2f" % loss_jerk_db(v, False) for v in vals))
    print("   jerk, f re-centred:   " + " ".join("%6.2f" % loss_jerk_db(v, True) for v in vals))
    print("   small-beta rule: loss_dB ~ 0.238*beta^2 (from 1-(pi*beta)^2/180)")
    print()
    print("   Table C2. Mismatch giving a stated loss, and grid step = 2 x mismatch")
    print("   loss dB   x=df*T   step_f*T   beta=dr*T^2   step_r*T^2")
    grid = {}
    for L in (0.1, 0.5, 1.0, 3.0):
        x = solve(loss_freq_db, L, 0.0, 0.99)
        b = solve(loss_rate_db, L, 0.0, 6.0)
        grid[L] = (2 * x, 2 * b)
        print("   %-8g  %6.3f   %6.3f     %6.3f        %6.3f" % (L, x, 2 * x, b, 2 * b))
    print()
    print("   Table C3. Grid steps for <= 1 dB worst-case loss per dimension and the")
    print("   number of (f, r) cells for a +-3 kHz, +-300 Hz/s search (per window)")
    print("   T (s)     step_f (Hz)   step_r (Hz/s)   cells       E/N0 dB for P=0.01")
    sfT, srT = grid[1.0]
    for T in (0.016, 0.16, 1.0, 2.0, 5.0, 13.0, 60.0):
        df = sfT / T
        dr = srT / (T * T)
        nf = max(1, math.ceil(6000.0 / df))
        nr = max(1, math.ceil(600.0 / dr))
        n = nf * nr
        print("   %-8g  %-12.4g  %-14.4g  %-10.3g  %5.1f (+ up to 2 dB grid loss)" % (
            T, df, dr, n, required_en0_db(1, n, 0.01)))
    print()
    return grid


# ---------------------------------------------------------------------------
# D. Non-coherent M-FSK with offset and in-symbol drift
# ---------------------------------------------------------------------------
def i0e(x):
    """exp(-|x|) I0(x), Abramowitz & Stegun 9.8.1 / 9.8.2."""
    ax = abs(x)
    if ax < 3.75:
        t = (x / 3.75) ** 2
        v = 1.0 + t * (3.5156229 + t * (3.0899424 + t * (1.2067492 + t * (
            0.2659732 + t * (0.0360768 + t * 0.0045813)))))
        return v * math.exp(-ax)
    t = 3.75 / ax
    v = 0.39894228 + t * (0.01328592 + t * (0.00225319 + t * (-0.00157565 + t * (
        0.00916281 + t * (-0.02057706 + t * (0.02635537 + t * (
            -0.01647633 + t * 0.00392377)))))))
    return v / math.sqrt(ax)


def cell_gain(k_bins, rho, beta, n=600):
    """|integral exp(j 2pi((k_bins+rho) u + beta u^2/2)) du|^2: fraction of the
    symbol energy seen by a rectangular matched filter k_bins/T away."""
    return coh_gain(lambda u: 2 * math.pi * ((k_bins + rho) * u + 0.5 * beta * u * u), n=n)


def mfsk_ps(M, es_n0, spacing, rho, beta, nbr=5, dr=0.02):
    """Symbol-error probability, interior tone of an M-tone set, envelope
    detection, tone spacing = spacing/T, offset rho/T, in-symbol sweep beta/T."""
    lam0 = 2.0 * es_n0 * cell_gain(0.0, rho, beta)
    a0 = math.sqrt(lam0)
    others = []
    for k in range(-nbr, nbr + 1):
        if k == 0:
            continue
        others.append(math.sqrt(2.0 * es_n0 * cell_gain(-k * spacing, rho, beta)))
    n_central = M - 1 - len(others)
    rmax = max(a0, max(others)) + 9.0
    n = int(rmax / dr)
    cum = [0.0] * len(others)
    prev = [0.0] * len(others)
    pc = 0.0
    for i in range(1, n + 1):
        r = i * dr
        prod = 1.0
        for j, a in enumerate(others):
            f = r * math.exp(-0.5 * (r - a) ** 2) * i0e(r * a)
            cum[j] += 0.5 * (prev[j] + f) * dr
            prev[j] = f
            prod *= min(1.0, cum[j])
        if n_central > 0:
            prod *= (1.0 - math.exp(-0.5 * r * r)) ** n_central
        pc += r * math.exp(-0.5 * (r - a0) ** 2) * i0e(r * a0) * prod * dr
    return max(0.0, 1.0 - pc)


def mfsk_required_db(M, spacing, rho, beta, target):
    if mfsk_ps(M, undb(30.0), spacing, rho, beta) > target:
        return None
    lo, hi = 0.0, 30.0
    for _ in range(18):
        mid = 0.5 * (lo + hi)
        if mfsk_ps(M, undb(mid), spacing, rho, beta) > target:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi)


def section_d():
    print("=" * 78)
    print("D. NON-COHERENT ORTHOGONAL M-FSK WITH FREQUENCY ERROR (THEORETICAL)")
    print("   Rectangular matched filters, perfect symbol timing, uncoded hard")
    print("   symbol decision, interior tone (both neighbours occupied), AWGN.")
    print("   rho = offset*T (fraction of 1/T); spacing s = (tone spacing)*T;")
    print("   beta = (frequency sweep inside one symbol)*T.  Target Ps = 1e-2.")
    print("   Offset model: Hinedi, Simon & Raphaeli (1995) eq. 7-16.  Drift model:")
    print("   same detector with a linear-FM symbol (extension made for this review).")
    print("-" * 78)
    target = 1e-2
    for M in (16, 64):
        for s in (1, 2):
            base = mfsk_required_db(M, s, 0.0, 0.0, target)
            print("   M=%d, spacing %d/T: Es/N0 for Ps=1e-2 with no error = %.2f dB" % (M, s, base))
            print("     rho     own-cell loss dB   total degradation dB")
            for rho in (0.05, 0.1, 0.15, 0.2, 0.25, 0.3, 0.4, 0.5):
                own = -db(cell_gain(0.0, rho, 0.0))
                req = mfsk_required_db(M, s, rho, 0.0, target)
                print("     %-6g  %6.2f             %s" % (
                    rho, own, ("%6.2f" % (req - base)) if req is not None else
                    "  not reachable (error floor)"))
            print("     beta    own-cell loss dB   total degradation dB   (rho = 0)")
            for beta in (0.25, 0.5, 1.0, 1.5, 2.0, 3.0, 4.0):
                own = -db(cell_gain(0.0, 0.0, beta))
                req = mfsk_required_db(M, s, 0.0, beta, target)
                print("     %-6g  %6.2f             %s" % (
                    beta, own, ("%6.2f" % (req - base)) if req is not None else
                    "  not reachable (error floor)"))
            print()


# ---------------------------------------------------------------------------
# E. LEO pass geometry, residual model, time-scale
# ---------------------------------------------------------------------------
def pass_model(h, max_el_deg, f_hz):
    """Circular orbit, spherical non-rotating Earth.  Observer offset from the
    ground track by the central angle psi that gives the stated maximum
    elevation.  Returns (tmax, range_fn, doppler_fn); t = 0 at closest
    approach, |t| <= tmax is above the 0-degree horizon, Doppler is one-way."""
    r = RE + h
    w = math.sqrt(MU / r ** 3)
    el = math.radians(max_el_deg)
    psi = math.acos(RE * math.cos(el) / r) - el
    gmax = math.acos(RE / r)
    th_max = math.acos(math.cos(gmax) / math.cos(psi))
    tmax = th_max / w

    def rng_fn(t):
        cg = math.cos(psi) * math.cos(w * t)
        return math.sqrt(RE * RE + r * r - 2 * RE * r * cg)

    def dop_fn(t):
        R = rng_fn(t)
        return -f_hz * (RE * r * w * math.cos(psi) * math.sin(w * t) / R) / C_LIGHT

    return tmax, rng_fn, dop_fn


def pass_profile(h, max_el_deg, f_hz, dt=0.05):
    tmax, rng_fn, dop_fn = pass_model(h, max_el_deg, f_hz)
    n = int(tmax / dt)
    ts = [i * dt for i in range(-n, n + 1)]
    return ts, [rng_fn(t) for t in ts], [dop_fn(t) for t in ts]


def deriv(y, dt):
    return [(y[i + 1] - y[i - 1]) / (2 * dt) for i in range(1, len(y) - 1)]


def section_e(consts):
    dt = 0.05
    print("=" * 78)
    print("E. LEO PASS DYNAMICS, RESIDUAL MODEL AND TIME-SCALE (THEORETICAL)")
    print("   Circular orbit, spherical NON-rotating Earth (Earth rotation changes")
    print("   the figures by a few percent), ONE-WAY path, horizon = 0 deg.")
    print("   A linear transponder adds the uplink and downlink legs (with sign")
    print("   for an inverting transponder); scale by the carrier as needed.")
    print("-" * 78)
    print("   Table E1. One-way dynamics")
    print("   h km  maxEl  f MHz   pass s  |fD|max Hz  |rate|max Hz/s  |2nd der|max Hz/s^2  delay swing ms  max delay rate us/s")
    keep = {}
    for h_km in (400, 500, 800, 1200):
        for el in (90, 30, 10):
            for f_mhz in (145.9, 435.5):
                p = pass_profile(h_km * 1e3, el, f_mhz * 1e6, dt)
                ts, rng, dop = p
                rate = deriv(dop, dt)
                jerk = deriv(rate, dt)
                keep[(h_km, el, f_mhz)] = (ts, rng, dop, rate, jerk)
                print("   %-5d %-6d %-6g  %-6.0f  %-10.0f  %-14.1f  %-20.2f  %-14.2f  %.1f" % (
                    h_km, el, f_mhz, ts[-1] - ts[0], max(abs(x) for x in dop),
                    max(abs(x) for x in rate), max(abs(x) for x in jerk),
                    (max(rng) - min(rng)) / C_LIGHT * 1e3,
                    max(abs(x) for x in dop) / (f_mhz * 1e6) * 1e6))
    print()
    print("   Table E2. Residual after subtracting a prediction that is late/early by dt")
    print("   (pure along-track error): residual(t) = fD(t+dt) - fD(t) ~ dt * rate(t+dt/2).")
    print("   435.5 MHz one-way; along-track km = dt * orbital speed.  'in 13 s' is the")
    print("   largest change of the residual inside any 13 s word.")
    print("   h km  maxEl  dt s    ~km     peak residual Hz  peak resid. rate Hz/s  max change in 13 s Hz  linear-model error Hz")
    for h_km in (500, 800):
        v = math.sqrt(MU / (RE + h_km * 1e3))
        for el in (90, 30, 10):
            tmax, rng_fn, dop_fn = pass_model(h_km * 1e3, el, 435.5e6)
            for d in (0.02, 0.05, 0.13, 0.4, 1.0, 3.0):
                step = 0.25
                n = int((tmax - d) / step)
                tt = [i * step for i in range(-n, n + 1)]
                res = [dop_fn(t + d) - dop_fn(t) for t in tt]
                e = 1e-3
                lin = [d * (dop_fn(t + d / 2 + e) - dop_fn(t + d / 2 - e)) / (2 * e) for t in tt]
                err = max(abs(x - y) for x, y in zip(res, lin))
                rres = max(abs(res[i + 2] - res[i - 2]) / (4 * step) for i in range(2, len(res) - 2))
                k13 = int(13.0 / step)
                ch13 = max(abs(res[i + k13] - res[i]) for i in range(len(res) - k13))
                print("   %-5d %-6d %-6g  %-6.2f  %-16.2f  %-21.3f  %-21.2f  %.4f" % (
                    h_km, el, d, d * v / 1e3, max(abs(x) for x in res), rres, ch13, err))
    print()
    print("   Table E3. Bound on estimating dt and a constant offset f0 from the")
    print("   Doppler curve.  Phase model phi = 2pi(dt*fD(t) + f0*t) + phase, known")
    print("   unmodulated carrier, coherent over the arc (OPTIMISTIC: a data-bearing")
    print("   M-FSK signal with unknown tones does not give this).  500 km, 435.5 MHz,")
    print("   one-way, arc centred on closest approach.")
    print("   maxEl  arc s    C/N0 dB-Hz   sigma_dt ms    sigma_f0 Hz    corr(dt,f0)")
    for el in (90, 30):
        ts, rng, dop, rate, jerk = keep[(500, el, 435.5)]
        for half in (6.5, 30.0, 60.0, 120.0, 300.0):
            idx = [i for i, t in enumerate(ts) if abs(t) <= half]
            if len(idx) < 5:
                continue
            for cn0 in (14, 20):
                g = [[0.0] * 3 for _ in range(3)]
                for i in idx:
                    d = (2 * math.pi * dop[i], 2 * math.pi * ts[i], 1.0)
                    for a in range(3):
                        for b in range(3):
                            g[a][b] += d[a] * d[b] * dt
                g = [[2 * undb(cn0) * x for x in row] for row in g]
                inv = mat_inv3(g)
                sd, sf = math.sqrt(inv[0][0]), math.sqrt(inv[1][1])
                corr = inv[0][1] / (sd * sf)
                print("   %-6d %-7g  %-11d  %-13.4g  %-13.4g  %+.4f" % (
                    el, 2 * half, cn0, sd * 1e3, sf, corr))
    print()
    print("   Table E4. Same question with per-word frequency estimates only")
    print("   (one estimate per 13 s word, each with error sigma_w, fitted to")
    print("   f_i = dt*rate(t_i) + f0).  500 km overhead, 435.5 MHz, one-way.")
    print("   arc s   words   sigma_w Hz   sigma_dt ms   sigma_f0 Hz")
    ts, rng, dop, rate, jerk = keep[(500, 90, 435.5)]
    t_rate = ts[1:-1]
    for half in (30.0, 60.0, 120.0, 300.0):
        centres = []
        t = -half + 6.5
        while t <= half - 6.5 + 1e-9:
            centres.append(t)
            t += 13.0
        rs = []
        for c in centres:
            i = min(range(len(t_rate)), key=lambda q: abs(t_rate[q] - c))
            rs.append(rate[i])
        n = len(rs)
        mean = sum(rs) / n
        sxx = sum((x - mean) ** 2 for x in rs)
        for sw in (0.1, 0.5, 2.0):
            if sxx <= 0:
                continue
            sdt = sw / math.sqrt(sxx)
            sf0 = sw * math.sqrt(1.0 / n + mean * mean / sxx)
            print("   %-7g %-7d %-11g  %-12.3g  %-10.3g" % (2 * half, n, sw, sdt * 1e3, sf0))
    print()
    print("   Table E5. Time-scale (delay slip).  a = (range rate)/c, one-way.")
    for h_km in (400, 800):
        ts, rng, dop, rate, jerk = keep[(h_km, 90, 435.5)]
        a = max(abs(x) for x in dop) / 435.5e6
        swing = (max(rng) - min(rng)) / C_LIGHT
        print("   h=%d km overhead: a_max = %.2e (%.1f us/s); delay swing horizon->TCA = %.2f ms"
              % (h_km, a, a * 1e6, swing * 1e3))
        for T, label in ((0.016, "16 ms tone"), (0.16, "160 ms tone"),
                         (5.0, "5 s word"), (13.0, "13 s word"), (60.0, "60 s hold")):
            print("     slip over %-11s = %8.3f us  (%.4f of a 160 ms tone, %.4f of a 16 ms tone)"
                  % (label, a * T * 1e6, a * T / 0.16, a * T / 0.016))
        for B in (6.25, 100.0, 600.0, 2500.0):
            print("     differential Doppler across %6g Hz of audio = %.5f Hz; a*B*T for T=13 s = %.4f"
                  % (B, a * B, a * B * 13.0))
    print()


def mat_inv3(m):
    a = [list(map(float, r)) + [float(i == j) for j in range(3)] for i, r in enumerate(m)]
    for c in range(3):
        p = max(range(c, 3), key=lambda r: abs(a[r][c]))
        a[c], a[p] = a[p], a[c]
        d = a[c][c]
        a[c] = [x / d for x in a[c]]
        for r in range(3):
            if r != c:
                f = a[r][c]
                a[r] = [x - f * y for x, y in zip(a[r], a[c])]
    return [r[3:] for r in a]


if __name__ == "__main__":
    print("review-doppler-estimation-signal-processing-bounds.py  (THEORETICAL values)")
    consts = section_a()
    section_b()
    section_c()
    section_d()
    section_e(consts)

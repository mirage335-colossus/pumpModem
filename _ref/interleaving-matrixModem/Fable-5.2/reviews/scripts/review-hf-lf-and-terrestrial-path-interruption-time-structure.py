#!/usr/bin/env python3
"""Arithmetic for the review
"HF, LF and terrestrial weak-signal paths: the time structure of interruptions".

Theoretical and derived values only.  Nothing here is a measurement.  Every
block states its model and the source of its inputs.  Standard library only;
run as:  python3 -I review-hf-lf-and-terrestrial-path-interruption-time-structure.py

Blocks
  A  Rayleigh fading, Gaussian Doppler spectrum: level-crossing rate, average
     fade duration, fraction of time, for a ladder of Doppler spreads.
  B  Distribution of the duration of deep fades (Rice 1958 asymptotic form).
  C  Monte Carlo check of A and B, the distribution of the intervals between
     fades, and the time-averaged power over a finite span.
  D  Span needed for a decibel margin: gamma approximation to the
     time-averaged power of block C, against the simulation.
  E  Intermediate-term variation: log-normal first-order model (4 dB, 10 s).
  F  LF and MF fade-duration gamma laws of Recommendation ITU-R P.1321-5.
  G  Rates implied by published fade counts (troposcatter, MF, flutter).
  H  Faraday polarization nulls on a linearly polarized Earth-Moon-Earth path.
  I  Moving terminal: spatial fade scales turned into time.
  J  Slow events: MF dusk and dawn rates, short-wave fadeout time share,
     meteor-burst waiting times.
  K  Two-ray (regular, periodic) fading: share of each beat period lost.
"""
import math
import random

SQRT_PI = math.sqrt(math.pi)


def db(x):
    return 10.0 * math.log10(x)


def hdr(title):
    print()
    print("=" * 78)
    print(title)
    print("=" * 78)


# ---------------------------------------------------------------- numerics
def gammainc_lower_reg(a, x):
    """Regularized lower incomplete gamma P(a, x)."""
    if x <= 0.0:
        return 0.0
    gln = math.lgamma(a)
    if x < a + 1.0:
        ap = a
        s = 1.0 / a
        d = s
        for _ in range(100000):
            ap += 1.0
            d *= x / ap
            s += d
            if abs(d) < abs(s) * 1e-15:
                break
        return s * math.exp(-x + a * math.log(x) - gln)
    tiny = 1e-300
    b = x + 1.0 - a
    c = 1.0 / tiny
    d = 1.0 / b
    h = d
    for i in range(1, 100000):
        an = -i * (i - a)
        b += 2.0
        d = an * d + b
        if abs(d) < tiny:
            d = tiny
        c = b + an / c
        if abs(c) < tiny:
            c = tiny
        d = 1.0 / d
        de = d * c
        h *= de
        if abs(de - 1.0) < 1e-15:
            break
    return 1.0 - math.exp(-x + a * math.log(x) - gln) * h


def gamma_quantile(a, p):
    """x with P(a, x) = p (unit rate)."""
    lo, hi = 0.0, max(10.0, a * 10.0 + 50.0)
    for _ in range(200):
        mid = 0.5 * (lo + hi)
        if gammainc_lower_reg(a, mid) < p:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi)


def bessel_i1_scaled(z):
    """exp(-z) * I1(z) by power series (adequate for z up to a few hundred)."""
    half = 0.5 * z
    term = half
    s = term
    k = 0
    while True:
        k += 1
        term *= half * half / (k * (k + 1.0))
        s += term
        if term < s * 1e-17:
            break
    return s * math.exp(-z)


def rice_deep_fade_ccdf(u):
    """P(fade lasts longer than u times the average fade), deep-fade limit.

    Rice, S. O., "Distribution of the duration of fades in radio
    transmission: Gaussian noise model", Bell Syst. Tech. J. 37 (1958),
    as reproduced in Jakes (ed.), Microwave Mobile Communications (1974):
        F(u) = (2/u) I1(2/(pi u^2)) exp(-2/(pi u^2)).
    Recalled from the literature, not opened in this pass; block C tests it.
    """
    z = 2.0 / (math.pi * u * u)
    return (2.0 / u) * bessel_i1_scaled(z)


def quantile(sorted_list, q):
    n = len(sorted_list)
    if n == 0:
        return float("nan")
    pos = q * (n - 1)
    i = int(math.floor(pos))
    f = pos - i
    if i + 1 >= n:
        return sorted_list[-1]
    return sorted_list[i] * (1 - f) + sorted_list[i + 1] * f


# ---------------------------------------------------------------- block A
DEPTHS_DB = [3.0, 6.0, 10.0, 13.0, 20.0, 30.0]
SPREADS_HZ = [0.01, 0.1, 0.5, 1.0, 10.0, 30.0]


def lcr(D, depth_db):
    """Downward crossings per second of the level depth_db below the rms."""
    rho2 = 10.0 ** (-depth_db / 10.0)
    rho = math.sqrt(rho2)
    return SQRT_PI * D * rho * math.exp(-rho2)


def afd(D, depth_db):
    rho2 = 10.0 ** (-depth_db / 10.0)
    rho = math.sqrt(rho2)
    return (math.exp(rho2) - 1.0) / (SQRT_PI * D * rho)


def frac_below(depth_db):
    return 1.0 - math.exp(-(10.0 ** (-depth_db / 10.0)))


def fmt_time(t):
    if t < 1.0:
        return "%.3g ms" % (t * 1e3)
    if t < 120.0:
        return "%.3g s" % t
    if t < 7200.0:
        return "%.3g min" % (t / 60.0)
    return "%.3g h" % (t / 3600.0)


def block_a():
    hdr("A. Rayleigh fading with a Gaussian Doppler spectrum  [derived]")
    print("Model: complex Gaussian gain, Doppler power spectrum Gaussian with standard")
    print("deviation sigma; D = 2 sigma is the Doppler spread of Rec. ITU-R F.1487.")
    print("rho = level / rms amplitude.  N = sqrt(pi) D rho exp(-rho^2) crossings/s;")
    print("average fade = (exp(rho^2) - 1) / (sqrt(pi) D rho); fraction of time below")
    print("the level = 1 - exp(-rho^2).  Levels are below the rms (mean-power) level;")
    print("the median is 1.59 dB below the rms.")
    print()
    print("Fraction of time below the level (any D):")
    print("  " + "  ".join("-%g dB: %.3g%%" % (d, 100 * frac_below(d)) for d in DEPTHS_DB))
    print()
    print("Average fade duration | average time between the starts of fades")
    head = "  D (Hz)   " + "".join("%-22s" % ("-%g dB" % d) for d in DEPTHS_DB)
    print(head)
    for D in SPREADS_HZ:
        row = "  %-8g " % D
        for d in DEPTHS_DB:
            row += "%-22s" % ("%s | %s" % (fmt_time(afd(D, d)), fmt_time(1.0 / lcr(D, d))))
        print(row)
    print()
    print("Coherence time (gain autocorrelation 0.5) = sqrt(2 ln 2)/(pi D) = 0.375/D:")
    print("  " + "  ".join("D=%g Hz: %s" % (D, fmt_time(0.3748 / D)) for D in SPREADS_HZ))
    print("Fade rate is highest at -3 dB: 0.76 D per second.  At the median level the")
    print("rate is sqrt(pi) D sqrt(ln2)/2 = 0.738 D per second (used in block G).")


# ---------------------------------------------------------------- block B
def block_b():
    hdr("B. Distribution of the duration of deep fades (Rice 1958)  [derived]")
    print("P(duration > u x average) = (2/u) I1(2/(pi u^2)) exp(-2/(pi u^2)); deep-fade")
    print("limit, any smooth Doppler spectrum.  Tail ~ 2/(pi u^3): a power law.")
    us = [0.1, 0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 5.0, 10.0]
    for u in us:
        print("  u = %-5g  P = %.4g" % (u, rice_deep_fade_ccdf(u)))
    lo, hi = 0.1, 3.0
    for _ in range(100):
        mid = 0.5 * (lo + hi)
        if rice_deep_fade_ccdf(mid) > 0.5:
            lo = mid
        else:
            hi = mid
    print("  median duration = %.3f x average" % (0.5 * (lo + hi)))
    for p in (0.1, 0.01, 0.001):
        lo, hi = 0.1, 100.0
        for _ in range(200):
            mid = 0.5 * (lo + hi)
            if rice_deep_fade_ccdf(mid) > p:
                lo = mid
            else:
                hi = mid
        print("  %.1f%% of deep fades last longer than %.2f x average" % (100 * p, 0.5 * (lo + hi)))


# ---------------------------------------------------------------- block C
def simulate_rayleigh(n_samples, fs, seed):
    """Complex Gaussian process, Gaussian Doppler spectrum, D = 2 sigma = 1 Hz.

    White complex Gaussian noise through h(t) = exp(-pi^2 D^2 t^2), whose
    squared transfer function is the Gaussian spectrum with sigma = D/2.
    Time unit is 1/D, so results scale to any D.
    """
    rng = random.Random(seed)
    K = int(round(1.05 * fs))  # +-1.05/D: h = 2e-5 at the edge
    h = [math.exp(-(math.pi ** 2) * (k / fs) ** 2) for k in range(-K, K + 1)]
    norm = 1.0 / math.sqrt(sum(v * v for v in h))
    h = [v * norm * math.sqrt(0.5) for v in h]
    L = len(h)
    gauss = rng.gauss
    wr = [gauss(0.0, 1.0) for _ in range(n_samples + L - 1)]
    wi = [gauss(0.0, 1.0) for _ in range(n_samples + L - 1)]
    sumprod = math.sumprod
    re = [sumprod(h, wr[i:i + L]) for i in range(n_samples)]
    im = [sumprod(h, wi[i:i + L]) for i in range(n_samples)]
    return re, im


def crossings(re, im, thr):
    """Crossing times (in samples) of |g|^2 through thr, linear interpolation
    of the complex gain between samples.  Returns (downs, ups)."""
    downs, ups = [], []
    n = len(re)
    below = (re[0] * re[0] + im[0] * im[0]) < thr
    sqrt = math.sqrt
    for i in range(n - 1):
        x0 = re[i]
        y0 = im[i]
        dx = re[i + 1] - x0
        dy = im[i + 1] - y0
        a = dx * dx + dy * dy
        if a == 0.0:
            continue
        b = 2.0 * (x0 * dx + y0 * dy)
        c = x0 * x0 + y0 * y0 - thr
        disc = b * b - 4.0 * a * c
        if disc <= 0.0:
            continue
        sq = sqrt(disc)
        s1 = (-b - sq) / (2.0 * a)
        s2 = (-b + sq) / (2.0 * a)
        if 0.0 <= s1 < 1.0:
            if below:
                ups.append(i + s1)
            else:
                downs.append(i + s1)
            below = not below
        if 0.0 <= s2 < 1.0:
            if below:
                ups.append(i + s2)
            else:
                downs.append(i + s2)
            below = not below
    return downs, ups


def block_c():
    hdr("C. Monte Carlo check: Rayleigh process, Gaussian spectrum  [simulated]")
    fs = 32
    n = 1_600_000
    seed = 20261226
    re, im = simulate_rayleigh(n, fs, seed)
    total_t = n / fs
    p = [re[i] * re[i] + im[i] * im[i] for i in range(n)]
    mean_p = sum(p) / n
    print("Samples %d at %d per 1/D (total %.0f/D), seed %d; mean power %.4f (model 1)."
          % (n, fs, total_t, seed, mean_p))
    print("Time unit 1/D: multiply by 1/D seconds (D = 0.1 Hz -> x10 s).")
    print()
    print("depth   fades   rate x1/D (theory)   avg fade x D (theory)   frac below (theory)")
    results = {}
    for d in (3.0, 6.0, 10.0, 20.0):
        thr = 10.0 ** (-d / 10.0)
        downs, ups = crossings(re, im, thr)
        # pair each down with the next up
        fades = []
        gaps = []
        j = 0
        for t0 in downs:
            while j < len(ups) and ups[j] <= t0:
                j += 1
            if j >= len(ups):
                break
            fades.append((ups[j] - t0) / fs)
        k = 0
        for t1 in ups:
            while k < len(downs) and downs[k] <= t1:
                k += 1
            if k >= len(downs):
                break
            gaps.append((downs[k] - t1) / fs)
        nf = len(fades)
        rate = nf / total_t
        mean_f = sum(fades) / nf
        frac = sum(1 for v in p if v < thr) / n
        print("-%-4g dB %6d   %.4f (%.4f)      %.4f (%.4f)        %.4f (%.4f)"
              % (d, nf, rate, lcr(1.0, d), mean_f, afd(1.0, d), frac, frac_below(d)))
        results[d] = (sorted(fades), sorted(gaps), mean_f)
    print()
    print("Fade-duration distribution: P(duration > u x average)")
    print("  u       Rice deep-fade   -20 dB sim   -10 dB sim   -6 dB sim   -3 dB sim")
    for u in (0.25, 0.5, 1.0, 1.5, 2.0, 3.0, 5.0):
        row = "  %-6g  %-14.4f" % (u, rice_deep_fade_ccdf(u))
        for d in (20.0, 10.0, 6.0, 3.0):
            fades, _, mean_f = results[d]
            cnt = sum(1 for v in fades if v > u * mean_f)
            row += "   %-10.4f" % (cnt / len(fades))
        print(row)
    print("  longest fade seen, in units of the average: "
          + "  ".join("-%g dB: %.1f" % (d, results[d][0][-1] / results[d][2]) for d in (20.0, 10.0, 6.0, 3.0)))
    print()
    print("Intervals between fades (time above the level), relative to their mean.")
    print("An exponential law (fades arriving at random) has CV 1, median 0.693,")
    print("P(>3 mean) = 0.0498 and P(<0.1 mean) = 0.095.")
    print("  depth   mean x D   CV     median/mean  P(>3 mean)  P(<0.1 mean)")
    for d in (3.0, 6.0, 10.0, 20.0):
        _, gaps, _ = results[d]
        m = sum(gaps) / len(gaps)
        var = sum((g - m) ** 2 for g in gaps) / len(gaps)
        print("  -%-4g dB  %-8.3f  %-5.2f  %-11.3f  %-10.4f  %.4f"
              % (d, m, math.sqrt(var) / m, quantile(gaps, 0.5) / m,
                 sum(1 for g in gaps if g > 3 * m) / len(gaps),
                 sum(1 for g in gaps if g < 0.1 * m) / len(gaps)))
    # time-averaged power over spans
    print()
    print("Time-averaged power over a span T (what an equal-weight sum of tone")
    print("energies over the span collects), in dB relative to the long-term mean:")
    print("  T x D   windows(indep)   10% worst     1% worst      0.1% worst    P(loss>3 dB)  P(loss>6 dB)")
    cs = [0.0]
    acc = 0.0
    for v in p:
        acc += v
        cs.append(acc)
    sim_q = {}
    for TD in (0.25, 0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0):
        w = int(round(TD * fs))
        step = max(1, w // 4)
        means = [(cs[i + w] - cs[i]) / w for i in range(0, n - w, step)]
        means.sort()
        indep = n // w
        q10 = db(quantile(means, 0.10))
        q1 = db(quantile(means, 0.01)) if indep >= 300 else float("nan")
        q01 = db(quantile(means, 0.001)) if indep >= 3000 else float("nan")
        p3 = sum(1 for m in means if m < 0.5012) / len(means)
        p6 = sum(1 for m in means if m < 0.2512) / len(means)
        sim_q[TD] = (q10, q1, q01)
        print("  %-6g  %7d(%6d)  %-12s  %-12s  %-12s  %-12.4f  %.4f"
              % (TD, len(means), indep, "%.2f dB" % q10,
                 ("%.2f dB" % q1) if q1 == q1 else "too few",
                 ("%.2f dB" % q01) if q01 == q01 else "too few", p3, p6))
    print()
    print("Share of a span spent below a level (how much of a span one or more fades")
    print("remove).  Long-term shares are 9.5% (-10 dB) and 22.2% (-6 dB).")
    print("  T x D   level    median share   90% of spans below   99% below   99.9% below   P(more than half the span lost)")
    for d in (10.0, 6.0):
        thr = 10.0 ** (-d / 10.0)
        ci = [0]
        acc_i = 0
        for v in p:
            if v < thr:
                acc_i += 1
            ci.append(acc_i)
        for TD in (0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 50.0):
            w = int(round(TD * fs))
            step = max(1, w // 4)
            shares = sorted((ci[i + w] - ci[i]) / w for i in range(0, n - w, step))
            indep = n // w
            q999 = ("%.3f" % quantile(shares, 0.999)) if indep >= 3000 else "too few"
            print("  %-6g  -%-4g dB  %-13.3f  %-19.3f  %-10.3f  %-12s  %.5f"
                  % (TD, d, quantile(shares, 0.5), quantile(shares, 0.9), quantile(shares, 0.99), q999,
                     sum(1 for v in shares if v > 0.5) / len(shares)))
    return sim_q


# ---------------------------------------------------------------- block D
def eff_diversity(TD):
    """1/variance of the normalized time-averaged power of the block C process.

    var = (2/T^2) int_0^T (T - tau) |R(tau)|^2 dtau, |R|^2 = exp(-pi^2 D^2 tau^2).
    """
    a = math.pi
    T = TD
    integral = T * (SQRT_PI / (2 * a)) * math.erf(a * T) - (1 - math.exp(-a * a * T * T)) / (2 * a * a)
    var = 2.0 * integral / (T * T)
    return 1.0 / var


def block_d(sim_q):
    hdr("D. Span against margin: gamma approximation  [derived], checked on C")
    print("The time-averaged power over a span T is approximated by a gamma variable")
    print("with m = 1/variance 'independent looks'.  For T >> 1/D, m -> sqrt(pi) D T")
    print("= 1.77 D T.  Loss = how far the span average falls below the long-term mean.")
    print()
    print("  T x D   m       loss not exceeded in 90%   99%        99.9%      99.99%    | sim 90%   99%     99.9%")
    for TD in (0.25, 0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0):
        m = eff_diversity(TD)
        q = [-db(gamma_quantile(m, pp) / m) for pp in (0.10, 0.01, 0.001, 0.0001)]
        extra = ""
        if TD in sim_q:
            s = sim_q[TD]
            extra = " | " + "  ".join(("%6.2f" % (-v)) if v == v else "   n/a" for v in s)
        print("  %-6g  %-7.2f %-26s %-10s %-10s %-9s%s"
              % (TD, m, "%.2f dB" % q[0], "%.2f dB" % q[1], "%.2f dB" % q[2], "%.2f dB" % q[3], extra))
    print()
    print("Span (in units of 1/D) needed so that the span average stays within a")
    print("margin of the long-term mean, with the stated probability (gamma model):")
    print("  margin    90%       99%       99.9%")
    for margin in (1.0, 2.0, 3.0, 6.0, 10.0, 13.0):
        row = "  %-5g dB " % margin
        for pp in (0.10, 0.01, 0.001):
            lo, hi = 0.01, 1e6
            for _ in range(200):
                mid = math.sqrt(lo * hi)
                m = eff_diversity(mid)
                loss = -db(gamma_quantile(m, pp) / m)
                if loss > margin:
                    lo = mid
                else:
                    hi = mid
            val = math.sqrt(lo * hi)
            row += "%-10s" % ("any" if val < 0.011 else "%.3g" % val)
        print(row)
    print("  ('any': a single Rayleigh sample already meets it.  The gamma model is")
    print("   pessimistic below about 2/D; compare the simulated columns above.)")
    print()
    print("The same in seconds for the 99% column:")
    print("  margin    " + "".join("D=%-10s" % ("%g Hz" % D) for D in (0.01, 0.1, 0.5, 1.0, 10.0)))
    for margin in (1.0, 3.0, 6.0, 10.0, 13.0):
        lo, hi = 0.01, 1e6
        for _ in range(200):
            mid = math.sqrt(lo * hi)
            m = eff_diversity(mid)
            loss = -db(gamma_quantile(m, 0.01) / m)
            if loss > margin:
                lo = mid
            else:
                hi = mid
        TD = math.sqrt(lo * hi)
        print("  %-5g dB  " % margin + "".join("%-12s" % fmt_time(TD / D) for D in (0.01, 0.1, 0.5, 1.0, 10.0)))


# ---------------------------------------------------------------- block E
def block_e():
    hdr("E. Intermediate-term variation: log-normal AR(1), 4 dB, 10 s  [simulated]")
    print("Inputs: standard deviation 4 dB and time constant 10 s, the parameters of")
    print("the 'Walnut Street' model as reported by Kille (Isode, 2016) [second-hand];")
    print("sampled at 1 s, the interval at which modem SNR logs resolve it.  A model,")
    print("not a measurement.  Levels are relative to the median (0 dB).")
    sigma = 4.0
    tau = 10.0
    n = 2_000_000
    rng = random.Random(4010)
    r = math.exp(-1.0 / tau)
    inn = sigma * math.sqrt(1 - r * r)
    x = rng.gauss(0.0, sigma)
    xs = []
    g = rng.gauss
    for _ in range(n):
        x = r * x + g(0.0, inn)
        xs.append(x)
    print("  %d samples (%.1f days), seed 4010" % (n, n / 86400.0))
    print("  level     frac of time (normal law)   excursions/h   mean     median   90%      99%     longest")
    for thr in (-3.0, -6.0, -10.0, -13.0):
        runs = []
        cur = 0
        below = 0
        for v in xs:
            if v < thr:
                cur += 1
                below += 1
            elif cur:
                runs.append(cur)
                cur = 0
        runs.sort()
        phi = 0.5 * math.erfc(-thr / (sigma * math.sqrt(2.0)))
        print("  %-4g dB   %.4f (%.4f)             %-12.1f  %-7.1f  %-7.0f  %-7.0f  %-6.0f  %d s"
              % (thr, below / n, phi, len(runs) / (n / 3600.0), sum(runs) / len(runs),
                 quantile(runs, 0.5), quantile(runs, 0.9), quantile(runs, 0.99), runs[-1]))
    print("  Peak-to-peak swing of the level inside a window (compare the on-air reports")
    print("  of 10-20 dB changes within a transmission):")
    print("  window    median swing   90% of windows below")
    for w in (10, 30, 120, 300):
        sw = sorted(max(xs[i:i + w]) - min(xs[i:i + w]) for i in range(0, n - w, w))
        print("  %-6d s  %-13.1f  %.1f dB" % (w, quantile(sw, 0.5), quantile(sw, 0.9)))
    lin = [10.0 ** (v / 10.0) for v in xs]
    s_n = sigma * math.log(10.0) / 10.0
    mean_lin = math.exp(0.5 * s_n * s_n)
    print("  long-term mean power is %.2f dB above the median (log-normal)." % db(mean_lin))
    print("  Time-averaged power over a span, dB relative to the long-term mean:")
    print("  span      10% worst   1% worst   0.1% worst")
    cs = [0.0]
    acc = 0.0
    for v in lin:
        acc += v
        cs.append(acc)
    for w in (10, 30, 100, 300, 1000, 3000):
        step = max(1, w // 4)
        means = sorted((cs[i + w] - cs[i]) / w / mean_lin for i in range(0, n - w, step))
        print("  %-6d s  %-10.2f  %-9.2f  %-9.2f"
              % (w, db(quantile(means, 0.10)), db(quantile(means, 0.01)), db(quantile(means, 0.001))))


# ---------------------------------------------------------------- block F
def block_f():
    hdr("F. LF and MF fade durations, Rec. ITU-R P.1321-5 Appendix 2  [derived from standard]")
    print("Gamma law p(t) = lambda^alpha t^(alpha-1) exp(-lambda t)/Gamma(alpha), t in")
    print("minutes, fitted by the Recommendation to two years of night-time records:")
    print("LF 155 kHz over 1,550 km, MF 539 kHz over 860 km, sunspot number about 40.")
    rows = [
        ("LF lower-decile fade", 2.00, 0.67, (1.5, 2.6)),
        ("LF upper-decile excess", 2.20, 0.67, (1.6, 2.4)),
        ("MF lower-decile fade", 3.30, 1.13, (1.5, 2.5)),
        ("MF upper-decile excess", 2.95, 0.70, (1.4, 2.1)),
    ]
    print("  case                     mean    mode    median  90%     99%     99.9%   events/h   implied share of time")
    for name, al, la, (r0, r1) in rows:
        mean = al / la
        mode = (al - 1) / la
        q = [gamma_quantile(al, pp) / la for pp in (0.5, 0.9, 0.99, 0.999)]
        print("  %-24s %-7.2f %-7.2f %-7.2f %-7.2f %-7.2f %-7.2f %g-%g    %.1f%%-%.1f%%"
              % (name, mean, mode, q[0], q[1], q[2], q[3], r0, r1,
                 100 * r0 * mean / 60.0, 100 * r1 * mean / 60.0))
    print("  (all durations in minutes; 'share of time' = events/h x mean duration,")
    print("   to be compared with the 10% that the decile definition requires.)")


# ---------------------------------------------------------------- block G
def block_g():
    hdr("G. Doppler spreads implied by published fade counts  [derived]")
    print("If a count is of upward crossings of the median of a Rayleigh process with")
    print("Gaussian spectrum, count rate = 0.738 D, so D = rate / 0.738, and the")
    print("average -10 dB fade is 0.188/D.  The sources do not all define their")
    print("'fade' this way; treat as orders of magnitude.")
    cases = [
        ("MF sky wave, 10 fades/h (P.1321-5 s4.3, lower figure)", 10 / 3600.0),
        ("MF sky wave, 30 fades/h (P.1321-5 s4.3, upper figure)", 30 / 3600.0),
        ("LF 155 kHz median excesses, 2.3-4.6 per h (P.1321-5 Table 3): low", 2.3 / 3600.0),
        ("LF 155 kHz median excesses: high", 4.6 / 3600.0),
        ("Troposcatter 2 GHz, 20 fades/min (P.617-6 Att. 1 s2)", 20 / 60.0),
        ("Troposcatter 2 GHz, 30 fades/min", 30 / 60.0),
        ("Troposcatter scaled to 432 MHz (x0.216), 20-30/min: low", 20 / 60.0 * 0.216),
        ("Troposcatter scaled to 432 MHz: high", 30 / 60.0 * 0.216),
        ("Troposcatter scaled to 145 MHz (x0.0725): low", 20 / 60.0 * 0.0725),
        ("Troposcatter scaled to 145 MHz: high", 30 / 60.0 * 0.0725),
        ("Troposcatter scaled to 50 MHz (x0.025): low", 20 / 60.0 * 0.025),
        ("Troposcatter scaled to 50 MHz: high", 30 / 60.0 * 0.025),
        ("HF pre-sunset 20-30 cycles/min (Rao & Somayajulu 1949): 25/min", 25 / 60.0),
        ("HF night flutter 120-140 cycles/min: 130/min", 130 / 60.0),
        ("Equatorial flutter, 10 fades/s at 15 MHz (ITU Handbook 6.5.4.1.2)", 10.0),
        ("Tropical surge fading, 'a few per minute': 3/min", 3 / 60.0),
    ]
    print("  %-66s  rate/s     D (Hz)     avg -10 dB fade   between -10 dB fades" % "case")
    for name, rate in cases:
        D = rate / 0.738
        print("  %-66s  %-9.3g  %-9.3g  %-16s  %s"
              % (name, rate, D, fmt_time(afd(D, 10.0)), fmt_time(1.0 / lcr(D, 10.0))))
    print()
    print("Single 1F mode: correlation interval 15-25 s (ITU Handbook 6.5.1.2).  If that")
    print("is the 1/e point of the gain autocorrelation exp(-pi^2 D^2 tau^2 / 2):")
    for tc in (15.0, 25.0):
        D = math.sqrt(2.0) / (math.pi * tc)
        print("  tau = %g s -> D = %.3f Hz; average -10 dB fade %s every %s"
              % (tc, D, fmt_time(afd(D, 10.0)), fmt_time(1.0 / lcr(D, 10.0))))
    print("VLF/LF night fading: dominant quasi-period about 7 min (ITU Handbook 4.2.4.2)")
    print("  -> one minimum per 420 s; as a rate 2.4 mHz.")


# ---------------------------------------------------------------- block H
def block_h():
    hdr("H. Faraday polarization nulls, linear antennas, Earth-Moon-Earth  [derived]")
    print("Coupling between a linearly polarized wave and a linear antenna = cos^2 of")
    print("the misalignment.  One null per half-turn of rotation.  Share of each")
    print("half-turn spent below a level, and the duration of one null when the")
    print("rotation runs at 3 turns in 5 h (144 MHz, one evening, Taylor 2016 as")
    print("recorded in this repository) and at one ninth of that (432 MHz):")
    rate144 = 3 * 360.0 / (5 * 3600.0)  # deg/s
    print("  rotation: %.4f deg/s at 144 MHz -> one null every %.1f min; 432 MHz: every %.1f h"
          % (rate144, 180.0 / rate144 / 60.0, 180.0 / (rate144 / 9.0) / 3600.0))
    print("  level     share of time   null width at 144 MHz   at 432 MHz")
    for d in (3.0, 6.0, 10.0, 15.0, 20.0):
        half = math.degrees(math.asin(math.sqrt(10 ** (-d / 10.0))))
        share = 2 * half / 180.0
        print("  -%-4g dB  %-14.3f  %-22s  %s"
              % (d, share, fmt_time(2 * half / rate144), fmt_time(2 * half / (rate144 / 9.0))))
    print("  The Moon depolarizes: cross-polar echo 'usually 15 dB or more below'")
    print("  (ARRL Handbook 2010 ch. 30), so a null bottoms near -15 dB, not -infinity.")
    print("  Time-average of cos^2 over whole turns is 0.5 (-3.01 dB).")


# ---------------------------------------------------------------- block I
def block_i():
    hdr("I. Moving terminal: spatial fading turned into time  [derived]")
    print("Local multipath pattern: minima at least half a wavelength apart (Rec.")
    print("ITU-R P.1406-2 s3.3).  Classical isotropic-scatter (Clarke/Jakes) model:")
    print("maximum Doppler fm = v/lambda; crossings = sqrt(2 pi) fm rho exp(-rho^2);")
    print("average fade = (exp(rho^2)-1)/(sqrt(2 pi) fm rho).  Applies where the")
    print("terminal is surrounded by scatterers (street, forest); at HF the local")
    print("structure is coarser than this model assumes, so read HF rows as a bound")
    print("on how fast local structure can be crossed.")
    c = 299.792458
    speeds = [("walk 1.4 m/s", 1.4), ("vehicle 25 m/s", 25.0)]
    print("  f (MHz)  lambda    speed            fm (Hz)   half-wave time   avg -10 dB fade   between fades   avg -20 dB fade")
    for f in (0.137, 0.475, 1.9, 3.6, 7.1, 14.1, 28.5, 50.2, 145.0, 435.0):
        lam = c / f
        for name, v in speeds:
            fm = v / lam
            def a(depth):
                r2 = 10 ** (-depth / 10.0)
                r = math.sqrt(r2)
                return (math.exp(r2) - 1) / (math.sqrt(2 * math.pi) * fm * r)
            r2 = 0.1
            n10 = math.sqrt(2 * math.pi) * fm * math.sqrt(r2) * math.exp(-r2)
            print("  %-7g  %-8s  %-15s  %-8.3g  %-15s  %-16s  %-14s  %s"
                  % (f, "%.3g m" % lam, name, fm, fmt_time(lam / 2 / v), fmt_time(a(10.0)),
                     fmt_time(1 / n10), fmt_time(a(20.0))))
    print()
    print("Sky-wave pattern on the ground: space diversity for a single 1F mode is")
    print("'effective if the antennas are separated by 1 000 m or more' (ITU Handbook")
    print("6.5.1.2).  Time for a terminal to move 1 km: walk %.0f s (%.0f min); vehicle %.0f s."
          % (1000 / 1.4, 1000 / 1.4 / 60.0, 1000 / 25.0))
    print("Shadowing (location variability) at VHF, Rec. ITU-R P.1406-2 eq. 2, flat urban,")
    print("large area: sigma = 5.25 + 0.42 log(f/100) + 1.01 log^2(f/100) dB (100-3000 MHz):")
    for f in (145.0, 435.0):
        lg = math.log10(f / 100.0)
        print("  %g MHz: sigma = %.2f dB (large area); small area eq. 3: %.2f dB"
              % (f, 5.25 + 0.42 * lg + 1.01 * lg * lg, 2.7 + 0.42 * lg + 1.01 * lg * lg))
    print("Rural, eq. 1, sigma = 6 + 0.69 sqrt(dh/lambda) - 0.0063 dh/lambda (dh = interdecile")
    print("terrain height variation):")
    for f in (145.0, 435.0):
        lam = c / f
        for dh in (20.0, 50.0, 150.0):
            x = dh / lam
            print("  %g MHz, dh %g m: sigma = %.1f dB" % (f, dh, 6 + 0.69 * math.sqrt(x) - 0.0063 * x))


# ---------------------------------------------------------------- block J
def block_j():
    hdr("J. Slow events  [derived from standards and from sources in the review]")
    print("MF sky wave at dusk and dawn, hourly loss factor of Rec. ITU-R P.1147-4 as")
    print("tabulated in this repository (skywave chapter 30, section 5), in dB:")
    sunset = [(-1, 24.9), (0, 12.4), (1, 5.7), (2, 2.8), (4, 0.3)]
    sunrise = [(-3, 0.4), (-1, 2.2), (0, 9.6), (1, 28.3)]
    for label, tab in (("sunset", sunset), ("sunrise", sunrise)):
        for (t0, l0), (t1, l1) in zip(tab, tab[1:]):
            print("  %-7s %+d h -> %+d h: %5.1f -> %5.1f dB, %.2f dB/min"
                  % (label, t0, t1, l0, l1, abs(l1 - l0) / ((t1 - t0) * 60.0)))
    print()
    print("Short-wave fadeout: share of time.  Counts per 11-year cycle from the NOAA")
    print("space-weather scales, mean durations of HF-impacting absorption from")
    print("Fiori et al. 2023 (both as recorded in this repository):")
    classes = [("M1 or more (R1)", 2000, 18.0), ("X1 or more (R3)", 175, 27.0), ("X10 or more (R4)", 8, 39.0)]
    cyc_min = 11 * 365.25 * 24 * 60
    for name, cnt, dur in classes:
        tot = cnt * dur
        print("  %-18s %5d events x %4.0f min = %7.0f min = %.3f%% of all time; %.3f%% of daylight"
              % (name, cnt, dur, tot, 100 * tot / cyc_min, 200 * tot / cyc_min))
    print("  (all flares of the class counted at the mean duration of the class threshold;")
    print("   stronger flares last longer, so the M1 line is a lower estimate.)")
    print("  Mean interval between M1+ flares: %.1f h averaged over a cycle." % (11 * 365.25 * 24 / 2000.0))
    print()
    print("Polar cap absorption: hours per year ~ -70 + 4.4 R (ITU Handbook, as recorded")
    print("in this repository):")
    for R in (50, 100, 150, 190):
        hrs = -70 + 4.4 * R
        print("  sunspot number %3d: %4.0f h/yr = %.1f%% of the year" % (R, hrs, 100 * hrs / 8766.0))
    print()
    print("Meteor burst, Poisson arrivals and exponential waits (NTIA reports as")
    print("recorded in this repository).  Measured anchor (Spann 1987, 50 MHz, 500 W,")
    print("17 dBi both ends, 1,300 km): mean wait 6.5 s, mean burst 0.413 s.")
    for mean_wait, label in ((6.5, "anchor link"), (1800.0, "100 mW, no antenna gain: about 2 usable trails/h [calc in repository]"),
                             (72.0, "100 mW with 20 dBi all-beam array: about 50/h [calc in repository]")):
        print("  %s: mean wait %s" % (label, fmt_time(mean_wait)))
        for pp in (0.5, 0.1, 0.01, 0.001):
            print("     P(wait exceeds %s) = %g" % (fmt_time(-mean_wait * math.log(pp)), pp))


def block_k():
    hdr("K. Two-ray fading: a regular, periodic interruption  [derived]")
    print("Two rays of amplitude 1 and a with a steadily advancing phase difference")
    print("(two propagation modes, ordinary and extraordinary waves, ground wave and")
    print("sky wave).  Power relative to its mean = (1 + a^2 + 2a cos phi)/(1 + a^2).")
    print("One null per beat period; the share of each period below a level is fixed.")
    print("  ray ratio   null depth   peak     share of each period below  -3 dB   -6 dB   -10 dB  -20 dB  -30 dB")
    for ratio_db in (0.0, 1.0, 3.0, 6.0, 10.0):
        a = 10 ** (-ratio_db / 20.0)
        mean = 1 + a * a
        pmin = (1 - a) ** 2 / mean
        pmax = (1 + a) ** 2 / mean
        row = "  %-4g dB     %-11s  %+.2f dB" % (ratio_db, ("%.1f dB" % db(pmin)) if pmin > 0 else "-inf", db(pmax))
        row += "                      "
        for d in (3.0, 6.0, 10.0, 20.0, 30.0):
            lvl = 10 ** (-d / 10.0)
            cosv = (lvl * mean - 1 - a * a) / (2 * a)
            if cosv <= -1.0:
                share = 0.0
            elif cosv >= 1.0:
                share = 1.0
            else:
                share = 1.0 - math.acos(cosv) / math.pi
            row += "  %-6.3f" % share
        print(row)
    print("  Rayleigh for comparison:                                    0.394   0.222   0.095   0.010   0.001")
    print()
    print("Duration of one null below -10 dB (equal rays, 14.4% of the period), for beat")
    print("periods recorded in this repository from Watterson's 1967 path (O-X beats")
    print("17-74 s; E against 2F 5.7-9 s; E against 1F 114 s and about 2,000 s):")
    a = 1.0
    share10 = 1.0 - math.acos((0.1 * 2 - 2) / 2) / math.pi
    share6 = 1.0 - math.acos((10 ** -0.6 * 2 - 2) / 2) / math.pi
    for per in (5.7, 9.0, 17.0, 33.0, 50.0, 74.0, 114.0, 420.0, 2000.0):
        print("  beat period %-7s: below -6 dB for %-8s, below -10 dB for %-8s once per period"
              % (fmt_time(per), fmt_time(share6 * per), fmt_time(share10 * per)))


def main():
    print("Review arithmetic: HF, LF and terrestrial weak-signal paths, time structure of interruptions")
    print("Theoretical and derived values.  Labels in brackets follow the research brief.")
    block_a()
    block_b()
    sim_q = block_c()
    block_d(sim_q)
    block_e()
    block_f()
    block_g()
    block_h()
    block_i()
    block_j()
    block_k()


if __name__ == "__main__":
    main()

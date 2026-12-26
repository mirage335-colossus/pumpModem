#!/usr/bin/env python3
"""Theoretical arithmetic for the review
"Coded noncoherent M-ary FSK when part of the transmission is lost:
capacity, combining and side information".

Standard library only.  Run:  python3 -I review-noncoherent-mfsk-partial-loss-and-combining.py

Everything printed here is THEORETICAL and labelled [derived] or [simulated].
Nothing is a measurement, and nothing models the Matrix Modem code, its
keyed tone positions, its blind search or its quiet-slot scorer.

Model used throughout (the textbook model of the literature reviewed):
  * one tone = one complex matched-filter (FFT bin) output r = a + n,
    n complex Gaussian with E|n|^2 = 1 (so the bin noise power is N0 = 1);
  * per-tone signal-to-noise ratio  s = |a|^2 = E_tone / N0;
  * noncoherent (square-law) detection: only y = |r|^2 is used;
  * "plain energy summation" = the unweighted sum of y over the N tone
    positions that a candidate word says should carry signal;
  * a "lost" tone has a = 0: it carries ordinary noise and no signal;
  * additive white Gaussian noise of equal power in every bin, no
    interference, no fading other than the on/off or attenuation pattern
    stated in each part.

Parts
  A  exact pairwise error probability of plain summation; proof by
     construction that it depends on the loss pattern only through the
     total received signal energy; the noncoherent combining loss; the
     decibel cost of losing a fraction p of the tones, unknown and known.
  B  the same in the radar detection formulation (probability of
     detection and of false alarm), checked against Albersheim's equation;
     the "collapsing loss".
  C  small-signal rule for partial attenuation: plain sum against ideal
     weighting when the receiver knows the per-tone gains.
  D  Monte Carlo capacity of noncoherent orthogonal M-ary FSK, with a
     fraction p of the symbols lost, with and without knowledge of which.
  E  how many tones must be pooled before "signal present" can be told
     from "signal absent" (the price of deriving side information).
  F  how an attenuated slot looks to an energy test for physical quiet.
  G  Monte Carlo: block-wise losses of unknown position, plain sum against
     a soft-limited (mixture likelihood) rule and against a genie.
  H  the fraction of the tones of one decision that a margin of m dB pays
     for, with unknown and with known loss positions.
"""

import math
import random
import sys
import time

LN2 = math.log(2.0)


def db(x):
    return 10.0 * math.log10(x)


def undb(x):
    return 10.0 ** (x / 10.0)


# --------------------------------------------------------------------------
# Part A.  Exact pairwise error probability of plain square-law summation.
# --------------------------------------------------------------------------
# Correct candidate:  Y = sum_{i=1..N} |a_i + n_i|^2.  Y is a noncentral
#   chi-square variable with 2N degrees of freedom whose noncentrality is
#   the TOTAL signal energy gamma = sum |a_i|^2.  Equivalently
#   Y ~ Gamma(N + K, 1) with K ~ Poisson(gamma).
# Wrong candidate that shares no tone position with the correct one:
#   X = sum of N noise-only energies ~ Gamma(N, 1).
# Pairwise error  P2 = P(X > Y) = sum_k Poisson(k; gamma) * B(N, k),
#   B(N, k) = P(Gamma(N) > Gamma(N + k)) = P(Binomial(2N + k - 1, 1/2) <= N - 1).
# The distribution of Y contains the a_i only through gamma.  Therefore
# P2 is a function of (N, gamma) alone: with plain summation, WHICH tones
# carry the energy does not matter, only how much energy arrives in total.

def p2_plain(N, gamma):
    """Exact P(X > Y), Poisson-binomial form, floating point."""
    if gamma <= 0.0:
        return 0.5
    # B(N,0) = 1/2 ; B(N,k+1) = B(N,k) - 0.5 * t_k,
    # t_k = C(2N+k-1, N-1) / 2^(2N+k-1)
    m = 2 * N - 1
    log_t = (math.lgamma(m + 1) - math.lgamma(N) - math.lgamma(m - N + 2)
             - m * LN2)
    t = math.exp(log_t)
    B = 0.5
    kmax = int(gamma + 12.0 * math.sqrt(gamma) + 60)
    log_pois = -gamma  # log Poisson(0)
    total = 0.0
    log_gamma = math.log(gamma)
    for k in range(kmax + 1):
        if log_pois > -745.0:
            total += math.exp(log_pois) * B
        # advance
        B -= 0.5 * t
        if B < 0.0:
            B = 0.0
        # t_{k+1} = t_k * (2N + k) / (N + k + 1) / 2
        t *= (2 * N + k) / (N + k + 1.0) / 2.0
        log_pois += log_gamma - math.log(k + 1.0)
    return total


def p2_closed_form(L, gamma):
    """Textbook closed form for L-fold square-law combining of binary
    orthogonal signals in white noise without fading:
        P2 = 2^-(2L-1) exp(-gamma/2) sum_{n=0}^{L-1} c_n (gamma/2)^n,
        c_n = (1/n!) sum_{k=0}^{L-1-n} C(2L-1, k),
    gamma = total signal energy over N0 summed over the L channels.
    Exact big-integer coefficients; used only as a cross-check of p2_plain."""
    # cumulative binomial sums
    cum = []
    acc = 0
    c = 1
    for k in range(L):
        if k > 0:
            c = c * (2 * L - 1 - (k - 1)) // k
        acc += c
        cum.append(acc)  # cum[k] = sum_{j<=k} C(2L-1, j)
    half = gamma / 2.0
    total = 0.0
    for n in range(L):
        log_term = (math.log(cum[L - 1 - n]) - math.lgamma(n + 1)
                    + (n * math.log(half) if n > 0 else 0.0)
                    - (2 * L - 1) * LN2 - half)
        total += math.exp(log_term)
    return total


def gamma_required(N, target):
    """Total signal energy over N0 needed for P2 = target, plain sum of N."""
    lo, hi = 1e-6, 50.0
    while p2_plain(N, hi) > target:
        hi *= 2.0
    for _ in range(70):
        mid = 0.5 * (lo + hi)
        if p2_plain(N, mid) > target:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi)


def part_a():
    print("=" * 78)
    print("PART A  [derived]  Plain energy summation: exact pairwise error")
    print("=" * 78)
    print("Cross-check of the two exact formulas (Poisson-binomial form against")
    print("the textbook closed form), P2 for total energy gamma:")
    print("   N   gamma      P2 (Poisson-binomial)   P2 (closed form)   rel.diff")
    for N, g in ((1, 10.0), (2, 12.0), (8, 20.0), (32, 30.0), (128, 60.0),
                 (512, 110.0)):
        a = p2_plain(N, g)
        b = p2_closed_form(N, g)
        print("%5d %7.1f   %.6e            %.6e      %.1e"
              % (N, g, a, b, abs(a - b) / b))
    print()
    print("Pattern independence [derived, exact for this model]: the sum of N")
    print("square-law outputs is noncentral chi-square with 2N degrees of freedom")
    print("and noncentrality equal to the total signal energy, whatever its")
    print("distribution over the N tones.  Numerical illustration, N = 64,")
    print("total gamma = 40 in every row:")
    N = 64
    for label, gam in (("64 tones at 0.625 each", 64 * 0.625),
                       ("32 tones at 1.25, 32 lost", 32 * 1.25),
                       ("16 tones at 2.5, 48 lost", 16 * 2.5),
                       ("1 tone at 40, 63 lost", 40.0)):
        print("   %-28s P2 = %.6e" % (label, p2_plain(N, gam)))
    print()

    for target, note in ((1e-3, "pairwise error 1e-3"),
                         (1e-6, "pairwise error 1e-6 (about a 1e-3 union"
                                " bound over 1,023 competitors)")):
        print("-" * 78)
        print("Target: %s" % note)
        print("gamma_req = total signal energy over N0 needed with N tones summed;")
        print("s = gamma_req/N = per-tone signal-to-noise ratio when no tone is lost;")
        print("loss = noncoherent combining loss relative to N = 1;")
        print("alpha = local exponent, per-tone SNR needed falls as N^-alpha")
        print("        (alpha = 1 is coherent-like, alpha = 0.5 is the small-signal")
        print("        square-law limit).")
        print("       N  gamma_req  gamma_req_dB  per-tone s_dB  loss_dB  alpha")
        Ns = [1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096, 8192,
              16384, 32768, 65536, 131072, 262144]
        req = {}
        g1 = None
        prev = None
        for N in Ns:
            g = gamma_required(N, target)
            req[N] = g
            if g1 is None:
                g1 = g
            if prev is None:
                alpha = float("nan")
            else:
                pn, pg = prev
                alpha = -(math.log(g / N) - math.log(pg / pn)) / math.log(N / pn)
            prev = (N, g)
            print("%8d  %9.2f  %9.2f     %9.2f    %6.2f   %5.3f"
                  % (N, g, db(g), db(g / N), db(g / g1), alpha))
        print()
        print("Cost of losing a fraction p of the N tones, in decibels of extra")
        print("per-tone signal-to-noise ratio needed on the surviving tones")
        print("(equivalently: decibels of margin consumed).")
        print("  unknown = receiver sums all N positions (plain summation);")
        print("            exact value 10*log10(1/(1-p)) at every N, because only")
        print("            total energy matters;")
        print("  known   = receiver sums only the (1-p)N surviving positions;")
        print("  For comparison, the energy actually removed is 10*log10(1/(1-p)).")
        print("       N  s_dB(no loss) |  p=0.25: unk  known |  p=0.50: unk  known |"
              "  p=0.75: unk  known |  p=0.875: unk  known")
        for N in Ns:
            if N < 8:
                continue
            row = "%8d   %8.2f    " % (N, db(req[N] / N))
            for p in (0.25, 0.5, 0.75, 0.875):
                q = 1.0 - p
                Nq = int(round(N * q))
                gq = req[Nq] if Nq in req else gamma_required(Nq, target)
                unk = db(1.0 / q)
                known = db(gq / (q * req[N]))
                row += " |      %5.2f  %5.2f " % (unk, known)
            print(row)
        print("  small-signal limit:    unknown 10*log10(1/(1-p)), known 5*log10(1/(1-p)):")
        row = "                          "
        for p in (0.25, 0.5, 0.75, 0.875):
            q = 1.0 - p
            row += " |      %5.2f  %5.2f " % (db(1 / q), 0.5 * db(1 / q))
        print(row)
        print()
        print("Extra copies that would restore the target if the per-tone ratio is")
        print("fixed and a fraction p = 0.5 of ALL tones (old and new) is lost:")
        print("factor by which the number of summed tones N must grow.")
        print("       N   unknown loss   known loss   all tones 3.01 dB weaker")
        for N in (16, 64, 256, 1024, 4096, 16384):
            s0 = req[N] / N
            # unknown: need gamma_required(N') = 0.5 * N' * s0
            def need_unknown(Np):
                return gamma_required(Np, target) - 0.5 * Np * s0
            lo, hi = N, N
            while need_unknown(hi) > 0:
                hi *= 2
            for _ in range(40):
                mid = (lo + hi) // 2
                if mid == lo:
                    break
                if need_unknown(mid) > 0:
                    lo = mid
                else:
                    hi = mid
            n_unknown = hi
            # known: survivors Nq = N'/2 must satisfy gamma_required(Nq) = Nq*s0,
            # which holds at Nq = N, so N' = 2N exactly.
            n_known = 2 * N
            # uniform 3.01 dB attenuation: gamma_required(N') = 0.5*N'*s0 -> same
            # equation as the unknown-loss case.
            print("%8d      x%5.2f        x%5.2f          x%5.2f"
                  % (N, n_unknown / N, n_known / N, n_unknown / N))
        print("  (small-signal limit: x4 for unknown loss and for a uniform 3 dB")
        print("   attenuation, x2 for known loss.)")
        print()
    return


# --------------------------------------------------------------------------
# Part B.  Radar detection formulation, Albersheim check, collapsing loss.
# --------------------------------------------------------------------------
# Statistic Z = sum of N square-law samples, compared with a threshold T.
#   noise only:      Z ~ Gamma(N, 1):       Pfa = P(Poisson(T) <= N - 1)
#   signal present:  Z ~ Gamma(N + K, 1), K ~ Poisson(gamma_total):
#                    Pd = sum_k Poisson(k; gamma) P(Poisson(T) <= N + k - 1)

def poisson_cdf_start(T, n):
    """P(Poisson(T) <= n) and the pmf at n, for n below or near the mean."""
    if n < 0:
        return 0.0, 0.0
    log_p = -T + n * math.log(T) - math.lgamma(n + 1)
    p_n = math.exp(log_p) if log_p > -745 else 0.0
    total = p_n
    term = p_n
    j = n
    while j > 0:
        term *= j / T
        j -= 1
        total += term
        if term < 1e-18 * total and j < T:
            break
    return total, p_n


def pfa_of(N, T):
    c, _ = poisson_cdf_start(T, N - 1)
    return c


def threshold_for(N, pfa):
    lo = float(N)
    hi = N + 60.0 * math.sqrt(N) + 200.0
    for _ in range(80):
        mid = 0.5 * (lo + hi)
        if pfa_of(N, mid) > pfa:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi)


def pd_of(N, T, gamma):
    if gamma <= 0:
        return pfa_of(N, T)
    cdf, pmf = poisson_cdf_start(T, N - 1)
    kmax = int(gamma + 12.0 * math.sqrt(gamma) + 60)
    log_pois = -gamma
    lg = math.log(gamma)
    total = 0.0
    n = N - 1
    for k in range(kmax + 1):
        if log_pois > -745.0:
            total += math.exp(log_pois) * cdf
        # advance cdf to n+1
        n += 1
        pmf *= T / n
        cdf += pmf
        if cdf > 1.0:
            cdf = 1.0
        log_pois += lg - math.log(k + 1.0)
    return total


def gamma_for_pd(N, T, pd):
    lo, hi = 0.0, 20.0
    while pd_of(N, T, hi) < pd:
        hi *= 2.0
    for _ in range(60):
        mid = 0.5 * (lo + hi)
        if pd_of(N, T, mid) < pd:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi)


def albersheim_db(N, pd, pfa):
    A = math.log(0.62 / pfa)
    B = math.log(pd / (1.0 - pd))
    return (-5.0 * math.log10(N)
            + (6.2 + 4.54 / math.sqrt(N + 0.44))
            * math.log10(A + 0.12 * A * B + 1.7 * B))


def part_b():
    print("=" * 78)
    print("PART B  [derived]  Detection formulation, Albersheim check, collapsing loss")
    print("=" * 78)
    pd, pfa = 0.9, 1e-6
    print("Nonfluctuating signal, square-law detector, Pd = %.2f, Pfa = %.0e." % (pd, pfa))
    print("Albersheim's closed form is for a linear detector and is stated to be")
    print("within 0.2 dB for Pfa 1e-7..1e-3, Pd 0.1..0.9, N 1..8096; beyond that")
    print("range the column is shown only for orientation.")
    print("       N   exact per-sample SNR_dB   Albersheim_dB   diff   integration")
    print("                                                            exponent alpha")
    Ns = [1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 4096, 16384, 65536,
          262144]
    req = {}
    prev = None
    for N in Ns:
        T = threshold_for(N, pfa)
        g = gamma_for_pd(N, T, pd)
        req[N] = g
        s_db = db(g / N)
        if prev is None:
            alpha = float("nan")
        else:
            pn, pg = prev
            alpha = -(math.log(g / N) - math.log(pg / pn)) / math.log(N / pn)
        prev = (N, g)
        print("%8d        %8.2f            %8.2f     %5.2f     %5.3f"
              % (N, s_db, albersheim_db(N, pd, pfa),
                 s_db - albersheim_db(N, pd, pfa), alpha))
    print()
    print("Collapsing loss [derived]: N samples are integrated but only a fraction")
    print("(1-p) of them contain signal.  Loss relative to integrating only the")
    print("signal-bearing samples = gamma_req(N) / gamma_req((1-p)N), in dB.")
    print("(The radar literature calls rho = 1/(1-p) the collapsing ratio.)")
    print("       N    rho=4/3   rho=2    rho=4    rho=8")
    for N in (8, 32, 128, 512, 4096, 65536, 262144):
        row = "%8d " % N
        for p in (0.25, 0.5, 0.75, 0.875):
            Nq = int(round(N * (1 - p)))
            if Nq in req:
                gq = req[Nq]
            else:
                gq = gamma_for_pd(Nq, threshold_for(Nq, pfa), pd)
            row += "   %5.2f " % db(req[N] / gq)
        print(row)
    print("  small-signal limit 5*log10(rho):  %5.2f    %5.2f    %5.2f    %5.2f"
          % tuple(0.5 * db(r) for r in (4 / 3, 2, 4, 8)))
    print()
    return req


# --------------------------------------------------------------------------
# Part C.  Partial attenuation, small-signal rule.
# --------------------------------------------------------------------------

def part_c():
    print("=" * 78)
    print("PART C  [derived, small-signal approximation]  Partial attenuation")
    print("=" * 78)
    print("A fraction p of the tones is attenuated by A dB (power gain g = 10^(-A/10)),")
    print("the rest arrive at full strength.  For per-tone ratios well below 1:")
    print("  plain sum:        performance equals that of a uniform power gain  E[g]")
    print("                    (exact at any ratio, by Part A);")
    print("  known gains, ideal weights (weight proportional to g):")
    print("                    performance equals that of a uniform gain  sqrt(E[g^2]).")
    print("Equivalent uniform loss in dB:")
    print("    p    A_dB |  plain sum   ideal weighting   gain from knowing")
    for p in (0.25, 0.5, 0.75, 0.9):
        for A in (3.0, 6.0, 10.0, 20.0, float("inf")):
            g = 0.0 if math.isinf(A) else undb(-A)
            m1 = (1 - p) + p * g
            m2 = (1 - p) + p * g * g
            plain = -db(m1)
            ideal = -db(math.sqrt(m2))
            print("  %4.2f  %5s |   %6.2f        %6.2f            %5.2f"
                  % (p, ("inf" if math.isinf(A) else "%.0f" % A), plain, ideal,
                     plain - ideal))
    print()
    print("Comparison with fully coherent summation [derived].  If the N complex")
    print("tone outputs of a candidate are added in phase (amplitude a on the")
    print("surviving fraction 1-p, noise variance 1 each), the output ratio is")
    print("  unknown loss, all N added:   ((1-p) N a)^2 / N  = (1-p)^2 N s")
    print("  known loss, survivors added: ((1-p) N a)^2 / ((1-p) N) = (1-p) N s")
    print("so the cost of loss is 20*log10(1/(1-p)) dB unknown and")
    print("10*log10(1/(1-p)) dB known, at any per-tone ratio:")
    print("    p     coherent unknown  coherent known | square-law unknown  square-law known")
    print("                                           |   (any ratio)       (small-signal limit)")
    for p in (0.25, 0.5, 0.75, 0.9):
        q = 1 - p
        print("  %4.2f       %6.2f           %6.2f      |     %6.2f              %6.2f"
              % (p, 2 * db(1 / q), db(1 / q), db(1 / q), 0.5 * db(1 / q)))
    print("A uniform attenuation of 10*log10(1/(1-p)) dB costs exactly that many")
    print("decibels in both cases.  Unknown loss is therefore twice as costly in")
    print("decibels as the energy removed for a coherent sum, and exactly as costly")
    print("as the energy removed for a square-law sum.")
    print()


# --------------------------------------------------------------------------
# Part D.  Capacity of noncoherent orthogonal M-ary FSK with lost symbols.
# --------------------------------------------------------------------------

def log_i0(x):
    """ln I0(x), Abramowitz and Stegun 9.8.1 / 9.8.2 polynomial fits."""
    ax = abs(x)
    if ax <= 3.75:
        t = (ax / 3.75) ** 2
        v = 1.0 + t * (3.5156229 + t * (3.0899424 + t * (1.2067492 + t * (
            0.2659732 + t * (0.0360768 + t * 0.0045813)))))
        return math.log(v)
    t = 3.75 / ax
    v = (0.39894228 + t * (0.01328592 + t * (0.00225319 + t * (-0.00157565
         + t * (0.00916281 + t * (-0.02057706 + t * (0.02635537 + t * (
             -0.01647633 + t * 0.00392377))))))))
    return ax - 0.5 * math.log(ax) + math.log(v)


def part_d(n_samples=20000, seed=20261226):
    print("=" * 78)
    print("PART D  [simulated: Monte Carlo, %d samples per point, seed %d]"
          % (n_samples, seed))
    print("        Capacity of noncoherent orthogonal M-ary FSK, equiprobable tones")
    print("=" * 78)
    print("Channel: one of M orthogonal tones per symbol, square-law outputs of all")
    print("M bins observed, white Gaussian noise, receiver knows the symbol")
    print("signal-to-noise ratio s = Es/N0 but not the phase.  Loss model: each")
    print("symbol is independently lost (signal absent, noise unchanged) with")
    print("probability p.")
    print("  C0     = capacity with no loss, bits per symbol;")
    print("  known  = receiver told which symbols were lost: (1-p)*C0;")
    print("  unknown= receiver not told, loss independent from symbol to symbol")
    print("           (no memory to learn from): mutual information of the mixture.")
    print("The same noise samples are used at every Es/N0 (common random numbers),")
    print("so the curves are smooth in Es/N0 although each point carries the")
    print("standard error shown.")
    Ms = (2, 4, 16, 64, 256)
    ps = (0.25, 0.5, 0.75)
    grid_db = [x * 1.0 for x in range(-6, 17)]
    grid = [undb(x) for x in grid_db]
    ng = len(grid)
    rng = random.Random(seed)
    t0 = time.time()
    maxM = max(Ms)
    Mset = set(Ms)
    acc0 = [{M: 0.0 for M in Ms} for _ in range(ng)]
    acc0sq = [{M: 0.0 for M in Ms} for _ in range(ng)]
    accu = [{(M, p): 0.0 for M in Ms for p in ps} for _ in range(ng)]
    sd = math.sqrt(0.5)
    for _ in range(n_samples):
        nr = rng.gauss(0.0, sd)
        ni = rng.gauss(0.0, sd)
        y1a = rng.expovariate(1.0)
        roots = [math.sqrt(rng.expovariate(1.0)) for _ in range(maxM - 1)]
        r1a = math.sqrt(y1a)
        for gi in range(ng):
            s = grid[gi]
            rs = math.sqrt(s)
            y1 = (rs + nr) ** 2 + ni ** 2
            lam1 = math.exp(-s + log_i0(2.0 * rs * math.sqrt(y1)))
            lam1a = math.exp(-s + log_i0(2.0 * rs * r1a))
            partial = 0.0
            sums = {}
            k = 1
            two_rs = 2.0 * rs
            for ry in roots:
                partial += math.exp(-s + log_i0(two_rs * ry))
                k += 1
                if k in Mset:
                    sums[k] = partial
            a0 = acc0[gi]
            a0s = acc0sq[gi]
            au = accu[gi]
            for M in Ms:
                S = lam1 + sums[M]
                Sa = lam1a + sums[M]
                v = math.log(S / lam1) / LN2
                a0[M] += v
                a0s[M] += v * v
                for p in ps:
                    q = 1.0 - p
                    present = math.log((q * S + p * M) / (q * lam1 + p)) / LN2
                    absent = math.log((q * Sa + p * M) / (q * lam1a + p)) / LN2
                    au[(M, p)] += q * present + p * absent
    results = {M: [] for M in Ms}
    for gi in range(ng):
        for M in Ms:
            mean = acc0[gi][M] / n_samples
            var = max(acc0sq[gi][M] / n_samples - mean * mean, 0.0)
            c0 = math.log2(M) - mean
            se = math.sqrt(var / n_samples)
            cu = {p: math.log2(M) - accu[gi][(M, p)] / n_samples for p in ps}
            results[M].append((grid_db[gi], c0, se, cu))
    print("(Monte Carlo time %.0f s)" % (time.time() - t0))
    print()
    for M in Ms:
        print("-" * 78)
        print("M = %d  (log2 M = %d bits per symbol uncoded)" % (M, int(math.log2(M))))
        print(" Es/N0_dB    C0     +/-se   rate=C0/log2M  Eb/N0_dB |"
              "  small-signal C0=(1-1/M)s^2/(2 ln2)")
        best = None
        for sdb, c0, se, cu in results[M]:
            s = undb(sdb)
            ebn0 = db(s / c0) if c0 > 0 else float("inf")
            approx = (1 - 1.0 / M) * s * s / (2 * LN2)
            flag = ""
            if c0 > 3 * se and (best is None or ebn0 < best[0]):
                best = (ebn0, sdb, c0)
            print("  %5.1f   %7.4f  %6.4f     %6.4f      %6.2f   |   %8.4f"
                  % (sdb, c0, se, c0 / math.log2(M), ebn0, approx))
        print(" minimum Eb/N0 on this grid: %.2f dB at Es/N0 = %.1f dB, "
              "C0 = %.3f bit/symbol (rate %.3f of log2 M)"
              % (best[0], best[1], best[2], best[2] / math.log2(M)))
        print(" [simulated; grid step 1 dB; statistical error of the minimum about"
              " 0.1 dB]")
        print()
        print(" Cost of loss at a fixed code (fixed information per transmitted")
        print(" symbol R): extra Es/N0 in dB needed on the surviving symbols.")
        print("   R = C0 at the reference Es/N0 shown.  'known' solves (1-p)C0(s')=R,")
        print("   'unknown' solves C_unknown(s'')=R.  '>grid' = beyond +16 dB or")
        print("   unreachable because (1-p)*log2M < R.")
        print("   ref Es/N0   R/log2M |  p=0.25 known unknown |  p=0.50 known unknown |"
              "  p=0.75 known unknown")
        table = results[M]

        def solve(fn, R):
            # fn(i) -> capacity at grid point i ; find sdb where fn crosses R
            prev = None
            for i, row in enumerate(table):
                c = fn(i)
                if c >= R:
                    if prev is None:
                        return row[0]
                    c_prev, s_prev = prev
                    if c <= 0 or c_prev <= 0:
                        return row[0]
                    frac = (math.log(R) - math.log(c_prev)) / (
                        math.log(c) - math.log(c_prev))
                    return s_prev + frac * (row[0] - s_prev)
                prev = (c, row[0])
            return None

        for ref in (-4.0, 0.0, 3.0, 6.0):
            idx = grid_db.index(ref)
            R = table[idx][1]
            line = "    %5.1f     %6.3f  " % (ref, R / math.log2(M))
            for p in ps:
                q = 1 - p
                sk = solve(lambda i: q * table[i][1], R)
                su = solve(lambda i: table[i][3][p], R)
                a = ("%5.2f" % (sk - ref)) if sk is not None else ">grid"
                b = ("%5.2f" % (su - ref)) if su is not None else ">grid"
                line += " |        %s  %s  " % (a, b)
            print(line)
        print("   small-signal limit:  known 5*log10(1/(1-p)) = "
              + ", ".join("%.2f" % (0.5 * db(1 / (1 - p))) for p in ps)
              + " ; unknown 10*log10(1/(1-p)) = "
              + ", ".join("%.2f" % db(1 / (1 - p)) for p in ps))
        print()
    print("-" * 78)
    print("Small-signal energy per bit [derived]: for Es/N0 = s well below 1,")
    print("C0 = (1-1/M) s^2 / (2 ln 2) bits per symbol, so the energy per")
    print("information bit that capacity requires is Eb/N0 = 2 ln 2 / ((1-1/M) s),")
    print("which grows without limit as the per-tone ratio falls.")
    print("  per-tone s_dB |  Eb/N0_dB, M=2   M=16   M=256  | excess over the M=256")
    print("                |                               | minimum found above")
    best256 = min(db(undb(r[0]) / r[1]) for r in results[256] if r[1] > 3 * r[2])
    for sdb in (-6.0, -10.0, -15.0, -20.0, -25.0):
        sv = undb(sdb)
        e2 = db(2 * LN2 / ((1 - 1 / 2) * sv))
        e16 = db(2 * LN2 / ((1 - 1 / 16) * sv))
        e256 = db(2 * LN2 / ((1 - 1 / 256) * sv))
        print("     %6.1f     |    %6.2f     %6.2f  %6.2f   |   %6.2f dB"
              % (sdb, e2, e16, e256, e256 - best256))
    print("(The -6 dB row slightly understates the true requirement; compare the")
    print(" Monte Carlo tables above.)")
    print()
    return results


# --------------------------------------------------------------------------
# Part E.  Pooling needed before presence can be told from absence.
# --------------------------------------------------------------------------

def part_e():
    print("=" * 78)
    print("PART E  [derived]  Tones that must be pooled to tell 'present' from 'absent'")
    print("=" * 78)
    print("K tone positions, all assumed known to carry signal if the transmission")
    print("is present (for example, the positions of an already decoded word).")
    print("Plain sum of the K energies against a threshold.  Smallest K meeting the")
    print("stated error rates, against the number of tones N_dec that the same")
    print("per-tone ratio needs for a pairwise word decision at error 1e-6 (Part A).")
    print(" per-tone  |  K for Pfa=1e-2,Pd=0.9 | K for Pfa=1e-3,Pd=0.99 |  N_dec  | "
          "K/N_dec   K/N_dec")
    print("  SNR_dB   |                        |                        |         | "
          "(loose)   (strict)")

    def smallest_k(s, pfa, pd):
        lo, hi = 1, 1
        while True:
            T = threshold_for(hi, pfa)
            if pd_of(hi, T, hi * s) >= pd:
                break
            lo = hi
            hi *= 2
            if hi > 1 << 24:
                return None
        while hi - lo > 1:
            mid = (lo + hi) // 2
            T = threshold_for(mid, pfa)
            if pd_of(mid, T, mid * s) >= pd:
                hi = mid
            else:
                lo = mid
        return hi

    def smallest_n_dec(s, target=1e-6):
        lo, hi = 1, 1
        while p2_plain(hi, hi * s) > target:
            lo = hi
            hi *= 2
        while hi - lo > 1:
            mid = (lo + hi) // 2
            if p2_plain(mid, mid * s) > target:
                lo = mid
            else:
                hi = mid
        return hi

    for sdb in (6.0, 3.0, 0.0, -3.0, -6.0, -10.0, -15.0, -20.0):
        s = undb(sdb)
        k1 = smallest_k(s, 1e-2, 0.9)
        k2 = smallest_k(s, 1e-3, 0.99)
        nd = smallest_n_dec(s)
        print("  %6.1f   |        %8d        |        %8d        | %7d |  %5.2f     %5.2f"
              % (sdb, k1, k2, nd, k1 / nd, k2 / nd))
    print("Reading: at every per-tone ratio a block must hold roughly 0.3 (loose")
    print("test) to 0.65 (strict test) of the tones of a decodable word before its")
    print("presence or absence can be judged at these error rates, even when the")
    print("tone positions are already known.  Per-tone side information does not")
    print("exist at low per-tone ratios; side information exists only for blocks")
    print("that are a substantial fraction of a word.")
    print()


# --------------------------------------------------------------------------
# Part F.  An attenuated slot seen by an energy test for physical quiet.
# --------------------------------------------------------------------------

def part_f():
    print("=" * 78)
    print("PART F  [derived, illustrative]  A faded slot against an energy test for quiet")
    print("=" * 78)
    print("One slot = N tone positions summed.  The test calls the slot 'occupied'")
    print("when the sum exceeds a threshold set so that a truly quiet slot is called")
    print("occupied with probability 1e-3.  The transmission is sized so that an")
    print("unfaded slot is called occupied with probability 0.999.  Table: the")
    print("probability that a slot which DOES carry signal, attenuated by A dB over")
    print("the whole slot, is scored quiet; and that two such slots in a row are.")
    print("This idealises the scorer (known positions, no search over candidates).")
    for N in (320, 3200):
        T = threshold_for(N, 1e-3)
        g = gamma_for_pd(N, T, 0.999)
        print(" N = %d tones, unfaded per-tone ratio %.2f dB" % (N, db(g / N)))
        print("   fade_dB   P(scored quiet)   P(two in a row scored quiet)")
        for A in (0, 1, 2, 3, 4, 6, 8, 10, 13, 20):
            pq = 1.0 - pd_of(N, T, g * undb(-A))
            print("    %4d       %.4f            %.4f" % (A, pq, pq * pq))
    print("Reading: under this test a fade of only a few decibels beyond the")
    print("design point turns an occupied slot into one that scores quiet most of")
    print("the time; the test statistic of a deeply faded slot is the statistic of")
    print("an empty slot.")
    print()


# --------------------------------------------------------------------------
# Part G.  Block-wise loss of unknown position: plain, soft-limited, genie.
# --------------------------------------------------------------------------

def part_g(trials=20000, seed=7):
    print("=" * 78)
    print("PART G  [simulated: %d trials per point, seed %d]" % (trials, seed))
    print("        Blocks lost at unknown positions: three combining rules")
    print("=" * 78)
    print("A word is cut into nb equal blocks in time.  Exactly half of the blocks")
    print("are lost (which half is random and unknown to the receiver).  Each block")
    print("of a candidate word is summarised by one Gaussian statistic of unit")
    print("variance: mean mu if the candidate is the transmitted word and the block")
    print("survived, mean 0 otherwise (the many-weak-tones limit of a block sum).")
    print("Pairwise decision between the transmitted word and one unrelated word.")
    print("  plain   = add the block statistics;")
    print("  mixture = add ln(1/2 + 1/2 exp(mu z - mu^2/2)) per block: the likelihood")
    print("            when each block is independently lost with probability 1/2;")
    print("            needs mu and the loss probability, not the positions;")
    print("  genie   = add only the surviving blocks (positions known).")
    print("D0 = total deflection sqrt(nb)*mu at which the rule reaches pairwise")
    print("error 1e-2 with half the blocks lost.  Without any loss every rule needs")
    print("D = 3.29.  Cost = 10*log10(D0/3.29) dB of per-tone signal-to-noise ratio")
    print("(small-signal regime: the block statistic is a sum of B tone energies,")
    print(" its mean shift is B*s and its standard deviation sqrt(B), so the")
    print(" deflection sqrt(B)*s is proportional to the per-tone ratio s).")
    print("   nb   mu at genie D0 |  cost_dB plain   mixture   genie  |"
          "  theory plain 3.01, genie 1.51")
    rng = random.Random(seed)
    target = 1e-2
    d_ref = 3.2897  # sqrt(2) * Qinv(1e-2)
    for nb in (2, 4, 8, 16, 32, 64):
        half = nb // 2
        # pre-draw noise
        nc = [[rng.gauss(0, 1) for _ in range(nb)] for _ in range(trials)]
        nw = [[rng.gauss(0, 1) for _ in range(nb)] for _ in range(trials)]
        idx = list(range(nb))
        surv = []
        for _ in range(trials):
            rng.shuffle(idx)
            surv.append(tuple(sorted(idx[:half])))

        def err(rule, D):
            mu = D / math.sqrt(nb)
            e = 0
            c0 = -0.5 * mu * mu
            for t in range(trials):
                zc = nc[t]
                zw = nw[t]
                sv = surv[t]
                if rule == 0:
                    a = sum(zc) + mu * half
                    b = sum(zw)
                elif rule == 2:
                    a = sum(zc[i] for i in sv) + mu * half
                    b = sum(zw[i] for i in sv)
                else:
                    a = 0.0
                    b = 0.0
                    svs = set(sv)
                    for i in range(nb):
                        z = zc[i] + (mu if i in svs else 0.0)
                        a += math.log(0.5 + 0.5 * math.exp(mu * z + c0))
                        b += math.log(0.5 + 0.5 * math.exp(mu * zw[i] + c0))
                if b > a:
                    e += 1
            return e / trials

        costs = []
        for rule in (0, 1, 2):
            lo, hi = 2.0, 12.0
            for _ in range(11):
                mid = 0.5 * (lo + hi)
                if err(rule, mid) > target:
                    lo = mid
                else:
                    hi = mid
            costs.append(0.5 * (lo + hi))
        mu_g = costs[2] / math.sqrt(nb)
        print("  %4d      %5.2f       |    %5.2f        %5.2f     %5.2f  |"
              % (nb, mu_g, 10 * math.log10(costs[0] / d_ref),
                 10 * math.log10(costs[1] / d_ref),
                 10 * math.log10(costs[2] / d_ref)))
    print("Reading: the mixture rule, which is not told the positions, sits between")
    print("the plain sum and the genie.  It recovers the larger part of the gap")
    print("when a surviving block carries a deflection of about 2 or more (few,")
    print("strong blocks) and approaches the plain sum when each block is weak")
    print("(many blocks, deflection well under 1).  Statistical error of each cost")
    print("is roughly 0.05 dB.")
    print()


# --------------------------------------------------------------------------
# Part H.  Fraction of the tones that a decibel margin pays for.
# --------------------------------------------------------------------------

def part_h():
    print("=" * 78)
    print("PART H  [derived]  Lost fraction that a margin of m dB pays for")
    print("=" * 78)
    print("The per-tone ratio is m dB above what the pairwise target 1e-6 needs")
    print("with all N tones present.  Largest fraction p of the N tones that can")
    print("be lost (signal absent, noise unchanged) while still meeting the target,")
    print("provided the loss falls inside the N tones of ONE decision (one word)")
    print("and nothing else is impaired.")
    print("  unknown positions, plain sum: p = 1 - 10^(-m/10) exactly, any N;")
    print("  known positions: computed exactly for the N shown; the small-signal")
    print("  limit is p = 1 - 10^(-2m/10).")
    print(" margin_dB | unknown, any N | known N=32  N=320  N=3200  N=32000 | known,")
    print("           |                |                                   | limit")
    target = 1e-6
    base = {}
    for N in (32, 320, 3200, 32000):
        base[N] = gamma_required(N, target) / N
    for m in (1.0, 3.0, 6.0, 10.0, 13.0, 20.0):
        row = "   %5.1f   |     %7.4f    |" % (m, 1 - undb(-m))
        for N in (32, 320, 3200, 32000):
            s_avail = base[N] * undb(m)
            # smallest number of surviving tones n with gamma_required(n) <= n*s_avail
            lo, hi = 0, N
            while hi - lo > 1:
                mid = (lo + hi) // 2
                if gamma_required(mid, target) <= mid * s_avail:
                    hi = mid
                else:
                    lo = mid
            row += " %7.4f" % (1 - hi / N)
        row += "  | %7.4f" % (1 - undb(-2 * m))
        print(row)
    print("Reading: with plain summation a margin of m dB pays for the loss of")
    print("exactly the fraction of tones that removes m dB of the word's energy")
    print("(3 dB: half; 6 dB: three quarters; 10 dB: nine tenths).  Knowing which")
    print("tones were lost pays for more, and the more so the weaker each tone is.")
    print()


def main():
    print("review-noncoherent-mfsk-partial-loss-and-combining.py")
    print("THEORETICAL calculations for the literature review; assumptions in the")
    print("module docstring.  Python %s" % sys.version.split()[0])
    print()
    part_a()
    part_b()
    part_c()
    part_d()
    part_e()
    part_f()
    part_g()
    part_h()


if __name__ == "__main__":
    main()

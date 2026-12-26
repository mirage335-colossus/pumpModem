#!/usr/bin/env python3
"""Arithmetic for review-coding-theory-erasure-outage-and-margin.md.

THEORETICAL, idealised models only. Nothing here is the modem's receiver and
nothing was measured on the air. Standard library only; run with

    python3 -I review-coding-theory-erasure-outage-and-margin.py \
        > review-coding-theory-erasure-outage-and-margin.out.txt

Every table is [derived] from the model stated above it. Tables B and C are
an independent cross-check (closed-form series and union bound) of two tables
in ../../calc/word_energy_rule.out.txt, which used a semi-analytic method and
Monte Carlo with a random codebook and an admission threshold.

Model for Tables A to C ("orthogonal-word model"): 1,024 candidate words,
each read as the sum of the energies of N tone bins (equal weight, square
law, complex Gaussian noise of unit variance per bin, phases unknown), the
bins of different candidates disjoint. The pairwise error between the true
word (total signal energy over noise density = lam) and one wrong word is the
classical expression for square-law combining of N binary orthogonal looks
in white noise without fading,

    P2(N, lam) = exp(-lam/2) / 2^(2N-1) * sum_{n=0}^{N-1} c_n (lam/2)^n,
    c_n = (1/n!) * sum_{k=0}^{N-1-n} C(2N-1, k),

(recalled from Proakis, Digital Communications, multichannel square-law
detection; not re-read in this pass, so Table A checks it by Monte Carlo).
Word failure is bounded by the union bound 1023 * P2.
"""

import math
import random

TARGET_WORD = 1.0e-3
COMPETITORS = 1023
TARGET_PAIR = TARGET_WORD / COMPETITORS


def db(x):
    return 10.0 * math.log10(x)


def undb(x):
    return 10.0 ** (x / 10.0)


# ---------------------------------------------------------------------------
# Closed-form pairwise error of N-fold square-law combining
# ---------------------------------------------------------------------------

_LOGS = {}


def _log_cum_binom(n_looks):
    """log of S[j] = sum_{k=0}^{j} C(2N-1, k) for j = 0 .. N-1 (exact integers)."""
    if n_looks in _LOGS:
        return _LOGS[n_looks]
    top = 2 * n_looks - 1
    out = []
    c = 1
    tot = 0
    for k in range(n_looks):
        tot += c
        out.append(math.log(tot))
        c = c * (top - k) // (k + 1)
    _LOGS[n_looks] = out
    return out


def log_p2(n_looks, lam):
    """Natural log of the pairwise error; lam = total signal energy / N0."""
    logs = _log_cum_binom(n_looks)
    half = lam / 2.0
    base = -half - (2 * n_looks - 1) * math.log(2.0)
    if half <= 0.0:
        return base + logs[n_looks - 1]
    lh = math.log(half)
    terms = [logs[n_looks - 1 - n] - math.lgamma(n + 1) + n * lh
             for n in range(n_looks)]
    mx = max(terms)
    return base + mx + math.log(sum(math.exp(t - mx) for t in terms))


def required_lambda(n_looks, target_pair):
    """Smallest total lam with P2 <= target_pair (bisection)."""
    lt = math.log(target_pair)
    lo, hi = 0.0, 8.0
    while log_p2(n_looks, hi) > lt:
        hi *= 2.0
    for _ in range(70):
        mid = 0.5 * (lo + hi)
        if log_p2(n_looks, mid) > lt:
            lo = mid
        else:
            hi = mid
    return hi


# ---------------------------------------------------------------------------
# Table A: Monte Carlo check of the closed form and of pattern independence
# ---------------------------------------------------------------------------

def table_a():
    print("Table A. Monte Carlo check of the closed-form pairwise error and of its")
    print("independence from the loss pattern (binary decision, N = 8 looks, total")
    print("lam = 12, i.e. 10.79 dB; 300,000 trials per row; seed fixed).")
    n_looks = 8
    lam = 12.0
    trials = 300000
    rng = random.Random(20261226)
    patterns = [
        ("uniform: every look at lam/8", [lam / 8.0] * 8),
        ("half lost: 4 looks at lam/4, 4 at zero", [lam / 4.0] * 4 + [0.0] * 4),
        ("seven eighths lost: 1 look at lam", [lam] + [0.0] * 7),
        ("ramp 1:2:...:8", [lam * (i + 1) / 36.0 for i in range(8)]),
    ]
    exact = math.exp(log_p2(n_looks, lam))
    print("  closed form P2 = %.5f" % exact)
    s = math.sqrt(0.5)
    for name, snrs in patterns:
        amps = [math.sqrt(v) for v in snrs]
        err = 0
        for _ in range(trials):
            ua = 0.0
            for a in amps:
                x = a + rng.gauss(0.0, s)
                y = rng.gauss(0.0, s)
                ua += x * x + y * y
            ub = rng.gammavariate(n_looks, 1.0)
            if ub > ua:
                err += 1
        p = err / trials
        se2 = 2.0 * math.sqrt(p * (1.0 - p) / trials)
        print("  %-42s P2 = %.5f +- %.5f" % (name, p, se2))
    print("  (+- is two standard errors.)")
    print()


# ---------------------------------------------------------------------------
# Table B: required word energy by number of tones
# ---------------------------------------------------------------------------

N_LIST = [32, 64, 96, 320, 640, 1280, 3200]
CALC_T1 = {32: 18.84, 64: 19.83, 96: 20.46, 320: 22.52, 640: 23.81,
           1280: 25.15, 3200: 26.99}


def table_b():
    print("Table B. Total word energy over noise density needed for word failure 1e-3")
    print("(union bound over 1,023 wrong words, orthogonal-word model), by tones N.")
    print("calc = ../../calc/word_energy_rule.out.txt Table 1 (random codebook, admission")
    print("threshold). Eb/N0 = lam/10 bits. gap = Eb/N0 above ln 2 (-1.59 dB).")
    print("     N   lam here   lam calc  here-calc  per tone   Eb/N0   gap to -1.59 dB")
    req = {}
    for n in N_LIST:
        lam = required_lambda(n, TARGET_PAIR)
        req[n] = lam
        ebn0 = db(lam / 10.0)
        print("  %4d   %6.2f dB  %6.2f dB  %6.2f dB  %6.2f dB  %5.2f dB   %5.2f dB"
              % (n, db(lam), CALC_T1[n], db(lam) - CALC_T1[n], db(lam / n), ebn0,
                 ebn0 - db(math.log(2.0))))
    print("  (lam grows with N at fixed information: the noncoherent combining loss.")
    print("   From N = 64 to N = 1280: %.2f dB here, %.2f dB in calc Table 1."
          % (db(req[1280]) - db(req[64]), CALC_T1[1280] - CALC_T1[64]))
    print("   The steady difference of about 1 dB from calc is expected: calc also asks the")
    print("   true word to pass an admission threshold set for 1e-4 false admission and uses")
    print("   a random codebook whose words can share tone positions; this model has neither.")
    print("   The gap column uses this model's lam; with calc's lam it is about 1 dB larger.)")
    print()
    return req


# ---------------------------------------------------------------------------
# Table C: what a margin tolerates, by what the receiver knows
# ---------------------------------------------------------------------------

MARGINS = [1.0, 2.0, 3.0, 6.0, 10.0, 13.0, 20.0]


def min_survivors_known(n_looks, lam_req, m_lin):
    """Fewest surviving tones K such that a receiver that sums only the K
    surviving tones still meets the pairwise target, when every tone was sent
    with m_lin times the energy the no-loss requirement needs."""
    per_tone = m_lin * lam_req / n_looks
    lt = math.log(TARGET_PAIR)
    lo, hi = 0, n_looks  # lo fails (0 survivors), hi succeeds
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if log_p2(mid, mid * per_tone) <= lt:
            hi = mid
        else:
            lo = mid
    return hi


def table_c(req):
    print("Table C. Largest share of a word's tones that may be lost entirely (on/off loss),")
    print("for a margin of M dB above the no-loss requirement of Table B.")
    print("  unknown  = receiver sums all N tones (lost ones add noise only): 1 - 10^(-M/10),")
    print("             exact for every pattern with that retained energy (energy rule).")
    print("  known    = receiver sums only the surviving tones (computed, closed form).")
    print("  limit    = small-signal limit of 'known', 1 - 10^(-2M/10).")
    print("  coh.unk. = coherent receiver that treats the lost part as its mean amplitude")
    print("             (low-SNR mismatched bound, section H): 1 - 10^(-M/20).")
    print("   M dB   unknown  coh.unk.    limit |  known at N = 64      96     320    1280")
    for mdb in MARGINS:
        m = undb(mdb)
        row = []
        for n in (64, 96, 320, 1280):
            k = min_survivors_known(n, req[n], m)
            row.append(1.0 - k / n)
        print("  %5.1f   %6.1f%%  %6.1f%%  %6.1f%% |          %6.1f%% %6.1f%% %6.1f%% %6.1f%%"
              % (mdb, 100 * (1 - 1 / m), 100 * (1 - m ** -0.5), 100 * (1 - m ** -2.0),
                 100 * row[0], 100 * row[1], 100 * row[2], 100 * row[3]))
    print("  Caution: the model lets one surviving tone tell 1,024 words apart. A real tone")
    print("  with P positions carries at most log2(P) bits, so at least ceil(10 / log2 P)")
    print("  tones must survive whatever the energy (2 tones for P = 32); the 'known' entries")
    print("  at 13 and 20 dB for small N are at or near that floor and are not attainable.")
    print("  Cross-check with calc Table 4 (cost in dB of losing a share p, known):")
    for n, p, calc in ((64, 0.5, 2.02), (64, 0.9, 7.19), (320, 0.5, 1.79),
                       (1280, 0.5, 1.67), (1280, 0.9, 5.77)):
        k = int(round(n * (1.0 - p)))
        lam_k = required_lambda(k, TARGET_PAIR)  # total energy needed in k looks
        cost = db((lam_k / k) / (req[n] / n))    # per-tone energy ratio
        print("    N = %4d, p = %.2f: here %.2f dB, calc %.2f dB, unknown %.2f dB"
              % (n, p, cost, calc, db(1.0 / (1.0 - p))))
    print()


# ---------------------------------------------------------------------------
# Table D: keyed random placement over a whole message: worst word's share
# ---------------------------------------------------------------------------

def lg_comb(n, k):
    return math.lgamma(n + 1) - math.lgamma(k + 1) - math.lgamma(n - k + 1)


def hyper_cdf_upto(x, pop, good, draws):
    """P(X <= x), X = number of 'good' among 'draws' drawn without replacement."""
    lo = max(0, draws - (pop - good))
    if x < lo:
        return 0.0
    denom = lg_comb(pop, draws)
    tot = 0.0
    for i in range(lo, min(x, draws, good) + 1):
        tot += math.exp(lg_comb(good, i) + lg_comb(pop - good, draws - i) - denom)
    return tot


def table_d():
    print("Table D. A message of W words of N tones, every tone slot assigned to a word by")
    print("a uniformly random (keyed) permutation of all W*N slots. Any fixed set holding a")
    print("share 1-f of the slots is lost. The surviving tones of one word are then")
    print("hypergeometric. Entry: extra margin, in dB beyond 10 log10(1/f), needed so that")
    print("with probability 1 - 1e-3 over the key EVERY word keeps the energy the plain")
    print("energy rule asks for (union bound over the W words). 'inf' = some word may keep")
    print("no tone at all with probability above 1e-3. W = 1 needs no extra (not shown).")
    eps = 1.0e-3
    for f, label in ((0.5, "half lost (3.01 dB)"), (0.25, "three quarters lost (6.02 dB)"),
                     (0.1, "90 % lost (10 dB)"), (0.05, "95 % lost (13.01 dB)")):
        print("  %s" % label)
        print("      N     W = 2     W = 7    W = 16    W = 64   W = 130   one-sigma of a word")
        for n in (32, 64, 96, 320, 1280):
            cells = []
            for w in (2, 7, 16, 64, 130):
                pop = w * n
                good = int(round(f * pop))
                # largest x with P(X <= x) <= eps / w ; guaranteed survivors x + 1
                x = -1
                cdf = 0.0
                lo = max(0, n - (pop - good))
                denom = lg_comb(pop, n)
                i = lo
                while i <= n:
                    cdf += math.exp(lg_comb(good, i) + lg_comb(pop - good, n - i) - denom)
                    if cdf > eps / w:
                        break
                    x = i
                    i += 1
                keep = x + 1
                if keep <= 0:
                    cells.append("     inf")
                else:
                    cells.append("%5.2f dB" % db(f * n / keep))
            sigma = math.sqrt(n * f * (1 - f))  # binomial; finite-population factor near 1
            cells.append("   +-%4.1f %% of the mean" % (100 * sigma / (f * n)))
            print("   %4d  %s" % (n, "  ".join(cells)))
    print()


# ---------------------------------------------------------------------------
# Table E: outer code over whole words with hard word erasures
# ---------------------------------------------------------------------------

def table_e():
    print("Table E. Outer maximum-distance-separable code of rate r over whole words, each")
    print("word given an inner margin m_i, total energy budget m_tot = m_i / r above the bare")
    print("requirement of the information words; no interleaving; a word is lost when it")
    print("keeps less than 1/m_i of its energy (energy rule); the message is lost when more")
    print("than a share 1 - r of the words are lost.")
    print("  ideal      = 1 - 1/m_tot: loss covered if the same budget is spread evenly.")
    print("  aligned    = 1 - r: share of WHOLE words that may be lost (best case for the code).")
    print("  guaranteed = (1 - r)(1 - 1/m_i): share of the message energy that the least")
    print("               favourable pattern must remove to defeat it.")
    print("  uniform    = deepest attenuation of the whole message survived: 10 log10(m_i) dB.")
    print("  budget   split (inner dB + outer rate)    ideal  aligned  guaranteed  uniform")
    for tot_db in (3.0, 6.0, 10.0, 13.0, 20.0):
        mt = undb(tot_db)
        splits = [("all inner, no outer code", mt, 1.0),
                  ("outer rate 1/2", mt / 2.0, 0.5),
                  ("outer rate 1/4", mt / 4.0, 0.25),
                  ("best split m_i = sqrt(m_tot)", math.sqrt(mt), 1.0 / math.sqrt(mt)),
                  ("all outer, no inner margin", 1.0, 1.0 / mt)]
        for name, mi, r in splits:
            if mi < 1.0 - 1e-12:
                continue
            print("  %4.1f dB  %-30s (%5.2f dB, r = %.3f)  %5.1f%%  %5.1f%%   %5.1f%%   %5.2f dB"
                  % (tot_db, name, db(mi), r, 100 * (1 - 1 / mt), 100 * (1 - r),
                     100 * (1 - r) * (1 - 1 / mi), db(mi)))
    print()


# ---------------------------------------------------------------------------
# Table F: interleaver span, and the blockwise Singleton bound
# ---------------------------------------------------------------------------

def table_f():
    print("Table F1. Largest contiguous loss covered, as a share of a W-word message, when")
    print("words are spread evenly inside groups of G words and nothing joins the groups:")
    print("(G/W)(1 - 10^(-M/10)). Whole tone slots ignored. (G = W is whole-message spreading.)")
    print("     W     G    M = 3 dB    6 dB    10 dB    13 dB")
    for w, g in ((7, 7), (8, 4), (16, 4), (28, 7), (64, 4), (130, 7), (130, 1), (130, 130)):
        cells = ["%6.1f%%" % (100.0 * g / w * (1 - 1 / undb(mdb))) for mdb in (3, 6, 10, 13)]
        print("   %3d   %3d    %s" % (w, g, "  ".join(cells)))
    print()
    print("Table F2. Blockwise Singleton bound d <= 1 + floor(F (1 - r)): the largest number")
    print("of whole blocks, d - 1, that ANY code of normalised rate r spread over F blocks")
    print("can lose, whatever the decoder (r = information bits / bits the alphabet could carry).")
    print("     F    r = 1    3/4    1/2    1/4    1/8    1/20")
    for fblk in (2, 4, 7, 16, 64, 130):
        cells = []
        for r in (1.0, 0.75, 0.5, 0.25, 0.125, 0.05):
            cells.append("%5d" % int(math.floor(fblk * (1 - r) + 1e-9)))
        print("   %3d   %s" % (fblk, "  ".join(cells)))
    print()


# ---------------------------------------------------------------------------
# Table G: fountain overhead at small block size
# ---------------------------------------------------------------------------

def table_g():
    print("Table G. Random linear fountain code over GF(q), maximum-likelihood decoding,")
    print("delta symbols received beyond k: failure bounds q^-(delta+1) <= Pf < q^-delta/(q-1)")
    print("(Liva, Paolini and Chiani 2010, as quoted by Lazaro, Garrammone and Liva 2013).")
    print("A Reed-Solomon code of length <= q - 1 fails with probability 0 at delta = 0.")
    print("     q     delta   lower bound   upper bound")
    for q in (2, 16, 256, 1024):
        for d in (0, 1, 2, 3):
            print("  %5d     %d      %.3e     %.3e" % (q, d, q ** -(d + 1.0), q ** -float(d) / (q - 1)))
    print("  Reed-Solomon over GF(1024), length n <= 1023 words: lowest rate k/1023.")
    print("     k words   lowest rate   largest share of words that may be lost   as dB")
    for k in (1, 4, 16, 51, 64, 100, 130):
        r = k / 1023.0
        print("      %4d       %.4f                 %5.1f%%                      %5.2f dB"
              % (k, r, 100 * (1 - r), db(1 / r)))
    print()


# ---------------------------------------------------------------------------
# Table H: repetition (energy accumulation) against capacity; mismatched bound
# ---------------------------------------------------------------------------

def table_h():
    print("Table H1. Energy lost by repetition with maximal-ratio combining instead of an")
    print("ideal code, coherent Gaussian channel, receiver knows the gains: the factor")
    print("(2^r - 1) / (r ln 2) for a base rate of r bits per complex symbol (Tse and")
    print("Viswanath eq. 5.76 discussion; Erez, Trott and Wornell eq. 30).")
    print("    r bit/symbol   loss")
    for r in (2.0, 1.0, 0.5, 0.25, 0.1, 0.01):
        print("       %5.2f      %5.2f dB" % (r, db((2 ** r - 1) / (r * math.log(2)))))
    print()
    print("Table H2. Coherent receiver, on/off loss of a share 1-f of the symbols, per-symbol")
    print("SNR s. known = f log2(1+s) (receiver knows which). unknown = log2(1 + f^2 s /")
    print("(1 + f(1-f) s)): lower bound for a receiver that uses the mean gain f and treats")
    print("the rest as noise (worst-case-noise argument; cf. Lapidoth and Shamai 2002).")
    print("      s        f    known b/sym   unknown b/sym   ratio   (f at low SNR: ratio -> f)")
    for s_db in (-20.0, -10.0, 0.0, 10.0):
        s = undb(s_db)
        for f in (0.5, 0.25, 0.1):
            known = f * math.log2(1 + s)
            unk = math.log2(1 + f * f * s / (1 + f * (1 - f) * s))
            print("   %5.1f dB  %.2f    %.5f       %.5f      %.3f" % (s_db, f, known, unk, unk / known))
    print()
    print("Table H3. Coherent receiver that knows the gains, ideal (capacity-achieving) code")
    print("sized with margin M at per-symbol SNR s: rate log2(1 + s/m). Share of the symbols")
    print("that may be lost entirely: 1 - log2(1 + s/m) / log2(1 + s). The energy rule")
    print("1 - 1/m is its low-SNR limit; at high per-symbol SNR a decibel buys less.")
    print("      s      M = 3 dB    6 dB   10 dB   13 dB   (energy rule: 49.9% 74.9% 90.0% 95.0%)")
    for s_db in (-20.0, -10.0, 0.0, 10.0, 20.0):
        s = undb(s_db)
        cells = []
        for mdb in (3.0, 6.0, 10.0, 13.0):
            m = undb(mdb)
            cells.append("%5.1f%%" % (100 * (1 - math.log2(1 + s / m) / math.log2(1 + s))))
        print("   %5.1f dB    %s" % (s_db, "  ".join(cells)))
    print()


# ---------------------------------------------------------------------------
# Table I: bound on the information of one weak tone under unflagged loss
# ---------------------------------------------------------------------------

def bessel_i0(x):
    """Modified Bessel function of the first kind, order zero (power series)."""
    term = 1.0
    tot = 1.0
    q = x * x / 4.0
    k = 1
    while term > 1e-17 * tot:
        term *= q / (k * k)
        tot += term
        k += 1
    return tot


def table_i():
    print("Table I. One tone, P positions, noncoherent detection, tone SNR g (linear).")
    print("With probability 1-f the tone is lost and the receiver is not told (independent")
    print("from tone to tone). The mutual information is at most the chi-square divergence")
    print("of the received law from pure noise, f^2 (I0(2g) - 1) nats, for any decoder.")
    print("small = small-signal estimate (1 - 1/P) (f g)^2 / 2 nats, P = 32. Both fall as")
    print("f^2: an unflagged independent loss of weak tones cannot be worth less than the")
    print("energy rule charges for it, up to the constant between the two columns.")
    # numerical check of E0[Lambda^2] = I0(2g) by quadrature over z ~ Exp(1)
    g = 0.5
    steps = 200000
    zmax = 60.0
    h = zmax / steps
    acc = 0.0
    for i in range(steps):
        z = (i + 0.5) * h
        lam = math.exp(-g) * bessel_i0(2.0 * math.sqrt(g * z))
        acc += math.exp(-z) * lam * lam * h
    print("  check at g = 0.5: quadrature E0[L^2] = %.6f, I0(2g) = %.6f" % (acc, bessel_i0(2 * g)))
    print("     g        f    bound nats    small nats   bound with f=1   ratio to f=1")
    for g_db in (-10.0, -5.0, 0.0, 5.0):
        g = undb(g_db)
        full = bessel_i0(2 * g) - 1.0
        for f in (1.0, 0.5, 0.1):
            bound = f * f * full
            small = (1 - 1 / 32.0) * (f * g) ** 2 / 2.0
            print("  %5.1f dB  %.2f   %.5e   %.5e    %.5e     %.3f"
                  % (g_db, f, bound, small, full, bound / full))
    print("  (The bound exceeds log(32) = 3.47 nats at 5 dB and is then vacuous: strong tones.)")
    print()


def main():
    print("THEORETICAL ARITHMETIC for review-coding-theory-erasure-outage-and-margin.md")
    print("Idealised models; not the modem's receiver; nothing measured. All figures [derived].")
    print()
    table_a()
    req = table_b()
    table_c(req)
    table_d()
    table_e()
    table_f()
    table_g()
    table_h()
    table_i()


if __name__ == "__main__":
    main()

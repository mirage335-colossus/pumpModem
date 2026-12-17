#!/usr/bin/env python3
"""40-morse_decoding_theory.py -- THEORETICAL calculations supporting
research_notes/40-machine-decoding-literature.md.  Python standard library only.

All results are theoretical/modelled, not measurements.  Assumptions are stated
per section and repeated in the output file 40-morse_decoding_theory.out.txt.

Sections
  1. Shannon (1948) telegraph capacity for the dot/dash/letter-space/word-space
     constraint model (reproduces his ~0.539 bit per unit time).
  2. Duration and information rate of uniformly random letters / alphanumerics
     (the test source used by Bell 1975/1977 and many later tests).
  3. Segmentation ambiguity: number of ways a gapless element string from random
     5-character groups can be parsed into valid characters (why letter-space
     detection errors are not locally recoverable).
  4. Local fixed-threshold classification errors under i.i.d. Gaussian timing
     jitter proportional to the nominal duration (a crude "sloppy fist" model),
     expressed as per-character error probability for random letters; compared
     with Bell's (1977) GOOD/FAIR/POOR keying definitions.
  5. SNR reference-bandwidth conversions used to compare published results.

Run: python3 -I 40-morse_decoding_theory.py > 40-morse_decoding_theory.out.txt
"""
import math
import random

# International Morse for A-Z and 0-9 (ITU-R M.1677-1 element patterns).
MORSE = {
    'A': '.-', 'B': '-...', 'C': '-.-.', 'D': '-..', 'E': '.', 'F': '..-.',
    'G': '--.', 'H': '....', 'I': '..', 'J': '.---', 'K': '-.-', 'L': '.-..',
    'M': '--', 'N': '-.', 'O': '---', 'P': '.--.', 'Q': '--.-', 'R': '.-.',
    'S': '...', 'T': '-', 'U': '..-', 'V': '...-', 'W': '.--', 'X': '-..-',
    'Y': '-.--', 'Z': '--..',
    '0': '-----', '1': '.----', '2': '..---', '3': '...--', '4': '....-',
    '5': '.....', '6': '-....', '7': '--...', '8': '---..', '9': '----.',
}
LETTERS = [c for c in MORSE if c.isalpha()]
ALNUM = list(MORSE)


def section1():
    print("== 1. Shannon telegraph capacity (theoretical) ==")
    print("Model (Shannon 1948, Part I sec. 1): dot = 1 unit on + 1 off (2 units);")
    print("dash = 3 on + 1 off (4); letter space = 3 off (3); word space = 6 off (6);")
    print("a space may not follow a space.  Capacity C = log2(W0), W0 the largest")
    print("real root of W^-2 + W^-4 + W^-5 + W^-7 + W^-8 + W^-10 = 1.")
    f = lambda w: sum(w ** -k for k in (2, 4, 5, 7, 8, 10)) - 1.0
    lo, hi = 1.0001, 3.0
    for _ in range(200):
        mid = 0.5 * (lo + hi)
        if f(mid) > 0:
            lo = mid
        else:
            hi = mid
    w0 = 0.5 * (lo + hi)
    print(f"W0 = {w0:.6f};  C = {math.log2(w0):.4f} bit per unit time")
    print()
    return math.log2(w0)


def char_units(code):
    """On-time + intra-character gaps, in units (dot=1, dash=3, gap=1)."""
    on = sum(1 if e == '.' else 3 for e in code)
    return on + (len(code) - 1)


def section2(cap):
    print("== 2. Duration and information rate of random characters (theoretical) ==")
    print("Assumptions: PARIS standard (1 unit = 1.2/WPM s); letter space 3 units")
    print("charged once per character; word spaces ignored; characters equiprobable.")
    for name, alpha in (("A-Z", LETTERS), ("A-Z,0-9", ALNUM)):
        mean_units = sum(char_units(MORSE[c]) + 3 for c in alpha) / len(alpha)
        mean_elems = sum(len(MORSE[c]) for c in alpha) / len(alpha)
        bits = math.log2(len(alpha))
        rate = bits / mean_units
        print(f"{name:8s}: mean elements/char = {mean_elems:.3f}; mean duration incl. "
              f"letter space = {mean_units:.3f} units; H = {bits:.3f} bit/char; "
              f"rate = {rate:.4f} bit/unit = {100*rate/cap:.1f}% of Shannon C")
    for wpm in (5, 12, 20, 25, 30, 40):
        print(f"  {wpm:2d} WPM: unit (dot) = {1200.0/wpm:6.1f} ms")
    print()


def count_parses(s, codes):
    """Number of ways to split element string s into a sequence of valid codes."""
    n = len(s)
    ways = [0] * (n + 1)
    ways[0] = 1
    maxlen = max(len(c) for c in codes)
    cset = set(codes)
    for i in range(1, n + 1):
        for k in range(1, min(maxlen, i) + 1):
            if s[i - k:i] in cset:
                ways[i] += ways[i - k]
    return ways[n]


def section3():
    print("== 3. Segmentation ambiguity without letter spaces (theoretical, Monte Carlo) ==")
    print("Assumption: 5-character groups, characters i.i.d. uniform; element string")
    print("concatenated with all letter spaces removed; count parses into valid codes.")
    rng = random.Random(20261217)
    for name, alpha in (("A-Z", LETTERS), ("A-Z,0-9", ALNUM)):
        codes = [MORSE[c] for c in alpha]
        n = 20000
        logs = []
        for _ in range(n):
            s = ''.join(MORSE[rng.choice(alpha)] for _ in range(5))
            logs.append(math.log2(count_parses(s, codes)))
        logs.sort()
        mean = sum(logs) / n
        med = logs[n // 2]
        print(f"{name:8s}: mean log2(#parses) = {mean:.2f} bits per 5-char group "
              f"(median {med:.2f}; i.e. median ~{2**med:.0f} parses); "
              f"={mean/5:.2f} bit/char of boundary uncertainty vs log2|alphabet| = "
              f"{math.log2(len(alpha)):.2f}")
    print()


def phi(x):
    return 0.5 * math.erfc(-x / math.sqrt(2.0))


def p_err_pair(m1, m2, thr, r):
    """Gaussian durations N(m, (r*m)^2); return P(short>thr), P(long<thr)."""
    p_short = 1.0 - phi((thr - m1) / (r * m1))
    p_long = phi((thr - m2) / (r * m2))
    return p_short, p_long


def opt_threshold(m1, m2, r):
    """Threshold minimising P(short>t)+P(long<t) (equal priors)."""
    lo, hi = m1, m2
    best = None
    for i in range(1, 2000):
        t = lo + (hi - lo) * i / 2000.0
        a, b = p_err_pair(m1, m2, t, r)
        if best is None or a + b < best[0]:
            best = (a + b, t)
    return best[1]


def char_error(code, pd, pD, pg, pL):
    """P(at least one misclassified mark or gap within a character, or its
    trailing letter space misread as an element space).  pd: dot->dash,
    pD: dash->dot, pg: element gap->letter gap, pL: letter gap->element gap."""
    ok = 1.0
    for e in code:
        ok *= (1 - pd) if e == '.' else (1 - pD)
    ok *= (1 - pg) ** (len(code) - 1)
    ok *= (1 - pL)
    return 1 - ok


def section4():
    print("== 4. Local threshold errors under proportional Gaussian jitter (theoretical) ==")
    print("Assumptions: known speed, no noise, no drift; each mark/gap duration i.i.d.")
    print("Gaussian with sd = r * nominal (dot 1, dash 3, element gap 1, letter gap 3);")
    print("word spaces ignored; characters uniform over A-Z; a character is wrong if")
    print("any mark/gap inside it or its trailing letter gap crosses the threshold.")
    print("Real fists show systematic, operator-specific biases (e.g. bug dash/dot")
    print("ratios, compressed gaps) that this i.i.d. model does not represent.")
    print(" r    | thr=2: P(dot>2)  P(dash<2) | char err (thr 2) | opt thr | char err (opt thr)")
    rows = []
    for r in (0.05, 0.10, 0.15, 0.20, 0.25, 0.30, 0.35):
        pd, pD = p_err_pair(1.0, 3.0, 2.0, r)
        e2 = sum(char_error(MORSE[c], pd, pD, pd, pD) for c in LETTERS) / len(LETTERS)
        t = opt_threshold(1.0, 3.0, r)
        qd, qD = p_err_pair(1.0, 3.0, t, r)
        eo = sum(char_error(MORSE[c], qd, qD, qd, qD) for c in LETTERS) / len(LETTERS)
        rows.append((r, e2, eo))
        print(f" {r:.2f} | {pd:9.2e} {pD:9.2e}     | {100*e2:7.2f} %        | {t:5.3f}   | {100*eo:7.2f} %")
    print("Bell (1977) keying classes (sending letter error rate E_s): GOOD 1%, FAIR 10%,")
    print("POOR 25%.  Under this model those correspond roughly to the r values where the")
    print("char-error columns cross 1%, 10% and 25%.")
    print()


def section5():
    print("== 5. SNR reference-bandwidth conversions (theoretical) ==")
    print("SNR_B2 = SNR_B1 + 10*log10(B1/B2) for white noise.  Energy per dot over N0:")
    print("Edot/N0 [dB] = SNR_B [dB] + 10*log10(B * Tdot), carrier-on power, PARIS timing.")
    for b1, b2 in ((2000, 100), (2500, 100), (3000, 100), (2500, 2000), (3000, 2500), (500, 100)):
        print(f"  {b1} Hz -> {b2} Hz: add {10*math.log10(b1/b2):+.2f} dB")
    print("  Edot/N0 for SNR = 0 dB in 2500 Hz:")
    for wpm in (12, 20, 25, 30, 40):
        tdot = 1.2 / wpm
        print(f"    {wpm:2d} WPM (Tdot {1000*tdot:5.1f} ms): {10*math.log10(2500*tdot):+.2f} dB")
    print("Note: published SNRs often do not state whether power is carrier-on (peak)")
    print("or averaged over the keying duty cycle (a ~2.7-3.6 dB ambiguity).  Duty cycle")
    print("is 22/50 = 44% for PARIS incl. word space, and ~54% for random A-Z letters")
    print("with letter spaces but no word spaces (computed from section 2 tables).")
    print()


if __name__ == '__main__':
    c = section1()
    section2(c)
    section3()
    section4()
    section5()

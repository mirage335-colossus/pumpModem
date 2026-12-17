#!/usr/bin/env python3
"""THEORETICAL comparison of a simple psychoacoustic model of aural CW element
detection with ideal (matched-filter) detection of the same elements.

Research note 20 (human reception and cognition). Everything printed here is
THEORETICAL / MODELLED, not a measurement of human Morse copy.

Purpose:
  * Put the scattered "the ear copies CW at X dB in Y Hz" claims on one scale
    (SNR in 2500 Hz and 500 Hz, C/N0 in dB-Hz, per-element E/N0).
  * Show how far an ear-like detector (critical-ratio bandwidth plus a finite
    temporal-integration window) is from an ideal noncoherent matched filter
    for single Morse elements at common speeds.

Model assumptions (all stated; change the constants to test sensitivity):
  A1  Auditory filter ERB(f) = 24.7 * (4.37 f/1000 + 1) Hz
      (Glasberg & Moore 1990, Hear. Res. 47:103-138, doi:10.1016/0378-5955(90)90170-T).
  A2  Critical ratio (tone power / noise spectral density at masked threshold
      of a long steady tone) taken as ERB/2.5, following the ASA terminology
      note that critical-ratio bandwidths are about 2.5x smaller than direct
      critical-band estimates. This is an approximation; measured critical
      ratios vary by a few dB between studies, listeners and procedures.
  A3  Threshold criterion of the critical ratio is treated as roughly the
      usual adaptive-psychophysics "threshold" (about 71-79 % correct 2AFC).
  A4  Temporal integration: for a tone pulse shorter than tau the threshold
      power rises by 10*log10(tau/T) (ideal energy integration up to tau);
      tau is a free parameter (100, 200, 300 ms are shown). Real integration
      is imperfect and frequency dependent.
  A5  Morse timing: PARIS standard, dot T = 1.2/WPM s, dash = 3T.
  A6  Ideal detector: tone of known frequency, unknown phase (noncoherent),
      matched to the element duration, in AWGN; single-element decisions
      without context. Coherent (known phase) values are shown for reference.
  A7  SNR in bandwidth B = (key-down tone power) / (N0 * B); C/N0 in dB-Hz.

Limits:
  * Element detection is not character copy: copy also needs duration
    discrimination, gap detection, segmentation and language context.
  * Humans and machines can both exploit context; this script does not model
    sequence or language gains.
  * Fading, impulsive noise, QRM and frequency drift are not modelled.

Usage:  python3 -I 20-aural_cw_threshold_theory.py
Only the Python standard library is used.
"""
import math

REF_BANDWIDTHS = (2500.0, 500.0)


def erb_hz(f):
    return 24.7 * (4.37 * f / 1000.0 + 1.0)


def critical_ratio_db(f, factor=2.5):
    return 10 * math.log10(erb_hz(f) / factor)


def i0e(x):
    """exp(-x) * I0(x) for x >= 0 (series for small x, asymptotic for large)."""
    if x < 30.0:
        s, term, k = 1.0, 1.0, 0
        q = (x / 2.0) ** 2
        while True:
            k += 1
            term *= q / (k * k)
            s += term
            if term < 1e-17 * s:
                break
        return s * math.exp(-x)
    inv = 1.0 / x
    return (1.0 / math.sqrt(2 * math.pi * x)) * (
        1 + inv / 8 + 9 * inv ** 2 / 128 + 225 * inv ** 3 / 3072 + 11025 * inv ** 4 / 98304)


def rice_tail(a, t, n=4000):
    """P(R > t) for a Rice envelope with noise sigma = 1 per quadrature (Marcum Q1)."""
    hi = max(t, a) + 12.0
    if t >= hi:
        return 0.0
    h = (hi - t) / n

    def pdf(r):
        return r * math.exp(-0.5 * (r - a) ** 2) * i0e(a * r)
    s = pdf(t) + pdf(hi)
    for k in range(1, n):
        s += (4 if k % 2 else 2) * pdf(t + k * h)
    return s * h / 3.0


def noncoherent_ook_pe(en0):
    """Minimum symmetric error of a single on/off element decision, equal priors.
    en0 = key-down element energy / N0 (linear)."""
    a = math.sqrt(2.0 * en0)
    lo, hi = 0.0, a + 6.0
    # golden-section search on threshold t
    g = (math.sqrt(5) - 1) / 2

    def pe(t):
        return 0.5 * (math.exp(-0.5 * t * t) + (1.0 - rice_tail(a, t)))
    x1, x2 = hi - g * (hi - lo), lo + g * (hi - lo)
    f1, f2 = pe(x1), pe(x2)
    for _ in range(60):
        if f1 < f2:
            hi, x2, f2 = x2, x1, f1
            x1 = hi - g * (hi - lo)
            f1 = pe(x1)
        else:
            lo, x1, f1 = x1, x2, f2
            x2 = lo + g * (hi - lo)
            f2 = pe(x2)
    return min(f1, f2)


def coherent_ook_pe(en0):
    return 0.5 * math.erfc(math.sqrt(en0 / 2.0) / math.sqrt(2.0))


def solve_en0(pe_fn, target):
    lo, hi = 1e-3, 1e4
    for _ in range(80):
        mid = math.sqrt(lo * hi)
        if pe_fn(mid) > target:
            lo = mid
        else:
            hi = mid
    return math.sqrt(lo * hi)


def db(x):
    return 10 * math.log10(x)


def main():
    print("THEORETICAL aural-vs-ideal CW element detection (see docstring assumptions)")
    print("=" * 78)
    print("\n1. Auditory bandwidth figures at common CW pitches (model A1-A2)")
    print("   pitch   ERB      CR-bandwidth  critical ratio  long-tone threshold SNR in")
    print("   (Hz)    (Hz)     (Hz)          (dB re 1 Hz)    2500 Hz      500 Hz")
    for f in (250, 400, 500, 600, 700, 800, 1000):
        cr = critical_ratio_db(f)
        print("   %4d   %6.1f   %6.1f        %5.1f          %6.1f dB    %6.1f dB" % (
            f, erb_hz(f), erb_hz(f) / 2.5, cr, cr - db(2500), cr - db(500)))
    print("   (A 'long-tone threshold' is mere audibility of a steady carrier, not copy.)")

    print("\n2. Ideal single-element decisions (no context), key-down E/N0 required")
    targets = (0.1, 0.01, 0.001)
    ideal_nc = {p: solve_en0(noncoherent_ook_pe, p) for p in targets}
    ideal_c = {p: solve_en0(coherent_ook_pe, p) for p in targets}
    for p in targets:
        print("   element error %-6g noncoherent E/N0 = %5.1f dB ; coherent = %5.1f dB" % (
            p, db(ideal_nc[p]), db(ideal_c[p])))
    # 2AFC detection reference (noncoherent ideal): Pc = 1 - 0.5 exp(-E/(2N0))
    for pc in (0.707, 0.794):
        en0 = -2.0 * math.log(2.0 * (1.0 - pc))
        print("   ideal noncoherent 2AFC detection at %.1f%% correct: E/N0 = %5.1f dB" % (
            100 * pc, db(en0)))

    print("\n3. Per-speed comparison at 600 Hz pitch (CR = %.1f dB re 1 Hz)" % critical_ratio_db(600))
    print("   Ear-model threshold P/N0 = CR + 10log10(max(1, tau/T)); ideal = E/N0(Pe)/T.")
    print("   Values are key-down SNR in 2500 Hz (dB); C/N0 = SNR2500 + 34.0 dB-Hz.")
    hdr = "   WPM  dot(ms) | ear-model audibility of one dot   | ideal noncoherent dot decision"
    print(hdr)
    print("                | tau=100ms  tau=200ms  tau=300ms     | Pe=1e-1  Pe=1e-2  Pe=1e-3")
    cr = 10 ** (critical_ratio_db(600) / 10)
    for wpm in (5, 10, 15, 20, 25, 30, 40, 50):
        T = 1.2 / wpm
        ear = []
        for tau in (0.1, 0.2, 0.3):
            pn0 = cr * max(1.0, tau / T)
            ear.append(db(pn0 / 2500.0))
        ideal = [db(ideal_nc[p] / T / 2500.0) for p in targets]
        print("   %3d  %6.0f  |  %6.1f     %6.1f     %6.1f        | %6.1f   %6.1f   %6.1f" % (
            wpm, T * 1000, ear[0], ear[1], ear[2], ideal[0], ideal[1], ideal[2]))

    print("\n4. Implied ear-model 'inefficiency' for a single dot at 600 Hz, tau = 200 ms")
    print("   (ear-model audibility threshold minus ideal noncoherent 2AFC 79.4 %)")
    en0_ideal = -2.0 * math.log(2.0 * (1.0 - 0.794))
    for wpm in (10, 20, 30, 40):
        T = 1.2 / wpm
        ear_en0 = cr * max(1.0, 0.2 / T) * T
        print("   %2d WPM: ear-model E/N0 at threshold %5.1f dB vs ideal %4.1f dB -> %4.1f dB" % (
            wpm, db(ear_en0), db(en0_ideal), db(ear_en0) - db(en0_ideal)))

    print("\n5. Published operating figures re-expressed (conversions only; see note 20)")
    rows = [
        ("ITU-R F.339-8 A1A 8 Bd aural, stable, RF value", 31.0, None),
        ("ITU-R F.339-8 A1A 8 Bd aural, fading (log-normal)", 38.0, None),
        ("Siwiak & Pontius 2013 model: 9.2 dB in 100 Hz", 9.2 + 20.0, None),
        ("Pierpont claim: 0 dB in a 50 Hz 'ear focus'", db(50.0), None),
    ]
    for name, cn0, _ in rows:
        print("   %-52s C/N0 %5.1f dB-Hz = %6.1f dB/2500 Hz = %6.1f dB/500 Hz" % (
            name, cn0, cn0 - db(2500), cn0 - db(500)))
    print("   Note: ITU-R F.339 RF values are PEP-to-noise-density; audio SNR given there")
    print("   is -4 dB in the 1500 Hz post-detection band (noise folding explains ~3 dB).")


if __name__ == "__main__":
    main()

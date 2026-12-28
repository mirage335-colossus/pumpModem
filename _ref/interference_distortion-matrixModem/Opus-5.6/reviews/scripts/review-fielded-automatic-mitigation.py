#!/usr/bin/env python3
"""Reference arithmetic for review-fielded-automatic-mitigation.md.

Theoretical values, not modem measurements. Run: python3 -I <this file>
Assumptions are printed with each table. Standard library only.
"""
import math
import random

DB = lambda x: 10.0 * math.log10(x)


def sk_mean(duty, snr):
    """Large-M expectation of the spectral kurtosis estimator for a coherent
    tone present for `duty` of the accumulation (Nita 2016, eq. 35)."""
    return 1.0 + (1.0 - 2.0 * duty) * duty * snr ** 2 / (1.0 + duty * snr) ** 2


def sk_estimate(powers):
    m = len(powers)
    s1 = sum(powers)
    s2 = sum(p * p for p in powers)
    return (m + 1) / (m - 1) * (m * s2 / s1 ** 2 - 1.0)


def table_sk():
    print("1. Spectral kurtosis of a coherent tone in one bin, large M")
    print("   SNR is tone power over noise power in that bin while the tone is on.")
    print("   M3 = accumulations needed for a 3-sigma departure, 3*2/sqrt(M) = |SK-1|")
    print("   (null standard deviation 2/sqrt(M); disjoint, Gaussian-noise looks).")
    cases = [("steady line, duty 1", 1.0), ("half duty", 0.5),
             ("line sliding, 1/8 of block", 1 / 8),
             ("wanted hop, 1/32", 1 / 32), ("wanted hop, 1/64", 1 / 64)]
    print("   %-28s %8s %9s %12s" % ("case", "SNR dB", "SK mean", "M3"))
    for name, duty in cases:
        for snr_db in (-6, 0, 10, 20):
            v = sk_mean(duty, 10 ** (snr_db / 10))
            dev = abs(v - 1.0)
            m3 = "never" if dev < 1e-12 else "%d" % math.ceil((6.0 / dev) ** 2)
            print("   %-28s %8d %9.4f %12s" % (name, snr_db, v, m3))
    rng = random.Random(20261227)
    print("   Monte Carlo check, M = 20000, SNR 10 dB (seed 20261227):")
    for duty in (1.0, 0.5, 1 / 32):
        amp = math.sqrt(2 * 10.0)
        p = []
        for i in range(20000):
            a = amp if i < duty * 20000 else 0.0
            p.append((rng.gauss(a, 1) ** 2 + rng.gauss(0, 1) ** 2) / 2)
        print("     duty %.5f  simulated %.4f  formula %.4f"
              % (duty, sk_estimate(p), sk_mean(duty, 10.0)))


def table_quantile():
    print("\n2. Upward bias of a quantile noise estimate, exponential look powers")
    print("   A fraction q of the reference cells holds interference stronger than")
    print("   every clean cell. Estimate = quantile Q, scaled for clean noise.")
    print("   q      " + "".join("%10s" % ("Q=%.2f" % x) for x in (0.10, 0.30, 0.40, 0.50)))
    for q in (0.0, 0.05, 0.1, 0.2, 0.3, 0.4, 0.45, 0.5, 0.6):
        row = []
        for quant in (0.10, 0.30, 0.40, 0.50):
            inner = quant / (1.0 - q)
            if inner >= 1.0:
                row.append("   captured")
            else:
                row.append("%8.2f dB" % DB(math.log(1 - inner) / math.log(1 - quant)))
        print("   %-6.2f" % q + "".join(row))
    print("   and a plain mean with interference 20 dB above noise in those cells:")
    print("   " + "  ".join("q=%.2f: %.1f dB" % (q, DB(1 + q * 100))
                             for q in (0.05, 0.1, 0.2, 0.3)))


def table_self():
    print("\n3. Self-suppression of the wanted tone by a running-mean power reference")
    print("   Loss = 10log10(1 + occ*snr), occ = tone length / reference length,")
    print("   tone wholly inside the reference. A mean-power reference is assumed.")
    print("   %-34s %8s" % ("tone / reference", "occ") + "".join("%9s" % ("%d dB" % s) for s in (-6, 0, 10, 20)))
    for tone, ref in ((0.016, 1.94), (0.32, 1.94), (1.28, 1.94), (1.28, 60.0),
                      (30.0, 60.0), (60.0, 60.0)):
        occ = min(1.0, tone / ref)
        print("   %-34s %8.4f" % ("%.3f s in %.2f s" % (tone, ref), occ)
              + "".join("%9.2f" % DB(1 + occ * 10 ** (s / 10)) for s in (-6, 0, 10, 20)))


def table_blank():
    print("\n4. Cost of deleting a fraction f of the data at random, noise removed too")
    print("   within look  = 10log10(1/(1-f)): samples zeroed inside each look")
    print("   whole looks  = 5log10(1/(1-f)): looks dropped, noncoherent weak-signal sum")
    for f in (0.005, 0.01, 0.02, 0.05, 0.10, 0.15, 0.20, 0.40, 0.47):
        print("   f=%5.3f  within look %5.2f dB   whole looks %5.2f dB"
              % (f, -DB(1 - f), -DB(1 - f) / 2))


def table_notch():
    print("\n5. Fraction of a hopped tone grid lost to excised positions (uniform hopping)")
    for grid in (32, 64):
        for n in (1, 2, 3, 6):
            f = n / grid
            print("   %d of %d positions: %.1f %% of tones, about %.2f dB if erased (5log10)"
                  % (n, grid, 100 * f, -DB(1 - f) / 2))


def table_gain():
    print("\n6. Gain lost when each look is scaled to unit total power")
    print("   Line of strength L dB above the noise of ONE bin, B bins in the passband.")
    for bins in (64, 128):
        print("   B=%d: " % bins + "  ".join(
            "L=%d dB: %.2f dB" % (l, DB(1 + 10 ** (l / 10) / bins)) for l in (10, 20, 25, 30, 40)))


def table_psd():
    print("\n7. Threshold inflation from an uncorrected scale error (Gaussian statistic)")
    print("   False-alarm factor at a fixed cutoff z when the true sigma is 1+e.")
    tail = lambda z: 0.5 * math.erfc(z / math.sqrt(2))
    for z in (5.0, 6.0, 7.0):
        print("   z=%.0f: " % z + "  ".join(
            "e=%d %%: x%.1f" % (round(100 * e), tail(z / (1 + e)) / tail(z)) for e in (0.02, 0.05, 0.10)))


if __name__ == "__main__":
    print(__doc__.strip() + "\n")
    for t in (table_sk, table_quantile, table_self, table_blank, table_notch,
              table_gain, table_psd):
        t()

#!/usr/bin/env python3
"""Arithmetic for review-fielded-systems-interleaving-and-interruption-practice.md.

Theoretical and derived reference values only.  Standard library only; run with
    python3 -I review-fielded-systems-interleaving-and-interruption-practice.py

Every input below is a figure quoted in the review from a source that the
review names (standard, documentation, or paper).  Nothing here is a
measurement made by this project and nothing here runs or models the modem.

Sections
  A  Fraction of a transmission that may be lost for a given energy margin,
     for a signal detected by accumulated energy alone (repetition or
     correlation over a known set of sequences).
  B  Upper bound on the erasable fraction of a block code, (n - k) / n.
  C  JT65: the documented "10 to 15 s" against the Reed-Solomon bound.
  D  DVB-SH: interleaver memory per stored bit; land-mobile-satellite state
     durations of the simulation model at 3 and 50 km/h against the span.
  E  MIL-STD-188-110B interleaver spans from the matrix dimensions and frames.
  F  MIL-STD-188-141B automatic link establishment word timing.
  G  Repetition systems: Cospas-Sarsat, Globalstar simplex, SITOR-B, FLEX,
     POCSAG, MSK144, LR-FHSS, WWVB, Olivia, MT63, THOR/MFSK16, satellite radio.
  H  Convolutional interleaver memory and delay (formula and examples).
"""

import math


def hdr(title):
    print()
    print("=" * 78)
    print(title)
    print("=" * 78)


# ---------------------------------------------------------------------------
hdr("A  Energy margin against lost fraction, energy-accumulating detection")
print("Assumption: the receiver decides from the total energy collected over the")
print("whole transmission (pure repetition, or correlation against a known set of")
print("sequences) and the noise is stationary.  The lost part delivers no signal")
print("energy; whether its noise is excluded (known loss) or included (unknown")
print("loss) changes the detector's efficiency but not this energy account.")
print("Losing a fraction f of the transmission removes 10*log10(1/(1-f)) dB of")
print("signal energy, so a margin of M dB covers f = 1 - 10^(-M/10).  This is an")
print("identity about energy, not a property of any fielded system; a coded")
print("system with rate R can never lose more than 1 - R of its symbols whatever")
print("the margin (section B), and noncoherent combining of many weak pieces")
print("loses more than the energy account says.")
print()
print(f"{'margin dB':>10} {'lost fraction tolerated':>26} {'received fraction':>20}")
for m in (1, 2, 3, 4.77, 6, 7.78, 10, 13, 16, 20):
    f = 1 - 10 ** (-m / 10)
    print(f"{m:>10.2f} {f:>26.4f} {1 - f:>20.4f}")
print()
print(f"{'lost fraction':>14} {'loss dB':>10}")
for f in (0.10, 0.20, 0.25, 1 / 3, 0.50, 2 / 3, 0.75, 0.80, 0.90, 0.95):
    print(f"{f:>14.4f} {10 * math.log10(1 / (1 - f)):>10.2f}")

# ---------------------------------------------------------------------------
hdr("B  Erasure bound (n-k)/n of the block codes named in the review")
print("Bound only: a maximum-distance-separable code (Reed-Solomon) reaches it")
print("with known erasures and no noise on what remains; binary LDPC and")
print("convolutional codes do not reach it, and noise on the surviving symbols")
print("lowers it for every code.")
print()
codes = [
    ("JT65 Reed-Solomon (63,12), 6-bit symbols", 63, 12, True),
    ("Q65 QRA (63,13), 6-bit symbols", 63, 13, False),
    ("FT8 / FT4 LDPC (174,91)", 174, 91, False),
    ("FST4 LDPC (240,101)", 240, 101, False),
    ("FST4W LDPC (240,74)", 240, 74, False),
    ("WSPR convolutional K=32 r=1/2 as (162,50)", 162, 50, False),
    ("JT9 / JT4 convolutional K=32 r=1/2 as (206,72)", 206, 72, False),
    ("MSK144 LDPC (128,90)", 128, 90, False),
    ("MSK144 short LDPC (32,16)", 32, 16, False),
    ("Olivia / MT63 Walsh biorthogonal (64,7)", 64, 7, False),
    ("ALE extended Golay (24,12)", 24, 12, False),
    ("Link-16 Reed-Solomon (31,15), 5-bit symbols", 31, 15, True),
    ("DVB-H / DVB-SH link layer Reed-Solomon (255,191)", 255, 191, True),
    ("Cospas-Sarsat second generation BCH (250,202)", 250, 202, False),
    ("POCSAG / FLEX BCH (31,21)", 31, 21, False),
    ("WWVB Hamming (31,26)", 31, 26, False),
    ("Rate-1/2 convolutional (HF serial tone, Inmarsat-C)", 2, 1, False),
    ("Rate-1/3 convolutional (LR-FHSS CR 1/3)", 3, 1, False),
    ("Rate-2/3 convolutional (LR-FHSS CR 2/3)", 3, 2, False),
    ("DVB-SH turbo rate 1/5", 5, 1, False),
    ("DVB-SH turbo rate 1/3", 3, 1, False),
    ("DVB-SH turbo rate 1/2", 2, 1, False),
]
print(f"{'code':<52} {'rate':>6} {'(n-k)/n':>8}  MDS")
for name, n, k, mds in codes:
    print(f"{name:<52} {k / n:>6.3f} {(n - k) / n:>8.3f}  {'yes' if mds else 'no'}")

# ---------------------------------------------------------------------------
hdr("C  JT65: documented QSB tolerance against the Reed-Solomon bound")
tsym = 4096 / 11025
total = 126 * tsym
print(f"symbol interval 4096/11025 = {tsym:.4f} s; 126 intervals = {total:.2f} s")
print("63 of the 126 intervals carry data, the other 63 the sync tone.")
need = 12
print(f"Reed-Solomon (63,12): any {need} correctly received data symbols suffice in")
print("principle when the receiver knows which 51 are missing and the 12 are")
print("error-free (noise-free limit).")
print(f"12 data symbols occupy on average {2 * need} intervals = {2 * need * tsym:.1f} s")
print(f"   = {2 * need / 126:.3f} of the transmission.")
for sec in (10, 15):
    print(f"documented '{sec} s discernible' = {sec / total:.3f} of the transmission;"
          f" lost {1 - sec / total:.3f} = {10 * math.log10(total / sec):.1f} dB of energy")

print()
print("FT8 late start (Franke, Somerville and Taylor 2020, Figure 9: simulated,")
print("mid-latitude moderately disturbed channel, SNR -10 dB in 2500 Hz)")
t8 = 79 * 0.16
print(f"79 symbols x 0.16 s = {t8:.2f} s; nominal start 0.5 s into the 15 s interval")
for late, what in ((5.0, "no a priori information"), (8.0, "a priori 'mycall'")):
    lo = (late - 0.5) / t8
    hi = late / t8
    print(f"  {what}: start {late:.0f} s after the interval begins -> first"
          f" {late - 0.5:.1f} to {late:.1f} s missing = {lo:.3f} to {hi:.3f} of the transmission"
          f" = {10 * math.log10(1 / (1 - lo)):.1f} to {10 * math.log10(1 / (1 - hi)):.1f} dB of energy")
print(f"  code bound without a priori bits: (174-91)/174 = {83 / 174:.3f}")
for known in (29, 32):
    print(f"  code bound with {known} message bits known: (83+{known})/174 = {(83 + known) / 174:.3f}"
          " (29 bits per call sign is the paper's count; 32 adds the type bits)")
print("  SNR -10 dB is 8.8 dB above the -18.8 dB no-AP threshold of the same channel")
print("  (Table 6 of the paper): that margin bought a 36-40 % loss, not the 87 % that")
print(f"  8.8 dB of pure energy margin would cover (1 - 10^-0.88 = {1 - 10 ** -0.88:.3f}).")

# ---------------------------------------------------------------------------
hdr("D  DVB-SH: memory and channel-state durations against the interleaver")
iu_bits = 126
for cls, ius, mem_mbit in (("Class 1", 6528, 4), ("Class 2", 417792, 256)):
    hard = ius * iu_bits
    print(f"{cls}: {ius} interleaver units x {iu_bits} bits = {hard / 1e6:.3f} Mbit of code bits;"
          f" stated memory {mem_mbit} Mbit -> {mem_mbit * 1e6 / hard:.2f} stored bits per code bit")
print(f"Class 2 / Class 1 memory ratio = {417792 / 6528:.0f}")
print()
print("Three-state model of TS 102 584 Table A.11/A.12 (S-band, 40 degrees")
print("elevation).  Assumption for the mean dwell: the state is redrawn every")
print("Lframe metres with self-transition probability Pii, so the mean dwell is")
print("Lframe / (1 - Pii).  [derived by this review from the table]")
models = {
    "Intermediate tree shadow (LMS-ITS)": {
        "P": (0.7193, 0.7269, 0.7258), "W": (0.3929, 0.3571, 0.25),
        "L": (6.3, 6.3, 4.5), "alpha": (-0.4, -8.2, -17.0)},
    "Suburban (LMS-SU)": {
        "P": (0.8177, 0.7997, 0.7167), "W": (0.4545, 0.4545, 0.091),
        "L": (5.2, 3.7, 3.0), "alpha": (-1.0, -3.7, -15.0)},
}
names = ("line of sight", "shadowing", "deep shadow")
for env, m in models.items():
    print()
    print(env)
    for i in range(3):
        dwell = m["L"][i] / (1 - m["P"][i])
        t3 = dwell / (3 / 3.6)
        t50 = dwell / (50 / 3.6)
        print(f"  {names[i]:<14} share {m['W'][i]:.3f} mean level {m['alpha'][i]:>6.1f} dB"
              f"  mean dwell {dwell:5.1f} m = {t50:5.2f} s at 50 km/h, {t3:5.1f} s at 3 km/h")
    dwell3 = m["L"][2] / (1 - m["P"][2])
    for span in (0.2, 10.0, 30.0):
        r50 = span / (dwell3 / (50 / 3.6))
        r3 = span / (dwell3 / (3 / 3.6))
        print(f"  interleaver {span:>5.1f} s / mean deep-shadow dwell:"
              f" {r50:6.1f} at 50 km/h, {r3:5.2f} at 3 km/h")
print()
for v in (3, 50):
    print(f"distance covered in 10 s at {v} km/h = {10 * v / 3.6:.1f} m")

# ---------------------------------------------------------------------------
hdr("E  MIL-STD-188-110B interleaver spans")
print("Serial tone, Table X: rows x columns of coded bits, divided by the coded")
print("bit rate into the interleaver (4800 for 2400 bps ... 150 for 75 bps fixed).")
rows = [("2400 bps", 40, 576, 40, 72, 4800), ("1200 bps", 40, 288, 40, 36, 2400),
        ("600 bps", 40, 144, 40, 18, 1200), ("300 bps (x2 repeat)", 40, 144, 40, 18, 1200),
        ("150 bps (x4 repeat)", 40, 144, 40, 18, 1200), ("75 bps fixed", 20, 36, 10, 9, 150)]
for name, lr, lc, sr, sc, rate in rows:
    print(f"  {name:<20} long {lr * lc:>6} bits = {lr * lc / rate:.2f} s;"
          f" short {sr * sc:>5} bits = {sr * sc / rate:.2f} s")
frame = (256 + 31) / 2400
print(f"Appendix C frame: 256 data + 31 probe symbols at 2400 baud = {frame * 1000:.1f} ms")
for nfr, nm in ((1, "ultra short"), (3, "very short"), (9, "short"), (18, "medium"),
                (36, "long"), (72, "very long")):
    print(f"  {nm:<12} {nfr:>2} frames = {nfr * frame:.2f} s")
print("Span multiplied by the fading bandwidth of the test channels:")
for span in (0.6, 4.8, 8.64):
    for bw, nm in ((0.1, "CCIR good 0.1 Hz"), (1.0, "CCIR poor 1 Hz"), (5.0, "5 Hz")):
        print(f"  span {span:>5.2f} s x {nm:<17} = {span * bw:5.2f}")
print("Rate-1/2 bound: at most half the coded bits of one interleaver block,")
print(f"  i.e. < {4.8 / 2:.1f} s of a 4.8 s block and < {0.6 / 2:.1f} s of a 0.6 s block (bound, not achieved).")

# ---------------------------------------------------------------------------
hdr("F  MIL-STD-188-141B ALE word")
bits = 49
rate = 375.0
tw = bits / rate
print(f"49 bits at 375 bit/s: Tw = {tw * 1000:.2f} ms; triple word 3Tw = {3 * tw * 1000:.0f} ms")
print(f"symbols per word at 3 bits per tone: {bits / 3:.2f}; per triple word {bits:.0f}")
print(f"one whole copy of three lost: {tw * 1000:.1f} ms = {1 / 3:.3f} of the triple word")
print("Golay (24,12) corrects 3 errors per 24 bits; two Golay words are bit-")
print("interleaved, so a burst of 6 consecutive bits puts 3 in each word:")
print(f"  6 bits = {6 / rate * 1000:.1f} ms = {6 / bits:.3f} of one word")
print(f"overall rate: 24 information bits per {3 * bits} transmitted bits = {24 / (3 * bits):.3f}")

# ---------------------------------------------------------------------------
hdr("G  Repetition and short-code systems")
print("Cospas-Sarsat first generation: one burst every 50 s")
n1 = 86400 / 50
print(f"  bursts per 24 h = {n1:.0f}; slide's 899 s of transmission -> {899 / n1 * 1000:.0f} ms per burst;"
      f" duty cycle {899 / 86400 * 100:.2f} %")
n2 = 6 + (1800 - 30) / 30 + (86400 - 1800) / 120
print("Cospas-Sarsat second generation: 5 s to 30 s, then 30 s to 30 min, then 120 s")
print(f"  bursts per 24 h = 6 + 59 + 705 = {n2:.0f}; slide's 770 s -> {770 / n2 * 1000:.0f} ms per burst;"
      f" duty cycle {770 / 86400 * 100:.2f} %")
print(f"  in the first 30 s: 6 bursts, any 5 may be lost = {5 / 6:.3f}")
print("  BCH (250,202): 48 parity bits; t = 6 if the designed distance is 13 (not verified here)")
print()
print("Globalstar simplex: 3 identical bursts, any 2 may be lost = %.3f" % (2 / 3))
print()
char = 7 / 100.0
print("SITOR-B / NAVTEX: 7-bit characters at 100 baud = %.0f ms; repeat starts 5 slots later" % (char * 1000))
print(f"  start-to-start {5 * char * 1000:.0f} ms; gap between copies {4 * char * 1000:.0f} ms")
print(f"  a contiguous loss shorter than {4 * char * 1000:.0f} ms cannot touch both copies of a character")
print()
for rate_bps in (1600,):
    blk = 256 / rate_bps
    print(f"FLEX at {rate_bps} bit/s: block of 8 x 32 bits = {blk * 1000:.0f} ms; 11 blocks = {11 * blk:.2f} s;"
          f" frame 240/128 = {240 / 128:.3f} s")
    print(f"  2 errors per codeword x 8 interleaved codewords = 16-bit burst = {16 / rate_bps * 1000:.0f} ms"
          f" = {16 / 256:.4f} of a block")
for rate_bps in (512, 1200, 2400):
    print(f"POCSAG at {rate_bps} bit/s: 2 correctable bits = {2 / rate_bps * 1000:.2f} ms of a"
          f" {32 / rate_bps * 1000:.1f} ms codeword (no interleaving)")
print()
fr = 0.072
print(f"MSK144: {fr * 1000:.0f} ms frames repeated for 15 s = {15 / fr:.0f} frames; one clean frame suffices:")
print(f"  loss tolerated = {1 - fr / 15:.4f} of the period, but only if that one frame is above")
print("  the single-frame threshold; coherent average of N frames gains 10 log N:")
for n in (2, 3, 4, 5, 7):
    print(f"    N = {n}: {10 * math.log10(n):.1f} dB")
print()
print("LR-FHSS (Boquet et al. 2020, Table I)")
for dr, cr, nh, pay in (("DR8", "1/3", 3, 3.06), ("DR9", "2/3", 2, 3.19)):
    h = nh * 0.233
    print(f"  {dr} rate {cr}: headers {nh} x 0.233 = {h:.2f} s, payload {pay:.2f} s, total {h + pay:.2f} s;"
          f" header share {h / (h + pay):.3f}; {pay / 0.05:.0f} fragments of 50 ms")
    print(f"     headers that may be lost: {nh - 1} of {nh} = {(nh - 1) * 0.233:.3f} s")
print(f"  stated tolerance for rate 2/3: 1/3 of payload = {3.19 / 3:.2f} s in scattered 50 ms pieces")
print()
print("WWVB phase-modulation time code")
print(f"  6-minute symbol / 1-minute frame energy = 6 = {10 * math.log10(6):.1f} dB")
print(f"  124 symbols carry log2(124) = {math.log2(124):.2f} bits against 31-bit time code word")
print(f"  half of a 6-minute symbol lost = {10 * math.log10(2):.1f} dB (section A identity)")
print()
print("Olivia 32/1000: 64 symbols x 32 ms = %.3f s per block of 5 characters" % (64 * 0.032))
print("  (64,7) biorthogonal Walsh code: minimum distance 32 -> 15 errors or 31 erasures")
print(f"  31 of 64 symbols erased = {31 / 64:.3f} of a block = {31 * 0.032:.2f} s (noise-free limit)")
print(f"  15 of 64 symbols in error = {15 / 64:.3f} of a block = {15 * 0.032:.2f} s")
print("MT63 1 kHz: 64 bits over 32 symbols of 0.1 s = 3.2 s (6.4 s long interleave)")
print(f"  documented '16 of 64 bits corrupted' = {16 / 64:.2f} -> 8 symbol periods = 0.8 s of 3.2 s if a")
print("  loss removes both bits of each affected symbol period; erasure limit 31 bits -> 1.5 s")
print("THOR / MFSK16 default interleaver: 10 symbols")
for nm, baud in (("THOR16 / MFSK16", 15.625), ("THOR8", 7.8125), ("THOR4", 3.90625)):
    print(f"  {nm:<16} {10 / baud:.2f} s")
print("  THOR 25x4 / 50x1 / 100: 50 symbols = 2.0 / 1.0 / 0.5 s (source comments)")
print()
print("Satellite radio")
print(f"  XM patent: 10 frames x 432 ms = {10 * 0.432:.2f} s dispersal; stated continuous blockage ~4 s")
print("  Sirius: 4 s delay between the two satellite carriers; buffer 16 MB")

# ---------------------------------------------------------------------------
hdr("H  Convolutional interleaver memory and delay")
print("N rows, row i holds i*B symbols (CCSDS 142.0-B-1 clause 3.9; DVB-SH has")
print("48 rows of arbitrary signalled length).  Memory at one end = B*N*(N-1)/2")
print("symbols; end-to-end delay = B*N*(N-1) symbols; a block interleaver of the")
print("same span needs about twice the memory at each end.")
for n, b in ((4, 8), (48, 1), (48, 100)):
    mem = b * n * (n - 1) // 2
    print(f"  N = {n:>3}, B = {b:>6}: memory {mem:>10} symbols, delay {2 * mem:>10} symbols")
print("  (N = 4, B = 8 is the worked example of Downey et al.; N = 48 is the DVB-SH")
print("   row count with a uniform ramp, shown only to illustrate the formula.)")
print("Lunar Laser Communication Demonstration, '(up to one second)' interleaver")
print("at the 622 Mbit/s downlink: 622 Mbit of user bits pass in one second of span;")
print("the code bits are 1/R times that and soft values multiply it again.  The")
print("code rate was not in the source opened, so no memory figure is derived.")
print("DVB-SH Class 2 for comparison: 52.6 Mbit of code bits, 256 Mbit stated.")

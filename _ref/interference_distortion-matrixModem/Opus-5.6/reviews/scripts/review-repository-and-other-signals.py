#!/usr/bin/env python3
"""Arithmetic for review-repository-and-other-signals.md.

Standard library only: python3 -I review-repository-and-other-signals.py
Every value printed here is derived from logged settings and simple models.
Nothing here runs or simulates the modem.
"""
import math

db = lambda x: 10 * math.log10(x)
undb = lambda x: 10 ** (x / 10)


def slopes(word, step, depth, ppm):
    """Clock slopes per interleave depth (mirrors mfsk_slopes_for)."""
    r = word * depth * ppm / ((1e6 - ppm) * step)
    if r <= .5:
        return 1
    for n in range(3, 11, 2):
        if r <= 1.5 * (n - 1):
            return n
    return 11


print("1. Which cutoff belongs to which number of frequency windows")
print("   quiet = sqrt(6.7^2 + 2 ln N), acquisition = sqrt(8.5^2 + 2 ln 7 + 2 ln N)")
total = sum(slopes(491520, 128, d, 100) for d in range(1, 8))
print(f"   JO-97 geometry, 61.44 s word, depths 1-7, 100 ppm: {total} clock trials")
for w in (1, 6):
    n = w * total
    print(f"   {w} window(s): N={n:4d} quiet {math.sqrt(6.7**2+2*math.log(n)):.5f}"
          f" acquisition {math.sqrt(8.5**2+2*math.log(7)+2*math.log(n)):.5f}")
print("   logged in the JO-97 replays: quiet 7.12593, DATA 9.05708")
print(f"   RS-44 wide search: N = {math.exp((6.96229**2-6.7**2)/2):.3f} from quiet 6.96229,"
      f" {math.exp((8.92890**2-8.72593**2)/2):.3f} from DATA 8.92890 / 8.72593")

print("\n2. Level of the JO-97 line")
noise = 3780.
half = 30.12 - db(1 / math.log(2)) + db(1.5 / .5)
print(f"   half-second Hann, 30.12 dB above median -> C/N0 {half:.1f} dB-Hz")
short = 19.81 + 5.50 - db(1 / math.log(2)) + db(1.5 / .064)
print(f"   64 ms Hann, about 19.81 + 5.50 dB above median -> C/N0 {short:.1f} dB-Hz")
print("   (sum of two medians, so approximate; the two estimates need not agree)")
for name, cn0 in (("lower", half), ("upper", short)):
    ratio = undb(cn0) / noise
    print(f"   {name}: line/noise in {noise:.0f} Hz {db(ratio):+.1f} dB, common gain change"
          f" {db(1+ratio):.1f} dB, line in one 16 ms rectangular look bin {cn0-db(62.5):.1f} dB over noise,"
          f" equals an FT8-style report of {cn0-db(2500):+.1f} dB in 2500 Hz")

print("\n3. What one line does to a row's variance (illustration)")
print("   32 positions 62.5 Hz apart, 20 looks, sum over 31 half-spaced bins")
print("   (about 15.5 independent noise cells per look), line inside the")
print("   aperture of 15 of 32 positions, unit noise per cell")
for cn0 in (half, short):
    inr = undb(cn0 - db(62.5))
    f = 15 / 32
    noise_var = 20 * 15.5
    line_var = (20 * inr) ** 2 * f * (1 - f)
    print(f"   C/N0 {cn0:.1f}: line adds {20*inr:.0f} to each of those positions; variance"
          f" {noise_var:.0f} -> {noise_var+line_var:.0f}; divisor grows x{math.sqrt(1+line_var/noise_var):.1f}")
f, inr = 1 / 32, undb(half - db(62.5))
line_var = (20 * inr) ** 2 * f * (1 - f)
print(f"   one-bin rows, line on one position: divisor grows x{math.sqrt(1+line_var/20):.1f} at C/N0 {half:.1f}")

print("\n4. Rectangular-look leakage: line level at which the sidelobe envelope")
print("   1/(pi d T)^2 equals the noise in the same bin, at offset d")
for t in (.016, .032, .064):
    print(f"   T {t*1000:.0f} ms: " + ", ".join(
        f"d {d} Hz -> bin INR {20*math.log10(math.pi*d*t):.1f} dB, C/N0 {20*math.log10(math.pi*d*t)-db(t):.1f} dB-Hz"
        for d in (100, 500, 1000)))

print("\n5. Satellite background estimate: variance floor 0.04 per look")
print("   Noise bins have mean and standard deviation (1-f) once a line holds")
print("   a fraction f of the normalized power")
for r in (0, 3, 6, 10, 20):
    f = undb(r) / (1 + undb(r))
    print(f"   line/noise {r:2d} dB: f {f:.3f}, noise z-scale {min(1,(1-f)/.2):.2f}")

print("\n6. Fixed RF line after Doppler correction at 17 Hz/s")
for name, t in (("16 ms look", .016), ("64 ms block", .064), ("JO-97 tone 0.32 s", .32),
                ("RS-44 tone 1.28 s", 1.28), ("OTHR-note analysis 1.28 s", 1.28)):
    print(f"   {name}: moves {17*t:.2f} Hz = {17*t*t:.2f} transform bins of 1/T")

print("\n7. Other modes against Matrix rates and spacings")
matrix_rate = (.78125, 3.125, 6.25, 15.625, 31.25, 62.5)
matrix_step = (15.625, 31.25, 62.5, 125)
modes = [("FT8", 1/.160, 1/.160, 8), ("FT4", 1/.048, 1/.048, 4), ("JT65", 1/.3715, 1/.3715, 65),
         ("JT9", 1/.576, 1/.576, 9), ("JT4 (A)", 1/.2286, 1/.2286, 4),
         ("MFSK16", 15.625, 15.625, 16), ("Olivia 32/1000", 31.25, 31.25, 32),
         ("PSK31 idle pair", 31.25, 31.25, 2), ("RTTY 45.45/170", 45.45, 170, 2)]
for name, rate, step, tones in modes:
    a = min(matrix_rate, key=lambda x: abs(math.log(x / rate)))
    b = min(matrix_step, key=lambda x: abs(math.log(x / step)))
    print(f"   {name:16s} {rate:7.3f} Bd (nearest Matrix {a:7.4f}, {100*(rate/a-1):+6.1f}%)"
          f"  step {step:7.3f} Hz (nearest {b:7.3f}, {100*(step/b-1):+6.1f}%)  span {tones*step:7.1f} Hz")

print("\n8. Morse: dot length 1.2/wpm s, B = 0.8 wpm Bd, width 3B or 5B")
for w in (5, 13, 18.75, 20, 25, 40, 75):
    print(f"   {w:5} wpm: dot {1200/w:6.1f} ms, dash {3600/w:6.1f} ms, width {2.4*w:.0f}-{4*w:.0f} Hz")

print("\n9. Lengths and widths")
print(f"   FT8 79 x 0.160 s = {79*.160:.2f} s; FT4 105 x 0.048 s = {105*.048:.2f} s")
b, d = 45.45, 85
print(f"   RTTY 45.45 Bd, 170 Hz shift, Bn = B + 2DK, K = 1.2: {b+2*d*1.2:.0f} Hz")
print(f"   P.59 without hangover: 227/(227+596) = {227/(227+596):.3f}")
print(f"   P.59 Table 1 with hangover: 1.004/(1.004+1.587) = {1.004/(1.004+1.587):.4f}")

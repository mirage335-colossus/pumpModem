#!/usr/bin/env python3
"""Closed-form estimates for a line beside a summed-energy MFSK word.

Theoretical. Standard library only. Assumptions: P equally likely tone
positions, N tones, K independent looks per tone, white Gaussian noise with
unit mean energy per look and bin, timing and frequency known, rows centred on
their mean, total divided by the root of the summed row variances. A line adds
mean energy I (its power over the noise in one look bin) to ONE position of
each row, with its cross term with noise. Leakage is left out. "Look
bin" is 62.5 Hz here, so I[dB] = C/N0[dB-Hz] - 18.
"""
from math import log10, sqrt, exp, pi

db = lambda x: 10 * log10(x)
un = lambda d: 10 ** (d / 10)
BIN = 62.5

print("1. Extra signal needed because the line inflates the row variance (dB)")
print("   loss = 5 log10(1 + 2 I/P + K I^2 (P-1)/P^2)")
P = 32
print("   line dB-Hz " + "".join(f"{f'K={k}':>8}" for k in (1, 4, 10, 20, 80, 625)))
for c in (20, 25, 30, 35, 37, 40, 50, 60, 80):
    I = un(c) / BIN
    print(f"   {c:10d} " + "".join(f"{5*log10(1+2*I/P+k*I*I*(P-1)/P**2):8.1f}" for k in (1, 4, 10, 20, 80, 625)))
print("   Line level at which the loss reaches 1 dB, dB-Hz")
for k in (1, 4, 10, 20, 80, 625):
    q, b = k * (P - 1) / P ** 2, 2 / P
    I = (-b + sqrt(b * b + 4 * q * (10 ** .2 - 1))) / (2 * q)
    print(f"   K={k:4d}: {db(I*BIN):5.1f}")

print("\n2. Reference that contains the wanted tone: tone level after dividing by")
print("   the reference, relative to noise-only scaling (dB). Tone 10 dB over the")
print("   noise in the filter's own bin, held H of a reference lasting R.")
def mean_mag(s):   # mean of a Rician magnitude over noise-only mean magnitude
    x = s / 2
    # exp(-x)[(1+2x)I0(x)+2x I1(x)] by series
    def bes(n, z):
        t = (z / 2) ** n
        for i in range(1, n + 1): t /= i
        tot, k = t, 1
        while t > 1e-14 * tot: t *= (z * z / 4) / (k * (k + n)); tot += t; k += 1
        return tot
    return exp(-x) * ((1 + 2 * x) * bes(0, x) + 2 * x * bes(1, x))
S = 10
print(f"   {'H/R':>6}{'mean power':>12}{'mean magnitude':>16}{'median':>22}")
for f in (.02, .05, .1, .2, .33, .49, .51, .66, 1.):
    p = -db(1 + f * S); m = -2 * db(1 - f + f * mean_mag(S))
    # median of a mixture of exponential and noncentral terms, by bisection
    def cdf(z):   # noncentral energy, mean 1+S: numerical sum over Poisson
        t, w, term, cum = 0., exp(-S), 1., 0.
        g = exp(-z); inner = g; gam = 1 - g; k = 0
        while k < 120:
            t += w * gam; k += 1; w *= S / k; inner *= z / k; gam -= inner
        return t
    lo, hi = 0., 40.
    for _ in range(60):
        z = (lo + hi) / 2
        lo, hi = (z, hi) if (1 - f) * (1 - exp(-z)) + f * cdf(z) < .5 else (lo, z)
    print(f"   {f:6.2f}{p:12.1f}{m:16.1f}{-db(lo/0.6931471805599453):22.1f}")

print("\n3. Reference R needed so that a tone of length H fills at most 20 % of it,")
print("   and how far a line moves in that time in a Doppler-corrected frame")
print("   tone H   R = 5 H   at 17 Hz/s   at 1 Hz/s")
for h in (.064, .32, 1.28, 10, 60, 600):
    print(f"   {h:6.3g} s{5*h:9.4g} s{17*5*h:10.4g} Hz{5*h:10.4g} Hz")

print("\n4. Cost of removing a fraction of the hopping range (missing tones add")
print("   neither signal nor noise): 5 log10(1/(1-f)) dB, 2 kHz range")
for w in (15.6, 31, 62.5, 125, 250, 500, 1000):
    f = w / 2000
    print(f"   {w:6.1f} Hz removed: {5*log10(1/(1-f)):5.2f} dB")
print("   With one word on a fixed set of positions the loss is uneven: a word")
print("   whose tones fall in the gap loses more than the average.")

print("\n5. Leakage of a line into an untapered look, worst case (half-bin offset)")
print("   against a Hann look twice as long, relative to the line's own peak (dB)")
def rect(x): return 0. if abs(x) < 1e-9 else -400. if abs(x - round(x)) < 1e-9 else 20 * log10(abs(__import__('math').sin(pi * x) / (pi * x)))
def hann(x):
    from math import sin
    if abs(x) < 1e-9: return 0.
    if abs(abs(x) - 1) < 1e-9: return -6.02
    if abs(x - round(x)) < 1e-9: return -400.
    return 20 * log10(abs(sin(pi * x) / (pi * x) / (1 - x * x)))
print("   Offsets are half-integer bins of each transform, where sidelobes peak.")
print("   offset Hz   untapered 16 ms | offset Hz   Hann 32 ms")
for b in (.5, 1.5, 2.5, 4.5, 8.5, 16.5):
    print(f"   {b*62.5:9.2f}{rect(b):16.1f}  | {(2*b+.5)*31.25:9.2f}{hann(2*b+.5):13.1f}")
print("   Distance beyond which leakage of a line stays below the noise floor")
for c in (30, 37, 50, 60, 80):
    I = c - db(BIN)
    r = un(I / 2) / pi * 62.5 if I > 0 else 0        # envelope 1/(pi x)
    x = 1.5
    while I - 0 + 20 * log10(1 / (pi * x * (x * x - 1))) > 0: x += .01
    print(f"   {c} dB-Hz: untapered {r:8.0f} Hz, Hann {x*31.25:6.0f} Hz")

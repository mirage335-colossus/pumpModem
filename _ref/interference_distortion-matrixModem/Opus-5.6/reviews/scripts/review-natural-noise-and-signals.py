#!/usr/bin/env python3
"""Arithmetic behind review-natural-noise-and-signals.md. Standard library only.
Run: python3 -I review-natural-noise-and-signals.py
Every input is a published figure or an assumption named beside it. Outputs are
derived or modelled values, not measurements."""
import math
import random

print("1. HOW LINE-LIKE IS A SWEPT NATURAL SIGNAL?")
print("rate = |df/dt|; look = 32 ms (bin 31.25 Hz); band = 2.8 kHz; tone = 64 ms")
print("%-44s %12s %14s %14s %14s" % ("signal", "Hz/s", "Hz per look", "ms in a bin", "s in 2.8 kHz"))
rows = [("magnetospheric line, 40 Hz/min", 40 / 60.0),
        ("chorus riser, 0.155 kHz/s (Gulmarg)", 155.0),
        ("chorus riser, 1.14 kHz/s (Jammu)", 1140.0),
        ("triggered emission, 4 kHz/s", 4000.0),
        ("auroral roar feature, 10 kHz/s", 1e4),
        ("auroral roar feature, 100 kHz/s", 1e5),
        ("auroral roar feature, 800 kHz/s", 8e5),
        ("solar stria, 30 kHz/s at 30 MHz", 3e4),
        ("solar stria, 150 kHz/s at 60 MHz", 1.5e5),
        ("solar type III, 2.6 MHz/s at 72 MHz", 2.6e6),
        ("Jovian S burst, 20 MHz/s", 2e7)]
for n, r in rows:
    print("%-44s %12.4g %14.4g %14.4g %14.4g" % (n, r, r * .032, 31.25 / r * 1e3, 2800 / r))

print("\n2. WHISTLER SWEEP under the low-frequency law t = D / sqrt(f)")
print("D values 20, 50, 100 s^(1/2) are ASSUMED illustrations, not sourced here")
print("%6s %8s %12s %14s %16s" % ("D", "f Hz", "df/dt Hz/s", "ms in 31 Hz", "s, 5 to 1 kHz"))
for D in (20, 50, 100):
    for f in (1500, 3000, 5000):
        r = 2 * f ** 1.5 / D
        print("%6d %8d %12.0f %14.1f %16.2f" % (D, f, r, 31.25 / r * 1e3, D * (1000 ** -.5 - 5000 ** -.5)))

print("\n3. HALL ENVELOPE: level above the median, dB, exceeded for a fraction p")
print("P(A>a) = (1+(a/g)^2)^(-(m-1)/2); last row is Rayleigh (Gaussian noise)")
print("%8s %8s %8s %8s %8s" % ("m", "1%", "0.1%", "0.01%", "0.001%"))
ps = (1e-2, 1e-3, 1e-4, 1e-5)
for m in (2.2, 2.8, 3.05, 4.0, 6.0, 10.0):
    k = 2 / (m - 1)
    med = 2 ** k - 1
    print("%8.2f " % m + " ".join("%8.1f" % (10 * math.log10((p ** -k - 1) / med)) for p in ps))
print("%8s " % "Rayl." + " ".join("%8.1f" % (10 * math.log10(math.log(1 / p) / math.log(2))) for p in ps))

print("\n4. CLUSTERED IMPULSES, Chrissan Table 4.1 (25.5-27.5 kHz, Arrival Heights, Dec 1995)")
print("Modelled: cluster starts Poisson(l2); 1 + geometric followers, mean l1/lx; gaps exp(l1)")
tab = [(5, 12.76, 4.71, 1.29), (10, 9.17, 2.84, 1.06), (15, 7.42, 2.09, .95), (20, 6.07, 1.71, .89)]
rng = random.Random(20261228)


def simulate(l1, l2, lx, T):
    t, out = 0.0, []
    p = l1 / (l1 + lx)
    while True:
        t += rng.expovariate(l2)
        if t > T:
            break
        u = t
        out.append(u)
        while rng.random() < p:
            u += rng.expovariate(l1)
            out.append(u)
    return sorted(x for x in out if 20 < x < T)


print("%6s %9s %9s | %21s | %21s | %14s" % ("x mean", "per clus.", "rate /s", "32 ms look with >=1", "64 ms tone with >=1", "var/mean, 5 s"))
print("%6s %9s %9s | %10s %10s | %10s %10s | %14s" % ("", "", "", "clustered", "Poisson", "clustered", "Poisson", "(Poisson = 1)"))
T = 40000.0
for th, l1, l2, lx in tab:
    ev = simulate(l1, l2, lx, T)
    rate = l2 * (1 + l1 / lx)
    res = []
    for w in (.032, .064):
        occ = len({int(x / w) for x in ev}) / ((T - 20) / w)
        res += [occ, 1 - math.exp(-rate * w)]
    c = {}
    for x in ev:
        c[int(x / 5)] = c.get(int(x / 5), 0) + 1
    n = int(T / 5) - 4
    v = [c.get(i + 4, 0) for i in range(n)]
    mu = sum(v) / n
    var = sum((a - mu) ** 2 for a in v) / n
    print("%6d %9.1f %9.1f | %10.3f %10.3f | %10.3f %10.3f | %14.1f" % (th, 1 + l1 / lx, rate, res[0], res[1], res[2], res[3], var / mu))
print("mean cluster length 1/lx: " + ", ".join("%.2f s" % (1 / x[3]) for x in tab))

print("\n5. SHORT PULSE AGAINST THE FLOOR AS THE FILTER NARROWS")
print("isolated pulse, bandwidth B: peak power ~ B^2, floor ~ B, ringing ~ 1/B")
print("%10s %22s %14s" % ("B Hz", "peak/floor re 2.8 kHz", "ringing"))
for B in (2800, 250, 31.25, 15.6, 1.0):
    print("%10.4g %19.1f dB %11.1f ms" % (B, 10 * math.log10(B / 2800), 1e3 / B))

print("\n6. SOLAR BURST AS A NOISE RISE")
print("T = S G lambda^2 / (8 pi k), unpolarised; rise over an ASSUMED system temperature")
kB = 1.380649e-23
sysT = {30.0: 21000.0, 145.0: 1000.0, 435.0: 400.0}
print("assumed system temperatures K:", sysT)
print("%8s %6s %10s %12s %10s" % ("MHz", "dBi", "sfu", "T burst K", "rise dB"))
for f, Ts in sysT.items():
    for g in (2.15, 12.0):
        for s in (25, 1000, 1e4, 1e5):
            lam = 299.792458 / f
            Tb = s * 1e-22 * 10 ** (g / 10) * lam ** 2 / (8 * math.pi * kB)
            print("%8.0f %6.1f %10.0f %12.3g %10.1f" % (f, g, s, Tb, 10 * math.log10(1 + Tb / Ts)))

print("\n7. HOW LONG BEFORE A SLOW LINE GROWS BY 10 dB (magnetospheric lines, 0.1-0.2 dB/s)")
for r in (.1, .2):
    print("%.1f dB/s: %.0f s; change in one 5 s word %.1f dB, in a 60 s average %.0f dB" % (r, 10 / r, 5 * r, 60 * r))

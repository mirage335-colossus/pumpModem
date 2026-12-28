#!/usr/bin/env python3
"""Arithmetic behind review-receiver-spurs-and-distortion.md.

Standard library only. Run: python3 -I review-receiver-spurs-and-distortion.py
Every block is a calculation or a small simulation of a published rule
(IMA ADPCM recurrence, ideal band-pass limiter, first-order gain control).
Nothing here is a measurement of a radio, a satellite or the modem.
"""
import cmath
import math
import random

random.seed(20261227)


def db(x):
    return 10 * math.log10(x) if x > 0 else float("-inf")


def head(t):
    print("\n== " + t)


# ---------------------------------------------------------------- A
head("A1. Harmonics of clocks documented in the IC-7100 service manual, in two bands")
clocks = {  # MHz
    "reference 41.344": 41.344,
    "3rd-LO DDS clock 10.336": 10.336,
    "2nd LO 124.032": 124.032,
    "1st-LO DDS clock 372.096": 372.096,
    "X6202 12.288": 12.288,
    "X6401 19.6608": 19.6608,
    "USB bit clock 12 (generic)": 12.0,
    "RTL-SDR reference 28.8 (generic)": 28.8,
}
for name, f in clocks.items():
    for lo, hi in ((145.8, 146.0), (435.0, 438.0)):
        hits = [n for n in range(1, 200) if lo <= n * f <= hi]
        near = min((abs(n * f - (lo + hi) / 2), n) for n in range(1, 200))[1]
        print(f"{name:34s} {lo:.1f}-{hi:.1f} MHz: harmonics inside {hits or 'none'}"
              f"; nearest n={near} at {near * f:.4f}")

head("A2. Published birdie tables (Farson) against a 3.072 MHz comb")
# Dial frequencies in MHz. A 1 kHz USB beat puts the carrier 1 kHz above the dial.
tables = {
    "IC-705": [1.095, 2.193, 3.070, 6.143, 9.215, 12.287, 15.359, 18.431, 18.797,
               24.575, 40.949, 51.675, 63.999, 64.511, 80.653, 108.616, 115.163,
               129.023, 180.651, 193.535],
    "IC-9700": [147.455, 438.585, 447.986, 448.511, 1246.597, 1246.849, 1248.486,
                1248.990],
}
tol = 0.003
for radio, fs in tables.items():
    hit = []
    for f in fs:
        n = round((f + 0.001) / 3.072)
        if n and abs(f + 0.001 - n * 3.072) <= tol:
            hit.append(f"{f}(n={n})")
    p = 2 * tol / 3.072
    exp = p * len(fs)
    print(f"{radio}: {len(hit)} of {len(fs)} within {tol*1e3:.0f} kHz of a multiple; "
          f"chance expectation {exp:.3f}; {', '.join(hit)}")

head("A3. Audio movement of each spur class per 1000 Hz of upward dial change (USB)")
# High-side mixing as in the IC-7100: wanted IF = LO - f, audio = f - dial = const - IF.
# A product whose IF contains k*LO therefore moves the audio by -k per unit of dial.
for name, r in (("external carrier, or clock harmonic entering at RF (IF = LO - f)", -1),
                ("product fixed after the last tuned mixer", 0),
                ("image, or IF = f - LO", 1),
                ("second LO harmonic against a fixed frequency, IF = 2 LO - F", -2),
                ("the same on the other side, IF = F - 2 LO", 2),
                ("IC-7100 VHF: DDS harmonic k = 1 leaking (LO = 4 x DDS), +/-", 0.25),
                ("IC-7100 UHF: DDS harmonic k = 1 leaking (LO = 8 x DDS), +/-", 0.125)):
    print(f"{name:66s} {1000*r:+.0f} Hz")

# ---------------------------------------------------------------- B
head("B. Strength of the recorded JO-97 line against all noise in the passband")
for label, ratio, enbw in (("29-30 dB, 0.5 s Hann (3 Hz ENBW)", 29.5, 3.0),
                           ("25 dB, 64 ms Hann (23.4 Hz ENBW)", 25.0, 23.44)):
    cn0 = ratio + db(math.log(2)) + db(enbw)  # median of an exponential = ln2 mean
    print(f"{label}: C/N0 about {cn0:.1f} dB-Hz; line / total noise in 2400 Hz "
          f"{cn0 - db(2400):+.1f} dB; total-power rise {db(1 + 10**((cn0-db(2400))/10)):.1f} dB")

# ---------------------------------------------------------------- C
STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
        50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
        253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
        1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
        3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
        11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
        32767]
ADJ = [-1, -1, -1, -1, 2, 4, 6, 8]


def ima(x):
    p = i = 0
    out = []
    for s in x:
        s = max(-32768, min(32767, int(s)))
        d = s - p
        neg = d < 0
        d = abs(d)
        st = STEP[i]
        c = 0
        v = st >> 3
        if d >= st:
            c |= 4
            d -= st
            v += st
        if d >= st >> 1:
            c |= 2
            d -= st >> 1
            v += st >> 1
        if d >= st >> 2:
            c |= 1
            v += st >> 2
        p = max(-32768, min(32767, p - v if neg else p + v))
        i = max(0, min(88, i + ADJ[c]))
        out.append(p)
    return out


def fft(a):
    n = len(a)
    if n == 1:
        return a
    e = fft(a[0::2])
    o = fft(a[1::2])
    h = n // 2
    r = [0j] * n
    for k in range(h):
        t = TW[k * (NF // n)] * o[k]
        r[k] = e[k] + t
        r[k + h] = e[k] - t
    return r


NF = 1024
TW = [cmath.exp(-2j * math.pi * k / NF) for k in range(NF // 2)]
WIN = [0.5 - 0.5 * math.cos(2 * math.pi * k / NF) for k in range(NF)]
FS = 12000
BIN = FS / NF


def psd(x):
    acc = [0.0] * (NF // 2)
    m = 0
    for s in range(2048, len(x) - NF, NF):
        X = fft([complex(x[s + k] * WIN[k]) for k in range(NF)])
        for k in range(NF // 2):
            acc[k] += abs(X[k]) ** 2
        m += 1
    return [a / m for a in acc]


def band(p, lo, hi, skip=None, guard=60):
    v = [p[k] for k in range(int(lo / BIN), int(hi / BIN) + 1)
         if skip is None or abs(k * BIN - skip) > guard]
    return sum(v) / len(v)


L = 60000
taps = 129
fir = []
for k in range(taps):
    t = k - taps // 2
    a, b = 2 * 300 / FS, 2 * 2700 / FS
    v = (b - a) if t == 0 else (math.sin(math.pi * b * t) - math.sin(math.pi * a * t)) / (math.pi * t)
    fir.append(v * (0.54 - 0.46 * math.cos(2 * math.pi * k / (taps - 1))))
w = [random.gauss(0, 1) for _ in range(L + taps)]
noise = [sum(f * w[n + k] for k, f in enumerate(fir)) for n in range(L)]
r = math.sqrt(sum(v * v for v in noise) / L)
noise = [v / r for v in noise]


def mix(line_db, f, rms):
    a = math.sqrt(2) * 10 ** (line_db / 20) if line_db is not None else 0.0
    x = [noise[n] + a * math.sin(2 * math.pi * f * n / FS + 0.7) for n in range(L)]
    g = rms / math.sqrt(sum(v * v for v in x) / L)
    return [round(g * v) for v in x], [g * v for v in noise]


def report(line_db, f, rms):
    x, n0 = mix(line_db, f, rms)
    y = ima(x)
    e = [b - a for a, b in zip(x, y)]
    snr = db(sum(a * a for a in x) / sum(b * b for b in e))
    pn = psd(n0)
    pe = psd(e)
    ref = band(pn, 500, 2500)
    vals = [db(band(pe, lo, hi, f) / ref) for lo, hi in ((400, 1000), (1000, 1700), (1700, 2600))]
    mid = 10 ** (sum(vals) / 30)
    lab = "none" if line_db is None else f"{line_db:+d} dB"
    print(f"line/noise {lab:>7s} at {f:4d} Hz, rms {rms:5d}: codec SNR {snr:5.1f} dB; "
          f"error density / noise density {vals[0]:+6.1f} {vals[1]:+6.1f} {vals[2]:+6.1f} dB; "
          f"loss to a weak tone {db(1 + mid):5.2f} dB")


head("C. IMA ADPCM, 12 kHz, noise 300-2700 Hz plus one steady line (simulated)")
print("columns after 'density' are 400-1000, 1000-1700, 1700-2600 Hz, line +/-60 Hz excluded")
for f in (700, 1500, 2300):
    for ld in ((None, 0, 10, 20, 30, 40, 50) if f == 1500 else (0, 20, 40)):
        report(ld, f, 5000)
print("level dependence, no line:")
for rms in (20, 50, 200, 1000, 10000):
    report(None, 1500, rms)

# ---------------------------------------------------------------- D
head("D1. Ideal band-pass limiter, two steady tones, no noise (numerical)")
for r_db in (0, 1, 3, 6, 10, 14, 20, 30):
    a = 10 ** (-r_db / 20)
    if r_db == 0:
        a = 0.999999
    N = 200000
    s1 = s2 = im = 0.0
    for k in range(N):
        ph = 2 * math.pi * (k + 0.5) / N
        z = 1 + a * cmath.exp(1j * ph)
        z /= abs(z)
        s1 += z.real
        s2 += (z * cmath.exp(-1j * ph)).real
        im += (z * cmath.exp(1j * ph)).real
    sup = r_db and db((s1 / s2) ** 2) - r_db
    print(f"strong/weak in {r_db:2d} dB: out {db((s1/s2)**2):6.2f} dB, extra suppression "
          f"{sup:5.2f} dB, mirror product at 2f1-f2 / weak {db((im/s2)**2):6.2f} dB")

head("D2. Ideal band-pass limiter, weak tone, complex noise, optional strong line")


def lim_trial(line_db, n=1 << 19):
    """Weak tone amplitude gain^2 and noise density gain near the tone."""
    A = 0.0 if line_db is None else 10 ** (line_db / 20)
    eps = 0.05
    # Whole cycles per 256-sample segment, so the line cannot leak into the noise probe
    ft, fl, fn = 44 / 256, -23 / 256, 57 / 256
    st = 0j
    seg = 256
    acc = 0.0
    cur = 0j
    cnt = 0
    ref_in = 0.0
    g_in = 0j
    cin = 0j
    for k in range(n):
        w = complex(random.gauss(0, math.sqrt(.5)), random.gauss(0, math.sqrt(.5)))
        x = w + A * cmath.exp(2j * math.pi * fl * k) + eps * cmath.exp(2j * math.pi * ft * k)
        m = abs(x)
        y = x / m
        c = cmath.exp(-2j * math.pi * ft * k)
        c2 = cmath.exp(-2j * math.pi * fn * k)
        st += y * c
        g_in += x * c
        cur += y * c2
        cin += x * c2
        if k % seg == seg - 1:
            acc += abs(cur) ** 2
            ref_in += abs(cin) ** 2
            cur = cin = 0j
            cnt += 1
    return abs(st / g_in) ** 2, acc / ref_in


for ld in (None, 0, 10, 20, 30):
    s, nn = lim_trial(ld)
    lab = "no line" if ld is None else f"line {ld:+d} dB on total noise"
    print(f"{lab:28s} weak tone S/N0 change {db(s/nn):+5.2f} dB "
          f"(single run, about +/-0.3 dB)")

# ---------------------------------------------------------------- E
head("E1. Envelope-following gain control as a limiter: weak tone beside a strong line")


def agc_trial(df, attack, decay, ratio_db=20, fs=4000, secs=20):
    a = 10 ** (-ratio_db / 20)
    env = 1.0
    ka = 1 - math.exp(-1 / (fs * attack))
    kd = 1 - math.exp(-1 / (fs * decay))
    s1 = s2 = im = 0j
    cyc = max(1, int(df * secs))
    n = int(round(cyc / df * fs))
    skip = int(5 * decay * fs)
    for k in range(-skip, n):
        ph = 2 * math.pi * df * k / fs
        x = 1 + a * cmath.exp(1j * ph)
        m = abs(x)
        env += (ka if m > env else kd) * (m - env)
        if k >= 0:
            y = x / env
            s1 += y
            s2 += y * cmath.exp(-1j * ph)
            im += y * cmath.exp(1j * ph)
    return db(abs(s2 / s1) ** 2) + ratio_db, db(abs(im / s2) ** 2)


print("weak tone 20 dB below the line; suppression relative to the line, and mirror line level")
for attack, decay in ((0.002, 0.05), (0.002, 0.3), (0.002, 2.0), (0.02, 0.02)):
    cells = []
    for df in (2, 10, 50, 200, 800):
        s, m = agc_trial(df, attack, decay)
        cells.append(f"{df} Hz: {s:+.2f}/{m:+.0f}")
    print(f"attack {attack*1e3:.0f} ms decay {decay*1e3:.0f} ms  " + "  ".join(cells))

head("E2. Unequal look weights left by gain pumping (gain linear in dB over the recovery)")
for D in (3, 6, 10, 20, 30, 40):
    q = D * math.log(10) / 10
    m1 = (1 - math.exp(-q)) / q
    m2 = (1 - math.exp(-2 * q)) / (2 * q)
    eff = m1 * m1 / m2
    print(f"gain swing {D:2d} dB: effective fraction of looks {eff:5.3f}; "
          f"noncoherent many-look loss {-5*math.log10(eff):4.2f} dB, "
          f"coherent-energy bound {-db(eff):4.2f} dB")

# ---------------------------------------------------------------- E3
head("E3. Software gain control in public web receivers (published source, simulated)")


def owrx_agc(x):
    """csdr Agc<float> with its default (fast) constants, applied to real SSB audio."""
    ref, att, dec, hang, alpha, beta, dt = 0.8, 0.1, 0.001, 200, 1.5, 0.005, 0.5
    gain, hc, sx, sv, clip, out = 1.0, 0, 0.0, 0.0, 0, []
    for v in x:
        if v:
            if abs(v) * gain / ref > 1:
                gain *= 1 - att
                hc = hang
            elif hc > 0:
                hc -= 1
            else:
                gain *= 1 + dec
        xk = sx + sv * dt
        rk = gain - xk
        sx = xk + alpha * rk
        sv += beta * rk / dt
        gain = min(65535.0, max(0.0, sx))
        y = v * gain
        if abs(y) > 1:
            clip += 1
            y = 1.0 if y > 0 else -1.0
        out.append(y)
    return out, clip / len(x)


def coherence(x, y, lo, hi, skip, guard=60):
    """Share of the output density at a frequency that is still the input there.

    A weak tone behaves like one more small component of the Gaussian input, so
    this share (magnitude-squared coherence) is its S/N0 change. Bias 1/segments.
    """
    sxx, syy, sxy, m = [0.0] * (NF // 2), [0.0] * (NF // 2), [0j] * (NF // 2), 0
    for s in range(2048, len(x) - NF, NF // 2):
        X = fft([complex(x[s + k] * WIN[k]) for k in range(NF)])
        Y = fft([complex(y[s + k] * WIN[k]) for k in range(NF)])
        for k in range(NF // 2):
            sxx[k] += abs(X[k]) ** 2
            syy[k] += abs(Y[k]) ** 2
            sxy[k] += Y[k] * X[k].conjugate()
        m += 1
    ks = [k for k in range(int(lo / BIN), int(hi / BIN) + 1) if abs(k * BIN - skip) > guard]
    return (sum(abs(sxy[k]) ** 2 / (sxx[k] * syy[k]) for k in ks) / len(ks),
            sum(syy[k] / sxx[k] for k in ks) / len(ks))


for ld in (None, 0, 10, 20, 30, 40):
    a = 0.0 if ld is None else math.sqrt(2) * 10 ** (ld / 20)
    base = [0.05 * (noise[n] + a * math.sin(2 * math.pi * 1500 * n / FS + .7)) for n in range(L)]
    y, clip = owrx_agc(base)
    c, g = coherence([0.05 * v for v in noise], y, 500, 2500, 1500)
    lab = "none" if ld is None else f"{ld:+d} dB"
    print(f"OpenWebRX SSB chain, line/noise {lab:>6s}: noise density gain {db(g):6.1f} dB, "
          f"weak-tone S/N0 change {db(c):+5.2f} dB, samples clipped {100*clip:.2f}%")

# ---------------------------------------------------------------- F
head("F. Reciprocal mixing, IC-7100 at 144 MHz (Farson table 19, 500 Hz bandwidth)")
N0 = -174 + 4.7
for off, rm in ((2, 73), (5, 77), (10, 83), (20, 89)):
    ln = -(rm + db(500))
    print(f"offset {off:2d} kHz: LO noise {ln:.0f} dBc/Hz; a carrier at "
          f"{N0 - ln:.0f} dBm equals the receiver noise density "
          f"(noise figure 4.7 dB, preamp on assumed); at -33 dBm the floor rises "
          f"{db(1 + 10**((-33 + ln - N0)/10)):.1f} dB")

head("G. Room between audio noise, converter noise and full scale")
for lvl in (-60, -50, -40, -30, -20):
    dens = lvl - db(2400)
    q16 = -98.1 - db(24000)
    cod = -89 - db(20000)
    print(f"noise {lvl} dBFS rms in 2400 Hz: density {dens:.1f} dBFS/Hz; above 16-bit "
          f"rounding {dens - q16:.0f} dB; above an 89 dB codec {dens - cod:.0f} dB; a steady "
          f"line clips at line/noise {-3 - lvl:+d} dB")

head("H. Radio notches against a 32-position grid")
for w in (67, 90, 121):
    for sp in (31.25, 62.5):
        print(f"-6 dB width {w} Hz, spacing {sp} Hz: about {w/sp:.1f} positions of 32, "
              f"{100*w/sp/32:.0f}% of a hopped message, erasure loss {-db(1 - w/sp/32):.2f} dB")
print("auto notch, 100 ms attack: share of each tone left after the attack time")
for T in (0.016, 0.064, 0.32, 1.28, 10):
    print(f"  tone {T:g} s: {100*max(0, T-0.1)/T:.0f}%")

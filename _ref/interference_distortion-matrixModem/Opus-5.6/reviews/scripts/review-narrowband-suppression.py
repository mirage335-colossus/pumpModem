#!/usr/bin/env python3
"""Theoretical reference values for review-narrowband-suppression.md.

Standard library only: python3 -I review-narrowband-suppression.py
All results are derived or simulated from idealised models (complex white
Gaussian noise, constant-amplitude lines). None is a measurement of a modem.
"""
import cmath, math, random

pi = math.pi
def db(x): return 10 * math.log10(x) if x > 0 else float("-inf")
def un(d): return 10 ** (d / 10)
def head(t): print("\n== " + t)

# ---------------------------------------------------------------- windows
def cosine(co):
    return lambda n, N: sum((-1) ** k * c * math.cos(2 * pi * k * n / N) for k, c in enumerate(co))
WIN = {
    "rectangular": cosine([1.0]),
    "sine": lambda n, N: math.sin(pi * (n + .5) / N),
    "Hann": cosine([.5, .5]),
    "Hamming": cosine([.54, .46]),
    "Blackman-Harris 4": cosine([.35875, .48829, .14128, .01168]),
}
N = 256
def resp(w, f):
    return abs(sum(w[n] * cmath.exp(-2j * pi * f * n / N) for n in range(N))) ** 2

head("A. Window figures, periodic, N=256 (compare Harris 1978 Table I)")
print("window              ENBW bins  loss dB  scallop dB  corr50%  net loss of 50%-overlapped energy sum dB")
W = {k: [f(n, N) for n in range(N)] for k, f in WIN.items()}
for k, w in W.items():
    s2 = sum(x * x for x in w); s1 = sum(w)
    enbw = N * s2 / s1 ** 2
    c = sum(w[n] * w[n + N // 2] for n in range(N // 2)) / s2
    eff = 2 / (1 + 2 * c * c)                   # effective looks per N samples
    print(f"{k:19s} {enbw:8.2f} {db(enbw):8.2f} {-db(resp(w,.5)/s1**2):10.2f} {c:9.3f} {db(enbw)-5*math.log10(eff):12.2f}")

head("B. Bins raised above the noise by one line midway between bins (count both sides, of 256)")
inrs = [15, 25, 35, 45, 60]
print("INR = line power x N / noise power per sample (matched rectangular bin), dB")
print("window              " + "".join(f"{i:>7d}" for i in inrs))
for k, w in W.items():
    s2 = sum(x * x for x in w)
    r = [resp(w, d + .5) / (N * s2) for d in range(-N // 2, N // 2)]
    print(f"{k:19s} " + "".join(f"{sum(un(i)*x > 1 for x in r):7d}" for i in inrs))
print("rectangular envelope: radius in bins = 10^(INR/20)/pi:",
      ", ".join(f"{i} dB {10**(i/20)/pi:.1f}" for i in inrs))

head("C. The same line seen with other transform lengths (steady line, white noise)")
print("A line L dB above a T-second bin is L-10log10(T/t) dB above a t-second bin")
for t in (.016, .032, .064, .128, .32, .5, 1.28):
    print(f"  25 dB at 64 ms -> {25+db(t/.064):5.1f} dB at {t*1000:6.0f} ms")
for bw in (8000, 2400):
    r = un(25) / (.064 * bw)
    print(f"  25 dB at 64 ms with noise {bw} Hz wide: line/total-noise {db(r):5.1f} dB,"
          f" unit-power scaling lowers noise and tone alike by {db(1+r):4.1f} dB")

# ------------------------------------------------- excision of bins
head("D. Fraction of spectrum zeroed: spread signal, and energy sum over many hops")
print("fraction   direct-sequence 1-f dB   hopping tone, zeros left in the sum 5log10(1-f) dB")
for f in (.01, 1/32, 2/32, 3/32, .1, .2, .5):
    print(f"{f:8.3f} {db(1-f):14.2f} {5*math.log10(1-f):26.2f}")

head("E. N-sigma threshold on Rayleigh magnitudes: clean-noise bins removed, and wanted tones removed")
def marcum(snr, thr, steps=4000):
    """P(|sqrt(snr)+CN(0,1)|^2 > thr) by Poisson mixture."""
    p, term, cdf_t, cdf = 0.0, math.exp(-snr), math.exp(-thr), math.exp(-thr)
    # P(Gamma(m+1) > thr) = sum_{j<=m} e^-thr thr^j/j!
    for m in range(steps):
        p += term * cdf
        term *= snr / (m + 1); cdf_t *= thr / (m + 1); cdf += cdf_t
        if m > snr + 20 * math.sqrt(snr + 1) + 50: break
    return min(p, 1.0)
mu, sd = math.sqrt(pi) / 2, math.sqrt(1 - pi / 4)   # |CN(0,1)|
print(" N   thr/noise dB  clean bins   P(tone bin removed) for tone SNR in that bin, dB:")
sn = (0, 3, 6, 10, 13, 16, 20)
print("                               " + "".join(f"{s:>8d}" for s in sn))
for ns in (2, 3, 4, 5, 6):
    t = (mu + ns * sd) ** 2
    print(f" {ns}   {db(t):8.2f}   {math.exp(-t):10.2e}    " + "".join(f"{marcum(un(s),t):8.3f}" for s in sn))
print("Tone SNR against transform length for a tone of 0 dB in a 32 ms bin that stays put:",
      ", ".join(f"{t*1000:.0f} ms {db(t/.032):.0f} dB" for t in (.032, .064, .32, 1.28)))

# ------------------------------------------------- estimated spectra
head("F. Reciprocal weighting from K independent looks per bin")
print("SMI mean loss (K-N+2)/(K+1), N=32 (full covariance):",
      ", ".join(f"K={K} {db((K-30)/(K+1)):.2f} dB" for K in (32, 61, 64, 128, 256)))
print("  K    diag. weights, coherent (K-2)/(K-1) dB   energy sum 5log10((K-2)/K) dB   cutoff rise at Pfa 1e-6, 1e-9 (one bin) dB")
for K in (4, 8, 16, 32, 61, 121, 256):
    row = [db(K * (p ** (-1 / K) - 1) / -math.log(p)) for p in (1e-6, 1e-9)]
    print(f"{K:4d} {db((K-2)/(K-1)):18.2f} {5*math.log10((K-2)/K):30.2f} {row[0]:24.2f} {row[1]:7.2f}")

head("G. Wanted tone included in its own reference: weight 1/(mean magnitude)")
print("p = share of the reference window holding the tone; power weight relative to a noise bin, dB")
ps = (1/32, .1, .165, .33, .66, 1.0)
print("tone/noise in bin  " + "".join(f"{p:8.3f}" for p in ps))
for s in (0, 6, 10, 15, 20, 25):
    print(f"{s:10d} dB      " + "".join(f"{-20*math.log10(1-p+p*math.sqrt(1+un(s))):8.2f}" for p in ps))
print("(approximation: tone+noise magnitude taken as sqrt(1+snr) noise units)")

head("H. Median along time as the floor: bias when a share p of looks is occupied (p<0.5, occupants above median)")
for p in (1/32, .1, .2, .3, .4, .45, .49):
    print(f"  p={p:5.3f}  median rises {db(-math.log(1-.5/(1-p))/math.log(2)):5.2f} dB")
print("  p>=0.5: the median is an occupied value; no bound from the noise")

# ------------------------------------------------- estimate and subtract
head("I. Estimate and subtract a line (ML / least squares, white noise)")
print("Residual energy after fitting m real parameters = m/2 noise units (one 1/T bin holds 1 unit), at high INR")
print("  phase+amplitude 1.0, plus frequency 1.5, plus chirp 2.0; so depth = INR(T) - 10log10(m/2)")
print("CRB frequency rms = sqrt(6/INR)/(2 pi T), INR = A^2 T/N0:")
for T in (.064, .32, 1.0, 4.0):
    i = un(25) * T / .064
    print(f"  T={T:5.3f} s, line 25 dB at 64 ms: INR {db(i):5.1f} dB, f rms {math.sqrt(6/i)/(2*pi*T):8.4f} Hz, depth bound (3 par.) {db(i/1.5):5.1f} dB")
print("Unmodelled linear drift r Hz/s: residual fraction = (pi r T^2)^2/180 (small angle, phase and slope removed)")
print("  longest T for a residual of -20 / -30 / -40 dB:")
for r in (.01, .1, 1, 10, 17, 50, 100):
    print(f"  r={r:6.2f}  " + "  ".join(f"{math.sqrt(math.sqrt(180*un(-d))/(pi*r)):7.3f} s" for d in (20, 30, 40)))
print("Phase noise: residual fraction = 1-exp(-var); rms phase for -20/-30/-40 dB:",
      ", ".join(f"{math.sqrt(-math.log(1-un(-d))):.4f} rad" for d in (20, 30, 40)))
print("Wanted tone of length D at the line's frequency inside a fit of length T keeps 1-D/T of its energy:")
print("  " + ", ".join(f"D/T={x}: {db(1-x):.2f} dB" for x in (.01, .05, .1, .25, .5, .9)))

# ------------------------------------------------- notch
head("J. One-pole notch H=(1-z0/z)/(1-k z0/z) at 8 kHz; energy of a tone kept (matched detector, dB)")
fs = 8000
def notch_keep(k, stages, D, f):
    n = int(round(D * fs)); x = [cmath.exp(2j * pi * f * i / fs) for i in range(n)]
    y = x
    for _ in range(stages):
        o, xp, yp = [], 0j, 0j
        for v in y:
            yp = v - xp + k * yp; xp = v; o.append(yp)
        y = o
    c = abs(sum(a * b.conjugate() for a, b in zip(y, x)) / n) ** 2
    return max(db(c), -60.0)
offs = (0, 5, 15.625, 31.25, 62.5, 125)
for k, st in ((.991 ** 1.5, 2), (.995, 1), (.999, 1), (.9999, 1)):
    print(f"k={k:.5f} stages {st}: 3 dB full width {(1-k)*fs/pi:6.1f} Hz per stage, time constant {1000/((1-k)*fs):6.1f} ms")
    for D in (.016, .032, .32, 1.28):
        print(f"   tone {D*1000:5.0f} ms  " + "  ".join(f"{o:g} Hz {notch_keep(k,st,D,o):6.1f}" for o in offs))

# ------------------------------------------------- ALE
head("K. Wiener line enhancer, L taps, one line of per-sample power ratio s: canceller residual 1/(1+Ls)^2")
for L in (16, 64, 256):
    print(f"  L={L:4d} " + "  ".join(f"s={s:+d} dB: {20*math.log10(1+L*un(s)):5.1f} dB" for s in (-20, -10, -2, 4, 10)))
print("  ideal static predictor only; LMS misadjustment, delay choice and drift are extra")

# ------------------------------------------------- sliding line
head("L. A fixed receiver-frequency line after Doppler correction")
print("JO-97 field track -601 to +419 Hz over the 61.44 s word: mean slope %.1f Hz/s" % (1020 / 61.44))
for r in (1, 17, 50):
    print(f"  r={r:3d} Hz/s: smear per look {r*.016:5.2f} Hz (16 ms) {r*.064:5.2f} Hz (64 ms) {r*.32:6.2f} Hz (320 ms) {r*1.28:6.2f} Hz (1.28 s);"
          f" equal-smear transform 1/sqrt(r) {1000/math.sqrt(r):5.0f} ms; time in a 31.25 Hz position {31.25/r:6.2f} s")

# ------------------------------------------------- cost
head("M. Arithmetic, 8 kHz complex stream, real flops/s, FFT = 5 N log2 N")
for n, h in ((512, 128), (512, 256), (2048, 1024), (8192, 4096)):
    print(f"  FFT-weight-IFFT N={n} hop={h}: {2*5*n*math.log2(n)*fs/h/1e6:6.2f} M, block delay {1000*n/fs:6.0f} ms")
for L in (64, 256):
    print(f"  complex LMS, {L} taps: {16*L*fs/1e6:6.2f} M (serial recursion)")
print(f"  one-pole complex notch: {16*fs/1e6:6.2f} M per line (serial recursion)")

# ------------------------------------------------- residual window loss of block excision
head("A2. Loss left after 50% overlap without a synthesis window, wanted signal despread coherently")
print("window              add shifted copies dB   keep middle half of each block dB")
for k, w in W.items():
    a = [w[n] + w[n + N // 2] for n in range(N // 2)]; m = w[N // 4: 3 * N // 4]
    g = lambda c: db(sum(x * x for x in c) * len(c) / sum(c) ** 2)
    print(f"{k:19s} {g(a):14.2f} {g(m):28.2f}")

# ------------------------------------------------- shared reference
head("F2. Looks that share one floor estimate: uncentred sum has variance factor 1 + m/K")
for m, K in ((5, 30), (10, 30), (60, 60), (60, 600)):
    print(f"  m={m:3d} looks scored against one K={K} look reference: {-5*math.log10(1+m/K):5.2f} dB")

# ------------------------------------------------- Monte Carlo check
head("N. Simulated: 192 hops on 32 positions, 10 looks each, uncentred energy sum, one steady line")
random.seed(1)
def cn(): return complex(random.gauss(0, math.sqrt(.5)), random.gauss(0, math.sqrt(.5)))
def trial(snr, b2, mode, K, hops=192, looks=10, pos=32, line=7):
    a, b = math.sqrt(un(snr)) if snr is not None else 0, math.sqrt(b2)
    ref = [random.gammavariate(K, 1 / K) for _ in range(pos)]
    ref[line] = 1 + b2 + random.gauss(0, math.sqrt((1 + 2 * b2) / K))
    s = 0
    for _ in range(hops):
        q = random.randrange(pos); ph = cmath.exp(2j * pi * random.random())
        bad = b2 > 0 and q == line
        if bad and mode in ("zero", "fill"):
            s += looks if mode == "fill" else 0
            continue
        for _ in range(looks):
            x = abs(cn() + a * ph + (b if q == line else 0)) ** 2
            s += x / ref[q] if mode == "weight" else x
    return s
def dstat(b2, mode, K=60, n=600, snr=-6):
    z = [trial(None, b2, mode, K) for _ in range(n)]; y = [trial(snr, b2, mode, K) for _ in range(n)]
    m0 = sum(z) / n; m1 = sum(y) / n; v = sum((q - m0) ** 2 for q in z) / (n - 1)
    return (m1 - m0) / math.sqrt(v)
base = math.sqrt(1920) * un(-6)
print(f"  ideal clean deflection {base:.2f}; tone 6 dB below noise per look; dB of tone level relative to ideal")
for inr in (None, 15, 25, 40):
    b2 = 0 if inr is None else un(inr); out = []
    for m, K in (("raw", 60), ("weight", 60), ("weight", 600), ("zero", 60), ("fill", 60)):
        d = dstat(b2, m, K)
        out.append(f"{m}{K if m=='weight' else ''} " + ("lost" if d < 1.5 else f"{10*math.log10(d/base):+.1f}"))
    print("  line", "none " if inr is None else f"{inr} dB", " | ".join(out))
print("  zero = hits on the line position score 0; fill = they score the noise mean. 600 trials, about +/-0.2 dB.")
print("  Leakage to other positions is not modelled, and the receiver's own row centring is not modelled.")

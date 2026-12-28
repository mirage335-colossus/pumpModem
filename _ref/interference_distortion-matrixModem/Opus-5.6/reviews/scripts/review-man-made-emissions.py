#!/usr/bin/env python3
"""Arithmetic behind review-man-made-emissions.md. Standard library only.
Run with: python3 -I review-man-made-emissions.py
Every input is either a figure quoted in the review from a named source or a
declared example. Every output is derived, not measured."""
import csv, math, os, statistics as st

def h(t): print("\n== " + t)

h("1. Switching-supply line at harmonic n: drift seen in a receiver")
# Espin-Delgado 2020: 47 -> 45 kHz during 60 min warm-up.
# Clemson 2017 (Singh) 31 h record: 35..40 kHz.
f0, f1, T = 47e3, 45e3, 3600.0
print("fractional shift %.2f %%; mean rate at fundamental %.2f Hz/s"
      % (100*(f1-f0)/f0, (f1-f0)/T))
print("RF MHz | n | total shift kHz | mean drift Hz/s | s to cross 3 kHz | Hz moved in 1.28 s")
for rf in (0.1375e6, 1.9e6, 7.1e6, 14.1e6, 50e6, 145e6):
    n = rf/f1; r = abs(f1-f0)*n/T
    print("%8.4f | %5d | %8.0f | %8.1f | %7.1f | %7.1f"
          % (rf/1e6, round(n), abs(f1-f0)*n/1e3, r, 3000/r, r*1.28))

h("2. Lamp whose switching frequency sweeps inside every half mains cycle")
# Singh 2017 Fig. 3.1, read from plot: about 40 to 70 kHz in about 3 ms.
lo, hi, dt = 40e3, 70e3, 3e-3
rate = (hi-lo)/dt
print("sweep rate at fundamental %.1f MHz/s" % (rate/1e6))
for rf in (0.1375e6, 1.9e6, 7.1e6, 14.1e6):
    n = max(1, round(rf/55e3)); t = 3000/(n*rate)
    print("%7.4f MHz n=%d: 3 kHz crossed in %.1f us; filter rise time 1/B = 333 us -> %s"
          % (rf/1e6, n, t*1e6, "looks like an impulse" if t < 333e-6 else "resolved chirp"))

h("3. Deliberate frequency jitter (TinySwitch-III: 132 kHz, 8 kHz p-p, 1 kHz rate)")
print("RF MHz | n | swept width kHz | 1 kHz lines in it | mean power per line, dB below unjittered line")
for rf in (1.9e6, 7.1e6, 14.1e6, 28e6):
    n = round(rf/132e3); w = 8.0*n
    print("%5.1f | %3d | %6.0f | %5.0f | %5.1f" % (rf/1e6, n, w, w, 10*math.log10(w)))
print("(flat-spread approximation; lines exist only while the modulation is periodic)")

h("4. Spread-spectrum clock, assumed 0.5 % down-spread at 33 kHz")
for rf in (50e6, 145.9e6, 435.1e6):
    w = 0.005*rf; k = w/33e3
    print("%6.1f MHz: width %.0f kHz, %.0f lines 33 kHz apart, about %.0f dB below the unspread line; "
          "chance one falls in 3 kHz about %.0f %%" % (rf/1e6, w/1e3, k, 10*math.log10(k), 100*3/33))

h("5. Optimiser carriers: offset from the 200 kHz grid (KA7OEI)")
s = 199990.1
print("spacing error %.1f ppm" % (1e6*(s-2e5)/2e5))
for n in (36, 71, 144):
    print("n=%d: %.4f MHz, %.0f Hz below grid" % (n, n*s/1e6, n*(2e5-s)))
print("500 Hz spread at 7.2 MHz = %.0f ppm full width" % (500/7.2))

h("6. Gap-noise burst inside 16, 20, 32, 50 and 64 ms looks (no taper)")
# Example: one 4 ms burst per half cycle (Hodge 1995 Fig. 2.6, read from plot).
def frac(win, half, burst, steps=2000):
    v = []
    for i in range(steps):
        t0 = half*i/steps; e = 0.0; k = -1
        while k*half < t0+win:
            a, b = max(t0, k*half), min(t0+win, k*half+burst)
            e += max(0.0, b-a); k += 1
        v.append(e/win)
    return min(v), max(v)
for hz in (50, 60):
    for w in (16, 20, 32, 50, 64):
        a, b = frac(float(w), 500.0/hz, 4.0)
        print("%d Hz mains, %2d ms look: burst share %.2f..%.2f, energy ripple %.1f dB if bursts dominate"
              % (hz, w, a, b, 10*math.log10(b/a)))

h("7. Impulse occupancy after a narrow filter")
for hz, half in ((50, 10.0), (60, 25/3)):
    for B in (3000, 500, 62.5):
        print("%d Hz mains, 7 pulses per half cycle, B=%g Hz: ringing 1/B=%.2f ms, occupied share %.0f %%"
              % (hz, B, 1e3/B, 100*min(1, 7*1e3/B/half)))

h("8. Gap-noise amplitude against bandwidth (Hodge 1995, Table 4.1)")
for b, m in ((10, 10.2), (30, 19.7), (100, 30.1), (300, 37.1)):
    print("3->%d kHz: measured %.1f dB; 20 log = %.1f; 10 log = %.1f"
          % (b, m, 20*math.log10(b/3), 10*math.log10(b/3)))

h("9. Occupied-channel share: LOFAR surveys, 0.76 kHz by 1 s cells")
for name, p in (("30-78 MHz", .018), ("115-163 MHz", .032)):
    print("%s: %.1f %% of cells; at least one of 4 cells spanning 3 kHz if independent %.0f %%"
          % (name, 100*p, 100*(1-(1-p)**4)))

h("10. Starlink v1 narrow line at a small station")
# Di Vruno 2023: up to about 500 Jy averaged over 12.2 kHz at 175 MHz.
S = 500e-26*12.2e3
for g in (0, 12):
    lam = 3e8/175e6; p = S*lam**2/(4*math.pi)*10**(g/10)
    pd = 10*math.log10(p)+30
    for t in (600,):
        n0 = 10*math.log10(1.380649e-23*t)+30
        print("gain %d dBi: %.1f dBm, C/N0 %.1f dB-Hz at %d K; in 15.6 Hz %.1f dB"
              % (g, pd, pd-n0, t, pd-n0-10*math.log10(15.625)))

h("11. Stability of the bright lines in the 28 December 2026 field files")
base = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "..",
    "satellite", "Astra-6.3", "measurements", "cedar-park-matrix-20261228", "analysis")
for f in ("JO97-stripe.tsv", "TO108-stripe.tsv"):
    rows = list(csv.DictReader(open(os.path.join(base, f)), delimiter="\t"))
    t = [float(r["relative_s"]) for r in rows]; g = [float(r["ground_Hz"]) for r in rows]
    m = st.median(g); keep = [(a, b) for a, b in zip(t, g) if abs(b-m) < 50]
    tb = st.fmean(a for a, _ in keep); gb = st.fmean(b for _, b in keep)
    sl = sum((a-tb)*(b-gb) for a, b in keep)/sum((a-tb)**2 for a, _ in keep)
    q = st.quantiles([b for _, b in keep], n=4)
    res = st.pstdev([b-gb-sl*(a-tb) for a, b in keep])
    print("%s: %d rows, %d within 50 Hz of the median %.0f; span %.0f s; quartiles %.0f..%.0f; "
          "slope %.3f Hz/s (%.4f ppm/min); residual sd %.1f Hz; median peak %.1f dB"
          % (f, len(rows), len(keep), m, max(t)-min(t), q[0], q[2], sl, sl*60/m*1e6, res,
             st.median(float(r["peak_over_median_dB"]) for r in rows)))
    print("   standard error of the slope %.3f Hz/s" % (res/math.sqrt(sum((a-tb)**2 for a, _ in keep))))
print("A free-running supply harmonic drifting at the rate in section 1 would move %.0f Hz in 60 s at 145.9 MHz"
      % ((47e3-45e3)/3600/45e3*145.9e6*60))

h("12. Mains comb in the audio band, dwell in a transform bin")
for hz, sd in ((50, .0188), (60, .0178)):
    for f in (300, 1000, 3000):
        n = round(f/hz); print("%d Hz grid, near %d Hz: n=%d, wander sd %.2f Hz; a bin of 1/T equal to 4 sd needs T=%.1f s"
              % (hz, f, n, n*sd, 1/(4*n*sd)))
for hz in (50, 60):
    print("%d Hz grid: lines in 2.0 kHz of audio: %d (all), %d (every second)" % (hz, 2000//hz, 2000//(2*hz)))

h("13. Is the bright line a pure carrier? Scatter of the 1 Hz-grid peak at an unchanged dial")
for f in ("JO97-stripe.tsv", "TO108-stripe.tsv"):
    rows = list(csv.DictReader(open(os.path.join(base, f)), delimiter="\t"))
    m = st.median(float(r["ground_Hz"]) for r in rows)
    groups, d2, last = {}, [], None
    for r in rows:
        g, dial = float(r["ground_Hz"]), r["dial_Hz"]
        if abs(g-m) >= 50: last = None; continue
        groups.setdefault(dial, []).append(g)
        if last and last[0] == dial: d2.append((g-last[1])**2)
        last = (dial, g)
    ss = sum(sum((x-st.fmean(v))**2 for x in v) for v in groups.values() if len(v) > 1)
    df = sum(len(v)-1 for v in groups.values() if len(v) > 1)
    print("%s: within-dial sd %.1f Hz (%d degrees of freedom); rms step between neighbours %.1f Hz (%d pairs)"
          % (f, math.sqrt(ss/df), df, math.sqrt(st.fmean(d2)), len(d2)))
print("rms step / sqrt(2) equal to the sd means the scatter is independent between half-second windows.")

h("14. Width of the JO-97 line in the second listening clip, against a pure stepped tone")
import cmath, random, struct, wave
def fft(x):
    n = len(x)
    if n == 1: return x
    e, o, r = fft(x[0::2]), fft(x[1::2]), [0]*n
    for k in range(n//2):
        t = cmath.exp(-2j*math.pi*k/n)*o[k]; r[k], r[k+n//2] = e[k]+t, e[k]-t
    return r
def width(x, sr, label, N=8192):
    win = [.5-.5*math.cos(2*math.pi*i/N) for i in range(N)]
    acc = [0.0]*201; used = 0; prev = None
    for s in range(0, len(x)-N, N):
        P = [abs(v)**2 for v in fft([x[s+i]*win[i] for i in range(N)])[:N//2]]
        lo, hi = int(250*N/sr), int(3500*N/sr)
        k = max(range(lo, hi), key=P.__getitem__)
        ok = prev is not None and abs(k-prev)*sr/N < 60; prev = k
        if not ok: continue
        used += 1; tot = sum(P[k-20:k+21])
        for j in range(-100, 101):
            if 0 <= k+j < len(P): acc[j+100] += P[k+j]/tot
    nb = st.median(acc[:35]+acc[-35:]); sig = [max(0.0, a-nb) for a in acc]
    tot = sum(sig[60:141]); b = sr/N
    share = lambda m: 100*sum(sig[100-m:101+m])/tot
    print("%s: %d windows, bin %.2f Hz; share of line power within +-%.0f Hz %.0f %%, +-%.0f Hz %.0f %%, +-%.0f Hz %.0f %%"
          % (label, used, b, 2*b, share(2), 7*b, share(7), 14*b, share(14)))
clip = os.path.join(base, "..", "captures", "JO-97-KD5OH-034801-UTC.wav")
w = wave.open(clip); sr, ch = w.getframerate(), w.getnchannels()
x = struct.unpack("<%dh" % (w.getnframes()*ch), w.readframes(w.getnframes()))[::ch]
width(x, sr, "recording")
random.seed(1); ph = 0.0; y = []
for i in range(len(x)):
    ph += 2*math.pi*(1770+28*(i//(2*sr)))/sr
    y.append(math.sin(ph)+random.gauss(0, 1.0))
width(y, sr, "control: pure tone stepped 28 Hz every 2 s in white noise")
print("The control copies the size and spacing of the logged dial steps (26 to 33 Hz about every 2 s), not their exact times.")

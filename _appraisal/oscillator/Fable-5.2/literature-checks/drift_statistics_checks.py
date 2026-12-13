#!/usr/bin/env python3
"""Theoretical checks for the oscillator stability-statistics review.

Run:  python3 -I drift_statistics_checks.py > drift_statistics_checks.out.txt

Standard library only.  Every block is a THEORETICAL calculation or a small
Monte Carlo of an idealised model.  None of it is a measurement of hardware.
Assumptions are stated per block.  Results are quoted in
_ref/oscillator/Fable-5.2/reviews/review-stability-statistics-and-drift-search.md
and marked [derived] there.
"""
import cmath
import math
import random

random.seed(20261212)


def db(x):
    return 10.0 * math.log10(x)


# ---------------------------------------------------------------------------
# Block 1.  Coherent matched filter against an uncompensated LINEAR drift.
# Model: unit tone whose frequency moves linearly by B bins (bin = 1/T) across
# a rectangular-window coherent integration of length T; the receiver tries
# constant-frequency trials only and keeps the best one.  No noise, no fading.
# Gain(delta) = | int_{-1/2}^{1/2} exp(j(pi*B*t^2 - 2*pi*delta*t)) dt |^2 .
# ---------------------------------------------------------------------------
def chirp_gain(B, delta, n=2000):
    # composite Simpson on [-1/2, 1/2]
    h = 1.0 / n
    acc = 0j
    for i in range(n + 1):
        t = -0.5 + i * h
        w = 1 if i in (0, n) else (4 if i % 2 else 2)
        acc += w * cmath.exp(1j * (math.pi * B * t * t - 2 * math.pi * delta * t))
    val = acc * h / 3.0
    return abs(val) ** 2


print("Block 1: coherent constant-frequency trial vs linear drift of B bins over T")
print("  B = fdot*T^2 (total frequency change during T, in units of 1/T)")
print("  columns: B, loss at centre trial [dB], loss at best trial [dB], small-B approx (pi^2 B^2/180 in power) [dB]")
for B in (0.25, 0.5, 1.0, 1.5, 2.0, 3.0, 4.0, 6.0, 8.0, 16.0):
    g0 = chirp_gain(B, 0.0)
    best = g0
    steps = 40
    for k in range(-steps, steps + 1):
        d = (B / 2.0) * k / steps
        g = chirp_gain(B, d, n=800)
        if g > best:
            best = g
    approx = 1.0 - (math.pi ** 2) * B * B / 180.0
    approx_db = db(approx) if approx > 0 else float("nan")
    print("  %5.2f  %7.3f  %7.3f  %7.3f" % (B, db(g0), db(best), approx_db))
print()

# ---------------------------------------------------------------------------
# Block 2.  Noncoherent sum of many short coherent segments in ONE constant
# frequency bin while the tone walks W bins (bin = 1/Tc) across the whole sum.
# Limit of many segments, negligible chirp inside a segment, rectangular
# window, bin centred on the mid frequency.  Mean signal power retained
# = (1/W) * int_{-W/2}^{W/2} sinc^2(x) dx .  This is signal power only; the
# detection-SNR consequence depends on the noncoherent combining law.
# ---------------------------------------------------------------------------
def sinc2(x):
    if abs(x) < 1e-12:
        return 1.0
    return (math.sin(math.pi * x) / (math.pi * x)) ** 2


def mean_sinc2(W, n=4000):
    h = W / n
    acc = 0.0
    for i in range(n + 1):
        x = -W / 2.0 + i * h
        w = 1 if i in (0, n) else (4 if i % 2 else 2)
        acc += w * sinc2(x)
    return acc * h / 3.0 / W


print("Block 2: noncoherent sum in one fixed bin while the tone walks W bins")
print("  columns: W, mean retained signal power, loss [dB]")
for W in (0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0):
    m = mean_sinc2(W)
    print("  %5.2f  %6.4f  %7.3f" % (W, m, db(m)))
print()

# ---------------------------------------------------------------------------
# Block 3.  Gaussian "worst of n windows" multipliers (union bound).
# If one window statistic X is zero-mean Gaussian with standard deviation s,
# then P(max over n windows of |X| > k*s) <= n*erfc(k/sqrt(2)) for ANY
# dependence between windows.  Solve n*erfc(k/sqrt(2)) = p for k.
# With X = (ybar_{k+1} - ybar_k), s = sqrt(2)*sigma_y(tau) EXACTLY by the
# definition of the Allan variance, so the bound on the tau-averaged
# two-sample frequency step is k*sqrt(2)*sigma_y(tau).  Gaussianity and
# stationarity are ASSUMPTIONS; jumps and thermal transients violate them.
# ---------------------------------------------------------------------------
def k_for(n, p):
    lo, hi = 0.0, 20.0
    for _ in range(200):
        mid = 0.5 * (lo + hi)
        if n * math.erfc(mid / math.sqrt(2.0)) > p:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi)


print("Block 3: Gaussian union-bound multiplier k with n*erfc(k/sqrt2) = p")
print("  bound on |ybar_{k+1}-ybar_k| over n windows = k*sqrt(2)*sigma_y(tau)")
print("  columns: n, k(p=0.1), k(p=0.01), k(p=0.001), and k*sqrt2 for p=0.01")
for n in (1, 10, 100, 1000, 10000, 100000, 1000000):
    ks = [k_for(n, p) for p in (0.1, 0.01, 0.001)]
    print("  %8d  %5.2f  %5.2f  %5.2f   %5.2f" % (n, ks[0], ks[1], ks[2], ks[1] * math.sqrt(2.0)))
print()

# ---------------------------------------------------------------------------
# Block 4.  Random-walk FM (frequency = Wiener process, variance rate q).
# (a) check sigma_y^2(tau) = q*tau/3, i.e. sd of the INSTANTANEOUS frequency
#     increment over tau is sqrt(3)*sigma_y(tau), and sd of the tau-AVERAGED
#     adjacent difference is sqrt(2)*sigma_y(tau);
# (b) sliding-window maximum of |f(t+tau)-f(t)| over a record T, in units of
#     sqrt(q*tau), as median and 99 % quantile over trials.
# Pure RWFM only; no drift, no flicker, no jumps.
# ---------------------------------------------------------------------------
print("Block 4: random-walk FM (Wiener frequency), unit variance rate q = 1")
m = 32  # samples per tau
tau = 1.0
dt = tau / m
sd = math.sqrt(dt)

# (a) Allan variance check
trials = 4000
acc = 0.0
for _ in range(trials):
    f = 0.0
    s1 = 0.0
    s2 = 0.0
    for i in range(2 * m):
        f += random.gauss(0.0, sd)
        if i < m:
            s1 += f
        else:
            s2 += f
    d = (s2 - s1) / m
    acc += d * d
avar = 0.5 * acc / trials
print("  (a) simulated AVAR(tau)/(q*tau) = %.4f   theory 1/3 = %.4f" % (avar, 1.0 / 3.0))
print("      => sd[f(t+tau)-f(t)] = sqrt(3)*sigma_y(tau);  sd[ybar2-ybar1] = sqrt(2)*sigma_y(tau)")

# (b) sliding-window maximum increment
print("  (b) max over record of |f(t+tau)-f(t)| / sqrt(q*tau)")
print("      columns: T/tau, trials, median, 90 %, 99 %, then union-bound k for")
print("      (n=T/tau,p=0.1) (n=m*T/tau,p=0.1) (n=T/tau,p=0.01) (n=m*T/tau,p=0.01), then sqrt(2 ln(T/tau))")
for ratio, ntr in ((10, 4000), (100, 2000), (1000, 1000)):
    n = ratio * m
    maxima = []
    for _ in range(ntr):
        path = [0.0] * (n + 1)
        f = 0.0
        for i in range(1, n + 1):
            f += random.gauss(0.0, sd)
            path[i] = f
        mx = 0.0
        for i in range(0, n + 1 - m):
            a = abs(path[i + m] - path[i])
            if a > mx:
                mx = a
        maxima.append(mx)
    maxima.sort()

    def qtl(p):
        return maxima[min(len(maxima) - 1, int(p * len(maxima)))]

    print("      %5d  %5d  %5.2f  %5.2f  %5.2f   %5.2f  %5.2f  %5.2f  %5.2f   %5.2f" % (
        ratio, ntr, qtl(0.5), qtl(0.9), qtl(0.99),
        k_for(ratio, 0.1), k_for(ratio * m, 0.1),
        k_for(ratio, 0.01), k_for(ratio * m, 0.01), math.sqrt(2.0 * math.log(ratio))))
print()

# ---------------------------------------------------------------------------
# Block 5.  RMS "secant" slew at aperture tau, defined as
# (ybar_{k+1}-ybar_k)/tau, equals sqrt(2)*sigma_y(tau)/tau for every noise
# type (definition of AVAR).  Scaling with aperture per power-law type:
#   white FM   sigma_y ~ tau^-1/2  -> slew ~ tau^-3/2
#   flicker FM sigma_y ~ tau^0     -> slew ~ tau^-1
#   RW FM      sigma_y ~ tau^+1/2  -> slew ~ tau^-1/2
#   linear drift D: sigma_y = D*tau/sqrt2 -> slew = D (aperture independent)
# Table: factor by which the RMS secant slew at a short aperture exceeds the
# RMS secant slew at a long aperture.
# ---------------------------------------------------------------------------
print("Block 5: ratio RMS slew(short aperture)/RMS slew(long aperture)")
print("  columns: short[s], long[s], white FM, flicker FM, random-walk FM, linear drift")
for short, long_ in ((1.0, 10.0), (1.0, 60.0), (1.0, 600.0), (10.0, 3600.0)):
    r = long_ / short
    print("  %6.0f  %6.0f  %9.1f  %9.1f  %9.2f  %5.1f" % (short, long_, r ** 1.5, r, r ** 0.5, 1.0))
print()

# ---------------------------------------------------------------------------
# Block 6.  Coherence of a coherent integration under WHITE FM (phase is a
# Wiener process), from <C^2(T)> = (2/T) int_0^T (1-t/T) exp(-D(t)/2) dt with
# phase structure function D(t) = (2 pi nu0)^2 t^2 sigma_y^2(t).
# Closed form: <C^2> = 2(exp(-x) + x - 1)/x^2, x = 2 pi^2 nu0^2 T^2 sigma_y^2(T)
#            = u^2/2 with u = 2 pi nu0 T sigma_y(T) [rad].
# No frequency re-fit is assumed (frequency offset known exactly).
# ---------------------------------------------------------------------------
print("Block 6: white-FM coherence, u = 2*pi*nu0*T*sigma_y(T) [rad]")
print("  columns: u, <C^2>, power loss [dB]")
for u in (0.25, 0.5, 1.0, 1.5, 2.0, 3.0, 4.0):
    x = u * u / 2.0
    c2 = 2.0 * (math.exp(-x) + x - 1.0) / (x * x)
    print("  %4.2f  %6.4f  %7.3f" % (u, c2, db(c2)))
print()

# ---------------------------------------------------------------------------
# Block 7.  Random-walk FM with the best CONSTANT-frequency trial removed.
# Model: frequency (Hz) is a Wiener process with variance rate qf; coherent
# integration of length T; the receiver takes the best constant-frequency
# trial on a fine grid (1/8 bin).  Parameter u = 2*pi*nu0*T*sigma_y(T) [rad],
# with qf*T = 3*(nu0*sigma_y(T))^2 for pure RWFM.  Reports mean retained
# power and the 10 % quantile (a "bad draw").  Monte Carlo, modest size.
# ---------------------------------------------------------------------------
print("Block 7: random-walk FM, best constant-frequency trial, u = 2*pi*nu0*T*sigma_y(T)")
print("  columns: u, mean power retained, mean loss [dB], 10 % quantile loss [dB]")
N = 128
grid = [k / 8.0 for k in range(-32, 33)]  # +-4 bins
for u in (0.5, 1.0, 2.0, 4.0, 8.0):
    # nu0*sigma_y(T) in Hz with T = 1:  u/(2 pi);  qf = 3*(u/(2 pi))^2
    qf = 3.0 * (u / (2.0 * math.pi)) ** 2
    sdf = math.sqrt(qf / N)
    gains = []
    for _ in range(400):
        f = 0.0
        ph = 0.0
        phases = []
        for i in range(N):
            f += random.gauss(0.0, sdf)
            ph += 2.0 * math.pi * f / N
            phases.append(ph)
        best = 0.0
        for d in grid:
            acc = 0j
            w = 2.0 * math.pi * d / N
            for i in range(N):
                acc += cmath.exp(1j * (phases[i] - w * i))
            g = abs(acc / N) ** 2
            if g > best:
                best = g
        gains.append(best)
    gains.sort()
    mean = sum(gains) / len(gains)
    q10 = gains[int(0.1 * len(gains))]
    print("  %4.1f  %6.4f  %7.3f  %7.3f" % (u, mean, db(mean), db(q10)))
print()

# ---------------------------------------------------------------------------
# Block 7b.  WHITE FM (phase = Wiener process) with the best constant-
# frequency trial, same receiver as Block 7.  Phase structure function at T
# is u^2 with u = 2*pi*nu0*T*sigma_y(T).  Compare with Block 6 (no re-fit).
# ---------------------------------------------------------------------------
print("Block 7b: white FM, best constant-frequency trial, u = 2*pi*nu0*T*sigma_y(T)")
print("  columns: u, mean power retained, mean loss [dB], 10 % quantile loss [dB]")
for u in (0.5, 1.0, 2.0, 4.0):
    sdp = u / math.sqrt(N)
    gains = []
    for _ in range(400):
        ph = 0.0
        phases = []
        for i in range(N):
            ph += random.gauss(0.0, sdp)
            phases.append(ph)
        best = 0.0
        for d in grid:
            acc = 0j
            w = 2.0 * math.pi * d / N
            for i in range(N):
                acc += cmath.exp(1j * (phases[i] - w * i))
            g = abs(acc / N) ** 2
            if g > best:
                best = g
        gains.append(best)
    gains.sort()
    mean = sum(gains) / len(gains)
    q10 = gains[int(0.1 * len(gains))]
    print("  %4.1f  %6.4f  %7.3f  %7.3f" % (u, mean, db(mean), db(q10)))
print()

# ---------------------------------------------------------------------------
# Block 8.  Piecewise-linear (chord) trajectory under random-walk FM.
# If the frequency at both ends of a segment of length L is known exactly and
# the trajectory is modelled as the straight chord, the frequency error is a
# Brownian bridge and the accumulated phase error at the end of the segment
# has variance (2 pi)^2 * qf * L^3 / 12.  With qf*L = 3*(nu0*sigma_y(L))^2
# this is rms phase = pi*nu0*L*sigma_y(L) rad.  Monte Carlo check of 1/12.
# ---------------------------------------------------------------------------
print("Block 8: chord (piecewise-linear) model under random-walk FM")
N = 256
tr = 20000
acc = 0.0
sdw = math.sqrt(1.0 / N)
for _ in range(tr):
    path = [0.0]
    f = 0.0
    for i in range(N):
        f += random.gauss(0.0, sdw)
        path.append(f)
    end = path[-1]
    integ = 0.0
    for i in range(N + 1):
        bridge = path[i] - end * i / N
        w = 0.5 if i in (0, N) else 1.0
        integ += w * bridge / N
    acc += integ * integ
print("  Var[int bridge]/(q L^3) simulated = %.4f   theory 1/12 = %.4f" % (acc / tr, 1.0 / 12.0))
print("  => rms end-of-segment phase error = pi*nu0*L*sigma_y(L) rad (pure RWFM, exact end frequencies)")

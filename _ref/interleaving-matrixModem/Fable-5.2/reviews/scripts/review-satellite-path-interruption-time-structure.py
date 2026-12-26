#!/usr/bin/env python3
"""Theoretical arithmetic for review-satellite-path-interruption-time-structure.md.

Standard library only.  Run:  python3 -I review-satellite-path-interruption-time-structure.py

Everything printed here is [derived]: geometry and closed-form fading laws
evaluated from stated inputs.  Nothing here is a measurement.

Assumptions (stated again in each section):
  * spherical Earth, radius 6371.0 km, GM = 398600.4418 km^3/s^2;
  * circular orbits; Earth rotation ignored (changes pass times by a few
    per cent; it does not change the ordering of any figure);
  * the ionosphere is a thin shell at 350 km;
  * "overhead" means the ground track passes through the station.
"""

import math

RE = 6371.0
MU = 398600.4418
SHELL = 350.0
ALTS = (500.0, 800.0, 1340.0)


def period_s(h):
    r = RE + h
    return 2.0 * math.pi * math.sqrt(r ** 3 / MU)


def gamma_of_elev(h, elev_deg):
    """Earth-central angle (rad) between station and sub-satellite point."""
    e = math.radians(elev_deg)
    return math.acos(RE / (RE + h) * math.cos(e)) - e


def elev_of_gamma(h, g):
    """Elevation (deg) for a central angle g (rad)."""
    r = RE + h
    return math.degrees(math.atan2(math.cos(g) - RE / r, math.sin(g)))


def slant_range(h, g):
    r = RE + h
    return math.sqrt(RE * RE + r * r - 2.0 * RE * r * math.cos(g))


def time_above(h, gmin, elev_deg):
    """Seconds a pass with closest central angle gmin spends above elev."""
    g = gamma_of_elev(h, elev_deg)
    if g <= gmin:
        return 0.0
    w = 2.0 * math.pi / period_s(h)
    return 2.0 * math.acos(math.cos(g) / math.cos(gmin)) / w


def gmin_for_max_elev(h, emax_deg):
    return gamma_of_elev(h, emax_deg)


def hdr(title):
    print()
    print("=" * 78)
    print(title)
    print("=" * 78)


# ---------------------------------------------------------------------------
hdr("1. Orbit period, horizon distance and longest eclipse")
print("Circular orbit.  Eclipse: cylindrical shadow, Sun in the orbit plane")
print("(the longest case); eclipse fraction = asin(Re/r)/pi.")
print(f"{'h km':>7} {'period min':>11} {'horizon central angle deg':>26} "
      f"{'max eclipse min':>16} {'eclipse share %':>16}")
for h in (500.0, 600.0, 800.0, 1175.0, 1340.0, 1450.0, 1511.0):
    T = period_s(h)
    g0 = math.degrees(gamma_of_elev(h, 0.0))
    frac = math.asin(RE / (RE + h)) / math.pi
    print(f"{h:7.0f} {T/60:11.2f} {g0:26.2f} {frac*T/60:16.1f} {frac*100:16.1f}")

# ---------------------------------------------------------------------------
hdr("2. Time above an elevation threshold, by maximum elevation of the pass")
print("Minutes above 0, 5, 10, 20, 30 deg; then the share of the above-horizon")
print("time that lies below 5, 10 and 20 deg.")
for h in ALTS:
    print(f"\n  altitude {h:.0f} km, period {period_s(h)/60:.1f} min")
    print(f"  {'max el':>7} {'>0':>6} {'>5':>6} {'>10':>6} {'>20':>6} {'>30':>6}"
          f" {'<5 %':>6} {'<10 %':>6} {'<20 %':>6}")
    for emax in (90.0, 60.0, 45.0, 30.0, 20.0, 15.0, 10.0, 5.0):
        gm = gmin_for_max_elev(h, emax)
        t = [time_above(h, gm, e) / 60.0 for e in (0.0, 5.0, 10.0, 20.0, 30.0)]
        t0 = t[0]
        shares = [100.0 * (1.0 - t[i] / t0) for i in (1, 2, 3)]
        print(f"  {emax:7.0f} {t[0]:6.1f} {t[1]:6.1f} {t[2]:6.1f} {t[3]:6.1f} {t[4]:6.1f}"
              f" {shares[0]:6.0f} {shares[1]:6.0f} {shares[2]:6.0f}")

# ---------------------------------------------------------------------------
hdr("3. All passes together: distribution of maximum elevation and of time")
print("Assumption: the closest-approach central angle of a pass is uniformly")
print("distributed between 0 and the horizon angle (ground tracks cross the")
print("station's neighbourhood evenly).  A fair approximation at latitudes well")
print("below the orbit inclination; near the inclination limit low passes are")
print("commoner still.")
N = 20000
for h in ALTS:
    g0 = gamma_of_elev(h, 0.0)
    print(f"\n  altitude {h:.0f} km")
    line = "  share of passes whose maximum elevation is below:"
    for e in (5.0, 10.0, 20.0, 30.0, 45.0, 60.0):
        line += f"  {e:.0f} deg {100.0*(1.0 - gamma_of_elev(h, e)/g0):.0f} %;"
    print(line)
    tot = {e: 0.0 for e in (0.0, 5.0, 10.0, 20.0, 30.0, 45.0)}
    for i in range(N):
        gm = (i + 0.5) / N * g0
        for e in tot:
            tot[e] += time_above(h, gm, e)
    line = "  share of all above-horizon time spent below:      "
    for e in (5.0, 10.0, 20.0, 30.0, 45.0):
        line += f"  {e:.0f} deg {100.0*(1.0 - tot[e]/tot[0]):.0f} %;"
    print(line)
    print(f"  mean pass length above 0 deg: {tot[0]/N/60:.1f} min;"
          f" above 10 deg, averaged over passes that reach 10 deg: "
          f"{tot[10.0]/(N*gamma_of_elev(h,10.0)/g0)/60:.1f} min")

# ---------------------------------------------------------------------------
hdr("4. Time from geometric rise (0 deg) to clearing a mask angle")
print("Seconds between crossing 0 deg and crossing the mask on the way up;")
print("the same is lost again on the way down.  '-' = the pass never clears it.")
for h in ALTS:
    print(f"\n  altitude {h:.0f} km")
    print(f"  {'max el':>7} {'mask 2':>8} {'mask 5':>8} {'mask 10':>8} {'mask 15':>8} {'mask 20':>8} {'mask 30':>8}")
    for emax in (90.0, 45.0, 30.0, 20.0, 12.0):
        gm = gmin_for_max_elev(h, emax)
        t0 = time_above(h, gm, 0.0)
        cells = []
        for m in (2.0, 5.0, 10.0, 15.0, 20.0, 30.0):
            tm = time_above(h, gm, m)
            cells.append(f"{(t0 - tm)/2.0:8.0f}" if tm > 0 else f"{'-':>8}")
        print(f"  {emax:7.0f} " + " ".join(cells))

# ---------------------------------------------------------------------------
hdr("5. Free-space path-loss change through an overhead pass")
print("Loss relative to zenith, and its fastest rate of change (dB per minute)")
print("with the change over one 20.48 s word and one 122.88 s word at that point.")
for h in ALTS:
    w = 2.0 * math.pi / period_s(h)
    g0 = gamma_of_elev(h, 0.0)
    best = (0.0, 0.0)
    steps = 4000
    for i in range(1, steps):
        g = g0 * i / steps
        d = slant_range(h, g)
        # dL/dt = 20/ln10 * (1/d) dd/dt ; dd/dt = Re*r*sin(g)*w/d
        rate = 20.0 / math.log(10.0) * RE * (RE + h) * math.sin(g) * w / (d * d)
        if rate > best[0]:
            best = (rate, elev_of_gamma(h, g))
    L0 = 20.0 * math.log10(slant_range(h, g0) / h)
    L10 = 20.0 * math.log10(slant_range(h, gamma_of_elev(h, 10.0)) / h)
    print(f"  {h:6.0f} km: horizon {L0:5.1f} dB, 10 deg {L10:5.1f} dB above zenith loss;"
          f" fastest change {best[0]*60:4.1f} dB/min at {best[1]:4.1f} deg elevation"
          f" = {best[0]*20.48:4.2f} dB per 20.48 s, {best[0]*122.88:4.1f} dB per 122.88 s")

# ---------------------------------------------------------------------------
hdr("6. Rotation fading: share of time below a depth for a cos^2 law")
print("Model: received power proportional to cos^2(phase), the law of (a) a")
print("linear antenna turning about the line of sight seen by a linear antenna,")
print("(b) a dipole tumbling end over end through the line of sight (sin^2")
print("pattern), and (c) Faraday rotation between linear antennas.  Two nulls")
print("per turn.  Share of time more than D dB below the peak =")
print("(2/pi)*asin(10^(-D/20)); mean power is 3.01 dB below the peak.")
depths = (3.0, 6.0, 10.0, 15.0, 20.0, 30.0)
shares = {D: 2.0 / math.pi * math.asin(10.0 ** (-D / 20.0)) for D in depths}
print("  depth dB:        " + "".join(f"{D:8.0f}" for D in depths))
print("  share of time %: " + "".join(f"{100*shares[D]:8.1f}" for D in depths))
print("\n  Seconds below each depth in ONE null, by time between nulls")
print("  (time between nulls = half the rotation period):")
print(f"  {'null spacing s':>15}" + "".join(f"{'<-%d dB' % D:>9}" for D in depths))
for spacing in (0.5, 1.0, 2.5, 5.0, 8.0, 10.0, 20.0, 30.0, 45.0, 60.0, 127.0, 506.0, 600.0):
    print(f"  {spacing:15.1f}" + "".join(f"{spacing*shares[D]:9.2f}" for D in depths))

print("\n  Two legs through one spacecraft (uplink and downlink each cos^2,")
print("  same rotation, phase offset between the two nulls): share of time the")
print("  PRODUCT is more than D dB below its peak.")
M = 200000
for off_deg in (0.0, 30.0, 60.0, 90.0):
    off = math.radians(off_deg)
    vals = []
    peak = 0.0
    for i in range(M):
        ph = math.pi * (i + 0.5) / M
        p = (math.cos(ph) ** 2) * (math.cos(ph + off) ** 2)
        vals.append(p)
        if p > peak:
            peak = p
    line = f"  offset {off_deg:4.0f} deg (peak {10*math.log10(peak):6.1f} dB re both aligned):"
    for D in (3.0, 10.0, 20.0):
        thr = peak * 10.0 ** (-D / 10.0)
        line += f"  <-{D:.0f} dB {100.0*sum(1 for v in vals if v < thr)/M:5.1f} %;"
    print(line)

# ---------------------------------------------------------------------------
hdr("7. Ground-reflection lobing: depth and share of a lobe cycle in a fade")
print("Two-ray model, reflected ray of relative amplitude G (0..1), phase")
print("sweeping uniformly through one lobe cycle.  Levels relative to the direct")
print("ray alone.  Share of the cycle more than D dB below the direct ray.")
print(f"  {'G':>5} {'peak dB':>8} {'null dB':>9} {'<-3 dB %':>9} {'<-6 dB %':>9} {'<-10 dB %':>10} {'<-20 dB %':>10}")
for G in (0.3, 0.5, 0.7, 0.9, 0.95, 1.0):
    peak = 20.0 * math.log10(1.0 + G)
    null = 20.0 * math.log10(1.0 - G) if G < 1.0 else float("-inf")
    cells = []
    for D in (3.0, 6.0, 10.0, 20.0):
        thr = 10.0 ** (-D / 10.0)
        # power = 1 + G^2 + 2G cos(phi) < thr  ->  cos(phi) < (thr-1-G^2)/(2G)
        c = (thr - 1.0 - G * G) / (2.0 * G)
        if c <= -1.0:
            share = 0.0
        elif c >= 1.0:
            share = 1.0
        else:
            share = 1.0 - math.acos(c) / math.pi
        cells.append(share * 100.0)
    nulls = f"{null:9.1f}" if G < 1.0 else f"{'-inf':>9}"
    print(f"  {G:5.2f} {peak:8.1f} {nulls} {cells[0]:9.1f} {cells[1]:9.1f} {cells[2]:10.1f} {cells[3]:10.1f}")
print("  Example: a lobe period of 23, 68, 137 or 421 s (the earlier pass's")
print("  figures at 10 deg elevation) with G = 0.9 spends this many seconds per")
print("  cycle more than 10 dB down:")
G = 0.9
c = (10.0 ** (-1.0) - 1.0 - G * G) / (2.0 * G)
sh = 1.0 - math.acos(c) / math.pi
print("   " + ", ".join(f"{p:.0f} s -> {p*sh:.1f} s" for p in (23.0, 68.0, 137.0, 421.0)))

# ---------------------------------------------------------------------------
hdr("8. Rayleigh fading inside a scintillating segment: fade length and rate")
print("Rice's level-crossing result for a Rayleigh envelope with a Gaussian")
print("Doppler spectrum of one-sigma width s (Hz): crossings per second")
print("N = 2*sqrt(pi)*s*rho*exp(-rho^2); mean fade duration")
print("(exp(rho^2)-1)/(2*sqrt(pi)*s*rho); rho = level / rms level.")
print(f"  {'sigma Hz':>9} " + "".join(f"{'%d dB: ms / per s' % D:>22}" for D in (3, 10, 20)))
for s in (0.2, 0.5, 1.6, 2.6, 4.9, 7.5):
    line = f"  {s:9.1f} "
    for D in (3.0, 10.0, 20.0):
        rho = 10.0 ** (-D / 20.0)
        n = 2.0 * math.sqrt(math.pi) * s * rho * math.exp(-rho * rho)
        afd = (math.exp(rho * rho) - 1.0) / (2.0 * math.sqrt(math.pi) * s * rho)
        line += f"{afd*1000:12.0f} /{n:7.2f} "
    print(line)
print("  Inverse check against the one measured pass of the earlier review")
print("  (mean time more than 3 dB below the mean: 0.05 s at 150 MHz, 0.08 s at")
print("  400 MHz): the same formula returns sigma =")
for t in (0.05, 0.08):
    rho = 10.0 ** (-3.0 / 20.0)
    s = (math.exp(rho * rho) - 1.0) / (2.0 * math.sqrt(math.pi) * t * rho)
    print(f"    {t:.2f} s -> {s:.1f} Hz")

# ---------------------------------------------------------------------------
hdr("9. How long a line of sight stays inside an ionospheric patch")
print("Pierce point on a 350 km shell, overhead pass.  Its speed along the")
print("shell, and the time to cross a patch of a given horizontal extent at")
print("that speed.  (A patch drifting at 0.1-1 km/s changes these by a few per")
print("cent to tens of per cent; field-aligned geometry can lengthen them.)")
print("This is the pierce point's speed ALONG the shell.  It is not the scan")
print("speed ACROSS the line of sight tabulated by the earlier review (1.5-5.3")
print("km/s), which sets the fading rate; the two agree only near the zenith.")


def pierce_angle(elev_deg):
    e = math.radians(elev_deg)
    return math.acos(RE / (RE + SHELL) * math.cos(e)) - e


for h in ALTS:
    w = 2.0 * math.pi / period_s(h)
    out = []
    for e in (5.0, 10.0, 20.0, 45.0, 85.0):
        g = gamma_of_elev(h, e)
        dg = 1e-6
        e2 = elev_of_gamma(h, g - dg)
        dpsi = pierce_angle(e) - pierce_angle(e2)
        v = (RE + SHELL) * dpsi / (dg / w)
        out.append((e, v))
    print(f"  {h:6.0f} km: " + ", ".join(f"{e:.0f} deg {v:.2f} km/s" for e, v in out))
print("\n  Crossing time (s) for a patch of horizontal extent X at pierce speed v:")
print(f"  {'X km':>7}" + "".join(f"{'%.1f km/s' % v:>10}" for v in (1.0, 2.0, 3.0, 5.0, 7.0)))
for X in (1.0, 10.0, 50.0, 100.0, 280.0, 400.0, 1000.0, 2000.0):
    print(f"  {X:7.0f}" + "".join(f"{X/v:10.1f}" for v in (1.0, 2.0, 3.0, 5.0, 7.0)))

print("\n  Share of an overhead meridian pass (above 5 deg) during which the")
print("  pierce point lies poleward of a boundary D km poleward of the station")
print("  (D measured along the 350 km shell):")
for h in ALTS:
    gm = 0.0
    T5 = time_above(h, gm, 5.0)
    w = 2.0 * math.pi / period_s(h)
    line = f"  {h:6.0f} km (pass above 5 deg lasts {T5/60:4.1f} min):"
    for D in (0.0, 300.0, 555.0, 800.0, 1110.0, 1400.0):
        psi_b = D / (RE + SHELL)
        # find elevation on the poleward side at which pierce angle = psi_b
        lo, hi = 5.0, 90.0
        if pierce_angle(5.0) < psi_b:
            line += f"  {D:.0f} km: 0 %;"
            continue
        for _ in range(60):
            mid = 0.5 * (lo + hi)
            if pierce_angle(mid) > psi_b:
                lo = mid
            else:
                hi = mid
        e_b = 0.5 * (lo + hi)
        # time from 5 deg (poleward horizon side) up to e_b
        t = (gamma_of_elev(h, 5.0) - gamma_of_elev(h, e_b)) / w
        line += f"  {D:.0f} km: {100.0*t/T5:.0f} % ({t:.0f} s, el<{e_b:.0f});"
    print(line)

# ---------------------------------------------------------------------------
hdr("10. A gated transponder: on-time inside one word, worst and best phase")
print("Rectangular gate, 2 s on / 5 s off (AMSAT's description of TO-108, read")
print("26 December 2026).  For a word of length T the on-time lies between")
print("n*a + max(0, r-b) and n*a + min(r, a), T = n*P + r (the bound of the")
print("repository's relay-interruptions note).")
a, b = 2.0, 5.0
P = a + b
print(f"  {'word s':>9} {'min on s':>9} {'max on s':>9} {'min share %':>12} {'max share %':>12} {'worst loss dB':>14}")
for T in (1.28, 5.12, 7.168, 13.0, 20.48, 122.88, 1024.0):
    n = math.floor(T / P)
    r = T - n * P
    lo = n * a + max(0.0, r - b)
    hi = n * a + min(r, a)
    loss = f"{-10*math.log10(lo/T):14.2f}" if lo > 0 else f"{'total':>14}"
    print(f"  {T:9.3f} {lo:9.3f} {hi:9.3f} {100*lo/T:12.1f} {100*hi/T:12.1f} {loss}")
print(f"  long-run share on: {100*a/P:.1f} %; mean energy penalty {10*math.log10(P/a):.2f} dB")

# ---------------------------------------------------------------------------
hdr("11. The repository's one RS-44 level record, restated in decibels")
print("Source: _ref/satellite/Astra-6.3/measurements/rs44-matrix-20261224/README.md.")
print("Seven consecutive 20.48 s words, known-tone excess ratio R per word,")
print("New Mexico receiver, 24 December 2026.  The repository scales signal")
print("amplitude as sqrt(R), i.e. treats R as proportional to signal power;")
print("on that reading the level relative to the strongest word is:")
R = (0.79583785, 1.4075675, 0.89385874, 0.048415665, 0.14847170, 0.34700875, 0.010798968)
rmax = max(R)
for i, r in enumerate(R, 1):
    print(f"  word {i}: starts {20.48*(i-1):6.2f} s, R = {r:9.6f}, {10*math.log10(r/rmax):6.1f} dB")
tot = sum(R)
print(f"  mean R over the seven words: {tot/7:.4f} = {10*math.log10(tot/7/rmax):.1f} dB re the strongest word")
good = sum(1 for r in R if 10 * math.log10(r / rmax) > -3.0)
print(f"  words within 3 dB of the strongest: {good} of 7; more than 6 dB down: "
      f"{sum(1 for r in R if 10*math.log10(r/rmax) < -6.0)} of 7; more than 10 dB down: "
      f"{sum(1 for r in R if 10*math.log10(r/rmax) < -10.0)} of 7")
print("  Caution (the repository's own): R for words 4 and 7 may be noise;")
print("  the true level there may be lower.  One pass, uncalibrated chain.")

# ---------------------------------------------------------------------------
hdr("12. Measured connection share of the Swarm VHF study, restated")
print("Ren et al. 2024 report a mean connection-time ratio of 14.1 % (median")
print("11.9 %) in 1-minute windows.  As an equivalent mean energy penalty if a")
print("receiver could use exactly the connected minutes:")
for share in (0.119, 0.141, 0.20, 0.40):
    print(f"  {100*share:5.1f} % connected -> {-10*math.log10(share):.1f} dB")

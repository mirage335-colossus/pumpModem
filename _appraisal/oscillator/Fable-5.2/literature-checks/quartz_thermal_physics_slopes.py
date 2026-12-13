#!/usr/bin/env python3 -I
"""Theoretical calculation (research material): AT-cut local slope bounds,
tuning-fork slopes, thermal-ramp conversions and first-order thermal filtering.

Run:  python3 -I quartz_thermal_physics_slopes.py > quartz_thermal_physics_slopes.out.txt
Stdlib only.  Companion to
_ref/oscillator/Fable-5.2/reviews/review-quartz-thermal-physics.md

LABEL: THEORETICAL.  Nothing here is a measurement.  Assumptions:

A1. AT-cut static f-T curve about its inflection temperature Ti:
        y(T) [ppm] = A*(T-Ti) + C*(T-Ti)**3
    (the reduced Bechmann cubic).  A is set by the angle of cut.
A2. C = 1.05e-4 ppm/degC^3 and dA/dtheta = -0.084 ppm/degC per minute of arc.
    Provenance: these two values reproduce exactly the two worked examples
    printed in US 6,522,212 B1 (Ericsson; "-7.5600 ppm" at dphi=-4, 5 degC and
    "5.8800 ppm" at dphi=+4, with Ti=25 degC).  The coefficients as PRINTED in
    the patent text (-0.84, 1.05E-5) are a factor 10 off its own examples, so
    the values used here are a reconstruction from the examples.  Cross-check:
    the curve family in Vig's tutorial (slide 4-44) has ~5.6 ppm spacing per
    minute of arc at T-25 = 65 degC, i.e. ~0.086 ppm/degC per arcmin (graph
    read).  Sensitivity runs use C +/-5 % and Ti = 25, 27, 30 degC.
A3. A "+/-S ppm over [T1,T2]" specification is taken as
        max |y(T) - y(25 degC)| <= S   for T in [T1,T2]
    (deviation referenced to the 25 degC frequency; initial tolerance, load
    capacitor tempco, activity dips and ageing are NOT included).
A4. Tuning fork: y = -k*(T-T0)**2, k = 0.034 .. 0.040 ppm/degC^2,
    T0 = 20 .. 30 degC (Abracon ABS07 datasheet limits: -0.040 min, -0.036
    typ; turnover +20/+25/+30 degC; lower |k| bound 0.034 is the common
    nominal, e.g. Vig's wristwatch slide uses -0.035).
A5. Slew conversion: ppb/s = slope[ppm/degC] * ramp[degC/min] * 1000/60.
A6. Dynamic (thermal-transient) term for a precision 5 MHz 5th-overtone
    AT resonator, Walls (1991) eq. 3:  dy = -1e-5 s/K * dT/dt ; SC 3rd
    overtone: +1e-7 s/K (eq. 4) or 3e-7 s/K (his Table 2).  This is an
    OFFSET proportional to dT/dt, not a rate.  Applying it to small
    fundamental-mode AT blanks is an extrapolation.
A7. Package/enclosure modelled as a single-pole low-pass with time constant
    tau between ambient and resonator temperature.
"""
import math

C_NOM = 1.05e-4      # ppm/degC^3
K_ANGLE = 0.084      # ppm/degC per arcmin (magnitude)


def y(T, A, Ti, C):
    d = T - Ti
    return A * d + C * d ** 3


def slope(T, A, Ti, C):
    d = T - Ti
    return A + 3.0 * C * d * d


def grid(t1, t2, step=0.25):
    n = int(round((t2 - t1) / step))
    return [t1 + i * step for i in range(n + 1)]


def max_dev(A, Ti, C, t1, t2):
    y25 = y(25.0, A, Ti, C)
    return max(abs(y(T, A, Ti, C) - y25) for T in grid(t1, t2))


def max_abs_slope(A, Ti, C, t1, t2):
    # slope is a parabola in T: extremes at range ends and at T=Ti
    cands = [t1, t2]
    if t1 <= Ti <= t2:
        cands.append(Ti)
    return max(abs(slope(T, A, Ti, C)) for T in cands)


def a_window(S, Ti, C, t1, t2):
    """Interval of A (ppm/degC) meeting max|y-y25| <= S; None if empty."""
    lo, hi, n = -6.0, 3.0, 9000
    ok = []
    for i in range(n + 1):
        A = lo + (hi - lo) * i / n
        if max_dev(A, Ti, C, t1, t2) <= S:
            ok.append(A)
    if not ok:
        return None
    return min(ok), max(ok)


def best_a(Ti, C, t1, t2):
    lo, hi, n = -3.0, 1.0, 4000
    best = None
    for i in range(n + 1):
        A = lo + (hi - lo) * i / n
        m = max_dev(A, Ti, C, t1, t2)
        if best is None or m < best[1]:
            best = (A, m)
    return best


RANGES = [(0, 50), (-10, 60), (-20, 70), (-40, 85)]
SPECS = [10, 20, 30, 50]


def section_at():
    print("=" * 78)
    print("1. AT-cut cubic: optimum cut and compliant-angle windows  [THEORETICAL]")
    print("=" * 78)
    for Ti in (25.0, 27.0, 30.0):
        for C in (C_NOM,):
            print(f"\n-- Ti = {Ti:.0f} degC, C = {C:.3e} ppm/degC^3 --")
            for (t1, t2) in RANGES:
                A0, m0 = best_a(Ti, C, t1, t2)
                print(f" range {t1:+4d}..{t2:+3d} degC: minimax cut A = {A0:+.3f} "
                      f"ppm/degC -> +/-{m0:.1f} ppm; slope@25 = "
                      f"{slope(25, A0, Ti, C):+.3f}, @T1 = {slope(t1, A0, Ti, C):+.3f}, "
                      f"@T2 = {slope(t2, A0, Ti, C):+.3f} ppm/degC")
                for S in SPECS:
                    w = a_window(S, Ti, C, t1, t2)
                    if w is None:
                        print(f"    +/-{S:2d} ppm: NOT ACHIEVABLE with this cubic")
                        continue
                    a_lo, a_hi = w
                    width = (a_hi - a_lo) / K_ANGLE
                    worst = max(max_abs_slope(a_lo, Ti, C, t1, t2),
                                max_abs_slope(a_hi, Ti, C, t1, t2))
                    s25 = max(abs(slope(25, a_lo, Ti, C)), abs(slope(25, a_hi, Ti, C)))
                    # smallest achievable max-slope inside the window
                    best_ms = min(max_abs_slope(a_lo + (a_hi - a_lo) * i / 200, Ti, C, t1, t2)
                                  for i in range(201))
                    print(f"    +/-{S:2d} ppm: A in [{a_lo:+.3f}, {a_hi:+.3f}] ppm/degC "
                          f"(angle window {width:4.1f} arcmin); worst |slope| anywhere "
                          f"in range = {worst:.2f}; worst |slope| at 25 degC = {s25:.2f}; "
                          f"best-case max|slope| = {best_ms:.2f} ppm/degC")
    print("\n-- sensitivity of the -40..85 minimax result to C (+/-5 %) and Ti --")
    for Ti in (25.0, 27.0, 30.0):
        for C in (0.95 * C_NOM, C_NOM, 1.05 * C_NOM):
            A0, m0 = best_a(Ti, C, -40, 85)
            print(f"   Ti={Ti:.0f} C={C:.3e}: A={A0:+.3f} -> +/-{m0:.1f} ppm")
    print("\n-- slope added per minute of arc of cut-angle error: "
          f"{K_ANGLE:.3f} ppm/degC --")
    for arcmin in (0.5, 1, 2, 3, 5):
        print(f"   {arcmin:>3} arcmin -> {K_ANGLE * arcmin:.3f} ppm/degC")
    print("\n-- end-of-range slope of the pure cubic term 3*C*(T-Ti)^2 (Ti=27) --")
    for T in (-40, -20, -10, 0, 25, 50, 60, 70, 85):
        print(f"   T={T:+4d} degC: {3 * C_NOM * (T - 27) ** 2:.3f} ppm/degC")


def section_fork():
    print("\n" + "=" * 78)
    print("2. 32.768 kHz tuning-fork parabola: local slope  [THEORETICAL]")
    print("=" * 78)
    print(" slope = -2k(T-T0);  k = 0.034..0.040 ppm/degC^2, T0 = 20..30 degC")
    for T in (-40, -20, 0, 10, 20, 25, 30, 40, 50, 60, 70, 85):
        vals = []
        for k in (0.034, 0.040):
            for T0 in (20.0, 25.0, 30.0):
                vals.append(abs(2 * k * (T - T0)))
        nom = abs(2 * 0.036 * (T - 25.0))
        print(f"   T={T:+4d} degC: |slope| nominal {nom:.2f}, "
              f"range {min(vals):.2f}..{max(vals):.2f} ppm/degC")


def section_convert():
    print("\n" + "=" * 78)
    print("3. Static slope x ramp rate -> slew  [derived]  (ppb/s)")
    print("=" * 78)
    slopes = [0.0005, 0.002, 0.01, 0.05, 0.1, 0.3, 0.5, 1.0, 2.0, 5.0]
    ramps = [0.02, 0.1, 0.5, 1.0, 2.0, 5.0, 10.0]
    print(" slope\\ramp " + "".join(f"{r:>9.2f}" for r in ramps) + "  degC/min")
    for s in slopes:
        print(f" {s:>7.4f}    " + "".join(f"{s * r * 1000 / 60:>9.4f}" for r in ramps)
              + "  (ppm/degC)")
    print("\n Inverse: single-oscillator slope x ramp product implied by the")
    print(" project's PAIRWISE allowances if both ends contribute equally and add")
    print(" linearly (each end = half) -- product in ppm/degC x degC/min:")
    allow = [
        ("free-running crystal", (3.3, 13, 67)),
        ("CB-SSB class", (2.7, 13, 27)),
        ("IC-7100 class TCXO", (0.33, 1.0, 8.3)),
        ("GPSDO XO (locked)", (0.0067, 0.1, 0.4)),
        ("GPSDO TCXO (locked)", (0.0033, 0.05, 0.2)),
        ("GPSDO OCXO (locked)", (0.0017, 0.01, 0.05)),
    ]
    for name, vals in allow:
        print(f"   {name:<22}" + "".join(
            f"  {v:>7.4f} ppb/s -> {v / 2 * 60 / 1000:.5f}" for v in vals))


def section_dynamic():
    print("\n" + "=" * 78)
    print("4. Dynamic (dT/dt) term: offset, and comparison with static term  [derived]")
    print("=" * 78)
    print(" Walls 1991: AT 5th-OT 5 MHz  a~ = 1e-5 s/K ;  SC 3rd-OT  1e-7 (eq.4) / 3e-7 (Table 2)")
    print(" offset = a~ * dT/dt   (a frequency OFFSET while the ramp lasts)")
    for r in (0.1, 0.5, 1.0, 2.0, 5.0, 10.0):
        rate = r / 60.0
        at = 1e-5 * rate * 1e9
        sc1 = 1e-7 * rate * 1e9
        sc3 = 3e-7 * rate * 1e9
        print(f"   ramp {r:>5.1f} degC/min ({rate:.5f} K/s): AT offset {at:8.1f} ppb; "
              f"SC offset {sc1:6.2f}..{sc3:6.2f} ppb")
    print("\n Time for the static term to accumulate the same excursion as the AT")
    print(" dynamic offset: t = a~/slope  (independent of ramp rate)")
    for s in (0.05, 0.1, 0.3, 0.5, 1.0):
        print(f"   static slope {s:.2f} ppm/degC -> t = {1e-5 / (s * 1e-6):6.1f} s")
    print("\n Slew produced when a ramp starts or stops (dT/dt changes over the")
    print(" resonator/package thermal time constant tau_r): ~ offset/tau_r")
    for r in (0.5, 1.0, 5.0):
        for tau in (5.0, 20.0, 60.0):
            print(f"   ramp {r:.1f} degC/min, tau_r {tau:>4.0f} s: "
                  f"{1e-5 * (r / 60) * 1e9 / tau:7.2f} ppb/s (AT, Walls coefficient)")
    print("\n Vig tutorial slide 4-48 form: a~ = -2e-7 s/K^2 (rate-dependent change of")
    print(" the first-order coefficient).  If multiplied by a warm-up excursion dT:")
    for dT in (10, 30, 60):
        print(f"   dT = {dT:>2} K -> equivalent {2e-7 * dT:.1e} s/K")
    print("\n Kusters et al. (US 4,160,183): 1 degC gradient across an AT resonator")
    print(" -> 'sudden' shift of 36 ppm, i.e. 36 ppb per mK of gradient.")


def section_filter():
    print("\n" + "=" * 78)
    print("5. Single-pole thermal filtering of ambient changes  [THEORETICAL]")
    print("=" * 78)
    print(" Step dTa: peak resonator rate = dTa/tau (at t=0), in degC/min:")
    taus = [10, 30, 120, 600, 1800]
    print("   dTa\\tau " + "".join(f"{t:>9d}" for t in taus) + "  s")
    for dTa in (1, 2, 5, 10, 20, 40):
        print(f"   {dTa:>4} K  " + "".join(f"{dTa / t * 60:>9.2f}" for t in taus))
    print("\n Sinusoidal ambient, amplitude a (K, zero-peak), period P: peak rate")
    print(" inside = a*2*pi/P / sqrt(1+(2*pi*tau/P)^2), degC/min:")
    for (a, P, label) in ((0.5, 600, "HVAC cycle +/-0.5 K, 10 min"),
                          (1.0, 900, "HVAC cycle +/-1 K, 15 min"),
                          (2.0, 1800, "+/-2 K, 30 min"),
                          (5.0, 86400, "diurnal +/-5 K")):
        row = []
        for t in [0] + taus:
            w = 2 * math.pi / P
            row.append(a * w / math.sqrt(1 + (w * t) ** 2) * 60)
        print(f"   {label:<28}" + "".join(f"{v:>9.4f}" for v in row)
              + "   (tau = 0," + ",".join(str(t) for t in taus) + " s)")
    print("\n Example chain: slope 0.5 ppm/degC, step 10 K, tau 120 s:")
    r = 10 / 120 * 60
    print(f"   peak rate {r:.1f} degC/min -> {0.5 * r * 1000 / 60:.1f} ppb/s, "
          f"decaying with tau; total excursion 5 ppm")


def section_specs():
    print("\n" + "=" * 78)
    print("6. Datasheet slope limits converted for ramps  [derived]  (ppb/s)")
    print("=" * 78)
    rows = [
        ("GPS TCXO, Jauch JT21GLE: 0.1 ppm/degC max", 0.1),
        ("SiT5356 +/-0.1 ppm grade: 2 ppb/degC max (-20..85)", 0.002),
        ("SiT5356 +/-0.25 ppm grade: 10 ppb/degC max", 0.010),
        ("OX-502 mini OCXO: 2 ppb/degC max", 0.002),
        ("SiTime Epoch MEMS OCXO: 0.01 ppb/degC (claimed)", 0.00001),
        ("Vig: TCXO max slope 'order of 1 ppm/degC' at extremes", 1.0),
        ("Astrium/Rakon 20 MHz XO lot mid-range (graph) ~0.75", 0.75),
        ("activity dip, 'few ppm/degC' (take 3)", 3.0),
    ]
    ramps = [0.1, 0.5, 1.0, 5.0, 10.0]
    print(" " * 58 + "".join(f"{r:>8.1f}" for r in ramps) + "  degC/min")
    for name, s in rows:
        print(f" {name:<57}" + "".join(f"{s * r * 1000 / 60:>8.3f}" for r in ramps))
    print("\n SiT5356 datasheet states the same conversion itself: 2 ppb/degC at")
    print(f" 0.5 degC/min -> {0.002 * 0.5 * 1000 / 60:.4f} ppb/s (datasheet max +/-0.02 ppb/s).")


if __name__ == "__main__":
    section_at()
    section_fork()
    section_convert()
    section_dynamic()
    section_filter()
    section_specs()

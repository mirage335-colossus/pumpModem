#!/usr/bin/env python3
"""Arithmetic behind the [derived] values in
_ref/oscillator/Fable-5.2/reviews/review-gpsdo-locked-behaviour.md

THEORETICAL / DERIVED CALCULATION.  Nothing here is a measurement.  Inputs are
numbers read from the cited sources (text, tables, or values read off plots);
plot readings carry roughly +/-20 % (log axes) and are marked "plot".

Run:  python3 -I gpsdo_locked_loop_and_conversions.py > gpsdo_locked_loop_and_conversions.out.txt
Standard library only.

Sections
  1  Type-2 (PI) disciplining loop: response of the OUTPUT fractional
     frequency to a local-oscillator frequency ramp, step and sinusoid.
     Closed form, checked by direct numerical integration.
  2  Attenuation of sinusoidal thermal disturbances versus loop speed.
  3  Conversions from source readings (phase slope -> frequency, sinusoid
     phase -> frequency and rate amplitudes, step/dither -> rate bounds).
  4  RMS adjacent-average rate implied by an Allan deviation (definition).
  5  Peak-to-sigma ratios actually reported.
  6  The declared rate allowances expressed as time to cross the declared
     +/-1e-10 pairwise envelope, and carrier phase equivalents.
  7  Residual of a sinusoidal HVAC disturbance after the loop, by class.
  8  GPS timing noise injected by the loop's proportional path
     (y_rms ~ 2*zeta*sigma_x/TC) and the loop time constant needed for a
     given 1 s peak envelope.

Loop model (assumption): time error x [s], output fractional frequency
y = dx/dt = y_d + y_c, correction y_c = -(Kp*x + Ki*integral(x)).  Then
    Y(s)/Yd(s) = s^2 / (s^2 + 2*zeta*wn*s + wn^2),  wn^2 = Ki, 2*zeta*wn = Kp.
Vendors define "time constant" differently; here TC is taken as 1/wn.  The
GPS reference noise, DAC quantisation and the oscillator's own thermal lag are
NOT modelled.
"""
import math


def hdr(t):
    print()
    print("=" * 78)
    print(t)
    print("=" * 78)


# --------------------------------------------------------------------------
# 1. Type-2 loop transients
# --------------------------------------------------------------------------
def ramp_peak_factor(zeta):
    """Peak of y(t) for y_d = R*t, in units of R/wn."""
    if abs(zeta - 1.0) < 1e-12:
        return math.exp(-1.0)
    if zeta < 1.0:
        s = math.sqrt(1.0 - zeta * zeta)
        return math.exp(-zeta * math.acos(zeta) / s)
    s = math.sqrt(zeta * zeta - 1.0)
    # overdamped: y = R/(2 wn s) (e^{-(z-s) wn t} - e^{-(z+s) wn t})
    a, b = zeta - s, zeta + s
    t = math.log(b / a) / (b - a)
    return (math.exp(-a * t) - math.exp(-b * t)) / (2.0 * s)


def simulate(zeta, wn, yd, t_end, dt):
    """Integrate the loop; return (max |y|, x at end, max |x|)."""
    kp, ki = 2.0 * zeta * wn, wn * wn
    x = 0.0
    ix = 0.0
    ymax = 0.0
    xmax = 0.0
    n = int(t_end / dt)
    for i in range(n):
        t = i * dt
        # midpoint (RK2) step on states x, ix
        y1 = yd(t) - kp * x - ki * ix
        xm = x + 0.5 * dt * y1
        ixm = ix + 0.5 * dt * x
        y2 = yd(t + 0.5 * dt) - kp * xm - ki * ixm
        ix += dt * xm
        x += dt * y2
        ymax = max(ymax, abs(y2))
        xmax = max(xmax, abs(x))
    return ymax, x, xmax


hdr("1. Type-2 loop: oscillator frequency RAMP R (1/s), STEP dy, closed form vs simulation")
print("ramp  : y_peak = k(zeta) * R/wn ; steady-state y = 0 ; steady-state time error = R/wn^2")
print("step  : y(0+) = dy (full step appears at the output) ; peak time error = k(zeta) * dy/wn")
print()
print(" zeta   k closed-form   k simulated   x_ss*wn^2/R (sim)")
for zeta in (0.5, 0.707, 1.0, 1.2, 2.0):
    wn = 0.01
    R = 1e-12
    ymax, xend, _ = simulate(zeta, wn, lambda t: R * t, 4000.0, 0.02)
    print(" %4.3f   %10.4f   %10.4f   %10.4f" % (zeta, ramp_peak_factor(zeta), ymax * wn / R, xend * wn * wn / R))
print()
print("step check (zeta=1, wn=0.01, dy=1e-10): peak time error")
_, _, xmax = simulate(1.0, 0.01, lambda t: 1e-10, 4000.0, 0.02)
print("  simulated %.3e s ; closed form k*dy/wn = %.3e s" % (xmax, ramp_peak_factor(1.0) * 1e-10 / 0.01))

print()
print("Worked ramps: R = tempco * dT/dt, peak output frequency error = k*R*TC (zeta=1, k=0.368)")
print(" class / assumed tempco      dT/dt        R [1/s]     TC=1/wn   y_peak      x_ss")
cases = [
    ("OCXO single oven 5e-10/C", 5e-10, 1.3 / 3600.0, (100.0, 250.0, 1000.0)),
    ("OCXO single oven 5e-10/C", 5e-10, 11.4 / 2400.0, (100.0, 250.0, 1000.0)),
    ("OCXO 5e-11/C (Walenius)", 5e-11, 2.0 / 1000.0, (1000.0,)),
    ("TCXO 1e-7/C local slope", 1e-7, 0.3 * 2 * math.pi / 1500.0, (3.0, 8.0, 15.0)),
    ("TCXO 1e-7/C local slope", 1e-7, 1.0 / 60.0, (3.0, 8.0, 15.0)),
    ("VCXO 5e-8/C (KE0FF)", 5e-8, 0.3 * 2 * math.pi / 1500.0, (3.0, 8.0, 15.0)),
]
for name, tc, dTdt, tcs in cases:
    R = tc * dTdt
    for T in tcs:
        print(" %-26s %.2e C/s  %.2e   %6.0f s   %.2e   %.2e s" % (name, dTdt, R, T, 0.368 * R * T, R * T * T))
print("  (dT/dt rows: 1.3 C/h lab A/C fault [TvB plot]; 11.4 C in 40 min NIST chamber ramp;")
print("   2 C per 1000 s [Walenius example]; 0.3 C amplitude at 25 min period peak slope [KE0FF];")
print("   1 C/min = handling/draught, an assumed severe case.)")
print("  The TCXO 1e-7/C local slope is an ASSUMPTION (0.1 ppm/C); real TCXO slopes vary")
print("  with temperature and unit and are not measured in the sources reviewed.")

print()
print("Walenius 2016 worked example as stated by him (no loop help assumed):")
print("  5e-11/C * 2 C = %.1e over 1000 s (he rounds this to 1e-10)" % (5e-11 * 2))

print()
print("NIST 3230 consistency check (assumption-heavy): if the 55..110 ns time excursions")
print("were the type-2 steady-state error R/wn^2 for R = tempco*dT/dt with the 4.2..6.2e-10/C")
print("holdover tempcos of NIST 3226 (possibly different units):")
for tcf, x in ((4.2e-10, 110e-9), (6.2e-10, 55e-9), (5e-10, 100e-9)):
    R = tcf * 11.4 / 2400.0
    wn = math.sqrt(R / x)
    print("  tempco %.1e/C  R=%.2e/s  x_ss=%.0f ns -> wn=%.2e rad/s (1/wn=%.0f s), k*R/wn=%.1e..%.1e"
          % (tcf, R, x * 1e9, wn, 1.0 / wn, 0.368 * R / wn, 0.456 * R / wn))
print("  The measured MEAN frequency over the 54 min swing (section 3) is ~5e-11, several")
print("  times lower: the unit's own thermal lag (~15 min) smooths the ramp, so the k*R/wn")
print("  figures above are an upper-side model value, not an observation.")

# --------------------------------------------------------------------------
# 2. Sinusoidal disturbance attenuation
# --------------------------------------------------------------------------
hdr("2. |Y/Yd| for a sinusoidal oscillator-frequency disturbance of period P")


def he(w, wn, zeta):
    return w * w / math.sqrt((wn * wn - w * w) ** 2 + (2.0 * zeta * wn * w) ** 2)


periods = (2.0, 10.0, 60.0, 300.0, 900.0, 1500.0, 3600.0, 86400.0)
print("zeta = 1.0")
print(" TC=1/wn  " + "".join("P=%-8.0f" % p for p in periods))
for T in (3.0, 8.0, 15.0, 100.0, 250.0, 1000.0, 2000.0):
    print(" %6.0f s " % T + "".join("%-10.4f" % he(2 * math.pi / p, 1.0 / T, 1.0) for p in periods))
print("zeta = 0.707")
for T in (15.0, 100.0, 1000.0):
    print(" %6.0f s " % T + "".join("%-10.4f" % he(2 * math.pi / p, 1.0 / T, 0.707) for p in periods))
print("Reading: 1.0 = disturbance passes to the output unattenuated; small = removed by the loop.")
print("A 25 min HVAC cycle passes ~95 % through a 1000 s loop, ~15 % through a 100 s loop and")
print("~0.4 % through a 15 s loop; a 10 s draught passes ~99 % through a 15 s loop.")

# --------------------------------------------------------------------------
# 3. Conversions from source readings
# --------------------------------------------------------------------------
hdr("3. Conversions from source readings  [derived]")


def slope(name, dx_ns, dt_s):
    print("  %-62s %7.1f ns / %6.0f s = %.2e" % (name, dx_ns, dt_s, dx_ns * 1e-9 / dt_s))


print("3a. mean fractional frequency = time-error change / elapsed time")
slope("NIST 3230 chamber cycle, -59 -> +105 ns over ~54 min", 164.0, 3240.0)
slope("NIST 3230 first ramp, -5 -> -59 ns over 40 min", -54.0, 2400.0)
slope("NIST 3230 110 ns step removed over ~2 h (mean recovery)", 110.0, 7200.0)
slope("TvB tbolt-temp A/C fault, +1 -> -11.5 ns over ~0.4..0.6 h (plot)", -12.5, 1800.0)
slope("TvB tbolt-temp recovery, -11.5 -> +9 ns, steep part ~0.25 h (plot)", 16.5, 900.0)
slope("TvB tbolt-temp recovery, whole -11.5 -> +9 ns ~0.6 h (plot)", 20.5, 2160.0)
slope("TvB tbolt-temp 22 h event, +12 -> -12 ns over ~1.5 h (plot)", -24.0, 5400.0)
slope("TvB Fury, 4 ns wander over 10 min (text)", 4.0, 600.0)
slope("Beasley 2022 radar, 7.4 ns over 900 s (text)", 7.4, 900.0)
slope("EEVblog LBE-1420 vs Mini, 180 deg at 10 MHz = 50 ns over ~50 min", 50.0, 3000.0)
slope("arXiv 2604.24060 FS740#2, +180 -> -290 ns over ~21 min (plot)", -470.0, 1260.0)
slope("arXiv 2604.24060 FS740#1, >=200 ns in ~2 min (plot, lower bound)", 200.0, 120.0)
slope("arXiv 2604.24060 FS740#1, 2315 ns in <=12 min (lower bound)", 2315.0, 720.0)
slope("Ettus manual holdover, 11 us over 3 h (spec, NOT locked)", 11000.0, 10800.0)

print()
print("3b. sinusoidal time error x = A sin(wt): frequency amplitude A*w, rate amplitude A*w^2")
for name, A_ns, P in (("TvB tbolt-temp HVAC cycling, 9 ns p-p, 25 min (plot)", 4.5, 1500.0),
                      ("same, 8 ns p-p", 4.0, 1500.0),
                      ("same, 10 ns p-p", 5.0, 1500.0)):
    w = 2 * math.pi / P
    A = A_ns * 1e-9
    print("  %-52s y_amp=%.2e  rate_amp=%.2e /s = %.1e ppb/s" % (name, A * w, A * w * w, A * w * w * 1e9))
w = 2 * math.pi / 1500.0
print("  implied free-running amplitude if that Thunderbolt ran TC=100 s, zeta=1 (ASSUMED):")
att = he(w, 0.01, 1.0)
print("    1.9e-11 / %.3f = %.2e for ~0.25 C air amplitude -> effective %.1e /C (dynamic, air-referenced)"
      % (att, 1.9e-11 / att, 1.9e-11 / att / 0.25))

print()
print("3c. free-running hobby VCXO under HVAC (KE0FF): 150 ppb over 3 C, +/-0.3 C at 25 min")
tc = 150.0 / 3.0
amp = tc * 0.3
print("  tempco = %.0f ppb/C ; amplitude = %.0f ppb ; peak rate = %.0f * 2pi/1500 = %.3f ppb/s"
      % (tc, amp, amp, amp * w))
print("  12-bit DAC step quoted 40 ppb/LSB: one LSB is %.0f x the +/-0.1 ppb envelope half-width" % (40 / 0.1))

print()
print("3d. NIST 3226 holdover tempco from Fig. 6 readings (plot): slope of ns/s vs temperature")
for name, y0, y1, T0, T1 in (("DUT1", 3.0, -13.0, 7.0, 45.0), ("DUT2", 4.0, -19.5, 7.0, 45.0)):
    print("  %s: (%.1f - %.1f) ns/s / (%.0f - %.0f) C = %.2e /C" % (name, y1, y0, T1, T0, (y1 - y0) * 1e-9 / (T1 - T0)))

print()
print("3e. u-blox LEA-M8F (N8UR 2020 Fig. 22, plot): two-level dither")
lo, hi = -3.5e-10, 2.5e-10
print("  levels about %.1e and %.1e -> step %.1e (%.2f ppb); mean of the two levels %.1e"
      % (lo, hi, hi - lo, (hi - lo) * 1e9, 0.5 * (lo + hi)))
print("  8 full cycles in the 205 s zoom window -> dwell ~%.0f s per level (text: 10 to 40 s)" % (205.0 / 16))
for tt in (0.5, 1.0, 2.0):
    print("  if a transition takes %.1f s: %.2f ppb/s (transition time is NOT resolved in the plot)" % (tt, (hi - lo) * 1e9 / tt))
print("  at 30 MHz the two levels are %.1f mHz apart; over a 13 s dwell each level" % ((hi - lo) * 30e6 * 1e3))
print("  advances the carrier by %.0f deg relative to the mean" % (360.0 * 30e6 * 3e-10 * 13.0))

print()
print("3f. Z3801A EFC (TvB): 5.2e-13 per EFC unit, 16-bit DAC LSB = 16 units")
print("  LSB = %.2e ; 20-bit effective (dithered) = %.2e" % (16 * 5.2e-13, 5.2e-13))
print("    Sandenbergh: OSA 8788 4e-10 over 60 C -> %.1e /C ; one 20-bit LSB at 0.23 C -> %.1e" % (4e-10 / 60, 4e-10 / 60 * 0.23))

print()
print("3g. FST4W-300 spectral width with identical GPSDOs at both ends (G3ZIL 2022)")
pk, floor, f0 = 6.25e-3, 3.5e-3, 14e6
ex = math.sqrt(pk * pk - floor * floor)
print("  peak width 6.25 mHz / 14 MHz = %.2e ; excess sqrt(6.25^2-3.5^2) = %.2f mHz = %.2e" % (pk / f0, ex * 1e3, ex / f0))
print("  (a spectral width over ~300 s through two radios and 21 km path; an upper bound")
print("   on the GPSDO-pair contribution, not an offset)")
print("  KiwiSDR GPS-aided: sigma 0.046 Hz at 10 MHz = %.1e ; mean -0.037 Hz = %.1e" % (0.046 / 1e7, -0.037 / 1e7))
print("  HamSCI 2025: 0.090 mHz RMS at 25 MHz = %.1e" % (0.090e-3 / 25e6))
print("  EEVblog BG7TBL: 2 mHz at 10 MHz = %.0e ; counter LSB 1 mHz = %.0e" % (2e-3 / 1e7, 1e-3 / 1e7))
print("  DL4YHF budgets: 4.72 us / 24320 s = %.3e ; 0.3 us / 352 s = %.3e" % (4.72e-6 / 24320, 0.3e-6 / 352))

# --------------------------------------------------------------------------
# 4. RMS adjacent-average rate implied by ADEV (definition)
# --------------------------------------------------------------------------
hdr("4. RMS change between adjacent tau-averages = sqrt(2)*ADEV(tau); divided by tau = RMS rate")
print("By definition sigma_y^2(tau) = 0.5 <(ybar[k+1]-ybar[k])^2>.  This is an RMS at resolution")
print("tau, NOT a maximum slew; peaks are several times larger (section 5).  Pair values for")
print("two independent like units are a further sqrt(2) larger than single-unit values.")
print()
rows = [
    ("Z3805A (N8UR 2022, single)", {1: 9.47e-13, 10: 6.54e-13, 100: 7.23e-13, 1000: 1.29e-12}),
    ("Thunderbolt TC100 (TvB 8 d, single)", {1: 2.5e-12, 10: 7e-12, 100: 1.05e-11, 1000: 3e-12}),
    ("Thunderbolt-E pair TC100 (Beasley 2022 ODEV)", {1: 3.53e-11, 10: 3.75e-11, 100: 1.92e-11}),
    ("Thunderbolt-E pair TC1000 (Beasley 2022 ODEV)", {1: 2.62e-12, 10: 3.99e-12, 100: 2.91e-12}),
    ("UCT OCXO pair TC1000 (Lewis 2021 ODEV)", {1: 1.9e-11, 16: 2e-12, 140: 2.6e-12, 1000: 2.9e-12}),
    ("BG7TBL W7WS/K7KMQ (N8UR 2022, single, plot)", {1: 5e-12, 10: 9.5e-12, 100: 2e-11, 1000: 2.9e-11}),
    ("Bodnar Mini (N8UR Feb 2022, single, plot)", {1: 4.5e-11, 10: 2.5e-11, 100: 6e-12, 1000: 1.8e-12}),
    ("FS740 TCXO typical (SRS manual, plot)", {1: 3e-11, 25: 1e-10, 100: 5e-11, 1000: 5e-12}),
    ("LEA-M8F VCTCXO (N8UR 2020, single, plot)", {1: 1e-10, 10: 2e-10, 100: 2.5e-11, 1000: 3e-12}),
    ("Walenius DOT050 VCTCXO GPSDO (text)", {1: 7e-11, 10: 7e-11, 100: 7e-11}),
]
print(" %-46s  tau    ADEV      RMS step   RMS rate [ppb/s]" % "source")
for name, d in rows:
    for tau in sorted(d):
        a = d[tau]
        print(" %-46s %5d  %.2e  %.2e  %.2e" % (name, tau, a, math.sqrt(2) * a, math.sqrt(2) * a / tau * 1e9))

# --------------------------------------------------------------------------
# 5. Peak / sigma ratios reported
# --------------------------------------------------------------------------
hdr("5. Reported peak versus 1-sigma or ADEV of 1 s fractional frequency")
pk = [
    ("Beasley 2022 Rb pair, 119 h", 4.08e-11, 4.56e-12, "1 sigma"),
    ("Beasley 2022 Thunderbolt-E pair tuned, 119 h", 5.65e-11, 7.15e-12, "1 sigma"),
    ("Beasley 2022 Rb vs Thunderbolt-E, 119 h", 8.99e-11, 1.21e-11, "1 sigma"),
    ("Beasley 2023 Thunderbolt-E pair TC100, 36 h", 1.364e-9, 6.064e-11, "1 sigma"),
    ("Beasley 2023 Thunderbolt-E pair TC1000, 36 h", 4.20e-11, 7.14e-12, "1 sigma"),
    ("Beasley 2023 LNRCLOK-L6T pair, 36 h", 2.47e-11, 4.64e-12, "1 sigma"),
    ("Beasley 2023 LNRCLOK-F9T pair, 36 h", 1.74e-11, 3.64e-12, "1 sigma"),
    ("Lewis 2021 UCT OCXO pair, 8 h", 7.71e-11, 1.67e-11, "1 sigma"),
    ("Walenius VCTCXO (single)", 1e-9, 7e-11, "worst ADEV"),
    ("TvB Thunderbolt 8 d (single, 'almost always')", 1e-10, 1.05e-11, "worst ADEV"),
    ("N8UR 2022 Bodnar 1 s envelope (plot)", 2.6e-10, 4.5e-11, "ADEV(1 s)"),
    ("N8UR 2020 LEA-M8F spikes (text 6e-10)", 6e-10, 2e-10, "worst ADEV"),
]
for name, p, s, kind in pk:
    print("  %-48s peak %.2e / %-10s %.2e = %5.1f" % (name, p, kind, s, p / s))

# --------------------------------------------------------------------------
# 6. Declared allowances
# --------------------------------------------------------------------------
hdr("6. Declared allowances restated")
print("Envelope +/-1e-10 (full width 2e-10).  Time for a sustained ramp at the declared rate")
print("to cross the half width / the full width:")
decl = (("XO", (0.0067, 0.1, 0.4)), ("TCXO", (0.0033, 0.05, 0.2)), ("OCXO", (0.0017, 0.01, 0.05)))
for cls, rates in decl:
    for cond, r in zip(("steady room", "indoor HVAC", "rapid thermal"), rates):
        print("  %-5s %-14s %.4f ppb/s -> %7.1f s / %7.1f s" % (cls, cond, r, 0.1 / r, 0.2 / r))
print()
print("Carrier equivalents of 1e-10: " + ", ".join("%.3g Hz at %s" % (1e-10 * f, n) for f, n in
      ((30e6, "30 MHz"), (10e6, "10 MHz"), (137e3, "137 kHz"), (8822.0, "8.822 kHz"))))
print("Carrier phase from a constant 1e-10 offset: 360*f*1e-10*T degrees")
for f, n in ((30e6, "30 MHz"), (10e6, "10 MHz"), (137e3, "137 kHz")):
    print("  %-8s " % n + "  ".join("T=%ds: %.3g deg" % (T, 360.0 * f * 1e-10 * T) for T in (10, 100, 1000, 10000)))
print("Carrier phase from a pair time wander dt: 360*f*dt degrees")
for dt_ns in (2.0, 5.0, 10.0, 30.0):
    print("  %4.0f ns: " % dt_ns + "  ".join("%s %.3g deg" % (n, 360.0 * f * dt_ns * 1e-9) for f, n in
          ((30e6, "30 MHz"), (10e6, "10 MHz"), (137e3, "137 kHz"))))

# --------------------------------------------------------------------------
# 7. HVAC sinusoid residual after the loop
# --------------------------------------------------------------------------
hdr("7. Residual output amplitude for a sinusoidal room cycle: |Y/Yd| * tempco * dT_amp")
print("Quasi-steady response to a smooth cycle (section 2), unlike the abrupt-ramp onset")
print("transient k*R/wn of section 1.  The oscillator's own thermal lag is ignored, so slow-")
print("loop rows are upper-side values.  zeta = 1, P = 25 min.")
print(" class / tempco / air amplitude                    TC     free-run amp  residual amp")
w = 2 * math.pi / 1500.0
for name, tc, dT, tcs in (
        ("OCXO single oven 5e-10/C (NIST), 0.25 C", 5e-10, 0.25, (100.0, 250.0, 1000.0)),
        ("OCXO 6.7e-12/C (OSA 8788 spec), 0.25 C", 6.7e-12, 0.25, (100.0, 250.0, 1000.0)),
        ("VCXO 5e-8/C (KE0FF measured), 0.3 C", 5e-8, 0.3, (3.0, 8.0, 15.0)),
        ("TCXO 1e-7/C (ASSUMED slope), 0.3 C", 1e-7, 0.3, (3.0, 8.0, 15.0))):
    for T in tcs:
        print(" %-46s %6.0f s  %.2e    %.2e" % (name, T, tc * dT, he(w, 1.0 / T, 1.0) * tc * dT))

# --------------------------------------------------------------------------
# 8. GPS timing noise injected through the proportional path
# --------------------------------------------------------------------------
hdr("8. GPS timing noise injected by the loop: y_rms ~ Kp*sigma_x = 2*zeta*sigma_x/TC")
print("Assumes one unfiltered phase comparison per second with white timing noise sigma_x and")
print("no pre-filter; units that pre-filter (most OCXO designs) do better.  For white PM,")
print("ADEV(1 s) = sqrt(3)*sigma_x/1 s, so the N8UR 2020 PPS ADEVs give:")
for name, adev in (("single-frequency u-blox PPS, ADEV(1 s) ~1e-8", 1e-8), ("dual-frequency / LEA-M8F PPS, ~4e-9", 4e-9)):
    print("  %-46s sigma_x = %.1f ns" % (name, adev / math.sqrt(3) * 1e9))
print()
print(" sigma_x    TC=1/wn    y_rms (zeta=1)   x7 peak    pair x sqrt(2) peak")
for sx in (1.0e-9, 2.3e-9, 5.8e-9):
    for T in (3.0, 8.0, 15.0, 100.0, 250.0, 1000.0):
        y = 2.0 * sx / T
        print(" %4.1f ns  %7.0f s   %.2e        %.2e   %.2e" % (sx * 1e9, T, y, 7 * y, 7 * y * math.sqrt(2)))
print()
print("Check against Beasley 2023 Thunderbolt-E pair (1 sigma of 1 s FFO):")
for T, s1 in ((100.0, 6.064e-11), (1000.0, 7.14e-12)):
    single = s1 / math.sqrt(2)
    print("  TC %4.0f s: pair %.2e -> single %.2e -> implied sigma_x = single*TC/2 = %.1f ns"
          % (T, s1, single, single * T / 2 * 1e9))
print("  ratio of the two pair sigmas = %.1f for a 10x change in TC (model predicts 10)" % (6.064e-11 / 7.14e-12))
print()
print("TC needed so that the PAIR 1 s peak (7 sigma) stays inside 1e-10: TC >= 2*sigma_x*7*sqrt(2)/1e-10")
for sx in (1.0e-9, 2.3e-9, 5.8e-9):
    print("  sigma_x %.1f ns -> TC >= %.0f s" % (sx * 1e9, 2 * sx * 7 * math.sqrt(2) / 1e-10))
print("  A TCXO/XO cannot free-run that long inside 1e-10 (FS740 manual optimum: TCXO 8 s,")
print("  OCXO 250 s, Rb 2000 s), which is the structural reason the short-loop classes miss a")
print("  1 s / 10 s pairwise 1e-10 envelope while meeting it at long averaging.")

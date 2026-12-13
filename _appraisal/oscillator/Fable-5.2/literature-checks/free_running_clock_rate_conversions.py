#!/usr/bin/env python3
"""Arithmetic behind the [derived] values in
_ref/oscillator/Fable-5.2/reviews/review-free-running-computer-audio-clocks.md

Standard library only (run with `python3 -I`).  Every input number is a value
read from a cited source; nothing here is a measurement.  A ppm tolerance or
an Allan deviation is never converted to a slew rate: only (a) frequency
change over a stated time, (b) temperature coefficient times a stated
temperature ramp, and (c) sinusoid/exponential shape assumptions that are
labelled as assumptions.
"""
import math

def ppb_s(ppm, seconds):
    return ppm * 1e3 / seconds

print("== A. Secants: frequency change over a stated time (lower bound on peak rate) ==")
rows = [
    ("DL4YHF notebook audio clock, forced cooling: 1.5 ppm in 30 min", 1.5, 1800),
    ("DL4YHF E-MU 0202 from cold: 2 ppm, if over 5 min", 2.0, 300),
    ("DL4YHF E-MU 0202 from cold: 2 ppm, if over 30 min", 2.0, 1800),
    ("Lenders 2017 RTL-SDR cold start: 4 ppm in 5 min", 4.0, 300),
    ("rtl-sdr.com control dongle, freezer then lamp: 58->72 ppm in 30 min", 14.0, 1800),
    ("rtl-sdr.com (Saitou review) standard dongle from refrigerator: 6 ppm in 30 min", 6.0, 1800),
    ("rtl-sdr.com (Saitou review) standard dongle from refrigerator: 7 ppm in 30 min", 7.0, 1800),
    ("hackrf-dev 2018: 700 Hz at 434 MHz (1.6 ppm) in 10 min", 700/434.0, 600),
    ("hackrf-dev 2018: 1000 Hz at 434 MHz (2.3 ppm) in 10 min", 1000/434.0, 600),
    ("Graham server, rising ambient: 0.5 ppm per hour", 0.5, 3600),
    ("ntpsec Pi 3 daily range 1.884 ppm, if over 12 h", 4.366-2.482, 12*3600),
    ("Pivarnik Pi 3B: ~1 ppm over 5:15->11:30 ambient rise", 1.0, 6.25*3600),
    ("Ridoux 2012 CPU stress: 0.6 ppm (fig. axis) within a 90 min stress period", 0.6, 5400),
    ("Ridoux 2012 CPU stress: <1 ppm, if all within 5 min", 1.0, 300),
    ("Murdoch 2006 Fig. 6: 3.2 ppm p-p, if half-cycle 2 h", 3.2, 7200),
    ("Murdoch 2006 Fig. 6: 3.2 ppm p-p, if half-cycle 30 min", 3.2, 1800),
    ("NTP FAQ: +11 ppm after power-up, if over 1 h", 11.0, 3600),
    ("NTP FAQ: +11 ppm after power-up, if over 15 min", 11.0, 900),
    ("Gburrek 2022 SIMULATED transient: 10 ppm over 5 min", 10.0, 300),
    ("Levine 2020 linear drift 1.5e-8 per day", 0.015, 86400),
]
for name, ppm, sec in rows:
    print(f"{ppb_s(ppm, sec):9.4f} ppb/s  <- {name}")

print()
print("== B. Sinusoidal wander: peak slope = 2*pi*A/P (A = amplitude, P = period) ==")
sin_rows = [
    ("Levine 2020 diurnal, 2e-7 peak-to-peak (A=0.1 ppm), P=24 h", 0.1, 86400),
    ("Veitch 2004 fan/aircon oscillation, A=0.05 ppm, P=100 min", 0.05, 6000),
    ("Veitch 2004 fan/aircon oscillation, A=0.05 ppm, P=200 min", 0.05, 12000),
    ("Ridoux 2012 aircon bump, ASSUMED A=0.01 ppm, P=400 s", 0.01, 400),
    ("Ridoux 2012 aircon bump, ASSUMED A=0.05 ppm, P=400 s", 0.05, 400),
    ("Ridoux 2012 aircon bump, ASSUMED A=0.05 ppm, P=200 s", 0.05, 200),
    ("Murdoch 2006 Fig. 3 room cycle, 0.15 ppm p-p (A=0.075), P=24 h", 0.075, 86400),
]
for name, a_ppm, period in sin_rows:
    print(f"{2*math.pi*a_ppm*1e3/period:9.4f} ppb/s  <- {name}")

print()
print("== C. Temperature coefficient x temperature ramp (ramp is of air/sensor, crystal lags) ==")
tcs = [
    ("Arduino 16 MHz crystal (jorisvr.nl)", 0.06),
    ("Pi 3 near turnover (ntpsec)", 0.039),
    ("Mica2 node 1 (Sommer)", 2.0/921.813/20*1e3),
    ("Mica2 node 2 (Sommer)", 3.0/921.8115/20*1e3),
    ("Pi 3 room air (ntpsec)", 0.256),
    ("IJS PC clock (on file)", 0.277),
    ("Pentium II TSC (Marouani)", 0.431),
    ("P4 desktop, Fig. 6 (Murdoch)", 3.2/5.0),
    ("typical AT upper (Mills, Graham Table 1)", 1.0),
    ("ceramic resonator (jorisvr.nl)", 8.7),
]
ramps = [("0.1 C/min", 0.1/60), ("0.5 C/min", 0.5/60), ("1 C/min", 1/60), ("5 C/min", 5/60), ("2 C/s hair dryer", 2.0)]
print(f"{'coefficient':44s}" + "".join(f"{r[0]:>18s}" for r in ramps))
for name, tc in tcs:
    print(f"{name+' '+format(tc,'.3f')+' ppm/C':44s}" + "".join(f"{tc*1e3*r[1]:16.1f}  " for r in ramps))

print()
print("Marouani Table 1: (349205333-349202435) Hz over (47.25-28) C =",
      round((349205333-349202435)/(47.25-28), 1), "Hz/C =",
      round((349205333-349202435)/(47.25-28)/349.2038e6*1e6, 3), "ppm/C; total",
      round((349205333-349202435)/349.2038e6*1e6, 2), "ppm")
print("Marouani Table 2: heavy-light load = (350797453-350797133)/350.797e6 =",
      round((350797453-350797133)/350.797e6*1e6, 2), "ppm")
print("Sommer Mica2: 921.814->921.812 kHz over 20 C =", round(-2.0/921.813*1e3, 2), "ppm ->",
      round(-2.0/921.813*1e3/20, 3), "ppm/C; 921.813->921.810 =", round(-3.0/921.8115*1e3, 2), "ppm ->",
      round(-3.0/921.8115*1e3/20, 3), "ppm/C (1 Hz reading resolution = 1.08 ppm)")

print()
print("== D. 32.768 kHz tuning fork: slope = 2*beta*(T-T0) ==")
for beta in (0.034, 0.040):
    for dT in (5, 10, 20, 40):
        slope = 2*beta*dT
        print(f"beta={beta:.3f} ppm/C^2, |T-T0|={dT:2d} C: slope {slope:.2f} ppm/C;"
              f" at 1 C/min {slope*1e3/60:6.1f} ppb/s; at 5 C/min {slope*1e3*5/60:6.1f} ppb/s")

print()
print("== E. Exponential warm-up f(t)=D*(1-exp(-t/tau)): initial slope D/tau vs secant over window W ==")
print("ratio secant/peak = (tau/W)*(1-exp(-W/tau))")
for tau_min in (2, 5, 15):
    tau = tau_min*60
    line = f"tau={tau_min:2d} min:"
    for W in (1, 10, 60, 300, 600, 1800, 3600):
        line += f"  W={W:4d}s {tau/W*(1-math.exp(-W/tau)):.3f}"
    print(line)
print("Lenders 4 ppm in first 5 min: implied total D and initial slope for assumed tau")
for tau_min in (2, 3, 5, 10):
    tau = tau_min*60
    D = 4.0/(1-math.exp(-300/tau))
    print(f"  tau={tau_min:2d} min: D={D:5.2f} ppm, initial slope {D*1e3/tau:5.1f} ppb/s")
print("rtl-sdr.com 14 ppm in 30 min: initial slope for assumed tau")
for tau_min in (5, 10, 15):
    tau = tau_min*60
    D = 14.0/(1-math.exp(-1800/tau))
    print(f"  tau={tau_min:2d} min: D={D:5.2f} ppm, initial slope {D*1e3/tau:5.1f} ppb/s")

print()
print("== F. Gburrek 2022 simulation model (NOT a measurement) ==")
sig_ou, sig_ss = 0.05, 1.25
# steady-state variance of AR(1): sig_ou^2 / (1-(1-theta)^2)
r = (sig_ou/sig_ss)**2
theta = 1 - math.sqrt(1 - r)
print(f"theta = {theta:.6f} per step; time constant = {1/theta:.0f} steps")
for step_s, label in ((2048/16000, "if one step = 2^11 samples at 16 kHz (my reading, uncertain)"),):
    print(f"  {label}: step {step_s:.3f} s, time constant {step_s/theta:.0f} s,"
          f" initial slope of a 10 ppm transient {10e3*theta/step_s:.1f} ppb/s")

print()
print("== G. Project allowances expressed other ways ==")
for a in (3.3, 13.0, 67.0):
    print(f"{a:5.1f} ppb/s = {a*300/1e3:5.2f} ppm per 5 min = {a*0.03:5.2f} Hz/s at 30 MHz;"
          f" needs {a/1e3*60:5.3f} C/min at 1 ppm/C, {a/1e3*60/0.3:5.2f} C/min at 0.3 ppm/C")

print()
print("== H. Static-offset counts, protyposis.net GPS table (25 device models, 36 rows) ==")
audio = {"Acer A200": 13.39, "Acer TM8172": -2.88, "iPad 2": 13.73, "iPhone 6+": 416.84,
         "iPod touch 4G": 416.76, "Nexus 7 2012": 2.92, "Nexus 7 2013": 7.44, "Edirol UA-5": -3.21,
         "iRiver H120": 93.98, "iRiver H320": 57.96, "Nexus 4 r10": 6.74, "Nexus 4 r11": 4.12,
         "Nexus 5": 6.44, "Microtrack": -40.42, "Galaxy Note 10.1": 17.03, "Galaxy S2": 273.93,
         "Galaxy S5": 1.77, "Galaxy Spica": -15.13, "Samsung NP900X3A": -98.25,
         "Sony PCM-M10": 8.61, "Zoom R16": 23.46}
n = len(audio)
for lim in (20, 50, 100, 200):
    k = sum(1 for v in audio.values() if abs(v) > lim)
    print(f"audio rows outside +/-{lim:3d} ppm: {k} of {n} ({100*k/n:.0f} %)")
vals = sorted(abs(v) for v in audio.values())
print("median |offset| of audio rows:", vals[n//2], "ppm")
print("Huygens: pairwise st.dev 4.5 ppm (T-40) -> single-clock st.dev if independent:", round(4.5/math.sqrt(2), 2), "ppm")
print("Marouani same-model spread: AMD1.3", round((1343175836-1343134661)/1343.17e6*1e6, 1), "ppm;",
      "Intel2.4", round((2393925792-2393857038)/2393.89e6*1e6, 1), "ppm;",
      "Intel266", round((266318621-266312792)/266.3155e6*1e6, 1), "ppm")
print("Arduino (jorisvr.nl): crystal", round((16001674.7-16e6)/16, 1), "ppm; ceramic", round((15987821.8-16e6)/16, 1), "ppm;",
      "crystal range test 2:", round(59/16, 2), "ppm; ceramic range test 2:", round(4574/16, 1), "ppm")

print()
print("== I. ASSUMED thermostat-cycle model (no source measures this): crystal temperature")
print("   T(t) = A*sin(2*pi*t/P); peak dT/dt = 2*pi*A/P; rate = coefficient * peak dT/dt ==")
for a_c, p_min in ((0.5, 20), (1.0, 20), (1.0, 10), (2.0, 20)):
    peak = 2*math.pi*a_c/(p_min*60)
    line = f"A={a_c:.1f} C, P={p_min:2d} min: peak {peak*60:.3f} C/min ->"
    for tc in (0.06, 0.3, 0.64, 1.0):
        line += f"  {tc:.2f} ppm/C: {tc*1e3*peak:5.2f} ppb/s"
    print(line)

print()
print("== J. Other small conversions ==")
print("NTP FAQ free-running clock gains 50 ms per hour =", round(0.05/3600*1e6, 1), "ppm")
print("Graham Pi 3: 5000 us error at 620 s =", round(5000e-6/620*1e6, 2), "ppm mean frequency error")
print("Graham hair-dryer: 1 ms error in 25 s =", round(1e-3/25*1e6, 1), "ppm mean frequency error (static part not separable)")
print("Wang & Li 2019: 1.0 ppm per day =", round(1.0e3/86400, 4), "ppb/s")
print("DL4YHF warning threshold 0.025 Hz/s: at 48 kHz", round(0.025/48000*1e9), "ppb/s; at 192 kHz", round(0.025/192000*1e9), "ppb/s")
print("DL4YHF 15 mHz at 10 kHz =", round(0.015/10000*1e6, 2), "ppm")
print("EbNaut page: 2.5 mHz at 77.5 kHz =", round(2.5e-3/77500*1e9, 1), "ppb")
print("Murdoch Fig. 5: 0.31-0.33 ppm p-p over 1-1.5 C =", round(0.31/1.5, 2), "to", round(0.33/1.0, 2), "ppm/C")
print("ntpsec zero-TC step test: (4.43-4.12)/5 C =", round((4.43-4.12)/5, 3), "ppm/C; (4.40-4.12)/5 C =", round((4.40-4.12)/5, 3), "ppm/C")
print("Pivarnik: ~1 ppm over 22.2-18.9 = 3.3 C ambient ->", round(1/3.3, 2), "ppm/C (ambient, order of magnitude)")
print("PIT base clock: 14.31818 MHz / 12 =", round(14.31818/12, 6), "MHz")
print("Mica2 clock if nominal were 7.3728 MHz / 8 = 921.6 kHz: 921.813 kHz would be",
      round((921.813/921.6-1)*1e6), "ppm high (nominal NOT confirmed in the source)")
print("LTESS-track non-TCXO RTL-SDR daily +/-5 ppm, if sinusoidal with P=24 h: peak",
      round(2*math.pi*5e3/86400, 3), "ppb/s; if the same swing in 6 h (secant):", round(10e3/(6*3600), 3), "ppb/s")
print("Graham Table 1: 15 ppm over 25-40 C =", round(15/15, 2), "ppm/C")
print("Allowance vs measured cold-start secant: 67/13.3 =", round(67/13.3, 1), "; 67/47 =", round(67/47, 2), "; 13/0.83 =", round(13/0.83, 1), "; 3.3/0.14 =", round(3.3/0.14, 1))

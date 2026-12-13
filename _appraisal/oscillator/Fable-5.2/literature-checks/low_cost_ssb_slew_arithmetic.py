#!/usr/bin/env python3
"""Arithmetic behind review-low-cost-ssb-radio-references.md.

Run with:  python3 -I low_cost_ssb_slew_arithmetic.py > low_cost_ssb_slew_arithmetic.out.txt

Standard library only.  Every input number is a value quoted in the review
from a source that was opened; nothing here is a measurement of ours.  All
"rates" produced from an excursion over a window are SECANTS, i.e. lower
bounds on the peak rate inside that window.  Rates produced from a static
frequency-versus-temperature slope are QUASI-STATIC MODEL values that assume
the oscillator follows the stated temperature ramp with no lag or overshoot.
"""


def ppb_s(delta_hz, carrier_hz, seconds):
    """Secant rate in ppb/s for delta_hz at carrier_hz over seconds."""
    return delta_hz / carrier_hz * 1e9 / seconds


def line(label, value, unit=""):
    print(f"{label:<78s} {value:>10.4g} {unit}")


print("== 1. Allowances under test ==")
for a in (2.7, 13.0, 27.0):
    print(f"{a:5.1f} ppb/s pairwise = {a * 300 / 1000:5.2f} ppm per 5 min"
          f" = {a * 1e-9 * 27.185e6:6.3f} Hz/s at 27.185 MHz"
          f" = {a * 1e-9 * 14.0e6:6.3f} Hz/s at 14 MHz")

print()
print("== 2. Uniden Bearcat 980 SSB, Timco report 26AUT12 (static, 1 h soak per point) ==")
temps = [-30, -20, -10, 0, 10, 20, 30, 40, 50]
ppm = [19.09, 19.61, 17.76, 15.88, 9.78, 3.11, -3.65, -9.49, -12.53]
slopes = []
for i in range(len(temps) - 1):
    s = (ppm[i + 1] - ppm[i]) / (temps[i + 1] - temps[i])
    slopes.append(s)
    print(f"  {temps[i]:+4d} -> {temps[i + 1]:+4d} C : {s:+.3f} ppm/C"
          f" = {s * 27.185:+.1f} Hz/C at 27.185 MHz")
print(f"  total span {max(ppm) - min(ppm):.2f} ppm over 80 C;"
      f" steepest |slope| {max(abs(s) for s in slopes):.3f} ppm/C")
print("  supply +-15 % of 13.8 V: -0.07 / -0.18 ppm"
      f" -> {0.18 * 27.185:.1f} Hz worst, {0.18 / (0.15 * 13.8):.3f} ppm/V")
steep = max(abs(s) for s in slopes)
print("  quasi-static slew for a temperature ramp (single radio; pair = 2x if opposed):")
for ramp in (0.1, 0.24, 0.5, 1.0, 2.0, 2.4, 5.0):
    r = steep * ramp / 60 * 1000
    print(f"    {ramp:4.2f} C/min -> {r:6.2f} ppb/s single, {2 * r:6.2f} ppb/s opposed pair,"
          f" {r * 1e-9 * 27.185e6:6.3f} Hz/s single at 27.185 MHz")
print("  ramp needed for ONE radio at the steepest slope to reach each pairwise allowance:")
for a in (2.7, 13.0, 27.0):
    print(f"    {a:5.1f} ppb/s -> {a / 1000 / steep * 60:5.2f} C/min"
          f" (two opposed radios: {a / 2000 / steep * 60:5.2f} C/min each)")

d_ppm = ppm[temps.index(0)] - ppm[temps.index(30)]
print(f"  scenario: soaked 0 C -> +30 C changes offset by {d_ppm:.2f} ppm"
      f" = {d_ppm * 27.185:.0f} Hz at 27.185 MHz; warm-through time is an ASSUMPTION:")
for minutes in (10, 20, 30):
    r = d_ppm * 1000 / (minutes * 60)
    print(f"    {minutes:2d} min -> {r:5.1f} ppb/s, {r * 1e-9 * 27.185e6:5.2f} Hz/s at 27.185 MHz")
print("  HVAC model, crystal ramp 0.2-0.5 C/min: single"
      f" {steep * 0.2 / 60 * 1000:.2f}-{steep * 0.5 / 60 * 1000:.2f} ppb/s,"
      f" opposed pair {2 * steep * 0.2 / 60 * 1000:.2f}-{2 * steep * 0.5 / 60 * 1000:.2f} ppb/s;"
      f" 13 ppb/s is {13 / (2 * steep * 0.5 / 60 * 1000):.1f}-{13 / (2 * steep * 0.2 / 60 * 1000):.1f} x that pair")
print(f"  tuning-fork slope 2.4 ppm/C reaches 27 ppb/s at {27 / 1000 / 2.4 * 60:.3f} C/min")

print()
print("== 3. Regulatory limits expressed in ppm (offset bounds, NOT slew) ==")
line("FCC 47 CFR 95.965: 50 ppm at 27.185 MHz", 50e-6 * 27.185e6, "Hz")
line("ETSI EN 300 433 V2.1.1 cl. 7.1.3: 0.6 kHz at 27.185 MHz", 600 / 27.185e6 * 1e6, "ppm")
line("Cobra 148GTL manual 'tolerance 0.005 %' at 27.185 MHz", 50e-6 * 27.185e6, "Hz")
line("Cobra 148GTL manual 'stability 0.001 %' at 27.185 MHz", 10e-6 * 27.185e6, "Hz")
line("Galaxy DX99V reference read 10.24032 vs 10.24000 MHz (forum)", 320 / 10.24e6 * 1e6, "ppm")

print()
print("== 4. 32.768 kHz tuning-fork reference (Epson FC2012AN: B = -0.04 ppm/C^2 max, Ti = 25 +-5 C) ==")
B = 0.04
for dT in (5, 10, 20, 30, 35):
    slope = 2 * B * dT
    print(f"  |T - Ti| = {dT:2d} C: offset {-B * dT * dT:6.1f} ppm, |slope| {slope:4.2f} ppm/C;"
          f" at 0.5 C/min {slope * 0.5 / 60 * 1000:5.1f} ppb/s, at 1 C/min {slope / 60 * 1000:5.1f} ppb/s")
print("  (parabola only; the Si473x frequency-locked tuning loop and SSB patch add their own error)")

print()
print("== 5. Secants from published excursions (lower bounds on peak rate) ==")
rows = [
    ("QDX rev1 crystal, power-on: 30 Hz at 14.074 MHz in 12 min", 30, 14.074e6, 720),
    ("QDX rev1 crystal, FT8 duty 12->47 min: further ~60 Hz", 60, 14.074e6, 2100),
    ("QDX rev1 crystal, total 90 Hz in 47 min", 90, 14.074e6, 2820),
    ("Tecsun PL-880 on CHU 7.850 MHz: 1046->1012 Hz in ~30 min", 34, 7.850e6, 1800),
    ("Tecsun PL-880: 1011->1034 Hz over ~7 h", 23, 7.850e6, 7 * 3600),
    ("SDR-1000 200 MHz XO: 1600->750 Hz at 50 MHz in 50 min", 850, 50e6, 3000),
    ("SDR-1000 steady state: 15 Hz excursion at 50 MHz (duration not given; if 60 s)", 15, 50e6, 60),
    ("SDR-1000 steady state: 15 Hz excursion at 50 MHz (if 300 s)", 15, 50e6, 300),
    ("EI7GL example: 15 Hz in a 2 min WSPR slot at 28.1246 MHz", 15, 28.1246e6, 120),
    ("QRP Labs AN001: 4 Hz in a 110.6 s WSPR frame at 28.1246 MHz", 4, 28.1246e6, 110.6),
    ("QRP Labs AN001: 2 Hz at the 27 MHz reference in one frame", 2, 27e6, 110.6),
    ("QDX (TCXO) RX after 2x FST4W-300 TX: 0.75 Hz at 10 MHz, tau 230 s (initial slope (0.75-0.2)/tau)",
     0.55, 10e6, 230),
    ("Hayward JFET Hartley VFO: 150 Hz in first 10 min (7 MHz assumed)", 150, 7e6, 600),
    ("FT-7B spec: 100 Hz per 30 min after warm-up, read at 28.5 MHz", 100, 28.5e6, 1800),
    ("FT-7B spec: 300 Hz from cold start, if over 30 min, at 28.5 MHz", 300, 28.5e6, 1800),
    ("Semtech SX1261 +15 dBm, 915 MHz: 20 Hz/s (as cited by Hofmann et al.)", 20, 915e6, 1),
    ("Semtech SX1261 +15 dBm, 915 MHz: 80 Hz/s", 80, 915e6, 1),
    ("  with thermal isolation: 10 Hz/s", 10, 915e6, 1),
    ("  with thermal isolation: 30 Hz/s", 30, 915e6, 1),
    ("Sigfox limit 20 Hz/s mean (100 bps) at 868 MHz [spec limit]", 20, 868e6, 1),
    ("Sigfox limit 30 Hz/s peak (100 bps) at 868 MHz [spec limit]", 30, 868e6, 1),
    ("LoRa limit 40.69 Hz in 400 ms at 915 MHz [spec limit, per ST AN5646]", 40.69, 915e6, 0.4),
]
for label, d, f, t in rows:
    r = ppb_s(d, f, t)
    print(f"  {label:<98s} {d / f * 1e6:8.3f} ppm  {r:9.3f} ppb/s  {r * 1e-9 * f:8.4f} Hz/s at carrier")

print()
print("== 6. Fractional excursions already normalised ==")
frac = [
    ("RTL-SDR non-TCXO cold start: 4 ppm within first 5 min (WINTECH'17)", 4.0, 300),
    ("RTL-SDR TCXO cold start: 0.8 ppm within first 5 min", 0.8, 300),
    ("RTL-SDR non-TCXO, freezer -> lamp: 58 -> 72 ppm in 30 min (rtl-sdr.com)", 14.0, 1800),
    ("RTL-SDR non-TCXO, fridge -> 30 min: 6-7 ppm (rtl-sdr.com / Nobu)", 6.5, 1800),
    ("NESDR Mini 2 on SatNOGS: 36 -> 40 ppm as it warms (time not given; if 10 min)", 4.0, 600),
]
for label, p, t in frac:
    print(f"  {label:<82s} {p * 1000 / t:8.3f} ppb/s  {p * 1e-6 * 30e6 / t:7.4f} Hz/s if scaled to 30 MHz")
import math
print("  RTL-SDR non-TCXO daily +-5 ppm, IF sinusoidal with 24 h period: peak"
      f" {2 * math.pi * 5e3 / 86400:.3f} ppb/s [model]")

print()
print("== 7. WSPR drift field: +-4 Hz per frame decoder limit, as a fractional rate per band ==")
for name, f in (("160 m", 1.8366e6), ("40 m", 7.0386e6), ("20 m", 14.0956e6),
                ("11 m (27.185)", 27.185e6), ("10 m", 28.1246e6), ("2 m", 144.489e6)):
    for hz in (1, 4):
        print(f"  {name:<14s} {hz} Hz per 110.6 s frame = {ppb_s(hz, f, 110.6):7.3f} ppb/s")
print("  FST4W: drift must stay inside one tone spacing; -1800: 0.089 Hz in 1800 s at 14.0956 MHz ="
      f" {ppb_s(0.089, 14.0956e6, 1800) * 1000:.2f} ppt/s")

print()
print("== 8. Temperature coefficients quoted in other units ==")
line("SDR-1000: -9.4 Hz/degF at 50 MHz -> ppm/C", 9.4 / 50e6 * 1e6 * 1.8, "ppm/C")
line("Crystek CHOX20 TCXO overnight: 0.5 Hz / 3 C at 10 MHz", 0.5 / 3 / 10e6 * 1e6, "ppm/C")
line("Crystek CHOX20 TCXO hot air: 4.4 Hz / 20 C at 10 MHz", 4.4 / 20 / 10e6 * 1e6, "ppm/C")
line("Hayward 7 MHz Colpitts, NP0 only: -28 ppm/C at 0.1 C/min", 28 * 0.1 / 60 * 1000, "ppb/s")
line("Hayward compensated VFO: 2 ppm/C at 0.1 C/min", 2 * 0.1 / 60 * 1000, "ppb/s")
line("MEMS XO DSC6101 at 144.42 MHz: ~1 kHz under freeze spray", 1000 / 144.42e6 * 1e6, "ppm")
line("KiwiSDR (GPS-aided) 1 s frequency error sigma 0.046 Hz at 10 MHz", 0.046 / 10e6 * 1e9, "ppb")
line("QDX (TCXO) RX 1 s frequency error sigma 0.008 Hz at 10 MHz", 0.008 / 10e6 * 1e9, "ppb")
line("Hermes-Lite 2 (0.5 ppm TCXO): 0.3 Hz drift at 27 MHz", 0.3 / 27e6 * 1e9, "ppb")

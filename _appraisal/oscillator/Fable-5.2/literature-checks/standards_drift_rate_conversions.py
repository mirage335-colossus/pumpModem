#!/usr/bin/env python3 -I
"""Unit conversions and derived bounds for the standards/system drift-rate review.

THEORETICAL / ARITHMETIC ONLY.  Every input number below is quoted from a source
opened for
  _ref/oscillator/Fable-5.2/reviews/review-standards-and-system-drift-requirements.md
and every output is a unit conversion or a bound derived under the assumption
stated next to it.  Nothing here is a measurement.  Run:  python3 -I <this file>

Conventions: fractional frequency y = df/f0; "ppb/s" = 1e-9 per second.
"""
import math

def ppb_s(hz_per_s, carrier_hz):
    return hz_per_s / carrier_hz * 1e9

def line(label, value, unit="ppb/s", note=""):
    print(f"{label:<74s} {value:>12.4g} {unit:<8s} {note}")

print("== 1. Stated rate limits converted to ppb/s ==")
line("H.222.0 2.4.2.1: 75e-3 Hz/s at 27 MHz", ppb_s(75e-3, 27e6))
line("  same, per hour", ppb_s(75e-3, 27e6) * 3600 / 1000, "ppm/h")
line("  Garner 2005 slide prints 0.000278 ppm/s; correct value", ppb_s(75e-3, 27e6) / 1000, "ppm/s", "(slide is 10x low)")
line("NTSC subcarrier 0.1 Hz/s at 3.579545 MHz", ppb_s(0.1, 3579545.0))
line("PAL-B/G subcarrier 0.1 Hz/s at 4.43361875 MHz", ppb_s(0.1, 4433618.75))
line("IEC/IEEE 60802 ClockTarget 3 ppm/s", 3000.0)
line("IEC/IEEE 60802 LocalClock 1 ppm/s", 1000.0)
line("802.1AS 'Annex Z assumption 9' 4 ppm/s", 4000.0)
line("G.813 Opt 2 holdover drift 5.8e-6 ppm/s", 5.8e-6 * 1000)
line("  same, per day", 5.8e-6 * 86400, "ppm/day")
for name, b in [("G.813/G.8262 Opt 1, G.8262.1 b=1.16e-4 ns/s^2", 1.16e-4),
                ("G.8262 Opt 2 / G.812 Type IV b=d=4.63e-4 ns/s^2", 4.63e-4),
                ("G.812 Type I b=2.3e-6 ns/s^2", 2.3e-6),
                ("G.812 Type III/V b=1.16e-5 ns/s^2", 1.16e-5),
                ("G.812 Type VI b=2.3e-4 ns/s^2", 2.3e-4)]:
    line(name, b, "ppb/s", f"= {b*1e-9*86400:.3g} per day")
line("G.812 Type II after 1 day: 1.16e-6 ns/s per s", 1.16e-6, "ppb/s", "= 1.0e-10 per day")
line("GSM CTS-FP correction slope 0.1 ppm per 4.320 s", 0.1e3 / 4.320)
line("Septentrio mosaic-T disciplining limit (via SparkFun) 3 ppb/s", 3.0)
line("TR 36.763 LEO-600 km Doppler rate 0.27 ppm/s", 270.0)
line("TR 36.763 LEO-1200 km Doppler rate 0.13 ppm/s", 130.0)
line("TR 36.763 GEO Doppler rate 0.000045 ppm/s", 0.045)
line("Cosart/Garner 2009 measured XO: 1.2e-8 per minute", 1.2e-8 / 60 * 1e9)
line("NIST 2023 GPSDC holdover ageing 1 ns/s/day", 1.0 / 86400)
line("NIST 2023 GPSDC holdover ageing 3 ns/s/day", 3.0 / 86400)

print()
print("== 2. LPWAN figures (Hz/s at the stated carrier) ==")
for lbl, hz, fc in [("AN1200.37 (as read by Hofmann et al.) XO, std PCB: 20 Hz/s @915 MHz", 20, 915e6),
                    ("AN1200.37 XO, std PCB: 80 Hz/s @915 MHz", 80, 915e6),
                    ("AN1200.37 XO thermally isolated: 10 Hz/s @915 MHz", 10, 915e6),
                    ("AN1200.37 XO thermally isolated: 30 Hz/s @915 MHz", 30, 915e6),
                    ("AN1200.37 TCXO: <20 Hz/s @915 MHz", 20, 915e6),
                    ("Sigfox (ST AN5646) transient 30 Hz/s for 320 ms @868.13 MHz", 30, 868.13e6),
                    ("Sigfox (ST AN5646) established 20 Hz/s for 1.76 s @902.2 MHz", 20, 902.2e6),
                    ("Hofmann 2021 LoRa LS-5 datasheet Dmax 4.5 Hz/s @830 MHz", 4.5, 830e6),
                    ("Hofmann 2021 LoRa LS-5 measured tolerable 2 Hz/s @830 MHz", 2.0, 830e6),
                    ("Hofmann 2021 UCSS US-5 measured tolerable 10 Hz/s @830 MHz", 10.0, 830e6)]:
    line(lbl, ppb_s(hz, fc))
print("LoRa Freq_drift_max = BW/(3*2^SF) (16x with LDRO), BW = 125 kHz:")
for sf in (7, 8, 9, 10, 11, 12):
    d = 125e3 / (3 * 2 ** sf)
    print(f"   SF{sf:<2d}: {d:8.2f} Hz   x16 (LDRO): {16*d:8.2f} Hz")
for lbl, hz, t, fc in [("ST AN5646: 40.69 Hz after 0.4 s @915 MHz", 40.69, 0.4, 915e6),
                       ("ST AN5646: 40.69 Hz after 0.7 s @868 MHz", 40.69, 0.7, 868e6),
                       ("ST AN5646: 162.76 Hz after 2.0 s @868 MHz", 162.76, 2.0, 868e6),
                       ("ST AN5646: 162.76 Hz after 2.8 s @868 MHz", 162.76, 2.8, 868e6)]:
    line("  mean-rate equivalent, " + lbl, ppb_s(hz / t, fc), "ppb/s", "[derived: linear drift assumed]")

print()
print("== 3. Burst-radio 'drift' limits (synthesiser pulling, NOT crystal drift) ==")
line("Bluetooth LE 400 Hz/us @2.44 GHz", ppb_s(400 / 1e-6, 2.44e9), "ppb/s")
line("Bluetooth LE 50 kHz per packet @2.44 GHz", 50e3 / 2.44e9 * 1e6, "ppm")
line("DECT 15 kHz per slot (416.7 us) @1.89 GHz", ppb_s(15e3 / 416.7e-6, 1.89e9), "ppb/s")

print()
print("== 4. 3GPP NB-IoT/eMTC uplink gap: implied (NOT stated) bound ==")
for tol in (0.1, 0.2):
    line(f"{tol} ppm budget consumed linearly over 256 ms", tol * 1000 / 0.256, "ppb/s", "[derived upper bound]")

print()
print("== 5. Slope x ramp products [derived] ==")
ramps = [0.02, 0.1, 0.5, 1.0, 5.0, 25.0]  # degC/min
slopes = [("OCXO, SiTime Epoch class 0.02 ppb/degC", 0.02),
          ("OCXO, STP3593LF 50 ppt p-p over 102 degC (mean)", 0.05 / 102),
          ("MEMS TCXO SiT5357 Stratum 3+ max 2 ppb/degC", 2.0),
          ("MEMS TCXO SiT5357 Stratum 3 max 10 ppb/degC", 10.0),
          ("MEMS TCXO SiT5155 GNSS 15 ppb/degC", 15.0),
          ("Quartz Stratum 3 TCXO TXC 7N19471003 0.1 ppm/degC", 100.0),
          ("chrony tempcomp example 0.183 ppm/degC (PC clock)", 183.0),
          ("AT-cut XO near 28 degC, Garner/McCall cubic 0.311 ppm/degC", 311.0),
          ("NTP FAQ 'typical quartz' 1 ppm/degC", 1000.0),
          ("AT-cut XO at -40 degC, Garner/McCall cubic 1.35 ppm/degC", 1350.0)]
print(f"{'slope':<66s}" + "".join(f"{r:>9g}" for r in ramps) + "   degC/min -> ppb/s")
for name, s in slopes:
    print(f"{name:<66s}" + "".join(f"{s * r / 60:>9.3g}" for r in ramps))

print()
print("== 6. Garner (2021) / McCall (2023) cubic f(T) [ppm], slope and drift ==")
a, b, c, d = 0.00012, -0.01005, -0.0305, 5.73845
def slope(T):
    return 3 * a * T * T + 2 * b * T + c
Tmin_slope = -b / (3 * a)
print(f"slope minimum at T = {Tmin_slope:.1f} degC: {slope(Tmin_slope):.4f} ppm/degC")
for T in (-40, -20, 0, 10, 25, 40, 55, 70, 85):
    print(f"   T={T:>4d} degC  slope={slope(T):>8.4f} ppm/degC   at 25 degC/min: {slope(T)*25/60*1000:>8.1f} ppb/s"
          f"   at 0.5 degC/min: {slope(T)*0.5/60*1000:>7.2f} ppb/s")
print(f"check Garner 2021: 0.56 ppm/s / 0.41666667 degC/s = {0.56/0.41666667:.3f} ppm/degC (cubic at -40: {slope(-40):.3f})")
# McCall quarter-sinusoid, -40..85 degC in 125 s: T(t) = Tmin + R sin(tau t), max dT/dt = tau R
R, tau = 125.0, math.pi / (125 * 2)
print(f"McCall quarter-sinusoid max dT/dt = {tau*R:.3f} degC/s; x slope(-40) = {tau*R*slope(-40):.2f} ppm/s (slides: 2.12)")
print(f"Woods quadratic TC=0.05 ppm/degC^2: slope at -40 degC = {2*0.05*65:.2f} ppm/degC; x 0.4167 degC/s = "
      f"{2*0.05*65*0.41666667:.2f} ppm/s (Garner Dec 2020: ~2.7)")

print()
print("== 7. Bounds on a SUSTAINED linear drift implied by phase masks [derived] ==")
print("Assumption: output phase error x(t) = 0.5*D*t^2 (pure linear frequency drift D, no other noise);")
print("MTIE(tau) >= 0.5*D*tau^2  =>  D <= 2*MTIE/tau^2.   TDEV of linear drift = D*tau^2/sqrt(6).")
def prtc_a(tau):
    return (0.275e-3 * tau + 0.025) * 1e-6 if tau <= 273 else 0.10e-6
def prtc_b(tau):
    return (0.275e-3 * tau + 0.025) * 1e-6 if tau <= 54.5 else 0.04e-6
for name, f, taus in [("G.8272 PRTC-A (locked GNSS clock)", prtc_a, (10, 100, 273, 1000, 10000)),
                      ("G.8272 PRTC-B (locked GNSS clock)", prtc_b, (10, 54.5, 100, 1000, 10000))]:
    for tau in taus:
        line(f"{name} tau={tau:g} s, MTIE={f(tau)*1e9:.1f} ns", 2 * f(tau) / tau ** 2 * 1e9)
for tau in (1, 10, 100):
    line(f"G.813/G.8262 Opt1 temperature allowance 0.5*tau ns, tau={tau} s (locked SEC)", 2 * 0.5e-9 * tau / tau ** 2 * 1e9)
for tau in (0.05, 1.0, 10.0):
    line(f"802.1AS Annex B TDEV mask 5*tau ns at tau={tau:g} s", 5e-9 * tau * math.sqrt(6) / tau ** 2 * 1e9)
line("  ratio 60802 3 ppm/s to mask-equivalent at 10 s", 3000 / (5e-9 * 10 * math.sqrt(6) / 100 * 1e9), "x", "(Garner: 'more than a factor of 1000')")
line("  ratio at 0.05 s", 3000 / (5e-9 * 0.05 * math.sqrt(6) / 0.05 ** 2 * 1e9), "x", "(Garner: 'approximately a factor of 10')")

print()
print("== 8. Amateur weak-signal de facto tolerances ==")
T_wspr = 162 * 256 / 375.0
print(f"WSPR: 162 symbols x 256/375 s = {T_wspr:.2f} s; wsprd searches total linear drift -4..+4 Hz over that span")
for band, fc in [("475 kHz", 0.4742e6), ("1.8366 MHz", 1.8366e6), ("7.0386 MHz", 7.0386e6),
                 ("14.0956 MHz", 14.0956e6), ("28.1246 MHz", 28.1246e6), ("50.293 MHz", 50.293e6)]:
    line(f"  wsprd max |drift| 4 Hz/{T_wspr:.1f} s at {band}", ppb_s(4 / T_wspr, fc))
print("FST4/FST4W: 'frequency stability better than [tone spacing] over the duration' (mean-rate equivalent):")
for mode, spacing, T in [("-120", 1.46, 120), ("-300", 0.56, 300), ("-900", 0.180, 900), ("-1800", 0.089, 1800)]:
    for band, fc in [("137 kHz", 137e3), ("475 kHz", 475e3), ("14.0956 MHz", 14.0956e6)]:
        line(f"  FST4W{mode}: {spacing} Hz over {T} s at {band}", ppb_s(spacing / T, fc))
print("TAPR 2022 (Griffiths et al.) QDX TCXO transceiver after transmit: 0.75 Hz -> 0.2 Hz, time constant ~230 s:")
for fc in (10e6, 14.0956e6):
    line(f"  initial recovery slope (0.75-0.2)/230 Hz/s at {fc/1e6:g} MHz (carrier not stated)", ppb_s(0.55 / 230, fc))
    line(f"  total excursion 0.75 Hz at {fc/1e6:g} MHz", 0.75 / fc * 1e9, "ppb")

print()
print("== 9. Project allowances for comparison (pairwise fractional, from the task brief) ==")
for cls, vals in [("free-running crystal +-200 ppm", (3.3, 13, 67)),
                  ("cheap SSB crystals +-20 ppm", (2.7, 13, 27)),
                  ("+-0.5 ppm TCXO radios", (0.33, 1.0, 8.3))]:
    print(f"  {cls:<34s} steady/HVAC/rapid = {vals} ppb/s")
print("  locked GPSDO XO 0.0067-0.4, TCXO 0.0033-0.2, OCXO 0.0017-0.05 ppb/s")
print("Equivalent single-oscillator temperature ramps (pair = 2 oscillators drifting oppositely, worst case):")
for cls, slope_ppb, vals in [("AT-cut XO near room temp, 311 ppb/degC", 311.0, (3.3, 13, 67)),
                             ("PC clock, 1 ppm/degC (NTP FAQ)", 1000.0, (3.3, 13, 67)),
                             ("quartz TCXO, 100 ppb/degC (TXC)", 100.0, (0.33, 1.0, 8.3)),
                             ("MEMS TCXO, 15 ppb/degC (SiT5155)", 15.0, (0.33, 1.0, 8.3))]:
    print(f"  {cls:<42s}" + "".join(f"  {v:g} ppb/s <-> {v/2/slope_ppb*60:.3g} degC/min each" for v in vals))

print()
print("== 10. How long can an allowance rate persist before the static band is used up? [derived] ==")
print("Pure arithmetic: duration = (full static span of ONE oscillator, 2 x tolerance) / (pairwise rate / 2),")
print("i.e. both oscillators slewing in opposite directions across their whole band.  A rate sustained for")
print("longer than this is impossible without a reversal; it says nothing about how long real drifts last.")
for cls, tol_ppm, vals in [("free-running XO, thermal span taken as +-50 ppm (60802 offset range)", 50.0, (3.3, 13, 67)),
                           ("cheap SSB crystal +-20 ppm", 20.0, (2.7, 13, 27)),
                           ("TCXO +-0.5 ppm", 0.5, (0.33, 1.0, 8.3))]:
    print(f"  {cls}")
    for v in vals:
        dur = (2 * tol_ppm * 1000) / (v / 2)
        print(f"     pairwise {v:>5g} ppb/s -> at most {dur:>10.0f} s ({dur/60:.1f} min)")

print()
print("== 11. Extra slope x ramp rows used in the review table [derived] ==")
line("McCormick 2021: 1.5 ppm/degC at -40 degC x 5 degC/min test ramp", 1.5e3 * 5 / 60)
line("SiTime AN10063: quartz OCXO 3 ppb/degC x 0.5 degC/min", 3 * 0.5 / 60)
line("SiTime AN10063: quartz OCXO 30 ppb/degC (past rated range) x 0.5 degC/min", 30 * 0.5 / 60)
line("SiTime AN10063: quartz TCXO 3000 ppb/degC at 125 degC x 0.5 degC/min", 3000 * 0.5 / 60)
line("QDX: mean heating slope 0.75 Hz / 600 s at 10 MHz (if accumulated over both cycles)", ppb_s(0.75 / 600, 10e6))

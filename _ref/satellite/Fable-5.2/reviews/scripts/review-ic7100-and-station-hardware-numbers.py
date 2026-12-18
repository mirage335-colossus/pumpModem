#!/usr/bin/env python3
"""Derived numbers for review-ic7100-and-station-hardware.md.

Theoretical / arithmetic only.  Every input is a figure quoted in the review
from a named source, or a stated assumption.  Nothing here is a measurement.

Run:  python3 -I review-ic7100-and-station-hardware-numbers.py \
          > review-ic7100-and-station-hardware-numbers.out.txt

Simplifications (stated again where used):
  * Doppler-rate and line-of-sight-rate figures use a straight-line fly-by at
    circular orbital speed over a non-rotating spherical Earth, overhead pass,
    evaluated at closest approach.  They are upper-bound style planning
    figures, not orbit propagation.
"""
import math

C = 299_792_458.0          # m/s
MU = 3.986004418e14        # m^3/s^2
RE = 6_371_000.0           # m, mean Earth radius

F_2M = 145.9e6
F_70 = 435.6e6


def section(title):
    print()
    print("=" * 78)
    print(title)
    print("=" * 78)


# ---------------------------------------------------------------------------
section("1. Reference error in hertz (specification +/-0.5 ppm; service adjust +/-30 Hz at 440 MHz)")
for ppm in (0.5, 0.1, 0.068):
    for f in (145.9e6, 435.0e6, 437.0e6):
        print(f"  {ppm:5.3f} ppm at {f/1e6:7.1f} MHz = +/-{ppm*1e-6*f:7.1f} Hz")
print(f"  +/-30 Hz at 440 MHz = +/-{30/440e6*1e6:.3f} ppm (service-manual adjustment tolerance)")

# ---------------------------------------------------------------------------
section("2. Oscillator slew classes of the repository oscillator note, in Hz/s at RF")
rates_ppb_s = [
    ("settled, receiving (<=0.02 ppb/s)", 0.02),
    ("warm-up / intermittent TX low (0.05 ppb/s)", 0.05),
    ("warm-up, one IC-7100, min 5-10 (0.23 ppb/s)", 0.23),
    ("warm-up / intermittent TX high (0.3 ppb/s)", 0.3),
    ("key-down or fan switch low (1.0 ppb/s)", 1.0),
    ("key-down, one IC-705 at 10 W (1.57 ppb/s)", 1.57),
]
print(f"  {'state':48s} {'145.9 MHz':>10s} {'435.6 MHz':>10s}   (Hz/s)")
for name, r in rates_ppb_s:
    print(f"  {name:48s} {r*1e-9*F_2M:10.4f} {r*1e-9*F_70:10.4f}")
print("  Excursions:")
for name, ppb in (("warm-up 70 ppb (one IC-7100, 5 min)", 70.0),
                  ("key-down 203 ppb in 5 min (one IC-705)", 203.0)):
    print(f"    {name:42s} {ppb*1e-9*F_2M:6.1f} Hz at 145.9 MHz, {ppb*1e-9*F_70:6.1f} Hz at 435.6 MHz")
print("  Settled rate over a 900 s pass at 435.6 MHz: "
      f"<= {0.02e-9*F_70*900:.1f} Hz; over a 10 s word: <= {0.02e-9*F_70*10:.3f} Hz")

# ---------------------------------------------------------------------------
section("3. One station hearing itself through a transponder: how its own reference error appears")
eps = 0.5e-6
print("  Inverting transponder, f_down = K - f_up; station error eps on both TX and RX:")
print("    audio offset = -(eps) * (f_up + f_down)")
print(f"    eps = 0.5 ppm, 145.9 + 435.6 MHz: {eps*(F_2M+F_70):.1f} Hz")
print("  Non-inverting transponder, f_down = f_up + K':")
print("    audio offset = eps * (f_up - f_down)")
print(f"    eps = 0.5 ppm, |145.9 - 435.6| MHz: {eps*abs(F_2M-F_70):.1f} Hz")
print("  Two different stations (A transmits, B receives), independent errors eps_A, eps_B:")
print(f"    worst case |eps_A|*f_up + |eps_B|*f_down at 0.5 ppm each: {eps*F_2M+eps*F_70:.1f} Hz (V/U or U/V)")

# ---------------------------------------------------------------------------
section("4. IC-7100 local-oscillator arithmetic from the service manual")
REF = 41.344e6
clk1 = REF * 9
print(f"  Reference 41.344 MHz x3 = {REF*3/1e6:.3f} MHz (2nd LO); x9 = {clk1/1e6:.3f} MHz (1st LO DDS clock)")
print(f"  41.344 MHz / 4 = {REF/4/1e6:.3f} MHz (3rd LO DDS clock)")
res1 = clk1 / 2**32
print(f"  AD9951, 32-bit tuning word: step = clock/2^32 = {res1:.5f} Hz at the DDS output")
for name, mult in (("HF (x2)", 2), ("VHF 30-200 MHz (x4)", 4), ("UHF 400-470 MHz (x8)", 8)):
    print(f"    first-LO step after multiplication, {name:22s}: {res1*mult:.4f} Hz")
res3 = (REF / 4) / 2**28
print(f"  AD9837, 28-bit tuning word at 10.336 MHz: step = {res3:.5f} Hz (3rd LO)")
IF1 = 124.487e6
for f, mult in ((145.9e6, 4), (435.6e6, 8)):
    lo = f + IF1
    print(f"  Operating {f/1e6:.3f} MHz: 1st LO = {lo/1e6:.3f} MHz, DDS output = {lo/mult/1e6:.4f} MHz (x{mult})")
print(f"  IF chain check: 124.487 - 124.032 = {(124.487-124.032)*1e3:.0f} kHz; 455 - 419 = {455-419} kHz; 455 + 36 = {455+36} kHz")

# ---------------------------------------------------------------------------
section("5. Simplified Doppler rate and line-of-sight rate at closest approach, overhead pass")
print("  Assumption: straight-line fly-by at circular speed, non-rotating Earth.")
print("  Doppler rate = (f/c) * v^2 / h ; line-of-sight angular rate = v / h")
print(f"  {'h km':>6s} {'v km/s':>7s} {'LOS rad/s':>10s} {'145.9 MHz Hz/s':>15s} {'435.6 MHz Hz/s':>15s}")
geo = {}
for h_km in (400, 800, 1500):
    h = h_km * 1e3
    v = math.sqrt(MU / (RE + h))
    w = v / h
    r2 = F_2M / C * v * v / h
    r7 = F_70 / C * v * v / h
    geo[h_km] = (v, w, r2, r7)
    print(f"  {h_km:6d} {v/1e3:7.3f} {w:10.5f} {r2:15.1f} {r7:15.1f}")
print("  Maximum one-way Doppler shift, same assumption at the horizon (v_radial <= v*Re/(Re+h)):")
for h_km in (400, 800, 1500):
    h = h_km * 1e3
    v = geo[h_km][0]
    vr = v * RE / (RE + h)
    print(f"    h = {h_km:4d} km: +/-{F_2M/C*vr/1e3:.2f} kHz at 145.9 MHz, +/-{F_70/C*vr/1e3:.2f} kHz at 435.6 MHz")

# ---------------------------------------------------------------------------
section("6. Frequency error from a timing error: delta_f = (Doppler rate) * delta_t")
rates = [("33 Hz/s (2 m, 800 km)", geo[800][2]), ("71 Hz/s (2 m, 400 km)", geo[400][2]),
         ("100 Hz/s (brief)", 100.0), ("213 Hz/s (70 cm, 400 km)", geo[400][3]),
         ("300 Hz/s (brief)", 300.0)]
dts = [0.001, 0.010, 0.030, 0.100, 0.300, 1.0]
print("  " + f"{'rate':28s}" + "".join(f"{dt*1e3:>9.0f}ms" for dt in dts))
for name, r in rates:
    print("  " + f"{name:28s}" + "".join(f"{r*dt:>9.2f}Hz" for dt in dts))

# ---------------------------------------------------------------------------
section("7. Stepped CI-V tuning: peak sawtooth error = rate * update interval")
ivals = [1.0, 0.5, 0.1, 0.05, 0.02]
print("  " + f"{'rate':28s}" + "".join(f"{iv*1e3:>9.0f}ms" for iv in ivals))
for name, r in rates:
    print("  " + f"{name:28s}" + "".join(f"{r*iv:>9.2f}Hz" for iv in ivals))
print("  Time for Doppler to cross a usable audio span if the radio is not retuned:")
for span in (500.0, 1000.0, 2000.0):
    print("    " + f"span {span:6.0f} Hz: " + ", ".join(f"{span/r:6.1f} s at {name.split(' (')[0]}" for name, r in rates))

# ---------------------------------------------------------------------------
section("8. Frequency error from a station position error: delta_f <= (f/c) * d * (LOS angular rate)")
lat = math.radians(45.0)
km_per_deg_lat = 2 * math.pi * RE / 360.0 / 1e3
def half_diag(lon_min, lat_min):
    dy = lat_min / 60.0 * km_per_deg_lat
    dx = lon_min / 60.0 * km_per_deg_lat * math.cos(lat)
    return 0.5 * math.hypot(dx, dy), dx, dy
for name, lon_min, lat_min in (("4-char square (2 deg x 1 deg)", 120.0, 60.0),
                               ("6-char subsquare (5' x 2.5')", 5.0, 2.5),
                               ("8-char extended (30\" x 15\")", 0.5, 0.25)):
    hd, dx, dy = half_diag(lon_min, lat_min)
    print(f"  {name:32s} at 45 deg latitude: {dx:8.3f} km x {dy:8.3f} km, centre-to-corner {hd:8.3f} km")
print()
dists = [("GPS 10 m", 10.0), ("100 m", 100.0),
         ("8-char corner", half_diag(0.5, 0.25)[0] * 1e3),
         ("6-char corner", half_diag(5.0, 2.5)[0] * 1e3),
         ("4-char corner", half_diag(120.0, 60.0)[0] * 1e3)]
print(f"  {'offset':16s} {'h km':>5s} {'145.9 MHz Hz':>13s} {'435.6 MHz Hz':>13s}  equivalent time shift s (d / ground speed)")
for dn, d in dists:
    for h_km in (400, 800, 1500):
        v, w, _, _ = geo[h_km]
        vg = v * RE / (RE + h_km * 1e3)
        print(f"  {dn:16s} {h_km:5d} {F_2M/C*d*w:13.2f} {F_70/C*d*w:13.2f}  {d/vg:8.4f}")
print("  (Upper bound at closest approach of an overhead pass, offset perpendicular to the line of sight;")
print("   the 4-char rows exceed the small-offset approximation and are shown only for scale.)")

# ---------------------------------------------------------------------------
section("9. Round-trip delay of the station's own signal through a LEO transponder, 2R/c")
print("  Transponder group delay not included.  ARRL Lab T-R turnaround for one IC-7100: 30 ms.")
for h_km in (400, 800, 1000, 1500):
    h = h_km * 1e3
    r_h = math.sqrt((RE + h) ** 2 - RE ** 2)
    print(f"  h = {h_km:5d} km: overhead {2*h/C*1e3:5.2f} ms; at the horizon (range {r_h/1e3:6.0f} km) {2*r_h/C*1e3:5.2f} ms")

# ---------------------------------------------------------------------------
section("10. Third harmonic of a 2 m uplink against 70 cm downlinks")
print(f"  3 x 145.800 = {3*145.8:.3f} MHz; 3 x 146.000 = {3*146.0:.3f} MHz")
for name, (u0, u1), (d0, d1) in (("RS-44", (145.935, 145.995), (435.610, 435.670)),
                                 ("FO-29", (145.900, 146.000), (435.800, 435.900))):
    print(f"  {name}: 3 x uplink = {3*u0:.3f}-{3*u1:.3f} MHz; downlink {d0:.3f}-{d1:.3f} MHz; "
          f"gap {3*u0-d1:.3f} MHz above the passband")
print("  Harmonic level if it sat at the ARRL-measured 67 dB worst-case suppression (144 MHz):")
for w in (50.0, 44.0, 1.4):
    p = 10 * math.log10(w * 1e3)
    print(f"    {w:5.1f} W = {p:+5.1f} dBm -> {p-67:+6.1f} dBm at the antenna connector; "
          f"after a further 30 dB / 60 dB isolation: {p-67-30:+6.1f} / {p-67-60:+6.1f} dBm")
print("  Fundamental through a diplexer with 60 dB port rejection (AA2TX figure):")
for w in (50.0, 1.4, 0.1):
    p = 10 * math.log10(w * 1e3)
    print(f"    {w:5.1f} W = {p:+5.1f} dBm -> {p-60:+6.1f} dBm at the 70 cm port")

# ---------------------------------------------------------------------------
section("11. CI-V frame time on the wire (8N1, 10 bits per byte)")
frames = (("set frequency 0x05 (FE FE 88 E0 05 + 5 BCD + FD)", 11),
          ("set unselected VFO 0x25 0x01 (one more byte)", 12),
          ("OK reply (FE FE E0 88 FB FD)", 6),
          ("select VFO 0x07 0x00/0x01", 7))
for baud in (4800, 9600, 19200):
    print(f"  {baud} baud:")
    for name, n in frames:
        print(f"    {name:52s} {n:2d} bytes = {n*10/baud*1e3:6.2f} ms")
    swap = (7 + 6) + (11 + 6) + (7 + 6)
    direct = 12 + 6
    print(f"    select-B + set + select-A with replies: {swap} bytes = {swap*10/baud*1e3:6.2f} ms (echo not counted)")
    print(f"    0x25 direct write with reply:           {direct} bytes = {direct*10/baud*1e3:6.2f} ms (echo not counted)")
print("  Hamlib IC-7100 defaults: timeout 700 ms, retry 3 -> worst-case blocking "
      f"{0.7*(3+1):.1f} s for one failing command")

# ---------------------------------------------------------------------------
section("12. Power below the minimum RF POWER setting")
print("  ARRL-measured minimum: 1.4 W (144 MHz), 0.9 W (432 MHz).  Constant-envelope tone below ALC:")
for base_name, base in (("1.4 W", 1.4), ("0.9 W", 0.9)):
    print("    " + base_name + ": " + ", ".join(f"-{db} dB -> {base*10**(-db/10)*1e3:8.3f} mW" for db in (6, 10, 20, 30, 40)))
print("  Fixed residuals relative to a signal reduced by audio drive alone (carrier >70 dB below 50 W PEP, ARRL):")
c_res = 10 * math.log10(50e3) - 70
for db in (0, 10, 20, 30, 40):
    sig = 10 * math.log10(1.4e3) - db
    print(f"    signal {sig:+6.1f} dBm vs residual carrier <= {c_res:+5.1f} dBm: at least {sig-c_res:5.1f} dB")
print("  (The 70 dB figure was measured at HF and rated power; the 144 MHz value was not found.)")

# ---------------------------------------------------------------------------
section("13. Audio-clock and computer-clock arithmetic")
for ppm in (20.0, 50.0, 500.0):
    print(f"  Sample-clock error {ppm:5.0f} ppm: {1500*ppm*1e-6:.4f} Hz at a 1500 Hz tone, {2800*ppm*1e-6:.4f} Hz at 2800 Hz")
print("  PCM2901 filter delay: ADC 17.4/fs, DAC 14.3/fs")
for fs in (48000.0, 44100.0):
    print(f"    fs = {fs:.0f} Hz: ADC {17.4/fs*1e3:.3f} ms, DAC {14.3/fs*1e3:.3f} ms")
print("  PipeWire quantum at 48 kHz: " + ", ".join(f"{q} = {q/48000*1e3:.2f} ms" for q in (32, 1024, 8192)))
print("  Free-running computer clock between synchronisations (no frequency discipline assumed):")
for ppm in (5.0, 20.0, 50.0):
    print("    " + f"{ppm:4.0f} ppm: " + ", ".join(f"{t_name} -> {ppm*1e-6*t:8.3f} s"
          for t_name, t in (("1024 s", 1024.0), ("2048 s", 2048.0), ("32768 s", 32768.0), ("604800 s", 604800.0))))

# ---------------------------------------------------------------------------
section("14. Receive system noise figure with feedline loss ahead of the radio")
print("  Loss L dB at ~290 K ahead of a receiver of noise figure NF: system NF = L + NF (dB).")
for nf_name, nf in (("preamp on, 144 MHz, 4 dB (ARRL)", 4.0), ("preamp on, 432 MHz, 5 dB (AB4OJ measured)", 5.0),
                    ("preamp off, 432 MHz, 15 dB (ARRL)", 15.0)):
    print("    " + f"{nf_name:44s}: " + ", ".join(f"L={l:.1f} dB -> {l+nf:4.1f} dB" for l in (0.5, 2.2, 4.0)))
print("  AA2TX test: 50 W in, about 30 W out of ~100 ft of coax at 436 MHz = "
      f"{10*math.log10(50/30):.2f} dB")
print("  Illustrative mast-head preamplifier (ASSUMED 1.0 dB NF, 20 dB gain; not from a source), Friis:")
def friis(nf1_db, g1_db, loss_db, nf2_db):
    f1 = 10 ** (nf1_db / 10); g1 = 10 ** (g1_db / 10)
    f2 = 10 ** ((loss_db + nf2_db) / 10)
    return 10 * math.log10(f1 + (f2 - 1) / g1)
for l in (2.2, 4.0):
    print(f"    feedline {l:.1f} dB, radio NF 5 dB: system NF = {friis(1.0, 20.0, l, 5.0):.2f} dB "
          f"(against {l+5.0:.1f} dB without)")

# ---------------------------------------------------------------------------
section("15. Heat while transmitting at minimum power (ARRL Lab currents at 13.8 V, band not stated)")
V = 13.8
for name, amps, rf in (("receive, no signal", 0.87, 0.0),
                       ("transmit, minimum RF output (1.6 W typical HF)", 4.7, 1.6),
                       ("transmit, 100 W RF output", 19.0, 100.0)):
    dc = V * amps
    print(f"  {name:48s}: DC input {dc:6.1f} W, RF {rf:6.1f} W, dissipated about {dc-rf:6.1f} W")
print(f"  Extra dissipation, minimum-power transmit against receive: about {V*4.7-1.6-V*0.87:.0f} W")

# ---------------------------------------------------------------------------
section("16. Uplink Doppler change left uncorrected during one transmission (no retune while keyed)")
for dur in (5.0, 13.0, 60.0):
    print("  " + f"{dur:5.0f} s word: " + ", ".join(f"{r*dur:8.0f} Hz at {name.split(' (')[0]}" for name, r in rates))
print("  (Peak rates at closest approach; away from it the rate is lower.)")

#!/usr/bin/env python3
"""Arithmetic for review-radio-frequency-time-traces.md (gap-closing pass, 12 December 2026).

Theoretical/derived calculation, standard library only.  Run with:

    python3 -I radio_frequency_time_trace_conversions.py > radio_frequency_time_trace_conversions.out.txt

Every number printed here is a conversion of a value quoted or read off a plot in a cited
source; nothing is measured by this script.  Conventions:

  ppb        = 1e9 * (frequency change) / (carrier or oscillator-referred frequency)
  ppb/s      = ppb / (window in seconds); a rate obtained from an excursion over a window is a
               SECANT, i.e. a lower bound on the peak rate inside that window.
  "plot"     = value read by eye from a published figure (stated reading uncertainty applies).
  "model"    = value produced by a source's fitted model or by an assumed shape, not observed.

Assumptions are stated next to each item.  The declared pairwise allowances under test are
(steady room / indoor HVAC / rapid thermal change), in ppb/s:
  cheap SSB crystal 2.7 / 13 / 27 ; +/-0.5 ppm TCXO transceiver 0.33 / 1.0 / 8.3 ;
  free-running crystal 3.3 / 13 / 67.
"""

import math

ALLOW = {
    "cheap SSB crystal": (2.7, 13.0, 27.0),
    "TCXO transceiver": (0.33, 1.0, 8.3),
    "free-running crystal": (3.3, 13.0, 67.0),
}


def ppb(df_hz, f_hz):
    """Fractional change in parts per billion."""
    return 1e9 * df_hz / f_hz


def rate(df_hz, f_hz, window_s):
    """Secant rate in ppb/s."""
    return ppb(df_hz, f_hz) / window_s


def hdr(title):
    print()
    print("=" * 100)
    print(title)
    print("=" * 100)


def line(label, df_hz, f_hz, window_s=None, note=""):
    p = ppb(df_hz, f_hz)
    if window_s is None:
        print(f"  {label:<58s} {df_hz:>10.3f} Hz @ {f_hz/1e6:>10.4f} MHz = {p:>10.2f} ppb"
              f" ({p/1000:.3f} ppm) {note}")
    else:
        r = p / window_s
        print(f"  {label:<58s} {df_hz:>10.3f} Hz @ {f_hz/1e6:>10.4f} MHz / {window_s:>8.1f} s"
              f" = {p:>9.2f} ppb, {df_hz/window_s:>8.4f} Hz/s, {r:>8.4f} ppb/s {note}")


# --------------------------------------------------------------------------------------------
hdr("S0. Declared allowances expressed in Hz/s at the carriers used in this review")
carriers = [
    ("27.185 MHz (CB ch 19)", 27.185e6),
    ("14.0971 MHz (20 m WSPR)", 14.0971e6),
    ("28.1261 MHz (10 m WSPR)", 28.1261e6),
    ("144.4905 MHz (2 m WSPR)", 144.4905e6),
    ("2400 MHz (QO-100 uplink)", 2400e6),
    ("9750 MHz (LNB LO)", 9750e6),
    ("10489.75 MHz (QO-100 NB)", 10489.75e6),
]
for cls, vals in ALLOW.items():
    print(f"  {cls}: {vals[0]} / {vals[1]} / {vals[2]} ppb/s")
    for name, f in carriers:
        hz = [v * 1e-9 * f for v in vals]
        print(f"      at {name:<26s}: {hz[0]:>9.4f} / {hz[1]:>9.4f} / {hz[2]:>9.4f} Hz/s")
print("  Check of the brief's examples: 1 ppb/s = "
      f"{1e-9*30e6:.3f} Hz/s at 30 MHz, {1e-9*27e6:.3f} Hz/s at 27 MHz, {1e-9*10.5e9:.1f} Hz/s at 10.5 GHz")

# --------------------------------------------------------------------------------------------
hdr("S1. DD1US ADALM-Pluto, unmodified, key-up at 2400 MHz (25 Mar 2019; one unit; values read "
    "off plot)")
# Figure 1 of the source: absolute transmit frequency (MHz) versus seconds after start of TX.
# Read by eye from the 752x514 px figure; reading uncertainty about +/-15 Hz per point.
F0 = 2400e6
trace = [  # (t_s, offset above 2400 MHz in Hz)
    (0, 3460), (10, 3190), (20, 3010), (30, 2890), (60, 2580), (90, 2310), (120, 2120),
    (150, 1950), (180, 1810), (210, 1680), (240, 1590), (270, 1490), (300, 1410),
    (330, 1350), (360, 1280), (390, 1230), (420, 1180),
]
# Figure 2 of the source: the author's own drift-rate curve (Hz/s), read by eye, +/-0.5 Hz/s.
author_rate = {10: -27.0, 20: -18.0, 30: -12.0, 60: -10.3, 90: -9.0, 120: -6.3, 150: -5.7,
               180: -4.7, 210: -4.3, 240: -3.0, 270: -3.3, 300: -2.7, 330: -2.0, 360: -2.3,
               390: -1.7, 420: -1.7}
print("  interval        df(Hz)   secant Hz/s   secant ppb/s   author's plotted Hz/s (ppb/s)")
for (t0, f0), (t1, f1) in zip(trace, trace[1:]):
    d = f1 - f0
    r_hz = d / (t1 - t0)
    ar = author_rate[t1]
    print(f"  {t0:>3d}-{t1:<3d} s   {d:>8.0f}   {r_hz:>10.2f}   {1e9*r_hz/F0:>10.3f}"
          f"      {ar:>6.1f} ({1e9*ar/F0:>7.3f})")
print("  cumulative excursion from key-up:")
f_at = dict(trace)
for t in (10, 30, 60, 120, 300, 420):
    d = f_at[t] - f_at[0]
    print(f"    0-{t:<3d} s: {d:>7.0f} Hz = {ppb(d, F0):>8.1f} ppb; secant {d/t:>7.2f} Hz/s"
          f" = {rate(d, F0, t):>7.3f} ppb/s")
r10 = (f_at[10] - f_at[0]) / 10.0
print(f"  ratio first-10-s rate : 60-s secant = {r10 / ((f_at[60]-f_at[0])/60.0):.2f};"
      f" : 420-s secant = {r10 / ((f_at[420]-f_at[0])/420.0):.2f}")
# crude single-exponential time constant of the rate tail (t >= 60 s), log-linear least squares
xs = [t for t in author_rate if t >= 60]
ys = [math.log(-author_rate[t]) for t in xs]
n = len(xs)
mx, my = sum(xs) / n, sum(ys) / n
slope = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sum((x - mx) ** 2 for x in xs)
print(f"  log-linear fit of |rate| for t>=60 s: time constant ~ {-1/slope:.0f} s"
      " (the first 30 s are faster than this single exponential)")
print("  author's text: >10 Hz/s in the first 30 s = "
      f">{1e9*10/F0:.2f} ppb/s; 'still 5 Hz/s after 3 minutes' = {1e9*5/F0:.2f} ppb/s")
print("  forum summary by the same author (23 Jun 2020): 25 Hz/s right after TX = "
      f"{1e9*25/F0:.2f} ppb/s; 10 Hz/s after one minute = {1e9*10/F0:.2f} ppb/s")
print("  Analog Devices wiki, Pluto after 20 min warm-up: ~100 Hz in 60 min at 502.001 MHz = "
      f"{ppb(100, 502.001e6):.0f} ppb, {rate(100, 502.001e6, 3600):.4f} ppb/s")

# --------------------------------------------------------------------------------------------
hdr("S2. Ku-band PLL LNBs: 25 MHz x 390 or 27 MHz x 361.111 = 9750 MHz local oscillator")
print(f"  multiplication check: 9750/25 = {9750/25:.3f}; 9750/27 = {9750/27:.4f}")
LO = 9750e6
print(" ZS6BTE, Octagon OTLSO (27 MHz crystal), indoors, Jan 2016, one unit:")
line("settled, after 40-45 min: 1 Hz per 5 min at 27 MHz", 1, 27e6, 300)
line("same, as stated at RF: 360 Hz per 5 min at 9750 MHz", 360, LO, 300)
line("final offset: LO 36 kHz low", -36000, LO)
print(" DB8TF (AMSAT-DL forum, 8 Dec 2018), unmodified LNB, 25 h record:")
line("excursion +/-10 kHz, taken at the 9750 MHz LO (one side)", 10000, LO)
line("peak-to-peak 20 kHz if traversed once in 12.5 h (lower bound)", 20000, LO, 12.5 * 3600)
line("software-corrected residual: <20 Hz over 25 h", 20, LO, 25 * 3600)
print(" Passmore (engrXiv preprint, Oct 2026), outdoor Ku universal LNB on a 4.5 m dish:")
line("clear day: offset -62 kHz -> -34 kHz (LNB term dominates)", 28000, LO)
for hours in (7.0, 8.0, 9.0):
    line(f"  same excursion as a secant over an assumed {hours:.0f} h", 28000, LO, hours * 3600,
         "[window assumed: 'early morning' to 14:30]")
g_hz_per_C = 1340.0
print(f"  fitted gain g = 1.34 kHz/degC -> {1e6*g_hz_per_C/LO:.4f} ppm/degC at the LO"
      " (source states -0.14; range -0.13 to -0.15)")
print(f"  apparent air-only coefficient 2.66 kHz/degC -> {1e6*2660/LO:.3f} ppm/degC")
kappa, tau = 0.021, 15 * 60.0
for dS in (800.0, 783.0 - 209.0, 200.0):
    dT = kappa * dS
    r_C_per_s = dT / tau
    r_hz = r_C_per_s * g_hz_per_C
    print(f"  [model] insolation step {dS:>5.0f} W/m2: node rises {dT:>5.2f} degC, initial "
          f"{60*r_C_per_s:.3f} degC/min -> {r_hz:>6.2f} Hz/s at 9.75 GHz = {1e9*r_hz/LO:.3f} ppb/s")
print(f"  residual RMS about the thermal-node fit 1.77 kHz = {ppb(1770, LO):.0f} ppb;"
      f" day-to-day constant-model RMS 7.57 kHz = {ppb(7570, LO):.0f} ppb")
print(f"  short-term scatter: running MAD 515 Hz about a 13-point median = {ppb(515, LO):.0f} ppb"
      " (includes the receiver reference and measurement noise)")
print(" Haystack VSRT memo 078 (Rogers, 18 Jan 2017), Star Com SR-3602 universal LNBF, contrasted"
      " in the memo with phase-locked types:")
line("LO spectral width about 100 Hz over 30 s (LO assumed 9.75 GHz)", 100, LO, 30,
     "[LO assumed: universal low band; memo gives a 10.8498 GHz test signal]")
line("temperature share 'about 50 %': 50 Hz over 30 s", 50, LO, 30)
print(" SARA list (31 Jul - 2 Aug 2026), Inverto model 5928 PLL LNB (25 MHz), GSAT-30 beacon near"
      " 11449.5 MHz:")
line("apparent beacon drift before correction, per second", 0.2960, LO, 1.0,
     "[attributed to the LO by the author]")
line("after comb-line correction, per second", 0.00041, LO, 1.0)
for v in (2.0, 5.0):
    line(f"author's 'a few Hz per second' read as {v:.0f} Hz/s", v, LO, 1.0, "[unquantified claim]")
print(" N1BUG (Aug 2022), Bullseye TCXO LNB + non-TCXO RTL-SDR, outdoors, 10368 MHz, IF 618 MHz:")
for df, w in ((2000, 240), (2000, 180), (3000, 240), (3000, 180)):
    line(f"{df} Hz in {w} s if in the LNB LO (9750 MHz)", df, LO, w)
for df, w in ((2000, 240), (3000, 180)):
    line(f"{df} Hz in {w} s if in the RTL-SDR (618 MHz IF)", df, 618e6, w)
line("after GPSDO lock of LNB: <20 Hz in 2 h at 10368 MHz", 20, 10368e6, 7200)
print(" YO9HZN (AMSAT-DL forum, Jan 2019), Octagon OTLSO fed from a TCXO in the shack:")
line("TXC TCXO: +/-5 kHz at 10706 MHz with room temperature", 5000, LO)
line("Connor-Winfield D75F: beacon within +/-3 kHz, chirping", 3000, LO)
line("D75F after shielding: about 500 Hz in 4 h", 500, LO, 4 * 3600)
print(" DK7AC build note: stock LNB crystal + stock Pluto, drift after switch-on about 25 kHz:")
line("25 kHz if all in the LNB LO", 25000, LO)
line("after 0.2 ppm TCXOs in both: about 25 Hz", 25, LO)
print(" Thresholds quoted by QO-100 operators:")
line("G0MRF: 100 Hz in 20 min 'acceptable for SSB' (at LO)", 100, LO, 1200)
line("G0MRF: JT9 needs better than 3 Hz in 1 minute (at LO)", 3, LO, 60)
line("VARA spec quoted by DH2VA: <0.5 Hz/s (at 10489.75 MHz)", 0.5, 10489.75e6, 1.0)
line("VARA spec, same, referred to the 2400 MHz uplink", 0.5, 2400e6, 1.0)
print(" PA1EJO (Jan 2026), worst FT8 users on QO-100: 250 Hz in several minutes, '0.5 Hz/s':")
line("0.5 Hz/s referred to the 10489.54 MHz downlink", 0.5, 10489.54e6, 1.0)
line("0.5 Hz/s referred to a 2400 MHz uplink chain", 0.5, 2400e6, 1.0)
line("250 Hz excursion referred to the downlink", 250, 10489.54e6)
line("250 Hz excursion referred to a 2400 MHz uplink", 250, 2400e6)
print(f"  author's 'typical 2.5e-8 df/f of the worst oscillators' = {2.5e-8*1e9:.0f} ppb")
print(" DK8KW (AMSAT-DL forum thread 3251): TCXO RTL-SDR stick at the 739.75 MHz IF behind a"
      " referenced LNB:")
line("residual +/-20 Hz over 24 h if all in the RTL-SDR", 20, 739.75e6)
line("for scale: fully GPSDO-locked chain shows +/-26 Hz/24 h (Doppler)", 26, 10489.75e6)

# --------------------------------------------------------------------------------------------
hdr("S3. Transverters and microwave local oscillators")
print(" W6PQL: unmodified DEMI 902 and 1296 MHz transverters, 15 min of 30 s on / 30 s off CW:")
line("300 Hz by the end of the test, at 1296 MHz", 300, 1296e6, 900)
line("300 Hz by the end of the test, at 902 MHz", 300, 902e6, 900)
line("with LO oven at 70 degC: <30 Hz, at 1296 MHz", 30, 1296e6, 900)
print(" G8ACE (UK Microwave Group): 106.5 MHz crystal heated from 15 degC to a 60 degC oven:")
line("crystal moves 'some 800 Hz'", 800, 106.5e6)
print(f"   x96 -> {800*96/1000:.1f} kHz at 10224 MHz (source rounds to 'some 75 kHz')")
line("new low-cost crystal: jitter up to 300 Hz p-p at 24 GHz", 300, 24048e6)
line("test set-up floor: 10-15 Hz p-p at 24 GHz (15 Hz)", 15, 24048e6)
print(" N6GN (2 m WSPR group, Oct 2012):")
line("2 m stations with TCXO: up to 50 Hz day/night", 50, 144.4905e6)
line("  same as a 12 h secant", 50, 144.4905e6, 12 * 3600)
line("WSPR usable only below 3-4 Hz in two minutes (4 Hz)", 4, 144.4905e6, 110.6)
print(f"   for scale: 1 Hz at 144.4905 MHz = {ppb(1, 144.4905e6):.2f} ppb")

# --------------------------------------------------------------------------------------------
hdr("S4. Transceivers and small digital rigs")
print(" AB4OJ IC-9700 report, Table 21 (7 Jun 2019): RX error at 1241.1 MHz while keying 75 W on "
      "432.1 MHz; GPS-referenced counter, 0.1 Hz resolution; one unit (already on file; re-read)")
t21 = [(0, 2), (15, 20), (30, 30), (45, 30), (60, 9), (75, 8), (90, 2), (105, -3), (120, 1)]
for (t0, a), (t1, b) in zip(t21, t21[1:]):
    line(f"{t0:>3d}-{t1:<3d} s", b - a, 1241.1e6, t1 - t0)
line("peak excursion +28 Hz (0 -> 30/45 s)", 28, 1241.1e6)
line("first run: step at fan start -0.6 -> +1.7 Hz", 2.3, 1241.1e6)
line("first run: +3 -> -5 Hz with the fan running", -8, 1241.1e6)
line("Table 22: unsynchronised offset +12.0 Hz at 144.1 MHz", 12.0, 144.1e6)
line("Table 22: after SYNC, +0.15 Hz in 30 min at 144.1 MHz", 0.15, 144.1e6, 1800)
print(" G0MJI IC-7300 (WSPR drift field; integer Hz; taken as Hz over the 110.6 s transmission)")
for f, d, lab in ((14.0971e6, -1, "20 m"), (28.1261e6, -1, "10 m"), (50.2945e6, -1, "6 m"),
                  (70.0925e6, -2, "4 m")):
    line(f"first transmission, {lab}: {d} Hz", d, f, 110.6)
print("   (the field is quantised to 1 Hz, so the 6 m and 4 m rows bound the fractional drift"
      " best; if the unit were Hz/min the rates would be x1.84)")
print(" ON7EQ IC-746PRO/IC-7400 (32 MHz master, Kuhne QH-4 heater at 40 degC), 144 MHz JT65B,"
      " GPSDO-referenced counter:")
line("during a 1 min TX period: <2-3 Hz (3 Hz)", 3, 144.1e6, 60)
line("at the end of each 1 min RX period: about 10 Hz", 10, 144.1e6, 60)
line("coax-loading shift when no sync applied: 400-500 Hz (450)", 450, 144.1e6)
print(" WB6CXC QDX (25 MHz TCXO), own time-interval counter with 10 MHz reference:")
line("WSPR, 20 m: about 0.5 Hz per transmission", 0.5, 14.0971e6, 110.6)
line("FST4W-1800, 30 m: about 1.25 Hz per transmission", 1.25, 10.1402e6, 1800)
print(f"   source's own conversion '+/-0.05 ppm': {ppb(1.25, 10.1402e6)/1000:.3f} ppm p-p")
print(f"   temperature chamber +/-0.07 ppm (10-50 degC) = +/-{0.07e-6*14.0971e6:.2f} Hz at 14.097 MHz;"
      f" the same slide says 'on 20 meters this is +/-3.125 Hz', which would be"
      f" +/-{1e6*3.125/14.0971e6:.3f} ppm (source-internal inconsistency; its +/-0.5 ppm ="
      f" +/-7 Hz line for the IC-7300 is consistent: {0.5e-6*14.0971e6:.2f} Hz)")
line("1 degC cycling: roughly 0.05 Hz (taken at 25 MHz)", 0.05, 25e6)
line("power-cycle retrace: about 0.225 Hz (taken at 25 MHz)", 0.225, 25e6)
print(" WB6CXC plots (read by eye, coarse; time axes read as DD:HH:MM:SS, i.e. 2 min per"
      " division on the Fox plot and 4 h per division on the QDX plot; the QDX plot's frequency"
      " axis is unlabelled and is taken as Hz at the 25 MHz TCXO, which reproduces the stated"
      " +/-0.07 ppm):")
line("Fox TCXO, slow ramp: abrupt steps about 0.5 Hz at 10 MHz", 0.5, 10e6)
line("Fox TCXO: largest abrupt steps about 1.4 Hz at 10 MHz", 1.4, 10e6)
line("Fox TCXO: ramp between steps about -1.4 Hz in 96 s", -1.4, 10e6, 96)
line("QDX TCXO: about 4.3 Hz p-p over 6-60 degC (at 25 MHz)", 4.3, 25e6)
line("QDX TCXO: about 3.6 Hz p-p inside 10-50 degC (at 25 MHz)", 3.6, 25e6,
     note="-> +/-0.072 ppm")
line("QDX TCXO: hysteresis loop opening up to about 1.5 Hz", 1.5, 25e6)
line("QDX TCXO: about 2.9 Hz in about 1 h during cycling", 2.9, 25e6, 3600)
line("QDX TCXO: spike of about 2 Hz within about 10 min", 2.0, 25e6, 600)
print(" QRP Labs AN001 [manufacturer]: Ultimate3S (27 MHz crystal, Si5351A) with no remedial action:")
line("'may be 4 Hz on 10 m' during one WSPR transmission", 4, 28.1261e6, 110.6)
line("'about 1/4 Hz on 160 m'", 0.25, 1.8381e6, 110.6)
line("'27 MHz reference drifts by 2 Hz' example", 2, 27e6, 110.6)
print(" QRP Labs OCXO/Si5351A synth page (30 m, Argo 0.01 Hz resolution); supply-voltage"
      " pulling in an ovenised unit, NOT crystal self-heating:")
line("thin supply wire: 0.4 Hz initial drift, 2 min on/off", 0.4, 10.14e6, 120)
line("thick wires: 0.05 Hz in 2 minutes", 0.05, 10.14e6, 120)
line("OCXO: 'less than 0.01 Hz in the 2 minutes'", 0.01, 10.14e6, 120)
print(" G3ZIL et al. (TAPR DCC 2022):")
line("KiwiSDR, GPS-aided: 1 s frequency error s.d. 0.046 Hz", 0.046, 10e6)
line("QDX receive: 1 s frequency error s.d. 0.008 Hz", 0.008, 10e6)
line("QDX receive shift after 2 x FST4W-300 TX: 0.75 Hz (on file)", 0.75, 14.0971e6)

# --------------------------------------------------------------------------------------------
hdr("S5. Manufacturer specifications with a time clause, as bounding average rates")
print("  (a +/-X ppm window covered once in the stated time; 'full' = from -X to +X)")
specs = [
    ("Icom IC-706MKIIG / IC-7400: +/-7 ppm, 1-60 min", 7.0, 59 * 60),
    ("Yaesu FT-817 / FT-857D (no TCXO): +/-4 ppm in first 60 min", 4.0, 3600),
    ("Xiegu X6100: +/-1.5 ppm within 10-30 min (20 min span)", 1.5, 20 * 60),
    ("Xiegu G90: +/-1 ppm after 60 min warm-up (60 min span)", 1.0, 3600),
    ("Elecraft KX2: +/-1 ppm after 5 min warm-up (first 5 min)", 1.0, 300),
    ("Icom IC-7100 / IC-9100: +/-0.5 ppm after 5 min (first 5 min)", 0.5, 300),
    ("Yaesu FT-991A / FTDX10: +/-0.5 ppm after 1 min (first 1 min)", 0.5, 60),
]
for lab, x_ppm, w in specs:
    print(f"  {lab:<62s} one-sided {1000*x_ppm/w:>7.3f} ppb/s; full {2000*x_ppm/w:>7.3f} ppb/s")
print(f"  '+/-1 ppm/hour' clause (IC-706MKIIG, IC-7400, FT-817, FT-857D, FT-450D, X6100): "
      f"{1000/3600:.3f} ppb/s = {1e-6*27.185e6/3600:.5f} Hz/s at 27.185 MHz")
print(f"  +/-0.5 ppm at 14.2 MHz = +/-{0.5e-6*14.2e6:.1f} Hz; at 27.185 MHz = +/-{0.5e-6*27.185e6:.1f} Hz;"
      f" at 144.1 MHz = +/-{0.5e-6*144.1e6:.0f} Hz; at 1260.1 MHz = +/-{0.5e-6*1260.1e6:.0f} Hz")
print("  QST Oct 2002 (N0AX) Table 1 'warm-up drift (1st hour)' as printed, carrier unstated:")
for rig, hz in (("IC-781", 1), ("TS-2000", 4), ("FT-1000", 2), ("FT-1000MP Mark V", 1)):
    print(f"    {rig:<18s} +/-{hz} Hz; if at 10 MHz: {ppb(hz, 10e6):.0f} ppb, "
          f"{rate(hz, 10e6, 3600):.4f} ppb/s over the hour; if at 28 MHz: {ppb(hz, 28e6):.0f} ppb")

# --------------------------------------------------------------------------------------------
hdr("S6. CB SSB radios (all anecdotal or instrument-unspecified)")
FCB = 27.185e6
print(" 'C2' (WorldwideDX, 7 Jul 2011), two Galaxy units, one year, passenger vehicle:")
line("50 Hz over a 20 degF range in 24 h (27.205 MHz)", 50, 27.205e6)
print(f"   20 degF = {20*5/9:.2f} degC -> {ppb(50, 27.205e6)/1000/(20*5/9):.3f} ppm/degC"
      f" (Bearcat 980 steepest soaked slope on file: 0.676 ppm/degC)")
line("  as a 12 h secant", 50, 27.205e6, 12 * 3600)
line("extrapolated by the poster: 360 Hz over 144 degF", 360, 27.205e6)
line("worst out-of-box offset seen: 1700 Hz", 1700, 27.205e6)
line("manufacturer 'frequency stability 0.001 %'", 0.001e-2 * 27.205e6, 27.205e6)
print(" 'Cabover Bob' (WorldwideDX, 21 Aug 2021), RCI-6300F150, radio's own 100 Hz display:")
for w in (15 * 60, 20 * 60):
    line(f"27.1653 -> 27.1647 MHz in {w//60} min", -600, 27.165e6, w)
print("   (display resolution 100 Hz: the change is 600 +/-100 Hz; the display's own timebase"
      " also warms)")
for tau_min in (5.0, 7.5):
    r0 = 600.0 / (tau_min * 60)
    print(f"   [scenario] if exponential with tau = {tau_min} min: initial rate {r0:.2f} Hz/s"
          f" = {1e9*r0/27.165e6:.1f} ppb/s")
print(f"   on the Bearcat 980 slope (-0.676 ppm/degC) -22.1 ppm would need +{22.09/0.676:.0f} degC"
      " of oscillator warming")
print(" 'Hollowpoint445' (Copper Talk, Aug-Oct 2006): cold-to-warm drift, many radios, by ear/"
      "HF-rig comparison:")
for df in (30, 300, 400, 1000):
    line(f"{df} Hz cold to warm", df, FCB)
for df in (300, 400):
    for w_min in (15, 30):
        line(f"  {df} Hz if spread over an assumed {w_min} min", df, FCB, w_min * 60,
             "[window assumed]")
print(" 'Racer_x' (Copper Talk, Feb 2005), more than 50 SSB radios compared on the air against"
      " a warmed Kenwood TS-450 zero-beat to WWV; cold to warm:")
for lab, df in (("Stalker XX, least of all", 50), ("Uniden boards, typically <=", 150),
                ("most radios, at least", 100), ("some radios, more than", 300)):
    line(f"{lab} {df} Hz", df, FCB)
print(" 'Icepick' (same thread), Cobra 2000 GTL with unlocked clarifier, radio's own counter:")
line("27.3725 -> 27.3750 as literally written", 2500, 27.3725e6)
line("as read by the replying poster ('250 Hz')", 250, 27.3725e6)
print(" 'Patzerozero' (Copper Talk, Oct 2006), Grant XL with 20 kHz slide, in a vehicle:")
line("extreme cabin swings 'show 100 Hz on the counter'", 100, FCB)

# --------------------------------------------------------------------------------------------
hdr("S6b. ARRL Frequency Measuring Test: static accuracy of ordinary stations (not drift)")
line("KX3 + Spectrum Lab, 'within 1 Hz or less', 80 m", 1, 3598726.31)
line("same, 40 m", 1, 7064327.23)
print(f"  April 2020 FMT: 98 of 140 entrants better than 1 ppm on average = {100*98/140:.0f} %;"
      f" 1 ppm = {1e-6*7.064e6:.2f} Hz at 7.064 MHz, {1e-6*3.599e6:.2f} Hz at 3.599 MHz")
print(f"  best ten averages 0.0049-0.0092 ppm = {0.0049e-6*7.064e6*1000:.0f}-{0.0092e-6*7.064e6*1000:.0f} mHz at 7.064 MHz")

# --------------------------------------------------------------------------------------------
hdr("S7. Si4732 receivers (ATS-Mini, ATS-20+): static and step errors, no time trace")
line("G8PTN: synthesis error about +/-200 Hz (taken at 28 MHz)", 200, 28e6)
line("AmateurAudioDude: needed offset -220 -> +120 Hz at 25.1 MHz", 340, 25.1e6,
     note="[step on retune]")
line("AmateurAudioDude: largest calibration -400 Hz at 25 MHz", -400, 25e6)
line("JH4VAJ ATS-20+: 10000.00 kHz received at 9999.77 kHz", -230, 10e6)
line("firmware calibration range +/-2000 Hz at 30 MHz", 2000, 30e6)
line("N9EWO ATS-25: BFO setting moves 25-50 Hz with bandwidth (50)", 50, 7.15e6)

# --------------------------------------------------------------------------------------------
hdr("S8. Decoder and mode tolerances quoted in the sources, as rates")
tol = [
    ("K1JT: FT8 ~3 Hz over a 12.6 s transmission", 3.0, 12.6),
    ("G4WJS: FT8 'less than 12.5 Hz/minute'", 12.5, 60.0),
    ("QRP Labs AN001: WSPR decoder 4 Hz per 110.6 s", 4.0, 110.6),
]
for lab, df, w in tol:
    print(f"  {lab}: {df/w:.4f} Hz/s")
    for name, f in (("14.074 MHz", 14.074e6), ("27.185 MHz", 27.185e6), ("28.074 MHz", 28.074e6),
                    ("144.174 MHz", 144.174e6)):
        print(f"      at {name:<12s} = {rate(df, f, w):>8.3f} ppb/s")
print("  Declared cheap-SSB 'rapid' allowance 27 ppb/s at 27.185 MHz over one 12.6 s FT8 frame: "
      f"{27e-9*27.185e6*12.6:.2f} Hz (K1JT's modest-loss limit is ~3 Hz)")

# --------------------------------------------------------------------------------------------
hdr("S9. Largest single-unit rates of this pass against the declared pairwise allowances")
print("  Each row: single-unit rate, then rate/allowance for (steady room, indoor HVAC, rapid")
print("  thermal); '2x' repeats the ratios for two units of the class moving in opposite directions.")
rows = [
    ("free-running crystal", "Pluto key-up, first 10 s, 2400 MHz (plot)", abs(r10) * 1e9 / F0),
    ("free-running crystal", "Pluto key-up, 30-60 s (plot)", 1e9 * (310 / 30.0) / F0),
    ("free-running crystal", "Pluto key-up, 180-420 s mean (plot)",
     1e9 * ((f_at[180] - f_at[420]) / 240.0) / F0),
    ("free-running crystal", "N1BUG 3 kHz/3 min if RTL-SDR crystal (ambiguous)",
     rate(3000, 618e6, 180)),
    ("free-running crystal", "outdoor LNB, 800 W/m2 sun step (model)",
     1e9 * (kappa * 800 / tau) * g_hz_per_C / LO),
    ("free-running crystal", "U3S Si5351 27 MHz crystal, WSPR TX (maker, 'may be')",
     rate(4, 28.1261e6, 110.6)),
    ("free-running crystal", "IC-746PRO 32 MHz crystal + clip-on heater, RX minute",
     rate(10, 144.1e6, 60)),
    ("free-running crystal", "DEMI transverter, 15 min duty cycle, 902 MHz", rate(300, 902e6, 900)),
    ("free-running crystal", "LNB settled indoors (ZS6BTE)", rate(1, 27e6, 300)),
    ("cheap SSB crystal", "RCI-6300F own display, 600 Hz/15 min (anecdote)",
     rate(600, 27.165e6, 900)),
    ("cheap SSB crystal", "400 Hz cold-to-warm over an assumed 15 min", rate(400, FCB, 900)),
    ("cheap SSB crystal", "300 Hz cold-to-warm over an assumed 30 min", rate(300, FCB, 1800)),
    ("cheap SSB crystal", "50 Hz per day in a vehicle (12 h secant)", rate(50, 27.205e6, 43200)),
    ("TCXO transceiver", "IC-9700 (VCXO ref., +/-0.5 ppm spec) fan change, 15 s",
     rate(21, 1241.1e6, 15)),
    ("TCXO transceiver", "Fox TCXO ramp between steps (bench ramp, plot)", rate(1.4, 10e6, 96)),
    ("TCXO transceiver", "QDX TCXO during one WSPR TX", rate(0.5, 14.0971e6, 110.6)),
    ("TCXO transceiver", "IC-7300 first WSPR TX, 4 m (integer field)", rate(2, 70.0925e6, 110.6)),
    ("TCXO transceiver", "QDX FST4W-1800, 30 min", rate(1.25, 10.1402e6, 1800)),
]
for cls, lab, r in rows:
    a = ALLOW[cls]
    one = " / ".join(f"{r/x:6.3f}" for x in a)
    two = " / ".join(f"{2*r/x:6.3f}" for x in a)
    print(f"  {cls:<21s} {lab:<50s} {r:>8.3f} ppb/s | {one} | 2x: {two}")
print()
print("  Steps (not slew): Fox TCXO 50-140 ppb (plot); IC-9700 fan-start 1.9 ppb; Si4732 retune"
      f" step {ppb(340, 25.1e6)/1000:.1f} ppm.  A 100 ppb step equals the TCXO 'rapid' allowance"
      f" of 8.3 ppb/s sustained for {100/8.3:.0f} s; a 13.5 ppm step equals the cheap-SSB 'rapid'"
      f" allowance of 27 ppb/s sustained for {13546/27:.0f} s.")

# --------------------------------------------------------------------------------------------
hdr("S10. Cross-checks against earlier findings on file, and assumed-scenario arithmetic")
print(" Cross-checks (inputs are earlier findings or sources cited in this pass):")
r0 = 0.75 / 230.0
print(f"  QDX TCXO receive shift 0.75 Hz with a 230 s time constant (on file): initial rate of an"
      f" exponential = {r0:.5f} Hz/s = {1e9*r0/14.0971e6:.3f} ppb/s at 14.0971 MHz"
      f" (WB6CXC WSPR-slot secant: {rate(0.5, 14.0971e6, 110.6):.3f} ppb/s)")
print(f"  QDX rev 1 on file 3.0 ppb/s versus TCXO QDX {rate(0.5, 14.0971e6, 110.6):.2f} ppb/s:"
      f" ratio {3.0/rate(0.5, 14.0971e6, 110.6):.1f}")
for df in (300, 400):
    print(f"  CB {df} Hz cold-to-warm = {ppb(df, FCB)/1000:.1f} ppm; on the Bearcat 980 steepest slope"
          f" (0.676 ppm/degC, on file) this is a {ppb(df, FCB)/1000/0.676:.0f} degC oscillator rise;"
          f" on the Galaxy field slope (0.165 ppm/degC) {ppb(df, FCB)/1000/0.165:.0f} degC")
print(f"  tempco spread across CB units: 0.676 / 0.165 = {0.676/0.165:.1f}")
print(f"  Pluto first-10-s rate {abs(r10)*1e9/F0:.2f} ppb/s versus RTL-SDR cold start on file"
      f" (>=13.3 ppb/s): ratio {abs(r10)*1e9/F0/13.3:.2f}")
print(f"  IC-9700 15 s fan transition {rate(21, 1241.1e6, 15):.2f} ppb/s versus IC-705 key-down on"
      f" file (1.57 ppb/s over 30 s): ratio {rate(21, 1241.1e6, 15)/1.57:.2f}")
print()
print(" Assumed scenarios [not measurements]: a triangular room-temperature cycle of 1 degC"
      " peak-to-peak reaching the oscillator unattenuated, half-period 5 or 10 min:")
for cls, k_ppm, idx in (("TCXO (QDX: 2 ppb per 1 degC cycle, WB6CXC)", 0.002, "TCXO transceiver"),
                        ("free-running LNB crystal (0.14 ppm/degC, Passmore)", 0.14,
                         "free-running crystal"),
                        ("CB SSB crystal, Galaxy field slope (0.165 ppm/degC)", 0.165,
                         "cheap SSB crystal"),
                        ("CB SSB crystal, Bearcat steepest slope (0.676 ppm/degC)", 0.676,
                         "cheap SSB crystal")):
    for half in (300.0, 600.0):
        r = 1000.0 * k_ppm * 1.0 / half
        print(f"  {cls:<58s} half-period {half:>4.0f} s: {r:>7.4f} ppb/s"
              f" = {r/ALLOW[idx][1]:.4f} of the {idx} indoor-HVAC allowance {ALLOW[idx][1]}")
print("  (Enclosure thermal lag reduces the swing at the crystal, so these are upper values for"
      " the stated air swing; a larger or faster air swing scales them linearly.)")
print()
print(" Rate needed to reach each 'rapid thermal change' allowance at a given tempco:")
for cls, k_ppm, idx in (("free-running LNB crystal 0.14 ppm/degC", 0.14, "free-running crystal"),
                        ("CB crystal 0.676 ppm/degC", 0.676, "cheap SSB crystal"),
                        ("CB crystal 0.165 ppm/degC", 0.165, "cheap SSB crystal")):
    a = ALLOW[idx][2]
    print(f"  {cls:<40s}: {a} ppb/s needs {a/(1000*k_ppm):.3f} degC/s = {60*a/(1000*k_ppm):.1f} degC/min"
          " at the crystal")

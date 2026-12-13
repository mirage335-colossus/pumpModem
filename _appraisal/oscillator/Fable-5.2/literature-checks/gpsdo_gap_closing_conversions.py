#!/usr/bin/env python3
"""Conversions and sample statistics for the gap-closing GPSDO review
(TCXO / VCTCXO / XO class units, pairs, thermal disturbance).

Companion to
  _ref/oscillator/Fable-5.2/reviews/review-gpsdo-tcxo-xo-pairs-and-thermal.md

Standard library only.  Run with:   python3 -I gpsdo_gap_closing_conversions.py
Optional re-analysis of the two public raw phase records (not stored in the
repository; see the review for URLs, byte ranges and SHA-256 values):

  --tim PATH                 TimeLab .tim phase record (EEVblog LBE-1420 vs Mini)
  --pfa LABEL=PATH [...]     TinyPFA phase logs (N8UR 2023 GPSDO test), rows
                             '<phase_s> <tag> <mjd>' at 0.1 s

Without those options the script prints the values recorded from the run of
2026-12-12 (section 2); with them it recomputes and prints both.

Conventions
  y       fractional frequency (dimensionless); 1 ppb = 1e-9
  ADEV    Allan deviation.  It is neither a peak excursion nor a slew rate.
  RMS secant rate at resolution tau = sqrt(2) * ADEV(tau) / tau.  This is the
          RMS change between adjacent tau-averages divided by tau.  Labelled RMS.
  max rate at resolution tau = max |x(t+2tau) - 2 x(t+tau) + x(t)| / tau^2
          over the record (largest change between adjacent tau-averages / tau).
  [derived] every number printed here is derived arithmetic from a cited reading;
          readings taken off plots are marked "plot" in the review.
"""
import hashlib
import math
import sys
from array import array

ENVELOPE = 1e-10          # declared pairwise frequency-offset envelope (+-0.1 ppb)
DECLARED_RATES = {        # declared pairwise rate allowances, ppb/s
    "XO":   {"steady": 0.0067, "hvac": 0.1,  "rapid": 0.4},
    "TCXO": {"steady": 0.0033, "hvac": 0.05, "rapid": 0.2},
    "OCXO": {"steady": 0.0017, "hvac": 0.01, "rapid": 0.05},
}
SQRT2 = math.sqrt(2.0)


def hdr(title):
    print()
    print("=" * 78)
    print(title)
    print("=" * 78)


def rms_rate_ppb_s(adev, tau):
    """RMS secant rate sqrt(2)*ADEV/tau in ppb/s."""
    return SQRT2 * adev / tau * 1e9


# --------------------------------------------------------------------------
# 1. Conversions of cited readings
# --------------------------------------------------------------------------

def sec_reeve():
    hdr("1.1 Reeve 2023, Table 3: counter readings at 10 MHz -> fractional")
    f0 = 10e6
    rows = [
        # label, mean offset from 10 MHz in Hz, sigma uHz, Fmax-10MHz Hz, Fmin-10MHz Hz, ADEV uHz
        ("BG7TBL-D-001 (OCXO)",            -3e-5,  293,  1.4e-3,  -1.19e-3,  218.7),
        ("SatTime-002 (OCXO, defective)",  -3e-5, 2808, 12.1e-3, -12.40e-3, 2714.7),
        ("SatTime-002 after OCXO swap",    -3e-5,  944,  8.8e-3,  -5.86e-3,   91.6),
        ("TM4313-003 (OCXO)",              -2e-5, 2067, 28.8e-3, -22.13e-3,  249.5),
        ("TM4313-004 (OCXO)",              -2e-5, 1867, 25.6e-3, -18.52e-3,  236.9),
        ("Bodnar Mini MPGPSRC-005 (TCXO)", -1e-4,  636,  6.2e-3,  -2.64e-3,  522.2),
        ("PLL-GNSSDO-006 (OCXO)",           0.0,   833,  4.7e-3,  -5.00e-3,  168.6),
    ]
    print("%-32s %10s %10s %10s %10s %10s %10s" % (
        "unit", "mean", "sigma", "peak+", "peak-", "p-p", "ADEV(1s)"))
    for lab, mean, sig, hi, lo, adev in rows:
        print("%-32s %+10.2e %10.2e %+10.2e %+10.2e %10.2e %10.2e" % (
            lab, mean / f0, sig * 1e-6 / f0, hi / f0, lo / f0, (hi - lo) / f0, adev * 1e-6 / f0))
    print("The table's delta-F column is headed nHz; Fmax-Fmin gives mHz (e.g. Bodnar 8.84 mHz).")
    print("Bodnar Mini versus envelope: sigma/1e-10 = %.2f, peak+/1e-10 = %.1f, peak-/1e-10 = %.1f" % (
        636e-6 / f0 / ENVELOPE, 6.2e-3 / f0 / ENVELOPE, 2.64e-3 / f0 / ENVELOPE))


def sec_riley():
    hdr("1.2 Riley 2016, original two-output Bodnar GPS clock versus Rb")
    odev = [(1, 1.00e-10), (2, 1.22e-10), (4, 1.64e-10), (8, 2.12e-10), (16, 2.44e-10),
            (32, 2.36e-10), (64, 1.94e-10), (128, 1.47e-10), (256, 8.66e-11),
            (512, 4.47e-11), (1024, 2.54e-11)]
    print("tau_s   ODEV      RMS secant rate (ppb/s)   pair (x sqrt2) ODEV   pair/envelope")
    for tau, a in odev:
        print("%5d  %.2e   %.3e                %.2e            %.2f" % (
            tau, a, rms_rate_ppb_s(a, tau), a * SQRT2, a * SQRT2 / ENVELOPE))
    print("1 s record (plot): spikes +2.3e-9 / -2.2e-9 -> %.0f x and %.0f x the envelope (single unit)" % (
        2.3e-9 / ENVELOPE, 2.2e-9 / ENVELOPE))
    # holdover
    print("Holdover (antenna removed): stated initial slew -0.6 ns/s -> y = %.1e" % (-0.6e-9))
    print("  plot: 0 -> -2.55 us between ~37 and ~117 min: mean y = %.2e over %d s" % (
        -2.55e-6 / (80 * 60), 80 * 60))
    print("  plot: last 22 min slope 1.55 us / 22 min = %.2e" % (1.55e-6 / (22 * 60)))
    print("  change of holdover frequency 6e-10 -> 1.2e-9 over ~80 min: mean rate %.1e /s = %.1e ppb/s" % (
        (1.2e-9 - 6e-10) / (80 * 60), (1.2e-9 - 6e-10) / (80 * 60) * 1e9))
    print("  reconnection: phase returned by >= 2.5 us within one plot pixel (< ~60 s):")
    print("    if slewed over 60 s the mean offset is >= %.1e (%.0f ppb); otherwise a phase step" % (
        2.5e-6 / 60, 2.5e-6 / 60 * 1e9))
    # appendix II
    print("Appendix II (tau = 20 s phase plots, 80 min, two TCXO GPSDOs versus Rb, plot):")
    for lab, pp in (("Jackson Labs GPSTCXO", 47e-9), ("Leo Bodnar", 67e-9)):
        print("  %-22s phase p-p %.0f ns" % (lab, pp * 1e9))
    for dx, dt in ((30e-9, 60), (46e-9, 200), (30e-9, 200), (46e-9, 60)):
        print("  steep segment %.0f ns in %d s -> mean y = %.1e" % (dx * 1e9, dt, dx / dt))


def sec_qrplabs():
    hdr("1.3 QRP Labs correction steps and intervals (manufacturer manuals)")
    print("ProgRock (27 MHz crystal counted against 1 pps):")
    print("  count resolution 1 Hz / 27 MHz in 1 s = %.2e (%.0f ppb)" % (1 / 27e6, 1 / 27e6 * 1e9))
    print("  default GPS correction threshold 5 Hz / 27 MHz = %.3e (%.0f ppb) per output update" % (
        5 / 27e6, 5 / 27e6 * 1e9))
    print("  -> an update step is %.0f x the declared envelope" % (5 / 27e6 / ENVELOPE))
    unit = (1 / 3650.0) / 10e6
    print("ProgRock2 (25 MHz 0.25 ppm TCXO), adjustment unit 1/3650 Hz at 10 MHz = %.3e" % unit)
    for lab, n in (("minimum step, Cal #1 default 5", 5), ("example current step 7", 7),
                   ("Cal #2 extra step default 3", 3), ("initial step 2000", 2000)):
        print("  %-32s %5d units = %.3e per 1 s update = %.3f ppb/s" % (lab, n, n * unit, n * unit * 1e9))
    print("  minimum step / envelope = %.2f ; a +-1-step bang-bang is %.2f x envelope peak to peak" % (
        5 * unit / ENVELOPE, 2 * 5 * unit / ENVELOPE))
    print("  count resolution of the 10 MHz gate: 1 Hz / 10 MHz = %.1e per 1 s" % (1 / 10e6))
    print("Ultimate3S (27 MHz crystal, Huff-Puff between transmissions only):")
    print("  Cal Step unit 0.1 Hz / 27 MHz = %.2e (%.1f ppb) per 1 s interval" % (0.1 / 27e6, 0.1 / 27e6 * 1e9))
    print("  Cal Step 01, Cal Time 10 s: max correction per calibration 1 Hz = %.1e" % (1 / 27e6))
    print("  Cal Step 20, Cal Time 10 s: 20 Hz = %.1e" % (20 / 27e6))
    print("Ultimate3 (125 MHz DDS clock) roof test at 5 C, scaled to 7 MHz:")
    print("  Cal HP 20 Hz: sd 1.6 Hz at 7 MHz = %.1e ; Cal HP 1 Hz: sd 0.1 Hz = %.1e" % (1.6 / 7e6, 0.1 / 7e6))
    print("  Cal HP 1 Hz / 125 MHz = %.1e per step" % (1 / 125e6))


def sec_rfzero():
    hdr("1.4 RFzero (27 MHz crystal, Si5351A, 1 pps counting) specification table")
    print("  '<105 mHz / 3,8 PPM' at 27 MHz: 0.105 / 27e6 = %.2e  (i.e. 3.9 ppb; the page's 'PPM' is ppb)" % (0.105 / 27e6))
    print("  '<13 mHz / 0,48 PPM' at 27 MHz: 0.013 / 27e6 = %.2e  (0.48 ppb)" % (0.013 / 27e6))
    print("  naked crystal '<40 Hz on 10 GHz' = %.1e ; foam covered '<5 Hz on 10 GHz' = %.1e ; ratio %.0f" % (
        40 / 10e9, 5 / 10e9, 40 / 5))
    print("  foam-covered figure / envelope = %.1f" % (0.013 / 27e6 / ENVELOPE))


def sec_ublox():
    hdr("1.5 u-blox FTS synchronisation manager limits (UBX-CFG-SMGR)")
    print("  maxFreqChangeRate: must not exceed 30 ppb/s; integration-guide example value 30 ppb/s")
    print("  maxPhaseCorrRate: must not exceed 100 ns/s (example 80 ns/s); phase is corrected by an")
    print("    intentional frequency offset, so 80 ns/s = %.0f ppb and 100 ns/s = %.0f ppb offset" % (80, 100))
    for cls in ("XO", "TCXO", "OCXO"):
        r = DECLARED_RATES[cls]["rapid"]
        print("  30 ppb/s / declared %s rapid-thermal rate %.2f ppb/s = %.0f x" % (cls, r, 30 / r))
    print("  3 ppb/s (the secondary figure) / 30 ppb/s = %.1f ; no primary document with 3 ppb/s was found" % (3 / 30))
    print("  time to cross the +-0.1 ppb envelope at 30 ppb/s: %.4f s" % (0.1 / 30))
    print("  LEA-M8F data sheet: locked accuracy <= 5 ppb = %.0f x envelope; holdover <= 100 ppb / 24 h" % (5e-9 / ENVELOPE))
    print("    -> mean holdover rate bound %.2e ppb/s" % (100 / 86400.0))


def sec_jackson():
    hdr("1.6 Jackson Labs TCXO GPSDO (LTE-Lite class), manufacturer TimePod record")
    adev = [(1, 5.61e-11), (2, 5.85e-11), (4, 6.24e-11), (8, 6.72e-11), (10, 6.92e-11),
            (20, 7.88e-11), (40, 9.83e-11), (80, 1.25e-10), (100, 1.32e-10), (200, 1.30e-10),
            (400, 6.51e-11), (800, 3.68e-11), (1000, 2.98e-11)]
    print("tau_s   ADEV      RMS rate ppb/s  pair ADEV   pair/envelope  pair RMS rate ppb/s")
    for tau, a in adev:
        print("%5d  %.2e  %.3e       %.2e    %.2f           %.3e" % (
            tau, a, rms_rate_ppb_s(a, tau), a * SQRT2, a * SQRT2 / ENVELOPE, rms_rate_ppb_s(a * SQRT2, tau)))
    print("Time-interval record 6.14 h: sd 13.3 ns, range -38.1 .. +45.5 ns (p-p %.1f ns)" % (38.1 + 45.5))
    print("GPSTCXO preliminary spec: ADEV(1000 s) < 1e-10; 1 PPS +-75 ns RMS; TCXO +-1.5e-7 over temperature")


def sec_tvb():
    hdr("1.7 Van Baak LTE-Lite TCXO GPSDO, air shield on/off (plot readings)")
    print("Insulated (3036): 1 s averages drift about +1.0e-9 in 1000 s -> %.1e /s = %.4f ppb/s" % (
        1.0e-9 / 1000, 1.0e-9 / 1000 * 1e9))
    ins = [(0.1, 5.2e-11), (1, 4.8e-11), (10, 5.2e-11), (100, 8.0e-11)]
    bare = [(0.1, 1.0e-10), (1, 4.5e-10), (2, 5.0e-10), (10, 3.0e-10), (50, 1.1e-10), (100, 1.3e-10)]
    print("ADEV, insulated:")
    for tau, a in ins:
        print("  tau %5g s  %.1e   RMS rate %.3e ppb/s   pair/envelope %.2f" % (
            tau, a, rms_rate_ppb_s(a, tau), a * SQRT2 / ENVELOPE))
    print("ADEV, no insulation, 'still' room air:")
    for tau, a in bare:
        print("  tau %5g s  %.1e   RMS rate %.3e ppb/s   pair/envelope %.2f" % (
            tau, a, rms_rate_ppb_s(a, tau), a * SQRT2 / ENVELOPE))
    print("Ratio bare/insulated ADEV at 1 s: %.1f ; at 10 s: %.1f ; at 100 s: %.1f" % (
        4.5e-10 / 4.8e-11, 3.0e-10 / 5.2e-11, 1.3e-10 / 8.0e-11))
    print("Bare 1 s averages (3040): about -2.3e-9 .. +2.9e-9 around a mean near -7e-10")
    print("  -> excursion / envelope up to %.0f x (single unit)" % (2.9e-9 / ENVELOPE))
    print("Shield removed at ~300 s (3037):")
    print("  first response about +6.5e-9 within about 5 s -> >= %.1f ppb/s at 5 s resolution" % (6.5e-9 / 5 * 1e9))
    print("  +3e-9 (330 s) -> -4e-9 (500 s): %.3f ppb/s" % ((-4e-9 - 3e-9) / 170 * 1e9))
    print("  +3e-9 (330 s) -> -9e-9 (1000 s): %.3f ppb/s ; total excursion about 1.5e-8 p-p" % ((-9e-9 - 3e-9) / 670 * 1e9))
    print("Shield replaced at ~310 s (3041):")
    print("  +0.2e-9 (320 s) -> +2.0e-9 (480 s): %.4f ppb/s" % ((2.0e-9 - 0.2e-9) / 160 * 1e9))
    print("  +0.2e-9 (320 s) -> +5.0e-9 (1000 s): %.4f ppb/s ; not settled after 690 s" % ((5.0e-9 - 0.2e-9) / 680 * 1e9))
    for cls in ("TCXO",):
        d = DECLARED_RATES[cls]
        print("Declared TCXO pairwise rates: steady %.4f, HVAC %.2f, rapid %.1f ppb/s" % (d["steady"], d["hvac"], d["rapid"]))
        print("  bare unit, 1 s resolution RMS %.2f ppb/s single, %.2f pair -> %.1f x rapid allowance" % (
            rms_rate_ppb_s(4.5e-10, 1), rms_rate_ppb_s(4.5e-10, 1) * SQRT2, rms_rate_ppb_s(4.5e-10, 1) * SQRT2 / d["rapid"]))
        print("  bare unit, 10 s resolution RMS %.3f ppb/s single, %.3f pair -> %.2f x HVAC allowance" % (
            rms_rate_ppb_s(3.0e-10, 10), rms_rate_ppb_s(3.0e-10, 10) * SQRT2, rms_rate_ppb_s(3.0e-10, 10) * SQRT2 / d["hvac"]))
        print("  bare unit, 100 s resolution RMS %.4f ppb/s single, %.4f pair -> %.2f x steady allowance" % (
            rms_rate_ppb_s(1.3e-10, 100), rms_rate_ppb_s(1.3e-10, 100) * SQRT2, rms_rate_ppb_s(1.3e-10, 100) * SQRT2 / d["steady"]))
        print("  shield-removal step >= 1.3 ppb/s -> %.1f x rapid allowance (single unit)" % (1.3 / d["rapid"]))


def sec_lombardi():
    hdr("1.8 Lombardi 2023 (QST), Fig. 5 plot readings")
    gpsdo = [(1, 3.8e-10), (2, 5.0e-10), (4, 5.5e-10), (8, 4.7e-10), (16, 2.5e-10), (32, 1.25e-10),
             (64, 7e-11), (128, 5.8e-11), (256, 5.7e-11), (512, 2e-11), (1024, 1.35e-11)]
    print("'GPSDO vs UTC(NIST)' (Bodnar Mini):")
    for tau, a in gpsdo:
        print("  tau %5d s  ADEV %.2e  RMS rate %.3e ppb/s  single/envelope %.2f" % (
            tau, a, rms_rate_ppb_s(a, tau), a / ENVELOPE))
    others = [("N8UR 2023 raw data, OADEV (section 2)", 4.064e-11), ("N8UR blog plot", 4.5e-11),
              ("manufacturer plot", 5.13e-11), ("Reeve 2023", 5.222e-11),
              ("EEVblog pair / sqrt2", 6.23e-11 / SQRT2), ("Riley 2016 (older model) ODEV", 1.00e-10)]
    print("Bodnar ADEV at 1 s from other sources and ratio of Lombardi's 3.8e-10 to each:")
    for lab, a in others:
        print("  %-40s %.2e   ratio %.1f" % (lab, a, 3.8e-10 / a))
    print("W0DAS 5 MHz ground wave, 14 km (GPSDO-referenced receiver versus WWV): 4.2e-9 at 1 s, 6e-9 at 4 s")
    print("  ratio to the GPSDO curve at 1 s: %.0f ; '1 mHz at 5 MHz' = %.0e" % (4.2e-9 / 3.8e-10, 1e-3 / 5e6))


def sec_walenius():
    hdr("1.9 Walenius Arduino GPSDO notes")
    print("  DAC gain = 65536 / range_ppb: range 6500 ppb -> %.2f LSB/ppb = %.3f ppb/LSB" % (65536 / 6500.0, 6500.0 / 65536))
    print("  VCTCXO range 10000..50000 ppb -> %.2f .. %.2f ppb/LSB (16 bit)" % (10000.0 / 65536, 50000.0 / 65536))
    print("  rule of thumb: jump 1 ppb x TC 100 s -> time excursion up to %.0f ns" % (1e-9 * 100 * 1e9))
    print("  jump 50 ppb x TC 2 s -> %.0f ns (the stated lock-loss threshold)" % (50e-9 * 2 * 1e9))
    print("  jump 50 ppb / envelope = %.0f x" % (50e-9 / ENVELOPE))
    print("  Fig. 8 DOT050 VCTCXO ADEV at 200 s: 9.46e-11, 6.44e-11, 3.67e-11, 1.03e-10 -> pair/envelope %.2f .. %.2f" % (
        3.67e-11 * SQRT2 / ENVELOPE, 1.03e-10 * SQRT2 / ENVELOPE))
    print("  Sayer (Hackaday) VCTCXO variant: 16-bit DAC about 0.2 ppb/LSB = %.0f x envelope per LSB" % (0.2e-9 / ENVELOPE))


def sec_boehmer():
    hdr("1.10 Boehmer and Bilen 2021 (TCVCXO, counter FLL, resolution 1.52 ppb)")
    rows = [("lab bench, discipline every 34 s, 54 h", 1.15e-9, 204e-9),
            ("lab bench, discipline every 1837 s, 45 h", 1.53e-9, 1.68e-6),
            ("chamber, Antarctic profile, every 1837 s, 160 h", 5.98e-9, 5.03e-6)]
    for lab, three_sigma, te in rows:
        print("  %-50s 3sigma %.2e -> 1sigma %.2e (%.1f x envelope); RMS TE %.3g us / 1800 s -> %.2e" % (
            lab, three_sigma, three_sigma / 3, three_sigma / 3 / ENVELOPE, te * 1e6, te / 1800))
    print("  counter resolution 1.52 ppb / envelope = %.1f" % (1.52e-9 / ENVELOPE))
    print("  open loop -40..+50 C about 5 Hz at 20 MHz = %.2e -> mean %.2f ppb/C" % (5 / 20e6, 5 / 20e6 / 90 * 1e9))
    print("  -20..+10 C about 2.5 Hz = %.2e -> %.2f ppb/C" % (2.5 / 20e6, 2.5 / 20e6 / 30 * 1e9))
    print("  profile limit 0.07 C/min x 4.2 ppb/C = %.4f ppb/s free-running rate" % (0.07 / 60 * 4.17))
    print("  chamber/lab ratio of 3sigma (duty-cycled): %.1f" % (5.98 / 1.53))


def sec_misc_papers():
    hdr("1.11 Wang 2026, Bui 2022, Beuster 2024, Montare 2024")
    print("Wang et al.: VCTCXO holdover 2.5 us / 1200 s = %.2e ; compensated 160 ns / 1200 s = %.2e" % (
        2.5e-6 / 1200, 160e-9 / 1200))
    print("  cited uncompensated TCXO 3922 ns / 1000 s = %.2e ; G.8273.2 150 ns / 1200 s = %.2e" % (
        3922e-9 / 1000, 150e-9 / 1200))
    print("  frequency-noise sd 2.11e-9 -> 2.45e-10 (ratio %.1f); the better value is %.1f x envelope" % (
        2.11e-9 / 2.45e-10, 2.45e-10 / ENVELOPE))
    print("Bui et al.: 1PPS shift 0.225 -> 0.767 us in 300 s = %.2e ; TCXO tempco 3.5 ppb/C" % ((0.767e-6 - 0.225e-6) / 300))
    print("Beuster et al. (two units per model, OCXO class, shared rooftop antenna):")
    print("  LC_XO pair: time-error sd up to 28 ns; MTIE > 100 ns in 30 min -> mean pair y >= %.2e" % (100e-9 / 1800))
    print("  GF-8805 pair: sd up to 1 ns; MTIE 10 ns (1 PPS), 25 ns (10 MHz) in 30 min -> %.1e, %.1e" % (
        10e-9 / 1800, 25e-9 / 1800))
    print("  holdover maximum time error (10 MHz):")
    for lab, vals in (("LC_XO", (0.2, 0.3, 2.9, 13.4)), ("GF-8805", (0.1, 0.2, 0.2, 1.1))):
        ts = (900, 1800, 3600, 10800)
        print("    %-8s " % lab + "  ".join("%.1f us/%d s = %.1e" % (v, t, v * 1e-6 / t) for v, t in zip(vals, ts)))
    print("Montare et al. (ZED-F9T common view, common clock, baseline < 15 m): TDEV < 1 ns after < 60 s")
    print("  white-PM relation MDEV = sqrt(3) TDEV / tau -> MDEV(60 s) < %.1e" % (math.sqrt(3) * 1e-9 / 60))
    print("  5314 km single-frequency range ~50 ns over a day -> %.1e mean; dual-frequency ~10 ns -> %.1e" % (
        50e-9 / 86400, 10e-9 / 86400))


def sec_simpleclock():
    hdr("1.12 SimpleClock preprint (MEMS OCXO, three units, three rooftop antennas)")
    rows = [(1, 5e-12), (10, 4.5e-12), (100, 1.6e-12), (1000, 1.0e-12)]
    print("tau_s  single-equivalent ADEV (BC/sqrt2, plot)  pair ADEV  pair/envelope  pair RMS rate ppb/s")
    for tau, a in rows:
        print("%5d  %.1e                               %.1e    %.3f         %.2e" % (
            tau, a, a * SQRT2, a * SQRT2 / ENVELOPE, rms_rate_ppb_s(a * SQRT2, tau)))
    print("Controller limits: tracking slew 0.003 ppb/s (%.1f x the declared OCXO steady rate 0.0017);" % (0.003 / 0.0017))
    print("  acquisition slew 0.05 ppb/s (equal to the declared OCXO rapid rate); trim span +-1 ppb;")
    print("  frequency innovation clipped at 0.25 ppb; bias innovation clipped at +-2 ns per 1 s update")
    print("  0.003 ppb/s crosses 0.1 ppb in %.0f s; 0.05 ppb/s in %.0f s" % (0.1 / 0.003, 0.1 / 0.05))
    print("Courtyard (sky blocked to ~45 deg): receiver-bias differences ~0.9 us (PPP/HAS), 90 ns (rover), 18 ns (static)")


def gamma_cdf_table(k, theta, n=200000, xmax_scale=12.0):
    """Numerical CDF of a Gamma(k, theta) distribution (trapezoid)."""
    xmax = xmax_scale * k * theta
    dx = xmax / n
    lg = math.lgamma(k)
    xs = []
    cdf = []
    acc = 0.0
    prev = 0.0
    for i in range(1, n + 1):
        x = i * dx
        pdf = math.exp((k - 1) * math.log(x / theta) - x / theta - lg) / theta
        acc += 0.5 * (pdf + prev) * dx
        prev = pdf
        xs.append(x)
        cdf.append(acc)
    return xs, cdf


def gamma_quantile(xs, cdf, p):
    for x, c in zip(xs, cdf):
        if c >= p:
            return x
    return xs[-1]


def sec_fst4w():
    hdr("1.13 Griffiths et al. 2022 (FST4W), KiwiSDR, HamSCI threads")
    k, theta = 5.62, 0.00132
    f = 14.097e6     # 20 m FST4W/WSPR band segment; the paper says 14 MHz
    xs, cdf = gamma_cdf_table(k, theta)
    mean = k * theta
    mode = (k - 1) * theta
    med = gamma_quantile(xs, cdf, 0.5)
    p90 = gamma_quantile(xs, cdf, 0.9)
    p99 = gamma_quantile(xs, cdf, 0.99)
    print("GPSDO transmitter + GPSDO receiver, 21 km line of sight, FST4W-300, 543 spots:")
    print("  Gamma fit shape %.2f scale %.5f Hz: mean %.5f, mode %.5f, median %.5f, P90 %.5f, P99 %.5f Hz" % (
        k, theta, mean, mode, med, p90, p99))
    print("  as a fraction of %.3f MHz: mean %.1e, mode %.1e, median %.1e, P90 %.1e" % (
        f / 1e6, mean / f, mode / f, med / f, p90 / f))
    print("  stated histogram peak 0.00625 Hz = %.1e ; stated baseband width 0.0035 Hz = %.1e" % (0.00625 / f, 0.0035 / f))
    ex = math.sqrt(0.00625 ** 2 - 0.0035 ** 2)
    print("  excess over the baseband width, in quadrature: %.4f Hz = %.1e for the pair, %.1e per end" % (
        ex, ex / f, ex / f / SQRT2))
    print("  -> an upper bound only: the estimator floor (%.1e) is %.1f x the +-1e-10 envelope" % (0.0035 / f, 0.0035 / f / ENVELOPE))
    print("KiwiSDR with standard GPS aiding: 1 s error at 10 MHz mean -0.037 Hz, sd 0.046 Hz -> %.1e, %.1e" % (
        -0.037 / 10e6, 0.046 / 10e6))
    print("  if the 1 s readings are independent, RMS change between adjacent seconds = sqrt2 x sd = %.1e /s = %.1f ppb/s" % (
        SQRT2 * 0.046 / 10e6, SQRT2 * 0.046 / 10e6 * 1e9))
    print("  FST4W-120 median spectral width 0.068 Hz at 14 MHz (38 km, GPSDO transmitter) = %.1e" % (0.068 / f))
    print("QDX (free-running TCXO) receive: sd 0.008 Hz at 10 MHz = %.0e ; spectral width 0.0198 Hz at 14 MHz = %.1e" % (
        0.008 / 10e6, 0.0198 / f))
    print("  after transmitting: 0.75 Hz shift, time constant ~230 s, 0.2 Hz residual (band not stated);")
    print("  at 14 MHz that would be %.1e and %.1e" % (0.75 / f, 0.2 / f))
    print("Griffiths TID note: 0.090 mHz RMS at 25 MHz attributed to the receiver's GPSDO = %.1e" % (0.090e-3 / 25e6))
    print("Robinett 2019: GPS-aided KiwiSDR 1/30 Hz at 25 MHz = %.1e ; Bodnar-driven 1/1000 Hz at 25 MHz = %.0e" % (
        (1 / 30.0) / 25e6, 1e-3 / 25e6))
    print("KiwiSDR clock code: modified moving average over 32 GPS solutions:")
    print("  each solution moves the estimate by 1/32 of its innovation; e-folding after 1/ln(32/31) = %.1f solutions" % (
        1 / math.log(32 / 31.0)))
    print("  outlier window after the first correction: 1 ppm of 66.6666 MHz = %.1f Hz" % (66.6666e6 * 1e-6))


def sec_xo_crossrefs():
    hdr("1.14 Cross-references: IC-9700 firmware-disciplined VCXO, FTS125, Mini-T")
    print("IC-9700 (figures from the transceiver review, AB4OJ report), REF IN discipline active:")
    print("  fan-start jump 2.3 Hz at 1241.1 MHz = %.2e" % (2.3 / 1241.1e6))
    for dhz in (18.0, -21.0):
        print("  %+.0f Hz in 15 s at 1241.1 MHz = %.2e -> %+.2f ppb/s" % (dhz, dhz / 1241.1e6, dhz / 1241.1e6 / 15 * 1e9))
    print("  excursion 33 Hz in 105 s = %.2e (%.0f x envelope)" % (33 / 1241.1e6, 33 / 1241.1e6 / ENVELOPE))
    d = DECLARED_RATES["XO"]
    print("  1.13 ppb/s / declared XO rapid 0.4 ppb/s = %.1f (single unit, 15 s resolution)" % (1.13 / d["rapid"]))
    print("  receive only, firmware 1.30, 30 min: +0.15 Hz at 144.1 MHz = %.1e ; 0.2 Hz at 432.1 = %.1e ; 0.3 Hz at 1260.1 = %.1e" % (
        0.15 / 144.1e6, 0.2 / 432.1e6, 0.3 / 1260.1e6))
    print("FTS125 (TCXO module, PLD loop): jump on leaving a few minutes of holdover 1.2e-7 = %.0f x envelope" % (1.2e-7 / ENVELOPE))
    print("Trimble Mini-T thread: apparent 5e-10 jumps each second were coax leakage; after the fix ADEV ~3e-11")
    print("  (0.1-100 s, TC 100 s): pair x sqrt2 = %.1e = %.2f x envelope" % (3e-11 * SQRT2, 3e-11 * SQRT2 / ENVELOPE))


def sec_thermal_model():
    hdr("1.15 Illustrative thermal-ramp arithmetic (model, not a measurement)")
    print("Free-running LO rate = tempco x ambient ramp; a first-order frequency loop of time constant TC")
    print("leaves a lag of rate x TC during the ramp; a type-2 phase loop removes a steady ramp but not its onset.")
    print("%-28s %-14s %-12s %-12s %-12s %-12s" % ("tempco", "ramp", "rate ppb/s", "lag TC=10 s", "lag TC=30 s", "lag TC=100 s"))
    for lab, tc in (("1.0 ppb/C (SiT5358 slope)", 1.0), ("2.8 ppb/C (Boehmer mean)", 2.8),
                    ("3.5 ppb/C (Bui)", 3.5), ("4.2 ppb/C (Boehmer -20..+10)", 4.2)):
        for rlab, ramp in (("0.07 C/min", 0.07), ("0.5 C/min", 0.5), ("3 C/min", 3.0)):
            rate = tc * ramp / 60.0
            print("%-28s %-14s %-12.4f %-12.2e %-12.2e %-12.2e" % (
                lab, rlab, rate, rate * 10 * 1e-9, rate * 30 * 1e-9, rate * 100 * 1e-9))
    print("Declared TCXO rates for comparison: steady 0.0033, HVAC 0.05, rapid 0.2 ppb/s (pairwise).")


# --------------------------------------------------------------------------
# 2. Raw phase-record statistics
# --------------------------------------------------------------------------

def phase_stats(x, n, tau0, m):
    """Statistics of tau-averaged fractional frequency from phase x[0..n-1] (s)."""
    tau = m * tau0
    hi = -1e9
    lo = 1e9
    exceed = 0
    cnt = 0
    for i in range(0, n - m):
        y = (x[i + m] - x[i]) / tau
        if y > hi:
            hi = y
        if y < lo:
            lo = y
        if y > ENVELOPE or y < -ENVELOPE:
            exceed += 1
        cnt += 1
    ys = [(x[i + m] - x[i]) / tau for i in range(0, n - m, m)]
    mean = sum(ys) / len(ys)
    sd = math.sqrt(sum((v - mean) ** 2 for v in ys) / (len(ys) - 1)) if len(ys) > 1 else float("nan")
    s2 = 0.0
    mx = 0.0
    c2 = 0
    for i in range(0, n - 2 * m):
        d = x[i + 2 * m] - 2 * x[i + m] + x[i]
        s2 += d * d
        if d < 0:
            d = -d
        if d > mx:
            mx = d
        c2 += 1
    oadev = math.sqrt(s2 / (2 * tau * tau * c2)) if c2 else float("nan")
    return dict(tau=tau, n=len(ys), mean=mean, sd=sd, hi=hi, lo=lo, frac=exceed / cnt,
                oadev=oadev, rms_rate=SQRT2 * oadev / tau * 1e9, max_rate=mx / tau / tau * 1e9)


STAT_HEAD = "  tau_s   n_avg  mean       sd        peak+      peak-      frac|y|>1e-10  OADEV     RMSrate    maxRate (ppb/s)"


def print_stats(s):
    print("  %5g %7d %+.3e %.3e %+.3e %+.3e  %8.4f      %.3e %.3e  %.3e" % (
        s["tau"], s["n"], s["mean"], s["sd"], s["hi"], s["lo"], s["frac"], s["oadev"], s["rms_rate"], s["max_rate"]))


def load_tim(path):
    xs = array("d")
    dt = None
    n = None
    with open(path, "r", errors="replace") as f:
        lines = f.read().splitlines()
    start = 0
    for k, line in enumerate(lines):
        if '"Sample Interval"' in line:
            dt = float(line.split()[-1])
        if line.startswith("TIC "):
            n = int(line.split()[1])
            start = k + 1
            break
    for line in lines[start:start + n]:
        xs.append(float(line))
    return xs, dt


def load_pfa(path, cycle=1e-7):
    x = array("d")
    prev = None
    off = 0.0
    wraps = 0
    first = last = None
    with open(path, "r") as f:
        for line in f:
            if not line or line[0] == "#":
                continue
            p = line.split()
            if len(p) < 3:
                continue
            v = float(p[0])
            if prev is not None:
                d = v - prev
                if d > cycle / 2:
                    off -= cycle
                    wraps += 1
                elif d < -cycle / 2:
                    off += cycle
                    wraps += 1
            prev = v
            x.append(v + off)
            if first is None:
                first = float(p[2])
            last = float(p[2])
    return x, first, last, wraps


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for blk in iter(lambda: f.read(1 << 20), b""):
            h.update(blk)
    return h.hexdigest()


def run_tim(path):
    xs, dt = load_tim(path)
    n = len(xs)
    print("file %s  sha256 %s" % (path.split("/")[-1], sha256(path)))
    print("samples %d, interval %g s, span %.1f s; phase p-p %.2f ns; net slope %+.3e" % (
        n, dt, n * dt, (max(xs) - min(xs)) * 1e9, (xs[-1] - xs[0]) / ((n - 1) * dt)))
    print(STAT_HEAD)
    out = []
    for tau in (0.05, 1, 5, 10, 30, 100, 300):
        m = int(round(tau / dt))
        s = phase_stats(xs, n, dt, m)
        print_stats(s)
        out.append(s)
    return out


def run_pfa(specs):
    series = {}
    for spec in specs:
        label, path = spec.split("=", 1)
        x, first, last, wraps = load_pfa(path)
        print("%-12s %s rows %d  MJD %.6f..%.6f  (%.1f s; rows x 0.1 s = %.1f s)  cycle wraps %d  sha256 %s" % (
            label, path.split("/")[-1], len(x), first, last, (last - first) * 86400, len(x) * 0.1, wraps, sha256(path)))
        series[label] = x
    n = min(len(v) for v in series.values())
    print("common length %d samples = %.1f s = %.2f h" % (n, n * 0.1, n * 0.1 / 3600))
    labels = list(series)

    def show(lab, x):
        print("--- %s: phase p-p %.3e s, net slope %+.3e" % (lab, max(x[:n]) - min(x[:n]), (x[n - 1] - x[0]) / ((n - 1) * 0.1)))
        print(STAT_HEAD)
        for m in (10, 100, 1000):
            print_stats(phase_stats(x, n, 0.1, m))
        for hrs in (1, 6):
            m = int(hrs * 36000)
            ys = [(x[i + m] - x[i]) / (m * 0.1) for i in range(0, n - m, m)]
            print("  %d h block means: n %d  min %+.3e  max %+.3e" % (hrs, len(ys), min(ys), max(ys)))

    for lab in labels:
        show(lab + " versus maser", series[lab])
    for i in range(len(labels)):
        for j in range(i + 1, len(labels)):
            a = series[labels[i]]
            b = series[labels[j]]
            d = array("d", (a[k] - b[k] for k in range(n)))
            show("PAIR %s minus %s" % (labels[i], labels[j]), d)


RECORDED_TEXT = """
Recorded results (run of 2026-12-12).  Peaks and exceedance fractions use every
overlapping window; sd uses non-overlapping tau-averages; y is measured from
zero (the reference), not from the record mean.

(a) EEVblog 'LBE-1420 GPSDO vs Mini GPSDO.tim' (TinyPFA, 72000 samples at 0.05 s, 1 h),
    sha256 02e1e4e949e25eb1363e9c773e45094cdfe7d950d8a168314b8bb6cd3f301bad
    PAIR of two TCXO-class units; phase p-p 65.73 ns; net slope +1.776e-11
@@TIM@@

(b) N8UR 2023 GPSDO test, first 12 000 000 compressed bytes of each '0060' member of
    2023_gps_geotest_original_files.zip (TinyPFA, 0.1 s, passive hydrogen maser reference,
    common antenna, same room); common span 177655.6 s = 49.35 h from MJD 60213.91738.
    Bodnar Mini (TCXO), BG7TBL (OCXO, crude loop), NEO-M8T raw 10 MHz time pulse,
    Thunderbolt (OCXO, loop time constant 250 s).
@@PFA@@
"""


def sec_raw(args):
    hdr("2. Sample statistics from public raw phase records")
    tim = None
    pfa = []
    i = 0
    while i < len(args):
        if args[i] == "--tim":
            tim = args[i + 1]
            i += 2
        elif args[i] == "--pfa":
            i += 1
            while i < len(args) and not args[i].startswith("--"):
                pfa.append(args[i])
                i += 1
        else:
            i += 1
    print(RECORDED_TEXT.replace("@@TIM@@", RECORDED_TIM_TABLE).replace("@@PFA@@", RECORDED_PFA_TABLE))
    if tim:
        print("RECOMPUTED from --tim:")
        run_tim(tim)
    if pfa:
        print("RECOMPUTED from --pfa:")
        run_pfa(pfa)
    if not tim and not pfa:
        print("(no raw files given; recorded values only)")


RECORDED_TIM_TABLE = """\
  tau_s   n_avg  mean       sd        peak+      peak-      frac|y|>1e-10  OADEV     RMSrate    maxRate (ppb/s)
   0.05   71999 +1.776e-11 1.224e-10 +7.761e-10 -6.726e-10    0.4151      6.335e-11 1.792e+00  1.403e+01
      1    3599 +1.777e-11 8.291e-11 +3.827e-10 -2.777e-10    0.2395      6.231e-11 8.812e-02  3.996e-01
      5     719 +1.788e-11 4.759e-11 +1.867e-10 -1.568e-10    0.0508      4.920e-11 1.392e-02  4.675e-02
     10     359 +1.797e-11 3.324e-11 +1.407e-10 -9.163e-11    0.0077      3.444e-11 4.871e-03  1.792e-02
     30     119 +1.815e-11 1.745e-11 +7.008e-11 -3.600e-11    0.0000      1.692e-11 7.974e-04  2.685e-03
    100      35 +1.808e-11 1.111e-11 +4.682e-11 -1.027e-11    0.0000      8.292e-12 1.173e-04  4.033e-04
    300      11 +1.779e-11 8.332e-12 +3.917e-11 +3.374e-12    0.0000      5.283e-12 2.490e-05  6.308e-05
    (same-clock noise floor file, sha256 bc76311e...: 1 s sd 1.96e-13, peak 8.4e-13)"""

RECORDED_PFA_TABLE = """\
    member / inflated rows / sha256 of the inflated text (trailing partial line dropped)
      ttyACM0_0060 Bodnar Mini   1849139 rows  1edd8d85fe1760912942a03432419d07d18304c6c744a4e2e33fb8116893ded3
      ttyACM1_0060 BG7TBL        1785700 rows  65829a3e97a31fc7a7edd4c4fe09a5a50ae0c6cfe96b35c62134041c8feaaf57
      ttyACM2_0060 NEO-M8T TP    1776556 rows  732eaa1e049f5a60d35061221b84fda9e91a19a643dcc0115f96b35583a9e92b
      ttyACM3_0060 Thunderbolt   1972334 rows  322a9248cd99c8f676e7cf9fff5c3b419e3119409912e2c8accf3e64a92b27a9
    zip byte ranges: local headers at 0, 236274414, 479361142, 722264326; 12 000 000 bytes each
    Bodnar phase is logged modulo one 10 MHz cycle (+-50 ns); 119 wraps were unwrapped.

  tau_s   n_avg  mean       sd        peak+      peak-      frac|y|>1e-10  OADEV     RMSrate    maxRate (ppb/s)
--- Bodnar Mini versus maser: phase p-p 2.019e-06 s, net slope -1.136e-11
      1  177655 -1.136e-11 5.223e-11 +2.273e-10 -2.485e-10    0.0611      4.064e-11 5.747e-02  2.882e-01
     10   17765 -1.136e-11 2.209e-11 +1.009e-10 -1.051e-10    0.0000      2.228e-11 3.151e-03  1.536e-02
    100    1776 -1.136e-11 8.549e-12 +3.983e-11 -4.517e-11    0.0000      7.286e-12 1.030e-04  6.137e-04
  1 h block means: n 49  min -1.867e-11  max +3.628e-13 ;  6 h block means: n 8  min -1.381e-11  max -8.914e-12
--- BG7TBL versus maser: phase p-p 5.560e-08 s, net slope +9.727e-14
      1  177655 +9.704e-14 8.062e-11 +3.906e-10 -4.310e-10    0.2294      4.771e-11 6.747e-02  5.475e-01
     10   17765 +9.716e-14 6.313e-11 +2.941e-10 -3.610e-10    0.1098      3.262e-11 4.613e-03  2.548e-02
    100    1776 +1.072e-13 3.990e-11 +1.710e-10 -2.271e-10    0.0223      4.127e-11 5.836e-04  2.543e-03
  1 h block means: n 49  min -5.733e-12  max +4.824e-12
--- NEO-M8T raw 10 MHz time pulse versus maser: phase p-p 3.354e-08 s, net slope +7.506e-14
      1  177655 +7.711e-14 2.105e-10 +1.962e-09 -1.763e-09    0.6381      2.622e-10 3.708e-01  2.800e+00
     10   17765 +7.727e-14 6.114e-11 +3.721e-10 -3.819e-10    0.1147      5.763e-11 8.150e-03  5.304e-02
    100    1776 +6.855e-14 1.551e-11 +7.448e-11 -9.808e-11    0.0000      1.906e-11 2.696e-04  1.449e-03
  1 h block means: n 49  min -1.395e-12  max +1.898e-12
--- Thunderbolt (TC 250 s) versus maser: phase p-p 2.883e-08 s, net slope +9.372e-14
      1  177655 +9.372e-14 7.313e-12 +3.974e-11 -3.721e-11    0.0000      1.538e-12 2.175e-03  2.550e-02
     10   17765 +9.374e-14 6.879e-12 +3.251e-11 -3.526e-11    0.0000      2.964e-12 4.192e-04  2.680e-03
    100    1776 +9.333e-14 5.021e-12 +1.816e-11 -2.158e-11    0.0000      4.272e-12 6.042e-05  3.315e-04
  1 h block means: n 49  min -2.311e-12  max +2.406e-12
--- PAIR Bodnar Mini minus BG7TBL: phase p-p 2.041e-06 s, net slope -1.146e-11
      1  177655 -1.146e-11 9.559e-11 +4.700e-10 -4.951e-10    0.3096      6.250e-11 8.839e-02  6.229e-01
     10   17765 -1.146e-11 6.638e-11 +3.306e-10 -2.998e-10    0.1311      3.940e-11 5.572e-03  3.044e-02
    100    1776 -1.147e-11 4.052e-11 +2.170e-10 -1.880e-10    0.0280      4.130e-11 5.841e-04  2.649e-03
--- PAIR Bodnar Mini minus NEO-M8T time pulse: phase p-p 2.034e-06 s, net slope -1.144e-11
      1  177655 -1.144e-11 2.169e-10 +1.777e-09 -1.913e-09    0.6505      2.654e-10 3.753e-01  2.814e+00
     10   17765 -1.144e-11 6.485e-11 +3.675e-10 -3.920e-10    0.1397      6.165e-11 8.718e-03  5.441e-02
    100    1776 -1.143e-11 1.755e-11 +9.949e-11 -8.671e-11    0.0000      2.037e-11 2.881e-04  1.567e-03
--- PAIR Bodnar Mini minus Thunderbolt: phase p-p 2.035e-06 s, net slope -1.145e-11
      1  177655 -1.145e-11 5.268e-11 +2.248e-10 -2.564e-10    0.0633      4.066e-11 5.750e-02  2.893e-01
     10   17765 -1.146e-11 2.301e-11 +1.052e-10 -1.051e-10    0.0001      2.245e-11 3.175e-03  1.564e-02
    100    1776 -1.145e-11 9.906e-12 +4.043e-11 -5.621e-11    0.0000      8.134e-12 1.150e-04  6.221e-04
--- PAIR BG7TBL minus NEO-M8T time pulse: phase p-p 4.921e-08 s, net slope +2.221e-14
      1  177655 +1.993e-14 2.250e-10 +1.822e-09 -2.064e-09    0.6638      2.664e-10 3.767e-01  2.737e+00
     10   17765 +1.988e-14 8.732e-11 +4.781e-10 -4.697e-10    0.2504      6.612e-11 9.351e-03  5.546e-02
    100    1776 +3.867e-14 4.198e-11 +1.908e-10 -2.292e-10    0.0269      4.490e-11 6.350e-04  2.962e-03
--- PAIR BG7TBL minus Thunderbolt: phase p-p 4.636e-08 s, net slope +3.553e-15
      1  177655 +3.323e-15 7.994e-11 +3.874e-10 -4.304e-10    0.2257      4.773e-11 6.750e-02  5.469e-01
     10   17765 +3.419e-15 6.225e-11 +2.989e-10 -3.598e-10    0.1053      3.253e-11 4.601e-03  2.544e-02
    100    1776 +1.389e-14 3.923e-11 +1.738e-10 -2.241e-10    0.0215      4.041e-11 5.715e-04  2.475e-03
--- PAIR NEO-M8T time pulse minus Thunderbolt: phase p-p 2.054e-08 s, net slope -1.866e-14
      1  177655 -1.661e-14 2.108e-10 +1.974e-09 -1.776e-09    0.6387      2.622e-10 3.708e-01  2.801e+00
     10   17765 -1.646e-14 6.207e-11 +3.733e-10 -3.843e-10    0.1186      5.780e-11 8.174e-03  5.336e-02
    100    1776 -2.478e-14 1.659e-11 +7.921e-11 -1.034e-10    0.0000      2.011e-11 2.845e-04  1.454e-03"""


# --------------------------------------------------------------------------
# 3. Comparison with the declared envelope and rates
# --------------------------------------------------------------------------

# label, class, condition, kind ('pair' or 'single'), tau, sd, max |peak|, RMS rate ppb/s, max rate ppb/s
# Rows with sd taken from an ADEV (no sample statistic available) carry peak = nan.
NAN = float("nan")
EVIDENCE = [
    # measured pairs and single units, quiet room (section 2)
    ("LBE-1420 minus Mini (EEVblog)",  "TCXO", "steady", "pair",     1, 8.291e-11, 3.827e-10, 8.812e-02, 3.996e-01),
    ("LBE-1420 minus Mini (EEVblog)",  "TCXO", "steady", "pair",    10, 3.324e-11, 1.407e-10, 4.871e-03, 1.792e-02),
    ("LBE-1420 minus Mini (EEVblog)",  "TCXO", "steady", "pair",   100, 1.111e-11, 4.682e-11, 1.173e-04, 4.033e-04),
    ("Bodnar Mini vs maser (N8UR)",    "TCXO", "steady", "single",   1, 5.223e-11, 2.485e-10, 5.747e-02, 2.882e-01),
    ("Bodnar Mini vs maser (N8UR)",    "TCXO", "steady", "single",  10, 2.209e-11, 1.051e-10, 3.151e-03, 1.536e-02),
    ("Bodnar Mini vs maser (N8UR)",    "TCXO", "steady", "single", 100, 8.549e-12, 4.517e-11, 1.030e-04, 6.137e-04),
    ("NEO-M8T 10 MHz TP vs maser",     "TCXO", "steady", "single",   1, 2.105e-10, 1.962e-09, 3.708e-01, 2.800e+00),
    ("NEO-M8T 10 MHz TP vs maser",     "TCXO", "steady", "single",  10, 6.114e-11, 3.819e-10, 8.150e-03, 5.304e-02),
    ("NEO-M8T 10 MHz TP vs maser",     "TCXO", "steady", "single", 100, 1.551e-11, 9.808e-11, 2.696e-04, 1.449e-03),
    ("Mini minus NEO-M8T TP (N8UR)",   "TCXO", "steady", "pair",     1, 2.169e-10, 1.913e-09, 3.753e-01, 2.814e+00),
    ("Mini minus NEO-M8T TP (N8UR)",   "TCXO", "steady", "pair",    10, 6.485e-11, 3.920e-10, 8.718e-03, 5.441e-02),
    ("Mini minus NEO-M8T TP (N8UR)",   "TCXO", "steady", "pair",   100, 1.755e-11, 9.949e-11, 2.881e-04, 1.567e-03),
    # ADEV-only rows (sd column holds the ADEV; no peak available)
    ("JL LTE-Lite shielded (ADEV)",    "TCXO", "steady", "single",   1, 5.61e-11, NAN, rms_rate_ppb_s(5.61e-11, 1), NAN),
    ("JL LTE-Lite shielded (ADEV)",    "TCXO", "steady", "single",  10, 6.92e-11, NAN, rms_rate_ppb_s(6.92e-11, 10), NAN),
    ("JL LTE-Lite shielded (ADEV)",    "TCXO", "steady", "single", 100, 1.32e-10, NAN, rms_rate_ppb_s(1.32e-10, 100), NAN),
    ("Bodnar 2016 model, Riley (ODEV)", "TCXO", "steady", "single",  1, 1.00e-10, 2.3e-9, rms_rate_ppb_s(1.00e-10, 1), NAN),
    ("Bodnar 2016 model, Riley (ODEV)", "TCXO", "steady", "single",  8, 2.12e-10, NAN, rms_rate_ppb_s(2.12e-10, 8), NAN),
    ("Bodnar 2016 model, Riley (ODEV)", "TCXO", "steady", "single", 128, 1.47e-10, NAN, rms_rate_ppb_s(1.47e-10, 128), NAN),
    # thermal disturbance: unshielded TCXO in room air (plot ADEV; peaks from the 1 s record)
    ("LTE-Lite no air shield (ADEV)",  "TCXO", "hvac",   "single",   1, 4.5e-10, 2.9e-9, rms_rate_ppb_s(4.5e-10, 1), NAN),
    ("LTE-Lite no air shield (ADEV)",  "TCXO", "hvac",   "single",  10, 3.0e-10, NAN, rms_rate_ppb_s(3.0e-10, 10), NAN),
    ("LTE-Lite no air shield (ADEV)",  "TCXO", "hvac",   "single", 100, 1.3e-10, NAN, rms_rate_ppb_s(1.3e-10, 100), NAN),
    ("LTE-Lite shield removed (step)", "TCXO", "rapid",  "single",   5, NAN, 6.5e-9, NAN, 1.3),
    # OCXO units from the same N8UR record
    ("BG7TBL vs maser (N8UR)",         "OCXO", "steady", "single",   1, 8.062e-11, 4.310e-10, 6.747e-02, 5.475e-01),
    ("BG7TBL vs maser (N8UR)",         "OCXO", "steady", "single",  10, 6.313e-11, 3.610e-10, 4.613e-03, 2.548e-02),
    ("BG7TBL vs maser (N8UR)",         "OCXO", "steady", "single", 100, 3.990e-11, 2.271e-10, 5.836e-04, 2.543e-03),
    ("Thunderbolt TC 250 s vs maser",  "OCXO", "steady", "single",   1, 7.313e-12, 3.974e-11, 2.175e-03, 2.550e-02),
    ("Thunderbolt TC 250 s vs maser",  "OCXO", "steady", "single",  10, 6.879e-12, 3.526e-11, 4.192e-04, 2.680e-03),
    ("Thunderbolt TC 250 s vs maser",  "OCXO", "steady", "single", 100, 5.021e-12, 2.158e-11, 6.042e-05, 3.315e-04),
    ("BG7TBL minus Thunderbolt",       "OCXO", "steady", "pair",     1, 7.994e-11, 4.304e-10, 6.750e-02, 5.469e-01),
    ("BG7TBL minus Thunderbolt",       "OCXO", "steady", "pair",    10, 6.225e-11, 3.598e-10, 4.601e-03, 2.544e-02),
    ("BG7TBL minus Thunderbolt",       "OCXO", "steady", "pair",   100, 3.923e-11, 2.241e-10, 5.715e-04, 2.475e-03),
    ("SimpleClock MEMS OCXO (ADEV)",   "OCXO", "steady", "single",   1, 5e-12, NAN, rms_rate_ppb_s(5e-12, 1), NAN),
    ("SimpleClock MEMS OCXO (ADEV)",   "OCXO", "steady", "single",  10, 4.5e-12, NAN, rms_rate_ppb_s(4.5e-12, 10), NAN),
    ("SimpleClock MEMS OCXO (ADEV)",   "OCXO", "steady", "single", 100, 1.6e-12, NAN, rms_rate_ppb_s(1.6e-12, 100), NAN),
    # XO class
    ("KiwiSDR GPS aiding (sd of 1 s)", "XO",   "steady", "single",   1, 4.6e-9, NAN, SQRT2 * 4.6e-9 * 1e9, NAN),
    ("IC-9700 VCXO, fan transition",   "XO",   "rapid",  "single",  15, NAN, 2.7e-8, NAN, 1.13),
]


def sec_compare():
    hdr("3. Evidence rows against the declared envelope (+-1e-10) and pairwise rates")
    if not EVIDENCE:
        print("(evidence rows not recorded)")
        return
    print("For single-unit rows the pair estimate multiplies sd and RMS rate by sqrt(2) (two like,")
    print("independent units).  Peaks are not scaled: the pair peak lies between the single peak and twice it.")
    print("Rates are in ppb/s at the stated resolution tau; 'decl' is the declared pairwise allowance for")
    print("that class and condition.  nan = not available from the source.")
    print("%-32s %-5s %-7s %-6s %4s %9s %6s %9s %6s %9s %7s %9s %7s" % (
        "unit(s)", "class", "cond", "kind", "tau", "pair sd", "/env", "peak", "/env",
        "pairRMSr", "/decl", "maxRate", "/decl"))
    for lab, cls, cond, kind, tau, sd, peak, rr, mr in EVIDENCE:
        f = 1.0 if kind == "pair" else SQRT2
        decl = DECLARED_RATES[cls][cond]
        print("%-32s %-5s %-7s %-6s %4g %9.2e %6.2f %9.2e %6.1f %9.2e %7.2f %9.2e %7.2f" % (
            lab, cls, cond, kind, tau, sd * f, sd * f / ENVELOPE, peak, peak / ENVELOPE,
            rr * f, rr * f / decl, mr, mr / decl))
    print()
    print("Resolution at which the measured TCXO-class pair (LBE-1420 minus Mini) meets the declared")
    print("steady-room TCXO rate of %.4f ppb/s:" % DECLARED_RATES["TCXO"]["steady"])
    for tau, rr, mr in ((1, 8.812e-02, 3.996e-01), (5, 1.392e-02, 4.675e-02), (10, 4.871e-03, 1.792e-02),
                        (30, 7.974e-04, 2.685e-03), (100, 1.173e-04, 4.033e-04)):
        d = DECLARED_RATES["TCXO"]["steady"]
        print("  tau %4d s: RMS %.2e (%.2f x declared), max %.2e (%.2f x declared)" % (tau, rr, rr / d, mr, mr / d))
    print("Standing offset of the Bodnar Mini as a share of the envelope: %.2f (49 h mean -1.136e-11)," % (1.136e-11 / ENVELOPE))
    print("  %.2f (N8UR's -1.55e-11), %.2f (LBE-1420 minus Mini +1.78e-11); 1 h means reach %.2f" % (
        1.55e-11 / ENVELOPE, 1.776e-11 / ENVELOPE, 1.867e-11 / ENVELOPE))
    print("Bodnar pair check: sqrt2 x single-unit sd at 1 s = %.2e versus measured pair sd %.2e (ratio %.2f)" % (
        5.223e-11 * SQRT2, 8.291e-11, 8.291e-11 / (5.223e-11 * SQRT2)))


def main():
    print("GPSDO gap-closing conversions (TCXO/XO pairs and thermal behaviour)")
    print("Declared: envelope +-%.1e pairwise; rates ppb/s %s" % (ENVELOPE, DECLARED_RATES))
    sec_reeve()
    sec_riley()
    sec_qrplabs()
    sec_rfzero()
    sec_ublox()
    sec_jackson()
    sec_tvb()
    sec_lombardi()
    sec_walenius()
    sec_boehmer()
    sec_misc_papers()
    sec_simpleclock()
    sec_fst4w()
    sec_xo_crossrefs()
    sec_thermal_model()
    sec_raw(sys.argv[1:])
    sec_compare()


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""THEORETICAL / ARITHMETIC ONLY.

Unit conversions and simple derived values for the review
`_ref/oscillator/Fable-5.2/reviews/review-recent-literature-thermal-dynamics-and-device-drift.md`.

Nothing here is a measurement. Every input is a number printed, plotted or
stated in a cited source (the review gives the link and evidence class beside
each one). Inputs marked "plot" were read off a published figure by eye and
carry roughly +/-20 to 30 %. Outputs are the values the review marks
[derived].

Assumptions used throughout:
  * fractional slew [ppb/s] = (Hz/s) / carrier [Hz] * 1e9
  * quasi-static slew [ppb/s] = slope [ppm/degC] * ramp [degC/min] * 1000 / 60
    (the crystal is assumed to follow the stated temperature with no lag and
    no dynamic dT/dt term; a real part can be slower or, with an activity dip
    or a dT/dt term, faster)
  * a mean rate over a window is excursion / window and is a lower bound on
    the peak rate inside that window
  * an Allan-type deviation or a standard deviation is never converted to a
    maximum slew

Standard library only. Run:  python3 -I recent_literature_rate_conversions.py
"""

import math
import statistics

C_LIGHT = 299_792_458.0  # m/s


def ppb_s(hz_per_s, carrier_hz):
    """Fractional-frequency slew in ppb/s for a rate in Hz/s at a carrier."""
    return hz_per_s / carrier_hz * 1e9


def ppm(hz, carrier_hz):
    """Fractional offset in ppm for an offset in Hz at a carrier."""
    return hz / carrier_hz * 1e6


def slew_from_ramp(slope_ppm_per_c, ramp_c_per_min):
    """Quasi-static slew in ppb/s for a static slope and a temperature ramp."""
    return slope_ppm_per_c * ramp_c_per_min * 1000.0 / 60.0


def line(label, value, unit, note=""):
    if isinstance(value, str):
        v = value
    elif abs(value) >= 1000 or (abs(value) < 0.001 and value != 0):
        v = f"{value:.4g}"
    else:
        v = f"{value:.4g}"
    print(f"  {label:<64s} {v:>12s} {unit:<9s} {note}")


def header(text):
    print()
    print(f"== {text} ==")


# Declared pairwise allowances under test, ppb/s:
# (steady room, indoor HVAC, rapid thermal change)
ALLOW = {
    "free-running crystal (PC/audio)": (3.3, 13.0, 67.0),
    "cheap SSB/CB crystal": (2.7, 13.0, 27.0),
    "0.5 ppm TCXO transceiver": (0.33, 1.0, 8.3),
    "GPSDO, XO": (0.0067, 0.1, 0.4),
    "GPSDO, TCXO": (0.0033, 0.05, 0.2),
    "GPSDO, OCXO": (0.0017, 0.01, 0.05),
}


def main():
    print(__doc__.strip().splitlines()[0])
    print("All values below are arithmetic on cited inputs; see the review for sources.")

    # ------------------------------------------------------------------
    header("1. 3GPP TR 45.820 V13.1.0 Annex C drift model (simulation assumption)")
    f900 = 900e6
    for name, rate_ppm_s in (("F_drift_active", 0.025), ("F_drift_inactive", 0.010)):
        hz_s = rate_ppm_s * 1e-6 * f900
        line(f"{name} {rate_ppm_s} ppm/s at 900 MHz", hz_s, "Hz/s")
        line(f"{name} as fractional slew", rate_ppm_s * 1000, "ppb/s")
        line(f"{name} at a 30 MHz carrier", rate_ppm_s * 1e-6 * 30e6, "Hz/s")
    line("residual error 45 Hz at 900 MHz", ppm(45, f900) * 1000, "ppb")
    for t in (1.0, 2.0, 10.0):
        line(f"offset after {t:g} s: 45 + 22.5*t", 45 + 22.5 * t, "Hz",
             f"= {ppm(45 + 22.5 * t, f900) * 1000:.1f} ppb")
    line("NB-LTE F_est_error bound 50 Hz at 900 MHz", ppm(50, f900) * 1000, "ppb")
    line("time to use up a 0.1 ppm error budget at 25 ppb/s", 100 / 25.0, "s")
    line("time to use up a 0.1 ppm error budget at 10 ppb/s", 100 / 10.0, "s")
    line("time to use up a 0.2 ppm error budget at 25 ppb/s", 200 / 25.0, "s")
    line("minimum F_est_error RMSE 10 Hz at 900 MHz", ppm(10, f900) * 1000, "ppb")

    # ------------------------------------------------------------------
    header("2. 3GPP TR 36.763 V17.0.0 Doppler-rate entries (orbit, not oscillator)")
    for label, v in (("GEO", 0.000045), ("LEO 600 km", 0.27), ("LEO 1200 km", 0.13),
                     ("fourth scenario column", 0.003)):
        line(f"max Doppler shift variation, {label}: {v} ppm/s", v * 1000, "ppb/s")
    line("LEO 600 km Doppler rate / TR 45.820 active drift", 270 / 25, "x")
    line("LEO 600 km Doppler rate / TR 45.820 inactive drift", 270 / 10, "x")
    line("LEO 1200 km Doppler rate / TR 45.820 active drift", 130 / 25, "x")
    line("LR-FHSS envelope 426 ppb/s / TR 45.820 active drift", ppb_s(400, 940e6) / 25, "x")
    line("LEO 1200 km Doppler rate / patent self-heating 150 ppb/s", 130 / 150, "x")
    line("LR-FHSS envelope 426 ppb/s / patent self-heating 125 ppb/s", ppb_s(400, 940e6) / 125, "x")

    # ------------------------------------------------------------------
    header("3. Doroshkin et al. 2019: LoRa receiver tolerance to a frequency ramp, 434 MHz")
    f434 = 434e6
    rows = [
        # label, SF, BW Hz, packet s, tolerated ppm/s, LDRO factor
        ("SF7/125 kHz, LDRO on", 7, 125e3, 0.55, 150.0, 16),
        ("SF7/125 kHz, LDRO off", 7, 125e3, 0.55, 2.1, 1),
        ("SF11/250 kHz, LDRO on", 11, 250e3, 2.5, 4.94, 16),
        ("SF12/125 kHz, LDRO on", 12, 125e3, 2.7, 0.33, 16),
    ]
    for label, sf, bw, dur, rate_ppm_s, ldro in rows:
        hz_s = rate_ppm_s * 1e-6 * f434
        excursion = hz_s * dur
        limit = bw / (3 * 2 ** sf) * ldro
        print(f"  {label}")
        line("    tolerated rate", rate_ppm_s * 1000, "ppb/s", f"= {hz_s:.4g} Hz/s at 434 MHz")
        line("    excursion over the packet (rate x duration)", excursion, "Hz",
             f"packet {dur} s")
        line("    Semtech formula BW/(3*2^SF) (x16 with LDRO)", limit, "Hz")
        line("    measured excursion / formula limit", excursion / limit, "x")
    line("static Doppler tolerance 71 ppm at 434 MHz", 71e-6 * f434 / 1e3, "kHz")
    line("static Doppler tolerance 94.5 ppm at 434 MHz", 94.5e-6 * f434 / 1e3, "kHz")
    line("static Doppler tolerance 55 ppm at 434 MHz", 55e-6 * f434 / 1e3, "kHz")
    print("  Hofmann et al. 2021 (earlier review), slowest LoRa setting, 830 MHz:")
    line("    tolerable 2 Hz/s", ppb_s(2, 830e6), "ppb/s")
    line("    datasheet-derived 4.5 Hz/s", ppb_s(4.5, 830e6), "ppb/s")
    line("    Doroshkin SF12 330 ppb/s / Hofmann 2.4 ppb/s", 330 / ppb_s(2, 830e6), "x",
         "different chips, settings, LDRO state")

    # ------------------------------------------------------------------
    header("4. LR-FHSS receiver design envelope (Jung et al., arXiv:2403.14154)")
    line("Doppler rate 400 Hz/s at 940 MHz", ppb_s(400, 940e6), "ppb/s", "orbit term, not oscillator")
    line("CFO limit 5/6 of 488 Hz symbol rate", 488 * 5 / 6, "Hz",
         f"= {ppm(488 * 5 / 6, 940e6) * 1000:.0f} ppb at 940 MHz")
    line("oscillator precision 10 ppm at 940 MHz", 10e-6 * 940e6 / 1e3, "kHz")

    # ------------------------------------------------------------------
    header("5. Power-amplifier self-heating and transmit-time drift (patent figures and assumptions)")
    line("US 11,239,796: -4 Hz on a 32 MHz clock", ppm(4, 32e6) * 1000, "ppb", "within about 1 s (plot)")
    line("  mean rate if reached in 1 s", ppm(4, 32e6) * 1000 / 1.0, "ppb/s")
    line("  same fractional drift at 915 MHz", 4 / 32e6 * 915e6, "Hz")
    line("  LoRaWAN preference 40 Hz at 915 MHz", ppm(40, 915e6) * 1000, "ppb", "first second")
    line("  40 Hz at 915 MHz referred to 32 MHz", 40 / 915e6 * 32e6, "Hz")
    line("  heater scheme -1.3 Hz at 32 MHz", ppm(1.3, 32e6) * 1000, "ppb")
    line("  heater scheme +1.0 Hz at 32 MHz", ppm(1.0, 32e6) * 1000, "ppb")
    line("US 10,944,359: 0.15 ppm during a ~1 s transmission", 150 / 1.0, "ppb/s",
         "order of magnitude only")
    line("  cool-down interval 1.5 ppm 'for a few degrees'", 1.5 / 3.0, "ppm/degC", "if 'a few' = 3 degC")
    print("  Sony patent US 10,708,875 (NB-IoT design assumption, not a measurement):")
    sony = 0.6 * 1.0 * 1000  # 0.6 ppm/degC x 1 degC/s
    line("    0.6 ppm/degC x 1 degC/s", sony, "ppb/s")
    line("    over the 3.3 s uplink message", sony * 3.3 / 1000, "ppm")
    line("    carrier implied by 'up to 2 kHz within the 3.3 s'", 2000 / (sony * 3.3 * 1e-9) / 1e9, "GHz")
    line("    600 ppb/s / TR 45.820 active 25 ppb/s", sony / 25, "x")
    line("    600 ppb/s / free-running rapid allowance 67 ppb/s", sony / 67, "x")
    line("    time to use up a 0.1 ppm error budget at 600 ppb/s", 100 / sony, "s")
    line("earlier review: Semtech AN1200.37 20 Hz/s at 915 MHz", ppb_s(20, 915e6), "ppb/s")
    line("earlier review: Semtech AN1200.37 80 Hz/s at 915 MHz", ppb_s(80, 915e6), "ppb/s")
    line("125 ppb/s / 87.4 ppb/s", 125 / ppb_s(80, 915e6), "x")
    line("125 ppb/s / TR 45.820 active 25 ppb/s", 125 / 25, "x")

    # ------------------------------------------------------------------
    header("6. Haapala et al. 2020: 25 MHz canned XOs (lots A and B)")
    print("  self-heating settling, eq. (14): delta_f = delta_T * df/dT with delta_T = 0.4 degC")
    for slope in (-0.4, -0.3, -0.2, 0.6, 0.9, 1.0, 1.15, 1.2):
        line(f"    slope {slope:+.2f} ppm/degC", 0.4 * slope * 1000, "ppb")
    print("  Fig. 12(a), XO A14, steepest positive slope (plot):")
    total = 0.4 * 1.2 * 1000
    resid = {10: 110.0, 20: 70.0, 40: 40.0, 80: 20.0}
    line("    total start-up change at +1.2 ppm/degC (eq. 14)", total, "ppb")
    line("    residual at 10 s (plot)", resid[10], "ppb")
    line("    mean rate, first sample to 10 s", (total - resid[10]) / 10.0, "ppb/s", "lower bound on peak")
    line("    mean rate, 10 s to 20 s", (resid[10] - resid[20]) / 10.0, "ppb/s")
    line("    mean rate, 20 s to 40 s", (resid[20] - resid[40]) / 20.0, "ppb/s")
    line("    mean rate, 40 s to 80 s", (resid[40] - resid[80]) / 40.0, "ppb/s")
    line("    share of the change completed by 10 s", (total - resid[10]) / total, "", "fraction")
    line("    apparent time constant, 10 s to 20 s", 10.0 / math.log(resid[10] / resid[20]), "s")
    line("    apparent time constant, 20 s to 40 s", 20.0 / math.log(resid[20] / resid[40]), "s")
    line("    apparent time constant, 40 s to 80 s", 40.0 / math.log(resid[40] / resid[80]), "s")
    print("  Fig. 12(a), room-temperature curves, slope about -0.2 to -0.3 ppm/degC (plot):")
    line("    residual about +90 ppb at start, +40 ppb at 20 s", (90 - 40) / 20.0, "ppb/s", "mean, first 20 s")
    line("    residual +40 ppb at 20 s, +20 ppb at 40 s", (40 - 20) / 20.0, "ppb/s")
    print("  evaluation ramp about 7 degC/h:")
    for slope in (0.2, 0.3, 1.0, 1.15):
        line(f"    slope {slope} ppm/degC at 7 degC/h", slew_from_ramp(slope, 7 / 60.0), "ppb/s")
    line("  sensor self-heating 80 mdegC over 2 min at 1 ppm/degC", 0.080 * 1.0 * 1000 / 120.0, "ppb/s",
         "apparent, sensor side")
    line("  compensation refresh 0.6 s: error at 25 ppb/s (eq. 15 form)", 0.6 * 25, "ppb")
    line("  hysteresis 150 to 170 ppb over a 15 degC cycle", 160 / 15.0, "ppb/degC", "equivalent")
    line("  units with an activity dip: 3 of 32", 3 / 32 * 100, "%")
    line("  units with an activity dip: 4 of 32", 4 / 32 * 100, "%")
    line("  micro-jump peak 300 ppb / typical 10 ppb", 300 / 10, "x")
    line("  polynomial-model error at the dip 610 ppb / general 160 ppb", 610 / 160, "x")

    print("  quasi-static slew for the measured XO slopes (ppb/s) at stated ramps:")
    ramps = (0.1, 0.5, 1.0, 1.6, 5.0, 60.0)
    print("    slope ppm/degC | " + " | ".join(f"{r:g} degC/min" for r in ramps))
    for slope in (0.2, 0.3, 0.7, 1.0, 1.15):
        cells = " | ".join(f"{slew_from_ramp(slope, r):11.3g}" for r in ramps)
        print(f"    {slope:14.2f} | {cells}")

    # ------------------------------------------------------------------
    header("7. Elsts et al. 2018: outdoor node, cloud shading, > 8 degC per 5 min")
    ramp = 8.0 / 5.0
    line("temperature rate", ramp, "degC/min", f"= {ramp / 60:.4f} degC/s (a lower bound: 'more than')")
    for b, tag in ((-0.02, "measured B"), (-0.034, "earlier-review B"), (-0.04, "datasheet B")):
        slope = 2 * b * (45 - 25)
        line(f"tuning fork slope at 45 degC, {tag} {b} ppm/degC^2", slope, "ppm/degC")
        line("  slew at 1.6 degC/min", abs(slew_from_ramp(slope, ramp)), "ppb/s")
    for slope in (0.2, 0.3, 0.7, 1.0):
        line(f"AT-cut slope {slope} ppm/degC at 1.6 degC/min", slew_from_ramp(slope, ramp), "ppb/s")
    line("TCXO residual slope 0.017 ppm/degC at 1.6 degC/min", slew_from_ramp(0.017, ramp), "ppb/s")
    line("TCXO residual slope 0.05 ppm/degC at 1.6 degC/min", slew_from_ramp(0.05, ramp), "ppb/s")
    line("60 degC chamber change: B=-0.02, 25 -> 85 degC", -0.02 * 60 ** 2, "ppm")
    line("60 degC chamber change: B=-0.04, 25 -> 85 degC", -0.04 * 60 ** 2, "ppm")

    # ------------------------------------------------------------------
    header("8. Device CFO studies")
    print("  Givehchian et al. 2022, BLE phone under GPU load (7 kHz at +10 degC, 15 min test):")
    for fc in (2.402e9, 2.480e9):
        p = ppm(7000, fc)
        line(f"    7 kHz at {fc / 1e9:.3f} GHz", p, "ppm", f"= {p / 10:.3f} ppm/degC over 10 degC")
        line("    mean rate if spread over the 900 s test", p * 1000 / 900, "ppb/s", "lower bound")
        line("    pocket test 2 kHz", ppm(2000, fc), "ppm")
    line("    BLE CFO tolerance 150 kHz at 2.44 GHz", ppm(150e3, 2.44e9), "ppm")
    print("  Albousayri and Hamdaoui 2026, ESP32-C3 warm-up (plot), 2.44 GHz:")
    for hz in (10e3, 14e3):
        p = ppm(hz, 2.44e9)
        line(f"    {hz / 1e3:g} kHz over about 25 degC", p, "ppm", f"= {p / 25:.3f} ppm/degC")
        line("    mean rate over the first 300 s", hz / 300.0, "Hz/s", f"= {ppb_s(hz / 300.0, 2.44e9):.1f} ppb/s")
    line("    chip temperature 30 -> 56 degC in 5 min", 26 / 5.0, "degC/min")
    print("  Shen et al. 2021, LoRa modules at 868.1 MHz, warm-up over about 20 min (plot):")
    for hz in (200.0, 600.0):
        line(f"    {hz:g} Hz decrease", ppm(hz, 868.1e6), "ppm",
             f"mean {ppb_s(hz / 1200.0, 868.1e6):.2f} ppb/s over 1200 s")
    for hz in (300.0, 400.0):
        line(f"    steepest part, {hz:g} Hz in the first 5 min", ppb_s(hz / 300.0, 868.1e6), "ppb/s",
             f"= {hz / 300.0:.2f} Hz/s")
    line("    +/-10 ppm at 868.1 MHz", 10e-6 * 868.1e6 / 1e3, "kHz")
    line("    day-to-day 'hundreds of hertz': 100 Hz", ppm(100, 868.1e6), "ppm")
    line("    day-to-day 'hundreds of hertz': 900 Hz", ppm(900, 868.1e6), "ppm")
    print("  Xie, Peng and Zhang 2024, Wi-Fi at 5.825 GHz (plot):")
    line("    D8 jumps of about 2e4 Hz", ppm(2e4, 5.825e9), "ppm")
    line("    D10 rise of about 1.5e4 Hz", ppm(1.5e4, 5.825e9), "ppm")
    line("    D8 span about 2e4 to 4.5e4 Hz (2.5e4 Hz)", ppm(2.5e4, 5.825e9), "ppm")
    line("    D8 smaller jumps of about 1e4 Hz", ppm(1e4, 5.825e9), "ppm")
    print("  Community test, SX1262 module with TCXO at 434.5 MHz:")
    line("    300 Hz between +20 and -20 degC", ppm(300, 434.5e6), "ppm",
         f"= {ppm(300, 434.5e6) / 40 * 1000:.1f} ppb/degC")
    line("    7.5 Hz/degC at 434.5 MHz", ppm(7.5, 434.5e6) * 1000, "ppb/degC")
    line("    usable window 3800 Hz of 7810 Hz bandwidth", 3800 / 7810 / 2 * 100, "+/- %")
    print("  Bednarz et al. 2024, SDR internal oscillators at 1358 MHz (standard deviations):")
    for name, mean_hz, sd_hz in (
            ("ADALM-PLUTO", 16757, 285.9), ("USRP B200mini-i", 1437, 5.5),
            ("USRP N210 + WBX", 1010, 179.9), ("NI USRP-2950R", 928, 13.9),
            ("bladeRF 2.0 micro xA4", -37.5, 34.7), ("USRP N210 + RFX1200", 1180, 78.6),
            ("NI USRP-2930", 93, 96.3)):
        line(f"    {name}: mean {mean_hz} Hz, sd {sd_hz} Hz",
             ppm(mean_hz, 1358e6), "ppm", f"sd = {ppm(sd_hz, 1358e6) * 1000:.1f} ppb (not a rate)")
    line("    class 1 (no external reference): sd 95.06 Hz at 1358 MHz", 95.06 / 1358e6, "",
         "fractional; paper prints 7e-8")
    print("  Lehtola et al. 2019, GNSS receiver clock-drift noise (1 s first-difference sigma):")
    for name, ms in (("Huawei P10", 0.38), ("Samsung S8", 0.18), ("u-blox + patch", 0.14),
                     ("u-blox + geodetic antenna", 0.19), ("Septentrio", 0.03)):
        line(f"    {name}: {ms} m/s", ms / C_LIGHT * 1e9, "ppb", "deviation, not a slew")

    # ------------------------------------------------------------------
    header("9. TCXO, MEMS and OCXO items")
    hyst = [752, 638, 529, 916, 594, 677, 821, 703, 533, 729]
    line("Wang and Wu 2020: hysteresis mean of ten TCXOs", statistics.mean(hyst), "ppb")
    line("  sample standard deviation", statistics.stdev(hyst), "ppb")
    line("  population standard deviation", statistics.pstdev(hyst), "ppb")
    line("  minimum / maximum", f"{min(hyst)} / {max(hyst)}", "ppb")
    line("  units above 600 ppb", str(sum(1 for h in hyst if h > 600)), "of 10")
    line("  over the -40..80 degC span, mean per degC", statistics.mean(hyst) / 120.0, "ppb/degC",
         "equivalent only")
    line("SiTime article: +/-50 ppb quartz TCXO reaches 450 ppb", 450 / 50, "x spec", "heat gun, rate not stated")
    line("  time over which 450 ppb must spread to stay at 8.3 ppb/s", 450 / 8.3, "s",
         "pairwise rapid TCXO allowance, one end moving")
    line("  same for 4.15 ppb/s (half the allowance)", 450 / 4.15, "s")
    line("Honeywell patent: screening limit 10 m/s as a fraction of c", 10 / C_LIGHT * 1e9, "ppb", "step")
    line("quartz TCXO loop bandwidth 5 Hz -> first-order tau", 1 / (2 * math.pi * 5) * 1000, "ms")
    line("quartz TCXO loop bandwidth 10 Hz -> first-order tau", 1 / (2 * math.pi * 10) * 1000, "ms")
    line("ISSCC 2016 requirement ramp 1 degC/s", 60.0, "degC/min")
    line("  1 degC/s / supplier chamber limit 5 degC/min", 60.0 / 5.0, "x")
    line("  1 ppm/s / largest figure-based rate here (150 ppb/s)", 1000 / 150.0, "x")
    line("  uncompensated MEMS XO 1 ppm/K at 1 degC/s", 1.0 * 1000, "ppb/s")
    for slope in (0.2, 1.0):
        line(f"  uncompensated quartz {slope} ppm/degC at 1 degC/s", slope * 1000, "ppb/s")
    line("  +/-0.1 ppm band crossed at 1000 ppb/s in", 200 / 1000.0, "s", "why compensation must track")
    line("  MEMS TCXO hysteresis < 30 ppb at 1 degC/min ramp", 30, "ppb")
    line("Wojciechowski and Olsson 2015: 32 degC in 4 min", 32 / 4.0, "degC/min")
    line("  2.4 ppb/degC at 8 degC/min", slew_from_ramp(0.0024, 8.0), "ppb/s", "upper estimate; none seen")
    line("  1.2 ppb/degC at 8 degC/min", slew_from_ramp(0.0012, 8.0), "ppb/s")
    line("  miniature OCXO 0.5 ppb/degC at its 1 degC/min limit", slew_from_ramp(0.0005, 1.0), "ppb/s")
    line("  miniature OCXO 2 ppb/degC at its 1 degC/min limit", slew_from_ramp(0.002, 1.0), "ppb/s")

    print("  u-blox UBX-20056846 Fig. 1, 13 crystal-based GNSS modules (plot):")
    line("    fall of 15 ppm between 0 and 60 degC", -15 / 60.0, "ppm/degC", "average over the span")
    line("    fall of 18 ppm between 0 and 60 degC", -18 / 60.0, "ppm/degC", "average over the span")
    line("    rise of 15 ppm between -40 and -10 degC", 15 / 30.0, "ppm/degC")
    line("    rise of 20 ppm between -40 and -10 degC", 20 / 30.0, "ppm/degC")
    line("    rise of 5 ppm between 70 and 85 degC", 5 / 15.0, "ppm/degC")
    line("    rise of 8 ppm between 70 and 85 degC", 8 / 15.0, "ppm/degC")
    line("    unit-to-unit spread at the cold-side peak, 11.5 to 17.5 ppm", 17.5 - 11.5, "ppm")

    # ------------------------------------------------------------------
    header("10. Per-device rates against the declared pairwise allowances")
    print("  ratio A = device rate / pairwise allowance (other end steady)")
    print("  ratio B = 2 x device rate / pairwise allowance (both ends, opposite sign)")
    evidence = [
        # label, per-device ppb/s, class key, condition index (0 steady, 1 HVAC, 2 rapid)
        ("XO lot slope 0.3 ppm/degC at 7 degC/h [derived]", slew_from_ramp(0.3, 7 / 60.0),
         "free-running crystal (PC/audio)", 0),
        ("LoRa module warm-up, mean over 20 min (plot)", ppb_s(600 / 1200.0, 868.1e6),
         "free-running crystal (PC/audio)", 0),
        ("LoRa module warm-up, first 5 min (plot)", ppb_s(400 / 300.0, 868.1e6),
         "free-running crystal (PC/audio)", 1),
        ("XO slope 0.3 ppm/degC at 1 degC/min [derived]", slew_from_ramp(0.3, 1.0),
         "free-running crystal (PC/audio)", 1),
        ("XO slope 0.7 ppm/degC at 1 degC/min [derived]", slew_from_ramp(0.7, 1.0),
         "free-running crystal (PC/audio)", 1),
        ("BLE phone under load, mean over 15 min", ppm(7000, 2.48e9) * 1000 / 900,
         "free-running crystal (PC/audio)", 2),
        ("ESP32-C3 warm-up, mean over 5 min (plot)", ppb_s(14e3 / 300.0, 2.44e9),
         "free-running crystal (PC/audio)", 2),
        ("cloud shading 1.6 degC/min, 0.2 ppm/degC [derived]", slew_from_ramp(0.2, 1.6),
         "free-running crystal (PC/audio)", 2),
        ("cloud shading 1.6 degC/min, 0.3 ppm/degC [derived]", slew_from_ramp(0.3, 1.6),
         "free-running crystal (PC/audio)", 2),
        ("cloud shading 1.6 degC/min, 1.0 ppm/degC [derived]", slew_from_ramp(1.0, 1.6),
         "free-running crystal (PC/audio)", 2),
        ("TR 45.820 idle assumption", 10.0, "free-running crystal (PC/audio)", 2),
        ("TR 45.820 transmit assumption", 25.0, "free-running crystal (PC/audio)", 2),
        ("XO start-up, room temperature, first 20 s (plot)", 2.5, "free-running crystal (PC/audio)", 1),
        ("XO start-up, cold extreme, first 10 s (plot)", (total - resid[10]) / 10.0,
         "free-running crystal (PC/audio)", 2),
        ("PA self-heating, first second (ST patent figure)", 125.0,
         "free-running crystal (PC/audio)", 2),
        ("PA self-heating, ~1 s transmission (ST patent text)", 150.0,
         "free-running crystal (PC/audio)", 2),
        ("NB-IoT worst-case assumption (Sony patent)", 600.0,
         "free-running crystal (PC/audio)", 2),
        ("cloud shading 1.6 degC/min, 0.3 ppm/degC [derived]", slew_from_ramp(0.3, 1.6),
         "cheap SSB/CB crystal", 2),
        ("cloud shading 1.6 degC/min, 1.0 ppm/degC [derived]", slew_from_ramp(1.0, 1.6),
         "cheap SSB/CB crystal", 2),
        ("PA self-heating, first second (ST patent figure)", 125.0, "cheap SSB/CB crystal", 2),
        ("TCXO 0.017 ppm/degC at 7 degC/h [derived]", slew_from_ramp(0.017, 7 / 60.0),
         "0.5 ppm TCXO transceiver", 0),
        ("TCXO 0.017 ppm/degC at 1 degC/min [derived]", slew_from_ramp(0.017, 1.0),
         "0.5 ppm TCXO transceiver", 1),
        ("TCXO 0.05 ppm/degC at 1 degC/min [derived]", slew_from_ramp(0.05, 1.0),
         "0.5 ppm TCXO transceiver", 1),
        ("TCXO 0.05 ppm/degC at 1.6 degC/min [derived]", slew_from_ramp(0.05, 1.6),
         "0.5 ppm TCXO transceiver", 2),
        ("TCXO beside PA, earlier review (upper reading only)", 21.9, "0.5 ppm TCXO transceiver", 2),
        ("free-running mini OCXO 0.5 ppb/degC, 1 degC/min [derived]", slew_from_ramp(0.0005, 1.0),
         "GPSDO, OCXO", 2),
        ("free-running mini OCXO 2 ppb/degC, 1 degC/min [derived]", slew_from_ramp(0.002, 1.0),
         "GPSDO, OCXO", 2),
    ]
    cond = ("steady", "HVAC", "rapid")
    for label, rate, cls, idx in evidence:
        allow = ALLOW[cls][idx]
        print(f"  {label:<55s} {rate:8.3g} ppb/s | {cls:<32s} {cond[idx]:<6s} "
              f"allow {allow:<7g} A={rate / allow:6.2f} B={2 * rate / allow:6.2f}")

    # ------------------------------------------------------------------
    header("11. Temperature ramp that just reaches each pairwise allowance (one end moving)")
    print("  ramp [degC/min] = allowance [ppb/s] * 60 / (1000 * slope [ppm/degC])")
    slopes = {
        "free-running crystal (PC/audio)": (0.2, 0.3, 0.7, 1.0),
        "cheap SSB/CB crystal": (0.2, 0.3, 0.7, 1.0),
        "0.5 ppm TCXO transceiver": (0.017, 0.05, 0.1),
        "GPSDO, OCXO": (0.0005, 0.002),
    }
    for cls, sl in slopes.items():
        for s in sl:
            cells = ", ".join(f"{cond[i]} {ALLOW[cls][i] * 60 / (1000 * s):.3g}" for i in range(3))
            print(f"  {cls:<32s} slope {s:<7g} ppm/degC -> {cells} degC/min")

    # ------------------------------------------------------------------
    header("12. Rates at a 30 MHz carrier (1 ppb/s = 0.03 Hz/s)")
    for label, r in (("TR 45.820 inactive, 10 ppb/s", 10.0), ("TR 45.820 active, 25 ppb/s", 25.0),
                     ("ST patent figure, 125 ppb/s", 125.0), ("ESP32-C3 warm-up mean, 19 ppb/s", 19.1),
                     ("XO start-up cold extreme, 37 ppb/s", 37.0),
                     ("LoRa module warm-up first 5 min, 1.5 ppb/s", 1.5)):
        line(label, r * 1e-9 * 30e6, "Hz/s")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Parameter sets and scenario tables for thermal_slew_model.py.

THEORETICAL. Each scenario is a stated temperature disturbance and each
reference a stated frequency-temperature law and thermal lag. The values span
what the reviews in ../../../../_ref/oscillator/Fable-5.2/reviews/ report;
README.md names the source of every one and says which are measured, which are
specification limits and which are assumptions with no measurement behind
them. Nothing is fitted to a device.

Run:  python3 -I thermal_slew_model.py      (which calls main() here)
"""
import csv
import os

import thermal_slew_model as m

# --------------------------------------------------------------------------
# Temperature disturbances.
#   key, tier, description, builder(base) -> (drive, duration), tau_e (s),
#   seconds discarded at the start (cycling scenarios only)
# `base` is the resonator's normal operating temperature. tau_e is the lag
# between the stated air or interior temperature and the board next to the
# resonator; the resonator's own lag tau_x belongs to the reference.
# Tiers follow the by-scenario table of review-thermal-environments.md.
# --------------------------------------------------------------------------

SCENARIOS = [
    # ---- moderate: stationary indoor or shaded use
    ("room-hvac", "moderate",
     "Room air under thermostat cycling, 1.3 °C peak to peak with a 20 min period; equipment in a case",
     lambda base: m.triangle_cycle(base, 1.3, 20.0), 600.0, 3 * 20 * 60.0),
    ("setback", "moderate",
     "Thermostat setback or recovery: room air +2 °C/h for 2 h",
     lambda base: m.ramp(base, 2.0 / 60.0, 120.0), 600.0),
    ("outdoor-shade", "moderate",
     "Outdoors in shade, diurnal change only: +3 °C/h for 3 h",
     lambda base: m.ramp(base, 3.0 / 60.0, 180.0), 600.0),
    ("pc-load-mild", "moderate",
     "Computer load or a neighbouring heat source: board rises 2 °C with a 25 min time constant",
     lambda base: m.exponential_rise(base, 2.0, 25.0), 0.0),
    # ---- severe: local disturbances, self-heating, vehicles, outdoor sun
    ("room-hvac-bare", "severe",
     "Bare board in room air under strong cycling, 3.7 °C peak to peak with a 15 min period",
     lambda base: m.triangle_cycle(base, 3.7, 15.0), 180.0, 3 * 15 * 60.0),
    ("local-step", "severe",
     "Vent airflow, heater, sun patch or open window: local air steps +10 °C; equipment in a case",
     lambda base: m.step(base, 10.0, settle_minutes=60.0), 600.0),
    ("pc-load", "severe",
     "Computer load step: board rises 5 °C with a 5 min time constant",
     lambda base: m.exponential_rise(base, 5.0, 5.0), 0.0),
    ("tx-sustained", "severe",
     "Start of sustained transmission: interior rises 25 °C with a 15 min time constant",
     lambda base: m.exponential_rise(base, 25.0, 15.0), 0.0),
    ("tx-duty", "severe",
     "Transmitting 2 min in every 10: interior driven 25 °C higher while transmitting, 15 min time constant",
     lambda base: m.duty_cycle(base, 25.0, 2.0, 8.0, 15.0), 0.0),
    ("vehicle-sun", "severe",
     "Parked vehicle in clear sun: cabin air +0.5 °C/min for 45 min",
     lambda base: m.ramp(base, 0.5, 45.0), 300.0),
    ("sun-cloud", "severe",
     "Small outdoor enclosure, sun and cloud alternating 10 min each: interior target swings 15 °C, 10 min time constant",
     lambda base: m.duty_cycle(base - 7.5, 15.0, 10.0, 10.0, 10.0), 0.0),
    ("vehicle-ac", "severe",
     "Vehicle air conditioning pull-down: cabin air −3 °C/min for 8 min",
     lambda base: m.ramp(base, -3.0, 8.0), 300.0),
    # ---- worst case: fast exposure, cold start, reference beside a heat source
    ("local-step-worst", "worst",
     "Local air steps +20 °C onto a thinly cased board",
     lambda base: m.step(base, 20.0), 180.0),
    ("power-up", "worst",
     "Cold switch-on of a compact device: board rises 11 °C to its operating temperature, 5 min time constant",
     lambda base: m.exponential_rise(base - 11.0, 11.0, 5.0), 0.0),
    ("vehicle-dash", "worst",
     "Object in direct sun in a parked vehicle: +2.5 °C/min for 10 min",
     lambda base: m.ramp(base, 2.5, 10.0), 180.0),
    ("vehicle-vent", "worst",
     "Device in the vent airflow when air conditioning starts: −5 °C/min for 5 min",
     lambda base: m.ramp(base, -5.0, 5.0), 120.0),
    ("carried", "worst",
     "Carried between environments 30 °C apart (step of −30 °C)",
     lambda base: m.step(base, -30.0), 180.0),
    ("beside-pa", "worst",
     "Reference beside a power amplifier or processor: board +9 °C/min for 1 min",
     lambda base: m.ramp(base, 9.0, 1.0, settle_minutes=10.0), 0.0),
]
TIERS = ("moderate", "severe", "worst")

# --------------------------------------------------------------------------
# References: id, label, static law, base temperature (°C), tau_x (s),
# a_dyn in ppb per (K/s).
# --------------------------------------------------------------------------

BASE = 35.0                 # interior of working equipment in a 20-25 °C room
AT_DYNAMIC_WALLS = -10000.0  # -1e-5 s/K, measured on 5 MHz fifth-overtone AT resonators
AT_DYNAMIC_TENTH = -1000.0   # one tenth of that: an ASSUMPTION for small blanks, unmeasured
DIP_SIGMA = 0.5             # °C; a dip about 2 °C wide


def resting_on_dip(law, height_ppb):
    """The law with an activity dip placed so that BASE sits on its steepest flank."""
    return m.with_dip(law, BASE + DIP_SIGMA, height_ppb, DIP_SIGMA)


FREE_RUNNING = [
    ("F1", "AT-cut crystal, favourable cut (a1 −0.1 ppm/K)", m.at_cut(-0.1), BASE, 60.0, 0.0),
    ("F2", "AT-cut crystal, a1 −0.3 ppm/K", m.at_cut(-0.3), BASE, 60.0, 0.0),
    ("F3", "AT-cut crystal, commodity lot value (a1 −0.7 ppm/K)", m.at_cut(-0.7), BASE, 60.0, 0.0),
    ("F4", "AT-cut crystal near what a ±50 ppm tolerance permits (a1 −1.5 ppm/K)", m.at_cut(-1.5), BASE, 60.0, 0.0),
    ("F5", "F3 in a fast package (resonator lag 15 s)", m.at_cut(-0.7), BASE, 15.0, 0.0),
    ("F6", "F3 in a slow package (resonator lag 180 s)", m.at_cut(-0.7), BASE, 180.0, 0.0),
    ("F7", "F3 with a thermal-transient term of −1e-6 s/K (assumed)", m.at_cut(-0.7), BASE, 60.0, AT_DYNAMIC_TENTH),
    ("F8", "F3 with a thermal-transient term of −1e-5 s/K (large overtone resonators)", m.at_cut(-0.7), BASE, 60.0, AT_DYNAMIC_WALLS),
    ("F9", "F1 with a thermal-transient term of −1e-5 s/K", m.at_cut(-0.1), BASE, 60.0, AT_DYNAMIC_WALLS),
    ("F10", "F1 in a fast package (15 s) with a thermal-transient term of −1e-5 s/K", m.at_cut(-0.1), BASE, 15.0, AT_DYNAMIC_WALLS),
    ("F11", "F3 resting on the flank of a 1.0 ppm activity dip", resting_on_dip(m.at_cut(-0.7), 1000.0), BASE, 60.0, 0.0),
    ("F12", "F3 resting on the flank of a 2.6 ppm activity dip", resting_on_dip(m.at_cut(-0.7), 2600.0), BASE, 60.0, 0.0),
    ("F13", "32.768 kHz tuning fork at its turnover (25 °C)", m.tuning_fork(), 25.0, 30.0, 0.0),
    ("F14", "32.768 kHz tuning fork at 35 °C", m.tuning_fork(), 35.0, 30.0, 0.0),
    ("F15", "32.768 kHz tuning fork at 45 °C", m.tuning_fork(), 45.0, 30.0, 0.0),
    ("F16", "32.768 kHz tuning fork at 55 °C", m.tuning_fork(), 55.0, 30.0, 0.0),
    ("F17", "Ceramic resonator (−10 ppm/K)", m.linear(-10000.0), BASE, 60.0, 0.0),
]

# Compensated references. A TCXO's residual is summarised by a local slope.
# Its transient error is modelled as the uncompensated crystal slope times the
# temperature difference between crystal and sensor, which for a ramp is
# (lag) * dT/dt. That is the a_dyn column: crystal slope (ppb/K) * lag (s).
CRYSTAL_IN_TCXO = -500.0    # ppb/K, uncompensated slope of the crystal inside
COMPENSATED = [
    ("C1", "Quartz TCXO, residual 20 ppb/K, crystal 5 s behind its sensor", m.linear(20.0), BASE, 30.0, CRYSTAL_IN_TCXO * 5.0),
    ("C2", "Quartz TCXO, residual 50 ppb/K, crystal 10 s behind its sensor", m.linear(50.0), BASE, 30.0, CRYSTAL_IN_TCXO * 10.0),
    ("C3", "Quartz TCXO at a 100 ppb/K slope limit, crystal 25 s behind its sensor", m.linear(100.0), BASE, 30.0, CRYSTAL_IN_TCXO * 25.0),
    ("C4", "Quartz TCXO at a steep spot (1 ppm/K locally), crystal 25 s behind its sensor", m.linear(1000.0), BASE, 30.0, CRYSTAL_IN_TCXO * 25.0),
    ("C5", "MEMS TCXO, 5 ppb/K, no lag term", m.linear(5.0), BASE, 10.0, 0.0),
    ("C6", "Miniature OCXO, 2 ppb/K, lag 120 s", m.linear(2.0), BASE, 120.0, 0.0),
    ("C7", "Single-oven OCXO, 0.5 ppb/K, lag 300 s", m.linear(0.5), BASE, 300.0, 0.0),
    ("C8", "High-grade OCXO, 0.01 ppb/K, lag 600 s", m.linear(0.01), BASE, 600.0, 0.0),
]

# Disciplined references: the same local oscillators inside a loop. Last two
# columns: loop time in seconds and loop kind. "phase" is a critically damped
# type-II phase-locked loop (time = 1/omega_n); "frequency" is a first-order
# frequency-locked loop (time = its time constant).
DISCIPLINED = [
    ("D1", "Crystal (as F3), phase-locked, 2 s", m.at_cut(-0.7), BASE, 60.0, 0.0, 2.0, "phase"),
    ("D2", "Crystal (as F3), phase-locked, 10 s", m.at_cut(-0.7), BASE, 60.0, 0.0, 10.0, "phase"),
    ("D3", "Crystal (as F3), phase-locked, 30 s", m.at_cut(-0.7), BASE, 60.0, 0.0, 30.0, "phase"),
    ("D4", "TCXO (as C2), phase-locked, 10 s", m.linear(50.0), BASE, 30.0, CRYSTAL_IN_TCXO * 10.0, 10.0, "phase"),
    ("D5", "TCXO (as C2), phase-locked, 60 s", m.linear(50.0), BASE, 30.0, CRYSTAL_IN_TCXO * 10.0, 60.0, "phase"),
    ("D6", "TCXO (as C3), phase-locked, 60 s", m.linear(100.0), BASE, 30.0, CRYSTAL_IN_TCXO * 25.0, 60.0, "phase"),
    ("D7", "TCXO (as C2), phase-locked, 300 s", m.linear(50.0), BASE, 30.0, CRYSTAL_IN_TCXO * 10.0, 300.0, "phase"),
    ("D8", "Miniature OCXO (as C6), phase-locked, 100 s", m.linear(2.0), BASE, 120.0, 0.0, 100.0, "phase"),
    ("D9", "OCXO (as C7), phase-locked, 100 s", m.linear(0.5), BASE, 300.0, 0.0, 100.0, "phase"),
    ("D10", "OCXO (as C7), phase-locked, 1000 s", m.linear(0.5), BASE, 300.0, 0.0, 1000.0, "phase"),
    ("D11", "High-grade OCXO (as C8), phase-locked, 1000 s", m.linear(0.01), BASE, 600.0, 0.0, 1000.0, "phase"),
    ("D12", "Crystal (as F3), frequency-locked, 10 s", m.at_cut(-0.7), BASE, 60.0, 0.0, 10.0, "frequency"),
    ("D13", "Crystal (as F3), frequency-locked, 60 s", m.at_cut(-0.7), BASE, 60.0, 0.0, 60.0, "frequency"),
    ("D14", "TCXO (as C2), frequency-locked, 30 s", m.linear(50.0), BASE, 30.0, CRYSTAL_IN_TCXO * 10.0, 30.0, "frequency"),
    ("D15", "TCXO (as C2), frequency-locked, 300 s", m.linear(50.0), BASE, 30.0, CRYSTAL_IN_TCXO * 10.0, 300.0, "frequency"),
    ("D16", "OCXO (as C7), frequency-locked, 300 s", m.linear(0.5), BASE, 300.0, 0.0, 300.0, "frequency"),
]


def build(references):
    cases = []
    for reference in references:
        ident, label, law, base, tau_x, a_dyn = reference[:6]
        loop = reference[6] if len(reference) > 6 else None
        loop_kind = reference[7] if len(reference) > 7 else None
        for key, tier, description, builder, tau_e, *rest in SCENARIOS:
            drive, duration = builder(base)
            cases.append({"id": ident, "label": label, "scenario": key, "tier": tier, "law": law,
                          "drive": drive, "duration": duration, "tau_x": tau_x, "tau_e": tau_e,
                          "a_dyn": a_dyn, "loop": loop, "loop_kind": loop_kind,
                          "skip": rest[0] if rest else 0.0})
    return cases


def legend(references, title):
    lines = [f"### {title}\n", "| Id | Reference |", "| --- | --- |"]
    lines += [f"| {reference[0]} | {reference[1]} |" for reference in references]
    lines.append("")
    return lines


def matrix(rows, references, title, note, value):
    """Scenarios down, references across; `value(spans, peak)` picks the cell."""
    ids = [reference[0] for reference in references]
    cells = {(case["id"], case["scenario"]): value(spans, peak) for case, spans, peak in rows}
    lines = [f"### {title}\n", note, "",
             "| Scenario | Tier | " + " | ".join(ids) + " |",
             "| --- | --- | " + " | ".join("---:" for _ in ids) + " |"]
    for key, tier, *_ in SCENARIOS:
        lines.append(f"| {key} | {tier} | " + " | ".join(m.fmt(cells[(ident, key)]) for ident in ids) + " |")
    lines.append("")
    return lines


def tier_summary(rows, references, title, note, value, unit):
    """Largest value in each tier for each reference, with the scenario that gave it."""
    best = {}
    for case, spans, peak in rows:
        slot = (case["id"], case["tier"])
        candidate = value(spans, peak)
        if slot not in best or candidate > best[slot][0]:
            best[slot] = (candidate, case["scenario"])
    lines = [f"### {title}\n", note, "",
             "| Id | Reference | " + " | ".join(f"{tier} ({unit})" for tier in TIERS) + " |",
             "| --- | --- | " + " | ".join("---:" for _ in TIERS) + " |"]
    for reference in references:
        ident = reference[0]
        lines.append(f"| {ident} | {reference[1]} | "
                     + " | ".join(f"{m.fmt(best[(ident, tier)][0])} ({best[(ident, tier)][1]})" for tier in TIERS) + " |")
    lines.append("")
    return lines


def section(rows, references, heading, preface):
    out = [f"## {heading}\n", preface, ""]
    out += legend(references, "References")
    out += tier_summary(rows, references, "Largest rate over 10 s in each tier",
                        "The largest ten-second secant rate found in any scenario of the tier, and the scenario.",
                        lambda spans, peak: spans[10.0] / 10.0, "ppb/s")
    out += tier_summary(rows, references, "Largest excursion over 300 s in each tier",
                        "The largest change between two instants 300 s apart.",
                        lambda spans, peak: spans[300.0], "ppb")
    out += matrix(rows, references, "Rate over 1 s (ppb/s)",
                  "Close to the instantaneous slew; this is what a rate-only (Lipschitz) bound must cover.",
                  lambda spans, peak: spans[1.0])
    out += matrix(rows, references, "Rate over 10 s (ppb/s)", "Ten-second secant rate.",
                  lambda spans, peak: spans[10.0] / 10.0)
    out += matrix(rows, references, "Rate over 100 s (ppb/s)",
                  "What a measurement averaged over 100 s (about one WSPR transmission) would report.",
                  lambda spans, peak: spans[100.0] / 100.0)
    out += matrix(rows, references, "Excursion over 1000 s (ppb)",
                  "The largest change between two instants 1000 s apart. A dash means the run is shorter than 1000 s.",
                  lambda spans, peak: spans[1000.0])
    out += matrix(rows, references, "Peak departure (ppb)",
                  "Free-running and compensated: largest departure from the frequency at the start of the run. "
                  "Disciplined: largest departure from the frequency the loop steers to.",
                  lambda spans, peak: peak)
    return out


def write_csv(groups):
    path = os.path.join(m.HERE, "results", "thermal_slew_cases.csv")
    with open(path, "w", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(["group", "id", "reference", "scenario", "tier", "loop_time_s"]
                        + [f"excursion_{int(w)}s_ppb" for w in m.WINDOWS] + ["peak_departure_ppb"])
        for group, rows in groups:
            for case, spans, peak in rows:
                writer.writerow([group, case["id"], case["label"], case["scenario"], case["tier"], case["loop"] or ""]
                                + ["" if spans[w] is None else f"{spans[w]:.6g}" for w in m.WINDOWS] + [f"{peak:.6g}"])
    print("wrote", path)


def main():
    out = ["# Thermal slew model: results\n",
           "THEORETICAL. Generated by `thermal_slew_model.py` with the parameter sets in `cases.py`. "
           "Every number follows from stated assumptions and none is a measurement of a device; read "
           "[the assumptions and their sources](../README.md) first. Rates are for ONE reference. "
           "Two stations are in different environments and can move in opposite directions, so a pairwise "
           "bound is the sum of two entries, not a difference.\n",
           "The excursion over every window (1, 10, 30, 100, 300 and 1000 s) for every case is in "
           "`thermal_slew_cases.csv`.\n",
           "## Scenarios\n",
           "| Key | Tier | Disturbance | Lag to the board (s) |", "| --- | --- | --- | ---: |"]
    for key, tier, description, _, tau_e, *_rest in SCENARIOS:
        out.append(f"| {key} | {tier} | {description} | {int(tau_e)} |")
    out.append("")

    out += ["## Static slope of an AT-cut crystal\n",
            "Slope in ppm/K at several temperatures for a range of first-order coefficients "
            f"(cubic coefficient {m.AT_CUBIC_PPB / 1000:.6f} ppm/K³ about {m.AT_INFLECTION_C} °C), and the "
            "total span of the curve over two temperature ranges. A crystal sold as ±X ppm over a range "
            "needs a span of at most 2X there. The table shows how weakly that limits the slope: a span "
            "of 100 ppm over 0–50 °C (±50 ppm) still allows about 2 ppm/K at room temperature.\n"]
    out += m.at_slope_table()
    out.append("")
    out += ["Tuning fork (−0.034 ppm/K² about 25 °C): slope "
            + ", ".join(f"{-0.068 * (t - 25):+.2f} ppm/K at {t} °C" for t in (0, 10, 30, 40, 50, 60)) + ".\n"]

    free = m.run_cases(build(FREE_RUNNING))
    out += section(free, FREE_RUNNING, "Free-running references",
                   "Uncompensated resonators. F5–F12 vary one assumption at a time: package lag, the "
                   "thermal-transient term (on a steep and on a shallow crystal), and an activity dip. "
                   "F13–F17 are time bases that a clock labelled only by a ppm tolerance may contain "
                   "instead of an AT-cut crystal.")
    compensated = m.run_cases(build(COMPENSATED))
    out += section(compensated, COMPENSATED, "Compensated and ovenised references",
                   "Quartz TCXO rows include the modelled sensor-lag transient. Hysteresis (up to 0.6 ppm in "
                   "one datasheet), compensation steps and micro-jumps are NOT modelled. OCXO rows carry the "
                   "residual slope only; airflow steps and warm-up are not modelled.")
    locked = m.run_cases(build(DISCIPLINED))
    out += section(locked, DISCIPLINED, "Disciplined references (thermal part only)",
                   "The local oscillator's thermal disturbance after the loop: a critically damped type-II "
                   "phase-locked loop (D1–D11), which follows a steady ramp and passes only changes of ramp "
                   "rate, or a first-order frequency-locked loop (D12–D16), which leaves a standing error of "
                   "ramp rate times loop time. "
                   "GPS timing noise injected by the loop, correction quantisation, receiver sawtooth and "
                   "holdover are NOT included; measured locked units are dominated by those at 1–100 s "
                   "(see review-gpsdo-locked-behaviour.md). These tables answer one question only: how much "
                   "of a thermal disturbance a loop of a given speed lets through. The peak-departure table "
                   "is the one to compare with a locked-offset envelope of ±0.1 ppb for a pair.")
    m.write("thermal_slew.md", out)
    write_csv([("free-running", free), ("compensated", compensated), ("disciplined", locked)])


if __name__ == "__main__":
    main()

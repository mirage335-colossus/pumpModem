#!/usr/bin/env python3
"""Arithmetic behind the note "The planner's slew allowances against the evidence".

THEORETICAL / DERIVED. Nothing here is a measurement. It converts between a
temperature rate at the resonator, a local frequency-temperature slope and a
fractional-frequency rate, and it sums pairs of single-reference figures from
the theoretical thermal model in ../thermal-slew/results/thermal_slew_cases.csv.

Assumptions: static slope only (no sensor lag, no thermal-transient term, no
steps); the two ends of a link move in opposite senses, so a pair is the sum
of two single-reference figures.

Run: python3 -I allowance_conversions.py > allowance_conversions.out.txt
"""
import csv
import os

HERE = os.path.dirname(os.path.abspath(__file__))
CASES = os.path.join(HERE, "..", "thermal-slew", "results", "thermal_slew_cases.csv")

# Planner table as read from src/matrix/link_plan.cpp and src/tuning_presets.cpp
# on 12 December 2026: (class, pairwise ppm, ((percent, seconds) x 3)).
PLANNER = (
    ("crystal", 100.0, ((1, 300), (4, 300), (20, 300))),
    ("cb-ssb", 40.0, ((2, 300), (10, 300), (20, 300))),
    ("ic-7100", 1.0, ((10, 300), (30, 300), (50, 60))),
    ("gpsdo-xo", 1e-4, ((100, 15), (100, 1), (100, 0.25))),
    ("gpsdo-tcxo", 1e-4, ((100, 30), (100, 2), (100, 0.5))),
    ("gpsdo-ocxo", 1e-4, ((100, 60), (100, 10), (100, 2))),
)
ENVIRONMENTS = ("steady_room", "indoor_hvac", "rapid_thermal")


def ppb_per_s(slope_ppm_per_c, rate_c_per_min):
    return slope_ppm_per_c * 1000.0 * rate_c_per_min / 60.0


def fmt(value):
    return f"{value:.3g}"


def planner_rates():
    print("1. Planner allowances as rates (pairwise)")
    print("class        ppm    " + "  ".join(f"{e:>14}" for e in ENVIRONMENTS) + "   (ppb/s)")
    rates = {}
    for name, ppm, cells in PLANNER:
        row = [ppm * 1000.0 * pct / 100.0 / sec for pct, sec in cells]
        rates[name] = row
        print(f"{name:<12} {ppm:<6g} " + "  ".join(f"{fmt(v):>14}" for v in row))
    print()
    print("   Same, as Hz/s at 28 MHz (rate x 0.028)")
    for name, row in rates.items():
        print(f"{name:<12}        " + "  ".join(f"{fmt(v * 0.028):>14}" for v in row))
    print()
    return rates


def implied_temperature_rates(rates):
    print("2. Resonator temperature rate (deg C/min) at which a pair reaches each allowance,")
    print("   both ends moving oppositely at the same rate: allowance / (2 x slope)")
    cases = (
        ("crystal", "AT crystal 0.3 ppm/C", 0.3),
        ("crystal", "AT crystal 0.7 ppm/C (commodity lot)", 0.7),
        ("crystal", "AT crystal 1.5 ppm/C (steep)", 1.5),
        ("crystal", "tuning fork 20 C from turnover, 1.36 ppm/C", 1.36),
        ("cb-ssb", "CB slope 0.676 ppm/C (one type-approval report)", 0.676),
        ("cb-ssb", "AT crystal 1.5 ppm/C (steep)", 1.5),
        ("ic-7100", "TCXO 20 ppb/C", 0.02),
        ("ic-7100", "TCXO 50 ppb/C", 0.05),
        ("ic-7100", "TCXO 100 ppb/C", 0.1),
    )
    for name, label, slope in cases:
        row = [r * 60.0 / 1000.0 / (2.0 * slope) for r in rates[name]]
        print(f"{name:<8} {label:<46} " + "  ".join(f"{fmt(v):>8}" for v in row))
    print()


def condition_table():
    print("3. Single-reference rate (ppb/s) = slope x temperature rate, static slope only")
    conditions = (
        ("HVAC cycling, cased equipment (env. row 1)", (0.02, 0.07), (0.1, 0.18), (0.3,)),
        ("Setback or recovery (row 2)", (0.03, 0.04), (0.07,), (0.5,)),
        ("Local disturbance: vent, heater, sun patch (row 3)", (0.5,), (1.0, 2.0), (3.0, 7.0)),
        ("PC or laptop load, fan, power state (row 5)", (0.05, 0.15), (0.3, 1.0), (1.0, 2.0)),
        ("Own transmitter, radio equipment (rows 6-7)", (), (1.3, 2.5), (9.0, 30.0)),
        ("Parked vehicle (row 8)", (0.15, 0.35), (0.4, 0.7), (1.4, 3.8)),
        ("Vehicle air conditioning (row 9)", (1.0,), (2.0, 4.0), (5.0,)),
        ("Outdoors in shade, diurnal (row 11)", (0.03, 0.05), (0.07,), ()),
        ("Outdoors in steady sun (row 12)", (0.10,), (0.13,), ()),
        ("Sun, cloud and shade transitions (row 13)", (0.5,), (1.0,), (2.0,)),
        ("Carried between environments (row 15)", (2.0,), (3.0, 10.0), (18.0, 23.0)),
    )
    slopes = (("AT 0.7 ppm/C", 0.7), ("AT 1.5 ppm/C", 1.5), ("TCXO 50 ppb/C", 0.05), ("TCXO 100 ppb/C", 0.1))
    for label, slope in slopes:
        print(f"   {label}")
        for name, moderate, severe, worst in conditions:
            cells = []
            for tier in (moderate, severe, worst):
                if not tier:
                    cells.append("-")
                else:
                    values = [fmt(ppb_per_s(slope, r)) for r in tier]
                    cells.append("-".join(values) if len(values) > 1 else values[0])
            print(f"     {name:<52} " + " | ".join(f"{c:>12}" for c in cells))
    print()


def model_pairs():
    print("4. Pairs from the theoretical thermal model: twice the single-reference 10 s rate (ppb/s)")
    with open(CASES, newline="") as handle:
        rows = list(csv.DictReader(handle))
    table = {(r["id"], r["scenario"]): float(r["excursion_10s_ppb"]) / 10.0 for r in rows}
    tiers = {}
    for r in rows:
        tiers.setdefault(r["scenario"], r["tier"])
    names = {r["id"]: r["reference"] for r in rows}
    ids = ("F1", "F3", "F4", "F15", "C1", "C2", "C3", "C5")
    for ident in ids:
        print(f"   {ident}: {names[ident]}")
    print("   scenario             tier      " + " ".join(f"{i:>8}" for i in ids))
    for scenario, tier in tiers.items():
        print(f"   {scenario:<20} {tier:<9} " + " ".join(f"{fmt(2.0 * table[(i, scenario)]):>8}" for i in ids))
    print()
    print("   Largest pair figure per tier")
    for tier in ("moderate", "severe", "worst"):
        cells = []
        for ident in ids:
            best = max(table[(ident, s)] for s, t in tiers.items() if t == tier)
            cells.append(f"{fmt(2.0 * best):>8}")
        print(f"   {tier:<30} " + " ".join(cells))
    print()


def measured_pairs():
    print("5. Pairs from measured single-unit figures (twice the single-unit rate, ppb/s)")
    items = (
        ("Server or desktop, settled, largest (0.14 over 1 h)", 0.14),
        ("Warm dongle daily cycle (0.36, sinusoid model of +/-5 ppm)", 0.36),
        ("Server-room HVAC bump, upper bracket (1.6)", 1.6),
        ("Laptop audio clock under a fan (0.83 over 30 min)", 0.83),
        ("PC load change, upper bracket (1.8)", 1.8),
        ("RTL-SDR cold start (13.3 over 5 min)", 13.3),
        ("Plain-crystal HF kit, warm-up (3.0 over 12 min)", 3.0),
        ("Plain-crystal HF kit, 5 W duty cycling (2.0 over 35 min)", 2.0),
        ("TCXO transceiver settled (0.05)", 0.05),
        ("TCXO transceiver warm-up (0.27 over 60 s)", 0.27),
        ("TCXO transceiver key-down (1.57 over 30 s)", 1.57),
        ("TCXO transceiver fan transition (1.13 over 15 s)", 1.13),
    )
    for label, value in items:
        print(f"   {label:<60} {fmt(2.0 * value):>6}")
    print()
    print("   Five-minute excursion, IC-705 key-down: 203 ppb for one radio;")
    print("   planner 'steady room' pair allowance over five minutes: 100 ppb; 'indoor HVAC': 300 ppb")
    print()


def baseband_scale():
    print("6. What a rate means at the carrier and at audio (Hz/s = ppb/s x 1e-9 x frequency)")
    for rate in (0.33, 1.0, 3.3, 13.0, 27.0, 67.0):
        cells = [f"{fmt(rate * 1e-9 * f):>10}" for f in (1500.0, 3.5e6, 14e6, 27.2e6, 144e6, 432e6)]
        print(f"   {rate:>5} ppb/s: " + " ".join(cells) + "   (1.5 kHz, 3.5, 14, 27.2, 144, 432 MHz)")
    print()


def main():
    rates = planner_rates()
    implied_temperature_rates(rates)
    condition_table()
    model_pairs()
    measured_pairs()
    baseband_scale()


if __name__ == "__main__":
    main()

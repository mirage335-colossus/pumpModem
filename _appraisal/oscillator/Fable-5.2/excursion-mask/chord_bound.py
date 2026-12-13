#!/usr/bin/env python3
"""Theoretical calculation: chord-departure bound from an excursion-versus-window mask.

THEORETICAL. No device is measured here. The calculation asks how far a
frequency trajectory can depart from the straight line (chord) joining its
values at the two ends of a word, when all that is declared about the
trajectory is an excursion mask

    |f(t + tau) - f(t)| <= E(tau)      for every t and every tau >= 0.

Result. For a word of duration T and a point at fraction u of the way through,

    f(t) - chord(t) = (1 - u) [f(t) - f(0)] - u [f(T) - f(t)],   t = u T,

so

    |f(t) - chord(t)| <= (1 - u) E(u T) + u E((1 - u) T).                  (1)

A single rate limit S is the mask E(tau) = S tau, for which (1) gives the
familiar 2 S T u (1 - u), at most S T / 2. A mask that rises more slowly at
long windows (a thermal cycle of limited amplitude, a locked reference inside
an envelope) gives a smaller bound for long words without loosening anything
for short ones. A mask with a step allowance, E(tau) = J + S tau, shows what
a jump costs: up to J at mid-word.

For a constant-frequency trial placed at the word's mid-point value the
corresponding bound is  |f(t) - f(T/2)| <= E(T/2).                         (2)

A different declaration bounds how fast the rate itself can change,
|f''(t)| <= C (a curvature limit). The chord removes any constant rate, and

    |f(t) - chord(t)| <= C T^2 u (1 - u) / 2,   at most C T^2 / 8.          (3)

(3) grows as T^2 where (1) grows as T, so it is far tighter for short words on
a smooth trajectory, and useless on one with steps, where C is unbounded. On
samples one second apart the same statement holds exactly with C the largest
second difference.

The program
  1. checks (1), (2) and (3) numerically on varied trajectories, each against its
     own empirical mask, which every trajectory satisfies by definition;
  2. takes trajectories from the theoretical thermal model in ../thermal-slew
     and compares, for several word lengths, the true largest chord departure
     with the single-rate bound, the mask bound and the curvature bound.

Run:  python3 -I chord_bound.py        (writes results/chord_bound.md)
"""
import math
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "thermal-slew"))
import thermal_slew_model as m   # noqa: E402
import cases                     # noqa: E402

STEP = 1.0                                        # seconds between samples used here
WORDS = (4, 10, 30, 100, 300, 1000)               # word durations, s (even, so the mid-point is a sample)


def empirical_mask(values):
    """E[k] = max |f[i + k] - f[i]| for every lag k (in samples), made non-decreasing.

    The running maximum keeps the mask valid (it is still an upper bound) and
    makes it monotone, as a declared mask would be.
    """
    longest = min(len(values) - 1, max(WORDS))
    mask = [0.0] * (longest + 1)
    for lag in range(1, longest + 1):
        best = 0.0
        for index in range(len(values) - lag):
            change = abs(values[index + lag] - values[index])
            if change > best:
                best = change
        mask[lag] = max(best, mask[lag - 1])
    return mask


def mask_bound(mask, word):
    """Largest value over u of (1 - u) E(uT) + u E((1 - u)T), on the sample grid."""
    return max((1.0 - k / word) * mask[k] + (k / word) * mask[word - k] for k in range(word + 1))


def curvature(values):
    """Largest second difference, per STEP squared."""
    return max(abs(values[i + 1] - 2.0 * values[i] + values[i - 1]) for i in range(1, len(values) - 1)) / STEP ** 2


def true_departures(values, word, stride):
    """Largest |f - chord| and largest |f - f(mid)| over words of the given length."""
    chord_worst = mid_worst = 0.0
    for start in range(0, len(values) - word, stride):
        first, last = values[start], values[start + word]
        middle = values[start + word // 2]
        for k in range(word + 1):
            value = values[start + k]
            departure = abs(value - first - (last - first) * k / word)
            if departure > chord_worst:
                chord_worst = departure
            if abs(value - middle) > mid_worst:
                mid_worst = abs(value - middle)
    return chord_worst, mid_worst


def decimate(values):
    return values[::int(round(STEP / m.DT))]


def model_trajectory(reference_id, scenario_key):
    table = {r[0]: r for r in cases.FREE_RUNNING + cases.COMPENSATED + cases.DISCIPLINED}
    reference = table[reference_id]
    case = [c for c in cases.build([reference]) if c["scenario"] == scenario_key][0]
    values = m.trajectory(case["law"], case["drive"], case["duration"], case["tau_x"], case["tau_e"], case["a_dyn"])
    if case["loop"]:
        values = (m.frequency_locked(values, case["loop"]) if case["loop_kind"] == "frequency"
                  else m.disciplined(values, case["loop"]))
    values = values[int(case["skip"] / m.DT):]
    return decimate(values), reference[1]


def synthetic(kind, seed):
    rng = random.Random(seed)
    n = 4000
    if kind == "random walk":
        out, value = [], 0.0
        for _ in range(n):
            value += rng.gauss(0.0, 1.0)
            out.append(value)
        return out
    if kind == "sinusoid with steps":
        out, offset = [], 0.0
        for index in range(n):
            if rng.random() < 0.002:
                offset += rng.choice((-1.0, 1.0)) * 20.0
            out.append(50.0 * math.sin(2 * math.pi * index / 700.0) + offset)
        return out
    if kind == "white noise":
        return [rng.gauss(0.0, 1.0) for _ in range(n)]
    out, value, rate = [], 0.0, 0.0            # rate-limited wander with reversals
    for _ in range(n):
        if rng.random() < 0.01:
            rate = rng.uniform(-1.0, 1.0)
        value += rate
        out.append(value)
    return out


def main():
    out = ["# Chord departure from an excursion mask: results\n",
           "THEORETICAL. Generated by `chord_bound.py`; read [the statement and its limits](../README.md) first. "
           "Frequencies are in ppb (the synthetic checks are in arbitrary units).\n",
           "## Check of the inequality\n",
           "Each trajectory is tested against its own empirical mask. `Tightest ratio` is the largest value of "
           "(true departure) / (bound) over the word lengths tried; it must not exceed 1.\n",
           "| Trajectory | Words tested (s) | Tightest ratio, chord (1) | Tightest ratio, mid-point (2) | Tightest ratio, curvature (3) |",
           "| --- | --- | ---: | ---: | ---: |"]
    failures = 0
    tests = [(kind, synthetic(kind, seed)) for seed, kind in
             enumerate(("random walk", "sinusoid with steps", "white noise", "rate-limited wander with reversals"))]
    model_cases = [("F3", "room-hvac"), ("F3", "tx-duty"), ("F3", "vehicle-ac"), ("F3", "carried"),
                   ("F12", "room-hvac-bare"), ("C2", "tx-duty"), ("D5", "room-hvac"), ("D13", "room-hvac")]
    model = []
    for reference_id, scenario in model_cases:
        values, label = model_trajectory(reference_id, scenario)
        model.append((reference_id, scenario, label, values))
        tests.append((f"model {reference_id}, {scenario}", values))
    prepared = {}
    for name, values in tests:
        mask = empirical_mask(values)
        bend = curvature(values)
        chord_ratio = mid_ratio = bend_ratio = 0.0
        rows = []
        for word in WORDS:
            if word >= len(values) - 1:
                continue
            stride = max(1, word // 20)
            chord_true, mid_true = true_departures(values, word, stride)
            bound = mask_bound(mask, word)
            mid_bound = mask[word - word // 2]
            bend_bound = bend * (word * STEP) ** 2 / 8.0
            rows.append((word, chord_true, bound, mid_true, mid_bound, mask[1], bend_bound))
            if bound > 0:
                chord_ratio = max(chord_ratio, chord_true / bound)
            if bend_bound > 0:
                bend_ratio = max(bend_ratio, chord_true / bend_bound)
            if mid_bound > 0:
                mid_ratio = max(mid_ratio, mid_true / mid_bound)
        prepared[name] = rows
        failures += chord_ratio > 1.0 + 1e-9 or mid_ratio > 1.0 + 1e-9 or bend_ratio > 1.0 + 1e-9
        out.append(f"| {name} | {', '.join(str(r[0]) for r in rows)} | {chord_ratio:.3f} | {mid_ratio:.3f} | {bend_ratio:.3f} |")
    out += ["", f"Violations found: {failures}.\n",
            "## Three declarations compared on modelled thermal trajectories\n",
            "For each trajectory the single rate `S` is its largest one-second change, the mask is its own "
            "empirical excursion mask, and the curvature `C` is its largest second difference. `True` is the "
            "largest departure from the chord that actually occurs over all words of that length. A declared "
            "mask or curvature would be looser than the trajectory's own, so those columns are the best case "
            "for each approach. These trajectories are smooth by construction: they contain no steps, jumps or "
            "noise, all of which defeat a curvature limit.\n"]
    for reference_id, scenario, label, values in model:
        rows = prepared[f"model {reference_id}, {scenario}"]
        out += [f"### {reference_id} ({label}), scenario `{scenario}`\n",
                f"Largest one-second rate S: {m.fmt(rows[0][5])} ppb/s. Largest curvature C: "
                f"{m.fmt(rows[0][6] * 8.0 / rows[0][0] ** 2)} ppb/s².\n",
                "| Word (s) | True chord departure (ppb) | Single-rate bound S·T/2 (ppb) | Mask bound (ppb) | Curvature bound C·T²/8 (ppb) | Single-rate ÷ best of mask and curvature |",
                "| ---: | ---: | ---: | ---: | ---: | ---: |"]
        for word, chord_true, bound, _, _, rate, bend_bound in rows:
            single = rate * word / 2.0
            best = min(bound, bend_bound)
            out.append(f"| {word} | {m.fmt(chord_true)} | {m.fmt(single)} | {m.fmt(bound)} | {m.fmt(bend_bound)} | "
                       f"{single / best if best else float('nan'):.1f} |")
        out.append("")
    os.makedirs(os.path.join(HERE, "results"), exist_ok=True)
    path = os.path.join(HERE, "results", "chord_bound.md")
    with open(path, "w") as handle:
        handle.write("\n".join(out) + "\n")
    print("wrote", path)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())

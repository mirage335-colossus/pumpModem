#!/usr/bin/env python3
"""Check and summarize the measured SO-131 brackets. No waveform processing."""

import csv
import math
import statistics
import sys
from collections import defaultdict
from pathlib import Path


def read_brackets(path):
    groups = defaultdict(dict)
    with path.open(newline="", encoding="utf-8") as stream:
        for row in csv.DictReader(stream, delimiter="\t"):
            source, case = row["source"], row["case"]
            words, offset = int(row["words"]), float(row["shift_Hz"])
            start = int(row["field_start"])
            if words > 1 and case == "selected" and offset == 125:
                case = "fixed"
            group = (source, words, case, start)
            key = int(row["sequence"]), int(row["seed"])
            low, high = float(row["lower_dB"]), float(row["upper_dB"])
            step = .5 if source == "synthetic" and words == 1 else 1.
            if key in groups[group] or high - low != step or not math.isfinite(offset):
                raise ValueError(f"Invalid or duplicate bracket {group} {key}")
            groups[group][key] = (low + high) / 2
    if sum(map(len, groups.values())) != 240:
        raise ValueError("Expected 240 unique brackets")
    return groups


def main(path):
    data = read_brackets(path)
    used = set()

    def compare(label, words, left, right, n, expected, field_start=0):
        # Field gains increase tolerable noise. Synthetic losses increase
        # required C/N0. The reference recording retains its original timing.
        source = "field" if field_start else "synthetic"
        ref_start = 43928 if field_start else 0
        a = data[source, words, left, field_start]
        b = data[source, words, right, ref_start]
        common = a.keys() & b.keys()
        if len(common) != n:
            raise ValueError(f"{label} has {len(common)} pairs, expected {n}")
        values = [a[k] - b[k] for k in common]
        for k in common:
            used.add((source, words, left, field_start, k))
            used.add((source, words, right, ref_start, k))
        mean = statistics.mean(values)
        if mean != expected:
            raise ValueError(f"{label} changed from {expected} to {mean} dB")
        print(f"{label:<46} {n:>3}  {mean:>8.5g}  {statistics.median(values):>6g}"
              f"  {min(values):>5g}  {max(values):>5g}")

    print(f"{'Paired differences in dB':<46}   n      mean  median    min    max")
    for start, timing in ((43848, "−10 ms"), (43928, "nominal"), (44008, "+10 ms")):
        central = start == 43928
        for case, label, gain in (("flat", "ideal", 2.125 if central else 2.),
                                  ("selected", "fitted + shift", 1.625 if central else 1.25)):
            compare(f"Field margin gain, {label}, {timing}", 1, case, "recorded",
                    8 if central else 4, gain, start)
    compare("Field margin gain, fitted only", 1, "adjusted", "recorded", 8, -.125, 43928)
    compare("Field margin gain, shift only", 1, "shift_only", "recorded", 8, 1.25, 43928)
    for count, n, losses in ((1, 16, (1.875, 1.75, .40625)),
                             (3, 8, (.75, .625, .375)),
                             (9, 8, (1., .75, .625))):
        for case, loss in zip(("deployed", "adjusted", "selected"), losses):
            compare(f"{count*20.48:g} s loss, {case}", count, case, "clean", n, loss)
        if count > 1:
            compare(f"{count*20.48:g} s loss, forced +125 Hz", count, "fixed", "clean", 4, 1.5)
    compare("20.48 s loss, compensation off", 1, "off", "clean", 8, 1.9375)
    compare("20.48 s loss, shift only", 1, "shift_only", "clean", 8, .3125)
    compare("20.48 s gain, fitted + shift", 1, "deployed", "selected", 16, 1.46875)
    compare("20.48 s gain, late channel fit", 1, "deployed_alt", "shifted_alt", 8, 1.625)
    compare("184.32 s loss, low targets", 9, "stress", "control", 4, 4.5)
    compare("184.32 s loss, low targets with shift", 9, "rescue", "control", 4, 1.)
    compare("184.32 s gain, low targets", 9, "stress", "rescue", 4, 3.5)
    compare("184.32 s loss, faster relaxation", 9, "faster", "clean", 4, .75)
    if len(used) != 240:
        raise ValueError(f"Only {len(used)} of 240 brackets contributed to the comparisons")


if __name__ == "__main__":
    if len(sys.argv) > 2:
        raise SystemExit("usage: python3 summary.py [brackets.tsv]")
    main(Path(sys.argv[1]) if len(sys.argv) == 2 else Path(__file__).with_name("brackets.tsv"))

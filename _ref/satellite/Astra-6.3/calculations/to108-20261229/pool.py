"""Rebuild the post-selected three-station rankings from archived search scores."""
import csv
import gzip
from bisect import bisect_left, bisect_right
from collections import defaultdict
from pathlib import Path

RUN = Path(__file__).resolve().parents[2] / "measurements" / "to108-matrix-20261229"
SITES = ("FW", "NM", "NTX")
TIMES = (0, -205, 205)


def read_scores():
    scores = defaultdict(dict)
    with gzip.open(RUN / "analysis/scores.tsv.gz", "rt", newline="") as src:
        for row in csv.DictReader(src, delimiter="\t"):
            if row["tone_count"] != "1760" or row["site"] not in SITES:
                continue
            key = row["model"], row["sense"], int(row["control_s"]), row["site"]
            offset = float(row["offset_hz"])
            if offset in scores[key]:
                raise ValueError(f"Repeated offset at {key}, {offset}")
            scores[key][offset] = float(row["best_stat"]), float(row["lag_s"])
    return scores


def neighborhood(stations, grid, center):
    # Preserve the original tie break by offset, then lag, within ±47 Hz.
    cells = grid[bisect_left(grid, center - 47):bisect_right(grid, center + 47)]
    return [max((site[x][0], x, site[x][1]) for x in cells) for site in stations]


def mean(group):
    return round(sum(item[0] for item in group) / 3, 4)


def minimum(group):
    return min(item[0] for item in group)


def report():
    scores = read_scores()
    for model in ("search", "corrected"):
        for sense in ("inverting", "other"):
            # Mirroring the asymmetric alphabet moves its reference by one tone.
            bias = 0 if sense == "inverting" else -62.5
            grid = [n * 15.625 + bias for n in range(-656, 657)]
            print(model, sense)
            for delta in TIMES:
                stations = [scores[model, sense, delta, s] for s in SITES]
                if any(sorted(s) != grid for s in stations):
                    raise ValueError(f"Incomplete frequency grid at {model}, {sense}, {delta}")
                scan = [neighborhood(stations, grid, x) for x in grid[3:-3]]
                selected = neighborhood(stations, grid, 10086.5)
                print(delta, "near_10086.5", selected, "mean", mean(selected),
                      "min", minimum(selected), "windows", len(scan),
                      "mean_ge", sum(mean(g) >= mean(selected) for g in scan),
                      "min_ge", sum(minimum(g) >= minimum(selected) for g in scan),
                      "best_min", max(map(minimum, scan)))


if __name__ == "__main__":
    report()

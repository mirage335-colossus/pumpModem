#!/usr/bin/env python3
"""Run a bounded two-family Matrix admission calibration with native DSP."""

import argparse
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys


DEFAULT_BINARY = Path(__file__).resolve().parents[1] / "build/dev/matrix_simulation"
GEOMETRY = (
    "--compute", "cpu", "--jobs", "1", "--no-detector", "--position-pool", "wide",
    "--copies", "2", "--hold", "1", "--spread-bins", "1", "--channel", "flat",
    "--clock-ppm", "0", "--drift", "0", "--search-radius", "3.125", "--ordinals", "1",
    "--ordinal-offset", "0", "--arrival-window", "0.04",
)
OPENING_HYPOTHESES = 9  # Three starts, three carrier offsets, one ordinal.
WORDS = 1024
TRAIN_TRIALS = 39
CUTOFFS_OFF = (1_000_000.0, 1_000_000.0)


def upper_probability(hits, trials):
    """Exact one-sided 95% binomial upper bound, conditional on a frozen rule."""
    if hits == trials:
        return 1.0
    low, high = 0.0, 1.0
    for _ in range(60):
        q = (low + high) / 2
        cdf = sum(math.comb(trials, k) * q**k * (1 - q)**(trials - k)
                  for k in range(hits + 1))
        if cdf > 0.05:
            low = q
        else:
            high = q
    return (low + high) / 2


def fields(line):
    return dict(part.split("=", 1) for part in line.split() if "=" in part)


def parse_trial(row, index, case):
    where = f"{case} trial {index}"
    if int(row["trial"]) != index or row["route"] != "CPU":
        raise ValueError(f"{where}: unexpected trial index or scoring route")
    if ((row["quiet_input"], row["wrong_key_input"]) !=
            (str(int(case == "quiet")), str(int(case == "wrong_key")))):
        raise ValueError(f"{where}: native input mode did not match the case")
    samples, data, completion = (int(row[name]) for name in ("samples", "data_words", "completion_count"))
    energy_units, coherent_units, gpu_units = (int(row[name]) for name in ("cpu_units", "coherent_units", "gpu_units"))
    extra_work = any(int(row[name]) for name in ("statistical_units", "helper_units"))
    maxima = [float(row[name]) for name in ("energy_max", "coherent_max")]
    if (samples <= 0 or min(data, completion) < 0 or not all(map(math.isfinite, maxima)) or
            extra_work or gpu_units or energy_units < 2 * OPENING_HYPOTHESES or
            2 * coherent_units != energy_units * WORDS):
        raise ValueError(f"{where}: invalid samples, maxima, or work for the declared two-family search")
    if not (data or completion) and (row["acquisition_exhausted"] != "1" or
                                     energy_units != 2 * OPENING_HYPOTHESES):
        raise ValueError(f"{where}: unopened capture did not finish the declared acquisition bank")
    if (row["status"] not in ("passed", "failed") or row["wrong_data"] not in ("0", "1") or
            row["quiet_complete"] != str(int(completion > 0))):
        raise ValueError(f"{where}: inconsistent native outcome fields")
    wrong = row["wrong_data"] == "1"
    passed = row["status"] == "passed"
    if case == "wanted":
        if passed and (data != 1 or completion != 1 or wrong or row["data"] != "1"):
            raise ValueError(f"{where}: native pass did not deliver exactly one correct, completed word")
    elif passed != (data == completion == 0):
        raise ValueError(f"{where}: native negative control status disagreed with receiver decisions")
    return {"data": data, "completion": completion, "passed": passed, "wrong": wrong,
            "samples": samples, "energy_units": energy_units, "coherent_units": coherent_units,
            "maxima": maxima}


def run(binary, workers, case, trials, en0, cutoffs=None):
    command = [str(binary), *GEOMETRY, "--trials", str(trials), "--en0", str(en0)]
    if cutoffs is not None:
        command.extend(("--energy-cutoff", str(cutoffs[0]), "--coherent-cutoff", str(cutoffs[1])))
    if workers is not None:
        command.extend(("--workers", str(workers)))
    if case == "quiet":
        command.extend(("--quiet", "--arrival", "0", "--carrier", "0"))
    else:
        command.extend(("--arrival", "0.035", "--carrier", "1.45"))
        if case == "wrong_key":
            command.append("--wrong-key")
    result = subprocess.run(command, capture_output=True, text=True, timeout=60)
    if result.returncode not in (0, 1):
        raise ValueError(f"{case}: native simulator exited {result.returncode}: {result.stderr.strip()}")
    rows, summaries = [], []
    for line in result.stdout.splitlines():
        if line.startswith("trial="):
            if " error=" in line:
                raise ValueError(f"{case}: {line.split(' error=', 1)[1]}")
            rows.append(parse_trial(fields(line), len(rows), case))
        elif line.startswith("trials="):
            summaries.append(fields(line))
    if len(rows) != trials or len(summaries) != 1:
        raise ValueError(f"{case}: expected {trials} trial rows and one native summary")
    summary = summaries[0]
    if summary.get("background_noise") != "fresh_cryptographic":
        raise ValueError(f"{case}: native simulator did not report fresh cryptographic noise")
    reported_cutoffs = tuple(float(summary[name]) for name in ("energy_cutoff", "coherent_cutoff"))
    matching_cutoffs = all(math.isfinite(cutoff) and cutoff > 0 for cutoff in reported_cutoffs)
    if cutoffs is not None:
        matching_cutoffs &= all(math.isclose(actual, requested, rel_tol=1e-7)
                                for actual, requested in zip(reported_cutoffs, cutoffs))
    matching_work = all(int(summary[summary_name]) == sum(row[trial_name] for row in rows)
                        for summary_name, trial_name in (("samples", "samples"), ("cpu_units", "energy_units"),
                                                         ("coherent_units", "coherent_units")))
    all_passed = all(row["passed"] for row in rows)
    if (int(summary["trials"]) != trials or not matching_cutoffs or not matching_work or
            (result.returncode == 0) != all_passed or summary["status"] != ("passed" if all_passed else "failed")):
        raise ValueError(f"{case}: native summary disagreed with requested cutoffs or trial outcomes")
    actual_workers = int(summary["workers_per_job"])
    wall_seconds = float(summary["complete_wall_seconds"])
    if (actual_workers < 1 or (workers is not None and actual_workers != workers) or
            not math.isfinite(wall_seconds) or wall_seconds < 0):
        raise ValueError(f"{case}: invalid native allocation or timing report")
    return rows, {"block_en0_db": en0, "trials": trials,
                  "workers": actual_workers, "native_wall_seconds": wall_seconds,
                  "cutoffs": dict(zip(("energy", "coherent"), reported_cutoffs))}


def summarize(rows, run_info, wanted=False):
    counts = {**run_info, "data_receipts": sum(row["data"] for row in rows),
              "completion_receipts": sum(row["completion"] for row in rows),
              "samples": sum(row["samples"] for row in rows),
              "energy_units": sum(row["energy_units"] for row in rows),
              "coherent_units": sum(row["coherent_units"] for row in rows)}
    counts["family_maxima"] = dict(zip(("energy", "coherent"), map(max, zip(*(row["maxima"] for row in rows)))))
    if wanted:
        correct = sum(row["passed"] for row in rows)
        counts.update(correctly_completed=correct, wrong_word_captures=sum(row["wrong"] for row in rows),
                      correct_completion_lower_95=1 - upper_probability(len(rows) - correct, len(rows)))
    else:
        for name, count in (
            ("false_data", sum(row["data"] > 0 for row in rows)),
            ("false_completion", sum(row["completion"] > 0 for row in rows)),
            ("false_either", sum(row["data"] > 0 or row["completion"] > 0 for row in rows)),
        ):
            counts[name + "_captures"] = count
            counts[name + "_upper_95"] = upper_probability(count, len(rows))
    return counts


def calibrate(binary, workers):
    before = binary.stat()
    training_rows, training_info = run(binary, workers, "quiet", TRAIN_TRIALS, 32, CUTOFFS_OFF)
    if not all(row["passed"] for row in training_rows):
        raise ValueError("a training capture admitted under the diagnostic ceiling; no thresholds frozen")
    training = summarize(training_rows, training_info)
    # Round only upward, leaving room for decimal report and native float conversion.
    cutoffs = tuple(max(0.00001, value + max(1, abs(value)) * 1e-5)
                    for value in training["family_maxima"].values())
    holdouts = {}
    default_holdouts = {}
    for case, trials, en0 in (("quiet", 24, 32), ("wrong_key", 16, 36), ("wanted", 8, 22)):
        rows, info = run(binary, workers, case, trials, en0, cutoffs)
        holdouts[case] = summarize(rows, info, case == "wanted")
        default_rows, default_info = run(binary, workers, case, trials, en0)
        default_holdouts[case] = summarize(default_rows, default_info, case == "wanted")
    digest = hashlib.sha256()
    with binary.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    after = binary.stat()
    if (before.st_ino, before.st_size, before.st_mtime_ns) != (after.st_ino, after.st_size, after.st_mtime_ns):
        raise ValueError("native executable changed during calibration")
    return {"executable": str(binary), "executable_sha256": digest.hexdigest(),
            "geometry_arguments": GEOMETRY,
            "opening_hypotheses_per_family": OPENING_HYPOTHESES,
            "comparison": "active fixtures arrive at 0.035 s with a +1.45 Hz carrier offset, "
                          "with independent cryptographic noise draws for each capture",
            "training": training, "frozen_cutoffs": dict(zip(("energy", "coherent"), cutoffs)),
            "holdouts": holdouts, "default_holdouts": default_holdouts,
            "quiet_marginal_union_bound_over_training": 2 / (TRAIN_TRIALS + 1),
            "scope": "The rank bound assumes exchangeable quiet draws in this geometry. The separate "
                     "one-sided binomial limits condition on the frozen thresholds and the stated input model. "
                     "Rare false-admission qualification and other search geometries remain open."}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=DEFAULT_BINARY, help="native Release matrix_simulation")
    parser.add_argument("--workers", type=int, help="override the native worker allowance for each run")
    options = parser.parse_args()
    if options.workers is not None and options.workers < 1:
        parser.error("--workers must be positive")
    try:
        report = calibrate(options.binary.resolve(), options.workers)
    except (KeyError, OSError, ValueError, subprocess.TimeoutExpired) as error:
        print(f"matrix-admission-calibration: {error}", file=sys.stderr)
        return 1
    print(json.dumps(report, indent=2, allow_nan=False))
    return 0


if __name__ == "__main__":
    sys.exit(main())

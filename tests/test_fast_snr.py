#!/usr/bin/env python3
"""Bounded current-format Fast capacity and option-validation smoke."""

import csv
import io
import subprocess
import sys


def run(tool, *arguments):
    completed = subprocess.run(
        [tool, *arguments], capture_output=True, text=True, timeout=120
    )
    assert completed.returncode == 0, (arguments, completed.returncode, completed.stdout, completed.stderr)
    return list(csv.DictReader(io.StringIO(completed.stdout)))


def main(tool):
    rows = run(
        tool,
        "--profile", "wire", "--qam", "4", "--code-rate", "1/2",
        "--depth", "1", "--bytes", "32", "--seed", "417",
        "--snr", "60", "--require-success",
    )
    assert len(rows) == 1, rows
    row = rows[0]
    assert row["profile"] == "wire" and row["source_bytes"] == "32", row
    assert row["seed"] == "417" and row["snr_db"] == "60", row
    assert row["qam_order"] == "4" and row["code_rate"] == "0.5", row
    assert row["interleave_depth"] == "1" and row["exact"] == "1", row
    assert row["complete"] == "1" and row["physical_end"] == "1" and row["acquired"] == "1", row

    invalid = (
        ("--depth", "17"), ("--depth", "4294967297"),
        ("--qam", "4294967297"), ("--qam", "16junk"),
        ("--bytes", "-1"), ("--bytes", "67108865"), ("--bytes", "1.5"),
        ("--seed", "18446744073709551616"), ("--seed", "417junk"),
        ("--snr", "nan"), ("--snr", "inf"), ("--snr", "60junk"),
        ("--snr", "19.9"), ("--snr", "120.1"),
        ("--amplitude", "nan"), ("--amplitude", "0"), ("--amplitude", ".81"),
    )
    for arguments in invalid:
        rejected = subprocess.run([tool, *arguments], capture_output=True, text=True, timeout=10)
        assert rejected.returncode != 0, ("invalid arguments accepted", arguments)
    print("Fast current-format supported-point and argument checks passed", flush=True)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: test_fast_snr.py /path/to/fast_regression")
    main(sys.argv[1])

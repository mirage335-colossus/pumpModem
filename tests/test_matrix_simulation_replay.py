"""Exercise the native simulator's physical UTC replay controls."""

import subprocess
import sys


def run(*arguments):
    return subprocess.run(
        [sys.argv[1], "--compute", "cpu", "--workers", "1", "--no-detector", *arguments],
        capture_output=True, check=False, text=True, timeout=15,
    )


def assert_rejected(message, *arguments):
    result = run(*arguments)
    assert result.returncode != 0 and message in result.stderr + result.stdout, result


for selector in (("--data-address", "4"), ("--data-utc-ns", "2048000000")):
    result = run("--waveform", "62.5", "--copies", "1", "--en0", "60", "--quiet-slots", "1",
                 "--configured-start", "--channel", "flat", *selector)
    assert result.returncode == 0, result
    trial = next(line for line in result.stdout.splitlines() if line.startswith("trial="))
    fields = dict(word.split("=", 1) for word in trial.split() if "=" in word)
    assert fields["data_utc_ns"] == "2048000000", trial
    assert fields["admitted_data_address"] == "4" and fields["completion_address"] == "5", trial
    assert fields["data_words"] == fields["completion_count"] == "1", trial
    assert fields["input_gaps"] == "0" and int(fields["scored_through"]) > 0, trial

assert_rejected("has no legal physical opening", "--waveform", "62.5", "--copies", "1", "--data-address", "1")
assert_rejected("has multiple legal openings", "--data-address", "1")
assert_rejected("exact time grid", "--data-utc-ns", "1")
assert_rejected("clock offset within 1000 ppm", "--quiet", "--data-address", "1", "--clock-ppm", "-1000000")
period = 2_000_000_000  # Standard waveform opening period in nanoseconds.
last_opening = str((2**63 - 1) // period * period)
assert_rejected("quiet capture start lies outside", "--quiet", "--data-utc-ns", last_opening, "--utc-clock-offset", "60")
assert_rejected("quiet capture exceeds", "--quiet", "--data-utc-ns", last_opening)

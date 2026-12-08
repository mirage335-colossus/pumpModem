#!/usr/bin/env python3
"""Exercise Data Pump's real Linux or Windows clock setter.

The test sets the system clock to its current trajectory and checks readback.
On Linux, run as your regular user with working sudo -n.
On Windows, run in an administrator terminal.
"""

import argparse
import os
from pathlib import Path
import stat
import subprocess
import sys
import time


REPOSITORY = Path(__file__).resolve().parents[1]
DEFAULT_BINARY = REPOSITORY / (
    "build/Release/datapump-gui.exe" if sys.platform == "win32" else "build/dev/datapump-gui"
)
READBACK_LIMIT_NS = 50_000_000
COMMAND_TIMEOUT_SECONDS = 8


def prepare_binary(path):
    binary = path.expanduser().resolve(strict=True)
    if not binary.is_file() or not os.access(binary, os.X_OK):
        raise RuntimeError(f"Data Pump is not an executable file at {binary}")
    if sys.platform == "win32":
        return binary

    # Match the GUI's narrow permission adjustment, on the opened file.
    with binary.open("rb") as executable:
        info = os.fstat(executable.fileno())
        user = os.geteuid()
        if info.st_uid not in (user, 0):
            raise RuntimeError("Data Pump must be owned by the current user or root")
        shared_write = stat.S_IWGRP | stat.S_IWOTH
        if info.st_mode & shared_write:
            if info.st_uid != user:
                raise RuntimeError("The root-owned Data Pump executable has group or other write permission")
            os.fchmod(executable.fileno(), stat.S_IMODE(info.st_mode) & ~shared_write)
            print("Removed group and other write permissions from the Data Pump binary.")
    return binary


def sample_clocks():
    before = time.clock_gettime_ns(time.CLOCK_MONOTONIC)
    utc = time.clock_gettime_ns(time.CLOCK_REALTIME)
    after = time.clock_gettime_ns(time.CLOCK_MONOTONIC)
    return utc, (before + after) // 2, (after - before + 1) // 2


def run_clock_command(command, option, *arguments, cwd="/", **stdio):
    try:
        result = subprocess.run(
            [*command, option, *arguments], cwd=cwd, timeout=COMMAND_TIMEOUT_SECONDS, **stdio
        )
    except subprocess.TimeoutExpired as error:
        raise RuntimeError(f"{option} timed out after {COMMAND_TIMEOUT_SECONDS} seconds") from error
    if result.stdout:
        print(result.stdout, end="", flush=True)
    if result.returncode:
        raise RuntimeError(f"{option} exited with status {result.returncode}")


def verify_clock_set(binary):
    sudo = next((path for path in ("/usr/bin/sudo", "/bin/sudo") if os.access(path, os.X_OK)), None)
    if sudo is None:
        raise RuntimeError("sudo is unavailable")
    command = [sudo, "-n", "-u", "root", "--", str(binary)]
    print(f"Testing {binary}", flush=True)
    run_clock_command(command, "--receive-time-clock-check")
    print("Permission check passed. Setting the system clock to its current trajectory.", flush=True)

    utc_ns, mono_ns, before_error_ns = sample_clocks()
    if before_error_ns >= READBACK_LIMIT_NS:
        raise RuntimeError("The reference clock sample is too uncertain to start the clock set")
    target_us, reference_us = utc_ns // 1000, mono_ns // 1000
    run_clock_command(command, "--receive-time-clock-set", str(target_us), str(reference_us))

    utc_after_ns, mono_after_ns, after_error_ns = sample_clocks()
    expected_ns = (target_us - reference_us) * 1000 + mono_after_ns
    error_ns = utc_after_ns - expected_ns
    bound_ns = abs(error_ns) + before_error_ns + after_error_ns
    print(f"Data Pump clock set exited 0. Readback error {error_ns / 1e6:+.3f} ms "
          f"with an absolute bound of {bound_ns / 1e6:.3f} ms.")
    if bound_ns > READBACK_LIMIT_NS:
        raise RuntimeError("Clock readback exceeded the 50 ms allowance")
    print("PASS — Data Pump set the Linux system clock and verified readback.")


def verify_windows_clock_set(binary):
    print(f"Testing {binary}", flush=True)
    # Capture handles explicitly so the GUI-subsystem executable can report its
    # diagnostic result to either PowerShell or a redirected terminal.
    output = {"cwd": binary.anchor, "stdout": subprocess.PIPE, "stderr": subprocess.STDOUT,
              "text": True}
    run_clock_command([str(binary)], "--receive-time-clock-check", **output)
    print("Permission check passed. Setting the system clock to its current trajectory.", flush=True)
    run_clock_command([str(binary)], "--receive-time-clock-set", **output)
    print("PASS — Data Pump set the Windows system clock and verified readback.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=DEFAULT_BINARY,
                        help=f"Data Pump GUI executable (default {DEFAULT_BINARY})")
    args = parser.parse_args()
    if sys.platform not in ("linux", "win32"):
        parser.error("this test requires Linux or Windows")
    try:
        binary = prepare_binary(args.binary)
        if sys.platform == "win32":
            verify_windows_clock_set(binary)
        else:
            verify_clock_set(binary)
    except (OSError, RuntimeError) as error:
        print(f"FAIL — {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

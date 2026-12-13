#!/usr/bin/env python3
"""Passive logger: this host's real-time-clock crystal against its system crystal.

Measurement, not a model. A PC has (at least) two independent free-running
crystals: the 32.768 kHz tuning-fork crystal of the CMOS real-time clock, and
the MHz crystal from which the processor's time-stamp counter is derived.
Linux exposes the RTC seconds counter in /sys/class/rtc/rtc0/since_epoch
(world-readable) and the uncorrected system counter as CLOCK_MONOTONIC_RAW
(not steered by NTP). Timing each RTC second boundary against
CLOCK_MONOTONIC_RAW therefore gives the *pairwise* fractional frequency of two
free-running crystals with no external reference.

What it can and cannot show:
  * It shows relative movement of the pair. It cannot say which crystal moved,
    and it is blind to any movement the two share.
  * A read that arrives during the RTC's update-in-progress interval blocks
    until the update ends, so the boundary is located to about the duration of
    one ordinary read (tens of microseconds on the host this was written on).
  * When the system clock is NTP-synchronised the kernel rewrites the RTC about
    every 11 minutes, which resets the phase of the RTC's divider. The analysis
    must split the series at those steps; slopes are valid within a segment.

The logger sleeps until shortly before each expected boundary and then polls,
so it uses well under one percent of a core. It also records every readable
hwmon temperature every ten seconds.

Run:  python3 -I rtc_tsc_logger.py --seconds 7200 --out results/run
Writes <out>.edges.csv and <out>.temps.csv, flushed continuously.
"""
import argparse
import glob
import os
import time

RTC = "/sys/class/rtc/rtc0/since_epoch"


def raw_ns():
    return time.clock_gettime_ns(time.CLOCK_MONOTONIC_RAW)


def temperature_sources():
    sources = []
    for hw in sorted(glob.glob("/sys/class/hwmon/hwmon*")):
        try:
            name = open(os.path.join(hw, "name")).read().strip()
        except OSError:
            continue
        for path in sorted(glob.glob(os.path.join(hw, "temp*_input"))):
            label_path = path.replace("_input", "_label")
            label = ""
            if os.path.exists(label_path):
                try:
                    label = open(label_path).read().strip()
                except OSError:
                    pass
            key = name + ":" + (label or os.path.basename(path).replace("_input", ""))
            sources.append((key.replace(",", ";").replace(" ", "_"), path))
    return sources


def read_temp(path):
    try:
        return int(open(path).read().strip()) / 1000.0
    except (OSError, ValueError):
        return float("nan")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--seconds", type=float, default=3600.0)
    parser.add_argument("--out", default="results/run")
    parser.add_argument("--lead-ms", type=float, default=4.0,
                        help="start polling this long before the predicted boundary")
    args = parser.parse_args()

    os.makedirs(os.path.dirname(args.out) or ".", exist_ok=True)
    fd = os.open(RTC, os.O_RDONLY)

    def read_rtc():
        os.lseek(fd, 0, 0)
        return int(os.read(fd, 32))

    sources = temperature_sources()
    edges = open(args.out + ".edges.csv", "w", buffering=1)
    temps = open(args.out + ".temps.csv", "w", buffering=1)
    edges.write("rtc_second,previous_read_start_ns,detect_read_start_ns,detect_read_end_ns,polls\n")
    temps.write("raw_ns,unix_time," + ",".join(key for key, _ in sources) + "\n")

    # Find the first boundary by continuous polling (at most about one second).
    last = read_rtc()
    previous_start = raw_ns()
    while True:
        start = raw_ns()
        value = read_rtc()
        end = raw_ns()
        if value != last:
            break
        previous_start = start
    last = value
    edge_ns = start
    edges.write(f"{value},{previous_start},{start},{end},0\n")

    stop_ns = raw_ns() + int(args.seconds * 1e9)
    next_temp_ns = 0
    lead_ns = int(args.lead_ms * 1e6)
    period_ns = 1_000_000_000
    while raw_ns() < stop_ns:
        now = raw_ns()
        if now >= next_temp_ns:
            temps.write(f"{now},{time.time():.3f}," +
                        ",".join(f"{read_temp(path):.3f}" for _, path in sources) + "\n")
            next_temp_ns = now + 10_000_000_000
        target = edge_ns + period_ns - lead_ns
        delay = (target - raw_ns()) / 1e9
        if delay > 0:
            time.sleep(delay)
        polls = 0
        previous_start = raw_ns()
        deadline = raw_ns() + 3 * period_ns
        while True:
            start = raw_ns()
            value = read_rtc()
            end = raw_ns()
            polls += 1
            if value != last or start > deadline:
                break
            previous_start = start
        if value == last:
            continue  # RTC did not advance; try again around the next second.
        edges.write(f"{value},{previous_start},{start},{end},{polls}\n")
        # Track the boundary phase; a kernel RTC rewrite moves it, which the
        # continuous-poll fallback below absorbs within a second or two.
        if polls <= 1:
            # We arrived late (boundary already passed): re-acquire by polling.
            lead_ns = min(lead_ns * 2, 400_000_000)
        else:
            lead_ns = int(args.lead_ms * 1e6)
        last = value
        edge_ns = start
    edges.close()
    temps.close()


if __name__ == "__main__":
    main()

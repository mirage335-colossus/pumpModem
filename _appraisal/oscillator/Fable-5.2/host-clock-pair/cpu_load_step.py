#!/usr/bin/env python3
"""Apply one controlled heating step: busy-loop on N processes for a fixed time.

This is the "neighbouring electronics heating" disturbance in its simplest
form: the processor next to both crystals goes from idle to loaded and back.
Start and stop are appended to <out>.events.csv with CLOCK_MONOTONIC_RAW
stamps so that analyze_pair.py results can be lined up with them.

It loads the machine for its whole duration. Do not run it while a timing
measurement is in progress on the same host.

Run:  python3 -I cpu_load_step.py --processes 8 --seconds 480 --out results/run-2026-12-12
"""
import argparse
import multiprocessing
import time


def burn(stop_at):
    x = 1.0
    while time.monotonic() < stop_at:
        for _ in range(200000):
            x = x * 1.0000001 + 1e-9


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--processes", type=int, default=8)
    parser.add_argument("--seconds", type=float, default=480.0)
    parser.add_argument("--out", default="results/run")
    args = parser.parse_args()

    stop_at = time.monotonic() + args.seconds
    with open(args.out + ".events.csv", "a", buffering=1) as events:
        events.write(f"{time.clock_gettime_ns(time.CLOCK_MONOTONIC_RAW)},{time.time():.3f},load_start,{args.processes}\n")
        workers = [multiprocessing.Process(target=burn, args=(stop_at,)) for _ in range(args.processes)]
        for worker in workers:
            worker.start()
        for worker in workers:
            worker.join()
        events.write(f"{time.clock_gettime_ns(time.CLOCK_MONOTONIC_RAW)},{time.time():.3f},load_stop,{args.processes}\n")


if __name__ == "__main__":
    main()

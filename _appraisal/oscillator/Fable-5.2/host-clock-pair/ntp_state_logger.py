#!/usr/bin/env python3
"""Passive logger of the kernel's NTP discipline state, as a coarse third clock.

rtc_tsc_logger.py measures two free-running crystals against each other and
cannot say which one moved. The operating system's time service (here
systemd-timesyncd) steers CLOCK_REALTIME against network time; the frequency
correction it has asked the kernel to apply is, once settled, minus the system
crystal's error. Logging that correction, and CLOCK_REALTIME against
CLOCK_MONOTONIC_RAW, shows at coarse resolution (the service polls at most
every 32 s and usually every 2048 s, with millisecond network noise) whether
the system crystal took part in a change seen by the pair measurement.

Read-only: adjtimex(2) is called with modes = 0, which changes nothing.

Run:  python3 -I ntp_state_logger.py --seconds 10000 --out results/run-2026-12-12
Writes <out>.ntp.csv, flushed continuously.
"""
import argparse
import ctypes
import os
import time


class Timeval(ctypes.Structure):
    _fields_ = [("tv_sec", ctypes.c_long), ("tv_usec", ctypes.c_long)]


class Timex(ctypes.Structure):
    _fields_ = [
        ("modes", ctypes.c_uint), ("offset", ctypes.c_long), ("freq", ctypes.c_long),
        ("maxerror", ctypes.c_long), ("esterror", ctypes.c_long), ("status", ctypes.c_int),
        ("constant", ctypes.c_long), ("precision", ctypes.c_long), ("tolerance", ctypes.c_long),
        ("time", Timeval), ("tick", ctypes.c_long), ("ppsfreq", ctypes.c_long),
        ("jitter", ctypes.c_long), ("shift", ctypes.c_int), ("stabil", ctypes.c_long),
        ("jitcnt", ctypes.c_long), ("calcnt", ctypes.c_long), ("errcnt", ctypes.c_long),
        ("stbcnt", ctypes.c_long), ("tai", ctypes.c_int), ("padding", ctypes.c_int * 11),
    ]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--seconds", type=float, default=3600.0)
    parser.add_argument("--out", default="results/run")
    parser.add_argument("--interval", type=float, default=10.0)
    args = parser.parse_args()

    libc = ctypes.CDLL("libc.so.6", use_errno=True)
    os.makedirs(os.path.dirname(args.out) or ".", exist_ok=True)
    out = open(args.out + ".ntp.csv", "w", buffering=1)
    out.write("raw_ns,realtime_ns,bracket_ns,kernel_freq_ppm,kernel_offset,status,pll_constant,maxerror_us,esterror_us\n")
    stop = time.monotonic() + args.seconds
    while time.monotonic() < stop:
        # Bracket the realtime read between two raw reads and keep the tightest of five.
        best = None
        for _ in range(5):
            a = time.clock_gettime_ns(time.CLOCK_MONOTONIC_RAW)
            real = time.clock_gettime_ns(time.CLOCK_REALTIME)
            b = time.clock_gettime_ns(time.CLOCK_MONOTONIC_RAW)
            if best is None or b - a < best[2]:
                best = ((a + b) // 2, real, b - a)
        state = Timex()
        state.modes = 0
        libc.adjtimex(ctypes.byref(state))
        out.write(f"{best[0]},{best[1]},{best[2]},{state.freq / 65536.0:.6f},{state.offset},"
                  f"{state.status},{state.constant},{state.maxerror},{state.esterror}\n")
        time.sleep(args.interval)
    out.close()


if __name__ == "__main__":
    main()

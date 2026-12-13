#!/usr/bin/env python3
"""Summarize a bounded prefix of Duerr's public Arduino Due counter trace."""

import argparse
from datetime import datetime, timezone
from hashlib import sha256
from itertools import accumulate
from pathlib import Path
from statistics import median, quantiles
from struct import unpack_from


MAX_BYTES = 2_097_152
NOMINAL_HZ = 42_000_000
BLOCK_SECONDS = 3600
GATES_SECONDS = (1, 5, 30, 300)


def load_pps_records(path: Path) -> tuple[list[int], list[int]]:
    with path.open("rb") as raw:
        data = raw.read(MAX_BYTES)
    print(f"Read {len(data)} bytes, SHA256 {sha256(data).hexdigest()}")
    counts = []
    timestamps = []
    index = 0
    while index + 4 <= len(data):
        kind, length = unpack_from("<HH", data, index)
        index += 4
        if index + length > len(data):
            break  # A byte range can end in the middle of a TLV.
        if kind == 1 and length == 4:
            (count,) = unpack_from("<I", data, index)
            counts.append(count)
        elif kind == 2 and length == 8:
            (timestamp,) = unpack_from("<Q", data, index)
            timestamps.append(timestamp)
        elif kind != 0 or length == 0 or length % 4:
            raise ValueError(f"Unexpected TLV kind {kind} or length {length} at byte {index - 4}")
        index += length
    return counts, timestamps


def pps_slews(counts: list[int], gate: int) -> list[float]:
    # Adjacent, disjoint frequency averages within each estimate. Slide
    # the pair by one second to find extrema. Adjacent estimates overlap.
    prefix = list(accumulate(counts, initial=0))
    invalid = list(accumulate(map(invalid_pps, counts), initial=0))
    return [
        abs(prefix[i + 2 * gate] - 2 * prefix[i + gate] + prefix[i])
        * 1_000_000 / (NOMINAL_HZ * gate * gate)
        for i in range(len(counts) - 2 * gate + 1)
        if invalid[i + 2 * gate] == invalid[i]
    ]


def invalid_pps(count: int) -> bool:
    return abs(count - NOMINAL_HZ) >= NOMINAL_HZ // 200


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    counts, timestamps = load_pps_records(parser.parse_args().trace)
    if len(counts) < 2 * BLOCK_SECONDS or not timestamps:
        raise SystemExit("The prefix does not cover two one-hour blocks.")
    host_span = (timestamps[-1] - timestamps[0]) / 1_000_000_000
    if abs(host_span - (len(counts) - 1)) > 2:
        raise SystemExit("The host timestamp span and nominal PPS span differ by more than two seconds.")
    start = datetime.fromtimestamp(timestamps[0] / 1_000_000_000, timezone.utc)
    print(f"First host stamp {start.isoformat()}, nominal PPS records {len(counts)}, host span {host_span:.3f} s")
    bad_indices = [i for i, count in enumerate(counts) if invalid_pps(count)]
    print(f"Reject {len(bad_indices)} PPS records (≥0.5% absolute count error): {bad_indices}")
    print("Block | gate (s) | windows | median | p95 | maximum (all rates in ppm/s)")
    for block in (0, 1):
        start = block * BLOCK_SECONDS
        segment = counts[start:start + BLOCK_SECONDS]
        offsets = [(count / NOMINAL_HZ - 1) * 1_000_000 for count in segment if not invalid_pps(count)]
        if not offsets:
            raise SystemExit(f"Hour {block + 1} contains no valid PPS records.")
        print(f"Hour {block + 1} 1 s apparent frequency range: {min(offsets):.5f} to {max(offsets):.5f} ppm")
        for gate in GATES_SECONDS:
            slews = pps_slews(segment, gate)
            if len(slews) < 2:
                raise SystemExit(f"Hour {block + 1} contains too few valid {gate} s comparisons.")
            p95 = quantiles(slews, n=100, method="inclusive")[94]
            print(f"{block + 1} | {gate} | {len(slews)} | {median(slews):.5g} | {p95:.5g} | {max(slews):.5g}")


if __name__ == "__main__":
    main()

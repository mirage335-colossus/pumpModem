#!/usr/bin/env python3
"""Check packet, audio and waterfall cursors after restoring the pass streams."""
from __future__ import annotations

import argparse
import csv
import hashlib
from itertools import pairwise
from pathlib import Path
from statistics import median

REQUIRED_CHANNELS = {
    "FW-wide": ".s16", "FW-low": ".s16", "FW-high": ".s16",
    "FW-bottom": ".s16", "NM-wide": ".adpcm", "NM-beacon": ".adpcm",
    "NTX-wide": ".adpcm",
}
OPTIONAL_CHANNELS = {
    "NTX-a": ".adpcm", "NTX-b": ".adpcm", "NTX-c": ".adpcm",
    "NTX-d": ".adpcm", "FW-e": ".s16",
}


def rows(path: Path):
    with path.open(encoding="utf-8", newline="") as stream:
        return list(csv.DictReader(stream, delimiter="\t"))


def check_stream(root: Path, prefix: str, extension: str, required: bool = True):
    base = root / f"{prefix}-1"
    audio = base.with_suffix(extension)
    monitor = root / f"{prefix}.monitor"
    if not audio.is_file():
        if required:
            raise ValueError(f"Missing required audio stream {audio.name}")
        if monitor.is_file():
            return [prefix, "monitor-only/unavailable", "0", "0", "", "", "0", "0"]
        return [prefix, "not-recorded", "0", "0", "", "", "0", "0"]
    needed = [base.with_suffix(name) for name in
              (".packets.tsv", ".smeter.tsv", ".frames.tsv", ".fft")]
    if any(not path.is_file() for path in needed):
        if required:
            missing = [p.name for p in needed if not p.is_file()]
            raise ValueError(f"Missing required sidecars for {prefix}: {missing}")
        return [prefix, "partial-sidecars", str(audio.stat().st_size), "0", "", "", "0", "0"]
    packets = rows(base.with_suffix(".packets.tsv"))
    meters = rows(base.with_suffix(".smeter.tsv"))
    frames = rows(base.with_suffix(".frames.tsv"))
    if not packets or not meters or (prefix.endswith("-wide") and not frames):
        raise ValueError(f"Missing sidecar rows for {prefix}")
    packet_cursors = [(int(x["arrival_unix_ms"]), int(x["byte_cursor"])) for x in packets]
    if any(t2 < t1 or b2 <= b1 for (t1, b1), (t2, b2) in pairwise(packet_cursors)):
        raise ValueError(f"Non-monotonic audio packet data in {prefix}")
    if packet_cursors[-1][1] != audio.stat().st_size:
        raise ValueError(f"Final packet cursor differs from {audio.name} size")
    if extension == ".s16":
        if audio.stat().st_size % 2:
            raise ValueError(f"Odd byte count in PCM audio {audio.name}")
        samples = audio.stat().st_size // 2
        kind = "PCM-s16le"
    else:
        data = audio.read_bytes()
        position = 0
        samples = 0
        while position < len(data):
            remaining = len(data) - position
            if remaining < 8 or data[position:position + 4] != b"SYNC" or data[position + 4] > 88:
                raise ValueError(f"Invalid ADPCM header at byte {position} in {audio.name}")
            length = min(1009, remaining)
            samples += 2 * max(0, length - 8)
            position += length
        kind = "OpenWebRX-IMA-ADPCM"
    fft = base.with_suffix(".fft")
    frame_cursors = [int(row["byte_cursor"]) for row in frames]
    if any(cur <= prev or cur % 2053 for prev, cur in pairwise([0] + frame_cursors)):
        raise ValueError(f"Invalid waterfall frame alignment for {prefix}")
    if (frame_cursors[-1] if frames else 0) != fft.stat().st_size:
        raise ValueError(f"Final FFT cursor differs from {fft.name} size")
    intervals = [t2 - t1 for (t1, _), (t2, _) in pairwise(packet_cursors)]
    gaps = max(intervals, default=0)
    return [prefix, kind, str(samples), str(len(packets)),
            str(int(packet_cursors[0][0])), str(int(packet_cursors[-1][0])),
            str(median(intervals)) if intervals else "0", str(gaps)]


def audit(directory: Path) -> None:
    writer = csv.writer(__import__("sys").stdout, delimiter="\t", lineterminator="\n")
    writer.writerow(("channel", "format", "decoded_samples_or_bytes", "packets",
                     "first_arrival_unix_ms", "last_arrival_unix_ms",
                     "median_interarrival_ms", "max_interarrival_ms"))
    for prefix, extension in REQUIRED_CHANNELS.items():
        writer.writerow(check_stream(directory, prefix, extension))
    for prefix, extension in OPTIONAL_CHANNELS.items():
        if (directory / f"{prefix}.monitor").is_file() or (
                directory / f"{prefix}-1{extension}").is_file():
            writer.writerow(check_stream(directory, prefix, extension, required=False))
    if (directory / "NM-high.monitor").is_file():
        writer.writerow(["NM-high", "monitor-only/unavailable", "0", "0", "", "", "0", "0"])
    survey = directory / "survey"
    if survey.is_dir():
        files = sorted(p for p in survey.iterdir() if p.name.startswith("GRID-") and p.suffix == ".s16")
        receipt = directory / "grid.sha256"
        if receipt.is_file():
            recorded = {}
            for line in receipt.read_text(encoding="ascii").splitlines():
                digest, name = line.split(None, 1)
                name = name.strip()
                if name.startswith("survey/"):
                    recorded[name] = digest
            for path in files:
                name = f"survey/{path.name}"
                actual = hashlib.sha256(path.read_bytes()).hexdigest()
                if recorded.get(name) != actual:
                    raise ValueError(f"Grid checksum differs or is missing for {name}")
        writer.writerow(["survey-bank", "scheduled PCM", str(len(files)), "n/a", "n/a", "n/a", "n/a", "n/a"])
    print("Validated required streams and all available optional stream records.",
          file=__import__("sys").stderr)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("restored_inputs", type=Path)
    args = parser.parse_args()
    audit(args.restored_inputs)

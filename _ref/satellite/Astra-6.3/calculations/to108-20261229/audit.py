"""Validate restored OpenWebRX streams and reproduce the seven-channel packet audit."""
import argparse
import csv
from datetime import datetime, timezone
from itertools import pairwise
from pathlib import Path
from statistics import median
import sys

MAIN = ("FW-bottom", "FW-high", "FW-low", "FW-wide", "NM-beacon", "NM-wide", "NTX-wide")
CHECKS = ("FW-bandcheck", "FW-check", "NM-bandcheck", "NM-check")


def utc(ms):
    return datetime.fromtimestamp(ms / 1000, timezone.utc).isoformat(timespec="milliseconds")


def cursors(path, raw):
    with path.open(newline="") as stream:
        pairs = [(int(r["arrival_unix_ms"]), int(r["byte_cursor"]))
                 for r in csv.DictReader(stream, delimiter="\t")]
    if any(a > b or x >= y for (a, x), (b, y) in pairwise(pairs)):
        raise ValueError(f"Out-of-order time or cursor in {path}")
    if (pairs and pairs[0][1] <= 0) or (pairs[-1][1] if pairs else 0) != raw.stat().st_size:
        raise ValueError(f"Cursor or size mismatch for {raw}")
    return pairs


def audit(directory, channel):
    name = channel + "-1"
    base = directory / name
    pcm = channel.startswith("FW-")
    raw = base.with_suffix(".s16" if pcm else ".adpcm")
    rows = cursors(base.with_suffix(".packets.tsv"), raw)
    if len(rows) < 2:
        raise ValueError(f"Insufficient packets for {raw}")
    byte_count = rows[-1][1]
    if pcm:
        if byte_count % 2:
            raise ValueError(f"Incomplete PCM sample in {raw}")
        encoding, samples = "PCM-s16le", byte_count // 2
    else:
        full, tail = divmod(byte_count, 1009)
        encoding = "OpenWebRX-IMA-ADPCM"
        samples = 2 * (1001 * full + max(0, tail - 8))
        with raw.open("rb") as stream:
            for index in range(full + int(tail >= 8)):
                block = stream.read(1009)
                if block[:4] != b"SYNC" or block[4] > 88:
                    raise ValueError(f"Invalid ADPCM header at block {index} in {raw}")
    if channel in MAIN or "bandcheck" in channel:
        cursors(base.with_suffix(".frames.tsv"), base.with_suffix(".fft"))
    elapsed = [b - a for (a, _), (b, _) in pairwise(rows)]
    return [name, encoding, 48000, utc(rows[0][0]), utc(rows[-1][0]), samples,
            f"{samples/48000:.3f}", len(rows), median(elapsed), max(elapsed), True]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="directory created by restore.py")
    data = parser.parse_args().directory
    for channel in CHECKS:
        audit(data, channel)  # These receiver checks precede the main audit.
    writer = csv.writer(sys.stdout, delimiter="\t", lineterminator="\n")
    writer.writerow("prefix format nominal_samples_per_s first_packet_utc last_packet_utc "
                    "samples audio_seconds packet_count median_interarrival_ms "
                    "max_interarrival_ms matches_byte_count".split())
    for channel in MAIN:
        writer.writerow(audit(data, channel))

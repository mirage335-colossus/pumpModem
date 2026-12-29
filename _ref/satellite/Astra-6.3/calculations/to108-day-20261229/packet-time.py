"""Descriptive statistics on packet timestamps, without decoding or processing audio."""
import csv
from itertools import combinations
from pathlib import Path
from statistics import median
import sys

root = Path(sys.argv[1])
start = 1798565400  # 17:30 UTC
print("channel\tminute_utc\tp01_arrival_minus_duration_s\tchange_from_first_s\tmedian_pairwise_slope_ppm")
for channel in ("FW-wide", "NM-wide", "NM-beacon", "NTX-wide"):
    bins = [[] for _ in range(15)]
    with (root / (channel + "-1.packets.tsv")).open() as f:
        for row in csv.DictReader(f, delimiter="\t"):
            t = int(row["arrival_unix_ms"]) / 1000
            minute = int((t - start) // 60)
            if not 0 <= minute < len(bins):
                continue
            cursor = int(row["byte_cursor"])
            blocks, tail = divmod(cursor, 1009)
            samples = cursor // 2 if channel.startswith("FW") else 2 * (1001*blocks + max(0, tail-8))
            bins[minute].append(t - samples / 48000)
    origins = [sorted(b)[len(b)//100] for b in bins]
    ppm = median(1e6 * (origins[j] - origins[i]) / (60 * (j-i))
                 for i, j in combinations(range(len(bins)), 2))
    for i, o in enumerate(origins):
        print(f"{channel}\t17:{30+i}\t{o:.6f}\t{o-origins[0]:.6f}\t{ppm:.3f}")

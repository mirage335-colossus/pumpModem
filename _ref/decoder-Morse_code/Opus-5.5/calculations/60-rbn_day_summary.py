#!/usr/bin/env python3
"""60-rbn_day_summary.py -- summary statistics for one Reverse Beacon Network
(RBN) daily raw-spot archive (https://data.reversebeacon.net/rbn_history/YYYYMMDD.zip).

Purpose: document the archive format and what it can reveal (speed, SNR,
frequency resolution, spot types, skimmer counts) for the Morse-decoder data
inventory in research_notes/60-data-sources-and-datasets.md.  Prints aggregate
statistics only (no callsigns, no per-spot rows), so the output can be kept in
the repository without redistributing RBN records.

Stdlib only.  Run with an isolated interpreter on an untrusted download:
    python3 -I 60-rbn_day_summary.py /path/to/YYYYMMDD.zip
"""
import collections
import csv
import io
import sys
import zipfile


def quantiles(sorted_vals, qs):
    n = len(sorted_vals)
    out = []
    for q in qs:
        if n == 0:
            out.append(None)
            continue
        pos = q * (n - 1)
        lo = int(pos)
        hi = min(lo + 1, n - 1)
        frac = pos - lo
        out.append(sorted_vals[lo] * (1 - frac) + sorted_vals[hi] * frac)
    return out


def main(path):
    z = zipfile.ZipFile(path)
    names = [i.filename for i in z.infolist()]
    print("archive members:", names)
    f = io.TextIOWrapper(z.open(names[0]), encoding="utf-8", errors="replace", newline="")
    rdr = csv.reader(f)
    header = next(rdr)
    print("header fields:", header)
    idx = {h: i for i, h in enumerate(header)}
    rows = 0
    tx_mode = collections.Counter()
    spot_type = collections.Counter()
    skimmers = set()
    dx_cw = set()
    cw_speed = []
    cw_db = []
    freq_has_decimal = 0
    freq_nonzero_decimal = 0
    seconds_nonzero = 0
    db_by_speed_bucket = collections.defaultdict(list)
    per_dx_spots = collections.Counter()
    for r in rdr:
        if len(r) != len(header):
            continue
        rows += 1
        tm = r[idx["tx_mode"]]
        tx_mode[tm] += 1
        spot_type[r[idx["mode"]]] += 1
        skimmers.add(r[idx["callsign"]])
        fr = r[idx["freq"]]
        if "." in fr:
            freq_has_decimal += 1
            if not fr.endswith(".0"):
                freq_nonzero_decimal += 1
        if not r[idx["date"]].endswith(":00"):
            seconds_nonzero += 1
        if tm != "CW":
            continue
        dx_cw.add(r[idx["dx"]])
        per_dx_spots[r[idx["dx"]]] += 1
        try:
            sp = int(r[idx["speed"]])
            db = int(r[idx["db"]])
        except ValueError:
            continue
        cw_speed.append(sp)
        cw_db.append(db)
        b = "<15" if sp < 15 else ("15-24" if sp < 25 else ("25-34" if sp < 35 else ">=35"))
        db_by_speed_bucket[b].append(db)
    print("rows:", rows)
    print("tx_mode counts:", dict(tx_mode.most_common()))
    print("spot-type ('mode' column) counts:", dict(spot_type.most_common()))
    print("distinct skimmers (all modes):", len(skimmers))
    print("distinct spotted CW calls:", len(dx_cw))
    print("freq values with a decimal point: %d of %d; non-.0 decimals: %d" % (freq_has_decimal, rows, freq_nonzero_decimal))
    print("timestamps with non-zero seconds: %d of %d" % (seconds_nonzero, rows))
    cw_speed.sort()
    cw_db.sort()
    qs = [0.01, 0.1, 0.25, 0.5, 0.75, 0.9, 0.99]
    print("CW spots with numeric speed/SNR:", len(cw_speed))
    print("CW speed WPM quantiles", qs, ":", quantiles(cw_speed, qs))
    print("CW SNR dB quantiles", qs, ":", quantiles(cw_db, qs))
    print("CW speed min/max:", cw_speed[0], cw_speed[-1])
    print("CW SNR min/max:", cw_db[0], cw_db[-1])
    for b in ["<15", "15-24", "25-34", ">=35"]:
        v = sorted(db_by_speed_bucket[b])
        print("  speed %-6s n=%7d  median SNR dB=%s" % (b, len(v), quantiles(v, [0.5])[0]))
    hist = collections.Counter((s // 5) * 5 for s in cw_speed)
    print("CW speed histogram (5-WPM bins, spot counts):", sorted(hist.items()))
    hdb = collections.Counter((d // 5) * 5 for d in cw_db)
    print("CW SNR histogram (5-dB bins, spot counts):", sorted(hdb.items()))
    counts = sorted(per_dx_spots.values(), reverse=True)
    top1pct = max(1, len(counts) // 100)
    print("CW spots per spotted call: median=%s, top 1%% of calls hold %.1f%% of spots" % (
        quantiles(sorted(counts), [0.5])[0], 100.0 * sum(counts[:top1pct]) / max(1, sum(counts))))


if __name__ == "__main__":
    main(sys.argv[1])

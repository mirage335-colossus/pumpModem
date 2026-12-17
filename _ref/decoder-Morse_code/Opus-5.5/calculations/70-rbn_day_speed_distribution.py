#!/usr/bin/env python3
"""70-rbn_day_speed_distribution.py -- CW speed and spot-type summary of one RBN day.

Purpose: measured-data summary for research note 70 (Morse usage and prevalence).
Input:   Reverse Beacon Network daily archive zip, e.g.
         https://data.reversebeacon.net/rbn_history/YYYYMMDD.zip
         (one CSV: callsign,de_pfx,de_cont,freq,band,dx,dx_pfx,dx_cont,mode,db,date,speed,tx_mode;
         'callsign' is the skimmer, 'dx' the spotted station, 'mode' the spot type
         CQ/BEACON/NCDXF B/DX, 'speed' the skimmer's WPM estimate, 'tx_mode' CW/RTTY/...).
Usage:   python3 -I 70-rbn_day_speed_distribution.py DAY.zip [label]
Stdlib only; archive content is parsed as data, never executed.

Scope and biases (see notes): skimmers decode only signals they can decode,
mostly CQ/TEST calls with the callsign repeated; hand-sent signals with poor
spacing, conversational (non-CQ) CW and signals below skimmer SNR thresholds
are under-represented; FT8 spots are not archived by RBN; one transmission is
reported by many skimmers (spots are reports, not transmissions). Speeds are
skimmer estimates. Speeds <5 or >80 WPM are dropped as artefacts.
"""
import csv
import io
import statistics
import sys
import zipfile
from collections import Counter, defaultdict


def pct(sorted_vals, p):
    if not sorted_vals:
        return float("nan")
    k = (len(sorted_vals) - 1) * p
    f = int(k)
    c = min(f + 1, len(sorted_vals) - 1)
    return sorted_vals[f] + (sorted_vals[c] - sorted_vals[f]) * (k - f)


def main(path, label):
    zf = zipfile.ZipFile(path)
    name = zf.namelist()[0]
    tx_modes = Counter()
    spot_types = Counter()
    skimmers = set()
    cw_speeds = []                     # per spot, CW CQ/DX spots (non-beacon)
    beacon_speeds = []                 # per spot, BEACON + NCDXF B
    per_call = defaultdict(list)       # CW CQ/DX speeds per spotted call
    dropped = 0
    with zf.open(name) as raw:
        rd = csv.DictReader(io.TextIOWrapper(raw, encoding="utf-8", errors="replace"))
        for row in rd:
            txm = (row.get("tx_mode") or "").strip()
            typ = (row.get("mode") or "").strip()
            tx_modes[txm] += 1
            spot_types[(txm, typ)] += 1
            skimmers.add(row.get("callsign"))
            if txm != "CW":
                continue
            try:
                wpm = int(row.get("speed") or "")
            except ValueError:
                dropped += 1
                continue
            if wpm < 5 or wpm > 80:
                dropped += 1
                continue
            if typ in ("BEACON", "NCDXF B"):
                beacon_speeds.append(wpm)
            else:
                cw_speeds.append(wpm)
                per_call[row.get("dx")].append(wpm)
    total = sum(tx_modes.values())
    print("RBN day summary (measured): %s  [%s]" % (label, name))
    print("Total spots: %d; distinct skimmers: %d" % (total, len(skimmers)))
    print("Spots by tx_mode: " + ", ".join("%s=%d (%.1f%%)" % (k or '?', v, 100.0 * v / total)
                                           for k, v in tx_modes.most_common()))
    print("Spots by (tx_mode, type): " + ", ".join("%s/%s=%d" % (a or '?', b or '?', v)
                                                   for (a, b), v in spot_types.most_common()))
    print("CW speed values dropped (<5, >80 or blank): %d" % dropped)
    s = sorted(cw_speeds)
    print()
    print("CW non-beacon spots: n=%d" % len(s))
    if s:
        print("  per-spot WPM: mean %.1f; p10 %.0f; p25 %.0f; median %.0f; p75 %.0f; p90 %.0f"
              % (statistics.fmean(s), pct(s, .10), pct(s, .25), pct(s, .5), pct(s, .75), pct(s, .90)))
        bins = Counter(min(w // 5 * 5, 45) for w in s)
        print("  per-spot histogram (5-WPM bins, 45=45+): " +
              ", ".join("%d-%s:%.1f%%" % (b, ("%d" % (b + 4)) if b < 45 else "", 100.0 * bins[b] / len(s))
                        for b in sorted(bins)))
    meds = sorted(statistics.median(v) for v in per_call.values())
    print("CW spotted callsigns (non-beacon): n=%d" % len(meds))
    if meds:
        n = len(meds)
        print("  per-callsign median WPM: p10 %.1f; p25 %.1f; median %.1f; p75 %.1f; p90 %.1f"
              % (pct(meds, .10), pct(meds, .25), pct(meds, .5), pct(meds, .75), pct(meds, .90)))
        for thr in (12, 15, 18):
            print("  share of callsigns with median <= %d WPM: %.1f%%" % (thr, 100.0 * sum(m <= thr for m in meds) / n))
        for thr in (30, 35, 40):
            print("  share of callsigns with median >= %d WPM: %.1f%%" % (thr, 100.0 * sum(m >= thr for m in meds) / n))
    b = sorted(beacon_speeds)
    print("CW beacon spots (BEACON + NCDXF B): n=%d" % len(b))
    if b:
        print("  beacon WPM: p10 %.0f; median %.0f; p90 %.0f" % (pct(b, .1), pct(b, .5), pct(b, .9)))


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit("usage: 70-rbn_day_speed_distribution.py DAY.zip [label]")
    main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else "")

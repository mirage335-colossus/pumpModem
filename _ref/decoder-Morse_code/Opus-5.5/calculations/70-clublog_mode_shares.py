#!/usr/bin/env python3
"""70-clublog_mode_shares.py -- annual mode shares from Club Log's public modes.csv.

Purpose: measured-data summary for research note 70 (Morse usage and prevalence).
Input:   Club Log daily QSO counts by mode, https://clublog.org/modes.csv
         (columns Date,Phone,CW,PSK,RTTY,FT8,FT4,Other; one row per QSO date;
         counts are QSOs currently stored in Club Log, i.e. uploaded logs).
Usage:   python3 -I 70-clublog_mode_shares.py /path/to/modes.csv > 70-clublog_mode_shares.out.txt
Stdlib only. The CSV is treated as untrusted data: parsed numerically, never evaluated.

Scope/biases (see notes): Club Log is used mainly by DXers, contesters and
DXpeditions; each QSO is counted once per uploading log (a QSO between two
uploaders counts twice); contest weekends dominate some days; uploads for
recent dates are incomplete (late uploads keep arriving), so the final
partial year is flagged.
"""
import csv
import datetime
import statistics
import sys
from collections import OrderedDict

MODES = ["Phone", "CW", "PSK", "RTTY", "FT8", "FT4", "Other"]


def main(path):
    years = OrderedDict()
    weekday = OrderedDict()   # Monday-Thursday only: fewer contest weekends
    daily_shares = OrderedDict()
    last_date = None
    with open(path, newline="") as fh:
        rd = csv.reader(fh)
        header = next(rd)
        if header != ["Date"] + MODES:
            sys.exit("unexpected header: %r" % (header,))
        for row in rd:
            if len(row) != 8:
                continue
            date = row[0]
            y = date[:4]
            vals = [int(v) for v in row[1:]]
            acc = years.setdefault(y, [0] * 7)
            for i, v in enumerate(vals):
                acc[i] += v
            if datetime.date.fromisoformat(date).weekday() <= 3:
                wacc = weekday.setdefault(y, [0] * 7)
                for i, v in enumerate(vals):
                    wacc[i] += v
            tot_d = sum(vals)
            if tot_d > 0:
                daily_shares.setdefault(y, []).append([100.0 * v / tot_d for v in vals])
            last_date = date
    print("Club Log modes.csv annual totals and shares (measured; QSO-date basis)")
    print("Last date in file: %s (final year partial; recent months under-uploaded)" % last_date)
    print()
    hdr = "Year  Total_QSOs  " + "  ".join("%6s%%" % m[:6] for m in MODES) + "   CW/PSK  CW/(PSK+RTTY)"
    print(hdr)
    for y, acc in years.items():
        tot = sum(acc)
        shares = [100.0 * a / tot for a in acc]
        cw, psk, rtty = acc[1], acc[2], acc[3]
        ratio = cw / psk if psk else float("inf")
        ratio2 = cw / (psk + rtty) if (psk + rtty) else float("inf")
        print("%s %11d  " % (y, tot) + "  ".join("%6.2f%%" % s for s in shares)
              + "   %6.1f  %8.2f" % (ratio, ratio2))
    print()
    print("Monday-Thursday QSO dates only (reduces weekend-contest weighting)")
    print("Year  " + "  ".join("%6s%%" % m[:6] for m in MODES) + "   CW/PSK")
    for y, acc in weekday.items():
        tot = sum(acc)
        print("%s  " % y + "  ".join("%6.2f%%" % (100.0 * a / tot) for a in acc)
              + "   %6.1f" % (acc[1] / acc[2] if acc[2] else float("inf")))
    print()
    print("Median of daily shares (each QSO date weighted equally)")
    print("Year  " + "  ".join("%6s%%" % m[:6] for m in MODES))
    for y, rows in daily_shares.items():
        med = [statistics.median(r[i] for r in rows) for i in range(7)]
        print("%s  " % y + "  ".join("%6.2f%%" % m for m in med))
    print()
    print("Absolute annual QSO counts by mode")
    print("Year  " + "  ".join("%10s" % m for m in MODES))
    for y, acc in years.items():
        print("%s  " % y + "  ".join("%10d" % a for a in acc))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: 70-clublog_mode_shares.py modes.csv")
    main(sys.argv[1])

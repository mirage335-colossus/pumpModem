#!/usr/bin/env python3
"""Extract the compact, reproducible table from native probe logs."""
import re
import sys
from pathlib import Path

if len(sys.argv) != 3:
    raise SystemExit("usage: summarize.py ACTIVE_LOG LATE31_LOG")

line_re = re.compile(r"^raw width_sweep side=(\S+) width_hz=(\d+) windows=(\d+) .*?snr_db=(\S+) apparent_cn0_dbhz=(\S+) equivalent_2500hz_db=(\S+)$")
base_re = re.compile(r"^raw whole (20|48)hz windows=(\d+) .*?excess_snr_db=(\S+)")

print("case\tmeasure\tside\twidth_hz\twindows\tsnr_db\tapparent_cn0_dbhz\tequivalent_2500hz_db")
for case, path in zip(("active", "late31_control"), sys.argv[1:]):
    found = set()
    expected_count = 1290 if case == "active" else 1289
    baseline = set()
    for line in Path(path).read_text().splitlines():
        match = line_re.match(line)
        if match:
            side, width, windows, snr, cn0, eq = match.groups()
            if int(windows) != expected_count or (side, width) in found:
                raise SystemExit(f"{path}: mismatched or duplicate sweep measurement")
            print(f"{case}\twidth_sweep\t{side}\t{width}\t{windows}\t{snr}\t{cn0}\t{eq}")
            found.add((side, width))
        match = base_re.match(line)
        if match:
            width, windows, snr = match.groups()
            if int(windows) != expected_count or width in baseline:
                raise SystemExit(f"{path}: mismatched or duplicate baseline measurement")
            baseline.add(width)
            print(f"{case}\tarchived_baseline\tlegacy\t{width}\t{windows}\t{snr}\tNA\tNA")
    if baseline != {"20","48"} or found != {(s,str(w)) for s in ("side160", "side240")
                                             for w in (12,20,32,48,64,80,96,128)}:
        raise SystemExit(f"{path}: expected 16 side/width rows, found {len(found)}")

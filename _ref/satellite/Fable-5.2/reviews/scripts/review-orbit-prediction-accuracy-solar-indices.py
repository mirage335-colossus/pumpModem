#!/usr/bin/env python3
"""Solar indices for the periods of the studies cited in review-orbit-prediction-accuracy.md.

Standard library only; run as
    python3 -I review-orbit-prediction-accuracy-solar-indices.py observed-solar-cycle-indices.json

Input: one copy of
    https://services.swpc.noaa.gov/json/solar-cycle/observed-solar-cycle-indices.json
(NOAA SWPC, retrieved 2026-12-18 00:07 UTC; temporary, not kept in the repository).
Values are [measured] monthly means; "smoothed" is SWPC's 13-month smoothed value and
is -1.0 where not yet available.
"""
import json
import sys

d = json.load(open(sys.argv[1]))
m = {r["time-tag"]: r for r in d}


def show(tag, note=""):
    r = m[tag]
    print(f"{tag}  SSN {r['ssn']:6.1f}  smoothed SSN {r['smoothed_ssn']:6.1f}  "
          f"F10.7 {r['f10.7']:7.2f}  smoothed F10.7 {r['smoothed_f10.7']:6.1f}  {note}")


def cycle_max(a, b):
    best = max((r for r in d if a <= r["time-tag"] <= b), key=lambda r: r["smoothed_ssn"])
    return best["time-tag"], best["smoothed_ssn"], best["smoothed_f10.7"]


print("records:", len(d), " last:", d[-1]["time-tag"])
print()
print("Smoothed maxima (month, smoothed SSN, smoothed F10.7; -1.0 = not in file)")
print("  cycle 23:", cycle_max("1998-01", "2004-01"))
print("  cycle 24:", cycle_max("2011-01", "2016-01"))
print("  cycle 25:", cycle_max("2022-01", "2026-12"))
print()
print("Study periods")
show("2003-10", "Halloween storms (comparison case in Parker & Linares)")
show("2006-06", "Kelso 2007 GPS comparison window")
show("2009-06", "Aida & Kirschner low-flux case")
show("2011-12", "Aida & Kirschner high-flux case")
show("2014-09", "Riesing, ISS-deployed Flock 1B")
show("2021-08", "Kovar et al., Lucky-7 GPS campaign")
show("2022-02", "Starlink Group 4-7 loss (Fang et al.)")
show("2024-05", "Gannon storm")
show("2024-10", "October 2024 storm; cycle 25 smoothed maximum")
show("2026-04", "Jankovic Starlink sample")
print()
print("Cycle 25 from the maximum to the latest month")
for r in d:
    if r["time-tag"] >= "2024-07":
        show(r["time-tag"])
y26 = [r["f10.7"] for r in d if r["time-tag"].startswith("2026")]
print()
print(f"2026 monthly F10.7 range so far: {min(y26):.1f} to {max(y26):.1f} sfu")

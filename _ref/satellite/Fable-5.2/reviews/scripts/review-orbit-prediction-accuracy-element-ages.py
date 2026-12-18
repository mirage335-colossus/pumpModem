#!/usr/bin/env python3
"""Element-set age and drag-term statistics for one CelesTrak GP snapshot.

Standard library only; run as
    python3 -I review-orbit-prediction-accuracy-element-ages.py SNAPSHOT.csv "2026-12-18T00:07:14"

SNAPSHOT.csv is the CSV returned once by
    https://celestrak.org/NORAD/elements/gp.php?GROUP=amateur&FORMAT=csv
(retrieved 2026-12-18 00:07:14 UTC; the snapshot itself is temporary and is
not kept in the repository, so the saved .out.txt is the record).

[measured]  element age = retrieval time - EPOCH, one snapshot, one moment.
[derived]   drag term = (MEAN_MOTION_DOT [rev/day^2, i.e. ndot/2]) * 2*pi*a,
            the along-track displacement per day^2 that the element set itself
            attributes to drag.  A fractional error eps in the mean density over
            the prediction span gives an along-track error of roughly
            eps * drag_term * t^2.  SGP4 uses BSTAR, not ndot, so this is a
            proxy for scale only.
"""
import csv
import datetime as dt
import math
import sys

MU = 398600.4418
RE = 6378.137

path = sys.argv[1]
now = dt.datetime.fromisoformat(sys.argv[2])

rows = list(csv.DictReader(open(path, newline="")))
recs = []
for r in rows:
    ep = dt.datetime.fromisoformat(r["EPOCH"])
    age_h = (now - ep).total_seconds() / 3600.0
    n = float(r["MEAN_MOTION"]) * 2 * math.pi / 86400.0
    a = (MU / n ** 2) ** (1.0 / 3.0)
    e = float(r["ECCENTRICITY"])
    v = math.sqrt(MU / a)
    nd2 = float(r["MEAN_MOTION_DOT"])
    recs.append({
        "name": r["OBJECT_NAME"], "id": int(r["NORAD_CAT_ID"]), "epoch": r["EPOCH"][:19],
        "age_h": age_h, "hp": a * (1 - e) - RE, "ha": a * (1 + e) - RE, "e": e,
        "inc": float(r["INCLINATION"]), "bstar": float(r["BSTAR"]), "nd2": nd2,
        "drag": nd2 * 2 * math.pi * a, "v": v, "etype": r["EPHEMERIS_TYPE"],
    })


def quantile(xs, p):
    xs = sorted(xs)
    k = (len(xs) - 1) * p
    f = int(k)
    c = min(f + 1, len(xs) - 1)
    return xs[f] + (xs[c] - xs[f]) * (k - f)


print(f"snapshot: {path.split('/')[-1]}  retrieved {now.isoformat()} UTC  objects: {len(recs)}")
print(f"ephemeris types present: {sorted(set(r['etype'] for r in recs))}")
six = [r for r in recs if r["id"] >= 100000]
print(f"objects with catalogue number >= 100000: {len(six)}: " + ", ".join(f"{r['name']} ({r['id']})" for r in six))
print()
ages = [r["age_h"] for r in recs]
print("[measured] element age at retrieval, hours")
for label, p in (("min", 0.0), ("q10", 0.10), ("q25", 0.25), ("median", 0.5), ("q75", 0.75), ("q90", 0.90), ("q95", 0.95), ("max", 1.0)):
    print(f"   {label:7s} {quantile(ages, p):6.1f}")
for lim in (12, 24, 48):
    print(f"   older than {lim:2d} h: {sum(1 for x in ages if x > lim):3d} of {len(ages)}")
print()

print("[measured] age by perigee band (count, median h, max h)")
for lo, hi in ((0, 350), (350, 450), (450, 600), (600, 900), (900, 2500), (2500, 1e9)):
    sel = [r["age_h"] for r in recs if lo <= r["hp"] < hi]
    if sel:
        print(f"   perigee {lo:5.0f}-{hi if hi < 1e8 else float('inf'):>6} km: n={len(sel):3d} median {quantile(sel, 0.5):5.1f} max {max(sel):5.1f}")
print()

print("[derived] drag term per object: km of along-track displacement per day^2 that the")
print("          element set attributes to drag, and the error for a density misprediction eps")
print(f"{'object':28s} {'id':>6s} {'hp':>6s} {'ha':>6s} {'age h':>6s} {'ndot/2':>10s} {'km/d^2':>8s} | eps=0.15 at 1/3/7 d | eps=1.0 at 1/3/7 d (km)")
for r in sorted(recs, key=lambda x: x["hp"]):
    d = r["drag"]
    c15 = "/".join(f"{0.15 * d * t * t:.1f}" for t in (1, 3, 7))
    c100 = "/".join(f"{1.0 * d * t * t:.1f}" for t in (1, 3, 7))
    print(f"{r['name'][:28]:28s} {r['id']:6d} {r['hp']:6.0f} {r['ha']:6.0f} {r['age_h']:6.1f} {r['nd2']:10.2e} {d:8.3f} | {c15:>18s} | {c100}")
print()

print("[derived] drag term by perigee band (median and max, km/day^2)")
for lo, hi in ((0, 350), (350, 450), (450, 600), (600, 900), (900, 2500)):
    sel = [r["drag"] for r in recs if lo <= r["hp"] < hi and r["ha"] < 2500]
    if sel:
        print(f"   perigee {lo:4d}-{hi:4d} km: n={len(sel):3d} median {quantile(sel, 0.5):7.3f} max {max(sel):7.3f} min {min(sel):7.3f}")
print()
for key in ("ES'HAIL 2", "PHASE 3B (AO-10)", "GREENCUBE (IO-117)", "ISS (ZARYA)"):
    for r in recs:
        if r["name"] == key:
            print(f"{key}: epoch {r['epoch']} age {r['age_h']:.1f} h  e={r['e']:.7f} i={r['inc']:.4f} deg  hp={r['hp']:.0f} ha={r['ha']:.0f} km  ndot/2={r['nd2']:.3e}")

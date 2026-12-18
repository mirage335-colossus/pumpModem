"""Fixed research inputs only. Run with a local gpredict_point and sgp4 2.25.
See ../tracking-comparison.md. No GUI, networking, modem, or radio control.
"""
from datetime import timedelta
from math import atan2, cos, degrees, dist, hypot, isfinite, sin
from pathlib import Path
from subprocess import run
import sys

from sgp4 import __version__, api, omm

from historical_geometry import Arc, C, D, RS2, U, dot, ground, load, site, sub

# Vallado verification distribution in sgp4 2.25, case 25954.
# Use only columns 1-69, excluding the validation sweep after line 2.
data = Path(api.__file__).with_name("SGP4-VER.TLE").read_text().splitlines()
geo = "\n".join(s[:69] for s in data if s.startswith(("1 25954", "2 25954")))
assert __version__ == "2.25" and api.accelerated
assert len(geo.splitlines()) == 2 and len(sys.argv) == 2
probe = Path(sys.argv[1]).resolve(strict=True)


def compare_inputs(arc):
    with Path(__file__).with_name("rs44-mean-elements.csv").open(newline="") as f:
        fields, = omm.parse_csv(f)
    assert [fields[k] for k in ("CENTER_NAME", "REF_FRAME", "TIME_SYSTEM",
                                "MEAN_ELEMENT_THEORY")] == ["EARTH", "TEME", "UTC", "SGP4"]
    sat = api.Satrec()
    omm.initialize(sat, fields, api.WGS72)
    for field in ("satnum", "intldesg", "classification", "ephtype", "elnum",
                  "revnum", "bstar", "ecco", "inclo", "nodeo", "argpo", "mo",
                  "no_kozai", "ndot", "nddot"):
        a, b = getattr(sat, field), getattr(arc.sat, field)
        assert a == b or (isinstance(a, float) and abs(a-b) < 1e-14), field
    ds = ((sat.jdsatepoch - arc.sat.jdsatepoch)
          + (sat.jdsatepochF - arc.sat.jdsatepochF)) * 86400
    print(f"RS2 CSV vs TLE epoch difference {ds:+.9f} s")
    assert abs(ds) < 1e-6
    for t in (-240, 0, 240):
        code, r, v = sat.sgp4(arc.day, arc.fr + t / 86400)
        assert code == 0
        r0, v0 = arc.state(t)
        assert dist(r, r0) < 1e-5 and dist(v, v0) < 1e-8
        print(f"{t:+4d} s  position separation {dist(r, r0)*1000:.9f} m"
              f"  velocity separation {dist(v, v0)*1000:.12f} m/s")


def compare_identity(arc):
    # Synthetic identifier only. Never export this pair as spacecraft data.
    def relabel(line):
        body = line[:2] + "E8493" + line[7:68]
        checksum = sum(int(c) if c.isdigit() else int(c == "-") for c in body) % 10
        return body + str(checksum)

    pair = "\n".join(relabel(line) for line in RS2.splitlines())
    reference = load(pair)
    assert reference.satnum == 148493
    payload = f"{pair}\n{arc.day + arc.fr:.17g} 40 -78\n"
    returned = run([str(probe)], input=payload, text=True, capture_output=True,
                   timeout=5, check=True).stdout.split()
    # This records the pinned release's behavior, not an acceptance criterion.
    print(f"Synthetic E8493 identity: reference {reference.satnum}, Gpredict core {int(returned[0])}.")


def point(arc, tle, lat, lon, t, frequency):
    day = arc.day + (arc.fr + t / 86400)
    station = site(lat, lon)
    r, v = arc.state(t)
    pos, _, _ = ground(station, day)
    # Fixed nonpolar sites. East and north in the rotating local tangent plane.
    cx, sx = (component / hypot(*pos[:2]) for component in pos[:2])
    east = (-sx, cx, 0)
    north = (-cx*sin(station[0]), -sx*sin(station[0]), cos(station[0]))
    delta = sub(r, pos)
    az = degrees(atan2(dot(delta, east), dot(delta, north))) % 360
    el, length, rate = arc.look(station, t)
    payload = f"{tle}\n{day:.17g} {lat} {lon}\n"
    line = run([str(probe)], input=payload, text=True, capture_output=True,
               timeout=5, check=True).stdout.split()
    assert int(line[0]) == arc.sat.satnum
    assert int(line[1]) == int(arc.sat.method == "d")
    x, y, z, gaz, gel, glength, grate = map(float, line[2:])
    assert all(isfinite(float(s)) for s in line)
    separation = dist(r, (x, y, z))
    df = -(grate - rate)*frequency/C
    utc = (arc.t0 + timedelta(seconds=t)).isoformat()
    print(f"{arc.sat.satnum} {arc.sat.method} {utc} {lat} {lon} {frequency} Hz")
    print(f"  reference  {az:10.6f} {el:10.6f} {length:13.6f} {rate:+12.9f}"
          f" {-rate*frequency/C:+13.6f}")
    print(f"  Gpredict   {gaz:10.6f} {gel:10.6f} {glength:13.6f} {grate:+12.9f}"
          f" {-grate*frequency/C:+13.6f}")
    print(f"  separation {separation:.6f} km   Doppler difference {df:+.6f} Hz")
    if not t:
        print("  reference TEME km and km/s", *(f"{q:.9f}" for q in (*r, *v)))


print("Two calculations, no orbit truth. UTC, degrees N/E, zero height.")
print("Columns: azimuth deg, elevation deg, range km, rate km/s, -f*rate/c Hz.")
print("Separation in position space. Signed difference is Gpredict minus reference.")
leo = Arc("2020-05-01T16:36:13", RS2)
compare_inputs(leo)
compare_identity(leo)
for offset in (-240, 0, 240):
    point(leo, RS2, 40, -90, offset, U)
    point(leo, RS2, 40, -78, offset, D)
deep = Arc("2004-02-08T16:20:00", geo)
vectors = Path(api.__file__).with_name("tcppver.out").read_text().splitlines()
index = vectors.index("25954 xx") + 1
count = 0
for row in vectors[index:]:
    if "xx" in row:
        break
    minutes, *values = map(float, row.split()[:7])
    code, r, v = deep.sat.sgp4_tsince(minutes)
    assert code == 0 and dist(r, values[:3]) < 1e-6 and dist(v, values[3:]) < 1e-8
    count += 1
assert count == 26
print(f"Reference matched {count} distributed case 25954 state rows, including both epoch rows.")
deep = Arc("2004-02-08T16:20:00", geo)  # Restart for cross-implementation comparison.
for offset in (-43200, 0, 43200):
    point(deep, geo, 40, -90, offset, 10489750000)

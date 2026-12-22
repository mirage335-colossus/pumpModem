"""Render the two RS-44 passes from retained reports and local Natural Earth files.

See README.md for inputs, evidence and reproduction instructions.
This illustration has no radio, application or network dependencies.
"""
import csv
import hashlib
import json
import math
import re
import sys
import xml.etree.ElementTree as ET
from datetime import datetime, timezone
from html import escape
from pathlib import Path

DEMO = Path(__file__).resolve().parent
MEASUREMENTS = DEMO.parents[1] / "_ref/satellite/Astra-6.3/measurements"
EARLY = MEASUREMENTS / "rs44-20261222-am"
LATE = MEASUREMENTS / "dec22-second-pass"
TX = (30.503322, -97.801092)
HIGHLAND = (41.743088, -74.028727)  # rs44-morning.cpp, receiver site


def grid_center(grid):
    if not re.fullmatch(r"[A-R]{2}[0-9]{2}([a-x]{2})?", grid):
        raise ValueError(grid)
    west = -180 + 20*(ord(grid[0])-65) + 2*int(grid[2])
    south = -90 + 10*(ord(grid[1])-65) + int(grid[3])
    if len(grid) == 4:
        return south + .5, west + 1
    return south + (ord(grid[5])-97+.5)/24, west + (ord(grid[4])-97+.5)/12


def evidence():
    # The report in a reply is different from our SNR for that reply.
    observations = []
    for pass_no, source, time_key in [(1, EARLY/"cedar-ft4.csv", "slot_utc"),
                                      (2, LATE/"received.csv", "utc_slot")]:
        with source.open(encoding="utf-8") as stream:
            rows = [r for r in csv.DictReader(stream)
                    if r.get("relay", "RS-44") == "RS-44" and r.get("mode", "FT4") == "FT4"]
        seen = set()
        for row in rows:
            match = re.fullmatch(r"AB3PI (\w+) R?([+-]\d{2})", row["message"])
            if not match or match.groups() in seen:
                continue
            seen.add(match.groups())
            call, report = match.groups()
            grids = {m[1] for r in rows if (m := re.search(
                rf"\b{call} ([A-R]{{2}}\d\d)$", r["message"])) and m[1] != "RR73"}
            grid, = grids
            observations.append([pass_no, call, grid, int(report), "reply", row[time_key]])
    spots = (LATE/"pskreporter.md").read_text(encoding="utf-8")
    for xml in re.findall(r"<receptionReport [^>]+/>", spots):
        r = ET.fromstring(xml).attrib
        if r["mode"] != "FT4" or r["senderCallsign"] != "AB3PI":
            continue
        # Match a public observation to a played FT4 slot on this relay.
        when = datetime.fromtimestamp(int(r["flowStartSeconds"]), timezone.utc)
        slot = when.isoformat(timespec="milliseconds").replace("+00:00", "Z")
        with (LATE/"transmit.csv").open(encoding="utf-8") as stream:
            if not any(r["relay"] == "RS-44" and r["status"] == "local_playback"
                       and r["mode"] == "FT4" and datetime.fromisoformat(r["utc_slot"]) == when
                       for r in csv.DictReader(stream)):
                raise ValueError(f"Unmatched public report at {slot}")
        observations.append([2, r["receiverCallsign"], r["receiverLocator"],
                             int(r["sNR"]), "spot", slot])
    # SNR of AB3PI decoded from the independent receiver audio, not its message's R-11.
    if not (EARLY/"highland/261222_140000.wav").exists():
        raise ValueError("Missing Highland recording")
    observations.append([1, "W2NDG", "FN21xr", -14, "audio", "2026-12-22T14:00:00Z"])
    return sorted(observations, key=lambda row: row[-1])


def route(dest):
    # Great-circle interpolation between the ground endpoints only.
    def unit(point):
        lat, lon = map(math.radians, point)
        return math.cos(lat)*math.cos(lon), math.cos(lat)*math.sin(lon), math.sin(lat)
    a, b = unit(TX), unit(dest)
    angle = math.acos(sum(x*y for x, y in zip(a, b)))
    points = []
    for k in range(65):
        u, v = math.sin(angle*(1-k/64)), math.sin(angle*k/64)
        x, y, z = (u*p + v*q for p, q in zip(a, b))
        points.append(project(math.degrees(math.atan2(z, math.hypot(x, y))),
                              math.degrees(math.atan2(y, x))))
    return points, angle*6371.0088


P1, P2 = map(math.radians, (29.5, 45.5))
N = (math.sin(P1) + math.sin(P2)) / 2
C = math.cos(P1)**2 + 2*N*math.sin(P1)


def project(lat, lon):
    """Spherical Albers, centered at 38° N, 96° W."""
    rho = math.sqrt(C - 2*N*math.sin(math.radians(lat))) / N
    theta = N*math.radians(lon+96)
    rho0 = math.sqrt(C - 2*N*math.sin(math.radians(38))) / N
    return 735+1690*rho*math.sin(theta), 600+1690*(rho*math.cos(theta)-rho0)


def path(points):
    return "M" + " ".join(f"{x:.1f},{y:.1f}" for x, y in points)


def simplify(pts, tol=.42):
    """Douglas-Peucker in figure coordinates, using squared pixel distance."""
    if len(pts) < 3:
        return pts
    x, y = pts[0]
    dx, dy = pts[-1][0]-x, pts[-1][1]-y
    d = dx*dx + dy*dy or 1
    furthest, split = 0, 0
    for i, (px, py) in enumerate(pts[1:-1], 1):
        a, b = px-x, py-y
        t = min(1, max(0, (a*dx + b*dy)/d))
        dist = (a-t*dx)**2 + (b-t*dy)**2
        if dist > furthest:
            furthest, split = dist, i
    if furthest <= tol*tol:
        return [pts[0], pts[-1]]
    return simplify(pts[:split+1], tol)[:-1] + simplify(pts[split:], tol)


def basemap(source, digest, key, regions, color, edge):
    raw = Path(source).read_bytes()
    if hashlib.sha256(raw).hexdigest() != digest:
        raise ValueError(f"Unexpected Natural Earth input {source}")
    for feature in json.loads(raw)["features"]:
        props, geom = feature["properties"], feature["geometry"]
        if props[key] not in regions or props.get("postal") in ("AK", "HI"):
            continue
        polygons = geom["coordinates"]
        if geom["type"] == "Polygon":
            polygons = [polygons]
        parts = []
        for polygon in polygons:
            for ring in polygon:
                pts = [project(lat, lon) for lon, lat in ring]
                if not any(-5 < x < 1605 and 130 < y < 1015 for x, y in pts):
                    continue
                pts = simplify(pts)
                if len(pts) >= 4:
                    parts.append(path(pts)+"Z")
        if parts:
            add(f'<path fill="{color}" fill-rule="evenodd" stroke="{edge}" stroke-width="1.25" d="{"".join(parts)}"/>')


def text(x, y, content, size, color, weight=400, anchor="start", spacing=0, halo=None):
    style = f'letter-spacing="{spacing}" font-size="{size}" font-weight="{weight}" text-anchor="{anchor}"'
    label = f'<text x="{x}" y="{y}" {style} fill="{color}"'
    if halo:
        add(f'{label} stroke="{halo}" stroke-width="7" stroke-linejoin="round">{escape(content)}</text>')
    add(f'{label}>{escape(content)}</text>')


def line(pts, color, width, dash=""):
    attr = f' stroke-dasharray="{dash}"' if dash else ""
    add(f'<path d="{path(pts)}" fill="none" stroke="{color}" stroke-width="{width}"{attr}/>')


def marker(x, y, kind):
    add(f'<g transform="translate({x:.1f} {y:.1f})" stroke="white" stroke-width="3">')
    if kind in ("spot", "both"):
        add(f'<rect x="-11" y="-11" width="22" height="22" rx="3" fill="{GOLD}"/>')
    if kind in ("reply", "both"):
        radius = 9 if kind == "reply" else 6
        add(f'<circle r="{radius}" fill="{BLUE}"/>')
    if kind == "audio":
        add(f'<path d="M0 -13L13 0 0 13 -13 0Z" fill="{PURPLE}"/>')
    if kind == "origin":
        add(f'<circle r="18" fill="{RED}" stroke-width="4"/>')
        pts = [(r*math.sin(i*math.pi/5), -r*math.cos(i*math.pi/5))
               for i, r in enumerate([11, 5]*5)]
        add(f'<path d="{path(pts)}Z" fill="white" stroke="none"/>')
    add("</g>")


INK, SOFT, SEA, LAND = "#123146", "#436073", "#dceef3", "#fbf9ef"
BLUE, GOLD, PURPLE, RED = "#026c94", "#b4530c", "#7444a1", "#bc3829"
FRAME = "#fffefa"
svg = []
add = svg.append
# Label origins and leader elbows. Three nearby northeastern sites need separate leads.
labels = {
    "KK7MNC": (272, 251, [(244, 242)]),
    "WM6Y": (47, 751, [(178, 700), (47, 700)]),
    "KJ5PKU": (320, 865, [(460, 821), (320, 821)]),
    "KT8O": (832, 362, [(953, 410), (832, 410)]),
    "N2YZH": (1320, 316, [(1255, 330), (1300, 330)]),
    "W2NDG": (1320, 437, [(1270, 436), (1300, 436)]),
    "NF3R": (1320, 558, [(1260, 559), (1300, 559)]),
}


def draw(states, countries):
    reports = evidence()
    if {r[1] for r in reports} != labels.keys() or len(reports) != 9:
        raise ValueError("Check new reports, scope and label placement")
    add('<svg xmlns="http://www.w3.org/2000/svg" width="1600" height="1120" viewBox="0 0 1600 1120" role="img" aria-labelledby="title description">')
    add('<title id="title">AB3PI · FT4 reception via RS-44 from Cedar Park, Texas</title>')
    add('<desc id="description">Two passes on 22 December 2026. Five stations replied over the air. KJ5PKU also posted a spot, KT8O posted a spot, and W2NDG recorded a direct decode. Lines connect the transmitter to the seven ground sites.</desc>')
    add('<defs><clipPath id="map"><rect y="134" width="1600" height="865"/></clipPath></defs>')
    add(f'<rect width="1600" height="1120" fill="{FRAME}"/>')
    add('<g font-family="Noto Sans, DejaVu Sans, sans-serif" stroke-linecap="round" stroke-linejoin="round">')
    text(49, 44, "AMATEUR SATELLITE   /   RS-44", 18, BLUE, 700, spacing=2.5)
    text(46, 103, "FT4 reception from Cedar Park, Texas", 49, INK, 700, spacing=-1)
    text(1550, 55, "AB3PI", 33, INK, 700, "end", 1)
    text(1550, 95, "22 DEC 2026    /    TWO PASSES", 18, SOFT, 600, "end", 1.4)
    add('<g clip-path="url(#map)">')
    add(f'<rect y="134" width="1600" height="865" fill="{SEA}"/>')
    basemap(countries, "b4c14911c7eec4a5d920b90294de6c16fdb078425b2caa6974a38a0b261f9667",
            "ADM0_A3", {"MEX", "CUB", "BHS", "HTI", "DOM", "BLZ", "GTM", "JAM"}, "#e7e8dd", "#a9bdbe")
    basemap(states, "b92c3f709b691240f6320e5cd7fade78cedfa3b91ecff14cecd3de0616c764b9",
            "adm0_a3", {"CAN"}, "#e7e8dd", "#becbc9")
    basemap(states, "b92c3f709b691240f6320e5cd7fade78cedfa3b91ecff14cecd3de0616c764b9",
            "adm0_a3", {"USA"}, LAND, "#99aeaf")
    add('<g opacity=".42">')
    for lon in range(-130, -49, 10):
        line([project(lat, lon) for lat in range(10, 70)], "#a9bfc2", 1, "2 6")
    for lat in range(20, 56, 5):
        line([project(lat, lon) for lon in range(-150, -29)], "#a9bfc2", 1, "2 6")
    add("</g>")
    for x, y, label in [(735, 199, "CANADA"), (488, 960, "MEXICO")]:
        text(x, y, label, 22, "#7d908d", 600, "middle", 6)
    for x, y, label in [(69, 507, "PACIFIC"), (69, 535, "OCEAN"), (1432, 766, "ATLANTIC OCEAN"),
                        (916, 937, "GULF OF MEXICO")]:
        text(x, y, label, 16, "#6e969f", 500, "middle", 3)
    # Quiet geographic reference labels, leaving room for the paths and coastal cluster.
    postal = {
        "WA": (250, 274), "OR": (212, 373), "CA": (185, 568), "NV": (267, 506),
        "ID": (366, 391), "MT": (466, 317), "WY": (479, 445), "UT": (387, 539),
        "AZ": (349, 671), "CO": (525, 549), "NM": (494, 682), "ND": (646, 325),
        "SD": (643, 410), "NE": (650, 499), "KS": (673, 589), "OK": (712, 682),
        "TX": (628, 845), "MN": (773, 356), "IA": (789, 485), "MO": (808, 583),
        "AR": (830, 693), "LA": (821, 810), "WI": (859, 447), "IL": (883, 535),
        "IN": (968, 539), "OH": (1029, 508), "MI": (982, 433),
        "TN": (969, 661), "MS": (888, 756), "AL": (961, 749), "GA": (1043, 744),
        "FL": (1116, 872), "SC": (1101, 695), "NC": (1141, 639), "VA": (1134, 574),
        "PA": (1152, 463), "NY": (1163, 397), "ME": (1279, 302)
    }
    for name, (x, y) in postal.items():
        text(x, y, name, 14 if name == "PA" else 16, "#7a8e91", 500, "middle", 1.4)
    records = {}
    for call in labels:
        rows = [row for row in reports if row[1] == call]
        kinds = {r[4] for r in rows}
        kind = "both" if kinds == {"reply", "spot"} else rows[0][4]
        grid = max((r[2] for r in rows), key=len)
        if not all(grid.startswith(r[2]) for r in rows):
            raise ValueError(f"Grid change for {call}")
        site = HIGHLAND if kind == "audio" else grid_center(grid)
        pts, km = route(site)
        color = {"reply": BLUE, "both": BLUE, "spot": GOLD, "audio": PURPLE}[kind]
        values = " / ".join(f"{n:+d}".replace("-", "−") for n in dict.fromkeys(r[3] for r in rows))
        records[call] = pts, km, grid, color, values, kind
        print(f"{call:6} {grid:6} {site[0]:8.4f} {site[1]:9.4f} {km:4.0f} km  {km/1.609344:4.0f} mi  {values} dB")
    for pts, *_ in records.values():
        line(pts, "white", 8)
    for pts, _, _, color, _, kind in records.values():
        line(pts, color, 4, {"audio": "2 8", "spot": "11 8"}.get(kind, ""))
    for call, (x, y, elbow) in labels.items():
        pts, km, grid, color, values, kind = records[call]
        px, py = pts[-1]
        add(f'<g><title>{call} · {grid} · {values} dB · approximately {km:.0f} km</title>')
        line([(px, py), *elbow], "white", 4)
        line([(px, py), *elbow], color, 1.8)
        marker(px, py, kind)
        text(x, y, call, 30, INK, 700, halo=FRAME)
        text(x, y+32, f"{grid}  ·  {values} dB", 21, color, 600, halo=FRAME)
        add("</g>")
    sx, sy = project(*TX)
    line([(sx, sy), (sx+35, sy+40), (sx+50, sy+40)], RED, 2)
    marker(sx, sy, "origin")
    text(753, 871, "AB3PI", 32, RED, 700, halo=FRAME)
    text(753, 902, "Cedar Park, TX", 22, INK, 600, halo=FRAME)
    add("</g>")
    for y in (134, 999):
        line([(0, y), (1600, y)], "#abc4c8", 1.4)
    for x, k, label in [(57, "reply", "FT4 reply"), (343, "spot", "PSK Reporter spot"),
                        (761, "both", "Reply and spot"), (1133, "audio", "Independent audio decode")]:
        marker(x, 1042, k)
        text(x+25, 1049, label, 22, INK, 600)
    text(47, 1094, "Lines connect ground sites. Grid centers are approximate. N2YZH reports are in pass order.", 18, SOFT)
    text(1550, 1094, "Map data · Natural Earth", 17, SOFT, 400, "end")
    add("</g></svg>")
    (DEMO / "ft4-reception-map.svg").write_text("\n".join(svg)+"\n", encoding="utf-8")


if __name__ == "__main__":
    draw(*sys.argv[1:])

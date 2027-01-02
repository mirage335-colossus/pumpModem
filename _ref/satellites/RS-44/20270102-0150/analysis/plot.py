#!/usr/bin/env python3
"""Make the reproducible SVG summary of the Jan 2 RS-44 received tone trace.

The native estimator supplies per-second signal-plus-noise and noise powers.
This script only combines those estimates and draws them. It performs no audio
processing and applies no gain calibration.
"""
import argparse
import csv
import math
from pathlib import Path


ROOT = Path(__file__).resolve().parent
GEOMETRY_DEFAULT = ROOT.parent / "geometry" / "fresh_20270101-1358.csv"
START = 1798854924.288
END = START + 491.52


def read_trace(path):
    result = []
    with path.open(newline="") as stream:
        for row in csv.DictReader(stream):
            if row["alignment_consistent"] != "1" or row["noise_bandwidth_hz"] != "20":
                continue
            count = int(row["valid_windows"])
            signal, noise = float(row["signal_plus_noise"]), float(row["noise_reference"])
            if count <= 0 or not (math.isfinite(signal) and math.isfinite(noise) and noise > 0):
                continue
            result.append({"utc": float(row["utc"]), "count": count,
                           "signal": signal, "noise": noise,
                           "excess": signal - noise})
    result.sort(key=lambda point: point["utc"])
    return result


def read_elevation(path, sites):
    elevation = {site: {} for site in sites}
    with path.open(newline="") as stream:
        for row in csv.DictReader(stream):
            site = row["site"]
            if site in elevation:
                elevation[site][float(row["utc"])] = float(row["elevation_deg"])
    return elevation


def rolling_power(rows, seconds=15):
    """Centered rolling SNR, pooling signal and noise in linear power."""
    half = seconds / 2
    output = []
    for index, point in enumerate(rows):
        near = []
        for other in rows[max(0, index - seconds):index + seconds + 1]:
            if abs(other["utc"] - point["utc"]) <= half:
                near.append(other)
        if len(near) < 5 or near[-1]["utc"] - near[0]["utc"] < seconds - 2:
            output.append((point["utc"], None))
            continue
        weights = sum(p["count"] for p in near)
        signal = sum(p["signal"] * p["count"] for p in near) / weights
        noise = sum(p["noise"] * p["count"] for p in near) / weights
        output.append((point["utc"], 10 * math.log10((signal - noise) / noise)
                       if signal > noise else None))
    return output


def esc(text):
    return (str(text).replace("&", "&amp;").replace("<", "&lt;")
            .replace(">", "&gt;").replace('"', "&quot;"))


def render(series, elevation, output):
    width, height = 1580, 900
    left, right = 108, 1520
    upper_top, upper_bottom = 167, 570
    lower_top, lower_bottom = 662, 790
    ymin, ymax = -25.0, 25.0
    span = END - START
    colors = {"LV2": "#59d4a6", "AR": "#f6a557"}
    names = {"LV2": "Loveland, Colorado", "AR": "NG5P, Arkansas"}
    pieces = []
    add = pieces.append
    add(f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}" role="img" aria-labelledby="title desc">')
    add('<title id="title">RS-44 downlink tone strength during the January 2, 2027 transmission</title>')
    add('<desc id="desc">One-second relative SNR estimates and centered 15-second linear-energy averages at Loveland and Arkansas. A lower panel shows each receiver elevation. Signal and receiver gains are not calibrated to watts.</desc>')
    add('<rect width="100%" height="100%" fill="#101923"/>')
    add('<text x="92" y="62" fill="#f2f6fa" font-family="system-ui,sans-serif" font-size="29" font-weight="650">RS-44 · received FSK tone strength</text>')
    add('<text x="94" y="97" fill="#b7c4d0" font-family="system-ui,sans-serif" font-size="16">2 January 2027 · keyed downlink during the observed 491.52 s DATA word · 435.622 MHz USB web receivers</text>')
    add('<text x="94" y="125" fill="#91a4b5" font-family="system-ui,sans-serif" font-size="13">Relative signal-to-noise estimate in a 20 Hz tone band · no receiver gain calibration · no absolute RF power in watts</text>')
    x = lambda t: left + (t - START) / span * (right - left)
    y = lambda val: upper_bottom - (val - ymin) / (ymax - ymin) * (upper_bottom - upper_top)
    ey = lambda val: lower_bottom - max(0, min(90, val)) / 90 * (lower_bottom - lower_top)
    add(f'<rect x="{left}" y="{upper_top}" width="{right-left}" height="{upper_bottom-upper_top}" rx="5" fill="#141f2b"/>')
    add(f'<rect x="{left}" y="{lower_top}" width="{right-left}" height="{lower_bottom-lower_top}" rx="5" fill="#141f2b"/>')
    for db in range(-20, 21, 5):
        yy = y(db)
        add(f'<path d="M{left} {yy:.1f}H{right}" fill="none" stroke="#43515e" stroke-width="1" opacity=".55"/>')
        add(f'<text x="{left-15}" y="{yy+5:.1f}" text-anchor="end" fill="#afbdc9" font-family="system-ui,sans-serif" font-size="13">{db}</text>')
    add(f'<text transform="translate(30 {(upper_top+upper_bottom)/2}) rotate(-90)" text-anchor="middle" fill="#dce5ec" font-family="system-ui,sans-serif" font-size="15">20 Hz band SNR (dB)</text>')
    for deg in (0, 15, 30, 45, 60, 75, 90):
        yy = ey(deg)
        add(f'<path d="M{left} {yy:.1f}H{right}" fill="none" stroke="#43515e" stroke-width="1" opacity=".4"/>')
        add(f'<text x="{left-15}" y="{yy+4:.1f}" text-anchor="end" fill="#afbdc9" font-family="system-ui,sans-serif" font-size="12">{deg}°</text>')
    add(f'<text transform="translate(30 {(lower_top+lower_bottom)/2}) rotate(-90)" text-anchor="middle" fill="#dce5ec" font-family="system-ui,sans-serif" font-size="14">site elevation</text>')
    for minute in range(0, 9):
        t = START + minute * 60
        if t > END:
            break
        xx = x(t)
        add(f'<path d="M{xx:.1f} {upper_top}V{lower_bottom}" fill="none" stroke="#53616e" stroke-width="1" opacity=".3"/>')
        seconds_since_midnight = (1 * 3600 + 55 * 60 + minute * 60)
        label = f"{(seconds_since_midnight//3600)%24:02d}:{(seconds_since_midnight//60)%60:02d}"
        add(f'<text x="{xx:.1f}" y="{lower_bottom+28}" text-anchor="middle" fill="#bbc7d1" font-family="system-ui,sans-serif" font-size="13">{label}</text>')
    for t in (START, END):
        xx = x(t)
        add(f'<path d="M{xx:.1f} {upper_top}V{lower_bottom}" fill="none" stroke="#eef4f7" stroke-width="1.5" stroke-dasharray="4 5" opacity=".78"/>')
    for name, rows in series.items():
        color = colors[name]
        raw_path, last = [], None
        for point in rows:
            sec = point["utc"] - START
            value = (point["excess"] / point["noise"] if point["excess"] > 0 else None)
            db = 10 * math.log10(value) if value is not None else None
            if db is None:
                if len(raw_path) > 1:
                    add(f'<path d="{" ".join(raw_path)}" fill="none" stroke="{color}" stroke-width=".8" opacity=".19"/>')
                raw_path = []
                last = None
            elif last is None or point["utc"] - last <= 2:
                raw_path.append(("M" if not raw_path or last is None else "L") + f"{x(point['utc']):.2f} {y(db):.2f}")
                last = point["utc"]
            else:
                if len(raw_path) > 1:
                    add(f'<path d="{" ".join(raw_path)}" fill="none" stroke="{color}" stroke-width=".8" opacity=".19"/>')
                raw_path = [f"M{x(point['utc']):.2f} {y(db):.2f}"]
                last = point["utc"]
        if len(raw_path) > 1:
            add(f'<path d="{" ".join(raw_path)}" fill="none" stroke="{color}" stroke-width=".8" opacity=".19"/>')
        smooth, path = rolling_power(rows), []
        for time, db in smooth:
            if db is None or db < ymin or db > ymax:
                if len(path) > 1:
                    data = " ".join(path)
                    add(f'<path d="{data}" fill="none" stroke="#071019" stroke-width="5.8" stroke-linecap="round" stroke-linejoin="round"/>')
                    add(f'<path d="{data}" fill="none" stroke="{color}" stroke-width="3.3" stroke-linecap="round" stroke-linejoin="round"/>')
                path = []
            else:
                path.append(("M" if not path else "L") + f"{x(time):.2f} {y(db):.2f}")
        if len(path) > 1:
            data = " ".join(path)
            add(f'<path d="{data}" fill="none" stroke="#071019" stroke-width="5.8" stroke-linecap="round" stroke-linejoin="round"/>')
            add(f'<path d="{data}" fill="none" stroke="{color}" stroke-width="3.3" stroke-linecap="round" stroke-linejoin="round"/>')
        site = {"LV2": "LV", "AR": "NG5P"}[name]
        elev_rows = sorted((time, val) for time, val in elevation[site].items() if START <= time <= END)
        ep = " ".join(("M" if i == 0 or elev_rows[i][0] - elev_rows[i-1][0] > 2 else "L") +
                      f"{x(time):.2f} {ey(val):.2f}" for i, (time, val) in enumerate(elev_rows))
        if ep:
            add(f'<path d="{ep}" fill="none" stroke="{color}" stroke-width="2" stroke-dasharray="7 5" opacity=".92"/>')
    cp_rows = sorted((time, val) for time, val in elevation["CP"].items() if START <= time <= END)
    cp_path = " ".join(("M" if i == 0 or cp_rows[i][0] - cp_rows[i-1][0] > 2 else "L") +
                       f"{x(time):.2f} {ey(val):.2f}" for i, (time, val) in enumerate(cp_rows))
    if cp_path:
        add(f'<path d="{cp_path}" fill="none" stroke="#e5eaf0" stroke-width="2.5" stroke-dasharray="3 5" opacity=".96"/>')
    legend_y = 151
    for i, name in enumerate(series):
        lx = 850 + i * 230
        add(f'<path d="M{lx} {legend_y}h28" fill="none" stroke="{colors[name]}" stroke-width="4"/>')
        add(f'<text x="{lx+37}" y="{legend_y+5}" fill="#dce5ec" font-family="system-ui,sans-serif" font-size="14">{esc(names[name])}</text>')
    add(f'<path d="M1310 {legend_y}h28" fill="none" stroke="#e5eaf0" stroke-width="3" stroke-dasharray="3 5"/>')
    add(f'<text x="1347" y="{legend_y+5}" fill="#dce5ec" font-family="system-ui,sans-serif" font-size="14">Cedar Park TX</text>')
    add(f'<text x="{left}" y="{upper_top-13}" fill="#bac7d1" font-family="system-ui,sans-serif" font-size="12">faint: 1 s estimates · bold: centered 15 s average, pooled in linear power · gaps are unscored</text>')
    add(f'<text x="{left}" y="{lower_bottom+48}" text-anchor="start" fill="#b5c1cb" font-family="system-ui,sans-serif" font-size="12">UTC · 2 Jan</text>')
    add('<path d="M112 847h32" fill="none" stroke="#dae3e9" stroke-width="1.3" opacity=".5"/><text x="153" y="852" fill="#bac6d0" font-family="system-ui,sans-serif" font-size="12">1 s tone SNR</text>')
    add('<path d="M285 847h32" fill="none" stroke="#dae3e9" stroke-width="3.4"/><text x="326" y="852" fill="#bac6d0" font-family="system-ui,sans-serif" font-size="12">15 s linear-energy average</text>')
    add('<path d="M555 847h32" fill="none" stroke="#dae3e9" stroke-width="2" stroke-dasharray="7 5"/><text x="596" y="852" fill="#bac6d0" font-family="system-ui,sans-serif" font-size="12">predicted site elevation · dashed light line is Cedar Park TX</text>')
    add('<text x="94" y="880" fill="#7f91a0" font-family="system-ui,sans-serif" font-size="11">Expected tone placements and amplitudes come from the independent public schedule reference. Web SDR gain, front-end response, and local noise differ by site.</text>')
    add('</svg>')
    output.write_text("\n".join(pieces) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lv", type=Path, default=ROOT / "LV2-1s-frozen20.csv")
    parser.add_argument("--ar", type=Path, default=ROOT / "AR-1s-frozen20.csv")
    parser.add_argument("--geometry", type=Path, default=GEOMETRY_DEFAULT)
    parser.add_argument("--output", type=Path, default=ROOT / "snr.svg")
    args = parser.parse_args()
    series = {"LV2": read_trace(args.lv), "AR": read_trace(args.ar)}
    if any(not rows for rows in series.values()):
        raise SystemExit("No aligned 20 Hz tone measurements in one or more inputs")
    elevation = read_elevation(args.geometry, {"CP", "LV", "NG5P"})
    series["LV2"] = [p for p in series["LV2"] if START <= p["utc"] <= END]
    series["AR"] = [p for p in series["AR"] if START <= p["utc"] <= END]
    if any(not elevation[site] for site in ("CP", "LV", "NG5P")):
        raise SystemExit("Geometry is missing a transmitter or receiver site track")
    render(series, elevation, args.output)
    for key, rows in series.items():
        print(f"{key}: {len(rows)} valid aligned one-second rows")
    print(f"Wrote {args.output}")


if __name__ == "__main__":
    main()

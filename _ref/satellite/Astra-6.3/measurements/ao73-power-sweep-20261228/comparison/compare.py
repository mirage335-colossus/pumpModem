"""Rebuild the AO-73 relative link comparison. Python 3.10+ and Matplotlib.

Uses archived measurements only. No DSP, device or network access.
"""
import csv
from datetime import datetime, timezone
from math import cos, floor, log10, pi, radians, sin, sqrt
from pathlib import Path

ROOT = Path(__file__).resolve().parent
CW_DELAY = 5.024873563
DATA_DELAY = 1.536
UP_MHZ, DOWN_MHZ = 435.142, 145.958


def read(name):
    with (ROOT / name).open(newline="") as f:
        return list(csv.DictReader(f))


def write(name, rows):
    with (ROOT / name).open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=rows[0], lineterminator="\n")
        writer.writeheader()
        for row in rows:
            writer.writerow({k: f"{v:.6f}" if isinstance(v, float) else v for k, v in row.items()})


def iso(sec):
    return datetime.fromtimestamp(sec, timezone.utc).isoformat(timespec="milliseconds").replace("+00:00", "Z")


def load_tracks():
    tracks = {s: {} for s in ["CP", "NM", "FW"]}
    for r in read("../orbits/predicted-tracks.csv"):
        if r["pass"] == "1" and r["site"] in tracks:
            tracks[r["site"]][int(r["unix_utc"])] = tuple(float(r[k]) for k in ("az_deg", "el_deg", "range_km"))
    return tracks


def position(track, t):
    i = floor(t)
    a, e, r = track[i]
    b, f, s = track[i + 1]
    return ((a + (t-i) * ((b-a+180) % 360 - 180)) % 360, e + (t-i)*(f-e), r + (t-i)*(s-r))


def vertical(pos, tilt=0, heading=0, short=False):
    """Power gain in dB relative to broadside. Heading and azimuth from true north."""
    az, el, t = map(radians, (pos[0] - heading, pos[1], tilt))
    u = sin(el) * cos(t) + cos(el) * sin(t) * cos(az)
    transverse = sqrt(1-u*u)
    field = transverse if short else cos(pi*u/2) / transverse
    return 20 * log10(field)


def loss(km, mhz):
    return 20 * log10(4*pi*km*mhz*1e6 / 299792.458)


def event(session, site, signal, opening, watts, drive, tx, rx, snr, alternate=None):
    sample_time = opening + (CW_DELAY if signal == "CW" else DATA_DELAY)
    return dict(session=session, site=site, signal=signal, opening_utc=iso(opening),
                sample_utc=iso(sample_time), nominal_w=watts, pcm_db=drive,
                tx_az_deg=tx[0], tx_el_deg=tx[1], tx_range_km=tx[2],
                rx_az_deg=rx[0], rx_el_deg=rx[1], rx_range_km=rx[2],
                up_fspl_db=loss(tx[2], UP_MHZ), down_fspl_db=loss(rx[2], DOWN_MHZ),
                ideal_tx_dbr=vertical(tx), ideal_rx_dbr=vertical(rx),
                snr_db=snr, alternate_snr_db=alternate)


def coords(row, end):
    return tuple(row[f"{end}_{k}"] for k in ("az_deg", "el_deg", "range_km"))


def observations(tracks):
    rows = []
    data = {float(r["opening_unix"]): r for r in read("data-snr.csv")}
    cw = {(r["site"], float(r["data_opening_unix"])): float(r["morse_snr_100hz_db"])
          for r in read("../analysis/analysis-morse-echoes.csv")}
    closed = {(r["site"], datetime.fromisoformat(r["data_opening_utc"].replace("Z", "+00:00")).timestamp()):
              float(r["closed_snr_db_100hz"]) for r in read("cw-sensitivity.csv")}
    for r in read("../analysis/analysis-transmit-events.csv"):
        start, watts, drive = (float(r[k]) for k in ("data_scheduled_unix", "nominal_rf_watts", "pcm_gain_db"))
        for site, signal in [("NM", "DATA"), ("NM", "CW"), ("FW", "CW")]:
            t = start + (DATA_DELAY if signal == "DATA" else CW_DELAY)
            value, alt = cw.get((site, start)), closed.get((site, start))
            if signal == "DATA":
                value = alt = None
                if start in data:
                    d = data[start]
                    assert float(d["tx_setting_nominal_w"]) == watts
                    value, alt = float(d["snr_100hz_db"]), float(d["far_snr_100hz_db"])
            rows.append(event("evening", site, signal, start, watts, drive,
                              position(tracks["CP"], t), position(tracks[site], t), value, alt))
    for r in read("prior-measurements.csv"):
        start, watts, drive, snr = (float(r[k]) for k in ("data_opening_unix", "nominal_ic7100_setting_w",
                                                           "pcm_gain_db", "morse_snr_100hz_db"))
        assert abs(float(r["cw_mean_unix"]) - start - CW_DELAY) < .00001
        rows.append(event("morning", r["site"], "CW", start, watts, drive,
                          tuple(map(float, coords(r, "tx"))), tuple(map(float, coords(r, "rx"))), snr))
    ny = {float(r["opening_unix"]): r for r in read("data-ny-snr.csv")}
    for r in read("prior-data-geometry.csv"):
        start = float(r["data_opening_unix"])
        d = ny[start]
        assert float(d["tx_setting_nominal_w"]) == 35
        rows.append(event("morning", "NY", "DATA", start, 35, -8,
                          tuple(map(float, coords(r, "tx"))), tuple(map(float, coords(r, "rx"))),
                          float(d["snr_100hz_db"]), float(d["far_snr_100hz_db"])))
    return rows


def predict(r, anchor):
    """A vertical at each ground site is a hypothesis, even for sites with unknown antennas."""
    keys = ["reference_utc", "power_delta_db", "up_loss_delta_db", "down_loss_delta_db",
            "tx_gain_delta_db", "rx_gain_delta_db", "uplink_proxy_db", "downlink_delta_db",
            "observed_minus_downlink_delta_db", "ranges_only_snr_db", "flat_rx_snr_db",
            "short_verticals_snr_db", "ideal_snr_db", "tilt_min_snr_db", "tilt_max_snr_db",
            "residual_db", "alternate_residual_db"]
    if anchor is None:
        return dict.fromkeys(keys)
    p = 10*log10(r["nominal_w"] / anchor["nominal_w"])
    lu, ld, gt, gr = (r[k] - anchor[k] for k in ("up_fspl_db", "down_fspl_db", "ideal_tx_dbr", "ideal_rx_dbr"))
    up, down = p + gt - lu, gr - ld
    y0 = anchor["snr_db"]
    ranges = y0 + p - lu - ld
    model = y0 + up + down
    short = ranges + sum(vertical(coords(r, k), short=True) - vertical(coords(anchor, k), short=True)
                         for k in ("tx", "rx"))
    tx, tx0 = coords(r, "tx"), coords(anchor, "tx")
    tilted = [ranges + gr + vertical(tx, 5, h) - vertical(tx0, 5, h) for h in range(360)]
    y = r["snr_db"]
    alt = r["alternate_snr_db"]
    vals = [anchor["opening_utc"], p, lu, ld, gt, gr, up, down,
            None if y is None else y-y0-down, ranges, ranges+gt, short, model, min(tilted), max(tilted),
            None if y is None else y-model,
            None if alt is None else alt-anchor["alternate_snr_db"]-up-down]
    return dict(zip(keys, vals, strict=True))


def calculate():
    tracks = load_tracks()
    rows = observations(tracks)

    def group(r):
        return r["session"], r["site"], r["signal"], r["pcm_db"]

    anchors = {}
    for r in rows:
        if r["snr_db"] is not None and r["nominal_w"] == 35:
            anchors.setdefault(group(r), r)
    for r in rows:
        key = group(r)
        # Singleton receivers supply corroboration only, with no relative observations.
        matched = sum(group(s) == key and s["snr_db"] is not None for s in rows)
        r.update(predict(r, anchors.get(key) if matched > 1 else None))
    write("comparison.csv", rows)
    reference = anchors[("evening", "NM", "DATA", -8)]
    series = []
    for t, tx in sorted(tracks["CP"].items()):
        rx = tracks["NM"][t]
        if min(tx[1], rx[1]) <= 0:
            continue
        base = event("evening", "NM", "DATA", t-DATA_DELAY, 35, -8, tx, rx, None)
        estimate = predict(base, reference)
        series.append(dict(utc=iso(t), tx_el_deg=tx[1], rx_el_deg=rx[1],
                           tx_range_km=tx[2], rx_range_km=rx[2],
                           **{k: estimate[k] for k in ("ranges_only_snr_db", "ideal_snr_db",
                                                       "tilt_min_snr_db", "tilt_max_snr_db")}))
    write("full-pass-model.csv", series)
    return rows, series


if __name__ == "__main__":
    table, series = calculate()
    from figures import render
    render(table, series, ROOT)

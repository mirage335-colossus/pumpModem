#!/usr/bin/env python3
"""Recompute three-site, range-controlled signed tone-excess summaries."""
from __future__ import annotations

import csv
import math
from pathlib import Path


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
STRENGTH = ROOT / "strength/fine/bins.csv"
DATA_START_UNIX = 1798887088.128
CENTER_S = 148.48
PAIRS = {
    "near_symmetric": [CENTER_S - 10.24, CENTER_S + 10.24],
    "outer_symmetric": [CENTER_S - 20.48, CENTER_S + 20.48],
}
SITES = {"FW": "Fort Worth", "LV": "Loveland", "MB": "Blumenort",
         "NM": "Alamogordo (interrupted sessions)"}
SOURCE_GROUPS = {"FW": ["FW"], "LV": ["LV"], "MB": ["MB"],
                 "NM": ["NM3", "NM4", "NM5"]}


def f(row: dict[str, str], key: str) -> float | None:
    value = row.get(key, "").strip()
    if not value:
        return None
    try:
        result = float(value)
    except ValueError:
        return None
    return result if math.isfinite(result) else None


def model_full(site: str) -> list[dict[str, float]]:
    path = ROOT / "orbit/stations" / f"{site}39444.orbit.tsv"
    with path.open() as stream:
        return [{key: float(row[key]) for key in ("unix_utc", "az_deg", "range_km", "el_deg")}
                for row in csv.DictReader(stream, delimiter="\t")]


def geometry_at(rows: list[dict[str, float]], utc: float) -> dict[str, float]:
    sec = math.floor(utc)
    i = sec - int(rows[0]["unix_utc"])
    frac = utc - sec
    return {key: rows[i][key] * (1.0 - frac) + rows[i + 1][key] * frac
            for key in ("az_deg", "range_km", "el_deg")}


def series(site: str) -> list[dict[str, str]]:
    result = []
    for source in SOURCE_GROUPS[site]:
        path = ROOT / "strength/fine" / f"{source}-drift-series.csv"
        with path.open() as stream:
            for row in csv.DictReader(stream):
                if row["valid"] == "1":
                    row["_source"] = source
                    result.append(row)
    return result


def integrated_excess(rows: list[dict[str, str]], width: str) -> tuple[float | None, int, int, int]:
    suffix = "" if not width else width
    signal_key = f"signal_plus_noise{suffix}_dbfs"
    noise_key = "noise_20hz_dbfs" if not width else f"noise_{width}hz_dbfs"
    signal, noise = 0.0, 0.0
    usable, visits, agreement = 0, set(), 0
    for row in rows:
        signal_db, noise_db = f(row, signal_key), f(row, noise_key)
        if signal_db is None or noise_db is None:
            continue
        signal += 10.0 ** (signal_db / 10.0)
        noise += 10.0 ** (noise_db / 10.0)
        usable += 1
        visits.add((row.get("_source", ""), int(float(row["tone_index"]))))
        delta = f(row, "opposite_track_delta_hz")
        agreement += int(delta is not None and abs(delta) <= 12.0)
    return (None if noise == 0.0 else (signal - noise) / noise,
            usable, len(visits), agreement)


def qtext(value: float | None) -> str:
    return "NA" if value is None else f"{value:.7f}"


def main() -> None:
    all_rows = list(csv.DictReader(STRENGTH.open()))
    fields = [
        "site", "period", "window_offsets_s", "valid_windows", "visits",
        "snr20_signed_excess_to_noise", "snr48_signed_excess_to_noise",
        "center_el_deg", "center_range_km", "mean_shoulder_range_km",
        "range_only_center_vs_shoulder_db", "fit_agreement_fraction",
        "two_leg_range_center_vs_shoulder_db", "center_vs_period_20_db", "center_vs_period_48_db",
    ]
    cp_geometry = model_full("CP")
    out = csv.writer((HERE / "window-summary.tsv").open("w"), delimiter="\t", lineterminator="\n")
    out.writerow(fields)
    for site, name in SITES.items():
        source = series(site)
        geo = model_full(site)
        center_geo = geometry_at(geo, DATA_START_UNIX + CENTER_S)
        center_up = geometry_at(cp_geometry, DATA_START_UNIX + CENTER_S)
        for period, offsets in [("center", [CENTER_S]), *PAIRS.items()]:
            selected = [r for r in source
                        if any(offset - 5.12 <= float(r["relative_s"]) < offset + 5.12
                               for offset in offsets)]
            q20, usable20, visits20, agreement20 = integrated_excess(selected, "")
            q48, usable48, visits48, agreement48 = integrated_excess(selected, "48")
            assert usable20 == usable48 == len(selected) and visits20 == visits48
            assert agreement20 == agreement48 and q20 > 0 and q48 > 0
            if period == "center":
                center20, center48 = q20, q48
            sg = [geometry_at(geo, DATA_START_UNIX + t)["range_km"] for t in offsets]
            up = [geometry_at(cp_geometry, DATA_START_UNIX + t)["range_km"] for t in offsets]
            # Average equal-duration shoulder POWERS relative to center, then invert.
            rel_down = [(center_geo["range_km"] / r)**2 for r in sg]
            rel_pair = [d * (center_up["range_km"] / u)**2 for d, u in zip(rel_down, up)]
            range_db = -10 * math.log10(sum(rel_down) / len(sg))
            pair_db = -10 * math.log10(sum(rel_pair) / len(sg))
            out.writerow([
                name, period, ",".join(f"{x:.2f}" for x in offsets), usable48, visits48,
                qtext(q20), qtext(q48), f"{center_geo['el_deg']:.3f}",
                f"{center_geo['range_km']:.2f}", f"{sum(sg)/len(sg):.2f}",
                f"{range_db:+.4f}", f"{agreement48/usable48:.5f}", f"{pair_db:+.4f}",
                f"{10*math.log10(center20/q20):+.4f}", f"{10*math.log10(center48/q48):+.4f}",
            ])

    # Pair rising and falling samples at the same transmitter elevation.
    # Site-specific receiver ranges and elevations stay visible so that a
    # time-side difference is not mislabeled as spacecraft power variation.
    pair_out = csv.writer((HERE / "rise-set-matches.tsv").open("w"), delimiter="\t", lineterminator="\n")
    pair_out.writerow(["site", "rise_source", "set_source", "tx_el_rise_deg", "tx_el_set_deg", "tx_az_rise_deg", "tx_az_set_deg", "rise_s", "set_s",
                       "rx_el_rise_deg", "rx_el_set_deg", "range_rise_km", "range_set_km",
                       "free_space_loss_set_minus_rise_db", "snr20_q_rise", "snr20_q_set",
                       "snr20_set_minus_rise_db_if_resolved", "snr20_range_corrected_proxy_delta_db_if_resolved",
                       "snr48_q_rise", "snr48_q_set", "snr48_set_minus_rise_db_if_resolved",
                       "snr48_range_corrected_proxy_delta_db_if_resolved", "fit12_rise", "fit12_set",
                       "valid_visits_rise", "valid_visits_set"])
    for site in SITES:
        site_bins = [r for r in all_rows if r["site"] in SOURCE_GROUPS[site] and f(r, "tx_el_deg") is not None]
        peak = 148.728
        rises = sorted((r for r in site_bins if float(r["mid_s"]) < peak),
                       key=lambda row: float(row["mid_s"]))
        sets = sorted((r for r in site_bins if float(r["mid_s"]) > peak),
                      key=lambda row: float(row["mid_s"]))
        geom_rows = model_full(site)
        samples = series(site)

        def window_source(label, midpoint):
            return [row for row in samples if row["_source"] == label
                    and midpoint - 5.12 <= float(row["relative_s"]) < midpoint + 5.12]

        used: set[int] = set()
        for rise in rises:
            e0 = float(rise["tx_el_deg"])
            if not 15.0 <= e0 <= 70.0:
                continue
            choices = [(abs(float(fall["tx_el_deg"]) - e0), j, fall)
                       for j, fall in enumerate(sets) if j not in used
                       and abs(float(fall["tx_el_deg"]) - e0) <= 0.55
                       and float(fall["visits"]) >= 6]
            if not choices:
                continue
            _, j, fall = min(choices)
            if float(rise["visits"]) < 6:
                continue
            used.add(j)
            t0, t1 = float(rise["mid_s"]), float(fall["mid_s"])
            ge0 = geometry_at(geom_rows, DATA_START_UNIX + t0)
            ge1 = geometry_at(geom_rows, DATA_START_UNIX + t1)
            q20a = integrated_excess(window_source(rise["site"], t0), "")[0]
            q20b = integrated_excess(window_source(fall["site"], t1), "")[0]
            q48a = integrated_excess(window_source(rise["site"], t0), "48")[0]
            q48b = integrated_excess(window_source(fall["site"], t1), "48")[0]
            r0, r1 = ge0["range_km"], ge1["range_km"]
            fspl = 20.0 * math.log10(r1 / r0)
            tx0 = geometry_at(cp_geometry, DATA_START_UNIX + t0)
            tx1 = geometry_at(cp_geometry, DATA_START_UNIX + t1)
            snr20_delta = (10.0 * math.log10(q20b / q20a)
                           if q20a is not None and q20b is not None and q20a > 0 and q20b > 0
                           else None)
            range_proxy = snr20_delta + fspl if snr20_delta is not None else None
            snr48_delta = (10.0 * math.log10(q48b / q48a)
                           if q48a is not None and q48b is not None and q48a > 0 and q48b > 0
                           else None)
            range48_proxy = snr48_delta + fspl if snr48_delta is not None else None
            pair_out.writerow([site, rise["site"], fall["site"], f(rise, "tx_el_deg"), f(fall, "tx_el_deg"), f"{tx0['az_deg']:.3f}",
                               f"{tx1['az_deg']:.3f}", f"{t0:.2f}", f"{t1:.2f}",
                               f"{ge0['el_deg']:.3f}", f"{ge1['el_deg']:.3f}",
                               f"{r0:.2f}", f"{r1:.2f}", f"{fspl:+.4f}",
                               qtext(q20a), qtext(q20b),
                               "NA" if snr20_delta is None else f"{snr20_delta:+.4f}",
                               "NA" if range_proxy is None else f"{range_proxy:+.4f}",
                               qtext(q48a), qtext(q48b),
                               "NA" if snr48_delta is None else f"{snr48_delta:+.4f}",
                               "NA" if range48_proxy is None else f"{range48_proxy:+.4f}",
                               f(rise, "within_12hz"), f(fall, "within_12hz"),
                               rise["visits"], fall["visits"]])


if __name__ == "__main__":
    main()

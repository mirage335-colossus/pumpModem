#!/usr/bin/env python3
"""Align archived AO-73 PA housekeeping with measured 10.24 s audio bins.

Uses only stdlib. Run at repository root. Duplicate warehouse poll responses
are collapsed by the frame's ground-receipt timestamp, not by request time.
"""
import csv
import datetime as dt
import json
from statistics import median
from pathlib import Path

ROOT = Path(__file__).resolve().parents[6]
PASS = ROOT / "_ref/satellites/AO-73/20270102-1043"
TELEMETRY = PASS / "telemetry/housekeeping.jsonl"
BINS = PASS / "strength/fine/bins.csv"
OUT = Path("local-evidence/ao73-margin/spacecraft/aligned.csv")
WORD_START = dt.datetime.fromisoformat("2027-01-02T10:51:28.128+00:00")


def receipt(row):
    raw = row["createdDate"].removeprefix("Data received: ")
    return dt.datetime.strptime(raw, "%Y-%m-%d %H:%M:%S.%f").replace(tzinfo=dt.timezone.utc)


def iso_epoch(value):
    return dt.datetime.fromisoformat(value.replace("Z", "+00:00")).timestamp()


def main():
    unique = {}
    for line in TELEMETRY.read_text().splitlines():
        row = json.loads(line)
        unique[receipt(row)] = row
    frames = sorted(unique.items())
    bin_rows = list(csv.DictReader(BINS.open(newline="")))
    OUT.parent.mkdir(parents=True, exist_ok=True)
    with OUT.with_name("frames.tsv").open("w", newline="") as stream:
        writer = csv.writer(stream, delimiter="\t", lineterminator="\n")
        writer.writerow(["received_utc", "offset_s", "phase", "sequenceNumber", "frameType",
                         "inEclipseMode", "inSafeMode", "dataValidPA", "pa_current_mA",
                         "pa_temperature_C", "txRevPwr_mW", "txFwdPwr_mW",
                         "command_rxRSSI", "command_rxDoppler"])
        for t, f in frames:
            seconds = (t-WORD_START).total_seconds()
            phase = "before" if seconds < 0 else ("during" if seconds < 286.72 else "after")
            p, sw, rf = f["paDTO"], f["swDTO"], f["rfDTO"]
            writer.writerow([t.isoformat(), f"{seconds:.3f}", phase, f["sequenceNumber"],
                             f["frameType"], sw["inEclipseMode"], sw["inSafeMode"],
                             sw["dataValidPA"], p["txCurr"], p["txTemp"], p["txRevPwr"],
                             p["txFwdPwr"], rf["rxRSSI"], rf["rxDoppler"]])
    fields = [
        "site", "bin_mid_utc", "word_mid_s", "bin_snr20_db", "bin_snr48_db",
        "bin_mean_log", "bin_within12_fraction", "bin_visits",
        "telemetry_created_utc", "nearest_delta_s", "sequenceNumber", "frameType",
        "eclipse", "safe_mode", "dataValidPA", "pa_temperature_C", "pa_current_mA",
        "raw_pa_txRevPwr_mW", "raw_pa_txFwdPwr_mW",
        "ui_mapped_forward_from_txRevPwr_mW", "ui_mapped_reverse_from_txFwdPwr_mW",
    ]
    out_rows = []
    for b in bin_rows:
        epoch = iso_epoch(b["mid_utc"])
        t, f = min(frames, key=lambda pair: abs(pair[0].timestamp() - epoch))
        delta = t.timestamp() - epoch
        p = f["paDTO"]
        s = f["swDTO"]
        out_rows.append({
            "site": b["site"], "bin_mid_utc": b["mid_utc"], "word_mid_s": b["mid_s"],
            "bin_snr20_db": b["snr20_db"], "bin_snr48_db": b["snr48_db"],
            "bin_mean_log": b["mean_log"], "bin_within12_fraction": b["within_12hz"],
            "bin_visits": b["visits"], "telemetry_created_utc": t.isoformat(),
            "nearest_delta_s": f"{delta:.3f}", "sequenceNumber": f["sequenceNumber"],
            "frameType": f["frameType"], "eclipse": s["inEclipseMode"],
            "safe_mode": s["inSafeMode"], "dataValidPA": s["dataValidPA"],
            "pa_temperature_C": p["txTemp"], "pa_current_mA": p["txCurr"],
            "raw_pa_txRevPwr_mW": p["txRevPwr"], "raw_pa_txFwdPwr_mW": p["txFwdPwr"],
            "ui_mapped_forward_from_txRevPwr_mW": p["txRevPwr"],
            "ui_mapped_reverse_from_txFwdPwr_mW": p["txFwdPwr"],
        })
    with OUT.open("w", newline="") as stream:
        w = csv.DictWriter(stream, fieldnames=fields, lineterminator="\n")
        w.writeheader()
        w.writerows(out_rows)
    print(f"unique telemetry frames: {len(frames)}")
    print(f"audio bins aligned: {len(out_rows)}")
    print(f"output: {OUT}")
    deltas = [abs(float(r["nearest_delta_s"])) for r in out_rows]
    print(f"absolute nearest-frame offset seconds: min={min(deltas):.3f} median={median(deltas):.3f} max={max(deltas):.3f}")
    for r in out_rows:
        if abs(float(r["word_mid_s"]) - 148.48) < 1e-4 and r["site"] in {"FW", "LV", "MB"}:
            print(f"{r['site']} 148.48s: nearest PA frame {r['telemetry_created_utc']} offset {r['nearest_delta_s']}s; raw txRev={r['raw_pa_txRevPwr_mW']} txFwd={r['raw_pa_txFwdPwr_mW']} mW; SNR48={r['bin_snr48_db']} dB")

if __name__ == "__main__":
    main()

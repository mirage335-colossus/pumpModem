"""Collect measured SNR pairs and their actual receive outcomes. No DSP."""
import csv
import math
from pathlib import Path
import sys

root = Path(__file__).resolve().parent
writer = csv.writer(sys.stdout, delimiter="\t", lineterminator="\n")
writer.writerow(["satellite", "site", "method", "case", "Hz", "baseline_dB",
                 "observed_dB", "paired_loss_dB", "outcome", "source"])


def entries(path, **match):
    with (root / path).open(newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            if all(row[k] == v for k, v in match.items()):
                yield row


def one(path, **match):
    row, = entries(path, **match)
    return row


def read_fields(line):
    return dict(x.split("=", 1) for x in line.split() if "=" in x)


def fields(path, starts):
    line, = [s for s in (root / path).read_text().splitlines()
             if s.startswith(starts)]
    return read_fields(line)


def record(sat, site, method, case, hz, base, actual, complete, path, loss=None):
    def db(x):
        return "" if x is None else f"{float(x):.3f}"
    if loss is None and base is not None:
        loss = float(base) - float(actual)
    if loss is not None:
        assert abs(float(base) - float(actual) - float(loss)) < .002
    assert (root / path).is_file() and complete in ("0", "1")
    assert math.isfinite(float(actual))
    writer.writerow([sat, site, method, case, hz, db(base), db(actual), db(loss),
                     "complete" if complete == "1" else "miss", path])


# Reported bursts and scheduled quiet fields are different populations.
path = "sonate/sensitivity.tsv"
for row in entries(path, reference="both", subset="reported"):
    label = row["input"]
    assert row["count"] == "23"
    if label == "clean":
        baseline = row["pooled_SNR_dB"]
    result = one("sonate/replay.tsv", input=label)
    record("SONATE-2", "Round Rock", "Rapid 23 reported bursts",
           label, 12000, baseline, row["pooled_SNR_dB"],
           result["Rapid_verified"], path, row["pooled_loss_dB"])

# The actual ISS word did not yield a measurement of spare margin.
iss = "../ISS/20270102-0419"
path = iss + "/analysis/summary.tsv"
live = one(path, site="Ntx", fit="historical", window="all", width_Hz="112.5")
assert live["primary_pass"] == "0"
result = one(iss + "/trials.tsv", record="results/Ntx-raw.log")
record("ISS FM", "Muenster", "live supplemental timing", "raw", 112.5,
       None, live["excess_SNR_dB"], result["gui_complete"], path)
for row in entries("iss/results.tsv", width_hz="112.5", quarter_0_all="0"):
    label = row["trial"]
    if label == "Ntx_historical":
        assert abs(float(row["excess_db"]) - float(live["excess_SNR_dB"])) < .0001
        continue
    log = iss + "/injection/weaker-confirm.log" if label == "weaker" else "iss/" + label + ".log"
    out = fields(log, "SUMMARY ")
    assert out["DATA"] == out["gui_complete"] == out["gui_ab3pi"]
    record("ISS FM", "Oregon", "synthetic", label, 112.5, None,
           row["excess_db"], out["gui_complete"], "iss/results.tsv")

for row in entries("so131/summary.tsv"):
    assert row["DATA"] == row["closed"]
    snr, loss = float(row["SNR_dB_62.5"]), float(row["loss_dB_62.5"])
    assert abs(snr + loss - 14.28452446508) < .001
    record("SO-131", "Sherwood", "raw Auto", row["trial"], 62.5,
           snr + loss, snr, row["closed"], "so131/summary.tsv")

so50 = "../SO-50/20270102-replay"
path = so50 + "/analysis/summary.tsv"
for label in ["AR24-n0", "AR24-n1", "AR24-n3"]:
    row = one(path, trial=label, component="upper", interval="full", width_Hz="112.5")
    assert row["usable"] == "640"
    if label == "AR24-n0":
        baseline = row["excess_dB"]
    out = one(so50 + "/results/trials.tsv", trial=label)
    assert out["DATA"] == out["gui_complete"] == out["ab3pi"]
    record("SO-50", "Sherwood", "tracked Auto", label, 112.5, baseline,
           row["excess_dB"], out["gui_complete"], path)

rs = "../RS-44/20270102-0150"
path = rs + "/analysis/if-snr/measurement.txt"
result = one(rs + "/desktop/status.tsv", case="LV-3000-n260q")
assert result["text"] == "ab3pi" and result["utc_address"] == "878347131"
record("RS-44", "Loveland", "tracked +3000 Hz desktop", "n260q", 20,
       fields(path, "20hz baseline ")["excess_snr_db"],
       fields(path, "20hz noisy ")["excess_snr_db"], "1", path)
for label in ["40", "52", "95"]:
    path = "rs44/noise/" + label + ".snr"
    log = "rs44/noise/" + label + ".log"
    result = fields(log, "SUMMARY ")
    assert result["DATA"] == result["complete"] == result["no_room"] == result["pass_end"]
    if result["DATA"] == "1":
        data = fields(log, "receipt=0 ")
        assert data["ordinal"] == "878347131" and data["payload"] == "1004"
    assert fields(path, "valid_windows_20hz ") == {"baseline": "3446", "noisy": "3446"}
    record("RS-44", "NG5P", "raw single calendar", "n" + label, 20,
           fields(path, "20hz baseline ")["excess_snr_db"],
           fields(path, "20hz noisy ")["excess_snr_db"], result["complete"], path)

jo = "../JO-97/20270102-0340"
for label in ["n20", "n28", "n46"]:
    if label == "n20":
        path = jo + "/if-snr/results/VA-raw-n20.txt"
        result = one(jo + "/desktop/status.tsv", case="VA-raw-n20")
        assert result["text"] == "ab3pi" and result["utc_address"] == "878350546"
        complete, method = "1", "raw desktop"
    else:
        path = "jo97/" + label + "/paired.txt"
        result = fields("jo97/" + label + "/auto.log", "SUMMARY ")
        assert result["DATA"] == result["gui_complete"] == result["no_room"]
        complete, method = result["gui_complete"], "raw Auto"
    record("JO-97", "Virginia", method, label, 20,
           fields(path, "baseline whole 20hz ")["excess_snr_db"],
           fields(path, "noisy whole 20hz ")["excess_snr_db"], complete, path)

path = "ao73-results.txt"
lines = (root / path).read_text().splitlines()
original = {}
tested = passed = 0
for i, line in enumerate(lines):
    if not line.startswith("projected "):
        continue
    site = line.split()[1]
    snr = read_fields(line)["SNR_100_Hz_dB"]
    out = read_fields(lines[i - 1])
    assert out["words"] == out["complete"]
    if not lines[i - 2].startswith("target_noise_rise_dB="):
        assert site not in original and out["complete"] == "1"
        original[site] = snr
        record("AO-73", site, "aligned 3.072 s", "original", 100,
               snr, snr, out["complete"], path)
        continue
    noise = read_fields(lines[i - 2])
    label = noise["target_noise_rise_dB"] + "dB_seed" + noise["seed"]
    tested += 1
    passed += int(out["complete"])
    record("AO-73", site, "aligned 3.072 s", label, 100,
           original[site], snr, out["complete"], path)
assert set(original) == {"NM8", "NM35", "NY35"}
assert tested == 30 and passed == 18

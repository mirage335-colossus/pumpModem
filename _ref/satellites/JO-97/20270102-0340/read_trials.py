"""Reduce the native logs of either study to TSV. No signal processing."""
import csv
from pathlib import Path
import sys


def fields(line):
    return dict(part.split("=", 1) for part in line.split() if "=" in part)


study = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent
ordinal = {"JO-97": "878350546", "SO-131": "878351049", "ISS": "878351737"}[study.parent.name]
out = csv.writer(sys.stdout, delimiter="\t", lineterminator="\n")
out.writerow(("record", "fixture", "calendars", "shift_Hz", "clock_s", "harness_noise",
              "expectation", "exit", "maximum", "cutoff", "DATA", "ordinal", "payload",
              "quiet_receipts", "physical_close", "gui_complete", "gui_partial", "pending",
              "pass_end", "no_room", "gaps", "pcm_sha256"))
for group in (study / "early", study):
    for log in sorted((group / "results").glob("*.log")):
        rows = log.read_text().splitlines()
        def one(prefix):
            matches = [row for row in rows if row.startswith(prefix)]
            if len(matches) != 1:
                raise ValueError(f"{log}: missing or duplicate {prefix}")
            return fields(matches[0])
        run, manifest, result = one("trial="), one("manifest_calendars="), one("SUMMARY ")
        status = one("exit=")["exit"]
        receipts = [fields(row) for row in rows if row.startswith("receipt=")]
        data = [r for r in receipts if r["receipt"] == "0"]
        assert int(result["DATA"]) == len(data) <= 1, log
        assert int(result["complete"]) == sum(r["receipt"] == "3" for r in receipts), log
        for r in data:
            assert r["payload"] == "1004" and r["ordinal"] == ordinal, log
            assert float(r["score"]) >= float(r["cutoff"]), log
        assert (status == "0") == (bool(data) == (run["expectation"] == "word")), log
        identities = (group / "receipts" / (run["source"] + ".log")).read_text()
        for row in rows[1:4]:
            digest, filename = row.split()
            assert digest in identities and len(digest) == 64, (log, filename)
            if filename == "capture.f32le":
                pcm = digest
        item = data[0] if data else {}
        out.writerow((log.relative_to(study), run["source"], manifest["calendars"],
                      run["shift"], run["utc_shift"], run["noise"], run["expectation"],
                      status, result["maximum"], result["cutoff"], len(data),
                      item.get("ordinal",""), item.get("payload",""),
                      sum(r["receipt"] == "1" for r in receipts),
                      *(result[name] for name in ("complete", "gui_complete", "gui_partial",
                                                 "gui_pending", "pass_end", "no_room", "gaps")), pcm))

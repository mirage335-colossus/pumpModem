"""Describe the historical Matrix suite excerpts. No modem or network required."""

import argparse
import csv
import hashlib
import math
import re
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
FIELDS = ("source", "line", "round", "suite", "condition", "loss_db", "data_duration",
          "margin_db", "result", "detail", "case_wall_s", "muted_tones", "energy_margin_db")


def read(name):
    with (HERE / name).open(encoding="utf-8", newline="") as stream:
        return list(csv.DictReader(stream))


def extract(source, text):
    """Project this specific set of historical exports, retaining line locators."""
    suite = round_no = ""
    row = None
    for n, line in enumerate(text.splitlines(), 1):
        if line.startswith("Round "):
            label, suite = line.split(" · ")
            round_no = label.split()[1]
        elif re.fullmatch(r"(?:HF |VHF |UHF |EME |Sub9kHz ).+|Acoustic", line) and " · " not in line:
            suite = line
        elif status := re.search(r" · (Passed|Failed) · ([^·]+)", line):
            if row:
                yield row
            if not suite:
                raise ValueError(f"Missing suite at {source}:{n}")
            result, detail = status.groups()
            detail = detail.strip()
            if detail.startswith("incomplete exposure"):
                detail = "incomplete exposure"
            row = dict(zip(FIELDS, (
                source, str(n), round_no, suite, line.split(" · ")[0],
                re.search(r"planned ([\d.]+) dB loss", line)[1],
                re.search(r" · DATA ([\d.]+ [a-z]+) · ", line)[1],
                re.search(r"modeled margin ([\d.]+) dB", line)[1],
                result, detail, re.search(r"([\d.]+) s case wall", line)[1], "", ""
            ), strict=True))
        elif line.startswith("  Scheduled RF interruption") and source in SUB9:
            row["muted_tones"] = re.search(r"of 32 · --data-outage \d+:(\d+):", line)[1]
            if ("energy-loss limit" in line) != (source >= "A21"):
                raise ValueError(f"Unexpected interruption format at {source}:{n}")
            if margin := re.search(r"energy-only margin ([\d.]+) dB", line):
                row["energy_margin_db"] = margin[1]
    if row:
        yield row


SUB9 = [f"A{i}" for i in range(11, 23)]


def check_originals(folder, manifest, rows):
    """Optional byte-level cross-check for a custodian with the named source files."""
    extracted = []
    for item in manifest:
        source = item["source"]
        data = (folder / (source + ".txt")).read_bytes()
        if hashlib.sha256(data).hexdigest() != item["sha256"]:
            raise ValueError(f"{source} differs from the supplied file")
        if item["duplicate_of"] or item["kind"] == "review":
            continue
        text = data.decode("utf-8")
        header = text.splitlines()[0]
        for field, pattern in (("suite_wall_s", r"([\d.]+) s suite wall"),
                               ("compatible_gpus", r"(\d+) compatible GPU device"),
                               ("worker_lane_budget", r"(\d+) worker lane budget")):
            found = re.search(pattern, header)
            if item[field] != (found[1] if found else ""):
                raise ValueError(f"Header mismatch for {source} field {field}")
        extracted.extend(extract(source, text))
    if extracted != rows:
        raise ValueError("Originals do not reproduce the preserved observations")
    print("All source digests and extracted case fields match.")


def describe(manifest, rows):
    ids = [m["source"] for m in manifest]
    if ids != [f"A{i:02d}" for i in range(1, 34)]:
        raise ValueError("Unexpected source list")
    seen = {}
    for m in manifest:
        key, digest = m["source"], m["sha256"]
        if m["duplicate_of"] != seen.get(digest, ""):
            raise ValueError(f"Duplicate mismatch at {key}")
        seen.setdefault(digest, key)
        results = Counter(r["result"] for r in rows if r["source"] == key)
        expected = {s: int(m[s.lower()] or 0) for s in ("Passed", "Failed")}
        if results != Counter(expected):
            raise ValueError(f"Outcome count mismatch at {key}")
    if not {r["source"] for r in rows}.issubset(ids):
        raise ValueError("Unknown source")
    if len({(r["source"], r["line"]) for r in rows}) != len(rows):
        raise ValueError("Duplicate row locator")

    print(f"{len(ids)} submissions, {len(seen)} distinct files, {len(rows)} terminal rows")
    for kind in dict.fromkeys(m["kind"] for m in manifest):
        keys = [m["source"] for m in manifest if m["kind"] == kind and not m["duplicate_of"]]
        subset = [r for r in rows if r["source"] in keys]
        print(kind, len(keys), "files", dict(Counter(r["result"] for r in subset)))
    for key in ("A31", "A32"):
        print(key, Counter((r["condition"], r["result"], r["detail"].split(" at ")[0]
                            if r["result"] == "Failed" else "") for r in rows if r["source"] == key))

    print("Sub9 rows in submitted order", *SUB9)
    grid = {(r["suite"], r["condition"], r["source"]): r for r in rows if r["source"] in SUB9}
    if len(grid) != 72:
        raise ValueError("Expected six distinct conditions per Sub9 file")
    for suite, condition in dict.fromkeys((s, c) for s, c, _ in grid):
        print(suite, condition, *(grid[suite, condition, k]["result"][0] for k in SUB9))
    misses = [float(r["energy_margin_db"]) for r in grid.values() if r["result"] == "Failed"]
    print("Sub9 energy-only margins on misses (dB)", min(misses), max(misses))
    # Retrospective calculation on the eight exports shared together.
    def allowed(margin):
        return math.floor(32 * (1 - 10 ** (-margin / 10)) / 3)

    budget = Counter()
    for r in grid.values():
        if "A13" <= r["source"] <= "A20":
            margin = float(r["margin_db"])
            if allowed(margin - .005) != allowed(margin + .005):
                raise ValueError("Printed precision changes the whole-visit limit")
            budget[int(r["muted_tones"]) > allowed(margin), r["result"]] += 1
    print("A13–A20 (above retrospective limit, result)", budget)
    for key in ("A23", "A26", "A28"):
        plans = {(r["suite"], r["condition"]): float(r["loss_db"]) for r in rows if r["source"] == key}
        if len(plans) != 130:
            raise ValueError(f"Unexpected case coverage at {key}")
        if key != "A23":
            if plans.keys() != baseline.keys():
                raise ValueError(f"Unmatched case labels at {key}")
            changed = [k for k in plans if plans[k] != baseline[k]]
            print(key, len(changed), "planned losses differ from", previous, Counter(k[0] for k in changed))
            for suite in sorted({k[0] for k in changed}):
                deltas = [plans[k] - baseline[k] for k in changed if k[0] == suite]
                print(suite, f"{min(deltas):+.1f} to {max(deltas):+.1f} dB")
        for r in rows:
            if r["source"] == key and r["condition"] == "None 0Hz 0ms" and r["suite"].endswith(" GPSDO"):
                print(key, r["suite"], "None", r["loss_db"], "dB", r["data_duration"])
        previous, baseline = key, plans
    return grid


def figure(grid, output):
    """An editable SVG. Each cell contains a count, not a probability."""
    svg = [
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 922 410" width="922" height="410" role="img" aria-labelledby="t d">',
        '<title id="t">Sub9 results by oscillator and spread</title>',
        '<desc id="d">Twelve supplied exports in order. Of 14 failed rows, 10 are OCXO Moderate, three TCXO Moderate and one OCXO Best. Numbers count muted visits.</desc>',
        '<rect width="922" height="410" fill="white"/>',
        '<g font-family="DejaVu Sans, sans-serif" fill="#172e43" font-size="15">',
        '<text x="22" y="32" font-size="20" font-weight="bold">Muted visits per 32-visit word</text>',
        '<rect x="681" y="16" width="21" height="18" rx="2" fill="#e4eff3"/>',
        '<text x="710" y="31">Passed</text>',
        '<rect x="791" y="16" width="21" height="18" rx="2" fill="#8b3219"/>',
        '<text x="820" y="31">Failed</text>',
        '<text x="22" y="77" font-weight="bold">GPSDO</text>',
        '<text x="108" y="77" font-weight="bold">Spread</text>',
    ]
    for j, key in enumerate(SUB9):
        svg.append(f'<text x="{237+55*j}" y="77" text-anchor="middle">{key}</text>')
    for i, (suite, condition) in enumerate(dict.fromkeys((s, c) for s, c, _ in grid)):
        y = 91 + 40 * i + 10 * (i // 3)
        osc = suite.split()[-1]
        spread = condition.split(" 0")[0].removeprefix("Sub9 ").capitalize()
        if i % 3 == 0:
            svg.append(f'<text x="22" y="{y+24}" font-weight="bold">{osc}</text>')
        svg.append(f'<text x="108" y="{y+24}">{spread}</text>')
        for j, key in enumerate(SUB9):
            row = grid[suite, condition, key]
            bg, fg = ("#8b3219", "white") if row["result"] == "Failed" else ("#e4eff3", "#172e43")
            x = 212 + 55 * j
            svg.append(f'<rect x="{x}" y="{y}" width="50" height="35" rx="3" fill="{bg}"/>')
            svg.append(f'<text x="{x+25}" y="{y+24}" text-anchor="middle" font-size="17" fill="{fg}">{int(row["muted_tones"])}</text>')
    svg.extend([
        '<path d="M759 57 V345" stroke="#172e43" stroke-dasharray="4 4"/>',
        '<text x="22" y="370">A11–A20 used a fraction of total energy. A21–A22 used a fraction of surplus energy.</text>',
        '<text x="22" y="393">Columns follow submission order. These selected logs do not estimate failure rates.</text>',
        '</g></svg>',
    ])
    output.write_text("\n".join(svg) + "\n", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--originals", type=Path, help="Optional folder containing A01.txt through A33.txt")
    parser.add_argument("--figure", type=Path, help="Write the Sub9 matrix as SVG")
    args = parser.parse_args()
    sources, cases = read("sources.csv"), read("cases.csv")
    grid = describe(sources, cases)
    if args.originals:
        check_originals(args.originals, sources, cases)
    if args.figure:
        figure(grid, args.figure)

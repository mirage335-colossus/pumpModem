"""Derive only the factual station cues used in the context tables (CC0-1.0).

Usage: python3 -B station_sources.py fcc l_amat.zip
       python3 -B station_sources.py fm repeaters.json
Default: compare with the corresponding table. Append --emit to print TSV instead.
No network calls. Only use the source formats described in COVERAGE.md.
"""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import re
import sys
from zipfile import ZipFile


def report(*parts):
    print(*parts, file=sys.stderr)


def fcc_records(archive, kind, fields):
    with archive.open(kind + ".dat") as stream:
        for number, line in enumerate(stream, 1):
            parts = line.rstrip(b"\r\n").split(b"|")
            if len(parts) != fields or parts[0] != kind.encode():
                raise ValueError(f"unexpected {kind} format on row {number}")
            yield parts


def clubs(path):
    """Join applicant type to license status by ULS key AND call, never by call alone."""
    with ZipFile(path) as archive:
        report(archive.read("counts").splitlines()[0].decode("ascii"))
        club_keys = set()
        n = 0
        for r in fcc_records(archive, "EN", 30):
            n += 1
            if r[5] == b"L" and r[23] == b"B":
                club_keys.add((r[1], r[4]))
        report("EN rows", n, "club licensee keys", len(club_keys))
        active = set()
        statuses = Counter()
        n = 0
        for r in fcc_records(archive, "HD", 59):
            n += 1
            key = r[1], r[4]
            if key in club_keys:
                statuses[r[5]] += 1
                if r[5] == b"A" and r[6] in (b"HA", b"HV"):
                    call = r[4].decode("ascii")
                    if not re.fullmatch("[A-Z0-9]+", call) or not r[1].isdigit():
                        raise ValueError("unexpected active club key")
                    active.add((call, int(r[1])))
        report("HD rows", n, "matched statuses", statuses, "selected", len(active),
               "calls", len({call for call, _ in active}))
    if not active:
        raise ValueError("empty club selection")
    return "call\tuls_id\n" + "".join(f"{call}\t{key}\n" for call, key in sorted(active))


# Broad numerical screening ranges for this collection. These are not band plans.
BANDS = ((28, 30), (50, 54), (69, 71), (144, 148), (220, 225),
         (420, 450), (902, 928), (1240, 1300))


def same_band(hz, delta):
    return any(lo * 10**6 <= min(hz, hz + delta) and max(hz, hz + delta) < hi * 10**6
               for lo, hi in BANDS)


def fm_calls(path):
    """Collapse a source snapshot to call spellings and possible FM downlinks."""
    data = json.loads(path.read_bytes())
    rejected = Counter()
    kept = defaultdict(lambda: defaultdict(set))
    for row in data:
        if not {"FM", "NFM"}.intersection(re.split(r"[/+]", row["mode"].strip().upper())):
            rejected["mode"] += 1
            continue
        hz, delta = row["frequency"], row["offset"]
        if type(hz) is not int or type(delta) is not int or not delta:
            rejected["missing or zero split"] += 1
            continue
        if not same_band(hz, delta):
            rejected["frequency range"] += 1
            continue
        raw = row["callsign"].strip()
        # A channel designator can look exactly like a call. This one feed has
        # R0a through R7a and RU examples in its callsign field.
        if row.get("group") == "ik2ane" and re.fullmatch(r"RU?[0-9]{1,2}a", raw):
            rejected["channel label"] += 1
            continue
        # Preserve the base candidate only for a terminal /R or -R.
        call = re.sub(r"[-/]R$", "", raw.upper())
        if not raw.isascii() or not re.fullmatch(r"(?:[A-Z]{1,2}|[0-9][A-Z]|[A-Z][0-9])[0-9]{1,2}[A-Z]{1,4}", call):
            rejected["spelling"] += 1
            continue
        flag = row["operational"]
        if type(flag) is not int or flag not in (0, 1):
            raise ValueError("unrecognized operational flag")
        kept[call][hz].add(flag)
    if not kept:
        raise ValueError("empty FM selection")
    report("input", len(data), "excluded by first reason", rejected,
           "included", len(data) - sum(rejected.values()), "pairs", sum(map(len, kept.values())),
           "calls", len(kept))
    result = ["call\toutputs_hz\tsource_flags\n"]
    for call, outputs in sorted(kept.items()):
        hz = sorted(outputs)
        flags = ["?" if len(outputs[f]) > 1 else str(next(iter(outputs[f]))) for f in hz]
        result.append(f"{call}\t{','.join(map(str, hz))}\t{''.join(flags)}\n")
    return "".join(result)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", choices=("fcc", "fm"))
    parser.add_argument("path", type=Path)
    parser.add_argument("--emit", action="store_true")
    args = parser.parse_args()
    digest = hashlib.sha256()
    with args.path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    report("sha256", digest.hexdigest())
    name, generate = (("us-clubs.tsv", clubs) if args.source == "fcc" else ("fm-calls.tsv", fm_calls))
    result = generate(args.path).encode("ascii")
    if args.emit:
        sys.stdout.buffer.write(result)
    elif Path(__file__).with_name(name).read_bytes() != result:
        raise SystemExit("snapshot differs from " + name)
    else:
        report("Matches", name)

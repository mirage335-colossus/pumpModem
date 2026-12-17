"""Exploratory statistics on already annotated durations. No receiver or audio.
Run with Python >=3.10. See 10-timing-audit.md for provenance and definitions.
Arguments: path to cw-morse1 annotations.sqlite, then directory of TEMPO .npy files.
"""
from collections import Counter, defaultdict
from hashlib import sha256
from itertools import groupby, pairwise
from math import exp, isfinite, log
from pathlib import Path
from statistics import correlation, fmean, median
from struct import iter_unpack
import sqlite3
import sys

CODE = dict(zip("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", (
    ".- -... -.-. -.. . ..-. --. .... .. .--- -.- .-.. -- -. --- .--. "
    "--.- .-. ... - ..- ...- .-- -..- -.-- --.. ----- .---- ..--- ...-- "
    "....- ..... -.... --... ---.. ----."
).split(), strict=True))


def digest(path):
    h = sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def summary(label, values):
    """Linearly interpolated quantiles at ranks p(n-1)."""
    x = sorted(values)
    def quantile(p):
        index = (len(x) - 1) * p
        i = int(index)
        return x[i] + (index - i) * (x[min(i + 1, len(x) - 1)] - x[i])
    print(f"{label:31} {len(x):8}", *(f"{quantile(p):9.4f}" for p in (.01, .1, .5, .9, .99)))


def tempo(directory):
    print("TEMPO experiment 4, unpaired, untrimmed")
    for group in ("main", "qrqcw"):
        for field in ("r", "omega"):
            name = f"exp4_{field}_{group}.npy"
            path = directory / name
            print(name, digest(path))
            data = path.read_bytes()
            # Only the little-endian float64 vectors in this specific release.
            assert data[:8] == b"\x93NUMPY\x01\x00"
            end = 10 + int.from_bytes(data[8:10], "little")
            header = data[10:end].decode("ascii")
            assert "'descr': '<f8'" in header
            vector = [x for x, in iter_unpack("<d", data[end:])]
            assert f"'shape': ({len(vector)},)" in header
            assert all(isfinite(x) and x > 0 for x in vector)
            summary(group + " " + field, vector)
            if field == "r":
                print("  r>5", sum(r > 5 for r in vector), "r>8", sum(r > 8 for r in vector))


def pairs_report(label, values):
    """Use adjacent groups from the same excerpt, no cross-clip pairs."""
    x, y = zip(*values)
    print(f"{label:28} n={len(x)} Pearson(log dot change, log dash change)={correlation(x,y):.4f}")
    def ranks(v):
        counts = Counter(v)
        below = 0
        rank = {}
        for k, n in sorted(counts.items()):
            rank[k] = below + (n + 1) / 2
            below += n
        return [rank[k] for k in v]
    print("  Spearman (average ties)", f"{correlation(ranks(x), ranks(y)):.4f}")
    summary("larger ratio / smaller ratio", (exp(abs(a - b)) for a, b in values))
    summary("absolute log dot change", map(abs, x))
    summary("absolute log dash change", map(abs, y))


def context_probe(groups_by_master, adjacent_by_master):
    """One hidden gap at a time, all other symbols and boundaries supplied.

    Compare frequencies of the two local strings to frequencies of the
    two whole groups. Counts exclude the current source master entirely.
    No decoder training, audio input or inference of omitted marks.
    """
    decode = {pattern: ch for ch, pattern in CODE.items()}
    assert len(decode) == len(CODE)
    def alternatives(word):
        for i, ch in enumerate(word):
            code = CODE[ch]
            for j in range(1, len(code)):
                left, right = decode.get(code[:j]), decode.get(code[j:])
                if left and right:
                    yield ch, left + right, True, word[:i] + left + right + word[i+1:]
            if i + 1 < len(word):
                merged = decode.get(code + CODE[word[i+1]])
                if merged:
                    yield merged, word[i:i+2], False, word[:i] + merged + word[i+2:]
    assert ("N", "TE", False, "NST") in set(alternatives("TEST"))
    assert ("N", "TE", True, "TEST") in set(alternatives("NST"))
    whole, short, totals = Counter(), Counter(), defaultdict(Counter)
    per_source = {}
    for source, groups in groups_by_master.items():
        whole.update(groups)
        local = Counter()
        for word, weight in groups.items():
            for size in (1, 2):
                for i in range(len(word) - size + 1):
                    local[word[i:i+size]] += weight
        short.update(local)
        per_source[source] = local
    changes = []
    for source, groups in groups_by_master.items():
        local = per_source[source]
        record = Counter()
        for word, weight in groups.items():
            true_freq = whole[word] - groups[word]
            for merged, split, is_merged, other in alternatives(word):
                other_freq = whole[other] - groups[other]
                prefer_merged = short[merged] - local[merged] >= short[split] - local[split]
                base_ok = prefer_merged == is_merged
                whole_ok = base_ok if true_freq == other_freq else true_freq > other_freq
                buckets = ["all", "true seen" if true_freq else "true unseen",
                           "merged" if is_merged else "split",
                           "digits present" if any(ch.isdigit() for ch in word) else "letters only"]
                for aggregate in [record] + [totals[key] for key in buckets]:
                    aggregate["sites"] += weight
                    aggregate["base_wrong"] += weight * (not base_ok)
                    aggregate["whole_wrong"] += weight * (not whole_ok)
                    aggregate["fixed"] += weight * (not base_ok and whole_ok)
                    aggregate["spoiled"] += weight * (base_ok and not whole_ok)
        if record["sites"]:
            changes.append(100 * (record["fixed"] - record["spoiled"]) / record["sites"])
    print("Single erased gap, other boundaries given. Leave one master out.")
    print("category, sites, local errors, whole-group errors, corrected, spoiled")
    for label, item in sorted(totals.items()):
        assert item["base_wrong"] - item["whole_wrong"] == item["fixed"] - item["spoiled"]
        print(label, *(item[k] for k in ("sites", "base_wrong", "whole_wrong", "fixed", "spoiled")))
    summary("per-master gain (points)", changes)
    print("masters positive, zero, negative", sum(d > 0 for d in changes),
          changes.count(0), sum(d < 0 for d in changes))

    # Additional information from the immediately preceding group, if any.
    # All references to frequencies still exclude the current recording.
    pairs = Counter()
    for group_pairs in adjacent_by_master.values():
        pairs.update(group_pairs)
    fields = ("sites", "whole_errors", "pair_repairs", "pair_damage",
              "repeat_repairs", "repeat_damage")
    prev = defaultdict(Counter)
    gain = {"pair": [], "repeat": []}
    for source, group_pairs in adjacent_by_master.items():
        groups, local = groups_by_master[source], per_source[source]
        record = Counter()
        for (before, word), weight in group_pairs.items():
            freq = whole[word] - groups[word]
            jointly = pairs[before, word] - group_pairs[before, word]
            for merged, split, is_merged, other in alternatives(word):
                alt_freq = whole[other] - groups[other]
                alt_jointly = pairs[before, other] - group_pairs[before, other]
                prefer_merged = short[merged] - local[merged] >= short[split] - local[split]
                ok = prefer_merged == is_merged if freq == alt_freq else freq > alt_freq
                pair_ok = ok if jointly == alt_jointly else jointly > alt_jointly
                repeat_ok = before == word if before in (word, other) else ok
                events = (True, not ok, pair_ok and not ok, ok and not pair_ok,
                          repeat_ok and not ok, ok and not repeat_ok)
                for table in (record, prev["all"], prev["seen" if freq else "unseen"],
                              prev["repeated" if before == word else "changed"]):
                    for field, event in zip(fields, events, strict=True):
                        if event:
                            table[field] += weight
        if record["sites"]:
            for name in gain:
                gain[name].append(record[name + "_repairs"] - record[name + "_damage"])
    print("With a known previous group in the same clip:", *fields)
    for label, item in sorted(prev.items()):
        print(label, *(item[k] for k in fields))
    for k in fields:
        assert prev["all"][k] == prev["seen"][k] + prev["unseen"][k]
        assert prev["all"][k] == prev["repeated"][k] + prev["changed"][k]
    for name, values in gain.items():
        assert sum(values) == prev["all"][name + "_repairs"] - prev["all"][name + "_damage"]
        print(name, "masters positive, zero, negative", sum(v > 0 for v in values),
              values.count(0), sum(v < 0 for v in values))


def study(path):
    checksum = digest(path)
    print("cw-morse1 annotations.sqlite", checksum)
    if checksum != "b102738d9ecde72b76a086cdfb6de98cfa2b32ea2a9a5a8ddebe7e25ddef38ae":
        raise ValueError("Unexpected database release")
    db = sqlite3.connect(path.resolve().as_uri() + "?mode=ro&immutable=1", uri=True)
    db.execute("PRAGMA temp_store=MEMORY")
    db.execute("PRAGMA query_only=ON")
    print("accepted train clips, source masters, distinct PCM hashes",
          *db.execute("SELECT count(*), count(distinct source_id), count(distinct pcm_sha256) FROM training").fetchone())
    sql = """SELECT c.id,c.source_id,c.window_id,c.text,c.snr_250hz_db,
                    m.symbol_index,m.mark_index,m.kind,m.start_us,m.end_us,m.gap_before_us
             FROM training c JOIN marks m ON c.id=m.clip
             ORDER BY c.id, m.symbol_index, m.mark_index"""
    counts, inventory = Counter(), Counter()
    by_source = defaultdict(list)
    distributions = defaultdict(list)
    gaps = defaultdict(list)
    confusion = [Counter() for _ in range(3)]
    pairsets = defaultdict(list)
    seen_windows = set()
    paired_windows = set()
    groups_by_master = defaultdict(Counter)
    adjacent_by_master = defaultdict(Counter)
    for clip, stream in groupby(db.execute(sql), lambda row: row[0]):
        rows = list(stream)
        _, source, window, text, snr = rows[0][:5]
        counts["guided clips"] += 1
        counts["guided marks"] += len(rows)
        assert rows[0][-1] is None
        for a, b in pairwise(rows):
            assert b[-3] - a[-2] == b[-1] > 0
        assert all(r[-2] > r[-3] for r in rows)
        if any(ch not in CODE and ch != " " for ch in text):
            counts["clips outside alphabet"] += 1
            continue
        words = text.split(" ")
        assert all(words)
        expected = [(i, j, kind) for i, ch in enumerate("".join(words))
                    for j, kind in enumerate(CODE[ch])]
        if [row[5:8] for row in rows] != expected:
            counts["clips with symbol mismatch"] += 1
            continue
        counts["aligned clips"] += 1
        counts["aligned marks"] += len(rows)
        adjacent_by_master[source].update(pairwise(words))
        assert window is not None
        first = (source, window) not in seen_windows
        seen_windows.add((source, window))
        # Use the supplied mark identities to remove nominal dash length.
        # A reference-assisted scale, unavailable to a blind decoder.
        unit = median((r[-2] - r[-3]) / (3 if r[7] == "-" else 1) for r in rows)
        groups = []
        cursor = 0
        for position, word in enumerate(words):
            inventory[word] += 1
            groups_by_master[source][word] += 1
            lengths = {".": [], "-": []}
            halves = [{".": [], "-": []} for _ in range(2)]
            for i, ch in enumerate(word):
                for j, kind in enumerate(CODE[ch]):
                    row = rows[cursor]
                    cursor += 1
                    lengths[kind].append(row[-2] - row[-3])
                    halves[int(i >= len(word) // 2)][kind].append(row[-2] - row[-3])
                    if row[-1] is None:
                        continue
                    reference = 0 if j else (1 if i else 2)
                    gap = row[-1] / unit
                    gaps[reference].append(gap)
                    confusion[reference][int(gap >= 2) + int(gap >= 5)] += 1
            dots, dashes = lengths["."], lengths["-"]
            smaller = min(len(dots), len(dashes))
            if smaller == 0:
                groups.append(None)
                continue
            dot, dash = fmean(dots), fmean(dashes)
            ratio = dash / dot
            distributions["all mixed groups"].append(ratio)
            if smaller < 2:
                groups.append(None)
                continue
            groups.append((word, log(dot), log(dash)))
            by_source[source].append(ratio)
            distributions["2+ each"].append(ratio)
            if first:
                distributions["first clip/window"].append(ratio)
            if 0 < position < len(words) - 1:
                distributions["interior"].append(ratio)
            if smaller >= 4:
                distributions["4+ each"].append(ratio)
            if min(len(h[k]) for h in halves for k in ".-") >= 2:
                change = tuple(log(fmean(halves[1][k]) / fmean(halves[0][k])) for k in ".-")
                pairsets["within group halves"].append(change)
                if 0 < position < len(words) - 1:
                    pairsets["interior group halves"].append(change)
            if snr is not None:
                distributions["SNR <=5 dB" if snr <= 5 else "SNR >5 dB"].append(ratio)
            for label, sample in (("dot", dots), ("dash", dashes)):
                distributions[label + " max/min"].append(max(sample) / min(sample))
                if len(sample) == 2:
                    distributions[label + " max/min, n=2"].append(max(sample) / min(sample))
        assert cursor == len(rows)
        for left, right in pairwise(groups):
            if left is None or right is None:
                continue
            delta = (right[1] - left[1], right[2] - left[2])
            pairsets["all adjacent"].append(delta)
            if (source, window) not in paired_windows:
                pairsets["first pair/window"].append(delta)
                paired_windows.add((source, window))
            if left[0] == right[0]:
                pairsets["same spelling"].append(delta)
            else:
                pairsets["different spelling"].append(delta)
    db.close()
    for key in ("guided clips", "guided marks", "clips outside alphabet",
                "clips with symbol mismatch", "aligned clips", "aligned marks"):
        print(key, counts[key])
    print("distinct parent windows in aligned set", len(seen_windows))
    print("all groups, distinct strings", inventory.total(), len(inventory))
    print("counts of selected literal groups", {t: inventory[t] for t in
          ("CQ", "DE", "TEST", "599", "5NN", "TU", "73", "AGN", "QTH", "NAME", "WX")})
    print("ten most frequent strings, total occurrences only", sum(n for _, n in inventory.most_common(10)))
    print("dash mean/dot mean, except where marked max/min")
    for key in sorted(distributions):
        summary(key, distributions[key])
        if key in ("2+ each", "all mixed groups"):
            print("  r>5", sum(r > 5 for r in distributions[key]), "r>8", sum(r > 8 for r in distributions[key]))
    print("contributing masters, largest count", len(by_source), max(map(len, by_source.values())))
    for p in (0.1, 0.5, 0.9):
        # Per-master middle order statistics, linear interpolation as above.
        sub = []
        for rr in by_source.values():
            if len(rr) >= 100:
                x = sorted(rr)
                loc = (len(x) - 1) * p
                i = int(loc)
                sub.append(x[i] + (loc-i) * (x[i+1]-x[i]))
        summary(f"master p{int(100*p)} (>=100 groups)", sub)
    for label in sorted(pairsets):
        pairs_report(label, pairsets[label])
    for i, label in enumerate(("inside character", "between characters", "between groups")):
        summary("gap/u " + label, gaps[i])
        print("  assigned inside, between chars, between groups", *(confusion[i][k] for k in range(3)))
    context_probe(groups_by_master, adjacent_by_master)


if __name__ == "__main__":
    print("Quantile tables: label, n, p01, p10, p50, p90, p99")
    study(Path(sys.argv[1]))
    tempo(Path(sys.argv[2]))

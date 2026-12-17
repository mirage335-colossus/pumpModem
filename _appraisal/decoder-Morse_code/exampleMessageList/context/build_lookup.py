"""Offline index builder and data checks for the Morse context tables (CC0-1.0).

Requires Python 3.10+. No audio, network, receiver or application dependencies.
Run with --emit to write a fresh TSV to stdout. Otherwise check the saved index.
Use --scope curated or --scope fcc with --emit for smaller independent subsets.
"""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
import re
import sys
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parent
CODE = dict(zip("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", (
    ".- -... -.-. -.. . ..-. --. .... .. .--- -.- .-.. -- -. --- .--. "
    "--.- .-. ... - ..- ...- .-- -..- -.-- --.. ----- .---- ..--- ...-- "
    "....- ..... -.... --... ---.. ----."
).split(), strict=True))
CODE.update({".": ".-.-.-", ",": "--..--", "?": "..--..", "/": "-..-.",
             "-": "-....-", "=": "-...-", "+": ".-.-.", "(": "-.--.",
             ")": "-.--.-", ":": "---...", "'": ".----.", "@": ".--.-."})


def require(condition, message):
    if not condition:
        raise ValueError(message)


def rows(name, header):
    path = ROOT / (name + ".tsv")
    lines = path.read_text(encoding="utf-8").splitlines()
    cols = header.split()
    require(lines and lines[0].split("\t") == cols, f"{path}: header")
    seen = set()
    for i, line in enumerate(lines[1:], 2):
        where = f"{path.name}:{i}"
        cells = line.split("\t")
        require(len(cells) == len(cols) and all(s and s == s.strip() for s in cells), where)
        require(line not in seen, f"{where}: duplicate")
        seen.add(line)
        row = dict(zip(cols, cells, strict=True))
        if "source" in row:
            link = urlsplit(row["source"])
            require(link.scheme in ("http", "https") and link.netloc
                    and not re.search(r"\s", row["source"]), f"{where}: source")
        yield row


def encode(form):
    """Angle brackets join one sign. Slash surrounded by spaces is output notation."""
    words = form.split(" ")
    require(all(words), f"empty group in {form!r}")
    return " / ".join(CODE[w] if w.startswith("<") else " ".join(CODE[c] for c in w)
                      for w in words)


def marks(code):
    return code.replace(" ", "").replace("/", "")


def check_series():
    assignments = defaultdict(set)
    for r in rows("call-series", "allocation series"):
        for label in r["series"].split(" "):
            require(re.fullmatch(r"[A-Z0-9]{2}(?:[A-Z]-[A-Z0-9]{2}[A-Z])?", label), label)
            if len(label) == 2:
                first, last = "A", "Z"
            else:
                require(label[:2] == label[4:6] and label[2] < label[-1], label)
                first, last = label[2], label[-1]
            for i in range(ord(first), ord(last) + 1):
                key = label[:2] + chr(i)
                require(r["allocation"] not in assignments[key], "overlap: " + key)
                assignments[key].add(r["allocation"])
    require(len(assignments) == 948 * 26, "ITU series coverage")
    require(all(len(v) == (3 if k.startswith("PJ") else 1) for k, v in assignments.items()),
            "unexpected shared series")
    for key, label in (("3DM", "Eswatini"), ("3DN", "Fiji"), ("SSM", "Egypt"), ("SSN", "Sudan")):
        require(assignments[key] == {label}, key)


def add_stations(uses, scope, services):
    clubs, pairs = set(), set()
    if scope != "curated":
        for r in rows("us-clubs", "call uls_id"):
            call = r["call"]
            require(call not in clubs and re.fullmatch("[A-Z]{1,2}[0-9][A-Z]{1,3}", call)
                    and re.fullmatch("[0-9]+", r["uls_id"]), call)
            clubs.add(call)
            uses[call].add("us-clubs")
        require("N5OAK" in clubs and "W1AW" in clubs, "FCC club examples")
    if scope == "all":
        for r in rows("fm-calls", "call outputs_hz source_flags"):
            call = r["call"]
            require(re.fullmatch("[A-Z0-9]{3,9}", call) and "fm-calls" not in uses[call], call)
            hz = list(map(int, r["outputs_hz"].split(",")))
            require(hz == sorted(set(hz)) and 28000000 <= hz[0] <= hz[-1] < 1300000000, call)
            require(len(r["source_flags"]) == len(hz) and set(r["source_flags"]) <= set("01?"), call)
            pairs.update((call, f) for f in hz)
            uses[call].add("fm-calls")
        require({f for c, f in pairs if c == "N5OAK"} == {147250000, 147320000, 441775000},
                "recheck N5OAK and its source snapshot")
        combined = pairs | services
        calls = {c for c, _ in combined}
        print(f"{len(pairs)} reported FM pairs, {len(combined)} combined pairs, "
              f"{len(calls)} combined calls, {len(clubs & calls)} also FCC clubs", file=sys.stderr)


def build(scope="all"):
    uses = defaultdict(set)
    signs = list(rows("signals", "form morse domain meaning cue source"))
    for r in signs:
        form = r["form"]
        if re.fullmatch(r"<[A-Z]+>", form):
            CODE[form] = "".join(CODE[c] for c in form[1:-1])
        require(encode(form) == r["morse"], "signal mismatch: " + form)
        uses[form].add("signals:" + r["domain"])

    for name in ("abbreviations", "radio-terms", "q-codes", "regional", "contest-fields",
                 "operator-usage"):
        for r in rows(name, "form domain meaning cue source"):
            # Kana spellings and administrative labels are not literal candidates.
            if r["domain"] not in ("ja-sign", "ja-label"):
                uses[r["form"]].add(name + ":" + r["domain"])
    words = set()
    for name in ("words", "word-extensions"):
        for r in rows(name, "form topics"):
            word = r["form"]
            require(word.isalpha() and word.isascii() and word.isupper() and word not in words, word)
            words.add(word)
            uses[word].add(name)
    for r in rows("phrases", "form domain"):
        uses[r["form"]].add("phrases:" + r["domain"])
    for r in rows("locations", "form place postal arrl_rac"):
        for tag in ("postal", "arrl_rac"):
            if r[tag] != "-":
                uses[r["form"]].add("locations:" + r[tag])
    for name in ("call-prefixes", "call-qualifiers"):
        prefs = set()
        for r in rows(name, "prefix region constraint source"):
            prefix = r["prefix"]
            require(prefix not in prefs and re.fullmatch("[A-Z0-9]+", prefix), prefix)
            prefs.add(prefix)
            # A call fragment should not be promoted to a whole word.
    check_series()
    services = set()
    repeater_calls = set()
    evidence = Counter()
    for file in sorted(ROOT.glob("repeaters-*.tsv")):
        for r in rows(file.stem, "call name region output_mhz evidence morse_text note source"):
            call, kind, text = r["call"], r["evidence"], r["morse_text"]
            require(re.fullmatch("[A-Z0-9/]+", call) and float(r["output_mhz"]) > 0, call)
            require(kind in ("cw", "text", "listed", "fragment", "courtesy"), kind)
            require((text == "-") == (kind in ("cw", "listed")), call)
            if kind == "text":
                require(call in text, "check explicit ID " + call)
            evidence[kind] += 1
            services.add((call, round(float(r["output_mhz"]) * 1_000_000)))
            repeater_calls.add(call)
            uses[call].add("repeater:call")
            if text != "-":
                uses[text].add("repeater:" + kind)
    require({f for c, f in services if c == "N5OAK"} == {147250000, 147320000, 441300000, 441775000},
            "Oak Hill facility coverage")
    require(uses["N5OAK"] == {"repeater:call"}, "check evidence for an explicit N5OAK ID")
    add_stations(uses, scope, services)
    ibp = list(rows("ibp", "call location grid start_s_14100khz"))
    require(sorted(int(r["start_s_14100khz"]) for r in ibp) == list(range(0, 180, 10)), "IBP cycle")
    require(len({r["call"] for r in ibp}) == 18, "IBP calls")
    for r in ibp:
        require(re.fullmatch("[A-R]{2}[0-9]{2}[A-X]{2}", r["grid"]), r["grid"])
        uses[r["call"]].add("ibp")
    for name in ("frames", "activity-frames"):
        for r in rows(name, "pattern domain meaning cue source"):
            pattern = r["pattern"]
            encode(re.sub(r"\{[A-Z0-9]+\}", "X", pattern))
            if "{" not in pattern:
                uses[pattern].add(name + ":" + r["domain"])

    samples = Counter()
    for r in rows("practice-coverage", "file tokens alphabetic in_words source"):
        require(r["source"].endswith("/" + r["file"]), r["file"])
        require(0 <= int(r["in_words"]) <= int(r["alphabetic"]) <= int(r["tokens"]), r["file"])
        samples[r["file"][:2]] += 1
    for r in rows("practice-counts", "form uses_2024 files_2024 uses_2025 files_2025"):
        require(r["form"] in words, r["form"])
        for yr in ("24", "25"):
            hits, n = int(r["uses_20" + yr]), int(r["files_20" + yr])
            require(0 <= n <= min(hits, samples[yr]) and bool(n) == bool(hits), r["form"])
        require(int(r["files_2024"]) + int(r["files_2025"]) >= 3, "minimum support")
    checked = set()
    for r in rows("practice-audit", "file sha256 tokens alphabetic original extended lookup source"):
        filename = r["file"]
        require(filename not in checked and r["source"].endswith("/" + filename), filename)
        checked.add(filename)
        require(re.fullmatch("[0-9a-f]{64}", r["sha256"]), filename)
        totals = [int(r[k]) for k in ("original", "extended", "lookup", "alphabetic", "tokens")]
        require(totals == sorted(totals) and totals[0] >= 0, filename)
    # Use the earlier, independently checked aligned messages as a cross-check.
    plain = (ROOT.parent / "messages.txt").read_text(encoding="ascii").splitlines()
    keyed = (ROOT.parent / "morse.txt").read_text(encoding="ascii").splitlines()
    require(plain and [encode(s) for s in plain] == keyed, "earlier text/Morse alignment")

    records = [(key, encode(key), ",".join(sorted(tags))) for key, tags in uses.items()]
    records.sort(key=lambda row: (marks(row[1]), row[1], row[0]))
    require(marks(encode("NV")) == marks(encode("TEST")) == encode("-"), "mark collision")
    require(encode("SK") != encode("<SK>") == encode("<VA>"), "joined signals")
    require({marks(encode(c)) for c in ("GB3HI", "GB3IH", "GB3SS")} == {"--.-......--......"},
            "six-dot suffix ambiguity")
    require(encode("1/2") == ".---- -..-. ..---", "literal slash")
    counts = Counter(marks(code) for _, code, _ in records)
    print(f"{len(records)} forms, {sum(v > 1 for v in counts.values())} ambiguous mark strings, "
          f"{sum(v for v in counts.values() if v > 1)} forms in those groups", file=sys.stderr)
    print(f"{len(services)} documented repeater call/output pairs, {len(repeater_calls)} calls, "
          f"{dict(evidence)}", file=sys.stderr)
    return "form\tmorse\tuses\n" + "".join("\t".join(rec) + "\n" for rec in records)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--emit", action="store_true")
    parser.add_argument("--scope", choices=("curated", "fcc", "all"), default="all")
    args = parser.parse_args()
    if args.scope != "all" and not args.emit:
        parser.error("use --emit to generate a subset")
    result = build(args.scope)
    if args.emit:
        sys.stdout.buffer.write(result.encode("ascii"))
    else:
        require((ROOT / "lookup.tsv").read_text(encoding="ascii") == result, "stale lookup.tsv")
        print("All checks passed.")

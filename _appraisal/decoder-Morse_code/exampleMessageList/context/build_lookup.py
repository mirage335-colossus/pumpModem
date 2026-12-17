"""Offline index builder and data checks for the Morse context tables (CC0-1.0).

Requires Python 3.10+. No audio, network, receiver or application dependencies.
Run with --emit to write a fresh TSV to stdout. Otherwise check the saved index.
"""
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


def build():
    uses = defaultdict(set)
    signs = list(rows("signals", "form morse domain meaning cue source"))
    for r in signs:
        form = r["form"]
        if re.fullmatch(r"<[A-Z]+>", form):
            CODE[form] = "".join(CODE[c] for c in form[1:-1])
        require(encode(form) == r["morse"], "signal mismatch: " + form)
        uses[form].add("signals:" + r["domain"])

    for name in ("abbreviations", "radio-terms", "q-codes", "regional", "contest-fields"):
        for r in rows(name, "form domain meaning cue source"):
            # Kana spellings and administrative labels are not literal candidates.
            if r["domain"] not in ("ja-sign", "ja-label"):
                uses[r["form"]].add(name + ":" + r["domain"])
    words = set()
    for r in rows("words", "form topics"):
        word = r["form"]
        require(word.isalpha() and word.isascii() and word.isupper() and word not in words, word)
        words.add(word)
        uses[word].add("words")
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
            services.add((call, float(r["output_mhz"])))
            repeater_calls.add(call)
            uses[call].add("repeater:call")
            if text != "-":
                uses[text].add("repeater:" + kind)
    ibp = list(rows("ibp", "call location grid start_s_14100khz"))
    require(sorted(int(r["start_s_14100khz"]) for r in ibp) == list(range(0, 180, 10)), "IBP cycle")
    require(len({r["call"] for r in ibp}) == 18, "IBP calls")
    for r in ibp:
        require(re.fullmatch("[A-R]{2}[0-9]{2}[A-X]{2}", r["grid"]), r["grid"])
        uses[r["call"]].add("ibp")
    for r in rows("frames", "pattern domain meaning cue source"):
        pattern = r["pattern"]
        encode(re.sub(r"\{[A-Z0-9]+\}", "X", pattern))
        if "{" not in pattern:
            uses[pattern].add("frames:" + r["domain"])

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
    # Use the earlier, independently checked aligned messages as a cross-check.
    plain = (ROOT.parent / "messages.txt").read_text(encoding="ascii").splitlines()
    keyed = (ROOT.parent / "morse.txt").read_text(encoding="ascii").splitlines()
    require(plain and [encode(s) for s in plain] == keyed, "earlier text/Morse alignment")

    records = [(key, encode(key), ",".join(sorted(tags))) for key, tags in uses.items()]
    records.sort(key=lambda row: (marks(row[1]), row[1], row[0]))
    require(marks(encode("NV")) == marks(encode("TEST")) == encode("-"), "mark collision")
    require(encode("SK") != encode("<SK>") == encode("<VA>"), "joined signals")
    require(encode("1/2") == ".---- -..-. ..---", "literal slash")
    counts = Counter(marks(code) for _, code, _ in records)
    print(f"{len(records)} forms, {sum(v > 1 for v in counts.values())} ambiguous mark strings, "
          f"{sum(v for v in counts.values() if v > 1)} forms in those groups", file=sys.stderr)
    print(f"{len(services)} repeater call/output pairs, {len(repeater_calls)} calls, "
          f"{dict(evidence)}", file=sys.stderr)
    return "form\tmorse\tuses\n" + "".join("\t".join(rec) + "\n" for rec in records)


if __name__ == "__main__":
    result = build()
    if sys.argv[1:] == ["--emit"]:
        sys.stdout.buffer.write(result.encode("ascii"))
    elif len(sys.argv) == 1:
        require((ROOT / "lookup.tsv").read_text(encoding="ascii") == result, "stale lookup.tsv")
        print("All checks passed.")
    else:
        raise SystemExit("usage: python3 -B build_lookup.py [--emit]")

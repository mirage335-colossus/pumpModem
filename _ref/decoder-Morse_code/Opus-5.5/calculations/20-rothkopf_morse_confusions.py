#!/usr/bin/env python3
"""Derived analysis of Rothkopf's (1957) Morse same/different confusion data.

Purpose (research note 20, human reception and cognition):
  Quantify which structural differences between Morse signals made untrained
  listeners judge two different signals "same", as a guide to which feature
  distinctions a human-like or machine decoder finds intrinsically close.

Data source (must be downloaded separately; not redistributed here):
  Rothkopf, E. Z. (1957). A measure of stimulus similarity and errors in some
  paired-associate learning tasks. Journal of Experimental Psychology 53(2),
  94-101. doi:10.1037/h0041867
  Machine-readable copy: R package 'smacof', dataset 'morse2' (asymmetric
  original), file data/morse2.rda, e.g. from the CRAN mirror
  https://raw.githubusercontent.com/cran/smacof/master/data/morse2.rda
  The smacof documentation states the values are 1 - P("same") for row
  stimulus i and column stimulus j, from 598 subjects with no code training;
  dots 0.05 s, dashes 0.15 s, intra-character gaps 0.05 s (i.e. a 24 WPM
  PARIS-equivalent element rate if the 0.05 s dot is taken as one unit).

Caveats (important):
  * Same/different judgements by naive listeners on clean signals, not
    identification by trained operators, and not degraded or hand-sent signals.
  * P("same") for identical pairs is below 1, so the scale includes response
    bias; this script reports raw values and does not fit a choice model.
  * Feature associations are descriptive (derived), not causal.

Usage:  python3 -I 20-rothkopf_morse_confusions.py /path/to/morse2.rda
Only the Python standard library is used.
"""
import gzip
import itertools
import statistics
import struct
import sys

LABELS = list("ABCDEFGHIJKLMNOPQRSTUVWXYZ") + list("1234567890")
CODES = [".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---",
         "-.-", ".-..", "--", "-.", "---", ".--.", "--.-", ".-.", "...", "-",
         "..-", "...-", ".--", "-..-", "-.--", "--..", ".----", "..---",
         "...--", "....-", ".....", "-....", "--...", "---..", "----.", "-----"]


def load_matrix(path):
    raw = gzip.decompress(open(path, "rb").read())
    if not raw.startswith(b"RDX2\nX\n") and not raw.startswith(b"RDX3\nX\n"):
        raise SystemExit("unexpected R data header")
    # Locate the first REALSXP (type 14) vector of length 36*36.
    pat = struct.pack(">i", 1296)
    i = 0
    while True:
        i = raw.find(pat, i)
        if i < 0:
            raise SystemExit("36x36 real matrix not found")
        flags = struct.unpack(">i", raw[i - 4:i])[0]
        if flags & 0xFF == 14:
            break
        i += 1
    vals = struct.unpack(">1296d", raw[i + 4:i + 4 + 1296 * 8])
    # Check the dimnames order matches CODES (they are stored as code strings).
    for c in CODES:
        if raw.find(struct.pack(">i", len(c)) + c.encode()) < 0:
            raise SystemExit("dimname %r not found" % c)
    # R matrices are column-major: element (i, j) = vals[i + 36 * j]
    return [[vals[r + 36 * c] for c in range(36)] for r in range(36)]


def duration_units(code):
    # dot = 1, dash = 3, intra-character gap = 1 (standard Morse proportions,
    # which match Rothkopf's 0.05/0.15/0.05 s signals)
    return sum(1 if s == "." else 3 for s in code) + (len(code) - 1)


def levenshtein(a, b):
    prev = list(range(len(b) + 1))
    for i, ca in enumerate(a, 1):
        cur = [i]
        for j, cb in enumerate(b, 1):
            cur.append(min(prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (ca != cb)))
        prev = cur
    return prev[-1]


def relation(a, b):
    """Coarse structural relation between two codes."""
    if len(a) == len(b):
        diff = sum(x != y for x, y in zip(a, b))
        if a == b[::-1]:
            return "same length, mirror image" if diff else "identical"
        if a.count(".") == b.count("."):
            return "same length, same dot count, rearranged (%d pos)" % diff
        return "same length, %d dot/dash substitution(s)" % diff
    short, long_ = (a, b) if len(a) < len(b) else (b, a)
    if len(long_) - len(short) == 1:
        for k in range(len(long_)):
            if long_[:k] + long_[k + 1:] == short:
                return "one element inserted/deleted (%s)" % long_[k]
    return "length differs by %d, other" % abs(len(a) - len(b))


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    D = load_matrix(sys.argv[1])
    S = [[1.0 - D[r][c] for c in range(36)] for r in range(36)]  # P("same")

    print("Rothkopf (1957) via smacof::morse2 -- P('same') analysis (derived)")
    print("=" * 72)
    diag = [S[i][i] for i in range(36)]
    print("Identical pairs: P(same) mean %.3f, min %.2f (%s), max %.2f (%s)" % (
        statistics.mean(diag), min(diag), LABELS[diag.index(min(diag))],
        max(diag), LABELS[diag.index(max(diag))]))

    pairs = []
    for i, j in itertools.combinations(range(36), 2):
        sym = (S[i][j] + S[j][i]) / 2
        pairs.append((sym, i, j, S[i][j], S[j][i]))
    pairs.sort(reverse=True)
    offd = [p[0] for p in pairs]
    print("Different pairs (630): mean symmetrised P(same) %.3f, median %.3f" % (
        statistics.mean(offd), statistics.median(offd)))
    print()
    print("Top 30 most-confused different pairs (symmetrised P(same); i->j, j->i):")
    for sym, i, j, sij, sji in pairs[:30]:
        print("  %s %-6s vs %s %-6s  %.3f  (%.2f, %.2f)  %s" % (
            LABELS[i], CODES[i], LABELS[j], CODES[j], sym, sij, sji,
            relation(CODES[i], CODES[j])))
    print()

    # Per-signal mean confusability (Rothkopf's "average similarity" idea)
    print("Per-signal mean P(same) with the 35 other signals (most to least):")
    per = []
    for i in range(36):
        m = statistics.mean((S[i][j] + S[j][i]) / 2 for j in range(36) if j != i)
        per.append((m, LABELS[i], CODES[i]))
    per.sort(reverse=True)
    for m, l, c in per:
        print("  %s %-6s %.3f" % (l, c, m))
    print()

    # Feature associations
    def group_stats(keyfn, title):
        groups = {}
        for sym, i, j, _, _ in pairs:
            groups.setdefault(keyfn(CODES[i], CODES[j]), []).append(sym)
        print(title)
        for k in sorted(groups):
            g = groups[k]
            print("  %-48s n=%3d  mean %.3f  max %.3f" % (
                k, len(g), statistics.mean(g), max(g)))
        print()

    group_stats(lambda a, b: "element-count difference %d" % abs(len(a) - len(b)),
                "By difference in number of elements:")
    group_stats(lambda a, b: "duration difference %2d units" %
                abs(duration_units(a) - duration_units(b)),
                "By difference in total duration (dot=1, dash=3, gap=1 units):")
    group_stats(lambda a, b: "edit distance %d" % levenshtein(a, b),
                "By Levenshtein distance between dot/dash strings:")
    group_stats(lambda a, b: relation(a, b) if levenshtein(a, b) <= 1 or
                len(a) == len(b) else "other",
                "By structural relation (same length or edit distance 1):")

    # Order (asymmetry) effect
    asym = [abs(sij - sji) for _, _, _, sij, sji in pairs]
    print("Order asymmetry |P(same|i,j) - P(same|j,i)|: mean %.3f, max %.3f" % (
        statistics.mean(asym), max(asym)))
    big = sorted(pairs, key=lambda p: -abs(p[3] - p[4]))[:8]
    for sym, i, j, sij, sji in big:
        print("  %s %-6s then %s %-6s: %.2f ; reverse order: %.2f" % (
            LABELS[i], CODES[i], LABELS[j], CODES[j], sij, sji))

    # Simple correlation of P(same) with |duration difference| and edit distance
    def pearson(x, y):
        mx, my = statistics.mean(x), statistics.mean(y)
        sxy = sum((a - mx) * (b - my) for a, b in zip(x, y))
        sxx = sum((a - mx) ** 2 for a in x)
        syy = sum((b - my) ** 2 for b in y)
        return sxy / (sxx * syy) ** 0.5
    y = [p[0] for p in pairs]
    xd = [abs(duration_units(CODES[p[1]]) - duration_units(CODES[p[2]])) for p in pairs]
    xe = [levenshtein(CODES[p[1]], CODES[p[2]]) for p in pairs]
    xl = [abs(len(CODES[p[1]]) - len(CODES[p[2]])) for p in pairs]
    print()
    print("Pearson r (630 pairs) of symmetrised P(same) with:")
    print("  |duration difference|        r = %+.3f" % pearson(xd, y))
    print("  |element-count difference|   r = %+.3f" % pearson(xl, y))
    print("  Levenshtein distance         r = %+.3f" % pearson(xe, y))


if __name__ == "__main__":
    main()

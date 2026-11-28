"""Render the fixed-schedule interleaving example as an SVG."""

import csv
import sys
from collections import Counter, defaultdict
from html import escape
from pathlib import Path

HOPS = 32
SYMBOLS = 32
ERASED_HOPS = range(8, 24)
WORDS = 1 << 10


def main():
    if sys.stdin.readline().strip() != f"# distinct_words={WORDS}":
        raise ValueError("Expected a trace with all 1,024 words distinguishable")
    trace = csv.DictReader(sys.stdin)
    fields = ("slot", "hop", "symbol", "erased")
    if trace.fieldnames != list(fields):
        raise ValueError("Unexpected interleaving trace columns")
    symbol_hops = defaultdict(list)
    for index, record in enumerate(trace):
        slot, hop, symbol, erased = (int(record[field]) for field in fields)
        if (slot != index or hop != slot // 2 or not 0 <= hop < HOPS
                or not 0 <= symbol < SYMBOLS or erased != int(hop in ERASED_HOPS)):
            raise ValueError("Unexpected assignment or erasure in the trace")
        symbol_hops[symbol].append(hop)
    if Counter(map(len, symbol_hops.values())) != {2: SYMBOLS}:
        raise ValueError("Expected two copies of each coded symbol")

    summary = Counter(sum(hop not in ERASED_HOPS for hop in copies)
                      for copies in symbol_hops.values())
    separations = [last - first for first, last in symbol_hops.values()]
    left, top, dx, dy = 120, 164, 26, 14
    right, bottom = left + dx * HOPS, top + dy * SYMBOLS
    ink, keep, lost = "#162c3c", "#08758a", "#984824"
    svg = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="1000" height="741" '
        'viewBox="0 0 1000 741" role="img" aria-labelledby="title description">',
        '<title id="title">Interleaving across 32 hop groups</title>',
        '<desc id="description">Each row is a coded symbol and each column groups two '
        'successive tone slots. The two copies in each row are joined. Hops 8 through '
        '23 are erased. The surviving noiseless positions still distinguish all '
        '1,024 ten-bit words.</desc>',
        '<rect width="1000" height="741" fill="#ffffff"/>',
        '<g font-family="DejaVu Sans, sans-serif">',
    ]

    def label(x, y, value, size=17, fill=ink, bold=False, anchor="start"):
        svg.append(
            f'<text x="{x}" y="{y}" fill="{fill}" font-size="{size}" '
            f'font-weight="{700 if bold else 400}" text-anchor="{anchor}">{escape(value)}</text>'
        )

    def line(x1, y1, x2, y2, stroke, width=1):
        svg.append(
            f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{stroke}" '
            f'stroke-width="{width}" stroke-linecap="round"/>'
        )

    def rect(x, y, width, height, fill):
        svg.append(f'<rect x="{x}" y="{y}" width="{width}" height="{height}" fill="{fill}"/>')

    def mark(x, y, erased):
        if erased:
            line(x - 3.5, y - 3.5, x + 3.5, y + 3.5, lost, 2.2)
            line(x - 3.5, y + 3.5, x + 3.5, y - 3.5, lost, 2.2)
        else:
            svg.append(f'<circle cx="{x}" cy="{y}" r="4.7" fill="{keep}"/>')

    label(34, 38, "Interleaving across 32 hop groups", 28, bold=True)
    label(34, 66, "10-bit fixture · 16 positions · 32 coded symbols · two copies each")
    label(left, 105, "Hop index → time", 18, bold=True)
    label(right, 105, f"Copy separation {min(separations)}–{max(separations)} hops",
          17, anchor="end")
    label(left, 135, "Coded symbol", 16, anchor="end")
    label(left + 16 * dx, 135, "16 consecutive hops erased", 17, lost, bold=True, anchor="middle")
    rect(left, top, dx * HOPS, dy * SYMBOLS, "#f0f5f7")
    rect(left + ERASED_HOPS.start * dx, top, dx * len(ERASED_HOPS), dy * SYMBOLS, "#fae9dd")

    for hop in range(HOPS + 1):
        boundary = left + hop * dx
        rect(boundary, top, 1, bottom - top, "#c4d1d8" if hop % 4 == 0 else "#dbe2e4")
        if hop < HOPS:
            label(boundary + dx / 2, top - 8, str(hop), 13, anchor="middle")

    for symbol in range(SYMBOLS):
        y = top + symbol * dy + dy / 2
        rect(left, y + dy / 2, right - left, 1, "#d3dce0")
        label(left - 12, y + 4, str(symbol), 13, anchor="end")
        hops = symbol_hops[symbol]
        xs = [left + (hop + 0.5) * dx for hop in hops]
        if hops[0] == hops[1]:
            # Separate the two copies within this hop's column.
            xs[0] -= 6
            xs[1] += 6
        rect(xs[0], y - 0.75, xs[1] - xs[0], 1.5, "#7f909b")
        for x, hop in zip(xs, hops):
            mark(x, y, hop in ERASED_HOPS)

    mark(left, bottom + 28, False)
    label(left + 13, bottom + 34, "retained copy")
    mark(left + 166, bottom + 28, True)
    label(left + 179, bottom + 34, "erased copy")
    label(left + 326, bottom + 34, "Two scheduled tones per hop")
    label(34, 687, f"Copies retained per coded symbol   0 → {summary[0]} symbols"
                   f"     1 → {summary[1]}     2 → {summary[2]}", 18, bold=True)
    label(34, 718, "Known erasures and noiseless retained labels · 1,024 of 1,024 words distinguishable", 17)
    svg.extend(("</g>", "</svg>"))
    Path(sys.argv[1]).write_text("\n".join(svg) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Derived ratios from Hagger (1979), Table 5.3 "Boundary Linking: Comparison of Boundary Means".

Source (thesis, MPhil, University of Surrey, CC BY-NC-SA 4.0):
  Hagger, C. E. (1979). Some algorithms for the decoding of morse code.
  https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346
  Table 5.3 is on thesis page 72 (PDF page 80). Values below were transcribed by eye from the
  page image (the OCR text layer confuses 3/5), so treat single digits as possibly mis-read.

What the values are (as stated by the thesis):
  - Class means estimated by the FRACES initialisation on HF off-air "TAMUS" intercepts that had
    passed through a receiver, digital filter, envelope ("modulus") detector and adaptive
    threshold, counted in 2 ms units.  The table header does not state whether the numbers are
    2 ms counts or milliseconds, so only dimensionless ratios are computed here.
  - The channel/detector (noise, fading, threshold bias) is included in every value; the
    "automatic" tapes show how large that bias alone can be.
  - Group membership follows the table's three blocks, which match the manual / bug / automatic
    lists of Table 6.1.  Tape labels 403/405 appear swapped between Tables 5.3 and 6.1 in the
    source; the block (key type) assignment is used, not the label.

Columns: mu_e (element space), mu_c (character space), mu_do (dot), mu_da (dash).
Label: DERIVED (ratios of published class means); no new measurement.
"""

TABLE = {
    "manual": [  # tape, mu_e, mu_c, mu_do, mu_da
        ("403", 44, 185, 40, 160),
        ("406", 55, 165, 40, 135),
        ("409", 55, 165, 80, 140),
        ("415", 105, 300, 30, 140),
        ("416", 114, 270, 95, 165),
        ("410", 50, 150, 50, 185),
        ("411", 44, 95, 70, 175),
        ("413", 69, 210, 50, 165),
    ],
    "bug": [
        ("414", 39, 125, 45, 125),
        ("421", 29, 150, 45, 115),
        ("422", 30, 200, 30, 95),
        ("404", 29, 130, 25, 80),
        ("420", 75, 215, 55, 180),
        ("15", 25, 144, 30, 89),
        ("419", 40, 260, 40, 95),
    ],
    "automatic": [
        ("405", 29, 250, 25, 80),
        ("407", 15, 54, 19, 54),
        ("408", 54, 370, 70, 199),
        ("418", 69, 184, 75, 195),
        ("412", 65, 184, 70, 160),
        ("402", 44, 135, 99, 240),
        ("4", 50, 245, 45, 160),
        ("16", 60, 119, 24, 69),
    ],
}


def median(v):
    s = sorted(v)
    n = len(s)
    return s[n // 2] if n % 2 else 0.5 * (s[n // 2 - 1] + s[n // 2])


def main():
    print("Hagger (1979) Table 5.3 -- derived dimensionless ratios (ideal ITU values in brackets)")
    print("dash/dot [3]  charsp/elemsp [3]  dot/elemsp [1]  dash/charsp [1]  weight=dot/(dot+elemsp) [0.5]")
    for group, rows in TABLE.items():
        print(f"\n== {group} (n={len(rows)} tapes)")
        cols = {"dash/dot": [], "c/e": [], "dot/e": [], "dash/c": [], "weight": []}
        for tape, me, mc, mdo, mda in rows:
            r = {
                "dash/dot": mda / mdo,
                "c/e": mc / me,
                "dot/e": mdo / me,
                "dash/c": mda / mc,
                "weight": mdo / (mdo + me),
            }
            for k, v in r.items():
                cols[k].append(v)
            print(f"  tape {tape:>4}: dash/dot={r['dash/dot']:.2f}  c/e={r['c/e']:.2f}  "
                  f"dot/e={r['dot/e']:.2f}  dash/c={r['dash/c']:.2f}  weight={r['weight']:.2f}")
        for k, v in cols.items():
            print(f"  {k:>8}: min={min(v):.2f} median={median(v):.2f} max={max(v):.2f}")


if __name__ == "__main__":
    main()

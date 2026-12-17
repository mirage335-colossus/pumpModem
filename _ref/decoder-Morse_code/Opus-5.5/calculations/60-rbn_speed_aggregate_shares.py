#!/usr/bin/env python3
"""60-rbn_speed_aggregate_shares.py -- derived shares from the published
aggregate RBN CW speed histogram (Mir 2026, Zenodo doi:10.5281/zenodo.24540914,
file speed_histogram_all_spots.csv, CC BY 4.0; 16,703,487 CW spots from five
sampled weeks, Dec 2025 - Nov 2026).

Purpose: show how little slow (typical hand-key / learner) CW appears in
skimmer-decoded spots, for the data inventory in
research_notes/60-data-sources-and-datasets.md.  The skimmer WPM is a machine
estimate and decoding favours clean machine keying, so these shares describe
what the RBN archive contains, not the population of CW senders.

Stdlib only:  python3 -I 60-rbn_speed_aggregate_shares.py speed_histogram_all_spots.csv
"""
import csv
import sys


def main(path):
    hist = {}
    with open(path, newline="") as f:
        for row in csv.DictReader(f):
            hist[int(row["speed_wpm"])] = int(row["spots"])
    total = sum(hist.values())
    print("total spots:", total)
    for thr in (13, 15, 18, 20, 25, 30, 35, 40):
        below = sum(v for k, v in hist.items() if k < thr)
        print("share of spots below %2d WPM: %5.2f%%" % (thr, 100.0 * below / total))
    # Parity check of integer WPM bins: odd/even imbalance hints at estimator quantisation.
    even = sum(v for k, v in hist.items() if k % 2 == 0)
    print("share of spots at even WPM values: %.2f%%" % (100.0 * even / total))
    # Local peaks (bins exceeding both neighbours by >10%) -- candidate keyer presets or estimator artefacts.
    peaks = [k for k in sorted(hist) if k - 1 in hist and k + 1 in hist
             and hist[k] > 1.1 * hist[k - 1] and hist[k] > 1.1 * hist[k + 1]]
    print("local peak WPM bins (>10% above both neighbours):", peaks)


if __name__ == "__main__":
    main(sys.argv[1])

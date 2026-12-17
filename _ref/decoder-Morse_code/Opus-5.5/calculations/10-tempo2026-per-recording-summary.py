#!/usr/bin/env python3
"""Re-analysis of the per-recording table of Hindman & Cantley (2026), Experiment 4.

Source:
  Hindman, L. S., & Cantley, K. D. (2026). TEMPO: a stochastic benchmarking protocol for
  evaluating temporal robustness in spiking neural networks. Neuromorphic Computing and
  Engineering 6(3), 034002. https://doi.org/10.1088/2634-4386/ae84f7 (CC BY 4.0)
  Data: https://github.com/tessercode/tempo  analysis/exp4_per_recording.csv (MIT licence),
  fetched 2026-12-17; also archived as https://doi.org/10.5281/zenodo.20648716 (not fetched).

Rows below are transcribed from that CSV in the original order.  Recording names (which carry
amateur call signs) are replaced by anonymous IDs; a key-style note is kept only where the
original file name or the paper's group label states it.

Meaning of the columns (from the paper, section 4.5):
  wpm      per-recording speed (PARIS) from the estimated unit Tu
  tu_ms    estimated unit (dot) duration, ms
  words    word-level measurements contributing to r
  s_elem   per-recording mark jitter, SD of within-word residuals in units of Tu
           ("pooled within-word residuals method")
  s_gap    same for gaps
  r_mean   mean over words of r = (mean dash duration)/(mean dot duration) within the word
  r_sd     SD over words of r within the recording
  w_mean   mean of omega = WPM_reference / WPM_word (per-message mean reference)
  w_sd     SD of omega within the recording
All are measured off-air from HF amateur recordings after band-pass filtering, RMS
normalisation and an automatic mark/space extractor, so channel noise, fading, receiver AGC and
extractor errors are inside every number.  The paper does not publish the mark/space
extraction threshold rules in the table; outliers (e.g. r_sd > 2) may be extraction artefacts
as well as sending.

This script computes DERIVED statistics (word-weighted variance decomposition, rank
correlations) and one THEORETICAL check (how much word-to-word r scatter Gaussian element
jitter alone would create).  Assumptions are stated where used.
"""
import math

# group, id, key_note, wpm, tu_ms, words, s_elem, s_gap, r_mean, r_sd, w_mean, w_sd
ROWS = [
    ("exp4", "Q01", "QRS net, key unstated", 16.1, 74.6, 274, 0.287, 0.288, 4.59, 2.501, 1.435, 1.325),
    ("exp4", "Q02", "QRS net, key unstated", 15.8, 75.9, 490, 0.252, 0.250, 4.01, 2.310, 1.173, 0.813),
    ("exp4", "Q03", "QRS net, key unstated", 16.4, 73.3, 537, 0.172, 0.215, 3.72, 1.852, 1.138, 0.758),
    ("exp4", "Q04", "QRS net, key unstated", 15.1, 79.3, 424, 0.211, 0.183, 4.43, 2.874, 1.156, 0.912),
    ("exp4", "Q05", "QRS net, key unstated", 19.4, 61.9, 195, 0.145, 0.153, 3.48, 0.681, 1.009, 0.119),
    ("exp4", "Q06", "QRS net, key unstated", 19.4, 61.8, 204, 0.205, 0.232, 3.20, 0.519, 1.050, 0.238),
    ("qrqcw", "C01", "CFO net, key unstated", 33.7, 35.6, 1816, 0.125, 0.156, 3.17, 0.496, 1.047, 0.250),
    ("qrqcw", "C02", "CFO net, key unstated", 34.0, 35.3, 1940, 0.299, 0.275, 3.44, 1.309, 1.137, 0.517),
    ("qrqcw", "C03", "CFO net, key unstated", 36.5, 32.9, 2139, 0.125, 0.171, 3.17, 0.572, 1.031, 0.250),
    ("qrqcw", "C04", "CFO net, key unstated", 35.9, 33.4, 1669, 0.188, 0.184, 3.28, 1.082, 1.097, 0.441),
    ("qrqcw", "C05", "CFO net, key unstated", 28.2, 42.5, 1436, 0.301, 0.379, 3.25, 1.225, 1.125, 0.575),
    ("qrqcw", "C06", "CFO net, key unstated", 31.6, 38.0, 1401, 0.242, 0.334, 3.29, 1.241, 1.114, 0.464),
    ("qrqcw", "C07", "CFO net, key unstated", 35.4, 33.9, 1915, 0.206, 0.177, 3.36, 0.764, 1.104, 0.429),
    ("qrqcw", "C08", "CFO net, key unstated", 36.3, 33.1, 3069, 0.290, 0.260, 3.45, 1.247, 1.136, 0.496),
    ("group_a", "A01", "QRQ paddle/keyer group", 30.3, 39.6, 248, 0.038, 0.107, 2.99, 0.162, 1.026, 0.159),
    ("group_a", "A02", "paddle", 39.0, 30.8, 1672, 0.118, 0.129, 2.99, 0.531, 1.093, 0.464),
    ("group_a", "A03", "paddle", 29.5, 40.7, 240, 0.075, 0.095, 3.11, 0.279, 1.062, 0.331),
    ("group_a", "A04", "paddle", 26.1, 45.9, 160, 0.072, 0.245, 2.82, 0.347, 1.024, 0.139),
    ("group_a", "A05", "paddle", 55.9, 21.4, 3744, 0.061, 0.126, 3.53, 0.890, 1.018, 0.160),
    ("group_a", "A06", "paddle + keyer", 25.7, 46.8, 1844, 0.066, 0.312, 2.84, 0.214, 1.004, 0.050),
    ("group_a", "A07", "QRQ paddle/keyer group", 38.5, 31.1, 2387, 0.092, 0.079, 2.96, 0.406, 1.023, 0.202),
    ("group_a", "A08", "paddle", 38.1, 31.5, 1192, 0.048, 0.054, 2.98, 0.234, 1.014, 0.155),
    ("group_b", "B01", "bug and paddle", 41.2, 29.1, 2959, 0.318, 0.349, 3.66, 1.169, 1.028, 0.210),
    ("group_b", "B02", "medium speed, key unstated", 37.5, 32.0, 1866, 0.193, 0.162, 3.42, 1.074, 1.127, 0.509),
    ("group_b", "B03", "paddle", 35.2, 34.1, 476, 0.112, 0.120, 3.03, 0.391, 1.038, 0.199),
    ("group_c", "M01", "mixed speed, key unstated", 27.7, 43.3, 194, 0.380, 0.416, 3.85, 0.786, 1.053, 0.318),
    ("group_c", "M02", "QRQ test, key unstated", 57.5, 20.9, 2321, 0.250, 0.242, 4.10, 1.543, 1.087, 0.382),
    ("group_d", "D01", "bug", 26.6, 45.1, 660, 0.171, 0.259, 3.61, 1.147, 1.031, 0.222),
    ("group_d", "D02", "bug (two operators)", 29.4, 40.8, 460, 0.050, 0.231, 4.83, 0.698, 1.001, 0.029),
    ("group_e", "E01", "slow, key unstated", 12.2, 98.3, 132, 0.139, 0.122, 3.03, 2.270, 1.044, 0.315),
    ("group_e", "E02", "slow, key unstated", 14.8, 81.2, 464, 0.134, 0.149, 3.20, 0.217, 1.001, 0.033),
    ("group_e", "E03", "slow, key unstated", 15.1, 79.7, 396, 0.080, 0.140, 2.97, 0.086, 1.011, 0.084),
    ("group_e2", "F01", "cootie (sideswiper)", 13.6, 88.2, 210, 0.477, 0.620, 4.04, 1.821, 1.523, 1.318),
    ("group_e2", "F02", "vertical straight key", 12.5, 95.8, 462, 0.200, 0.177, 3.43, 0.681, 1.031, 0.227),
    ("group_e2", "F03", "slow, key unstated", 15.6, 76.9, 115, 0.402, 0.318, 3.15, 0.615, 1.295, 1.398),
    ("group_e2", "F04", "slow diverse, key unstated", 25.5, 47.1, 378, 0.433, 0.422, 5.11, 3.160, 1.186, 0.733),
    ("group_e2", "F05", "slow, key unstated", 16.4, 73.0, 219, 0.310, 0.329, 6.10, 4.451, 1.191, 0.728),
    ("group_e2", "F06", "slow, key unstated", 17.3, 69.2, 319, 0.346, 0.269, 4.21, 2.917, 1.439, 1.611),
    ("group_e2", "F07", "slow, key unstated", 10.6, 113.0, 82, 0.189, 0.223, 3.34, 0.369, 1.014, 0.107),
    ("group_e3", "S01", "sideswiper group", 13.4, 89.3, 33, 0.302, 0.478, 3.97, 1.705, 1.057, 0.400),
    ("group_e3", "S02", "sideswiper group", 17.5, 68.7, 954, 0.308, 0.261, 4.66, 4.582, 1.400, 1.337),
    ("group_e3", "S03", "sideswiper group", 19.3, 62.2, 579, 0.429, 0.442, 6.63, 5.256, 1.291, 0.992),
    ("group_e3", "S04", "sideswiper", 15.5, 77.3, 122, 0.189, 0.512, 2.78, 0.388, 1.042, 0.197),
    ("group_e3", "S05", "sideswiper group", 17.9, 67.1, 311, 0.260, 0.319, 3.55, 0.830, 1.038, 0.286),
]
KEYS = ("group", "id", "note", "wpm", "tu_ms", "words", "s_elem", "s_gap", "r_mean", "r_sd", "w_mean", "w_sd")
D = [dict(zip(KEYS, r)) for r in ROWS]


def ranks(v):
    order = sorted(range(len(v)), key=lambda i: v[i])
    rk = [0.0] * len(v)
    i = 0
    while i < len(order):
        j = i
        while j + 1 < len(order) and v[order[j + 1]] == v[order[i]]:
            j += 1
        for k in range(i, j + 1):
            rk[order[k]] = (i + j) / 2.0 + 1.0
        i = j + 1
    return rk


def pearson(x, y):
    n = len(x)
    mx, my = sum(x) / n, sum(y) / n
    sxy = sum((a - mx) * (b - my) for a, b in zip(x, y))
    sxx = sum((a - mx) ** 2 for a in x)
    syy = sum((b - my) ** 2 for b in y)
    return sxy / math.sqrt(sxx * syy)


def spearman(x, y):
    return pearson(ranks(x), ranks(y))


def decompose(rows, mean_key, sd_key):
    """Word-weighted within/between decomposition of a per-word quantity."""
    n = sum(r["words"] for r in rows)
    grand = sum(r["words"] * r[mean_key] for r in rows) / n
    within = sum(r["words"] * r[sd_key] ** 2 for r in rows) / n
    between = sum(r["words"] * (r[mean_key] - grand) ** 2 for r in rows) / n
    return n, grand, within, between


def phi(z):
    return 0.5 * math.erfc(-z / math.sqrt(2.0))


def main():
    main_rows = [r for r in D if r["group"] != "qrqcw"]
    qrq_rows = [r for r in D if r["group"] == "qrqcw"]
    print("TEMPO Exp. 4 per-recording table: derived summaries\n")

    for label, rows in (("main (36 rec.)", main_rows), ("QRQcw CFO net (8 rec.)", qrq_rows), ("all 44", D)):
        n, g, w, b = decompose(rows, "r_mean", "r_sd")
        print(f"[DERIVED] dash/dot r, {label}: words={n}, word-weighted mean={g:.2f}, "
              f"within-recording SD={math.sqrt(w):.2f}, between-recording SD of means={math.sqrt(b):.2f}, "
              f"total SD={math.sqrt(w + b):.2f}, within share of variance={w / (w + b):.0%}")
        n, g, w, b = decompose(rows, "w_mean", "w_sd")
        print(f"[DERIVED] word speed factor omega, {label}: mean={g:.3f}, within SD={math.sqrt(w):.3f}, "
              f"between SD={math.sqrt(b):.3f}, within share={w / (w + b):.0%}")
    print("  (paper reports pooled main-group r: mean 3.61, median 3.03, SD 1.82; omega SD 0.53)\n")

    print("[DERIVED] per-group ranges")
    groups = []
    for r in D:
        if r["group"] not in groups:
            groups.append(r["group"])
    for gname in groups:
        rows = [r for r in D if r["group"] == gname]
        def rng(k):
            v = [r[k] for r in rows]
            return f"{min(v):.2f}-{max(v):.2f}"
        cv = [r["r_sd"] / r["r_mean"] for r in rows]
        print(f"  {gname:9s} n={len(rows):2d} wpm {rng('wpm'):>11s} | r_mean {rng('r_mean'):>9s} | "
              f"r_sd {rng('r_sd'):>9s} | CV(r) {min(cv):.2f}-{max(cv):.2f} | s_elem {rng('s_elem'):>9s} Tu | "
              f"s_gap {rng('s_gap'):>9s} Tu | w_sd {rng('w_sd'):>9s}")

    print("\n[DERIVED] Spearman rank correlations across the 44 recordings")
    for a, b in (("wpm", "r_sd"), ("wpm", "s_elem"), ("wpm", "s_gap"), ("wpm", "w_sd"),
                 ("wpm", "r_mean"), ("s_elem", "r_sd"),
                 ("s_elem", "s_gap"), ("r_mean", "r_sd"), ("w_sd", "r_sd")):
        x = [r[a] for r in D]
        y = [r[b] for r in D]
        print(f"  rho({a}, {b}) = {spearman(x, y):+.2f}")

    print("\n[DERIVED] keyer floor: group A (paddle/keyer, element lengths machine-timed)")
    a = [r for r in D if r["group"] == "group_a"]
    print(f"  s_elem {min(r['s_elem'] for r in a):.3f}-{max(r['s_elem'] for r in a):.3f} Tu, "
          f"r_sd {min(r['r_sd'] for r in a):.2f}-{max(r['r_sd'] for r in a):.2f}: this is the "
          "measurement+channel+keyer-setting floor of the method, not human motor noise.")

    print("\n[THEORETICAL] word-to-word r scatter expected from Gaussian element jitter alone")
    print("  Assumptions: dot ~ N(1, s^2), dash ~ N(3, s^2) in Tu, independent; a word contributes")
    print("  n_dot dots and n_dash dashes; r = mean(dash)/mean(dot); delta-method SD,")
    print("  SD(r) ~= r*sqrt((s^2/n_dash)/9 + s^2/n_dot) with r=3.")
    for s in (0.05, 0.1, 0.2, 0.3, 0.43, 0.48):
        out = []
        for nd, nD in ((1, 1), (2, 2), (4, 3)):
            sd = 3.0 * math.sqrt((s * s / nD) / 9.0 + s * s / nd)
            out.append(f"n_dot={nd},n_dash={nD}: {sd:.2f}")
        print(f"  s={s:.2f} Tu -> " + "; ".join(out))

    print("\n[THEORETICAL] dot/dash misclassification with a fixed 2 Tu threshold, Gaussian jitter")
    print("  P(dot>2)=Q(1/s), P(dash<2)=Q((r-2)/s); no speed drift, no ratio drift.")
    for s in (0.05, 0.1, 0.2, 0.3, 0.39, 0.43, 0.45, 0.48, 0.575):
        for rr in (3.0, 2.5):
            pdot = 1.0 - phi(1.0 / s)
            pdash = phi((2.0 - rr) / s)
            print(f"  s={s:.3f} Tu, r={rr}: P(dot read as dash)={pdot:.2e}, P(dash read as dot)={pdash:.2e}")

    print("\n[THEORETICAL] Bell (1977) Laplacian duration model: a=3.61 per dot unit")
    a_lap = 3.61
    print(f"  Laplace scale b=1/a={1 / a_lap:.3f} Tu, SD=sqrt(2)*b={math.sqrt(2) / a_lap:.3f} Tu;"
          f" tail beyond 1 Tu = 0.5*exp(-a) = {0.5 * math.exp(-a_lap):.4f} (Bell chose 1.35% from TSC).")
    z = 2.2121  # Q(z)=0.0135
    print(f"  Equal-variance Gaussian with the same 1.35% midpoint error needs SD = 1/z = {1 / z:.3f} Tu.")

    print("\n[THEORETICAL] TEMPO's fitted LogNormal for per-word r (mu=1.2269, sigma=0.2916)")
    mu, sg = 1.2269, 0.2916
    for q, z in (("p5", -1.6449), ("p25", -0.6745), ("median", 0.0), ("p75", 0.6745), ("p95", 1.6449)):
        print(f"  {q:>6}: r={math.exp(mu + sg * z):.2f}")
    for thr in (2.0, 2.5, 4.0, 5.0, 6.0):
        p_below = phi((math.log(thr) - mu) / sg)
        print(f"  P(r<{thr})={p_below:.3f}  P(r>{thr})={1 - p_below:.3f}")


if __name__ == "__main__":
    main()

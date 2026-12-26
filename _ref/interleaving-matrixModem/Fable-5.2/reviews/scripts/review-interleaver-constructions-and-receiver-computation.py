#!/usr/bin/env python3
"""Arithmetic for review-interleaver-constructions-and-receiver-computation.md.

Theoretical / combinatorial calculations only.  Nothing here runs or models
the modem.  Every number printed is [derived] from the stated inputs.

Run:  python3 -I review-interleaver-constructions-and-receiver-computation.py \
          > review-interleaver-constructions-and-receiver-computation.out.txt

Standard library only.  Deterministic (fixed seeds).

Sections
  A  Golden-ratio (Kronecker) placement: gaps for every prefix length.
  B  Bit-reversal (van der Corput) placement: prefixes and arbitrary windows.
  C  Interval discrepancy of one word's positions for several placements.
  D  Convolutional interleavers (Ramsey / Forney): separation, memory,
     delay, flush; comparison with a block interleaver.
  E  Whole-message layouts under a contiguous outage and under periodic
     gating: worst-word surviving fraction.
  F  Uniformly random layout: hypergeometric worst-word shortfall.
  G  Contiguous-outage sweep over every message length 2..130.
  H  Layout-hypothesis counts and history memory for a blind receiver.
  I  Operation counts: word scoring, Walsh-Hadamard route, outer erasure
     decoding.
  J  Generic threshold cost of many hypotheses; sqrt(2N) spread limit;
     margin against lost fraction; DVB-SH erasure table against energy.
"""

import math
import random
from bisect import bisect_left

G = (math.sqrt(5.0) - 1.0) / 2.0          # golden section, 0.6180339887...


def hdr(title):
    print()
    print("=" * 78)
    print(title)
    print("=" * 78)


# --------------------------------------------------------------------------
# A. Golden-ratio placement
# --------------------------------------------------------------------------
def circle_gaps(points):
    s = sorted(points)
    gaps = [s[i + 1] - s[i] for i in range(len(s) - 1)]
    gaps.append(1.0 - s[-1] + s[0])
    return gaps


def distinct(values, tol=1e-9):
    out = []
    for v in sorted(values):
        if not out or v - out[-1] > tol:
            out.append(v)
    return out


def section_a():
    hdr("A. Golden-ratio placement x_k = frac(k*g), g=(sqrt5-1)/2: gaps on the "
        "unit circle\n   for EVERY prefix length n (the first n points).  "
        "Ideal equal spacing = 1/n.")
    worst_min = (9.0, 0)
    worst_max = (0.0, 0)
    worst_ratio = (0.0, 0)
    max_distinct = 0
    rows = {}
    pts = []
    NMAX = 4096
    for n in range(1, NMAX + 1):
        pts.append((n - 1) * G % 1.0)
        if n < 2:
            continue
        gaps = circle_gaps(pts)
        d = distinct(gaps)
        max_distinct = max(max_distinct, len(d))
        mn, mx = min(gaps) * n, max(gaps) * n
        if mn < worst_min[0]:
            worst_min = (mn, n)
        if mx > worst_max[0]:
            worst_max = (mx, n)
        if mx / mn > worst_ratio[0]:
            worst_ratio = (mx / mn, n)
        if n in (2, 3, 4, 5, 8, 13, 16, 21, 32, 34, 40, 55, 64, 89, 128,
                 144, 233, 256, 512, 1024, 1280, 4096):
            rows[n] = (len(d), mn, mx, mx / mn)
    print("   n  distinct-gap-lengths  min_gap*n  max_gap*n  max/min")
    for n in sorted(rows):
        k, mn, mx, r = rows[n]
        print(f"{n:5d}  {k:8d}            {mn:8.4f}  {mx:8.4f}  {r:7.4f}")
    print(f"over all n in 2..{NMAX}:")
    print(f"  largest number of distinct gap lengths = {max_distinct} "
          "(three-distance theorem predicts <= 3)")
    print(f"  smallest min_gap*n = {worst_min[0]:.4f} at n={worst_min[1]}")
    print(f"  largest  max_gap*n = {worst_max[0]:.4f} at n={worst_max[1]}")
    print(f"  largest  max/min   = {worst_ratio[0]:.4f} at n={worst_ratio[1]}"
          f"   (1/g^2 = {1 / G**2:.4f})")
    phi = 1.0 / G
    print("  reference constants: 1/sqrt5 =", f"{1 / math.sqrt(5):.4f}",
          "; phi/sqrt5 =", f"{phi / math.sqrt(5):.4f}",
          "; phi^2/sqrt5 =", f"{phi**2 / math.sqrt(5):.4f}",
          "; phi^3/sqrt5 =", f"{phi**3 / math.sqrt(5):.4f}")
    # shift invariance: any n consecutive indices give the same gap multiset
    n = 128
    ref = sorted(circle_gaps([(k * G) % 1.0 for k in range(n)]))
    same = True
    for a in (1, 7, 1000, 123456):
        g2 = sorted(circle_gaps([((a + k) * G) % 1.0 for k in range(n)]))
        same = same and all(abs(x - y) < 1e-7 for x, y in zip(ref, g2))
    print(f"  shift invariance (n=128, starts 1, 7, 1000, 123456 give the same "
          f"gap multiset to 1e-7): {same}")
    # the same placement on a line segment of N integer slots (rounded)
    print("  integer version: copies of one symbol at slot floor(N*frac(k*g)),"
          " N=4096 slots,")
    print("  minimum circular separation in slots / (N/L) for L copies:")
    N = 4096
    line = []
    for L in (2, 3, 4, 5, 8, 16, 32, 40):
        s = sorted(int(N * ((k * G) % 1.0)) for k in range(L))
        gaps = [s[i + 1] - s[i] for i in range(L - 1)] + [N - s[-1] + s[0]]
        line.append(f"L={L}: {min(gaps) / (N / L):.3f}")
    print("   " + "; ".join(line))


# --------------------------------------------------------------------------
# B. Bit reversal / van der Corput
# --------------------------------------------------------------------------
def bitrev(x, m):
    y = 0
    for _ in range(m):
        y = (y << 1) | (x & 1)
        x >>= 1
    return y


def section_b():
    hdr("B. Bit-reversal (van der Corput, base 2) placement x_k = "
        "bitrev_12(k)/4096:\n   prefixes [0,n) and arbitrary index windows "
        "[a,a+n).")
    m = 12
    M = 1 << m
    v = [bitrev(k, m) / M for k in range(M)]
    worst_min = (9.0, 0)
    worst_max = (0.0, 0)
    rows = {}
    for n in range(2, M + 1):
        gaps = circle_gaps(v[:n])
        mn, mx = min(gaps) * n, max(gaps) * n
        if mn < worst_min[0]:
            worst_min = (mn, n)
        if mx > worst_max[0]:
            worst_max = (mx, n)
        if n in (2, 3, 5, 8, 12, 32, 33, 40, 100, 128, 129, 1280):
            rows[n] = (mn, mx)
    print("prefix [0,n):   n  min_gap*n  max_gap*n")
    for n in sorted(rows):
        print(f"            {n:5d}  {rows[n][0]:8.4f}  {rows[n][1]:8.4f}")
    print(f"  over all prefixes 2..{M}: smallest min_gap*n = "
          f"{worst_min[0]:.4f} (n={worst_min[1]}), largest max_gap*n = "
          f"{worst_max[0]:.4f} (n={worst_max[1]})")
    print("arbitrary window [a,a+n), worst over all starts a (indices mod "
          "4096):")
    print("      n   worst min_gap*n   worst max_gap*n   (golden-ratio value "
          "is the same for every a)")
    for n in (5, 12, 32, 40, 100, 128):
        wmin, wmax = 9.0, 0.0
        for a in range(M):
            pts = [v[(a + k) % M] for k in range(n)]
            gaps = circle_gaps(pts)
            wmin = min(wmin, min(gaps) * n)
            wmax = max(wmax, max(gaps) * n)
        gg = circle_gaps([(k * G) % 1.0 for k in range(n)])
        print(f"  {n:5d}   {wmin:10.4f}        {wmax:10.4f}        golden: "
              f"{min(gg) * n:.4f} / {max(gg) * n:.4f}")


# --------------------------------------------------------------------------
# C. Interval discrepancy
# --------------------------------------------------------------------------
def interval_discrepancy_count(points):
    """n * extreme discrepancy over all arcs of the circle (in 'symbols'):
    max over arcs of |count - n*length|.  Formula for sorted points:
    D = 1/n + max_i(i/n - x_i) - min_i(i/n - x_i)."""
    s = sorted(points)
    n = len(s)
    d = [(i + 1) / n - s[i] for i in range(n)]
    return n * (1.0 / n + max(d) - min(d))


def section_c():
    hdr("C. Interval discrepancy of n positions on the unit circle, in symbols:"
        "\n   max over all arcs of |symbols inside - n*arc length|.  This is the"
        " largest\n   excess number of one word's symbols that ANY contiguous "
        "outage can hit.")
    rng = random.Random(20261226)
    print("     n   equal  golden  bit-rev(prefix)  bit-rev(worst window)  "
          "random: median / 95th pct  sqrt(n)")
    m = 12
    M = 1 << m
    v = [bitrev(k, m) / M for k in range(M)]
    for n in (32, 64, 128, 256, 512, 1024, 1280):
        eq = interval_discrepancy_count([k / n for k in range(n)])
        go = interval_discrepancy_count([(k * G) % 1.0 for k in range(n)])
        br = interval_discrepancy_count(v[:n])
        bw = max(interval_discrepancy_count([v[(a + k) % M] for k in range(n)])
                 for a in range(0, M, 7))
        rnd = sorted(interval_discrepancy_count([rng.random() for _ in range(n)])
                     for _ in range(400))
        print(f"  {n:5d}  {eq:5.2f}  {go:6.2f}  {br:10.2f}       {bw:10.2f}"
              f"             {rnd[200]:6.2f} / {rnd[380]:6.2f}        "
              f"{math.sqrt(n):6.2f}")
    worst = max(interval_discrepancy_count([(k * G) % 1.0 for k in range(n)])
                for n in range(2, 4097))
    print(f"  golden, largest value over every n in 2..4096: {worst:.2f} symbols")


# --------------------------------------------------------------------------
# D. Convolutional interleavers
# --------------------------------------------------------------------------
def forney_out_time(i, I, M):
    """Channel time of input symbol i: branch i mod I, delay (i mod I)*M*I."""
    return i + (i % I) * M * I


def section_d():
    hdr("D. Convolutional (Ramsey type III / Forney) interleaver with I branches,"
        "\n   branch j delayed by j*M cells (j*M*I symbol periods).")
    print("Closed forms: memory per end = M*I*(I-1)/2 symbols; end-to-end delay "
          "= flush = M*I*(I-1).")
    print("Block interleaver giving the same protection to codewords of length "
          "I*M: I rows x (I*M) columns.")
    print()
    print("  case                         I      M   mem/end    delay=flush  "
          "block cells/end  conv total / block total")
    cases = [("DVB-S/-T outer (bytes)", 12, 17),
             ("CCSDS HPE example N=18,B=840", 18, 840 // 18 * 18 // 18),
             ("toy", 4, 3)]
    # CCSDS notation: N rows, row i length i*B symbols, flush B*N*(N-1).
    # In Forney notation I=N and M*I = B*N ... row i holds i*B symbols,
    # each clocked once per N input symbols, so delay of row i = i*B*N.
    for name, I, M in cases:
        if name.startswith("CCSDS"):
            N_, B_ = 18, 840
            mem = B_ * N_ * (N_ - 1) // 2
            delay = B_ * N_ * (N_ - 1)
            blk = N_ * (B_ * N_)          # N rows x (B*N) columns
            print(f"  {name:28s} {N_:3d}  B={B_:4d} {mem:9d}  {delay:12d}  "
                  f"{blk:13d}    {2 * mem / (2 * blk):.3f}")
        else:
            mem = M * I * (I - 1) // 2
            delay = M * I * (I - 1)
            blk = I * (I * M)
            print(f"  {name:28s} {I:3d}  {M:5d} {mem:9d}  {delay:12d}  "
                  f"{blk:13d}    {2 * mem / (2 * blk):.3f}")
    print("  (a block interleaver that double-buffers needs 2x the cells shown;"
          " the ratio is then halved)")

    # Ramsey (n2,n1) property of the Forney structure, by brute force
    print()
    print("Brute-force check of the separation property (Ramsey's (n2,n1) "
          "definition):")
    for I, M in ((12, 17), (4, 3), (7, 5)):
        L = I * M
        nin = 40 * I * L
        out = {}
        for i in range(nin):
            out[forney_out_time(i, I, M)] = i
        tmax = nin - 1                       # times fully populated up to here
        t0 = M * I * (I - 1)                  # after start-up transient
        # largest n1 such that every I consecutive channel symbols are >= n1
        # apart at the input
        min_sep = 10**9
        for t in range(t0, tmax - I):
            idx = [out[u] for u in range(t, t + I)]
            idx.sort()
            for a in range(len(idx) - 1):
                min_sep = min(min_sep, idx[a + 1] - idx[a])
        # channel burst of b symbols: max hits in any input block of L
        # consecutive symbols aligned to codeword boundaries
        res = []
        for b in (I, 2 * I, 4 * I, 8 * I, I * M):
            worst = 0
            for t in range(t0, tmax - b, 1):
                cnt = {}
                for u in range(t, t + b):
                    cw = out[u] // L
                    cnt[cw] = cnt.get(cw, 0) + 1
                worst = max(worst, max(cnt.values()))
            res.append(f"b={b}: {worst}")
        print(f"  I={I:2d} M={M:2d} (codeword {L} symbols): any {I} consecutive "
              f"channel symbols were >= {min_sep} apart at the input "
              f"(I*M-1 = {L - 1});")
        print(f"       worst hits in one codeword for a channel burst of b "
              f"symbols: " + ", ".join(res))

    # flush cost for a finite message
    print()
    print("Finite message through a stream interleaver whose span is S word "
          "periods (I=S branches,")
    print("M=n/S): airtime = W+S-1 word periods; idle or fill slots = (S-1) "
          "word periods' worth.")
    print("  If the fill slots must carry transmitter power, the fraction of "
          "energy spent on fill is")
    print("  (S-1)/(W+S-1):")
    print("     W:      1      2      4      7     16     32    130")
    for S in (2, 4, 7, 16, 32, 130):
        row = []
        for W in (1, 2, 4, 7, 16, 32, 130):
            fr = (S - 1) / (W + S - 1)
            row.append(f"{fr:6.3f}")
        print(f"  S={S:3d}  " + " ".join(row))
    print("  as a loss in dB, -10log10(1-fraction): S=W gives "
          f"{-10 * math.log10(1 - (16 - 1) / (16 + 16 - 1)):.2f} dB at W=16, "
          f"{-10 * math.log10(1 - (130 - 1) / (130 + 130 - 1)):.2f} dB at W=130")


# --------------------------------------------------------------------------
# E. Whole-message layouts
# --------------------------------------------------------------------------
def coprime_near(target, N):
    best = None
    for d in range(0, N):
        for c in (target - d, target + d):
            if 1 <= c < N and math.gcd(c, N) == 1:
                return c
    return best


def layout_sequential(W, n):
    return [t // n for t in range(W * n)]


def layout_groups(W, n, width=7):
    """Idealised stripe: consecutive groups of up to `width` words, each group
    round-robin interleaved over its own span only."""
    out = []
    base = 0
    while base < W:
        g = min(width, W - base)
        out.extend(base + (t % g) for t in range(g * n))
        base += g
    return out


def layout_roundrobin(W, n):
    return [t % W for t in range(W * n)]


def layout_golden(W, n):
    N = W * n
    p = coprime_near(round(N * G), N)
    lay = [0] * N
    for i in range(N):
        lay[(i * p) % N] = i // n
    return lay


def layout_pbri(W, n):
    N = W * n
    m = max(1, (N - 1).bit_length())
    lay = [0] * N
    i = 0
    for x in range(1 << m):
        y = bitrev(x, m)
        if y < N:
            lay[y] = i // n
            i += 1
    return lay


def layout_random(W, n, seed):
    lay = [t // n for t in range(W * n)]
    random.Random(seed).shuffle(lay)
    return lay


def layout_stratified(W, n, seed):
    rng = random.Random(seed)
    lay = []
    words = list(range(W))
    for _ in range(n):
        rng.shuffle(words)
        lay.extend(words)
    return lay


def layout_conv_idle(W, n, S):
    """Stream interleaver, span S word periods; -1 marks idle/fill slots."""
    lay = []
    for k in range(W + S - 1):
        for j in range(n):
            w = k - (j % S)
            lay.append(w if 0 <= w < W else -1)
    return lay


def layout_conv_wrapped(W, n, S):
    """Tail-biting version: delayed symbols of the last words wrap into the
    first frames (layout depends on W only through the wrap)."""
    return [(k - (j % S)) % W for k in range(W) for j in range(n)]


def layout_rotated(W, n):
    """Round-robin whose word order is rotated in each round by a golden-ratio
    (Kronecker) offset: deterministic, no key, one symbol of every word per
    round."""
    lay = []
    for r in range(n):
        rot = int(W * ((r * G) % 1.0))
        lay.extend((j + rot) % W for j in range(W))
    return lay


def contiguous_scan(lay, W, n, B):
    """Slide a window of B slots over the airtime.  Returns (smallest
    worst-word surviving fraction, largest shortfall in dB), where shortfall
    = 10log10(mean surviving fraction over words / worst-word surviving
    fraction) at the same window position."""
    N = len(lay)
    cnt = [0] * W
    hist = [0] * (n + 2)
    hist[0] = W
    mx = 0
    sig_in = 0
    total = W * n
    min_surv = 1.0
    max_short = 0.0
    for t in range(N):
        w = lay[t]
        if w >= 0:
            hist[cnt[w]] -= 1
            cnt[w] += 1
            hist[cnt[w]] += 1
            sig_in += 1
            if cnt[w] > mx:
                mx = cnt[w]
        if t >= B:
            w2 = lay[t - B]
            if w2 >= 0:
                hist[cnt[w2]] -= 1
                cnt[w2] -= 1
                hist[cnt[w2]] += 1
                sig_in -= 1
            while mx > 0 and hist[mx] == 0:
                mx -= 1
        if t >= B - 1:
            surv = (n - mx) / n
            mean = (total - sig_in) / total
            if surv < min_surv:
                min_surv = surv
            if surv <= 0.0:
                max_short = float("inf")
            elif max_short != float("inf"):
                sh = 10 * math.log10(mean / surv)
                if sh > max_short:
                    max_short = sh
    return min_surv, max_short


def worst_contiguous(lay, W, n, B):
    """Largest number of one word's symbols inside any window of B slots."""
    surv, _ = contiguous_scan(lay, W, n, B)
    return n - int(round(surv * n))


def word_masks(lay, W):
    masks = [0] * W
    for t, w in enumerate(lay):
        if w >= 0:
            masks[w] |= (1 << t)
    return masks


def gate_masks(Nmax, duty, n_phase=8):
    """Periodic on/off gates with real-valued period P (in slots).  A slot is
    lost when its centre falls in the 'off' part [c*P+phi, c*P+phi+duty*P).
    Periods: every integer 2..512 plus a geometric grid (ratio 1.007) of
    non-integer periods from 2 up to Nmax.  The lost fraction actually
    realised by each mask is used when the shortfall is computed."""
    periods = [float(p) for p in range(2, 513)]
    p = 2.0
    while p < Nmax:
        periods.append(p)
        p *= 1.007
    out = []
    for P in periods:
        off = duty * P
        for ph in range(n_phase):
            phi = P * ph / n_phase
            mask = 0
            c = -1
            while True:
                a = c * P + phi
                if a >= Nmax:
                    break
                # slot t (centre t+0.5) lost when a <= t+0.5 < a+off
                s = max(0, math.ceil(a - 0.5 - 1e-9))
                e = min(Nmax, math.ceil(a + off - 0.5 - 1e-9))
                if e > s:
                    mask |= ((1 << (e - s)) - 1) << s
                c += 1
            out.append((P, mask))
    return out


def gate_scan(lay, W, n, gates):
    Nt = len(lay)
    masks = word_masks(lay, W)
    full = (1 << Nt) - 1
    sig = 0
    for mk in masks:
        sig |= mk
    total = W * n
    worst = (-1.0, 0.0, 1.0)            # shortfall, period, surv
    shorts = []
    dead = 0
    for P, gm in gates:
        if P > Nt:
            continue
        g = gm & full
        lost_total = (g & sig).bit_count()
        if lost_total == 0 or lost_total == total:
            continue
        mean = 1.0 - lost_total / total
        lo = n
        for mk in masks:
            s_ = n - (mk & g).bit_count()
            if s_ < lo:
                lo = s_
        if lo == 0:
            sh = float("inf")
            dead += 1
        else:
            sh = 10 * math.log10(mean / (lo / n))
        shorts.append(sh)
        if sh > worst[0]:
            worst = (sh, P, lo / n)
    shorts.sort()
    med = shorts[len(shorts) // 2]
    p99 = shorts[(len(shorts) * 99) // 100]
    return worst, med, p99, dead, len(shorts)


def fmt_db(x):
    return "  inf" if x == float("inf") else f"{x:5.2f}"


def section_e():
    hdr("E. Whole-message layouts: worst word against the average word.\n"
        "   Message of W words x n symbols.  'cont f' = one contiguous outage "
        "covering fraction f\n   of the airtime, every position tried.  "
        "'gate d' = periodic on/off gating with a fraction\n   d of each "
        "period off, real-valued periods from 2 slots to the whole airtime, 8 "
        "phases each.\n   Shortfall = 10log10(mean surviving fraction over "
        "words / worst-word surviving fraction)\n   for the same outage; 'inf'"
        " = some word loses every symbol.  'dead' = number of gate\n   "
        "patterns that erase a whole word.")
    for (W, n) in ((16, 128), (32, 128)):
        layouts = [
            ("sequential (no interleave)", layout_sequential(W, n)),
            ("stripe groups of <=7 (ideal)", layout_groups(W, n, 7)),
            ("round-robin (row-column)", layout_roundrobin(W, n)),
            ("golden relative-prime", layout_golden(W, n)),
            ("pruned bit-reversal", layout_pbri(W, n)),
            ("golden-rotated round-robin", layout_rotated(W, n)),
            ("uniform random (seed 1)", layout_random(W, n, 1)),
            ("uniform random (seed 2)", layout_random(W, n, 2)),
            ("keyed stratified (seed 1)", layout_stratified(W, n, 1)),
            ("keyed stratified (seed 2)", layout_stratified(W, n, 2)),
            ("stream span S=7, idle fill", layout_conv_idle(W, n, 7)),
            (f"stream span S=W={W}, idle fill", layout_conv_idle(W, n, W)),
            ("tail-biting stream S=7", layout_conv_wrapped(W, n, 7)),
            (f"tail-biting stream S=W={W}", layout_conv_wrapped(W, n, W)),
        ]
        Nmax = max(len(l) for _, l in layouts)
        gates50 = gate_masks(Nmax, 0.50)
        gates75 = gate_masks(Nmax, 0.75)
        print()
        print(f"--- W={W} words, n={n} symbols per word, N={W * n} symbol slots;"
              f" up to {len(gates50)} gate patterns per duty ---")
        print("layout                         airtime | contiguous outage: "
              "worst-word surviving fraction / shortfall dB |"
              " gate 0.50: worst dB (period, surv)  median  99th  dead/total |"
              " gate 0.75: worst dB (period, surv)  median  99th  dead/total")
        print("                               (slots) |   f=0.25          "
              "f=0.50          f=0.75                       |")
        for name, lay in layouts:
            Nt = len(lay)
            cols = []
            for f in (0.25, 0.50, 0.75):
                B = int(round(f * Nt))
                surv, sh = contiguous_scan(lay, W, n, B)
                cols.append(f"{surv:5.3f} / {fmt_db(sh)}")
            gcols = []
            for gates in (gates50, gates75):
                worst, med, p99, dead, tot = gate_scan(lay, W, n, gates)
                gcols.append(f"{fmt_db(worst[0])} (P={worst[1]:8.2f}, "
                             f"{worst[2]:5.3f})  {fmt_db(med)}  {fmt_db(p99)}  "
                             f"{dead:5d}/{tot:5d}")
            print(f"{name:30s} {Nt:6d}  | " + "   ".join(cols)
                  + "               | " + " | ".join(gcols))
    print()
    print("Notes.  The gate search is a finite sample of periods and phases, "
          "not a proof over all")
    print("patterns.  A period of 2 slots with half of it off removes every "
          "second tone.  For the")
    print("idle-fill stream layouts the outage fraction is of the longer "
          "airtime.")


# --------------------------------------------------------------------------
# F. Random layout: hypergeometric worst word
# --------------------------------------------------------------------------
def log_comb(a, b):
    if b < 0 or b > a:
        return float("-inf")
    return math.lgamma(a + 1) - math.lgamma(b + 1) - math.lgamma(a - b + 1)


def hyper_cdf_quantile(N, K, n, p):
    """Largest k with P(X<=k) <= p for X ~ Hypergeometric(N, K, n).
    Returns -1 if even P(X<=0) > p."""
    denom = log_comb(N, n)
    cum = 0.0
    k_ok = -1
    for k in range(0, n + 1):
        lp = log_comb(K, k) + log_comb(N - K, n - k) - denom
        if lp > float("-inf"):
            cum += math.exp(lp)
        if cum <= p:
            k_ok = k
        else:
            break
    return k_ok


def section_f():
    hdr("F. Uniformly random (pseudo-random, keyed) layout of the whole message:"
        "\n   number of one word's n symbols that survive when a fraction f of "
        "all slots is lost\n   (ANY fixed pattern chosen without knowledge of "
        "the key) is hypergeometric.\n   Entry = guaranteed-with-99 % surviving"
        " symbols of the WORST of W words (union bound),\n   and the shortfall "
        "in dB against the mean n(1-f).  Compare the equidistributed bound.")
    for W in (16, 130):
        print()
        print(f"--- W = {W} words; per-word tail probability 0.01/{W} ---")
        print("    n     f    margin  mean   random: worst  shortfall   "
              "round-robin: worst  shortfall   stratified: worst  shortfall")
        print("              (dB)    surv   surv (99%)    (dB)        surv "
              "(contig.)      (dB)        surv (contig.)     (dB)")
        for n in (32, 128, 512, 1280):
            for f in (0.5, 0.75, 0.9, 0.95):
                N = W * n
                E = int(round(f * N))
                K = N - E
                k = hyper_cdf_quantile(N, K, n, 0.01 / W)
                worst = k + 1
                mean = n * (1 - f)
                sh = 10 * math.log10(mean / worst) if worst > 0 else float("inf")
                rr = n - math.ceil(f * n)            # round-robin, contiguous
                st = n - math.ceil(f * n) - 1        # stratified, contiguous
                shr = (abs(10 * math.log10(mean / rr)) if rr > 0
                       else float("inf"))
                shs = (abs(10 * math.log10(mean / st)) if st > 0
                       else float("inf"))
                print(f"  {n:5d}  {f:4.2f}  {-10 * math.log10(1 - f):5.2f}  "
                      f"{mean:6.1f}   {worst:6d}       {sh:6.2f}         "
                      f"{rr:6d}          {shr:6.2f}          {st:6d}          "
                      f"{shs:6.2f}")
    print()
    print("  The stratified bound holds for one contiguous outage.  Under fast "
          "gating that is")
    print("  independent of the key, a keyed stratified layout has at most the "
          "binomial(n,f) spread,")
    print("  which is within a few per cent of the hypergeometric column.")


# --------------------------------------------------------------------------
# G. Every message length
# --------------------------------------------------------------------------
def section_g():
    hdr("G. Contiguous outage of half the airtime at the worst position, for "
        "EVERY message length\n   W = 2..130 (n = 128 symbols per word): "
        "largest shortfall in dB over all W, and the W where it occurs.")
    n = 128
    res = {}
    builders = [
        ("round-robin (row-column)", lambda W: layout_roundrobin(W, n)),
        ("golden relative-prime", lambda W: layout_golden(W, n)),
        ("pruned bit-reversal", lambda W: layout_pbri(W, n)),
        ("golden-rotated round-robin", lambda W: layout_rotated(W, n)),
        ("keyed stratified (seed 3)", lambda W: layout_stratified(W, n, 3)),
        ("uniform random (seed 3)", lambda W: layout_random(W, n, 3)),
        ("tail-biting stream S=min(W,32)",
         lambda W: layout_conv_wrapped(W, n, min(W, 32))),
        ("stripe groups of <=7 (ideal)", lambda W: layout_groups(W, n, 7)),
    ]
    for name, fn in builders:
        worst = (0.0, 0)
        infinite_at = []
        for W in range(2, 131):
            lay = fn(W)
            B = len(lay) // 2
            lost = worst_contiguous(lay, W, n, B)
            surv = (n - lost) / n
            if surv <= 0:
                infinite_at.append(W)
                continue
            sh = 10 * math.log10(0.5 / surv)
            if sh > worst[0]:
                worst = (sh, W)
        tail = (f"worst {worst[0]:.2f} dB at W={worst[1]}" if worst[1]
                else "0.00 dB at every other length")
        if infinite_at:
            print(f"  {name:32s} total loss of a word at {len(infinite_at)} of "
                  f"129 lengths (first W={infinite_at[0]}); otherwise {tail}")
        elif worst[1]:
            print(f"  {name:32s} worst shortfall {worst[0]:5.2f} dB at "
                  f"W={worst[1]}")
        else:
            print(f"  {name:32s} shortfall 0.00 dB at every length")


# --------------------------------------------------------------------------
# H. Hypotheses and memory
# --------------------------------------------------------------------------
def section_h():
    hdr("H. Layout hypotheses a blind receiver must be able to form, and history"
        " to hold.\n   Wmax = 130 words.  Inputs marked (brief) come from the "
        "research brief.")
    Wmax = 130
    print(f"  length-dependent block layout, start known:            {Wmax} "
          "lengths")
    print(f"  length-dependent block layout, late entry by k whole words "
          f"(0<=k<W): {Wmax * (Wmax + 1) // 2} (W,k) pairs")
    print("  if the end is observed (scored quiet) and the start is observed: "
          "1 layout, decoded once")
    print("  stream (convolutional) layout with fixed span S:        1 layout "
          "for every length")
    print("  tail-biting stream layout: interior frames 1 layout; first S-1 "
          "frames depend on W")
    print()
    rows_per_word = 35840 // 7
    print(f"  (brief) history budget 35,840 rows = 7 words -> {rows_per_word} "
          "rows per 20.48 s word at 4 ms per row")
    for W in (7, 16, 32, 64, 130):
        rows = W * rows_per_word
        print(f"    whole message of {W:3d} such words: {rows:8d} rows = "
              f"{rows * 0.004:8.1f} s = {rows / 35840:5.2f} x today's budget")
    print("  stream layout with span S words holds S words of history "
          "regardless of W:")
    for S in (7, 16, 32):
        print(f"    S={S:3d}: {S * rows_per_word:7d} rows")
    print()
    print("  Soft-value storage if only the keyed tone positions are kept after"
          " synchronisation")
    print("  (the analogue of a soft PPM deinterleaver storing M values per "
          "symbol):")
    for L in (1, 4, 40):
        tones = 32 * L
        for bits in (8, 16):
            per_word = tones * 256 * bits // 8
            print(f"    L={L:2d} copies: {tones:5d} tones x 256 positions x "
                  f"{bits:2d} bit = {per_word / 1e6:7.3f} MB per word, "
                  f"{130 * per_word / 1e6:8.2f} MB for 130 words")
    print("  DVB-SH for comparison [standard]: class 2 = 417,792 interleaver "
          "units x 126 bits in 256 Mbit")
    print(f"    -> {256e6 / (417792 * 126):.2f} bits of memory per stored code "
          "bit; class 1 = 6,528 x 126 bits in ~4 Mbit")
    print(f"    -> {4e6 / (6528 * 126):.2f} bits per code bit")


# --------------------------------------------------------------------------
# I. Operation counts
# --------------------------------------------------------------------------
def section_i():
    hdr("I. Operation counts (additions) for scoring all 1,024 candidate words"
        " of one ten-bit word\n   from 32 labels x L copies, 256 positions per "
        "tone (inputs from the brief), and for an\n   outer erasure code over "
        "words.  Counting only; no claim about the modem's actual code.")
    print("     L   direct gather-add   copy-combine then gather   per-label "
          "WHT(256)+scatter+WHT(1024)   dense GEMM row length")
    for L in (1, 2, 4, 8, 40):
        direct = 32 * L * 1024
        combine = 32 * 256 * (L - 1) + 32 * 1024
        wht = 32 * (256 * (L - 1)) + 32 * (8 * 256 + 256) + 10 * 1024
        gemm = 32 * L * 256
        print(f"  {L:4d}   {direct:12d}        {combine:12d}               "
              f"{wht:12d}                      {gemm:8d}")
    print("  rescoring a whole message under one layout hypothesis = W * 32L *"
          " 1024 additions:")
    for (W, L) in ((16, 4), (130, 4), (130, 40)):
        one = W * 32 * L * 1024
        print(f"    W={W:3d}, L={L:2d}: {one:13d} per layout; x130 lengths = "
              f"{130 * one:.3g}; x8515 (length, late entry) pairs = "
              f"{8515 * one:.3g}")
    print("  dense matrix-product form: scores[1024 x H] = A[1024 x 8192L] . "
          "E[8192L x H] for H")
    print("  timing/frequency hypotheses; A is a fixed 0/1 matrix with 32L ones "
          "per row.  Any interleaver")
    print("  that is a fixed permutation of tone slots only permutes the "
          "columns of A (zero added arithmetic).")
    print()
    print("  Outer maximum-distance-separable erasure code over GF(2^10), one "
          "symbol per ten-bit word:")
    print("    k data words  Gaussian elimination ~k^3/3 + k^2 field ops   "
          "n*log2(n) (n=2k)   Walsh route q*log2(q)^2 (q=1024)")
    for k in (4, 16, 65, 130, 512):
        ge = k ** 3 // 3 + k * k
        nl = int(2 * k * math.log2(2 * k))
        print(f"    {k:6d}        {ge:12d}                                 "
              f"{nl:8d}           {1024 * 100:8d}")
    print("  As bit operations: a GF(2^10) multiply by a constant is a 10x10 "
          "binary matrix (Cauchy/XOR form),")
    print("  so decoding k words is a (10k x 10k) binary matrix times a 10k-bit"
          " vector: for k=130,")
    print(f"  {10 * 130} x {10 * 130} = {1300 * 1300} bit products per decoded "
          "message.")


# --------------------------------------------------------------------------
# J. Cost of testing many layout hypotheses (generic Gaussian statistic)
# --------------------------------------------------------------------------
def section_j():
    from statistics import NormalDist
    nd = NormalDist()
    hdr("J. Generic cost of testing H layout hypotheses with one Gaussian "
        "decision statistic each\n   [modelled]: threshold t_H = Qinv(Pfa/H) "
        "keeps the overall false-alarm probability at Pfa;\n   the signal "
        "amplitude needed for detection probability Pd is t_H + Qinv(1-Pd).  "
        "Penalty =\n   20log10 of the amplitude ratio against H=1.  This is "
        "not a model of the modem's detector.")
    pfa, pd = 1e-3, 0.9
    zd = nd.inv_cdf(pd)
    t1 = -nd.inv_cdf(pfa)
    print(f"  Pfa={pfa}, Pd={pd}")
    print("        H    threshold (sigma)   penalty (dB)")
    for H in (1, 7, 130, 8515, 10**6):
        t = -nd.inv_cdf(pfa / H)
        pen = 20 * math.log10((t + zd) / (t1 + zd))
        print(f"  {H:8d}      {t:6.3f}            {pen:5.2f}")
    print("  spread limit quoted in the turbo-code literature, sqrt(2N), "
          "against a message of")
    for (W, n) in ((16, 128), (130, 128), (130, 1280)):
        N = W * n
        print(f"    W={W:3d}, n={n:4d}: N={N:6d} slots, sqrt(2N)={math.sqrt(2 * N):6.1f}"
              f" slots = {100 * math.sqrt(2 * N) / N:5.2f} % of the airtime, "
              f"{math.sqrt(2 * N) / n:5.2f} word periods")
    print("  margin in dB against fraction of the message that may be lost, "
          "f = 1 - 10^(-m/10):")
    print("   ", "; ".join(f"{m} dB -> {100 * (1 - 10 ** (-m / 10)):.1f} %"
                           for m in (1, 3, 6, 10, 13, 20)))
    print("  DVB-SH Table 7.8 [standard] against energy-only loss "
          "-10log10(1-erasure rate):")
    for er, extra in ((1 / 12, 0.9), (1 / 6, 1.5), (0.25, 2.3), (1 / 3, 2.7),
                      (5 / 12, 3.9), (0.5, 5.3)):
        e_only = -10 * math.log10(1 - er)
        print(f"    erasure {100 * er:5.1f} %: table {extra:3.1f} dB, "
              f"energy-only {e_only:4.2f} dB, excess {extra - e_only:4.2f} dB")


def main():
    print("review-interleaver-constructions-and-receiver-computation.py")
    print("All values are [derived]: theoretical placement arithmetic, not "
          "modem measurements.")
    section_a()
    section_b()
    section_c()
    section_d()
    section_e()
    section_f()
    section_g()
    section_h()
    section_i()
    section_j()


if __name__ == "__main__":
    main()

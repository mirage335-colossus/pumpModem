#!/usr/bin/env python3
"""DERIVED CALCULATION for the review
  ../review-repository-interleaving-and-field-evidence.md
(research material; not modem code; standard library only; run with
  python3 -I review-repository-interleaving-and-field-evidence.py > review-repository-interleaving-and-field-evidence.out.txt).

It re-implements, from the repository source as read on 26 December 2026
(HEAD 9896a34f), the public layout arithmetic of Matrix Modem coded MFSK:

  include/datapump/matrix/modem.hpp  lines 295-411
      mfsk_projection_step, mfsk_interleave_depth, mfsk_group, mfsk_visit,
      mfsk_rotation, mfsk_interleaved_tone, mfsk_history_span,
      mfsk_following_depth, receive_quiet_span, mfsk_slopes_for,
      mfsk_search_count
  src/matrix/coded_mfsk.hpp          lines 433-436  history_samples
  src/matrix/link_plan.cpp           lines 1703-1725 surviving_fraction,
                                     interruption_energy_limit

and uses it for worked examples. Everything printed is geometry or a
planning formula. Nothing here is a reception result: no noise, no detector,
no acquisition. A tone slot touched by a loss is counted as lost, as in
tests/matrix_interleave_survival.hpp.

Assumptions: coded MFSK with frequency hopping off, 8 kHz complex sampling,
one word = 32 * copies tone slots of looks * base-look samples (confirmed by the
asserts in tests/test_matrix_interleave.cpp lines 275 and 327). The order of
tones INSIDE a word before striping is a keyed shuffle (src/matrix/modem.cpp
lines 893-896) and is not modelled; none of the counts below depend on it.
"""
import math

SYMBOLS = 32
IQ = 8000
MAX_DEPTH = 7
GROUP_ROWS = 35840
CLOCK_TRIALS = 11
SINGLE_CLOCK_TRIALS = 9


class Profile:
    def __init__(self, waveform, looks, copies, fhss=False, coded=True):
        self.waveform, self.looks, self.copies = waveform, looks, copies
        self.fhss, self.coded = fhss, coded

    @property
    def base(self):
        return 256 if self.waveform == "mid_15_31" else 128

    @property
    def tone_samples(self):
        return self.looks * self.base

    @property
    def tone_count(self):
        return SYMBOLS * self.copies

    @property
    def word_samples(self):
        return self.tone_count * self.tone_samples

    @property
    def step(self):
        if self.looks == 1:
            return self.base // 4
        return self.base // 2 if self.looks <= 10 else self.base

    def depth_terms(self):
        hop = self.step
        budget = GROUP_ROWS * hop if self.looks < 10 else min(128000 * hop, 1024 * IQ)
        if self.looks <= 2:
            lanes = min(max(self.copies, 4), MAX_DEPTH)
        elif self.looks == 10 and self.copies >= 25:
            lanes = 4
        else:
            lanes = MAX_DEPTH
        by_visits = ((280 if self.looks < 10 else 200) * SYMBOLS) // self.tone_count
        return lanes, by_visits, budget // self.word_samples, budget

    def depth(self):
        if not self.coded or self.fhss or not self.copies:
            return 1
        lanes, by_visits, by_budget, _ = self.depth_terms()
        return max(1, min(lanes, by_visits, by_budget))

    def group(self, data_words, word):
        d = self.depth()
        if word >= data_words or d == 1:
            return word, 1
        if data_words <= d:
            return 0, data_words
        tail = data_words % d
        start = data_words - tail - d
        if not tail or word < start:
            return word - word % d, d
        left = 2 if d == 2 else (d + tail) // 2
        if word < start + left:
            return start, left
        return start + left, d + tail - left

    def groups(self, data_words):
        out, w = [], 0
        while w < data_words:
            first, depth = self.group(data_words, w)
            out.append(depth)
            w = first + depth
        return out

    def following_depth(self, missed):
        d = self.depth()
        left = missed % d
        if not left:
            return d
        return left + 1 if (left >= (d + 1) // 2 and left >= 2) else 1

    def quiet_span(self, quiet):
        if not quiet:
            return 0
        last = quiet - 1
        d = self.depth()
        return max(last - last % d + d, last + self.following_depth(last))

    def slopes_for(self, ppm, depth):
        radius = self.word_samples * depth * ppm / ((1.0e6 - ppm) * self.step)
        if self.depth() == 1:
            return 1 if radius <= 0.125 else SINGLE_CLOCK_TRIALS
        if radius <= 0.5:
            return 1
        n = 3
        while n < CLOCK_TRIALS:
            if radius <= 1.5 * (n - 1):
                return n
            n += 2
        return CLOCK_TRIALS

    def search_count(self, ppm):
        return sum(self.slopes_for(ppm, d) for d in range(1, self.depth() + 1))

    def history_samples(self):
        span = self.word_samples * self.depth()
        return span + 1024 * self.base + 4 * self.tone_samples + span // 2500

    def rows(self):
        return self.history_samples() // self.step + 1


def visit(depth, v, lane=0):
    if not lane and depth == MAX_DEPTH:
        return SYMBOLS - 1 - v
    stride = 6 + (depth - 1) * (depth - 2) // 2 + lane if lane else depth
    return v if v == SYMBOLS - 1 else stride * v % (SYMBOLS - 1)


def rotation(stripe, depth):
    x = ((stripe + 1) * 0x9E3779B9) & 0xFFFFFFFF
    x = ((x ^ (x >> 16)) * 0x85EBCA6B) & 0xFFFFFFFF
    return (x ^ (x >> 13)) % depth


def interleaved_tone(lane, tone, depth):
    if depth == 1:
        return tone
    v = tone % SYMBOLS
    stripe = tone - v + visit(depth, v, lane)
    return stripe * depth + (lane + rotation(stripe, depth)) % depth


def owner_map(p, words):
    """Physical slot -> logical word, for a message of `words` words."""
    tones = p.tone_count
    owner = [None] * (words * tones)
    w = 0
    while w < words:
        first, depth = p.group(words, w)
        for lane in range(depth):
            for i in range(tones):
                pos = first * tones + interleaved_tone(lane, i, depth)
                assert owner[pos] is None, "placement is not a permutation"
                owner[pos] = first + lane
        w = first + depth
    assert all(o is not None for o in owner)
    return owner


def span_slots(p, seconds):
    """Tone slots touched by a blackout of `seconds` at the worst sample alignment
    (tests/matrix_interleave_survival.hpp line 61)."""
    return 1 + (int(round(seconds * IQ)) + p.tone_samples - 2) // p.tone_samples


def worst_intact(p, owner, words, seconds):
    tones, span = p.tone_count, span_slots(p, seconds)
    lost, worst = [0] * words, [0] * words
    for i, word in enumerate(owner):
        if i >= span:
            lost[owner[i - span]] -= 1
        lost[word] += 1
        if lost[word] > worst[word]:
            worst[word] = lost[word]
    return [tones - w for w in worst]


def kept_after_loss(p, owner, words, start_s, length_s):
    """Whole tones kept per word when [start_s, start_s+length_s) is lost."""
    ts = p.tone_samples
    a, b = int(round(start_s * IQ)), int(round((start_s + length_s) * IQ))
    kept = [0] * words
    for slot, word in enumerate(owner):
        s0, s1 = slot * ts, (slot + 1) * ts
        if s1 <= a or s0 >= b:
            kept[word] += 1
    return kept


def db(x):
    return 10 * math.log10(x)


def section(title):
    print()
    print("=" * 100)
    print(title)
    print("=" * 100)


# ----------------------------------------------------------------------------------------------
print("DERIVED CALCULATION: present Matrix Modem coded-MFSK layout, re-implemented from source.")
print("Geometry and planning formulas only. Not a reception result. See the docstring for sources.")

section("0. Self-check against the repository's own table (tests/matrix_interleave_survival.hpp, lines 27-33)")
ref = {5: [966, 1122, 1174, 1200, 1216, 1226, 1234], 10: [654, 966, 1070, 1122, 1154, 1174, 1189],
       20: [29, 654, 862, 966, 1029, 1070, 1100], 30: [0, 341, 654, 810, 904, 966, 1011],
       60: [0, 0, 29, 341, 529, 654, 743]}
p40 = Profile("mid_15_62", 1, 40)
assert (p40.tone_count, p40.tone_samples, p40.depth()) == (1280, 128, 7)
ok = True
for length in range(1, 29):
    owner = owner_map(p40, length)
    depth_of = []
    for d in p40.groups(length):
        depth_of += [d] * d
    for seconds, row in ref.items():
        intact = worst_intact(p40, owner, length, seconds)
        for w in range(length):
            if intact[w] != row[depth_of[w] - 1]:
                ok = False
print("40 copies, 62.5 Bd, 16 ms tones, 1,280 tones per word; message lengths 1 to 28 words;")
print("minimum intact tones per word by the width of the group that holds the word:")
print("  blackout   width 1       2       3       4       5       6       7")
for seconds, row in ref.items():
    print(f"  {seconds:5d} s " + "".join(f"{v:8d}" for v in row))
print("Every word of every message length reproduces the table:", "yes" if ok else "NO")

section("1. Group width rule (modem.hpp lines 310-326): which term limits the width")
print("width = max(1, min(lanes, by_visits, budget // word_samples)); FHSS, non-coded profiles -> 1")
print(f"{'waveform':10s}{'looks':>6s}{'copies':>7s}{'tone s':>9s}{'word s':>9s}{'hop ms':>7s}"
      f"{'budget s':>9s}{'lanes':>6s}{'visits':>7s}{'budget':>7s}{'width':>6s}{'span s':>9s}  limiting term")
cases = [("mid_15_62", 1, c) for c in (1, 2, 3, 4, 5, 6, 7, 8, 10, 14, 20, 28, 30, 40, 44, 56, 66, 70, 96, 128, 256)]
cases += [("mid_15_62", 2, c) for c in (1, 4, 6, 14, 28, 56, 70)]
cases += [("mid_15_62", 4, c) for c in (1, 3, 10, 35, 70)]
cases += [("mid_15_62", 10, c) for c in (1, 2, 10, 24, 25, 28, 44, 50, 64, 100)]
cases += [("mid_15_62", 20, c) for c in (1, 10, 25, 50)]
cases += [("mid_15_62", 40, c) for c in (1, 3, 10, 25)]
cases += [("mid_15_62", 160, c) for c in (1, 3, 12)]
cases += [("mid_15_31", 1, c) for c in (1, 20, 40)]
cases += [("mid_15_31", 10, c) for c in (1, 12, 25)]
cases += [("mid_15_31", 40, c) for c in (1, 3, 6, 12, 25)]
cases += [("mid_15_31", 160, c) for c in (1, 3)]
for wf, looks, copies in cases:
    p = Profile(wf, looks, copies)
    lanes, by_visits, by_budget, budget = p.depth_terms()
    d = p.depth()
    limits = [n for n, v in (("lanes", lanes), ("visits", by_visits), ("history budget", by_budget)) if max(1, v) == d]
    if d == 1 and min(lanes, by_visits, by_budget) < 1:
        limits = [n + " (<1)" for n, v in (("visits", by_visits), ("history budget", by_budget)) if v < 1]
    print(f"{wf:10s}{looks:6d}{copies:7d}{p.tone_samples / IQ:9.3f}{p.word_samples / IQ:9.2f}{1000 * p.step / IQ:7.0f}"
          f"{budget / IQ:9.2f}{lanes:6d}{by_visits:7d}{by_budget:7d}{d:6d}{d * p.word_samples / IQ:9.2f}  " + ", ".join(limits))
print("budget s = history budget in seconds: 35,840 rows x hop below ten looks; min(128,000 rows x hop, 1,024 s) otherwise.")
print("span s   = width x word: the longest time over which one word's tones are spread.")

print()
print("1b. Thresholds that follow from the rule, per waveform and look count (found by enumerating copies 1..256):")
print(f"{'waveform':10s}{'looks':>6s}{'tone s':>8s}{'budget s':>9s}  {'width 7 up to':>24s}  {'width >= 2 up to':>24s}  width 1 from")
for wf in ("mid_15_62", "mid_15_31"):
    for looks in (1, 2, 4, 10, 20, 40, 80, 160):
        best7 = best2 = first1 = None
        for copies in range(1, 257):
            p = Profile(wf, looks, copies)
            d = p.depth()
            if d == 7:
                best7 = copies
            if d >= 2:
                best2 = copies
            if d == 1 and first1 is None:
                first1 = copies
        p1 = Profile(wf, looks, 1)
        word = p1.word_samples / IQ

        def fmt(c):
            return "never".rjust(24) if c is None else f"{c:4d} copies {c * word:9.2f} s".rjust(24)
        tail = "not within 256 copies" if first1 is None else f"{first1} copies ({first1 * word:.2f} s)"
        print(f"{wf:10s}{looks:6d}{p1.tone_samples / IQ:8.3f}{p1.depth_terms()[3] / IQ:9.2f}  {fmt(best7)}  {fmt(best2)}  {tail}")
print("'width 7 up to' is the largest copy count with width 7; with one or two looks the width is below 7 for fewer")
print("than 7 copies (lanes = clamp(copies, 4, 7)), so widths 4 to 6 apply to 1 to 6 copies there.")

section("2. How a message of N words is cut into groups (modem.hpp lines 330-340)")
for wf, looks, copies in (("mid_15_62", 1, 40), ("mid_15_62", 10, 50), ("mid_15_62", 1, 96)):
    p = Profile(wf, looks, copies)
    print(f"{wf} looks {looks} copies {copies}: width {p.depth()}, word {p.word_samples / IQ:.2f} s")
    for n in (1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 13, 14, 15, 16, 21, 22, 28, 29, 84):
        g = p.groups(n)
        if len(g) > 8:
            shown = "+".join(map(str, g[:3])) + "+...+" + "+".join(map(str, g[-3:]))
        else:
            shown = "+".join(map(str, g))
        single = sum(1 for x in g if x == 1)
        print(f"   N={n:3d}: {shown:28s} groups={len(g):3d} longest span {max(g) * p.word_samples / IQ:8.2f} s"
              f" = {max(g) / n:6.1%} of the message; single-word groups: {single}")

section("3. The 26 December 2026 RS-44 waveform: mid_15_31, 40 looks, 3 copies, 4 words (ab3pi)")
p26 = Profile("mid_15_31", 40, 3)
lanes, by_visits, by_budget, budget = p26.depth_terms()
print(f"tone {p26.tone_samples / IQ:.2f} s, {p26.tone_count} tones, word {p26.word_samples / IQ:.2f} s, hop {1000 * p26.step / IQ:.0f} ms")
print(f"present rule: lanes {lanes}, by_visits {by_visits}, budget {budget / IQ:.0f} s -> budget//word {by_budget}; width {p26.depth()}")
print(f"four words -> groups {p26.groups(4)} spanning {4 * p26.word_samples / IQ:.2f} s (the whole DATA part)")
old_seconds = 144 if p26.tone_samples == 128 else 240
old = max(1, min(MAX_DEPTH, p26.copies, old_seconds * IQ // p26.word_samples)) if p26.copies >= 2 else 1
print(f"rule of commit ed12cd33 (25 Dec; {old_seconds} s history cap, min with copies): width {old}  <- what was on the air")
own = owner_map(p26, 4)
T = p26.word_samples / IQ
print("Tones kept per word (of 96). 'present' = the four-word group the present rule gives; 'on air' = width 1.")
for name, start, length in (("first 48.736 s missed (NM)", 0, 48.736), ("first word missed (NY)", 0, T),
                            ("first two words missed", 0, 2 * T), ("first three words missed", 0, 3 * T),
                            ("10 s at 200 s", 200, 10), ("60 s at 200 s", 200, 60), ("one word length at 61.44 s", 61.44, T),
                            ("last word missed", 3 * T, T)):
    kept = kept_after_loss(p26, own, 4, start, length)
    a, b = start, start + length
    air = []
    for w in range(4):
        lost = sum(1 for i in range(96) if not ((w * 96 + i + 1) * 1.28 <= a + 1e-9 or (w * 96 + i) * 1.28 >= b - 1e-9))
        air.append(96 - lost)
    worst = min(kept)
    print(f"  {name:28s} present {kept}  worst word keeps {worst / 96:5.1%} = {-db(worst / 96) if worst else float('inf'):5.2f} dB"
          f" | on air {air}")
print("Worst-alignment minimum tones kept per word (of 96) for one blackout, by group width 1..7:")
print("  blackout      1    2    3    4    5    6    7")
for seconds in (10, 20, 60, 122.88, 245.76, 368.64, 491.52):
    row = []
    for width in range(1, 8):
        o = [None] * (width * 96)
        for lane in range(width):
            for i in range(96):
                o[interleaved_tone(lane, i, width)] = lane
        row.append(min(worst_intact(p26, o, width, seconds)))
    print(f"  {seconds:8.2f} s" + "".join(f"{v:5d}" for v in row))

section("4. The 24 December 2026 RS-44 waveform: mid_15_62, 1 look, 40 copies, 7 words (AB3PI)")
R = [0.79584, 1.40757, 0.89386, 0.04842, 0.14847, 0.34701, 0.01080]
print("Recorded expected-tone excess ratio R per 20.48 s interval (rs44-matrix-20261224/README.md):")
print("  " + "  ".join(f"{r:.5f}" for r in R))
print(f"present rule: width {p40.depth()}, seven words -> groups {p40.groups(7)}, span {7 * p40.word_samples / IQ:.2f} s")
own7 = owner_map(p40, 7)
share = [[0] * 7 for _ in range(7)]
for slot, word in enumerate(own7):
    share[word][slot // 1280] += 1
print("tones of each word (rows) that fall in each 20.48 s interval (columns) under the present layout:")
for w in range(7):
    print(f"  word {w + 1}: " + " ".join(f"{v:4d}" for v in share[w]))
mean = sum(R) / 7
print(f"contiguous layout (as transmitted): word k sees R_k. Striped over seven: every word sees about mean R = {mean:.4f}")
for w in range(7):
    eff = sum(share[w][k] * R[k] for k in range(7)) / 1280
    print(f"  word {w + 1}: as transmitted R = {R[w]:.5f} ({db(R[w]):+6.2f} dB); striped {eff:.4f} ({db(eff):+5.2f} dB)")
print(f"mean R relative to word 1 (decoded): {db(mean / R[0]):+.2f} dB; relative to word 6 (decoded only on a restart): {db(mean / R[5]):+.2f} dB")
Rz = [0.79583785, 1.4075675, 0.89385874, 0.0, 0.14847170, 0.34700875, 0.0]
print(f"fitted test profile with intervals 4 and 7 set to zero (tests/test_matrix_interleave.cpp line 37): mean {sum(Rz) / 7:.4f}")
print("These are energy shares only. Whether a word decodes at a given R is not computed here.")

section("5. What the receiver must search and hold for the striped layout")
print(f"{'waveform':10s}{'looks':>6s}{'copies':>7s}{'width':>6s}{'trials @0':>10s}{'@20 ppm':>8s}{'@100 ppm':>9s}"
      f"{'history s':>10s}{'rows':>9s}{'MiB/6 win':>10s}{'quiet 2':>9s}{'quiet 5':>9s}")
for wf, looks, copies in (("mid_15_62", 1, 1), ("mid_15_62", 1, 7), ("mid_15_62", 1, 40), ("mid_15_62", 1, 66), ("mid_15_62", 1, 96),
                          ("mid_15_62", 2, 14), ("mid_15_62", 10, 24), ("mid_15_62", 10, 25), ("mid_15_62", 10, 44),
                          ("mid_15_62", 10, 50), ("mid_15_31", 40, 3), ("mid_15_31", 40, 6), ("mid_15_62", 40, 25)):
    p = Profile(wf, looks, copies)
    row_bytes = 264 if p.base == 256 else 136
    print(f"{wf:10s}{looks:6d}{copies:7d}{p.depth():6d}{p.search_count(0):10d}{p.search_count(20):8d}{p.search_count(100):9d}"
          f"{p.history_samples() / IQ:10.2f}{p.rows():9d}{6 * p.rows() * row_bytes / 2 ** 20:10.1f}"
          f"{p.quiet_span(2) * p.word_samples / IQ:9.2f}{p.quiet_span(5) * p.word_samples / IQ:9.2f}")
print("trials = mfsk_search_count: clock-slope trials summed over every width 1..width (modem.hpp 396-411).")
print("rows   = history_samples // hop + 1 (coded_mfsk.hpp 433-436, 452). MiB = rows x six windows x sizeof(Row)")
print("         (136 bytes for the 32-position bank, 264 for the 64-position bank); other workspace terms are not included.")
print("quiet N = receive_quiet_span(N) x word (modem.hpp 380-391): the capture the repository's tests supply after the last")
print("         DATA slot when the last group is wider than one word, so that a following group can be ruled out")
print("         (tests/test_matrix_interleave.cpp line 218). With a one-word last group it is N x word.")

section("6. Placement sanity: one tone of every lane in every stripe; lane permutations")
for depth in range(2, 8):
    tones = 96
    slots = {}
    for lane in range(depth):
        for i in range(tones):
            slots[interleaved_tone(lane, i, depth)] = lane
    assert len(slots) == depth * tones and max(slots) == depth * tones - 1
    per_stripe = all(sorted(slots[s * depth + k] for k in range(depth)) == list(range(depth)) for s in range(tones))
    strides = [("31-v" if (lane == 0 and depth == 7) else (depth if lane == 0 else 6 + (depth - 1) * (depth - 2) // 2 + lane))
               for lane in range(depth)]
    print(f"width {depth}: bijection yes; every stripe of {depth} slots holds one tone of each lane: {'yes' if per_stripe else 'NO'};"
          f" visit strides by lane {strides}")
print("Each word's tone index i stays inside its own block of 32 (i // 32); only the order inside the block and the")
print("slot inside each stripe change. A block of 32 stripes lasts 32 x width x tone seconds.")

section("7. Planner formulas (src/matrix/link_plan.cpp)")
print("interruption_energy_limit(M) = (1 - 10^(-M/10)) / 3   (lines 1722-1725); 'ideal' = 1 - 10^(-M/10)")
print("   margin dB   limit (fraction of a word's tones)   ideal energy fraction   ratio")
for m in (1, 2, 3, 6, 10, 13, 16, 20):
    ideal = 1 - 10 ** (-m / 10)
    print(f"   {m:6.0f}      {ideal / 3:8.4f}                            {ideal:8.4f}              1/3")
print()
print("surviving_fraction(word, tone) for one gap, and with a relay cycle (lines 1703-1720):")


def surviving(gap, period, on, word, tone):
    if not gap > 0:
        return 1.0
    if word < max(2 * gap, 8 * period):
        return 0.0
    usable = word - gap - 2 * tone
    if period > 0:
        cycles = math.floor(word / period)
        tail = word - cycles * period
        worst = (cycles - 1) * on + max(0.0, tail - (period - on))
        usable = min(usable, worst - 2 * (cycles + 1) * tone)
    return max(0.0, math.floor(usable / tone) * tone / word)


print("   relay / gap                      word s   tone s   retained f   lost    -10log10(f)")
for name, gap, period, on, word, tone in (
        ("RS-44 10 s", 10, 0, 0, 20.48, 0.016), ("RS-44 10 s", 10, 0, 0, 19.99, 0.016), ("RS-44 10 s", 10, 0, 0, 40.96, 0.016),
        ("RS-44 10 s", 10, 0, 0, 122.88, 1.28), ("RS-44 10 s", 10, 0, 0, 491.52, 1.28), ("RS-44 20 s", 20, 0, 0, 40.96, 0.016),
        ("RS-44 20 s", 20, 0, 0, 122.88, 1.28), ("AO-73 1 s", 1, 0, 0, 3.072, 0.016), ("AO-73 1 s", 1, 0, 0, 20.48, 0.016),
        ("TO-108 2 s on / 5 s off", 5, 7, 2, 14.336, 0.032), ("TO-108 2 s on / 5 s off", 5, 7, 2, 28.672, 0.032),
        ("TO-108 2 s on / 5 s off", 5, 7, 2, 57.344, 0.032), ("TO-108 2 s on / 5 s off", 5, 7, 2, 286.72, 0.16)):
    f = surviving(gap, period, on, word, tone)
    cost = f"{-db(f):6.2f} dB" if f > 0 else "  no fit"
    print(f"   {name:30s}{word:9.3f}{tone:9.3f}{f:11.4f}{1 - f:8.1%}    {cost}")
print("f = 0 means the planner rejects the word (shorter than twice the gap, or than eight relay periods).")
print("The planner's full charge is -10 log10(f) + 5 log10((1 - K/N) / (1 - K/(N f))) (lines 2253-2262);")
print("K depends on the admission cutoff and is not reproduced here. Example of the second term:")
for n, k, f in ((1280, 64, 0.51), (1280, 128, 0.51), (96, 10, 0.896), (96, 10, 0.5)):
    second = 5 * math.log10((1 - k / n) / (1 - k / (n * f)))
    print(f"   N={n:5d} K={k:4d} f={f:5.3f}: first term {-db(f):5.2f} dB, second term {second:5.2f} dB")

section("8. Whole-message view of the present layout: largest single loss covered by a margin of M dB")
print("Share of the MESSAGE that one contiguous loss may cover while every word still keeps 10^(-M/10) of its tones")
print("(energy rule only; the requirement of section 7's second term and acquisition are ignored).")
print("96 tones per word (the 26 December geometry); present group rule with width 7.")
print("   words   groups                M=3 dB   M=6 dB   M=10 dB  M=13 dB   (ideal: 0.499, 0.749, 0.900, 0.950)")
for n in (1, 2, 4, 7, 8, 13, 14, 16, 28, 64, 84):
    own = owner_map(p26, n)
    total = n * 96
    g = p26.groups(n)
    shown = "+".join(map(str, g)) if len(g) <= 6 else "+".join(map(str, g[:2])) + "+..+" + "+".join(map(str, g[-2:]))
    out = []
    for m in (3, 6, 10, 13):
        need = math.ceil(96 * 10 ** (-m / 10) - 1e-9)
        lo, hi = 0, total
        while lo < hi:  # largest span (in slots) such that every word keeps `need` tones at every position
            mid = (lo + hi + 1) // 2
            lost, worst = [0] * n, 0
            for i, word in enumerate(own):
                if i >= mid:
                    lost[own[i - mid]] -= 1
                lost[word] += 1
                if lost[word] > worst:
                    worst = lost[word]
            if 96 - worst >= need:
                lo = mid
            else:
                hi = mid - 1
        out.append(lo / total)
    print(f"   {n:5d}   {shown:20s}" + "".join(f"{v:9.3f}" for v in out))
print("Whole tone slots; a slot touched by the loss counts as lost.")

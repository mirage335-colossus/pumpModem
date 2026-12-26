#!/usr/bin/env python3
"""Measurement analysis (research material; not modem code).

Turns the per-slot line lists written by tone_envelope into a record of
received Matrix tone strength against time for the RS-44 transmission of
26 December 2026, without using the payload or the keyed tone schedule.

Method. The transmission sends one tone per 1.28 s slot on a 31.25 Hz
lattice. The residual frequency error of the Doppler-tracked audio changes
slowly, so consecutive tones share a slowly moving lattice phase (line
frequency modulo 31.25 Hz). That phase is tracked through the whole record
by dynamic programming: the track may move by at most STEP per slot and is
chosen to collect the largest total strength of listed lines lying within
TOL of it. In each slot the strongest listed line within TOL of the track is
taken as the tone. A line that stays at one frequency through three
consecutive slots is treated as a steady carrier from another source and
skipped. Slots with no listed line of at least PRESENT_DB on the track are
reported as "no tone": the tone was weaker than that, weaker than the fifth
strongest line in the band, or absent.

Checks built into the output.
  * Control track: the same test at the tracked phase plus half a lattice
    step (15.625 Hz), where the modem sends nothing. Its count is the rate at
    which lines of other signals pass the test by chance.
  * Two-receiver confirmation: both receivers hear the same tone, so the
    difference between their two line frequencies is the difference of their
    residual tuning errors. It moves slowly and does not depend on the tone
    sent. A slot is confirmed when that difference lies within 3 Hz of its
    running median over 17 slots.
  * A receiver with no signal (West Virginia) run through the same steps.

Scale. Strength is line power over the median power of 0.244 Hz bins in
1000 to 2600 Hz, which lies inside the flat audio passband of all three
recordings. For a steady tone filling the slot, Es/N0 = (that ratio) * ln 2 - 1
(see tone_envelope.cpp). There is no calibrated power scale, and the audio
passed through each receiver's gain control, which changes signal and noise
together and so leaves this ratio unchanged.

Limits. Slot timing rests on network-delayed audio (a few hundred
milliseconds): a tone split between two slots reads lower in both, by the
same amount in every slot. The estimate integrates a whole 1.28 s slot
coherently, so a tone whose frequency moved by more than about 0.4 Hz
within the slot reads lower than its energy. Fades shorter than a slot are
averaged. A slot reported "no tone" has between zero and about PRESENT_DB of
strength; its true depth is unknown.

Run:  python3 -I fade_record.py > fade_record.out.txt
"""
import collections
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
SLOT = 1.28
LATTICE = 31.25
TOL = 1.5          # Hz, half-width of the window around the tracked lattice phase
STEP = 1.0         # Hz, largest change of the lattice phase from one slot to the next
GRID = 0.5         # Hz, resolution of the phase track
WORD_SLOTS = 96
PRESENT_DB = 14.0  # a line this far above the median counts as a received tone
NY_EDGE_HZ = 2700.0  # New York audio is 3 dB down at 2710 Hz and 13 dB down at 2812 Hz (spectrum-W2NDG.txt)
LOOKS = 40         # short looks per placement in the flown profile
# Idealised requirement from ../../calc/word_energy_rule.out.txt: total word energy
# over noise density for a 1e-3 failure with equal-weight energy summation, 1,024 words.
REQUIRED_DB = {96: 20.46, 3200: 26.99}


def load(name, opening_offset):
    """Rows of (slot index from the opening, median dB, [(hz, dB) x 5])."""
    rows = []
    for line in open(os.path.join(HERE, name)):
        if line.startswith('#'):
            continue
        v = [float(x) for x in line.split()]
        k = int(round((v[0] + opening_offset) / SLOT))
        rows.append((k, v[1], [(v[2 + 2 * i], v[3 + 2 * i]) for i in range(5)]))
    return rows


def distance(p, c):
    return abs((p - c + LATTICE / 2) % LATTICE - LATTICE / 2)


def es_n0(db):
    """Tone energy over noise density from a line's dB over the median bin."""
    return max(0.0, 10 ** (db / 10) * math.log(2) - 1)


def db10(x):
    return 10 * math.log10(x) if x > 0 else float('-inf')


def quantile(values, f):
    s = sorted(values)
    return s[min(len(s) - 1, int(f * len(s)))]


def track_phase(slots, usable):
    """Lattice phase per slot maximising the summed strength of lines near it."""
    states = [i * GRID for i in range(int(LATTICE / GRID))]
    reach = int(STEP / GRID)

    def gain(k, c):
        return max([db for hz, db in usable[k] if distance(hz % LATTICE, c) <= TOL] + [0.0])

    score = [gain(slots[0], c) for c in states]
    back = []
    for k in slots[1:]:
        new, choice = [], []
        for i, c in enumerate(states):
            j = max(range(i - reach, i + reach + 1), key=lambda j: score[j % len(states)]) % len(states)
            new.append(score[j] + gain(k, c))
            choice.append(j)
        score = new
        back.append(choice)
    i = max(range(len(states)), key=lambda i: score[i])
    path = [i]
    for choice in reversed(back):
        i = choice[i]
        path.append(i)
    path.reverse()
    return {k: states[i] for k, i in zip(slots, path)}


def word_name(word):
    return "before the data" if word < 0 else (f"word {word + 1}" if word < 4 else "after the data (transmitter off)")


def word_slots(record, word):
    if word < 4:
        return sorted(k for k in record if k // WORD_SLOTS == word)
    return sorted(k for k in record if k >= 4 * WORD_SLOTS)


def runs_of(flags):
    """Lengths of runs of True in a list; None entries are skipped (neither extend nor end a run)."""
    runs, run = [], 0
    for f in flags:
        if f is None:
            continue
        if f:
            run += 1
        else:
            if run:
                runs.append(run)
            run = 0
    if run:
        runs.append(run)
    return runs


def run_text(runs):
    c = collections.Counter(runs)
    return ', '.join(f"{n}: {c[n]}" for n in sorted(c)) if runs else 'none'


def analyse(label, rows):
    by_slot = {k: (med, lines) for k, med, lines in rows}
    # Steady carriers: the same frequency (within 1 Hz) listed in three consecutive slots.
    steady = set()
    for k, (med, lines) in by_slot.items():
        for hz, db in lines:
            if all(any(abs(hz - h2) <= 1.0 for h2, _ in by_slot.get(k + d, (0, []))[1]) for d in (1, 2)):
                for d in (0, 1, 2):
                    steady.add((k + d, round(hz)))

    def is_steady(k, hz):
        return any((k, round(hz) + e) in steady for e in (-1, 0, 1))

    print(f"== {label}: slots {min(by_slot)} to {max(by_slot)} from the opening (slot = {SLOT} s)")
    slots = sorted(by_slot)
    usable = {k: [(hz, db) for hz, db in by_slot[k][1] if not is_steady(k, hz)] for k in slots}
    phase = track_phase(slots, usable)
    record, control = {}, {}
    for k in slots:
        on = [(db, hz) for hz, db in usable[k] if distance(hz % LATTICE, phase[k]) <= TOL]
        record[k] = max(on) if on else None
        off = [db for hz, db in usable[k] if distance(hz % LATTICE, phase[k] + LATTICE / 2) <= TOL]
        control[k] = bool(off) and max(off) >= PRESENT_DB
    for word in range(-1, 5):
        ks = word_slots(record, word)
        if not ks:
            continue
        tones = [record[k][0] if found(record, k) else None for k in ks]
        present = [t for t in tones if t is not None]
        print(f"{word_name(word)}: {len(ks)} slots recorded, tracked lattice phase {phase[ks[0]]:5.1f} to {phase[ks[-1]]:5.1f} Hz")
        print(f"   tone found in {len(present)} of {len(ks)} slots ({100 * len(present) / len(ks):.0f} %); "
              f"control track (no modem tone possible) passed in {sum(control[k] for k in ks)} of {len(ks)}")
        if present:
            print(f"   strength where found, dB over median: 10th percentile {quantile(present, .1):.1f}, "
                  f"median {quantile(present, .5):.1f}, 90th percentile {quantile(present, .9):.1f}, strongest {max(present):.1f}")
        # One character per slot: digits are dB over the median in 3 dB steps from 14 dB; '.' = not found.
        print('   ' + ''.join('.' if t is None else str(min(9, int((t - PRESENT_DB) / 3))) for t in tones))
        runs = runs_of([t is None for t in tones])
        if runs:
            print(f"   runs of slots without a tone (length in slots: count): {run_text(runs)}; longest {max(runs) * SLOT:.1f} s")
    return record


def found(r, k):
    return k in r and r[k] is not None and r[k][0] >= PRESENT_DB


def confirm(a, b):
    """Slots where both receivers show the same tone, and the smoothed frequency difference b - a."""
    common = [k for k in sorted(a) if k in b]
    diff = {k: b[k][1] - a[k][1] for k in common if found(a, k) and found(b, k)}
    confirmed = {}
    for k in diff:
        near = sorted(diff[j] for j in diff if abs(j - k) <= 8)
        if abs(diff[k] - near[len(near) // 2]) <= 3.0:
            confirmed[k] = diff[k]
    keys = sorted(confirmed)

    def smooth(k):
        near = sorted(keys, key=lambda j: abs(j - k))[:9]
        vals = sorted(confirmed[j] for j in near)
        return vals[len(vals) // 2]

    return confirmed, smooth


def energy(record, ks, label, total_slots=WORD_SLOTS):
    """Tone energy over noise density summed over a word's slots, with bounds for slots without a tone."""
    low = sum(es_n0(record[k][0]) for k in ks if found(record, k))
    missing = sum(1 for k in ks if not found(record, k))
    high = low + missing * es_n0(PRESENT_DB)
    note = '' if len(ks) == total_slots else f" (only {len(ks)} of {total_slots} slots were recorded)"
    return low, high, f"   {label}: {db10(low):5.1f} to {db10(high):5.1f} dB{note}"


def fluctuation(record, slots, label):
    """Strength against time over the given slots: spread, slot-to-slot change, dips below the local level."""
    by = {k: record[k][0] for k in slots if found(record, k)}
    values = list(by.values())
    print(f"== {label}: tone found in {len(by)} of {len(slots)} slots")
    print(f"   strength, dB over median bin: 5th percentile {quantile(values, .05):.1f}, 25th {quantile(values, .25):.1f}, "
          f"median {quantile(values, .5):.1f}, 75th {quantile(values, .75):.1f}, 95th {quantile(values, .95):.1f}; "
          f"5th to 95th spans {quantile(values, .95) - quantile(values, .05):.1f} dB")
    steps = sorted(abs(by[k + 1] - by[k]) for k in by if k + 1 in by)
    print(f"   change between consecutive slots (1.28 s apart): median {steps[len(steps) // 2]:.1f} dB, "
          f"90th percentile {steps[int(.9 * len(steps))]:.1f} dB, largest {steps[-1]:.1f} dB")
    local = {}
    for k in slots:
        near = sorted(by[j] for j in by if abs(j - k) <= 12)
        local[k] = near[len(near) // 2] if near else None
    for depth in (3.0, 6.0):
        low = [local[k] is not None and k in by and by[k] <= local[k] - depth for k in slots]
        print(f"   found but at least {depth:.0f} dB below the local median of 25 slots: {sum(low)} of {len(slots)} "
              f"({100 * sum(low) / len(slots):.0f} %); run lengths in slots: {run_text(runs_of(low))}")
    gone = [k not in by for k in slots]
    print(f"   no tone found: {sum(gone)} of {len(slots)} ({100 * sum(gone) / len(slots):.0f} %); "
          f"run lengths in slots: {run_text(runs_of(gone))}")
    detr = {k: by[k] - local[k] for k in by}
    var = sum(v * v for v in detr.values()) / len(detr)
    acs = []
    for lag in (1, 2, 3, 4, 6, 8, 12):
        prod = [detr[k] * detr[k + lag] for k in detr if k + lag in detr]
        acs.append(f"{lag * SLOT:.1f} s: {sum(prod) / len(prod) / var:+.2f}")
    print(f"   standard deviation about the local median: {math.sqrt(var):.1f} dB; autocorrelation at lag " + ', '.join(acs))


if __name__ == '__main__':
    print("Received Matrix tone strength per 1.28 s slot, RS-44, 26 December 2026 (opening 13:35:07.264 UTC)")
    print("Measured from the archived listening recordings; see README.md for method and limits.")
    print("Digits: dB over the median bin in 3 dB steps from 14 dB (0 = 14-17, 1 = 17-20, ...); '.' = no tone found.\n")
    # Both recordings start at 13:35:56 UTC = opening + 48.736 s.
    nm = analyse("KD5OH, Alamogordo, New Mexico", load('KD5OH-lines.txt', 48.736))
    print()
    ny = analyse("W2NDG, Highland, New York", load('W2NDG-lines.txt', 48.736))
    print()
    # West Virginia starts at 13:34:10 UTC = opening - 57.264 s. No Matrix signal was recovered there.
    wv = analyse("Wellsburg, West Virginia (no Matrix signal recovered: a check of the method)", load('WV-lines.txt', -57.264))
    print()

    data = [k for k in sorted(nm) if k in ny and k < 4 * WORD_SLOTS]
    confirmed, smooth = confirm(nm, ny)
    in_data = sorted(k for k in confirmed if k < 4 * WORD_SLOTS)

    print("== Tone frequencies and the New York audio passband")
    hz = [nm[k][1] for k in data if found(nm, k)]
    positions = {round((nm[k][1] - smooth(k) * 0) / LATTICE) for k in in_data}
    print(f"   New Mexico tone frequencies in the audio: {min(hz):.0f} to {max(hz):.0f} Hz "
          f"({len(positions)} distinct lattice positions among {len(in_data)} confirmed slots)")
    print(f"   New York minus New Mexico line frequency where confirmed: {min(confirmed.values()):.1f} to {max(confirmed.values()):.1f} Hz")
    print(f"   A slot is 'inside the New York passband' when the New Mexico tone frequency plus the local difference is below {NY_EDGE_HZ:.0f} Hz.")
    inside = {k: nm[k][1] + smooth(k) < NY_EDGE_HZ for k in data if found(nm, k)}
    print("   New York found the tone, by tone frequency at New Mexico (slots of words 1 to 4 where New Mexico found one):")
    bands = collections.defaultdict(lambda: [0, 0])
    for k in inside:
        if k < WORD_SLOTS:
            continue          # New York had no signal during word 1
        band = int(nm[k][1] // 150) * 150
        bands[band][0] += 1
        bands[band][1] += found(ny, k)
    for band in sorted(bands):
        n, hit = bands[band]
        print(f"      {band:4d}-{band + 150:4d} Hz: {hit:3d} of {n:3d} ({100 * hit / n:3.0f} %)")
    out = [k for k in inside if not inside[k] and k >= WORD_SLOTS]
    print(f"   words 2 to 4: {len(out)} slots with the tone above the New York passband edge; New York found {sum(found(ny, k) for k in out)} of them")
    print("   New Mexico median strength by tone frequency, words 2 and 3 (a check for gain ripple across the band):")
    by_band = collections.defaultdict(list)
    for k in data:
        if WORD_SLOTS <= k < 3 * WORD_SLOTS and found(nm, k):
            by_band[int(nm[k][1] // 300) * 300].append(nm[k][0])
    for band in sorted(by_band):
        print(f"      {band:4d}-{band + 300:4d} Hz: median {quantile(by_band[band], .5):.1f} dB over {len(by_band[band])} slots")
    print()

    print("== New Mexico against New York, words 2 to 4, slots inside the New York passband where New Mexico found the tone")
    for word in (1, 2, 3):
        ks = [k for k in inside if inside[k] and k // WORD_SLOTS == word]
        hits = [found(ny, k) for k in ks]
        gaps = runs_of([None if k not in inside or not inside[k] else not found(ny, k)
                        for k in range(word * WORD_SLOTS, (word + 1) * WORD_SLOTS)])
        print(f"   word {word + 1}: New York found {sum(hits)} of {len(ks)} ({100 * sum(hits) / len(ks):.0f} %); "
              f"runs of New York misses in slots (other slots skipped): {run_text(gaps)}")
    both = [k for k in in_data if k >= WORD_SLOTS]
    pairs = [(nm[k][0], ny[k][0]) for k in both]
    ma, mb = sum(p[0] for p in pairs) / len(pairs), sum(p[1] for p in pairs) / len(pairs)
    cov = sum((p[0] - ma) * (p[1] - mb) for p in pairs)
    va, vb = sum((p[0] - ma) ** 2 for p in pairs), sum((p[1] - mb) ** 2 for p in pairs)
    print(f"   same tone confirmed at both receivers in {len(both)} slots; mean strength New Mexico {ma:.1f} dB, New York {mb:.1f} dB")
    print(f"   correlation of the two strengths in dB over those slots: {cov / math.sqrt(va * vb):.2f}")
    print()

    print("== Slow change: blocks of 16 slots (20.48 s) from the opening")
    print("   block start s | New Mexico found/recorded, median dB | New York found/inside passband, median dB")
    for block in range(0, 4 * WORD_SLOTS // 16 + 1):
        ks = [k for k in range(block * 16, block * 16 + 16) if k in nm]
        if not ks:
            continue
        a = [nm[k][0] for k in ks if found(nm, k)]
        kb = [k for k in ks if k in ny and (k not in inside or inside[k])]
        b = [ny[k][0] for k in kb if found(ny, k)]
        ta = f"{len(a):2d}/{len(ks):2d}  {quantile(a, .5):5.1f}" if a else f"{len(a):2d}/{len(ks):2d}      -"
        tb = f"{len(b):2d}/{len(kb):2d}  {quantile(b, .5):5.1f}" if b else f"{len(b):2d}/{len(kb):2d}      -"
        mark = '  <- word boundary' if block % 6 == 0 else ''
        print(f"   {block * 16 * SLOT:8.2f}     | {ta}                     | {tb}{mark}")
    print("   (New York's denominator leaves out slots whose tone lay above its audio passband; where New Mexico found no tone")
    print("    the slot is kept, because the tone frequency is then unknown.)")
    print()

    print("== Tone energy summed over each word, relative to the noise density (Es/N0 summed over slots)")
    print("   Lower figure: slots with a found tone only. Upper figure: adds every other recorded slot at the 14 dB detection floor.")
    table = {}
    for name, rec in (("New Mexico", nm), ("New York", ny)):
        for word in range(4):
            ks = word_slots(rec, word)
            low, high, text = energy(rec, ks, f"{name}, word {word + 1}")
            table[(name, word)] = (low, high)
            print(text)
    best = max(v[0] for v in table.values())
    print(f"   strongest word: {db10(best):.1f} dB. Each word below it by (lower to upper bound):")
    for (name, word), (low, high) in table.items():
        print(f"      {name}, word {word + 1}: {db10(best) - db10(high):4.1f} to {db10(best) - db10(low):4.1f} dB")
    print("   If the same received energy had been shared evenly among the four words (what a whole-message interleaver aims at):")
    for name in ("New Mexico", "New York"):
        low = sum(table[(name, w)][0] for w in range(4)) / 4
        high = sum(table[(name, w)][1] for w in range(4)) / 4
        weakest = min(range(4), key=lambda w: table[(name, w)][0])
        print(f"      {name}: {db10(low):.1f} to {db10(high):.1f} dB per word; its weakest word as flown had "
              f"{db10(table[(name, weakest)][0]):.1f} to {db10(table[(name, weakest)][1]):.1f} dB (word {weakest + 1})")
    print("      (Arithmetic on the measured energies only. The 39 unrecorded slots of word 1 are counted as nothing received.)")
    print("   For scale only: the idealised equal-weight energy detector of ../../calc needs "
          f"{REQUIRED_DB[96]:.2f} dB with one energy per tone (96 per word)")
    print(f"   and {REQUIRED_DB[3200]:.2f} dB with 3,200 energies per word; the flown profile takes {LOOKS} looks per tone "
          f"({WORD_SLOTS * LOOKS} energies per word).")
    print("   The real scorer normalises and limits its energies, so these two figures are not its thresholds.")
    print()

    fluctuation(nm, list(range(WORD_SLOTS, 3 * WORD_SLOTS)), "New Mexico, words 2 and 3 (tone found in nearly every slot)")
    print()
    fluctuation(nm, [k for k in word_slots(nm, 0)], "New Mexico, recorded part of word 1")
    print()
    fluctuation(nm, list(range(3 * WORD_SLOTS, 4 * WORD_SLOTS)), "New Mexico, word 4")
    print()
    ny_in = [k for k in range(WORD_SLOTS, 4 * WORD_SLOTS) if k in inside and inside[k]]
    fluctuation(ny, ny_in, "New York, words 2 to 4, slots inside its passband where New Mexico found the tone")
    print()
    fluctuation(nm, ny_in, "New Mexico, the same slots")

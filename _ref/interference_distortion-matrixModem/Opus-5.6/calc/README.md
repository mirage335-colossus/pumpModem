# Calculations

27 December 2026 · Opus 5.6 · **theoretical values with stated assumptions, not
modem results.** They bound and explain; they do not qualify any implementation

| Program | Output | What it gives |
|---|---|---|
| [line_budget.py](line_budget.py) | [out](line_budget.out.txt) | Closed forms: sensitivity lost to one line, self-suppression by a reference, memory against drift, cost of erased positions, leakage |
| [candidate_chains.cpp](candidate_chains.cpp) | [comparison](candidate_chains.out.txt), [held tones](candidate_chains.holds.out.txt) | Eight simple receivers against twelve kinds of interference, at up to four tone lengths |

Each review also has its own script in [reviews/scripts](../reviews/scripts/).

```bash
python3 -I _ref/interference_distortion-matrixModem/Opus-5.6/calc/line_budget.py
```

```bash
g++ -O3 -march=native -ffast-math -std=c++20 -o /tmp/chains _ref/interference_distortion-matrixModem/Opus-5.6/calc/candidate_chains.cpp
```

```bash
/tmp/chains 3 6
```

Arguments are trials, threads, then optionally one tone length (0 to 3) or
`holds`. The saved comparison used 3 trials for lengths 0 to 2 and 2 trials for
length 3, one process per length. It takes several minutes.

## What the chain comparison assumes

- Known start time and frequency, white noise, one stated interferer, no fading.
- 32 positions 62.5 Hz apart. The score has the same form as the modem's, with a
  fixed cutoff of 9.
- One simple, untuned version of each idea. Another version could do better or
  worse.
- The interferer's motion is **known** to the gate in the sliding case.
- Medians of 3 trials (2 for the longest tones), so differences under about 0.5 dB mean little.

| Column | Meaning |
|---|---|
| raw | Untapered looks added up |
| unit | The same, each look first scaled to unit power, as the modem does |
| zclip | Each tone energy limited to ±4 robust units of its row |
| taper+z | Tapered, half-overlapped looks, then the same limit |
| whiten | Each frequency divided by its own average over the last 2 s |
| gate | Frequencies that stood out over the last 8 s are removed |
| gate+z | Gate, then the limit |
| all | Sample limiter, gate, tapered looks and limit |

## What it shows

1. **Per-look scaling deals with sparse pulses and not with lines.** Pulses of
   40 dB cost 31 dB without it and under 1 dB with it. A line costs the same with
   or without.
2. **Pulses and a line together defeat both.** Per-look scaling then loses 23 to
   29 dB, because the line dominates the scaling.
3. **Whitening and gating handle clean lines, wide lines of moderate strength
   and many lines**, usually to within 1 to 4 dB for tones up to 1.28 s and lines
   up to 57 dB-Hz. At 77 dB-Hz they left 11 to 14 dB.
4. **A strong wide line defeats everything tried.** The best loss at 57 dB-Hz
   and 25 Hz width was 8 to 9 dB.
5. **The cell limit needs clean neighbours.** It fails when several leaking lines
   contaminate the row it takes its scale from.
6. **Held tones are the danger.** With an 8 s memory the gate left tones up to
   1.28 s untouched. With 10 s tones it cut the score from 27 to 15 at 14 dB-Hz,
   and whitening cut it to 8, below the cutoff.

**Reading the 10 s rows.** The comparison finds one threshold by bisection, which
assumes that a stronger signal always decodes. A gate breaks that: it can pass a
weak held tone, delete a stronger one and pass a very strong one. Use the
[held-tone table](candidate_chains.holds.out.txt) for that length.

# What theory and the literature support

27 December 2026 · research note · Opus 5.6 · summary of the reviews on
[robust detection](reviews/review-robust-detection.md) and on
[narrowband suppression](reviews/review-narrowband-suppression.md), which hold
the sources and derivations

## The short answer

- **A plain energy sum has no protection against one strong unrelated line.**
  This is a property of the sum, in exact arithmetic.
- **Almost all of the loss is recoverable in theory**, because a line occupies
  few cells.
- **No one rule is best for every interferer.** Rules that work along time
  handle steady lines. Rules that work across frequency handle bursts. A bound
  on each cell helps with both.
- **Some interference cannot be filtered by anyone**: an even rise of the noise,
  or a signal that behaves exactly like the wanted one.

## How much can be recovered

Loss of sensitivity for a long energy sum, with a steady tone 25 dB above the
noise in some cells `[derived; weak signal, many cells]`:

| Rule for each cell | Clean input | 1 of 64 hit | 4 of 64 | 16 of 64 |
|---|---:|---:|---:|---:|
| Plain energy sum | 0 | **16.0** | 18.9 | 21.4 |
| Limit at 3 times the mean noise | 0.19 | 0.42 | 1.0 | 2.8 |
| Rank | 0.62 | 0.76 | 1.2 | 3.1 |
| Logarithm | 1.08 | 1.8 | 3.2 | 6.0 |
| One bit | 0.94 | 1.1 | 1.5 | 2.6 |
| Hit cells known and given almost no weight | 0 | **0.03** | 0.14 | 0.62 |

Two readings matter:

- **A simple limit on each cell recovers nearly everything** without knowing
  what the interferer is, for 0.2 dB on clean input.
- **Knowing which cells are hit recovers slightly more and costs nothing clean.**
  Both can be used together.

**Weak interference is the harder case.** Near the noise level and in a tenth or more
of the cells, every rule that must guess loses 1 to 3 dB, because it cannot tell
which cells are hit.

These figures treat each look's cell separately with no leakage. This pass's
[own calculation](calc/README.md) shows a limit alone doing much worse once tones
last many looks and lines leak, because the line then raises several positions in
every row.

## Which axis to normalise along

| Interference | Across positions, within one look | Over time, within one position | Limit on each cell |
|---|---|---|---|
| Steady line | No help | **Helps** | Helps |
| Broadband burst | **Helps** | No help | Helps partly |
| Line that slides quickly | Little help | Little, unless followed | **Helps** |
| Even rise of the noise | Not needed | Not needed | No gain |

The hopping literature praises receivers that normalise each row by itself. It
assumes that only some hops are jammed. A line present in **every** row scales
every row alike and changes nothing. The modem's per-look scaling is of this
kind: it handles pulses and does nothing for a steady line, as
[measured](50-field-evidence.md#pulses).

## Leakage, tapers and where to put them

- An untapered line 25 dB above one bin's noise raises 12 of 256 bins above the
  noise. A Hann taper holds that to 4.
- A taper **inside** the detector costs 1.8 dB on a single look, or about 0.4 dB
  if half-overlapped looks are added.
- A **separate filter** made of overlapped, tapered blocks returns a clean input
  unchanged. The detector then keeps its untapered looks. This is why a separate
  front stage is attractive.

## Weighting by the inverse spectrum

Dividing each frequency by its own noise power is the best supported principle.
It is the optimum linear filter for a known signal in Gaussian noise of known
spectrum. No threshold or list is needed. Its limits in practice:

1. **The estimate must not contain the wanted tone.** A tone that fills a third
   of its own reference loses 5 dB if it is 10 dB above the noise in that bin,
   and 12 dB at 20 dB. The JO-97 tone filled about a sixth of its reference; the
   same model gives 5 to 8 dB for tones of 15 to 20 dB, which is consistent with the
   6 dB of contrast its filter cost.
2. **The estimate must rest on many looks.** Scoring 60 looks against a
   reference of 60 lost 1.5 to 1.9 dB on clean noise in one simulation. Against
   600 it lost 0.1 to 0.5 dB.
3. **It must be tapered first**, or it divides by the leakage too.

A **median over time** is only mildly raised by anything present for less than half
the window: 0.2 dB at 1/32 of the time, 1.5 dB at a fifth and 4.1 dB at two fifths. It
therefore sees a line and not a hopped tone, which is the wanted behaviour. It
misses a line keyed on for less than half the time.

## Subtracting a line

Subtraction can keep the cell in which the line sits. Its depth depends on how
well the line keeps its phase:

- A drift of 17 Hz/s that is not modelled limits the fit to 0.09 s for a 30 dB
  depth.
- For 20 dB of depth the phase may wander by at most 0.1 radian during the fit.

**The New Mexico line fails this test.** It forgets its phase within 16 to 32 ms
([field evidence](50-field-evidence.md#the-lines)). The narrower Fort Worth lines
lose half their coherence in 0.06 to 0.13 s, so they would allow little depth
either. Cleaner lines elsewhere may.

With 32 positions there is little to gain in any case: erasing one position costs
about 0.07 dB, **if the erased cells are scored as average noise**. Scored as zero
they cost about 0.6 dB, because words then differ in how many zeros they hold. Subtraction becomes interesting for profiles with 2 to 4
positions, for many lines at once, and for mains combs, where the other teeth
of the comb provide independent evidence.

## False alarms can be held exactly

The wanted positions are keyed. Given the received energies, a wrong key is a
random draw of positions, so the chance that a wrong word reaches a score can be
computed from the received data itself, whatever the interference looks like.
The modem already does a form of this in its tail check. In one simulated case
the ordinary Gaussian cutoff was wrong by a factor of 350.

**This protects against wrong words. It does not restore lost sensitivity.**

## What no filter can do

| Situation | Why |
|---|---|
| An even rise of the noise: VDSL, the Sun, a raised town noise floor | Nothing distinguishes it from the noise it adds to |
| A signal with the wanted signal's structure and key | Identical under every test |
| Unpredictable interference in the same cells at the same time | Those cells are lost; only redundancy helps |
| Radio overload, clipping or gain control that has already changed the audio | The information was altered before the modem |
| A line on the position of a tone held for the whole reference | Both are steady lines. Only prior knowledge separates them |

A related limit applies to **quiet detection**. If the noise level is known only
to ±0.1 dB, a test of absolute energy cannot see signals below about −13 dB,
however long it averages. Comparing keyed positions with one another avoids that
limit. Deciding that a channel is quiet does not avoid it entirely.

## Contradictions in the literature

- Tones are up to 6.2 dB worse than partial-band noise at 32 positions in one
  analysis (Levitt), and nearly equal in another once coding and a ratio test
  are used (Viterbi).
- The "locally optimum" detector is best for vanishing signals only. A simple
  limiter beat it at higher signal levels in an NTIA study.
- Published thresholds for clipping and ratio tests assume tones far above the
  noise. **They should not be copied** into a modem whose tones are below it.
- Most decibel figures for frequency excision come from spread-spectrum signals.
  They do not transfer directly to hopped tones.

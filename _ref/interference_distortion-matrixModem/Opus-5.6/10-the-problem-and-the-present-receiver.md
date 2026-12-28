# The problem and the present receiver

27 December 2026 · research note · Opus 5.6

## What was asked

The operator's words, from the request for this pass:

> Although quiet channel is a good assumption, live Matrix Modem FSK
> satellite testing has had to use additional filtering without which the
> standard Matrix Modem FSK decoder apparently cannot receive with good
> sensitivity.
>
> That may have something to do with overwhelming lower precision
> arithmetic, or other issues. Lower precision arithmetic compatibility is
> generally good, so the solution should not be to throw that out.
>
> Such interference however, is not a comparable strength Matrix Modem FSK
> signal, but was easily distinguishable as irrelevant: bright high
> amplitude, possibly a steady carrier, definitely not at the expected FSK
> rate/spacing, etc.
>
> A truly all-purpose filter to automatically remove such noise before more
> sensitive, computationally intense processing, seems plausible, and would
> be very beneficial.

As a test, that becomes five requirements:

1. **Automatic.** No operator names a frequency, a level or a type of
   interference.
2. **General.** It covers natural noise, birdies from the radio itself, power
   supplies and lighting, and other users, alone and together.
3. **Harmless on a quiet channel.** A quiet channel remains the normal case,
   so the cost there must be close to zero.
4. **Early.** It runs once per audio stream, before the search multiplies the
   work by every frequency, time and clock hypothesis.
5. **Friendly to low precision.** It should make INT8, FP8, FP16 and tensor
   routes easier to use, not replace them.

A sixth follows from how the modem ends a message. **It must not make removed
signal look like silence** ([below](#completion-can-mistake-removal-for-quiet)).

## What the receiver does today

Read from source at commit `5d4f09ea`. The [repository
review](reviews/review-repository-and-other-signals.md#2-every-conditioning-step-on-the-matrix-receive-path)
gives file and line for each step.

**Nothing between the sound card and the first transform removes a line, an
impulse or a coloured floor.** Later stages have partial protection, and which
one applies depends on the search geometry, not on the interference:

| Route | Protection | What gets through |
|---|---|---|
| Coded MFSK, every profile | Each 16 or 32 ms look is scaled to the same total power | Lines. The scaling cannot tell a line from noise |
| Frequency hopping | Also drops a look that is 40 dB above normal, unless one bin holds much of it | Any steady line; any burst below 40 dB |
| Coherent symbols, fixed dial, up to 10 looks | `Background`: divides each position by its own past mean | The first three symbols; lines that slide |
| Noncoherent satellite, at least 20 looks **and** six frequency windows | `SatelliteFloor`: per-bin running mean and spread, limited scores | The full-width window is always untreated |
| **Every other noncoherent profile** | None beyond the scaling | **All spectral interference** |
| General cells, not coded MFSK | Median floor; power capped at 8 times the floor | A steady line still adds up to 8 times the floor |
| Long holds | The same cap, then each bin's mean over the word is subtracted | A line that slides |
| Below 9 kHz | Clipping, local shoulders as a noise reference, a tail check | A line on the wanted position for the whole hold |

The live satellite profiles fell in the unprotected row: TO-108 has 4 looks
per tone, SO-131 has 10, and JO-97 has 20 looks but was replayed with one
frequency window.

**That gate mattered for the live JO-97 message.** Replayed here with six windows
and tracking, after the field study's offline centring and timing, the present
receiver decodes it with no added filter
([evidence](50-field-evidence.md#the-live-jo-97-message)).

## How one line spoils a word

For each tone the coded MFSK receiver sums look energies at every position. It
centres that row on its mean, adds the wanted positions of all tones, and
divides by the square root of the **summed** row variances
([`coded_mfsk.hpp`](../../../src/matrix/coded_mfsk.hpp)).

A line sits in one position of every row. The wanted tones usually do not land
on it, so it adds little to the sum. But it makes the variance of every row
far larger, so the divisor grows and the score falls. For P positions, K looks
per tone and a line whose power is I times the noise in one look:

    loss = 5 log10( 1 + 2 I/P + K I² (P−1)/P² )   dB          [derived]

This is a textbook result in another form
([robust detection review, equation 8](reviews/review-robust-detection.md)).
It has four consequences:

- **Precision does not appear in it.** Exact arithmetic loses the same amount.
- **Longer tones are hurt more**, because the line adds up over K looks just
  as the wanted tone does.
- **Above roughly 25 to 30 dB-Hz, each decibel of line costs a decibel of
  sensitivity.**
- **The information is still there.** The line occupies one position in 32.
  A receiver that ignored it would lose about 0.07 dB.

[The native receiver matches it](50-field-evidence.md#the-native-receiver-beside-real-interference).
For synthetic lines the two agree within about 1 dB. The recorded New Mexico line
beside TO-108 is wide, so its strength depends on the width counted: 35 dB-Hz
within ±30 Hz in the census, 39 within ±60 Hz. The formula then gives 16 to 20 dB
for 20 looks and 12 to 16.5 dB for 4. The modem needed 18.0 and 14.3 dB more than
in white noise.

Two smaller mechanisms add to this:

- **Leakage.** Looks are untapered. A line's sidelobes fall slowly, so a
  37 dB-Hz line can exceed the noise up to about 180 Hz away, and a 60 dB-Hz
  line across the whole passband
  ([calculation 5](calc/line_budget.out.txt)).
- **A wide search aperture.** With one frequency window the receiver adds
  energy across the full search radius, ±435 Hz in the JO-97 replay. It
  collects more noise and more of the line.

## What this means for "low precision"

The recorded losses are not explained by arithmetic. The replays ran in FP32,
which needs a line about 130 dB above the noise in the sampled band before its
rounding matters. The JO-97 line was near 0 dB on that scale. Even INT4 samples
would have lost only 0.1 to 0.2 dB there
([precision review](reviews/review-low-precision-and-interference.md)).

The operator's instinct still holds in two ways:

- Stronger interference does overwhelm short formats, at predictable levels
  ([note 75](75-low-precision-arithmetic.md)).
- The same early conditioning solves both problems. Low precision is then an
  additional reason for an early filter, not a casualty of it.

## Completion can mistake removal for quiet

The modem ends a message when enough consecutive slots score as quiet. A slot
is quiet when it has a finite score at or below its cutoff. No interference
level is consulted. Three failures follow:

- A line that masks DATA makes quiet slots. In the RS-44 replay a real word was
  scored quiet at 3.96 until the audio was filtered.
- Time that a blanker sets to zero has no variance, scores zero and also counts
  as quiet.
- A filter that removes the wanted tone does the same.

Any conditioning stage therefore needs a way to report how much it removed. No
such path exists today. Whether the right response is an erasure, a held
decision or something else is open.

## Corrections to this pass's own brief

The [brief](reviews/research-brief.md) is kept as it was sent to the
reviewers. These statements in it were wrong or too strong:

| In the brief | Correct |
|---|---|
| Rows are centred and scaled by their own variance | Rows are centred. The **total** is divided by the root of the summed variances |
| Scaling a look to unit power lowers the gain on the wanted tone and so hurts | True but harmless for a steady line, since noise falls equally. It matters for bursts and for fixed numeric scales |
| Filtering and retuning were both needed on JO-97 | Retuning was the same in every paired run there. Filtering alone made the difference |
| TO-108 went from 0/6 to 6/6 | Only at one alignment. A second gave 0/4 to 1/4 |
| Attenuation recovered RS-44 | Retuning by 406.25 Hz recovered words 2 and 3. Attenuation added word 4 |
| A steady narrow line | The New Mexico line is steady on average but 20 to 30 Hz wide |
| Persistence separates interference from a hopped tone | Only when the memory is much longer than a tone |

One maintained document also needs care. `docs/matrix-modem.md:3149-3154`
describes per-look scaling as if it applied only under hopping. The source
scales every coded MFSK look. This pass was asked not to edit `docs/`.

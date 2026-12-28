# What other fields do

27 December 2026 · research note · Opus 5.6 · summary of the
[fielded-practice review](reviews/review-fielded-automatic-mitigation.md), which
numbers its sources and says how each was read

## The short answer

**No field examined uses one operation that removes everything.** Radio
astronomy, SETI, pulsar searches, gravitational-wave detectors, seismology and
amateur weak-signal software all use several stages, each aimed at one kind of
structure, and keep a consistency test at the end.

So an all-purpose **front end** is realistic: one automatic component, always
on, with no settings. An all-purpose **single operation** is not supported by
this evidence.

## Lessons that carry over

| Lesson | Evidence |
|---|---|
| **Use a property the wanted signal cannot have, not strength** | Pulsar searches reject what is not dispersed. SETI rejects what does not drift or appears off-source |
| **Look for a steady line in the frame where it is steady** | Continuous gravitational-wave searches look for artifacts with Doppler correction switched off |
| **Removal is cheap in good data** | 1.8 to 3.2% of data flagged at LOFAR, of which 0.5 to 0.6% would be flagged even in clean data; up to 6% elsewhere. About 20% of bandwidth at CHIME. 40% at one LOFAR station beside an electric fence |
| **Robust estimates fail near half contamination** | Median methods assume that most reference cells are clean. The IQRM authors saw that fail in real data |
| **Lines and pulses interfere with each other's removal** | A line hides pulses from a blanker. Blanking a line spreads it. Three fields separate the lines first, only to **decide** where pulses are |
| **Bound a value rather than delete it** | Satellite navigation limits amplitude and keeps phase. Loss on clean data at most 1.05 dB for coherent sums |
| **Rescale the final score by its local spread** | Raised LIGO's searched volume by at least 15% |
| **A better-looking display is not a better receiver** | Two amateur tests found that noise reduction raised the reported signal-to-noise ratio and left the decoding threshold unchanged |

## Linrad, the closest complete design

Linrad is an amateur receiver for weak narrow signals, mainly moonbounce. It
finds strong lines, routes them **around** the pulse blanker, blanks what is
left, adds the parts together and then searches for lines again. It is told where the
wanted signal is and leaves that passband alone; an automatic filter for this modem
has no such help. Its author
published the failures as well as the successes:

- **It can lock into a wrong state.** With the line threshold too low, part of
  the noise is treated as a line and is no longer blanked. The clicks then keep
  it above the threshold. Any detector whose own artifacts feed its reference
  can do this.
- Without line separation, each blanked pulse keys every strong signal and
  spreads it.
- With a threshold set too low, 47% of samples were cleared while the display
  still looked good.
- It needed 20 kHz of bandwidth or more to resolve one power-line pulse train.
  At 5 kHz, blanking would have cost about half the signal. **Audio from a
  sideband receiver has about 3 kHz.**

## Methods that do not transfer well

- **Spectral kurtosis as the main test.** It cannot see a constant tone present
  for half the averaging time, however strong. It also flags a strong hopped
  wanted tone.
- **A fixed list of bad frequencies.** Every field recomputes it, and retuning
  moves lines in the audio.
- **A smooth baseline fit.** WSJT-X uses one. It removes slopes and leaves
  lines.
- **A blanker with a quota**, which deletes a set share of samples even from
  quiet data.
- **The on-source/off-source comparison** that decides most of SETI. One
  receiver has no second beam.

## How they test

Every field that settled such a question did it the same way: **inject known
signals into real recordings, at random frequency and time, and score the
same data for signals that were not sent.** In one SETI study, injection of
10,000 signals showed that an imitation of a widely used search method recovered
5.7% of them, against 94.0% for the authors' own.

The modem has a ready equivalent of the off-source test: decode the same
recording with a schedule that was not transmitted.

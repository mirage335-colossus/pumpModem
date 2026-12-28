# Possible implementations

27 December 2026 · research note · Opus 5.6

> **Nothing here has been built into the modem.** These are options drawn from
> the evidence so far. They are not proven, not ranked for good and not
> complete. **Better implementations may well exist.** Five small filters were run
> in front of the native receiver, on a few recordings and synthetic cases. The
> rest is calculation and published practice.

## What the evidence favours at present

An all-purpose front end looks **plausible** as one automatic component with
several small stages, not as one operation:

1. Limit isolated pulses in time, in the widest band available.
2. Find lines from the past, over a time much longer than a tone, in the
   receiver's own frequency frame.
3. Reduce those lines with tapered, overlapped blocks that return a clean input
   unchanged.
4. Correct Doppler, project and search as now.
5. Limit what any single cell can add to a score.
6. Tell the later stages how much was removed.

**The weakest link in that argument** is that no version of the whole chain has
run in the native receiver on real interference. Its parts have been tested
separately and unevenly.

## Measures that need no new filter

**These deserve attention first.** They use code that exists, and one of them
already recovers the live JO-97 message, once that is centred offline.

### A. Search with narrower windows

The one-window search needed about 4 dB more than six windows in white noise,
and failed half the time beside the New Mexico line.

- **For:** measured on the native receiver. It is also what allows option B to run.
- **Against:** the project already tried widening its use and found that it
  changed other automatic plans and displaced a useful hopping case. Six
  windows also cost more work.
- **By itself it is not enough.** With six windows but no background estimate, the
  live JO-97 message still failed.

### B. Let the existing estimate run more often

`SatelliteFloor` turned a 32.0 dB-Hz requirement into 15.5 beside the New Mexico
line. With six windows it
[decoded the live JO-97 message](50-field-evidence.md#the-live-jo-97-message) with
no other filter, after offline centring. It is closed to profiles with fewer than 20 looks per tone or
one window.

- **For:** already in the tree and tested, with little running cost in the
  project's own measurements. Also recovered three RS-44 words.
- **Against:** its reference holds two tones, so it can suppress a wanted tone.
  It works in the corrected frame, where fixed lines slide. It left 3.8 dB at
  Fort Worth, lost its grip above about 40 dB-Hz and never treats the full-width
  window.
- **Unknown:** its behaviour with 4 or 10 looks, and what the "20 looks" rule was
  protecting.

### C. Limit each cell before summing

Clip each tone energy at a few robust units above the row's middle. In theory
this costs 0.2 dB clean and limits the harm of any interferer that hits few cells,
**without knowing what it is**. The calculation below is less kind to it.

- **For:** the most general measure found, since it needs no pattern in time or
  frequency. It cut the loss from a keyed line from 19 to 5 dB. Chirps and other
  stations were not calculated.
- **Against:** weak alone. With untapered looks it left 5 to 8 dB from a 37 dB-Hz line
  and over 20 dB at 57 ([calculation](calc/README.md)). With several leaking
  lines it recovered nothing, because the row's own middle was contaminated.
- **Moderate interference stays hard.** Near the noise level and in a tenth or more
  of the cells, every rule that must guess loses 1 to 3 dB in theory.
- **Unknown:** its effect on the cutoffs, on strong wanted signals and on GPU
  scoring cost, since it needs a robust scale for each row.

## Front-stage options

All run once per audio stream. A 512-point overlapped transform and its inverse
take about 1.4 to 2.9 million operations a second, which is small beside the
search.

### D. Weight by the past spectrum

Divide each frequency by its own recent average, as the JO-97 record did.

- **For:** best supported by theory; handles any number of lines and a sloping
  floor; no threshold; recovered a live message.
- **Against:** it lowers the wanted tone when the tone fills part of the
  reference. In the calculation it cost 1.5 dB on clean noise with 1.28 s tones
  and a 2 s memory, where the gate cost nothing. It recovered the tone in none of 21
  windows where the line crossed it.
- **Detail that matters:** for summed energies, dividing once by the noise is not
  the best weight. Badly hit cells should count for less still, or be replaced by
  the *average* noise score. Setting them to zero costs about 0.6 dB
  ([theory](70-what-theory-supports.md#subtracting-a-line)).
- **Conditions:** past-only reference, several times longer than a tone, with a
  guard as long as a tone, and switched off when nothing is found.

### E. Gate persistent lines only

Mark a frequency when its **median over many tones** stands well above its
neighbours, and attenuate only there.

- **For:** no measured cost on clean noise. Works in the calculation for clean,
  sliding (with known motion) and multiple lines.
- **Against:** the version tried left 3 to 4.5 dB at New Mexico because the
  line's skirts reach past the gate. It ignores lines keyed for less than half the
  time. Hard edges can flicker, and Linrad's author describes a detector that locks into a
  wrong state.
- **Likely improvement, untested:** combine D and E: bypass unless a persistent
  line is found, then weight smoothly over the line and its skirts.

### F. Work in the frame where the line is steady

Estimate lines at fixed receiver frequency, using the dial record, and correct
Doppler afterwards.

- **For:** agreed by theory, by gravitational-wave practice and by the JO-97
  notch, which followed one radio frequency. It turns a 17 Hz/s chirp into a
  steady line and permits a long memory.
- **Against:** interference carried by the satellite is steady in the other
  frame. Audio birdies are steady in a third. Dial steps must be known in time.
- **Unknown:** whether looking in two frames is worth its cost.

### G. Limit or replace pulses first

Hold sample magnitudes to a few times the running median.

- **For:** cheap, bounded loss on clean noise, and it makes the line stage work
  when pulses are present.
- **Against:** harmful to a weak tone when a steady line dominates the
  audio: up to 6 dB, plus a mirror image. It must therefore use a level that ignores lines
  or act on audio with the lines set aside. In 3 kHz audio, pulses are
  already stretched.
- **Note:** the present per-look scaling already handled the one pulse pattern
  tried. The need for this stage on this modem is **not** shown.

### H. Subtract lines

Fit each line's phase and remove it.

- **For:** keeps the cell the line sits in, which matters with 2 or 4 positions,
  and suits mains combs.
- **Against:** fails for jittery lines such as New Mexico's. Deletes long holds.
- **Status:** for special cases, after a line's stability is measured.

### I. Taper the detector's own looks

- **For:** in the calculation, tapered looks plus a cell limit held a clean
  57 dB-Hz line to 1.4 to 1.7 dB with no line detector at all. With tone timing
  known, tapered overlapped looks were also slightly **better** on clean noise.
- **Against:** it touches the core detector, its timing search, its cutoffs and
  all GPU routes. A wide line or many lines defeated it. A single look per tone
  would lose about 1.8 dB.

### J. Learned filters

A trained separator could, in principle, find structure that these rules miss.
Radio astronomy uses learned flaggers. No evidence was found for one that
protects a signal below the noise, or that keeps working on interference unlike
its training set. The risk of quietly deleting the wanted signal is high.
Not ruled out; not supported here.

## How the options compare in the calculation

Idealised: known timing and frequency, white noise plus the named interference,
one simple tuning for each. Extra signal needed, in dB, relative to an untreated
receiver in clean noise. 320 ms tones. ">" means more than 36 dB.
[Full tables](calc/candidate_chains.out.txt) · [assumptions and
columns](calc/README.md#what-the-chain-comparison-assumes).

Columns: *raw* adds up looks; *unit* scales each look to unit power first, as the
modem does; *zclip* is option C; *taper+z* is options I and C; *whiten* is D with a 2 s
memory; *gate* is E in the line's own frame (F); *all* is G, E, I and C together.

| Interference | raw | unit | zclip | taper+z | whiten | gate | gate+z | all |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| none | 0.0 | 0.0 | 0.0 | -0.5 | 0.0 | 0.0 | 0.0 | -0.5 |
| clean line 27 dB-Hz | 5.7 | 5.5 | 2.2 | 0.9 | 0.2 | 0.2 | 0.0 | -0.7 |
| clean line 37 dB-Hz | 15.3 | 15.5 | 6.2 | 0.9 | 0.5 | 0.2 | 0.0 | -0.7 |
| clean line 57 dB-Hz | 35.2 | 35.4 | 24.8 | 1.4 | 1.2 | 0.9 | 0.7 | 0.3 |
| clean line 77 dB-Hz | > | > | > | 4.5 | 10.8 | 12.5 | 1.5 | 1.0 |
| line 37, 25 Hz wide | 15.3 | 15.3 | 6.9 | 3.8 | 1.2 | 3.4 | 3.6 | 2.9 |
| line 57, 25 Hz wide | 35.2 | 35.4 | 25.8 | 21.8 | 8.9 | 13.1 | 14.1 | 13.4 |
| line 37 sliding 16 Hz/s, 25 Hz wide | 16.0 | 16.0 | 6.7 | 4.3 | 2.1 | 3.1 | 3.1 | 2.6 |
| 8 clean lines of 37, 120 Hz apart | 21.1 | 21.3 | 21.1 | 21.5 | 1.4 | 1.9 | 1.9 | 2.1 |
| line 47 keyed 0.6 s on, 1.4 s period | 25.1 | 18.9 | 4.8 | 1.4 | 3.4 | 17.0 | 1.5 | 1.0 |
| 1 ms pulses, 10/s, +20 dB | 10.8 | 0.0 | 4.1 | 3.1 | 11.7 | 10.8 | 4.1 | -0.3 |
| 1 ms pulses, 10/s, +40 dB | 30.6 | 0.2 | 19.6 | 18.4 | 34.0 | 31.1 | 20.1 | -0.3 |
| pulses +30 dB and a clean line 47 | 25.6 | 25.4 | 17.7 | 12.4 | 23.2 | 20.5 | 10.7 | 1.9 |

Read this as a comparison of **kinds** of failure. It is not a forecast for the
modem, and other tunings would change the numbers.

- **No column is best in every row.** The combined column is best or nearly best in
  most of them, which is an argument for several stages and not for this
  particular set.
- Every option lost at least 8 dB to a wide line of 57 dB-Hz.
- Stages aimed only at lines did nothing against pulses, and the cell limit
  alone did little against strong lines.
- **Held tones are not in this table.** With 10 s tones, both line stages cut the
  score of a clean signal by half or more at some levels
  ([held-tone table](calc/candidate_chains.holds.out.txt)).

## Requirements any version should meet

1. **Bypass by default.** Bit-for-bit unchanged audio when nothing is found.
2. **Use only the past**, with stated delay, memory and start-up behaviour.
3. **Know the profile's hold time** and refuse to act where persistence cannot
   separate a line from a tone.
4. **Limit how much it may remove**, and report it. A removed or masked slot must
   not count as quiet. **Report deafness too:** the spread of scores over untransmitted
   words, compared with its clean value, shows how much sensitivity a slot has
   lost, and needs no key. A deaf slot is not evidence of quiet
   ([robust review, section 8.4](reviews/review-robust-detection.md#84-quiet-and-interference)).
5. **Never latch.** Test recovery after a strong event, a dial step, a dropout
   and a gap in audio.
6. **Keep the original audio**, so that a filtered and an unfiltered path can be
   compared or both tried. Trying both raises the search cost and the cutoff
   slightly.
7. **Run in FP32 once per stream** in native code, and hand a bounded, well-scaled
   signal to the low-precision stages.
8. **No operator settings.** Report what was found in plain words.

## How to test one honestly

- **Inject, do not admire.** Add known words to real recordings and find the
  weakest that decodes. A flatter display or higher reported ratio proves
  nothing.
- **Report the clean cost first**, with the filter forced on.
- **Place the wanted tone on, beside and away from the line.**
- **Use wrong schedules** on the same audio to check false words.
- **Test each stage alone, then together**, and change one thing at a time.
- **Keep some recordings unseen.** The present ones have already shaped the
  filters.
- **Cover** every hold length, HF, a storm, a power-line arc, several strong
  stations and a deliberate line on a wanted position.
- **Measure complete-receiver throughput** as well, since the project puts the
  receiver's computational ceiling first.

## A sensible order of work

This is a suggestion, cheapest and most informative first:

1. Find out why the JO-97 plan used one window, and what six would cost there.
   Repeat the comparison on other messages.
2. Try option B with 4 and 10 looks per tone on the recorded backgrounds. TO-108
   and SO-131 depend on that.
3. Build E with the smooth weight of D in the receiver's frame, in the research
   harness, and compare it with the three record filters on **unseen** audio.
4. Add C in the harness.
5. Only then consider changing the modem.

# Matrix FSK receiver sensitivity on long HF tones

Offline review of 29 December 2026 at `c7cd4cda`, including `8bcf52ee`.
The first two findings concern when the receiver stops using phase it
could still use. The third concerns how much phase to use on quiet paths.
These are paired diagnostics with temporary native receiver variants.
The operating receiver was unchanged during this review. See the
[later implementation comparison](#implementation-comparison) for the
production choices and measurements that followed.

## What the agreed pattern changes

**The ordinary Virginia replay showed no additional recoveries.**
It already uses 640 ms sections at ±10.2 Hz. A2's entire tone lasts
640 ms. B and B2 permit longer sections, but the wider frequency bank
did not deliver any additional recording. The slew and grid changes below
apply to other receiver settings.

For each eligible address and layout, the [schedule generator](../../src/matrix/modem.cpp)
fixes the tone order, per-visit placement maps and keyed quarter-turns.
Each candidate word selects a frequency from each map. The receiver can
predict all 1,024 patterns without knowing which was sent.
At the reviewed revision the [coded MFSK receiver](../../src/matrix/receiver.cpp)
built compact placement tables and combined per-tone power. Its tables
omitted the phase draw. The [separate coherent scorer](../../src/matrix/coherent.cpp)
removes the scheduled rotations. In the experiments, extra phase changes
modelled the path and oscillators **on top of** the native keyed waveform.
Even exact knowledge of the transmitted phases cannot give the receiver
the instantaneous channel response at each frequency.

Select an integration duration at setup from the agreed tone duration,
tuning uncertainty, propagation spread, slew and work budget. Keep each
sum inside a candidate tone. Consider runtime changes only for residual
channel uncertainty that a fixed choice cannot handle. A coherent sum
across keyed tones would require per-candidate positions and phase
correction, timing precision and evidence of channel coherence. No gain
from such a sum was measured here. Preserve the agreed transmission
profile, especially its copy count, interleave and phase assignments.
The comparisons concern fixed HF. They do not justify removing exclusions
for hopping, satellite, Helper or multi-window reception.

### Exact start and clock

The original comparisons knew the ordinal and searched four seconds of
arrival time. These reruns used the same seeds, signal and noise after
trimming at the exact DATA onset. The receiver used `configured_start`,
nominal sample clock with no clock trials, one ordinal and all 1,024 words.
Each row counts correct completions. The two columns separate the normal
aligned cutoff from a diagnostic that retained the earlier acquisition
cutoff. Both arms in each pair used the same cutoff.

| Comparison | Aligned 6.7 | Matched 8.5 |
|---|---:|---:|
| 0.05 Hz/s sweep, 6 dB-Hz, guarded power → 640 ms | 0/8 → 8/8 | 0/8 → 8/8 |
| ±10.938 Hz, 5 dB-Hz, 320 → 640 ms | 10/12 → 12/12 | 2/12 → 10/12 |
| Stable, 2 dB-Hz, 640 ms → 1.28 s → 2.56 s | 3/12 → 12/12 → 12/12 | 0/12 → 8/12 → 12/12 |
| Independent channel phase every 640 ms, 4 dB-Hz, same lengths | 12/12 → 12/12 → 11/12 | 12/12 → 9/12 → 2/12 |

Neither the no-signal nor next-ordinal controls delivered DATA. The
aligned test is a timing control. A live UTC schedule still leaves
arrival time and sample-clock uncertainty.

### Auto-selected UTC schedules

Two native HF Best plans used a crystal baseband, IC-7100, a planning
C/N₀ of 10 dB-Hz (0 dBm, 164 dB loss, −174 dBm/Hz) and the default
reserve. Each chose 62.5 Hz spacing, 40 × 16 ms per tone, and a maximum
interleave width of five. These differ from the 31.25 Hz field profiles.
Each test generated the agreed transmission once and changed only
receiver section selection between paired runs.

- **Slew.** At 10.1312 MHz, explicitly declaring 0.05 Hz/s produced
  34 copies, ±10.41 Hz and no sections. The variant used 640 ms.
  Omitting the declaration in a separate plan produced **16 copies**,
  ±10.38 Hz and 640 ms. Changing the link input at one end is therefore
  liable to break the shared schedule. Preserve the plan at both ends.
- **Grid.** At 14.085 MHz with a declared 10.9 Hz residual after RF
  tuning, Auto chose 16 copies and ±11.1488 Hz. The count-based rule
  allowed 640 ms in place of 320 ms within the 29-offset limit.

| Fixed plan | Single word at 10 dB-Hz | Single word at 2 dB-Hz | One interleaved page at 4 dB-Hz |
|---|---:|---:|---:|
| Slew, current → variant | 1/1 → 1/1 | 0/4 → 2/4 | 0/5 → 5/5 words |
| Grid, current → variant | 1/1 → 1/1 | 0/4 → 0/4 | 5/5 → 5/5 words |

An intermediate grid check at 4 dB-Hz gave 2/4 → 4/4 single words.
The weaker levels deliberately stressed the same plan below its design
input. The page counts are correlated words in one transmission per
case. Every full recovery closed on scored physical quiet with zero
input gaps. One noise-only run per plan produced no DATA.

These synthetic probes used the [native UTC page fixture](../../tests/matrix_interference_long.hpp)
as a model, 375 ms lead, a 1.25 s acquisition window, ±100 ppm search,
zero actual clock error, one quiet slot and no dropout. The receiver
knew the UTC calendar and copy count. It had to determine arrival
and group width. For seed `s`, use the first legal opening
at or after Unix time `1798078283.776 + 60 × s` seconds.
Use the single-word and noise recipes below with
seeds 1501–1504 (1501 alone at 10 dB-Hz), noise control 1601, and
the fixture's five words with seed 1701. The grid offset was −10.8 Hz
on odd seeds and +10.8 Hz on even seeds. The slew case used
`−4.5 + 0.9(s mod 11) + 1.5 sin(0.03t)` Hz for time `t` since onset.
These are controlled carrier and noise inputs, with no diffuse-channel
or hardware qualification.

## Preserve sections when a small slew bound is supplied

For the fixed 30 m profile, the [planner](../../src/matrix/link_plan.cpp)
treats an explicit carrier slew bound, including zero, as a request for a
guarded search. It expands from three to five bins per position, sets
a 70.97 Hz filter guard and disables coherent sections. Absolute tuning
uncertainty, rate of motion and propagation spread have different effects.
The five-bin aperture protects coverage, but a slow carrier can still
stay coherent for many 32 ms looks.

| Receiver setting | Virginia B | B2 | A2 | Other 12 recordings |
|---|---:|---:|---:|---:|
| Ordinary HF plan, 640 ms | 11.15 | 10.67 | 18.28 | 0 delivered |
| Explicit 0.05 Hz/s, current | Miss | Miss | Miss | 0 delivered |
| Same 0.05 Hz/s plan, allow 640 ms | 11.15 | 10.67 | 18.28 | 0 delivered |
| Ordinary plan, allow 1.28 s | 11.42 | 10.59 | — | 0 of 6 eligible |
| Ordinary plan, allow 2.56 s | 11.58 | 9.96 | — | 0 of 6 eligible |

Entries are accepted DATA scores. B and B2 used 2.56 s tones and A and
A2 used 640 ms tones. Only B and B2 can test longer integration. In the
three Virginia files, explicit **zero** slew also gave three misses and
allowing sections recovered all three. These were hypothetical settings
on the same recordings. The actual oscillator slew was unknown. The
guarded diagnostic kept the same declared guard and side bins and changed
only section eligibility. Where sections combined multiple offsets, their
row **replaced** the broad power row. The test did not run two detectors
or establish equivalent coverage.

With the 0.05 Hz/s plan and 2.56 s tones, a synthetic 6 dB-Hz signal
went from 0/8 to 8/8 both at fixed frequency and during a linear sweep
of ±0.05 Hz/s. A single retune from −10 to +10 Hz at 119.13 s gave
0/6 to 6/6, with both at 6/6 at 14 dB-Hz. This step stresses the
search outside the continuous slew bound. With the smooth sweep and two
persistent lines at −93.75 and +69.8 Hz relative to IQ centre, both
missed all six at 6 dB-Hz. At 14 dB-Hz the result was 3/6 to 6/6.
Each line had four times the wanted RMS amplitude and continued through
quiet. One was inside the compact DATA band and one outside.

**Recommendation.** Preserve the guarded capture and a fallback for abrupt
changes. Qualify sections first for single-window, fixed HF with a small
tuning radius and slow motion. The existing [guard tests](../../tests/matrix_interference_sections.hpp)
intentionally exclude wider searches. Subdivide that case only after
checking worst-edge motion, restarts, interference and false admissions.
Do not silently discard a declared bound.

## Use the actual frequency grid size

The selector limits tuning radius times section duration to seven cycles.
The bank rounds to the nearest half-cycle and uses
`1 + 2 × floor(2 × radius × seconds + 0.5)` offsets. At 640 ms the
selector stops at ±10.9375 Hz even though 29 offsets still suffice up
to just below ±11.328125 Hz. The next exact divisor depends on tone
length. Changing just the declared radius from 10.937 to 10.938 Hz
reduced correct completions from 10/12 to 2/12 on 1.28 s tones and
9/12 to 7/12 on 2.56 s tones.

A second set of samples held **both** receivers at ±10.938 Hz. The
variant tested the actual count against 29, retaining all other limits.

| Tone and signal | Current | Retain 640 ms |
|---|---:|---:|
| 1.28 s, varying phase, 5 dB-Hz | 320 ms, 2/12 | 10/12 |
| 1.28 s, static near either edge, 5 dB-Hz | 320 ms, 6/12 | 12/12 |
| 2.56 s, varying phase, 4.5 dB-Hz | 512 ms, 9/12 | 10/12 |

There were no lost completions in those pairs. The first comparison
went from 15 to 29 offsets. Total receiver-call time for those 12 inputs
rose from 3.41 to 4.08 s in one fixed-order run with other work active.
These times only flag a potential cost. Reuse one count function for
selection and allocation. Check both sides of the new limit
and the quarter-cycle edge error. The change moves the discontinuity.

## Longer integration depends on phase stability

A separate test held the search at ±2.5 Hz on 2.56 s tones. It changed
only the duration cap. The longer sections automatically used finer
frequency spacing, with 7, 13 and 27 offsets respectively. Even the
longest section fits the existing 29-offset budget here. This differs
from the single-frequency full-symbol mode.

| Simulated channel, C/N₀ before dropout | 640 ms | 1.28 s | 2.56 s |
|---|---:|---:|---:|
| Stable carrier, 2 dB-Hz | 0/12 | 7/12 | 12/12 |
| Smooth phase variation, 2 dB-Hz | 0/12 | 3/12 | 4/12 |
| Stable carrier, 4 dB-Hz | 11/12 | 12/12 | 12/12 |
| Independent phase every 640 ms, 4 dB-Hz | 6/12 | 7/12 | 3/12 |

Alternating polarity every 640 ms gave 0/12 throughout at 2 dB-Hz.
At 5 dB-Hz, alternating, independent and smoothly varying phase each
gave 8/8 at all lengths. In the field comparison above, holding the
wider ±10.2831 Hz uncertainty required raising the offset budget for
the longer variants to permit 53 and 107 offsets versus 27. Neither
longer setting recovered an additional recording. B improved slightly
in score and B2 weakened.

A separate stable ±0.09 Hz test without dropout compared the present
35% full-symbol and 65% section blend against full-symbol alone. The
result was 8/12 versus 10/12 at 2.56 s and −1 dB-Hz, then 6/12 each at
5.12 s and −2 dB-Hz with two wins each on different samples. There is
little basis here for replacing the blend globally.

**Recommendation.** Prefer a duration selected at setup. Test longer
sections on demonstrably stable, narrow paths with long enough tones.
Keep a short option through fading and phase changes. Any runtime choice
should use evidence independent of the candidate payload.
Compare any extra scoring trials at a common false-admission
budget. For very long tones, examine bounded frequency motion within
each tone before expanding the grid. The current bank favours recurring
offsets across positions, but sums each offset separately over a whole
tone before choosing the best per position. The [rolling-mode trajectory
study](fsk-long-duration.md#bounded-trajectory-and-projection-loss)
illustrates the cost of a dense path search on different geometry.

The [word scorer](../../src/matrix/coded_mfsk.hpp) already reverses each
copy's permutation and sums soft evidence before testing the 1,024 words.
Retain independent keyed tone phases. The planner already accounts for
section workspace. Its coded-MFSK work estimate lacks the per-position
offset updates, and its link budget gives no separate credit for sections.
Measure end-to-end work and sensitivity before changing Auto rankings.

## Measurement scope and reproduction

The C++20 probes used GCC 14.2, `-O2 -ffp-contract=off -fno-fast-math`
and the existing development Matrix library on a Ryzen 5 PRO 5650U with
two receiver workers. In the comparison receiver builds, only the
section selector in `mfsk_sections.cpp` was overridden. The archive SHA-256
for `libdatapump_matrix.a` was
`4fee68765c58cfabcafb0aa68e6f57d451a8b588bb1af01e9fc855ad8babecfb`.
The original comparisons used the same IQ, amateur key, one known
ordinal, a four-second opening search, all words and the 8.5 acquisition
cutoff. Success required one correct word and ordinal, completion after
one scored quiet slot and no input gap. There was no transmission or
change to the waveform.

- **Recordings.** The [30 m measurements and field lessons](../interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/README.md)
  are now in Git. The original final-series package was
  `AB3PI-30m-evidence.zip` (SHA-256
  `dd65d7cbd0654eb284907a5a347cf37d9cf54047657712a3bc1a8a0cd530d6df`).
  All 15 recordings matched the manifest. The [native replay](../../tests/test_matrix_hf_recordings.cpp)
  now supports [`--sections-all`](../../docs/building.md#matrix-hf-recording-checks).
  It uses the measured sample rates from [the trial table](../interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/analysis/paired/trials.csv),
  339 s from +24 s,
  centre 1550 Hz, 800-sample pushes, ordinal zero and expected word 1004.
  Use the original profile to decode. Plan on its RF-addressed copy with
  10,131,200 Hz shift, 40 dBm and 170 dB planner inputs, crystal baseband,
  IC-7100 and HF Best. This gave ±10.2831 Hz and ±100 ppm. The power and
  loss inputs are hypothetical. The [original ±10.2 Hz control](../../docs/validation.md#coherent-sections-on-30-m)
  also reproduced 1/3 without sections and 3/3 with them in Virginia.
- **Synthetic inputs.** Adapt [section_sensitivity](../../tests/matrix_interference_sections.hpp)
  with 4,096-sample pushes, compact 16-position `mid_15_31`, 32 ms looks,
  `160 / looks` copies, 163.84 s DATA and blind limit one. Use the
  RF-addressed profile at both ends for the guarded tests. For seed `s`,
  use ordinal `100+s`, word `(371s+239) mod 1024`, onset
  `1289+(3011s mod 23183)` samples and `mt19937(473159+s)` with
  `normal_distribution<float>` for each axis as in the native test.
  Normalize wanted mean power to one and mute it between 32% and 52% of
  DATA except in the blend test. Keep noise throughout two blocks plus
  90,000 samples. Direct searches used nominal clock and a 0.1 Hz section
  spread declaration, raised to 10 Hz to disable sections for the blend
  control. Use one side bin for the tuning boundary tests and no side
  bins for the duration or blend tests. Enable full-symbol mode only
  for the blend comparison. Rapid phase changes stress a mismatch with
  the spread declaration.
- **Cases.** With `k = s mod 11` and time in seconds, use seeds 101–112
  for the radius change and blend, 301–312 for the fixed-radius grid.
  Use the native test's two phase sinusoids at offset `−9.25+1.82k` Hz,
  static alternating edges at magnitude `10.938−0.025(s mod 5)` Hz
  (negative for even seeds) or
  blend offset `−0.065+0.013k` Hz. The guarded tests start at seed 501,
  centred at `−4.5+0.9k` Hz with optional alternating-sign slope about
  81.92 s (rising for even seeds). Retune and line cases start at 701.
  The lines start at phases 0.31 and 0.87 radians. Duration tests use
  `−2+0.4k` Hz, seeds 901–912 at 2 dB-Hz, 1101–1108 at 5 and 1301–1312
  at 4. Smooth phase adds `0.9 sin(0.94t) + 3 sin(0.068t)` radians.
  Independent phases use successive `mt19937(776014+s)` draws scaled to
  one turn. For the original and exact-start rows, controls started 100 seeds later.
  Two omitted the wanted signal and two sent the next ordinal. None
  produced DATA.

Conditions were selected after exploratory checks. Rows reuse seeds and
multiple sites recorded the same field transmissions. The small screens
cannot establish a general reception rate, dB gain, false-alarm rate,
real-time capacity or performance with an unknown ordinal.


## Implementation comparison

The [operating receiver](../../src/matrix/mfsk_sections.cpp) now uses
the offset count directly. In eligible guarded searches it retains
20% normalized five-bin power. When extending 640 ms to 1.28 or 2.56 s
on a declared stable path, it keeps 40% of the normalized 640 ms row.
These fixed fractions were selected before running this comparison.
Neither mix selects its weight by winning word. The earlier replacement
variants and their negative results above remain useful comparisons.
See [validation](../../docs/validation.md#scheduled-hf-receiver-checks)
for outcomes including the scheduled phase trial.

- The baseline was `f9162e482cf67ab70924b85cd8365d99ba9b5b9b`. Use
  the [same native recipes](#measurement-scope-and-reproduction) with
  the unchanged profile in each pair. The guarded cases used the
  RF-addressed schedule for synthetic IQ, and the archived audio address
  when replaying recordings. The real oscillator slew was unknown.
- The linear sweep, grid edge, stable and independent-phase rows start at
  seeds 501, 301, 901 and 1301 with 8, 12, 12 and 12 inputs. Add six new
  seeds per case starting at 2501, 2301, 2901 and 3301. The original
  seeds alone also supply the exact-start rows, with capture beginning
  at the first transmitted sample and zero clock search. Use 40 looks
  for the grid and 80 elsewhere. Declare zero oscillator diffusion for
  the narrow synthetic comparisons. Retune and persistent lines use
  the six original seeds starting at 701. The 24 negative trials use
  the original first seeds plus 100, two per control type and row.
  The 148 outcomes and scores were unchanged on the final library rerun.
- To stress motion at both tuning edges, use the 6 dB-Hz guarded case
  with seeds 4601–4608. Put `u = t − 81.92` in seconds. The added phase
  in cycles is `10.1 t − 0.025 u |u|`, negated when the seed modulo four
  is 2 or 3. Its frequency reverses at 10.1 Hz magnitude and its peak
  slew is 0.05 Hz/s. Use the [long-page linear interpolation](../../tests/matrix_interference_long.hpp)
  with +95 ppm on odd seeds and −95 ppm on even seeds. Reuse the first
  two seeds for absent and next-ordinal controls.
- The [phase fixture](../../tests/matrix_mfsk_phase.hpp) uses the
  native compact schedule with the transmitter's phase draw enabled
  for the receiver. For the extra two-path comparison, use seeds
  4101–4112 with the same payload, ordinal and noise rules, a direct
  coefficient of 0.35 and a second coefficient of `0.8 + 0.6i`
  delayed 16 IQ samples. Preserve its tail and normalize total received
  signal energy to the original sample count. Compare an undeclared
  diffusion bound against an explicit zero at each level. Independent
  channel phase and frequency-dependent multipath are separate from
  the transmitter's keyed quarter-turns.
- For Auto, use UTC, 0 dBm, path loss `174 − C/N₀` dB for C/N₀ of
  10, 6, 2 and −2 dB-Hz, crystal baseband, IC-7100, HF Best, dial
  shifts 10.1312, 10.9 and 2.2 MHz, with slew omitted or 0.05 Hz/s.
  The 24 comparisons do not guarantee identical Auto choices under
  other declarations. No section sensitivity credit entered ranking.
- For a transmitter check, compile both revisions of `modem.cpp`
  with the same host compiler and floating-point flags. Use the two
  Virginia profiles at word 1004, ordinal zero, then `mid_15_62`
  with 10 looks and one copy, and 40 looks with 34 copies and a
  10.1312 MHz shift, both at word 713, ordinal 372. All use 1550 Hz
  audio centre, amateur key and blind limit one. In that order (20
  then 80 looks for Virginia), concatenate each tone's phase byte and
  masked-word physical position followed by each profile's complex IQ
  and float audio. The 263,459,040 native bytes on the x86-64 test host
  had SHA-256 `2eaf0a0e3156ad2b2ae411b0c91e99e3c8769409f136b4b70f5c3d6d04681ea7`
  on both revisions. This comparison measures emission identity on
  those profiles only.

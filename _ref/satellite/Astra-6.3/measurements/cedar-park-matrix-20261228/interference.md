# Interference before Matrix FSK acquisition

**A persistent carrier hid a recoverable JO-97 message.** With the same
400 s of KD5OH audio, frequency correction, timing, search and receiver,
the untreated replay found no DATA. Estimating the spectrum from earlier
nonoverlapping input and weighting the current spectrum gave the complete
`ab3pi` and five physical quiet observations. A narrow rejection filter
following one previously measured RF frequency also worked. This gives
two useful baselines for an automatic front end. Neither is a live test of
automatic acquisition or a calibrated sensitivity gain.

[Seven receiver runs and input hashes](analysis/JO97-filter-replays.txt)
· [Before and after, 1,110 windows](analysis/JO97-filter-windows.tsv)
· [Original recording and timing](README.md#archive-and-replay)
· [Field plots](README.md#why-the-two-bright-lines-look-alike)

## Distinguishing interference from wanted tones

At KD5OH the brightest line was already present before the scheduled
transmission and persisted after it. The apparent slope depended on the
frame of reference. Add the logged USB dial to the audio frequency to
recover the ground RF estimate. Subtract the time-varying predicted RF
to see what a Doppler-tracked receiver would see. A fixed RF carrier then
moves across many Matrix positions. A fixed audio artifact instead stays
in the same audio bin through dial changes. Keep both coordinate systems.

| Trial at KD5OH | Median ground Hz before / during / after | Median peak above median spectrum in dB, same periods |
|---|---:|---:|
| [JO-97, second](analysis/JO97-stripe.tsv) | 145870365 / 145870365 / 145870369 | 29.06 / 30.12 / 29.97 |
| [TO-108, second](analysis/TO108-stripe.tsv) | 145931451 / 145931452 / 145931455 | 29.73 / 29.80 / 29.20 |

These are [half-second measurements](README.md#why-the-two-bright-lines-look-alike)
of the strongest audio bin outside retunes. The two RF medians differed
by 61,087 Hz during DATA. The source of either line remains unknown.
Their frequency persistence across different commanded tones and outside
the transmissions makes them useful interference candidates. A bright
peak alone cannot identify the source. None of these measurements
establishes rejection of a second comparable Matrix transmission.

### Where the line overlaps DATA

In the second JO-97 replay the predicted path of the 145870365 Hz line
ran from −601 to +419 Hz across the corrected baseband. It accounted for
the strongest bin within ±31.25 Hz in **830 of 960** disjoint 64 ms DATA
windows. Within ±15.625 Hz of the expected Matrix tone the equivalent
count rose from 73 to 482 after centered whitening. Counts can overlap.

For a cleaner comparison, take the three interior windows of each 320 ms
tone (centers at 96, 160 and 224 ms), exclude centers within 125 ms of a
modeled retune and require more than 62.5 Hz between the two predicted
tracks. This leaves 471 windows. The two measurement bands are disjoint.

| Diagnostic in those 471 windows | Raw | Centered whitening |
|---|---:|---:|
| Strongest bin within 31.25 Hz of the line | 405 | 0 |
| Strongest bin within 15.625 Hz of the expected tone | 35 | 320 |
| Median of tone-neighborhood power minus line-neighborhood power, dB | −5.50 | +8.36 |
| Median tone-neighborhood peak above the frame median, dB | 19.81 | 13.84 |

The tone itself lost contrast against the background while gaining against
the line. These ratios describe the mixture. They do not measure wanted
signal attenuation in isolation or extra link margin.

**Keep the crossing cases.** Among the 507 interior windows away from
retunes, 21 were within 31.25 Hz of the line. They occurred at zero-based
intervals 31, 116, 126, 127, 128, 176 and 191. In these windows the median
peak near the expected tone fell from 25.01 to 3.63 dB above the local
median and the strongest bin landed near the expected tone zero times
after filtering. The same bins can contain both signals. The level lost
cannot be assigned to either source. Protect crossings in injected tests
where the clean wanted component is available separately.

## Paired native receiver results

The [decision log](analysis/JO97-filter-replays.txt) records the SHA-256
of each 8 kHz complex input before the common fine shift, the receiver
binary hash, receipts, numerical cutoffs and gap counts. All seven runs
used the field receiver with satellite tracking enabled. Raw means no
*additional* front end. Existing receiver processing stayed enabled.

| Log label | Additional treatment | DATA score | Result |
|---|---|---:|---|
| raw | None | — | No DATA |
| 0 | Band taper and frame energy normalization | — | No DATA |
| 1 | Reciprocal mean magnitude, centered history | 13.45922 | Complete |
| 2 | Suppress bins weak relative to their local history | 13.06944 | Complete |
| 3 | Favor transient peaks, no frame normalization | 9.30771 | Complete |
| past | Reciprocal mean magnitude, earlier disjoint input | 13.22255 | Complete |
| ground | Follow and attenuate the ground RF line alone | 10.68442 | Complete |

The DATA cutoff was 9.05708. A dash means no DATA receipt, not a zero
score. Each completion contained word 1004 at ordinal 878139493, rendered
`ab3pi` and observed five quiet slots with no reported input gaps. Scores
are receiver statistics, not dB. All rows reuse one reception. The
[original short runs](analysis/receiver.tsv) stop before completion.
The [adjacent-opening diagnostic](analysis/jo-schedule-check.txt) used
a different scoring method and must not be compared numerically with
these scores.

### Reconstructing the comparison

1. Use [NMjo-01 audio](captures/NMjo-01.adpcm), [packet times](captures/NMjo-01.tsv),
   [dial steps](captures/NMjo-01-dial.tsv) and the JO-97 column of the
   [KD5OH orbital track](orbits/NM.orbit). Use the [field conversion and
   exact prefix](README.md#reproducing-the-results), 6,915 rows and
   2,614,561 bytes. The first sample was estimated at Unix 1798429647.2378.
   Take 400 s starting nearest Unix 1798429676. Use the predicted downlink
   minus 1,711 Hz as the center, with 115 ms dial delay. Normalize this
   whole excerpt to unit complex RMS once before comparing treatments.
   This common scale and the input alignment were established offline.
2. For filters 0–3 and past, use a 512-point unnormalized forward FFT
   on every complete frame, 128-sample hop, periodic Hann analysis and
   synthesis, no end padding. For signed bin k let the amplitude taper T
   be unity through |k| = 102 and decrease linearly to zero at 116.
   Let P be squared bin magnitude and A the mean of the **magnitudes**
   at that bin over frames i−60 through i+60 inclusive, clipped at input
   boundaries. This reference reads 0.96 s ahead. For past use i−124
   through i−4 inclusive, excluding every frame overlapping the current
   input. Clip to available history and set A = 1 if empty. Those prior
   frames overlap one another. Even this version needs frame buffering
   and a live level estimate in place of full-excerpt normalization.
   At 8 kHz there are 62.5 frames/s. A ring of 124 spectra of 512
   float32 magnitudes takes 248 KiB per stream before sums, FFT work
   buffers and overlap. One forward and one inverse transform per
   frame would be 125 transforms/s per stream if shared before the
   hypothesis search. This is arithmetic sizing, not a throughput result.
3. Multiply each complex bin by the following real weight. Preserve phase.

   | Label | Weight |
   |---|---|
   | 0 | `T` |
   | 1, past | `T / max(0.4, A)` |
   | 2 | `T × max(0.01, 1 − 1.8 A² / max(0.01, P))` |
   | 3 | `T × min(1, sqrt(P) / (3 A + 0.001))` |

   Let E be the sum of weighted squared magnitudes over all bins. Use
   the unnormalized inverse FFT, multiply by the synthesis window and
   overlap-add with scale `1 / (1.5 × sqrt(max(0.001, E)))` except for
   filter 3, which uses `1 / (1.5 × 512)`. The field calculation used
   float32 FFTs and float32 cumulative sums of magnitudes, with double
   frame-energy accumulation. For a long stream use bounded sliding
   sums and check numerical drift. Do not keep the full pass in memory.
4. The separate ground control used the pre-DATA median 145870365 Hz.
   Start at zero phase, mix down its predicted offset from the corrected
   center, then apply two serial stages. Each starts at zero and updates
   `state += (1 − 0.991^1.5) × (input − state)` before returning
   `input − state`. Mix back with the same phase. Advance phase by
   `2π × (145870365 − corrected_center) / 8000` per sample, interpolating
   the track linearly. No taper or spectral weighting was applied here.
   This control knew which line to reject. It did not learn it online.
5. For every run subtract another 43 Hz by complex rotation starting at
   zero phase. Set capture UTC to Unix 1798429676.155 and push 16,000
   samples at a time into the native CPU receiver with two workers.
   Use the 435104000 Hz JO-97 Public Amateur channel, FEC 0, 61.44 s
   word, 3.125 Bd, 62.5 Hz spacing, six copies, maximum interleave depth
   seven, ±435.37372 Hz acquisition, 2.048 s opening period, five quiet
   slots and no Helper. The evaluator knew the message. The filters and
   receiver received no expected tone sequence. No radio or network was
   used for the comparison.

### Reading the window table

[JO97-filter-windows.tsv](analysis/JO97-filter-windows.tsv) measures the
raw and filter 1 streams **before** the final 43 Hz correction. Time zero
is the recovered DATA start, 5.571 s into the recording excerpt. There
are five windows per tone and 75 context windows on each side. The tail
includes the Morse ID. It is not a pure noise control. Each row uses a
disjoint 512-sample periodic Hann FFT at 8 kHz. Times denote window
centers. Signed bins −102…102 give a 15.625 Hz grid and the median power
for each stream separately. All dB columns are power relative to that
median. The maximum columns report the strongest bin over this grid.

The line column is the RF hypothesis minus the corrected center. The
dial is the last modeled effective dial and retune time is the nearest
modeled change minus the window center. The line neighborhood extends
two bins either side of its nearest bin. The expected-tone neighborhood
extends one bin either side of its nearest bin. Take the maximum power
in each. For annotation only, use the public schedule at Unix
1798429681.664 for word 1004. Position p gives `43 + (p − 16) × 62.5`
Hz. NA means outside the 192 scheduled intervals. These columns locate
tests, not labels for what is actually audible in every window. Never
use the known payload to train or enable a live filter.

## Other recordings a general filter needs to pass

These cases exercise different failure modes. Retain the original audio,
packet times, dial steps, predictions and controls linked in each record.
The listening clips alone omit timing or the end of the message.

| Evidence | Use for comparison |
|---|---|
| [RS-44, 26 December](../rs44-matrix-20261226/README.md#receiver-comparison) | A true tone lasts 1.28 s. On the New Mexico channel attenuation alone missed DATA. Recentering alone recovered words 2–3. Together they recovered 2–4. The narrower, lead-in-aware replay found word 1 too. New York supplied the final quiet observations. The later start also produced plausible but wrong text. |
| [RS-44, 24 December](../rs44-matrix-20261224/README.md#what-the-native-replay-recovered) | The field replay closed early at `AB` and another replay found a later word. Test that suppression cannot turn a fade into message completion. |
| [TO-108, 27 December](../to108-matrix-20261227/README.md#replay-and-controls) | Both actual recordings remained unconfirmed. Injections on those backgrounds with 2 s on, 5 s off improved from 0/6 to 6/6 at one alignment and only 0/4 to 1/4 at another. The latter result persisted after removing drift. Change onset, carrier and interruption phase independently. |
| [TO-108, 28 December](analysis/receiver.tsv) | No confirmed word on either attempt. Use the 77 s `rise` and `to` NM/FW checks, the [gated rankings](analysis/rankings.tsv) and [CW checks](analysis/search.tsv). A visible line disappearing does not prove that a payload was present. |
| [SO-131, 28 December](SO-131-chirps.md) | A two-tone signal extended outside the first opening. During the second, wanted energy moved several positions inside a held tone. Preserve the ordered jumps and the isolated peaks on attempt three. Five selected jumps on attempt one gave a wrong word a correlation of 0.983. |
| [Earlier JO-97](../jo97-matrix-20261223/README.md) and [RS-44](../rs44-matrix-20261223/README.md) | The uplink was uncertain. Keep the unconfirmed records for background and timing tests without labeling every interval as known empty. |
| [Terrestrial HF, VHF and UHF audio](../hf-ft8-20261222/) and [paired native tests](../../hf-matrix-replay.md) | Six retained recordings include separate 40 m and 80 m retunes. Test the real backgrounds both alone and with an offline Matrix injection. The historical cold spectral filter lost four recoveries versus native on 432.174 MHz. Only a subset of the original 23 dials is archived. |

The 28 December TO-108 control differed from the JO-97 ground test.
The native conversion tracked fixed candidate lines at 145931444 Hz
in New Mexico and 145931901 Hz in Fort Worth. Those are trial parameters,
not receiver calibrations. It applied both rejection stages with coefficient
0.009 at 12 kHz before low-pass and resampling, then filter 1 at 8 kHz.
Use [the packet and sample origins](analysis/timing.tsv) for the two
77 s intervals starting Unix 1798430065 and 1798430170. The separate
[27 December filter](../to108-matrix-20261227/TO108-tuning.log) used
256-sample sine windows and a median-based power estimate.

## Design checks for automatic use

1. **Keep the clean path.** Compare with the existing
   [fixed-dial and satellite estimates](../../../../../src/matrix/coded_mfsk.hpp).
   The [RS-44 checks](../../../../../docs/matrix-satellite.md#rs-44-acquisition-replay)
   include a missed clean 8 dB-Hz case under unconditional normalization.
   Gate extra work on persistent spectral structure and bypass it on
   clean inputs. Do not apply two normalizers by accident.
2. **Estimate the background independently of the word.** Compare past
   observations in dial audio, ground RF and tracked coordinates. Use
   sample time and measured retune latency. Reset or remap state on real
   gaps, dial steps and source changes. Include stations that start under
   interference with no clean lead-in. A real-time estimator cannot use
   the after-DATA intervals to decide what it should have suppressed.
3. **Protect wanted evidence.** Compare dwell, cadence and position
   changes against every allowed profile, with arrival and carrier error.
   Excluding overlapping FFT samples still leaves earlier windows from
   the same long tone. Include consecutive repeats, fades, keyed phase
   transitions, oscillator drift, FHSS, Helper and valid simultaneous
   Matrix users. Favor bounded soft weighting where identification is
   ambiguous. Test weak injections directly on top of the nuisance line,
   on both shoulders and in adjacent clear positions. Preserve coherent
   phase and carry loss of usable evidence through scoring. Suppressed
   samples, input gaps and missing coverage cannot certify physical quiet.
4. **Separate causes.** Retain a fixed-alignment comparison like the one
   above alongside an ordinary blind search. Change one of conditioning,
   tuning, epoch or search radius at a time. Include wrong openings,
   wrong words, recorded backgrounds alone, clean near-threshold pairs
   and unseen passes. Compare whole messages, false completions, missed
   leading words and false DATA, as well as per-tone contrast. These
   recordings have already informed the filter choices and cannot serve
   as an independent final qualification set.
5. **Measure the complete receiver.** Reuse existing shared projections
   before adding another transform. Charge history, look-ahead, overlap,
   resampling and CPU/GPU transfers to the running receiver. Measure
   bounded memory and backlog with all hypotheses active, including an
   unsuccessful broad search and long low-SNR holds. The two-worker
   offline comparison here measures decisions only. It does not establish
   the computational ceiling or justify pruning hypotheses.

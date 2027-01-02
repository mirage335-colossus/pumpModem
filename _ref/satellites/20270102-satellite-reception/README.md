# Saved-pass reception on JO-97, AO-73 and SO-50

**2 January 2027 UTC.** The GUI recovered `ab3pi` through the modeled
JO-97 filter. On AO-73 it distinguished a complete transmission from the
same word with the recording stopped early. SO-50's new waveform survived
a synthetic FM pass, file storage and ordinary GUI reception. These
are receiver replays. No station or satellite transmitted for this study.

The baseline is `7e751933`. Results below use the Release development
build on Linux. The [GUI check](../../../tests/test_matrix_gui_replay.cpp)
issues the normal replay command, completes the file request, polls
the controller and checks its visible rows, details, clipboard and status.
It disables GPU processing and rejects live equipment acquisition. It
also reopens an empty recording to check for stale completion. This tests
the application underneath the desktop widgets. Earlier, separate
[desktop screenshots](../JO-97/20270102-0340/desktop/) document the
historical results. The word and address are test assertions only.

## JO-97 · separating frequency tracking from filter response

Use the [Lynchburg recording](../JO-97/20270102-0340/README.md),
03:50:40–04:00:08 UTC, 27,263,999 real 48 kHz samples. The source has
about −1,868 Hz residual error. Displacements below are **added** to
that source during the moving 12 kHz IF projection. The response came
from an [HF sweep](../../interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/IF-response.csv).
It is a test impairment. The IC-7100 VHF and UHF curves, retuning
transients and capture at this site still need direct measurement.

The tracked projection and fixed web audio differ by only 0.026 dB in
[frozen 20 Hz tone SNR](../JO-97/20270102-0340/if-snr/README.md).
The [flat-response control](../JO-97/20270102-0340/coherence/flat.md)
already implicated filter shape. A diagnostic crossed the two observed
mixer histories without changing the captured samples. Fixed web audio
with the tracked projection's corrections scored 10.1035. Projected audio
with the web corrections scored 5.7910 and missed. Their first updates
occurred at 183.296 and 184.149 s, then converged. Holding the oscillator
fixed, limiting steps or holding the early estimate scored at most 6.87.
The production solution keeps Doppler tracking and one receiver search.

### What changed

A physical tone's power integrates many frequency bins and successive
looks. A small persistent difference in the noise power across that grid
can bias the row statistics. For a spread, single-window tracked linear
satellite profile with long noncoherent holds, the existing background
estimate uses previous disjoint holds and the existing bounded weights.
The decision to use them now accounts for the width of each aperture.

* For 80 looks and 15 bins either side of center, the 31-bin twofold
  padded spectrum spans about 15 independent unpadded intervals.
  Use the conservative scale `r = 1 + 4 / sqrt(80 × 15) = 1.11547`.
  Compare maximum / median and median / minimum with this ratio.
  This is a trigger for normalization. Correlations in filtered noise
  and overlap between positions preclude interpreting it as a false-alarm
  probability.
* Three prior observations are required. The mean updates with weight
  1/count, down to 1/12. A low or high outlier activates the existing
  per-position median/mean correction, bounded to 0.01–2, with power
  capped at eight times the median. Empty or extreme backgrounds retain
  their guard. Among 436 logged mature estimates, the new condition
  fired 436 times on the nominal projection, zero on the raw source.
* In isolated diagnostics, bypassing the position estimator left the
  miss at 5.7566. Bypassing spectral weighting scored 6.8534. Using a
  high-side ratio of 1 + 2/√80 still missed at 5.7566, and 1 + 1/√80
  missed at 8.5376. Forcing normalization after warm-up recovered 10.1628.
  The width-aware gate obtains that result while leaving a flat response
  alone. This change adds no parallel historical search, second tuning
  trajectory, detector relaxation or spacecraft-specific frequency hint.
  It excludes compact FM, narrow SO-131, hopping and multi-window banks.

### Repeated observations

One public 80-look calendar, 245.76 s, two CPU workers. Maximum detector
scores are dimensionless, cutoff **8.946153**. A miss can report a
different candidate. Each success produced exactly one DATA receipt
(1004 at 878350546), then completion at the qualified setting boundary
1798862392.96432447 with no room for another word. All variants share
one RF event. Counts do not estimate a success probability.

The [native observations](jo97-decisions.tsv) retain the original
score precision, IQ bounds, terminal decisions and loss counts.
Sample positions refer to 8 kHz IQ. The clock shift is in seconds and
the detected carrier within the local search is in Hz. The GUI field
in that table records the single-calendar history projection. The
six-calendar controller checks are separate.

| Input | Previous maximum | Current maximum | Current outcome |
| --- | ---: | ---: | --- |
| Original web audio | 10.067255 | 10.067255 | Complete |
| Tracked, flat | 10.067252 | 10.067252 | Complete |
| Tracked, measured response, −1620 Hz | 6.291364 | 8.726141 | Miss |
| −650 Hz | 5.299351 | 9.020396 | Complete |
| 0 Hz | 5.756634 | 10.162842 | Complete |
| +4350 Hz | 5.375905 | 8.866081 | Miss |
| +5350 Hz | 5.100627 | 9.426195 | Complete |
| Raw, 2.021 dB SNR loss | 9.032031 | 9.032031 | Complete |
| Raw, 3.336 dB SNR loss | — | 9.392512 | Complete |
| Raw, 6.112 dB SNR loss | — | 7.317175 | Miss |
| Nominal tracked projection, UTC +60 s | — | 5.135687 | No DATA |

[Original trials](../JO-97/20270102-0340/trials.tsv) and
[noise comparisons](../20270102-reception-margins/jo97/README.md)
preserve the prior conditions. The two larger noise losses originally
ran with six calendars. The higher of the two moderate noise levels
decoded again despite an initial expectation of a miss. Rechecking
the address, payload and closure confirmed a correct decode. Both
−1620 and +4350 Hz failed the positive assertion. The recovery at +5350
Hz after a miss at +4350 Hz precludes claiming a contiguous tolerance
range or converting the detector improvement to dB of link margin.

The **six-calendar GUI** recovered `ab3pi` on the original audio and
through the measured response at 0 and +5350 Hz added offset. Each
positive result identified address 878350546 and closed at pass end.
The 6.112 dB noise-loss case produced zero rows. All four replays
processed 4,543,570 IQ samples. No manual tuning or calendar selection
was needed. On the separate 400 s New Mexico recording, the existing
native checks recovered address 878139493 with five quiet slots on both
the archived-center input (21.3674) and bandlimited IF (18.4186),
cutoff 9.2528. Those checks retain their original assisted alignment.

## AO-73 · preserve the distinction between DATA and completion

The [Fort Worth study](../AO-73/20261231-1107/README.md) includes a
[desktop interruption](../AO-73/20261231-1107/pass/desktop-replay/README.md).
The [current fixtures](../AO-73/20261231-1107/pass/current-gui/README.md)
use the original tracked audio projected to 1,775 Hz and the five
public calendars. They qualify replay and completion on that input,
not a fresh WideIF acquisition on unprocessed VHF audio.

The arrival fit puts the word near 11:12:07.163–11:16:53.883 UTC.
At the guarded local end, 11:19:52.780, another 286.72 s word cannot
fit in the remaining 178.90 s. For address 878279066, both replays
gave exactly one `ab3pi` row with zero dropped recorder blocks.

| Last real audio | IQ samples processed | GUI interpretation | Copy |
| --- | ---: | --- | --- |
| 9.947 s after setting | 3,901,386 | Pass ended · message complete | Enabled |
| 20.833 s before setting | 3,655,358 | Interrupted · possibly partial text | Disabled |

The full file's map and the JO-97 map each yield one receiver input
gap in the diagnostics. The truncated AO-73 run reports zero. The
qualified boundary has its own receiver event. Neither a gap, an EOF
nor invented quiet samples can confirm delivery. The controller now
retires unconfirmed public DATA and labels it as interrupted. A later
incomplete episode takes precedence over an earlier success. Private
decoding and attachment access stay unavailable for a prefix.

An independent native test cut the same transmission at 290 seconds,
8.883 s inside its DATA tail. The incomplete word scored 10.7644
against 9.9017. The +31 s clock control scored 4.87875 against 9.90275.
Neither the mistimed input nor the 180 s cut supplied accepted DATA.

## SO-50 · two generations of FM DATA

The [Arkansas recording](../SO-50/20270102-replay/README.md) used the
20.48 s waveform. The GUI reopened all four historical profiles, displayed
the bits and UTC range and exposed `ab3pi` through **Text** after scored
quiet. The 18:07 A recording gave address 878207044. The cancelled 18:07 B
slot and the earlier filtered 16:29 B recording gave zero rows. The
three source-derived sessions, capture maps and audio files matched
[all nine historical hashes](../SO-50/20270102-replay/replay/fixtures.sha256).

The new [Auto plan](../20270102-so50-airtime/README.md)
uses 24.576 s of DATA and 26.576 s keyed for the shortest scheduled word.
The new GUI test generates the actual waveform, passes it through the
native FM relay, projects a moving 12 kHz IF and saves a continuous
48 kHz capture. The signal has −3,187.5 Hz added offset, −23.5 Hz/s
Doppler, 200 ms dial holds, 30.66 dB-Hz downlink C/N₀ and a 1 s midpoint
fade. The reopened four-calendar bank recovered `ab3pi` with five scored
quiet slots, no missing input and TX disabled. No new live pass was
observed. A synthetic decode does not calibrate spacecraft power or
establish the field margin for this waveform.

See [reproduction commands](reproduce.md). Retain the original recordings,
geometry, paired results and small fixture builders. Regenerated audio,
binaries, temporary diagnostic variants and build logs can be discarded
after the comparisons. Keep the earlier negative studies as provenance.

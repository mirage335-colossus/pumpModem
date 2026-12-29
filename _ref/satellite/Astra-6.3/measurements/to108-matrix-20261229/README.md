# TO-108 at 04:10 UTC on 29 December 2026

**The IC-7100 played the entire Matrix word at the maximum UHF power
setting. Three WebSDRs recorded the pass. None yielded a confirmed relay
of `ab3pi`, a matching fragment or a measured transponder correction.**
The experiment does not establish whether TO-108 heard the uplink.

[Restore the full recordings and rerun the searches](replay.md) ·
[Original input inventory](inventory.tsv) ·
[Actual GRID execution](station/grid-execution.tsv) ·
[TO-108 research index](../../../../satellites/TO-108/README.md)

This was the evening of **28 December in Texas**. Cedar Park had a predicted
58.96° culmination at 22:10:09 CST during eclipse. The [orbit and site
predictions](geometry.txt) give 04:03:45–04:16:34 UTC for Cedar Park.
The [elements](TO-108.kvn) are for NORAD 44881. All times below are UTC
on 29 December unless marked otherwise.

## What went out

| Time | Actual operation and evidence |
|---|---|
| 04:07:38–04:08:19 | The [survey log](station-live.log) has 27 completed half-second probes on seven spacecraft-frame frequencies from 435.235 through 435.325 MHz. GRID-28 at 435.280 was skipped after a late tuning response. The 28th completed playback was the Morse ID. No full-band sweep was attempted. |
| 04:08:26–04:08:41 | LOW tested 435.275000 then 435.275375 MHz. Raw forward readings of 206–209 on both holds bracket a zero in the pause. All 684,640 audio frames were accepted, then the worker reported cancellation during completion. RX was verified and the mixer restored. The planned HIGH and CENTER pairs did **not** run. |
| 04:09:33.440–04:10:29.760 | The [dedicated recovery run](data-live.log) used 435.280 MHz LSB-D and the expected 145.925 MHz inverted USB return. It sent the scheduled 56.32-second, 55-copy `ab3pi` word with no diagnostic tones inserted in DATA. The subsequent Morse ID ended by 04:10:33.743. The radio returned to RX at 04:10:33.802, with all 2,894,560 frames complete. |
| 04:14:40–04:14:54 | The [additional test near set](late-live.log) tried a displaced input at 435.295000 and 435.295375 MHz, 5 kHz and 5.375 kHz above the published upper edge. Both holds showed raw Po 207–211. The 684,640 frames including ID completed. RX was verified at 04:14:54.301 and radio release and mixer restoration at 04:14:55.227. |

The later two runs recognized the ALSA drain end state explicitly. The
earlier run did not log the drain state, so the precise cause of its timeout
remains uncertain. Only timestamped actions in these logs document execution.
The [original timeline](timeline.tsv) includes unplayed slots and precedes
the extra test. The marker pair at the end overlaps the fifth candidate
quiet slot, when Cedar Park was down to roughly 8° elevation. The recordings
preserve this overlap. No synthetic silence was appended.

The transmitter read back RF level 255/255, nominally 35 W on this band,
USB modulation 44/255 and paired playback 120/128 (−8 dB). The 66 forward
meter samples logged during DATA were all positive, range 133–216 and
median 181. ALC ranged from 59 to 82. There was no calibrated RF power,
modulation or antenna measurement. Meter readings cannot determine
radiated power or exclude distortion. Dial updates had a median spacing
of 0.202 s and a longest gap of 0.454 s.

## Why these tests

The [published AMSAT table](https://www.amsat.org/live-linear-satellites/)
lists an inverting 435.270–435.290 MHz uplink and 145.935–145.915 MHz
downlink. A [30-day AMSAT report query](https://status.amsat.org/api/v1/reports.php?name=TO-108_%5BU%2Fv%5D&hours=720&limit=100)
through 02:58:38 UTC returned one report, “Not Heard” on 15 December.
Neither source establishes availability at the time of this pass.

The [status review](../../../../satellites/TO-108/Terra-6.1/satellite-status.md)
found no current measurement of a translation error. The old 0.8 and
1.5 kHz operator adjustments have uncertain reference and sign. The
[previous recordings](../../../../satellites/TO-108/Terra-6.1/prior-measurements.md)
include a strong line near 145.931452 MHz that stayed at nearly fixed
ground frequency during a changing Doppler prediction. A bright line
alone cannot identify the spacecraft.

The [image measurements](../../../../satellites/TO-108/Opus-5.6/10-status-and-measurements.md)
report a roughly seven-second beacon cycle in 2020 and 21 seconds in 2024.
Two Bulgarian receivers on [one](https://network.satnogs.org/observations/15754200/)
[pass](https://network.satnogs.org/observations/15754136/) on 27 December
2026 showed possible bursts 240–400 Hz below the corrected 145.910 MHz
beacon frequency. The clearer image suggests spacings of 80–93 seconds.
These are leads from images. Access to the source audio could not be
verified. The 145.890 MHz sweep seen in 2024 gives a reason to test
drifting fragments, without assuming the relay shared that behavior.
A beacon burst could occur with no forwarding or vice versa.

The [two-hop link model](../../../../satellites/TO-108/Terra-6.1/two-hop-link-budget.md)
and [propagation study](../../../../satellites/TO-108/Opus-5.6/20-propagation-and-situations.md)
leave antenna gain, polarization, interference, relay gain and uptime
unmeasured. Receiver diversity addresses some downlink losses. It cannot
repair lost uplink energy. Separately, the [waveform study](../../../../satellites/TO-108/Opus-5.6/30-detection-and-waveforms.md)
suggests short words for infrequent openings. We retained the supported
single-word Matrix calendar for a direct communications attempt. The
fragment search also looks for smaller portions that may survive when
most of the word is erased.

## Programmed schedule and controls

Times below are UTC on 29 December 2026, six hours ahead of Texas CST.
These are programmed audio times. See the execution table above for
which intervals actually aired. Frequencies are RF at the spacecraft,
before applying the ground station corrections.

| Start | End | Uplink MHz | Nominal downlink MHz | Content |
|---|---|---|---|---|
| 04:07:38.440 | 04:08:18.973 | 435.235–435.325, stepped | unknown for displaced filter | Four seven-tone frames, one intervening silent frame, then Morse ID |
| 04:08:26.440 | 04:08:40.703 | 435.275 | 145.930 | Low marker pair and ID |
| 04:08:48.440 | 04:09:02.703 | 435.284 | 145.921 | High marker pair and ID, skipped |
| 04:09:10.440 | 04:09:24.703 | 435.280 | 145.925 | Center marker pair and ID, skipped |
| 04:09:33.440 | 04:10:29.760 | 435.280 | 145.925 | Matrix FSK `ab3pi` |
| 04:10:29.960 | 04:10:33.743 | 435.280 | 145.925 | Morse AB3PI including trailing silence |
| 04:14:40.000 | 04:14:54.263 | 435.295 | 145.910 if extrapolated | Additional marker pair and ID, programmed near set |

The [proposed survey](../../../../satellites/TO-108/Opus-5.6/40-experiment-and-implementations.md)
assumed a 150 ms change between tones. The IC-7100 took 158–201 ms for
unkeyed tuning and verification. The program instead allows 550 ms between
500 ms tones, waits for PCM drain before retuning, and skips late slots.
Each 7.35 s frame visits 435.280, .250, .295, .235, .310, .265 and .325 MHz
in that order. The third frame of five is silent. These are seven discrete
points. They sample possible shifted input filters without assuming a
20 MHz input width. Other than the center, the grid points lie outside
the published filter. The three originally planned marker pairs targeted
the published band. Each holds the selected frequency for 4.65 s, pauses for 0.28 s
and increases by 375 Hz for 5.35 s. The predicted downlink step is
−375 Hz. An alternate sign serves as a control.

The [measurement protocol](../../../../satellites/TO-108/Terra-6.1/experiment-and-implementations.md)
distinguishes a displaced input filter from an error in output frequency.
For each site use `q = 1 − range_rate_km_s / 299792.458`. The transmitter
targets `u / q_TX`, where `u` is the selected spacecraft uplink. The
nominal return at receiver R is `(581205000 − u) × q_R` in hertz. With
LSB-D the uplink RF is the dial minus audio. WebSDR USB adds the audio
to the dial. The grid and marker pairs use Doppler-compensated audio
at a fixed dial during each hold. DATA uses dial updates at approximately
0.2 s intervals, subject to actual control timing.

The main word uses Public Amateur, FEC 0, payload 1004, UTC address
702545849, 31.25 Bd, 32 positions at 62.5 Hz spacing and 55 copies.
There are 1,760 placements in 2,703,360 mono samples at 48 kHz. The
five scored quiet slots can extend to 04:15:11.360 or later. The ID
lies in the first candidate quiet slot. Physical completion requires
real receive observations. The predicted Cedar Park to Fort Worth
minimum margin at 35 W and modeled 0 dBi gain was 10.938 dB. The
normal 13 dB reserve admitted no transfer. This is a separately
supervised experiment, with no change to the planner defaults.

The native pass programs used revision `71af71f4` headers and the
corresponding local development libraries. The [AMSAT orbit](https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn)
for 44881, 2019-093C, epoch 2026-12-27 22:57:13.717728 UTC gave an
eclipsed 58.96° peak at Cedar Park at 04:10:09. Site heights are
approximate. Receiver packet arrival times include network latency.

## Receiver coverage

The [capture audit](capture-audit.tsv) checked every stream's packet order,
byte cursor, final size and, where applicable, ADPCM synchronization headers.
Each receiver used its own predicted Doppler. The main channels requested
USB audio from 90 to 23,000 Hz above a tracked 145.913500 MHz reference.
The three main streams cover the entire survey, both long pairs, the word,
its completion interval and several minutes outside geometric visibility.
Their final packets arrived at 04:20:50. There was no local RF loopback.

| Receiver | Predicted peak | Additional USB dial references in MHz | Waterfall | Listen near 145.925 MHz |
|---|---:|---|---|---|
| FW, Ham Encounters, Fort Worth | 68.0° | 145.880000, 145.893000, 145.934000 | [FW](FW-pass.png) | [FW audio](FW-listen.wav) |
| NM, KD5OH, Alamogordo | 25.7° | 145.888500 | [NM](NM-pass.png) | [NM audio](NM-listen.wav) |
| NTX, KWolf, North Texas | 69.5° | None | [NTX](NTX-pass.png) | [NTX audio](NTX-listen.wav) |

The top FW extension ended at 04:14:30, before the late pair. Channels
at a common site share hardware. NTX was idle at profile selection and
confirmed restoration to its original FM profile after recording. The
saved 48 kHz mono audio is demodulated PCM at FW and OpenWebRX IMA
ADPCM at NM and NTX. The main streams also include display FFTs.
These formats cannot reconstruct arbitrary broadband RF or RF phase.

The plots show recorded spectra during the survey, LOW and DATA. Green
and red overlays are predictions. The orange curve shows the apparent
motion of a stationary 145.931452 MHz signal after applying the receiver's
satellite correction. The listening files use the central 3.85 kHz of
the nominal projection, shifted to 2 kHz and scaled separately for playback.
Each starts at estimated 04:09:25.440 and lasts 78 s. DATA would begin
8 s into the file. No injected signal is in these three files.

Absolute timing is uncertain. The last host-clock check before DATA gave
a 141.5 ms maximum-error estimate. The [sample projections](projection.txt)
use packet arrival minus cumulative audio duration at the first percentile,
less 100 ms for FW and 170 ms elsewhere, and a 115 ms dial-command allowance.
For NM the 99th percentile was nearly 8 s later than the first percentile.
A long-lived narrow line stays near the same ground frequency when tracked
against sample counts. This favors delivery queueing over a corresponding
gap in the audio. Neither that check nor the byte counts prove continuous RF
sampling or establish the true RF epoch.

## What the searches found

The acceptance evidence sought was a native word and physical completion,
or a distinctive, appropriately timed return corroborated by the known
frequency pattern, receiver diversity or independent control intervals.
All offset rankings below are exploratory. Each search tries many correlated
alternatives. No false-alarm rate or power upper bound was calibrated.

### Matrix word and fragments

The [native decoder](native.txt) used the Public Amateur calendar,
satellite tracking, FEC 0, a ±435.55 Hz carrier radius within each projection
and five quiet slots. For each main site the nominal projection contains
650 s of recorded audio starting 8 s before DATA. All three nominal replays reported zero decisions and zero decoder input
gaps. The 115 s trials only
test initial acquisition. Those shorter trials included −2.6 and −8.25 kHz
at all three sites, each site's strongest full-word and gated offsets, and
the three individually timed +10.09 kHz candidates discussed below.

The [known-tone comparison](fsk.tsv) used all [1,760 placements](reference.tsv)
and overlapping 32-, 64- and 128-tone stretches, both frequency senses,
a 15.625 Hz offset grid and ±1 s in 8 ms steps. The central search spans
±10.25 kHz. The adjacent FW audio extends the search to about ±30.75 kHz.
The comparison times are 205 s before and after DATA, both clear of the
scheduled DATA word. The inverting full-word rankings on the main channels
peaked at +3,156 Hz, −594 Hz and +6,578 Hz for FW, NM and NTX respectively.
The independent [2 s in 7 s gate search](gated.txt) varied gate phase and
lag. Its maxima of 84.55, 86.90 and 59.84 were all exceeded in at least
one of the two corresponding off-time searches.

One [pooled test](pooled.txt) selected a +10,086.5 Hz neighborhood with
±47 Hz tolerance after inspecting the rankings. All three site maxima
exceeded both controls there. But 138 of 1,307 overlapping neighborhoods
had an equal or larger three-site mean, and the peak lags spanned 272 ms.
A second model incorporated actual transmitter dial acknowledgments, assuming
tuning took effect 90 ms before each logged acknowledgment, and each
receiver's logged tuning and predicted motion. Review found that my initial
implementation shifted the tested bin while leaving its 32-tone reference
distribution at the original frequency. That invalidated the original
2.95 mean and the count of 990 neighborhoods. I shifted the whole alphabet,
padded both edges of the grid and repeated the search and controls. Across
both frequency senses, [190,080 direct comparisons](normalization.txt) to
explicit 32-symbol enumeration agreed within 0.000001 in normalized score.

The corrected three-site mean was **3.29**. Of the 1,307 neighborhoods,
400 scored at least as highly. FW and NM still exceeded the two controls
locally, while both NTX controls exceeded its DATA score. Neither tuning model
measures the true RF delay. The six native replays at the two sets of
site-specific peak timings produced no word. This candidate does not
justify changing the frequency table.

The [extended NM search](NM-timing.txt) covered ±8 s at 8 ms steps to
probe the packet-timing uncertainty. Its strongest inverting whole-word
match scored 5.44 at −6,594 Hz and −4.432 s, compared with 5.19 and 4.93
for the two control searches at their own maxima. Native acquisition at
that candidate and a separate 1.3 s timing correction suggested by the
standing line both yielded zero decisions. The strongest 32-tone matches
in the two frequency senses start at 04:10:11.168 and 04:10:09.280 on the
estimated audio clock. Both coincide with the same competing burst below.

A separate [drift search](drift.txt) tested both senses, 16, 32 and 64 tones, ±10 kHz
in 250 Hz steps, slopes to ±2 kHz/s in 200 Hz/s steps and ±256 ms of lag.
The conspicuous NM fragment at 04:10:09 occurred during a [burst near
145.918 MHz](NM-events.txt). Similar bursts lasted 5–6 s at 04:03:33
before rise, 04:07:44 during different grid tones, and 04:18:54 and 04:20:03
after set. Both tone senses scored strongly in the same interval. The timing
and frequency support a competing signal. The source remains unidentified.

### Frequency translation and markers

The [grid comparison](grid.txt) searched inverting intercepts from 581.100
through 581.300 MHz and non-inverting intercepts from −289.500 through
−289.100 MHz in 25 Hz steps, allowing narrow and ±100 Hz matches. Only
logged plays were credited. An initial implementation compared the whole
blank frame at the center uplink. That produced a misleading +11 kHz lead.
After assigning the seven silent slots their corresponding frequencies and
rerunning the synthetic control, the main-site active minus blank contrasts
were −0.74, +0.93 and +1.13 dB at the published sum. They were +0.34,
−1.09 and +1.10 dB at +11 kHz. No shared mapping survived. Each receiver
sees only a subset of the possible returns. The missing fourth center
probe also limits repeatability.

The [two-hold searches](tones.tsv) used 250 ms spectra every 125 ms,
a 4 Hz grid and the weaker of the two branch contrasts. The LOW candidate
near −2.6 kHz was especially instructive. In the [wider line check](low-lines.txt)
the dominant peaks at FW and NM changed by about +37 and +41 Hz relative
to the Doppler-corrected reference across the step. The expected change
was −375 Hz. At NM there was a weaker rise on the second predicted branch
under a stronger interfering line. This isolated, post-selected feature
remains ambiguous.

The additional 435.295 MHz marker tested the hypothesis that a shifted
input filter admitted that frequency. The extrapolated return would fall
at 145.910000 then 145.909625 MHz. No common step appeared. Two overlapping
FW streams favored −11,264 Hz, with a stronger result only 76 Hz away
90 s later in silence. Those streams are one receiver. A [Morse timing
check](morse.txt) tested the AB3PI on/off pattern at all four programmed
ID times with ±1 s tolerance and ±180 s controls where covered. The real
peaks resembled the controls and disagreed by site. A synthetic keyed signal
added to FW audio recovered the injected 100 ms lag.

The broader [FW and NM](FW-NM.rank) and [FW and NTX](FW-NTX.rank)
comparisons used 1 s, 5 kHz display cells, attempting offsets to ±300 kHz.
The actual shared spans admitted 118 and 78 offsets respectively. The
leading −120 kHz and +65 kHz cells contain persistent peaks near 145.8095
and 145.9930 MHz. [Fixed ground-frequency controls](ground-controls.tsv)
show similar levels well before and after DATA. Switching cells as the
predicted Doppler changes can score these lines spuriously. Display bins
of 500 or 781.25 Hz cannot resolve the 62.5 Hz Matrix spacing.

### Beacon checks and decoder controls

There was no qualifying FW/NM burst near the 145.910 MHz beacon or the
reported 145.917–145.919 MHz patches. Each search produced 4,702 paired
windows. None had both selected peaks at least 12 dB above the respective
band median with residuals within 150 Hz. The grouping rule would require
two seconds of support. A longer pair of lines near 145.920 MHz stayed
within about 8 Hz and 14 Hz standard deviation in ground RF at FW and NM
while its satellite-frame residual varied by about 360 Hz.
The separate FW search near 145.890 MHz found no
sustained four-second track near +1 kHz/s under the tested tolerance.
An unobserved beacon cannot distinguish an unavailable relay from weak
reception. The tests were motivated by the earlier images and did not
assume that beacon and relay on-times were synchronized.

The [positive and negative controls](controls.txt) ran separately from
the field replays. At 36 dB-Hz during openings in synthetic white noise,
with +281.25 Hz residual and 96 ms delay, the native decoder recovered
word 1004 and physical completion for 2 s on in 7 s, 7 s on in 21 s
and one 20 s opening beginning 18 s into DATA. A single 5 s or 10 s
opening beginning there yielded zero decisions. These are individual
deterministic cases with a particular phase, signal and noise draw.

For a separate check, the native generator added that 2-in-7 waveform
and gated ID in memory to 400 s copies of the **actual** projected
background at each site. The levels below are ratios of injected on-power
to total mean power in the normalized projected recording. They are
uncalibrated and cannot be converted to received satellite power.

| Injected on-power ratio | FW | NM | NTX |
|---|---|---|---|
| 0.498 | No word | No word | No word |
| 0.993 | Complete | Complete | No word |
| 4.976 | Complete | Complete | Complete |

The [independent gated diagnostic](ao73-check.tsv) localized a previously
[decoded AO-73 signal](../ao73-power-sweep-20261228/analysis/margin-live-1798496535.552-NM-1622.native.log)
near +1,625 Hz, within 3 Hz of its earlier alignment.
In a synthetic +900 Hz case the full-sequence search ranked +906.25 Hz
first. These checks exercise downstream analysis. Inserting a signal after
the WebSDR cannot establish that the antenna, RF path, demodulator or
network would deliver it at any of these levels.

## What can be inferred

The [earlier 27 December](../to108-matrix-20261227/README.md) and
[28 December attempts](../cedar-park-matrix-20261228/README.md) also failed
to yield a return. This pass adds a different central uplink, a longer
interleaved word than the short AO-73 case, simultaneous coverage across
the nominal output band, comparison intervals and tests of displaced
filters. The negative results weaken the case for a single large, stable
translation error that would have produced a strong return inside the
recorded band. A brief opening between probes, a weak or distorted link,
changing translation, a return outside coverage, timing error or no relay
operation all remain possible. A marginal single-site feature is insufficient
to select a new uplink.

The most discriminating missing observation is an independent, timestamped
RF recording of the transmitted waveform at the station, together with a
wide, independently clocked downlink recording. That would test actual RF
frequency, level changes, timing and modulation against the generated word,
and separate transmitter errors from remote capture uncertainty. Extending
the uplink search alone cannot make that distinction.

## Evidence and retention

The [source plan](plan.txt), [forecast](forecast.txt), [status query result](amsat-reports.json),
[preflight hashes](preflight.sha256) and [later build hashes](executed.sha256)
identify the dated settings, assets and revisions of the pass programs.
The [recordings](captures/), [orbit snapshot and tracks](orbits/), [station
files](station/) and [search measurements](analysis/) are versioned here.
The [replay guide](replay.md) explains how to recover the 131 original files
listed in the [inventory](inventory.tsv), verify all 80 [field hashes](captures.sha256)
and reproduce the packet audit and pooled comparisons. The [archive
checksums](SHA256SUMS) cover the files as stored. The earlier preflight
and execution hashes also identify transient radio programs. They are
historical receipts, separate from the restore checks.

The [prepared Matrix and ID waveform](station/matrix-tx-reference.wav)
contains the exact scheduled PCM. The [late marker](station/SHIFT-reconstructed.s16)
is a reconstruction of an in-memory waveform. Neither measures RF at the
antenna. The [survey execution table](station/grid-execution.tsv) identifies
which bank entries played and gives the corresponding blank frequencies.

Keep the original samples, including the silent intervals and receiver checks,
as research measurements. The open question is whether a weak, intermittent
or frequency-shifted relay can be distinguished from interference using
different timing, frequency or acquisition models. The short listening
excerpts and peak tables cannot answer that question. Temporary restored
copies, projections and build products can be discarded after verification
or after the analysis using them is complete.

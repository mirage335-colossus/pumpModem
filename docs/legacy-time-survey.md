# Legacy time reception survey

The receive-only survey on 23 December 2026 in Cedar Park, Texas, spanned midnight on 23–24 December UTC. It used the IC-7100's USB CODEC at 48 kHz and the native 8 kHz resampler and decoders. No transmission or system clock adjustment was made. The time codes are unauthenticated. A carrier or a recognizable tick alone cannot establish UTC.

## Coverage

The catalog contains 63 labels sharing 29 distinct dial and mode combinations. Shared frequencies were measured once. The table lists every combination by catalog survey ID. The short checks were approximately 12 seconds each, with longer checks described below. The five VLF combinations were rejected by CI-V before audio capture. Their labels refer to multiple BIPM tick stations sharing those settings.

| ID | Preset labels or services | Dial and mode | Observation |
| --- | --- | --- | --- |
| 1 | WWV/WWVH, BPM | 2,500,000 Hz AM | Weak 100 Hz energy, no complete frame in short check |
| 2 | WWV/WWVH | 2,499,000 Hz USB-D | Paired 900/1100 Hz sidebands, later decoded |
| 3 | WWV/WWVH, BPM, HLA | 5,000,000 Hz AM | Weak 100 Hz energy, no complete frame in short check |
| 4 | WWV/WWVH | 4,999,000 Hz USB-D | Strong paired sidebands, later decoded |
| 5 | WWV/WWVH, BPM, LOL | 10,000,000 Hz AM | No convincing 100 Hz component in short check |
| 6 | WWV/WWVH | 9,999,000 Hz USB-D | Paired sidebands, no full UTC in longer check |
| 7 | WWV/WWVH, BPM, LOL | 15,000,000 Hz AM | No convincing 100 Hz component in short check |
| 8 | WWV/WWVH | 14,999,000 Hz USB-D | Weaker sidebands and competing energy |
| 9 | WWV | 20,000,000 Hz AM | Weak 100 Hz energy, source unconfirmed |
| 10 | WWV | 19,999,000 Hz USB-D | Weak, uneven sideband evidence |
| 11 | WWV, MIKES | 25,000,000 Hz AM | 1 kHz peak present, no station identification |
| 12 | WWV, MIKES | 24,999,000 Hz USB-D | Weak 1 kHz peak, no station identification |
| 13 | ALS162 | 161,000 Hz USB-D | Dominant 3 kHz audio feature, no validated time |
| 14 | BPC | 67,500 Hz USB-D | 500 Hz audio feature, no validated time |
| 15 | BPL | 99,000 Hz USB-D | 1 kHz peak, no validated time |
| 16 | RBU | 65,667 Hz USB-D | No convincing nominal beat |
| 17 | RTZ | 49,000 Hz USB-D | Weak nominal beat, no validated time |
| 18 | PCSK225 | 224,000 Hz USB-D | No convincing nominal beat |
| 19 | RWM | 4,995,000 Hz USB-D | No convincing nominal beat |
| 20 | RWM | 9,995,000 Hz USB-D | No convincing nominal beat |
| 21 | RWM | 14,995,000 Hz USB-D | No convincing nominal beat |
| 22 | RAB-99, RJH-63/69/77/86/90 | 19,500 Hz USB-D | CI-V rejected below receiver range |
| 23 | Same VLF services | 22,000 Hz USB-D | CI-V rejected below receiver range |
| 24 | Same VLF services | 24,000 Hz USB-D | CI-V rejected below receiver range |
| 25 | Same VLF services | 24,100 Hz USB-D | CI-V rejected below receiver range |
| 26 | Same VLF services | 24,500 Hz USB-D | CI-V rejected below receiver range |
| 27 | JJY 40 kHz | 39,000 Hz USB-D | Weak 1 kHz line, no validated time |
| 28 | WWVB / MSF / JJY 60 kHz | 59,000 Hz USB-D | Steady 1 kHz line, no pulse or phase code established |
| 29 | DCF77 | 76,500 Hz USB-D | No convincing nominal beat |

An RF setting shared by multiple services cannot establish which service was received. Several checks were outside the scheduled broadcast intervals or too short to cover a full frame. These observations cannot establish an outage, a station's transmitter condition, or reception sensitivity in calibrated RF units.

## Longer recordings

| Setting | Audio length | Outcome |
| --- | --- | --- |
| 5 MHz, USB-D at 4,999,000 Hz | 224 s | The revised direct decoder recovered WWV/WWVH format at 2026-12-23 23:57:59 UTC, approximately 195.13 s into the recording. The full monitor replay also emitted one historical fix. |
| 2.5 MHz, USB-D at 2,499,000 Hz | 210 s | The revised direct decoder recovered WWV/WWVH format at 2026-12-24 00:00:59 UTC, approximately 150.2 s into the recording. The full monitor replay emitted one historical fix across UTC midnight. |
| 10 MHz, USB-D at 9,999,000 Hz | 190 s | Repeatable second boundaries in the direct decoder. No full UTC fix in either replay. |
| 60 kHz, USB-D at 59,000 Hz | 188 s | A stable 1 kHz line was visible. The revised LF detector reported a beat without pulse contrast and emitted no fix. |

The original direct decoder recovered no complete UTC fix on the three longer HF recordings. The revised [WWV/WWVH detector](legacy-wwv.md#timing-and-validation) combines both translated sidebands, folds the repeated edge and integrates short intervals separately through fades. The same four recordings also passed through the full native Legacy monitor. It returned two historical fixes in total and none on 10 MHz or 60 kHz. These replays cannot authorize a clock change. They demonstrate recovery on particular inputs and provide no estimate of the likelihood of receiving other paths.

At 5 MHz the first pair of individually plausible minutes disagreed on the hour. The direct decoder retained only a time within the hour at 135.13 s. The next pair advanced consistently and produced the dated result. At 10 MHz, the direct decoder found second boundaries at 60.11, 90.10, 120.10, 150.10 and 180.10 s relative to capture start. These are overlapping observations on a 10 ms grid. Their agreement cannot establish the second number, the computer's absolute clock error or sub-millisecond accuracy.

At 60 kHz the best coherent audio line was approximately 0.016 Hz above the nominal beat and accounted for about 99.7% of the one-second phasor power. The folded envelope showed no clear WWVB-style pulse reductions or phase reversals. This is consistent with a steady tone and does not identify WWVB, MSF or JJY. The wider audio also contained a strong feature near 559 Hz. A small beat offset includes receiver and propagation effects and cannot independently calibrate the transmitter.

### Quick time and the host clock

After an operator-applied Quick + time correction on 24 December 2026,
a separate comparison at 01:09:10 Central found the system clock ahead of
Google, Cloudflare and Apple time by 72.9, 71.6 and 69.5 ms respectively.
Round trips were 33.0, 37.8 and 66.3 ms. Earlier comparisons indicated
about 55–65 ms. NIST did not respond. The host time service was active,
and the reported kernel frequency adjustment was +442.806 ppm. These are
observations from the separate comparison, outside Data Pump.

The offsets were measured **after** the clock update. Network asymmetry,
changes since the observation and concurrent clock discipline are
unresolved. A [kernel rate adjustment](https://man7.org/linux/man-pages/man2/adjtimex.2.html)
can compensate for hardware error. Its value alone cannot predict a UTC
drift. Audio dated late at callback arrival would bias the resulting
clock slow. Dating an edge too early would bias it fast. Neither mechanism
is established by this comparison. No 70 ms receiver adjustment is used.

The [recording regression](../tests/test_legacy_time_recordings.cpp)
starts the native WWV USB decoder at 0, 12, 30, 47, 66, 83, 108 and
123 s into each HF recording. It compares the first one-second phase
with the later dated edge modulo one second, using the initial 62 s
fold as the reference for 10 MHz where no date was recovered.

| RF | Time to first cue, whole-second feeds | First cue minus reference, modulo 1 s |
|---|---:|---:|
| 2.5 MHz | 10–19 s | −10 to +10 ms |
| 5 MHz | 10–13 s | −10 to 0 ms |
| 10 MHz | 10–62 s | −10 to 0 ms |

These overlapping windows share audio and the same decoder. They check
repeatability on a 10 ms grid. The files have no precise independent UTC
timestamp for sample zero, and the 10 MHz first window supplies its own
reference. They cannot establish the radio's absolute latency. The
[clock tests](../tests/test_legacy_clock.cpp) separately reproduce the
old stale-average error with small wall steps in both directions.
The [session tests](../tests/test_legacy_session.cpp) inject a 70 ms
clock-read stall and check the mapping of a provider-dated audio block.

For a controlled comparison, keep the station fixed and record the
original time rows with **Copy time list**, including frequency, cycle
length, signed correction, local timestamp and audio lag. Sample an
independent reference at the same instants, without setting the clock.
Use the same sign for both estimates (reference minus local time).
Compare differences over repeated periods and frequencies, separating
callback-only capture, provider timestamps, changes of receiver filter
and large host rate adjustments. Include the independent reference's
uncertainty and propagation delay before attributing a common residual to
the receiver. Data Pump performs no network time queries.

## Measurement and radio state

The spectral figures are relative audio-bin prominence from Hann-windowed one-second FFTs with half-second overlap, comparing the strongest bin within 6 Hz of the nominal frequency against nearby bins 15–46 Hz away. They are not receiver SNR, RF power or a calibrated sensitivity measurement. AGC, filtering, antenna response, fading and interference affect them. The 900 and 1100 Hz components of the HF USB recordings are translated AM sidebands when the dial is 1 kHz below the carrier. AM capture can attenuate the 100 Hz component through the radio's audio filtering.

The first below-range CI-V rejection left the original VFO snapshot unavailable. The radio was parked at 440.000 MHz FM with tone squelch. Readback verified receive with split and VOX off before release. The updated direct-control guard rejects built-in Time presets below the [IC-7100's 30 kHz lower limit](https://icomamerica.com/uploads/support/catalog/download/IC-7100_USA.pdf#page=4) before attempting tuning. VLF users can still select a matching preset with manual radio control and feed audio from a suitable external receiver or converter.

Git preserves the [four complete USB recordings](../tests/fixtures/legacy/ic7100-time/README.md)
from the longer checks, including the original fades and the two cases without a dated fix.
The native `legacy_time_recordings` test replays them offline. The fixture guide gives
the sample format, checksums, dial settings and replay instructions. A historical
replay cannot authorize a system clock write.

## Quick screening on the recordings

The [half-second screen](../include/datapump/legacy/time_activity.hpp)
found candidates in every tested window starting five seconds apart on
the four long recordings. Counts were 42/42 at 2.5 MHz, 45/45 at 5 MHz,
38/38 at 10 MHz and 38/38 on the 60 kHz setting. The native probe
resampled each snippet from the original 48 kHz capture. The 5 MHz
signal survived the screen even though longer coherent carrier locks
were intermittent. The unexplained 60 kHz line also passed. This
tests whether the scanner would stay for the decoder. It measures
neither time-code validity nor an independent detection probability.

## Comparing frequency references

For each longer recording, native 8 kHz replay measured the offset
from a nominal 1,000 Hz USB beat. The table uses the longest coherent
integration at least eight seconds long, choosing the last on ties.

| RF | Integration | End in recording | Offset |
| --- | ---: | ---: | ---: |
| 60 kHz | 60 s | 188 s | +0.015542 Hz |
| 2.5 MHz | 60 s | 210 s | +0.155505 Hz |
| 5 MHz | 10 s | 18 s | +0.111989 Hz |
| 10 MHz | 39 s | 169 s | +0.173123 Hz |

Displayed digits allow reproducing the calculation. At 5 MHz, eligible
windows varied from −0.105 to +0.122 Hz. Fitting the 2.5 and 10 MHz
observations alone gives −149.6 ppm audio and −0.00235 ppm RF with no
residual degrees of freedom. The independently measured 2.5 MHz sideband
spacing intermittently suggested about −7 to −4 ppm audio, including
−5.849 ppm at the end. No such scale passed at 5 or 10 MHz. The three
HF carriers together gave 22.9 mHz RMS residual. The additional 60 kHz
line raised the four-frequency fit to 40.1 mHz. Both exceed the adopted
15 mHz screening threshold. Different integration intervals changed the
answers substantially. The unidentified LF tone, varying propagation,
fading and non-simultaneous reception leave hardware error unresolved.
These measurements justify the [consistency checks](legacy-clock.md#session-frequency-calibration)
and manual review. No correction was applied.

### Incremental frequency review

The four retained 48 kHz mono recordings also exercised the
[automatic selection](legacy-clock.md#what-the-scan-proposes). An offline
C++ check fed each recording through the native resampler, carrier and
WWV phase estimators. It supplied their numeric progress during the
recording to the frequency list, using a separate capture segment per
recording. The check simulated live admission only at the list input.
It used no radio control, system clock setter or hardware calibration.

| Nominal RF | Combined carrier offset | Longest retained fit | WWV audio error |
| --- | ---: | ---: | ---: |
| 60 kHz | +15.6 mHz | 60 s | — |
| 2.5 MHz | +154.2 mHz | 60 s | −5.859 ppm |
| 5 MHz | +110.1 mHz | 10 s | — |
| 10 MHz | +164.1 mHz | 39 s | — |

These values combine eligible minute windows. The earlier table used a
single longest lock. Sampling only at the end of each capture lost the
intermittent 5 MHz carrier altogether. Incremental processing retained
all five measurements but found no clear agreement and left them
unchecked. This result is useful evidence against assuming a steady
tone alone is a reliable calibration. It does not identify which path,
oscillator or transmitter caused the disagreement.

The following checks describe earlier selection policies. For current
behavior on these recordings, see [replay with a measured audio scale](#replay-with-a-measured-audio-scale).

### Earlier adaptive Quick scan replay

The four long captures above also tested the Quick listening decisions
against the previous policy in `e12d3fdd`. Replay used the native
[monitor](../src/legacy/monitor.cpp) at the original sample rate in
100 ms blocks. Numeric progress, phase observations and decoded dates
fed the [dwell and scan-goal logic](../src/gui/legacy/time_scan.hpp)
in file timestamp order. The probe simulated live timing to exercise
the decision layer. File start times have only whole-second resolution.
They cannot recover an actual historical clock correction.

| RF | Earlier first visit | Adaptive first visit | Evidence at adaptive exit |
| --- | ---: | ---: | --- |
| 60 kHz | ≥187.6 s | 20.1 s | Steady carrier, no pulse contrast |
| 5 MHz | 210.1 s | 197.1 s | Full date despite a carrier fit of at most 10 s |
| 2.5 MHz | 180.1 s | 152.1 s | Full date, carrier and WWV audio scale |
| 10 MHz | ≥189.6 s | 65.1 s | Carrier and partial phase, two dates already available |

The older policy was still waiting at the last available progress
report on the first and last recordings. The total observed listening
time fell from at least 767.4 s to 434.4 s, a reduction of at least
43%. The comparison excludes tuning, USB startup and any second visits.
It describes four recordings, not the expected duration of a whole scan.

Both runs retained two selected dates under the synthetic timing.
The five frequency rows lacked a consistent fit and stayed unchecked.
The shorter visit at 60 kHz yielded a beat estimate within 0.2 mHz
of the earlier final fit. At 10 MHz the longest retained coherent
window fell from 39 to 30 seconds. The 5 MHz result shows why leaving
every active frequency after a short carrier check would lose useful UTC
evidence. A silent opening or a later fade can still hide a station.
Use Standard or Fine when a complete survey matters.

### Frequency-first and first-cue replay

The [two short scans](legacy-clock.md#how-the-short-scans-decide-when-to-move-on)
were replayed with the 60 kHz and 2.5 MHz captures in that order,
using 100 ms blocks at 48 kHz and simulated live timestamps. The native
monitor supplied the same progress, scale and phase observations used by
the GUI. The native scan logic stopped both runs before another dial
was needed. These durations count input audio only. They exclude USB
startup, radio tuning, GUI polling delays and restoration.

| Scan | 60 kHz | 2.5 MHz | Total audio | Evidence at exit |
| --- | ---: | ---: | ---: | --- |
| Quick | 17.1 s | 45.1 s | 62.2 s | Two carrier estimates and one WWV audio scale |
| Quick + time | 17.1 s | 62.1 s | 79.2 s | Same three kinds of measurements plus nearest-second phase |

The repeating WWV envelope first registered at 16.1 s on 2.5 MHz.
It justified listening past the ordinary carrier check. The first
qualified audio scale was −6.533 ppm at 45.1 s. Only the second run
waited another 17 s for a timing cue. Neither needed the full date,
which arrived at 152.1 s in the longer replay. The phase cue cannot
resolve a whole-second error. The synthetic host timestamps make the
absolute offset unsuitable for historical clock calibration.

The three checked frequency rows in these short runs are a limited
cross-check. The longer survey above found disagreement when more
frequencies were included. Early completion can miss contradictory
references as well as later decodes. These two captures demonstrate
the stopping decisions and do not establish oscillator accuracy,
station identity or typical scan duration.

### Partial WWV scan

An operator screenshot of Quick on **WWV USB** showed three unchecked
references. Only two offsets were visible. The 10 MHz row had a 12 s
fit at −1.2656 Hz and the 15 MHz row a 10 s fit at −1.7928 Hz.
The 2.5 MHz offset was unavailable. Using the two visible rounded
values and the actual USB dials of 9.999 and 14.999 MHz, the line
through both points implies about +0.10546 ppm RF and +211.35 ppm
audio. The latter exceeds the supported ±200 ppm. The pair alone
cannot identify the cause of the three-row rejection, or distinguish
propagation effects from receiver error.

The [native fit checks](../tests/test_legacy_frequency_fit.cpp) and
[selection tests](../tests/test_gui_frequency_choices.inc) exercise
the visible pair with **synthetic** 2.5 MHz readings. For a 27 s
third reading of −0.3000 Hz the [coarse calculation](legacy-clock.md#rf-only-review)
suggested +0.1195 ppm RF with a conditional range of +0.0729 to
+0.1662 ppm. With +1.0000 Hz it withheld correction. The earlier
three recorded HF offsets above also gave no coarse suggestion.
None of these cases recovers the missing value or measures the
operator's present oscillator error.

### Parked IC-7100 cross-check

On December 23, 2026 at about 22:01 CST in Cedar Park, the operator
confirmed the vehicle was parked. Four receive-only USB-D captures used
the radio's own 48 kHz mono USB codec, a 1 kHz nominal beat and direct
ALSA hardware access. The radio reported successful restoration.

| Preset, in order | Audio | Longest qualifying carrier fit | Offset | USB rate vs host monotonic | USB rate vs host raw |
| --- | ---: | ---: | ---: | ---: | ---: |
| 2.5 MHz | 56 s | 33 s | −0.223382 Hz | −6.2 ppm | +2.8 ppm |
| 10 MHz | 15 s | No 8 s fit | — | −4.3 ppm | +4.5 ppm |
| 15 MHz | 15 s | 12 s | −1.809896 Hz | −7.6 ppm | +1.2 ppm |
| 10 MHz | 15 s | 14 s | −1.320258 Hz | −5.8 ppm | +2.9 ppm |

The [native fitter](../include/datapump/legacy/frequency_fit.hpp) rejected
the last two carrier readings together at **+341.2 ppm** inferred audio
error. Adding the 2.5 MHz reading with equal weights failed the scatter
check. No new recording qualified for a WWV modulation-spacing estimate.
The carrier offsets alone cannot verify which station was heard.

The independent USB check counted frames read plus frames still available
in ALSA. It compared their nominal duration with elapsed host time using
one-second medians and the median rate over pairs separated by at least
half the measured span. This bypasses both the HF carrier fit and its
±200 ppm limit. Over 54 s the codec fell about 0.34 ms behind the host
monotonic clock. At +211 ppm it would have gained 11.39 ms. The two
host clocks share hardware and neither establishes absolute accuracy.
As a **synthetic** check, dividing the elapsed timestamps by 1.000211
changed the same monotonic estimate from −6.2 to +204.7 ppm. The USB
measurement can therefore show an error beyond the carrier fit's limit.

Reject the large inferred audio correction. The discrepancy recurred
while parked, so vehicle motion is unnecessary to explain it. The
measurements cannot isolate propagation, carrier identification or
receiver drift, or establish what happened during the original scan.

### Replay with a measured audio scale

The [revised selection policy](legacy-clock.md#what-the-scan-proposes)
was checked against both the recorded audio and the parked numerical
observations. The original screenshot pair and the parked 10/15 MHz
pair still fail the sample-rate limit. With the three actual parked
carrier offsets, final review offers only a conditional RF correction
of +0.1251 ppm, with a range of +0.0740 to +0.1673 ppm under the
±0.5 Hz stress assumption. There was no qualifying WWV audio estimate
in that capture. The [regression test](../tests/test_gui_frequency_choices.inc)
also supplies a **synthetic** −6 ppm modulation estimate to check that
the conflicting carriers cannot move or suppress a useful audio result.

The native monitor, short-scan goals, dwell logic and correction lists
were then exercised with the earlier recorded PCM in 100 ms blocks.
Synthetic capture timestamps enabled the live decision paths in an
isolated test. The table gives input audio duration, excluding radio
tuning, polling delays and restoration.

| Replay | Audio used | Suggested baseband | Suggested RF | Clock cue |
| --- | ---: | ---: | ---: | --- |
| Regional Quick, 60 kHz then 2.5 MHz | 62.2 s | −6.533 ppm | −0.0581 ppm | None |
| Regional Quick + time, same dials | 79.2 s | −6.766 ppm | −0.0581 ppm | Fractional second |
| WWV USB Quick, first three available recordings | 80.2 s | −6.533 ppm | Unchanged | None |

The first qualified WWV measurement came 45.1 seconds into 2.5 MHz,
with a 4.549 ppm engineering allowance. The two Regional replays
stopped with agreeing carrier measurements. The unidentified 60 kHz
line and possible common propagation errors limit the RF conclusion.
The last replay covered 2.5, 5 and 10 MHz. It still wanted RF evidence
when the available recordings ended. This replay used the earlier
time budget. The current scanner continues across rounds while the RF
check is missing.

A separate full-length replay of the three HF recordings fed one-second
progress updates from the native carrier and scale estimators to the
frequency list. The retained audio estimate was −5.859 ppm with a
6.226 ppm allowance across retained windows. All three carriers stayed
unchecked. This differs slightly from the last individual phase fit of
−5.849 ppm. The results demonstrate selection on these recordings.
They cannot establish absolute oscillator accuracy or the probability
of a successful scan elsewhere. No correction was applied.

### Two-carrier WWV retry

A later IC-7100 Quick scan retained a 10 s fit at 10 MHz (−1.2029 Hz)
and a 30 s fit at 2.5 MHz (−0.1941 Hz). The display showed −141.9975 ppm
inferred baseband error. These are rounded offsets from the operator,
with no recording of that exact sweep. The two-point fit has no third
measurement to check it. A shift of just 0.1 Hz in a 1 kHz beat is
100 ppm of that beat. Extrapolating such a line to zero RF can give
a very misleading sample-clock estimate.

A receive-only repeat in Cedar Park used the same IC-7100 USB codec
and 1 kHz nominal beat on December 23, 2026. The first capture attempt
produced no samples. Explicitly starting the ALSA input stream gave
both captures below. CI-V verified USB-D and the dial before and after
each capture. Radio release reported success. No transmission, clock
adjustment or calibration was requested from the hardware.

| Start CST | Station preset | Audio | First 8 s fit | Longest fit | Beat offset | USB vs monotonic | USB vs raw |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 22:53:16 | 2.5 MHz | 65 s | 33 s | 17 s | −0.217310 Hz | −5.29 ppm | +2.80 ppm |
| 22:54:22 | 10 MHz | 40 s | 25 s | 10 s | −1.218046 Hz | −5.00 ppm | +3.09 ppm |

The USB comparison used the frame-count method above. The native
carrier fit inferred **−116.12 ppm** for the audio clock from the
two longest fits. Neither signal supplied a qualified WWV modulation
scale. Both USB comparisons again argue against applying the inferred
audio error. Receiver error, path variation and station identification
remain unresolved. The two host clocks are related and cannot establish
absolute accuracy.

For a scheduling check, each excerpt was replayed from its start through
the native 48 to 8 kHz resampler, carrier and WWV scale estimators.
Both initial half-second activity screens were positive. With only
those indicators and one-second progress updates, a first visit left
each frequency at 10 s. The revised weak revisit retained the 2.5 MHz
signal through 45 s and the available 39 whole seconds of the 10 MHz
excerpt. It recovered both fits. This reuses the same samples to compare
visit policies. It does not model a later propagation path or test the
full calendar decoder.

Neither pair qualifies for automatic completion. **Stop time scan**
can offer a [partial RF step](legacy-clock.md#rf-only-review) from
zero of **+0.0503 ppm** for the operator's rounded inputs and
**+0.0518 ppm** for the new recordings. For the latter, the conditional
RF interval is +0.0518 to +0.1918 ppm. Those steps depend on the
assumed error allowances. They do not measure the true RF offset.
The [regression cases](../tests/test_gui_frequency_choices.inc)
preserve the numerical inputs. No correction was applied.

### Quick scan under fading

On December 23, 2026 in Cedar Park, Texas, a parked IC-7100 with USB
audio ran **Regional → Quick + time**. A temporary native driver started
and polled the same Legacy controller as the GUI, using the local radio
and its built-in codec. The elapsed times include tuning, acquisition,
cross-checks and returning from the scan. They exclude driver startup.
The clock setter was disabled. The driver never requested application
of a correction, transmission or power changes. The last run additionally
locked the correction actions through the GUI's text review mode. The
radio and codec were free afterward.

The baseline was stopped by a 210-second test limit. It first found
a 2.5 MHz phase cue after 173 seconds, including earlier visits. At
Stop, the 60 kHz, 2.5 MHz and 5 MHz beat offsets were +0.0070, −0.1622
and −0.6002 Hz. The joint fit reported a 71 mHz mismatch. A second
230-second baseline also found phase without RF agreement. In the
first intermediate implementation, two timing cues arrived within
22 seconds but RF agreement was still absent after 230 seconds.
Another trial stopped at 129 seconds. Testing exposed an unsigned
sign error in the new higher-band check. The following runs used the
corrected sign and required automatic completion.

| Start CST | Elapsed | 2.5 MHz beat | 5 MHz beat | 10 MHz supporting line | Suggested RF shift | Modeled RF interval | Mean timing cue |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 23:52:26 | 39.56 s | −0.0295 Hz | −0.3263 Hz | −0.431 ±0.328 Hz | +0.0080 ppm | +0.0053 to +0.0809 ppm | −35.106 ms |
| 23:54:39 | 38.71 s | −0.0113 Hz | −0.2672 Hz | −0.346 ±0.207 Hz | +0.0069 ppm | +0.0046 to +0.0646 ppm | −40.169 ms |

Both scans finished on the third visit. The time corrections compare
the nearest second at 2.5 and 5 MHz. The respective within-run differences
were 0.693 ms and 7.925 ms. Both signals can share receiver delay,
propagation and clock bias. Neither run confirmed whole seconds or a
calendar date. Both left baseband unchanged. The two RF steps are
deliberately conservative. They represent about 0.080 and 0.069 Hz
at 10 MHz. The intervals come from the
[assumed path and receiver bounds](legacy-clock.md#short-scan-rf-cross-check).
An independent disciplined receiver would be needed to measure the
true residual. Two runs under changing conditions cannot establish a
success probability, best attainable speed or a statistical error bar.

**Acquisition cost.** A strong WWV cue is eligible after ten seconds.
The same audio can provide the RF observations. For a single receiver,
two identified dials therefore take at least about 20 seconds plus
retuning on this path. An additional spectral check takes at least
another ten seconds. In these runs the middle dial used the 16-second
fading-signal window. The 10 + 16 + 10 seconds of audio account for
most of the elapsed time. These figures follow from the detector's
evidence requirements. A different detector or propagation path can
change them. The [NIST format](https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwv/wwv-and-wwvh-digital-time-code)
explains the distinction between a repeated second boundary and a
calendar message.

**Outliers and motion.** In the operator's earlier noisy example the
15 MHz reading was from an earlier scan and the 10 MHz history was
unstable. The remaining unverified LF and 2.5 MHz beats do not establish
a new calibration. The [decision regressions](../tests/test_gui_frequency_choices.inc)
use the reported figures with a synthetic conflicting visit to reproduce
the missing 10 MHz history. Other checks inject an isolated shift and
a return to a stable regime. No moving vehicle was tested here.
For example, 30 m/s of radial velocity contributes about 0.10 ppm,
or 1 Hz at 10 MHz, from the first-order ratio of speed to the speed of
light. A sustained common Doppler bias can look like an oscillator error.
Even at rest, [HF path variation](https://tf.nist.gov/general/pdf/3205.pdf)
can exceed the model. Repeat while stationary if the results matter.

### Quiet-site Quick scans

On December 24, 2026 the parked Cedar Park IC-7100 and its built-in
USB codec were exercised through the native Legacy scan controller.
The temporary local driver polled the same fields and commands as the
GUI and recorded audio for offline diagnosis. The system clock setter
was disabled, correction actions were locked and no transmitter was
keyed. Times include tuning and scan teardown. The different trials
saw different propagation. They are individual examples, not a
controlled speedup or a probability of success.

The operator's initial screenshot had timing at both 2.5 and 5 MHz
(−33.378 and −37.944 ms). Its 5 MHz reading was unstable. Neither the
unidentified 60 kHz line nor the remaining 2.5 MHz beat could establish
two oscillator errors. Two baseline runs were stopped at 145.48 and
142.49 seconds with no frequency agreement. In the latter, by 26.27 s
there had already been two timing cues and 10 s carrier fits of +0.1525
and +0.0666 Hz. Their difference in fractional estimates exceeded the
old 0.025 ppm screen despite small absolute residuals.

An intermediate implementation suggested −0.0473 and −0.0600 ppm
after 76.74 and 76.81 s. **Both modeled ranges included zero.**
Matching second markers did not resolve that ambiguity. This motivated
the [current hold rule](legacy-clock.md#when-to-leave-the-clocks-unchanged).
An early version waiting for two full locks was stopped after 100.48 s.
One first visit had reached only a seven-second lock. A subsequent trial
finished in 94.08 s with −17.410 ms phase and no frequency change.
Later trials added an explicit RF scatter check and an early recheck
of missing WWV modulation evidence.

| Start CST | Regional mode | Elapsed | Result | Nearest-second proposal |
| --- | --- | ---: | --- | ---: |
| 00:41:01 | Quick + time | 76.33 s | Reference limited, 7 visits, RF interval −0.1117 to +0.0083 ppm | −18.456 ms |
| 00:43:28 | Quick | 26.61 s | Reference limited, 2 visits, RF interval −0.1116 to +0.0084 ppm | −20.580 ms |
| 00:44:09 | Quick + time | 120.74 s | Driver stopped, unstable 2.5 MHz, no frequency result | −11.067 ms, single source |
| 00:46:52 | Quick + time | 126.37 s | RF proposal −0.0358 ppm, 8 visits, RF interval −0.1439 to −0.0238 ppm | −4.500 ms |

The 26.61 s run measured +0.2489 Hz at 2.5 MHz and +0.2579 Hz at
5 MHz. Both bands showed RF and sideband variability. The two markers
differed by 10.096 ms. With one radio and these two ten-second screens,
20 s of received audio is the earliest possible two-band hold, before
retuning, filter settling, fading and processing. It is specific to
these tests and decision rules. No whole seconds, propagation delay or
absolute clock accuracy were established. The subsequent incomplete
trial included a capture restart. Driver time limits are external to Data
Pump. Missing evidence keeps the application scanning.

The last trial included the extra allowance of up to three seconds for
a late five-to-seven-second lock. The first 5 MHz visit had no lock
remaining at second 16. The eventual proposal followed retries, with
+0.2328 and +0.4192 Hz at 2.5 and 5 MHz. Their cues differed by 7.251 ms.
The proposed shift is a limited step from zero toward the modeled RF
interval. Path errors exceeding the model could reverse the benefit.
None of these live trials provided a qualified new audio correction.
Afterward a regression with just 50 ms of signal every half second
exposed a zero-energy block counting toward spacing coverage. Requiring
carrier-bearing blocks and distributed sideband energy rejected this
fixture. The affected detector still found varying spacing on both
initial bands of the 26.61 s capture in replay.

**Independent audio evidence.** On a native replay starting 159 s into
the earlier 2.5 MHz recording, the new standard-tone detector returned
−5.669 ppm with a 2.614 ppm engineering allowance after 10 s, alongside
a WWV phase cue. At 12 s it returned −6.121 ±3.644 ppm. From the start
of the same recording the keyed-code estimate first appeared around
45 s at −6.53 ppm. In that replay, seconds 10–16 showed neither
RF nor sideband variation above the screening thresholds. Sideband
variation appeared at second 17, with no corresponding RF variation.
Spacing scatter alone would have been a poor reason to stop before
the longer fit. These are overlapping methods on one recording.
This favorable section was selected retrospectively. No equally good
fast tone fit appeared in the earlier 5 or 10 MHz replays. Direct spacing
is preferable to extrapolating a sample rate from two skywave carriers
when it qualifies. The common phase cancels, while differential path
variation remains. The [NIST study](https://tf.nist.gov/general/pdf/3205.pdf)
documents the limitations of HF frequency transfer.

**Rejected shortcut.** Five ten-second checks of the unidentified
60 kHz line at nominal beats of 1000, 2300, 500, 2300 and 1000 Hz gave
+0.013585, +0.068617, −0.048442, +0.067769 and +0.013368 Hz.
Returning to the same dial was repeatable, yet the first two adjacent
ranges relative to 1000 Hz implied about −42 and −124 ppm for the
same sample clock. That method was excluded. USB delivery times against
a possibly slewing host clock also supplied no independent standard.

### ATS Mini V4 receiver tests

No ATS hardware was connected for these tests. The [WWV guide](legacy-clock.md#ats-mini-v4-wwv-guide)
targets a manually tuned radio and a separate computer audio input. Its
±20 ppm starting allowance is Data Pump's paired-radio model divided by
two. Actual calibration, BFO offsets, front-end sensitivity, filter
response and drift of a physical unit remain unmeasured.

| Check | Observation | Scope |
|---|---|---|
| [Wide acquisition](../tests/test_legacy_time_wide.inc) | All six WWV outlets, five offsets each through ±20 ppm. Noise, an unrelated line, silence followed by signal, and two strong competing lines are separate test conditions. | The coarse shift recenters the fine estimator. Ambiguous or unqualified input must supply no correction. |
| [Recorded WWV](../tests/test_legacy_time_recordings.cpp) | The 2.5 and 5 MHz IC-7100 recordings, shifted by −50 and +100 Hz, retained their dated fixes at the same input sample. With −200 Hz at 10 MHz, the decoder again found second phase without a date. The selected 2.5 MHz ten-second spacing measurement stayed between −10 and −2 ppm. | Injected RF offset only. The underlying receiver, propagation and sampling clock are those of each recording. |
| [Live-paced guide](../tests/test_gui_legacy_live.cpp) | A run with +12 ppm RF and +30 ppm ADC recovered +12.0056 and +29.998 ppm, with three agreeing phase cues in 30.26 s. | Simulated clear 5, 10 and 15 MHz USB. Includes capture and controller handoff, with immediate operator confirmation. |
| [Decision checks](../tests/test_gui_ats_calibration.inc) | Tests the modeled ±20 ppm endpoints, repeat visits, zero adjustment, outliers, uncertainty, source, span, expiry and reset. | Numeric evidence tests. They do not demonstrate real propagation stability. |

Reproduce the live-paced case with `build/dev/test_gui_legacy_live --ats-guide`.
Each independent spectral check needs at least ten seconds. Three
sequential dials therefore need at least 30 seconds of audio under this
rule. This is a lower bound for the chosen checks, not a theoretical
minimum observation time. Absolute time, holdover after temperature
changes, and optimal scheduling in weak conditions remain unqualified.

**Interpreting the two weak HF lines.** The reported offsets +0.2591 Hz
at 2.5 MHz and +1.0543 Hz at 5 MHz correspond to about −0.104 and
−0.211 ppm if capture-clock error is zero. Neither reading identified
WWV. The simultaneous +0.0146 Hz line at 60 kHz is outside this
receiver profile. None of the three alone supports a tighter declaration.
For a controlled counterfactual, give the two HF dials matching seconds
markers, spectral support, a direct audio estimate, and another marked
visit to each. Allowing ±0.5 Hz of propagation offset and the full
capture-clock range then leaves zero adjustment consistent with the
combined envelope, with a worst residual about 0.324 ppm before the
0.1 ppm drift allowance. The narrower search can be useful even when
moving RF is unjustified. Losing the corroboration changes that decision.

For a physical trial, preserve one ALL/USB memory, document firmware,
filter and audio routing, and measure a fresh WWV dial inside the
calibrated interval that was excluded from the fit. Repeat after warming
and retuning. Compare the untouched beat with its prediction before
updating the fit. Repeated residuals outside ±0.5 ppm, or a systematic
error in Hz rather than ppm, warrant revisiting the drift allowance,
BFO behavior and exposure time before extending this declaration.

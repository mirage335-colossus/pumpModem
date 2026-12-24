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

## Measurement and radio state

The spectral figures are relative audio-bin prominence from Hann-windowed one-second FFTs with half-second overlap, comparing the strongest bin within 6 Hz of the nominal frequency against nearby bins 15–46 Hz away. They are not receiver SNR, RF power or a calibrated sensitivity measurement. AGC, filtering, antenna response, fading and interference affect them. The 900 and 1100 Hz components of the HF USB recordings are translated AM sidebands when the dial is 1 kHz below the carrier. AM capture can attenuate the 100 Hz component through the radio's audio filtering.

The first below-range CI-V rejection left the original VFO snapshot unavailable. The radio was parked at 440.000 MHz FM with tone squelch. Readback verified receive with split and VOX off before release. The updated direct-control guard rejects built-in Time presets below the [IC-7100's 30 kHz lower limit](https://icomamerica.com/uploads/support/catalog/download/IC-7100_USA.pdf#page=4) before attempting tuning. VLF users can still select a matching preset with manual radio control and feed audio from a suitable external receiver or converter.

The four longer raw recordings in `local-evidence/time-air/` are temporary regression material for unresolved fading and time-code identification. Keep them locally until comparable independent captures or deterministic regression tests supersede their purpose, then remove the redundant audio and temporary diagnostic outputs. The recorded data and accelerated replays remain historical and cannot authorize a system clock write.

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

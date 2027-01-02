# SO-131 / UNNE-1B · Cedar Park to Arkansas · 2 January 2027 UTC

**The normal Data Pump GUI transmitted one scheduled word, and the same executable recovered `ab3pi` from the Arkansas web radio recording.** The receiver reported UTC address **878351049** and scored message completion. It repeated that result on two controlled variants of the same audio. The West Virginia and Florida recordings yielded no DATA in the tested native replay. This is evidence for one successful over-the-air transmission and subsequent offline reception, with three desktop replays of one return.

[Reproduce the study](REPRODUCE.md) · [Station record](station/README.md) · [Original recordings](web/README.md) · [Desktop evidence](desktop/README.md) · [Native trial matrix](trials.tsv) · [Tone analysis](analysis/README.md)

## What happened on air

The operator armed public Amateur text `ab3pi` with FEC 0 in [the running GUI](station/0x2400005.png). SO-131 uses a narrow, direct-FSK waveform for compatible transparent Mode 1 operation. Independent spacecraft telemetry did not establish the relay mode. The Cedar Park station used an IC-7100 in USB-D, vertical antennas, no external amplifier, Auto power and 6 dB requested reserve. The [reservation](station/detail-3.png) quoted 50 W nominal and 8.4 dB estimated word margin. These are planning values. The [11 meter samples per channel](station/post-18.png) include peak PO 207/255 and ALC 12/255. They do not calibrate radiated power.

| UTC | Evidence |
|---|---|
| 04:09:06.304 | The reserved window opened. The [GUI receipt](station/post-1.png) records the following 2.048 s opening as the committed one. |
| 04:09:08.352 | DATA began at the committed address. [CI-V PTT](station/040907.png) was verified. [ALSA trigger](station/playback-check.txt) was 1.823 ms later on the same host clock. |
| 04:09:08.352–04:09:28.832 | One 20.480 s word, 983,040 stereo frames at 48 kHz. The [public calendar](replay/session.txt) has ten looks, four copies and 128 holds of 160 ms on a 16-position grid. [Playback](station/040909.png) and [end of TX](station/040928.png) show changing uplink references. |
| From 04:09:29 | The [simplex station resumed RX](station/040929.png). Its own playback receipt left delivery unconfirmed. The remote recording supplies the independent return. |

The nominal pair was **145.925 MHz up and 436.888 MHz down**. The recorded profile uses a 145923350 Hz RF key and 1650 Hz center. Stepped USB-D transmission used a 1531 Hz reference. The [dial audit](station/dials.tsv) compares displayed values with Doppler predictions. These are GUI observations, with no independent measurement of oscillator error, propagation delay or radiated level.

The [clock checks](station/README.md#orbit-and-clock) found NTP active and synchronized, with independent server-minus-host estimates from +1.7 to +49.2 ms and uncertain network asymmetry. The [fresh individual orbit](predictions/101101-OMM.kvn) drove the remote geometry. The armed GUI showed **TLE 2.2 d**, consistent with the cached orbit. Its exact in-memory epoch remains unverified. The [four-way comparison](predictions/preflight.md) put all of DATA above 44° at Cedar Park, near a 45.38° peak. Fresh versus cached predictions differed by at most 2.722 Hz uplink and 8.149 Hz downlink there. Those differences are much smaller than the kilohertz-scale residual in the recorded Arkansas signal.

## Independent recordings and GUI results

All three [packet archives](web/packets.tsv) span DATA at a fixed 436.876 MHz USB dial. The requested web passband was 90–23000 Hz. Local geometry and Doppler differ by site. The [minimum elevations](geometry/README.md) below refer to point estimates over the 04:09:06–04:09:29 comparison interval.

| Receiver | Original audio and packet arrivals | Minimum elevation | Native result |
|---|---|---:|---|
| NG5P, Sherwood, Arkansas | [ADPCM](web/central/AR-SO131-1.adpcm) · [TSV](web/central/AR-SO131-1.tsv) | 42.23° | Correct DATA and normal quiet closure |
| Wellsburg, West Virginia | [ADPCM](web/east/SO131-20270102-WV-1.adpcm) · [TSV](web/east/SO131-20270102-WV-1.tsv) | 10.11° | No DATA |
| Naples, Florida | [ADPCM](web/east/SO131-20270102-FL-1.adpcm) · [TSV](web/east/SO131-20270102-FL-1.tsv) | 15.01° | No DATA |

All three [desktop runs](desktop/status.tsv) used the [same executable digest](desktop/case-inputs.tsv) as the transmitting station. The private desktop had no radio or network access. Ordinary **Replay pass** used the two public Auto calendars, 20.480 and 6.144 s. No expected text, address or measured residual entered acquisition. Each Info view shows bits `1111101100` (1004), starting address 878351049, closing address 878351099 and a 20.480 s DATA duration. The GUI displays **Possible text** and **Recorded pass ended after scored message completion · replay only**. FEC 0 provides no authentication.

| Arkansas input | Text | Info | DATA start in excerpt |
|---|---|---|---:|
| Original fixed-dial audio | [Raw](desktop/AR-raw-gui.png) | [Bits and address](desktop/AR-raw-info.png) | [48.419 s](desktop/AR-raw-info-bottom.png) |
| Tracked IF, −1100 Hz and added noise | [Stressed](desktop/AR--1100-n32-gui.png) | [Bits and address](desktop/AR--1100-n32-info.png) | [48.403 s](desktop/AR--1100-n32-info-bottom.png) |
| Tracked IF, +5900 Hz | [Displaced](desktop/AR-5900-gui.png) | [Bits and address](desktop/AR-5900-info.png) | [48.403 s](desktop/AR-5900-info-bottom.png) |

## Original native trials

The [private harness](harness/harness.md) runs the production saved-pass loader, native receiver and GUI message history with two CPU workers. It links the [development libraries recorded for this test](harness/inputs.sha256). The separately captured desktop runs establish behavior of the exact station binary. **Auto** uses both declared calendars. **One** isolates the 20.48 s calendar and costs less search work. Scores are unitless. The table gives DATA score or, in the absence of DATA, the reported maximum. A **closed** result means one correct DATA word followed by four quiet receipts and a fifth scored quiet slot that closed the message. Every trial reported zero input gaps. No pass-end substitution or synthetic tail was used.

| Recording or added displacement | Bank | Score / cutoff | Outcome and original receipt |
|---|---|---:|---|
| Arkansas, early 90 s | Auto | 12.605 / 9.083 | [Correct word, one quiet, still pending](early/results/AR-raw.log) |
| Arkansas, 185 s | Auto | 13.145 / 9.083 | [Closed](results/AR-raw.log) |
| Same raw PCM, UTC +60 s | One | 5.965 / 9.083 | [No DATA](results/AR-raw-UTC60.log) |
| Raw with added noise | One | 13.186 / 9.083 | [Closed](results/AR-raw-n32.log) |
| Tracked −1650 Hz | One | 13.185 / 9.083 | [Closed](results/AR--1650.log) |
| Tracked −1100 Hz | One | 13.286 / 9.083 | [Closed](results/AR--1100.log) |
| Tracked −1100 Hz with added noise | One | 13.441 / 9.083 | [Closed](results/AR--1100-n32.log) |
| Tracked 0 Hz | One | 13.438 / 9.083 | [Closed](results/AR-0.log) |
| Tracked +3600 Hz | One | 13.518 / 9.083 | [Closed](results/AR-3600.log) |
| Tracked +4250 Hz | One | 13.383 / 9.083 | [Closed](results/AR-4250.log) |
| Tracked +5900 Hz | One | 10.399 / 9.652 | [Closed, original absence assertion failed](results/AR-5900.log) |
| Same +5900 Hz PCM | Auto | 10.399 / 9.652 | [Closed on confirmation](results/AR-5900-auto.log) |
| Tracked +7600 Hz | One | 5.861 / 9.083 | [No DATA](results/AR-7600.log) |
| West Virginia, 185 s | One | 5.913 / 9.083 | [No DATA, expected word](results/WV-raw.log) |
| Florida, 164 s | One | 6.523 / 9.083 | [No DATA, expected word](results/FL-raw.log) |

The early excerpt ended at 04:09:50, well before the predicted Arkansas pass end at 04:16:07.195. Its [shorter packet prefix](early/receipts/AR-raw.log) also changed the estimated time origin by 0.5 ms, or 24 frames. Its successful word assertion did not prove completion. The long excerpt retained real quiet through 04:11:25. Florida changed receiver profile early. The [original cutoff failed before scoring](receipts/FL-original-cut.log), then [the shorter available interval](receipts/FL-raw.log) produced a genuine negative DATA result. Its 164 s span was too short for all five quiet observations after the expected word. This did not prevent a search for the word itself.

## Frequency tolerance

The recorded-pass [WideIF policy](replay/README.md) searches **±3000 Hz relative to predicted RF** with an initial **−500 Hz prior**. That prior guides acquisition and does not shift the origin. The [live station display](station/post-8.png) showed ±3170 Hz with its own prediction allowance. The narrower Matrix carrier search is a further stage. A numeric fixture adds the stated displacement **before** the [modeled IF response](../../../interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/IF-response.csv). The predicted dial continues to track Doppler and the receiver gets no hint about that displacement.

The supplemental Arkansas fit below estimates a mean residual of **−1312.5 Hz**. Using that approximation, −1650 and +4250 Hz additions put the signal center near **−2962.5 and +2937.5 Hz**. The noisy −1100 Hz case corresponds to **−2412.5 Hz**. These values are estimates relative to the model and include the original radio and relay errors.

The **+5900 Hz** case surprised the original negative control. Its estimated total was **+4587.5 Hz**. The [native log](results/AR-5900.log) shows the scout at its +3000 Hz ceiling before DATA, leaving roughly +1587.5 Hz. The [transition detector](../../../../src/matrix/so131_jumps.hpp) inspects peaks over ±1750 Hz and scores frequency differences, so a common bias can cancel on visible tone changes. Peaks at the edge are rejected and some tones can fall outside. The [receiver retry logic](../../../../src/matrix/receiver.cpp#L5190-L5227) also supports [held-tone tracks](../../../../src/matrix/so131_tracks.hpp) and charges a higher cutoff. The original exit 1 remains recorded alongside the exact Auto and desktop confirmations.

A [separate matched diagnostic](branch/README.md) printed the winning detector fields omitted from the original logs. The [DATA receipt](branch/AR-5900-branch.log#L8) reports **`so131_jumps=1`, `so131_tracks=0`**. The differential peak detector admitted this native Auto replay. All six receipt lines matched the earlier Auto run after removing just the two new output fields. The historical GUI screenshots establish delivery in the application without identifying its internal branch.

At **+7600 Hz**, the estimated total was **+6287.5 Hz**. Even a scout at +3000 Hz would leave roughly +3287.5 Hz. The [observed scout](results/AR-7600.log) stayed unsupported at −500 Hz. This is a measured miss, with different IF loss and scout behavior. Neither point defines a continuous capture boundary. The [tracking projection](receipts/AR-5900.log) uses a measured HF magnitude response as a proxy for UHF. A web recording cannot establish physical IC-7100 IF sensitivity, tuning transients or signal content outside the remote passband.

## Tone strength and sensitivity

![Arkansas tone SNR in 62.5 Hz throughout 128 scheduled positions, with the last 32 shaded](analysis/snr.svg)

[Per-tone values](analysis/AR-tones.tsv) · [Scheduled tones](analysis/tones.tsv) · [Region summaries](analysis/summary.tsv) · [All 1024 payloads](analysis/AR-rank.tsv) · [Methods and limitations](analysis/README.md)

The separate analysis used the known word. **Its primary alignment failed.** Even and odd fits on the first 96 tones found −1312.5 and −1287.5 Hz, but their delays differed by 140 ms against a 60 ms limit. The [primary Arkansas fit](analysis/AR-fit.txt) and its +7.19 dB estimate remain unqualified. The other sites and all six time controls also failed the alignment criteria.

A supplemental analysis adopted the [29 December timing](../20261229-1652/field/README.md) of −125 ms after observing the disagreement. It fit frequency on positions 0–95, nominally 04:09:08.352–04:09:23.712, then froze it for positions 96–127 through 04:09:28.832. Word 1004 ranked first of 1024 on each portion and overall. The [35 s early control](analysis/AR-before-fit.txt) also ranked it first overall by a small score difference, with separate ranks 42 and 16. The [late control](analysis/AR-after-fit.txt), [West Virginia](analysis/WV-fit.txt) and [Florida](analysis/FL-fit.txt) ranked it 679, 191 and 420 overall. This retrospective rank test carries no calibrated false-alarm probability.

For the historical timing fit, pooling signed excess and background in linear power gave **+14.28 dB in 62.5 Hz** over the word. Successive quarters gave **+9.68, +19.81, +19.24 and +3.81 dB**. Changing the noise flank produced whole-word estimates from +12.24 to +15.95 dB. The weaker tail makes whole-word integration important. These power estimates are distinct from detector scores, absolute received power and the GUI’s forecast margin.

| Exact paired inputs | Whole word at 62.5 Hz | Final 32 at 62.5 Hz | Whole-word change |
|---|---:|---:|---:|
| [Raw](analysis/AR-paired.txt) | +14.28 → +11.35 dB | +3.81 → +2.35 dB | −2.93 dB |
| [Tracked −1100 Hz](analysis/AR-tracked-paired.txt) | +14.31 → +11.83 dB | +3.73 → +2.14 dB | −2.48 dB |

The [raw](receipts/AR-raw-n32.log) and [tracked](receipts/AR--1100-n32.log) pairs used identical added Gaussian noise, measured RMS 0.319913, and common output gain 0.25 on the sum. No sample exceeded unit range. Recovery under this measured degradation, including the noisy desktop case, establishes sensitivity at these specific inputs. A detector score can increase with a particular noise realization. One word and one noise seed cannot determine the decoder threshold, independent pass success rate or separate uplink, relay and downlink losses.

## Lessons for later passes

Keep the committed address, remote arrival maps and enough real audio for scored closure. Preserve negative sites alongside the best return. The high-elevation Arkansas result and two lower-elevation misses are consistent with uneven coverage, but site noise, filters, antenna patterns and relay state remain confounded. A power or margin adjustment needs multiple independent passes and calibrated comparisons. For frequency tolerance, record the scout and the winning detector branch, retain both signs of offset and distinguish physical receiver measurements from software projections.

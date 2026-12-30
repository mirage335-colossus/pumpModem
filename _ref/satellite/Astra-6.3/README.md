# Matrix Modem through amateur linear satellites

**Research study · 17 December 2026 · Astra-6.3**

The [Sun and Moon calculations](planetarium-bodies.md),
[bright planet positions](planetarium-planets.md) and
[bright star references](planetarium-stars.md) support first-person
antenna pointing from the local station.

The [SONATE-2 vertical-antenna study](sonate-vertical-coverage.md) separates
packet reception from full-page airtime and models the two radio paths.
The [virtual pass study](virtual-pass.md) adds adverse site geometry,
two worked examples and frequency-error guidance for each relay.

The [Satellite Recovery experiments](recovery-workbench.md) connect
blind scans and fragment association to local revisit forecasts and
held-out beacon and FT4 measurements.
The [no-prediction experiment](cold-recovery.md) follows a continuous
hidden orbit from the first blind audio visit through later reacquisition.
The [AO-7 degradation experiments](ao7-dormant-recovery.md) test multi-day
silence, interrupted FT4, orbit association and continued maintenance.
The [multisite and discovery experiments](multisite-discovery.md) separate
FT4/FT8 content from RF motion and test a receiver with no catalog entry.
The [anonymous orbit experiment](unknown-orbit-discovery.md) follows those
measurements through a later pass check and a saved local forecast.

The [FT4/FT8 call and grid study](ft-catalog/README.md) documents the
offline Community GNSS reference sample, IC-7100 replay and limits of
using historical locations to screen misleading signals.

**[Operating requirements for all 11 radio plans](operating-requirements.md)**
compares the spacecraft, mode restrictions, access tones, telemetry,
power and frequency plans. It separates long-term guidance from the
[22 December service review](operating-requirements.md#dated-evidence-kept-out-of-live-availability-decisions).

The [Matrix channel study](matrix-channels.md) lists the common frequency
pairs, occupied-bandwidth checks, operating reports and coexistence limits.
The [satellite frequency stability survey](satellite-frequency-stability.md)
compares historical tuning offsets with within-pass drift, sudden steps and
tone distortion for every Matrix catalog entry. It includes station and
beacon cross-checks and identifies which uncertainties remain unmeasured.

**AO-73 and SONATE-2, 29 December UTC.** The [Cedar Park field record](measurements/ao73-sonate2-20261229/README.md)
compares two complete AO-73 returns with two unsuccessful openings.
It separates receiver frequency tracking, web audio timing, added noise
and mixed-receiver interference. The SONATE-2 observation includes a
gateway-confirmed repeat with only 17 bytes of the page synchronization
sequence and no complete Tunnel message.

**SO-131 Matrix FSK, 29 December UTC.** The [recordings and receiver comparisons](measurements/so131-matrix-20261229/README.md)
show a complete Arkansas return with transmit compensation and jump recovery.
The [sensitivity study](measurements/so131-matrix-20261229/sensitivity/README.md)
estimates the residual loss and compares longer simulated transmissions.
The [implementation notes](../../satellites/SO-131/README.md) connect both
passes to the native replay checks.

**TO-108 daylight pass, 29 December at 17:36 UTC.** The
[daylight report and recordings](measurements/to108-day-20261229/README.md)
cover a full Matrix word, three marker pairs and a repeated 11-frequency
survey. Twelve audio channels recorded the experiment. Fixed ground lines
and timing-sensitive peaks explain why no correction was adopted.
The [replay tools](calculations/to108-day-20261229/README.md) include
matched blanks and the exact transmitted PCM.

**TO-108 Matrix FSK, 29 December at 04:10 UTC.** The [field report](measurements/to108-matrix-20261229/README.md)
covers a 55-copy word, stepped survey and two marker pairs. No receiver
confirmed a return. The [recordings and replay guide](measurements/to108-matrix-20261229/replay.md)
include three sites, matched blank intervals and the corrected frequency
comparisons. See the [TO-108 research index](../../satellites/TO-108/README.md)
for both earlier attempts and the studies that motivated the experiment.

**AO-7 Matrix FSK, 28 December UTC.** The [Mode A and B recordings](measurements/ao7-matrix-20261228/README.md)
preserve seven transmission attempts with verified keying and no confirmed
return. The [replay notes](measurements/ao7-matrix-20261228/replay.md)
pair the 10 m noise recordings with reconstructed test waveforms and
show how packet arrival times ruled out a convincing Morse match.

**AO-73 power sweep, 28 December UTC.** The [evening recordings and Auto TX findings](measurements/ao73-power-sweep-20261228/README.md#implications-for-auto-tx-power)
include seven keyed tests, separate DATA and identifier meter readings and
the [two-pass SNR comparison](measurements/ao73-power-sweep-20261228/comparison/README.md).
One 8.75 W replay completed. Its sensitivity to added noise and the changing
geometry leave the reliable minimum and operating reserve unknown.

**AO-73 Matrix FSK, 28 December UTC.** The [morning recordings and replay](measurements/ao73-matrix-20261228/README.md)
show two New York detections and one complete message. The return moved
about 516 Hz in 114 seconds after orbital Doppler correction. Matched
replays isolate the effects of stale tuning and recording time error.

**Cedar Park Matrix FSK, 28 December UTC.** The [live recordings and
replay](measurements/cedar-park-matrix-20261228/README.md) document JO-97
completion, two distinct fixed-frequency lines at KD5OH, negative TO-108
controls, local SO-50 listening and two experimental SO-131 word recoveries
in Arkansas. The third SO-131 transmission had visible Po dips. The study
compares the individual meter reads with an offline audio render.
The [SO-131 chirp measurements](measurements/cedar-park-matrix-20261228/SO-131-chirps.md)
compare drift during each tone with the jumps between tones and test a
simple relaxation model on the later part of the recording.
The [Matrix interference study](measurements/cedar-park-matrix-20261228/interference.md)
connects seven matched JO-97 replays and a time-resolved comparison of
the interference and wanted tones to other satellite and HF controls.

**TO-108 Matrix FSK, 27 December UTC.** The [two SDR recordings and replay](measurements/to108-matrix-20261227/README.md)
preserve a failed low-elevation attempt at the IC-7100's maximum UHF setting.
Neither site recovered a word. The study separates the operator's rapidly
varying Po indication from the logged peaks and the power of the regenerated
audio. Only injected controls yielded the message.

**IC-7100 drive and phase-transition checks, 27 December UTC.** The
[supervised terrestrial measurements](measurements/ic7100-drive-20261227/README.md)
retain sequential CI-V Po/ALC/SWR samples, a short frequency sweep, and
synthetic phase-glide calculations. Raw meter readings do not establish RF
watts, and the synthetic filter is not a radio measurement.

**RS-44 Matrix FSK, 26 December UTC.** The [three-site recordings and replay](measurements/rs44-matrix-20261226/README.md)
show how New Mexico yielded all four words of `ab3pi` after frequency
correction and interference filtering. New York supplied the last quiet
observations. Missing the first word also produced a repeatable wrong
decode of `bdpi` despite normal completion.

**RS-44 Matrix FSK, 24 December UTC.** The [two SDR recordings and replay](measurements/rs44-matrix-20261224/README.md)
document four recovered words out of seven in New Mexico, including one
after premature completion. A separate simulation compares cross-word
interleaving at equal airtime with stronger received signals.

**Start with the [Cedar Park field lessons](field-lessons.md)** for
the combined IC-7100, FT4, tracking, power and simulation findings.
See [reply timing](rs44-auto-field.md#choosing-a-reply-slot) for how a
correctly synchronized call can land in the other station's transmit
period and [what to record](field-lessons.md#what-to-record) for the
measurements still missing.

**[Frequency acquisition across passes and modulations](frequency-acquisition.md).**
The two Cedar Park passes and earlier operator reports constrain a broad
RS-44 search. The comparison distinguishes local RX tuning, independently
measured TX correction and the observations used for orbital fitting.

**[Map of AB3PI’s FT4 reception through RS-44](../../../_demonstration/ft4-satellite-reception/README.md).**
Lines from Cedar Park, Texas, connect seven receiving sites across
both morning passes on 22 December. View the [SVG](../../../_demonstration/ft4-satellite-reception/ft4-reception-map.svg)
or [PNG](../../../_demonstration/ft4-satellite-reception/ft4-reception-map.png).

**Five FT4 reporting stations on the later RS-44 pass, 22 December.** The
[second morning pass](second-pass.md) includes two exchanges at a
4 W radio setting, independent recordings of the replies, two public
spots, the Morse beacon and a comparison with the two-leg link budget.
It also documents a monitored JO-97 pass with no confirmed uplink.

**[JO-97 uplink comparison](jo97-uplink.md).** Two FT4 slots reconstructed
from the 22 December logs show where continuous correction helps, how
to check the return frequency separately from the receive window, and
why full UHF drive still leaves the later outcome uncertain.

**One-way transmission.** [Receive margin and preflight power](one-way-link-margin.md)
compares the power the station can supply with modeled carrier output
and indoor requirements. It includes the two-radio frequency allowance,
the [comparison of 1,080 RS-44 forecasts](one-way-link-margin.md#comparing-the-same-1080-forecasts),
native receiver trials with building loss and examples of paths that remain too weak.
No return channel or failed on-air attempt is required.
For supervised trials, see [interpreting evidence during a pass](one-way-link-margin.md#interpreting-evidence-during-a-pass)
and the [one-way transfer boundary](../../../docs/security.md#one-way-transfers).

**Applying the 22 December results.** [Two-station Matrix planning](contact-planning.md)
connects the independent FT4 recording to receive tuning, reply timing,
the direct beacon fit, message-window drive and matching waveforms at
stations with different link budgets. It separates replay tests from
conditional RF calculations.

**RS-44 receive test, 22 December evening in Texas.** The
[recordings and dial trace](rs44-evening-pass.md) include three calls to
AB3PI and a simultaneous CQ. Prompt historical replay recovered one
additional call. The test never keyed the radio.

**RS-44 two-way FT4, 22 December morning in Texas.** The
[station record](rs44-morning-pass.md) includes two reports addressed
to AB3PI, the transmit settings, a beacon comparison and a correction
to the earlier Legacy split. An [independent receiver](rs44-remote-check.md)
recorded AB3PI's actual reply and N2YZH's acknowledgment. No on-air FT8
decode of AB3PI was verified.

**Terrestrial control experiment, 22 December UTC.** The Cedar Park
[FT8 receiver sweep](hf-ft8-replay.md) compares ordinary and intensive
searches on the same IC-7100 audio. The [Matrix replay](hf-matrix-replay.md)
adds known Matrix words to those backgrounds. The [control checks](hf-background.md)
explain which interference measurements transfer to the fixed-dial receiver
and why they cannot establish an RF path loss or a satellite link budget.

**JO-97 and TO-108, 22 December UTC.** The [Cedar Park field study](jo97-to108-field.md)
records [29 attended FT4 calls](measurements/jo97-to108-20261222/calls.csv).
WSJT-X decoded all four regenerated tone placements offline. Local radio
readings increased with requested power. No on-air reply or public
reception report was confirmed.

**Automatic uplink power, 22 December UTC.** The [mean demand calculation](automatic-demand.md)
supersedes the earlier LEO drive targets and common 10 W EIRP ceiling.
It compares the seven LEO modes at the radio's actual control steps and
shows when compensating for courtesy restores the original mean load.

**RS-44 return pass, 22 December UTC.** The [higher-drive trial](rs44-auto-field.md)
compares 17 attended FT4 plays from 4 to 30 W nominal. The local Po meter
responded. No independent AB3PI reception was established.

**Legacy field results, 22 December UTC.** The [RS-44 field study](rs44-legacy-field.md)
compares 82 tracked FT4 decodes with a replay of the same USB audio,
reports the first nonzero Po indication in a separate terrestrial test
and checks the LASARsat beacon again. The [retained excerpt](rs44-legacy-field.md#reproducing-the-short-comparison)
shows why both the tracked and raw searches are useful. No reply to
this station was confirmed.

**Legacy live operation, 21 December.** The [Legacy satellite search frequencies](legacy-satellite-presets.md)
connect the nominal FT8 and FT4 dials, earlier Cedar Park observations and FM
voice access settings to the [IC-7100 checks](legacy-satellite-presets.md#direct-usb-checks-in-cedar-park)
and [operating guide](../../../docs/legacy-modem.md#live-satellite-operation).

**Passive prediction checks, 21 December.** The [two-pass beacon and FT4 study](passive-tuning.md)
tests a frozen center on independent audio, replays older elements,
compares competing uplink models and reports when a listener would have
missed the signal entirely. See the [beacon](calculations/beacon-holdout.csv),
[FT4](calculations/ft-epoch-replay.csv) and [synthetic pass](calculations/caller-validation.csv)
results.

**Comparing eight linear modes.** The [cross-relay study](relay-envelope.md)
uses measured and historical constraints to compare gain at fixed station
power and derive a noise-limited single-user ceiling. The
[96 scenarios](calculations/relay-envelope.csv) and [two recording comparisons](calculations/relay-field.csv)
distinguish hypothetical bounds from calibrated performance.

**Relay gain and shared power.** The [current calculation](relay-gain.md)
separates small-signal gain, receive noise, total output and station
drive. It revisits AO-7 average and peak power, the two Cedar Park
recordings and the former 1% ceiling. The [native calculator](calculations/relay-gain.cpp)
reproduces the [sensitivity table](calculations/relay-gain.csv).

**Station elevation.** The [Doppler calculation](height-sensitivity.md), [terrain lookup and errors](terrain/README.md) and [geoid correction](geoid.md) explain how much a better height helps and when to replace the estimate.

**FT4 levels.** The [Cedar Park signal study](ft4-received-levels.md)
replays the two retained calls, checks the 2,500 Hz normalization, compares
the former simulation with filtered audio, and explains the conditional
stronger-caller examples and the limits of the downlink evidence.

**21 December UTC field observations.** The [JO-97 study](jo97-live-reception.md)
includes a 7.5-second recording and four more FT4 calls during a later
pass. Two decoders recovered the messages. The satellite identification
remains circumstantial. The [US operating boundaries](operating-boundaries.md#geographic-power-limits-and-antenna-elevation)
compare the 1981 order with the current antenna rule.

The [LASARsat CW recording and native replay](lasarsat-live-reception.md)
cover a separate pass. The transmitted identifier and Doppler provide a
useful receiver check. This satellite is listed separately for reception only,
alongside the [SO-50 and ISS FM repeaters](fm-receive-targets.md).
The [RS-44 study](rs44-live-reception.md) compares three repeated FT4
calls with the predicted downlink. See the [field log](ic7100-field-log.md)
for the attended transmit check and the limits of the meter readings.
The [intensive receiver comparison](intensive-ft-search.md) replays
retained RS-44 audio, tests moving carriers and separates physical GPU
dispatch from software fallback. The [additional search windows](legacy-extra-search-windows.md)
distinguish published activity frequencies from exploratory receive presets.

The [IC-7100 field log](ic7100-field-log.md) records the other passes, competing explanations, interruptions and checks on direct radio control. See [field recordings in the application](implementation-evidence.md#field-recordings-in-the-application) for the full-stream checks, conflicting evidence, tuning changes and transmit safeguards.

**Average power courtesy.** The [voice comparison, spacecraft evidence and implementation limits](courtesy-operators.md) explain why one or more potentially exposed AO-7, AO-73 or FO-29 inputs select 20% in Auto, and why a clear uplink retains 100%.

**20 December implementation update.** The [Satellite operating guide](../../../docs/matrix-satellite.md) describes the native tab. See the [compiled frequency plans and element epochs](compiled-catalog.md), [evidence, error budget and validation limits](implementation-evidence.md) and [one-radio recovery implementation](recovery-implementation.md). The application propagates user-supplied or built-in elements locally. Direct IC-7100 USB CI-V replaces the need for an external control service. Earlier experiments with Gpredict and Hamlib remain comparison evidence. The working catalog is a dated survey, and the additional TO-108 search entry remains unconfirmed.

**Where could a Matrix message be heard?** The [satellite map calculation](matrix-coverage.md)
estimates global FSK range for two comparable stations and explains how it
differs from the selected station's pass. The [reception-area study](reception-area.md)
tests simultaneous service to a destination circle and separates shared
visibility from a sufficient link margin. The [QO-100 Matrix study](qo100-matrix.md)
distinguishes an unavailable radio path from a carrier-search limit and
tests a converted London–Amsterdam path. The default orbit selection
covers LEO passes. QO-100 is a separate attended GEO contact because of
the operator's monitoring, signal level and automatic operation rules.
The [station frequency range](qo100-matrix.md#station-frequency-ranges)
filters nominal RF pairs independently. [Automatic power](ic7100-power.md#extended-dials)
uses the actual exciter dial, including on extended frequencies.

**How much of the uplink comes back?** The [amplified transponder budget](transponder-budget.md) gives mode-specific evidence, assumptions, the earlier automatic drive rule and a Cedar Park replay across a range of payload gains. It supersedes the common 40 W reference used in earlier estimates.

**Relay interruptions.** The [finite-word study and native replay checks](relay-interruptions.md)
cover recurring TO-108 interruptions, RS-44 and AO-73 fades, recovery
after a frequency step and the limits of interleaving across each relay.

**Spacecraft condition update.** The [illumination, supply, sharing and drift study](spacecraft-health.md) describes the Variable simulation default. Earlier fixed-gain examples and duty cycles are retained under their original assumptions. Simulated hardware condition is independent of TLE age and is never a live service prediction.

**Pass diagnostics and direct radio control.** See [raw orbital Doppler and open-loop uplink limits](pass-readouts.md), [whole-pass sensitivity shortfalls](pass-deficit.md), [IC-7100 percentage control and metering limits](ic7100-power.md) and [offline station time](station-time.md). These update the earlier descriptions of UTC-only presentation, peak-only airtime and manual power settings.

**[Finding a satellite again with one radio and UTC](single-radio-recovery.md)** — A receive-only procedure using ordinary SSB audio, FT4 and other signals after days or weeks without updates. The [search guide](ft4-search.md) includes a native WSJT-X decoder experiment. The [outage replay](recovery-replay.md) shows how a repeating sweep can miss every burst and how sender tuning can change the orbit estimate. The guide covers both moving the receiver and arranging a later contact with a distant peer.

**[Determining new orbital elements by passive listening](passive-orbit-estimation.md)** — Start with a known receiving site, UTC-tagged frequencies and an identifiable signal. Follow the [operator procedure](passive-tools.md) or [reproduce the calculations](passive-replay.md), including a simulation without an input TLE. In the recorded VHF case a timing adjustment also helped on five other spacecraft at the same station. Check the receiver clock before distributing an apparent orbital correction.

**[Using Gpredict, TLE and OMM with Data Pump](satellite-integration.md)** — A guide from orbit import and pass prediction to the moving radio dial and the Matrix sample clock. For an offline check, start with the [annotated RS-44 element set](tle-and-omm.md#one-record-all-the-way-through) and [compare the Gpredict and Vallado results](tracking-comparison.md).

**[Worldwide list of working SSB transponder satellites](operational-ssb-satellites.md)** — Six spacecraft and seven reported linear modes in the December 2026 survey. The catalog gives frequency pairs, sidebands, tracking IDs, availability conditions, recent reports and the evidence for disputed or retired entries.

**[Public FT4 pass popularity evidence](ft-pass-popularity.md)** — Dated OscarWatch activity counts and limits behind the qualitative satellite labels, including the distinction between sparse evidence, mode incompatibility and a genuine zero.

Could a small station with a fixed, broadly covering antenna and an IC-7100 send a weak page through an amateur SSB satellite without causing noticeable interference? **The predictable part of Doppler is a promising starting point. Dependable delivery and low impact remain separate, unproven hypotheses.** A useful service may be possible for selected paths and scheduled windows. The evidence here does not support a blanket claim of reliable anytime paging, a particular radiated power or a guaranteed number of days between orbit updates.

This collection studies a transparent linear frequency converter in space. Two stations need a common, usable pass. A signal goes up at one frequency and comes back down at another, possibly with its spectrum inverted. It shares spacecraft power, filter bandwidth and noise with other signals. We consider HF, VHF and UHF where applicable, concentrating on the technically revealing VHF/UHF case. A packet mailbox, a terrestrial repeater and a geostationary microwave transponder have different service conditions.

**Start with the [historical calculations and pass plot](historical-replay.md)** to see what an operator would have to track. Then read [situations from moderate to loss of service](scenarios-and-evidence.md) for the combined effects and [possible satellite-tab designs](satellite-tab.md) for practical choices. The chapters below give the physical evidence and its limits. During the original study no radio was operated, no satellite was sounded and the modem and GUI were unchanged. The later code and its validation limits are described in the update above.

## Passive simulation and location uncertainty

**20 December follow-up.** [Matched tone spacing](matched-spacing.md) compares the 64-position coded receiver with the wider alphabet under the same assumptions. [Receiver temperature and two-leg noise](thermal-model.md) replaces the common 500 K assumption in both planning and synthetic traffic. [Frequency slopes from FT audio](ft-slope.md) and [learning a listening correction from other stations](relay-slope-tracking.md) separate burst measurements from a forecast tested on later passes. Earlier results below describe their original model versions.

The [spacing, grid and correction study](spacing-grids-and-corrections.md) compares native receiver costs at two tone spacings, checks how decoded stations reach the map, and tests automatic beacon learning against a later pass with and without a station error.

The [Cedar Park reception study](cedar-park-reception.md) separates reported activity, simulated coverage, received level and actual FT4/FT8 decoding. It compares identical schedules and tests blind drift recovery. The [regional search update](region-replay-update.md) compares 5 and 250 mile replays, including misses, power-only observations, whole bursts within the filter and achieved processing speed. The [offline location catalog](place-catalog.md) explains the map presets, editable filter and coordinate limits.

The [pass replay and implementation limits](pass-replay.md) describe the current simulator, measured synthetic outcomes, two-station scheduling and interpretation of diagonal tracks. The [LEO spot sample](leo-spot-sampling.md) and [QO-100 reception study](spot-sampling.md) separate reported contacts from actual listening exposure. The [transparent link budget](pass-link-budget.md) and [offline report power check](spot-power-check.md) distinguish spacecraft output, per-signal allocation and antenna assumptions.

The [automatic reporting review](automatic-traffic-reports.md) distinguishes satellite-tagged decodes, inferred contacts, operator logs and telemetry. The [traffic power analysis](traffic-power.md) relates the reported 2,500 Hz signal levels to a narrow spectral peak and explains when that comparison fails. The [regional Doppler bound and simulation replay](regional-simulation.md) records the implemented assumptions, examples with and without decodes and limits of accelerated listening.

## Findings that change the design

1. **Correct the two legs separately.** Peers can agree on a nominal position in the satellite passband. Each uses its own position and clock to compensate its own path. The sender need not know every recipient's position for that purpose. For a particular delivery window both sites matter. In one [modeled RS-44 pass](historical-replay.md#what-a-remote-recipient-would-hear) the sender's own return and the remote signal differed by up to **1,350 Hz**, even differing in sign at one instant. A self-return is a useful measurement of a different path.
2. **Evaluate tomorrow's prediction on tomorrow's data.** A scalar shift of the Doppler curve is worth testing. In a [historical low-orbit comparison](historical-replay.md#can-one-timing-correction-travel-between-sites-and-days), shifting by −7.3822 s reduced the peak disagreement between two predictions from 1,332 Hz to 1.61 Hz locally and to about 4–5 Hz at two displaced sites. The same fixed correction left **103 Hz** on a later pass that morning and **610 Hz** on one the next day. Both sets were aging. In contrast, two closely spaced RS-44 solutions agreed to within 0.66 Hz over 12 common windows. Neither comparison measures the true orbit error. An element-age rule alone misses these distinctions.
3. **The strongest geometric pass can be the hardest to receive.** For a simplified 500 km overhead pass the 435.64 MHz shift goes through zero while changing at about **156 Hz/s**. A 5.12 s word centered there sweeps about **800 Hz**. A fixed ideal 2.8 kHz audio window leaves just **606 Hz** of total travel for the standard 352-tone example, before any guards. A vertical antenna can simultaneously put its null toward the satellite. See [motion](signal-model.md), [filter containment](satellite-tab.md#when-could-fixed-dials-and-moving-audio-suffice) and [antenna patterns](antennas-and-local-channel.md#what-omnidirectional-means).
4. **Some loss survives perfect tracking.** The [Crane observations](https://archive.ll.mit.edu/mission/aviation/publications/publication-files/ms-papers/Crane_1974_ASM_MS-3633_WW-20658.pdf#page=2) include 40–45 dB peak-to-peak changes during a disturbed pass. These are excursions on particular rays, with no implied universal margin or frequency of occurrence. Polarization, moving interference, ground reflections, spacecraft rotation and phase scintillation can interact. The [ionosphere study](ionosphere.md) distinguishes fade duration, spectral width, phase decorrelation and loss of the ray itself.
5. **Quiet at the intended receiver can still be conspicuous elsewhere.** A weak signal relative to noise integrated over a whole transponder can exceed the noise in one narrow listening filter. If local noise dominates at the recipient, a much stronger satellite input may be needed. The [power study](link-and-coexistence.md) derives a test using the noise forwarded from the satellite, then considers shared gain, peak power, audible effects and airtime. There is no measured Matrix threshold or agreed acceptable burden for this link.
6. **Count the hours with no path.** For two illustrative sites roughly 1,024 km apart, 10° masks, a 20-second reservation and uniformly timed requests over three historical days, even perfect reception on the modeled single satellite would complete only **20.88% within one hour**. The [deadline calculation](historical-replay.md#what-a-page-deadline-would-mean) also covers other masks and deadlines. It illustrates an access constraint, with no population estimate for different locations or a fleet. Scheduled use can have very different prospects from an urgent page at a random time.

![Model of an inverting RS-44 pass showing three distinct frequency trajectories and their rates for the same pair of stations.](calculations/pass.svg)

The plot uses archived orbital elements and hypothetical fixed stations. The colored curves separate the remote path, the local return and the receiving station's downlink. The [method and data](historical-replay.md#what-a-remote-recipient-would-hear) identify the assumptions and signs. Nothing in the plot is an RF recording.

## Four ways to obtain a correction

| Route | What it measures or predicts | Practical use to investigate | Principal reason it can fail |
|---|---|---|---|
| **1. Station position and orbit, hours to days ahead** | Time-varying range rate and light time on each leg | Baseline. Cache issued elements, predict visibility and continuous correction offline, preserve a measured residual search. Compare operator ephemerides where available. | Epoch and issue time differ. Drag, maneuvers, clock bias, site motion and payload drift can overwhelm a narrow receiver. [Forecast evidence](orbit-forecasts.md) |
| **2. A measured beacon** | One downlink plus beacon oscillator, local receiver and propagation | Passive check of identity and residual. Estimate a bias or curve displacement on an informative arc. Calibrate the relationship to the converter separately. | A beacon can have an independent oscillator, be interrupted or sit outside the audio passband. A steep, nearly straight arc confounds time with frequency bias. [Beacon measurements](observations.md#route-2--receive-a-beacon) |
| **3. A signal returned through the payload** | Both local legs plus translation and hardware delays | Prefer an incidental return of an otherwise permitted signal. Test whether it improves a later prediction enough to avoid further transmissions. | A narrow carrier supplies no absolute range. An ordinary transponder lacks an assumed coherent ranging contract. A single IC-7100 cannot be counted on to monitor its own simultaneous downlink. [Return and update options](observations.md#route-3--observe-a-returned-transmission) |
| **4. Other users' signals** | Local mixture of unknown uplinks, modulation, tuning and common downlink | Use a cooperative known reference, or compare the same waveform at two calibrated stations when permitted. Keep unidentified traffic low-confidence. | Many users can share the same bias. Two receivers can cancel useful common terms as well as nuisance terms. [Passive alternatives](observations.md#route-4--listen-to-other-users) |

These routes can complement each other. Start by asking whether the forecast and measured station uncertainties already fit. If an observation is needed, fit the smallest quantity supported by the data. A correction in received hertz, a time shift of a prediction and an updated physical orbit have different lifetimes and portability. More observations help when they add information about the future quantity of interest. Added airtime needs independent justification and authorization. A better forecast product, a wider capture or a different time window can beat a more elaborate estimator.

## Research chapters

| Question | Where to look |
|---|---|
| How are signs, rates, light time, sidebands and time scaling derived? | [Signal model and timing identifiability](signal-model.md) |
| What do independent orbit comparisons actually show at different forecast ages? | [Orbit prediction, drag, storms and validation](orbit-forecasts.md) |
| What happens when published element sets are propagated through specific passes? | [FO-29, LilacSat-1 and RS-44 replay](historical-replay.md) |
| What can an observation reveal about motion, clocks or the converter? | [Estimating and sharing corrections](observations.md) |
| How can we refine stale elements or search without an input TLE? | [Passive orbit determination, spreadsheet check, algorithms and export](passive-orbit-estimation.md) |
| How do audio, IQ, receiver logs or simultaneous observations become fit inputs? | [Measurement equations, time tags, uncertainties and example record](passive-measurements.md) |
| How can an operator try this with existing software? | [STRF instructions, SatNOGS tracks and Orekit](passive-tools.md) |
| What has actually been recovered from passive reception? | [Published experiments, comparison orbits and data limitations](passive-evidence.md) |
| What happens on later passes with and without a new TLE? | [Two synthetic tests and a measured six-spacecraft VHF comparison](passive-replay.md) |
| How can one conventional radio recover after an outage and plan a distant contact? | [Offline procedure, progressive updates and rendezvous](single-radio-recovery.md) |
| Where is FT4 activity documented, and which frequencies can be trusted? | [Satellite experiments, operator reports and transmitter behavior](ft4-satellite-evidence.md) |
| What does FT4 or FT8 synchronization reveal on SSB audio? | [Waveform reference, radio setup and measurement](ft4-signals.md) |
| Which search can be exhaustive and what remains unobserved? | [Dwell, recurrence, search grids, false alarms and the audio experiment](ft4-search.md) |
| How do scanning and orbit fitting interact after 3, 7 and 21 days? | [Single-radio coverage and two-site forecast experiments](recovery-replay.md) |
| When do ionospheric delay, Faraday rotation, scintillation or HF penetration dominate? | [Plasma, irregularities and measured disturbances](ionosphere.md) |
| What can “omnidirectional” actually cover at a fixed or moving station? | [Antenna patterns, ground, obstructions, noise and diversity](antennas-and-local-channel.md) |
| Should Matrix Auto TX set power by elevation? | [Proposed UHF and VHF steps, measured loss, pass geometry and transponder sharing](auto-tx-elevation.md) |
| Which amateur SSB transponders have recent evidence of operation? | [Worldwide inventory and frequency plans](operational-ssb-satellites.md) |
| How do real transponders differ, and what can drift, overload or turn off? | [Spacecraft studies and mode restrictions](spacecraft.md) |
| When does a weak signal matter to other users? | [Two-leg link budget, shared loading and interference](link-and-coexistence.md) |
| How do sample rate, station UTC, RF reference and command time differ? | [Clock stability and measurement](clocks-and-stability.md) |
| What evidence is specific to the proposed transceiver? | [IC-7100 manuals, laboratory measurements and open tests](ic-7100.md) |
| What does the current modem do with the corrected signal? | [Matrix waveform, acquisition, drift and completion](matrix-receiver.md) |
| Are the intended traffic, identification, automation and emission permitted? | [Operating boundaries and examples from the US and UK](operating-boundaries.md) |
| How do errors combine, and how could useful reliability be demonstrated? | [Scenarios, uncertainty budgets and evidence design](scenarios-and-evidence.md) |
| What could a satellite selector, map and editable correction workflow look like? | [Possible interface, radio and native implementation options](satellite-tab.md) |
| What might a native Data Pump implementation consume and produce? | [Integration choices, numerical libraries, coordinate frames, timing and tests](satellite-integration.md) |
| Which parts of Gpredict can an operator or developer use? | [Gpredict versions, controls, file formats and limits](gpredict-reference.md) |
| Where do fresh elements, transmitter information and reports come from? | [Orbit providers, access policies, caching and provenance](orbit-data-sources.md) |
| How do fixed columns, modern IDs and OMM fields map to SGP4? | [TLE, Alpha-5, OMM and a worked numeric record](tle-and-omm.md) |
| How closely do two calculation paths agree on archived inputs? | [Compiled Gpredict comparison for LEO and near-equatorial synchronous orbits](tracking-comparison.md) |
| How could Gpredict, Hamlib and the radio share a station with Data Pump? | [Control protocol, ownership and verified dummy exchanges](station-control.md) |

## What a first implementation might prioritize

A receive-only pass planner and replay tool would allow comparison without using shared satellite power. The [tab study](satellite-tab.md) sketches a list and world map, dated orbit or correction paste with preview and rollback, automatic population and locking of the relevant Console fields, and separate decisions about hardware control. A key integration detail is that [Matrix uses a rounded nominal transmit carrier and exact FEC label](../../../docs/matrix-modem.md#frequency-and-fec-channels) for its keyed schedule. Both stations need one agreed logical identity, even as their physical dials move in different bands. Independently selecting the existing VHF and UHF presets can also select incompatible rates.

A single IC-7100 is a plausible starting point for receive measurements. An isolated second receiver or other demonstrated simultaneous monitoring arrangement changes the options for self-return. Fixed dials with moving audio, occasional radio retuning plus continuous digital correction, wider sampling and deliberately choosing a slower part of a pass all deserve comparison. The best choice is unsettled. A different protocol, antenna diversity, better clocks or simply using a better opportunity might be more effective.

The most discriminating missing evidence is a **calibrated, as-issued comparison across complete passes**, including missed opportunities. Record actual tuning and sample time, estimate what a prediction made 1–72 hours earlier would have left, compare an independent reference or later station, measure the satellite noise contribution, and replay the resulting impairments through the complete native receiver. Keep access delay, correct complete messages, false alerts, receiver throughput and effects on other listeners separate. The [staged design](scenarios-and-evidence.md#evidence-that-could-distinguish-proposed-solutions) specifies controls, holdouts and stopping rules.

There is no proposed live test frequency. For example, [AMSAT's FO-29 licensing notice](https://www.amsat.org/ans-081-amsat-news-service-bulletins/) rules out digital operation on that analog transponder despite the informative historical FT8 report. Verify current mode, control, allowed traffic, identification, coding and operator policy for the actual stations. The ability to decode a signal or the absence of complaints establishes none of these.

## Evidence, scope and reproducibility

This is a targeted narrative review and a set of reproducible calculations. Sources are linked beside the claims, with study geometry, sample selection and access limits where relevant. Peer-reviewed measurements near the bands and orbit of interest receive the most direct weight for natural effects. Different-frequency experiments, reverse-link measurements, two-way radar, GEO, GNSS and simulation supply mechanisms and conditional scales. They do not define the population of amateur passes. Conference papers, abstracts and preprints have narrower evidentiary roles. Manuals, laboratory reports, operator notices and source code are the appropriate evidence for their respective hardware, operating and software claims. Reports of activity can go stale. No catalog or schedule here is a live status service.

The [earlier Fable-5.2 study](../Fable-5.2/README.md) remains available with its evidence reviews and theoretical calculations. This collection tests the transfer of a time correction across sites and later passes, quantifies its dependence on unknown clocks, evaluates coincident access and receiver filter travel, and relates local noise to the proposed low impact. The earlier [altitude and age ranges](../Fable-5.2/20-orbit-prediction-and-timing-error.md) are useful hypotheses for stress cases. The comparisons here do not justify treating them as limits or assuming every element error reduces to an along-track shift. Different geometries and rotation conventions also change nominal overhead rates.

The original source review refers to repository revision `d6995d1ff8e3bf7feec297b8a3396d671162a418`. The Gpredict and Data Pump integration supplement used `641714b3a6b4861546bc489c7155b9acd4cd47cc`. No user site, jurisdiction, antenna installation, traffic profile or delivery objective was inferred. The historical examples specify their own assumed inputs.

* [Theoretical calculations](calculations/limits.py) and [values](calculations/limits.txt) use the Python standard library for geometry, error propagation, aperture loss, frequency placement, link arithmetic and simple reliability examples.
* [Historical geometry](calculations/historical_geometry.py), [tabulated output](calculations/historical_geometry.txt) and [plot generator](calculations/pass_figure.py) use five archived element pairs and the pinned SGP4 package. See [reproduction instructions and limitations](historical-replay.md#reproduce-and-challenge-the-calculation).
* [Tracking comparison](calculations/tracking_comparison.py), [Gpredict calculation driver](calculations/gpredict_point.c), [input CSV](calculations/rs44-mean-elements.csv) and [output](calculations/tracking_comparison.txt) record a separate numerical comparison. See the [build and reproduction steps](tracking-comparison.md#reproduce-offline). The [local Hamlib check](station-control.md#local-dummy-checks) used the dummy backend without a physical device.
* The passive-orbit supplement builds on repository revision `8fa3ca8bbc10e3e830d05e35d3129c93b76a5a3b`. The [prior update and archive replay](calculations/passive_fit.py) and [initial orbit search](calculations/passive_initial.py) have [reproduction instructions](passive-replay.md#reproduce-offline) and retained [simulated update](calculations/passive_synthetic.txt), [initial search](calculations/passive_initial.txt) and [measured VHF](calculations/passive_measured.txt) results.
* The single-radio study builds on repository revision `e29fd2eb52b12d69ed841211d50c2ef9447baee5`. The [FT4 test vectors](calculations/ft4_audio.cpp) have a [decoder transcript](calculations/ft4_audio.txt) and [reproduction procedure](ft4-search.md#reproduction). The [outage calculation](calculations/recovery.py) and [results](calculations/recovery.txt) model coverage and orbit estimation assuming frequency observations are available for in-band bursts. The studies cover different stages and do not measure end-to-end acquisition.
* These programs reproduce research numbers only. They contain no operating receiver, on-air control, network fetch or alternative Matrix implementation. No decoder, actual station, transmitter, interference or delivery qualification is claimed.

# Existing station-specific evidence for TO-108

Research synthesis, 29 December 2026 UTC. These are observations and
analyses already recorded in this repository, not new measurements and not
proof that today's station, remote receivers or satellite state are the
same. Follow the source links for captures, settings, times, assumptions
and negative controls. A receiver that finds no message cannot by itself
distinguish an inactive relay from an active relay whose signal was missed.

## What the previous passes actually established

| Date, UTC | Transmit and observations | What remains unresolved |
|---|---|---|
| 22 December | Three TO-108 FT4 plays had verified PTT, completed local audio and return to listening; no inbound FT message was decoded. [Field summary](../../../satellite/Astra-6.3/field-lessons.md#what-each-trial-established) and [original test](../../../satellite/Astra-6.3/jo97-to108-field.md). | The completed audio and PTT are not a measurement of received RF, transponder availability or successful forwarding. |
| 27 December | One 131.072 s interleaved Matrix transmission, nominal 435.275 MHz up / 145.930 MHz down, beginning 05:19:23.136 UTC, produced no confirmed word at either Fort Worth or KD5OH in New Mexico. The 145.890/145.910 MHz pre-checks at the two receivers did not confirm a carrier. The original [detailed report and captures](../../../satellite/Astra-6.3/measurements/to108-matrix-20261227/README.md) record transmit control, receiver timing, replays and conditions. | The two receiver paths and relay availability were not independently measured. Neither an inactive relay, insufficient link margin, a missed frequency, nor a station or acquisition fault is demonstrated as the cause. |
| 28 December | Two 57.344 s Matrix transmissions began at 03:54:30.784 and 03:56:15.232 UTC at the same nominal frequency pair. No confirmed word was found at Fort Worth, New Mexico or West Virginia, and no beacon was confirmed in the 145.910 and 145.890 MHz listening periods. The [field record](../../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/README.md#transmissions-and-reception) includes the captures and analysis. | Full-word and hypothesized intermittent searches, offset/drift checks, suppression and a separate CW-envelope test did not confirm a return. These finite searches cannot prove the entire time-frequency search space empty or prove that the relay was off. |

For the 27 December attempt, the waveform used 15.625 baud, 62.5 Hz
tone spacing, 64 ms placements and 16 copies; four ten-bit words were
interleaved together. Uplink Doppler correction was applied. The radio
command was maximum UHF power, nominally 35 W, but the operator observed
rapid substantial Po meter variation; logged running peaks do not measure
mean radiated RF or establish the cause. Reconstructed PCM had near-constant
window power, which narrows one hypothesis about the generated audio but
does **not** measure the actual USB or RF envelope. See the [power and
reconstruction details](../../../satellite/Astra-6.3/measurements/to108-matrix-20261227/README.md#transmission-and-power-indication).

For the 28 December second attempt, estimated elevations were about 38°
at Cedar Park and Fort Worth, 15° in New Mexico and 16° in West Virginia.
The report modeled both that TO-108 pass and a nearby JO-97 test in eclipse;
it does not establish the state of either spacecraft. A JO-97 message from
the same session was recovered in an **offline** replay after tuning and
conditioning. This shows useful station operation on that separate route,
not a calibrated TO-108 control or a guarantee of identical path and
receiver conditions. [Details](../../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/README.md#why-the-two-bright-lines-look-alike).

## A misleading bright line and a tuning lead

The second 28 December KD5OH TO-108 capture contained a strong line whose
estimated ground RF median was 145.931451, 145.931452 and 145.931455 MHz
before, during and after DATA, respectively, while the predicted downlink
changed by −841 Hz during the sampled DATA. The numbers are replay bin
locations, **not** an absolute calibration. The line predated and outlasted
the transmission; it was not identified as the wanted return. Subtracting
a moving satellite prediction can make a fixed ground-RF line appear to
move in satellite coordinates. The source of the line is unknown; a
second signal could coexist with it. See the [measurement method and
table](../../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/README.md#why-the-two-bright-lines-look-alike)
and [interference analysis](../../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/interference.md).

The previous [frequency-stability review](../../../satellite/Astra-6.3/satellite-frequency-stability.md#to-108)
records a **+0.80 kHz operator setting** from [7L1ETP](http://blog.livedoor.jp/junta_o/archives/51030746.html).
It can motivate a *candidate search hypothesis*: it is outside a
zero-centered ±435 Hz search. The figure is an operator's tuning setting,
not a calibrated, independently repeated spacecraft oscillator offset,
drift rate, current correction or bound. The original page could not be opened, but indexed text of that original article confirms the 0.80 kHz TO-108 table entry and describes its IC-9700/SATRACK values as approximate and radio-dependent. The article dates to 2021 with revisions through February 2022; the individual observation date is unspecified. Its precise leg and SATRACK sign convention still require verification before turning it into a radio setting. The nearby northbound/southbound difference in that article refers to AO-73, not TO-108. Beacon and
transponder frequency errors also need not be interchangeable.

## Controlled signal injections are not satellite reception

For the 27 December recordings, offline signals were injected **in memory**
after Doppler and timing correction and gated using a hypothetical two-second
on / five-second off pattern. At an assumed 25 dB-Hz on-state, the first
frequency, timing and phase set gave 0/6 full completions without the
experimental filter and 6/6 with it; a second set gave 0/4 and 1/4,
respectively. Removing the imposed drift did not change that latter result.
The trials reused two real noise records; the adopted noise density included
interference. This supports studying conditioning and alignment sensitivity,
but is neither independent trial evidence for field reliability nor a
calibration of RF sensitivity. See the [injection protocol and outcomes](../../../satellite/Astra-6.3/measurements/to108-matrix-20261227/README.md#replay-and-controls).

For a separate JO-97 recording, a persistent-line suppression/weighting
comparison recovered the known message where an untreated replay did not.
The same study documents cases where suppression overlaps wanted tones,
and other recordings for which unconditional conditioning loses wanted
reception. It is an offline diagnostic, not an established live automatic
receiver improvement. Preserve both clean and conditioned paths in any
future evaluation, and assess false detections, physical quiet decisions,
timing, independent backgrounds and unseen passes. [Interference study](../../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/interference.md#design-checks-for-automatic-use).

## Practical implications for another attempt

* Preserve the original UTC, actual RF tuning commands and their timing,
  orbit epoch, site locations, receiver passbands and sample timing; these
  enable the prior recordings to be compared with a new pass. Web receiver
  network packet arrival time is not necessarily RF sample time.
* A return should be associated with the actual keyed and unkeyed pattern,
  the two-leg Doppler geometry and an independently checked receiver, not
  with a bright or apparently stationary waterfall line alone. A known
  pattern and repeated off intervals can challenge the persistent-line
  explanation; interference can still imitate a pattern by chance.
* Treat beacon presence, transponder forwarding and onboard translation
  frequency as distinct observables. No beacon at the previous sites does
  not establish that a future relay is inactive, and a beacon alone would
  not prove that the transponder is forwarding.
* Test the station transmit chain and local interference with suitable
  independent measurements when available, and preserve the previously
  unmeasured RF power envelope as an open question. A suitable test load
  is a way to investigate the radio/drive chain without assuming a
  satellite or receive path is functioning.
* Existing simulations assumed specific relay gain, losses, geometry and
  a periodic outage gate. Their output is conditional on those inputs;
  it does not qualify an actual pass, threshold or required power. The
  original report records small trial counts and the limits of its
  [modeled link budget](../../../satellite/Astra-6.3/measurements/to108-matrix-20261227/README.md#model-and-field-evidence).

# Linear relay interruptions and Matrix planning

Evidence review, 23 December 2026. This supplements the
[compiled catalog](compiled-catalog.md), [spacecraft health review](spacecraft-health.md)
and [operating requirements](operating-requirements.md). Reports describe
particular observations and operating states. They do not establish a
guaranteed maximum fade, a current duty cycle for every pass, or a probability
of message delivery. The following are engineering implications to test.

## Evidence by catalog mode

| Mode | Evidence and limits | Planning implications |
| --- | --- | --- |
| TO-108 U/v | [AMSAT](https://www.amsat.org/live-linear-satellites/) describes approximately 2 s on and 5 s off, with carrier-only beacons. An [operator report](https://ham-radio-tech-notes.groups.io/g/main/topic/satpc32_doppler_entries/105640639) describes a roughly 6 s opening followed by minutes without service. The observations need not describe the same state. The [catalog survey](operational-ssb-satellites.md) explains why a telemetry reception does not prove translated service. | Test the 2/5 s cycle at unknown phase and longer interruptions. A cycle is a scenario, not a reliable clock or assurance of service. Count surviving coded observations and test complete messages and closure. |
| RS-44 V/u | [AMSAT](https://www.amsat.org/two-way-satellites/rs-44/) attributes short deep fades to rotation of the satellite and attached upper stage. An [operator's 2022 account](https://r3radioresearch.com/p/ft4-satellite-operations/) reports about 20 dB fading for 10–20 s and sometimes about a minute. Neither source provides a measured period, distribution, or independent uplink/downlink pattern. The [2023 Canadian account](https://www.rac.ca/mivahih/2023/10/November2023TCA_small.pdf#page=26) reports little improvement from more uplink power during deep fades. | Exercise finite-depth fades and variable gaps, including rare longer stress cases. Do not assume an exact seven-second cycle or that more power removes a downlink null. Avoid forcing minute-long words for every ordinary pass. |
| AO-73 U/v | The [FUNcube team](https://funcube.org.uk/overview/) describes an uplink passband up to 15 kHz higher when cold. [AMSAT-UK, December 2023](https://amsat-uk.org/2023/12/13/ao-73-back-in-transponder-mode/) reported reduced battery capacity, resumed transponder operation and approximately 30 rpm spin at that time. The old operating schedule has changed across periods. | Track passband displacement separately from ground Doppler. Test spin fades, service changes and recovery across uncertain temperature states. The 2023 spin rate does not predict today's fade period or depth. |
| JO-97 U/v | [AMSAT, May 2021](https://www.amsat.org/ans-129-amsat-news-service-weekly-bulletins-for-may-9-2021/) reports the relay returning while telemetry stayed off, including sunlight and eclipse operation. A listener reported frequency jumping during an apparent eclipse reboot. [AMSAT's linear list](https://www.amsat.org/live-linear-satellites/) lists telemetry inoperative. | Test an occasional frequency step and reacquisition independently of orbit error. No established reboot period or jump magnitude supports a fixed outage calendar. Telemetry absence alone cannot disable the relay. |
| AO-7 A and B | The [2024 conference paper](https://www.amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf#page=35) describes solar-only operation, daily switching in continuous sunlight, preference for B after power recovery, and load-related chirp on translated signals. Constant-envelope beacon observations differed. [AMSAT](https://www.amsat.org/two-way-satellites/ao-7/) describes eclipse loss and commanded modes. | The modes share one spacecraft. Test unknown daily phase, illumination and load changes, and mode loss. A fixed 90-minute switching schedule is unsupported. Longer interleaving cannot bridge an entire unavailable mode. |
| FO-29 V/u | [JARL's March 2026 explanation](https://www.jarl.org/Japanese/3_Fuji/fo29-status202603.pdf) describes undervoltage shutdown, possible total loss of power and restart on return of solar power. [AMSAT's licensing notice](https://www.amsat.org/ans-081-amsat-news-service-bulletins/) identifies SSB/CW restrictions. | Model availability and restart history, and respect the mode restrictions. Illumination does not guarantee service. A restart is not a short periodic fade. |
| QO-100 NB | [AMSAT-DL](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/) specifies operating segments and monitoring. A [2020 frequency study](https://www.pabr.org/radio/qo100lo/qo100lo.en.pdf) observed small variations including during eclipse with continued transmission. [Operator settings changes](https://amsat-dl.org/anpassung-der-betriebseinstellungen-des-nb-transponders-von-qo-100/) demonstrate gain can change. | Retain an ordinary continuous scenario with bounded frequency variation and shared gain changes. No comparable short recurring blackout was established. Apply the narrowband operating rules and converter uncertainties. |

Receive-only entries LASARsat, SO-50 and ISS are diagnostic targets, not
additional Matrix linear paths. Their beacon or FM activity does not establish
an available translated SSB relay. See [the catalog](compiled-catalog.md)
and [FM receive targets](fm-receive-targets.md).

## Finite-word interruption bounds

For an ideal repeating cycle of period P = 7 s, usable interval a = 2 s and
blackout b = 5 s, write word duration T = nP + r, 0 <= r < P. Across all
start phases the usable time lies between n a + max(0, r - b) and
n a + min(r, a). This assumes rectangular all-or-nothing reception and
continuous signal energy while on. A 1.536 s word can vanish entirely.
A 5.120 s word has a minimum of 0.120 s on. A 7.168 s word has at least
2.000 s on, and a 14.336 s word at least 4.000 s on. These are time bounds,
**not decoding guarantees**. A word covering one cycle can still lose
particular tones, and synchronization, FEC, receiver search and quiet-slot
completion determine the outcome.

The asymptotic usable fraction is 2/7. Its ideal average energy penalty is
10 log10(7/2) = 5.44 dB. Applying that average to every short word can hide
total erasures. For finite fades, use linear energy integration over the
actual tone times and distinguish uplink fade, downlink fade and forwarded
noise. A 20 dB signal fade is one hundredth of nominal signal power during
the fade. Decoder noise, interference and frequency steps may make recovery
worse than an energy-only estimate suggests.

Compare candidate plans at multiple cycle phases, with independent start
times for the message and with the entire train and completion observations
inside the pass. Longer words consume pass time and can increase exposure
to drift. Test a fully erased interior word, a gap resembling end of message,
and an outage lasting beyond the pass. A fade cannot be distinguished from
intentional silence from one observation alone. The receiver needs bounded
completion behavior and may have to report an incomplete message.

The physical passband and frequency acquisition limits matter after recovery.
For AO-73 a shifted uplink can miss the spacecraft filter; for JO-97 a
restart can displace the received carrier. Neither problem is solved by
increasing copies alone. Wider search costs CPU and can require coordinated
radio retuning outside the audio passband. Preserve the waveform's public
geometry and keep orbit, oscillator and transponder offsets distinct. Check
actual native reception at multiple phases before claiming tolerance.

## Implemented planning rule

[Relay gaps](../../../docs/matrix-satellite.md#relay-gaps) selects a
spacecraft-dependent design case. It is a shared waveform input. The
operator can change the single-gap duration or turn off this reserve.
These values are engineering choices, not inferred maximum outages.

* Auto requires at least two cycles per word for TO-108. For a single
  blackout of duration D, require at least 2D per word. Auto uses 10 s
  for RS-44 and 1 s for AO-73. The latter is a sensitivity case on the
  scale of half a turn at the historical rotation rate. There is no
  measured one-second null distribution. On TO-108, a manually selected
  gap also retains the cycle, taking the worse of the two bounds. It
  does not promise recovery from both impairments occurring together.
* The other linear LEO modes have no automatic finite-gap assumption.
  Their distinct power, thermal and operating constraints still apply.
  The operator can request a bounded gap if warranted. GEO retains
  its independent oscillator and service model. Neither FM nor beacon
  observations establish linear service.
* For tone duration t, use at most T − D − 2t of intact time in the
  single-gap case. For the periodic case subtract 2(n + 1)t from the
  worst-phase usable time derived above. This conservatively discards
  up to one partial tone for each possible switching edge. Round down
  to complete placements and clamp at zero. For example, at 62.5 Bd
  the 14.336 s TO-108 word contains 896 placements. At least 4 s of
  modeled on-time minus six 16 ms edge allowances leaves 244 placements.
* In [the native link planner](../../../src/matrix/link_plan.cpp), write
  N for all placements, f for the retained fraction and K for the
  existing minimum count implied by score saturation, occupied positions,
  search threshold and diffuse-power allowance. Reject N f ≤ K.
  Relative to the same uninterrupted candidate, the additional required
  block energy in dB is

      −10 log10(f) + 5 log10((1 − K/N) / (1 − K/(N f))).

  Keep the full noise look count. The receiver has no erasure labels.
  The saturation correction is a planning approximation, not a bound on
  decoding probability. Keep the ordinary carrier, drift, workspace,
  complete receiver work and pass duration checks. A candidate that
  fails cannot silently revert to a short unprotected word.

These are reproducible native planning examples using the catalog uplink
center, shared on-state C/N₀, **13 dB** reserve and Auto gaps. Each row
is one coded DATA word before the message's other words and quiet slots.
The numbers describe the selected profile, independent of whether a
particular station can produce that signal or finish before loss of view.

| Relay | dB-Hz | Bd | Copies | Word (s) | Budgeted lost tones | Margin (dB) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| TO-108 | 45 | 62.5 | 28 | 14.336 | 72.8% | 13.53 |
| TO-108 | 40 | 31.25 | 48 | 49.152 | 72.6% | 13.17 |
| TO-108 | 35 | 15.625 | 106 | 217.088 | 73.3% | 13.09 |
| TO-108 | 30 | — | — | No fit | — | — |
| RS-44 | 40 | 62.5 | 40 | 20.480 | 49.0% | 15.09 |
| AO-73 | 40 | 62.5 | 6 | 3.072 | 33.9% | 13.98 |

## Native recovery checks

The [interruption replay](../../../tests/test_satellite_interruptions.cpp)
uses the existing CPU receiver, public amateur test configuration, two
ten-bit payloads (173 and 841) and two quiet slots. Require both payloads
in order, exactly one completion after the DATA and no input gaps. In
the flat cases below, oscillator error, Doppler, delay and spread are
zero to isolate the named impairment. Background noise is present.

* At 48 dB-Hz with 8 dB reserve, TO-108 recovered both words at phases
  0, 2.5 and 5.75 s. With the short continuous profile, reception
  succeeded with no gate and both words disappeared when DATA began
  at phase 2 s. With protection at 40 dB-Hz and 13 dB reserve, both
  words recovered at phase 2 s.
* A separate scheduled TO-108 case uses the dated orbital fixture,
  colocated stations at the subpoint, declared 16 dBi antennas, 0.1 W,
  45 dB-Hz shared reference, 8 dB reserve, exact orbit, declared
  oscillator motion and the reference relay. The physical link supplies
  received power independently of the requested reference. The receiving
  station constructs its own matching profile. The simulator applies the
  seven-second gate at sample boundaries relative to DATA arrival, after
  propagation and before adding receiver noise. It retains the separate
  changes in path level. This checks the complete planning and simulation
  path under favorable geometry.
* At 48 dB-Hz and 8 dB reserve, RS-44 recovered through a 10 s fade at
  −20 dB both within the first word and straddling the word boundary.
  It also recovered through a 20 s fade at −20 dB with the explicit
  20 s setting. In a separate 60 s complete blackout, both Auto words
  disappeared and no completion was reported. This stress control is
  more severe than the cited finite-depth fade.
  The AO-73 example uses a one-second full gap. The JO-97 example
  selects 1 s and changes the carrier by 90 Hz during the gap around a
  word boundary. These chosen values exercise the existing search.
  They do not establish a distribution of real restarts or recovery
  outside the audio filter.

**Choosing the RS-44 default.** A bounded comparison used the same flat
replay with shared 40 dB-Hz, 13 dB reserve, the catalog uplink center and
one 20 s fade of −20 dB starting 0.125 s into DATA. With fresh backgrounds,
Auto recovered both words and closed correctly in 3/3 trials. Selecting
20 s also succeeded in 3/3, increasing each word from 20.480 to 40.960 s.
This favors keeping the shorter ordinary allowance when pass time is
scarce. The first case exceeds its design gap and does **not** establish
13 dB of remaining margin during that fade. Some signal still gets
through a 20 dB null. For deeper, longer interruptions prefer the 20 s
setting if the entire train fits. Neither setting covers indefinite
loss of service. These few selected cases cannot estimate reliability.

Run the Matrix group, or build the satellite test targets and run
`ctest --test-dir build/dev -R '^satellite_(interruptions|transfer|link|live|health)$' --output-on-failure`.
[Pass checks](../../../tests/test_satellite_transfer.cpp) cover the
short-window rejection and separate power, command and mode constraints.
The simulated cycle has an illustrative UTC origin. Live scheduling does
not infer the relay phase or use simulated battery and command schedules
as current information. A whole-word loss can still look like silence.
No receiver completion, automatic response or over-air signaling rule
was added. The examples establish neither an over-air success rate nor
an optimum trade-off between extra airtime and protection.

**Local validation, 23 December 2026.** The development GUI built.
The combined Matrix and shared contract run passed 71 of 72 distinct
checks, including the full GUI check and all 28 contract checks. The
continuous, non-satellite 164 dB link replay missed once at reserve
(8.066 against 8.50), then the unchanged replay suite passed on fresh
noise. See the [continuous reference results](../../../docs/matrix-modem.md).
The expanded interruption fixture with fixed orbital elements passed
twice, including the live preflight comparison and long blackout control.
These were software tests without radio transmission or hardware timing
qualification.

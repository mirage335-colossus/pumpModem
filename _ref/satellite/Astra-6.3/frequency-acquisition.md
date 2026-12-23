# What the RS-44 frequency measurements predict

22 December 2026 · Evidence and implementation limits

The [Matrix receive procedure](#matrix-receive-procedure) below distinguishes
the continuous prediction, discrete radio commands, in-filter search and
evidence needed to attempt a narrower continuation.

**Use a broad initial search, then keep the calibration local to a receiver
and a satellite mode.** The measurements support a displaced receive window
on RS-44. They give much weaker evidence for the exact uplink correction.
The most useful independent test so far is the second Cedar Park pass.

## Evidence by observable

| Observation | Approximate offset from the nominal plan | What was actually compared |
|---|---:|---|
| [SkyRoof operating guide](https://ve3nea.github.io/SkyRoof/users_guide/frequency_scale.html) | −1900 Hz | Example of aligning the RS-44 beacon on a waterfall. The operator checks the uplink separately against their own return. |
| [FT4 operator account](https://ericaslab.dev/post/ft4_on_sats/) | −2000 Hz | Typical RS-44 tuning adjustment with variation over time. No calibrated time series. |
| [OE5HKT project report](https://www.oeradio.at/en/doppler-tracking-ic-705-wifi-ai-project-rs-44/) | 2400 Hz magnitude | Downlink displacement. Two early passes, including an operating error. The cited passage does not establish the sign. |
| [Cedar Park earlier pass](rs44-morning-pass.md#why-the-earlier-receive-offset-could-hide-an-uplink) | −2603 and −2607 Hz | Two keyed lines 216 s apart. Partial Morse identification. The two clips belong to one pass. |
| [Same morning, transmitted FT4](rs44-morning-pass.md) | −2642 Hz | Inferred local return from a distant receiver and common callers in a different slot. The local radio could not hear its own transmission. |
| [Cedar Park later pass](measurements/dec22-second-pass/beacons/README.md) | −2652 to −2647 Hz | Three complete RS44 words near 1348–1353 Hz above the reconstructed 435.601 MHz reference. One additional pass. |

The later recording shifts the interpretation. A prior near −2600 Hz
still found the signal, but the reported cross-pass difference of roughly
37–52 Hz exceeds a 24 Hz same-pass conflict check. There is no basis here
for a weeks-long fixed correction, a single secular drift rate or a
population distribution. Radio references, catalog choices, recording times
and frequency conventions differ. The two operator reports near −2 kHz
support including that region even though a −2600 ±500 Hz gate would miss it.

The [IC-7100 specification](https://www.icomjapan.com/lineup/products/131/?open=1)
gives ±0.5 ppm stability. The corresponding scales are 218 Hz at 435.605 MHz
and 73 Hz at 145.965 MHz. Neither is an absolute measurement of this station.
For perspective, attributing 2600 Hz entirely to instantaneous range rate
would require about 1.79 km/s of radial error at the beacon frequency.
A sufficiently stale orbit can make large errors. Check the time history
before assigning the cause. A single residual cannot apportion oscillator,
site, time, orbital and translator errors.

The [Doppler-only evidence review](passive-evidence.md) compares the amateur
CW result of [Oda et al.](https://doi.org/10.2322/stj.7.33) with the more
restricted multi-pass pilot problem in [Deng et al.](https://www.mdpi.com/2072-4292/16/5/912).
Regular pilots, constrained orbit families and an accurate reference clock
are consequential advantages. Neither study establishes the thresholds
below. [Passive tuning](passive-tuning.md) explains why saving absolute
received RF preserves more information than rewriting a TLE from a dial error.

## What the receiver does

* The [shared gate](../../../include/datapump/satellite/frequency_reference.hpp)
  admits ±500 Hz about predicted direct-carrier RF. Only NORAD 44909 at
  435605000 Hz adds the continuous interval −3100 through −1400 Hz.
  That is the envelope of ±500 Hz about −2600 and −1900 Hz. It leaves
  an intentional gap to nominal when geometric Doppler is known.
* One USB slice cannot reliably cover both intervals. For a cold start
  [the tuner](../../../include/datapump/satellite/beacon_acquisition.hpp)
  tries −2250 Hz in three 30 s UTC windows out of four and nominal in
  the fourth. At 1550 Hz audio the displaced edges land at 700 and
  2400 Hz before residual motion. **A short isolated visit can miss the
  other hypothesis.** Continuous Beacon following gives both a turn.
  A coherent recent arc takes priority. After 90 s without support the
  alternate hypothesis gets one turn in four. A wrong estimate can still
  cost a visit, particularly near the horizon or during fading.
* Blind search has unknown geometric Doppler. Expand both intervals by
  ±30 ppm and take the union. At this frequency the envelopes overlap.
  For example, −14 kHz total is reachable even though subtracting just the
  nearest allowed geometric offset would put it in the narrow-search gap.
  Scanning does not train a narrow center. Storage and recovery accept the
  full raw envelope with a wider fitting allowance. A valid radio slice
  alone cannot authorize an orbital correction.
* [The tracker](../../../include/datapump/satellite/beacon_track.hpp)
  compares stationary RF, stationary physical audio and moving lines.
  Learning needs at least four separated hits, motion spanning at least
  32 Hz and an interior level. The matching tolerance is 12 Hz. Stronger
  competing peaks, the physical dial history and conflicts matter. A moving
  line still need not be the expected spacecraft.
* Each pass contributes one median from at most eight summaries, sampled
  about ten seconds apart. A gap of at least 1800 s separates passes.
  Keep at most eight pass summaries younger than 24 hours, with at least
  two for a combined estimate. This gap is a proxy for independent LEO
  visits. It cannot certify independent measurement errors. Use the median
  of the pass medians. The displayed radius adds 12 Hz to the larger of
  the maximum absolute deviation and 1.4826 times the median absolute
  deviation. It is an acquisition allowance with no confidence level.
* Conflicting centers more than 24 Hz apart retire the lock for 90 s.
  Only the displaced RS-44 reference allows up to 64 Hz **between** passes.
  This empirical allowance accommodates the two local visits with modest
  headroom. It could reject some real shifts or retain coincident signals.
  The active beacon follows the current coherent arc. The multi-pass estimate
  helps reacquisition and can center RS-44 relay RX on the same station
  when site uncertainty is at most five miles. An explicit RX setting wins.
  Broad motion screening remains active so a new line can contradict a prior.
* [Snapshot replay](../../../include/datapump/satellite/beacon_history.hpp)
  recomputes the residual from absolute RF with the matching receiver tag,
  observation time, reference, saved site, elements and applicable adjustment.
  Matrix saves observations on request. Legacy can reuse them and can learn
  from the same USB audio sent to its monitor in Beacon mode. New Legacy
  estimates are local to that panel. Neither tab uses decoded content to
  choose a transmit correction, solicit a reply or send a message.

## Direction and sign of a correction

Let U and D be nominal relay centers, x the agreed displacement on the
uplink, s equal to −1 for inversion or +1 otherwise, and q equal to
1 minus the receding radial speed divided by the speed of light. Evaluate
q separately for each ground station. Before radio audio and converter
offsets, the Matrix physical centers in Hz are

    ground TX = (U + x + TX trim) / q_up
    ground RX = (D + s × x + RX trim) × q_down

If the actual translator contributes b Hz, the resulting approximate
downlink residual from these terms is
`(b + s × TX trim − RX trim) × q_down`. This makes opposite-direction
mistakes easy to spot. An inverting return 250 Hz high can call for
**+250 Hz on TX** if established by repeated calibrated observations of
one's own uplink. Moving RX up 250 Hz instead just follows that return.
Applying both would overcorrect. A wrong time derivative still smears a
signal even with a perfect center. See [JO-97's continuous FT correction](jo97-uplink.md).

Matrix and Legacy store separate operator settings by NORAD number and
nominal downlink, so AO-7 A and B stay separate. The selected channel and
the physical corrections have different jobs. The nominal Matrix carrier
still determines the common waveform. Legacy pairs its cursor, sidebands
and search offset before applying a calibration. At RS-44's automatic FT
setting the −2600 Hz starting reference plus 900 Hz search placement gives
−1700 Hz RX. The physical TX starts at −900 Hz. Replacing RX with −1900 Hz
therefore moves this dial up 700 Hz and leaves TX alone. See the
[Legacy examples](../../../docs/legacy-frequencies.md) and
[Matrix controls](../../../docs/matrix-satellite.md).

For a single-radio check, select the spacecraft and follow its direct CW
beacon while visible. Leave Legacy Offset blank. Record the UTC interval,
dial history, observed RF, elevation, correction and whether the ID was
complete. A second verified pass at the same site can qualify receive reuse.
In Matrix, **Save predictions** preserves eligible observations for a later
launch or a return to Legacy. Apply a manual correction on each panel where
needed. An old setting may include that particular radio's error.
For a transmission check, compare a returned known tone observed at a
separate station against its expected downlink using that station's own
geometry. Repeat across the pass before interpreting a constant offset.
The acquisition procedure itself requires no transmission.

## Transfer limits and validation

RS-44 has a local comparison between beacon and relay. That deserves a
conditional receive prior. No fixed −2.6 kHz correction transfers to the
other satellites. [AO-73's operator](https://amsat-uk.org/2023/12/13/ao-73-back-in-transponder-mode/)
describes uplink receiver drift despite a trackable downlink.
[AMSAT's JO-97 account](https://www.amsat.org/ans-129-amsat-news-service-weekly-bulletins-for-may-9-2021/)
describes service without telemetry and a possible eclipse-related jump.
Other callers' compensators can also produce moving tones. A missing report
does not establish a required TX offset or a power deficit. FM activity,
ground-fed beacons and intermittent telemetry do not qualify for the
direct-carrier estimator. QO-100 retains dedicated converter and reference
controls. No offset here changes the available RF watts, receiver noise
floor or link capacity in dB.

**AO-73 is an important counterexample to a fixed passband check.** The
[FUNcube Team](https://funcube.org.uk/overview/) lists an inverting
435.130–435.150 MHz uplink and describes a cold passband as much as 15 kHz
higher. The nominal 435.140 MHz center can therefore correspond to a
435.155 MHz physical input before ground Doppler. Both modems accept a
measured +15000 Hz TX trim for this example and keep the original nominal
channel. The possible input envelope spans 435.130–435.165 MHz. The
instantaneous width is still 20 kHz. The extension is one-sided and used
also in courtesy checks. It neither commands +15000 Hz automatically nor
establishes the temperature on a particular pass. See the
[thermal scenarios](health-funcube-cas6.md). The +10 kHz entry on the
same operator page applies to another spacecraft.

The [CW test](../../../tests/test_satellite_cw.cpp) feeds the later recorded
audio to a fresh tracker and another with a **synthetic** prior arc at
−2603 Hz. Only the latter obtained a two-pass estimate within 5 Hz of
−2626.5 Hz. The three later clips alone counted as one pass. This held
both at recorded pitch and with the existing 150 Hz frequency translation. The
[Legacy test](../../../tests/test_satellite_legacy.cpp) instead uses two
synthetic arcs and a fake USB radio to check snapshot reuse and the receiver
boundary. It also revisits the same Legacy panel after only the Matrix
observations have changed. The [simulation check](../../../tests/test_satellite_simulation.cpp)
separates nominal reference hardware from displaced CW scenarios.
An explicit Listen RX trim shifts the simulated receiver independently of
the transmitted audio. A relay trim leaves the CW reference unchanged.
The [transfer test](../../../tests/test_satellite_transfer.cpp) moves each
dial against independent synthetic relay behavior. These exercises cannot
measure a field success rate. A useful next observation would pair raw,
time-stamped beacon residuals with isolated reports of the same station's
transmitted tone, including the remote reference and geometry, across
several illumination conditions. Test predictions on later unseen passes.

## Matrix receive procedure

### Which errors can be removed before acquisition?

For a stationary ground site and the selected orbit, predict range rate
and hence the desired physical receive dial at sample time. A real
transceiver follows with quantization and a delay. For a USB downlink,
let `f(t)` be the continuous desired dial including the selected RX window
and any converter, and `a(t)` the last acknowledged dial. Mix the real
audio down at the agreed audio center plus `f(t) − a(t)`. A high received
pitch therefore causes a higher mixing frequency. The Matrix radio
already uses the opposite TX sideband on an inverting relay. Negating
the receive correction again would double the error.

This use of a predicted trajectory has precedent. [Khalife, Neinavaie
and Kassas, IEEE VTC Spring 2021](https://ece.osu.edu/sites/default/files/2022-09/Blind_Doppler_tracking_from_OFDM_signals_transmitted_by_broadband_LEO_satellites.pdf#page=3)
remove predicted motion before estimating a slow residual. Their observable
uses OFDM structure. It cannot establish a residual bound for a translated
amateur signal. The [2025 LEO terminal synchronization study](https://www.mdpi.com/2673-4001/6/4/81)
also distinguishes initial detection, frequency estimation and uplink
precompensation. Its system assumptions do not give a passive listener an
independent measurement of the other operator's uplink. See the
[measured counterexample on JO-97](jo97-live-reception.md).

The [radio history](../../../src/satellite/matrix_tuning_history.hpp)
retains up to 180 s and 4096 entries per series. The live model uses a
local linear approximation for at most 1.5 s after each update. The
[converter](../../../src/matrix/audio.cpp) dates the first sample of
each chunk, integrates frequency and slope through the chunk, and splits
at known changes. A step in the physical dial does not imply a phase
measurement. CI-V confirms a command after the radio has acted. Small
steps use the last confirmed dial through the acknowledgement interval.
If a step of 10 Hz precedes the acknowledgement by 15 ms, the residual
phase can accumulate 0.15 cycle, even with perfect geometry. At 100 Hz
and a 100 ms interval, the same calculation gives ten cycles. A radio
may also mute or reset phase. Fitting an arbitrary radio event as orbital
motion could corrupt every later prediction.

Large unexplained changes above 100 Hz and deliberate window jumps start
a new capture generation. Unassigned audio, stale models, control loss
and transitions through TX are gaps. Only confirmed DATA from the current
generation can extend a window. A host ingress estimate includes device
buffering uncertainty. A stable sample clock is still needed. This method
does not recover filtered-out tones, estimate passband gain or train the
orbit on Matrix payloads.

### What should the radio visit?

The [window selection code](../../../src/gui/matrix/satellite_acquisition.hpp)
uses the active mode, the receive radius R accepted by the modem and the
duration T of a maximum word. A ±0.5 ppm engineering allowance for each of
two independent ground radios gives approximately 291 Hz total on
145.965 and 435.640 MHz. This allowance remains even with exact ephemerides.
The planner keeps a larger existing allowance when necessary. For additional
windows, add the local site range-rate allowance and the existing
[along-track sensitivity case](../../../include/datapump/satellite/orbit_error.hpp)
to the two-radio estimate, then subtract R. The age case is approximately
1 km plus 1 km per day from epoch. This is a sensitivity calculation,
with no TLE covariance or statistical confidence implied. A correction
already used in the trajectory is never added as an independent error.

| Mode | Primary and additional receive hypotheses |
|---|---|
| RS-44 | Start at −2600 Hz or a compatible multi-pass local estimate. Include the earlier −1900 Hz, the field interval and nominal translation. Nominal remains a separate hypothesis. |
| AO-73 | Start at nominal. For a fixed input on an inverting relay, a rising input passband can move the return higher. Try the [historical 8 kHz case](https://funcube.org.uk/working-documents/latest-two-line-elements/) within the possible range and sample intermediate returns. |
| JO-97, AO-7 A and B, FO-29, TO-108 | Start at each mode's own nominal frequency. Bracket material additional site and age uncertainty. A separate beacon, signal strength, or a short operator report does not establish a translator bias. |
| QO-100 | Use the configured converter and reference. There is no blind LEO window scan on GEO. |
| LASARsat, ISS and SO-50 | No Matrix relay search. Their independent monitoring paths remain separate. |

For AO-73 the [operator's cold limit](https://funcube.org.uk/overview/)
and [receiver drift account](https://amsat-uk.org/2023/12/13/ao-73-back-in-transponder-mode/)
constrain an input hypothesis. A fixed uplink at offset x from the center
of a 20 kHz band can remain inside a passband shifted higher by at most
`min(15 kHz, 10 kHz + x)` for the carrier alone. Occupied bandwidth reduces
usable room further. A peer already correcting its own uplink may instead
be heard at the nominal downlink. Nothing here automatically commands the
cold correction on TX.

The additional sweep is bounded. Generic excess below about 15% of R alone
does not trigger retuning. A step is approximately 1.5 R with duplicate
suppression, and generic extra reach is capped at 12 steps per side.
Each alternative is visited for at least `max(20 s, 3T + 3 s)` when
continuously tracking that mode. The preferred center gets twice that
time between alternatives, or four times with a validated bias. DATA
holds the current window for a further dwell from the last admission.
These are engineering choices. They trade a chance to find a displaced
signal against losing a short message at the original center. Large site
errors, short or interrupted passes, late arrivals and very long words
can prevent a scan from completing. This is not simultaneous coverage.

### Narrowing without changing the peer

The original broad energy decision and its available overlapping windows
take precedence. The additional fixed-dial [continuation estimator](../../../src/matrix/mfsk_frequency.hpp)
uses spectra aligned to already admitted tone positions. Normalize each
look by its total energy. Require a peak excess of at least five times
the square root of the number of contributing looks, with bounded weight.
This is a quality gate, with no Gaussian false-alarm interpretation.
Require consecutive qualified estimates to agree within one bin plus
two word durations of declared slew. Combine them by weight. Allow for
one bin, observed disagreement and two word durations of slew through
the next decision. If this cannot narrow the aperture, skip the retry.
Bins are 31.25 or 15.625 Hz according to the coded FSK geometry.

The [native receiver](../../../src/matrix/receiver.cpp) only tries the
prediction on an open, aligned train after a broad miss. It charges the
timing and clock selections to the retry threshold and retains a separate
receipt field for an assisted decision. Quiet, an inconsistent estimate
or a discontinuity removes support for the previous prediction. No
unearned gain is included in the link planner. No Helper, pilot, automatic
reply or payload-dependent transmitter setting is required. See the
[bounded validation](../../../docs/validation.md#automatic-matrix-satellite-reception-22-december-2026).

# What the RS-44 frequency measurements predict

22 December 2026 · Evidence and implementation limits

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

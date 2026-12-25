# From interrupted FT4 reception to later predictions

**24 December 2026 · implementation and experiment record.** See the
[Recovery operator guide](../../../docs/satellite-recovery.md) for the
workflow. These experiments separate detection, association, prediction
and successful communication. The last of those requires independent
evidence of delivery. No new over-the-air experiment was performed here.

The [no-prediction experiments](cold-recovery.md) extend the original
imposed revisit schedule below with continuous SGP4 trajectories and
independent later reception tests.

## What a single receiver can infer

A relay receiver sees a sum of downlink range rate, translated uplink
range rate, reference oscillator errors, transmitter tuning and receiver
error. Inversion changes the sign of the translated uplink term. Two
callers can correct their uplinks differently. The [satellite FT4 operating
report](https://edge.flexradio.com/www/uploads/20200818232601/The-AMSAT-Journal-May-June-2020-FT4.pdf)
and the [two-leg comparison](https://destevez.net/2017/10/wsjt-x-and-linear-satellites-part-ii/)
motivate retaining both unknown tuning and geometry. The [local slope
study](relay-slope-tracking.md) and the [fixed-uplink counterexample](recovery-replay.md)
show why a good one-pass fit can harm later tuning.

The unconditioned search uses the following half width in Hz before
clipping to the contiguous selected RF range. B is the full translated
bandwidth and v is a radial allowance in km/s applied independently on
each leg. The temperature allowance uses the existing spacecraft profile.

```text
half width = B/2 + (uplink Hz + downlink Hz) × v / 299792.458
             + cold uplink allowance + 5000
```

This is a search budget, with an engineering 5 kHz guard. A ±100 km/s
search is available as an extreme frequency-error stress envelope.
The low and high tone-zero limits reserve room for the other tones.
Tiles are at most 1,600 Hz wide inside a nominal 300–2,700 Hz USB passband.
At ±25 km/s TO-108 covers approximately 127 kHz, about 80 blind tiles.
At least 20 minutes of actual single-radio capture are needed just for
those 80 tiles. Alternating with higher-priority visits roughly doubles
that time, even before retuning, follow-ups and other targets. A swept
receiver cannot observe all frequencies simultaneously. Neither exhaustive
tile coverage nor a silent visit excludes a short or displaced pass.

An independent sequence of nominal FT windows, SGP4 hints and local RF
forecasts shares the receive schedule with shuffled blind dwells.
An extra visit after a hit is bounded. Direct beacon windows can receive
paired visits to span enough time for motion screening. A repeated local
listening opportunity requires two distinct slots per arc, at least
three training arcs and a later check. Arcs separated by 20 min
or more can be distinct. A demonstrated interval of 80 min to 36 h,
bounded timing and frequency scatter, missing-cycle alternatives and
a rejection test for rival periods limit extrapolation to one opening.
No cadence, even a compelling one, establishes the object's period or
the longitude of its ascending node. A terrestrial net also has a schedule.

## Fragment evidence

The [FT4 protocol description](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf)
and [local signal notes](ft4-signals.md) give the 7.5 s slot, 105 symbols
at 48 ms including the end ramps, four sync groups and 87 coded DATA
symbols. The single-frame air time is 5.04 s. Scheduled emission starts
452 ms into the slot. Reception tests possible start times in the captured
audio rather than requiring a perfect UTC boundary.

The [native detector](../../../src/legacy/ft4_recovery.cpp) searches a
fourfold time/frequency oversampled spectrogram for sync anchors, refines
frequency and linear slope up to ±300 Hz/s, and scores only supported
DATA rows. Missing observations contribute no bit preference. It retains
up to 128 fragment alternatives over 180 s, with at most 12 contributing
bursts per combination. It tests relative slot spacing, trajectory and
DATA agreement, requiring ten shared supported positions beyond the
common first address. Large frequency jumps require stronger overlap.
Ordinary complete-frame decoding remains available. For a proposed join
the decoder must pass native LDPC and CRC tests and agree on re-encoding
with both the aggregate and the incoming burst. This can recover repeated
coded words with different missing sections. It does not concatenate
arbitrary pieces of changing messages. A decoded word does not
authenticate a transmitter or prove satellite identity.

Two seconds of an FT4 burst expose roughly 42 symbol intervals at most,
even before excluding sync. A verifier requiring 46 DATA positions
cannot normally decode that opening alone. Requiring independent
single-slot decodes for the recurrence estimator would exclude the very
relay this experiment targets. A checked join therefore contributes its
earliest and latest measured slots to one local arc. Duplicate slots are
ignored. Every contribution expires relative to the **oldest** burst,
so extending a combination cannot move evidence across the 20-minute
separation between arcs. The separate tests of instantaneous frequency
and the orbital timing fit still require independent decodes.

A useful failed experiment was estimating the noise floor solely from
the median of the whole digitized passband. With USB filtering this
promoted noise into DATA during outages, producing up to 24 alternatives
in one visit. A TO-108 follow-up landed about 2.8 kHz below nominal.
In a mixture of zeroed bins and exponential in-band noise of mean N
occupying a fraction p above 1/2, Q75 − Q50 = N ln(2). This motivated
using the larger of the median and this difference. Colored interference
can violate that model. The tracker now defers weak singletons, rejects
inconsistent relative slot phases and prioritizes corroborated tracks.
Independently decoded repeats are checked before history merging, so they
can test an earlier forecast without counting their own training data.

## Experiments and interpretation

Run the native tests named below through the [build guide](../../../docs/building.md).
All numerical examples here use the compiled C++ path. No fixtures
provide a known message to the operating detector.

* **legacy_ft4_recovery** recovers a word from two overlapping, individually
  insufficient captures at −42.3 and +123.456 Hz/s in separate trials.
  Controls cover different addresses or grids, duplicates, stale evidence,
  wrong targets, noise, single tones, reset and independent repeat decoding.
* **gui_recovery_replay** finds `CQ WM6Y DM13` in the retained [RS-44
  slot](measurements/261221_044800.wav) and `CQ AI4LL EM97` in the
  [JO-97 slot](measurements/261221_032322.wav) without supplying Doppler
  slopes. Estimated slopes were −14.78 and −10.52 Hz/s respectively.
  The standalone receiver recovered three of four expected messages in
  the stronger Highland pair. During exploratory checks it missed the
  signoff and both later weak CQs at 14:30:22.5 and 14:30:37.5 UTC.
  The primary recordings and attribution limits are documented in the
  [RS-44](rs44-live-reception.md) and [JO-97](jo97-live-reception.md) studies.
* **gui_recovery_relay** reprocesses actual PCM with the normal satellite
  detector. RS-44 contributed a qualified slope of about −14.80 Hz/s
  with 0.058 Hz/s fit uncertainty. JO-97 contributed no usable slope.
  The extra precision requirement is intentional. A separate synthetic
  multi-caller, five-pass test recovered an injected +5 s correction,
  replayed it after restart and checked expiry. This correction only
  guides reception. These two recordings alone do not fit an orbit.
* **gui_recovery_beacon** uses five simulated direct RS-44 passes,
  a five-mile station radius, phase error +4 s at the epoch, phase rate
  0.00001 s/s and a −2,300 Hz frequency bias. A checkpoint is reopened
  after the third pass. The fifth gives a validated phase near +4.84 s.
  A separate evaluation one hour later gave a residual of 0.0423 Hz.
  This is a matched-model test, including the known nuisance bias in
  the comparison. The ordinary prediction loader recovered all 44
  samples and no fit at the third-pass checkpoint, then recovered 72
  samples and the validated correction at the fifth. The forecast
  retires the fit after its lifetime.
  Stationary tones, wrong targets, incomplete audio and unbound receivers
  have rejection checks. Blind moving tones inside the possible relay
  band cannot train the direct carrier model.
* **gui_recovery_search** exercises the actual receive loop with no
  orbital prior. At the default ±25 km/s allowance and 150 W synthetic
  EIRP, displaced JO-97 first decoded after 42 visits, including 21 blind
  tiles, in this build. This represents 630 s of audio. The simulation
  includes a 42 ppm displacement and an eccentric path. Shuffle order,
  pass geometry and intermittent traffic can change this time greatly.
  **gui_recovery_recurrence** checks missing and ambiguous cycles,
  jitter, rejection of a disagreeing holdout and expiry. **gui_recovery_tracker**
  tests short arcs, competing signals, timing aliases and drift changes.

### TO-108

[AMSAT's TO-108 profile](https://www.amsat.org/two-way-satellites/to-108/)
and the [interruption review](relay-interruptions.md) motivate a repeating
two-second opening with a five-second gap. Other reported behavior differs.
The random stress case varies opening time and duration and can omit
openings. These are constructed alternatives. They do not establish the
current health or duty cycle of this spacecraft.

**gui_recovery_recurrence** also models four separate 90 s listening
intervals spaced 105 minutes apart at 150 W uplink EIRP with omni RX.
The imposed interval repeats both synthetic geometry and outage phase.
Each arc begins with empty detector and short-track histories. Only
verified combinations enter the recurrence estimator. Eleven such
observations across four arcs produced a local listening hint around
145,918,106 Hz with a three-minute allowance on either side. With that
hint frozen, a fifth cold receiver at a fixed USB dial 1,500 Hz lower
recovered two checked joins. Replaying the same measurements, borrowing
support from the previous arc or shifting the validation RF by 4 kHz
could not supply the missing independent evidence. The cadence here
is imposed for a regression test. It is neither TO-108's measured orbit
period nor a recommended on-air frequency.

**gui_recovery_simulation** and **gui_recovery_link** exercise both
outage models. The channel recomputes geometry and the [two-leg link](transponder-budget.md)
during transmission, uses a weakened spacecraft with 29% available
capacity, −4 dB gain change and 4% background demand, and models noise
and a finite receive filter. Directional examples use 12 dBi peak gain
with a 34° full half-power width. The fixed beam points north at 50°
elevation. The random beam selects a new upper-hemisphere direction
every 15 s. The transmitter is omnidirectional. A 1.5 kW entry is a
simulation input and conveys no operating recommendation.

| RX geometry | 50 W | 150 W | 1,500 W |
|---|---:|---:|---:|
| Omni, initial C/N₀ in dB-Hz | 35.90 | 40.67 | 45.85 |
| Fixed beam | 47.88 | 52.65 | 57.84 |
| Random pointing | 20.90 | 25.67 | 30.85 |
| Omni, decoded slots, periodic / random gaps | 2 / 3 | 2 / 3 | 3 / 3 |
| Fixed beam | 3 / 3 | 2 / 3 | 3 / 3 |
| Random pointing | 0 / 0 | 0 / 0 | 3 / 3 |

The fixed comparison used six 15 s receiver visits starting at Unix
1798070400, channel seed 1 and sweep seed 17. Both conditions yielded
a checked joined message in 7 of 9 configurations. Two known synthetic
stations occupy alternate slots. A false ground station was introduced
separately in the JO-97 collision control. No incorrect checked messages
appeared in these tests. A silent JO-97 case produced no follow-up.
Stable RS-44 yielded four expected decodes and six after clearing stale
tracks across a 90-minute gap. Six independent per-visit frequency
checks were within 8.12 Hz. A short artificial arc is repeated for
comparison and does not represent the actual next orbit. Matched draws,
fixed seeds and case selection preclude interpreting 7/9 as a probability.

### Boundaries

The [direct beacon fitter](recovery-implementation.md) corrects the
phase and rate of an existing parent. The [relay estimator](relay-slope-tracking.md)
works over a much smaller phase range. A changed orbit plane, large
eccentricity change, ambiguous beacon or surviving intermittent
transponder can defeat both. Do not replace the published TLE with a
frequency fit. The [passive estimation study](passive-orbit-estimation.md)
explains the additional constraints needed. Independent future arcs,
receiver time calibration and another well-located station would test
whether a provisional solution transfers. No uplink success, radio power
calibration, spacecraft command, or general orbit reconstruction was
demonstrated by these tests.

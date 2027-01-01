# Recorded FM repeater windows and Matrix admission

**The recorded SO-50 words returned with little predicted headroom.**
The SO-131 narrow-grid return had more modeled headroom, but the original
receiver still missed it. The uplink cleared the modeled capture threshold
in every sampled window. Once captured, the production model sets downlink
power independently of additional uplink watts. The useful signal at the
receiver, relay behavior and acquisition deserve separate checks.

## Words comparable to current calendars

These are predictions for **actual DATA only**, sampled at 101 evenly
spaced times including both ends of each 20.480 s interval. All times
are UTC on 29 December 2026. Capture is minimum headroom on the uplink
in dB. Downlink is minimum C/N₀ in dB-Hz before the modeled projection
loss. Both columns use Auto at both stations. The last two numerical
columns give minimum useful C/N₀ minus the calendar requirement in dB,
before subtracting any operator reserve.

| Relay and DATA start | Receiver | Capture | Downlink | Auto margin | Flat margin | Recorded evidence |
|---|---|---:|---:|---:|---:|---|
| SO-50 16:33:45.472 | Arkansas | 18.73 | 38.53 | 2.63 | 6.54 | Guided completion |
| Same word | New York | 18.73 | 29.62 | −6.29 | −3.26 | No convincing sequence, starts at 4.79° |
| SO-50 16:36:35.456 | Arkansas | 15.79 | 39.56 | 3.65 | 8.42 | Guided completion |
| Same word | New York | 15.79 | 37.64 | 1.74 | 5.41 | Sequence match only |
| SO-50 18:13:46.112 | Arkansas | 17.94 | 35.49 | −0.41 | 2.93 | Automatic completion on replay |
| SO-131 C 16:57:37.024 | Arkansas | 21.59 | 38.45 | 10.88 | 14.35 | Later automatic replay completed |

All six point forecasts miss a 13 dB reserve with Auto. The first New
York opening also falls below the 5° visibility check. A booking can
face additional requirements for launch slack, simultaneous coverage,
relay access and the selected public calendar. These fixed windows do
not establish which other openings a scheduler could have chosen.

### Usable energy over the recorded word

The [native word estimator](../../../src/gui/matrix/satellite_energy.hpp)
integrates energy over each placement, keeps the weakest set of survivors
allowed by the planned interruption and caps the credit given to unusually
bright tones. A stronger placement cannot reduce the usable level.
The following retrospective comparison
reuses the 101 endpoint-inclusive DATA samples at **0.2048 s** spacing
for each full word with a matching calendar. It sends the predicted
useful C/N₀ samples to `PassEnergy` and calls `level(plan, 1, 0.)` with one
word and zero launch slack. The same calendar requirement applies.
The minimum margins above remain available for comparison.

| Relay and DATA start | Receiver | Auto usable dB-Hz | Auto word margin dB | Flat usable dB-Hz | Flat word margin dB |
|---|---|---:|---:|---:|---:|
| SO-50 16:33:45.472 | Arkansas | 31.53 | 2.88 | 35.54 | 6.89 |
| Same word | New York | 22.79 | −5.86 | 25.83 | −2.82 |
| SO-50 16:36:35.456 | Arkansas | 32.37 | 3.72 | 37.29 | 8.64 |
| Same word | New York | 30.76 | 2.11 | 34.52 | 5.87 |
| SO-50 18:13:46.112 | Arkansas | 28.49 | −0.16 | 31.86 | 3.20 |
| SO-131 C 16:57:37.024 | Arkansas | 35.93 | 11.36 | 39.45 | 14.88 |

The earlier estimate applied the variance penalty to every placement
without selecting the weakest survivors. In table order the Auto margins
were 2.89, −5.84, 3.72, 2.13, −0.15 and 11.41 dB. The flat margins
were 6.91, −2.80, 8.65, 5.89, 3.22 and 14.94 dB. The revised bound
changes each by less than 0.06 dB on these traces.

Doubling the grid density reproduced all twelve word margins to four
decimal places. These are forecasts rather than on-air success
probabilities. New York A still fails geometry and B lacked a complete
decode. The Arkansas SO-50 return at −0.16 dB shows that this engineering
estimate is not a sharp decoder boundary. No current-calendar word
estimate is assigned to the earlier 32-position SO-131 trials, the
truncated A prefix or a cancelled transmission.

### Replay evidence and controls

**SO-50.** The first [Arkansas recordings](../SO-50/20261229-1629/README.md)
retained only 8 and 11 of 16 tone positions. Guided replay needed
receiver-specific corrections near −3.27 and −3.09 kHz. [New York B](../SO-50/20261229-1629/README.md#evidence-and-limits)
ranked the correct word first at a fitted alignment but did not complete.
[The next pass](../SO-50/20261229-1807/README.md) retained all positions
in Arkansas. The [four-calendar replay](../../../docs/validation.md#so-50-automatic-sensitivity)
completed from the full capture and three different starting points. A
+20 s clock shift and the cancelled second attempt produced no DATA.
The cancelled attempt had no transmitted word and has no margin row.

The last SO-50 return is particularly useful. The flat calculation
reproduces the [archived 2.9317 dB estimate](../SO-50/20261229-1807/sensitivity/estimate.txt).
Auto places useful C/N₀ at **28.24–28.76 dB-Hz**, straddling the
28.65 dB-Hz engineering requirement. In the earlier two-calendar
[paired noise study](../SO-50/20261229-1807/sensitivity/README.md#recorded-2048-s-word),
all three seeds completed with a nominal +1 dB noise rise and none
completed at +3, +6 or +13 dB. The [trials](../SO-50/20261229-1807/sensitivity/noise.csv)
add noise before acquisition relative to an estimated floor on one
compressed recording. They show that this word was recoverable and
vulnerable to additional noise. They cannot calibrate antenna gain or
provide a precise RF threshold. A slightly negative modeled minimum is
compatible with a real success.

**SO-131.** The [field report](../SO-131/20261229-1652/field/README.md)
records a receiver band change about 2.7 s into A and early transmitter
shutdown. The probe includes only the first 2.5 s as a geometry check.
C used a fresh UTC address. With positive predicted margin the original
receiver still failed, even at several fixed centers. The original noise
ladder stopped at that baseline failure. A [later Auto replay](../SO-131/readiness.md#the-arkansas-field-return)
recovered the word, scored five quiet observations and failed the +60 s
wrong-clock control as intended. This recording informed receiver tuning.
The deployed inverse also preceded the later regularized version. There
is no measured 10.88 dB tolerance to additional noise here.

## Earlier SO-131 controls

The [four earlier words](../SO-131/README.md#maintaining-the-field-replays)
used **32 positions**. Their duration matches C, but the alphabet and
receiver differ. The probe therefore reports physical estimates only
and marks the current calendar requirement and margin unavailable.

| December 2026 UTC | Auto capture (dB) | Arkansas useful minimum, Auto / flat (dB-Hz) | Evidence |
|---|---:|---:|---|
| 28 04:05:46.624 | 21.63 | 33.83 / 46.45 | Pre-existing two-tone interference |
| 28 04:07:06.496 | 19.58 | 38.09 / 45.00 | Later automatic recovery required frequency jumps |
| 28 04:08:07.936 | 16.21 | 37.37 / 41.22 | Sparse known-opening match and reported power dips |
| 29 03:45:51.616 | 17.01 | 34.99 / 38.40 | Automatic replay with jump recovery completed |

The [28 December controls](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/README.md#so-131-reception-and-transmitter-dips)
include a wrong word with a 0.983 correlation from only five selected
jumps. On [29 December](../../satellite/Astra-6.3/measurements/so131-matrix-20261229/README.md#receiver-comparison),
disabling jump recovery lost the Arkansas word. Neither West Virginia
nor New York recovered it at 30.19 and 27.01 dB-Hz predicted useful minima.
New York began at 3.32°. The probe includes both sites for all four words.
These cases give no unique correction for relay distortion, station noise,
changing polarization or low elevation.

## Reproduction and assumptions

Build [fm.cpp](fm.cpp) using the [shared procedure](README.md#reproduction).
It takes no arguments from the repository root. The tables above used the
native budget and elements archived with each pass. The original minimum
comparison used `c2eec21b`. The added whole-word calculation requires
the newer link plan and matching energy estimator. No new decoder run or
RF activity is involved.

* Use the recorded IC-7100 nominal 50 W setting, full envelope, typical
  noise, enabled reference relay, point locations and no indoor loss.
  Actual watts, spacecraft antenna gain and receiver noise were unmeasured.
  Flat supplies hypothetical corrected 0 dBi gains directly to the budget
  with station losses disabled. This control does not require or imply a
  corresponding radio menu setting. Auto applies the
  [station model](../../../include/datapump/satellite/station_loss.hpp) to
  both legs. The probe uses 95 m at NG5P for the earlier [SO-131 tracks](../../satellite/Astra-6.3/measurements/so131-matrix-20261229/README.md#replaying-the-observations)
  and 166 m for [SO-50](../SO-50/20261229-1807/sensitivity/estimate.cpp)
  and the [later SO-131 track](../SO-131/20261229-1652/field/AR.orbit.tsv).
  The two heights reproduce the respective archived predictions.
* Use [satellite_budget](../../../src/gui/matrix/satellite_link.cpp).
  Capture checks [53 dB-Hz](../../../include/datapump/matrix/fm.hpp)
  and, on [SO-50](../../../include/datapump/satellite/so50.hpp), also
  −124 dBm input. The reference uses 0.25 W downlink EIRP on both
  relays. This assumes 0 dBi spacecraft gain for SO-50's transmitter
  rating and uses an [illustrative value for SO-131](../../../include/datapump/satellite/so131.hpp).
  The useful C/N₀ deducts 7.25 dB for SO-50 FM-D upper-sideband
  reception or 3 dB for SO-131 direct FSK. The [7.25 dB projection](../../../include/datapump/matrix/fm.hpp)
  already allows about 3.7 dB of engineering reserve beyond the estimated
  mean sideband loss. The operator's reserve is additional.
* Match the recorded 16-position public profile in `pass_receive_plans`
  at the nominal frequencies. SO-50 (145.850 / 436.795 MHz) uses 20
  copies of 32 ms placements, depth five and a 1 s interruption.
  SO-131 C (145.925 / 436.888 MHz) uses four copies of 160 ms placements,
  depth two and a 2 s interruption. The native
  `cn0_db_hz − margin_db` requirements are 28.6525 and 24.5648 dB-Hz.
  The probe prints angles in degrees, C/N₀ in dB-Hz and differences in dB.
  The lookup verifies waveform geometry. Decoder, transmitter and radio
  settings vary across these historical trials.

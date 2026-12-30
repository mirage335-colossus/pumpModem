# Fading through a virtual satellite pass

**Design proposal and two offline calculations · 30 December 2026.**
A useful stress test is a station that stays put when a mobile operator
would drive out of a shadow. Hold the station and obstructions still,
move the satellite, and let the receiver hear the resulting weak, distorted
or missing signal. A second test should cause many shorter losses of lock.
The deepest single obstruction need not produce the most interruptions.

## Standard ground antenna

Use an **installed vertical at both ground ends** as the satellite design
and acceptance case. No antenna selector is needed. The receiver should
accommodate a weak return with a vertical even when a well-aimed beam or
a well-installed eggbeater might keep the link open. This is a practical
design target within the proposed scope. The worst orientation depends
on the path, particularly for local repeaters and low-angle HF.
Keep actual spacecraft antenna geometry and mode-specific equipment
requirements, including microwave conversion and pointing, independent.

Start with a vertical axis at each site and preserve its signed transverse
projection. The ideal short vertical's relative power is `cos²(elevation)`,
already down 15.2 dB at 80° and 21.2 dB at 85°, with a null directly
overhead. Exercise a near-zenith crossing, a small tilt in several headings,
and a corner mount with an asymmetric ground plane. A high pass can be
worst near culmination. Retain deep polarization nulls, changes of sign,
and any physical reflected field that fills or deepens a null.
Never guarantee a minimum gain. A vertical pointing up at each ground
site does not guarantee aligned polarization through a turning spacecraft.

## What the recordings can constrain

Use the worst comparable observations as a **floor for stress testing**.
Keep the original recordings as a separate replay baseline. A receiver
that only reports SNR while decoding omits precisely the weakest intervals.
Retain timed non-detections, transmitter state, actual tuning, bandwidth,
AGC, clipping and capture gaps. An unmonitored interval supplies no RF
measurement. A known transmission with a validated detection limit may
supply an upper bound on received level. A miss alone supplies no such bound.

| Evidence | Proposed additional test |
|---|---|
| [SONATE-2, 29 December](measurements/ao73-sonate2-20261229/scheduled96/field.md) yielded 31 strong local decisions in 96 scheduled exchanges. Slots 41–63 gave none between two clusters near the predicted 15.36° peak. The operator drove to keep the terrain clear. No route was logged. | Stay put. Stress both the 65 total misses and the 23-slot interior gap. Use at least 68 low opportunities and an interior run of at least 26 as engineering guards on a comparable four-second schedule. |
| [AO-73, same nominal 35 W](measurements/ao73-power-sweep-20261228/comparison/README.md) lost 13.20 dB in DATA. Range alone predicted 13.07 dB. Relative to two ideal half-wave verticals, the late shortfall was 9.07 dB for DATA and 10.55 dB for Morse, reaching 11.39 dB in a timing check. | Try a **15 dB** broad local shadow, rounding the larger residual up with about 3 dB extra. Never add the full measured drop to the modeled range loss. |
| [RS-44 at Highland](rs44-highland-reception.md) spanned −19 to +3 dB across 91 FT4 decodes from seven apparent senders. [One Matrix train](measurements/rs44-matrix-20261224/README.md) lost a 20.48 s word near 81° TX elevation despite improving range. | Try a separate **25 dB** directional null on either leg, 3 dB deeper than even that mixed 22 dB span. Also test a shadow lasting a whole word. The span is a stress scale, without a single-source fade interpretation. |
| [SO-50](../../satellites/SO-50/20261229-1807/README.md) faded around 14.3–17.4 s of DATA with a crossing line. [SO-131](../../satellites/SO-131/20261229-1652/field/waterfall/README.md) had competing energy and a weaker second half. [AO-73 replacements](measurements/ao73-power-sweep-20261228/fade-study/README.md) lost a word with one 768 ms gap that survived the same 24 missing tones spread throughout. | Exercise subsecond, several-second and sustained shadows separately. Retain interference, reacquisition and the actual modulation. Hard replacements tested sensitivity to timing, without measuring an analog fade distribution. |

These guards are design choices. They do not establish a maximum, a
percentile or the probability of a particular obstruction. Increase the
relevant guard when stronger comparable evidence appears. Include a
fully blocked path and unavailable service as separate failure controls.
[AO-7 non-detections](measurements/ao7-matrix-20261228/README.md) and
[TO-108 survey misses](measurements/to108-day-20261229/README.md) cannot
identify a finite attenuation to exceed. Never turn every miss into a
building, or stack every worst case on both legs.

## Worked examples

### SONATE-2 behind a stationary obstruction

[Calculation](calculations/virtual-sonate.cpp) · [Results](calculations/virtual-sonate.csv)
· [Orbit](../../satellites/SONATE-2/59112.kvn) · [Field schedule](measurements/ao73-sonate2-20261229/scheduled96/schedule.tsv)

Use the 96 four-second opportunities starting at 22:52:18 UTC on
29 December. Hold the station at the planning position, 30.5052° N,
97.8203° W, 240 m ellipsoid height. Put a synthetic ridge or obstruction
at bearing 105°, full shadow within 22°, tapering to clear at 25° either
side. The skyline fades from full loss at 17° to clear at 19°. This
deliberately obstructs higher angles than the usual 10° roof example.
Its location and height are hypothetical. A change of position could
shift the entire sector. The [ground height lookup](terrain/README.md)
cannot reconstruct a skyline or the drive.

Use the [native exchange model](../../../src/tunnel/sonate.cpp) with
1.13 s assumed on each leg, 350 ms turnaround, steady inertial attitude,
5 TECU, 50 W ground and 500 mW spacecraft output, no competing occupancy
or greetings. Keep the signed antenna and polarization projections.
Replace the generic low-angle loss with the shadow using each leg's
midpoint direction. The uplink retains the native three-point minimum
and null-crossing test. Use the lesser of two margins in dB for each
exchange, relative to the illustrative −113 dBm spacecraft capture
midpoint and 40 dB-Hz synthetic FM transition at the ground receiver.
The latter evaluates a hypothetical reply even if the uplink fails.
This screen measures exposure to weak RF. It makes no packet decisions.

With the default attitude seed and a single **0.7223 dB** receiver loss,
the combined case averages **+2.00 dB** across the schedule.

| Same receiver setting | Below either reference | Longest interior run |
|---|---:|---:|
| Clear site | 15/96 | 7 |
| Shadow on uplink only | 21/96 | 8 |
| Shadow on downlink only | 40/96 | 27 |
| Shadow on both legs | 40/96 | 27 |

With both legs shadowed, all eight low uplinks fall inside the 40 low
downlink opportunities. Adding the two counts would overstate the loss.
Slots 39–65 give **27 consecutive opportunities** below a reference
versus 23 consecutive misses in the field. Those spans occupy 108 and
92 seconds of schedule respectively. Neither is a measurement of
continuous RF silence. The synthetic case exceeds the *interior streak*
while the field had more misses overall. The two metrics differ.

Of three additional attitude seeds, seed 4 permits +2 dB and gives a
33-slot interior run. Seeds 2 and 3 already average −6.54 and −8.88 dB
before any extra loss. Retain those failures. A terrain test that
selects only the attitudes giving a usable pass would hide them.

### A stationary site worse on both counts

Add a second obstruction around the horizon, fully effective below 9°
and tapering to clear at 11°. Use the larger loss where the two shadows
overlap. In the [bounded survey](calculations/virtual-sonate-survey.csv)
try attitude seeds 1–64, sector bearings 75° through 120° every 5°,
outer half-widths 22°, 25°, 28° and 31° with 3° edge tapers, high-sector
losses 9, 12 and 15 dB and low-sector losses 3 through 15 dB every 3 dB.
That gives 38,400 combinations per ionosphere setting and mean target.
Ignore the payload and rank feasible cases with at least 26 consecutive
interior lows by total low opportunities, breaking ties by first in that
order. An interior run needs a nonnegative observation on either side.
These are deliberately selected stress cases. Candidate fractions have
no interpretation as occurrence probabilities.

| Ionosphere at +2 dB target | Target attainable | Both guards met |
|---|---:|---:|
| Faraday rotation off (0 TECU) | 9,642 | 9 |
| 5 TECU | 374 | 0 |
| 20 TECU | 0 | 0 |

The selected **rotation-off comparison** uses seed 26, an 80° sector
bearing, 28° outer half-width, 15 dB high shadow, 12 dB low shadow and
0.1111 dB fixed extra RX loss. The more limiting leg averages **+2 dB**
across the schedule, yet **70 of 96** opportunities fall below a reference,
including **32 consecutive** at slots 20–51. The low runs have lengths
19, 32 and 19 separated by openings of 1 and 25. This case is downlink
limited. Removing the shadows restores all 96 opportunities above both
references at the same setting. The earlier seed 1 example also stresses
the uplink.

With the same seed and layout, 5 and 20 TECU already give −3.67 and
−6.77 dB respectively at zero extra attenuation. Keep these results.
The [ionosphere alternatives](sonate-vertical-coverage.md) test one
assumption at a time. Zero rotation is a diagnostic control, with no
claim about the actual ionosphere that evening. The survey's +1 and
+0.5 dB sensitivity checks also find no joint case at 5 or 20 TECU.
The adverse example exceeds both numerical guards on a **link budget**.
Only a separate sampled relay and receiver trial could establish
numbers of missed replies or verified pages.

### RS-44 with repeated threshold crossings

[Calculation](calculations/virtual-pass.cpp) · [Results](calculations/virtual-pass.txt)
· [Archived elements](measurements/rs44-matrix-20261226/elements.txt)

Use 13:33:50–13:46:10 UTC on 26 December. Both sites exceed 5° throughout.
Use the same Texas origin and a New Mexico receiver at 32.74884° N,
105.9776° W, 1,234 m. Assume a continuous 10 dBW broadside EIRP and an
illustrative 17 dB-Hz two-leg requirement. Both examples use zero extra
reserve. These numbers do not specify a modem's sensitivity.

Evaluate the [shared two-leg budget](../../../include/datapump/satellite/noise.hpp)
along the SGP4 track. Keep its finite gain, limiter, forwarded noise,
typical local noise and fixed 3 dB polarization allowance per leg. Replace
the low-angle allowance. Use only the [typical RS-44 downlink envelope](../../../src/satellite/health.cpp)
from the dynamic spacecraft state, with a 12 dB peak loss every 83 s.
The other payload settings stay at reference. Simultaneous geometry is
sufficient for this slow envelope illustration. It omits propagation
latency, frequency errors, coherent multipath and actual demodulation.

At each site use a short vertical with a −20 dB power floor, an asymmetric
7 dB mounting depression, fixed angular tree crowns and a finite 9 dB
roof shadow tapering through 10°. The floor is a numerical convenience
in this example and is never reached here. Neither site exceeds 33°.
This example cannot qualify overhead reception. Try four cardinal orientations per vehicle.
Fourteen of 16 pairs can reach the target by attenuation. Rank them by
complete dips, then longest low run, then enumeration order. The selected
TX heading is east and RX heading north. Hold the resulting 1.1700 dB
downlink adjustment fixed when removing individual effects.

| Effects present | Mean margin | Time below zero | Complete dips |
|---|---:|---:|---:|
| Range and reference link | +10.36 dB | 0 s | 0 |
| Both sites | +3.60 dB | 191.94 s | 4 |
| Spacecraft rotation | +8.76 dB | 37.50 s | 6 |
| Both sites and rotation | +2.00 dB | 278.25 s | 11 |

A complete dip has at least 0.5 s below zero bracketed by at least
0.5 s above or at zero on each side. Total low time and longest run
include the edges. At 62.5 ms resolution the combined minimum is
−14.74 dB and longest low run is 108 s. At 125 ms the count and longest
run agree and total low time differs by 0.5 s. The 0.5 s counting rule
does not smooth the channel or define a modem's dropout time.

Separately, a 25 dB raised-cosine notch centered on bearing 85° with a
1° full width at half depth in dB gives 3.75 s below zero on TX alone
and 5.75 s on RX alone at the finer resolution. The angular speeds differ.
These controls replace the other variable effects and keep the receiver
setting. No recorded levels were fitted.

## Proposed signal path

1. The host keeps one simulated UTC, orbit, spacecraft attitude, oscillator,
   supply, load and service state. Each simplex process has its own map
   location, orientation, power, tuning, oscillator and receiver. Resolve
   one emission per transmitter. Sum the arriving uplinks once in the
   satellite passband, apply the relay once, then project its output to
   each listener. A weak uplink follows that source to everyone. A tree
   at one listener affects that listener. A common spacecraft attitude
   projects differently toward different sites and bands.
2. Evaluate each leg at its own emission and arrival times. Advance by
   sample time at all acceleration settings. Bound outstanding work and
   slow the common clock before dropping samples. On return to 1× align
   all stations to system UTC, invalidate old in-flight data and reacquire.
   A discontinuity cannot count as physical quiet or completion.
3. Use a measured installed-vertical pattern if available. Otherwise rotate
   an asymmetric vertical pattern with the vehicle. Keep terrain, roof edges
   and sparse tree crowns in world coordinates, including near zenith.
   For an unknown site, draw occupied sectors and heights once per seeded
   layout. Any probability of a 10° obstruction is an explicit assumption.
   Use unit sight vectors across north and zenith. A moving station changes
   position, pointing, Doppler and clearance together. Compare fixed poor
   and clear sites with the same spacecraft state before attributing a
   benefit to motion.
4. Model screen losses as field gains, multiplying voltage by
   `10^(gain_dB/20)`. Sum distinct direct, diffracted and reflected
   rays coherently with their own delays and phases. Retain sign through
   antenna nulls, continuous phase and delayed tails across blocks and
   key-up. Replace any overlapping placeholder loss, spin envelope or
   polarization term once. Apply each source's gain before independent
   receiver noise. A downlink fade attenuates translated noise along with
   the transmitted field. Local noise persists. A recording of a received
   pass already contains its path. Replay it unchanged unless explicitly
   testing additional impairment.
5. Interpolate slowly varying geometry and refine near boundaries and
   fast phase changes. Preserve explicit effects-off controls. Seed the
   geometry independently of the temporary keys for added flat noise
   (default −60 dB). Neither the host nor the receiver should use decoded
   content, success, wall-clock speed or audio block size to choose a fade.
   Test the same scene at different block sizes and speeds with a fixed
   test noise realization. Check nulls, angular wrap, shared versus local
   changes, tails, interference, reacquisition, truncation and completion
   using the ordinary receivers.

For automatic stress, freeze the selected mode, sensitivity, required
reserve and simultaneous service window first. Evaluate a continuous
reference emission or all scheduled exchange opportunities. Use the
time-weighted **arithmetic mean of dB margins** (geometric mean of the
power ratios). This avoids letting a few large peaks dominate. Solve
once for a nonnegative receiver-side loss giving about +2 dB after
reserve, before optional added noise. Keep it fixed for the pass and
its controls. The calculation uses a 0–60 dB bracket. For multiple
senders designate a reference link per receiver and preserve the
relative levels of all other arrivals. Never boost an inadequate uplink,
re-level during fades or let AGC restore SNR. Report unattainable cases,
true blockage, off-service time and full-window availability separately.
Report mean, low-time fraction, crossing count, longest gap and actual
receiver outcomes separately. A threshold crossing cannot decide a word.

### Roofs and trees

[Vehicle measurements](https://www.ojp.gov/ncjrs/virtual-library/abstracts/measured-vehicular-antenna-performance-nij-report-201-85)
show why mounting position matters, but one sedan cannot specify a
corner-mounted antenna on a different vehicle. For a distant flat roof,
[ITU-R P.526-16, pp. 23–24](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.526-16-202511-I%21%21PDF-E.pdf#page=25)
discusses two edges and a possible roof reflection. Use geometry and
wavelength where available. With unknown reflection, compare a double
edge and a blocked reference. Reception below an apparent roofline is
plausible without assuming a gain from metal or a universal distance
cutoff. Keep Earth occultation and the operator's scheduling mask separate.

Use [P.833-10](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.833-10-202109-I%21%21PDF-E.pdf)
for vegetation geometries within its stated limits. The roadside tree
statistics in [P.681-11](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.681-11-201908-I%21%21PDF-E.pdf)
start at 800 MHz. They do not supply stationary 145 or 435 MHz
probabilities. See the [local channel study](antennas-and-local-channel.md)
for reflection, polarization, diffraction and field measurement limits.

## Translation errors and service differences

For a transparent converter use the [two-leg derivation](signal-model.md).
With positive range rate for recession, each leg has `q ≈ 1 − range_rate/c`
and delay approximately `range/c`. For actual transmitted RF `F_A`,
spacecraft input and output centers `U,D`, and common residual `b_T` in Hz,

```text
F_B = q_down × (D + s × (q_up × F_A − U) + b_T)
```

Use `s = −1` and conjugate the complex modulation for an inverting
converter, `+1` otherwise. Preserve the time order of the modulation.
Apply the actual input filter before translation. Integrate residual
frequency into phase without duplicating Doppler already represented
by changing delay. Compare the resulting RF with the receiver's own
held or tracked dial, sideband and clock. Keep the physical orbit separate
from the predicted one. Never inject a published receiver search width
or an already applied tuning correction as a new spacecraft error.

Use the [operating catalog](../../../src/satellite/catalog.cpp),
[frequency evidence by mode](satellite-frequency-stability.md) and
[spacecraft scenarios](../../../src/satellite/health.cpp). Retain
reference, typical and adverse alternatives. The software's stress
constants and dated observations have different evidential weight.

| Service | What changes in the virtual path |
|---|---|
| RS-44 V/u, inverting | Include rotation nulls and a separate thermal translation residual. [Simultaneous returns](measurements/rs44-matrix-20261226/README.md) differed by about 1.2 kHz after a shared −2.6 kHz baseline. Retain station offsets. The illustrative 83 s period is unmeasured. |
| JO-97 U/v, inverting | Allow the relay without telemetry and reacquisition after a restart. [Two returns](satellite-frequency-stability.md#jo-97) differed by 43 Hz, insufficient to assign a drift rate or jump probability. |
| QO-100 NB, noninverting | Use GEO geometry, dish pointing, feed and converter drift, a slow thermal payload error and shared power limiting. Omit the LEO spin case. Preserve the [separate monitoring requirement](qo100-matrix.md) for actual use. |
| AO-7 A and B | Share sunlight, supply and mode state. Mode A is noninverting with a 29 MHz downlink and HF noise. B inverts and has stronger load-dependent chirp in the model. A separate beacon can miss that chirp. [Power and switching](health-ao7-fo29.md) can interrupt service. |
| AO-73 U/v, inverting | Move the cold uplink filter and center together, up to the [reported +15 kHz extreme](health-funcube-cas6.md). A fixed input can move higher at the output or fall outside the filter entirely. Apply the shift only once. Separate spin and telemetry-only intervals. |
| FO-29 V/u, inverting | Gate by activation and supply. Exercise thermal and load drift, including a [reported 0.111 Hz/s example](satellite-frequency-stability.md#fo-29). Preserve the software's mode restrictions. |
| TO-108 U/v, inverting | Treat 2 s on and 5 s off as a conditional cycle. Test uncertain restart phase and input filtering separately. [Recent attempts](measurements/to108-day-20261229/README.md) established no reliable correction. Marker activity cannot authorize the relay. |
| LASARsat CW | Render only direct downlink, beacon timing, oscillator and receive-site effects. Keep the [local +290 Hz fit](satellite-frequency-stability.md#lasarsat) local. |
| SO-50 FM | Project the [rotating antenna](so50-vertical-coverage.md) on both legs. Separate 74.4 Hz arming, ten-minute timer, 67 Hz access, uplink capture, discrimination and remodulation. Try [historical carrier steps](satellite-frequency-stability.md#so-50) separately from [local offsets and clipping](../../satellites/SO-50/README.md). |
| ISS FM | Model 67 Hz access, contention and actual service selection. Use an independent downlink carrier after the voice chain. A radio specification supplies no measured drift trace. Keep packet and SSTV activity distinct. |
| SO-131 / UNNE-1B | In Mode 1 preserve activation and renewal, no access subtone, projected antenna, limiting and AC coupling. [Opposite sweeps on held tones](satellite-frequency-stability.md#so-131) and [compensated reception](measurements/so131-matrix-20261229/README.md) require signal-dependent distortion separate from common drift. |
| ISS ARISS VHF/UHF and SONATE-2 DP0SNX | Use the [Tunnel service profiles](../../../docs/satellite-tunnel.md#relay-profiles-and-observations). Successful uplink capture and relay acceptance precede a new timed AFSK/FM transmission. Apply its own downlink RF error and fade. The SONATE-2 −14 Hz post-FM audio fit is no RF correction. |

Direct beacon and receive-only paths omit uplinks. Preserve each modem's
existing permissions and geometry. In [FM and limiting relays](../../../docs/channel-models.md#matrix-satellite-fm-and-limiting-relays),
apply frequency error at the appropriate filter or discriminator. Propagating
an inverted RF sum through a regenerated transmitter would invent phase
coherence. New service tests should check inversion signs, shared versus
station-specific offsets, passband-edge losses, recovery after restart and
the absence of regenerated replies following a rejected uplink.

## Reproduce the envelope checks

From the repository root after a [native development build](../../../docs/building.md),
using Bash and GCC on Linux. The examples use the native satellite and
Tunnel libraries. The two additional source files allow the linker to
discard unrelated modem and GUI functions. The optional `--trace` argument
after either input emits CSV for the 125 ms grid or seed 1 respectively.
Use `--adverse` with SONATE-2 for the seed 26 rotation-off comparison.
In the survey, seed 0 indicates that no candidate qualified for ranking.

```bash
set -e
Q=_ref/satellite/Astra-6.3
C="$Q"/calculations
R="$Q"/measurements/rs44-matrix-20261226
SN=_ref/satellites/SONATE-2
(cd "$R" && grep ' elements.txt$' SHA256SUMS | sha256sum -c -)
(cd "$SN" && grep ' 59112.kvn$' SHA256SUMS | sha256sum -c -)
mkdir -p local-evidence
D=$(mktemp -d local-evidence/virtual-pass.XXXXXXXX)
flags="-std=c++20 -O2 -Iinclude -ffunction-sections -Wl,--gc-sections"
g++ $flags "$C/virtual-pass.cpp" src/gui/satellite_traffic.cpp \
    build/dev/libdatapump_{satellite,orbital_files}.a -o "$D/virtual-pass"
g++ $flags "$C/virtual-sonate.cpp" src/tunnel/simulation.cpp src/gui/satellite_traffic.cpp \
    build/dev/libdatapump_{tunnel,satellite,orbital_files}.a -o "$D/virtual-sonate"
"$D/virtual-pass" "$R/elements.txt" | diff -u "$C/virtual-pass.txt" -
"$D/virtual-sonate" "$SN/59112.kvn" | diff -u "$C/virtual-sonate.csv" -
"$D/virtual-sonate" "$SN/59112.kvn" --survey | diff -u "$C/virtual-sonate-survey.csv" -
rm "$D/virtual-pass" "$D/virtual-sonate"
rmdir "$D"
```

These are theoretical budget checks against the native sources at
`684ad72a03b1`. They leave the operating application unchanged. They
do not qualify a real site's shadow pattern, RF thresholds, waveform
decoding or an implemented virtual transceiver.

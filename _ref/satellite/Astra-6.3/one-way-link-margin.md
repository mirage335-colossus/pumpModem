# Planning a one-way Matrix transmission through a linear relay

22 December 2026. This note separates measurements, engineering choices
and bounded tests. The [operating guide](../../../docs/matrix-satellite.md)
describes the controls. No new field transmission was made for this change.

## What the receiver evidence permits

The [Cedar Park record](rs44-morning-pass.md) contains two FT4 reports
addressed to AB3PI. [Highland](rs44-remote-check.md) independently heard
an AB3PI return at −14 dB in 2500 Hz. These observations establish an
uplink through RS-44 under particular conditions. The +07 dB report,
the −11 sent back in the message and Highland's own −14 dB measurement
refer to different links or times. They cannot be averaged. The
[reconstruction](contact-planning.md#separate-the-two-radio-paths)
for the 20 W setting overestimated that last signal by about 17.7 dB.
Earlier [other callers](ft4-received-levels.md) were sometimes stronger
than predicted. A single correction to all spacecraft would get even
the sign wrong in some cases. FT8 delivery, indoor reception, transmitter
efficiency, satellite conversion gain, shared occupancy and a successful
over-the-air Matrix transfer remain unmeasured by those reports.

The [later pass](second-pass.md#a-check-on-the-two-leg-model) supplied
five more ground-end comparisons. In the reference calculation, the
two 4 W calls reached the spacecraft with about 61 and 60 dB-Hz. Their
estimated downlinks at the two different ground receivers had only
21.6 and 29.2 dB-Hz. The [field-geometry test](../../../tests/test_satellite_link.cpp)
rechecks both legs at all five settings, including the change in carrier
EIRP and combined C/N₀ at full VHF drive when no compression is modeled.
The successful reports differed from the model by −8.21 to +3.75 dB.
The signs differ even on one spacecraft. These results support varying
the receiving site and testing margin separately from the uplink.
They give no basis for applying a common gain correction to other relays.

The two independent radio references matter as well. A downlink sum
offset on RS-44 moved the apparent return by about 2.6 kHz. Insufficient
power was only one possible explanation for a missed return. Preserve
the local receive trim separately from the public uplink carrier and the
orbit. Check the [nominal RS-44 frequencies](https://www.amsat.org/two-way-satellites/rs-44/)
against the selected mode. A single half-duplex transceiver cannot
monitor its own live return. A missing public spot gives no bound on
radiated power, decoding success or flight hardware state.

## Decision before a single emission

The Matrix sender acts on an explicit request. It can evaluate several
counterfactual settings immediately, even if this is the first visible
pass. The word count, public timing and waveform choices, radio setup,
assumed geometry and uncertainties suffice. The receiver need not answer
or even have a transmitter. No probe, automatic acknowledgment, timeout
retransmission, received-text command, spot query or return-data channel
is part of this decision. A manual Legacy FT operation is distinct from
a Matrix message. Observations can support passive tuning. A received
message cannot authorize a send or escalate the target.

1. Compute mean ground EIRP from radio watts, net TX gain and mean
   courtesy fraction. At the satellite, subtract uplink loss and add
   receive antenna gain. Compare the input in dBm with the input that
   would produce the desired share at the nominal small-signal gain.
   Receiver noise determines the uplink C/N₀ separately. A strong
   received station on Earth does not establish what our uplink supplies.
2. For a reported shared output of P watts, target fraction q and
   conversion gain G dB, the reference input is
   `30 + 10 log10(q P) − G` dBm. Add free-space loss and 3 dB polarization
   allowance, remove spacecraft receive and ground transmit gains and
   account for the active envelope to obtain the requested radio setting.
   A transmitter control step is a nominal estimate. Apply any numeric
   limit, available radio steps, peak and courtesy constraints. The
   existing Auto floor can exceed a small calculated target. The radio
   ceiling can leave a much larger shortfall.
3. Check possible start times and the closest approach over the complete
   train including launch flexibility. Freeze a single setting. Repeat
   the check when the waveform changes its duration. Compute wanted
   precompression demand again from the actual modeled spacecraft input,
   including elevation-dependent losses. Sum wanted, translated noise
   and other traffic in watts. Apply the shared power limit once. The
   result for this carrier is the **delivered carrier EIRP estimate**.
   These are independent quantities. The control equation does not
   compensate for a guessed fade, missing report or simulated battery loss.
4. Propagate to the actual peer or the conservative reception-area
   boundary. Include its antenna, optional building loss and receiver
   noise. Combine the linear ratios as `1/R = 1/Rup + 1/Rdown` as in
   the [ITU handbook](https://www.itu.int/dms_pub/itu-r/opb/hdb/R-HDB-42-2002-PDF-E.pdf#page=104).
   Compare the weakest sampled result with the agreed waveform and
   reserve. The minima for demand, delivered carrier and margin can
   occur at different times. Time sampling does not prove a continuous
   bound through rapid fading, pattern nulls or undocumented mode changes.
5. Look for a complete forecast at the ordinary 20% nominal demand.
   The earlier rule tested 25% and 30% only after a failed 20% forecast.
   The [current comparison](#comparing-complete-messages) also considers
   time saved and thin reserves, then a final 40% case for a missing fit.
   There must be a higher radio setting available, Auto drive, full
   envelope and an eligible RS-44, JO-97 or TO-108 opportunity. A possible
   overlap with a sensitive relay suppresses the extra steps, including
   when courtesy is explicitly set to full. Check again at launch.
   A 4 W or smaller station limit, a reduced envelope, an outage in
   simulation or an unqualified relay cannot supply extra headroom.
   Sensitive spacecraft and GEO have separate requirements. Selection
   in the catalog does not establish current authorization or service.

The 25%, 30% and 40% choices are engineering hypotheses. They represent
+0.97, +1.76 and +3.01 dB relative to 20% at the same geometry before limiting.
The extra demand is shared with other users. These percentages describe
neither measured occupancy nor an operator allocation. At 2135 km,
50 W into 0 dBi on RS-44 corresponds to about 5.85% on the nominal
model. The 20% goal would require about 171 W at the same gain. The
display flags a shortfall of about 5.3 dB at full drive. Raising the
target in that case adds **zero** useful RF. A 13 dB positive gain
error alone could instead put the request above the whole nominal
rating. Never infer a harmless power from antenna type alone. See
[Auto demand by spacecraft](automatic-demand.md), [AO-7 engineering
history](https://www.amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf#page=35)
and the [AO-73 operating note](https://amsat-uk.org/2023/12/13/ao-73-back-in-transponder-mode/).

### Comparing complete messages

The [native planner](../../../src/gui/matrix/satellite_transfer.cpp) keeps
the common-elevation opening and earlier fallback search. With radio
power control and a remote receiver or service disk, it also compares
13 equally spaced times and six nearby refinements with the geometric
peak. The ranking uses both legs at the applicable radio step. It uses
reference hardware to place this new candidate, then evaluates the actual
message at a single allowed setting under the requested conditions.
It does not optimize the opening against hidden simulation truth.
UTC alignment, the whole area, closing slots and launch allowance still
apply. This bounded search can miss narrow optimum windows.

An earlier compatible opening has priority for an explicit immediate
request. Otherwise a shorter train must finish no later. At equal
duration the alternate center needs over 0.05 dB improvement to replace
an existing choice. Increasing the demand target at equal duration needs
at least 0.5 dB gain when the original margin has less than 1 dB to spare.
These deadbands limit changes for tiny differences. They are engineering
choices, unrelated to any measured distribution of indoor fades. The
planner retains an agreed shared waveform. A usable shared plan does
not need a higher target just to select a faster waveform.

Only when no opening fits at 20%, 25% or 30% can a qualifying relay use
40%. The final step buys at most 1.25 dB over 30% at the same geometry.
Higher targets are rejected for a predicted sensitive overlap, reduced
envelope, explicit watt limit or modeled compression during the train.
An adverse simulation cannot promote a higher tier than the corresponding
conditional forecast. The live forecast cannot measure other users' demand.
Even 20% could be excessive under an incorrect gain assumption.
[AMSAT's RS-44 page](https://www.amsat.org/two-way-satellites/rs-44/)
describes its sensitivity and rotation fading. The [published FT4
trial](https://www.amsat.org/ans-152-amsat-news-service-weekly-bulletins-for-may-31/)
recommends very low drive for FT4. No percentage here is an operator
allocation. The Matrix changes do not increase Legacy FT4 drive.

For each sample, let U and D be the two C/N₀ values in dB-Hz and T the
required combined C/N₀. T includes the selected reserve for the actual
waveform. A shared reference must itself be met. Solving the reciprocal
noise sum for further downlink loss gives

`L = D − T + 10 log10(1 − 10^((T − U)/10))`.

If U ≤ T, no amount of ground RX gain closes the link. Otherwise the
minimum L across the reserved interval estimates tolerable additional
building or feed loss for fixed noise and antenna assumptions. The
calculation uses each pair of simultaneous values. It does not combine
the worst uplink and worst downlink from different times. For example,
U = D = 40 and T = 30 give 9.54 dB of additional downlink loss, though
the combined surplus is only 6.99 dB. Both results describe the same
link. Motion, noise pickup and indoor multipath can change those inputs.

### During an attended experiment

Before or early in a pass, check the current orbital elements, station
clock, downlink placement, inversion and UTC slot. Confirm the radio
mode and split, paired USB codec, modulator input, intended samples,
RF percentage and power response. Compare independently measured
output at that setting with the nominal value if available. Verify the
antenna path and losses. Correct a known shortfall at its source.
Represent repeatable station losses once in net gain. Check gain and
power again at closest approach. A nonzero Po or ALC indication alone
cannot calibrate watts. Avoid increasing drive to compensate for
suspected high SWR, a clipped waveform or a receiver tuning error.

If the nominal 20% target is still out of reach, use the available
headroom within the station and relay limits first. If the selected
waveform still lacks reserve, compare the higher permitted demand
targets immediately, before the usable window closes. Leave room for
other users and reduce drive if independent monitoring shows excessive
level. An operator can compare a known output with a timestamped
independent observation later. That is a separate measurement procedure.
It never becomes an automatic two-way exchange in Data Pump.

### Interpreting evidence during a pass

**23 December 2026 · operating clarification.** For a supervised experiment,
including one with AI assistance, use the remaining pass to distinguish
an underdriven uplink from a downlink that falls short at the intended
receiver. The [in-pass checklist](../../../docs/matrix-satellite.md#power-decisions-during-a-pass)
and the [one-way transfer rule](../../../docs/security.md#one-way-transfers)
apply together. The operator can act promptly on independent evidence.
Building a spot watcher or a reply detector that automatically requests
more power, another transmission or a different waveform would violate
that rule.

Three observations illustrate why the distinction matters.

* [No transmission](rs44-evening-pass.md#why-the-outbound-test-failed).
  Two controllers competed for the radio. A received call and an empty
  spot search supplied no test of the proposed uplink power.
* [A weak meter indication](field-lessons.md). On the later RS-44 pass,
  the IC-7100 indicated 16–19 on its 0–255 Po scale at the 4 W setting.
  N2YZH and KK7MNC nevertheless reported receiving AB3PI. Those numbers
  are instrument readings and a requested setting. They do not calibrate
  radiated watts or identify a generally adequate power.
* [A delayed report](second-pass.md#what-the-other-stations-sent).
  The spot for the 15:51:00 UTC call was absent at 15:53:19 and visible
  at 16:00:46. A two-minute timeout would have mistaken reporting delay
  for evidence of a failed call.

For a useful comparison, [record](field-lessons.md#what-to-record) the UTC
slot, both path geometries, radio command, measured output if available,
assumed relay gain and load, and independent receiver level with its
reference bandwidth. Label unknowns. The FT4 observations constrain the
combined path for those stations. Demonstrating the indoor Matrix goal
requires a complete Matrix decode at the intended receiver under stated
antenna, building and noise conditions.

## An indoor receiver

[ITU-R P.2109-2, Annex 1](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.2109-2-202308-I!!PDF-E.pdf#page=4)
models loss for an omnidirectional indoor terminal separately from
outdoor clutter. It accounts statistically for building construction
and path elevation. Its applicability starts at 80 MHz, excluding
AO-7's 10 m downlink. Thermally efficient construction can include
metallised glazing and foil. The age of a building alone is insufficient.
The model averages over building orientations and locations, with no
site-specific prediction for a particular wall, floor or window.

The following **theoretical** comparisons use the [reproducible
calculation](calculations/indoor-reference.cpp), equations 1–10 and
table 1. Compile with `c++ -std=c++20 calculations/indoor-reference.cpp -o /tmp/indoor-reference`
from this directory and run the resulting program. Each cell gives the
median and 90th percentile of entry loss in dB. The latter is a loss
percentile across the modeled population, not the probability of a
message being received or the fraction of a particular pass lost.

| RF MHz | Elevation | Traditional dB | Thermally efficient dB |
|---:|---:|---:|---:|
| 145.865 | 10° | 15.1 / 24.3 | 39.3 / 52.7 |
| 145.865 | 30° | 17.8 / 27.5 | 43.2 / 56.5 |
| 145.865 | 60° | 23.2 / 33.3 | 49.4 / 62.6 |
| 145.865 | 90° | 29.4 / 39.5 | 55.7 / 69.0 |
| 435.640 | 10° | 15.3 / 25.6 | 34.1 / 49.0 |
| 435.640 | 30° | 18.5 / 29.4 | 37.4 / 52.7 |
| 435.640 | 60° | 24.3 / 35.6 | 43.3 / 58.7 |
| 435.640 | 90° | 30.5 / 41.9 | 49.5 / 65.0 |

The software offers a fixed 0–70 dB assumption for the destination.
Default 0 preserves an outdoor comparison. Test a loss that covers the
intended part of the pass and keep additional margin for other errors.
This affects only the downlink before noise combination. Changes in
indoor electrical noise, shielding of external noise and antenna pattern
are independent. A fixed loss across a region is a scenario, not a
survey. Improving the receive site or selecting a longer common waveform
can matter much more than the attainable extra transmit power.

## Forecasts that can be checked offline

Use the [transfer test](../../../tests/test_satellite_transfer.cpp),
function `marginal_power`. The fixture begins at Unix second 1797777780
with the bundled RS-44 elements. The site is 30.5129° N, 97.8187° W and
the receiving site is 3° south. Both have zero assumed altitude here.
Use typical noise, a 13 dB reserve, six DATA words, two physical quiet
slots and 15 s of launch flexibility. Times below are transmission
calendar lengths, excluding that flexibility. These are conditional
forecasts with an active linear payload. There is no simulated selection
of live power from the other end's reception.

| TX / RX gain, dBi | Building dB | Shared C/N₀, dB-Hz | RF watts | Target | Min demand | Min carrier EIRP | Min margin | Duration |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 / 0 | 0 | Auto | 50 | 20% | 16.4% | 821 mW | 20.3 dB | 8.19 s |
| 0 / 0 | 6 | 40 | 50 | 20% | 16.3% | 816 mW | 15.8 dB | 12.29 s |
| 0 / 0 | 10 | 40 | — | — | — | — | — | no fit |
| 0 / 0 | 10 | 37 | 50 | 20% | 16.1% | 804 mW | 14.3 dB | 24.58 s |
| 0 / 0 | 15 | Auto | 50 | 20% | 13.5% | 677 mW | 14.1 dB | 122.88 s |
| 0 / 0 | 20 | Auto | — | — | — | — | — | no fit |
| 6 / 0 | 0 | 48 | 14.5 | 20% | 19.0% | 948 mW | 20.9 dB | 8.19 s |
| 6 / 0 | 0 | 49 | 18.5 | 25% | 24.2% | 1209 mW | 21.9 dB | 8.19 s |
| 6 / 0 | 0 | 50 | 22 | 30% | 28.8% | 1438 mW | 22.7 dB | 8.19 s |
| 6 / 0 | 10 | 40 | 22 | 30% | 28.6% | 1429 mW | 14.3 dB | 12.29 s |

The comparison with 6 dBi transmit gain deliberately exposes radio
headroom. It must not be attributed to the measured Cedar Park antennas.
A shared C/N₀ is a separate lower bound used to select the same waveform
at each endpoint. It can be stricter than the minimum reserve for a
particular discrete waveform. Plan that agreement offline. Auto at both
ends does not guarantee independent selection of an identical profile.
A shorter message can fit where a longer one fails. No fit means the
bounded forecast found no admissible train, not a physical impossibility.

### Comparing the same 1,080 forecasts

The [native comparison](calculations/pass-selection.cpp) uses the
[fixed test elements](../../../tests/satellite_fixture_elements.cpp)
and the same initial epoch, TX site, typical noise, reserve, quiet slots
and launch allowance as above. It selects the first common RS-44 pass
in 2,400 seconds for each of six receivers. Their coordinates are in
the calculation. Use Auto power and profile, a point receiver at 0 dBi,
TX gain 0, 3 or 6 dBi, building loss 0, 3, 6, 9, 10, 12, 15, 16, 17,
18, 19 or 20 dB, and 1, 6, 15, 30 or 60 DATA words. The comparison
isolates RS-44. Repeating the revised calculation with Auto courtesy
and the complete fixture catalog produced identical rows for this pass.
The [overlap tests](../../../tests/test_satellite_transfer.cpp) separately
exercise cases in which a sensitive relay changes the decision.

| TX gain | Cases | Fit at `0de36964` | Revised fit | Shorter | Same duration with >0.05 dB gain | Newly fit using 40% |
|---:|---:|---:|---:|---:|---:|---:|
| 0 dBi | 360 | 118 | 120 | 37 | 35 | 0 |
| 3 dBi | 360 | 154 | 164 | 99 | 18 | 9 |
| 6 dBi | 360 | 154 | 171 | 92 | 3 | 17 |
| All | 1,080 | 426 | 455 | 228 | 56 | 26 |

All 426 prior fits remained feasible without longer airtime or later
completion in this comparison. Of the 228 shorter trains, 103 gave up
more than 0.05 dB of surplus. The lowest revised margin was 13.03 dB.
Comparing duration alone had allowed some later finishes, so the planner
also checks the UTC end. Retaining the earlier fallback search before
comparing the new opening avoided losing useful equal-duration choices.
The test grid repeats closely related geometries and deliberately includes
hard cases. These counts cannot estimate a field success rate. Even with
the changes, 240 of 360 cases with two 0 dBi antennas had no fit.

* At 41.7° N, 74° W, 0 dBi at both ends and no building loss, 60 words
  took 253.952 s at 13.56 dB in the earlier forecast and 63.488 s at
  13.24 dB in the revised forecast. Both used 50 W. Moving the opening
  improved the limiting part of the path enough to change the waveform.
  At 12 dB building loss, one word went from no fit to 138.24 s with
  13.71 dB margin. This calculation assumes both ends can use the chosen
  profile. The result alone does not configure an independent receiver.
* For the site 3° south with **6 dBi TX gain**, 9 dB building loss and
  six words, the choice changed from 14.5 W for 12.288 s to 22 W for
  8.192 s at 13.69 dB. A separate shared-profile check without building
  loss required 29.5 W at the 40% target for 51 dB-Hz. Only about
  0.73 dB of additional downlink loss was available at that threshold.
  The 52 dB-Hz request still failed.
* The [transfer test](../../../tests/test_satellite_transfer.cpp) also
  checks a short receding window near 1,580 km with 24 dBi net TX gain.
  The 20% and 25% targets fall below the modeled 0.5 W first step.
  It fits at 30% only after checking that step across the train.
  Unknown overlap with a sensitive relay still prevents the increase.

**Historical calculation.** Use the source, headers and any linked
libraries together from revision `71af71f4` for the demand-based baseline.
The [current elevation profile](../../../docs/matrix-satellite.md#choosing-tx-power)
replaced that controller and its calculation API.

To reproduce the grid, build `test_satellite_transfer` in the native
Ninja dev profile. From the repository root, link the same application
libraries and fixed fixture object as that test. For comparison, run the
same calculation against a separate build of the earlier revision with
its own matching headers and libraries. Pair rows by the first four
columns. Compare complete UTC ends and airtimes to 1 ms.

```sh
cd build/dev
work=$(mktemp -d)
libs=$(ninja -t commands test_satellite_transfer | tail -1 | sed -E 's/^.* -o test_satellite_transfer +//;s/ +&&.*$//')
c++ -std=c++20 -O2 -I../../include -I../../src/gui \
  ../../_ref/satellite/Astra-6.3/calculations/pass-selection.cpp \
  CMakeFiles/test_satellite_transfer.dir/tests/satellite_fixture_elements.cpp.o \
  -o "$work/study" $libs
"$work/study" > "$work/grid.csv"
"$work/study" --catalog > "$work/catalog.csv"
cmp "$work/grid.csv" "$work/catalog.csv"
```

## Widening the receive search without collecting all its noise

[Icom specifies ±0.5 ppm frequency stability](https://www.icomjapan.com/lineup/products/131/?open=2).
For two independent ground radios bound the reference error by the
sum of the absolute contributions on their two RF frequencies. For the
nominal RS-44 pair this gives 0.5 × (145.965 + 435.640) = 290.8025 Hz.
Keep any larger previous allowance and account for the audio edge and
declared motion. Resolve overlapping catalog uplinks conservatively from
the public carrier so both endpoints see the same reference. The
[planner](../../../src/gui/matrix/satellite_link.cpp) retains approximately
±291 Hz for V/u and ±436 Hz for U/v. A transponder shift, unexpected
oscillator drift, a large site error or an old orbit can exceed this.

The ordinary 32-position lattice occupies −1000 through +937.5 Hz
relative to center. Recentering Matrix audio to 1650 or 1775 Hz leaves
room for the whole aperture above 250 Hz. The modeled guarded upper
edges are 2981.25 and 3231.25 Hz respectively. Direct USB control
requests 3600 Hz USB-D receive width for this LEO operation. See
[Icom's IF filter table](https://www.icomamerica.com/api/download.php?fl=JTJGdXBsb2FkcyUyRnN1cHBvcnQlMkZtYW51YWwlMkZJQy03MTAwX0VOR19GTV81LnBkZg%3D%3D&post_id=2288#page=101).
A filter-width readback cannot certify flat amplitude or phase at an
edge. The analog TX response and radiated upper tones still require
independent verification. This adjustment moves the dials reciprocally
and leaves the public carrier and Matrix data format intact.

The [native planner](../../../src/matrix/link_plan.cpp) compares the
whole aperture with a second candidate retaining it and adding five
overlapping energy windows. For a full half-width of S FFT bins, put
E = S − 4. Local centers are zero, ±ceil(E/2) and ±E. Each covers
four bins either side. Reserve half a bin at the edge. For credit, the
worst distance to the nearest center plus half a slow-clock word's
declared slew must fit in 3.5 bins. The receiver must keep the selected
search with the profile. The same FFT coefficients feed all windows,
but their separate scoring, history and trials still cost work, memory
and detection threshold. Long or fast-moving signals can lose the local
advantage. A large sudden tuning jump can break the smooth-motion bound.
The full score remains available. No extra sync field is transmitted.

For one ten-bit word and one quiet slot, the 3 W RS-44 example in the
[guide](../../../docs/matrix-satellite.md) takes 8.192 s. A 1 W example
at 13 dB reserve takes 30.72 s. At 18 dB the 1 W example instead needs
a 655.36 s instantaneous fallback, too long to complete on that pass.
The [link test](../../../tests/test_satellite_link.cpp) retains the
earlier narrower-reference comparison. The wider search can cost a
pass under weak conditions. Both spacing and rate are discrete.

### What was exercised

The native CPU test synthesizes two known DATA words at a common
40 dB-Hz reference, independent Gaussian I/Q noise and alternating
±3 Hz tuning steps every quarter second. Test center offsets in Hz
were 0, ±62.5, ±250 and ±290 for RS-44, and ±93.75, ±375 and ±435
for JO-97. Both words and physical quiet closure were recovered at
all 13 placements. Neither noise-only control reported DATA. A fixed
seed gives a deterministic regression, no statistical error-rate bound.
This does not test the analog passband, field oscillator distributions,
real-time GPU service or Matrix communication over a satellite.

A second native test in the same file uses `matrix::simulate` with the
planner's declared 0.5 ms delay, 0.1 Hz spread, 100 ppm clock bound,
phase noise and moving RF references. It retains the six-window CPU
search. For each relay it first sets the agreed 40 dB-Hz level
(41.864 dB block E/N₀) and then uses the modeled two-leg transfer with
changing geometry and orbital residual. Seeds are the NORAD number and
that number plus one respectively. Background noise is fresh. RS-44
and JO-97 each recovered both DATA words followed by one completion
in both conditions.

The same test also covers a receiver 3° south of the TX site with
10 dB of building loss on the RS-44 downlink and 0 dBi at both ends.
The physical forecast at 50 W supplies at least 37 but less than
40 dB-Hz. Both endpoints use a shared 37 dB-Hz profile and a 13 dB
reserve. The native CPU receiver recovered both words and one completion
at the agreed level and again with the moving path. It received no
information about the transmitter's power or destination loss. These
six runs exercise the declared model. They cannot establish performance
in a particular building, with simultaneous worst-case errors, or
under a measured distribution of real fades.

The listening-only FT survey optionally interleaves neighboring
30-second windows and gives a fresh decode one additional dwell.
Spectrum power or stale text cannot renew a window. A single radio can
miss traffic elsewhere. The former Legacy FT Auto strategy estimated a possible overlap and
closest approach through preparation, slot wait and burst. This protects
against freezing an earlier, higher RF step on approach. Both functions
are separate from deciding whether a Matrix message should be sent.

**Implementation update.** [Legacy Satellite](../../../docs/legacy-modem.md#live-satellite-operation)
retains the closest-approach estimate for FT bursts under both Auto and
numeric ceilings. Its current Auto uses the selected relay's nominal
full-amplitude drive without a second reduction for overlapping satellites.
Matrix still evaluates overlap for its own waveform and extra drive.

## Drive and relay output after JO-97

23 December 2026. This update supersedes the 1 dB preference in
[Comparing complete messages](#comparing-complete-messages). The
[JO-97 attempt](jo97-matrix-launch.md#what-changed-after-the-pass)
had no higher radio setting available. A separate question is what to
do when spare power exists and the waveform is already agreed.

For the same duration and no later finish, an available higher RF step
can now be used when the minimum margin is less than 3 dB above the
requested reserve and **both** that margin and the additional RX loss
allowance improve by at least 0.5 dB. A fixed common waveform retains
its rate and calendar. The highest 40% scenario still requires no fit
through 30%. The thresholds express a preference for usable margin
on an attended one-way transfer. They are not measured safe shares
or an estimate of building penetration. Building loss depends on
frequency, geometry, construction and probability, as described in
[ITU-R P.2109-2](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.2109-2-202308-I%21%21PDF-E.pdf#page=4).
Give the intended peer its own loss allowance.

The [RS-44 regression](../../../tests/test_satellite_transfer.cpp)
uses a 6 dBi TX station, a 0 dBi peer three degrees south, a shared
48 dB-Hz reference, 18 dB reserve, six words, two closing slots and
15 s launch slack. In this controlled forecast the ordinary 14.5 W
case yields 20.88 dB minimum margin and 0.64 dB additional RX loss
allowance. Auto selects 18.5 W and yields 21.93 dB and 1.70 dB.
Both trains take 8.192 s. At 17 dB reserve the ordinary setting stays.
This illustrates an available RF step. It cannot establish the watts
needed for a different station, relay or pass.

At each sampled instant let U and D be linear uplink and downlink
C/N₀, R the required combined C/N₀ including reserve or the agreed
reference, and P the predicted delivered relay carrier EIRP. Holding
U fixed requires D at least R U / (U − R), impossible if U ≤ R.
The minimum required carrier is therefore P R U / [D (U − R)].
The plan shows the largest such requirement over the window. The
minimum delivered carrier may occur at another time. The fit is
checked on simultaneous values, not by comparing unrelated extrema.

At fixed effective transponder gain a ground drive loss lowers both
U and D together. The separate TX loss allowance in dB is the
minimum of 10 log₁₀[(1/U + 1/D)⁻¹ / R]. Recovery from compression
could help as drive falls, but this estimate credits none. Additional
ground RX loss reduces D alone. These two loss allowances spend the
same reserve. The regression reevaluates 129 instants per case at
the reported thresholds, including the independent 20%, 25%, 30%
and 40% cases. The checks concern the model, not field reliability.

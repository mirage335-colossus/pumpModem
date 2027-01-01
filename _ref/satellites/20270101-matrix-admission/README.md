# How much reserve does a Matrix satellite pass need?

**The revised planner admits 31 of 110 passes at 13 dB, up from 14.**
It admits 69 at 8 dB and 78 at 6 dB. Extensive interleaving makes
a short dip a poor stand-in for the usable power of a whole DATA word.
The new calculation retains the actual losses on both legs, including
antenna pattern, and compares the reserve against each interleaved word.

## Why the operating default is 6 dB

The [Matrix satellite control](../../../src/gui/matrix/satellite_panel.cpp)
and [native settings](../../../src/gui/matrix/satellite_link.hpp) now start
at **6 dB**. This leaves approximately four times the estimated threshold
power after the separate station and propagation allowances. The public
Auto waveform reference stays at 13 dB so a receiver can construct its
calendar independently of the sender's margin selection.

On the [same 110 local passes](word-week.csv), 6 dB kept all 31 passes
offered at 13 dB and added 47. Of the 78 offers, **50** reached the
half-footprint reference, **20** reached 25%, **7** reached 12.5% and
**1** reached 6.25%. Lowering the reserve further to 0 dB added only
three offers overall, although more reached the widest footprint.
A fixed Loveland receiver retained 23 of the 78 offers. These counts
use separate searches at each reserve and cannot predict delivery.

At Loveland the [fixed RS-44 word](linear.md#did-the-original-rs-44-booking-need-positive-snr)
had 10.81 dB of modeled usable margin, leaving **4.81 dB** above the new
reserve. Comparable JO-97 and AO-73 words also fell between 6 and 13 dB.
The [FM results](fm.md) include recoveries below 6 dB of estimated margin.
The [fade trials](fades.md) include misses above it. The default
is an operating choice for attended experiments. It does not establish
a universal decoder threshold or calibrate either radio path.

## Matched Cedar Park forecasts

The [word-energy run](word-week.csv) and [original run](week.csv)
share the 110 pass identities, element set, launch allowance, public
calendar menu and Auto station settings described [below](#one-week-at-cedar-park).
All reservations from the original run still qualified at the same reserve
in this comparison. The choice of time and footprint could change.

| Forecast | 13 dB | 10 dB | 8 dB | 6 dB | 4 dB | 3 dB | 0 dB |
|---|---:|---:|---:|---:|---:|---:|---:|
| Previous minimum-sample model | 14 | 41 | 58 | 74 | 79 | 79 | 81 |
| Revised model, no destination | **31** | **58** | **69** | **78** | **79** | **79** | **81** |
| Of those, half-footprint | 5 | 22 | 34 | 50 | 63 | 69 | 78 |
| With Cedar Park as explicit destination | 19 | 36 | 44 | 52 | 60 | 64 | 72 |
| With Loveland as explicit destination | 7 | 19 | 21 | 23 | 26 | 29 | 31 |

| Relay | Passes | 13 dB | 10 dB | 8 dB | 6 dB | 4 dB | 3 dB | 0 dB |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| RS-44 | 35 | 18 | 27 | 32 | 34 | 34 | 34 | 34 |
| JO-97 | 23 | 11 | 19 | 20 | 22 | 23 | 23 | 23 |
| AO-73 | 25 | 2 | 12 | 17 | 22 | 22 | 22 | 24 |
| TO-108 | 27 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

At 13 dB, 5 windows reached the 50% area reference, 17 reached 25%,
6 reached 12.5% and 3 reached 6.25%. The **19** counts a separate
point check at Self on the same bookings. The reference downlink moves
with the spacecraft. A fixed receiver, even at the transmitter, may
have a different slant range and elevation and can fall into its own
zenith null. Every accepted main booking passed native preflight at
the reservation start and at the 15 s launch limit. These comparisons
do not measure radio or decoder success.

**Antenna controls.** At 13 dB the counterfactual flat, TX-only
vertical, RX-only vertical and two-vertical runs admit 83, 76, 59 and
31 passes respectively. These controls change *which leg gets the
installation and pattern allowances* on the broadcast geometry. They
are not separate TX and RX success rates. The normal GUI treats Auto
and numeric 0 dBi identically. Gains through +5 dBi retain the vertical
losses and higher gains represent tracked directional antennas. Only
low-level study controls bypass losses at zero gain. Switching to full
duty on this same relay set admits 31.

## Calculating the word margin

The [native scheduler](../../../src/gui/matrix/satellite_transfer.cpp)
first prices the physical path, including the elevation-dependent drive,
range on both legs, relay response, installed gains, and noise at each
receiver. For ordinary contiguous LEO coded MFSK it considers every
legal public UTC start inside the launch allowance. It samples C/N₀ on
at least 16 intervals up to 5 s long, interpolates **linear power** and
integrates only over DATA placements. It uses the transmitter's rotated
interleaver and balanced group widths. Setup, closing silence and later
words cannot rescue the current word.

The [word estimator](../../../src/gui/matrix/satellite_energy.hpp)
uses two moments of the resulting placement powers.

1. Keep the weakest `M` placements, with `M` from the native calendar's
   isolated or periodic interruption bound. This covers a gap hitting
   the strongest signal even when such a subset could not be erased by
   one contiguous gap. The flat calendar already debits the number of
   lost tones. Normalize over the survivors to avoid charging it twice.
2. Let `F` be the native [saturation count](../../../src/matrix/link_plan.cpp),
   `S` the sum of credited linear powers and `Q` the sum of their
   squares. The usable level is `sqrt(max(0, (S² − F Q) / (M (M − F))))`.
   Equal powers reproduce the original constant-power quote. Concentrated
   energy earns less credit than its arithmetic mean.
3. Bound unusually bright placements before applying that formula.
   Maximize the expression over credits between zero and the available
   power in each placement. If the peak exceeds `S/F`, clip the
   largest values at a common ceiling where the **clipped** sum equals
   `F` times the ceiling. With `k` clipped entries the ceiling is the
   sum of the other entries divided by `F − k`. This keeps the result
   monotone in each path sample. Without that property a conservative
   receiver disk could receive a better estimate than a brighter point
   inside it. The [receiver](../../../src/matrix/coded_mfsk.hpp) normalizes
   base looks but does not implement this optimization.
4. Compare the lowest usable word level over all permitted launches with
   the selected profile requirement, edge allowance and requested reserve.
   The comparison uses unrounded power. Visibility, FM capture, illumination,
   calendar compatibility, access duration and any explicitly agreed
   shared C/N₀ floor remain independent constraints. Other can veto a
   frozen booking. It cannot select a replacement window within the pass.

The [matched fade checks](fades.md) document conservative misses **and**
a false positive under an abrupt single-tone spike. This estimate is for
slow forecast variation. A grid of orbital samples cannot predict
fast fading, interference, receiver overload, or loss of frequency lock.

## Checks against field experiments

The [linear study](linear.md) prices the historical DATA at **10.81 dB**
for RS-44 at Loveland, **8.97 dB** on the second JO-97 word and
**11.80 dB** for AO-73 at Fort Worth. On equal 1,700 km legs RS-44
has an estimated 8.3–10.5 dB advantage under the assumed conversion
gains. Its higher orbit can reverse that ranking at equal elevation.
The 10 s interruption allowance costs only 0.29 dB at Loveland.
Increasing the rated power ceiling alone has no effect before limiting.
The [original RS-44 booking](linear.md#did-the-original-rs-44-booking-need-positive-snr)
still falls about 2.2 dB short of the requested 13 dB reserve at Loveland,
even though the modem requirement already allows about −20.3 dB SNR in
2.5 kHz. This is a forecast shortfall, not evidence of a failed decode.

The [FM study](fm.md) covers SO-50 and SO-131 separately. The modeled
SO-50 Arkansas word margins span −0.16 to +3.72 dB. SO-131 C is
+11.36 dB. Capture is a separate uplink check. These are estimates on
selected recorded windows, including guided or retuned offline replays.
No fixed penalty can be assigned to every site's trees or feed line from
these observations. In particular, RS-44's noise-weighted forecast
exceeded observations by about 1 dB at Loveland and 14.5 dB at Highland,
where the pass also fell below the receiver elevation guard.

## Recording and data integrity

The archive links below lead to the recorded inputs behind the comparisons.
At commit `558782c7`, all **987 entries** in these eight SHA-256 manifests
matched the Git blobs (1,456,831,889 bytes checked). Entries include
recordings, timing, observations and related files. Several archives
also cover other signals or experiments. To repeat the check in a clean
checkout, run `sha256sum --quiet -c FILE` in each manifest's directory,
using the linked filename for `FILE`.

| Field archive | Verified manifests | Entries |
|---|---|---:|
| [RS-44, 1 January](../RS-44/20270101-0125/README.md) | [SHA256SUMS](../RS-44/20270101-0125/SHA256SUMS) | 592 |
| [JO-97, 28 December](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/README.md) | [SHA256SUMS](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/SHA256SUMS) | 144 |
| [AO-73 sweep, 28 December](../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/README.md) | [SHA256SUMS](../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/SHA256SUMS) | 151 |
| [AO-73, 31 December](../AO-73/20261231-1107/README.md) | [recordings.sha256](../AO-73/20261231-1107/remote/recordings.sha256), [wav.sha256](../AO-73/20261231-1107/remote/wav.sha256) | 4 + 4 |
| [SO-50, 29 December](../SO-50/README.md) | [16:29 SHA256SUMS](../SO-50/20261229-1629/recordings/SHA256SUMS), [18:07 SHA256SUMS](../SO-50/20261229-1807/recordings/SHA256SUMS) | 11 + 12 |
| [SO-131, 29 December](../SO-131/README.md) | [SHA256SUMS](../SO-131/20261229-1652/field/SHA256SUMS) | 69 |

## SONATE-2 source compatibility

This separate Satellite Tunnel control checks the vertical-antenna
study model. The original temporary comparison logs were removed.
The [56-row table](sonate-equivalence.tsv) comes from a reconstruction
using the recorded inputs. All 56 rows matched between the exchange
source at `c2eec21b` and the implementation at `558782c7`. Each row
contains [status](../../../include/datapump/tunnel/sonate.hpp), uplink
input, spacecraft EIRP, C/N₀ and three signed reply fields. Floating-point
values use 17 significant digits. Both builds use the same public
headers and [30 December elements](../../../tests/virtual_satellite_elements.cpp).
Both stations are at 30.5052° N, 97.8203° W, 240 m in Cedar Park.
Starts are `1798584738 + 4 × slot` seconds with slot values 0 through 91
in increments of 7. There are four seeds at each of 14 instants. Seeds
1 and 35 spin at 5 degrees per second and use 5 TECU. Seeds 2 and 10
have zero spin and use 0 and 20 TECU, respectively. Seed 10 uses
+5.5/+5.9 dBi TX/RX corrections and the other cases use 0 dBi on both
legs. Uplink, reply and delay durations are 1.30,
1.13 and 0.36 seconds. The study-only `net_vertical_reference` flag is
set, which the historical implementation ignores.

From a Linux Ninja checkout with the baseline commit available, run

```sh
cmake --build build/dev --target test_tunnel_sonate --parallel 2
python3 _ref/satellites/20270101-matrix-admission/sonate-equivalence.py
```

The [comparison script](sonate-equivalence.py) links the
[C++ probe](sonate-equivalence.cpp) separately against each exchange
implementation with the same compiler flags and libraries. It compares
both outputs and the archived table byte for byte without replacing it.
The result covers only these synthetic geometries and impairments.

## Earlier minimum-sample comparison at `c2eec21b`

The following results preserve the baseline, including the earlier
meaning of numeric 0 dBi and the historical rounding experiment.

**At 13 dB the planner accepted 14 of 110 local passes.** The same
week yielded 58 at 8 dB and 74 at 6 dB. These are conditional scheduling
decisions from the native planner at `c2eec21b`. The fraction rejected
is plausible for the settings. It does **not** measure the fraction of
unusable radio paths.

For attended experiments with uncharacterized verticals, **6 dB** is a
reasonable starting point. It keeps a factor of about four in received
power over the estimated waveform requirement at the weakest checked
instant. **8 dB** trades opportunities for more headroom. **13 dB**
asks for about twenty times the threshold power. No field series
establishes any of these as a universal requirement or reliability level.
The operating default at that revision was 13 dB.

## One week at Cedar Park

Every row in [week.csv](week.csv) represents a complete 5° local pass
between 1 and 8 January 2027 at 05:00 UTC. Use Cedar Park at
30.5129° N, 97.8187° W, 286 m with 5 miles of station uncertainty and
the [archived 01:15 UTC elements](../RS-44/20270101-0125/pass/2027-01-01-01_15-OMM.kvn)
without learned corrections. This is a projection made with one orbit
snapshot. Exclude passes clipped by the ends of the week.

The [native study](admission.cpp) runs the [GUI transfer planner](../../../src/gui/matrix/satellite_transfer.cpp)
on each pass independently. Select the four initially eligible direct
amateur linear LEO relays under **Auto (Avoid Fragile)**, the default
offsets, one ten-bit word, Auto power with IC-7100 control, Auto pass
use and gaps, typical noise, no indoor loss and no explicit shared C/N₀.
Allow 30 s before the earliest launch and 15 s launch slack. No **Other**
receiver is selected in the main comparison. Each reserve gets a fresh
search, so the waveform, opening and footprint can change. Each accepted
opening also passed the conditional preflight at its planned start.
This does not simulate radio availability, contention between passes,
orbital updates, the relay's actual state or reception.

| Relay | Local passes | 13 dB | 10 dB | 8 dB | 6 dB | 4 dB | 3 dB | 0 dB |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| RS-44 (44909) | 35 | 7 | 25 | 31 | 33 | 34 | 34 | 34 |
| JO-97 (43803) | 23 | 7 | 15 | 20 | 22 | 23 | 23 | 23 |
| AO-73 (39444) | 25 | 0 | 1 | 7 | 19 | 22 | 22 | 24 |
| TO-108 (44881) | 27 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| **All** | **110** | **14** | **41** | **58** | **74** | **79** | **79** | **81** |

At 13 dB **none** met the preferred half-footprint goal. Five settled
for 25%, eight for 12.5% and one for 6.25%. At 6 dB, 35 met the half-area
goal, 24 met 25%, 14 met 12.5% and one met 6.25%. The fraction describes
the planner's reference geometry. A station inside it may still miss the
transmission. An explicit destination can veto the chosen window without
moving it. The extra columns below test two point destinations with zero
destination radius on those same reservations.

| Additional condition | 13 dB | 10 dB | 8 dB | 6 dB | 4 dB | 3 dB | 0 dB |
|---|---:|---:|---:|---:|---:|---:|---:|
| Half-footprint target | 0 | 8 | 23 | 35 | 50 | 56 | 75 |
| Cedar Park as explicit destination | 7 | 16 | 22 | 35 | 43 | 46 | 66 |
| Loveland (40.42° N, 105.06° W, 1520 m) | 0 | 3 | 10 | 17 | 20 | 22 | 25 |

### What changed the count?

* **Ground antennas.** At 13 dB, numerical 0 dBi on both legs admitted
  **79**, Auto only at TX **65**, Auto only at RX **48** and Auto at
  both ends **14**. Each [Auto station](../../../include/datapump/satellite/station_loss.hpp)
  allows 3 dB for installation plus 0–12 dB for the vertical pattern.
  These losses depend on elevation independently at each station. They
  combine with range, polarization, low-angle losses and relay response
  before applying the requested reserve. The public calendar reference
  chooses the waveform. Its nominal 13 dB is not another 13 dB debit.
* **Geometry.** At 13 dB with both antennas on Auto the numbers admitted
  by peak elevation were 0/48 below 20°, 1/20 from 20° to below 30°,
  10/25 from 30° to below 60° and 3/17 at 60° or above. Short range
  does not ensure a strong link near a vertical antenna's null.
* **Courtesy.** Full duty in place of Avoid Fragile changed none of
  these 110 decisions. The control keeps the same satellite set and
  elevation-based PEP. It does not test AO-7 or other opt-in modes.
* **Rounding.** The [link quote](../../../src/gui/matrix/satellite_link.cpp)
  rounds equivalent path loss up by less than 1 dB for some public
  minimum-duration calendars. Using unrounded physical C/N₀ in that
  comparison alone admitted six more passes at 13 dB and lost none.
  Totals at 13, 10, 8, 6, 4, 3 and 0 dB became 20, 46, 63, 76, 79, 79
  and 81. This was a temporary diagnostic variant of the original model.
* **Sensitivity.** The median additional downlink sensitivity that
  cleared a failed 13 dB search was 5.5 dB over all 96 exclusions.
  Median by relay was 2.38 dB for RS-44, 3.13 dB for JO-97, 5.5 dB
  for AO-73 and 17.5 dB for TO-108. These are upper ends of 0.25 dB
  search brackets. The search can change the transmission and retains
  the uplink constraint. The credit cannot be read as a measured loss
  or as an equivalent change to the requested reserve.

TO-108 deserves separate treatment. The model assumes a
[0.1 W relay with 109 dB gain](../../../include/datapump/satellite/transponder.hpp)
and [2 s on every 7 s](../../../include/datapump/satellite/health.hpp).
Even flat antennas admitted only one pass at 13 dB.
Five recorded attempts yielded no confirmed return. These include
[27 December](../../satellite/Astra-6.3/measurements/to108-matrix-20261227/README.md),
[two on 28 December](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/README.md),
and both [eclipse](../../satellite/Astra-6.3/measurements/to108-matrix-20261229/README.md)
and [daylight](../../satellite/Astra-6.3/measurements/to108-day-20261229/README.md)
on 29 December. Relay availability and tuning remain uncertain.

## What the recordings constrain

The [fixed booking calculations](holdouts.md) use the actual historical
sites, times and waveforms. They test the physical minimum with both
Auto antennas before reserve and any integer quote penalty. They do not
search for a different opening.

* **JO-97, Alamogordo.** The second word had 8.13 dB minimum margin and
  9.09 dB energy-averaged margin during DATA. Offline frequency correction
  enabled normal completion including all five quiet slots.
* **AO-73, Fort Worth.** The scheduled window including launch slack had
  4.59 dB minimum. During DATA the minimum was 5.84 dB and the energy
  average 12.88 dB. Replay recovered the word with pass-end closure.
  Under the earlier minimum-sample rule, a 6 dB floor excluded this
  booking and a 4 dB floor cleared the physical margin check. The
  [usable word estimate](linear.md#usable-energy-across-one-recorded-word)
  for the transmitted DATA is 11.80 dB. A similar forecast in North Texas yielded no
  DATA at the original tuning.
* **[RS-44, Loveland](../RS-44/20270101-link-budget/AUTO.md).** The
  booked minimum was 21.6483 dB-Hz against 13.6507 dB-Hz required.
  The difference is just below 8 dB. This mathematical boundary is
  finer than the model's accuracy. Retuned replay recovered DATA.
  This was the pass used to develop the station model. It still
  overpredicted the full-word Highland measurement by about 14.5 dB.

The [SO-50 sensitivity trials](../SO-50/20261229-1807/sensitivity/README.md)
and [SO-131 field replays](../SO-131/README.md) also show why to separate
acquisition, tuning and completion from raw signal strength. SO-50's
recorded word had 2.93 dB modeled margin under the old flat assumptions.
Three replays completed with 1 dB added background and none with 3 dB.
These FM cases have different capture conditions and are excluded from
the linear relay counts.

### Independent AO-73 power sweep

For six aligned 3.072 s words on 28 December, compare the
[100 Hz excess-power measurements](../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/comparison/data-method.md)
with the native two-leg budget at the [recorded midpoint geometries and
nominal watts](../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/comparison/comparison.csv).
Use the nominal altitude fallback for the noise model, typical noise and
no additional power quantization. Approximate C/N₀ as the measured SNR
plus 10 log₁₀(100 Hz), or 20 dB, assuming locally flat noise and the
signal contained in the aperture. See the [bandwidth relation, p. 5](https://indico.esa.int/event/111/contributions/258/attachments/453/498/ICATT2016-paper-ASTOS_8.1.pdf#page=5).

| UTC start | Site | W | Observed proxy, dB-Hz | Flat, dB-Hz | Auto, dB-Hz | Native replay |
|---|---|---:|---:|---:|---:|---|
| 10:08:15 | Highland | 35 | 28.18 | 32.08 | 24.93 | DATA, recording cut short |
| 10:10:09 | Highland | 35 | 27.00 | 30.61 | 23.90 | Complete |
| 22:22:15 | Alamogordo | 35 | 35.14 | 45.15 | 31.64 | Complete |
| 22:22:55 | Alamogordo | 17.5 | 32.66 | 39.85 | 29.79 | Complete |
| 22:23:47 | Alamogordo | 8.75 | 24.87 | 32.54 | 24.55 | Complete |
| 22:25:13 | Alamogordo | 35 | 21.94 | 28.62 | 22.08 | No DATA |

Auto came closer in all six cases. Observed minus Auto ranged from
−0.14 to +3.50 dB. That measures model agreement. The [added-noise
replays](../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/analysis/noise-replay.md)
address a different question. The 8.75 W recording completed in two of
three trials at +1 dB background and one of three at +3 dB. Highland's
second 35 W recording completed in three of three at +1 dB, two of
three at +3 dB and one of three at +6 dB. A successful decode can
therefore have little headroom. Each series reuses one recording.

These are selected, aligned bursts from two passes. Unaligned attempts
lack measurements. Neither site provides a calibrated
antenna, noise floor or radiated power. Do not subtract a long-word
threshold from these short-word observations or infer a universal
uplink, downlink or spacecraft correction. The evidence supports
retaining realistic losses and treating the additional reserve as an
operator's choice.

## Reproduction

From a configured Linux Ninja development build at the repository root,
with a new directory for the temporary reports, run

```sh
cmake --build build/dev --target test_satellite_link --parallel 3
build/dev/test_satellite_link
study=_ref/satellites/20270101-matrix-admission
out=local-evidence/matrix-admission-repeat
python3 "$study/reproduce.py" "$out"
for table in word-week.csv sweep.csv holdouts.txt linear.txt fm.txt fades.csv
do
    cmp "$study/$table" "$out/$table" || exit 1
done
```

[reproduce.py](reproduce.py) links the five C++ calculations to the
current native test libraries. It compares [word-week.csv](word-week.csv)
to the retained [week.csv](week.csv) baseline. The other reference tables
preserve the [AO-73 power sweep](sweep.csv), [fixed booking controls](holdouts.txt),
[linear budgets](linear.txt), [FM budgets](fm.txt) and [native replay decisions](fades.csv)
for paired comparison after future changes. Each current output matched
a second run byte for byte on the same Linux development build. Remove the
temporary copies after checking. Keep the reference weeks to match
individual passes across planner changes. `rise_unix` is UTC in seconds. `flat13`, `tx13`,
`rx13` and `full13` are the four controls above. `areaN` gives the chosen
fraction at N dB, zero for a local fallback and blank for no booking.
`selfN` and `lovelandN` are the two point checks, blank without a
booking. The diagnostic credit appears only on failed 13 dB searches.

The v3 [virtual host log](../../../src/virtual_radio/diagnostics.cpp)
uses relative epochs. Its clock entries count timeline changes, and
`TX-played` reports playback only. The [radio snapshot](../../../src/gui/virtual_settings.cpp)
does not list the rejected passes, their sites or their requested
reserves. This study cannot reconstruct the individual decisions of
the modified `7f413c2eede0` build from that log.

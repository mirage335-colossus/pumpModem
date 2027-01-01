# Linear relay power and energy over a word

**RS-44 leads at equal range but trails both shorter paths at equal
elevation with the archived altitudes.** The relay gain assumptions,
two slant ranges and choice of waveform all matter. A higher maximum
output by itself did nothing in these unclipped examples.

## Equal range and drive

The [native probe](linear.cpp) uses typical receiver noise, full duty,
an available relay with no competing users and 30° elevation at both
ground stations. Hold each leg at 1,700 km and supply exactly 30 W before
antenna losses. This hypothetical geometry implies 998.56 km altitude
on a 6,371 km sphere. It is a control, not a possible orbit for every
spacecraft. Both ground stations use the [Auto vertical model](../../../include/datapump/satellite/station_loss.hpp).
C/N₀ values are in dB-Hz.

| Relay | Assumed gain (dB) | Uplink | Carrier EIRP (mW) | Downlink | Combined | Combined with flat 0 dBi stations |
|---|---:|---:|---:|---:|---:|---:|
| RS-44 | 122.99 | 66.56 | 103.99 | 32.19 | 32.18 | 40.68 |
| JO-97 | 115.99 | 58.27 | 2.33 | 23.87 | 23.87 | 32.36 |
| AO-73 | 113.77 | 58.27 | 1.40 | 21.65 | 21.65 | 30.14 |

The [catalog](../../../include/datapump/satellite/transponder.hpp) uses
[5 W transmitter power for RS-44](https://amsat-uk.org/2020/04/30/dosaaf-85-rs-44-amateur-radio-transponder-activated/),
[up to 0.5 W in the JO-97 filing](https://iaru.amsat-uk.org/finished_detail.php?serialnum=554)
and [300 mW PEP for AO-73's eclipse transponder](https://www.amsat.org/two-way-satellites/ao-73-funcube-1/).
The AO-73 telemetry rating is separate. These are shared output references
with 0 dBi spacecraft antennas assumed. None specifies the EIRP of one
user, the available sustained power, or the measured conversion gain.
The [reference slopes](../../satellite/Astra-6.3/transponder-budget.md)
are provisional and use different working points. The [relay study](../../satellite/Astra-6.3/relay-envelope.md)
explains gain control, passband noise and shared limiting.

In the [native model](../../../include/datapump/satellite/noise.hpp)
the carrier grows with spacecraft input until aggregate demand exhausts
the available output. Doubling only the rated watts changed combined
C/N₀ by **0.000 dB** for every static control. Increasing only conversion
gain by 3 dB improved it by **2.99–3.00 dB**. All nominal controls
had zero modeled compression. Heavy occupancy, AGC, beam orientation
or a different small-signal slope could change that conclusion.

## Same elevation at different altitudes

Use the archived SGP4 altitude at the middle of each DATA word (the
second JO-97 word), project each leg to 30° on the same sphere and apply
today's nominal Auto IC-7100 drive. These positions illustrate the range
effect. The two sites did not actually have those simultaneous elevations.

| Relay | Altitude km | Slant per leg km | Command W | Carrier EIRP mW | Combined dB-Hz |
|---|---:|---:|---:|---:|---:|
| RS-44 | 1,393.0 | 2,276.8 | 30.0 | 57.97 | 27.11 |
| JO-97 | 451.2 | 826.9 | 20.3 | 6.68 | 34.69 |
| AO-73 | 539.6 | 975.5 | 20.3 | 2.88 | 29.60 |

RS-44's range increases from 1,700 to 2,277 km on **both** legs.
Before clipping, the carrier sees two inverse-square factors, so this
costs roughly 40 log₁₀(2,277 / 1,700) = 5.08 dB. JO-97 gains about
12.52 dB in range while dropping 1.70 dB in drive. This explains the
reversal without requiring a change to the assumed payload ratings.

## Actual DATA timing and modeled mean powers

Use [RS-44's archived drive and sites](../RS-44/20270101-link-budget/AUTO.md)
and the [JO-97 and AO-73 controls](holdouts.md). The table averages
each power and the two-leg C/N₀ in linear units over the **whole word**
using equal midpoint bins no longer than 0.25 s. Convert to dB only
after averaging. Each margin subtracts the corresponding public calendar
requirement from that mean. No launch slack, received noise weights,
calibrated power measurement or new decoding is included.

| Relay and receiver | Mean command W | Spacecraft input dBm | Carrier EIRP mW | Ground input dBm | Mean dB-Hz | Margin dB |
|---|---:|---:|---:|---:|---:|---:|
| RS-44 Loveland | 40.38 | −105.66 | 54.04 | −144.34 | 24.77 | 11.12 |
| RS-44 Highland | 40.38 | −105.66 | 54.04 | −146.40 | 22.70 | 9.05 |
| JO-97 Alamogordo first | 35.00 | −108.61 | 5.47 | −144.09 | 23.68 | 1.05 |
| JO-97 Alamogordo second | 35.00 | −104.92 | 12.80 | −136.05 | 31.72 | 9.09 |
| AO-73 Fort Worth | 22.77 | −108.53 | 3.34 | −137.43 | 30.34 | 12.88 |

The first JO-97 opening was below 5° at the receiver. Its short replay
confirmed one word without closure. RS-44's [noise-weighted study](../RS-44/20270101-link-budget/AUTO.md)
gave 24.85 predicted and 23.84 observed at Loveland but 22.70 predicted
and 8.22 observed at Highland. The different weighting explains why its
Loveland estimate differs slightly. A modeled average cannot guarantee
acquisition through fades. Neither the site gains, receiver noise,
obstructions, local interference nor weather were independently calibrated
for these paths. This comparison cannot assign the discrepancy to weather
or to either leg alone.

## Usable energy across one recorded word

The [native scheduler's word estimator](../../../src/gui/matrix/satellite_energy.hpp)
integrates physical power at each tone placement. For a planned
interruption it conservatively keeps the weakest set of surviving
placements. It normalizes by the survivor count because the calendar
already charges for the number lost. It also limits the credit given
to unusually bright placements so one brighter tone cannot make a
previously sufficient word fail. The original mean-power results above
remain the comparison.

| Relay and receiver | Mean margin dB | Usable C/N₀ dB-Hz | Usable margin dB | Minimum elevation across both legs |
|---|---:|---:|---:|---:|
| RS-44 Loveland | 11.12 | 24.46 | 10.81 | 14.66° |
| RS-44 Highland | 9.05 | 21.45 | 7.80 | 2.85° |
| JO-97 Alamogordo first | 1.05 | 21.97 | −0.66 | 3.08° |
| JO-97 Alamogordo second | 9.09 | 31.60 | 8.97 | 10.80° |
| AO-73 Fort Worth | 12.88 | 29.26 | 11.80 | 15.13° |

The [Loveland GUI replay](../RS-44/20270101-0125/pass/RECORDING.md)
recovered DATA after retuning. The Highland projection has no confirmed
word and greatly overstates the observed signal. Both Highland and
the first JO-97 window fail the independent 5° check. The latter is an
important counterexample. The [short, frequency-corrected replay](holdouts.md)
recovered the word despite its modeled −0.66 dB usable margin.
The second JO-97 replay completed with five quiet intervals. AO-73
completed at pass end.

An earlier calculation used all placements and applied the concentration
penalty directly. The resulting margins in table order were 10.87, 7.93,
−8.85, 8.97 and 11.83 dB. It could penalize an increase in received power.
Capping the credited peaks makes the largest difference for the first
JO-97 word, whose modeled signal rose rapidly during DATA. The revised
estimate leaves the independent 5° visibility check unchanged.

This is a retrospective projection on the transmitted calendars, not
an on-air success probability or a fresh receiver test. Each run adds
uniform samples of combined C/N₀ through both DATA endpoints, spaced
at most 0.125 s apart, to `PassEnergy`. It calls `level(plan, 1, 0.)`
for one word with no launch slack. Doubling the sample density changed
all five usable margins by less than 0.001 dB. This checks numerical
sampling only. The method uses the newer energy estimator and its
matching link-plan library, beyond the original reference revision.

## Did the original RS-44 booking need positive SNR?

**No.** Hold the original opening at 01:31:46.048 UTC, with 491.52 s
of DATA and 15 s for startup. Keep Auto power, installed verticals and
the archived geometry. Compare the [earlier point minimum](../RS-44/20270101-link-budget/AUTO.md#check-the-original-reservation)
on the same 103 orbital samples with usable energy at the least favorable
of eight UTC openings, 2.048 s apart. These are fixed receiver checks,
independent of the new broadcast search.

| Receiver | Old minimum dB-Hz | Usable dB-Hz | Usable margin dB | Spare after 13 dB reserve |
|---|---:|---:|---:|---:|
| Cedar Park return | 15.89 | 24.89 | 11.24 | −1.76 dB |
| Loveland | 21.65 | 24.46 | 10.81 | −2.19 dB |
| Highland | Below 5° | Ineligible | — | — |

With locally flat noise, subtract 10 log₁₀(2,500) = 33.98 dB from
C/N₀ for the [equivalent SNR in 2.5 kHz](README.md#independent-ao-73-power-sweep).
The calendar's 13.65 dB-Hz requirement corresponds to **−20.33 dB SNR**.
Even including 13 dB of reserve the target is **−7.33 dB SNR**. The
Loveland forecast corresponds to −9.52 dB SNR. The measured 23.84 dB-Hz
proxy over actual DATA corresponds to −10.14 dB, about 10.19 dB above
the waveform requirement. The measurement uses different noise weighting
and one actual start. It cannot identify the decoder's true failure point.
With 8 dB reserve, both eligible point forecasts clear this fixed-waveform
power check. A new search can choose a different footprint and time.

## Interruption energy on the same public waveform

The native [link planner](../../../src/matrix/link_plan.cpp) retains an
uninterrupted margin for the selected profile. Its difference from the
priced margin isolates the energy allowance for missed visits without
choosing another rate or changing the orbit. The values below apply to
the archived calendar shapes at revision `c2eec21b`.

| Relay | Word s | Looks × copies | Gap s | Clear requirement dB-Hz | Priced requirement dB-Hz | Penalty dB |
|---|---:|---:|---:|---:|---:|---:|
| RS-44 | 491.52 | 160 × 6 | 10 | 13.445 | 13.651 | 0.206 |
| JO-97 | 61.44 | 20 × 6 | 0 | 22.632 | 22.632 | 0 |
| AO-73 | 286.72 | 80 × 7 | 1 | 17.328 | 17.460 | 0.131 |

The table above isolates the calendar charge for uniform power.
**RS-44's 10 s interruption costs more on the varying paths.** A
same-trace control sets only the modeled outage fraction to zero in
the copied profile's energy calculation and uses the corresponding
uninterrupted requirement. The difference in usable margins includes
both the calendar charge and the change in the quality of the survivors.

| Path | Clear margin dB | With gap dB | Calendar charge dB | Extra from survivor selection dB | Total debit dB |
|---|---:|---:|---:|---:|---:|
| RS-44 Loveland | 11.094 | 10.806 | 0.206 | 0.082 | 0.288 |
| RS-44 Highland | 8.230 | 7.800 | 0.206 | 0.224 | 0.430 |
| AO-73 Fort Worth | 12.025 | 11.796 | 0.131 | 0.098 | 0.229 |

The RS-44 quote allows six of 192 placements to be lost. The remaining
186 can be weaker on average if the lost ones were bright. Those six
need not form a contiguous interval, so this is a conservative bound
on gap timing. Both JO-97 controls returned exactly zero debit without
an interruption allowance. These differences are already included in
the usable margins. No evidence establishes that a particular outage
occurred. The model does not cover a lost frequency lock, an arbitrary
gap or a disabled relay.

Use the [shared build procedure](README.md#reproduction) to compile
`linear.cpp` against the native libraries and run it without arguments
from the repository root. All orbital files are archived inputs.

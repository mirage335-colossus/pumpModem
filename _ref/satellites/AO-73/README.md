# AO-73 field recordings and link planning

**Fort Worth's comparatively weak downlink reception is the leading
explanation for the repeated SNR gap with Alamogordo.** It also likely
accounts for a substantial part of the January shortfall against the
assumed Fort Worth station. The changed transmitting antenna position,
low common transponder output or another shared uplink loss could affect
both sites. None alone explains the same Matrix tones measuring about
12 dB better at the other receiver on two passes.

| Simultaneous reception, UTC | Fort Worth | Alamogordo | Alamogordo advantage |
|---|---:|---:|---:|
| 28 Dec 2026 at 22:22:15.552, 96 DATA tones in 100 Hz | +3.62 dB | +15.14 dB | 11.52 dB |
| 2 Jan 2027 at 10:51:28.128, 166 shared visits in 48 Hz | +1.84 dB | +13.87 dB | 12.03 dB |

These are ratios to each site's own received background. Compare sites
within a row. The [matched measurements](receiver-comparison/README.md)
include timing, bandwidth, Morse and geometry checks. The
[frequency and elevation analysis](downlink-analysis/README.md) found a
large gap in all four parts of the tone grid on both passes. Even well
away from a previously observed fixed-frequency line and below 50° at
Fort Worth, the January difference was 11.55 dB.

## How to use the evidence

* Keep the receiver, coverage and measurement bandwidth attached to each
  result. The [January full-word estimate](20270102-1043/margins/README.md)
  was about 8.5 dB below the assumed Fort Worth model. The two-site gap
  and this discrepancy overlap. Adding them would count the same evidence
  twice. Neither establishes a universal AO-73, spacecraft or uplink penalty.
* A receive path includes directional spacecraft gain, polarization,
  propagation, local obstructions and noise, antenna pattern, receiver
  response and tracking. The evidence cannot divide the difference between
  an unusually favorable Alamogordo installation and a weak Fort Worth path.
  It gives no basis for diagnosing a broken receiver.
* The [antenna and uncalibrated meter observations](20270102-1043/margins/station/README.md),
  [brief shared fade](20270102-1043/margins/sites/README.md) and
  [sparse shared-PA observations](20270102-1043/margins/spacecraft/README.md)
  still matter for the absolute link. The operator recalled the 2 m
  vertical possibly standing between the rising spacecraft and the 70 cm
  whip. A common loss can coexist with the persistent site difference.
* Fort Worth recovered the full January message with little repeatable
  additional noise tolerance. Alamogordo lacked measurements on 58 of 224
  visits. Its strong partial record cannot establish a complete decode,
  an extra 12 dB of decoder margin or a full-pass energy average.

## Recordings, controls and counterexamples

| UTC | Original records | What they establish |
|---|---|---|
| 28 Dec, morning | [Field report](../../satellite/Astra-6.3/measurements/ao73-matrix-20261228/README.md) · [audio and packet maps](../../satellite/Astra-6.3/measurements/ao73-matrix-20261228/captures/) | Highland completed the 10:10:09 word. Both Fort Worth and Alamogordo missed. |
| 28 Dec, evening | [Power sweep](../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/README.md) · [recordings](../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/captures/) | Alamogordo completed the 35, 17.5 and 8.75 W openings. Only the first had the required independent alignment at both sites for the paired DATA comparison. |
| 29 Dec, morning | [Field report](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/README.md) · [stream inventory](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/captures/inventory.tsv) · [replay and timing evidence](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/evidence/README.md) | Highland wide USB completed two words with clock correction. Fort Worth and Highland narrow USB missed both. Geometry and processing differed. |
| 31 Dec, morning | [Field report](20261231-1107/README.md) · [originals and listening copies](20261231-1107/remote/README.md) | Fort Worth recovered the payload. North Texas admitted no DATA and its RF presence remains unresolved. |
| 2 Jan, morning | [Nine-site field report](20270102-1043/README.md) · [web recordings](20270102-1043/web/) · [GUI outcomes](20270102-1043/desktop/README.md) · [downlink time series](20270102-1043/strength/fine/downlink.svg) | Fort Worth exceeded Loveland on whole-word SNR and recovered the payload with the ordinary five-calendar GUI. It was not uniformly the weakest site. |

The [earlier multi-satellite margin study](../20270102-reception-margins/ao73.md)
separates power measurements from added-noise trials. Retain the original
streams, packet and tuning histories, orbit inputs and replay evidence with
these comparisons. They allow future receivers to be checked on the same
signal, including incomplete captures and misses. The findings here leave
the scheduler and radio settings unchanged.

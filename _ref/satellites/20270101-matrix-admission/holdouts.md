# Two field checks on the Matrix admission margin

**A 13 dB reserve at every instant excludes both the AO-73 word recovered
in Fort Worth and the second JO-97 word completed in Alamogordo.** The
first JO-97 word also started below the receiver elevation floor. These
are fixed-window calculations for known reception outcomes, independent
of the [RS-44 comparison](../RS-44/20270101-link-budget/README.md).
They cannot estimate a success rate for all passes.

This study preserves the original minimum-sample and raw mean comparisons.
For the current gap and concentration model see [usable energy over DATA](linear.md#usable-energy-across-one-recorded-word).
Flat 0 dBi below describes the historical control. Numeric 0 dBi in the
current GUI selects the same installed vertical as Auto.

## Archived DATA

Margins below are predicted two-leg C/N₀ minus the native waveform
requirement, **before** subtracting the 13 dB reserve. The mean integrates
linear C/N₀ over DATA and converts back to dB. It describes available
energy. It does not model acquisition, changing frequency, or how the
receiver weights individual observations.

| Relay and UTC start in 2026 | Receiver | Minimum / mean / maximum margin (dB) | Samples ≥13 dB | Recorded outcome |
|---|---|---:|---:|---|
| AO-73 Dec 31 11:12:07.168 | Fort Worth | 5.84 / 12.88 / 14.33 | 649/1148 | [Word 1004, pass-end closure](../AO-73/20261231-1107/pass/replay/fw-full-pass.log) |
| Same transmission | North Texas | 5.18 / 12.74 / 14.27 | 615/1148 | [No DATA](../AO-73/20261231-1107/pass/replay/ntx-full-pass.log) at the initial frequency correction |
| JO-97 Dec 28 03:45:56.736 | KD5OH | −2.54 / 1.05 / 3.76 | 0/247 | [Word 1004, short replay](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/analysis/early-timed.native) |
| JO-97 Dec 28 03:48:01.664 | KD5OH | 8.13 / 9.09 / 9.58 | 0/247 | [Word 1004 and five quiet slots](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/analysis/jo-full.native) |

The [AO-73 experiment](../AO-73/20261231-1107/README.md) used the ordinary
GUI to transmit. The DATA time is public ordinal 878279066 × 2.048 s,
consistent with an estimated audio onset at 11:12:07.155. Fort Worth's
replay tracked a frequency correction that the North Texas replay did
not acquire. The latter is an unresolved reception attempt, even though
its modeled mean was within 0.15 dB of Fort Worth's. The Fort Worth
score of 10.535 against 8.908 is a decoder statistic, not a measured dB
margin. The operator changed playback drive during DATA.

The [JO-97 experiment](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/README.md)
used a temporary driver with the native waveform at full nominal 35 W.
The [first](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/station/jo-early.log)
and [second](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/station/jo.log)
windows exclude the subsequent Morse ID. The narrow unadjusted search
missed both. The successful offline processing included frequency
corrections near −1.7 kHz. The stations did not demonstrate live delivery.
Neither experiment measured radiated power or receiver gain.

## What changes the admission decision?

The [AO-73 GUI](../AO-73/20261231-1107/pass/tx-running.png) showed
11:12:03 UTC, 286.7 s, 19.95 W opening power and **13.6 dB minimum**.
Use the corresponding UTC grid opening 11:12:03.072 and the [controlled
Auto PTT allowance](../../../src/gui/matrix/satellite_panel.cpp) of 15 s.
The full 301.72 s check includes the two-opening launch delay observed
above. It does not assume any transmission during the spare time.

| AO-73 booking, fixed start | Minimum margin (dB) | Nominal W |
|---|---:|---:|
| Cedar Park local return, declared 0 dBi both ends | 13.61 | 19.95–24.85 |
| Same local path, installed Auto both ends | 6.68 | 19.95–24.85 |
| Fort Worth, installed Auto both ends | 4.59 | 19.95–24.85 |
| Same Fort Worth path, newer Auto power rounding | 4.67 | 20.30–25.20 |

The local control reproduces the displayed value to its shown precision.
Changing only the receive location to Fort Worth is a separate test.
With the historical power, the last instant of the allowed booking is
weaker than the end of the actual DATA. The extra 0.35 W nominal step in
commit `03d9b189` changes the forecast by less than 0.08 dB here.

For JO-97 the [Alamogordo track](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/orbits/nm43803.tsv.pred)
starts the first word at 3.08° and reaches 5° roughly 32 s later.
No reserve setting passes a 5° whole-window check there. The second starts
at 10.80°. Adding a hypothetical 15 s launch allowance preserves both
minimum margins. Removing only the Auto station allowances on both legs
raises the second word's minimum from 8.13 to 15.83 dB. That is a scenario
comparison, not an antenna calibration.

## Calculation and limits

Run [holdouts.cpp](holdouts.cpp) from the repository root using the
[shared build instructions](README.md). The reference uses the native
planner at `c2eec21b`, the [Dec 31 OMM](../AO-73/20261231-1107/pass/station-gui/2026-12-31-11_07-OMM.kvn)
and the [Dec 28 OMM](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/orbits/2026-12-28-03_35-OMM.kvn).
Use the [archived point sites](../AO-73/20261231-1107/pass/geometry.cpp).
The JO-97 Cedar Park and KD5OH elevations match the archived predictions
to 0.001° at Unix seconds 1798429557, 1798429682 and 1798429743.

* Match the public calendar in both `pass_receive_plans` and
  `pass_word_plan`. AO-73 at 435.142 MHz uses 80 looks × 7 copies,
  depth 3, 286.72 s and a 1 s interruption. JO-97 at 435.104 MHz uses
  20 looks × 6 copies, depth 7, 61.44 s and no planned interruption.
  The two waveform requirements (`cn0_db_hz − margin_db`) are 17.4597
  and 22.6324 dB-Hz. The 55 dB-Hz calendar reference is not received power.
* Call `satellite_budget` with typical noise, full duty, nominal operating
  relay, no indoor loss, and zero station gains. Unless explicitly flat,
  model both antennas with the [installed Auto allowance](../../../include/datapump/satellite/station_loss.hpp).
  The archived AO-73 power curve uses the original downward whole-percent
  rounding at each elevation. The newer Auto control rounds upward.
* Sample the [booking](../../../src/gui/matrix/satellite_transfer.cpp)
  including both endpoints with at least 16 intervals, each ≤5 s.
  Sample actual DATA with intervals ≤0.25 s and trapezoidal integration.
  Counts describe a time grid, not independent trials. Hold each
  destination fixed with zero radius. No broadcast optimization, alternative
  calendar search, courtesy conflict check or location uncertainty is
  inferred from these point tests.

At Fort Worth the predicted minimum uplink and downlink C/N₀ during DATA
were 58.94 and 23.30 dB-Hz. For the second JO-97 word they were 65.39 and
30.76 dB-Hz. Both forecasts are downlink-noise limited. Uplink power and
loss still change the carrier retransmitted by a linear relay. These
recordings alone cannot assign a discrepancy to the uplink, relay gain,
or downlink, or establish a universal replacement reserve.

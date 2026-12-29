# Finding TO-108

TO-108 (CAS-6, NORAD 44881) has a published inverting linear transponder.
The December tests below have yet to establish a usable frequency correction
or confirm a returned Matrix word. Dates are UTC.

## Measurements

| Pass | Evidence and result |
|---|---|
| [27 December 2026](../../satellite/Astra-6.3/measurements/to108-matrix-20261227/README.md) | The 435.275 MHz attempt and two receivers provide an earlier comparison at the nominal 145.930 MHz output. |
| [28 December 2026](../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/README.md) | Further trials and off-time observations help identify persistent interference. |
| [29 December 2026, 04:10](../../satellite/Astra-6.3/measurements/to108-matrix-20261229/README.md) | A 435.280 MHz Matrix word, seven survey frequencies and two stepped markers were observed from three sites. The +10.09 kHz lead did not survive the tuning and off-time checks. |
| [29 December 2026, 17:36](../../satellite/Astra-6.3/measurements/to108-day-20261229/README.md) | In daylight, twelve channels at three sites recorded the word and 44 probes across 435.205–435.355 MHz. Fixed ground lines persisted in silence and the word rankings changed with the timing estimate. |

Start with the [daylight replay guide](../../satellite/Astra-6.3/calculations/to108-day-20261229/README.md)
for the widest audio coverage and repeated 11-frequency survey.
See the [earlier 29 December replay guide](../../satellite/Astra-6.3/measurements/to108-matrix-20261229/replay.md)
for the raw audio, display spectra, packet timing, actual tuning and waveform
references. The [survey execution record](../../satellite/Astra-6.3/measurements/to108-matrix-20261229/station/grid-execution.tsv)
separates transmitted probes, skipped work and frequency-matched silence.
The [Matrix satellite guide](../../../docs/matrix-satellite.md) describes
the supported calendars and link reserve.

## Research behind the test

- [Terra study](Terra-6.1/README.md) reviews operator reports, earlier
  captures, the two-hop link budget and tests that distinguish a shifted
  input filter from a changed translation.
- [Opus study](Opus-5.6/README.md) examines beacon images, timing and
  propagation, waveform choices and survey design. Beacon activity alone
  does not demonstrate relay operation.

For another analysis, first try to recover the real AO-73 control and
test the same search on quiet intervals and persistent ground lines.
A repeatable time and frequency pattern at independent sites would be
more informative than the largest peak after searching many offsets.
A separately timestamped station RF recording would help distinguish
uplink errors from remote receiver timing errors in a future pass.

# Cedar Park AO-73 station record · 2 January 2027 UTC

The operator had already started the ordinary GUI and armed **ab3pi**.
[Armed](armed.png) and [after import](updated.png) show the same
04:51:26–04:56:12 CST preview. The [final receipt](receipt/proof-1.png)
puts the opening at 10:51:26.080 UTC, actual committed DATA at
**10:51:28.128 UTC**, one 2.048 s slot later, and the public address at
**878362836**. It reports playback complete with delivery unconfirmed.
See the [separate desktop evidence](../desktop/README.md) for the receive test.

The 3 dB user reserve, 6.7 dB forecast minimum word margin and 3.7 dB
weakest sample are planning quantities. The later path estimates for the
moving satellite at 10:57 do not apply to the whole transmitted word.
The forecast and a receiver's measured tolerance to added noise answer
different questions. The station was represented by Cedar Park with 5 mi
uncertainty and no particular RX target.

## What the GUI and radio reported

* [During playback](105201.png) the window shows CI-V PTT verified and
  one 10-bit word, Matrix U/v, PUBLIC Amateur, FEC 0, 62.5 Hz spacing,
  1.28 s per tone, 286.72 s. Seven copies of 32 visits give 224 visits.
  The nominal frequencies were 435.142 MHz up and 145.958 MHz down.
* [Settings](receipt/detail-1.png) show elevation PEP Auto, a 58% USB
  target, a nominal 20.3 W setting and a 100% courtesy factor. The
  [record retained after playback](receipt/detail-5.png) has USB MOD
  44/255 and both mixer channels at 120/128 (−8 dB) during keying.
  The RF POWER reading was unavailable.
* The [meter summary](receipt/detail-12.png) has 162 readings each.
  PO peaked at 194/255, ALC at 53/255, SWR peaked at 113/255 and Vd
  reached a low of 143/255. These numbers are uncalibrated. No delivered
  watts, antenna gain, voltage, SWR ratio or per-visit RF envelope was
  measured. The [operator guidance](https://funcube.org.uk/space-segment/pa-board/)
  of 5 W into 7 dBi corresponds to about 25 W EIRP. Net gain of about
  +0.9 dB would reach this value at 20.3 W. The actual EIRP is unknown.
  This was brought to the operator's attention before transmission.
* [One visible shift readout](dials.tsv) is 435134521 Hz at 10:52:01.
  Compare the predicted uplink carrier plus the 1531 Hz stepped LSB
  dial placement in [satellite_transfer.cpp](../../../../../src/gui/matrix/satellite_transfer.cpp).
  The difference is about +2 Hz. Screen refresh and command timing are
  imperfect. The map occupied the window for most of DATA and the
  window was briefly minimized. There is no complete CI-V trace.
  The 1775 Hz receive reference is distinct from this dial placement.

## Independent playback timing

[Thread identity](owner.txt) links the S16_LE stereo [ALSA endpoint](playback-params.txt)
to the running GUI, the serial device and the executable hash.
The [counter trace](alsa.tsv) and [audit](check.txt) show one start,
674 strictly advancing observations, 13,762,560 submitted frames at 48 kHz
when draining, then close. The trigger maps to UTC Unix
1798887088.128373 on this host. The nearest slot plus 286.72 s ends
at 10:56:14.848 UTC. [Clock observations](../clock/README.md) bound
the interpretation of subsecond figures. The prepared mixer level
returned to −23 dB afterward. The station's simplex playback endpoint
cannot demonstrate reception.

From this directory, run `python3 check.py` and `python3 dials.py` to
recompute the tables. The observer captured only Data Pump and public
OS audio status. The [postflight timestamps](receipt/times.txt) cover
scrolling the receipt pane then returning it to its original position.
No other radio controller was launched. The operator armed the application.

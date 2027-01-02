# Texas receivers during the 2027-01-02 AO-73 pass

Both web receivers supplied audio across the GUI playback interval of
**10:51:28.128–10:56:14.848 UTC**. These are recordings of the receivers'
audio output. The packet evidence alone cannot establish satellite relay,
payload recovery, transmitted power, RF level or decoding margin.

| Site and original stream | Estimated sample range, UTC | Sample frames | Longest arrival gap during playback | P99−P01 of packet origins |
|---|---|---:|---:|---:|
| Fort Worth PCM [part 1](AO73FW-1.s16.00) / [part 2](AO73FW-1.s16.01) | 10:44:52.587–11:04:00.085 | 55,079,900 | 193 ms | 103.0 ms |
| [Dallas ADPCM](AO73Dallas-1.adpcm) | 10:47:53.304–11:03:59.989 | 46,400,900 | 247 ms | 123.5 ms |

[Predicted site crossings](../../orbit/README.md) put Fort Worth's
recording start about 145 seconds before local rise. Dallas missed the
first 34 seconds after its predicted rise and began about 215 seconds
before playback. Both streams extend past their guarded replay ends
of 10:59:20.189 and 10:59:21.488 UTC, respectively. No synthetic silence
is needed to cover those ends.

## Acquisition

The 145.947 MHz USB dial was fixed for both web receivers. The requested
audio band was 90–23,000 Hz with a −150 dB squelch setting and 48,000
samples/s mono. At nominal 145.958 MHz, the center is 11 kHz above this
dial before orbital Doppler and transponder offset. The request defines no
guarantee about realized receiver filtering, gain or frequency calibration.
Use the receiver's own geometry for Doppler correction.

* [Fort Worth](https://sdr2.hamencounters.com/) used an existing 146.5 MHz
  center with 2.048 MS/s. [Status](FW-status.json) gives 32.821796° N,
  97.319701° W and 13 m ASL. [Capture log](FW.monitor) and
  [receiver geometry](../../orbit/stations/FW39444.orbit.tsv).
* [Dallas](https://radio.considerablespec.com/) used the second RTL-SDR
  at a 145 MHz center with 2.048 MS/s, selected while the recorder was the
  only client. [Status](Dallas-status.json) gives 32.67° N, 96.95° W and
  200 m ASL. [Capture log](Dallas.monitor) and
  [receiver geometry](../../orbit/stations/DAL39444.orbit.tsv).
* [Nortex RX](https://openweb.kwolf.us/) in Muenster had another user and
  a 131 MHz center. The recorder [declined to switch](Ntx.monitor) the
  shared tuner. [Checks](Ntx-idle.monitor) found no idle opportunity before
  the cutoff. There is no recording from this site.

Both streams required OpenWebRX's explicit audio-recording flag. Public
status snapshots omit the administrator contact. The monitor timestamps
are Unix milliseconds except for the idle checks, which use Unix seconds.
The acquisition environment was Node 20.19.2 with ws 8.18.1. For provenance
only, the command arguments were `node capture.cjs FW AO73FW`,
`node capture.cjs Ntx AO73NTX`, `bash check-idle.sh` and
`node dallas.cjs Dallas AO73Dallas`. The [Dallas patch](dallas.patch)
adds just the endpoint to the [original collector](capture.cjs).
At the 11:04 UTC deadline, each collector logged `capture-end` before
terminating its socket (close code 1006). Neither reconnected during the
recording. The Dallas collector requested restoration of the original
profile while it was the sole client. The log cannot confirm the resulting
server state. Reproduction needs no network.

## Restore and verify

Run from the repository root in Bash. The scratch folder holds the original
streams and their matching packet maps. The first manifest covers the archive
files, including the split PCM parts. The second covers the reassembled
streams and packet maps.

```bash
set -e
A="$PWD/_ref/satellites/AO-73/20270102-1043/web/texas"
D=$(mktemp -d)
(cd "$A" && sha256sum -c SHA256SUMS)
cat "$A"/AO73FW-1.s16.0[01] > "$D"/AO73FW-1.s16
cp "$A"/AO73FW-1.tsv "$A"/AO73Dallas-1.{adpcm,tsv} "$D"/
(cd "$D" && sha256sum -c "$A"/recordings.sha256)
python3 "$A"/packet_clock.py | diff -u "$A"/packet-clock.tsv -
python3 "$A"/packet_clock.py --windows | diff -u "$A"/arrival-windows.tsv -
patch -s -o "$D"/dallas.cjs "$A"/capture.cjs < "$A"/dallas.patch
echo "79362004fa0aae8c0d60a1a0d085f1b41c17f48cffaac16f2e01065695e207b2  $D/dallas.cjs" | sha256sum -c -
```

Fort Worth PCM is headerless signed 16-bit little-endian. Dallas uses
OpenWebRX ADPCM with an eight-byte header and 1,001 payload bytes per
full frame. Use the [native ADPCM reader](../../../../../../tests/matrix_field_capture.hpp)
for replay. Each file contains the concatenated original audio payloads
after stripping the WebSocket channel byte. There is no padding, gain
adjustment, time correction or resampling in the archive.

## Interpreting the packet clock

[Each Fort Worth row](AO73FW-1.tsv) and [each Dallas row](AO73Dallas-1.tsv)
has three tab-separated fields without a header. They give host arrival
time in Unix milliseconds, cumulative raw bytes and requested dial in Hz.
The [clock audit](packet_clock.py) checks nondecreasing host times, strictly
increasing byte counts, fixed dial, exact final sizes and Dallas ADPCM
frame headers. The [results](packet-clock.tsv) use the GUI playback bracket
above for the `tx_` fields.

A packet's origin estimate is arrival time minus the cumulative number of
sample frames divided by 48,000. For Dallas the count at byte cursor
`b` is `2 × (1001 × floor(b / 1009) + max(0, b % 1009 − 8))`. The
first-sample estimate uses the sorted origin at zero-based index
`floor(count / 100)` minus an assumed transport lag. Fort Worth uses 100 ms
as in the [earlier AO-73 pass](../../../20261231-1107/README.md#which-receivers-heard-it).
Dallas borrows the 170 ms assumption from that pass's North Texas ADPCM site.
This assumption is uncalibrated for Dallas. Whole-session estimates may
differ from those computed on a growing file.

The reported drift is the slope in ppm of the 10th percentile of origins
against median cumulative audio time in 30-second windows with at least
300 packets. The whole-session windows follow sample time. Playback-only
windows use host arrival time from the opening playback instant. Negative
values mean arrival time advanced more slowly than nominal audio time.
Network delay, clock slew and receiver behavior can all affect this
diagnostic. Arrival gaps do not measure lost audio. Absolute RF timing,
capture at the antenna and sample-clock errors cannot be inferred from
packet maps alone.

The separate [15-second windows](arrival-windows.tsv) align both receivers
by host UTC and retain the 10th-percentile packet origins. From the window
starting at 10:51:15 to the one at 10:52:45, these moved later by 26.5 ms
at Fort Worth and 29.2 ms at Dallas. The common movement cautions against
applying either short-term slope as a receiver sample-rate correction.

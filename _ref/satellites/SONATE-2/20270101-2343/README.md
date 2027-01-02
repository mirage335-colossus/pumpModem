# SONATE-2 · Live Wide IF reception at Round Rock

**The normal Data Pump GUI sent a Rapid page and verified its own echoes
during one pass.** At the Round Rock Public Library parking deck on
1 January 2027 the IC-7100 supplied the receive audio. The GUI displayed
the public, unsigned five-byte message `ab3pi`. A later native replay of
the station audio and time map alone recovered the same message.

[GUI result](station/station-result.png) · [Status before closure](station/preclose/status.txt) ·
[Field notes](PASS.md) · [96-slot table](field-timeline.tsv) · [Column definitions](timeline.md) ·
[Web receivers](web/README.md) · [Integrity manifest](SHA256SUMS)

This is the **DP0SNX scheduled Rapid** pass. The [ISS ARISS UHF
attempt](../../ISS/20270102-1102/README.md) the next day used different
packet timing and a different echo receiver. Its unverified relay and
Manual IF offset results do not characterize the SONATE-2 detector.

## What happened

| UTC on 1 January | Evidence |
| --- | --- |
| 23:05–23:13 | Orbit refresh, station start and [armed screen](station/handoff.png). Self used 30.510399° N, 97.677470° W, radius 5 miles. The predicted peak was 45.38° at 23:46:49.9. |
| 23:22–23:28 | The operator restarted the car and radio. The [GUI stayed armed](station/post-restart.png). The application worker, serial device, capture device and advancing PCM pointer were [checked again](station/post-reset-continuity.txt). |
| 23:37–23:55 | Independent web capture period. Four streams covered the whole scheduled window by arrival time. Alamogordo had gaps. North Texas supplied no audio. |
| 23:43:34 | Message timestamp. The GUI retained this time in [Received messages](station/preclose/gui.png). |
| 23:43:38–23:50:02 | Scheduled Rapid window, 17:43:38–17:50:02 CST. All 64 active fields logged playback and Doppler-tracked IF reception. The 32 other slots were deliberately quiet. |
| 23:46:22 | Quiet slot. A separate AX.25 packet from W0JW-6 via DP0SNX* fits the [operator's report of an extra reply](PASS.md#unexpected-reply-in-a-quiet-slot). |
| 23:46:44.621 | [Journal](station/pass-1798847014828474-0/events.log) sequence 6015 verified the page on the 23:46:42 key, about 187 seconds into the window. |
| 23:50:04 | Sequence 14072 closed Rapid with 114 strong positions, no strong hits on 128 controls and a rejected count of six. The GUI reported 150 distinct transmitted coordinates. |
| After the send | A [second recording](station/pass-1798847404545608-1/) holds 164,928 IF samples from a separate passive session. A subsequent CI-V timeout left radio restoration unconfirmed. See [pre-close evidence](station/preclose/README.md). |

The [station screen](station/live-start.png) and [result](station/station-result.png)
record channel 0, AMATEUR zeros, AB3PI, SONATE-2 DP0SNX, 145.825 MHz, Auto
tracking, rate, power, gain, profile and pass use, 145 dB downlink loss,
6 dB margin, 0 dB indoor loss, 50% usable replies and 100% TX volume.
**Record pass** and **Decode echoes** were on. The journal's window row
records 54 required and 89 forecast positions. Forecasts, candidate counts
and gateway reports measure different things. The 115 distinct positions
seen at any stage include provisional decisions. Use the final 114 for
comparison. A verified unsigned page checks integrity without authenticating
the sender. There is no calibrated RF power or deviation measurement.

## What the recording establishes

* **Check the USB signal separately from the panel mode.** The operator
  heard returns on the speaker with FM and FM-D indicated. FM receive and
  FM-D split transmit are consistent with IF on the USB output. Every
  main capture row says IF. The [spectral check](station/if-power-check.txt)
  found 85.0039% of measured power in 6–18 kHz, versus 0.0001% on the
  [11:05 FM-D recording](../20270101-1105/README.md). Geometry, link
  conditions and the receiving path changed. Neither the comparison nor
  the earlier approximate S5 at Cedar Park and S9 at the deck with the
  same FM settings and preamp on gives a sensitivity gain in dB.
* **Preserve the actual half-duplex intervals.** The [capture map](station/pass-1798847014828474-0/capture.tsv)
  indexes 10,820 consecutive stored blocks, 10,220,832 little-endian
  float samples at 48 kHz, or 212.934 s. Its 68 discontinuity markers
  include the first block. Of the 67 later breaks, 63 separate played
  fields and four coincide with dial changes in quiet slots at 23:46:34,
  23:46:46, 23:46:58 and 23:47:10 UTC (map sequences 5705, 6090, 6473
  and 6856). Median playback completion was key +1.1904 s.
  The first same-dial IF block began at +1.2266 to +1.2476 s, median
  +1.2386 s, using the first matching row in the three seconds after each
  played key. All 64 covered at least 1.301 s of the [diagnostic window](station/if-window-check.txt).
  These application timestamps cannot certify RF settling or uninterrupted
  USB capture. Within continuous runs preserve sample order. Repositioning
  each block by its timestamp broke the quiet-slot packet decode.
* **Separate tuning from residual frequency error.** Recorded echo dials
  spanned 145,821,493–145,828,513 Hz. The 29 `echo_center` estimates ranged
  from +96.68 to +128.91 Hz, median +111.33 Hz. Subtracting each paired
  `echo_if` dial from the absolute `echo_carrier` estimate gave +101.97 to
  +116.43 Hz, median +106.95 Hz. These are selected detections after
  downlink tracking. They neither isolate the satellite oscillator nor
  exercise the [multi-kHz injected errors](../../../../docs/validation.md#doppler-tracked-wide-if-on-the-round-rock-pass).
* **Keep external evidence independent.** Five SpaceAPRS snapshots
  ([prior](recent-report.json), [rising](rising-reports.json),
  [near peak](near-peak-reports.json), [all peak](all-peak-reports.json),
  [post-pass](postpass-reports.json)) overlap. The last includes 23 distinct
  AB3PI reports via DP0SNX* and W0JW-6. [All 2,208 information bytes
  matched](gateway.md) a native re-encoding of the locally recovered page.
  Do not add repeated snapshots.
  W0JW-6 also originated the packet found in the quiet slot. It remains
  uncertain which sound the operator heard. The missing replies do not
  establish a spacecraft duty limit, a delayed reply or a particular
  source of interference.

## Replay the local IF

In the normal GUI choose **Satellite Tunnel → Source → Simulation**,
channel **0**, **AMATEUR zeros**, **Auto** and **Replay pass…**. Open
[the main capture.tsv](station/pass-1798847014828474-0/capture.tsv) with
`capture.f32le` beside it. The journal, gateway packets, web recordings,
clips and transmitted text are unnecessary. The separate passive file
does not extend this pass.

For the [offline result](station/offline-replay.txt) the archived
[comparison tool](../20270101-1105/receiver/compare.cpp) linked against the
configured native development libraries and called the GUI's
`replay_pass` handler on an isolated pair. This later check was run with
checkout `03bf543c`. It verifies the saved input independently of the live
journal. It did not run the original process image or drive a GUI window.
Expect one unsigned delivery, epoch 1798847014, hex `6162337069`. Rapid gave
114 strong and one verification. Sensitive gave 63 and Balanced one,
neither verified. Replay reported 67 gaps.

### Ordinary desktop confirmation on 2 January

The [desktop result](station/desktop-replay.png) shows a separate check at
12:09 UTC in the normal FLTK `build/dev/datapump-gui` executable. Its
SHA-256 was `b23a13504df7f83ef7d1031a05455d735a87cac4072b210acb28a20cfad76589`.
This differs from the [original station process](station/binary.sha256).
The two input hashes matched the manifest. A fresh home on an isolated
X11 display contained only the two capture files. The application had
no access to the radio, station profile or network. With the draft empty,
Auto and channel 0 selected, **Replay pass** displayed one unsigned
`ab3pi` at **01-01 23:43:34 UTC**, the same profile counts and 67 gaps.
The screen's Balanced forecast and 3 dB margin belong to a new simulation
preview. The received page is Rapid. The earlier hardware run used 6 dB.

The [GUI regression](../../../../tests/test_tunnel_gui.cpp) checks that
the archived pair still produces a single read-only Rapid delivery with
this text and time. It also checks cancellation, draft preservation and
the prohibition on exporting replay content. It supplies no saved votes.

### Rechecking the transmit schedule

The [native planner check](../../../../tests/test_tunnel_sonate_archive_tx.cpp)
imports the [archived orbit](orbit/sonate-amsat.kvn) and asks Auto for the
same short message from the deck ten minutes before the first key.
The original **6 dB** reserve forecasts **89** positions. At the current
**3 dB** default the forecast rises to **101**. Both select Rapid,
require 54 positions and reproduce the [96 UTC keys](field-timeline.tsv),
pilots and byte positions from 23:43:38 until 23:50:02. All 64 active
and 32 quiet choices agree. The receiver counted **114 strong positions**
from the recorded signal. None of these counts measures received SNR.

The test also recovers the original sealed record from the station
journal for a separate transmit comparison. It checks the regenerated
Bell 202 audio and AX.25 framing for all 64 active keys. Predicted
uplink frequencies at audio midpoints agreed with the station log to
within 0.492 Hz. All 96 information bytes in each of the [23 gateway
reports](gateway.md) matched. The same test independently checks 13
reports from the **earlier 11:05 pass**. No radio is involved. See the
[test commands](../../../../docs/building.md#satellite-tunnel).

### Reproduce the native handler check

With the [development build](../../../../docs/building.md) configured and
the Tunnel test libraries built, run from the repository root.

```sh
base=_ref/satellites/SONATE-2
work=$(mktemp -d)
cp "$base"/20270101-2343/station/pass-1798847014828474-0/capture.* "$work/"
python3 "$base/20270101-1105/receiver/build.py" "$work/compare"
"$work/compare" replay "$work/capture.tsv"
```

## Clock, orbit and process provenance

The [system time service](station/timesync.txt) and separate UDP time checks
[before](station/timecheck.txt) and [after the restart](station/clock-recheck.txt)
record the offsets and round trips. The probes checked server mode, stratum,
leap indicator and echoed originate time, then averaged the outbound and
inbound server-minus-client differences. Cloudflare and Google initially
estimated −4.150 and −3.890 ms. The recheck gave −3.442 and +39.794 ms.
NIST timed out both times. No clock step was made. Network asymmetry limits
any offset estimate.

The [CelesTrak](orbit/celestrak.kvn) and [AMSAT](orbit/amsat.kvn) snapshots
share epoch 06:27:33.425568 UTC. The native propagator used NORAD 59112
from the [AMSAT entry](orbit/sonate-amsat.kvn). Running the deck prediction
at zero modeled height over three days for 0°, 5° and 10° masks produced
[the same table](orbit/imported-deck-passes.tsv) from the
[installed elements](orbit/installed-59112.kvn) as from the
[source](orbit/deck-passes.tsv). Both source HTTP headers, the installed
prediction files and the four deployed web orbit tables are retained.

The [running image hash](station/binary.sha256) matched the binary on disk
at handoff. By the [later identity check](station/preclose/instance.txt)
the disk binary had changed. Use the original SHA-256, [build ID](station/preclose/build-id.txt)
and [mapped libraries](station/preclose/mapped-code.txt) to identify this
run. No later Git revision is asserted to reproduce the running image.

## Verify the recordings

The [inventory](source-inventory.tsv) identifies all 157 working files by
path, size, SHA-256, source file modification time and disposition. Those
timestamps describe file storage, not reception. The archive preserves
139 original measurement files totaling 289,015,810 bytes. One uses two
consecutive chunks. Two notes were updated for this archive. Six staging
receipts are superseded by the manifests below. Nine temporary acquisition
helpers are represented by their hashes, settings and methods. The compiled
GUI image stays out of Git. The two AX.25 clips and their decode logs retain
evidence of the packet identification and the effect of sample continuity.

From this directory, verify all stored files and then all original byte
streams without writing into the archive.

```sh
sha256sum --check --quiet SHA256SUMS
grep -v '  web/fw/FW-SNif-1.s16$' originals.sha256 | sha256sum --check --quiet -
work=$(mktemp -d)
cat web/fw/FW-SNif-1.s16.part00 web/fw/FW-SNif-1.s16.part01 > "$work/FW-SNif-1.s16"
awk '$2=="web/fw/FW-SNif-1.s16" {print $1 "  FW-SNif-1.s16"}' originals.sha256 |
  (cd "$work" && sha256sum --check -)
```

For offline analysis keep the reconstructed file with its matching packet
map. The station and web records contain exact site inputs, callsigns,
received traffic, hardware identifiers and local paths. Review these and
the sites' recording terms before any wider distribution.

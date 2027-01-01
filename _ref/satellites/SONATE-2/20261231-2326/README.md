# SONATE-2 · Cedar Park · 31 December 2026, 23:26 UTC

**The station decoded 25 strong reply pairs. The complete message did
not verify.** The IC-7100 yielded 50 distinct strong positions. An offline
comparison with the web receivers raised that to 54. This Balanced message
required 56 correct positions. The receiver tried weaker candidates too.
A strong choice can be wrong, so this does not show that exactly two
more observations would have sufficed.

[Listen near peak](audio/IC-7100-peak.wav) · [Station before closing](preclose/station.png) ·
[96 slots](diagnosis/by-slot.tsv) · [GUI replays](replay/README.md) ·
[Failure analysis](diagnosis/README.md) · [Web receivers](sdr/README.md) ·
[Checksums](SHA256SUMS)

## What happened

The operator armed the ordinary Data Pump GUI at Cedar Park, Texas,
for **23:26:46–23:33:10 UTC** (17:26:46–17:33:10 CST). The [completion
screen](station/233311.png) reports 62 fields played, 32 planned quiet
slots and two missed transmit deadlines. The satellite was SONATE-2,
NORAD 59112, on 145.825 MHz via DP0SNX. This is a different transmission
from the [10:48 UTC pass](../20261231-1048/README.md).

| Scheduled UTC of played fields | Fields played | Local pairs strong after refinement |
| --- | ---: | ---: |
| 23:26:54–23:29:42 | 29 | 1 |
| 23:29:50–23:32:02 | 23 | 21 |
| 23:32:06–23:33:06 | 10 | 3 |

The operator initially reported hearing no replies. These intervals
summarize the later measurement. The 21 of 23 stretch near peak did not
represent the whole pass. The [before-close export](preclose/README.md)
preserves all 581 decision and control rows and the [50 strong
positions](preclose/strong-positions.tsv). The application cleared the
sent draft on completion. No original plaintext is asserted.

## What to carry forward

* **Plan for uneven losses.** The selected 50% usable-reply estimate
  corresponded to about 31 of the 62 fields actually played. The IC-7100
  obtained 25 strong pairs, about 40%. The page would need 28 fully
  correct pairs in the absence of other usable observations. Keep the
  reply fraction separate from the link margin in dB. This single pass
  does not calibrate a universal default.
* **Keep the receive timeline.** All 62 transmitted slots had audio over
  the expected field window. No recorded turnaround gap cut that interval.
  Timing refinement recovered three pairs whose initial marker ratios
  failed the confidence gate. The other 37 slots had much lower initial
  scores. The [recorded levels and marker results](diagnosis/README.md)
  distinguish those cases from a missing recording.
* **Compare sites by position and value.** Alamogordo agreed on all
  33 shared strong choices and added positions 130–133 at 23:29:02 and
  23:29:06. Both Fort Worth views added only overlapping positions.
  The [joint check](diagnosis/comparison.txt) was an offline experiment.
  The GUI starts fresh on each replay. Keep a local-only comparison and
  check time shifts before trusting an apparent gain.
* **Keep independent evidence separate.** A gateway confirmed a satellite
  relay for 23:29:02 that the IC-7100 missed. Five other gateway payloads
  matched both local choices in each field. The [matching records](diagnosis/field-checks.tsv)
  cannot distinguish all missed uplinks from lost downlinks or establish a
  spacecraft duty timer. The [later ALSA error](preclose/gui-journal.log)
  occurred over 30 minutes after the transmission ended.

## Listen

* [Local audio near peak](audio/IC-7100-peak.wav) contains the
  receive samples indexed from 23:29:50 up to 23:30:10 UTC. The initial
  detector marked all eight positions strong in these four fields.
* [Full IC-7100 receive audio](audio/IC-7100-FM-D.wav) contains 218.368 s
  at 48 kHz mono. Both WAVs concatenate captured samples in order and omit
  transmit intervals and gaps. Use the original capture index for timing.
* [Fort Worth wide IF demodulated to FM](audio/FW-SNif-1.wav),
  [Fort Worth server NFM](audio/FW-SNfm-1.wav) and
  [Alamogordo wide IF demodulated to FM](audio/NM-SNif-S-02.wav)
  cover the scheduled 384 s. Start at low volume because FM noise can be loud.
* [Hyde Park IF](audio/UT-SNif-1.wav), [Hyde Park NFM](audio/UT-SNfm-1.wav)
  and [Springville IF](audio/SV2-SNif-1.wav) cover the start of the window
  for 263, 248 and 288 s respectively. Both Utah sites had low elevation.

## Original recordings and timing

Data Pump build `03d9b189ea84` used channel 0, live audio, AB3PI via
DP0SNX, Balanced with Auto power and 100% TX volume. Its own recorder
captured FM-D audio with echo decoding enabled. No independent station
capture or radio-control client was attached. The station USB mixer
was at [−12 dB during playback](station/playback-setting.txt) and
[returned to −23 dB](station/post-pass.txt). Playback does not measure
radiated power. The [playback log](station/alsa.tsv) recorded 62 intervals.

For the GUI's **Replay pass** control, select the [original index](station/pass-1798759602810273-0/capture.tsv)
and keep its neighboring `capture.f32le` file in place. Its 11,142 rows
account for all 10,481,664 float samples. The 63 discontinuity flags
are retained. The [journal](station/pass-1798759602810273-0/events.log)
reports no recorder loss summary. The [96-slot log](station/slot-timing.tsv)
lists the first audio callback and playback drain for each field played.
The PTT deadline was missed at 23:26:50
and the preparation deadline at 23:33:02. The original scheduled decisions
had 44 distinct strong positions before the later timing fits. Neither
confidence count establishes that every byte was correct. The separate
[passive IF tail](station/pass-1798759989845872-1/capture.tsv) begins after
the final exchange. Both capture folders were compared with the originals.

The selected [CelesTrak orbit and source comparison](orbit/sources.txt)
give epoch 10:43:35.342112 UTC for NORAD 59112. The [native prediction](orbit/pass.txt)
put maximum elevation near 72° at 23:29:59 UTC. [NTP checks](station/timecheck.txt)
measured a system clock roughly 40 ms behind the independent servers.
The GUI's window event records that same orbit epoch.

Six distinct 96-character [gateway reports](station/relayed-packets.jsonl)
were observed through DP0SNX* at KD5OH-11 between 23:29:04.472
and 23:30:40.797 UTC. These are public [SpaceAPRS records](https://spaceaprs.com/api/packets?platform=sonate-2&station=AB3PI&limit=100).
They are evidence of individual relays. An unreported field may still
have been relayed.

The [web receiver inventory](sdr/README.md) includes prepass attempts.
Muenster changed to 131 MHz before the scheduled opening. None of its
prepass audio covers this send. The Alamogordo capture that spans the
window is **NM-SNif-S-02**. The [projection maps](web-maps/) identify
the raw files, byte cursors, 12 kHz output and estimated start times.
The NM map adds column names to the original callback log. The existing
native archive tools projected the web recordings at nominal
sample rates with an assumed 180 ms arrival latency. Web audio alignment
is approximate. The listening copies are unsuitable as an absolute time
reference or as proof of a decoded page.

## Open a recorded pass

In **Satellite Tunnel**, choose **Source → Simulation**, channel **0**,
**AMATEUR zeros** and **Balanced** or **Auto**. Choose **Replay pass…**
and open the [main capture index](station/pass-1798759602810273-0/capture.tsv)
beside its original float audio. No radio, station journal or prepared draft
is needed. Compare with the original [Balanced](replay/station-balanced.png)
and [Auto](replay/station-auto.png) screens. Both showed 63 gaps and 50 strong
Balanced positions with zero verified messages. The 54-position estimate
in the blank replay draft belongs to a different message. The live
[window record](station/pass-1798759602810273-0/events.log) specifies 56.

The [web replay method](replay/README.md) gives the preprocessing,
format, timing and native IF checks used for these streams. The
[projection maps](web-maps/) contain the evening start time and individual
durations. Use the evening inputs with the existing [native projector](../20261231-1048/replay/project.cpp).
The turnkey morning archive command uses a different schedule and
receiver profile. The web recordings and all eight WAVs here are the
original evidence and listening references for this experiment. Keep
the source streams, including the prepass connection failures, for
retesting timing, candidate reliability and site coverage.

## Verify and reassemble

From the repository root, use the following commands with a POSIX shell
and GNU coreutils. The main manifest checks every tracked file in this
dated directory except itself. The [parent manifest](../SHA256SUMS)
checks its digest. The commands reconstruct the two largest streams
in a new temporary directory, leaving the checkout untouched.

```sh
set -e
A=_ref/satellites/SONATE-2/20261231-2326
(cd "$A" && sha256sum -c --quiet SHA256SUMS)
(cd "$A/orbit" && sha256sum -c --quiet SHA256SUMS)
(cd "$A/preclose" && sha256sum -c --quiet original-source.sha256)
out=$(mktemp -d)
cp -R "$A/sdr" "$out/"
cd "$out/sdr"
cat FW-SNif-1.s16.part00 FW-SNif-1.s16.part01 FW-SNif-1.s16.part02 > FW-SNif-1.s16
cat FW-SNfm-1.fft.part00 FW-SNfm-1.fft.part01 > FW-SNfm-1.fft
sha256sum -c pass-raw.sha256
sha256sum -c waterfall.sha256
sha256sum -c orbit-inputs.sha256
pwd
```

The pieces are consecutive byte ranges of 48 MiB each except the final
piece of each file. The restored 122,579,800-byte IF file and 77,020,348-byte
waterfall match their final byte cursors. No decompression or resampling
is involved. Use the combined files with their original maps. The other
streams require no joining.

Archive paths in the maps and provenance records have been made relative.
The [run identity](preclose/identity.txt), [clock checks](station/timecheck.txt),
site geometry, input hashes and receiver traces identify the measurements.
The WAVs retain the listening and conventional packet-decoder inputs.
The timestamped originals remain the reference for modem tests.

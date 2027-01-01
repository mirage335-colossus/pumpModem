# SONATE-2 evening pass reception

The normal Data Pump GUI did not verify the Satellite Tunnel message from the
31 December 2026, 23:26:46–23:33:10 UTC pass. [Live operation](../README.md)
and replay of the IC-7100 FM-D recording both finished with 50 strong positions
for the transmitted Balanced profile. The [live journal](../station/pass-1798759602810273-0/events.log)
gives a 56-position requirement for this message. The 54 in the screenshots belongs
to the separate blank transmit draft. The live receiver initially counted 44 strong
positions and refined the count to 50. The receiver can try weaker candidates as well.
A confidence count neither proves every choice correct nor tells us exactly how many
additional positions would suffice.

## Results from Replay pass

| Input | Seconds of audio | Strong positions | Verified messages |
| --- | ---: | ---: | ---: |
| [IC-7100, Balanced](station-balanced.png) | 218.368 | 50 | 0 |
| [IC-7100, Auto](station-auto.png) | 218.368 | 50 Balanced, 18 Sensitive | 0 |
| [Fort Worth, IF converted to FM](w1.png) | 384 | 6 | 0 |
| [Fort Worth, server NFM](w2.png) | 384 | 0 | 0 |
| [Alamogordo S-02, IF converted to FM](w3.png) | 384 | 37 | 0 |
| [Hyde Park, IF converted to FM](w4.png) | 263 | 0 | 0 |
| [Hyde Park, server NFM](w5.png) | 248 | 0 | 0 |
| [Springville, IF converted to FM](w6.png) | 288 | 0 | 0 |
| [Alamogordo S-02, native IF](w7.png) | ≈384 | 0 | 0 |
| [Fort Worth, native IF](w8.png) | ≈384 | 5 | 0 |
| [Hyde Park, native IF](w9.png) | ≈263 | 0 | 0 |
| [Springville, native IF](w10.png) | ≈288 | 0 | 0 |

Every web replay used Balanced. The two Utah sites covered only the beginning
of the window. A receiver can see the same position as another receiver,
or pick a wrong value with high confidence. The GUI starts fresh on each
file, so these counts cannot be added. The public gateway records establish
individual relays only. This test does not rule out a different offline recovery.

## Procedure and limits

The original [capture index](../station/pass-1798759602810273-0/capture.tsv)
and adjacent float audio were copied byte for byte and replayed with the normal
`build/dev/datapump-gui` at `03d9b189ea84` in a private virtual display isolated
from physical devices and networking. In Satellite Tunnel the controls were
**Source → Simulation → Replay pass…**, channel 0, AMATEUR zeros. This opens
recorded audio without synthesizing a pass. The receiver saw the timestamps and
63 capture gaps. The input did not include a draft, the event log, previous
decisions, gateway text or a known message. The live GUI and planetarium
were left alone. See [the replay contract](../../../../../docs/satellite-tunnel.md#replay-a-recorded-sonate-2-pass).

The web radio files required conversion. All web times come from the
[original projection maps](../web-maps/) with nominal
sample clocks and an assumed 180 ms arrival delay. The files start at the
scheduled opening within one sample. No missing intervals were intentionally
filled. A continuous web index does not exclude network buffering, timing
errors or lost RF samples.

* For rows w1–w6 the existing [C++ projector](../../20261231-1048/replay/project.cpp)
  used the original [streams](../sdr/) and callback maps.
  Every recreated map matched its original byte for byte before the paths
  were made relative for this archive. The 12 kHz
  float output was packaged as FM-D by repeating each sample four times as
  in the [archive replay adapter](../../20261231-1048/replay/replay.cpp).
  The native GUI averages those groups back to the original samples.
* For w7–w10 the GUI did the IF projection itself from 48 kHz web audio.
  The streams were read as signed 16-bit samples or unpacked with
  [the native ADPCM reader](../../../../../tests/matrix_field_capture.hpp), then
  normalized by 32768. Each interval used the first sample at or after opening
  and ended before the mapped end, as in the [IF reader](../../20261231-1048/ifgui/replay_if.cpp).
  The seven-column index contains nominal IF only, without extra live Doppler
  corrections or alternative IF views.
* Both web formats use blocks of up to 960 samples and a constant median
  dial from the corresponding map. The web radios had already followed
  the predicted Doppler. Each GUI replay read a separate recording.
  [Input hashes](input-log.tsv) list the run number, preparation UTC in epoch
  seconds, stream, file and SHA-256. [Source hashes](source.sha256) identify
  the binary, original station inputs, scratch copies and projections at test time.
  The historical list includes temporary copies and the build executable. Use the [archive manifest](../SHA256SUMS)
  to verify the files in Git.

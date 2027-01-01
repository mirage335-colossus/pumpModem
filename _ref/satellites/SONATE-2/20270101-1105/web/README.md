# Round Rock uplink · OpenWebRX recordings · 1 January 2027

The four public receivers below each recorded the 11:05:14–11:11:38 UTC
transmission window. The archive retains the original bytes for independent
analog replay, timing tests and comparison against the weak or absent replies
at other sites. The Alamogordo recording yielded a verified Rapid message in
offline replay. Fort Worth supplied additional evidence. See the
[pass report](../README.md) for the receiver settings and results.

| Site and host | Recording stem | First to last packet arrival (UTC) | Audio bytes | Packets |
| --- | --- | --- | ---: | ---: |
| Fort Worth TX · sdr2.hamencounters.com | `fw/SONATEdeck-01` | 10:56:10.605–11:14:00.109 | 102677800 | 17111 |
| Alamogordo NM · www.kd5oh.net:8073 | `nm/SONATEdeck-rtl2-01` | 10:58:12.662–11:12:56.359 | 21223730 | 18882 |
| Alamogordo · after pass | `nm/SONATEdeck-rtl2-02` | 11:13:12.689–11:13:25.043 | 234314 | 31 |
| Muenster TX · openweb.kwolf.us | `extra/NTX-SNif-1` | 10:57:36.868–11:14:00.171 | 23789574 | 21656 |
| Hyde Park UT · www.w5sat.com · before pass | `extra/UT-SNif-1` | 10:57:36.507–11:00:01.835 | 3516838 | 2543 |
| Hyde Park · pass | `extra/UT-SNif-retry-4` | 11:00:57.115–11:14:00.126 | 18943650 | 14672 |

Alamogordo's first RTL delivered no audio on three attempts. RTL-2 captured
the pass, then disconnected. A second segment ended before the requested
11:14 stop. The client left the occupied receiver alone on the final retry.
Hyde Park reconnected after HTTP 530 errors before the predicted 11:07:36
rise. Keep separate segments on their own clocks.

## Replay and timing

Clients requested 48 kHz mono wide USB with a 90–23000 Hz filter. Each site's
dial followed its own forecast Doppler around 145.813 MHz, placing the
145.825 MHz downlink near 12 kHz. Use the [native projector](../../20261231-1048/replay/project.cpp)
in `if` mode. Avoid applying the same Doppler shift again. Fort Worth
provided signed 16-bit little-endian PCM (`.s16`). Other receivers supplied
OpenWebRX ADPCM (`.adpcm`). The bytes retain any server-side compression loss.

Matching `.tsv` (Fort Worth and Alamogordo, no header) or `.packets.tsv`
(other sites, header) rows contain UTC Unix arrival milliseconds,
cumulative bytes through the packet and commanded dial in Hz. All six
cursors increased strictly and ended at the file size. Arrival times include
network and buffering delays. During the window the largest intervals between
callbacks were 492 ms at Fort Worth, 591 ms at Alamogordo, 501 ms at Muenster
and 526 ms at Hyde Park. These intervals alone cannot establish sample loss
or the satellite's reply times.

The `.pred` and `.orbit.tsv` files are the per-site forecast inputs.
The `.smeter.tsv` files contain server readings without cross-site calibration.
Client `.log` and `.monitor` excerpts retain capture, permission, tuning and
reconnect events with unrelated server settings and profile lists omitted.

## Integrity

Run these commands from this directory. The first check covers the stored files.
The second checks the original stream hashes, concatenating the three Fort
Worth pieces in order without writing another copy.

```sh
sha256sum --check SHA256SUMS
grep -v '  fw/' source-audio.sha256 | sha256sum --check -
cat fw/SONATEdeck-01.s16.part0[012] | sha256sum | \
  grep -F "$(awk '$2 == "fw/SONATEdeck-01.s16" {print $1}' source-audio.sha256)"
```

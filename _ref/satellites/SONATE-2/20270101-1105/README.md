# Round Rock to Alamogordo via SONATE-2, 1 January 2027

**Alamogordo alone yielded `ab3pi` from analog audio.** The normal Data Pump
receiver verified the unsigned five-byte text on channel 0 with AMATEUR zeros.
It needed neither station audio nor an earlier page. The verification checks
message integrity and does not authenticate the sender. The separate [combined
result](replay/positions.tsv) recovered the same text.

The [original GUI comparison](replay/README.md#normal-application)
verified externally demodulated FM audio and missed the nominal IF.
The [later desktop checks](replay/README.md#later-desktop-replays-of-wide-if)
verified Wide IF directly from both Alamogordo and Fort Worth, separately.
The [archived schedule and dial checks](../../../../docs/validation.md#doppler-tracked-wide-if-on-the-round-rock-pass)
compare the predicted receive and transmit frequencies to the station
records. Neither the later decoder nor a remote signal changes the
live station result.

## Station and pass

The operator was at the Round Rock Public Library parking garage, Texas.
The [orbit calculation](orbit/README.md) uses an estimated location, five-mile
GUI uncertainty, a 0 m model height and no building mask. Predicted peak was
52.1° at 11:08:24 UTC. The system clock reported synchronization before the
pass. No local NTP reading measures latency at a web receiver.

The [pre-pass GUI](station/prepass.png) at 10:56:51 UTC shows the IC-7100,
Live audio, a blank draft, SONATE-2 as the only enabled relay and both
Record pass and Decode echoes checked. The displayed passive IF mode was
the state before transmission. The [armed GUI](station/armed.png) selected
Rapid for the 11:05:14–11:11:38 UTC
window (05:05:14–05:11:38 CST). The [forecast](station/forecast.txt) used
Auto vertical, a 50 W request, 145 dB reference loss, 6 dB margin, no indoor
loss and 50% usable replies. It forecast 89 distinct positions for a page
requiring 54. This is a planning estimate for the modeled geometry.

The [IC-7100 journal](station/pass-1798801510807815-0/events.log) records
all 64 active fields played and 32 planned quiet keys. No active key was missed.
Playback records do not measure radiated power. With Decode echoes enabled,
local Rapid produced zero strong positions and no message. The separate
[station replay](station/replay.log) found zero strong positions in all
three profiles across 212.93 s of received FM-D audio and 63 gaps. The gaps
separate half-duplex listening intervals. The [capture index](station/pass-1798801510807815-0/capture.tsv)
and adjacent original float audio open directly in Replay pass. The short
[passive tail](station/pass-1798801897954974-1/events.log) is a separate session.
The [pre-close station record](preclose/README.md) includes the operator
window, running build identity, all 401 local detector rows and the
checks against the six original files. The [source digests](station/changed-sources.sha256)
identify the 20 changed build, implementation and test files at `49b9ca42`.
See [build provenance](../../../../docs/validation.md#sonate-2-rapid-fields-and-reply-forecasts)
for the distinction between the running and rebuilt executables.

The operator heard more local RF noise than at the earlier Cedar Park site
and reported a clear view for transmission. [Gateway records](station/relayed-packets.jsonl)
from [SpaceAPRS](https://spaceaprs.com/api/packets?platform=sonate-2&station=AB3PI&limit=100)
at 11:11:44 UTC show 13 AB3PI packets via DP0SNX, six at KD5OH-11 and seven
at NG5P-10. For all 13 keys the [local receive windows](station/reply-coverage.tsv)
covered the expected reply interval without an internal break, but no local
lane was strong. This establishes successful uplinks with missed local
reception. It cannot distinguish local interference, propagation, antenna,
receiver or other losses. Packet reports are incomplete coverage. They do
not determine the spacecraft reply rate or prove a duty timer.

## Analog evidence

This section and the timeline below describe the original FM projections.
The [later comparison using the original IF samples](receiver/README.md)
also verified the page from Fort Worth alone and recovered evidence
in the first 20 played fields. It changes the interpretation of the
early silence. The original counts and gaps remain the baseline.

[Four web receivers](web/README.md) independently tracked Doppler. Each
primary projection covers 384 seconds. Web timestamps refer to arriving
packets, with unknown buffering and oscillator errors. The successful
Alamogordo projection subtracted 0 ms from the fitted origin. Other primary
projections used the earlier 180 ms convention. Subtracting 0 ms at all four
sites reproduced the exact same strong-position table.

| Receiver | Rapid strong positions after processing | Single-site verification |
| --- | ---: | --- |
| Alamogordo, NM | 98 | Yes |
| Fort Worth, TX | 47 | No |
| Muenster, TX | 0 | No |
| Hyde Park, UT | 0 | No |
| Combined, deduplicated | 106 | Yes |

The two contributing receivers agreed at all 39 shared coordinates.
Fort Worth added eight. Only after native verification did the analysis
re-encode the recovered 54-source-byte page. All 106 selected strong values
matched that word. Six lower-ranked Alamogordo alternatives passed the
strong gate but held incorrect values. The receiver retained the better
observations at those positions before the comparison.
The 44 other values in the reference column are reconstructions,
never counted as observations. [Strong-only and ranked results](replay/decode.txt)
both returned bytes `61 62 33 70 69` in hex and message UTC 1798801510.
The [post-decode gateway check](replay/gateway-comparison.tsv) matched all
16 comparable full fields from the two receivers at 11 distinct keys.
The gateway and station journals never supplied receiver decisions or text.

## Evidence by scheduled time

The [timeline](field-timeline.tsv) joins all 96 four-second keys, including
the 32 planned quiet controls. Of the 64 played fields, 28 had a strong
lane in the initial web streams. After fitting, Alamogordo contributed at
28 keys and Fort Worth at 14, with 11 in common. Muenster and Hyde Park
had zero strong Rapid lanes in either stage. No quiet control contributed.

| Strong lanes across sites at the same key after fitting | Played fields |
| ---: | ---: |
| 4 | 22 |
| 3 | 5 |
| 2 | 1 |
| 1 | 3 |
| 0 | 33 |

That gives **31 keys with evidence** and 108 observed lanes after merging
the sites within each key. Positions 144 and 148 each recurred 228 seconds
later. Counting each position once leaves 106. The same rule reduces
Alamogordo's 99 lane observations to 98 positions. The native receiver
verified the Alamogordo FM stream at slot 67 (11:09:38 UTC) with 52 strong
positions plus ranked candidates. The later fit and cross-site merge were
unnecessary for delivery. The GUI's Replay pass command waits for the
entire input to validate before displaying a message.

All 13 reported relays had web evidence. At 11:10:06 UTC only Fort Worth
had three strong lanes, and at 11:10:38 only Alamogordo had three. For
these two incomplete fields and the 11 complete ones, a separate check
after decoding regenerated the entire 96-character field from the verified
page. **All 13 matched** the original gateway information fields exactly.
The missing lanes remain unobserved in the analog counts.

In this original FM analysis the first 20 played fields, from 11:05:14
through 11:07:06 UTC, had no strong web lane or matching gateway report.
The [later IF analysis](receiver/README.md#what-happened-during-the-apparent-silences)
found at least three correct strong lanes on eight of those keys. The
longest gap in the original timeline between
positive observations spanned five played fields from 11:08:26 through
11:08:50, just after the predicted station peak. The other two keys
in that interval were quiet by design. No receiver here measures every
spacecraft transmission. The 31/64 observation fraction cannot calibrate
a universal usable-reply setting or establish an onboard time limit.
The 89-position forecast was for a modeled local return. Its agreement
with any one remote result would be incidental.

### Reading and checking the timeline

* `slot` counts from 1. `key_epoch` is Unix UTC and `key_utc` is the
  corresponding time on 1 January. The [journal](station/pass-1798801510807815-0/events.log)
  supplies the pilot, zero-based positions in lane order and playback
  events. `tx_audio_us` and `played_us` are the logged first audio callback
  and playback completion in microseconds after the key, rounded to the
  nearest microsecond. These are software times. The first callback was
  38.753–42.072 ms after the key. A dash means absent or inapplicable.
* `local_lanes` and `local_strong` count [main-session decisions](preclose/live-decisions.tsv)
  by key. The missing quiet decision at slot 78 is distinct from four
  measured zeros. [Local coverage](station/reply-coverage.tsv) gives the
  listening intervals and commanded frequencies for all played fields.
* Read each four-digit mask as text, left to right in position order.
  `NM_stream` and `FW_stream` are the native `strong_lanes` flags from
  [Alamogordo](replay/NM-stream.txt) and [Fort Worth](replay/FW-stream.txt).
  `NM_running_strong` and `NM_delivery` copy the stream's cumulative count
  and verification event. The `_fitted` columns mark the nonnegative bytes
  in the [per-key comparison](replay/gateway-comparison.tsv), with zeros
  where there was no strong choice. `web_lanes` counts the union of the
  fitted masks at that time. Cross-check each selected value against the
  site's column in the [position table](replay/positions.tsv).
* `packet_id` joins the [original reports](station/relayed-packets.jsonl)
  via the gateway and receive UTC in the local coverage table.
  `gateway_ms` is reported receive UTC minus key UTC in milliseconds.
  It includes reporting and timing uncertainty. For the last column, use
  [the native encoder](../../../../src/tunnel/sonate_signal.cpp) after the
  [audio-only decode](replay/README.md#cross-checks-and-combining).
  For each key use `slot_at`, `field_plan` with Rapid and the four
  `verified_word` bytes at the planned positions. Compare
  `rapid_field(slot.pilot, bytes)` to the [gateway field](station/gateway-fields.tsv)
  and original JSON `infoField`. This tests the verified page separately
  from agreement with observed lanes.

## Reuse

See the [radio input comparison and reproduction instructions](replay/README.md).
Keep these original recordings, timing maps and negative controls to test
Rapid acquisition and investigate the IF versus FM-D difference. This is a
single pass with post-pass timing trials. It cannot qualify a sensitivity
threshold, a different radio at the same site or a live network feed.
[SHA-256 manifest](SHA256SUMS) covers this archive.

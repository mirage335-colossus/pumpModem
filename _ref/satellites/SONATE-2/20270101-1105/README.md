# Round Rock to Alamogordo via SONATE-2, 1 January 2027

**Alamogordo alone yielded `ab3pi` from analog audio.** The normal Data Pump
receiver verified the unsigned five-byte text on channel 0 with AMATEUR zeros.
It needed neither station audio nor an earlier page. The verification checks
message integrity and does not authenticate the sender. The separate [combined
result](replay/positions.tsv) recovered the same text.

## Station and pass

The operator was at the Round Rock Public Library parking garage, Texas.
The [orbit calculation](orbit/README.md) uses an estimated location, five-mile
GUI uncertainty, a 0 m model height and no building mask. Predicted peak was
52.1° at 11:08:24 UTC. The system clock reported synchronization before the
pass. No local NTP reading measures latency at a web receiver.

The [armed GUI](station/armed.png) selected Rapid for the 11:05:14–11:11:38 UTC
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
checks against the six original files.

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

See the [radio input comparison and reproduction instructions](replay/README.md).
Keep these original recordings, timing maps and negative controls to test
Rapid acquisition and investigate the IF versus FM-D difference. This is a
single pass with post-pass timing trials. It cannot qualify a sensitivity
threshold, a different radio at the same site or a live network feed.
[SHA-256 manifest](SHA256SUMS) covers this archive.

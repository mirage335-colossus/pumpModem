# Check against the satellite gateway reports

**All 23 reported AB3PI fields matched all 96 information bytes.** The
[comparison](gateway-comparison.tsv) covers 2,208 bytes with zero
mismatches. Report IDs link the [original JSON](postpass-reports.json)
to the [one-based slot table](field-timeline.tsv). W0JW-6 reported the
packets with destination APZDP1 and path `DP0SNX*,qAR,W0JW-6`.

## Recover first, then compare

1. A fresh [native replay](station/offline-replay.txt) of the local
   audio and sample map returned UTC 1798847014, bytes `6162337069`
   (`ab3pi`), unsigned. No gateway data entered that replay.
2. Separately, a temporary native check took the [GUI journal](station/pass-1798847014828474-0/events.log)
   in sequence order. Split each detail on the literal `\\t` escapes.
   For 17-field Rapid rows from `scheduled`, `fit-34ms`, `fit-12ms` and
   `fit-clock`, keep only rows with strong flag 1 (index 11, counting
   from zero). Use the recorded pilot, byte coordinate and value, vote,
   ratio, delay, frequency, tracking, polarity and pilot measures to
   add paired decisions to `sonate::Evidence`. The 476 flagged rows
   on 30 played keys overlap. The evidence contained 114 strong
   coordinates. Native `sonate::recover` on the accepted observations
   with the public zero keys, channel `0` and `sonate::source_count`
   returned the same bytes, UTC and unsigned status. No gateway fields
   were used for recovery. Encode the recovered record using
   `sonate::encode` to preserve the exact transmitted codeword.
3. For each gateway report choose the unique active Rapid key 1.5–3.5 s
   before `receivedUtc`. Each had a corresponding played record. The
   actual differences spanned 2.763 s (ID 65380) to 3.024 s (ID 65396).
   The key selection used time alone. For the matching
   `sonate::slot_at(key)`, obtain `field_plan(slot, Profile::rapid)`.
   Pass its four ordered codeword values and the public pilot to
   `sonate::rapid_field`. Compare all 96 bytes to the decoded JSON
   `infoField` with no case, whitespace or character substitutions.
   The [earlier native archive test](../../../../tests/test_tunnel_sonate_archive_tx.cpp)
   demonstrates the same encoder interfaces on the 11:05 pass.
4. The table records a yes/no full match, mismatch count and, if needed,
   first mismatch index and the two ASCII values. All 23 associated keys
   also had local strong evidence in the four listed stages. Seven more
   keys had such evidence without a corresponding gateway report.

### Automated check of the evening pass

The [native transmit regression](../../../../tests/test_tunnel_sonate_archive_tx.cpp)
now repeats the comparison directly against the 23 report IDs in the
timeline. All strong rows for each of the 114 distinct coordinates in
the four stages agree on the byte. The test checks that agreement and
recovers the original record from those bytes before opening the gateway
snapshot. It compares the exact serialized source, destination, relay
path and information field within each report, including the snapshot's
literal `\u003C` escape for `<`. The test also regenerates the 64
uplinks, checks their Bell 202 audio, AX.25 framing and frame checksums,
and compares the predicted uplink frequency at each audio midpoint
with the station log. The largest difference was 0.491441 Hz.
This is a software tuning check. The [desktop receive replay](README.md#ordinary-desktop-confirmation-on-2-january)
has no journal or gateway input.

Gateway timestamps include transport delay. The matches support the
transmitted information fields on those 23 keys. They cannot establish
antenna power, exact RF times, the fate of the remaining uplinks or an
independent web-radio Tunnel decode. The [quiet-slot W0JW-6 packet](PASS.md#unexpected-reply-in-a-quiet-slot)
was sent by the station that also served as gateway. It is separate
from these AB3PI reports.

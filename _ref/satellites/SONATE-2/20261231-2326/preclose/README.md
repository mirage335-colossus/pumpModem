# SONATE-2 station GUI before closure

The [station window](station.png) was captured at 00:45:57 UTC on
1 January 2027, after the 31 December pass at 23:26:46–23:33:10 UTC.
The [process and binary identity](identity.txt) and [service](unit.txt)
match the IC-7100 instance of Data Pump. Its executable hash matches
the [replay binary](../replay/source.sha256) at 03d9b189ea84.
The separate planetarium window was left alone. No GUI inputs or radio
commands were sent during preservation.

The Live / Test tab showed transmission complete, AB3PI, SONATE-2 enabled,
Decode live echoes selected and a blank draft. Sent text is cleared on
successful playback by the [controller](../../../../../src/gui/tunnel/controller.cpp#L1024).
This snapshot does not supply the original text. The tab was left unchanged
because changing pages can turn off echo monitoring. Closing discards the
running receiver's transient state. The saved audio and measurements remain
usable for independent replay.

## What was preserved

- [Live receiver decisions](live-decisions.tsv) contain all 572 detector,
  refinement and control rows in the [main journal](../station/pass-1798759602810273-0/events.log)
  and nine further rows from the [passive tail](../station/pass-1798759989845872-1/events.log).
  Each row retains its original sequence number, timestamp, position,
  candidate byte, score, ratio, delay, tone, marker metrics and profile.
  Slot numbers are one-based inside the 96-slot scheduled window.
  A dash denotes a key outside that window. These are observations,
  not decoded plaintext.
- [Strong positions](strong-positions.tsv) lists each of the 50 distinct
  Balanced candidates with its source rows. All strong stages for a given local
  position agreed on its byte. The original search found 44 positions.
  Refitting added six. The GUI verified no message. See the [transmit
  and receive timeline](../station/slot-timing.tsv)
  for the 62 fields played, 32 quiet slots and two missed keys.
- The [original station and web recordings](../README.md),
  [GUI replay](../replay/README.md) and
  [cross-site analysis](../diagnosis/README.md) were checked
  against their original 270, 15 and 12 SHA-256 entries before relocation.
  The [dated manifest](../SHA256SUMS) covers the repository layout.
  All six station files in the [file inventory](closed-files.tsv) matched
  the application's originals byte for byte. [Station file checksums](original-source.sha256)
  refer to the archived copies.
- Both original capture indexes had contiguous sample offsets, exact
  final byte counts and completed journals. The main 48 kHz FM-D capture
  had 11,142 blocks and 10,481,664 samples. The subsequent IF recording had
  595 blocks and 559,056 samples. The discontinuity flags and original UTC
  remain in the indexes. No pass file was open in the station process at
  the [inspection](session.txt).
- The separate [process log](gui-journal.log) contains an ALSA recovery
  error at 18:03:53 CST, over 30 minutes after transmission ended. The
  snapshot shows Retry RX. This later error is outside the recorded pass.

# AO-73 western receivers, 2027-01-02 UTC

These independent, fixed-dial OpenWebRX audio streams were intended to cover the
10:51:26 through 10:56:12.720 UTC scheduled word. The inventory uses the
observed GUI playback start at 10:51:28.128 and the 286.720 s duration,
ending at 10:56:14.848. All times here refer to UTC.
The USB request was 145.947 MHz with audio cuts at 90 and 23,000 Hz, a 48,000 Hz
output rate and squelch set to −150 dB. A nominal 145.958 MHz downlink maps to
11 kHz audio before Doppler and oscillator error. These are requests to the
server. Receiver filters, the analog passband and the actual signal level must
be assessed separately.

Station identifiers and coordinates came from each server's public
`/status.json` on the morning of the pass. See `station-data.tsv`. The
`.monitor` files show client count, profile and server recording permission,
first and periodic byte counts and the reason each session stopped. The
capture required explicit recording permission. Profile selection and
restoration were requested only when the client count was one. A receiver
busy on another band could remain on standby until 10:52.

The shared [orbital predictions](../../orbit/) use Data Pump's native
propagation of AO-73 NORAD 39444, CelesTrak OMM epoch
2027-01-01 21:31:48.912096 UTC. Each station's file is named
`../../orbit/stations/<site>39444.orbit.tsv`. In a cross-check, all six
stations agreed with the local scheduling calculations to the precision
printed by that tool (seven places after the decimal point) for each second
from 10:40 through 11:06 UTC. Zero elevation is a geometric horizon. None
of the tables model local obstructions. In particular the California site
peaked at only 5.38°.

For each independent connection, `*.adpcm` preserves concatenated audio packet
bodies, excluding the one-byte transport type. Its corresponding tab-separated
`*.tsv` has no header. Each row records local arrival time in Unix milliseconds,
cumulative audio bytes after that packet and the requested dial in Hz.
OpenWebRX ADPCM uses an 8-byte SYNC header and up to 1,001 bytes representing
2,002 audio samples in each full block. The final block can be short.

Run `python3 inventory.py` to check framing, ordering, packet cursor, requested
dial and final file length, and reproduce `packets.tsv`. The first percentile
of (receipt time − cumulative audio duration) estimates a sample origin for
alignment. Its spread and arrival gaps can reveal queueing or possible loss.
The timestamps do not correct unknown receiver or network latency. A gap
between receipts alone cannot establish missing audio. Successful transport
alone cannot establish RF reception, decoding, margin or payload integrity.

The last three columns of `packets.tsv` restrict the count and origin
statistics to packet arrivals inside the GUI playback window. Where a connection
does not bracket the whole word, `tx_bracket_max_gap_ms` is marked with a
dash. Do not merge separate connections across a gap. A terminal
`capture-end` or `standby-end` in the monitor means deliberate local
termination, which can be followed by WebSocket close code 1006. A close
without such an entry is distinct and may have interrupted reception.

## Playback coverage

The table uses elevations from the shared orbit rows nearest to the GUI
playback endpoints and the highest one-second sample during the pass.
“Full” means that a single network connection had receipts spanning the word.
The strength analysis and GUI replays separately test radio reception.

| Site | Elevation at start / peak / end | Packet coverage |
|---|---|---|
| LV, Loveland | 25.6° / 25.7° / 3.5° | Full |
| NM, Alamogordo | 16.2° / 26.2° / 13.6° | Partial, connections 3–5 |
| AZ, Phoenix | 9.0° / 12.8° / 7.3° | Full |
| CA, Fullerton | 3.5° / 5.4° / 2.2° | Full |
| CO, Colorado Springs | 26.2° / 27.1° / 5.3° | Occupied on another band, no audio |
| UT, Springville | 12.8° / 12.9° / 1.4° | Occupied on another band, no audio |

NM offered the highest sustained elevation among the active receivers.
Its first two connections closed before playback. Connection 3 first
delivered audio at 10:51:33.843, 5.715 s after playback began. Further gaps
in packet receipts from 10:52:40.001 to 10:53:03.147 and from 10:54:05.280
to 10:54:28.766 brought the combined unbracketed time to approximately
52.35 s. Its clock estimates varied substantially within segments as well.
Treat each segment as separate evidence. Reconnecting preserved portions of
the transmission but did not produce a complete word from this site.

Check the original audio and packet timing maps with
`sha256sum -c recordings.sha256` from this directory.

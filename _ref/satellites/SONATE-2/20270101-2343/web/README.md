# Web recordings · Round Rock pass, 1 January 2027 at 23:43 UTC

Ten audio files contain **179,535,033 original bytes**. The [coverage table](coverage.tsv)
gives per-file first and last packet UTC, packet and byte counts, overlap with
23:43:38–23:50:02 UTC, largest in-window packet gap and dial limits. Fort Worth
and Hyde Park each supplied wide USB and NFM through all 384 seconds by
packet endpoints. Their largest in-window interarrival gap was 279 ms.
Arrival time includes server buffering and network delay. Coverage does
not establish continuous RF reception or a verified decode from any web site.

## Sites and recording controls

| Site and original OpenWebRX endpoint | Orbit input, degrees north and east | Server sample rate | Outcome |
| --- | --- | ---: | --- |
| [Fort Worth](fw/receiver.log) · `wss://sdr2.hamencounters.com/ws/` | 32.821796063, −97.319700574 | 2.048 MHz | Wide USB IF and [NFM](fw/fm.log), plus the waterfall |
| [Hyde Park, Utah](ut/receiver.log) · `wss://www.w5sat.com/ws/` | 41.8009, −111.8252 | 6 MHz | Wide USB IF and [NFM](ut/fm.log), peak elevation about 10° |
| [Alamogordo](nm/receiver.log) · `ws://www.kd5oh.net:8073/ws/` | 32.74884, −105.9776 | 3.2 MHz | Wide USB IF, reconnects and gaps. [NFM attempt](nm/fm.log) out of band |
| [North Texas](ntx/receiver.log) · `wss://openweb.kwolf.us/ws/` | 33.651711406, −97.376757176 | 2.4 MHz | 131 MHz ACARS, occupied at [idle check](ntx/idle-check.log). No pass audio |

The [initial](receiver-preflight.log) and [post-restart](post-reset-preflight.log)
preflights recorded server configuration, including `allow_audio_recording`.
The client required that flag to be true before recording, checked it on
incoming data and stopped on explicit withdrawal. This documents the
recording control available during this run. It does not address redistribution.

At Alamogordo the IF client requested `RTL-2 144-148 VHF` only when it
saw a single client on the receiver. Both initial recordings were already
on the 2 m profile and ended before the first scheduled field. See the
[failed retry](nm/r1.log) and [second retry](nm/r2.log). Of four later
files, `NM-SNif-r2-1`, `-2` and `-3` overlapped the scheduled window by
227.093, 10.294 and 72.154 seconds. Their **309.541 seconds** include
interarrival gaps up to 3.403 seconds. The final fragment came after the
pass. Keep the segments separate. The client requested restoration of
the previous profile at exit. No independent readback confirms restoration.

The wide receivers were scheduled from 23:37 UTC. Fort Worth and Utah NFM
started around 23:39. All five remaining jobs logged `capture-end` at 23:55
in the [closure record](closure.txt). The client terminates the WebSocket
at this boundary, which can produce close code 1006. Distinguish these
closures from Alamogordo's earlier interruptions.

## Acquisition and replay

The [orbit inputs](../orbit/) and deployed site tables preserve the actual
tuning model. The native propagator evaluated NORAD 59112 once per UTC
second at each server's coordinates above, treating height as zero. The
`sunlight_fraction` column is a constant zero placeholder. Every 200 ms the
client looked up the nearest second to client UTC plus 0.42 s. With range
rate in km/s, it requested `round(nominal_hz × (1 − range_rate / 299792.458))`
on first tune and on changes of at least 12 Hz. A command does not establish
the instant a server applied it. The [earlier client](../../20261231-1048/remote/receive.cjs)
documents the same packet convention. Its site and profile handling differ.

* `SNif` requested USB, 145.813 MHz nominal, +90 to +23,000 Hz cuts,
  48 kHz audio. This places the 145.825 MHz downlink near 12 kHz in real
  audio. None of the web captures contains raw complex RF samples.
* `SNfm` requested server NFM at 145.825 MHz, ±6 kHz cuts and 12 kHz audio.
  Both modes set the HD rate to 48 kHz and requested squelch −150.
* Fort Worth `.s16` files are signed little-endian 16-bit mono PCM, two
  bytes per sample at the corresponding mode's rate. Other sites used
  OpenWebRX `.adpcm`. Decode the stream with matching codec state before
  converting compressed byte offsets to sample indices. Preserve packet
  order and restart state at each new stream.
* The client stripped the one-byte WebSocket data tag. Each `.packets.tsv`
  row gives arrival Unix milliseconds, exclusive cumulative byte end and
  commanded dial in Hz. Each `.smeter.tsv` row gives arrival time, the
  server meter reading and dial. Meter values are uncalibrated here.
* Only `FW-SNfm` saved waterfall data. Its [27,783 frame records](fw/FW-SNfm-1.frames.tsv)
  map 57,984,932 bytes to time, byte end, center, sample rate, FFT size
  and codec. The other nine empty `.fft` files and header-only frame tables
  record disabled waterfall capture. Both Utah audio streams are present.

The 102,761,800-byte Fort Worth wide IF uses two unmodified consecutive
parts. [Reassemble and check](../README.md#verify-the-recordings) before
using the original byte map. Retain separate clocks when comparing sites
and state the assumed latency and any resampling in a derived replay.

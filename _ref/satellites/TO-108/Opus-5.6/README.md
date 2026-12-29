# TO-108: is it relaying, and how would we know?

**Research study · 29 December 2026 UTC · Opus-5.6**

**TO-108 looks like a satellite that keeps restarting, with short openings.**
Public waterfalls show its 145.910 MHz beacon switching on and off in a regular
cycle. The cycle has lengthened from about 7 s in 2020 to about 21 s in 2024.
On 27 December 2026 two Bulgarian stations recorded matching short bursts,
with the clearer record showing them about 85 s apart. That last item is
probable, not confirmed.

This changes the proposed experiment in three ways:

1. **Repeat everything every few seconds.** A long sweep or a long interleaved
   message will mostly be sent while the relay is off.
2. **Search near 435.28 MHz first.** One pass can test ±85 kHz around the
   published uplink repeatedly. It cannot usefully test 430–450 MHz.
3. **Listen for the beacon at the same time.** It shows when an opening occurs.
   Without it, silence on the relay cannot be interpreted.

## Card for the pass of 28 December, 22:04 CST

Cedar Park, object 44881, elements of 27 December (epoch 26361.956):
rise 04:03:45 UTC, peak 59° in the east at 04:10:09, set 04:16:34.
The next high pass peaks at 89° on 30 December at 04:23:41 UTC.

| UTC | Elevation | Transmit for 435.280 at the satellite | Hear 145.910 at Cedar Park | Hear 145.925 at Fort Worth | at Alamogordo |
|---|---:|---:|---:|---:|---:|
| 04:06 | 10° | 435.27024 | 145.91327 | 145.9283 | 145.9281 |
| 04:08 | 27° | 435.27157 | 145.91283 | 145.9281 | 145.9277 |
| 04:09 | 43° | 435.27389 | 145.91205 | 145.9276 | 145.9272 |
| 04:10 | 59° | 435.27904 | 145.91032 | 145.9265 | 145.9265 |
| 04:11 | 48° | 435.28492 | 145.90835 | 145.9243 | 145.9253 |
| 04:12 | 31° | 435.28795 | 145.90734 | 145.9227 | 145.9241 |
| 04:14 | 12° | 435.28968 | 145.90676 | 145.9218 | 145.9225 |

Uplink Doppler changes by up to 108 Hz/s near the peak. More sites are in the
[pass table](calc/pass-2026-12-29-sites.out.txt).

**What to do, in order of value:**

1. Record 145.880–145.940 MHz as raw I/Q on at least one receiver, for the
   whole pass. If only audio is available, use one receiver for 145.910 MHz
   and others for 145.915–145.935 MHz.
2. Look for the beacon within ±0.5 kHz of the predicted track, in bursts of
   roughly 5–20 s. Do not wait for telemetry: undecodable telemetry is the
   normal condition of this satellite.
3. Transmit short tones on a repeating grid, with the
   [recommended frame](40-experiment-and-implementations.md#recommended-first-experiment).
   By hand, simply alternate about 3 s at 435.275 and 3 s at 435.285 MHz
   (satellite frequency) for the whole pass.
4. Leave MFSK out of this pass, or give it no more than half the time.
5. Log transmit times to better than 0.1 s, and keep quiet gaps as a control.

A relayed tone must follow the transmit log on **and** off, and must move
**down** when the uplink moves up. A steady trace alone is not enough.

**Rule check before any wide sweep.** [47 CFR §97.209(b)](https://www.ecfr.gov/current/title-47/section-97.209)
lists 435–438 MHz for Earth stations and no other part of 430–450 MHz.
[§97.305(b)](https://www.ecfr.gov/current/title-47/section-97.305) allows brief
test emissions on frequencies authorized to the operator, but does not say it
extends that list. The recommended grid stays inside 435.2–435.36 MHz.

## Documents

| Document | Question |
|---|---|
| [Status and measurements](10-status-and-measurements.md) | What is known about TO-108, and what do the waterfalls show? |
| [Propagation and situations](20-propagation-and-situations.md) | What can happen to the signal, from moderate to worst case? |
| [Detection and waveforms](30-detection-and-waveforms.md) | What does theory support for tones and MFSK through a chopped relay? |
| [Experiment and implementations](40-experiment-and-implementations.md) | What could be built and how should results be read? |
| [Sources](90-sources.md) | Where did each claim come from, and what was not checked? |

A separate study, [Terra-6.1](../Terra-6.1/README.md), was written the same
evening. It reviews the literature and link budgets more broadly. It treats the
2 s on, 5 s off pattern as current. The measurements here suggest that pattern
is out of date.

## Limits

This was about half an hour of research. The cycle measurements come from
public images, not raw recordings. The December bursts need a second, better
recording. The implementations are possibilities, none is tested here, and
better ones may well exist.

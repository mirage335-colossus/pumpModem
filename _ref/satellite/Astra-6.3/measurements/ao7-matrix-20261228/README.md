# AO-7 Matrix FSK field recordings · 28 December 2026 UTC

**Seven verified key-ups from Cedar Park, Texas. No confirmed downlink
decodes.** The public text `ab3pi` compressed to one 10-bit word, 1004.
All seven [clean reconstructions](reference/) decode locally. The
[SDR recordings](captures/) contain real channel noise, tuning changes
and competing signals. Whether any of them contain our return remains
an open question.

[Replay procedure](replay.md) · [Radio and timing log](runs.tsv) ·
[SDR inventory](streams.tsv) · [Local recordings](station/recordings.tsv) ·
[SHA-256 checksums](SHA256SUMS)

## What to use for weak-signal HF work

| Question | Start with | Evidence and limitations |
|---|---|---|
| Can a weak word survive real 10 m noise? | [West Virginia](captures/WV-01.adpcm) and [Québec](captures/QC-01.adpcm) on the same Mode A passes, [local 29.437 MHz IF](station/midA.pcm), [A2 reference](reference/A2.pcm) | Compare unmodified recordings with controlled injections using identical time windows. No level here establishes an absolute antenna SNR or the presence of a relay. |
| Will the detector invent a message during a fade or a frequency sweep? | [Unsent A3](station/A3.txt), [its wide searches](analysis/failed-channel-control.tsv) and [pre-pass 10 m](captures/NM-01.adpcm) | A3 never keyed. Its best known-word rank was 91 of 1,024, close to the best of 83 for any actual transmission. A high relative rank alone is poor evidence. |
| Does suppression preserve both weak signals and strong onsets? | [A3 audio](station/A-1798463623-before.pcm), B4–B6 and [half-second levels](analysis/station-checks.txt) | Levels repeatedly fell and recovered. Evaluate gain changes, impulsive interference, clipping and erasure handling separately. No cause was established. |
| Can the receiver reject a false identification? | [New Mexico B8](captures/NMw-01.adpcm), [packet timeline](captures/NMw-01.tsv), [Morse results](analysis/id.tsv) | A candidate beat 441 off-time comparisons but its samples arrived before the identifier could have been sent. Apply the causal check in [replay](replay.md#an-impossible-id). |
| Does reception still work on demonstrated links? | [Terrestrial HF calls and interference trials](../../../../interference_distortion-matrixModem/measurements/cedar-park-hf-20261228/README.md) and [AO-73](../ao73-matrix-20261228/README.md) | Use these positive field examples alongside the uncertain AO-7 recordings. A decoder that rejects everything would appear to pass negative tests alone. |

For paired trials, hold the inserted waveform, level, start, offset, fades
and noise samples fixed across receiver versions. Test several offsets and
start phases, including a missing beginning. Keep the original no-injection
case. Report false decisions, word and complete-message recovery, time to
decision, runtime and peak workspace. Include the unsuccessful searches in
the processing budget. Separate known-waveform diagnostics from blind text
recovery. A stronger response after additional searches also creates more
chances for a false match. Use a different site or time interval for holdout
checks. Do not tune a general HF algorithm to a single satellite or SDR.

## Pass record

The estimated station position was near 30.5052° N, 97.8203° W at 240 m.
AB3PI used an IC-7100 over USB, vertical antennas and no external amplifier.
The host reported NTP synchronization, with observed offsets of about +32
and −7 ms at separate checks. These are host clock readings, independent
of USB buffering and the remote audio time estimates. The [track](orbits/CP.orbit)
puts AO-7 above the geometric horizon from 13:00:48 to about 13:22:41 UTC,
peaking at 57.26° at 13:11:46. The predicted path was sunlit during the test.
The 5° crossings were 13:02:19 and 13:21:11. Subtract six hours for CST.

| Run and radio trace | Scheduled DATA UTC | Seconds | Elevation at start | Peak raw Po /255 | SDRs checked |
|---|---|---:|---:|---:|---|
| [B1](station/B1.txt) | 13:03:52.320 | 5.12 | 10.9° | 214 | FW, NY |
| [A1](station/A1.txt) | 13:04:51.200 | 5.12 | 15.2° | 197 | QC, WV |
| [B2](station/B2.txt) | 13:07:01.760 | 30.72 | 26.9° | 204 | FW, NY |
| [A2](station/A2.txt) | 13:08:25.728 | 30.72 | 36.6° | 210 | QC, WV |
| [B3](station/B3.txt) | 13:11:15.712 | 30.72 | 56.4° | 207 | FW, NY, NM, Ntx |
| [A4](station/A4.txt) | 13:14:14.400 | 5.12 | 43.5° | 204 | QC, WV |
| [B8](station/B8.txt) | 13:19:06.240 | 5.12 | 13.2° | 219 | FW, NM, Ntx |

A temporary harness used Data Pump's native satellite, waveform, rig and
receiver libraries. A used **145.887 up / 29.437 down MHz**, non-inverting,
USB-D transmit, nominal 50 W. B used **432.135 up / 145.965 down MHz**,
inverting, LSB-D transmit, nominal 35 W. Receive was USB-D for the channel
checks. Full RF setting 255/255, USB MOD 44/255, playback 120/128 and
Doppler tracking were used. The keyed traces include the separate Morse
ID. Their raw peak readings include that ID and do not measure calibrated
watts, antenna efficiency or satellite output. The 30.72 s waveform carries
six times the energy of a 5.12 s waveform at equal mean power, or 7.78 dB.
This is an energy ratio. The actual profiles, geometry, fades, relay state
and frequency stability differed, so no measured sensitivity gain follows.

The [432.250 MHz equipment check](station/rfcheck.txt) used a direct path.
A3, [B4](station/B4.txt), [B5](station/B5.txt) and [B6](station/B6.txt)
failed the local level check before PTT. [B7](station/B7.txt) stopped
before keying when the operator started the car. [The late IF recording](station/lateB.pcm)
ends with [a USB error](station/if-endings.txt). B8 followed reconnection.
The final requested 10 m receiver profile was unavailable in New Mexico,
so there was no further A transmission. None of these omissions are
failed over-the-air decodes.

## What the observations establish

* The [native replay](analysis/native.tsv) found no DATA in the tested
  windows. Its fine-search radii were about ±146 Hz on A and ±432 Hz on B.
  The wider [diagnostic search](analysis/search.tsv) compared all 1,024
  words. Its offset centers extended to ±9.2 kHz on A4 and ±17.5 kHz on
  B8 across sites. The widest recording and the native fine searches have
  different coverage. Search-center gaps, passband edges, differing station
  clocks, receiver errors and local obstructions all remain plausible
  explanations. A fixed offset, chirp, relay outage or unsuccessful uplink
  cannot be distinguished from these misses alone.
* Keep orbital Doppler, station frequency bias, relay translation and
  short-term drift separate. A bright component about 2.19 kHz high at NM
  also appeared before and after B8. The [slope trials](analysis/drift.tsv)
  did not uniquely identify the test. Test narrow, moving and intermittent
  interference without automatically removing a candidate whose carrier
  is moving. Never apply the NM residual to other stations as calibration.
* Differentiate a tone, a ranked candidate, DATA, five observed quiet
  slots and complete text. QCw ends 19.897 s into the A4 replay and cannot
  supply the full quiet tail. The [local controls](analysis/reference.txt)
  include deliberate synthetic silence. Never pad field samples that way.

## Independent operating evidence

[JE1CVL reported a Mode A CW contact with JM2OOI on 27 December](https://ameblo.jp/je1cvl/entry-12988661396.html)
and high noise on 29 MHz. The [20 December account](https://ameblo.jp/je1cvl/entry-12987985329.html)
describes a roughly ±3 kHz sweep with a fixed uplink. That includes Doppler.
In the [AMSAT feed](https://status.amsat.org/api/v1/reports.php?since=2026-12-27T13%3A25%3A00Z&limit=500)
checked after the test on 28 December, WB0WQS and K9CIS reported A at
01:05 and 01:06 UTC. IK1SOW heard B at 07:27 and 07:31 and did not hear A
at 07:31. No report then available confirmed the mode during our pass.
The feed changes with later submissions.

Relative to the [nominal Mode B frequency sum](https://www.amsat.org/two-way-satellites/ao-7/)
of 578.100 MHz, historical operator pairs imply −2,320 Hz
([AMSAT guide, appendix A](https://www.scribd.com/document/1029864288/AMSAT-Getting-Started-With-Amateur-Satellites-2019-Gould-Smith-WA4SXM)),
+1,100 Hz ([WB4SON](https://wb4son.com/wpblog/?p=1706)) and +1,700 Hz
([2M0SQL](https://gist.github.com/magicbug/a0eaa67b8afa188d400bc482f7fe90f4)).
Treat these as search hypotheses that include station and tuning conventions.
[The spacecraft engineering report, p. 35](https://www.amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf#page=35)
describes load-dependent chirp on B, a separate beacon without that chirp
and weaker average A returns. [An FT4 operator](https://ericaslab.dev/post/ft4_on_sats/)
also heard warble. None measures the offset or load in this experiment.

The primary streams, time and tuning records, controls and compact results
are research evidence for unresolved weak-signal acquisition and false
identification. Keep them together. Temporary conversions, software builds
and live radio controls are unnecessary for storage. Recreate disposable
replay outputs as needed and remove them after comparison.

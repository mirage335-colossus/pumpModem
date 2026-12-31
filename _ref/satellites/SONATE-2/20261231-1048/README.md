# SONATE-2 · Cedar Park · 31 December 2026

**The station received 53 correct strong positions.** The 54-position page
verified offline as unsigned `ab3pi` when one recorded weak choice was
tested at a time. The operating GUI did not deliver a message. A missed
transmit slot and a shifted control also completed the page in separate
trials. The evidence cannot establish reception of the final byte over RF.

This was the 10:48:14–10:54:38 UTC pass on 145.825 MHz, or
04:48:14–04:54:38 CST. Times here are UTC unless labeled. The folder
name gives the first scheduled minute. It is a separate transmission from
[the 29 December experiments](../README.md).

| Evidence | What to inspect |
|---|---|
| [Station and receiver](station/preclose/README.md) | Two matching post-pass reads, the [95 decisions](station/preclose/decisions.tsv), clock and device state, and the segment rollover that explains the final zero |
| [Web receivers](remote/README.md) | Four original OpenWebRX streams from two sites, sample cursors, Doppler commands, meter readings, antenna-site metadata and orbital elements |
| [Every scheduled slot](combine/strong-positions.tsv) | Local and remote strong candidates, the selected byte, USB playback and agreement with the verified page |
| [Combined analysis](combine/README.md) | All 120 strong observations across 79 coordinates, competing values, automatic failures, controls and the two gaps |
| [Reproduce the results](#offline-replay) | Native GUI receiver, raw audio projections, listening copies and SHA-256 checks |

## Lessons for the next pass

* Preserve the receiver's prior segments before shutting down. Record local
  48 kHz audio with UTC sample cursors and real gaps where possible. The
  station kept decisions but had released its field audio by the time of
  inspection. Individual decisions for the last three keys were unavailable.
* Keep a local-only result and characterize each remote configuration using
  off-time controls. All 26 additional strong web coordinates were wrong.
  The six strong IF-derived bytes already belonged to the local set.
* Separate message integrity from RF evidence. Trying many recorded
  alternatives with just one byte missing can admit a chance match. Report
  how the candidates were selected, including failed and shifted trials.
* Compare returns with independent receivers and actual playback. All
  14 middle-gap keys showed playback. The absence of a strong local
  result cannot by itself identify a transmitter timeout. See the
  [timing analysis and operator documentation](combine/README.md#the-two-gaps).

## What was received live and in the initial replays

**The normal GUI decoded 53 strong local positions.** The earlier interpretation of the [displayed zero](station/finished.png) as a whole-pass count was incorrect. The station's [retained decisions](station/preclose/decisions.tsv) cover scheduled slots 1–93, plus two weak pre-transmit decisions. The final status counts only the latest segment. The local [inbox](station/inbox.png) was empty. Neither the strong-only nor the ranked native verification of the preserved decisions recovered the message. See the [pre-close findings](station/preclose/README.md).

The GUI and [95 USB playback bursts](station/slots.tsv) agree. Slot 95 at 10:54:30 was missed. Slot 96 went out at 10:54:34. The USB mixer returned from −12 dB to [−23 dB](station/mixer-after.txt), and the station returned to [live listening](station/listening.png) without another send armed.

The [public gateway reports](station/after.jsonl) include 15 distinct 96-character AB3PI packets through DP0SNX received by NG5P-10 from 10:51:36.521 to 10:52:56.585. Two earlier records are from December 29 and are excluded. Five distinct strong byte decisions from the two IF recordings, after FM demodulation, independently match those reports. This is partial analog recovery. The message needs 54 correct positions. The gateway comparison alone cannot verify a page.

The local GUI matched [all 15 gateway reports](station/preclose/gateway-check.tsv) and [all six strong web IF decisions](station/preclose/web-check.tsv), including position 42. All six overlap the local set. The operator heard many clear replies with some long gaps. Local strong decisions stopped after 10:50:30 and resumed at 10:51:30, consistent with the operator's report. The gateway alone cannot establish the total number of replies. The missed transmission remains unexplained. No local audio was recorded.

The [operator's site report](station/operator.txt) describes an open parking lot with minimal vegetation, relevant buildings more than several hundred metres away, and some fog. Direct attenuation by fog is unlikely to explain the gaps at 145.825 MHz. [ITU-R P.681-11, Annex 1 §2.1](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.681-11-201908-I%21%21PDF-E.pdf#page=4) gives general guidance on fog loss. No path loss was measured here.

### Eight-second excerpts from the listening copies

These are unedited slices of the demodulated IF audio. Start at a low listening level because background FM noise can be loud. Listen around 1.4 s and 5.4 s into each clip. Positions use Data Pump's zero-based page numbering.

| Site and start UTC | Strong positions and decimal byte choices | Exact 96-character gateway matches |
|---|---|---|
| Fort Worth 10:51:30 (`FW-105130Z.wav`) | 42 → 240, 43 → 177 | 43 matches packet 65122. No corresponding public report for 42. |
| Muenster 10:52:22 (`NTX-105222Z.wav`) | 55 → 101, 56 → 244 | Both match packets 65129 and 65130. |
| Fort Worth 10:52:46 (`FW-105246Z.wav`) | 61 → 137, 62 → 78 | Both match packets 65134 and 65135. |

Each full WAV starts at 10:48:14 and covers 384 seconds, including slot 95. Fort Worth has demodulated IF (`FW2-SNif-1.wav`) and server FM (`FW2-SNfm-1.wav`). Muenster has demodulated IF (`NTX3-SNif-1.wav`) and server FM (`NTX3-SNfm-1.wav`). The [checksums](recordings.sha256) cover the original audio, callback maps, WAV files and clips. The [per-packet comparison](replay/comparison.tsv) also includes weak and time-shifted choices, kept separate from the five corroborated strong positions.

### Web-radio receiver checks

All six paths processed all 96 time slots, including the missed transmission. Each had a separate control run on audio 1.10 s later. No control matched a gateway field, and no run delivered a complete message.

| Site and receiver path | Strong | Exact gateway matches among strong | Strong in shifted control |
|---|---:|---:|---:|
| [Fort Worth IF demodulated to FM](replay/FW2-SNif-1.log) | 4 | 3 | 0 |
| [Muenster IF demodulated to FM](replay/NTX3-SNif-1.log) | 2 | 2 | 0 |
| [Fort Worth server NFM](replay/FW2-SNfm-1.log) | 27 | 0 | 40 |
| [Muenster server NFM](replay/NTX3-SNfm-1.log) | 34 | 2 | 47 |
| [Fort Worth GUI IF to USB](ifgui/FW2-SNif-1.log) | 0 | 0 | 0 |
| [Muenster GUI IF to USB](ifgui/NTX3-SNif-1.log) | 0 | 0 | 0 |

The server NFM controls produced even more strong classifications than the scheduled windows. The two Muenster NFM matches duplicate positions 55 and 56. An additional NFM choice at position 60 agreed with the gateway but failed the strong threshold. Keep these separate. A single four-second slot has 256 possible decisions. These comparisons cover only the gateway-reported fields.

## Station

The control operator in an open Cedar Park parking lot reported a vertical 2 m antenna and no external amplifier. The control operator armed Data Pump's normal `build/dev/datapump-gui` on the IC-7100. The GUI used Satellite Tunnel, Live audio, channel 0, packet source AB3PI, path DP0SNX, message `ab3pi`, and Decode live echoes. The other GUI window was displaying the planetarium. Only the station window was observed for radio status. See [the armed window](station/confirmed.png) and [live operation](station/live-start.png).

The 96 four-second slots run from 10:48:14 through the end of the last slot at 10:54:38 (04:48:14–04:54:38 CST). The GUI predicted a 62.3° peak at 10:51:25. This is a half-duplex 145.825 MHz experiment with separate Doppler corrections. The scheduled sender uses FM-D and its Auto setting requests the full nominal 50 W on VHF. Playback is intermittent to leave receive time in each slot. The [paired USB mixer sample](station/playback-setting.txt) records the actual audio setting. No direct RF wattmeter or modulation measurement was available.

The [initial GUI screen](station/initial.png) showed a predicted pass but rejected the draft because of receiver search uncertainty. The fresh [CelesTrak 59112 elements](remote/sonate-2-20261231T000600-OMM.kvn) have epoch 00:06:00.120384. The 10:38 prediction update cleared the receiver uncertainty rejection without changing the eligibility checks. At 10:49:23 systemd reported synchronized time, stratum 2, +5.472 ms offset, 9.522 ms jitter. No manual clock step was applied. The build used revision f2b5be0037a3, with the normal application build and focused pass checks only.

The planning check used a 5 mi radius about 30.5052° N, 97.8203° W,
zero reference height and 0.5 ppm shift uncertainty. This was a planning
point in Cedar Park. The operator did not supply an exact antenna fix.
The station's [OMM](station/preclose/2026-12-31-10_38-OMM.kvn) and
[TLE](station/preclose/2026-12-31-10_38-TLE.tle) are included separately
from the web receivers' orbit tables.

## Recordings and replay

[Original web-radio data](remote/README.md) includes per-connection sample cursors, Doppler commands and recording formats. The regenerated listening copies are 12 kHz mono PCM16. Each site has two views from the same hardware. Treat them as two sites. The IC-7100 capture stream remained in the GUI. [USB activity](station/alsa.tsv) records device state and sample counters, without any local voice or modem audio.

Each initial replay uses its own blank channel-0 production SONATE-2 PageReceiver. A [native adapter](replay/replay.cpp) submits FM audio and UTC to the same consume and finish_pass methods used by the GUI. No expected text, prior positions, station samples or internet packet data enter the detector. Every field searches all byte choices. A strong decision alone can be wrong. Only an integrity-verified page demonstrates full recovery. A separate off-time control observes audio 1.10 seconds later than scheduled, with identical processing.

The IF recordings use a nominal 48 kHz clock and a 12 kHz intermediate frequency. The native projector mixes, filters and FM-demodulates them. NFM streams provide 12 kHz directly. Sample time is estimated separately for each connection from the lower decile of arrival time minus nominal elapsed audio time, less an assumed 180 ms of transport delay. These are callback times, with no GPS sample timestamps. Each 12 kHz discriminator sample is repeated four times for the GUI receiver's 48 kHz input and four-sample averaging. WAV listening copies use one-quarter scale on IF-derived audio and unity on NFM. The receiver uses the float data before WAV conversion. Calibration and RF front ends differ from the IC-7100.

For an additional check of the GUI's passive receiver, [replay_if.cpp](ifgui/replay_if.cpp) sends each raw IF recording through the application's 48 kHz IfAudioProjector. It moves the 12 kHz IF to a 550 Hz USB carrier, then invokes the same PageReceiver with USB input as the GUI's manual wide listener. Each path has fresh state. This extra check excludes the live tracking station's optional alternate carrier search.

[Operator observations](station/operator.txt) give approximate times of audible replies. [SpaceAPRS](https://spaceaprs.com/api/packets?platform=sonate-2&station=AB3PI&limit=100) provides an independent check of individual packet relays. The public gateway's receipt time identifies the candidate four-second slot. After blind replay, [compare.cpp](replay/compare.cpp) generates the exact 96 characters for each logged choice in that slot and tests equality against the corresponding gateway report. A gateway can miss an actual repeat, and network delay can associate a report with the wrong slot. Counts of matching gateway reports are therefore a lower bound on corroboration. A coincident single-byte choice is possible by chance. The time-shift controls provide a baseline.

The station GUI's [service journal](station/GUI-journal.txt) had no entries from 10:48:00 through 10:55:10 UTC. The station service was still active at 10:57:55. A blank journal cannot rule out audio or timing problems. The slot table estimates sample start from USB frame counters at 48 kHz. Only rows with observed playback are present. These estimates are independent of RF start times.

The screens [at arming](station/armed.png), [near peak](station/near-peak.png)
and [after returning to receive](station/restored.png) supplement the per-slot
observations. The numbered PNGs in `station/` are GUI status crops named
HHMMSS UTC. The observer checked the GUI title and process ID before
each 685 × 160 crop at window offset (20, 495), about every four seconds.
It polled the CODEC capture and playback states and playback hardware
pointer from ALSA card 2, device 0, about every 160 ms.
Only the IC-7100 window was sampled. The station retained no local PCM.
The independent [gateway snapshot](combine/public-window.json) keeps all
pass records from the public query, with time bounds and the original
response hash. Unrelated packets outside the pass are excluded. It is
separate from the blind receiver inputs.

## Offline replay

Run from the repository root on Linux with the normal Release Ninja dev
profile, a C++20 compiler, Python 3 and SHA-256 utilities. The app was built
at `f2b5be0037a3d2f866e3fed3aad013b8593203f0`. The
[original program hashes](binaries.sha256) are provenance for that build.
A new binary may differ. The initial build hit a read-only compiler cache
and a retry linked the GUI successfully. The reported result is a
recording check, with no release certification.

```sh
pass=_ref/satellites/SONATE-2/20261231-1048
(cd "$pass" && sha256sum -c SHA256SUMS)
./build.sh
python3 "$pass/reproduce.py" decisions
python3 "$pass/reproduce.py" audio --wav-dir local-evidence/sonate-listening-20261231
python3 "$pass/reproduce.py" full
```

The [driver](reproduce.py) uses the test link rule from the existing
`build/dev` Ninja graph. It compiles only the research adapters in temporary
storage. It neither starts the GUI nor contacts a radio or network. The
[session](../../../../src/gui/tunnel/session.cpp) and these replays use
[the same native receiver](../../../../src/tunnel/sonate_receiver.cpp).
No local-evidence input is required. Use a new output directory for WAVs.

* `decisions` tests the captured choices, including the shifted controls,
  against the saved [merge](combine/merge.log), [verification](combine/review.log)
  and candidate tables. No WAV or new acquisition is involved.
* `audio` runs [project.cpp](replay/project.cpp) on the four original streams
  and compares the [float hashes](replay/projected.sha256), timings and
  [seven WAV hashes](recordings.sha256). For each source, the projector
  uses 1798714094 to 1798714478 UTC and a 0.18 s transport estimate.
  [listen.cpp](replay/listen.cpp) uses the application's PCM16 writer.
  The 8-second excerpts begin at offsets 196, 248 and 272 seconds.
* `full` also processes the six receiver paths at their scheduled times
  and 1.10 s late. It checks blank history, the 53 saved local choices
  as prior observations and isolated missing-slot trials. It compares
  36 output logs, then repeats the decision and timing checks, including
  the local chronological replay. All checks use exact recorded outputs.
  Differences on other compilers or app revisions require inspection.
  Only the source and cursor path prefixes in regenerated projector
  maps are machine-specific. Byte-identical prior and blank-history logs
  share a single stored copy. The shorter `.ear` snapshots document a
  32 s in-pass check with their own timing estimates.

### Independent gateway check

After the receiver logs have been frozen, compare the 15 recorded gateway
fields against each of the 12 scheduled and shifted logs. This additional
check reproduces all 180 rows of [comparison.tsv](replay/comparison.tsv).
Run in Bash from the repository root with the same dev build.

```bash
pass=_ref/satellites/SONATE-2/20261231-1048
scratch=$(mktemp -d)
(
    cd "$pass" || exit 1
    python3 -B -c 'import sys, reproduce as r
r.compile_tools(["replay/compare.cpp"], r.ROOT / "build/dev", r.Path(sys.argv[1]))' "$scratch" || exit 1
    "$scratch/compare" replay/{FW2,NTX3}-SN{fm,if}-1.log \
        replay/{FW2,NTX3}-SN{fm,if}-1.control.log \
        ifgui/{FW2,NTX3}-SNif-1.log ifgui/{FW2,NTX3}-SNif-1.control.log \
        < station/relay-fields.tsv > "$scratch/comparison.tsv" || exit 1
    cmp "$scratch/comparison.tsv" replay/comparison.tsv
)
```

## Retention and verification

The [recording manifest](recordings.sha256) retains hashes of the original
samples and packet maps as well as the generated listening copies. Use
[SHA256SUMS](SHA256SUMS) to check the repository files themselves. The
original signals, acquisition data and controls are retained for research
on automatic recovery and false positives. Redundant working ZIP files,
temporary binaries, float projections and generated WAVs are unnecessary
once the hashes and native replay have been checked. Preserve the original
field evidence and causal limits with any later results.

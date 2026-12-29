# SO-131 · 29 December 2026, morning pass at Cedar Park

**Historical plan.** See the [field record and recordings](field/README.md)
for what happened after authorization. The original rehearsal used no live
equipment. The one-pass commands below have expired. The operator authorized
a new short slot, C, after A was interrupted. Neither B nor R was used.
For the later successful replay of C use the [current file-only tests](../README.md#replaying-the-receiver).
The original field report and checksums preserve the result at the time.

The [AMSAT GP feed](https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn)
provided [these elements](SO-131.kvn) for 101101 at 11:59 UTC.
The repository SGP4 prediction for 30.5052° N, 97.8203° W, 240 m puts the
horizon crossings at 10:50:59 and 11:02:31 CST and the 71° peak at 10:56:46.
The [rehearsal record](rehearsal.txt) gives UTC windows, hashes, clock check
and **synthetic** results. The kit uses the Matrix implementation at
`e397705f`. It changes no general modem defaults.

## Capture provenance

**Station audio.** The [first local read](field/station/live-rx-check.log)
timed out. After explicitly starting the nonblocking capture, the
[receive-only check](field/station/live-rx-2.log) at 16:43:53 UTC recorded
[five seconds of local IC-7100 audio](precheck.before.s16). The station
used the predicted trial A dial for this check, well before A. This is
an audio input and activity-check fixture. It contains no scheduled test
transmission. The [A](field/station/A.before.s16) and
[C](field/station/C.before.s16) pre-transmission listens are separate files.
All three are headerless signed little-endian 16-bit mono PCM at 48 ksample/s,
240,000 samples each.

To check the recorder, skip the first 28,800 samples and use 44 disjoint
4,800-sample blocks. Compute RMS in raw sample units for each block.
Accumulate rectangular-window power by frequency across the blocks,
then examine bins 35 through 269 at 10 Hz spacing. The logged contrast
uses the largest power divided by element 115 of the sorted 235 powers
(zero based), expressed in dB. The precheck reproduced RMS 510.690482 to
1156.866971, a 1,350 Hz peak and 2.943306 dB contrast. This verifies the
file against the log. It cannot measure transmitted power or certify
that a later opening is clear.

**Remote recording.** The [A](field/station/A-identities.txt) and
[C](field/station/C-identities.txt) identities name the historical helpers.
The recorder used OpenWebRX USB, 90–4800 Hz, at 12 ksample/s. It interpolated
range rate 400 ms ahead, subtracted 2,400 Hz from the predicted downlink,
rounded to the nearest Hz and retuned for a change of at least 170 Hz.
Packet times are host arrivals. The recorder removed the channel byte
before appending ADPCM and reporting cumulative bytes. The dial sidecar
records **requests**. The [analysis](field/README.md#reproduction-and-retention)
models the packet and retune delays separately.

The [AR-01 log](field/captures/AR-01.log) ends on a profile change.
The station checked audio and packet-file freshness within four seconds,
so it could continue transmitting briefly after a stop at the receiver.
Use explicit end-of-capture notification when designing another live test.
The new [AR-02 segment](field/captures/AR-02.log) started at byte zero.
Keep it separate from AR-01. The one-pass helpers and command examples
below document an expired setup. The maintained replay reads the recorded
files without invoking those helpers.

## Trials

The first objective is an exact short decode with the current inverse. The
second is to detect any worsening within sustained DATA while the control
operator and an independent receive site can still observe the return.
Use the SO-131 public Amateur schedule, FEC 0, 16 tones spaced 62.5 Hz,
word 1004 (`ab3pi`), then 0.20 s separation and CW AB3PI. Retain the actual
interleaved tone order. Use only the following UTC openings.

| Trial | CST start | UTC start | DATA | First UTC ordinal | End of ID, UTC |
|---|---|---|---|---:|---|
| A, primary | 10:54:24.512 | 16:54:24.512 | 1 word, 128 × 160 ms, depth 2 | 878204719 | 16:54:48.975 |
| B, conditional | 10:57:12.448 | 16:57:12.448 | 10 words, 1920 × 32 ms, depth 5 | 878204801 | 16:58:17.871 |
| R, reserve | 10:55:28.000 | 16:55:28.000 | 1 word, same geometry as A | 878204750 | 16:55:52.463 |

Use R only if A never keyed or attempted to key. Skip B if R is used.
Consider B only after a successful A, with an active recording, a clear
channel and renewed operator go-ahead. Skip any missed slot. No automatic
retry. Allow the receiver to record the entire quiet tail.

## Working kit and later supervised operation

From the repository root, `cd local-evidence/so131-20261229-1652`.
`bash preflight` is offline. It checks the manifests, mock OpenWebRX
configuration, timing and refusal cases, tone estimator, regenerated PCM
and memory-only radio cancellation and restore. The working files are local
to this station. Preserve the kit through analysis of this pass.

**Only after later authorization** check `timedatectl timesync-status`,
run `bash refresh` before opening any recorder, review visibility and the
slot plan, then run `bash preflight`. Recheck operator availability, actual
relay mode, band occupancy, station and recorder permissions. In preparation,
only public status metadata at [NG5P, Arkansas](https://owrxp.ng5p.com/status.json)
and [Wellsburg, West Virginia](https://laurelnhardy.ddns.net:8073/status.json)
showed suitable profiles among the checked sites. Verify the profiles again.
Arkansas has the better geometry for both trials. West Virginia is a useful
independent observation for A and is low by B.

1. Run `node capture.cjs --record AR` and, if available, separately
   `node capture.cjs --record WV`. Earliest invocation is 16:35:25 UTC.
   Capture runs 16:50:25–17:03:20 UTC. Check live growth of the audio,
   packet times and dial logs. Use the current segment name for each trial.
   Never stitch across reconnects. Do not displace another listener.
2. With the operator present, target 45 seconds before each opening.
   The station accepts a request only 150 to 19 seconds before the listed
   whole second. For example, with a verified live AR-01 recording and
   approval for A, use the following once, from the kit directory.

   ```bash
   set -o pipefail
   SO131_OPERATOR=AB3PI-present-A SO131_RECORDING=AR-01 ./station --operator-authorized A 2>&1 | tee captures/A.station.log
   ```

   Replace the segment and all three trial labels as appropriate. This is
   the **live** command. The instrument checks UTC, recording freshness,
   paired USB, local channel audio and settings. It uses split USB-D,
   Doppler tracking on 145.925/436.888 MHz, RF 255/255, MOD 44 and paired
   PCM −8 dB, as planned for this station. Configured power is no measurement
   of radiated power. Monitor throughout, interrupt on trouble, use the
   operator's hardware stop as needed, and verify unkey and release.
3. Once the full physical tail is recorded, run `bash sensitivity AR-01 A`
   with the corresponding segment and trial for each site. Keep original
   audio, packet and dial sidecars, recorder and station logs, exact orbit,
   transmitted reference, checksums and results together in the repository.
   Retire temporary binaries and duplicate synthetic outputs after analysis.

## Scoring and interpretation

Require every expected UTC address and payload, no wrong words, jumps or
gaps, five observed quiet intervals and receiver completion. Score the
unmodified recording first. The replay keeps two seconds of pre-roll and
uses the same initial frequency offset in recentering and IF acquisition.
If clean decoding fails, stop the noise ladder and diagnose acquisition,
coverage and the actual return. Missing data cannot count as quiet.

On success, inject complex Gaussian noise **before IF acquisition** at
0, 6, 12, 18 and 24 dB relative to the recorded complex RMS measured from
−2.0 to −0.5 s. Zero means equal added RMS. Reuse seeds 131 and 132 at each
level. Stop at the first 0/2 or ten added-noise runs per segment and trial.
Report exact counts, including mixed results. This screens margin conditional
on this recording and AGC. It cannot measure absolute dBm sensitivity or a
population decode threshold.

The independent tone analysis uses the saved input IQ and known schedule
only after recording. Fit timing and a shared frequency offset from the
first part, then compare early, middle and late frequencies within holds,
absolute midpoint errors, sweep, reliable coverage and modeled clipping.
Inspect changes across the halves of B for sustained drift and compare sites
where possible. Different interleaving, hold times, Doppler, fading and
retuning preclude assigning an A/B difference to duration alone. A successful
decode with margin supports practical compensation under those conditions.
Residual sweeps still matter even if every word decodes.

For the file-only rehearsal the simulated Arkansas stream had a −1250 Hz
offset, moving downlink, retunes, noise, packet delay and ID energy. Both
baseline trials passed. A also passed a +3 dB added-noise check and failed
the +48 dB negative control. The fitted offsets were −1249.865 and
−1250.135 Hz. These checks exercise the analysis, leaving the actual
spacecraft response and live receiver margin for the pass.

The synthetic inputs have their own directory. To repeat the rehearsal
from the kit before changing the orbit, use the following offline commands.

```bash
(cd rehearsal && ./signal && REPLAY_SAVE=A ../replay AR-03 A && REPLAY_SAVE=B ../replay AR-03 B)
./drift A rehearsal/A
./drift B rehearsal/B
(cd rehearsal && ../replay AR-03 A 3 131)
(cd rehearsal && ../replay AR-03 A 48 131)  # expected decode failure
```

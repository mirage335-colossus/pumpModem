# Fort Worth carrier-centering diagnostic

**Question.** Did false coarse steering alone account for the missed 80-look word in this excerpt? Test whether replacing coarse acquisition with either the independently measured mean carrier trajectory or the public catalog prior suffices to recover the word. These diagnostic settings bypass the normal WideIF scout. The first uses post-pass knowledge.

The original [early Fort Worth receipt](../early/results/FW-raw.log) spans 03:50:40 to 03:56:19 UTC. It includes DATA and approximately 15 seconds afterward, ending before the qualified local pass boundary. It can test DATA admission only. There is no valid end-of-message inference from this EOF. The measured carrier comes from the two parity estimates in the [field fit](../analysis/FW-fit.txt). At 30, 90, 150 and 210 seconds after opening the averages are −1954, −1934, −1922 and −1904 Hz. Interpolate linearly between them and extend the first and last slopes through the outer edges. The catalog-only arm uses the nominal −1700 Hz prior without any fitted offset.

Both scripts replace only tuning metadata. They adjust the record's requested and applied center together, preserve Doppler and add the corresponding slope in the fitted arm. In both, equal IF bounds and zero residual prior disable the scout via `CaptureConverter::process` in `src/matrix/audio.cpp`. Recorded float PCM, UTC map, six-profile manifest, public key and CPU harness are identical. No time correction was applied. The harness exercises the one public 80-look profile with two workers. It checks address and payload **after** decisions. Current available workspace varies by process, as recorded in the logs. Neither arm measures throughput or tests the graphical application.

## Reproduction

From the repository root, set `S` to a writable scratch copy of the study containing the rebuilt replay and harness tools. Set `JO97_WEB` to the restored web directory. The prefix and diagnostic output directories must be new.

```sh
export JO97_WORK="$S/early"
bash "$S/replay/prepare.sh" FW "$JO97_WEB/central/FW-JO97-1.s16" 1798861840 1798862179 1798862188 raw
raw="$S/early/trials/FW-raw"
JO97_ALL=0 bash "$S/harness/check.sh" "$raw" 0 0 0 word 878350546 1004
bash "$S/explain/known-center.sh" "$raw" "$S/harness" "$S/explain/oracle"
bash "$S/explain/catalog-prior.sh" "$raw" "$S/harness" "$S/explain/catalog"
```

Run each line independently. An exit of 1 with a scored miss is expected if the specified DATA word was not recovered. See [source and host](provenance.txt), [fitted arm](known-center.log) and [catalog arm](catalog-prior.log). The logs include PCM, public metadata and executable hashes.

## Result

| Centering | Maximum | Cutoff | Interrupted candidate | Interrupted cutoff | DATA | Exit |
|---|---:|---:|---:|---:|---:|---:|
| Original scout | 5.47072 | 8.94615 | 4.98774 | 9.93562 | 0 | 1 |
| Fitted track, scout disabled | 6.29656 | 8.94615 | 5.06431 | 9.93562 | 0 | 1 |
| Catalog prior, scout disabled | 6.06937 | 8.94615 | 5.40660 | 9.93562 | 0 | 1 |

All three had zero reported gaps and scored through sample 2,703,172 of 2,711,784. None admitted an interrupted candidate. These are detector maxima, without assurance that the maximizing candidates used the expected address. They are neither SNR values nor statistical thresholds for other observations.

Neither tested replacement recovered the word. Suppressing coarse changes or replacing them with these minute means was insufficient. This test leaves residual motion within each minute, timing, interference and downstream evidence quality unresolved. A useful discriminator would be comparing the correct-address per-tone likelihoods with a successful Virginia decode before and after the same scoring and rejection steps. Do not use that address or the known message as an acquisition hint in a blind replay.

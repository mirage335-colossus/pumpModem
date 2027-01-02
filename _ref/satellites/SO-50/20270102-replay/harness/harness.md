# Native SO-50 saved-pass replay

The [source patch](test_matrix_capture_replay_so50.patch) adapts
`tests/test_matrix_capture_replay.cpp` in a private working directory.
The physical audio stubs reject any attempt to open the station.
The public GUI [saved-pass loader](../../../../../src/gui/matrix/saved_pass.hpp)
opens the supplied capture, including its original sample timestamps and
tuning segments. Before decoding, the diagnostic compares all four
recorded profiles with the [production Auto planner](../../../../../src/gui/matrix/satellite_link.cpp)
for SO-50. It gives [native listen](../../../../../src/matrix/audio.cpp)
the public Amateur key, the first calendar and all three alternatives.
It routes receiver receipts and gaps through
[GUI MessageHistory](../../../../../src/gui/matrix/message_history.hpp).

## Public receiver settings

All four profiles are scheduled SO-50, FEC 0, 145848350 Hz RF shift,
1650 Hz center, 8 kHz IQ, compact FM and five quiet slots. Timing,
tuning and the 48 kHz real PCM come from the capture. The current nominal
uplink is 145.850 MHz. The actual downlink recording contains the
analog repeater and receiver impairments of that historical event.

| Calendar | Word seconds | Looks | Copies | Blind depth | Sparse UTC |
|---:|---:|---:|---:|---:|---|
| 0 | 20.480 | 2 | 20 | 5 | No |
| 1 | 5.120 | 1 | 5 | 5 | No |
| 2 | 147.456 | 4 | 72 | 1 | Yes |
| 3 | 12.288 | 2 | 6 | 1 | Yes |

The diagnostic fixes two CPU workers, default workspace policy and
enabled detector and tone histories. It uses the ordinary satellite
acquisition and calendar search. No offset fit, known tone, expected
address, start sample or payload steers the receiver. The earliest
scheduled opening does determine where the separate conversion utility
cuts the **recorded excerpt**. These are 24 s lead tests. Varying capture
lead or callback alignment can change reception. Actual desktop replay is
a separate check of GUI behavior and executable identity.

## Check contracts

- `word` checks exactly one DATA receipt, the supplied ordinal and value,
  a passing score, and five successive quiet observations at ten-address
  steps, with closure on the fifth. It also checks an intact GUI closure
  and the public text `ab3pi`. All positive tests use the known 20.48 s
  transmitted format. The receiver considers all four calendars regardless
  of that expectation.
- `none` requires zero DATA and zero closures. Both contracts reject input
  gaps. Failure to recover an expected word and unexpected recovery in
  a negative control both produce exit 1. Inspect the receipt and SUMMARY
  lines before interpreting any exit. A failed setup produces no summary.
- A native receipt code of 0 denotes DATA, 1 quiet, 2 uncertain and 3
  closed. `quiet_slots` includes a scored closing slot. An explicit
  pass-end closure remains separate. EOF supplies no added quiet.
  `gui_complete` counts closures accepted by GUI message history.
  `gui_pending` identifies an open valid episode. `wrong_address` and
  `wrong_word` count mismatches in **emitted** DATA. Zero mismatches
  on an empty receive stream do not establish success.
- `score` and `cutoff_data` are DATA statistics. `maximum` retains
  the largest reported diagnostic energy maximum over all updates and
  `cutoff` the associated threshold. Neither statistic measures dB.
  `interrupted` reports the presence of an interrupted search, which can
  be rejected. A scout offset or a peak without DATA is insufficient.
- The +60 s check moves recorded UTC and segment end times together.
  It leaves PCM, dial and Doppler trajectory unchanged. Noise trials use
  externally materialized paired captures. The harness adds no noise.

## Reproduce

Use the repository root, a matching development build and the same
third-party headers and library cache. The [input fingerprints](inputs.sha256)
and [products](products.sha256) identify the historical build.
Different compiler versions and paths can affect binary hashes.
First regenerate the fixtures using the study's conversion and
paired-noise procedures. Set `study` to the directory containing this
harness, and `fixtures` to the directory containing the prepared trials.
The following commands keep builds and regenerated logs outside the archive.

```bash
set -euo pipefail
sha256sum -c "$study/harness/inputs.sha256"
mkdir -p local-evidence
run=$(mktemp -d "$PWD/local-evidence/so50-native-XXXXXXXX")
cp -R "$study/harness" "$run/"
h="$run/harness"
bash "$h/build.sh"
(cd "$h" && sha256sum -c products.sha256)
"$h/test_matrix_capture_replay_so50"
bash "$h/replay.sh" "$fixtures" "$run/results"
python3 "$h/verify.py" "$fixtures" "$run/results"
```

The no-argument executable runs the original transport checks. The
[case list](cases.tsv) fixes all expected results before each respective
run. The [runner](replay.sh) retains recorded failures and continues
through the remaining rows. For a single diagnostic, use a new result
label and the [same scorer](score.sh).

```bash
SO50_RESULTS="$run/single" bash "$h/score.sh" AR-1807A-raw \
  "$fixtures/AR-1807A-raw" word 878207044 1004
```

[The table generator](summarize.py) only parses receipts. The [consistency check](verify.py) verifies fixture identity, input continuity, scheduling and outcome reporting for this archived set. It preserves expected-word misses as recorded exit 1 outcomes. Compare all three
input hashes, emitted addresses, payloads, quiet and completion decisions.
Backlog, memory and elapsed time can vary with host load. These offline
trials give no real-time hardware qualification.

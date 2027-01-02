# Reproduce the January 2 ISS FM study offline

Use a Bash shell at the Data Pump repository root. No step needs a
transceiver or SDR connection. The web recordings, timestamps, full-size
screenshots, small C++ probes and derived tables are retained to test
weak-signal recovery, timing and alternative receiver designs. Regenerate
the large floating-point samples and private binaries in scratch space.
Remove those copies after comparison. Keep the originals and failed trials.

## Inputs and build

Use the Linux development configuration from the [build guide](../../../../docs/building.md)
with the native libraries and Vulkan link dependencies available in
`build/dev`. The [station](station/binary.txt) and [desktop](desktop/README.md)
used the same executable. Its embedded source revision was `94826f1ca97c`
with a modified tree. That revision alone cannot reproduce the binary.
The exact GUI remains a local artifact. The diagnostic links the native
libraries identified at the time of analysis and never keys a radio.
A later build can test the same recordings. Report any differences from
the source, library and executable checksums before interpreting it as
a replication.

```bash
set -euo pipefail
study="$PWD/_ref/satellites/ISS/20270102-0419"
(cd "$study" && sha256sum -c --quiet SHA256SUMS)
sha256sum -c "$study/replay/inputs-from-repository.sha256"
sha256sum -c "$study/harness/inputs.sha256"
mkdir -p local-evidence
run=$(mktemp -d "$PWD/local-evidence/iss-audit.XXXXXXXX")
cp -a "$study"/{harness,replay,injection,demod,fixture.sh,score.sh,early.sh,slices.txt} "$run/"
export ISS_WEB="$study/web" ISS_GEOMETRY="$study/geometry" ISS_WORK="$run"
(cd "$run/replay" && sha256sum -c tools.sha256)
bash "$run/replay/build.sh"
bash "$run/replay/check_plan.sh" | cmp - "$run/replay/session.txt"
bash "$run/replay/check_inputs.sh"
bash "$run/harness/build.sh"
(cd "$run/harness" && sha256sum -c products.sha256)
```

The [converter](replay/README.md) uses the [two fixed public calendars](replay/session.txt)
and the predicted motion for each recorder. The 20.48 s window uses 20
copies and two looks. The other Auto window lasts 5.12 s. Both are tested
against the GUI planner for every regenerated input. The first percentile
of packet arrival minus audio duration fixes the clock origin independently
for each prefix. The archived North Texas early and full cuts start 49
source frames apart. The first, interrupted North Texas segment is used
only for [pre-pass checks](replay/prepass-raw.log). The Oregon ten-second
controls in [check](replay/check/) use the site, source and three times
on each log's first line.

## Regenerate and score the original DATA window

A raw fixture retains the received samples. The `0` variant projects them
through the measured IF magnitude response at a moving dial, with no
deliberate displacement. The [slice list](slices.txt) fixes intervals
before scoring. The [harness](harness/harness.md) treats the expected
ordinal and value as postconditions. A name like `word` therefore makes
the missing recovery visible as exit 1. A failed setup or malformed
result must still fail the reproduction.

```bash
for site in Ntx OR OR2
do
    "$run/fixture.sh" "$site" raw
    cmp "$run/receipts/$site-raw.log" "$study/receipts/$site-raw.log"
done
for site in Ntx OR
do
    "$run/fixture.sh" "$site" 0
    cmp "$run/receipts/$site-0.log" "$study/receipts/$site-0.log"
done
check_miss() {
    local log=$1
    shift
    local rc=0
    "$@" || rc=$?
    test "$rc" = 1
    grep -Fx 'ISS FM replay did not recover exactly one DATA word' "$log"
    grep -E '^SUMMARY .*DATA=0 complete=0 .*gui_pending=0 ' "$log"
}
unset ISS_ALL
check_miss "$run/early/results/Ntx-raw.log" "$run/early.sh" Ntx
export ISS_ALL=1
for name in Ntx-raw Ntx-0
do
    check_miss "$run/results/$name.log" "$run/score.sh" "$name" "$name" word
done
for name in OR-raw OR2-raw
do
    "$run/score.sh" "$name" "$name" none
done
"$run/score.sh" Ntx-raw-UTC60 Ntx-raw none 0 60
python3 _ref/satellites/JO-97/20270102-0340/read_trials.py "$study" | cmp - "$study/trials.tsv"
```

Compare the [six original summaries](trials.tsv) with the new log fields.
Execution time, workspace and backlog depend on the machine. The table
reducer checks the archived payload, expected UTC, presence or absence of
DATA and result status as well as input identities. Keep the single-calendar
pilot separate from full Auto. The two Oregon cuts include their predicted
pass ends and continue afterwards. Each reported one discontinuity.
In [audio.cpp](../../../../src/matrix/audio.cpp) the end marker drains IF,
finishes the pass and breaks tuning. Continuing after the boundary queues
a discontinuity. The input metadata has no marked breaks inside DATA.

## Independent cross-checks

* [Station timing and displays](station/README.md) and [local observations](station/field-notes.md)
  anchor UTC, antenna context and the limits on voice observations.
  The [geometry guide](geometry/README.md) reproduces all sites and the
  WideIF allowance. Supply the archive path for `study`.
* [Carrier survey](carrier/README.md) and [pattern analysis](analysis/method.md)
  use different estimators. Use the full raw fixtures for the former and
  `ISS_EARLY="$run/early/trials/Ntx-raw"` for the latter's PCM check. The
  pattern ranking knows the opening. It cannot certify a receiver decision.
* [Clock and mixer diagnostics](diagnosis/README.md) and [alternative
  demodulations](demod/README.md) use the early fixture. These tests
  preserve failures. No adjustment is carried into the real desktop input.
* [Synthetic controls](injection/README.md) must use a separate output
  directory for the earlier Oregon background. In that guide use
  `study="$run"`, `web="$ISS_WEB"` and keep `ISS_GEOMETRY` pointing to the
  archive. The matched comparison uses a common pad applied to both
  signal and background. See [desktop evidence](desktop/README.md) for
  how to verify the results in the ordinary, isolated GUI.

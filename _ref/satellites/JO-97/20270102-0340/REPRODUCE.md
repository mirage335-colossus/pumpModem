# Reproducing the JO-97 field study offline

Start at the repository root in Bash. These steps use archived audio,
packet clocks and orbit data. No transmission, radio connection, web
radio session or clock adjustment is required. Keep the source study
read-only and use a new scratch directory. The [web guide](web/README.md)
explains the split Fort Worth PCM and reconnects.

## Check the original evidence

```sh
set -euo pipefail
study="$PWD/_ref/satellites/JO-97/20270102-0340"
python3 "$study/read_trials.py" "$study" | cmp - "$study/trials.tsv"
python3 "$study/web/inventory.py" | cmp - "$study/web/packets.tsv"
(cd "$study/station" && python3 check.py | diff -u playback-check.txt - &&
    python3 dials.py | diff -u dials.tsv -)
(cd "$study/replay" && sha256sum -c tools.sha256)
(cd "$study/desktop" && sed -E 's|^([[:xdigit:]]{64}  ).*/|\1|' evidence.sha256 | sha256sum -c -)
sha256sum -c "$study/if-snr/inputs-from-repository.sha256"
for manifest in replay/inputs-from-repository.sha256 harness/inputs.sha256; do
    if ! sha256sum -c "$study/$manifest"; then
        printf 'Snapshot differs from %s. Review the failed paths before attributing a rerun.\n' "$manifest" >&2
    fi
done
```

The first check parses the saved logs, verifies each decision, exit
and fixture digest and reproduces the [20-row table](trials.tsv).
It does not rerun a decoder. See [geometry](geometry/README.md#reproduction)
to regenerate the site tables from the two stored element sets.

**Two build snapshots are represented.** The harness input list records
`src/gui/matrix/controller.cpp` at `797d19ba…` (the content at
`b31c3280`) and `libdatapump_gui_application.a` at `09673ecb…`. The
[converter input list](replay/inputs-from-repository.sha256) records
the controller at `f34a515d…`. The integration-time comparison matched
the latter and found the GUI library at `37d75889…`, giving two
mismatches against the harness list. Local modification times in UTC
place the planner and replay checker builds at 03:47:55–56, the harness
input list at 03:49:16, the controller edit at 03:50:04, the converter
input list at 03:50:09 and the GUI library at 03:53:12. The controller change
concerned virtual Matrix Acoustic input. No satellite-path difference
was identified, but these are distinct snapshots. Keep both records.
Treat any build with different hashes as a new comparison. The four
[ordinary GUI inputs](desktop/inputs.sha256) independently identify
the same locked station executable.

## Restore sources and build the offline tools

The study used Linux, GNU coreutils, patch, Python 3.10 or later,
GCC/libstdc++ 14.2, the project's development libraries and Vulkan
dependency cache. The tone analysis also uses the FFTW single-precision
runtime. Use compatible `build/dev` artifacts. These checks are tied to
the [source hashes](harness/inputs.sha256) and [original products](harness/products.sha256).
The radio operator's binary reported a modified tree. A rebuilt
executable requires its own provenance.

```sh
mkdir -p local-evidence
scratch=$(mktemp -d "$PWD/local-evidence/jo97-check.XXXXXXXX")
run="$scratch/JO-97/20270102-0340"
mkdir -p "$run"
export JO97_WEB="$scratch/web" JO97_GEOMETRY="$study/geometry"
export JO97_IF_WORK="$scratch/if-tools"
bash "$study/web/restore.sh" "$JO97_WEB"
cp -R "$study"/{replay,harness,coherence,fixture.sh,score.sh,slices.txt} "$run/"
bash "$run/replay/build.sh"
bash "$run/replay/check_plan.sh" | cmp - "$run/replay/session.txt"
bash "$run/harness/build.sh"
export JO97_ALL=0
```

Keep `JO97_WEB` pointing to the restored tree. The central PCM must
be reassembled before running the numerical tools. The [public session](replay/session.txt)
comes from the six Auto calendars. The [native checker](harness/harness.md)
isolates the 80-look calendar for the table below. The archived ordinary
desktop replays use the full manifest.

## Recreate the exact fixtures

Each directory is written once. For a repeat, choose fresh scratch.
The [final cutoffs](slices.txt) shorten Muenster after a band change.
Its [original cutoff](receipts/Ntx-original-cut.log), [Indiana](receipts/IN-raw.log)
and [New Mexico](receipts/NM2-raw.log) did not reach the requested
packet time. Those conversion failures contributed no receiver row.
The separate late New Mexico analysis uses its own packet clock.

```sh
export JO97_WORK="$run"
for site in FL FW Ntx VA WV; do
    bash "$run/fixture.sh" "$site" raw
done
for shift in 0 -650 4350 -1620 5350; do
    bash "$run/fixture.sh" VA "$shift"
done
T="$run/trials"
for n in 10 20; do
    bash "$study/if-snr/noise.sh" "$T/VA-raw" "$T/VA-raw-n$n" ".$n" .25 \
        >"$run/receipts/VA-raw-n$n.log"
done
va="$JO97_WEB/east/JO97-20270102-VA-1.adpcm"
export JO97_WORK="$run/early"
mkdir -p "$JO97_WORK/receipts"
for variant in raw 0 -1620 5350; do
    bash "$run/replay/prepare.sh" VA "$va" 1798861840 1798862179 1798862188 "$variant" \
        >"$JO97_WORK/receipts/VA-$variant.log"
done
bash "$run/replay/prepare.sh" FW "$JO97_WEB/central/FW-JO97-1.s16" \
    1798861840 1798862179 1798862188 raw >"$JO97_WORK/receipts/FW-raw.log"
unset JO97_WORK
```

Early and full Virginia prefixes begin at different source frames
(16,296,404 and 16,296,333). The longer packet clock estimate moved
1.5 ms. Early added noise enters the harness directly. The full
noise fixtures instead contain the recorded signal plus Gaussian
noise, scaled together by 0.25. They use seed 44909. The full RMS
0.10 fixture was measured but has no row in the original native table.
Only the full RMS 0.20 variant was used in the ordinary GUI.

## Recheck the native results

All maxima below use cutoff **8.94615**. Each row links directly to
its receiver output. The expected-positive misses retain exit 1. The
one expected-negative case retains exit 0. A miss is the maximum
observed statistic and may refer to another candidate.

| Recording or control | Maximum | Result |
| --- | ---: | --- |
| [Early Fort Worth](early/results/FW-raw.log) | 5.471 | Miss |
| [Early Virginia IF −1620](early/results/VA--1620.log) | 5.888 | Miss |
| [Early Virginia IF 0](early/results/VA-0.log) | 6.065 | Miss |
| [Early Virginia IF +5350](early/results/VA-5350.log) | 5.159 | Miss |
| [Early Virginia RMS 0.10](early/results/VA-raw-n10.log) | 9.860 | DATA pending |
| [Early Virginia RMS 0.20](early/results/VA-raw-n20.log) | 9.085 | DATA pending |
| [Early Virginia RMS 0.40](early/results/VA-raw-n40.log) | 8.116 | Miss |
| [Early Virginia original](early/results/VA-raw.log) | 10.434 | DATA pending |
| [Naples](results/FL-raw.log) | 5.629 | Miss |
| [Fort Worth](results/FW-raw.log) | 5.930 | Miss |
| [Muenster, shortened](results/Ntx-raw.log) | 5.422 | Miss |
| [Virginia IF −1620](results/VA--1620.log) | 6.291 | Miss |
| [Virginia IF −650](results/VA--650.log) | 5.299 | Miss |
| [Virginia IF 0](results/VA-0.log) | 5.757 | Miss |
| [Virginia IF +4350](results/VA-4350.log) | 5.376 | Miss |
| [Virginia IF +5350](results/VA-5350.log) | 5.101 | Miss |
| [Virginia UTC +60 s](results/VA-raw-UTC60.log) | 5.321 | Correct rejection |
| [Virginia RMS 0.20](results/VA-raw-n20.log) | 9.032 | Complete |
| [Virginia original](results/VA-raw.log) | 10.067 | Complete |
| [Wellsburg](results/WV-raw.log) | 5.387 | Miss |

The IF numbers are **added RF shifts in Hz** before the modeled filter.
The receiver mixer override in `trials.tsv` remains zero. Each valid
DATA decision must pass cutoff and match ordinal 878350546 and payload
1004. All five such decisions in this table used the same transmitted
word. For the full native sweep, use the following sequential loop.

```sh
while IFS=$'\t' read -r path input count mixer clock noise expect wanted rest; do
    [[ $path != record ]] || continue
    [[ $count = 1 ]]
    root="$run"
    [[ $path != early/* ]] || root="$run/early"
    label=$(basename "$path" .log)
    status=0
    JO97_WORK="$root" JO97_ALL=0 bash "$run/score.sh" \
        "$label" "$input" "$expect" "$mixer" "$clock" "$noise" || status=$?
    [[ $status = "$wanted" && -s "$run/$path" ]]
done < "$study/trials.tsv"
python3 "$study/read_trials.py" "$run" >"$scratch/replayed.tsv"
diff -u "$study/trials.tsv" "$scratch/replayed.tsv"
```

Do not interpret an unexpected exit as a valid miss. The reducer
requires a manifest, summary, exit and matching capture checksums.
Build, host and numerical differences should be reported with the result.

## Matched controls and ordinary desktop

The [coherence check](coherence/README.md) requires Clang REPL 19.
The two [flat controls](coherence/flat.md) are additional to the
20 rows. Their script verifies the paired source, session and map
identities. The export regenerates the full flat recording for the GUI
without another native decoder run.

```sh
bash "$run/coherence/check.sh" "$run/early/trials" | diff -u "$study/coherence/observed.txt" -
bash "$run/coherence/flat.sh" "$run" "$va" early
bash "$run/coherence/flat.sh" "$run" "$va" full
JO97_FLAT_EXPORT="$T/VA-flat" bash "$run/coherence/flat.sh" "$run" "$va" full
```

The [desktop procedure](desktop/README.md) uses a private Xvfb display
and a launcher pinned to the [station binary hash](station/binary.sha256).
It expects the matching executable under `local-evidence/jo97-20270102/bin`.
The executable is excluded from the archive. Use the launcher only when
that verified copy is available. Choose a free display, run one case at
a time, inspect the actual final window and close that private replay
before starting another. The four fixture names are `VA-raw`,
`VA-raw-n20`, `VA-0` and `VA-flat`.

```sh
cp -R "$study/desktop" "$run/"
label=VA-raw
JO97_REPLAY_DISPLAY=:4370 bash "$run/desktop/replay.sh" "$T/$label/capture.tsv" "$label"
```

## Independent measurement

The [tone measurements](analysis/protocol.md) use the public message
and opening only in analysis. The native receiver above has no such
inputs. Keep the restored web directory and the supplied per-site
geometry in the environment.

```sh
export JO97_OUT="$scratch/analysis"
a="$study/analysis"
bash "$a/build.sh"
"$JO97_OUT/work/generate_reference" 1798861918.208569 >"$JO97_OUT/observed-tones.tsv"
bash "$a/run.sh" control 1798861378.208 1798861506
bash "$a/run.sh" early 1798861918.208 1798862019
bash "$a/run.sh" all 1798861918.208 1798862189
bash "$a/late-segment.sh"
for name in summary.tsv tracked.tsv NM2-restart-fixed.tsv; do
    diff -u "$study/analysis/$name" "$JO97_OUT/$name"
done
M="$study/if-snr"
A="$JO97_OUT"
bash "$M/paired.sh" "$T/VA-raw" "$T/VA-raw" "$A/VA" 0 "$T/VA-raw-n20" .20 .25
```

The [paired aperture checks](if-snr/README.md) include all displacement
and noise cases. The [Fort Worth diagnostics](explain/README.md) also
bypass the scout in two controlled comparisons. Neither bypass recovered
DATA. Keep scratch output only while comparing or investigating a
discrepancy. The original archive contains the complete web sessions,
measurements, logs and reproduction inputs without expanded PCM or
generated executables.

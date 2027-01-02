# RS-44 · Added noise at NG5P

The Arkansas web receiver [recorded](../../../RS-44/20270102-0150/web/central/AR-RS44-20270102-1.adpcm)
one 491.52 s word on January 2 UTC. Each native run used the public
160-look profile and original sample clock with zero extra frequency
or time correction. This is the single-calendar test. The [Loveland
GUI](../../../RS-44/20270102-0150/desktop/README.md) used five calendars.

| Added RMS | 20 Hz SNR | Loss in 20 / 48 Hz | Maximum / cutoff | Outcome |
|---|---:|---:|---:|---|
| [None](../clean-replay.log) | +12.069 | 0 / 0 dB | 14.642 / 8.851 | Exact, closed at set |
| [0.40](40.snr) | +6.725 | 5.343 / 5.358 dB | 12.686 / 8.851 | [Exact, closed at set](40.log) |
| [0.52](52.snr) | +5.004 | 7.065 / 7.082 dB | 8.544 / 8.851 | [Miss](52.log) |
| [0.95](95.snr) | +0.433 | 11.635 / 11.661 dB | 5.539 / 8.851 | [Miss](95.log) |

After misses at 0.52 and 0.95, one lower test at 0.40 recovered
payload 1004 at 878347131. It closed at 878347371 with no remaining
room for the next word. Each run reports one boundary gap. Both
misses failed the expected-word assertion after scoring. This series
uses paired draws from one seed and one recording. It cannot locate
a universal threshold, and a search maximum need not represent the
transmitted word.

The [generator](../../../RS-44/20270102-0150/replay/noise.cpp) added
Gaussian noise with seed 44909 before gain ×0.125. The [0.40](40.input),
[0.52](52.input) and [0.95](95.input) checks show no excursions outside
unit range. The [adaptation](paired.patch) of the [paired evaluator](../../../RS-44/20270102-0150/analysis/if-snr/paired.cpp)
uses the original frozen −992 Hz offset and all 3,446 eligible windows
of the [Arkansas series](../../../RS-44/20270102-0150/analysis/AR-series.csv).
It maps the rounded time to the nearest 125 ms analysis hop from
the original [epoch](../../../RS-44/20270102-0150/analysis/AR-fit.txt).
Rounding errors of a few milliseconds are below half a hop. From that
integer hop it subtracts the [first source frame](../../../RS-44/20270102-0150/replay/results/NG5P-raw.build)
21,562,820 to index the excerpt. The original mean target and background
powers in both widths agree with the [archive](../../../RS-44/20270102-0150/analysis/summary.tsv)
to better than one part per million. These coordinates do not enter
the blind receiver. The [gain controls](../README.md) reduce recorded
noise and signal equally and leave SNR unchanged.

## Reproduction

Rebuild the private harness and Arkansas raw input as in the
[gain check](../README.md#reproduction). Use the same compiler and
libraries where possible. [Input and tool hashes](inputs.sha256)
record the original local builds. From the repository root run

```bash
set -eu
D=_ref/satellites/RS-44/20270102-0150
A=_ref/satellites/20270102-reception-margins/rs44/noise
out=local-evidence/rs44-20270102
B="$out/trials/NG5P-raw"
patch --fuzz=0 -o "$out/ar-paired.cpp" "$D/analysis/if-snr/paired.cpp" <"$A/paired.patch"
c++ -std=c++20 -O2 -Wall -Wextra "$out/ar-paired.cpp" -o "$out/ar-paired" -l:libfftw3f.so.3
c++ -std=c++20 -O2 -ffp-contract=off "$D/replay/noise.cpp" -o "$out/ar-noise"
for n in 52 95 40; do
    f="NG5P-raw-n$n"
    q="$out/trials/$f"
    "$out/ar-noise" "$B" "$q" ".$n" .125
    (cd "$q" && sha256sum capture.* session.txt)
    "$out/ar-paired" "$B" "$q" "$B" "$D/analysis/AR-series.csv"
    rc=0
    bash "$D/replay/check.sh" "$f" 0 0 0 word || rc=$?
    echo "$n exit=$rc"
done
```

Expect exits 1, 1, 0 with the receipts above. Reconstruct the files
for validation and discard the generated PCM after comparing hashes.

# Can the SO-131 receiver recover when the chirp changes?

**Historical comparison.** These results use the receiver at `0514de20`.
The [later replay and paired controls](../readiness.md) include the
successful automatic recovery of trial C at `dc24bae0`. To repeat the
original comparison, use `839e4f02`, which adds this driver and its
tables to the same Matrix receiver source. Follow the later study for
the regularized transmitter.

**Sometimes.** Normal Matrix FSK reception survived several changes in
simulated relay response, including reversing the sweep within each tone
halfway through the message. Severe relaxation and missing signal caused
misses. No new receiver feature was enabled for this test.

The [receiver](../../../../src/matrix/receiver.cpp) collects energy over short
looks and searches overlapping frequency windows. On an ordinary miss,
[SO-131 jump recovery](../../../../src/matrix/so131_jumps.hpp) can compare
the frequency near the end of one tone to that near the start of the next.
This can preserve information when the absolute frequencies drift. It
tests fixed jump scales of 1 and 1.30, skips unreliable peaks and requires
enough observed transitions to clear its own threshold. A jump decision
cannot train fine carrier tracking. Neither path continuously estimates
the satellite's relaxation time or applies the [offline chirp fit](../20261229-1652/field/waterfall/README.md).
The [scheduled profile](../../../../docs/matrix-satellite.md#so-131-scheduled-fsk)
enables the retry automatically.

## Field replay

[Fresh replays](replays.txt) of the original Arkansas recordings using the
receiver under test recovered both the uncompensated 28 December word and
the earlier compensated 29 December word with jump recovery enabled.
Both missed with it disabled under the same automatic IF search. Those
were the older, 32-position transmissions. At the manually measured
−1,290 Hz center the earlier compensated one also passed without jumps.

The [newer 16-position trial C](../20261229-1652/field/README.md) still
returned zero words and zero quiet decisions on automatic replay with
jump recovery enabled. The separate offline rank at the known opening
cannot establish reception. The recording cannot isolate chirp as the
cause of the miss.

## Controlled changes

[Native trials](measure.cpp) use the [scheduled comparison](../scheduled.cpp),
the in-tree precompensator, [limiter model](../../../../src/matrix/fm_relay.hpp)
and unchanged streaming CPU receiver. The single-word case uses the actual
20.48 s trial C UTC address, FEC 0 and payload 1004 (`ab3pi`). It checks
all 128 target placements against [the transmitted order](../20261229-1652/field/reference/C.tones.tsv).
The input is synthetic IQ after IF centering. No field audio was improved or
substituted into these trials.

Each entry counts complete, correct messages in four paired noise realizations
(1131–1134). C/N₀ is the modeled downlink carrier-to-noise density in dB-Hz
when the signal is present. A dash means the case was not run at that level.

| Change halfway through DATA | 17 dB-Hz | 19 dB-Hz | 21 dB-Hz |
|---|---:|---:|---:|
| No extra distortion, fitted relay | 1/4 | 4/4 | 4/4 |
| Added sweep +32 to −32 Hz | 0/4 | 4/4 | 4/4 |
| Added sweep +80 to −80 Hz | 2/4 | 4/4 | 4/4 |
| Added sweep +160 to −160 Hz | 0/4 | 4/4 | 4/4 |
| Added sweep +320 to −320 Hz | 0/4 | 0/4 | 4/4 |
| Earlier pass's late fit, gain 1.20631 and time constant 545 ms | — | 4/4 | 4/4 |
| Alternative gain 1.04 and time constant 670 ms | — | 4/4 | 4/4 |
| Faster relaxation, 150 ms | — | 2/4 | 4/4 |
| Faster relaxation, 50 ms | — | 0/4 | 1/4 |
| First half absent, fitted relay | — | 0/4 | 1/4 |
| First half absent, added downward 80 Hz sweep in second half | — | 0/4 | 2/4 |

* Start with gain 1.25 and a 555 ms time constant. The `late` and `step`
  cases switch to the next two gain/time pairs in the table. The `fast`
  and `fastest` cases retain gain 1.25. Both filters process the entire
  precompensated signal from the start. At the midpoint align the alternate
  output by constant phase and switch to it. This models switching between
  two running responses. It does not predict the spacecraft's internal state.
* Numeric cases add a zero-mean linear sweep to every hold. The signed
  frequency change between 20% and 80% of a hold is positive before the
  midpoint and negative afterward. That interval is 96 ms for C.
  A centered sweep preserves the tone's mean frequency. Faster relaxation
  can change the mean as well. The widths are stress cases, not estimated
  operating limits. The two gap cases remove the first half after the
  relay and retain the same noise level. They do not reproduce C's fading.
* All [143 trial outcomes](results.tsv) include the failures. The 22
  nine-word tests used a different, 55.296 s brief schedule with 32 ms
  tones, so the sweep interval was 19.2 ms. Four correct words had been
  scored by the midpoint in each run. All nine were correct at completion
  in all 22 tests at 25 dB-Hz or higher, one seed per case. This checks
  continuation across a change. It does not qualify arbitrary late entry.
* All successful simulated words used ordinary scoring. Only the older
  field replays above establish a jump-assisted recovery in this experiment.
  No wrong payloads or addresses were returned. The small paired sample
  counts do not measure a probability or sensitivity threshold. In particular
  the 17 dB-Hz control itself failed three times. The rows cannot establish
  that adding chirp helps.

The uplink is modeled at 155 dB-Hz, without ground frequency error, external
traffic or time-varying fading except for the explicit gaps. Add independent
Gaussian noise to each IQ component with variance 4,000 × 10^(−C/N₀[dB-Hz]/10)
at 8 ksample/s. Provide the ordinary public schedule with a 2 s noise lead,
150 ms UTC uncertainty and 16,000-sample blocks. The evaluator checks the
payload and UTC address after reception. Require the full ordered sequence,
five observed quiet intervals including completion, no dropped samples and
no scoring beyond supplied input. The one-word result is acquisition of a
word containing a change. It does not prove lock before the change.

## Reproduction

The measured source was `0514de20`, GCC 14.2.0, Linux Release build on
a Ryzen 5 PRO 5650U. Matrix library SHA-256 was
`2faea7c84ac2dc5a14ee68ee47060c92e8310de52ea8f97b75e77d238c3994cf`.
Use the same C++ standard library for repeatable Gaussian variates.
From the repository root, with the development build configured, run

```sh
set -eu
cmake --build build/dev --target test_satellite_transfer test_matrix_so131 test_matrix_satellite_recordings
build/dev/test_matrix_so131
build/dev/test_matrix_satellite_recordings --so131-if
build/dev/test_matrix_satellite_recordings --so131-compensated
study="$PWD/_ref/satellites/SO-131"
out="$PWD/local-evidence/so131-changing-check"
mkdir -p "$out"
(
  cd build/dev
  libs=$(ninja -t commands test_satellite_transfer | tail -1 |
    sed -E 's/^.* -o test_satellite_transfer +//;s/ +&&.*$//')
  c++ -std=c++20 -O3 -march=native -pipe -I../../include -I../../src -I../../tests \
    "$study/changing/measure.cpp" -o "$out/measure" $libs -l:libasound.so.2 -l:libfftw3f.so.3 -pthread
)
cd "$study"
awk 'NR>1 {print $1,$3,$4,$5,$6}' changing/results.tsv |
  xargs -P 4 -n 5 "$out/measure" > "$out/rows"
{ "$out/measure"; LC_ALL=C sort "$out/rows"; } > "$out/repeat.tsv"
cmp changing/results.tsv "$out/repeat.tsv"
```

For the last two lines of [replays.txt](replays.txt), follow the
[field replay instructions](../20261229-1652/field/README.md#reproduction-and-retention)
and use the automatic invocation. Exit 1 records the expected miss.
Temporary builds and duplicate outputs can be removed after comparison.

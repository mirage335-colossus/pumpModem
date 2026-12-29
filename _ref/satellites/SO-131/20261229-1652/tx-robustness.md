# SO-131 transmit compensation under a changing response

The regularized narrow-profile transmitter limits slow accumulation of
correction. The previous full inverse could correct the fitted relay very
closely while introducing a large error if the satellite stopped relaxing
held tones. In a native trial using the actual C tone order, that older
transmitter missed a transparent relay at both 21 and 31 dB-Hz. The new
transmitter completed that case at 21 dB-Hz and retained the tested weak
fitted-relay performance with one additional miss near the noise boundary.

These are offline comparisons using the complete Matrix receiver. No radio
or satellite was accessed. The [actual C recording](field/README.md) still
has its separate field-reception outcome. This study cannot establish an
on-air sensitivity or guarantee satellite capture.

The [old outcomes](tx-robustness-before.tsv) retain the failed controls.
The [new outcomes](tx-robustness.tsv) include all 82 selected trials,
including ten misses. The [native driver](tx-robustness.cpp) calls the
maintained modulator, inverse, limiter, scheduled planner and receiver.

| Paired one-word comparison | Earlier full inverse | Regularized inverse |
|---|---:|---:|
| Fitted relay, 19 dB-Hz, three schedules and four noise seeds | 12/12 | 12/12 |
| Fitted relay, 18 dB-Hz, same schedules and seeds | 12/12 | 11/12 |
| Transparent relay, 21 dB-Hz, three schedules and two matched seeds | 0/6 | 6/6 |

The other two seeds per schedule also completed the new transparent case,
giving 12/12 in total at 21 dB-Hz. At 19 dB-Hz, that new transparent case
completed 3/12. The lost fitted-relay case was C with seed 1134 at
18.00 dB-Hz. It completed at 18.25, 18.50 and 18.75 dB-Hz. That brackets
one noise realization. It cannot bound the penalty for every message.

The first schedule reproduces C's 16 positions, 62.5 Hz spacing, 160 ms
holds, payload 1004, UTC opening 1798563457.024 and word address 878204813.
The other schedules use payloads 379 and 822 at public openings at least
360 and 720 seconds later. They were separate from the original model fit.
Each trial requires the exact payload and UTC address, five scored quiet
intervals ending in completion, no input gaps and no scoring of unobserved
samples. All successful decisions in this study used ordinary scoring.
No wrong payload or address was admitted.

The initial screen tested the fitted high-pass cutoff multiplied by 1,
0.5, 0.25 and 0.125, plus a transparent path. The first four retain gain
1.25 and have relaxation times 0.555, 1.11, 2.22 and 4.44 seconds.
The native transparent limiter has no frequency scaling. At 21 dB-Hz on
C the old adaptive inverse completed the first three, then missed the
last two. The regularized transmitter completed all five. These rows each
use seed 1131. The input power and receiver noise are matched.

The native pre-change screen also tested a fixed fitted inverse, the
older 1.38/0.51 s inverse and compensation off. Their complete results
remain in the baseline table. Compensation off recovered the fitted C
case at 21 dB-Hz but only 3/12 fitted cases at 19 dB-Hz across the three
schedules. It supplied a useful transparent control, while the regularized
inverse retained more weak fitted-channel examples.

The regularization choice used an initial C screen at leakage time
constants 1.11, 2.22 and 4.44 seconds. The latter two still missed transparent
C at 21 dB-Hz. The independent schedules and the paired weak checks followed
that choice. Their small counts select and test a practical candidate.
They do not estimate a calibrated reception probability.

Longer checks used the unchanged public brief schedule, five interleaved
words, 32 ms holds and the existing varied and deliberately biased
sequences from [the scheduled study](../README.md#scheduled-grid-comparison).
Nine words take 55.296 s and thirty take 184.320 s. At 25 dB-Hz all eight
regularized combinations of length, sequence bias and fitted/transparent
relay completed, as did the eight compensation-off controls. Each used
seed 1131. Quiet completion was included in every result.

| Length and sequence | Centered frequency RMS, fitted relay | Centered frequency RMS, transparent relay |
|---|---:|---:|
| Nine varied words | 30.40 Hz | 77.66 Hz |
| Nine biased words | 32.69 Hz | 78.57 Hz |
| Thirty varied words | 26.05 Hz | 73.33 Hz |
| Thirty biased words | 28.44 Hz | 74.24 Hz |

The table measures the received frequency over 64 samples around each
hold midpoint, then removes one common offset. It does not measure
sensitivity. The new C value is 57.79 Hz through the fitted relay versus
approximately zero for the earlier exact fitted inverse. Through the
transparent relay the corresponding errors are 110.96 and 190.36 Hz.
The useful tradeoff is demonstrated reception over a wider response range.

The sample recurrence keeps the physical command limits of −1000 to
+937.5 Hz and the 8 ms smoothing of section offsets. For the narrow
profile it multiplies the inverse background by exp(−1/(rate × 1.11 s))
after each ordinary update. The 1.11 s constant regularizes the local
transmitter. It is separate from the fitted spacecraft time constant.
The archived 32-position inverse retains its previous recurrence.

The section forecast uses the same discrete leakage, carrying an affine
background and its response to a common offset through each held tone.
It includes the area of keyed phase turns and intersects physical command
bounds at both hold ends. The short glide is an approximation in this
preview. The actual inverse still follows the smoothed waveform sample by
sample and limits every command. Prefer the feasible offset nearest zero.
When no whole-word offset fits, retain the bounded sections and centering
fallback. Tests compare the forecast against actual 8 and 48 ksample/s
state evolution, physical command limits, PCM/IQ agreement, callback
boundaries and a sustained legal tone that needs a nonzero feasible offset.

The output preflight also checks the full compensation command band,
including the scheduled audio Doppler path, before requesting readiness.
A device that can pass only the narrower target alphabet is insufficient.
The scheduled uplink already reserves the command range and filter skirts
within its 400–2600 Hz audio interval. The USB-D input and physical PTT
interlocks stay on the native radio owner. The [operator overview](https://www.amsat-ea.org/app/download/14192756/AMSAT%2BEA%2B-%2BTransmissions%2Boverview%2Bfor%2BUNNE-1B.pdf)
and [mission page](https://www.nebrija.com/unne1b/en/index.html) describe
level activation without a subtone, so no unverified wake sequence was added.

The new inverse adds one background multiplication per nonzero sample and
one fixed-size affine forecast per planned hold. It creates no receiver
hypotheses or receiver workspace. Receiver sensitivity and complete-service
cost still require their separate qualification.

The run used GCC 14.2.0, a Release native Linux build on a Ryzen 5 PRO
5650U. Both old and new transmitter comparisons linked the same Matrix
library with SHA-256
`4e9e19f31c9289cc2241b3fb554143c4b96f7344b4a6cbe029ff056314859fa6`.
The baseline inverse was the source at `3086b673` before this regularization.
The candidate source includes the regularization and forecast patch.
The source's inline native inverse was compiled separately for each version.
The receiver, random number implementation and public source placements were
held fixed. The uplink was set to 155 dB-Hz. There was no ground residual,
traffic, fading or capture outage. Downlink noise is added before acquisition,
with a two-second noise lead and 150 ms UTC uncertainty. Stream blocks have
16,000 complex samples. The additional quiet observations are actual supplied
samples. No saved high-ranked word was supplied to the receiver.

From a configured repository root, reproduce the candidate with the following.
Different receiver revisions may change outcomes, so preserve the source and
library identity with any new result. The baseline table can be reproduced
against the older source using the same driver with `-DSO131_BASELINE` and
its matching native libraries. No old operating implementation is retained.

```sh
set -eu
out="$PWD/local-evidence/so131-tx-check"
study="$PWD/_ref/satellites/SO-131/20261229-1652"
mkdir -p "$out"
(
  cd build/dev
  libs=$(ninja -t commands test_satellite_transfer | tail -1 |
    sed -E 's/^.* -o test_satellite_transfer +//;s/ +&&.*$//')
  c++ -std=c++20 -O3 -march=native -pipe -I../../include -I../../src -I../../tests \
    "$study/tx-robustness.cpp" -o "$out/measure" $libs -l:libasound.so.2 -l:libfftw3f.so.3 -pthread
)
awk 'NR>1 {m=$4=="off"?3:0;print m,$5,$6,$7,$2,$1,$3}' "$study/tx-robustness.tsv" |
  xargs -P 2 -n 7 "$out/measure" > "$out/rows"
{ "$out/measure"; LC_ALL=C sort "$out/rows"; } > "$out/repeated.tsv"
cmp "$study/tx-robustness.tsv" "$out/repeated.tsv"
```

Remove temporary binaries and duplicate results after comparison. Retain this
source and the compact tables to support the changed-response regression and
its sensitivity tradeoff. The actual spacecraft response and future RF capture
remain field questions.

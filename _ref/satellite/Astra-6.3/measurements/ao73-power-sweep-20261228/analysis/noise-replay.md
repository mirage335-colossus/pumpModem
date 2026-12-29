# AO-73 receiver margin with added noise

At a nominal 35 W in the [morning Highland, NY test](../../ao73-matrix-20261228/README.md),
the second W2NDG opening at 10:10:09.024 UTC delivered `ab3pi` on aligned
native replay. The [original baseline trace](../../ao73-matrix-20261228/analysis/actual-NY.decode)
also matches the unmodified control for this experiment byte for byte.
The [individual measurements](margin-morning-replay.csv) record the native
score, cutoff, word, completed text and processing gaps. Empty entries
denote no accepted DATA or completed text in that replay.

| Added background | Morning 35 W, NY | Morning traces by seed | Evening 8.75 W, NM |
|---|---:|---|---:|
| None | Complete | [Baseline](../../ao73-matrix-20261228/analysis/actual-NY.decode) | Complete |
| +1 dB | 3/3 | [39444](margin-morning-1dB-39444.log) · [50003](margin-morning-1dB-50003.log) · [7100](margin-morning-1dB-7100.log) | 2/3 |
| +3 dB | 2/3 | [39444](margin-morning-3dB-39444.log) · [50003](margin-morning-3dB-50003.log) · [7100](margin-morning-3dB-7100.log) | 1/3 |
| +6 dB | 1/3 | [39444](margin-morning-6dB-39444.log) · [50003](margin-morning-6dB-50003.log) · [7100](margin-morning-6dB-7100.log) | Untested |

Each column uses **one received burst**. The [evening trials](margin-evening-8p75W-replay.csv)
used another station, geometry, capture bandwidth and noise reference.
The counts show sensitivity to added receive noise at fixed alignment.
They do not give independent pass probabilities or the RF reduction that
Auto could tolerate. In particular, the 8.75 W observation failed one
of three +1 dB cases. Neither column establishes separate uplink and
downlink margins or the payload's gain or compression.

## Inputs and method

Use the [actual-NY prefix](../../ao73-matrix-20261228/analysis/prefixes.tsv)
from NYssb-02 with 465,271 ADPCM bytes and 1,222 packet rows. Follow
the [morning replay](../../ao73-matrix-20261228/replay.md) at +2,447 Hz,
cut Unix time 1798452604 and +80 ms receiver correction. Apply that
correction to receiver timing only. The 33 s request yielded 29.94125 s
at 8 ksample/s, or 239,530 complex samples, with no padding. The native
DATA score was 11.88515 against 9.10737, followed by the five required
quiet slots and complete text.

The [noise shaper](margin-noise.cpp) measures the spectrum between seconds
15 and 29 of the aligned excerpt using 512-point Hann FFTs with half-window
overlap. The latter seven seconds measured 0.010 dB above the first seven.
It shapes circular complex Gaussian noise to that spectrum and scales its
power within ±1.4 kHz by the target linear increase above the original
background. The measured total can differ slightly from the target.
Each level reuses the same three seeds, pairing realizations across levels.
All mixtures retain the original signal, fading and alignment. Only an
ordinary native DATA 1004 followed by COMPLETE `ab3pi` counts here.
See the [evening method](../replay.md#conditional-receiver-noise-check)
for that recording's distinct inputs.

## Offline reproduction

The [field adapter](margin-morning-replay.cpp) uses the [shared capture reader and filter](../../../../../../tests/matrix_field_capture.hpp)
and the [native Matrix receiver](../../../../../../include/datapump/matrix/receiver.hpp).
For byte-level agreement it preserves the original division by single-precision
RMS. Multiplication by its rounded reciprocal changes the input digest.
The [original build record](../station/build-provenance.txt) includes the
noise shaper hash. Compiler, random distribution and FFT library differences
can affect numerical reproduction.

Start in the repository root with a configured Linux Ninja build and its
native satellite test libraries already built. The following Bash commands
reconstruct the baseline from the archived files and repeat the +3 dB,
seed 7100 miss. Other rows use the two corresponding numeric arguments.
The only generated audio and binaries are in the temporary directory.

```bash
set -euo pipefail
d="$PWD/_ref/satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/analysis"
archive="$d/../../ao73-matrix-20261228"
tmp=$(mktemp -d)
cd build/dev
libs=$(ninja -t commands test_satellite_live | tail -1 | sed -E 's/^.* -o test_satellite_live +//;s/ +&&.*$//')
c++ -std=c++20 -O3 -I../../include -I../../src -I../../tests "$d/margin-morning-replay.cpp" \
  -o "$tmp/morning" $libs -l:libasound.so.2 -l:libfftw3f.so.3
c++ -std=c++20 -O3 "$d/margin-noise.cpp" -o "$tmp/noise" -l:libfftw3f.so.3
cd "$tmp"
./morning extract "$archive" > actual-NY.cf32
echo 'e23df28373885dece3c6a659664f8868d47a392cccaf0fd7163139eda5e258d9  actual-NY.cf32' | sha256sum -c -
./morning replay actual-NY.cf32
./noise actual-NY.cf32 3 7100 mix.cf32
./morning replay mix.cf32
```

The last case measured +3.002 dB and produced no DATA or COMPLETE with
zero gaps. The baseline and all nine mixtures were replayed from the
reconstructed archive input. Noise rises, native scores, text and gap
counts matched the retained values at their recorded precision.

# SO-50 sensitivity and airtime for one 10-bit word

**A 145.408 s transmission meets the nominal 13 dB reserve in the model
for this pass.** The short field transmission used a different waveform.
The 145 s result is a calculation and a simulation using Matrix at
`0514de20`. Only the 20.48 s word was sent.

**Later comparison and correction.** The [four-calendar Auto
study](../../../../../docs/validation.md#so-50-automatic-sensitivity)
uses the same orbit and sites with the new receiver. The 0/29 Auto
result below belongs to the earlier two-calendar bank. In the 145.408 s
simulation below, the fixed seed selected the channel and oscillator
realization. The native simulator generates fresh background noise.
The paired settings share timing and channel assumptions, with no
guarantee of identical receiver noise. The separate recorded-audio noise
injections use their own explicit seeds.

[Field record](../README.md) · [Native estimates and simulation results](estimate.txt) ·
[Receiver noise trials](noise.csv)

## Same path, different words

Use the saved [AMSAT elements](../SO-50.kvn) with native SGP4 for Cedar
Park to Sherwood, Arkansas. At the actual DATA start (A, 18:13:46.112 UTC
on 29 December 2026) the two elevations were 24.2° and 15.9°. Assume
50 W uplink, typical receiver noise, net 0 dBi at each ground station,
no indoor or local obstruction losses, an active relay and the default
one-second gap allowance. The flat reference uses 250 mW downlink EIRP,
assuming 0 dBi spacecraft gain. Actual antenna gains and station noise
are unknown. The [physical assumptions and sources](../../../../satellite/Astra-6.3/so50-vertical-coverage.md)
describe the distinction between transmitter power and EIRP.

| Waveform | DATA | Start relative to A | Minimum modeled reserve |
|---|---:|---:|---:|
| Recorded `ab3pi` word | 20.480 s | 0 | 2.93 dB |
| Five different words, 500 Hz grid | 25.600 s | 0 | 3.55 dB |
| One word, 45 s floor | 45.056 s | 0 | 7.33 dB |
| One word, 60 s floor | 61.440 s | 0 | 9.14 dB |
| One word, 90 s floor | 92.160 s | 0 | 8.14 dB |
| One word, 120 s floor | 120.832 s | 0 | 11.70 dB |
| One word, shared 32 dB-Hz, Shortest | 145.408 s | +24.576 s | **13.28 dB** |
| One word, shared 32 dB-Hz, Auto | 189.440 s | +19.968 s | 13.24 dB |

The first six rows sample the unrounded budget at 101 points over DATA
with the original start held fixed. They would miss a 13 dB admission
check. Tone lengths, copy counts and receiver search costs change in steps.
More payload words do not increase the energy per word. The last two rows
use the scheduler's weakest point over its entire reservation including
25 s of launch slack. Both passed the software launch recheck.

For A the modeled total downlink was 38.83 dB-Hz at its weakest. Subtract
7.25 dB for the compact FM sideband and engineering allowance, then
subtract the waveform's 28.65 dB-Hz useful sensitivity floor. This gives
2.93 dB. Conservative path-loss rounding gives a 2.34 dB opening quote.
The separate modeled uplink capture margin was 21.74 dB. Extra uplink
power after capture cannot strengthen the reference downlink.

## Trading airtime for sensitivity

With **SO-50**, **Shared C/N₀ 32 dB-Hz**, **Margin 13 dB**, **Pass use
Shortest** and **Relay gaps Auto** matched at both ends, the planner
selects 71 copies with 64 ms tones. Its useful floor falls to
32 − 13.0075 = 18.9925 dB-Hz. Later placement improves the modeled
minimum to 32.2724 dB-Hz. About 9.66 dB of the improvement comes from
the waveform and 0.69 dB from timing. Only **0.28 dB** remains above
the requested reserve. The shared reference selects a common waveform
and sets a launch requirement. It does not increase received power.

The single word needs another 727.04 s of receive-only quiet observations
for completion. A five-word train at this rate would exceed the timer
and shared window. In an illustrative seven-day projection from 00:00 UTC
on 29 December using the archived orbit, the software admitted 19 of 29
common passes for one word with these settings and 0 of 29 with both
controls on Auto. These counts assume relay availability and exclude
other scheduling conflicts. They are neither current predictions nor
reception probabilities.

[Native calculation](estimate.cpp) uses the production scheduler and
the [FM test receiver](../../../../../tests/test_satellite_fm.cpp). The
145.408 s test used the scheduled opening, exact orbit, nominal carrier,
fixed noise seed and no added local loss. It repeated each channel with
13 dB more downlink noise, leaving the uplink unchanged. The flat path
and three [rotating vertical antenna](../../../../../docs/channel-models.md#matrix-satellite-fm-and-limiting-relays)
cases all recovered word 1004 at the right address with five quiet slots,
one completion and no input gaps at both levels. Attitude 0 in the results
denotes flat gain. Seeds 27607–27609 use the sampled Variable antenna
and availability model, a 24 s turn, 5 TECU, 250 mW and an armed timer.
Synthetic service interruptions remove the wanted signal without adding
another user's waveform. These paired examples share receiver noise and timing. They
do not test long-word blind WideIF acquisition, measured antenna patterns,
trees or a real 145 s pass.

## Recorded 20.48 s word

The [offline replay](../../../../../tests/test_so50_replay.cpp) used
the Arkansas A capture with 24 s lead and both automatic calendars.
The [noise injection](noise.inc) enters after conversion to 48 kHz real
IF, ahead of automatic acquisition. Only noise estimation uses the
[fitted carrier offset](../spectral-check.txt). The receiver gets no
frequency or payload hint.

For a local floor estimate, pool nonoverlapping 32 ms Hann spectra from
380 to 1360 Hz above the carrier. Divide median bin power by window energy
and ln(2) to estimate equivalent white-noise sample variance. One-sided
levels relative to unit amplitude were −54.70, −54.10 and −53.45 dB/Hz
over [−12, −2], [0, 20.48] and [24, 34] seconds from A. Use the lowest
estimate as the baseline. For a nominal rise of D dB add Gaussian noise
of variance baseline × (10^(D/10) − 1). Scale every replay by 1/8 for
headroom. The zero-added-noise control reproduced the 11.1718 score.

The receiver completed **3/3 at +1 dB** and **0/3 at each of +3, +6
and +13 dB**, all with zero input gaps. The same three noise seeds were
paired across levels. These are disturbances of one compressed recording
with fading, gain variation and interference. Neither the estimated floor
nor the detector statistic measures calibrated RF sensitivity.

## Reproduction

These results used the two-calendar source at `0514de20`. Use a
development Ninja build of that revision with `test_satellite_transfer`
and `test_so50_replay` built. The later [field archive](../../README.md#offline-verification)
provides the study files and recordings. Set `field` to the absolute
path of the current checkout's `_ref/satellites/SO-50/20261229-1807`
directory, then run from the root of the historical checkout.
Use one seed at a time. A missing DATA decision intentionally exits 2
after the receiver summary. Use the [current planner check](../../../../../docs/validation.md#so-50-automatic-sensitivity)
to evaluate the four-schedule implementation.

```sh
study="${field:?set field to the archived pass directory}/sensitivity"
capture="$field/recordings"
(cd "$capture" && sha256sum -c SHA256SUMS) || exit 1
mkdir -p local-evidence
work=$(mktemp -d "$PWD/local-evidence/so50-study.XXXXXX")
sed '/^    std::vector<ReceiveAlternative> alternatives;/i #include "noise.inc"' \
    tests/test_so50_replay.cpp > "$work/replay.cpp"
(
    cd build/dev || exit 1
    libs=$(ninja -t commands test_satellite_transfer | tail -1 | sed -E 's/^.* -o test_satellite_transfer +//;s/ +&&.*$//')
    c++ -std=c++20 -O2 -I../../include -I../../src -I../../tests "$study/estimate.cpp" \
        -o "$work/estimate" $libs -l:libasound.so.2 -l:libfftw3f.so.3 -pthread
    libs=$(ninja -t commands test_so50_replay | tail -1 | sed -E 's/^.* -o test_so50_replay +//;s/ +&&.*$//')
    c++ -std=c++20 -O2 -I../../include -I../../src -I../../src/gui -I../../tests -I"$study" \
        -include random -include cstdlib "$work/replay.cpp" -o "$work/replay" \
        CMakeFiles/test_so50_replay.dir/src/gui/matrix/satellite_link.cpp.o $libs -pthread
)
"$work/estimate"
SO50_DB=1 SO50_SEED=27607 "$work/replay" \
    "$capture/so50-AR-2026-12-29T18-09-21-454Z-a1" "$capture/AR.orbit.tsv" 24
```

Remove the scratch build and logs once the comparison is complete.

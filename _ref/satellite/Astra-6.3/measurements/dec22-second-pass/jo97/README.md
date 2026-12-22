# JO-97 local FT4 evidence, 22 December 2026

The Cedar Park IC-7100 received `WB2TQE WV8T RR73` in the nominal
15:41:52.5 UTC slot while tracking JO-97 in USB-D. The
[one-slot recording](261222_154152.wav) preserves an early, low-elevation
reception. The message concerns two other stations. It demonstrates reception
on this path without establishing delivery of any local transmission.

The live satellite detector assigned the event midpoint 15:41:55.591 UTC,
the associated dial 145,857,849.128 Hz and audio 1,451.659 Hz. The tracker
predicted 5.008° elevation and −8.581 Hz/s at 15:41:55.700. These dial and
rate values describe software tracking. The detector supplied no usable
live signal-to-noise estimate. The comparison decoder below supplies its own.

## Audio and time provenance

The built-in USB sound card supplied audio through the application's audio
capture path. ALSA warned that a requested 8 kHz hardware rate was unavailable.
The recorded float stream is the **8 kHz application output**, with 216,096
samples over approximately 27 seconds. The slot begins at zero-based sample
102,410 and includes 60,000 samples. The block starting at 102,287 had
161 samples and a host callback timestamp of 15:41:52.50469 UTC. Treating
that time as block end places the excerpt start within a millisecond of
the chosen slot boundary on this callback clock. USB buffering and the
receiver chain can shift actual RF arrival relative to this clock.

For this and the [RS-44 recordings](../rs44/README.md), the samples were
copied upstream of the monitor's internal digital corrections. The radio
was already retuning to follow the pass. Each excerpt was converted using
`audio::Resampler(8000,12000)` with the standard filter and end-of-stream
flush, then `modem::write_wav` to store 90,000 mono 16-bit PCM samples.
No offline Doppler correction, retiming, or gain adjustment was applied.
The filename drops the fractional second. Only the single relevant slot
is retained for this replay.

| Object | SHA-256 |
|---|---|
| Original float capture, provenance only | `6350880a51e273db9d2293d2254169d7cab3a296e76a695ae362e28fc1b5e58a` |
| 60,000 little-endian float32 samples, provenance only | `6a4c82818c33c8c368d738b554b86cfd1af510847b40733f65b86bbb3bde97a3` |
| Retained WAV | `e273001ec78767d129bc0e465c2479067aaa3e49406a739f119cf40a75c503b1` |

## Replay the local recordings

The [native replay helper](../../../calculations/rs44-ft4-wav.cpp) produced
`FT4 0.573 s 1451.82 Hz ordinary WB2TQE WV8T RR73` on both the source float
excerpt and the WAV. WSJT-X 2.7.0 `jt9` reported −10 dB, DT +0.1 s,
1,452 Hz and the same text. Both decoders used the same audio. Their
agreement corroborates the message and does not provide two independent RF
observations. The audio SNR estimate cannot calibrate absolute receiver
sensitivity, satellite output, or uplink power.

From the repository root with the Linux development build and
`test_gui_legacy` available, use a separate working directory for each
WSJT-X replay. The tested `jt9` executable had SHA-256
`1f316b2ba2c8ba5350628ab8389f4fa5bbddb84406f6a410c20ae0c64d602e0c`.

```sh
(
  set -e
  cd build/dev
  study="$PWD/../../_ref/satellite/Astra-6.3"
  base="$study/measurements/dec22-second-pass"
  work=$(mktemp -d)
  libs=$(ninja -t commands test_gui_legacy | tail -1 | sed -E 's/^.* -o test_gui_legacy +//;s/ +&&.*$//')
  c++ -std=c++20 -O2 -I../../include "$study/calculations/rs44-ft4-wav.cpp" -o "$work/replay" $libs
  for wav in "$base/jo97/261222_154152.wav" "$base/rs44/261222_154930.wav" "$base/rs44/261222_154937.wav"
  do
    "$work/replay" "$wav"
    dir=$(mktemp -d "$work/slot-XXXXXX")
    cp "$wav" "$dir/"
    (cd "$dir" && OMP_NUM_THREADS=1 jt9 -5 -p 7 -w 0 -m 1 -d 3 -a . -t . -L 250 -H 3000 *.wav)
  done
)
```

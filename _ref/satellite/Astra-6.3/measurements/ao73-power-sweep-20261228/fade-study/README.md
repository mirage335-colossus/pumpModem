# AO-73 Matrix FSK under partial loss

**Offline sensitivity check · 28 December 2026 recordings.** The native
receiver recovered a word from some fragmented observations. The result
depended on the recording and the placement of the losses. At 35 W in
Highland, replacing every fourth tone still gave complete `ab3pi` for
all three phases tested. Removing the same 24 tones in a single 768 ms
block failed in all three positions. The Alamogordo 8.75 W return was
much less tolerant. Losing even 12 consecutive tones (384 ms) prevented
delivery in all three positions.

| Replaced out of 96 | Total duration | NY 35 W contiguous | NY periodic | NM 8.75 W contiguous | NM periodic |
|---|---:|---:|---:|---:|---:|
| 12 | 384 ms | 3/3 | 3/3 | 0/3 | 1/3 |
| 24 | 768 ms | 0/3 | 3/3 | 0/3 | 0/3 |
| 48 | 1,536 ms | 0/3 | 1/2 | 0/3 | 0/2 |

[All 40 trials](results.csv) · [C++ calculation](fade.cpp) ·
[Original measurement conditions](../comparison/README.md) ·
[Separate additive-noise trials](../analysis/noise-replay.md)

Counts refer to deliberately chosen masks on **two individual words**.
The two sites, paths, passes, receiver bandwidths and gains differ. Comparing
the columns does not isolate TX power. Both original signals passed, both
full replacements and both wrong-slot controls produced no DATA, and no
trial had a wrong word, other completion or reported input gap. The lowest
accepted perturbed score was 9.65468 against 9.10737. The CSV leaves scores
empty when no expected DATA was accepted. These scores have no dB units.

## Design and limitations

Before evaluation, fix 20 trials per recording. Use the [morning NY
projection](../analysis/noise-replay.md) and [evening NM noise-study
projection](../replay.md#conditional-receiver-noise-check) without additional
alignment search. The first 8 ksample/s complex samples correspond to receiver
UTC Unix 1798452604.080 and 1798496622.192. Scheduled DATA starts at sample
39,552 and 44,160 respectively. The NM projection uses the first 19,135 packet
rows and 20,414,314 ADPCM bytes, as in the [baseline log](../analysis/margin-evening-8p75W-baseline.log).
The longer, differently aligned 31 s replay has a different score.

1. Keep an unmodified baseline and two negative controls. Replace the entire
   DATA slot with recorded background for one control. For the other, retain
   the signal and advance the receiver UTC by exactly one 3.072 s slot.
2. For each loss count, position a single block at the start, middle or
   end. Separately replace one in every eight, four or two tone intervals at
   zero-based phases (0, 4, 7), (0, 2, 3) or (0, 1), respectively. The
   `first_tone` and `stride` columns specify the first index and subsequent
   spacing. Each 32 ms interval contains 256 complex samples.
3. For every replaced interval, substitute the corresponding background
   exactly 112 tone periods earlier in the same capture. The background
   spans 3.584 to 0.512 s before the scheduled word. Keep all other samples,
   including the Morse ID and the physical quiet-slot observations. No
   timestamps, durations or sample counts are changed by a mask.
4. Start a fresh native receiver per trial using the public amateur UTC
   schedule, FEC0, three copies, interleave depth five and the archived
   two-worker search. Require DATA 1004 at the original address and
   COMPLETE `ab3pi` five slots later with no input gap. The adapter checks
   both baseline scores against the archive to half a last printed unit.

This intervention removes sections of the **received waveform**, including
their original noise, and copies background with hard edges. It approximates
a complete fade on selected intervals. It does not simulate a smooth
amplitude change, prove a specific benefit from the interleaver alone or
test partial phase coherence within a tone. The scheduled boundaries have
millisecond uncertainty. Different masks can remove different amounts of
signal energy. Equal interval counts do not imply equal lost energy.
No general probability, fade allowance in dB or Auto TX floor follows.

## Offline reproduction

Use the existing Linux Ninja native satellite test libraries and start at
the repository root. The test uses the [morning extraction adapter](../analysis/margin-morning-replay.cpp)
and shared [field reader](../../../../../../tests/matrix_field_capture.hpp).

```bash
set -euo pipefail
d="$PWD/_ref/satellite/Astra-6.3/measurements/ao73-power-sweep-20261228"
tmp=$(mktemp -d)
cd build/dev
libs=$(ninja -t commands test_satellite_live | tail -1 | sed -E 's/^.* -o test_satellite_live +//;s/ +&&.*$//')
c++ -std=c++20 -O3 -I../../include -I../../src -I../../tests "$d/analysis/margin-morning-replay.cpp" \
    -o "$tmp/morning" $libs -l:libasound.so.2 -l:libfftw3f.so.3
c++ -std=c++20 -O3 -march=native -I../../include -I../../src -I../../tests "$d/fade-study/fade.cpp" \
    -o "$tmp/fade" $libs -l:libasound.so.2 -l:libfftw3f.so.3
cd "$tmp"
./morning extract "$d/../ao73-matrix-20261228" > NY.cf32
gzip -dc "$d/captures/NM-wide-1.packets.tsv.gz" | sed -n '1,19136p' > NM.tsv
./fade project-NM "$d" < NM.tsv > NM.cf32
sha256sum NY.cf32 NM.cf32
./fade compare NY.cf32 NM.cf32 > results.csv
diff -u "$d/fade-study/results.csv" results.csv
```

The study used repository revision `874e1a22`, the available local
development libraries, GCC 14.2.0 and a Ryzen 5 PRO 5650U. The input digests
on that machine were

```
e23df28373885dece3c6a659664f8868d47a392cccaf0fd7163139eda5e258d9  NY.cf32
c08e73b0a62898bc90071cf65c6e4a9e6b54d4414b0395045e34b9668993e9ff  NM.cf32
```

The first generic `-O3` build reproduced the NY score 11.88515 and delivered
the NM word at 9.90456. The baseline check stopped before the NM masks
because the archived score is 9.90457. The original field projection
source reproduced this last-digit difference between generic and native
CPU builds. With `-march=native` the study reproduced both printed baselines.
The original projector built with the same option and the compact NM
projector here gave slightly different floating-point samples. Repeating
the masks with the original projector changed the one accepted NM
perturbation score by 0.00001. Every reception decision agreed. The
digests and exact score checks are specific to this build.

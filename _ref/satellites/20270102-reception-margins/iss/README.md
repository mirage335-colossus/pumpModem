# Equal-energy ISS FM controls

This is a synthetic receiver comparison on one measured Oregon background.
It tests how redistributing the same added FM energy within a word changes
reception. The [original study](../../ISS/20270102-0419/README.md) records
the separate live attempt.

## Native receiver results

The two −16 dB injections had the same added broadband energy and pooled
112.5 Hz excess within 0.002 dB of one another. **Only the flat signal
decoded.** Removing the first quarter and concentrating the same energy
near the end changed the outcome. The comparison isolates the time
profile on this one waveform and background. It does not isolate the
receiver stage responsible.

| Controlled input | Maximum detector score | Result |
| --- | ---: | --- |
| [−16 dB flat, retained](../../ISS/20270102-0419/injection/weaker-confirm.log) | 10.6617 | Exact DATA, five quiet intervals and completed `ab3pi` |
| [−16 dB rising](late16.log) | 6.9079 | No DATA |
| [−17.65 dB flat](flat1765.log) | 8.4375 | No DATA |
| [−17.65 dB rising](late1765.log) | 6.9393 | No DATA |

The reported cutoff was 9.0151. The maxima are dimensionless search
statistics across each replay. A maximum on a miss can come from an
unrelated candidate. All four runs used both Auto calendars and the same
native diagnostic binary. Each processed 1,327,784 IQ samples without
reported gaps. The three new expected-word checks exited 1 after their
completed replays. They had no pending or partial GUI message.

The flat signal also failed at a level 1.65 dB below its successful
trial. Its measured 112.5 Hz excess came within 0.01 dB of the North
Texas historical estimate. A miss at that level is plausible even with
steady gain and known projection timing. These observations cannot set
a universal required margin or attribute the live failure to fading,
uplink performance, receiver timing or downlink loss.

## Signal and timing

The [original centered control](../../ISS/20270102-0419/injection/README.md)
uses the public Amateur channel, FEC 0, `ab3pi`, ordinal 878351611 and
20.48 s of modeled ISS FM audio. That ordinal belongs only to the control.
The source background comes from 48 kHz Oregon USB audio before the
actual uplink. The modeled receiver tracks Doppler around a 12 kHz IF.

[shape.cpp](shape.cpp) subtracts half of the original tracked background
from the [−16 dB input](../../ISS/20270102-0419/injection/weaker-confirm.sha256)
to isolate the same filtered FM addition. This preserves its carrier,
sidebands, deterministic uplink noise and phase. All inputs retain
the original 0.5 linear pad. Input and [trial hashes](trials.sha256) cover
the complete 166 s recordings, including the quiet tail and identical
session and timing files.

The rising profile uses four successive 5.12 s quarters with power weights
0, 10^(−6.38/10), 10^(−0.15/10) and 10^(3.31/10). These approximate the
[historically aligned North Texas measurements](../../ISS/20270102-0419/analysis/controls/README.md).
For each quarter the source energy is the sum of squared isolated samples.
Multiply the weights by total source energy divided by their weighted sum
of source energies. Use the square roots of those normalized weights as
field gains. The quieter pair also receives a common voltage factor of
10^(−1.65/20). The edge gains continue through the short IF tails.

The [energy checks](energy.tsv) re-read the written float samples,
verify exact silence of the addition in the first rising quarter and
compare each quarter and whole word to its intended energy. Quarter 0
denotes the whole word. Its gain column is the common voltage factor.
Pairwise differences in full-word added power were under 0.00000001 dB.
The [independent broadband check](check.txt) found identical background
RMS and a whole-file peak of 0.556 or lower for each trial.

The post-filter gain steps leave FM access, antenna pattern, relay muting,
multipath, filter transitions and changing interference unmodeled.
The first quarter's nonpositive live excess motivates
the zero-weight case, but cannot establish a real outage.

## Tone measurements

The [paired table](results.tsv) uses the same centered 28 ms Hann
windows, predicted bins, 640 placements and local comparison bands as
the [January 2 estimator](../../ISS/20270102-0419/analysis/controls/README.md).
Excess in dB is 10 log10 of the ratio of target power minus flank power
to flank power. The calculation pools linear powers before division.
Only the synthetic inputs have a known, separate background.

| Nominal level and shape | Broadband dB | 112.5 Hz excess dB | 187.5 Hz excess dB | Known addition / same-bin background dB, 112.5 Hz |
| --- | ---: | ---: | ---: | ---: |
| −16 dB flat | −15.618 | +0.696 | −1.307 | +0.737 |
| −16 dB rising | −15.618 | +0.694 | −1.309 | +0.710 |
| −17.65 dB flat | −17.268 | −0.963 | −2.934 | −0.913 |
| −17.65 dB rising | −17.268 | −0.960 | −2.933 | −0.940 |
| North Texas historical alignment | — | −0.955 | −2.241 | — |

At −17.65 dB the 112.5 Hz excess is within 0.01 dB of the historical
full-word value, but the 187.5 Hz estimate differs by about 0.69 dB.
The rising case's 112.5 Hz quarter excesses were −15.46, −11.78, +0.07
and +3.18 dB. The corresponding historical values were nonpositive,
−6.38, −0.15 and +3.31 dB. The synthetic first quarter is entirely
background despite the finite estimate. The measured second quarter
also differs substantially from the historical one. The chosen weights
approximate a time profile and do not reconstruct the North Texas RF.

## Reproduction

Use the repository root. Follow the [ISS preparation instructions](../../ISS/20270102-0419/REPRODUCE.md#inputs-and-build)
through the private harness build. Keep its `study`, `run`, `ISS_WEB` and
`ISS_GEOMETRY` settings. Only the original OR-0 and weaker inputs are
needed. The command below regenerates them without any additional
receiver passes.

```bash
set -euo pipefail
d=_ref/satellites/20270102-reception-margins/iss
sha256sum --quiet -c "$d/inputs.sha256"
out=$(mktemp -d "$PWD/local-evidence/iss-pairs.XXXXXXXX")
nice -n 19 bash "$run/injection/build.sh"
ISS_WORK="$out/input" nice -n 19 bash "$run/replay/prepare.sh" OR \
    "$ISS_WEB/west/OR-ISS-1.adpcm" 1798864080 1798864246 1798864250 0
t="$out/input/trials"
nice -n 19 "$run/injection/inject" "$t/OR-0" "$t/weaker" 878351611 0 -16 0.5
ISS_OUT="$out/ref" nice -n 19 bash "$study/analysis/build.sh"
nice -n 19 bash "$d/prepare.sh" "$t" "$out/control"
nice -n 19 bash "$d/measure.sh" "$out/control" "$out/ref/work/reference"
for file in trials.sha256 energy.tsv results.tsv check.txt
do
    cmp "$d/$file" "$out/control/$file"
done
nice -n 19 bash "$d/receive.sh" "$out/control" "$run/harness"
```

[prepare.sh](prepare.sh) verifies both original inputs. [measure.sh](measure.sh)
changes only the trial list in the archived C++ paired estimator. It
compares every original weaker and North Texas row byte for byte.
[receive.sh](receive.sh) runs each new fixture once with the same
two-calendar, two-worker native CPU receiver, zero frequency prior and
no added clock or mixer displacement. The reference and measurement
outputs never enter reception. The expected value and ordinal are
postconditions. A failed word check is retained in the log even when
the script recognizes a completed replay with zero DATA. Timings and
workspace depend on the host.

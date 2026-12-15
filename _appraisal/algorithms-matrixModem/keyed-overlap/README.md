# Wanted DATA with a second Matrix transmitter

On 2026-12-14 a native Release run on a Ryzen 5 PRO 5650U with four CPU
workers exercised the same C++ simulation and decision checks as the GUI.
Each entry below counts exact intended DATA with a scored quiet closure,
no unexpected receipts and no input gaps. Each cell is one replay per
profile, across five profiles. A positive value means the wrong-key station
was stronger. The two highest interferer powers are development probes only.

| Wrong-key power relative to wanted | 0.5 dB margin | 3 dB margin | 10 dB margin | Total |
| --- | ---: | ---: | ---: | ---: |
| No overlap | 5/5 | 5/5 | 5/5 | 15/15 |
| −20 dB | 5/5 | 5/5 | 5/5 | 15/15 |
| −10 dB | 5/5 | 5/5 | 5/5 | 15/15 |
| −3 dB | 5/5 | 5/5 | 5/5 | 15/15 |
| +3 dB | 5/5 | 5/5 | 5/5 | 15/15 |
| +10 dB | 3/5 | 5/5 | 5/5 | 13/15 |
| +20 dB | 2/5 | 2/5 | 4/5 | 8/15 |

## Profile and channel detail

The three effective path losses below correspond to margins of 0.5, 3 and
10 dB respectively, before the outage. The driver first plans a fixed
waveform per row, then changes the received level relative to thermal noise.
It keeps the desired-to-interferer power ratio at each column's setting.
The extra attenuation in this comparison replaces the Acoustic suite's
fixed 96 dB attenuation. The production suite retains that setting.

| Profile and spread | Rate / spacing (Hz) | Effective loss (dB) | Muted tones | Margins missed at +10 dB | Margins missed at +20 dB |
| --- | ---: | ---: | ---: | --- | --- |
| Acoustic fast, None | 62.5 / 62.5 | 73.48 / 70.98 / 63.98 | 1/32 | — | 0.5, 3 |
| HF IC-7100, HF typical | 6.25 / 6.25 | 155.5 / 153 / 146 | 1/32 | — | — |
| EME GPSDO OCXO, EME focused | 31.25 / 31.25 | 213.5 / 211 / 204 | 1/32 | 0.5 | 0.5, 3, 10 |
| Acoustic sensitivity, None | 0.390625 / 6.25 | 100.6 / 98.12 / 91.12 | 4/128 | — | — |
| Acoustic echoes, Acoustic Worst | 0.390625 / 6.25 | 100.5 / 97.99 / 90.99 | 1/128 | 0.5 | 0.5, 3 |

The nine failures in this 105-case pass all missed the intended word.
An earlier 84-case check with the first four profiles also passed all menu
levels, but HF at 3 dB margin with a +10 dB interferer delivered the intended
word and admitted an extra word instead of closing correctly. Keep the
closure and unexpected-DATA checks. An apparent success at one power
does not imply a reliable interference threshold or key authentication.

### Nearby Acoustic check

Separately, the **Acoustic nearby** row uses the Console's 1 W, 4.21 dB
loss, −73.5 dBm/Hz noise, 60 dB reserve, Auto oscillator environment and
None spread without added attenuation. The plan gave 69.77 dB modeled
margin at 62.5 Hz rate and spacing. Four of 32 tones were interrupted.
The control and all five overlaps from −20 through +10 dB recovered the
word and scored closure. At +20 dB the word was missed. Its peak energy
score was 7.095 against 8.500. Large headroom over the modeled noise
floor did not ensure reception under a much stronger competing signal.

### Nearby Acoustic recovery

The 69.77 dB estimate is relative to background noise. The interfering
station has **100 times** the wanted power at +20 dB. Its transitions
within a 16 ms aperture can spread energy over the small reference band,
raising the local floor and clipping many marks at once. At the intended
onset of one missed capture, 21% of the 32 × 32 energy marks reached the
cap, including only 9 of 32 wanted positions. The standalone control
had 3% capped, including 28 wanted positions. The original receiver's
strongest energy and coherent scores on the missed capture were 6.79
and 14.71 against cutoffs of 8.5 and 20.

For a strong component `A` and a weaker one `s`, the receiver forms
`y (|y|² / P − 1)` from the mixture `y = A + s`, with measured mean
power `P` in that cell. For constant magnitudes the numerator contains
`|A|² s`, which follows the weaker tone even across a frequency change
of A. It also contains the mirror `A² conj(s)`, two smaller terms and
the error in estimating total power. This is a way to extract votes
for the wanted tone, not a clean reconstruction of either transmitter.
The classic observation that cochannel constant-envelope signals produce
amplitude modulation also appears in [ITU-R S.734](https://www.itu.int/dms_pubrec/itu-r/rec/s/R-REC-S.734-0-199203-I%21%21PDF-E.pdf).
The transform, gates and results here are specific to Matrix.

At least two cells in the first aperture must show a smooth beat.
Sampling only four fixed locations missed six openings in a development
set because collisions and outages could cover the probes. The screen
now continues across the word as necessary. Per cell, normalized power
variance must be between 0.00025 and 0.15 and the sum of squared first
differences below the centered sum of squares. These are empirical gates
on this branch. An earlier factor of 0.35 discarded six active cells
in a capture with ten muted tones because of fast ripple during tone
transitions. It then missed the word at the lower carrier-search edge.
A 512-point FFT nominates at most one
of the 32 ordinary bins above 18% of residual energy. Adjacent timing
trials one cell apart reuse overlapping measurements in the same group.

For a fixed word and address under independent uniform keyed placement,
the chance of at least h matches among v nominated rows is at most
`choose(v,h) / 32^h`. This follows by a union bound over h-element
subsets. Nominations are independent of the tested key under this null.
Admission requires at least 16 hits and a negative log10 bound exceeding
the ordinary live trial correction plus 4, including every searched
onset, UTC candidate and payload. The prefix check skips an address only
if even a perfect suffix cannot reach 16. The probability calculation
does not cover a transmitter deliberately matching the tested key.

An existing admission keeps its word, address and detector. Strong
agreement on that same word permits a timing fit on the separated
component, using mean power over the admitted word. Without this step
the raw fit could follow the louder station far enough to lose a
continuation. The receiver sees only mixed samples. Paired diagnostics
used the simulated transmit schedule offline to count capped bins.

#### Replay checks

The 2026-12-14 development check compared the receiver from `7ae6c50f`
with the updated native receiver on identical captured IQ on the Ryzen
5 PRO 5650U with four CPU workers. Nearby Acoustic used the same plan
and 10-bit payload as above. Fresh overlapping keys, noise and scheduled
interruptions were captured once, then replayed in 4096-sample chunks.
These development cases were used to diagnose and adjust the receiver.

| +20 dB check | Original | Updated |
| --- | ---: | ---: |
| Initial one-word captures | 7/10 | 10/10 |
| Additional captures with 1–10 muted tones | 11/24 | 24/24 |
| Three-word messages at eight different timing offsets | 4/8 | 8/8 |

The three-word check used deterministic modulated signals with a
four-tone gap and quarter-turn return each word. All eight updated
replays recovered exact DATA in order and closed after scored quiet.
The permanent native regression includes half-tone and five-eighths-tone
offsets, periodic gaps, a delayed three-word opening, explicit threshold
overrides and two unrelated stations without a wanted signal.

The two carrier-edge checks rotated each of nine saved mixtures by
−15.625 Hz and +15.625 Hz before reception. All 18 replays recovered
the intended word and scored quiet after allowing for transition ripple.
These are transformed versions of existing captures. A separate 48 kHz
PCM loopback used the native audio modulator and capture filters, a
four-tone interruption and a continuous +20 dB competing station.
It recovered the word and closure at all eight offsets in steps of
one eighth of a tone. This check contains no physical room acoustics.

The final nearby preset replay passed all seven powers including the
standalone control. A separate run of **16/16** +20 dB cases passed
with fresh noise and keys, using propagation seeds
`0x70c4f111b92d0a9f XOR (j × 0x9e3779b97f4a7c15)` modulo 2⁶⁴ for
j = 0 through 15. The outages muted 2–10 of 32 tones. This comparison
uses the existing `Acoustic nearby` scenario, replacing its single seed
and selecting the +20 dB level. The GUI test selection is unchanged.

At low wanted signal levels, the final **Acoustic fast** comparison
passed 20/21. It missed the 0.5 dB margin case with +20 dB interference.
The 3 dB case at that level passed this time and missed in another
fresh-key run during development. All three tested margins passed
through +10 dB in both runs. These are bounded regression checks.
They establish neither a general +20 dB capture limit nor a false-opening
rate in continuous interference.

#### Receiver cost

Single local timing pass after builds and tests ended, same four workers
and matched inputs. Times exclude signal generation. Controls cover
3.136 s of input each. The two-station value averages two noise seeds
with unrelated keys at a 20 dB power difference. No control admitted
DATA on either receiver.

| Mean elapsed receive time (s) | Original | Updated |
| --- | ---: | ---: |
| Thermal noise | 1.594 | 1.661 |
| One unrelated station | 1.578 | 1.655 |
| Two continuous unrelated stations | 1.559 | 1.974 |
| Ten initial nearby captures at +20 dB | 0.385 | 0.314 |
| Seven of those already recovered originally | 0.292 | 0.312 |
| Eight delayed three-word messages | 0.511 | 0.073 |

These figures include blind acquisition and the subsequent scored
intervals. Avoiding a prolonged blind search after a miss explains
the improvement for messages. The additional CPU work is most visible
with two continuous unrelated stations, about 27% here. Those checks
still ran faster than real time on this processor. The short timings
include run-to-run variation and do not qualify sustained capacity.

### Cost of a missed opening

Acoustic Worst used 0.17–0.26 s of receiver service on successful openings.
At +10 dB and 0.5 dB margin a miss took 137.7 s. The two +20 dB misses took
80.62 and 76.47 s. Each missed opening leaves blind search active through
the remaining capture, whereas an admitted word advances to scheduled
quiet. The ordinary 20 ms timing grid allows about 16,384 candidate starts
in 327.68 s. This is a geometry estimate. These service times exclude
rendering and include concurrent local build and test load.

## Method and limits

The five-profile comparison uses the suite oscillator and spread declarations, one ten-bit
word and one scored quiet interval. HF and EME use a 3 dB planning reserve.
The two sensitivity-oriented Acoustic profiles request 96 dB and the fast
Acoustic comparison requests 3 dB. Within each profile the UTC opening,
propagation seed and scheduled interruption are held fixed across all
levels. The interruption is drawn within the 0.5 dB case's energy allowance.
The GUI independently randomizes its cases. Every replay gets fresh noise,
and every overlapping transmission uses a fresh temporary key. The
interferer sends through the outage and closure. It shares the RF shift
trajectory until any wanted-radio restart and has its own phase and
diffuse channel. The receiver gets only mixed IQ.

This is a regression comparison. It measures one competing station with
the same waveform geometry in a linear simulated receiver. It does not
measure field delivery probabilities, analog clipping, converter switching
spectra, conducted coupling, or the detectability of a particular device.

## Reproduce the comparison

Build the native simulation target and use the same libraries for the
driver. Run from the repository root with the development Ninja build.

```sh
mkdir -p local-evidence/keyed-overlap
cmake --build build/dev --target matrix_simulation
python3 - <<'PY'
import shlex, subprocess
build = "build/dev"
commands = subprocess.check_output(["ninja", "-t", "commands", "matrix_simulation"], cwd=build, text=True)
link = shlex.split(commands.splitlines()[-1])
start = link.index("-o") + 2
libraries = link[start:link.index("&&", start)]
subprocess.run(["c++", "-std=c++20", "-O3", "-I../../include", "-I../../src",
                "-I../../", "../../_appraisal/algorithms-matrixModem/keyed-overlap/measure.cpp",
                "-o", "../../local-evidence/keyed-overlap/measure", *libraries], cwd=build, check=True)
PY
local-evidence/keyed-overlap/measure --workers 4
```

Append a quoted profile name such as `"Acoustic echoes"` to select just that
row. Remove the temporary binary and any captured logs after checking the
result. Fresh keys and noise mean individual outcomes can vary.

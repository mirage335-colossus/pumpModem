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

# Controlled ISS FM receiver experiment

**Every added signal here is synthetic.** This experiment tests whether
the production receiver can recover a known signal in one recorded
web-radio background. It cannot establish whether the ISS relayed any
transmission. The signal has no measured path loss or satellite oscillator
error. The Oregon receiver was below the ISS horizon during the synthetic
word. This pre-transmission interval deliberately excludes reception of
the station's actual word.

## Fixed inputs

The [conversion log](prepass.log) identifies the original Oregon ADPCM
prefix, arrival times, geometry and modeled tracking transfer. The UTC
excerpt spans 1798864080 to 1798864246. Its nominal 12 kHz IF projection
is unmodified in the background control. Packet arrival scatter at the
1st and 99th percentiles differs by 110.5 ms. The synthetic word is aligned
to that reconstructed sample timeline. Actual web latency remains unknown.

The [offline generator](inject.cpp) reads the GUI's saved public calendar.
The native Amateur key, public UTC ordinal 878351611 and actual message
encoder produce a single 10-bit word, 1004 (`ab3pi`), at UTC 1798864099.328.
This ordinal belongs to the control only. Each trial uses the same
20.48 s compact FM waveform and seed 25544.

1. The production `TransmissionWordContext`, `AudioWaveform` and asymmetric
   `FmExciter` generate the 48 kHz drive with normal FM playback amplitude.
   The production `FmRepeater` adds 67 Hz access modulation, uplink noise
   at its default 65 dB-Hz, discriminator and 300–2750 Hz voice filtering,
   then remodulates. Successful access, a steady uplink and one active user
   are assumptions. The optional SSB cutoff is set to 24 kHz here so that
   the full FM envelope reaches the modeled IF. The generator compensates
   the 216-sample FIR delay and verifies every output magnitude against
   unity. The carrier and unwanted sidebands remain in the signal.
2. The complex signal follows each recorded 50 ms tuning segment's
   residual Doppler and slope, with continuous phase. A constant
   displacement is added before filtering. A zero-padded 1,048,576-point
   native FP32 FFT applies the interpolated combined magnitude from
   `IF-response.csv`. The source of the magnitude interpolator is the
   archived RS-44 converter. The measured HF IF magnitude is a proxy for
   the UHF response. Phase is modeled as zero, and no mechanical tuning
   latency or switch transients are modeled. The injected signal bypasses
   web encoding, RF filtering and propagation. The background retains
   web impairments.
3. The projected real signal is added to the existing 12 kHz IF. A fixed
   0.5 linear pad applies to the **entire** recording, signal and background
   alike. Overflow aborts the padded run. The time table and public session are
   copied unchanged. Each output has a `SYNTHETIC.txt` provenance label
   outside the receiver inputs. No artificial quiet tail is added.

Requested level in dB compares total FM power before measured IF filtering
with the broadband power of the projected background during the word.
Realized level compares the filtered added signal to the same background.
Neither quantity is a tone SNR, a receiver noise density or an absolute
sensitivity. The paired offsets test acquisition with an unchanged
±2.5 kHz steering interval. Each run uses a single native pass over both
Auto calendars. Individual detector scores and thresholds are dimensionless.

## Matched results

The DATA threshold was 9.0151. Every successful case recovered calendar
0 and ordinal 878351611, followed by five scored quiet intervals and a
completed GUI history row exporting `ab3pi`. No input gaps occurred. The
scout and the residual carrier decision are separate estimates.

| Control | Added displacement | Requested level | Realized level | Scout / residual Hz | Score or negative maximum | Outcome |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| [Minus](minus.log) | −2300 Hz | −8 dB | −6.969 dB | −2390.625 / +93.75 | 13.4344 | Complete |
| [Center](center.log) | 0 Hz | −8 dB | −7.618 dB | −93.75 / +93.75 | 13.7284 | Complete |
| [Plus](plus.log) | +2300 Hz | −8 dB | −8.813 dB | +2156.25 / +156.25 | 15.5365 | Complete |
| [Weaker](weaker-confirm.log) | 0 Hz | −16 dB | −15.618 dB | Unsupported / 0 | 10.6617 | Complete |
| [Faint](miss-repeat.log) | 0 Hz | −50 dB | −49.618 dB | Unsupported | 6.1710 | No DATA |
| [Background](background.log) | — | — | — | Unsupported | 6.1601 | No DATA |

An [initial expectation of no DATA at −16 dB](weaker.log) failed.
An independent invocation checked the identical input against the exact
expected ordinal and word. The gain reduction from the centered trial was
8 dB. These points do not locate a sensitivity threshold. Repeated trials
share background and waveform, so no population success rate follows.
The two displaced tests establish tolerance at those two points, with
the measured IF proxy, a settled relay and this noise realization.

The first unpadded attempts at 0 dB and at −2300 Hz with −8 dB
would have exceeded unit magnitude during the injection and produced no
fixtures. The [exploratory unpadded center](weak.log) passed the original
injection-window guard. A later whole-file check rejected its regeneration
because the original tracked web background contained two samples over
unit magnitude outside the affected region. The [headroom check](headroom.log)
found the same 1.11158 peak before and after injection. The largest changed
sample was 0.963902. Doubling the padded center file recovers the exact
original input hash. [verify.cpp](verify.cpp) reproduces this historical
control for offline comparison only. Its [second replay](weak-repeat.log)
gave the same recovered word and score. Moving only the receiver's
time coordinates [60 s earlier](early.log) preserved scout support
but yielded no DATA or completion, with maximum score 5.8343.
The matched results above use the
common pad for every injected signal. No hardware playback is involved.

The [first faint run](miss.log) printed a zero-DATA summary. Editing a
wrapper while it was running caused a shell parsing failure after the
receiver returned, so that wrapper exited 2. A [symlinked input](symlink-rejected.log)
was rejected before any checks by the saved-recording reader. The repeat
uses a real directory and verifies the same bytes for all three input
files. These setup failures are separate from receiver decisions.

## Reproduction

Use the repository root and private copies of this study's injection,
replay and harness directories. Build the converter and diagnostic as
described in their own guides. Keep the source recordings immutable.
Point `web` to the directory containing `west/OR-ISS-1.adpcm` and its
adjacent packet table. Use a fresh trial destination.

```sh
set -eu
study=local-evidence/iss-20270102
web="$study"
d="$study/injection"
export ISS_INJECTION_WORK=$(mktemp -d local-evidence/iss-controls.XXXXXXXX)
export ISS_GEOMETRY="$study/geometry"
nice -n 19 bash "$d/build.sh"
ISS_WORK="$ISS_INJECTION_WORK" bash "$study/replay/prepare.sh" \
  OR "$web/west/OR-ISS-1.adpcm" 1798864080 1798864246 1798864250 0
for trial in center minus plus miss background weak early
do
    bash "$d/trials.sh" "$trial" || exit 1
done
# The original negative expectation fails after correct reception.
bash "$d/trials.sh" weaker || grep -Fx 'Negative control admitted recorded DATA' "$ISS_INJECTION_WORK/weaker.log"
bash "$d/trials.sh" weaker-confirm
```

The [runner](trials.sh) checks the unchanged session and timing bytes,
records hashes, then invokes the native receiver with all public calendars.
The ordinal and payload are checked against emitted receipts only. The
normal desktop can independently open a synthetic trial's `capture.tsv`
via Replay pass. Its separate evidence must identify the synthetic source.

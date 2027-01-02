# ISS UHF playback and sensitivity checks

Read [the field record](README.md) first. No test here identifies the
contents of a live packet. The only verified deliveries came from **new
synthetic transmissions** combined with real recorded background. Binary
test inputs preserve the original field evidence and an independent
synthetic record. The expected message is never an acquisition input.

All signed offsets and injection levels here apply to **ISS stripes**.
For SONATE-2, the [scheduled detector](../../../../docs/satellite-tunnel-reception.md#scheduled-echo-reception)
uses raw IF and public field timing. Its live Round Rock result and
separate tests with added frequency error have their own evidence.
No ISS result here changes the SONATE-2 transmit profile or its measured
replay outcomes.

## Native field receiver

[The offline driver](../../../../_appraisal/algorithms-matrixModem/iss-tunnel-replay/replay.cpp)
links the same C++ libraries as the GUI tests. It uses
[the field reader](../../../../tests/matrix_field_capture.hpp), the
[GUI's live listener selection](../../../../src/gui/tunnel/session.cpp),
[IF projector](../../../../src/gui/tunnel/packet_carrier.cpp),
[sideband tracker](../../../../src/tunnel/tracking.cpp) and
[stream receiver](../../../../src/tunnel/stream.cpp).
It creates a fresh listener group per site, channel 0, AMATEUR zeros,
`iss-uhf`, Auto 50× and 100×, page and bulk. It checks delivered messages
both during capture and after finish. A GNU link wrapper logs 50× page
decisions without changing their contents. The original main replay also
ran without this wrapper. These are receiver-library checks. The
[desktop comparison](desktop/README.md) records separate GUI evidence.

For each contiguous fragment the script selects the last byte cursor
received by its stop time. It estimates the first-sample UTC as the
first percentile of packet arrival time minus audio duration through
that cursor, less any assumed extra lag. Network timing is approximate.
A centered 127-tap Blackman-windowed Hilbert projection discards the
unsupported 63 samples at each end. The analytic signal is mixed
continuously by 12 kHz plus dial minus the predicted received frequency,
interpolated from each site's one-second orbit. The 48 kHz real output
models a dechirped IF. The normal GUI projector then maps the center to
550 Hz and retains the upper audio sideband. The tracker handles any
remaining specified correction. Input blocks are at most 960 samples.
A discontinuity resets waveform state across files. Missing intervals
have no fabricated votes.

NG5P's predicted USB carrier fell from about 5161 to 2065 Hz over the
main analysis. Some lower sideband content could already have fallen
outside the original passband. Conversion cannot restore absent energy,
reverse ADPCM loss, calibrate receiver gain or recover local IF.

| Field replay | 50× page candidates | Assembly attempts | Verified messages |
|---|---:|---:|---:|
| [Arkansas main through 11:10:16](replay/ar.txt), 189.94 s | 21 | 19 | 0 |
| [Short and main through 11:09:30](replay/pair.txt), 5.81 + 143.94 s | 17 | 2 | 0 |
| [Include initial bad cuts](replay/all_lag0_mix0.txt) | 17 | 2 | 0 |
| [Short and main with 400 ms additional lag](replay/pair_lag0.4_mix0.txt) | 20 | 29 | 0 |
| [Assume −3 kHz](replay/pair_lag0_mix-3000.txt) / [assume +3 kHz](replay/pair_lag0_mix3000.txt) | 2 / 2 | 0 / 0 | 0 / 0 |
| [Oregon 1](replay/oregon.txt), 160.37 s below horizon | 16 | 8 | 0 |
| [Oregon 2](replay/oregon2.txt), 168.69 s below horizon | 19 | 14 | 0 |

The 17 candidates include 14 distinct ordinals. Under the assumption of
one fresh train starting at ordinal 0, only 11 lie in 0–61. Even crediting
all 11 gives at most 44 distinct bytes, below the [54 byte minimum](../../../../include/datapump/tunnel/security.hpp).
This conditional bound is specific to the paired replay. The diagnostic
`hit` times use approximate start labels, not true PTT timestamps.
Candidate counts of similar size in below-horizon recordings show why
they cannot establish relay activity. No attempt was made to combine
unrelated sites or tune hypotheses using an expected payload.

## Controlled receiver measurements

A separate [public test record](replay/controls/fixture.bin) was sealed
once for `ab3pi` with timestamp 1798887741. It is unrelated to any random
material the transmitting GUI actually generated. The test sender takes
the first 32 page stripes at 50×. Each frame uses AB3PI, ARISS, repeated
path, 18 leading and four trailing flags, the native 12 kHz IF model,
2 kHz deviation, no extra drift, fading or added synthetic noise. There
is no simulated uplink failure, capture effect or digipeater rejection.
Every field is present. This is a **downlink** test.

The two 80 s backgrounds are Oregon 1 at +20 to +100 s and Arkansas main
at +220 to +300 s. The latter begins below 3° elevation after the
scheduled TX window. It is not a guaranteed RF silence recording.
Background is the full reconstructed waveform including any interference.
Its RMS was 0.231861 and 0.258588 respectively. The injection amplitude
is the background RMS divided by the first centered simulated packet RMS,
times 10 raised to the reference dB divided by 20. This holds the excitation
constant across offsets and lets the model filter attenuate shifted packets.
The [per-case logs](replay/controls/) include achieved packet-to-background
power ratios. A dB value here is **relative to this broadband digital
background**, without RF calibration or normalization to receiver noise
bandwidth. It cannot be subtracted from a GUI planning margin.

The first comparison uses 2.5 s per field, 100 ms lead-in and a waveform
discontinuity between fields. Reassembly state persists. This supplies
easier boundary information than an actual pass. Each cell gives exact
ordinal and four-byte matches out of 32, followed by whole-page recovery.
Each run used the same page and background. Repeated levels are paired
comparisons, not independent estimates of reliability.

| Centered reference | Arkansas | Oregon 1 |
|---|---|---|
| 0 dB | 32, yes | 32, yes |
| −12 dB | 32, yes | 32, yes |
| −18 dB | 30, yes | 30, yes |
| −21 dB | 11, no | 17, yes |
| −24 dB | 0, no | 0, no |

At a 0 dB reference both backgrounds returned all 32 stripes and one
page at **±300 Hz** and **+3000 Hz** with no correction. Both missed
**−3000 Hz** entirely. The simulated packet-to-background levels at
[+3000 Hz](replay/controls/ARd0_f3000_a0.txt) and
[−3000 Hz](replay/controls/ARd0_f-3000_a0.txt) were −0.0422 and −0.0419 dB
before projection. The failed case had slightly more total signal energy.
Providing the signed ±3000 Hz to the standard mixer recovered 32 and
one page at each sign. Offset sign means RF minus predicted RF.
This demonstrates digital recentering when the offset is
known. It does not establish symmetric blind tolerance, explain which
spectral lines enabled the positive offset or characterize intermediate
offsets. The actual front end is a one-sided projection of real IF.

## Continuous control and measured frequency correction

A second run exported 48 kHz mono S16_LE after adding 2 s of quiet and
scaling by 0.4 without clipping. It used no gaps between fields.
The manual-input comparison used 1200-sample blocks and no tracker.
[Center at −18 dB](desktop/center.txt) delivered at 41.75 s.
[+3 kHz at −12 dB](desktop/positive.txt) delivered at 79.25 s.
[−3 kHz at −12 dB](desktop/negative.txt) and
[actual Arkansas main through 11:09:30](desktop/live.txt) delivered
nothing. Both successes preceded end-of-input.

The **offline** buffered experiment ran the GUI's existing
`PacketCarrier::consume_if` numeric echo estimator on only the first
10 s of each dechirped file. A fixed 437.825 MHz reference represents
the already Doppler-corrected IF. It supplies no injected frequency,
packet boundaries or reference message to the estimator. With at least
three distinct measurement times spanning at most 50 Hz and a median
within ±4 kHz, use the upper median. Otherwise retain zero. Feed the
buffer and the remaining audio once through the native listener, with
no retune, second history, payload-directed search or retry. The ten
seconds and consensus rule are exploratory choices tested on this same
data. This selection rule is absent from the production ISS GUI.

| Continuous input | Estimates in 10 s | Applied Hz | Result with buffer | Result discarding first 10 s |
|---|---:|---:|---|---|
| [Arkansas real](replay/buffered-live.txt) | 0 | 0 | none | [none](replay/blind-live.txt) |
| [−18 dB centered](replay/buffered-center.txt) | 0 | 0 | ab3pi | [ab3pi](replay/blind-center.txt) |
| [−12 dB +3 kHz](replay/buffered-positive.txt) | 0 | 0 | ab3pi | [none](replay/blind-positive.txt) |
| [−12 dB −3 kHz](replay/buffered-negative.txt) | 11 | −2999.9993 | ab3pi | [ab3pi](replay/blind-negative.txt) |

The +3 kHz result used the uncorrected path. This detector did not find
that carrier. A separate full-file diagnostic also found zero estimates
for [the field file](replay/carrier-live.txt) and [positive offset](replay/carrier-positive.txt),
[one centered](replay/carrier-center.txt) and [128 negative](replay/carrier-negative.txt).
The failed early-discard run argues for preserving the audio. Further
qualification needs independently recorded ISS replies, varied initial
quiet time, different FM deviations, interference, drifting residuals,
half-duplex gaps, and overload checks. No signed tolerance range,
success probability, real-time capacity or extra live dB margin follows
from these finite tests. The off-air page was never recovered.

### What the running application can correct

The [IF projector](../../../../src/gui/tunnel/packet_carrier.cpp) accepts
a measured RF displacement up to 4000 Hz in either direction. It mixes
**before** the narrow filter. The frequency has to be supplied. In
[Manual ISS reception](../../../../src/gui/tunnel/session.cpp) the app
uses the default zero displacement. In tracked reception its mixer
follows the predicted motion relative to the actual dial. The additional
raw-field search is gated on a scheduled page receiver. The ISS stripe
receiver lacks that field timing. Enabling IF in Manual does not give
it the scheduled detector.

There are two separate barriers to using the offline result during a send.

* [Radio control](../../../../src/gui/tunnel/radio.cpp) requires a scheduled
  FM-D split, paired capture and a bandwidth check for echo IF. The
  [rig](../../../../src/satellite/rig.cpp) rejects a simultaneous USB-D
  receive plan and echo IF. The ISS exchange prepares a USB-D reply dial.
  The scheduled SONATE-2 branch also sets up a grid of fields, a pilot
  buffer and reply deadlines specific to that waveform. Changing just
  the echo flag cannot implement the corresponding ISS hardware sequence.
* Ten seconds of initial audio exceed the live four-second capture queue.
  A receiver would have to keep draining capture, tolerate changes of
  dial and gaps under PTT, and preserve usable stripes while it acquired
  a residual offset. Applying a single median for the whole pass assumes
  a persistent error and no conflicting carriers. The positive-offset
  example failed to yield a measurement even on a continuous input.
  Discarding the early audio lost the message in that example.

The bounded result here is that **the existing mixer can use a known
correction**. For automatic operation, test offset acquisition on fresh
captures, changes of sign, silence and unrelated stations before relying
on it. Keep the residual local to the downlink and keep one stripe
history. The study changed neither the radio profile nor automatic
acquisition in the application.

## Reproduce

On Linux x86-64 with GNU ld, the development Ninja profile and the
`test_tunnel_gui` library dependencies built via
[`./build.sh test tunnel`](../../../../docs/building.md), run from the
repository root. The [build helper](../../../../_appraisal/algorithms-matrixModem/iss-tunnel-replay/build.py)
reuses the native test link command. The detector diagnostic depends on
the recorded C++ ABI. It performs no radio I/O.

```sh
python3 _appraisal/algorithms-matrixModem/iss-tunnel-replay/build.py
probe="$PWD/local-evidence/iss-replay/probe"
out=$(mktemp -d "$PWD/local-evidence/iss-replay/run.XXXXXX")
cd _ref/satellites/ISS/20270102-1102
sha256sum --check --quiet SHA256SUMS
"$probe" uplink "$out/uplink.wav" > "$out/expected.txt"
atest -h -F 0 -B 1200 -P E+ -D 4 "$out/uplink.wav" > "$out/decoded.log"
"$probe" field main 0 0
"$probe" field pair 0 0
"$probe" field oregon 0 0
"$probe" control AR -18 0 0
"$probe" control OR 0 -3000 -3000
mkdir -p "$out/desktop"
"$probe" continuous "$out/desktop/live.raw" live 0
"$probe" continuous "$out/desktop/center.raw" -18 0
"$probe" continuous "$out/desktop/positive.raw" -12 3000
"$probe" continuous "$out/desktop/negative.raw" -12 -3000
manifest="$PWD/desktop/pcm.sha256"
(cd "$out" && sha256sum --check --quiet "$manifest")
"$probe" buffered "$out/desktop/negative.raw"
"$probe" discard "$out/desktop/positive.raw"
```

The optional `atest` command needs Dire Wolf. The 48 kHz uplink file
uses the native sender's default flags, 100% digital level, signed
16-bit samples and 250 ms of silence between packets. The silence is
for decoder separation only. Each expected row contains zero-based
index, waveform samples and payload hex. The decoder's frame dump after
CRC verification must start with the following bytes, followed by the
entire indexed payload in order.

```text
82 a0 b4 88 a0 62 e0 82 84 66 a0 92 40 60 82 a4 92 a6 a6 40 61 03 f0
```

These encode APZDP1, AB3PI and ARISS with the repeated bit clear, UI
control and PID. The [comparison](rf-check/uplink.tsv) records the payload
digests after byte comparison. The test bypasses the physical radio,
transmit schedule, orbital tuning, collisions and onboard receiver.

`field` takes main, pair, all, oregon or oregon2 followed by extra lag in
seconds and a signed mixer correction in Hz. `control` takes AR or OR,
reference dB, simulated offset and correction. `buffered`, `discard` and
`full` use the same continuous file. Full scans the entire input and only
decodes if it gets at least three estimates. The original detailed runs
used separate temporary entry points. The consolidated driver reproduced
the main and paired field logs, the Arkansas −18 dB control, all four
continuous PCM digests and listener logs, and the buffered negative result.
Minor formatting and numerical differences can occur on other toolchains.

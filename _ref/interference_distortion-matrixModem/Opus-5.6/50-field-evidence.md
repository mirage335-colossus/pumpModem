# What the live recordings show

27 December 2026 · research note · Opus 5.6 · new measurements on the
[archived recordings](../../satellite/Astra-6.3/measurements/), with methods and
commands in [measurements/](measurements/README.md)

## The short answer

1. **The loss is real and is reproduced here.** Beside the recorded New Mexico
   line, the native receiver needed 14 to 18 dB more signal than in white noise.
   This was in FP32.
2. **The cause is statistical**, as [note 10](10-the-problem-and-the-present-receiver.md#how-one-line-spoils-a-word)
   explains. One line enlarges the divisor of every word score.
3. **The live JO-97 message decodes without any added filter** once it is centred
   offline and the receiver's own background estimate is allowed to run. The
   field configuration appears to have switched that estimate off.
4. **Each filter tried here recovered most of the loss**: to within 0 to 5 dB
   of white noise.
5. **The New Mexico line is not a clean carrier.** It is steady on average but
   20 to 30 Hz wide.
6. **These recordings contain lines, not pulses.** Apart from lines, the VHF and
   UHF web recordings are close to Gaussian noise.

## The lines

A census took the strongest lines in 25 archived recordings, in the audio frame
and at fixed radio frequency
([table](measurements/line_census.out.tsv)). Four lines were then measured
closely ([output](measurements/line_profile.out.txt)):

| Line | Strength within ±60 Hz | Share of it within ±6 Hz | Its phase coherence halves in |
|---|---:|---:|---|
| New Mexico, 145,870,365 Hz (JO-97) | 37 to 38 dB-Hz | about 35% | 16 to 32 ms |
| New Mexico, 145,931,450 Hz (TO-108) | 39 dB-Hz | about 30% | 16 to 32 ms |
| Fort Worth, 145,931,900 Hz | 32 dB-Hz | about 80% | about 0.13 s |
| Fort Worth, 145,872,417 Hz | 22 dB-Hz | about 75% | about 0.06 s |

37 dB-Hz is 19 dB above the noise in one 16 ms look.

**What this says about the New Mexico lines:**

- **Their strength is nearly constant while their phase wanders.** That is an
  oscillator with jitter, not a noise-like or keyed signal `[inference]`.
- Each has a weaker companion about 2,250 Hz below it, which suggests one
  source or one mechanism.
- One line was about 90 Hz away from its position of the day before. That is
  0.6 parts per million, typical of a crystal and far too steady for a
  free-running power supply.
- **The source is still unknown.** The receiver itself, a nearby device and a
  distant carrier all remain possible.

**What it means for a filter.** Fitting a sine over a second and subtracting it
would remove little, because the line forgets its phase within two looks. A
notch or weight some tens of hertz wide can work. To remove its skirts the
gap must be wider than the line looks.

**Fort Worth is different.** Its lines are narrow, and there are several. One
has sidebands 60 Hz away, about 14 dB down, so it is linked to the mains.
The same birdies appeared on two days, shifted by 18 to 61 Hz. A station could
therefore keep a list of its own birdies as a hint, with about 100 Hz of
tolerance. Two days at one station do not establish that for others.

**A caution from RS-44.** The census reported many "lines" of 20 to 22 dB-Hz in
the New Mexico RS-44 recording. Most are probably the wanted 1.28 s Matrix
tones. A detector with a short memory would have removed the message. No strong
birdie was found there, so why attenuation rescued word 4 is still unexplained.

## The background without the lines

Rms over mean envelope is 1.05 dB for Gaussian noise
([table](measurements/background_shape.out.tsv)):

| Recordings | Rms over mean envelope | Peaks exceeded 0.1% of the time |
|---|---:|---:|
| Gaussian reference | 1.05 dB | 6.5 dB over the median |
| Web receivers, 2 m and 70 cm | 1.05 to 1.5 | 6.7 to 12.4 |
| Station radio, satellite audio | 1.1 to 1.3 | 7.3 to 9.5 |
| Station radio, 80 m, one of two clips | 1.63 | 14.6 |

- The station radio's passband varies by about 5 dB between its 10th and 90th
  percentile frequencies, before any interference.
- Its level moved from one second to the next by as much as 2.7 dB (90th
  percentile of a clip) on satellite audio and 11 dB on HF, where gain control and other signals share the
  passband.
- The 80 m and 40 m clips contain many lines of 20 to 44 dB-Hz, most of them
  other stations. **HF, not the satellite bands, is the harder test in this
  archive.**

These clips are short, few and from winter. They contain no thunderstorm and no
arcing power line.

## The live JO-97 message

The field study recovered this message by filtering it before the receiver. The
same 400 s recording, with the same frequency and time alignment, was replayed
here through the present receiver ([output](measurements/live_jo97.out.txt)):

| Search windows | Satellite tracking | Added filter | Result | Score | Cutoff |
|---|---|---|---|---:|---:|
| One, as in the field replay | On | None | No DATA | – | – |
| One | On | Each of five filters | Decoded, complete | 12.5 to 13.5 | 9.06 |
| Six | **Off** | None | No DATA | – | – |
| **Six** | **On** | **None** | **Decoded, complete** | **21.3** | 9.25 |
| Six | On | Each of five filters | Decoded, complete | 20.9 to 21.0 | 9.25 |

- Every success returned the same word the field study found, 1004.
- **The deciding part appears to be `SatelliteFloor`**, the receiver's own
  background estimate. It runs only with six windows **and** tracking, and neither
  alone was enough. In the source, nothing else that tracking switches on could
  produce a first word. The replay does not record the estimate acting, so this is
  an inference by elimination.
- With it running, an extra filter gave no benefit on this message. Scores fell
  slightly.
- It also decoded with the audio moved by 100, 200 and 300 Hz either way.
- **Without the offline centring it returned nothing.** The signal lay 1,668 Hz
  from the predicted downlink and the search reached ±435 Hz. Interference was
  therefore one of two obstacles during the pass.
- With the clock wrong by 10 minutes, one hour or two hours either way, it
  returned nothing.

**What this does not show.** It is one message. Its centre frequency and time
alignment came from the field study's offline work. That the field replay used one window is inferred from
its logged cutoffs, 7.13 and 9.06, which this harness reproduces with one window
and not with six. The field binary itself was built separately. TO-108 and SO-131
profiles cannot use the estimate at all, because they have fewer than 20 looks per
tone.

## The native receiver beside real interference

The [harness](measurements/decoder_threshold.cpp) links the built receiver. It
adds one word, with random frequency and payload, at evenly spaced places in a
recorded background, and finds the least C/N0 at which the word decodes. The background is Doppler
corrected first, so a fixed line slides as it did live. The word's time is known
within a 0.6 s search, which is easier than live reception. The New Mexico column
uses the TO-108 recording and its line at 145,931,450 Hz.

The tables give medians in dB-Hz. Steps are 0.75 dB. The one-window and line-gate
rows used 12 trials and the others 16, so differences under about 1 dB mean little.
The filters named after a field record are re-creations. The JO-97 one is an
approximation of the original.

3.125 Bd, 6 copies (JO-97 class, 320 ms tones):

| Receiver and conditioning | White noise | New Mexico | Fort Worth | West Virginia, no strong line |
|---|---:|---:|---:|---:|
| **One window, as in the JO-97 replay** | 17.8 | **35.0**, half never decoded | 26.0 | 18.5 |
| Six windows, tracking off | 14.0 | 32.0 | 20.8 | 14.0 |
| Six windows, tracking on (`SatelliteFloor` active) | 14.0 | 15.5 | 17.8 | 14.0 |
| … after the RS-44 record's filter | 14.0 | 17.8 | 14.8 | 14.0 |
| … after the TO-108 record's filter | 16.2 | 17.0 | 16.2 | 15.5 |
| … after the JO-97 record's filter | 14.8 | 15.5 | 14.8 | 14.8 |
| … after a past-only line gate, new here | 14.0 | 18.5 | 15.5 | 14.0 |

15.625 Bd, 16 copies (TO-108 class, 64 ms tones, never eligible for
`SatelliteFloor`):

| Receiver and conditioning | White noise | New Mexico | Fort Worth | West Virginia |
|---|---:|---:|---:|---:|
| One window | 19.2 | 33.5 | 23.0 | 19.2 |
| Six windows, tracking off or on | 15.5 | 29.8 | 18.5 | 14.8 |
| … after the RS-44 record's filter | 15.5 | 16.2 | 15.5 | 14.8 |
| … after the TO-108 record's filter | 15.5 | 15.5 | 15.5 | 15.5 |
| … after the JO-97 record's filter | 15.5 | 16.2 | 15.5 | 15.5 |
| … after a past-only line gate, new here | 14.8 | 17.8 | 16.2 | 14.8 |

No trial returned a wrong word.

### What the tables say

- **The single-window search was itself costly.** It needed about 4 dB more than
  six windows in white noise, because it adds energy over ±435 Hz. With the
  line it was the worst case of all. The field study's JO-97 replays used this
  setting.
- **Existing code already helps where it is allowed to run.** `SatelliteFloor`
  turned 32.0 into 15.5 at New Mexico, and it recovered the live message. It is
  not available to profiles with fewer than 20 looks per tone or with one
  window.
- **It is not complete.** With the narrower Fort Worth lines it left 3.8 dB, where
  a filter in front left 0.8.
- **Filters are not free.** The TO-108 filter cost 2.2 dB on clean noise with
  320 ms tones, because its 0.9 s reference holds much of the wanted
  tone. It cost nothing with 64 ms tones.
- **The new line gate is not the best option.** It uses only the past and
  cost nothing on clean noise, but it left 3 to 4.5 dB at New Mexico,
  where the line's skirts reach past the gate. Past-only operation is a
  requirement live; all three record filters looked into the future.

### Line strength and shape

With a clean synthetic line sliding at 16 Hz/s
([output](measurements/decoder_threshold.out.tsv)), the extra signal needed
without treatment follows the formula in note 10:

| Line | 320 ms tones, measured | Formula | 64 ms tones, measured | Formula |
|---|---:|---:|---:|---:|
| 25 dB-Hz | 6.8 dB | 6.1 | 3.7 dB | 3.2 |
| 30 | 11.2 | 11.0 | 8.3 | 7.6 |
| 35 | 16.5 | 16.0 | 12.7 | 12.5 |
| 40 | over 21 | 21.0 | 18.0 | 17.5 |

- `SatelliteFloor` held the loss to 1.5 to 4 dB from 25 to 40 dB-Hz, then let it
  grow: 10.5 dB at 50 dB-Hz, about 20 at 60. It was weakest at 25 dB-Hz among
  the moderate levels, probably because its trigger did not always fire.
- The RS-44 filter held the loss under 1 dB up to 50 dB-Hz, 1.5 at 60 and
  7.5 at 80 with 320 ms tones.
- **Width hurts it.** A 25 Hz wide line of 37 dB-Hz left a loss of 4.5 to 5 dB
  after that filter with 320 ms tones, and 2.3 dB with 64 ms tones. A clean line
  of the same power left none.

### Pulses

One-millisecond pulses ten times a second, 20 and 40 dB above the noise, cost
the native coded MFSK receiver no more than about 1 dB with one search window, the
only untreated setting tried. **The present scaling of each look to
unit power already protects it**, because a look full of pulse loses its
weight. This was one simple pulse pattern. Denser pulses, or pulses together with
a strong line, were not tried on the native receiver.

## Limits

- One word per trial, 12 to 16 trials per cell, two profiles, three real
  backgrounds from one afternoon.
- The word was added after the remote radio, so gain control and radio
  overload are not represented.
- No fading, and the added word had no drift of its own.
- The record filters were tuned on some of these same recordings. **Their
  results here are not independent evidence.**
- `C/N0` counts noise against the median background, so interference is not
  counted as noise.
- Only the CPU receiver was run.

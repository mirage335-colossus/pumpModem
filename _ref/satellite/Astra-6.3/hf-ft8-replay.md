# Terrestrial FT8 reception on IC-7100 audio, 22 December 2026

**On the first sweep, the refined ordinary receiver decoded 36 FT8
bursts, and historical search contributed four additional bursts.**
The weakest screened example, about −20 dB in 2,500 Hz, was already
detectable by ordinary reception. The extra decodes show the benefit of
revisiting difficult signals, including overlapping transmissions. These
few observations do not establish a sensitivity threshold or a general
improvement in dB.

The [station and background study](hf-background.md) describes the radio
settings and the spectrum on dials without FT8 decodes. The [Matrix
replay](hf-matrix-replay.md) tests which interference-handling techniques
help when the wanted signal really is Matrix FSK. The field measurements
here have no known transmit power or missed-message denominator. They
cannot determine path loss, calibrated receiver sensitivity, the cause of
a quiet band or a Matrix message success probability.

## What was measured

The Cedar Park station sampled each directly receivable terrestrial
FT8 dial once, then revisited two active bands. The receiver used the
IC-7100's USB audio.
The station had vertical antennas for 10 m, 2 m and 70 cm. Sensitivity on
other bands and the installed antenna patterns were unknown. Each capture
used a single fixed USB dial with no satellite Doppler correction. The radio
work was receive-only. The [per-dial results](calculations/hf-ft8-replay.csv)
identify the first sample in UTC, sample count, input SHA-256, audio level,
peak, clip count and search results. A blank level means no qualifying
estimate. The [event table](calculations/hf-ft8-events.csv) gives audio
frequencies in Hz above the dial and seconds from that file's start. It
omits message text. Files are contiguous mono 8 kHz little-endian float32.
Each dial starts a fresh decoder. No prior callsign, slot time, known audio
frequency or radio log is supplied to acquisition.

### Initial sweep

The [preset list](../../../src/legacy/frequencies.cpp) contained **25**
terrestrial FT8 dials. Two, 222.174 and 1,296.174 MHz, had no direct
receive path and are outside the denominator. The remaining 23 supplied
**768 s** of audio. The 3.573 and 7.074 MHz recordings were 48 s each.
The other 21 recordings were 32 s each. Only the five dials below
produced FT8 text. Zero in a short visit does not establish an inactive
band or a receiver failure.

| USB dial, MHz | Ordinary | Added by history | Screened levels | Weakest screened, dB in 2,500 Hz |
|---|---:|---:|---:|---:|
| 1.840 | 1 | 0 | 1 | −15.2 |
| 3.573 | 13 | 2 | 9 | −15.8 |
| 7.074 | 20 | 2 | 12 | −20.0 |
| 10.136 | 1 | 0 | 1 | −3.4 |
| 14.074 | 1 | 0 | 1 | −17.7 |

All 36 ordinary events were also found by the intensive browser. Five
intensive events carried the internal second-pass flag, including the
14.074 MHz burst already found by ordinary refinement. On 7.074 MHz,
each browser also reported one unresolved carrier, excluded above.

**The weakest screened event was found by both searches.** It started
near 08:46:00.62 UTC at 1,887.7 Hz above 7.074 MHz. The estimated
slope was +0.046 Hz/s. The weakest *additional* screened event was
−15.85 dB on 3.573 MHz at 2,538.2 Hz, with a fitted slope of
−0.089 Hz/s. Of the three other historical additions, two overlapped
nearby decoded signals and the third had 4.4 dB variation between noise
quartiles. The latter's apparent −19.65 dB is too uncertain to count
as a demonstrated improvement in the weak limit.

Of 40 events, eight had an overlapping carrier, eight had excessive
noise variation, one met both exclusions and another was near a filter
edge. The remaining **24** had a median estimate of −10.8 dB.
Their fitted slopes ranged from −0.089 to +0.046 Hz/s. Their fitted
starts differed from the nearest 15 s boundary plus 0.5 s by −0.69 to
+0.67 s, median +0.14 s, using the audio provider's timestamps. This
includes unknown transmitter timing, local clock and receive latency.
It cannot separate those terms or be used directly to set the clock.

### Repeat attempts

The first attempt to record a separate 7.074 MHz interval ended with
audio capture recovery and CI-V restore errors. No complete recording
from that attempt was available. Failed acquisition is excluded from
both the search results and the count of quiet recordings.

Two subsequent 48 s recordings completed after reconnecting. They
are the `-holdout` rows and are separate from the initial sweep.

| Repeat, MHz | First sample, UTC | Ordinary | Added by history | Screened levels |
|---|---|---:|---:|---:|
| 7.074 | 09:06:15.659 | 55 | 0 | 3 |
| 3.573 | 09:07:05.604 | 8 | 2 | 6 |

The 40 m repeat was especially crowded. Of 55 bursts, 47 yielded
level estimates. Three started too early and five were too close
to the upper audio edge to estimate the local noise. Of the 47
estimates, 44 had over 3 dB noise variation. The most striking
apparent level, −25.2 dB at 198 Hz,
was at the audio edge with 9.4 dB noise variation. It fails the screen.
Eleven estimated starts were just before sample zero. A partially
captured frame can still pass parity and CRC. Such a frame receives a
level only if the 77 interior symbols used for measurement are present.
A 48 s visit can also include different numbers of usable slots depending
on its start time. Comparing counts alone would confound traffic density,
slot alignment, noise and propagation.

On 80 m the two additional bursts had fitted lowest tones of 967.6 Hz
and 562.7 Hz. The first passed at −14.2 dB. The second apparent
−19.7 dB estimate failed for overlap. The two repeat records took 1.84 s
of ordinary and 15.40 s of intensive browser wall time in this run.
Across all **25 completed captures**, 99 ordinary events plus six added
by history gave **105 resolved FT8 bursts**. Of these, 33 passed the
audio-level screen. They can include repeated messages from the same
station. The follow-up dials were deliberately selected for activity
and should not be pooled with the initial sweep to estimate band use.

### What changed in the search

The [native replay](calculations/hf-ft8-replay.cpp) runs separate
[Legacy browsers](../../../src/legacy/ftx.cpp) on identical PCM.
The main pair is refined ordinary reception and a separate intensive
browser with historical search enabled. The latter also does ordinary
coarse detection. It can revisit retained samples with more candidates,
longer LDPC decoding, frequency and time refinement, a bank of moving
frequency hypotheses and another search after subtraction of up to two
strong signals. The [previous search study](intensive-ft-search.md)
explains which ideas are shared with Matrix. FT8 acquisition, sync,
message validation and coding remain specific to FT8.

Count one event when the mode is FT8 and decoded text, after native
LDPC and CRC checks, is available. The same text within one second and 5 Hz
(both strict inequalities) counts once across searches. A repetition
in a later slot counts separately. Unsupported formats, empty text and
unresolved `<...>` placeholders are excluded. Their carriers still
disqualify a nearby signal from screened level reporting. The CSV separates
`both`, `ordinary_only` and `intensive_only`. Only the last column of those
three measures added coverage. In particular `second_pass` is internal to
the intensive browser. Some such events were also found by refined
ordinary reception. The two optional comparisons use an unrefined
ordinary browser (`plain`) and a single browser with both options
(`combined`). Their additions and losses compare refinement off and on
with history held fixed. CPU times include both FT4 and FT8 processing.
The trajectory and subtraction counters also include work for both modes.

### Interpreting weak levels

The audio analysis uses the [FT4/FT8 reference bandwidth](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf)
and builds on the [recorded FT4 measurements](ft4-received-levels.md).
Only **after** decoding, reconstruct the expected continuous-phase FT8
baseband. Drop the two endpoint symbols. Search ±80 ms about the decoder
alignment at 5 ms intervals. In each 160 ms symbol, correlate the two
80 ms halves with the reference at the decoded carrier. Sum the complex
cross-products separately over the first and last 38 interior symbols.
The strongest sum of the two magnitudes selects the alignment. Phase
advance gives residual frequency, and the two centers are 6.24 s apart.
This is a local linear approximation. A high slope uncertainty, a nearby
transmitter, fading or rapid phase changes can invalidate it. There is
no calibrated Doppler or delay-spread measurement here.

After correcting that linear fit, let `P` be mean squared correlation
magnitude over the 77 interior symbols, allowing independent phase and
amplitude per symbol. Estimate noise power `N` in the same projection
from offsets ±75 to ±300 Hz every 12.5 Hz. Keep only offsets whose
eight-tone span at the fitted midpoint fits within 250–2,650 Hz, and require at least 12.
Use each offset's median over symbols divided by ln 2, then the median
across offsets. This reduces the influence of isolated strong stations.
For circular complex Gaussian noise the power is exponentially distributed
and the population median is ln 2 times the mean. With a rectangular
160 ms projection the noise bandwidth is 6.25 Hz. The equal window
normalizations and the real-input conversion factor cancel, giving

```text
SNR2500 = 10 log10(((P - N) / N) × 6.25 / 2500) dB
```

The screen requires all of the following.

* An available level with positive excess power and the target's full
  eight-tone span inside the same audio limits.
* No other decoded carrier within 55 Hz during overlapping frames.
* No more than 3 dB between the upper and lower quartiles of the offset
  noise estimates.
* At least 3 dB contrast between the on-track power and the mean at
  ±6.25 Hz.

These are reporting heuristics. They do not affect decoder acceptance.
A crowded band can inflate the inferred floor. Selection of successful
messages, timing optimization, a missed interferer or locally lower
sideband noise can bias the level upward. A small interquartile range
is no assurance against common bias. The screen trades coverage for
interpretability and is not a confidence interval. The −18 dB flag is
a descriptive weak-case cut, without implying a sensitivity limit.

## Paired controls and a failure case

One 17 s Gaussian noise realization, seed 721224, was reused for every
synthetic level. The reference waveform starts at 0.55 s, lowest tone
1,201.8 Hz at the frame midpoint, with +0.23 Hz/s drift. For real white
noise of standard deviation `s` the injected peak amplitude is
`s × sqrt(4 × 2500 × 10^(SNR2500/10) / 8000)`. Known-text estimates
exercise the measurement even where blind reception failed.

| Input, dB in 2,500 Hz | Known-text estimate | Refined ordinary | Intensive |
|---|---:|---|---|
| −10 | −10.05 | decoded | decoded |
| −18 | −17.84 | decoded | decoded |
| −21 | −20.68 | missed | missed |
| −24 | −23.51 | missed | missed |
| −18 with −3 dB neighbor 137.5 Hz higher | −18.47 | decoded both | decoded both |
| −18 with −3 dB neighbor 6.25 Hz higher | **−7.51, rejected** | stronger only | decoded both |

When the tones overlapped, history recovered the weak text yet its
apparent level was **over 10 dB too high**. The estimated drift changed
sign. The sideband interquartile range was only 0.87 dB and contrast
still 4.95 dB. This example motivates the separate overlap check.
No FT8 text appeared in the noise-only control or in the initial
48 s 7.074 MHz recording after shuffling 80 ms segments with seed
721225. These controls give no long-term false alarm probability.
The matched trials share noise and geometry. They do not establish a
general detection curve. Each positive synthetic-control callback is
checked against the injected text set.

## Reproduction and limits

The [retained recordings](measurements/hf-ft8-20261222/) allow exact
same-input comparison. They include active, overlapping traffic on
3.573 and 7.074 MHz and the backgrounds on 10.131 and 432.174 MHz used
in [paired Matrix experiments](hf-matrix-replay.md).
A fresh build of the replay calculation reproduced all 102 event rows
in those six files and every per-file result except elapsed time.
The remaining three events came from 1.840, 10.136 and 14.074 MHz.
Unretained dials used temporary local audio. Their hashes identify the inputs
but cannot reconstruct them. The comparison used the CPU Legacy library
from revision `54b48799`, GCC 14.2, AMD Ryzen 5 PRO 5650U and
15,677,412 KiB host RAM. SHA-256 of `libdatapump_legacy_ftx.a` was
`dd9c1ed6e3b894dda6da948749612c51044477ffd534d84c95bd1ece17f2a9aa`.

With the repository's Ninja `build/dev` profile and `test_legacy_ftx`
already built, run from the repository root.

```sh
out=$(mktemp -d)
(
  cd build/dev || exit
  libs=$(ninja -t commands test_legacy_ftx | tail -1 |
    sed -E 's/^.* -o test_legacy_ftx +//;s/ +&&.*$//')
  c++ -std=c++20 -O3 -ffp-contract=off -fno-fast-math -I../../include \
    ../../_ref/satellite/Astra-6.3/calculations/hf-ft8-replay.cpp \
    -o "$out/replay" $libs
) || exit
audio=_ref/satellite/Astra-6.3/measurements/hf-ft8-20261222
"$out/replay" "$audio"/*.f32 > "$out/replay.csv" 2> "$out/events.csv"
"$out/replay" --controls --shuffle "$audio/7074000.f32" \
  > "$out/controls.csv" 2> "$out/control-events.csv"
sha256sum "$audio"/*.f32
```

Across the first 23 dials the two CPU browser runs took about 10.1 s
ordinary and 80.9 s intensive for 768 s of recorded input. The latter
ran 19,548 trajectory windows, 21,867 trajectory refinements and 36
subtractions. Timing was measured once per file under shared machine
load and includes no subsequent level fitting.

The per-dial CSV adds the capture metadata and hashes to native output.
Compare non-timing results by clip, then events by clip and start time.
The console and GUI can have different warm-up, segment boundaries,
available history and producer backlog. These offline times exclude device
capture and rendering. No GPU result or live throughput
qualification is implied.

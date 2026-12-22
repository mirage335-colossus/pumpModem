# RS-44 beacon at Cedar Park, 22 December 2026 UTC

The IC-7100 received three matching **RS44** identifiers while tracking
a 435.601000 MHz reference. They began about 27 seconds apart. The
spacecraft-frame estimate was **435.602348–435.602353 MHz**, roughly
2.65 kHz below the published 435.605 MHz. This is 37–52 Hz below
the [earlier pass estimate](../../../rs44-morning-pass.md#why-the-earlier-receive-offset-could-hide-an-uplink).
The earlier −2,600 Hz trim still places the beacon comfortably in a
USB passband. The remaining error matters in a narrow CW or FSK search.
This result does not isolate beacon temperature, orbit error, receiver
calibration or the offset of a particular transponder channel.

| Clip start UTC | First sample | Peak Hz above reference | Mean bin contrast, dB | Legacy tuned at nearest Hz | 180 ms dot prior |
|---|---:|---:|---:|---|---|
| [15:55:03.81](rs44.wav) | 8,000 | 1,352.53 | 18.5 | `RS?` | `RS44` |
| [15:55:31.81](rs44-second.wav) | 232,000 | 1,349.41 | 16.6 | `RSVE` | `RS44` |
| [15:55:58.81](rs44-third.wav) | 448,000 | 1,347.54 | 16.5 | `RS44` | `RS44` |

Each maximum emerged from a 250–2,800 Hz search. The software dial
fell from 435,594,598 Hz at 15:55:04.782 to 435,593,841 Hz at
15:56:10.862 as elevation fell from 21.4° to 16.0°. A fixed terrestrial
carrier would have moved roughly 757 Hz upwards in this audio window.
The small observed downward change and repeated identifier support
the beacon attribution. No absolute signal strength follows from this.

The 13 dB envelope in every clip gives `.-. ... ....- ....-`. The same
letters were recovered at 10 and 16 dB. The provisional timing rule
splits short and long marks at 0.36 s and separates letters at gaps
longer than 0.36 s, twice the dot length measured in the earlier pass.
It uses the Legacy Morse alphabet without an expected text. In parallel,
a fresh stock Legacy receiver processes each clip at the nearest hertz
with default squelch and adaptive timing, without appended silence.
It gets the full identifier only on the third clip. That is an offline
regression case, not a live identification rate. The recorded windows
were chosen retrospectively around clear keying. A learned speed hint
merits testing across independent passes and different senders before
changing the general-purpose CW receiver.

Extending the source windows to 18 s gave the same three adaptive
results. On one uninterrupted 79 s replay starting at sample 8,000,
the wide maximum was 1,350.29 Hz. Tuning to 1,350 Hz produced
`RS44`, `RS4?`, then an incorrect group, while 1,348 Hz produced
`RS44`, `RS4E`, `RS44`. Proximity to a line and receiver history
both matter. The 180 ms rule gave all three identifiers on that stream.
These longer comparisons describe the source recording. The three
short excerpts preserve the separate, repeatable cases.

Each saved WAV has 96,000 samples, mono signed 16-bit PCM. Start indices
are zero based in the 8 kHz float32 stream. Each excerpt was multiplied
by 0.9 divided by its peak amplitude before Data Pump WAV conversion.
Callback times estimate block ends and include unmeasured buffering.
The reported start times have been rounded to 10 ms. No extra frequency
shift, sample editing, synthetic signal or denoising was applied.

| Object | SHA-256 |
|---|---|
| Original stream, provenance only | `c3c6b687a192b12e6aafe7535b5c625bc9acd7b44cc33c56e19c59b8d51d4ab0` |
| First WAV | `6048ad838751fcd3436ec7ca8917c03ad4beaeed14186acb2a11a04ef70703ca` |
| Second WAV | `f0ddd20cd5fe6cd67bf3638c4c42568a7b2bab02ad64bdb923df8ed5a34e9bab` |
| Third WAV | `66fa5592e91af1d6ddede9072ee36be7bfa556469849cb54c5155ab941da2249` |

## Method and limits

The station used the IC-7100's USB-D receive path, stepping the radio
dial to `base × (1 − range_rate / c)`. The [pass elements](../../../calculations/dec22-second-pass.cpp)
and the Cedar Park position at 265 m ellipsoid height were used during
capture. A positive range rate means receding. A near-constant audio
frequency `a` then suggests a spacecraft-frame RF frequency of
`base + a / (1 − range_rate / c)`. Rounding that expression to `base + a`
costs less than 0.1 Hz here. The radio changes frequency in discrete steps.
The predicted dial in the software log is not an RF frequency measurement.
A keying gap, AGC change or receiver fade can hide a pulse.

The [native calculation](measure.cpp) reads mono 8 kHz WAV audio. It sums
power from 100 ms Hann windows every 20 ms, padded to a 4,096-point
Data Pump FFT. It selects the largest mean-power bin in the stated search
interval. A three-point parabola on log power refines the frequency.
The table of five-second intervals selects each interval's own maximum.
The reported contrast divides a bin's power by the upper median of 26 bins
approximately 55–195 Hz away on both sides. The time-averaged spectra
use that median directly. For individual windows only, scale the
median by `1 / ln(2)`
to estimate mean noise power for an exponential distribution. Interference,
filter shape and correlated bins can bias this estimate. It is a local
spectral comparison, **not** SNR in a 2,500 Hz bandwidth. A contrast
maximum from a wide search alone cannot identify a beacon.

For the envelope, keep the selected bin fixed. Mark every hop whose
contrast reaches 10, 13 or 16 dB. Bridge at most three intervening
misses, omit spans shorter than four hops and label each surviving span
with the first window's center and the duration in hops. Quoted medians
use threshold crossings before bridging. The frequency median uses local
peaks within five bins. These overlapping frames are not independent.
The decimal digits in the replay output allow comparisons between runs.
They do not imply sub-hertz orbital or oscillator calibration.

Build from the repository root with an existing native development build.
The command uses the same library closure as the Legacy GUI test.

```sh
(
  set -e
  dir="$PWD/_ref/satellite/Astra-6.3/measurements/dec22-second-pass/beacons"
  work=$(mktemp -d)
  cd build/dev
  libs=$(ninja -t commands test_gui_legacy | tail -1 | sed -E 's/^.* -o test_gui_legacy +//;s/ +&&.*$//')
  c++ -std=c++20 -O2 -I../../include -I../../src "$dir/measure.cpp" -o "$work/measure" $libs
  for file in rs44.wav rs44-second.wav rs44-third.wav
  do
    "$work/measure" "$dir/$file" 250 2800
  done
)
```

## TO-108 carrier checks on the same morning

The USB dial followed 145,908,500 Hz and 145,888,500 Hz in separate
recordings, aiming for 1,500 Hz audio at the two [listed carrier
frequencies](https://www.amsat.org/live-linear-satellites/).
A 250–2,750 Hz nominal search allows about ±1,250 Hz offset, subject to
filter roll-off near the edges. The separate 145.917000 MHz reference
searched the lower part of the transponder for FT traffic. Exclude the first second of each capture
during initial tuning. Full negative-search audio is not retained.
The following measurements summarize these particular windows.

| Capture UTC | Reference MHz | Elevation range ° | Analyzed seconds | Strongest mean bin Hz | Contrast dB | 7 s on/off ratio dB | Other trial ratios dB |
|---|---:|---:|---:|---:|---:|---:|---:|
| 15:56:37.6–15:58:15.6 | 145.9085 | 1.7–7.1 | 97.0 | 1,159 | 0.4 | 1.8 | 1.5–2.1 |
| 15:58:21.8–15:59:46.8 | 145.8885 | 7.6–12.4 | 84.0 | 1,132 | 0.3 | 2.2 | 1.8–2.1 |
| 15:59:55.2–16:01:45.4 | 145.9170 | 12.8–15.6 | 109.2 | 1,035 | 0.3 | 1.6 | 1.4–2.1 |
| 16:01:53.5–16:03:11.5 | 145.9085 | 15.5–13.2 | 77.0 | 1,020 | 1.4 | 2.2 | 1.9–2.4 |

For the cycle check use 400 ms Hann windows every 100 ms and 4,096
FFT points. At each bin from 135 through 1,400 (264–2,734 Hz), fold
power in complete cycles, discarding the partial tail. Slide a 2 s
window through the folded period in 100 ms steps. Compare mean power
inside to mean power outside. The table gives the maximum over bins
and phase, so even noise usually gives a positive result. Compare the
reported 7 s cycle with periods 5.3, 6.1, 6.7, 7.3, 7.9, 8.3 and
9.1 s. A changing cycle, intermittent obscuration or a drifting line
could escape this check. It does not test the ability to decode GMSK.

The first window had a single native monitor power event at
15:58:12.255 UTC, 1,379.66 Hz at 11.89 dB above the instantaneous
in-band median. A local maximum near 1,379 Hz was only
0.6 dB above adjacent bins over the final nine seconds. The event alone
could not establish service. Silence here cannot distinguish lack of
activity, a shifted carrier, a weak link or an inactive radio.

No native power event was seen on the second frequency in the initial
84 s check. The strongest seven-second contrast barely exceeded that
of the other trial periods. In the absence of a recurring line clearly
above the surrounding noise, the searches do not confirm the payload.

The FT window had no FT4 or FT8 decode. Two isolated power events at
1,182 and 976 Hz (16:00:07.948 and 16:00:42.636) were not a repeating
carrier. Summing all searched bins before folding gave a 7 s contrast
rounding to 0.0 dB. Including the initial tuning second of the full
110.2 s audio gave the same broadband result, with the strongest
single bin at 1.7 dB versus 1.3–1.9 dB at the other trial periods.

### Higher pass and the risk of a false confirmation

The second 145.9085 MHz window produced **29 power events**. The
[75 one-second peaks](to108-peaks.csv) support a source near a fixed
ground frequency. For each complete second after startup, average power
from five contiguous 200 ms Hann windows, padded to 4,096 points, then
take the strongest bin from indices 128–1,407. Add the predicted dial
at that second's midpoint, linearly interpolated from logged dial and
sample-count pairs. Exclude any midpoint after the final logged dial.
The final column compares the peak to the upper median across those
same bins. This test uses no minimum strength cutoff.

Of 75 peaks, **46** land within 20 Hz of 145,908,700 Hz at the ground.
In the tracked audio frame, which should hold a stable satellite
carrier nearly fixed, **at most nine** fit any 40 Hz interval. Reproduce
the comparison from each frequency column by counting all entries in
`[x, x+40]` for each observed `x` and taking the largest count.
Peak audio rises from 666 Hz at 13.5 s to 1,516 Hz at 75.5 s, while
the reconstructed RF values are 145,908,707 and 145,908,692 Hz.
The seven-second cycle is unremarkable in single bins and gives only
0.1 dB in the summed band. These observations argue against attributing
the power rise to a TO-108 beacon. They cannot locate the source or
exclude simultaneous weaker spacecraft signals. Compare both frequency
frames before accepting such events for orbit correction.

| Search | Source float32 SHA-256 for provenance |
|---|---|
| 145.9085 MHz | `bc259c16e0fd62016080acd3ffbc38d72572ecfe5324f0dc86162522ef148f76` |
| 145.8885 MHz | `aecfe0bd982441167cc2b553dae4820a9d076927fd928c06e197ea3030455406` |
| 145.9170 MHz | `03c5bb6d84da226d1fcce4113e85a2d478460b217e9ef73b60e5a80b255dc60d` |
| 145.9085 MHz revisit | `8d31ae4ef875842358f076970128f7cce6092500e0516b1ee0ca92618149c020` |

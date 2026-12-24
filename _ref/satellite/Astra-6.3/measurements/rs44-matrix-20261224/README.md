# RS-44 Matrix FSK from Cedar Park, 24 December 2026 UTC

**Partial reception at KD5OH in New Mexico.** The scheduled text was
`AB3PI`. The native receiver rendered `AB` and closed early. Starting a
separate replay later recovered the sixth of the seven expected words.
The full text was never decoded from the received audio. W2NDG in New
York did not show a convincing match. Both station recordings cover the
entire scheduled window.

## Recordings

| Public receiver | Estimated first sample, UTC | Duration | Original 12 kHz OpenWebRX ADPCM | Tracked 8 kHz mono WAV |
| --- | --- | ---: | --- | --- |
| [KD5OH, Alamogordo](http://www.kd5oh.net:8073/) | 02:07:23.486 | 465.179 s | [Full stream](nm.adpcm) | [220 s](KD5OH-20261224-021055Z-tracked.wav) |
| [W2NDG, Highland](http://w2ndg.mynetgear.com:8073/) | 02:08:33.238 | 395.492 s | [Full stream](ny.adpcm) | [220 s](W2NDG-20261224-021055Z-tracked.wav) |

The aligned WAVs start at approximately 02:10:55 UTC, or 20:10:55 CST on
23 December. The signal begins about 28.85 seconds into the New Mexico
excerpt. Both WAVs contain only recorded audio. Network buffering and
receiver latency limit absolute timing accuracy. Both sites allowed
recording and showed one listener before the band change. A separate
public receiver client made the recordings. Data Pump remained offline.

From this directory, run `sha256sum -c SHA256SUMS` to verify the
[recordings and metadata](SHA256SUMS). Keep the complete streams to
check the pre-transmission noise, timing and alternative corrections
when investigating premature completion. The aligned WAVs allow
comparison without a live radio or the original SDR client.

### Recording and tuning details

* The [New Mexico](nm.tsv) and [New York](ny.tsv) packet tables contain
  Unix arrival milliseconds, cumulative ADPCM bytes and the last requested
  USB dial in Hz. Separate [KD5OH](nm-dial.tsv) and [W2NDG](ny-dial.tsv)
  command tables give Unix milliseconds, requested dial in Hz and bytes
  received so far. Tables are tab-separated with no header.
* [Predicted RF](predicted.tsv) gives Unix seconds and predicted Hz at
  KD5OH and W2NDG respectively. The nominal inverting channel was
  145.981000 MHz up and 435.624000 MHz down. For receding range rate
  `v` in km/s, the reference was
  `435624000 × (1 − v / 299792.458) − 2600` Hz. Each USB dial followed
  this prediction about one second ahead, minus 2,310 Hz, with a 32 Hz
  retune threshold and a +100 to +4,600 Hz passband.
* Sites used for downlink tracking were 32.74884° N, 105.97760° W,
  1,234 m and 41.74309° N, 74.02873° W, 200 m. The [orbit calculation](../../../../../src/satellite/orbit.cpp)
  used these RS-44 elements from the built-in snapshot.

```text
1 44909U 19096E   26357.04453255  .00000038  00000-0  10086-3 0  9991
2 44909  82.5201 214.2055 0218371  62.9104 299.4092 12.79750983326501
```

The files contain demodulated USB audio. There is no original RF IQ or
calibrated power scale. For the block format see the earlier
[Highland ADPCM reader](../../calculations/highland-ft4-audio.cpp).
Use the actual file size here instead of its other capture's fixed size.
Each full block begins with an eight-byte SYNC header, then 1,001 bytes
of low-nibble-first audio. The final block can be short. The decoded
lengths were 5,582,150 and 4,745,900 samples respectively. The first
333 bytes at each station contained 650 samples. Subtract that duration
and an assumed 230 ms from the first arrival to estimate the origin.

For the field replay, allow 120 ms from each dial command to its effect.
Mix at the instantaneous difference between that dial and linearly
interpolated predicted RF, integrating phase continuously. Low-pass at
1,725 Hz with a 96-tap Blackman-windowed sinc and resample 12 to 8 kHz.
The native receiver used this complex baseband normalized to unit RMS.
The listening WAVs translate it up 1,850 Hz, take the real part and
scale by 4,400 to signed PCM16. The +328 Hz residual below remains in
these files. Timing, carrier and signal level estimates include both
stations, the relay and the demodulation chain.

## What the native replay recovered

The operator's display showed a 20:11:19 CST scheduled opening, one
163.8 s train, the Public Amateur profile, FEC channel 0, 62.5 Bd and
62.5 Hz spacing. The 50 W display was a planned setting. No calibrated
uplink power measurement was available. The operator reported continued
keying. At 40 copies, each word occupies 1,280 tone positions of 16 ms
each. Seven 20.480 s words plus one quiet slot take 163.840 s.

The initial wide search found word 1 without supplied text. A separate
comparison against the known transmitted tones located the UTC opening
at 02:11:23.776, about 72 ms before the apparent arrival on the recording
timeline. The strongest consistent residual was +328.125 Hz on a
15.625 Hz grid. Do not write this combined residual into the orbit.

Starting at 02:11:21 with the carrier shifted by that residual and about
±40 Hz of remaining search, the [native receiver](../../../../../include/datapump/matrix/receiver.hpp)
produced the following results. Its payload decisions did not take the
expected text as input. The refined frequency search was informed by
that text. The word 6 result required a separate restart near 02:13:04
with about ±18 Hz of remaining search.

| Word | Nominal UTC start | Expected payload | Native decision | Expected-tone excess ratio |
| ---: | --- | ---: | --- | ---: |
| 1 | 02:11:23.776 | 1000 | 1000 | 0.79584 |
| 2 | 02:11:44.256 | 253 | 253 | 1.40757 |
| 3 | 02:12:04.736 | 47 | 47 | 0.89386 |
| 4 | 02:12:25.216 | 615 | Completion, rendering `AB` | 0.04842 |
| 5 | 02:12:45.696 | 980 | No confirmed payload | 0.14847 |
| 6 | 02:13:06.176 | 250 | 250 on restart | 0.34701 |
| 7 | 02:13:26.656 | 319 | No confirmed payload | 0.01080 |

The loss near word 4 occurred while both sites on the Texas–New Mexico
path had high elevation. Predicted ranges changed from 1,438 and 1,620 km
at the opening to 1,348 and 1,638 km at word 4. Free-space spreading
alone would have **improved** the combined link by about 0.47 dB with
fixed linear gain. [AMSAT reports rotation-related fading on RS-44](https://www.amsat.org/two-way-satellites/rs-44/).
This recording cannot separate that effect from a vertical antenna
null near zenith, polarization, changing uplink drive, other users,
receiver effects or relay conditions. The Texas elevation was about
81° at word 4. The weaker Highland result does not isolate any one cause.
Its full known-tone comparison was negative and its preliminary wide
native replay was stopped early.

## Could the same airtime have worked?

The following comparison is a **simulation fitted to one recording**.
It answers a different question from decoding the original audio.
The principle is [time diversity through interleaving, Tse and Viswanath, section 3.2](https://web.stanford.edu/~dntse/Chapters_PDF/Fundamentals_Wireless_Communication_chapter3.pdf#page=12).
Here the existing repetitions are confined to each word. Distributing
each word across the whole train can share the strong intervals with
words that would otherwise fall entirely in a fade.

For the table above, use the New Mexico WAV at sample 230,784.
Regenerate the expected tone index from the public waveform for each
position. For every 128-sample rectangular window measure squared Fourier
magnitude on all 32 frequencies
`1850 + 328.125 + (k − 16) × 62.5` Hz, with k from 0 to 31.
Within each word, let H sum the energy on the expected tones and O sum
all 31 alternatives. The excess ratio is `R = 31 H / O − 1`. This
known-message statistic is sensitive to timing and frequency alignment.
A small value can be a noise fluctuation. Ratios for words 4 and 7
especially are too uncertain to infer a required antenna gain.

For the primary comparison set intervals 4 and 7 to zero signal. Assign
the same seven interval powers to both cases. Each word consists of
40 chunks of 32 tones (0.512 s). With zero-based word w and chunk c,
the transmitted chunk index is `40w + c` in the original order and
`7c + w` in the alternative. Each interleaved word therefore spends
five or six chunks in each interval and retains 28 to 30 chunks outside
the two erased intervals. DATA still takes 143.36 s followed by 20.48 s
of quiet. A practical implementation would need both endpoints to agree
on grouping, timing and how to handle the last group and physical silence.
The current receiver alone cannot retroactively reorder a transmission
sent in the original order.

### Results with the compiled receiver

| Modeled interval powers | Order | Extra received SNR | Complete messages | Outcome |
| --- | --- | ---: | ---: | --- |
| Intervals 4 and 7 erased | Original | 0 dB | 0/2 | Both closed after word 3 |
| Intervals 4 and 7 erased | Across seven words | 0 dB | 2/2 | All seven payloads and one completion |
| Intervals 4 and 7 erased | Across seven words | +3 dB | 2/2 | All seven payloads and one completion |
| All seven raw estimates | Original | 0 dB | 0/1 | Closed after word 3 |
| All seven raw estimates | Original | +6 dB | 0/2 | Closed after word 3, then recovered words 5 and 6 |
| All seven raw estimates | Original | +12 dB | 0/1 | Recovered words 1–6, missed word 7 |

The two zero-gain paired comparisons use identical modeled signal energy
and noise draws. The numbers count simulated outcomes at one fitted
geometry. They cannot estimate on-air probability. At +6 or +12 dB the
test deliberately credits even the two very weak positive estimates as
signal. If a true interval was silent, a better ground antenna could
not recover it. If polarization, local blockage or a receive pattern
null caused the loss, changing antennas could help considerably more
than a fixed gain increase. No calibrated antenna gain requirement can
be extracted from these recordings.

**Reproduction details.** The local checkout was at `e12d3fdd`. The
offline exercise used [native Matrix modulation](../../../../../src/matrix/modem.cpp)
and the native CPU receiver with satellite tracking, HF best, IC-7100
shift, 1,650 Hz transmit audio, 145,981,000 Hz nominal RF, the
[satellite RF reference](../../../../../src/gui/matrix/satellite_link.cpp),
one quiet slot and a 40 Hz requested residual search. Use the UTC opening
above. In a 178-second complex 8 kHz buffer beginning at Unix
1798078281, start DATA 2.848 s into the buffer. Use the seven payloads
above, their normal UTC addresses, and the mean squared sample magnitude
P of their concatenated native modulation. For each sample of logical
chunk c in word w, let j be its transmitted chunk index as defined above.
Scale its complex amplitude by

```text
sqrt(max(0, R[floor(j / 40)]) * 10^(extra_dB / 10) / (128 * P))
```

Use zero-based indexing. The divisor 128 converts the excess single-tone
bin energy to signal power for 128 samples of unit-variance complex white
noise. The per-interval R values in order were 0.79583785, 1.4075675,
0.89385874, 0.048415665, 0.14847170, 0.34700875 and 0.010798968.
For the erasure rows replace the fourth and seventh by zero. Add
independent Gaussian noise with standard deviation 0.70710678 per real
component, using C++ `mt19937` and `normal_distribution<float>` with seed
471103 and, for paired runs, 471104. Feed 16,000-sample blocks to the
receiver with two workers. Count a success only for the exact seven
payloads in order, one completion after them and zero input gaps.

This applies the gain of each physical interval at the corresponding
logical positions after ideal deinterleaving. White noise is invariant
under that permutation. The model assumes timing and frequency have
already been acquired, a constant gain within each 20.48 s interval
and no residual drift. It omits acquisition through a new interleaver,
sub-interval fading, phase discontinuities, AGC dynamics, interference
and any extra signaling cost. The test demonstrates feasibility under
these assumptions. It does not demonstrate a deployed interleaved mode.
Longer receiver holdoff alone could preserve the chance to see word 6,
but could not reconstruct the other missing words.

### Would a longer transmission fit?

For the approximate Cedar Park site, the common geometric window with
KD5OH above 20° at both ends was about **02:07:00–02:17:29 UTC**,
sampled at one second. A second adjacent 163.84 s train or a single
327.68 s train from the observed opening would finish near 02:16:51,
with elevations about 34° and 23°. At W2NDG the common window above
10° ended near 02:14:56. The longer option would end at only about 5°
there. Actual recordings ended around 02:15:08. No second train was sent.

Range alone would cost about 7.2 dB more across both legs at the later
finish than at the original opening, assuming fixed, unsaturated linear
gain. A larger planning reserve can change the selected time or waveform.
It supplies no additional signal energy by itself. The geometry supports
testing longer protection in New Mexico, without establishing enough
link margin, relay availability or further fade history for delivery.
See [the interruption study](../../relay-interruptions.md) for the
different assumptions in the earlier synthetic trials.

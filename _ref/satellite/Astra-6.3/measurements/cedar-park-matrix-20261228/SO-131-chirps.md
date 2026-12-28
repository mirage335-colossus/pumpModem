# SO-131 held tones and frequency jumps, 28 December 2026 UTC

**The jumps tracked the message much better than the absolute frequencies.**
In Arkansas at 04:07:06 UTC the received peaks tended to drift toward a
common frequency while the transmitter was commanded to hold a tone.
The changes across adjacent intervals still ranked `ab3pi` first among
1,024 words. The [normal replay](analysis/so2-full.native) missed it.
This was an exploratory check of one known word at a known opening.
It establishes neither weak-signal sensitivity nor a reliable decoding rule.

[Pass log and original recordings](README.md#so-131-reception-and-transmitter-dips)
· [Waterfall](figures/SO-131-downlinks.png)
· [Second recording excerpt](captures/SO-131-NG5P-040706-UTC.wav)
· [Transmitter log](station/so131-second.log)

## What moved

The uplink used direct USB-D Matrix FSK, 6.25 Bd, 32 positions spaced
62.5 Hz apart, with keyed adaptive transitions. Each 160 ms interval
contained one nominal tone. Here are three examples from the second
Arkansas reception. Indices start at zero. Sent offsets are relative to
the 1,531.25 Hz audio reference. Received offsets are relative to the
predicted downlink at NG5P after dial and orbital correction.

| Interval | Sent Hz | RX at 16 ms | RX at 80 ms | RX at 144 ms | Change over 128 ms |
|---:|---:|---:|---:|---:|---:|
| 91 | −562.5 | −1,414 Hz | −1,336 Hz | −1,250 Hz | +164 Hz |
| 22 | 0 | −586 Hz | −594 Hz | −594 Hz | −8 Hz |
| 94 | +937.5 | +984 Hz | +820 Hz | +656 Hz | −328 Hz |

Near intervals 91 and 94 the [orbital track](orbits/AR131.orbit)
fell about 71–73 Hz/s, only about 9 Hz in 128 ms before compensation.
It cannot explain the large sweeps of opposite sign. The
[SDR retunes](captures/AR131-01-dial.tsv) were about a second apart.
Retune timing is uncertain. Increasing the exclusion around each modeled
retune from 125 to 220 ms still left 12 adjacent pairs with jump
correlation 0.997. A fixed dial correction cannot remove intra-tone drift.

## What the measurements support

The [full peak table](analysis/SO-131-sweeps.tsv) includes 10,368 windows
across all three attempts and all three receivers, including every weak
and rejected window. The [comparison table](analysis/SO-131-sweep-fits.tsv)
keeps both the alternative gates and the negative controls. The principal
comparison uses a 14 dB minimum peak over median in all nine windows and
a 125 ms retune guard. The earlier [word comparison](analysis/SO-131-offline-results.txt)
used one 100 ms window per interval. Its counts differ.

* **Within tones.** Of 28 retained intervals on attempt two at NG5P,
  19 moved at least one tone spacing over the central 96 ms. The median
  absolute movement was 82 Hz. Regressing the change from 32 to 128 ms
  on the frequency at 80 ms gave slope −0.18874, intercept −97.57 Hz
  and Pearson correlation −0.9553. The fitted zero crossing is −517 Hz
  in this recording. With a one-pole relaxation model the local slope
  gives an approximate time constant of 0.096 / 0.18874 = 0.51 s.
  The two halves gave 0.45 and 0.53 s. Neither the center nor the time
  constant is a calibrated satellite setting.
* **Across hops.** For 20 consecutive pairs the observed jump versus
  the commanded jump had slope 1.300 and correlation 0.9961.
  The first and second halves separately gave 0.9988 and 0.9951.
  This slope includes relaxation and sampling on either side of the
  transition. It is unsafe to treat it as a universal transmitter gain.
* **Window sensitivity.** Using 16 and 144 ms for the regression instead
  of 32 and 128 ms weakened the drift correlation to −0.2575 and the
  jump correlation to 0.9219. Some edge windows change dominant peaks.
  Timing, keyed transitions, interference and window choice matter.
  The three examples above illustrate the traces, not a fit to all edges.

| Attempt two at NG5P | Intervals | Adjacent pairs | Word 1004 correlation | Best other word | Other correlation |
|---|---:|---:|---:|---:|---:|
| 12 dB | 32 | 21 | 0.9963 | 789 | 0.7107 |
| 14 dB | 28 | 20 | 0.9961 | 527 | 0.6923 |
| 16 dB | 22 | 15 | 0.9975 | 273 | 0.8163 |
| 18 dB | 16 | 9 | 0.9973 | 273 | 0.9086 |

**Keep the failures.** The first Arkansas attempt contained a pre-existing
two-tone signal. Word 1004 ranked 421st at 14 dB. At 18 dB only five
pairs survived and a wrong word scored 0.983. On attempt three just one
interval survived at 14 dB, despite the earlier absolute-position analysis
ranking 1004 first. Neither New York nor West Virginia supplied a usable
pair at 14 dB on any attempt. A jump-only receiver would lose isolated
tones after fades. A high correlation with few pairs is especially
misleading when searching many words. The gates, windows and hypotheses
were examined after seeing the data. They provide no independent estimate
of a false-alarm rate.

## Implications for a future SO-131 experiment

[AMSAT-EA's overview, pp. 1–2](https://www.amsat-ea.org/app/download/14192756/AMSAT%2BEA%2B-%2BTransmissions%2Boverview%2Bfor%2BUNNE-1B.pdf)
describes non-regenerative FM/FSK and regenerated data modes. A held RF
offset produces a sustained level at an FM discriminator. A slow frequency
tracking loop or DC rejection could gradually remove that level before
remodulation. See [KD2BD on detector offset and coupling](https://amsat.org/amsat/articles/kd2bd/9k6modem/9k6modem.html).
This is a candidate explanation. No mode telemetry, independent uplink RF
recording or second strong receiver isolated a particular circuit. The
[300 Hz voice-path simulation](../../so131-vertical-coverage.md#two-competing-mode-1-hypotheses)
has a much shorter time constant, about 0.53 ms. The observed slow drift
deserves a separate test case. The [third transmission's Po dips](README.md#po-and-alc-observations)
do not establish a cause for the second transmission's chirps.

**Receiver first.** Test a bounded SO-131 response model on the existing
tone histories. Use jump evidence to refine candidate frequency tracks,
retain isolated-tone evidence after gaps, and validate against the full
keyed waveform. Compare with the ordinary receiver on the same captures,
wrong words, displaced openings, quiet intervals and controlled weak
signals. Measure complete message acceptance, false alarms, workspace and
real-time backlog before claiming preserved sensitivity or throughput.

A check on how much a simple model misses used the first 64 intervals
to fit and the last 64 to evaluate. Take the commanded offset x at every
interval, including gaps. Set z[0] = x[0] and use
`z[i] = exp(−0.160 / τ) × z[i−1] + x[i] − x[i−1]`.
Estimate τ from the early drift slope alone. Fit an intercept and scale
to the retained early 80 ms peaks using either x or z. For 13 early and
15 late intervals at 14 dB, the late RMS frequency error fell from
315 Hz to 148 Hz. Only 3 of 15 landed within half a tone spacing with
either fit. This test knew the sent sequence. The residuals are large
enough that the model alone cannot support a claim of coherent recovery.

| Gate | Early / late intervals | Early τ | Static / relaxation late RMS | Late within ±31.25 Hz, static / relaxation |
|---|---:|---:|---:|---:|
| 12 dB | 15 / 17 | 0.585 s | 293 / 202 Hz | 4 / 2 |
| 14 dB | 13 / 15 | 0.449 s | 315 / 148 Hz | 3 / 3 |
| 16 dB | 12 / 10 | 0.441 s | 264 / 88 Hz | 0 / 1 |
| 18 dB | 9 / 7 | 0.448 s | 172 / 87 Hz | 0 / 1 |

**Transmitter alternative.** Test bounded precompensation against the same
model and independent passes before using it on air. Inverting a response
that rejects constant offsets can accumulate an unbounded correction over
a long run. Check occupied bandwidth, filter edges, unknown initial state,
gaps, keyed phase transitions and performance when the relay response
differs. Compare transmitter-only, receiver-only and combined correction
against an unchanged waveform. Keep the hypothesis specific to SO-131.
These measurements changed no transmission format or receiver behavior.

## Reproducing the measurements

1. The [input table](analysis/SO-131-replay-inputs.tsv) identifies the
   original capture prefixes, opening, zero-based source sample index,
   output epoch, duration and SHA-256 of each derived interleaved complex
   float32 little-endian stream. AR, NY and WV map to the corresponding
   `131-01` streams in [captures](captures/). Rebuilding from the archived
   inputs reproduced all nine original analysis streams byte for byte.
   Use the [field conversion](README.md#reproducing-the-results) with
   130 ms buffering, dial commands effective 115 ms after logging and
   linear interpolation of the corresponding site's `131.orbit` table.
   For the epoch estimate, sort packet arrival time minus decoded duration
   for arrivals in [replay epoch + 4 s, replay epoch + 50 s) within the
   prefix. Take zero-based index floor(count / 100) and subtract 130 ms.
   Start the mixer phase at zero 64 input samples before the listed
   12 kHz sample. Advance it by 2π × (dial − prediction) / 12,000 after
   each sample. Use the [field filter](../../../../../tests/matrix_rs44_replay.cpp)
   with taps −47 through 48 and fractional delays 0 and 0.5 samples at
   alternate outputs. Normalize the complex RMS over the replay duration.
   The replay hash depends on floating-point
   implementation. Use the saved peak bins to check another implementation.
2. For interval i center nine 192-sample windows of 8 kHz complex audio
   at opening − 100 ms + 160 ms × i + t, with t = 16, 32, …, 144 ms.
   Weight sample j by `0.7 − 0.3 cos(2πj/192)`, zero-pad to 1,024,
   and pick the strongest bin in −225…225 without reference to the sent
   sequence. Multiply the stored signed bin by 7.8125 Hz. Zero padding
   sets the grid spacing, not the resolving power. The dB columns are
   10 log10 of peak power divided by the median of those 451 bins.
   They are uncalibrated. The nearest retune column gives modeled retune
   time minus the aligned interval midpoint in ms.
3. Retain an interval when all nine ratios meet the gate and the absolute
   retune distance meets the guard. Use ordinary least squares with an
   intercept for each fit. Define drift as f(128) − f(32) within an
   interval and the jump as fᵢ(32) − fᵢ₋₁(128) only when both consecutive
   intervals qualify. For each row of the appropriate
   [public schedule](analysis/so2-positions.tsv), compare the latter with
   62.5 Hz times the difference between the two position indices. Rank
   all words by descending Pearson correlation. The sent offset column
   is for interpretation only. NA marks insufficient or constant data.
   Fits require at least three points for display. No such count alone
   qualifies a message for delivery.

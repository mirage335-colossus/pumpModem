# Recovering SONATE-2 Rapid from recorded IF

**The original IF contains a recoverable page.** On the Round Rock pass,
1 January 2027 at 11:05 UTC, the normal GUI [verified `ab3pi` from
externally FM-demodulated Alamogordo audio](../replay/README.md). Its
nominal IF input failed on the same recording. That discrepancy motivated
this investigation. **No application, radio setting or
operating demodulator changed in this study.**

**Subsequent application changes.** The [later GUI evidence](../replay/README.md#later-desktop-replays-of-wide-if)
shows direct recovery from both original IF recordings. The
[unified receiver](../../../../../docs/satellite-tunnel.md#unified-rapid-if-search)
uses the received carrier without an FM discriminator. The
[downlink tracking tests](../../../../../docs/validation.md#doppler-tracked-wide-if-on-the-round-rock-pass)
add modeled oscillator error and real half-duplex gaps. The physical
radio's IF response and the cause of the local FM-D failure remain open.
The comparisons below retain their original decoder and input conditions.

Tracking the phase of a narrow carrier in the recorded IF made a much
larger difference here than simply widening the passband. With this
reference, even one sideband was sufficient. A two-sided projection
also recovered the message from Fort Worth alone, previously unsuccessful.
The unmodified [GUI Replay pass handler](gui-replay.txt) confirmed each
projected file separately with Auto, no prior page and no station data.
The strongest added-noise results came from combining IF processing with
a better timing estimate and a different way of selecting reliable bytes.

With the production Rapid decoder and six paired noise draws at +9 dB
relative to the recording's mean power, the two-sided IF projection
verified five pages and centered FM verified none. With the same pilot
acquisition and revised ordering for all paths, the FM branch recovered
at +9 on three common draws. At +12, both IF methods still verified all
three fresh trials, while centered FM failed all three. These levels
describe the added noise on this pass. Absolute RF gain remains unknown.

| Question | Evidence |
| --- | --- |
| Was the receiver actually centered? | [Spectra of all 96 keys](spectrum.md) and controls |
| Which changes rescue the production Rapid decoder? | [Complete-pass trials](trials.tsv) and [first-scan fields](fields.tsv) |
| Does direct IF matching outperform a discriminator at equal timing? | [Separate waveform and ranking comparisons](matched.md) |
| Can I reproduce it? | [Commands](#reproduce), [native driver](compare.cpp) and [input hashes](inputs.sha256) |

## What was compared

The [station](../README.md) sent 64 fields and left 32 quiet, one key
every four seconds for 384 s. Each played Rapid field can convey four
protected bytes. The 150 positions include repeats across the schedule.
The page has 54 source bytes. Native verification can use ranked
alternatives as well as strong positions. An isolated count of 54,
or any count of tentative choices, cannot establish a decode.

The [web receivers](../web/README.md#replay-and-timing) followed their own
Doppler commands. Their 48 kHz mono wide USB outputs retained both sides
of an expected 12 kHz IF. This is real audio after the remote receiver
and its transport, including ADPCM at Alamogordo. There is no raw RF IQ,
calibrated noise density or common station clock here. No second orbital
correction was applied. We preserved the [arrival-based time maps](../replay/README.md#reproduce-the-inputs).
The data cover one pass with different receiver geometry and impairments.

The weak-signal question from the side discussion applies to the actual
waveform the satellite regenerates, 1,200-baud Bell 202 AFSK carried on
FM. Rapid embeds the low-rate choices in that waveform. Its
[native signal bank](../../../../../src/tunnel/sonate_signal.cpp)
can integrate a candidate across many physical symbols. We kept the
transmitted framing, public pilot, all candidate values and real receiver
checks. Using the separate Matrix Modem air format, or selecting the
Tunnel profile named Sensitive, would change the experiment. No claim
here applies to unrelated Matrix modes or their real-time performance.

### Clean Alamogordo comparison

All rows below start with the same 18,432,000 raw samples and clock,
apart from the explicit archived FM control. “Clean” means no added
noise. All rows run the unmodified [Rapid PageReceiver](../../../../../src/tunnel/sonate_receiver.cpp),
channel 0, AMATEUR zeros. Strong counts are distinct selected positions
at the end, including any wrong values. The error column is a subset.
The key is the first delivery during processing, numbered from 1.
The offline preparation may have examined later samples by then.

| Front end | Strong | Wrong | First verified key |
| --- | ---: | ---: | ---: |
| Original external FM audio, saved input | 98 | 0 | 67 |
| Stock nominal 12 kHz IF to USB | 0 | 0 | — |
| Stock USB, center corrected +1,070 Hz | 20 | 2 | — |
| Same response reconstructed offline at corrected center | 20 | 2 | — |
| Same reconstructed response with carrier phase removed | 100 | 0 | 43 |
| Flatter USB filter alone at corrected center | 48 | 28 | — |
| Flatter USB filter plus carrier phase removal | 110 | 1 | 37 |
| Discriminator, nominal center | 97 | 0 | 67 |
| Discriminator, corrected center | 111 | 1 | 59 |
| Carrier-referenced quadrature, corrected center | 118 | 2 | 40 |

Every successful trial here recovered UTC 1798801510, unsigned, bytes
`61 62 33 70 69`. Page integrity does not authenticate a sender. We
scored selected bytes only after reception against the
[re-encoded verified page](../replay/positions.tsv). No gateway bytes,
transmitted text, stored decisions or per-key timing from a successful
decode entered these receivers. The separate alignment-assisted study
is explicitly identified [below](#what-survives-added-noise).

### Isolate tuning, filter shape and phase

1. **Tuning.** A 5–19 kHz search found the strongest line 1,051–1,094 Hz
   above nominal on all 28 previously productive Alamogordo keys. The
   [stock mixer](../../../../../src/gui/tunnel/packet_carrier.cpp)
   places those lines around 1,628 Hz. The [USB analysis](../../../../../src/tunnel/sonate_projection.cpp)
   searches 350–750 Hz plus a 550 Hz fallback, then takes the upper
   500–2,800 Hz relative to the chosen line. Median overlap with measured
   lower plus upper sideband power was only 29.5% under nominal placement.
   That fraction is an aperture measurement, with noise and masking.
   It cannot be converted into receiver gain. Retuning the mixer rescued
   18 correct selected bytes, still short of a page.
2. **Filter response.** The radio projector subtracts two real lowpasses
   and translates the resulting two-lobed filter by 1,825 Hz. A real
   bandpass already has a hole at DC. Translation puts that hole near the
   first upper tone at 550 + 1,200 Hz. The [tone probe](#reproduce)
   measures +11.86, +1.30, +0.0005 and +11.86 dB output/input at 12,000,
   13,200, 13,275 and 14,200 Hz respectively. That is about 10.56 dB
   imbalance between the two upper tone centers. The alternative is a
   255-tap Blackman-windowed lowpass of half-width 1,625 Hz translated
   to 1,825 Hz, like the [simulator](../../../../../src/tunnel/simulation.cpp).
   Its respective gains are −0.158, +0.0001, +0.0005 and +0.001 dB.
   Flattening alone gave only 20 correct choices and **28 wrong**.
3. **Phase.** The 80 ms spectral peaks span a median 13.6 Hz within
   productive 480 ms windows. Shorter local phase references improve
   [paired-sideband correlation](spectrum.md). The causal application
   filter exposes real audio only, so the experiment reconstructs its
   complex response before taking the real part. The unrotated replica
   matched the stock selection mask and every selected value.
   The phase-only treatment multiplies that complex signal by the
   conjugate unit phasor of the observed carrier before taking real
   audio. It keeps the 550 Hz carrier, 127-sample delay, original
   response, USB score scale, search and fallback. This one change
   at the corrected center recovered the page. The result also holds
   for the flatter filter. This isolates the value of a local reference
   without assigning the motion to a satellite oscillator. Receiver
   tuning, modulation, propagation and interference also affect phase.

### How much does the second side help?

The [experimental front ends](frontend.hpp) use a 97-tap Hamming
analytic bandpass on the real input with complex output at 12 kHz.
Let `z` be its output translated to baseband and `c` the carrier
extracted from the same input with a 769-tap Hamming filter of ±175 Hz.
The normalized projection is `Im(z × conj(c)) / max(|c|, 1e-7)`.
It follows the residual carrier without differentiating successive
phases. In contrast, the discriminator takes `arg(z[n] × conj(z[n−1]))`.
The 12 kHz output is repeated four times per sample for the existing
audio input, which averages each group of four. Its software name
`Input::fm` or file label `FM-D` describes that boundary. It applies no
further FM demodulation. USB branches instead use the existing 48 kHz
projection and its 2300/6000 vote factor. Absolute strong counts between
those two interfaces are not identically calibrated.

| Corrected IF, no added noise | Upper plus carrier | Lower plus carrier | Both |
| --- | ---: | ---: | ---: |
| Fixed mixer, real part | 11 / 5 | 24 / 7 | — |
| FM discriminator | 94 / 2 | 78 / 4 | 111 / 1 |
| Carrier-referenced quadrature | 111 / 0 | 110 / 3 | 118 / 2 |

Entries show strong / wrong. Both fixed-mixer trials failed. All six
other trials verified. “Upper” uses −400 to +3,000 Hz, “lower” uses
−3,000 to +400 Hz and “both” uses ±3,000 Hz. These are filter edges
with skirts around a retained carrier. The clean upper projection alone
returned 111 correct values. Combining both gave 116. Recovering both
sides adds useful information but cannot alone explain the original
failure. See also the [equal-timing sideband test](matched.md#conditional-lane-check).

The discriminator also verified at ±2,400 and ±4,800 Hz with 107 and 104
strong, all correct. Other two-sided projections verified too. The
unnormalized quadrature product gave 117 strong with three errors, its
normalized first difference 116 with one, and the imaginary one-sample
lag product 112 with one. The last is related to discrimination. Success
of several front ends on the original data makes their failure under
impairment more informative than a clean pass ranking.

## What survives added noise?

For the paired comparison we froze the two projections, cases and scoring
after inspecting the clean recording and exploratory seed 7100. The
confirmation set uses full-pass seeds 7101–7106 at +9 dB and the first
three at +6 and +12. No stopping on success. For real samples `x`, add
`RMS(x) × 10^(dB/20) × N(0,1)` before any processing. The RMS of the
whole NM stream is 0.26883683, including interference, background and any
compression artifacts. The same seed reproduces identical variates for
both paths and across levels. No further AGC, clipping or codec is applied.
The levels compare **added power to the entire recorded power**. They
are not C/N₀, Eb/N₀, absolute RF sensitivity or a link-budget improvement.

Each noisy trial repeats a payload-blind frequency scan. Take the strongest
line within 4 kHz of nominal in each 1.50–1.98 s active-key window, and
again at 2.80–3.28 s. Count peaks within ±75 Hz on a 10 Hz grid, subtract
the late count and take the median in the winning on-time cluster rounded
to 10 Hz. Require an excess of at least four or fall back to nominal. This
uses future samples. It is a retrospective estimator and differs from
the independent [spectral diagnostic](spectrum.md) and from live tracking.

| Added power | Paired trials | Centered FM verified | Carrier-referenced IF verified |
| --- | ---: | ---: | ---: |
| +6 dB | 3 | 2 | 3 |
| +9 dB | 6 | 0 | 5 |
| +12 dB | 3 | 0 | 1 |

At +9 the two paths chose the same center in each pair, either +1,070 or
+1,080 Hz. FM selected 4–18 strong positions. The IF projection selected
60–94. Seed 7104 had 60 strong but seven wrong and failed. Conversely
FM verified seed 7103 at +6 during pass-end refinement with only 47
final strong positions, using ranked evidence. Only the native page
result with the expected UTC, authentication state and exact bytes counts
as success. At +9, narrowing FM to ±2,400 Hz for the first three draws
gave 10, 8 and 23 strong with no verification. Widening it to ±4,800 Hz
on the first draw gave three and failed.

On that first +9 draw the upper reference alone verified at pass end
with 61 correct and three wrong final strong choices. The lower alone
failed with 33 correct and two wrong. Both together verified during
the stream with 82 correct and two wrong. At +12 the only production
receiver success was the reference on seed 7103. It selected 66 correct
and nine wrong by pass end. That same level gave 49 correct and five
wrong on seed 7101, reaching 54 strong without a verified page.

The six paired trials at +9 give five IF-only successes and one joint
failure. Under a symmetric paired null, the two-sided probability of
all five discordant results favoring the same branch is 2/32. Small
samples and multiple exploratory comparisons limit the claim. These
draws test repeatability against extra noise on one fixed capture. Keys,
lanes, methods and replayed noise levels are not independent passes.

### Separate the signal representation from pilot and ranking losses

The [second native experiment](matched.md) starts again from the raw
samples. It fits the timing of public pilots from the impaired input
and tests ranked prefixes with the production page verifier. All three
branches share the same candidate set and benefit from IF-based marker
acquisition. The receiver settings were informed by this pass. No
previous clean decisions or timings are used in the blind comparison.

* At +9 the discriminator **also** verified all three common seeds with
  this shared search and ordering. The original six-trial gap includes
  acquisition and ranking losses. It cannot all be credited to the
  demodulator.
* At +12 on three fresh draws, with a common fitted search, centered FM
  recovered 46, 47 and 42 correct distinct choices. The simple reference
  recovered 83, 88 and 86. Direct matching of candidate outer-FM waveforms
  recovered 83, 91 and 85. Both IF methods verified all three. FM verified
  none. This persists after removing the difference in acquired keys.
* In a later exploratory sweep both IF methods verified 3/3 at +13
  with fitting. At +14 the nonlinear templates recovered one page of
  three and the reference recovered none. At +15 all failed. One extra
  success is insufficient to establish a repeatable nonlinear advantage.
* A separate [timing-assisted comparison](matched.md#conditional-lane-check)
  used 13 held-out fields where the original FM receiver had found
  evidence. It grants clean alignment to every branch. At +12 over six
  draws the top choice was correct on 120 of 312 lanes for centered FM,
  252 for the IF projection and 253 for direct matching. With the same
  carrier and one side at a time, the projection gave 207 upper or 199
  lower. Both sides together won on every draw and recovered 23 decisions
  missed by **both** one-sided variants. At +18 direct matching led
  121 to 90 over the reference, even though the blind page check had
  already failed at +15. An aligned byte advantage is not a page decode.

The mechanism is plausible. FM carries information in phase, and at low
signal levels noise can dominate an adjacent phase increment. A local
carrier reference instead preserves the quadrature component for longer
template integration. Frequency modulation produces multiple spectral
orders even for a single sinusoid, as the [Jacobi–Anger expansions](https://dlmf.nist.gov/10.12)
illustrate. Real AFSK changes tone. The two sides need not be identical
independent copies or yield a fixed 3 dB benefit. The [NASA FM threshold
study](https://ntrs.nasa.gov/citations/19720014482) concerns other detectors.
The [RADE speech comparison](https://arxiv.org/abs/2509.17286) raised in
discussion concerns land mobile FM. Neither supplies a threshold for this
pass. The [JPL discussion of continuous-phase detection](https://descanso.jpl.nasa.gov/monograph/series3/chapter2.pdf#page=80)
motivates comparing waveform hypotheses. Here noncoherent character
sums, fitted timing, a finite phase grid and unknown receiver distortion
preclude any claim of optimality.

## Timing, other sites and counterexamples

| Separate recording or clock | Estimated offset | Centered FM strong / wrong | Referenced IF strong / wrong | Verified |
| --- | ---: | ---: | ---: | --- |
| Alamogordo full window | +1,070 Hz | 111 / 1 | 118 / 2 | Both |
| Alamogordo pre-pass clock | +1,070 Hz | 107 / 1 | 118 / 2 | Both |
| Fort Worth | +150 Hz | 47 / 0 | 101 / 1 | IF only |
| Muenster | +300 Hz | 0 / 0 | 2 / 1 | Neither |
| Hyde Park | −770 Hz | 0 / 0 | 3 / 2 | Neither |

Offsets at the last two sites are candidates only. The pre-pass origin
uses just the preceding 30 s of arrivals for the clock. The frequency
estimator still uses the whole pass. The saved pre-pass FM audio used
a different projector and quantization and gave 97 strong. The original
full-window FM control gave 98. The new nominal comparison gave 97 with
a whole-sample start and a 12,000 Hz mixer, whereas the original
[external projector](../replay/NM.map.tsv) used its interpolated clock
and 12,000.181 Hz mixer. The identical-input paired trials avoid mixing
these controls. The [nominal IF](../replay/README.md#normal-application)
failed on both clock fits.

At the correct NM time but with its center fixed at the nominal value,
the reference method selected 15 strong, three wrong, and failed.
With the estimate deliberately 100 Hz low, 120 were strong with three
wrong and it verified. At 200 Hz low, it still verified with 88 strong and five wrong. Do not copy an offset between sites.

Both centered approaches failed with timestamps shifted −1.10 s so
that the receiver sampled late. The discriminator gave no strong
positions. The reference gave one wrong. Replacing all input with
Gaussian noise of equal RMS gave zero strong and zero messages for both.
On the clean NM reference run no quiet-key lane was strong, but three
34 ms background-control lanes were strong. No control enters a page.
At weaker sites and under added noise there were also isolated strong
quiet decisions. The negative controls do not measure a false-message rate.

### What happened during the apparent silences?

In the [first-scan data](fields.tsv), count played keys with at least
three strong lanes agreeing with the verified codeword. This is a
retrospective diagnostic, separate from page decoding. The saved NM
FM input met this criterion at 23 keys, centered FM at 30 and the
two-sided reference at 38. In the first 20 played fields, previously
silent in the [original audit](../README.md#evidence-by-scheduled-time),
that reference recovered at least three correct lanes at slots **5, 8,
13, 19, 20, 25, 26 and 29**. The start of the pass was more productive
than the original FM-only timeline suggested.

At slots 49, 50, 52, 53 and 55, between 11:08:26 and 11:08:50 UTC,
neither NM nor Fort Worth yielded even one correct strong first-scan
lane with the two-sided reference. Slots 51 and 54 were planned quiet.
A separate, nearly fixed line swept through the tracked NM band near
that gap. A missing uplink, interference, downlink loss or spacecraft
operation could contribute. These recordings cannot prove a duty timer
or even that the same explanation applies at both sites.

## Implications for the receiver

The priority suggested by these data is to acquire the actual center,
follow the short-term carrier phase, keep both sides when available
and improve marker timing and confidence ordering. A normalized
quadrature projection is a practical baseline for evaluating a direct
waveform bank. Retain the discriminator as an external control. No
operating change is justified solely by this pass. A causal implementation
would need to acquire without a full-pass scan, survive retunes and
weak or missing pilots, respect actual input bandwidth, and demonstrate
backlog and false-accept behavior on independent recordings. A radio
that has already removed one side cannot reconstruct it from these tests.

The [original paced IF run](../replay/manual-if-1x.log) hit its queue
limit under concurrent load. The complete offline nominal IF run also
failed, so capacity alone cannot explain the lost page. The new
replays do not qualify live throughput or the tracked IC-7100 path.
They cannot recover the missing local half-duplex audio.

## Reproduce

Run from the repository root on Linux x86-64 with the development Ninja
tree from `./build.sh test tunnel` and the production code at `6d9f84d7`.
This study used a Ryzen 5 PRO 5650U, GCC/libstdc++ 14.2, floating-point
CPU DSP and the Release libraries. It adds no build target. Noise is
generated by `std::mt19937` and `std::normal_distribution<float>`.
Use the same toolchain for exact agreement. The experimental IF filters
operate in complex float with double coefficient setup and scalar RMS.
The scripts only launch native code, check hashes and tabulate decisions.

Follow [the archived replay preparation](../replay/README.md#reproduce-the-inputs)
through the four input-pair checksums, keeping `scratch` defined. The
paced monitor is unnecessary. Use a fresh scratch folder for each run.
To reproduce just the main comparison without compiling the previous
adapter, generate NM and omit the FM and PRE links and their cases.

```sh
r="$PWD/_ref/satellites/SONATE-2/20270101-1105"
scratch=$(realpath "$scratch")
c="$scratch/compare"
python3 "$r/receiver/build.py" "$c"
"$c" response
"$c" unpack "$r/web/nm/SONATEdeck-rtl2-01.adpcm" 1798801092.835583448 "$scratch/NM.f32"
cat "$r"/web/fw/SONATEdeck-01.s16.part0[012] > "$scratch/FW.s16"
"$c" unpack "$scratch/FW.s16" 1798800970.353083372 "$scratch/FW.f32"
"$c" unpack "$r/web/extra/NTX-SNif-1.adpcm" 1798801056.577083349 "$scratch/NTX.f32"
"$c" unpack "$r/web/extra/UT-SNif-retry-4.adpcm" 1798801256.871583223 "$scratch/UT.f32"
ln -s "$scratch/Alamogordo/capture.f32le" "$scratch/FM.f32"
ln -s "$scratch/prepass-IF/capture.f32le" "$scratch/PRE.f32"
(cd "$scratch" && sha256sum -c "$r/receiver/inputs.sha256")
python3 "$r/receiver/report.py" "$scratch" --run "$c" --case stock-0 --case unit-1070 --case fm-1070
# Complete matrix, including negative controls and remaining sites
python3 "$r/receiver/report.py" "$scratch" --run "$c"
"$c" replay "$scratch/prepass-IF/capture.tsv"
for site in FW NM; do
  "$c" "$scratch/$site.f32" gui "$scratch/proof-$site"
  (cd "$scratch" && sha256sum "proof-$site"/capture.*)
done
```

The four `unpack` origins come from the corresponding NM, FW, NTX and
UT maps in [replay](../replay/README.md#cross-checks-and-combining).
Use the nearest sample to epoch 1798801514, divide int16 by 32768 and
take 384 s without resampling. The separate pre-pass input has one
fewer sample and starts 20.7 µs later. The driver checks that all 64
active and 32 quiet keys were processed. The `gui` command estimates
the offset, projects the real IF using `unit`, writes a new audio/index
pair, and calls [the actual replay handler](../../../../../src/gui/tunnel/pass_replay.cpp)
with Auto. It neither starts a GUI process nor opens a physical radio.
The first attempt at producing the additional GUI proof was interrupted
before it returned a result. Repeating from new directories completed
both sites. See the [handler receipts and hashes](gui-replay.txt).
The [spectrum](spectrum.md#reproduction) and [matched](matched.md#reproduce)
checks have independent reproduction instructions.

### Reading the evidence

* [trials.tsv](trials.tsv) doubles as the case list for [report.py](report.py).
  Each row specifies the input, requested and resolved frequency offset
  relative to 12 kHz, noise power, seed, shift, block size and first UTC
  offset. For a single trace the invocation is
  `compare RAW MODE CENTER|auto DB|clean SEED SHIFT_S BLOCK FIRST_OFFSET_S TRACE`.
  The case names `hold-*` identify the fixed paired comparison. Seed 7100
  is exploratory. `empty-*` replaces rather than augments the raw input.
  `unit` is normalized quadrature, `cross` unnormalized, `slope` a first
  difference of normalized quadrature and `lag` the adjacent imaginary
  product. `replica` and `phase-only` reproduce the shifted real bandpass.
  `flat` and `tracked` use the alternative filter without and with phase
  removal respectively. The `-u` and `-l` suffixes select upper or lower.
* `initial` is the running strong count before pass-end fits. `strong`
  counts distinct final strong choices. `quiet_strong` counts strong
  scheduled quiet lanes and `control_hits` the native 34 ms control hits,
  where fitted. `delivery_key` is zero when no streaming verification
  occurred. `finish` counts deliveries at pass end. `strong_at_delivery`
  describes the particular successful attempt. `ranked` counts ranked
  successes. `result` is UTC/authenticated/hex or a dash. No byte was
  accepted just because it agreed with the reference.
* `selected_hex` encodes 150 final choices as two hex digits each, with
  `--` for an unselected position. The trace uses the native evidence
  merge for scheduled and fitted weak-or-better candidates after veto.
  Its strong count must agree with the native pass summary. `correct`
  and `wrong` score that final mask. `frontend_wall_s`, `wall_s` and
  `cpu_s` give front-end wall time, whole processing wall time and
  process CPU time respectively, excluding file load, noise addition and
  final reporting.
  Concurrent trials shared the machine. Timings are diagnostic only.
* [fields.tsv](fields.tsv) gives four decision bytes per key for unshifted
  clean runs before fits and repeat merging. Quiet rows have no assigned
  position. `vetoed` counts rejected lanes at that stage. To regenerate
  the tables from scratch traces alone omit `--run`. The script checks
  all outcomes except runtime against the saved results.
* The [separate matching tables](matched.md) include all trials, wrong
  choices, controls, split selection and fit criteria. All throwaway
  expanded audio, generated indexes, native executables and verbose
  traces can be discarded after comparison. Retain the archived recordings,
  timing, research code and compact tables to test whether future causal
  receivers preserve the measured benefit.

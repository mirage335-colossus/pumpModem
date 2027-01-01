# Can direct IF matching survive a weaker signal?

**Yes on this recording, with an important qualification.** Both a simple
carrier-referenced projection and a nonlinear matched receiver verified
the five-byte unsigned page from impaired IF in conditions where the
centered FM discriminator failed. The simpler projection extracted most
of the demonstrated benefit. The results below are offline measurements
on one recording. The application was left unchanged.

## Blind comparison

[Native trial](matched_blind.cpp) · [All trials and errors](matched_blind.tsv) ·
[Shared signal methods](matched.hpp)

For each trial the executable read only the 384 seconds of unmodified
48 kHz IF, a noise setting, a time-shift control and the selected search.
It knew the public pass window and Rapid profile. For all three strategies,
the radio center was fixed at 13,070 Hz from the earlier
[spectrum study](spectrum.md). The search range and tone grid also reflect
prior inspection of this pass. “Blind” here means reacquiring the symbols
with these fixed settings on the archived audio, including real retunes. Each trial
reacquired the public markers, times and tone offsets from that trial's
samples. No clean timing estimates, previous pages, known bytes or
per-field lists entered this comparison.

A centered, 97-tap Hamming-windowed low-pass with 3 kHz cutoff yielded
complex baseband at 12 ksample/s. The three branches share this exact
complex signal, the same acquired keys and the same final rank and page
test. All 256 hypotheses compete within each of four lanes.

* **Centered discriminator** uses the phase of each sample times the
  conjugate of its predecessor. The native `Bank::search_rapid` scores
  the demodulated audio with the standard Bell 202 templates.
* **Reference** forms a local carrier by summing 43 consecutive centered
  complex samples. Project the instantaneous signal onto the quadrature
  axis of that reference, using `Im(z × conj(sum)) / max(|sum|, 1e-7)`.
  This cancels common phase while retaining signal amplitude. The same
  production bank scores that projection. It is linear in the signal for
  a fixed reference, but the reference itself comes from the signal.
* **Matched** models the phase of the actual outer FM waveform. For
  each candidate Rapid character, integrate the real component of the
  continuous-phase [native Bell 202 waveform](../../../../../src/tunnel/symbols.cpp)
  at 48 kHz using a trial peak deviation of 1,500 Hz. Sample the resulting
  complex phasor at 12 kHz. Sum squared complex correlation magnitudes
  over the 21 or 22 characters in one lane. This permits a new RF phase
  every 6.67 ms while keeping a common Bell 202 phase hypothesis for the
  lane. Search both NRZI states and 16 evenly spaced starting audio phases.
  The two legal characters end with opposite audio phases, allowing reuse
  of four templates per character and state/phase pair. The
  [production encoder](../../../../../src/tunnel/sonate_signal.cpp)
  supplies the differential character choices for every byte. No previous
  lane value is needed. The two native bank branches also incorporate the
  ten-character pilot into lane zero. The direct template model uses the
  pilot for acquisition only and scores the data characters independently.

### Acquisition and page decisions

The broad search uses the reference projection for all three branches.
That gives the discriminator the benefit of IF-assisted acquisition.
Search 1.33–1.85 seconds after every public key with the native Rapid
pilot at four-sample stride and −18, −14, −10 and 0 Hz. Refine the best
start within six samples at unit stride with ±3 Hz in 0.5 Hz steps. The
fine search normally covers 13 starts, clipped or shifted at the edges.
Keep a key if its peak reaches 50 and beats the strongest competing marker
in that fine search by a factor of at least 1.20. Exclude all 32 scheduled
quiet controls from byte decisions. Count marker passes there separately.
A preliminary harness incorrectly reused a peak across calls that reset it,
leaving only the final frequency. That invalid trial was discarded. The
retained search compares each call's peak and competitor explicitly.

The optional **fit** is a separate retrospective trial added after the
first +12 dB miss. Form lines from pairs of active broad markers at
least 32 s apart with an absolute slope no greater than 2,000 ppm.
Take the largest consensus within 5 ms, requiring at least five markers.
Fit delay by least squares on that set, reject an out-of-range slope and
take the upper median tone. Reacquire each key within ±5 ms of the line
and ±2 Hz of that tone in 0.5 Hz steps. The narrower trial uses a score
floor of 32 and the same 1.20 competitor ratio. A failed fit supplies no
observations. The fit changes the window and gate together, so its effect
does not isolate the clock correction alone.

Every admitted lane contributes a tentative byte. Rank by the best minus
runner-up score divided by the standard deviation of the 256 scores.
Repeated coordinates retain the higher merit, independently for each
strategy. Sort by decreasing merit. Test prefixes of length 54, 56 and
so on using
[`Observations::verify`](../../../../../src/tunnel/sonate_page.cpp), which
checks the native page hypotheses and integrity. Stop each strategy at its
first success. This offline erasure policy differs from the GUI's candidate
gates. The counts in the table describe tentative choices and can include
many errors. Only the post-run [tabulator](matched_report.py) compares
the ordered choices with the [verified word](../replay/positions.tsv).
`verified_prefix` is the number of positions supplied at first verification,
zero for failure. A 56-entry prefix can recover the 54-source-byte record
with one erroneous position. Each successful run produced `6162337069`
in hex. Page integrity provides no sender authentication.

### What survived

Each noise trial adds a zero-mean Gaussian stream to the original real
48 kHz samples before filtering. The full-recording RMS was 0.26883683.
Added noise standard deviation equals that RMS times `10^(dB/20)`.
The reference includes interference and background already present in
the compressed recording. The levels denote **added power relative to
the entire recording**, with no clipping or AGC after addition. They
are neither absolute RF sensitivity nor a calibrated signal-to-noise
ratio. Seeds index independent perturbations of one recording. Same-seed
levels reuse the same variates, and all branches see identical samples.
The fresh seeds test additional noise on the same pass and radio site.

On the original IF, the broad search passed 51 of 64 active and 9 of
32 quiet markers. Of 128 distinct tentative bytes, the discriminator,
reference and matched branches recovered 116, 118 and 120 correct,
respectively. All verified at their first 54. The fitted search used
42 anchors, measured −571.77 ppm of apparent delay slope and admitted
44 active and zero quiet markers. All three again verified at 54.
The slope includes recorder timing and relay delay. It cannot identify
a particular oscillator.

The table counts verified pages per three paired trials. Seed 7100 was
used in development. With broad search all three verified at 0 and +9 dB,
and only reference and matched at +12. The initial test used 7101–7103.
After observing its misses, the clock fit was added. Seeds 7111–7113 were
fresh for the frozen +12 and +15 dB comparison. The intermediate levels
+13 and +14 were explored afterwards on those same noise realizations.

| Seeds | Added dB | Search | Centered | Reference | Matched |
| --- | ---: | --- | ---: | ---: | ---: |
| 7101–7103 | +9 | broad | 3 | 3 | 3 |
| 7101–7103 | +12 | broad | 0 | 2 | 2 |
| 7101–7103 | +15 | broad | 0 | 0 | 0 |
| 7111–7113 | +12 | broad | 0 | 3 | 3 |
| 7111–7113 | +12 | fit | 0 | 3 | 3 |
| 7111–7113 | +13 | broad | 0 | 0 | 1 |
| 7111–7113 | +13 | fit | 0 | 3 | 3 |
| 7111–7113 | +14 | broad | 0 | 0 | 0 |
| 7111–7113 | +14 | fit | 0 | 0 | 1 |
| 7111–7113 | +15 | broad or fit, each | 0 | 0 | 0 |

* **Signal representation mattered.** In the fresh +12 dB fitted trials,
  21, 19 and 21 markers supported the fit. The centered discriminator got
  only 46/100, 47/112 and 42/104 distinct decisions right, fewer than the
  minimum 54 even with ideal sorting of those decisions. The projection
  got 83, 88 and 86 right and the matched bank got 83, 91 and 85.
  Both recovered all first 54 correctly in all three trials. Every branch
  had the same pass timing estimates and 3 kHz passband. Merely widening
  the passband or lowering a byte threshold cannot explain this result.
* **Acquisition and ordering also mattered.** On the original +12 dB
  failure, seed 7101, all three broad trials failed. The fit recovered the
  page in both IF branches. At +14 dB on seed 7112, the fitted matched
  trial verified with three errors among 60 ranked bytes. Reference had
  59 correct somewhere among 88 but three errors in the first 54 and
  failed throughout. This one boundary win does not establish a reliable
  extra dB from nonlinear templates. For three independent perturbations
  at a fixed level, even 3/3 has a two-sided 95% exact binomial interval
  of 29–100% and 0/3 has 0–71%, conditional on this same recording.
* **Controls.** Shift the samples 1.1 s later, leaving all keys, marker
  tests and ranking rules intact. On clean IF, and at +12 dB on both test
  cohorts, no shifted branch accumulated more than 50 distinct positions.
  The fitted controls found no consensus. One shifted run had a single
  incidental correct byte. No shifted input reached the minimum count
  for a page attempt. This checks alignment dependence but cannot measure
  the false acceptance rate of the page verifier.

## Conditional lane check

[Alignment-assisted trial](matched.cpp) · [Per-seed counts](matched_conditional.tsv)

This separate diagnostic grants every strategy the timing and tone in
[the clean FM stream trace](../replay/NM-stream.txt), selecting the 27
fields where any lane was strong. All four lanes compete at each selected
field, with no confidence threshold. This favors moments when FM worked.
It measures forced-choice rank at known alignment and cannot establish
acquisition, erasure reliability or page recovery.

Number just those 27 fields chronologically from one. Odd ordinals determined
the deviation model using the original signal and 0, +6 and +12 dB noise
with seed 7100. Scanning 500–3,000 Hz in 500 Hz steps gave 191, 196, 196,
196, 187 and 187 correct choices respectively out of 224. The middle tied
value, 1,500 Hz, was fixed before evaluating the other 13 fields. It is a
receiver parameter. The transmitter deviation remains unknown. The reference
projection was added as a comparator after the initial three-way test.

Top-ranked correct decisions on the other 13 fields are below. Noise
rows pool seeds 7101–7106. Nominal uses a 12 kHz mixer with the same
3 kHz filtered discriminator. The late control shifts the clean sample
read by +1.1 s without changing alignment assumptions or expected words.

| Added dB | Decisions | Nominal | Centered | Reference | Matched |
| --- | ---: | ---: | ---: | ---: | ---: |
| Original | 52 | 51 | 50 | 48 | 50 |
| −12 | 312 | 300 | 303 | 288 | 300 |
| −6 | 312 | 299 | 302 | 288 | 300 |
| 0 | 312 | 292 | 299 | 288 | 297 |
| +6 | 312 | 197 | 280 | 283 | 288 |
| +12 | 312 | 27 | 120 | 252 | 253 |
| +18 | 312 | 1 | 7 | 90 | 121 |
| Late | 52 | 1 | 1 | 1 | 0 |

At modest added noise, simply recentering helped the discriminator.
At high noise, the two IF methods retained substantially
more correct choices. The +18 dB comparison warrants particular care.
Matched recovered more lanes there, but all blind page trials had
already failed at +15 dB added noise. The chosen fields and repeated
noise draws are correlated, so these totals are descriptive. The
observed advantage is consistent with loss of reliable adjacent-sample
phase increments at low signal levels. It cannot uniquely assign a
physical mechanism or predict a live threshold.

### Does using both sidebands help?

**Yes, particularly with substantial added noise.** This comparison changes
only the filter on the data input to the reference projection. All three
arms use the same 43-sample carrier estimate derived from full-band IF,
the same 13 held-out fields, tone, timing and noise, and the same native
bank. Each filter is a centered 97-tap Hamming-windowed sinc at 48 kHz.
Nominal edges relative to 13,070 Hz are −3,000 to +3,000 Hz for both,
−400 to +3,000 for upper and −3,000 to +400 for lower. The latter two
translate a 1,700 Hz low-pass prototype by +1,300 and −1,300 Hz.

“Gain/loss” counts individual paired decisions where the two-sided result
was right and the one-sided result wrong, then the reverse. “Both only”
counts decisions that were correct with both sidebands when each
one-sided alternative failed. The [eight outcomes per trial](matched_sides.tsv)
use three correctness bits in the order both, upper, lower. For example,
`correct_100` counts the “Both only” column.

| Added dB | Decisions | Both | Upper | Lower | Gain/loss vs upper | Gain/loss vs lower | Both only |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Original | 52 | 48 | 48 | 47 | 0/0 | 1/0 | 0 |
| −12 | 312 | 288 | 288 | 283 | 0/0 | 5/0 | 0 |
| −6 | 312 | 288 | 287 | 283 | 2/1 | 5/0 | 1 |
| 0 | 312 | 288 | 286 | 284 | 3/1 | 4/0 | 1 |
| +6 | 312 | 283 | 278 | 279 | 7/2 | 6/2 | 1 |
| +12 | 312 | 252 | 207 | 199 | 51/6 | 56/3 | 23 |
| +18 | 312 | 90 | 44 | 47 | 49/3 | 48/5 | 27 |
| Late | 52 | 1 | 0 | 1 | 1/0 | 0/0 | 0 |

At +12 dB, both sidebands gave 5–10 more correct choices per 52 than
upper and 6–11 more than lower. At +18 dB those ranges were 6–9 and
4–9. Thus all six paired noise streams favored using both at each of
these two levels. At +6 the difference against upper ranged from a loss
of one to a gain of two. The 312 decisions at each level share fields
and noise within a trial. The six whole-stream comparisons describe
repeatability under added noise on this one recording. For any one fixed
comparison, treating whole-stream perturbations as independent, 6/6 wins
gives a two-sided 95% exact binomial interval of 54–100% for the chance
of a strict win. This is a descriptive interval. It does not adjust for
multiple settings or extend to other passes.

Each one-sided filter deliberately includes the carrier, overlaps its
counterpart near center and has a finite transition band. Energy from
the nominally excluded side can still enter the carrier estimate and
filtered data. The broader data passband admits more noise as well as
more modulation. These results show a net advantage of combining those
bands in this projection. They cannot measure the power of either
sideband in isolation, prove a fixed sensitivity gain, or separate the
effects of filter weighting, noise and signal energy. The conditional
comparison makes no new page or blind acquisition claim.

## Reproduce

Use the [archived replay instructions](../replay/README.md#reproduce-the-inputs)
to regenerate the full-window `Alamogordo-IF/capture.f32le` in a scratch directory. Set
`scratch` to that directory before running the commands.
From the repository root with the same Linux Release libraries built, run
the following. The tabulator can aggregate existing scratch outputs by
omitting `--run`. It performs no DSP.

```sh
r="$PWD/_ref/satellites/SONATE-2/20270101-1105/receiver"
scratch=$(realpath "$scratch")
for name in matched matched_blind; do
  (cd build/dev && c++ -std=c++20 -O3 -ffp-contract=off -Wall -Wextra \
    -I../../include "$r/$name.cpp" -o "$scratch/$name" -Wl,--start-group \
    libdatapump_tunnel.a libdatapump_fast.a libdatapump.a \
    libdatapump_fast_signatures.a libdatapump_sqisign_i.a \
    libdatapump_native_offline.a libdatapump_fft.a third_party/xz/liblzma.a \
    -Wl,--end-group -lcrypto -ldl)
done
python3 "$r/matched_report.py" "$scratch" --run "$scratch/Alamogordo-IF/capture.f32le"
cmp "$scratch/matched_conditional.tsv" "$r/matched_conditional.tsv"
cmp "$scratch/matched_sides.tsv" "$r/matched_sides.tsv"
cmp "$scratch/matched_blind.tsv" "$r/matched_blind.tsv"
```

The measured stack used Linux x86-64, Ryzen 5 PRO 5650U, GCC/libstdc++ 14.2,
and native libraries at `6d9f84d7`. Each diagnostic ran single-threaded,
with up to three independent trials at once. The IF and template buffers,
phasors, products and correlation sums are FP32. Time and oscillator setup,
RMS, clock regression and rank standardization use double precision
for scalar calculations. The
random source is `std::mt19937` followed by `std::normal_distribution<float>`.
For bitwise repetition use the same toolchain. Once comparison finishes,
the temporary executables, regenerated audio and per-trial scratch can be
discarded. The archived source, original recording, tables and method
retain the evidence.

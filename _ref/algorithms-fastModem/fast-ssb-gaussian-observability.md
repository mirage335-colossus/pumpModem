# Fast SSB Gaussian acquisition and physical-null observability

## Current appraisal of narrow radio OFDM

The acoustic OFDM receiver requires at least 512 active tones and an
independent verification word. A 2.4 kHz band with that many tones needs
spacing at most about 4.69 Hz and at least 213 ms of useful symbol time.
At 48 kHz, the corresponding existing power-of-two geometry needs at
least 16,384 FFT points and has at most 2.93 blocks/s even before the cyclic
prefix. HF Common's 1 Hz Doppler declaration requires at least five QAM
symbols/s under the current Fast specification. The acoustic receiver also
refits per-bin coefficients on the coding-cycle cadence and tracks common
gain between those fits. A changing delay profile can invalidate those
coefficients during DATA and make a present signal fail the old absence
check. These constraints exclude that receiver from spread SSB Auto.

A prospective design calculation for 48 kHz with a 2,048-point FFT and a
384-sample cyclic prefix gives 23.4375 Hz spacing, an 8 ms guard and
19.74 blocks/s. Between 400 and 2,600 Hz, a budget of 60–70 DATA tones
would yield roughly 1.18–1.38 kbit/s for QPSK at code rate 1/2 before
other framing overhead. If the prefix isolates blocks and the residual
CFO is 0.15 Hz, the mean normalized ICI is at most
`π²(B²/4 + δ²)·(N/Fs)²·(1 − N⁻²)/3` for a zero-mean Doppler spectrum
with width `B = 2σ` and constant residual offset `δ`. This follows from
`1 − cos(x) ≤ x²/2` applied to the squared magnitude of the mean
within-block complex rotation. At 1 Hz width that bound is about −27.9 dB.
The mean bound does not constrain per-symbol reliability during a fade.
A shorter block would need CFO correction before its FFT, current
delay-bounded channel estimates, independent presence evidence for six
seconds of physical quiet, and measured peak-power backoff. The current
native acoustic waveform's nominal RMS at its default level is about
7.6 dB below the nominal single-carrier SSB RMS. An equal-peak comparison
needs to preserve that headroom and measure clipped samples.

Recent doubly selective OFDM methods make stronger design assumptions
explicit. The 2024 DD-OFDM study uses a different frame precoder and a
sparse channel model. The 2025 zero-padded study estimates fast and slow
channel changes separately and equalizes multiple local channel responses.
In wider HF simulation, the reported OFDM versus cyclic-prefix single-carrier
ranking also reversed with disturbance. These are design alternatives and
counterexamples to general OFDM superiority, with no validation of the
present 2.4 kHz Fast waveform. [Gopalam et al. (2024)](https://researchers.mq.edu.au/files/339686431/337927197.pdf),
[Lorca Hernando et al. (2025)](https://e-archivo.uc3m.es/bitstreams/4a795872-c652-4a44-927c-d20a0e3bad38/download),
[Ibrahim, Abdelaziz and Salah (2021)](https://link.springer.com/article/10.1007/s11235-021-00781-2),
[Li and Cimini (2001)](https://doi.org/10.1109/26.911445).

## Qualification boundaries for higher-order radio QAM

Watterson simulations with two taps, 6 ms delay, 3.6 Hz Doppler shift and
7.2 Hz spread reported high-order QAM degradation even at 30 dB. Separate HF work on 2,400-baud
STANAG waveforms in doubly selective fading found that a blockwise
frequency-domain equalizer lost performance when the channel changed inside
its processing block. Their better result used a time-varying channel model
and a different receiver. These findings are consistent with treating modeled
SNR, delay relative to symbol time, and the time from the DATA to its pilots
as separate admission conditions. [Ismail and Mohamedpour (2023)](https://doi.org/10.1049/cmu2.12643),
[Low-complexity frequency-domain turbo equalisation (2017)](https://doi.org/10.1049/iet-com.2017.0021).

Longer-waveform or different SNR-reference comparisons also retain the
scope of their channel models. A 2025 HF timing paper notes that the fixed
Watterson process does not model long-term changes in HF channel statistics.
A 2026 comparison develops a nonstationary model for moving platforms,
with time-varying path conditions. Neither paper validates the Fast 16-QAM
tracker, and the fixed several-minute Fast cohorts do not describe
nonstationary long transfers or aeronautical geometry. [Adaptive Modulation Tracking (2025)](https://pmc.ncbi.nlm.nih.gov/articles/PMC12300668/),
[Time-varying HF channel simulation (2026)](https://www.sciencedirect.com/science/article/pii/S1874490726001692).

Research and theoretical calculation, 29 November 2026. This note records
negative results and possible remedies for the Gaussian channel selections in
[the channel-defaults review](fast-channel-defaults-2026-11.md). It does not
qualify Fast sensitivity, physical HF propagation, or a success probability.

## Matched native receiver findings

The starting source was `5b18e000a359911e5a40a777cd8ffccdb35be145`, with the
current task's GUI/default and receiver-constructor edits. The operating native
SSB profile was QPSK, rate 1/2, a 16,200-bit LDPC frame, 2,181.818 symbols/s,
2,048 startup symbols, and sixteen public pilots after each sixteen payload
symbols. A six-byte source used two coding cycles and sixteen physical
intervals. Tests used the production encoder, transmitter, sampled channel,
receiver, and decoder. The deterministic encoder and sampled channel used seed
421 or 424 independently; they were not independent probability trials.

The requested disturbed mid-latitude test is two Gaussian-fading paths at 0
and 2 ms with 1 Hz full `2σ` Doppler width. At 20 dB SNR in 2.4 kHz, seed 421
did not acquire with the original twenty-four-word fit. Removing noise and
oscillator errors did not repair acquisition. Early public-training residuals
were about `1e-5` in that strong control, but the independent marker was not
verified. Thus a small training residual did not establish predictive channel
validity at the later marker.

For a Gaussian spectrum, complex-gain correlation is
`R(t) = exp(-2π²σ²t²)`. With width `B = 2σ = 1 Hz`, twenty-four 64-symbol words
span about 0.704 s, for correlation about 0.087. Eight words span about 0.235 s,
for correlation about 0.762. These are theoretical values for the stated
stationary Gaussian model, not reception predictions. The existing
[diffuse-channel calculation](../algorithms-matrixModem/fsk-diffuse-cover.md) provides the same model
and its limits.

The local FIR's old nine half-symbol taps spanned only four symbols, about
1.83 ms at this baud rate. A 2 ms path separation required a wider local span.
An eight-word fit together with thirteen half-symbol taps recovered the
strong seed-421 control exactly, including physical quiet. A canonical
receiver correction preserves the original twenty-four-word attempt, then
tries the final eight already observed public words only when the long fit
has no independently verified marker. Both attempts retain the marker and
decoy checks; their work and maximum workspace must remain charged.

This correction did not settle the complete default. At 20 dB with the GUI's
100 ppm baseband and independent IC-7100 oscillator declarations, seed 421
recovered both coding cycles with no failed cycle but scored zero quiet ticks.
The local FIR deliberately converts a nonzero multipath singleton null into
`no_detection`; its separate low-power corroboration requires substantially
more signal/noise separation than this case supplies. Removing that safeguard
would infer a mixture null from separately projected singleton tests and is
not justified.

Seed 424 also failed a coding cycle in the strong, noise-free, oscillator-free
control. It emitted all sixteen intervals, with wrong hard signs already in
the first interval and larger errors later. Disabling protected-cycle feedback
gave identical hard-sign counts and EVM. This is evidence of a remaining
channel-model/tracking problem; neither noise, oscillator errors, nor verified
cycle feedback is necessary for this realization's failure. A quiet-only
repair cannot qualify this default.

The next diagnostic identified an actual support omission. Seed 424's acquired
atoms were all near one delay: approximately -0.55 to 1.7 input ticks, with the
dominant atom at zero. Its chosen local FIR had only three taps, first delay
-11 ticks and total span 22 ticks (0.458 ms), despite the declared 2 ms path
spread. A path weak during acquisition was omitted from the local basis and
could not be recovered when it became stronger. Raising only the maximum
allowed tap count does not fix an allocation that still chooses three taps.

For observed reliable support `[a,b]`, span `S=b-a`, and declared maximum
differential delay `D`, the compatible-origin union is
`[a-max(0,D-S), b+max(0,D-S)]`. The detected path may be the earliest or the
latest path, so the remaining uncertainty extends on both sides. If `S>D`,
retain the wider observed span and report the declaration mismatch; do not
shrink it or claim that the `D`-limited proof applies. The requested physical
delay is distinct from the receiver's larger 22 ms acquisition search floor.
A nearly single observed path with `D=2 ms` needs about nineteen half-symbol
taps at the nominal SSB rate. An explicitly bounded 25-tap local model can
cover that case. Wider Gaussian declarations must reject or explicitly retain
a supported fallback, never silently truncate their declared support.

The same-source seed-424 strong control then passed exact reception and physical
quiet after this support propagation. At 20 dB with default oscillator stress,
both public seeds 421 and 424 decoded all sixteen intervals and both coding
cycles with zero failed cycles. Seed 421's grid used eleven taps. Seed 424's
grid used nineteen taps from -99 to +99 input ticks, replacing its old three
taps from -11 to +11 ticks. Both noisy runs still scored zero quiet ticks,
leaving quiet certification as a separate unresolved problem at that stage.

## Theoretical common-subspace calculation

The retained native calculator is
[`fast_quiet_joint_rank.cpp`](../../_appraisal/algorithms-fastModem/fast_quiet_joint_rank.cpp).
It uses the production finite `SsbPulseCache`, including the receive frontend,
and LAPACK 3.12 SVD for this offline calculation. It is not a second modem or
an operating dependency. The initial checked calculator SHA-256 was
`88f05f51732f69056837ee9abedac536c4af1afc7e70342ad576bb5163836a94`, including
the hypothetical pilot/marker and weak-direction/noise variants. The extended
calculator SHA-256 is now
`d5c441ffe56081addce5ddbf7f5ed309082f2ab423269226358a803328d3de43`;
it preserves the historical proxy mode and adds actual-v6-word mode 2,
negative/positive tap origins, exact native FIR covariance and normalized
excess reporting. Compiler:
Debian GCC 14.2.0. All results
below are fixed-geometry calculations without receiver noise or decoded bytes.

Let `A` contain the received public-waveform columns for the admitted channel
gains. Let `U` contain unknown-payload nuisance columns through the same delay
bank. Form an orthonormal basis `Q_A` of the raw public-channel space, project
it away from `U`, and report the smallest squared singular value of
`(I - P_U) Q_A`. This is the worst retained channel direction. A trace or a
maximum singleton correlation can hide a nearly unobservable mixture.

The nuisance bank permits each unknown source contribution at each path to
vary independently. This is a conservative linear relaxation of the true
bilinear convolution, where all paths share the same unknown source symbols.
Failure of this relaxed test rules out this particular easy linear null test;
it does not prove that every nonlinear physical-channel detector is impossible.
The affine cases include the production pulse's tap moment, so both gain and
gain slope are represented consistently with the native local model.

All actually public neighboring training, marker, and pilot symbols are
included. The finite pulse support is about **75.6364 symbols on each side**
at the nominal SSB geometry. That support must be included when claiming
independent fit and score observations.

The table gives worst retained energy at nuisance SVD cutoffs `1e-6`, `1e-8`,
and `1e-10` relative to the largest nuisance singular value. These are numerical
rank sensitivity checks, not receiver thresholds or admission policy.

| Geometry | Channel bank | Rows | Worst retained energy, three cutoffs |
|---|---|---:|---|
| Baseline 16-data / 16-pilot, 8 groups | 13 static half-symbol taps | 1,408 | `3.99e-12`, `3.79e-13`, `1.95e-13` |
| Same, exact 0 / 2 ms paths | 2 static paths | 1,408 | `0.195`, `0.167`, `0.166` |
| 16-data / 32-pilot, 4 groups | 13 static taps | 1,056 | `0.00220`, `0.000296`, `0.000146` |
| 16-data / 64-pilot, 4 groups | 13 static taps | 1,760 | `0.134`, `0.114`, `0.106` |
| Same | 13 affine taps | 1,760 | `0.00425`, `0.00143`, `0.000791` |
| 16-data / 128-pilot, 2 groups | 13 affine taps | 1,584 | `0.0493`, `0.0347`, `0.0286` |
| 64-data / 128-pilot, 1 group | 13 affine taps | 1,056 | `4.61e-8`, `3.56e-8`, `7.35e-9` |
| 64-data / 256-pilot, 1 group | 13 affine taps | 1,760 | `0.0575`, `0.0518`, `0.0498` |
| Isolated 256-symbol marker, ordinary 16/16 neighbors | 13 affine taps | 1,408 | `0.111`, `0.106`, `0.103` |
| Same marker, actual expanded single-path-compatible span | 19 affine taps | 1,408 | `0.0869`, `0.0790`, `0.0777` |
| Same marker, full bounded local span | 25 affine taps | 1,408 | `0.0604`, `0.0595`, `0.0589` |

The two-path result uses the exact 2 ms displacement for this theoretical
comparison. An operating receiver must obtain path support from public
observations, with uncertainty and missed-path limits; it cannot receive the
simulator's true delays. Allowing three unconstrained neighboring taps around
each of two delays greatly reduced worst-direction retention. A narrow known
two-path bank therefore cannot silently justify quiet on a general room/FIR
channel.

The isolated-marker calculation preceded the SSB v6 implementation: it uses a
256-symbol public word at every fixed interval, with ordinary sixteen-symbol
pilots elsewhere. Its historical proxy word repeats the 64-symbol sync primitive;
it is not the final pseudorandom 256-symbol v6 table. The independent actual
native v6 screen measured a 25-tap minimum retained fraction of 0.044465,
smaller than this proxy's 0.0589. That native bank is centered about the
observed path, whereas the historical proxy used nonnegative tap origins;
the difference is not attributable solely to the word. The recurring long-marker geometry is now the
implementation candidate. It
provides a potentially useful, broadly observable calibration witness at much
less airtime cost than replacing every short pilot with a long word. It does
not by itself prove the intervening samples absent. A proposed receiver must
independently calibrate an admissible noise/null model on that witness, freeze
it, and score every intervening physical observation. Unscored gaps, EOF,
source flags, and a missing marker cannot supply six seconds of quiet.

## Next discriminators and limits

A provisional scale-invariant joint-fraction cutoff of 0.55 was rejected by a
separate theoretical weak-direction control before qualification. With the
25-tap affine 256-symbol marker and strict `1e-10` nuisance rank, one fixed
native-frontend white-noise draw (seed 421) gave joint fraction 0.30215 and
retained-noise fraction `κ = ||Q_U n||² / ||n||² = 0.49018`. A continuing
signal in the weakest retained channel direction, normalized to 6 dB raw
in-band SNR, gave fraction 0.44345 and would incorrectly fall below 0.55.
At 20 dB it gave 0.94133. These are fixed-geometry component calculations with
favorable timing, not whole-receiver sensitivity results. The weak direction
can be very poorly conditioned in the raw delay basis; its raw singular-value
ratio was about `1.33e-9`, which must not silently disappear under a loose
numerical rank cutoff.

Filtered noise is colored, so the usual white-noise subspace dimension ratio
does not supply this statistic's distribution. Bank-specific white and colored
noise calibration, independently held-out seeds, and near-recoverable continuing
controls are required before choosing an engineering cutoff. A lower absence
cutoff trades noise-only completion rate for protection of weaker signals; it
must not be increased merely to make a quiet-tail test finish. No CFAR or
population false-alarm probability is inferred from a handful of draws.

An implementation needs a bounded native joint-bank detector, explicit colored
noise assumptions, a justified statistic and threshold, and tests that active
Gaussian data are never counted as quiet in the checked cases. Hold the null
decision when its required channel direction is unobservable. The recurring
marker may also improve tracking, but that must be checked against the exact
strong seed-424 failure before accepting a payload remedy.

## Acoustic continuation and bounded implementation findings

The extended actual-v6 calculation uses one 256-symbol marker, full public
neighbors and twenty-five affine taps with half-symbol indices −12 through
+12. The reproducible arguments are
`1 25 1 1 '-12,-11,-10,-9,-8,-7,-6,-5,-4,-3,-2,-1,0,1,2,3,4,5,6,7,8,9,10,11,12' 256 16 2`.
At relative SVD rank `1e-10`, its 1,408 rows and 600 nuisance columns retained
330 nuisance directions and a minimum channel-direction fraction of 0.044477.
The raw channel-bank singular-value ratio was `1.89e-9`.

For white real input through the actual frontend, let `C` be its finite-FIR
covariance after current common-carrier derotation. The geometry reference
`q = tr(P_known C) / tr(Q_unknown C)` is a ratio of expected energies, **not**
the exact expectation or distribution of their random ratio. The actual-word
calculation gave `q=0.326190` and expected retained-noise fraction 0.504882.
Its fixed seed-421 noise had joint fraction 0.326780 and normalized excess
`Z=(T-q)/(1-T)=0.0008769`. The weakest-direction controls gave:

| Raw in-band SNR | Joint fraction | Normalized excess Z |
| --- | --- | --- |
| 0 dB | 0.385109 | 0.0958216 |
| 6 dB | 0.507739 | 0.368809 |
| 20 dB | 0.932887 | 9.03987 |

The independent actual native bank gives closely agreeing `q=0.326242` and
retained-noise fraction 0.504799. A later exact native callback confirmed **600
columns**, pivoted-QR numerical rank 348 and independent SVD numerical rank
330 on the same captured matrix. An earlier inference of 608 native columns
confused the historical proxy with the actual capture and is corrected here.
The two rank rules use different numerical truncation methods; equal tolerance
labels do not imply identical retained spaces. Numerical truncation of the conservative
nuisance relaxation is not exact annihilation of arbitrarily large nuisance
coefficients.

The shared normalized cutoff `Z<=0.15` is the next bounded candidate, frozen
from original calibration seeds 421/423 and this actual-word calculation.
The 0 dB weakest-direction marker remains below it. That weakness is retained:
the source's corresponding physical channel, gain norm and whole-body veto
must be examined before it can support a complete-receiver claim. The earlier
shared raw-`T<=0.40` candidate has a direct premature-completion failure on a
continuing acoustic waveform, recorded in
[the component and continuation record](fast-marker-null-screen.md).

The same canonical receiver exposed a separate physical-quiet failure on the
maintained acoustic-short −3 dB fixture: 1,000 baud, QPSK 2/3, 1,944-bit LDPC,
depth one, 32 data symbols between sixteen-symbol pilots, a 0.3-amplitude 5 ms
echo, and +100 ppm clock offset. All two public-text intervals decoded with
zero failed frames, but the existing 6.25-second observed noise tail did not
finish. Extending that actual tail to 10.25 seconds also failed, so changing
the transmit-time target would not repair the cause.

The new joint marker route did execute: three 192-symbol markers were scored
null, with last joint fraction 0.09378 and worst retained fraction 0.22060.
A direct native receiver diagnostic then showed that each marker successfully
froze its measured noise ceiling (approximately 0.0087–0.0092), but the very
next body unit cleared it. The cause was the helper's fixed 250 ms sample-count
bound: the actual eight-group body units span about 384 ms and were rejected
before their measured power or coherence could be considered. This finding
motivates an explicit bound derived from fixed public unit geometry; it does
not justify relaxing a noise-power threshold or bridging unscored samples.
With that scalar unit bound supplied, the identical native fixture completed:
two decoded intervals, zero failed frames, 6.08517 seconds of actual scored
quiet, four independently null markers and fourteen calibrated body units.
The helper's quarter-second calibration-core bound, frozen power ceilings and
coherent veto remained unchanged. The temporary actual-helper wrapper was
removed after this result was recorded; the maintained acoustic test provides
the integration regression.

A temporary row-major layout for the same column-pivoted, twice-reorthogonalized
native QR preserved all twelve printed digits of the four SSB noise-calibration
fractions and their ranks. On the local Ryzen 5 PRO 5650U it took 1.65–1.80 s
per 25-tap marker, versus 1.41–1.67 s for the existing column layout, and raised
reported transient evidence workspace from 27,664,128 to 33,336,384 bytes.
Both temporary layouts were compiled with GCC 14.2 `-O2`; the production
Release build instead uses `-O3 -ffp-contract=off -fno-fast-math`.
The layout experiment was removed. These four component timings are not a
complete-receiver capacity claim; transmitter, channel generation, startup,
payload tracking, callback FEC, and unsuccessful acquisition require separate
accounting.

The calculator and this note are retained theoretical research. Temporary
diagnostic executables in `/tmp` can be removed when the current discriminator
ends. Native source trial logs serve the current unresolved default-channel
investigation; distill new findings here before retiring redundant outputs.

## Full-suite corrections: broad quiet routing, cached inputs and SSB tail

A subsequent Fast run passed **73 of 80** cases and failed seven:
`fast_low_rate`, `fast_simulation`, `fast_ssb_equalizer`, `fast_ssb_local_fir`,
`fast_ssb_receiver`, `fast_configuration_contract`, and `fast_cli`.
This section records bounded isolated diagnosis of three failures, not a final
central-suite pass. Other owners handle the remaining cases. The original
failures remain evidence; passing component measurements do not erase them or
qualify complete-receiver CPU capacity.

### Broad fading: use the selected model's applicable quiet scorer

The original `compact_fading_stream` fixture selects the clean default
920.146-baud acoustic-short waveform, then applies its existing fixed-ray
30 Hz/7 ms spread, both selective depths 0.65, oscillator errors, and seed 418.
Its 640-byte source produces seven v5 fixed intervals. Despite the initial
combined acquisition/quiet error message, acquisition **succeeded**, all seven
intervals decoded, and there were zero failed LDPC frames/cycles. The selected
model was sparse delay/Doppler; its rejected local-FIR candidate had 15 taps.
The complete supplied 6.25-second noisy tail gave zero scored quiet, zero absent
units and 12 no-detection units. No joint marker was scored because this genuine
broad evolution is outside that local marker criterion's applicability.

The failure was not repaired by changing preset, source, channel, seed, FEC,
quiet requirement or tail duration. The production dispatch correction retains
an auxiliary local-FIR quiet model only when its joint-marker scorer is
applicable; otherwise the selected sparse model supplies its own public quiet
scorer. A matched native run of the unchanged fixture then recovered exact
source with all seven intervals, zero failed frames/cycles, 13 absent units,
zero no-detection units and 6.09319 seconds of scored quiet. Completion tick
1034959 was at least six input-clock seconds after actual channel quiet-start
tick 741508. The complete isolated `test_fast_simulation` passed.

The fixed legacy first/last public units in this waveform each span 480 symbols,
about 0.521656 s, larger than the helper's 250 ms calibration-core bound. This is
not the measured selected-sparse failure's repair: changing the quiet-model
routing alone resolved it. Whether a **selected local-FIR** model with joint
markers disabled can still need those longer verified-signal anchors is a
separate theoretical follow-through; it must not be dismissed by the sparse
route pass.

### Local-FIR component fixture and cache support

The failing clean component fixture first scored a live recurring marker at
ordinal 1, then substituted an unrelated zero waveform at the same ordinal in
the same model. Marker evidence is cached for immutable input timestamps; that
sequence reused the live result for a different input stream. The repaired
fixture uses an independent model for the zero stream, preserving the live
presence control, complete observed-zero absence, cancellation, and missing
support assertions. Partial support is checked **before and after** a complete
cached score. Production cache lookup now checks that the supplied view covers
the cached range before returning it. No missing samples are synthesized.
The complete isolated `test_fast_ssb_local_fir` passed with the corrected cache
support guard. This distinguishes a fixture's changed-input identity from the
separate required range precondition; neither assertion was weakened.

### SSB physical-tail budget from complete public units

The direct sparse SSB integration fixture uses 64-QAM, 64,800-bit LDPC 3/4,
pilot spacing 64, and the v6 recurring 256-symbol marker. It acquired and decoded
all 64 intervals with zero failed frames, but its former 300,000-sample/6.25-second
zero tail ended with only 287,368 ticks (5.986833 s) of scored absence. Nineteen
complete units were absent and none were no-detection or unscored. The next
unit `[1311312,1326580)` lacked native input support at input count 1322603.
The marker revision makes this complete eight-group unit 694 symbols, about
0.31808 s. The earlier helper considered marker/two-pilot span alone and missed
this larger unit; EOF was correctly not accepted as completion.

The corrected SSB-only `end_silence_samples` derives the longest unit from both
legacy marker/body partitions and the joint-marker/separate-body partitions.
It includes native FIR support, center-grid rounding, symbol-boundary/pulse
clock uncertainty and the existing 24 ms admitted excess-delay maximum. With
`b` the largest unit's symbol span, baud `r`, native frontend radius `F`, stride
`d`, input rate `Fs`, TX RRC radius `R`, and admitted relative clock bound
`c=0.001`, the implemented conservative budget is

```text
g = b/(r*(1-c)) + 0.024/(1-c)
    + (1 + R*c/(1-c))/r + (2*F + 2*d)/Fs
N_tail = ceil(Fs * max(6.25, (6 + g)/(1-c)))
```

The finite TX waveform already includes its right pulse support. The boundary
term retains its clock uncertainty and the one-symbol past-last-coordinate
difference. Both raw FIR radii and two stride roundings are charged. Critically,
**the full six receiver-clock seconds are also expanded** when converting to
a nominal TX sample budget: scaling only the unit/propagation guard could lose
about 6 ms at the clock endpoint. Nonfinite or overflowing counts fail before
conversion to `uint64_t`. Unit duration scales with baud; it is not a magic
fixed padding interval. The acoustic branch is unchanged, preserving its
10.4222-second default estimate.

For this 64-QAM profile the corrected nominal budget is 305286 samples. The
full isolated `test_fast_ssb_receiver` passed, including authenticated exact
attachment recovery over 64 intervals with no failed frames, the interior hole,
narrow 183-baud source, and acquisition-grace controls. Additional fixed quiet
budget controls supplied 304980 and 305591 actual zero samples at the negative
and positive 0.001 clock endpoints. Both recovered the same exact authenticated
source and scored 302636 ticks (6.304917 s) across 20 complete absent units; the
5.5-second partial-quiet rejection remained in place. These controls exercise
**tail-duration compression only**, not waveform clock acquisition/tracking.
The default SSB QPSK guard remains under the existing 6.25-second floor.

The source retains a lower-bound check before subtracting the 5.5-second
partial tail, preventing an invalid shorter budget from underflowing into a
large synthetic observation. A source change cannot pass by accidentally
providing an unbounded tail. The helper changes supplied real zero/noise
samples, not the receiver's six-second absence contract or EOF/cancel behavior.

### Isolated-run provenance and remaining integration

The original compiled archive was
`a4b6c3e28363258a7525ddde04b5e9d05a72d879d5ff5eba60980604e67be045`.
Production replacement objects were linked before it, with matching public
interfaces:

- broad quiet receiver:
  `4f5e0394d1adbabd7e003acc84daeffc0b8c117a1d17ff9539a704eec75ff8fe`;
- broad quiet/local-FIR cache guard:
  `3d7799bb46bdbcc40b402eea22e1f59ba87cdfbc321e8d36268cf82186c84b09`;
- SSB tail helper:
  `b0d04d076e8fb91bfecfd128559dba0baff30a0d1289ccd38f02dcffb1c0adcb`.

The unchanged failing simulation executable was
`81b95ba0b38f80a181b26c7743431aab7719e9475bd9486178263a0014c6ba4a`;
the matched corrected simulation executable was
`2c46428b15e44165b30509e2e9e71f78767a6913c9d93e8b6d5704459598f83d`.
The failing SSB-tail diagnostic was
`6e3f5843d2de77ce280e145f879792bf5ce51d9859d67ebef44b21cfeccd73b3`;
the corrected full/clock-tail executable was
`439b8c8a01ef89485b7b1381ba042d87e042561ac0745b9c8906bcb528fd71a5`.
The corrected local-FIR component executable was
`b045e3274c995c1d4b03b1e2c85e256b4bba626e018c81f939e4d231e574a906`.
The simulation's first isolated link lacked the native audio objects and
executed **zero assertions**; adding the exact four audio objects from Ninja
repaired that prerequisite before the original failure was reproduced.

Temporary traces are `local-evidence/fast-simulation-compact-*.txt`,
`local-evidence/fast-ssb-tail-*.txt`, and
`local-evidence/fast-ssb-local-fir-cache-contract.txt`. They serve the current
central integration check; retain them until the consistent rebuild and
applicable suite finish, then remove redundant binaries/run receipts after
preserving corrected outcomes and limits. These isolated functional runs are
not capacity timings. The central result belongs in the maintained validation
record; no final full-suite or hardware-throughput pass is asserted here.

## Selected local FIR with a broad declaration: concrete liveness failure

The theoretical anchor follow-through identified a permitted case not covered
by the selected-sparse dispatch repair. The existing 1,000-baud acoustic echo
fixture can still select its 12-tap local FIR when the receiver declares a
30 Hz Doppler bound: the actual static channel is within that bound, and the
frontend/admission geometry is unchanged. That declaration disables joint
markers. Its legacy first/last verified-signal units each span 480 symbols,
480 ms; they need the observation bound rather than the 250 ms noise-core bound.
The independent mean-anchor range correction preserves the quarter-second
calibration core and the existing 0.001 reference-power fraction/absolute cap.
It is necessary range handling, not proof that the cap admits every noise floor.

A review-authorized canonical run then exercised exactly this case using
`fast_quiet_continuation_contract --modeled-echo-wide-declaration`.
Profile, source, salt, seed 431, AR(1) noise, 0.3-amplitude 5 ms echo, and the
strong/weak/strong PCM phases are identical by construction to `--modeled-echo`;
the declaration is supplied only after the PCM is generated. Only the
receiver's declared Doppler changes from 0 to 30 Hz. No sparse companion,
threshold change, default change or waveform sweep was introduced.

The run used a consistent rebuilt archive containing the mean-anchor range
fix. It confirmed `delay-doppler-sc`, selected local FIR with 12 taps, and zero
joint-marker tests throughout, asserted after every push. All 12 timed source
positions were handled; four weak cycles became FEC holes and **all six resumed
cycles verified their exact transmitted protected bits**. There was no physical
completion during live audio and no scored live quiet.

Nevertheless, the actual 6.25-second trailing noise interval did not finish:
physical completion remained false, longest quiet and absent units stayed zero,
and 28 units were no-detection. Calibrated low-power units and coherent vetoes
were both zero; no low-power ceiling was published. The test failed with
`Actual native quiet did not finish the continued waveform`. Thus the
mean-anchor range fix alone does not resolve the selected-local/joint-disabled
case. The receiver does not expose its hard reference cap in these diagnostics;
that unmeasured value must not be invented. The policy's absolute cap remains
2.5e-5, and the matched ordinary echo case's independent marker calibration
indicated a higher noise floor. This motivates examining admission or a
properly qualified quiet strategy, not relaxing the cap merely to pass.

This is a **liveness failure**, distinct from the earlier premature-completion
safety failure. The final physical-quiet assertion failed; whole-file success
is neither expected nor claimed across the four retained holes. The recorded
strong resumption confirms that those holes did not shift the source calendar.
No repair strategy was implemented by this discriminator, and no current
complete-path guarantee follows from it.

Provenance: source SHA-256
`fa04e82c9e7683bb8b08541287cc17071fc9a1dd09b7ae3993c255bfe36969c6`;
executable SHA-256
`a59eec9c47cdc6eabf95aba6a943511b041d6369fa0a363223af19ad386a192e`;
consistent archive SHA-256
`2f4ca32d3a649b870cfbf5e5f2f0104adf41a59bd92a5bcb70edf8839017a7e6`.
No replacement objects were mixed into this executable. The source was compiled
with GCC Release flags `-O3 -DNDEBUG -std=c++20 -ffp-contract=off`. The
performance owner released the CPU before execution and was notified again
when it ended. This run is functional evidence, not a capacity measurement.
Its temporary trace is
`local-evidence/fast-quiet-continuation-wide-declaration.txt`; retain it while
this concrete gap and the resulting admission/quiet decision are unresolved.

## Canonical native service profiling and the remaining CPU gap

The historical appraisal pair `fast_receiver_stage_profile.py` and
`fast_receiver_stage_profile.cpp` measured the canonical C++ receiver and the
same deterministic complete-channel fixture used above. Python inserts timing
scopes into compiler input and launches the native executable; it implements no
DSP, persistent receiver state, channel law or codec. Its temporary object and
executable were deleted on exit. The wrappers were retired after the revised
diffuse-channel policy prohibited their high-rate spread fixture. The timings
and provenance remain research; these historical commands are not an authorized
current replay. Stage
counters use atomics because numerical callbacks can run concurrently. Stage
wall totals are inclusive and overlap; **they must not be added** to estimate
whole-receiver service.

The pre-reservation-repair singleton-parallel discriminator used:

```
python3 _appraisal/algorithms-matrixModem/fast_receiver_stage_profile.py \
  --receiver-object /tmp/fast-pool-body-receiver.o 424 0 1 2 20 1
```

Those arguments retain seed 424, public six-byte source, 1 Hz/2 ms Gaussian
spread, 20 dB reference input SNR and the configured oscillator impairments.
This isolated native build used production arithmetic flags
`-O3 -DNDEBUG -std=c++20 -ffp-contract=off -fno-fast-math`, Ryzen 5 PRO 5650U,
12 visible logical CPUs, GCC 14.2, and a single receiver with W=24 admitted
software lanes. It decoded the exact source through all 16 public intervals,
reported no failed coding cycles, and completed from actual scored quiet.

| Phase | Input seconds | Receiver wall seconds | Process CPU seconds | Largest push seconds |
| --- | ---: | ---: | ---: | ---: |
| Startup | 1.87656 | 3.22978 | 21.3881 | 3.17236 |
| Active continuation | 16.0133 | 13.6404 | 13.5026 | 1.45780 |
| Actual quiet | 6.10508 | 10.2269 | 31.9957 | 2.40482 |

Peak reported DSP/workspace was 926,108,584 bytes; 23 helpers were started,
with 193,038,912 bytes charged to the live worker owner, and no serial fallback.
The later reservation repair also corrects telemetry for distinct saved
carried-grid pulse caches, so this old peak must not be promoted as a final
repaired-source bound. Quiet service was **1.675 s/s**, a point failure for
real-time service on this host. Active continuation below 1 s/s does not remove
startup backlog or the quiet failure. This is one fixed-case discriminator,
not a hardware ceiling or qualification of other channel/profile geometries.

The same run counted 18 joint QR calls totaling 3.67466 inclusive seconds,
12 covariance traces totaling 0.219507 seconds, six joint-marker evaluations
totaling 4.73332 seconds, and 52 quiet-unit evaluations totaling 6.72108 seconds.
These measurements motivate exact finite-support QR work: they do not justify
removing independent marker, pilot or body vetoes. Row-batched coefficient
construction, dimension-adaptive exact ridge projection, persistent bounded
QR/covariance workers and per-tap singleton scans retain those checks. The
serial protected feedback/tracker recurrence and ordered quiet ledger remain
unchanged. Independent simultaneous receiver simulations are not counted as
same-stream parallelism.

For that historical run, local-FIR source SHA-256 was
`33b6195152b7bc24b72622af26926342b4b7128d6e8a91a1b71903d6dca2165e`,
and the replacement receiver object was
`3c24554a192f42c912d98a332bc6a330b313bcf31b6b8de317542b074423f89a`.
The profiling launcher was
`454dab2585cf01b61a8505c78aa05d4794cffb97effee1095cf7f3bc5b296efb`,
and its native scope wrapper was
`f01f6f36ccc52f1ff288666be05e9e52504dc555247452962823d04928bd701e`.
The complete linked-archive and generated-executable hashes were not printed by
that launcher revision; this provenance gap is explicit and prevents treating
that isolated result as release certification. The launcher now additionally
prints hashes for itself, its native scope wrapper, the complete fixture,
linked archives and generated executable. Its revised SHA-256 is
`3c496f9127f18e1f4ae606da83d4df809fda3d486b52b6eb1519178c6f9fcdc3`.
Use a consistent central archive, without an optional replacement object,
after the next coordinated rebuild; old replacement objects do not match the
current diagnostic layout and must not be reused for new evidence.

### Explicit memory admission while helpers are idle

Independent review identified a real reservation gap despite bounded lane
scratch: worker stacks remain alive while serial payload estimation and
protected feedback execute. A 16-symbol quiet-word bound does not cover the
larger DATA windows, and when sparse payload wins the local-FIR quiet model can
retain that same pool alongside the sparse inverse/refinement state. Operating
headroom alone was not accepted as a proof of their coexistence.

The repair reserves both canonical models' serial work before choosing a lane
count. The local bound includes a 2,048-row/384-source dense half-lattice Basis,
both possible design buffers, full inverse/Gram storage, fit features and
vectors, saved feedback samples and separately owned carried/trial caches.
The sparse bound includes the 3,072-column by at-most-384-wide factor and
selected inverse, six tracker sensitivities, public-window metadata, three
bounded feedback captures, paired old/new rate-fit designs and residuals,
held-out designs, rate derivatives, three simultaneous path-cache banks and
one sequential cache-build workspace. These maxima are conservatively summed,
although not all phases coexist, and are independent of received lengths or
payload values. The receiver subtracts this shared reservation and retained
history before admitting each stack-plus-lane scratch charge. Acquisition
helpers have already been joined before numerical ownership begins. A missing
or insufficient resource budget retains the same serial numerical algorithm;
it does not relax the physical-completion rules. Review and integrated runtime
checks for the repaired source remain separate from the historical timing
above.

## Configured local-FIR completion admission

The selected-local, joint-disabled seed-431 failure led to a bounded admission
restriction rather than a looser absence threshold or an unqualified sparse
companion. The canonical public receiver and declaration validator now share
the local FIR's profile/frontend eligibility predicate. When that model can
be selected, effective declared Doppler width (`doppler_hz * margin`) must be
at most 1 Hz. Its recurring public marker must have cadence one and at least
128 symbols; native observation rows must fit 2,048 centers and source support
must fit 512 symbols at the largest selectable 25-tap bank. The support uses
the actual native pulse and both admitted clock endpoints. A common carrier
offset remains separate from this evolution limit.

This is a qualified complete-path boundary, not a physical impossibility
claim. If even the declaration's minimum compatible support exceeds 25
half-symbol taps (`delay_seconds * baud > 12`), local FIR cannot win and the
existing sparse-only admission rules remain applicable. The Gaussian
compatible-origin support bound remains separate. Dense acoustic arbitration
retains its existing admission. Private numerical components can still probe
unsupported marker geometry without presenting it as a complete public
receiver. Both public callback constructors apply the shared gate, including
callers without an explicit declaration; absent declarations retain their
previous acquisition-search defaults after validation.

The cheap `fast_configuration_contract --admission-only` check passed against
one consistent central archive. It covered manual marker-64 rejection through
the declaration validator, typed receiver and plain interval receiver;
marker-192 clean acceptance and cadence-two rejection; the exact effective
1 Hz boundary and its next representable larger margin; a separately admitted
30 Hz RF offset; dense broad-Doppler admission; and a 13 ms sparse-only delay
declaration versus the 12 ms local-possible boundary at 1,000 baud. All 68 clean
Expected-SNR menu rows were admitted. With actual GUI oscillator and spread
defaults, 59 of 68 rows were admitted; the remaining nine were existing SSB
coherent-receiver exclusions at 6, 3, 0, -3, -6, -10, -13, -16 and -20 dB.
All five channel defaults, including SSB at 20 dB with the FT8 declaration,
remained admitted. No marker/version extension was needed to preserve the
ordinary menu.

The wide-declaration continuation mode now checks this intended early
rejection through both validator and canonical receiver, with zero processed
samples. It passed against the same archive. That is admission evidence,
**not a successful replay of the original waveform**; the concrete liveness
failure above remains preserved. Static admission cannot forecast a later
acquired atom bank's frequency span. At this stage, the distinct runtime
local-winner/unsupported-joint-scorer policy still required a decision; these
checks alone did not close that question or establish general quiet safety.

Provenance: consistent central native archive SHA-256
`9b9ca7f92f6fc3d2f84d9b4329a3a1aefc1b2ebe9981101f2c3b71e8fca1da28`;
configuration source SHA-256
`bc91f46e7395d6d331bc7e51762323298525419fdc07e0de5c5f81da2a84b265`,
configuration executable
`c07ba0343215923d7a68ee075eea2e6da67813d7efd0525656d0a7e6eeabeafa`;
continuation source SHA-256
`5c46df3845c80d53524b6c127ef3544d2a5a25eca299ff6ed1bc86f32c226976`,
continuation executable
`3fe64ba60149aacad775866e7bbf720e930eb83d3dc71d32418bd010dbb1004a`.
These executables linked the central archive directly, without replacement
objects. Commands used GCC Release flags
`-O3 -DNDEBUG -std=c++20 -ffp-contract=off`. The temporary logs
`local-evidence/fast-configuration-admission-only.txt` and
`local-evidence/fast-quiet-wide-admission.txt` support current integrated
validation and can retire after that check is recorded. Runs were functional
admission checks, not CPU capacity measurements.

The admission-only check was then extended with two private static-geometry
controls. Both satisfy local FIR's interval eligibility, while one exceeds
the joint marker's 2,048-center row cap and the other exceeds its 512-source
cap. These custom frontends are component probes, not added public waveform
support. The dense control was strengthened to the fixed 30 Hz / 7 ms spread
with both selective-AM depths 0.65. All assertions and the unchanged 136 menu
rows passed against the same archive. Source review first caught a setup error
in the 18 kbaud private probe: its carrier had remained 1,500 Hz and could not
contain the waveform. No assertions were executed on that invalid setup;
moving its configured carrier to 10,000 Hz repaired the prerequisite before
the run. Final configuration source SHA-256:
`5398853a10a1e3c098c78a79c5d089071923a24a15ca4212e5622ab8dc323974`;
executable SHA-256:
`13bbe0753c070180580cd182ff6a7882143cb4f5aed3be324e4270a81a8d1a75`.

### Exact connected-support QR discriminator

The next implemented optimization finds each input column's **exact** nonzero
row interval and merges overlapping intervals transitively before QR. A column
can fill across its entire connected component during Gram--Schmidt; its
original narrower interval is not used after projection. Dense row storage,
global maximum-norm pivots, accepted basis order, both reorthogonalizations and
the rank threshold remain unchanged. Cross-component inner products are exactly
zero. The same component intervals bound the elimination operator and the
stationary frontend covariance quadratic form. No small coefficient is dropped.
Nonfinite input fails closed instead of being omitted from a support scan.

`fast_quiet_component_qr.cpp` instantiates the canonical helper's dense reference
and optimized form. In Release it passed equality of ordered basis vectors,
ranks and eliminated vectors on the actual 1,408-row/600-column SSB 25-tap
nuisance bank (rank 348) and actual 1,152-row/272-column acoustic 12-tap bank
(rank 217). Full versus cropped covariance energies were exactly equal,
including nonzero residual-carrier covariance phase. Separate controls cover
transitive overlap, tied norms, a 1e-30 exact nonzero bridge, dense support,
literal zero, large finite values, nonfinite input and cancellation; the
four-lane numerical owner is also exercised. This preserves the native QR
algorithm, not equality with an independently thresholded SVD.

The original isolated compile/run command, recorded here with its historical
source path, was:

```
c++ -std=c++20 -O3 -DNDEBUG -ffp-contract=off -fno-fast-math \
  -Wno-subobject-linkage -Iinclude -Isrc \
  _appraisal/algorithms-fastModem/fast_quiet_component_qr.cpp \
  build/dev/libdatapump_fast.a build/dev/libdatapump.a \
  build/dev/libdatapump_fft.a build/dev/libdatapump.a \
  build/dev/third_party/xz/liblzma.a -lcrypto -ldl -pthread \
  -o /tmp/fast-quiet-component-qr
/tmp/fast-quiet-component-qr
```

Appraisal source SHA-256:
`704f44fb9ec2030331f25b4e365924f5ae81b284d4770e4b3876b9043cd64747`;
canonical local-FIR source:
`90d9521e24735096284120a274e15f1f75c86ce1ef566ccdd2beeca1927c6f9e`;
executable:
`2e9bcb3a43231d2fbb2ef35fcca54411382333a519c235e03066cb1a5fbc5712`.
Its included canonical matrix builder is exposed only through the existing
compile-time appraisal hook; the captured matrices are not retained in bulk.

After the resource repair, the same complete seed-424 fixture was measured with
that local-FIR source and the consistent central archive, without a receiver
object replacement:

```
python3 _appraisal/algorithms-matrixModem/fast_receiver_stage_profile.py \
  424 0 1 2 20 1
```

It again verified all 16 public intervals, exact source, zero failed coding
cycles and completion from measured quiet. Startup was 2.97450 wall seconds
(21.8953 process CPU) for 1.87656 input seconds; active continuation was
13.3774 wall (13.3577 CPU) for 16.0133 input seconds. Quiet improved from
10.2269 to **7.59574 wall seconds** (22.5231 CPU) for 6.10508 input seconds,
with maximum push 1.74045 seconds. This is still a **1.244 s/s quiet-service
point failure**. No complete-receiver capacity pass follows from the numerical
parity or the improvement. Joint QR fell from 3.67466 to 1.37197 inclusive
seconds, markers from 4.73332 to 2.14123 and covariance traces from 0.219507 to
0.0714149. Remaining predictive, singleton and inverse work is still charged.

The owner reported W=24, 23 started helpers, no serial fallback, 193,038,912
bytes of live worker storage, 282,700,927 bytes of explicit common reservation
and 2,527,080 bytes of per-lane DSP reservation. Peak reported workspace was
926,108,600 bytes. Timing used the same 5650U/GCC14.2 host with other heavy runs
paused. The fixture SHA-256 was
`9ea3a0c50db80fad263090fa6b236c9b3c4bc04a65ee40f8ad89f6e4335fd28c`;
`libdatapump_fast.a` was
`9b9ca7f92f6fc3d2f84d9b4329a3a1aefc1b2ebe9981101f2c3b71e8fca1da28`;
the generated executable was
`2b83c72d6c9e3bad69269dd5f8158503f3a3d755d1bf1b706a2ebfc1bf6b25c1`.
The short trace `local-evidence/fast-component-span-service.txt` records the
remaining archive and instrument-source hashes; its purpose is the unresolved
capacity comparison, with cleanup after the next consistent integrated
qualification record. Temporary objects/executables can be removed after the
component assertion and final review are recorded.

## Final historical packed-Gram service measurement

The last pre-policy-change seed-424 measurement completed its scoped fixture.
Active input of 16.0133 seconds took 14.2807 wall seconds; 6.10508 seconds of
quiet took 7.40809 seconds, or 1.2134 s/s. The quiet section still failed real
time. Startup took 3.01633 seconds for 1.87656 seconds of input. This is an
old high-rate, 1 Hz / 2 ms fixture and supplies no admission or capacity credit
for the revised diffuse policy. There was no later replay.

The native archive was
`686ba03b98e1c66bcc5383d654c28a5b600fca379ccacd34ca8866fd88ed98c0`;
the measured executable was
`df7faace64d157eca270756ea0d8a211ceb0ceb4895da3b4c532d62bf668d4da`.
The generated instrumented source hash was
`55490866f3bc823d0147b4fbb072e222703a6d7279c4a93421cf7136f0cef2af`;
the source fixture was
`5398853a10a1e3c098c78a79c5d089071923a24a15ca4212e5622ab8dc323974`.
The log `local-evidence/fast-fit-gram-service.txt` records 24 software workers,
23 helpers, 193,038,912 bytes of worker storage, 295,296,151 bytes of shared
reservation, 2,800,872 bytes of per-lane scratch and peak workspace
926,108,624 bytes. It may retire after the current source review; the timing
wrappers and obsolete waveform screen are retired, while this research and
the separate numerical-parity checks remain.

## Rejected fresh-sparse fallback: continuing-signal false completion

One predeclared native discriminator tested whether a fresh, strong first
payload receipt could qualify the existing sparse receiver when an accepted
local model lacked its joint marker scorer. It used the production codec,
transmitter and receiver, the 1,000-baud QPSK/rate-2/3/1,944-bit short profile,
and seed 431. A delayed analytic ray had amplitude 0.3, delay 240 input samples
(5 ms), and an 8 Hz frequency offset relative to the direct ray. The receiver
declaration remained clean: this challenged an acquired-model invalidation,
not a declaration that bypassed the configured-scope gate. The experiment was
conducted before the user's subsequent prohibition on high-rate waveforms
under completely diffuse spread assumptions; it is not an approved test to
rerun under the revised contract.

The 1,024-byte raw source occupied twelve fixed intervals. Nominal reference
SNR, based on transmit amplitude squared over two, was 20 dB for the first two
intervals, -9 dB for the next four (6.912 seconds), then 20 dB for six resumed
intervals and the actual trailing noise. Noise was AR(1), coefficient 0.7.
The normalized joint-marker cutoff remained 0.15, although no joint-marker
decision was used in the selected sparse route.

The intended branch was reached: both local public holdouts reported presence,
the local bank had eleven taps and no supported joint marker, and the fresh
sparse estimate passed its existing presence criterion with coherence
0.989755140316 and amplitude 0.998793893755. Sparse became the sole payload,
tracking and quiet model. That strong receipt **did not protect continuation**.
During the weaker live waveform, the receiver declared physical completion
at input sample 575,586 (11.991375 seconds), with 6.3725 seconds credited as
quiet and fifteen absent units. It had processed only two source intervals;
strong resumption had not been reached. Joint-marker tests, calibrated
low-power units and low-power coherent vetoes were all zero. The assertion
failed with `Canonical receiver completed during continuing transmission`.

This rejects the proposed fallback qualification, independently of its excellent
first-interval fit. The fallback implementation and its diagnostic flags are
retired. The bounded replacement raises an explicit unsupported-observed-channel
error before committing a local winner when its otherwise qualified static
geometry has no runtime joint scorer. It supplies no quiet credit and does not
claim to repair sparse-only absence generally. No old-waveform replay was run
for that replacement. The new completely diffuse admission policy is a separate
revision; existing physical-null theory and literature references in this note
and the [diffuse-channel calculation](../algorithms-matrixModem/fsk-diffuse-cover.md) remain applicable
research, without converting this failed trial into qualification.

Exact failed-candidate provenance: native archive SHA-256
`686ba03b98e1c66bcc5383d654c28a5b600fca379ccacd34ca8866fd88ed98c0`;
executable
`07a1b27b4253dc25ef0901f023d927dd0a4fafad9222f4f5eb14bce116afff1a`;
receiver source
`a1853ffbe1530a26fbf49befb1fa862275ed4c8b6ae40c24abd698c4e06f537f`;
private receiver header
`e02acea0eb9269c8ca07f578c8bb4bb1e6f27b389380485a47b08c026d195100`;
appraisal source
`70af00d0d4c99a673446eecccaebc72488f7ea350adeb24890b9295840d41c98`.
The command was
`build/dev/test_fast_quiet_continuation_contract --modeled-echo-differential-doppler`;
it exited 1. The retained short trace is
`local-evidence/fast-quiet-differential-doppler-control.txt`, SHA-256
`27562ef6945c7cfff201a22730d53f987d1cbed5442e9af633687a11f8ed44fa`.
It supports the current failed-policy review; after that review, the distilled
finding remains here while redundant compiled prototypes and run receipts can
retire. This was functional negative evidence, not a CPU capacity measurement.

## HF Common QPSK with a held multipath marker fit

For uncorrelated diffuse paths with nonnegative power on delay support `[0,D]`,
the frequency covariance normalized by total path power is a characteristic
function. Rotating by the phase of the midpoint delay gives real part at
least `cos(π Δf D)` when `Δf D ≤ 1/2`. Equal power at both endpoints attains
the bound. With `Δf = R(1+0.10)` and `D = 2 ms`, this gives approximately
0.649 at 125 symbols/s, 0.353 at 175, 0.271 at 187.5 and 0.187 at 200.
This is a lower bound on normalized covariance, while a realized fade can
still suppress the signal. Faster symbol rates also shorten the time over
which each fixed pilot interpolation has to follow the channel.

At 175 symbols/s, native seed 821591 had a received timing score of 0.881
against the 0.65 threshold. A scalar gain fit passed only three of the
twelve held marker pieces. Several rejected pieces had substantial gain.
The revised verifier models matched-filter samples with the marker's
preceding, current and following symbols. A fractional delay in a causal
channel can affect neighboring samples after pulse shaping and matched
filtering. Two symbol positions on each edge of a piece are excluded.
The fit uses six even and then six odd observations, predicting the full
opposite half each time. The fit consumes neither model path delays nor
DATA symbols. Both halves must contribute to the held residual.

Let `G_E` and `G_O` be the two design Gram matrices. Exact calculation over
the 24 parity designs gives trace 18 and determinants from 72 to 192.
The two largest eigenvalues have product at most 81, so every smallest
eigenvalue is at least 8/9. Leading-principal-minor checks give
`(35/4)G_E − G_O ≻ 0` and `(35/4)G_O − G_E ≻ 0` for all twelve pairs.
Each held prediction map has operator norm below `sqrt(35/4) ≈ 2.958`.
Orthogonality of each training residual to its own design gives combined
held residual energy at least as large as the joint rank-three fit's
residual energy. In particular, the held penalty on the difference of the
two response estimates is `G_E + G_O`. The corresponding joint-fit weight
is the parallel sum `(G_E⁻¹ + G_O⁻¹)⁻¹`, which is bounded above by
`(G_E + G_O)/4`.

With circular independent white complex noise in twelve receiver
coordinates, the joint normalized projection energy has the `Beta(3,9)`
distribution. Its probability above 0.55 is 0.014802565. Requiring six
positives among twelve independent pieces has an upper bound of
`9.0042e−9` for that fixed timing hypothesis under this noise idealization.
The probability calculation applies to independent white coordinates and
fixed timing. Colored matched-filter noise and searched timing require
their own accounting. The native forged-marker controls retain all four
timing pieces and use other legal symbols in the twelve verifiers. Both
direct and diffuse controls failed verification, while the former missed
marker authenticated at its first public ordinal. The later multi-minute
cohort is recorded in [current SSB validation](../../docs/validation.md#faster-common-qpsk-at-20-db).

## Narrow OFDM pilot spacing and fixed filter conditioning

If `σ` is the RMS Doppler and `Δf` the carrier spacing, the mean
rectangular-window leakage is bounded by `e = (π σ/Δf)²/3`. For a
single offset, `sinc²(u)` equals `E[cos(2πu(X−Y))]` for independent
uniform `X,Y` on `[0,1]`. Applying `1−cos(x) ≤ x²/2` and then averaging
over the Doppler distribution gives the bound. The input mean symbol
SNR `g` yields the screening ratio `(1−e)/(1/g+e)`. This ratio uses an
additive interference model. Fixed filter truncation and imperfect
pilot estimates require separate qualification. [Li and Cimini](https://doi.org/10.1109/26.911445) ·
[Doubly selective QAM OFDM analysis](https://arxiv.org/abs/2401.15376).

Four-bin pilot spacing leaves an unaliased response of ±1,024 samples
in the 8,192-sample transform. In the modeled 21-carrier causal notch
at a `0.65` relative band position, the omitted filter tail after that
aperture has in-band aggregate power 33.37 dB below the full response.
The worst retained tone with `|H| > 0.1` can have a tail-to-response power
ratio as high as −9.10 dB. A two-bin pilot comb extends the aperture
to ±2,048 samples, giving −47.08 dB aggregate and −21.64 dB worst tone
for the same ideal filter. The narrowband sum uses bins 52–460 at 48 kHz.
These figures isolate a fixed Blackman-windowed test notch and omit
random path motion and noise. They show why a mean SNR alone can hide
errors at the shoulders of a narrow null. The calculation is reproducible
with a C++20 compiler. [Notch tail calculation](../../_appraisal/algorithms-fastModem/fast_ssb_ofdm_notch_tail.cpp).

For addressed variable-amplitude pilots, a division by a unit-energy
symbol `s` multiplies noise variance by `1/|s|²`. Uniform square 4-, 16-,
64- and 256-QAM have mean reciprocal powers approximately 1.00, 1.89,
2.69 and 3.44. The admission calculation for higher orders budgets this
pilot noise alongside the DATA observation. The native decoder also needs
an empirical code-rate limit. The long 64-QAM tests at rates 2/3 and 3/4
failed despite the optimistic averaged information budget. The waveform
and finite code must tolerate the distribution of errors over individual
rows and fades. [Updated validation](../../docs/validation.md#fast-ssb-higher-throughput-under-spread).

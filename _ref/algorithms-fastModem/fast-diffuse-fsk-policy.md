# Fast diffuse-channel admission and FSK revision

## Governing request and status

On 29 November 2026 the user required every configured Fast Doppler/delay
spread and selective-fading expectation to be treated as diffuse for
configuration purposes. Modulation and symbol rate must be compatible before
waveform generation or a channel trial. Success against a convenient sparse or
two-path simulator cannot override that requirement. The rule applies to Auto,
manual settings, saved drafts, native callers, and actual injected test effects;
omitting a receiver declaration is not an exception.

The earlier high-rate spread investigations are stopped. Their findings remain
research, with their original applicability limits. In particular, the
[Gaussian observability record](fast-ssb-gaussian-observability.md) preserves a
later failed experiment: accepting a fresh sparse receiver from one strong
interval did not prevent premature completion during weak continuing traffic.
The failed fallback implementation has been removed. Neither its first-interval
success nor the earlier local-FIR improvements qualify this revised policy.

At the initial checkpoint, admission mathematics and the native FSK detector
were being designed together; the dated implementation corrections below
record subsequent results and remaining qualification.
The catalog below is an implementation requirement, **not a completed reception
qualification**. No new diffuse-channel waveform trial is authorized until its
configuration passes the revised shared compatibility calculation.

## Confirmed waveform catalog

The user subsequently changed the rate and close spacing to 6.25, and explicitly
confirmed 62.5 Hz for the wider choices. Every mode has a 160 ms symbol period.
The spans below cover tone centers only; filtering, modulation transitions,
spread, oscillator uncertainty and band-edge guards require separate treatment.

| Choice | Tones | Spacing, Hz | Rate, baud | Tone-center span, Hz | Uncoded bit rate, bit/s |
|---|---:|---:|---:|---:|---:|
| 256-6.25spacing_6.25rate-FSK | 256 | 6.25 | 6.25 | 1593.75 | 50 |
| 64-6.25spacing_6.25rate-FSK | 64 | 6.25 | 6.25 | 393.75 | 37.5 |
| 16-6.25spacing_6.25rate-FSK | 16 | 6.25 | 6.25 | 93.75 | 25 |
| 4-6.25spacing_6.25rate-FSK | 4 | 6.25 | 6.25 | 18.75 | 12.5 |
| 64-62.5spacing_6.25rate-FSK | 64 | 62.5 | 6.25 | 3937.5 | 37.5 |
| 16-62.5spacing_6.25rate-FSK | 16 | 62.5 | 6.25 | 937.5 | 25 |
| 4-62.5spacing_6.25rate-FSK | 4 | 62.5 | 6.25 | 187.5 | 12.5 |

These elementary values use `(M−1) × spacing` and `rate × log2(M)`.
The 64-tone wider choice cannot fit a 2.4 kHz SSB channel even before guards.
It must remain a complete tone bank on channels that can accommodate it.

The native codec currently exchanges fixed 2048-bit intervals. At the requested
rate, their padded data-symbol sequences occupy 40.96, 54.72, 81.92 or 163.84
seconds for 256, 64, 16 or 4 tones respectively. The 64-tone case includes four
fixed padding bits in its final six-bit symbol. Reusing the existing 2048-symbol QAM
preamble would add 327.68 seconds, so FSK needs an explicit public schedule.
No received length may choose that schedule or establish completion.

## Channel definitions and limits of the evidence

[ITU-R F.1487](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf)
describes Gaussian scatter on delayed paths, including two magneto-ionic
components where appropriate. Its Gaussian frequency-spread parameter is a
full `2σ` width, not bounded spectral support. The simplified two-equal-path
model is a reproducible comparison convention, not a universal power-delay
profile. Representative midlatitude points are 0.1 Hz/0.5 ms, 0.5 Hz/1 ms and
1 Hz/2 ms; high-latitude moderate and disturbed points are 10 Hz/3 ms and
30 Hz/7 ms. These regional examples do not describe every HF path.

For the revised policy, distributed unknown multipath must not acquire an
implicit deterministic or specular reference. A finite simulator discretization
must state its delay support, path powers, temporal spectrum and approximation
limits. Multiple diffuse power-delay profiles are necessary when investigating
robustness beyond a standard comparison row. A Gaussian law's unbounded tails
must remain distinct from any finite engineering allowance.

The [FT4/FT8 protocol paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf),
Tables 4–6 and Figure 7, gives FT8 a 160 ms symbol, modulation index one and
Gaussian-smoothed continuous-phase FSK. Its adjacent tone spacing is 6.25 Hz.
Its channel study includes both 1 Hz/2 ms and 10 Hz/3 ms. At the latter point,
spread exceeds tone spacing and the no-prior-information decoding curve
plateaus below complete success; decoder and prior-information choices materially
affect the results. The authors identify spread relative to tone spacing as
particularly consequential because their tested delays are short relative to
the symbols. This does not qualify a different Fast tone detector or framing.
The [official WSJT-X guide](https://wsjt.sourceforge.io/wsjtx-main_en.html#_ft8)
also specifies 6.25 baud and describes wider-spaced JT4, JT9 and JT65 submodes.

For a single Gaussian tap with `B = 2σ`, the existing
[diffuse-cover analysis](../algorithms-matrixModem/fsk-diffuse-cover.md) gives complex correlation
`rho(t) = exp(−π² B² t² / 2)`. This concerns complex gain, not an error rate.
Noncoherent FSK avoids dependence on cross-symbol phase, but still encounters
within-symbol spectral spreading, frequency-selective fades and uncertain
amplitudes. Increasing the alphabet or spacing does not itself eliminate
outages. Existing [design](../algorithms-matrixModem/fsk-design-study.md),
[fading-limit](../algorithms-matrixModem/Sol-6.2/fading-limit-and-mfsk-alternatives.md),
[practical alternatives](../algorithms-matrixModem/Sol-6.2/mfsk-alternatives-practice-and-computation.md)
and [rate/spacing](../algorithms-matrixModem/Fable-5.2/sub9khz-fsk-rate-and-spacing.md) findings remain
conditional on their stated PSD, power, detector and timing assumptions.

## Recent qualifications and contrary evidence

Xia's 2025 [delay–Doppler review](https://www.eecis.udel.edu/~xxia/JII_Published.pdf)
([DOI](https://doi.org/10.1016/j.jiixd.2025.02.002)) cautions against attributing
Doppler compensation to modulation alone. Its deterministic path-dependent
Doppler model is not a theorem about all stochastic diffuse channels; it also
allows demodulation and coding gains at computational cost.

The 2026 [HELIOS study](https://doi.org/10.1029/2025RS008358) examines
noncoherent FSK under solar-conjunction scintillation. Its nonergodic outage and
diversity considerations caution against assuming larger alphabets solve fading;
its channel parameters are not HF qualification. The 2026
[HF multipath timing study](https://pmc.ncbi.nlm.nih.gov/articles/PMC12986613/)
addresses data-aided timing and path separation. It is not a Fast decoding result
and cannot supply sparse-path admission credit under the new rule.

## Required admission and receiver contract

The forthcoming contract must explicitly connect actual detector windows and
bandwidth to diffuse delay, Doppler and selective-fading expectations. It must
separate an engineering qualification boundary from a fundamental capacity
claim: two spread scalars do not determine a universal maximum symbol rate.
The existing phase/amplitude receivers receive no credit merely because an
equalizer or a particular simulation succeeds.

Fixed public OFF intervals are a candidate for independent noise observations,
provided their cores exclude transmitter/receiver filter support, delay tails
and bounded timing uncertainty. They cannot by themselves prove that intervening
ON or payload intervals are absent. Failed FEC, missing input and EOF cannot
authorize completion. Sustained weak traffic followed by resumption remains a
required discriminator after compatibility is established. Arbitrary signal
outages and arbitrary noise changes cannot be distinguished universally from
physical silence; applicability and measured false-completion limits must remain
explicit rather than hidden in a simulator-specific threshold.

The ordinary short-acoustic default with None declarations keeps its existing
approximately ten-second objective. Slow FSK framing, supported profile bands,
bounded live-test durations, source integrity and profile identities require
their own explicit integration and checks.

## Implementation and evidence update — 29 November 2026

The initial shared finite-window compatibility calculation and native FSK
detector are now implemented. The full derivation, finite real-projector
calculation, input-conversion allowances, and calculation provenance are
preserved in the [native FSK compatibility record](fast-fsk-compatibility.md).
That record extends the earlier mathematical discussion here; it does not
replace or erase the earlier assumptions, citations, or conclusions.

The preflight now binds actual receiver projectors, two-sided delay/timing
guards, oscillator search, clock/phase bounds and native filter response to an
expected-energy certificate. Admission requires the lower correct-bucket
bound to reach 0.75 and at least a 3:1 ratio over the upper sum for competing
buckets. This is a conservative engineering configuration rule under its
stated diffuse-envelope model. It is not a BER or outage guarantee and does not
make the configured spread scalars a complete model of real propagation.

All seven catalog choices have passed clean native fixed-interval TX/RX
roundtrips through both the plain and validated receiver APIs. The tests check
the 2048-bit interval, identical API results, an acquired prefix left incomplete
at transport EOF, and completion only after more than six seconds of observed
zero input (about eight seconds for the listed 48 kHz schedules). They are
clean controls: no diffuse propagation, nonzero clock or phase error, channel
noise, encoded source/codec integrity, physical audio, or full-receiver
capacity was exercised.

The first measured public-boundary timing oracle exposed a separate failure.
Observed timing errors were 33, 76 and 61 ticks against a 31-tick timing
component. The previous total guard improperly counted the 96-tick transmit
ramp exclusion as allowance for estimator error. Source inspection found that
the initial timing projector omitted the public sync symbol's 2 ms amplitude
ramp. A ramp-aware correction is underway; independent review and matched
oracle reruns remain pending. The clean bit/EOF/zero-quiet roundtrips remain
valid within their narrower scope and do not prove timing accuracy.

The IC-7100 SSB 20 dB default at 1 Hz/2 ms, 100 ppm, 0.5 degree phase and zero
RF shift currently selects 16-62.5spacing_6.25rate-FSK. Its 16 kHz minimum
hardware-rate hint is a local Auto-selection constraint and is excluded from
the transmitted profile identity. The Expected-SNR Auto check applies a
conservative noise-bucket sufficiency screen. That screen is not a fundamental
validity threshold, a low-SNR reception guarantee, or a substitute for measured
channel/noise trials; low-SNR behavior remains an explicit unresolved question.

The GUI loopback path now preflights the exact compressed source asynchronously
and cancellably before opening audio. FSK uses a 1200-second cap and an actual
source-duration estimate; current non-FSK formats retain the 75-second audio
and 110-second elapsed-time caps. Pure duration-budget checks passed, while
GUI runtime verification remains pending.

## Weak-SNR strategy research and staged trial proposal — 29 November 2026

This update adds a decoder-focused research question. It does not change the
finite-window compatibility certificate or turn its expected-energy margin
into an end-to-end reliability claim. The per-symbol (p^2)-based Auto screen
is a conservative sufficient screen for its stated projector/noise model. It
does not establish public synchronization, FEC convergence, successful source
recovery, or a finite-message failure probability.

The current detector has two candidate weak-signal bottlenecks worth measuring
separately. Coarse acquisition requires at least 12 of 16 public preamble
symbols to exceed a per-symbol spectrum threshold, as well as an accumulated
spectrum score. Fine acquisition requires wanted energy to exceed three times
the OFF background and a wanted/winner ratio above 0.65. These fixed thresholds
may reject weak but decodable traffic; this is a risk to test, not an observed
failure yet. DATA currently forms per-tone normalized energy metrics,
max-log-combines them into bit values and clips them at ±12. Those values are
an energy heuristic, not calibrated channel log-likelihood ratios. A code can
help only if the metrics preserve useful reliability ordering at the decoder's
operating SNR.

### Literature and applicability

Guillén i Fàbregas and Grant, “Capacity Approaching Codes for Non-Coherent
Orthogonal Modulation,” *IEEE Transactions on Wireless Communications* 7(10),
2008, develop decoder metrics without channel-state/SNR knowledge and design
iteratively decoded coded noncoherent FSK. Their model uses orthogonal
per-symbol observations with AWGN or independent flat Rayleigh fading. It
supports testing coded soft noncoherent FSK; it does not validate the trimmed,
correlated real-PCM projectors or diffuse finite-window channel here.
[Paper](https://www.upf.edu/documents/221459052/223130115/ncfsk_twc.pdf/9d46ef1e-23ee-852a-3ff5-5f4a70914030)

The 2026 HELIOS study by Zeqaj et al., *Radio Science* 61(8),
10.1029/2025RS008358, considers coded and noncoherent links under solar
conjunction scintillation. Its system-level treatment and outage/diversity
limits caution that adding LDPC cannot remove deep correlated fades. Plasma
scintillation parameters and deep-space link design do not transfer to HF.
[DLR publication record](https://elib.dlr.de/226825/)

Cheng, Valenti and Torrieri, “Robust Iterative Noncoherent Reception of Coded
FSK over Block Fading Channels,” *IEEE Transactions on Wireless
Communications* 6(9), 2007, jointly estimate per-block signal amplitude and
noise density with iterative soft demapping and decoding. Their method assumes
perfect symbol synchronization and frequency-nonselective block fading: one
amplitude persists for a block while noise is stationary within that block.
It is a useful estimator alternative, not a model of within-symbol diffuse
frequency spreading or this receiver's timing problem.
[Paper](https://community.wvu.edu/~mcvalenti/documents/J13ChengValentiTorrieriTWireless2006.pdf)

Sethuraman and Hajek, “Capacity Per Unit Energy of Fading Channels With a Peak
Constraint,” *IEEE Transactions on Information Theory* 51(9), 2005, analyze
stationary temporally correlated Gaussian flat Rayleigh fading without channel
state information. The stationarity and channel-family assumptions matter;
the result does not supply a reliability probability for an arbitrary finite
message in an unspecified diffuse channel.
[Paper](https://hajek.ece.illinois.edu/Papers/SethuramanHajek05.pdf)

Together these works support investigating coded noncoherent metrics and
channel/noise estimation while also marking the assumptions that must not be
silently imported. D and B alone do not specify the full PDP, Doppler spectrum,
noise process, coding block process or outage law. They cannot determine a
universal finite-message success probability. Any result must bind its claim
to the exact preflighted envelope, realization model, noise, timing,
synchronization and code.

### Proposed bounded native coded trial

The proposed initial matrix is four-tone wide and 16-tone wide FSK at −10 dB
and −20 dB Expected-SNR reference settings, with two independent seeds per
cell (at most eight trials). The intended radio reference is the current
IC-7100 SSB default (1 Hz Doppler width, 2 ms maximum differential delay,
100 ppm, 0.5 degree phase uncertainty and zero RF shift); record the actual
effective bounds and margins and require the shared preflight to admit every
cell before generation. Freeze the source, code/profile, reference noise,
seed list, decode and physical-completion assertions before starting. This is
a bounded smoke screen, not a reliability estimate.

Use the canonical native transmitter, production FSK detector, existing FEC,
source integrity and physical-quiet completion path. Apply a strict stop rule:
the first unexpected synchronization, decoded-source, integrity, or quiet
failure halts the staged campaign for diagnosis; do not add seeds to average
away a failure or advance to a weaker cell. If a case fails, replay the exact
same PCM only through a private known-timing diagnostic to distinguish timing
error from weak detection/decoding. That oracle is diagnostic and must not
feed timing or channel truth into the operating receiver.

A source-codec FSK fixture has been added but is **not yet executed**. The
seven successful clean 2048-bit interval roundtrips exercise native waveform
and physical quiet behavior only; they are not source-codec or integrity
evidence. The coded matrix above is a proposal and has not run. A matched
private timing diagnostic is also conditional on a future failed trial and
has not run. Current profile/screen selection and the disclosed clean timing
oracle failure remain the evidence already recorded above and in the
[native compatibility record](fast-fsk-compatibility.md).

### Status correction to the pre-input checkpoint

The earlier checkpoint's sentence that native FSK reception and quiet
completion were still pending predates the seven clean native roundtrips
recorded above. Those narrow controls now pass with actual observed zero
quiet. Broader noisy/diffuse completion, timing-accuracy and coded-source
qualification remain open; this correction does not broaden the clean result.

## Finite real-input detector and conservative Auto noise screen

The selected native detector works directly on real PCM. Each tight candidate
uses a cosine/sine projector; each wide candidate uses the full real projector
for nine frequency bins spaced at 6.25 Hz. Its complete Gram matrix accounts
for trimming and real-input negative-frequency images. Independent orthogonal
FFT-bin likelihoods cannot be assumed after trimming. The compatibility
calculation must bound correct-bucket energy and the sum of competing bucket
energies for arbitrary normalized Doppler spectra with the declared second
moment, including residual carrier uncertainty and independent phase diffusion.
The engineering requirements are at least 0.75 retained expected energy and a
3:1 expected-energy margin over the sum of competitors. They do not establish
an error probability or physical absence.

The initial Auto SNR screen is deliberately separate. For white Gaussian input
noise, an exact real projector of rank `d` has normalized noise energy
distributed as chi-square with `d` degrees of freedom. Here `d=2` for a tight
bucket and `d=18` for a wide bucket. Laurent and Massart's
[original paper](https://doi.org/10.1214/aos/1015957395), equation (4.3), gives
the upper threshold `u=d+2 sqrt(d x)+2x` with tail at most `exp(-x)`.
The [author-uploaded full text](https://www.researchgate.net/publication/38348362_Adaptive_estimation_of_a_quadratic_functional_by_model_selection)
was cross-checked because the publisher view did not expose the equation.
Setting `x=log(M/alpha)` and `alpha=0.001` permits a union bound across all
`M` tone buckets without assuming independence between them. Colored or
non-Gaussian noise requires separate treatment.

The following lower-tail calculation is a local derivation, not a result
claimed by that paper. For nonnegative `X=sum(lambda_i Z_i^2)` with independent
standard normal `Z_i`, mean `mu=sum(lambda_i)>0`, the Laplace transform and
`product(1+2s lambda_i)>=1+2s mu` give
`P(X<=t)<=exp(s t)/sqrt(1+2s mu)<=sqrt(e t/mu)` at `s=1/(2t)`.
This applies to a Gaussian channel signal with arbitrary covariance.

An independent Wiener phase process generally makes the signal an
unconditional Gaussian mixture. Substituting its mean energy into the preceding
Gaussian tail formula would be unjustified. Instead let `R0` be the certified
correct-energy fraction before that phase perturbation and let `epsilon`
bound perturbation energy relative to total incident core energy `E`.
Use `p=0.1` and `c=R0 p^2/(4e)`. The base signal has projected energy at least
`4cE` except with probability at most `p`; Markov bounds perturbation energy
exceeding `cE` by `epsilon/c`. The triangle inequality then gives final projected
energy at least `cE` outside these two events. Auto requires
`epsilon/c<=0.025` and `cE/noise_variance>=u`.

With core length `L`, symbol period `T=0.16 s`, reference bandwidth `W`, and
reference linear SNR `gamma`, `E/noise_variance=2L W gamma` for the real sampled
white-noise convention. Thus the initial screen requires
`gamma>=u/(2c L W)`. These probability allocations are explicit engineering
choices. The separate signal and noise statements do not bound cancellation
in their sum, competing signal energy, acquisition failure, correlated outages,
LDPC decoding or complete-message failure. The screen is sufficient for its
stated reference tests, not a necessary information-theoretic SNR limit;
rejection means Auto lacks coverage under this screen. No QAM decoder threshold
or FT8 sensitivity measurement is transferred to FSK.

Initial deterministic profile/codec and negative-admission tests passed on the
native Release build in 0.23 seconds. They generated no waveform. Actual native
FSK reception and quiet-completion qualification remain pending.

## Weak-SNR strategy literature and current qualification boundary — 2026-11-29

The per-symbol Auto screen above is not an acquisition or coded-message
reliability proof. It allocates a bound for projected signal energy and a
white-noise bucket threshold under its stated model; it does not bound the
joint probability that the receiver acquires timing, passes every symbol's
threshold, decodes the finite message, verifies source integrity, or observes
physical quiet. In particular, a per-symbol probability allocation cannot be
promoted to a complete-message probability without the dependence structure,
acquisition process, decoder, message length and channel realization model.
The current coarse detector requires at least 12 of 16 public preamble symbols
to exceed its per-symbol spectral threshold, plus an accumulated score. Fine
acquisition requires wanted energy above three times OFF background and a
wanted/winner ratio above 0.65. These fixed gates could reject a weak but
decodable waveform; this is a concrete risk to measure, not a failure observed
in the current clean tests. DATA currently forms normalized energy metrics,
max-log combines them into bit values and clips them at ±12. They are heuristic
soft values, not calibrated channel log-likelihood ratios.

The literature supports coding and soft information as useful strategies, but
does not directly qualify this receiver or remove the need for a matched
experiment. Guillén i Fàbregas and Grant's [capacity-approaching codes for
non-coherent orthogonal modulation](https://www.upf.edu/documents/221459052/223130115/ncfsk_twc.pdf/9d46ef1e-23ee-852a-3ff5-5f4a70914030)
derive soft metrics and iterative coded schemes without channel-state
information, for their orthogonal-symbol AWGN and i.i.d. flat-Rayleigh models.
Those results motivate measuring decoder-facing reliability metrics; their
channel and synchronization assumptions are not the finite-window,
frequency-selective diffuse channel implemented here. The 2026
[HELIOS study](https://elib.dlr.de/226825/) reports LDPC benefits in its solar
conjunction scintillation study while also finding fade-diversity limits. It
adds a useful caution that coding does not erase correlated fades, but solar
conjunction conditions are not HF qualification. Cheng, Valenti and Torrieri's
[EM-assisted BICM-ID study](https://community.wvu.edu/~mcvalenti/documents/J13ChengValentiTorrieriTWireless2006.pdf)
estimates block amplitudes and noise iteratively; its model assumes amplitude
coherence within a block and perfect symbol synchronization. It therefore
does not establish performance when diffuse delay/Doppler alters within-symbol
observations or acquisition is uncertain. Sethuraman and Hajek's
[capacity-per-unit-energy result](https://hajek.ece.illinois.edu/Papers/SethuramanHajek05.pdf)
is for stationary, temporally correlated flat Rayleigh fading under its stated
peak constraint and channel-information assumptions. Such asymptotic capacity
results require a specified stationary channel family; they do not yield a
universal finite-message success probability from maximum differential delay
`D` and RMS Doppler `B` alone. A finite-message claim also needs a complete
channel law or bounded realization set, noise, waveform, synchronization,
code, decoder and failure definition.

The proposed bounded native coded trial remains a proposal, not a run: four-tone
wide and 16-tone wide FSK at −10 dB and −20 dB Expected-SNR reference settings,
two independent seeds per cell (eight cases maximum), after shared diffuse
preflight. Freeze the exact source, code/profile, reference noise, seeds and
completion assertions first. Stop at the first unexpected synchronization,
decoded-source, integrity or physical-quiet failure; retain it for diagnosis
instead of adding seeds to average it away or proceeding to a weaker cell. If a
case fails, a private known-timing replay of the exact same PCM is proposed as
one diagnostic discriminator only; it is not production receiver evidence and
must not supply timing or channel truth to production. The source-codec FSK
fixture has been added but is still unexecuted. Production acceptance remains
the canonical native transmit, detector, FEC, source-integrity and physical
quiet path.

### Updated bounded evidence

The earlier statement that all native FSK reception and quiet-completion
qualification was pending is superseded narrowly by the seven clean
2048-bit roundtrips recorded in the [compatibility record](fast-fsk-compatibility.md).
They pass the clean fixed-interval waveform/receiver/physical-quiet checks, but
do not cover noisy or diffuse conditions, coded source transfer, low-SNR
reliability, hardware, or field conditions. A later strict three-case
ramp-aware timing screen reports errors of 0, 17 and 1 ticks, each below the
31-tick component bound. This is a scoped timing result; mathematical
multi-bin timing coverage remains pending, and the prior timing-oracle failure
and its original measurements remain part of the history in the compatibility
record. No weak-SNR coded trials described above have run.

### Clean dense-marker fixture diagnosis and probe retirement

A separate clean dense-marker reentry failure was a missing observation in the
fixture, not a simulated-channel mismatch. The temporary paired probe compared
direct native PCM against the Off simulation of the same analytic transmitter:
all 611,281 source samples were bitwise equal, with zero maximum difference and
energy `4806.24852076876` in both streams. Both receivers verified the same marker
timing but had no interval receipt. The required final observation was 611,761
samples: 480 samples, or 10 ms at 48 kHz, beyond the supplied source.

The existing regression now supplies 576 samples (12 ms) of actual zero PCM
lookahead. It passed with 2,048 known bits and zero errors in 1.62 seconds,
without claiming physical completion; six-second quiet remains a separate
requirement. The probe source SHA-256 was
`93544cf5b8566e97956fab5f90207737828e0f02767b6dc980a82c7f4a636e3f`
and its executed binary was
`c073012195f39392902dc7f2fe0ebbe0b24370ea2c3500154dcb3a2ce360f36d`.
With the causal finding retained and the maintained regression repaired, that
paired waveform probe and its temporary build target are retired. This result
provides no high-rate diffuse-channel qualification.

## Four-OFF calendar revision and evidence carry-forward — 2026-11-29

The native operating calendar is being revised to four OFF symbols, eight sync
symbols and up to sixteen DATA symbols per group. Keep the 6.25-baud rate and
the catalog's 6.25/62.5-Hz spacings unchanged. Expected canonical fixed-interval
counts are 448, 606, 896 and 1792 symbols; verify each against the canonical
sender before treating the count as a wire-format fact. Nominal throughput is
25/28 of the one-OFF schedule, a roughly 10.7% reduction. The reason is a true
EOF-noise transition: under the old four-second cadence, the receiver could
not rebuild K=8 references before the 32-second synchronization anchor expired.
The revised sequence quarantines one group, collects two reference groups, then
requires two quiet groups. This totals 22.4 seconds; the following anchor at
24.96 seconds leaves 7.04 seconds before the unchanged 32-second physical
guard. The proposed new reference-change alarm uses N=3220 for normal modes
and N=5004 for M=64. These are design/implementation values pending integrated
review; no four-OFF waveform trial has run. Normal acoustic OFDM and the
acoustic-short clean QAM ten-second behavior are outside this FSK change.

All one-OFF waveform, source-codec, timing and noise observations remain
historical evidence tied to their recorded source/executable identities in the
[native compatibility record](fast-fsk-compatibility.md). They cannot be
relabelled as four-OFF wire qualification. This includes the seven clean
catalog roundtrips, the strict timing result 0/17/1 ticks, clean source-codec
controls, the stationary and interior white/colored noise observations
(including seed 461), and the weak observations with 9/19 bit errors. The
weak-error observations are evidence against claiming clean bit correctness
under those weak conditions; they are not coded-message qualification or a
reliability estimate. In particular, the per-symbol Auto screen still does
not bound acquisition, FEC, source integrity or physical completion as a
whole. Preserve prior failures and matched controls with the exact provenance
in the compatibility record.

The unexecuted four-OFF acceptance work must first confirm the canonical symbol
counts and cadence, rebuild/test the 4-OFF reference alarm at N=3220/N=5004,
then rerun representative clean, stationary-noise, true noise-change and
weak-continuation source cases with complete source integrity and physical
quiet assertions. Keep coded weak-SNR tests separate from pre-FEC symbol-error
observations. No revised-waveform result is inferred from the old calendar's
passes.

## Subsequent component and GUI status — 2026-11-29

The source-reviewed adjacent-knot correction passes its isolated component
check (337 assertions). It does not by itself resolve the earlier generic
integration failure at a nonrepresentable interior on the 25 boundary; canonical
receiver integration remains pending. The scalar matched-quiet and actual-CFO
sweeps now pass 21,834 and 21,836 checks on the canonical curve. They establish
only the bounded pure mathematical/component checks described in the validation
record, not continuous-clock, native floating-point, diffuse PCM, coded-message
or complete-service qualification. The new bounded-rotation `FskTimingProjector`
recipe has partial pure checks that exit successfully (source/header prefixes
`4313…` / `d10…`; receipt
`local-evidence/fast-fsk-bounded-rotation-projector.txt`). RX commonword
integration is pending and deliberately unqualified; no diffuse FSK PCM trial
has passed or been established.

The current `test_gui_fast_live --loopback` pass covers application
Signals/Files, monitor, tab and cancellation behavior. It is not the original
`continuous_console` live scenario. The actual default `continuous_console`
run on the current canonical-curve build failed after acquiring 1.80632 seconds
of the 9.1-second relisten interval; capture overran at 7.09573 seconds. All
439,289 expected samples were delivered, but no completed text resulted. Its
log is `local-evidence/fast-gui-live-continuous-canonical-curve.txt`, with
source/binary hashes in `local-evidence/fast-adjacent-knot-hf-default-hashes.txt`.
The earlier 29.5-second old-implementation overrun is a distinct failure, not a
matched capacity comparison because runtime context was not controlled. The
original seven-second failure remains prioritized by receiver design. The
latest `xvfb-run -a build/dev/test_gui_fast` unit passes with fresh 10 Hz / 3 ms
SSB default and saved 1 Hz / 2 ms draft restoration; this does not change the
live failure. Its log and binary/source identity are in
`local-evidence/fast-gui-hf-high-default-check.txt` and
`local-evidence/fast-adjacent-knot-hf-default-hashes.txt`. A current
source/documentation scan found all public catalog
labels at 6.25 baud, with 6.25-Hz tight spacing and 62.5-Hz wide spacing. Older
6.5-Hz rate/spacing calculations and literature discussion remain preserved as
historical research, but are superseded as the selected Fast waveform values by
the user's later 6.25-Hz instruction. This does not revise the physical channel
literature or transfer FT8 sensitivity to Fast.

### Later full GUI run and added admission cases — 2026-11-29

A later full default `test_gui_fast_live` invocation passes (exit 0) on the V1
bounded-terminal-retain family, bundle `a7d7…`. Its scope includes the original
`continuous_console` completing text, completion between polls, incomplete
history, wire, acoustic and acoustic-short live cases. The receipt and exact
binary/archive identity are in
`local-evidence/fast-gui-live-small-ambiguity.txt` and
`local-evidence/fast-gui-live-small-ambiguity-hashes.txt`. Keep the earlier
7.09573-second capture overrun on the canonical-curve build and the old
29.5-second overrun as distinct failures: builds/runtime contexts differ, so
the later pass is not a matched capacity comparison. The narrower application
`--loopback` pass remains a separate check. The GUI isolation unit also passes
with fresh 10 Hz / 3 ms SSB defaults and restoration of the saved 1 Hz / 2 ms
draft (`fast-gui-hf-high-default-check.txt`).

Matched pure plateau work on identical input fell from 65,536 evaluations /
0.93175 CPU seconds to 7 / 0.001448 seconds, retaining the same `[0,7]` hull.
The strong-fringe case fell from 15 to 5 evaluations but produced a wider,
unscored hull; strong-fringe classification equivalence is therefore not
established. The adjacent-knot contract passes 337 assertions. Prospective FSK
10 ms and 20 ms physical geometries passed admission at 0 and 30 MHz RF shifts
(`local-evidence/fast-fsk-timing-base-overrides.txt`); these remain admission
checks, not received waveform trials. The OFF-helper mathematical contract
passes 162 assertions. None of these results fills the diffuse FSK PCM,
commonword receiver, weak maintenance/near-plateau or long-continuing-traffic
gaps. No diffuse FSK communication qualification is established.
## Narrow coherent SSB reception

For effective differential-delay support `D` and Gaussian width `B = 2σ`,
the Fast geometry requires `5B ≤ R ≤ 1/(2D)`, which is feasible only when
`10BD ≤ 1`. An HF Common declaration therefore permits at most 250 symbols/s
before receiver-specific margins. The 2,181.8-symbol/s radio waveform remains
outside that envelope. This rate check cannot establish that a channel estimate
stays valid between pilots or that a carrier null is observable.

The narrow implementation reuses the fixed single-carrier calendar and
adds local pilot tracking to SSB QPSK. It interpolates received complex gain
between adjacent public words and uses their residual to weight the soft bits.
At a deep null this projection reduces confidence without dividing the
decision metric by the vanishing gain. The fit uses a scalar channel because
the occupied band is narrow relative to the declared delay. Residual ISI or
rapid within-group gain evolution can violate that approximation. The fixed
short windows and separate marker verification address the observed failure
of fitting longer blocks in a changing channel. The prior broad-channel
failures remain documented in the [Gaussian observability record](fast-ssb-gaussian-observability.md).

For independent diffuse taps with a normalized power-delay distribution
supported on `[0,D]`, frequency correlation is the weighted average of
phasors `exp(−j2π Δf τ)`. Rotating by the midpoint delay puts every phasor
within angle `π|Δf|D` of the positive real axis. For `|Δf|D ≤ 1/2`, its
magnitude is therefore at least `cos(π|Δf|D)`. Equal endpoint powers attain
the bound and maximize delay variance at `D²/4`. The tested 125- and
250-symbol/s profiles have `D R (1 + rolloff) = 0.275`, giving a theoretical
correlation magnitude of at least 0.649 between occupied band edges under
these assumptions. This establishes a second-order reason to test endpoint
rays. Finite-message outages also depend on tap evolution, clock acquisition,
near-null duration and the decoder. Slower fades can remove time diversity
even as the pilot interpolation error decreases. F.1487 describes general
multiple Gaussian paths and uses simpler profiles for repeatable comparisons.
[ITU-R F.1487](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf).

Cavers derives pilot interpolation for flat Rayleigh fading. A recent HF study
uses a pilot-aware channel model and paired-path acquisition when the pulse
and delay create stronger ISI. The faster-than-Nyquist experiment estimates
service for its own waveform and receiver. The two results support checking
the validity of a scalar estimate even at a geometrically allowed rate.
[Cavers (1991)](https://doi.org/10.1109/25.108378),
[IM-based Pilot-assisted Channel Estimation for FTN Signaling HF Communications (2024)](https://arxiv.org/abs/2402.16618).

Finite-blocklength work describes a tradeoff between time-frequency diversity
and the cost of estimating each channel realization. A 2026 FTN preprint
also models pilot estimation error and pilot/DATA interference explicitly.
Its numerical gains depend on optimized pilot power and overhead in a
memoryless block-fading model. These results motivate measuring both slower
fades and pilot robustness at the declared maximum width. The packet lengths,
waveforms and channel laws differ from Fast's tests.
[Östman et al. (2014)](https://doi.org/10.1109/ISWCS.2014.6933444),
[Kislal et al. (2026 preprint)](https://arxiv.org/abs/2608.03479).

A cyclic prefix can cover OFDM delay memory. Doppler still causes energy to
spread into adjacent bins, and refreshed per-bin gain estimates do not by
themselves account for that energy. Published approaches estimate this
interference or model faster variation within a block. They describe design
alternatives for a future spread-capable OFDM receiver. [Cui, Tellambura and Wu (2005)](https://www.ece.ualberta.ca/~chintha/resources/papers/2005/1494685.pdf),
[ZP-OFDM channel estimation under delay, Doppler and phase noise (2025)](https://e-archivo.uc3m.es/bitstreams/4a795872-c652-4a44-927c-d20a0e3bad38/download).

Fast's active FSK waveform keeps its complex envelope constant through
adjacent tone changes. The public OFF symbols and the edge ramps reduce mean
power over a full message. Constant-envelope MSK results explain why this
property can help with saturated amplification, while ITU-R SM.328 documents
spectral regrowth under nonlinear amplification for related continuous-phase
waveforms. Effects of the audio path and a connected radio PA require their own
measurements. [Pasupathy (1979)](https://doi.org/10.1109/MCOM.1979.1089999),
[ITU-R SM.328](https://www.itu.int/dms_pubrec/itu-r/rec/sm/R-REC-SM.328-11-200605-S%21%21PDF-E.pdf).

## Current operating reconciliation — 30 November 2026

This addendum records the current catalog and admission contract. The seven
6.25-baud geometries, former 16-/4-wide selectors, partial-Gram reports and
older noise thresholds above are retained as historical research. They do not
describe today's operating modes or establish their reception performance.
The current FSK identities are `4-31.25spacing_31.25rate-FSK` and
`2-62.5spacing_31.25rate-FSK`, both at 31.25 symbols/s. Their actual tone
spacings are 31.25 and 62.5 Hz; don't infer active center spacing or required
bandwidth from an older wide-spaced row.

For every nonzero declared or injected spread, QAM eligibility uses
margin-expanded `T ≥ 2D` and `R ≥ 5B`; OFDM additionally needs tone spacing
greater than `B`, and current OFDM continues to require zero spread. Tracked
SSB QPSK has scoped physical proof at 125 and 250 symbols/s under the 20 dB
SSB reference condition. Those are the only diffuse QAM points selected ahead
of FSK in Auto. All other diffuse QAM remains unqualified. Auto then tries
ordinary four-tone FSK before two-tone FSK and rejects if no candidate passes.
This ordering is a supported-choice rule, not a claim that QPSK universally
outperforms FSK.

FSK's symbol-rate limit is `R ≤ 31.25`, with `T > D` and tone spacing
`Δf > B`, after configured margin. In the paired compatibility receipt's
separate notation, `R` is the lower correct-tone projected-energy fraction
(not the symbol rate) and `C` is the upper fraction for the strongest
individual competing
tone. Competitor bounds are not added together. Four-tone admission requires
`R − C ≥ 0.375` and `R ≥ 0.75`; two-tone admission requires at least 3:1 over
its strongest competitor and `R ≥ 0.75`. The actual finite-window and work
checks can tighten these limits. This is a configuration certificate under
its stated waveform, oscillator, channel-envelope and input-conversion
assumptions; it is not a BER, outage, sensitivity or successful-transfer
claim. Current paired finite-Gram receipts admit four-tone under
None/Typical/Common/Aurora-best and two-tone under Moderate/Worst/Aurora-best; Aurora-worst
is rejected. The shared service preflight additionally requires timing reserve
greater than `D/2 + converter support + 6 s × declared_relative_clock`, because an earliest path
may be unobservable. At 100 ppm it rejects two-tone HF Worst even though its
finite-Gram check passes. Full native 20 dB HF Worst trials ended with DATA
erasures/RS failure and no scored quiet. The four-tone HF Common 29/29 row
used retired 125 Hz spacing, not the active 31.25 Hz geometry. These distinct
geometry, service-gate and trial results leave current receiver support limits
under test; they do not complete channel qualification.

The current receiver path extends the provisional acquisition window toward
an earlier possible arrival by `D`. Its OFF-reference comparison treats the
leading OFF interval causally, trimming `D`, while the trailing interval needs
no causal leading trim. It projects fixed full-input OFF tone hypotheses and
tests the resulting statistic against a budgeted Gaussian-white exact
`χ²₂` tail. A colored-looking projected reference is rejected and the raw
sample reference is retained as fallback. At an informative change point, the
comparison uses the midpoint while freezing already usable quiet coordinates.
Narrowing the comparison interval without moving the committed epoch preserves
the quiet ledger. These are bounded decision rules under the stated noise and
support assumptions, not universal tests for silence versus arbitrary noise
change. Matched receiver support and false-quiet validation remains in
progress; no general physical-completion claim follows from these rules alone.

The exact `χ²₂` tail assumes a Gaussian white covariance for the projected
reference. Hsu, Kakade and Zhang show that quadratic-form concentration in
general depends on covariance trace and operator behavior, so raw RMS alone
does not justify the white-noise threshold. A small veto for projected
coloration is a diagnostic; it cannot prove that remaining noise is white.
Matched 300–2700 Hz bandpass-Gaussian-versus-white controls at the same nominal
in-band PSD did recover exact authenticated bytes and six-second quiet for
four-tone at 13 and 20 dB and two-tone at 20 dB. These bounded tests used ideal
exact clock and zero fading; they do not establish arbitrary colored-noise or
diffuse service. [Hsu, Kakade and Zhang (2012)](https://www.cs.columbia.edu/~djhsu/papers/quadratic-ecp.pdf).

Recent channel observations reinforce why a named spread pair or two-ray
comparison cannot represent every regional path. HamSCI's 2026 amateur-radio
study extracts HF multipath propagation modes from audio time-difference
measurements. A 2024 low-cost-SDR NVIS study reports three local multihop
classes with measured mean delay-spread ranges of 0–100, 100–500 and
500–1,300 ms. These are observational,
geographically and propagation-mode scoped studies, not Fast receiver
thresholds or evidence that any one larger delay applies to this catalog. They
support retaining alternative measured channel laws and keeping configured
admission separate from physical qualification.
[Cerwin et al. (2026), HamSCI HF multipath propagation modes](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1723511/full),
[Java NVIS impulse-response measurements (2024)](https://doi.org/10.1029/2023RS007877).
The Java study's propagation-mode delay-spread groupings are on a different
scale and use a different measurement convention from Fast's `D`; they should
not be substituted directly into its preflight.

The RF 7.074 MHz Aurora-best initial-acquisition baseline timed out before
7.68 seconds of audio after repeated false neighborhoods from the 40-second
settled tone. A bounded coarse repair now includes both initial training and
the scheduled first recurring OFF/sync word. Each word must show wanted-bucket
energy greater than 1.5 times its matched OFF reference, and at least two
distinguishable public tones must each occur in two or more training slots.
The coarse relative-rival thresholds are 0.75 for two-tone and 0.60 for
four-tone. Original SNR checks remain on initial training only; the unchanged
fine stage verifies the full original pair family with stronger expected
contrast. This repair targets false coarse neighborhoods under the long
settling tone; its support across the full admitted geometry still needs
holdouts.

An earlier bounded Aurora-best RF 0 check passed. After the coarse repair,
exact local 24-worker cold/full trials completed for Aurora-best two-tone seed
9061 (506.496 seconds reported duration, 7.164 seconds after tail, 0.6003
seconds maximum push, 0.7057 seconds backlog) and HF Common four-tone seed
111000 (391.808 seconds, 7.1652 seconds after tail, 0.8072 seconds maximum
push/backlog). The isolated RunPod EPYC 9575F Common trial on the same seed
reduced modeled backlog from 1.025 to 0.384 seconds after coarse screening.
The current [validation entry](../../docs/validation.md#fast-3125-hz-four-tone-fsk-and-receive-timing--30-november-2026)
records the matched scope and successive holdouts.

The first substantial Aurora-best holdout after that repair found a
two-symbol early lock on seed 203429. The binary training word
`0101010110101010` has 12 of 16 matches to its two-symbol shift, enough
to satisfy the initial word's three-quarter occupancy rule in principle.
The falsely nominated first recurring gap placed its last two OFF
references on real OFF samples, leaving the earlier two claimed OFF
slots unchecked. Both acquisition stages now check the stronger of the
two half-gap noise references for two-tone sync. This preserves evidence
from contamination of either half. The work cap charges 30 public
windows per binary fine pair against 28 for ordinary four-tone acquisition.
The exact failure replay restored the timing epoch from tick 1,917,144
to 1,920,180 and delivered all 20 authenticated bytes after physical quiet.
An aperiodic training word could further limit shifts if other shifted
acquisition failures appear. [Dabora, Goldberg and Messer on data-aided
CPM timing in time-selective fading](https://doi.org/10.1109/TSP.2002.1003070),
[Liu et al. on CPM timing and carrier tracking under their signal
model](https://ietresearch.onlinelibrary.wiley.com/doi/10.1049/cmu2.12809).

The active FSK envelope has constant analytic power during each active symbol
and adjacent tone change. Scheduled OFF symbols are true silence; small ramps
occur at ON/OFF edges. Thus energy or tone plots for active symbols do not
represent full-message average power. FSK startup transmits 40 seconds of its
lowest catalog tone for settling, followed by a short public synchronization
word. The receiver does not assume the waveform started at capture time zero.

Expected SNR remains referenced to the channel's original bandwidth, before
any waveform narrowing. The current active FSK numeric engineering floor is
40.5 dB-Hz, equivalent to +6.698 dB in the 2.4 kHz SSB/FM reference bands and
−1.930 dB in the 17.5 kHz short-acoustic reference band. Thus its existing
0 dB short-acoustic setting can select either FSK mode; a retained −6 dB
setting is below the floor and a known FSK request at that level rejects
before source access. A cleared Manual assumption leaves live C/N0 unknown.
These are engineering configuration rules, not measured sensitivity. A
conservative marker screen and the optimistic Gaussian-input capacity bound
answer different questions from this FSK level gate. None is an observation of actual
live C/N0 or a receiver performance result. Asymptotic AWGN capacity and
uncoded BER formulas do not equal coded message rate or end-to-end transfer
probability; finite framing, pilots, training, quiet, fading, synchronization
and decoder behavior remain material. [ITU-R F.1487](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf),
[FT4 protocol](https://wsjt.sourceforge.io/FT4_Protocol.pdf), [FT4/FT8
channel study, QEX (2020)](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf),
[MathWorks uncoded BER formulas](https://www.mathworks.com/help/comm/ug/analytical-expressions-used-in-berawgn-function-and-bit-error-rate-analysis-app.html),
[Polyanskiy, Poor and Verdú (2010)](https://www.math.chalmers.se/~hegarty/finite_block.pdf).

The existing simulated FSK holdouts and scoped physical QPSK proof are kept
separate from lower-level and broader diffuse transfers, which remain in
progress. No certification or general-purpose diffuse-service claim follows
from preflight admission or those bounded results. The model and detector
limitations documented above remain live design constraints: theoretical
outage, timing, false-quiet, conversion, and computational-ceiling failures
must continue to be treated as real potential counterexamples.

## Parallel copies of the Fast tone alphabets

The current 2-FSK and 4-FSK alphabets both use 32 ms symbols. Over an aligned
32 ms interval on an ideal stationary channel, sinusoids separated by an
integer multiple of 31.25 Hz are orthogonal. A bank can translate complete
copies of either alphabet onto disjoint groups on that grid. A simple 4-FSK
packing assigns adjacent groups bins `{0,1,2,3}` and `{4,5,6,7}` with
125 Hz center separation. A contiguous 2-FSK packing assigns `{0,2}` and
`{3,5}` with 93.75 Hz center separation. Both examples leave 31.25 Hz
between the nearest tones in adjoining groups. Additional unused bins can
increase separation between groups while preserving the tone spacing inside
each alphabet. Spacing the 2-FSK group centers 125 Hz apart with bins `{0,2}`
and `{4,6}` keeps at least 62.5 Hz between tones across group boundaries too.

Four 4-FSK groups carry 250 raw bit positions/s. Keeping the current 16 DATA
symbols per 44-symbol group gives about 90.9 bit positions/s before line coding,
FEC and source framing. At fixed total average transmit power with equal power
per group, four groups give each tone 6.02 dB less power than a single active
group. Their summed waveform also has a variable envelope and needs output
headroom. The current 40.5 dB-Hz single-group engineering floor would require
at least 46.52 dB-Hz in total for four equal-power groups, before headroom and
interference. These are theoretical rates and power divisions.

The orthogonality calculation assumes one aligned symbol, a stable common
clock, and no echo from adjacent symbols. Doppler and residual frequency or
clock error leak across bins. Delay spread can mix adjoining symbols even on
an otherwise stationary channel. The existing noncoherent receiver also
uses 24 ms tone apertures. Over an ideal rectangular aperture of that length,
a 31.25 Hz neighboring tone contributes about −10.45 dB of projection power.
That motivates shared equalization, joint tone estimation, or extra frequency
separation before reusing this detector across a bank. Admission needs both a minimum
spacing above the margin-adjusted Doppler and a separate receive equalizer
support and timing check. A prefix-free implementation would track common
timing and offset across the groups and validate channel estimates on fresh
addressed legal tones. Independent keystream addresses must include the group
coordinate. Completion needs a verified terminal and scored absence across
the whole occupied bank. Neither single-group qualification nor a packing
calculation establishes that all groups can be serviced in real time.

A bounded native probe summed two current 4-FSK transmitters after a
frequency translation and used independently addressed epochs and nonces.
Both sent one 2,048-bit interval on their original 31.25-baud grids at
48 kHz, using bit generator seeds 5331 and 5332. The first group was
centered at 4 kHz. Each group was translated back to the nominal center
before its existing receiver. At
matched summed transmit RMS of 0.212 of full scale, the observed peak rose
from 0.300 for one group to 0.424 for two. With only receive frequency
translation, both receivers decoded the bits but withheld physical
completion at 125 and 250 Hz center separation. An added fourth-order
85 Hz Butterworth low-pass after translation to each group center let both
250 Hz-separated receivers decode exact intervals and score 288,768 quiet
samples at 48 kHz. Both passed with the same 6 ms stationary echo at 30%
of direct amplitude. The 125 Hz pair still withheld with the filter, and
one group made five hard bit errors in the echo case. The probe used no
added noise or Doppler. It measured individual physical intervals and
endpoints, with aggregate source authentication and common scheduling
outside its scope.

Cai et al. describe independent tone selection per group in a zero-padded
OFDM-MFSK waveform. Schmidt et al. tested four parallel 4-FSK subbands in a
shallow lake. Their
single-stream comparator had better reception quality at equal SNR. Their
waveform used timed gaps for multipath, and the basin and transducer geometry
differ from Fast's channels. Wang et al. measured interference between tones
that the nominal orthogonal grid missed and improved the result with a finer
interference model. Their preamble used a swept signal. Fast's acquisition
would need to learn the same kinds of channel effects from addressed tones.
[Cai et al.](https://doi.org/10.1016/j.phycom.2015.12.001),
[Schmidt et al. (2024)](https://ijet.pl/index.php/ijet/article/view/10.24425-ijet.2024.152071),
[Wang et al. (2026)](https://doi.org/10.1121/10.0046651).

### SSB comparison at the Generous 20 dB noise density

A later native experiment used the same 31.25-baud 4-FSK alphabet, with
groups 250 Hz apart and separately addressed preambles, nonces and source
intervals. A common causal SSB filter had 360 Hz and 2,640 Hz fourth-order
shoulders. Each receive branch translated its own group to the nominal
detector carrier after a fourth-order 85 Hz low-pass. The model used eight
diffuse Gaussian paths at HF Best's 0.1 Hz and 0.5 ms, a crystal clock,
and total C/N0 of 49.56 dB-Hz. The summed real PCM RMS was 0.212 for both
four and eight equal-power groups. Their peaks were 0.600 and 0.831 of
full scale respectively. All four and all eight authenticated 160-byte
sources recovered in their respective runs. The eight-group case had one
failed inner LDPC frame. The total transmission occupied 431.04 s, and
physical completion took up to 522.67 sampled seconds. Some branches
used lock-loss completion. Eight independently scheduled groups would
give 56.1 steady encoded bit/s, with 23.8 payload bit/s over the transmit
duration of this short test. The experiment verified each lane as a
separate authenticated transfer.

Four branches of the existing 62.5 Hz binary 31.25-baud alphabet also
recovered four 160-byte sources under EME Focused's 6 Hz and 0.5 ms with
the same reference power, noise density, filter and eight-ray model. This
took 812.61 s of transmission and up to 904.19 sampled seconds for
physical completion. The existing active calendar spends 28 of every 44
symbols on timing and 16 on DATA. Splitting power among the branches
raises the per-path acquisition burden while retaining that overhead.

The shared 125 Hz binary receiver admits a different eight-pair SSB
geometry. The nearest tones in adjacent pairs are 156.25 Hz apart on a
31.25 Hz analysis grid. The shared 32 ms Hann spectrum still supplies
five bins on either side of each pair center. On the nominal grid the
adjacent tone's main lobe starts beyond those bins. The configured
Doppler envelope leaves additional frequency clearance. All labels retain
independent outer-keystream addresses. One missing pair erases one
eighth of the interleaved opening rather than one quarter. The 32-cell
marker has two separately addressed folds. For independent random hard
labels the chance of at most three mismatches out of 16 for one pair is
`697/65536`. Requiring seven of eight pairs in each fold gives a
two-fold probability of `1.49 × 10^-26` for one wrong candidate in that
ideal model. This calculation describes the marker's address check.
Doppler, filter shoulders, and reliable completion require separate
waveform tests.

The eight-pair configuration recovered 2,048 authenticated bytes at
2.4 ms differential delay and 8 Hz diffuse Doppler with eight Gaussian
paths and 48.80 dB-Hz before losing a pair. The test removed the highest
pair, used 520 Hz and 2,440 Hz causal shoulders, and muted 144,000 waveform
samples during DATA starting at 377.2 s. All inner LDPC frames verified. The physical
terminal completed 2.007 s after the DATA tail and delivered 21.53 bit/s
over 761.13 sampled seconds. The steady encoded estimate is 25.72 bit/s.
A separate 372-byte trial at the same joint spread corner lost a central
pair, used the nominal shoulders and added three seconds of .20 RMS white
PCM. It recovered the authenticated bytes and verified the terminal.
These are native modeled tests with waveform identity
`4f8e02c7a7fd82d0724bbd0246d77a9a8bd2027ec4a48b98b56f52b9cbb59f46`.
They support the configured narrowband fallback envelope. On-air EME
qualification remains open.

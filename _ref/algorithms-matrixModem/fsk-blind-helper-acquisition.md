# Sample-driven DATA acquisition and Helper tracking for Matrix FSK

The configured-calendar experiments score keyed FSK after the receiver has
already been given the nominal sample boundaries and starting ordinal.
They measure DATA sensitivity conditional on this information. A blind
experiment begins at a receiver observation boundary unrelated to the
first transmitted sample. DATA evidence owns timing, timebase alignment,
schedule resolution, word admission and quiet completion. The optional
Helper tracks carrier frequency and phase from the same noisy samples
and can precede DATA by an independent interval. Report its detection,
estimate quality and occupancy separately from DATA. The prior weak-link
and long-word controls remain
references for the DATA detector. [Configured-calendar results](fsk-unassisted-hf.md)
· [Long-duration limits](fsk-long-duration.md)

## What the Helper waveform can identify

The current Matrix Helper fixture renders the canonical Generator with its
calendar set to epoch zero. Its high and low pilots are 2,800 and 550 Hz
in audio coordinates, or +1,250 and −1,000 Hz in the fixture's 3,200 Hz
complex baseband. The pilots have a 2,250 Hz separation and explicit finite
burst ramps. The ordinary Matrix Helper plan leaves periodic pilot gating
off. The auxiliary is centered at 950 Hz, has a periodic 400 ms envelope
and may carry the smooth phase reversal centered at 160 ms. A reversal
occupies 152–168 ms, with a later flank and final taper required by the
protected-punctuation contract. The nine APSK metadata symbols occupy
212–392 ms of a full dwell. [Matrix fixture and frequency translation](../../_appraisal/algorithms-matrixModem/detector-ui/helper-beacon.cpp)
· [Canonical generator](../../src/helper_carrier.cpp)
· [Helper waveform contract](../../docs/helper-carrier.md)

| Observation | Recoverable quantity and needed assumptions |
| --- | --- |
| Interior of one unmodulated pilot | Frequency and received phase at that pilot. The unknown complex gain and oscillator phase can absorb a shift of the transmit origin. |
| Interior of two unmodulated pilots | The common frequency offset and an apparent differential frequency, provided both pilots are correctly associated. That differential measurement can constrain a carrier/phase extrapolation under a stated channel model. With known relative gain phase the geometrical delay inferred from phase difference is wrapped every `1/2250 s`, about 0.444 ms. Unknown relative gain phase removes even that constraint. |
| Finite Helper onset or known nonperiodic marker | The corresponding Helper event on the receiver timeline, conditional on detection and whichever path is acquired. A leading edge and a later strong echo can give distinct candidates. DATA may start at a different time. |
| Periodic auxiliary envelope or punctuation | Dwell phase modulo 400 ms. A capture of repeated interior dwells may never contain the first transmitted edge. |
| Canonical auxiliary metadata | The 14-bit clear phase of Unix time modulo 8.125 s. A phase cell is `65/131072 s`, about 496 µs. The metadata decoder can resolve the nominal dwell using an independent absolute-time anchor within its documented ±4 s prior. The transmitted character field is distinct, and the current record carries no checksum or FSK ordinal. |

In the simplest tone model, `y_i(t)=h_i exp(j 2π f_i (t−t₀))`.
Replacing `t₀` by `t₀+δ` and `h_i` by `h_i exp(j 2π f_i δ)` yields
identical interior samples. High pilot strength can improve a frequency
estimate without resolving this identifiability ambiguity. Even the clear
metadata time sequence on the 400 ms dwell grid repeats every 325 dwells,
or 130 s, since that interval is a common multiple of 0.4 s and 8.125 s.
A 10.24 s FSK physical block spans 25.6 auxiliary dwells. Translating an
acquired dwell to a keyed DATA ordinal therefore needs a documented
shared epoch or explicit burst construction. [Canonical metadata fields](../../include/datapump/helper_metadata.hpp)
· [Time phase and dwell reconstruction](../../src/helper_metadata.cpp)
· [Frequency and phase boundary](fsk-strong-helper-pilots.md)

The Matrix experiment allows an independent Helper lead and always searches
for DATA onset and ordinal using DATA samples. A fixed-delay Helper co-start
rule would impose an additional protocol dependency. Instead, use a bounded
first-ordinal search with stated prior mass or a DATA frame field that can
carry this information. An independently available public time mapping can
provide a declared prior in deployments with that contract. Preserve the
running DATA counter when a pilot fades or returns. A new DATA sync or
ordinal marker should state its version, RF energy and airtime, integrity
check, and effect on late acquisition. Auxiliary character decryption or
a plausible callsign is insufficient evidence of station authentication.
[Key and physical framing](../../_appraisal/matrixModem-FSK.md)
· [Other modes' canonical Helper assumptions](../../docs/helper-integration.md)

Distributed synchronization exposes useful timing structure even if the
burst edge is obscured. FT8 uses three seven-symbol Costas blocks over
79 symbols. WSPR puts a sync bit and a coded DATA bit in each four-tone
symbol. Q65 places 22 known sync symbols throughout its 85 symbols and
uses a cyclic redundancy check to reject many false words. These are
examples of spending waveform resources on repeated timing evidence.
A repeated unnumbered marker still leaves an integer-period ambiguity
unless its positions, sequence or companion fields encode the frame
position. [Franke, Somerville and Taylor, 2020](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf)
· [WSJT-X protocol specifications](https://wsjtx.github.io/wsjtx/guide-full.html)

## Helper frequency and phase tracking

Windowed complex projections can produce coarse frequency proposals from
all samples observed so far. In a fixed AWGN aperture with an unknown
complex amplitude, the squared magnitude of the template projection
divided by its energy is the profile-likelihood statistic up to scaling.
Across independent channel components, fitting a single complex amplitude
across a long aperture can underfit phase variation. Short projections,
bounded residual-frequency refinement and measured phase continuity give
useful tracking state. A separate DATA timing likelihood supplies the
signal epoch. Rejecting an
uncertain proposal should leave the acquisition search able to consider
later candidates within its public bounds. Classical single-tone theory
separates fine noise-limited error from gross search errors. Explicitly
structured training can resolve time and frequency together, as in the
OFDM example. Together these motivate counting coarse selection and
tracking slips separately. [Rife and Boorstyn, 1974](https://doi.org/10.1109/TIT.1974.1055282)
· [Griebel et al., 2021](https://ars.copernicus.org/articles/19/59/2021/ars-19-59-2021.html)
· [Schmidl and Cox, 1997](https://doi.org/10.1109/26.650240)

In one sign convention the measured pilot frequencies satisfy
`fᵢ,rx = s fᵢ + ν + dᵢ` for source time per receiver time scale `s`,
common carrier offset `ν`, and path-dependent effective shifts `dᵢ`.
Differencing cancels `ν` but leaves `d_high−d_low`. A difference error
of 0.10 Hz implies about 44 ppm error in `s`. Over 20.48 s that would
move a sample prediction based on that clock by about 2.9 samples at 3,200
samples/s. Keep this ambiguity out of the DATA timing origin and acquisition
window. Obtain a sample-rate adjustment from DATA measurements or an
independently stated receiver clock calibration. Update the input sample
apertures along with frequency and phase correction when rate evidence
supports it. State whether the receiver tracks an affine timebase, measured
nonlinear wander, or both. Account for interpolation support and delay in
the earliest time each full FSK word or post-DATA observation is available.
In a 2026 eLoran experiment the envelope and carrier give complementary
information in the presence of carrier lock loss and interference. Its
signal framing differs from Matrix. The native adjustable resampler is
an implementation reference for continuity when samples or rates change.
[Gardner, 1993](https://doi.org/10.1109/26.221081)
· [Farrow, 1988](https://doi.org/10.1109/ISCAS.1988.15483)
· [2026 envelope and phase tracking experiment](https://www.mdpi.com/1424-8220/26/12/3623)
· [Existing resampler interface](../../include/datapump/resampler.hpp)

Resolving the two pilot frequencies is different from fitting the DATA
transfer function. In a two-tap model the inverse for the two path gains
depends on the differential delay. It becomes singular when that delay
multiplied by 2,250 Hz is an integer. Even strong pilots can bracket a
deep null within DATA bandwidth. When calibrated phase transfer is weak,
frequency-aided energy or covariance scoring remains a physically
meaningful comparator. Estimate which aids are usable without a true
channel history. The 2024 and 2026 HF beacon measurements used known coded
probe sequences to resolve components and show path-dependent delay and
phase variation. They support adding tests for that variation rather than
assigning their performance to two Matrix tones. [Prior pilot transfer analysis](fsk-strong-helper-pilots.md)
· [Aricoche et al., 2024](https://doi.org/10.1029/2024JH000270)
· [Aricoche, Hysell and Morton, 2026](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1848834/full)

## DATA acquisition and computational bounds

The unknowns include continuous arrival and carrier frequency, the first
ordinal, and the word. Scheduled projections are shared across the last
two dimensions. Compute one measured time–frequency grid for each required
input aperture. For a fixed arrival and carrier hypothesis, gather the
grid at the tones predicted by each ordinal and word. Store these gather
indices once per key, ordinal and band. Sum tone energy or use measured
phase consistency over the span where it holds. Shortlisting using a
cheap transient or per-tone energy score is useful if its rejection cost
at the target SNR is measured. A visible carrier line or an energy change
alone can also come from interference. Let actual DATA-map evidence confirm
timing and ordinal, and check the strongest inequivalent candidate instead
of counting neighboring time-grid evaluations of one peak as independent
confirmations. [Existing receiver factorization study](Sol-6.2/receiver-and-evaluation-review.md)
· [Code identifiability after erasures](fsk-code-identifiability.md)
· [Geiger, Soudan and Vogel, 2010](https://www2.spsc.tugraz.at/www-archive/downloads/geigeretal_detectionprobabilities.pdf)

Candidates separated by one tone or one full block can agree on some
shifted code rows and disagree elsewhere. A fixed-ordinal correct-word test
does not establish that the code can find a unique epoch and ordinal.
Audit distinguishability across permitted arrival, ordinal and carrier
shifts and after the allowed erasures. Where possible, reuse overlapping
sample windows and candidate computations. FFT correlation across time
lags is an option for a fixed known template. Finite DATA windows need
linear support or an explicitly periodic message model to keep samples
from wrapping across the start or a change of word. GNSS tiered-code
experiments show how reusing partial correlations can reduce repeated
search and also how transitions can split the apparent ambiguity peak
when wrap is allowed. The gain depends on the model. Matrix has many
short candidate words and sparse tone gathers, which makes shared tone
projections and bounded shortlist refinement useful comparison routes.
[Svatoň et al., 2020](https://doi.org/10.1002/navi.390)
· [Majoral, Arribas and Fernández-Prades, 2024](https://doi.org/10.3390/s24051416)
· [Previous GPU projection and gather results](Sol-6.2/research-pass-index.md)

At `Fₛ = 3200 Hz`, a 512-sample rectangular aperture has a 6.25 Hz
bin spacing and a 3.92 dB worst-case half-bin power loss. Evaluating that
same aperture on a 2,048-point zero-padded FFT gives a 1.5625 Hz grid
and a 0.224 dB half-grid loss in the flat single-tone calculation.
Covering a constant ±20 Hz offset requires 27 integer grid shifts at
that spacing, centered on zero. A shared FFT and appropriate shifted
gathers can avoid a second transform for each integer offset. This
calculation excludes candidate timing error, drift and front-end edge
loss. Account for off-grid refinements, both ends of the physical band
and every tried start, carrier path and ordinal. A single narrow-offset
unaided positive control leaves wide unaided carrier search unqualified.
[Finite-aperture loss and drift](fsk-search-validity.md)
· [Wide-band timing apertures](fsk-timing-coverage.md)

For an independent Helper-on/Helper-off comparison, retain the same
DATA launch time, word sequence, band, power, taps, clock, carrier and
ambient noise and vary the Helper emission and available aid. A second
comparison can include any band narrowing or power backoff applied by the
transmitter when Helper is active. Check different Helper lead intervals
while holding DATA timing fixed, and shift DATA with Helper fixed. A wrong
or unrelated Helper can narrow a search onto the wrong carrier. Keep the
declared unaided search reachable and measure its ceiling. Only measured
DATA absence should contribute to quiet completion.

## Simulator and receiver boundary

The signal source owns active times, payload, starting ordinal, true clock
and offset, channel realization, and component gain. Pass only continuous
received IQ, receiver configuration and independently allowed priors to
acquisition and DATA scoring. Independent evaluator truth can compare
timestamps and payloads after the decisions. Define capture boundaries
using the observation clock. Apply capture chunking and
missing intervals independently of TX state. Check the receiver entry
point for hidden channels including nominal frame span, clean transmitted
reference, noiseless propagated pilot, known noise floor, exact cache
lookahead, and a success path allowed to fire at EOF. A receive receipt
should become available only after its necessary input samples arrive.
Calibrate model parameters and thresholds on trials disjoint from held-out
DATA. A paired access-to-truth run can measure the acquisition penalty as
a separate laboratory control. [Prior simulation and scoring path](../../_appraisal/algorithms-matrixModem/block-reception/block_reception.cpp)
· [Physical completion contract](../../docs/robust-manual-capacity.md#physical-completion-and-security)

Compose finite-duration Helper, auxiliary, FSK and cover at their selected
transmit powers, then apply one common continuous propagation and clock
operator to that composite. A linear delay model can sum separately traced
components if they use identical time and tap realizations. Delayed energy
can arrive after the source gate ends. Different frequencies can still
have different gains through the same delayed paths. Use explicit finite
fractional-sample interpolation and charge its support. Apply receiver
noise and unrelated signals at named reference planes, with additional
filtering, AGC, compression or quantization at the intended point. For an
ideal white complex baseband sampled at `Fₛ`, the mean per-sample noise
power is `N₀Fₛ` when `N₀` is the flat two-sided complex spectral density
per Hz. Normalize component powers before propagation, and report both
DATA and Helper `C/N₀`, power ratio, and source peak headroom. At a fixed
input-referred `N₀`, AGC and clipping can change usable sensitivity and
line visibility. Distinguish modeled distortions from components that
still need bench qualification. [ITU-R F.1487, Annexes 1–3](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf)
· [Fernandes et al., 2026 Doppler measurements](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1713968/full)
· [NTIA field noise observations](https://its.ntia.gov/publications/details?pub=4563)

## Short-burst prototype contract

The short-burst experiment places two 10.24 s DATA words within a receive
observation that can include Helper preroll. Its independent receiver
configuration declares the DATA band, key, start-time search support and
a bounded first-ordinal menu. The evaluator selects a menu member for a
source fixture and exercises a source outside the menu as a control.
The receiver derives DATA start and ordinal from its measured DATA scores
with Helper off or on. Helper can supply carrier and phase estimates and
has independent occupancy. Its canonical auxiliary format stays the same.
[Source and evaluator interface](../../_appraisal/algorithms-matrixModem/detector-ui/blind-source.hpp)
· [Receive configuration](../../_appraisal/algorithms-matrixModem/detector-ui/blind-reception.hpp)
· [First-ordinal and late-start controls](../../_appraisal/algorithms-matrixModem/detector-ui/blind-fsk-check.cpp)
· [Experiment commands and record](../../_appraisal/algorithms-matrixModem/detector-ui/blind-fsk-check.md)

The native acquisition reuses 1,024-point FFT rows of 512 input samples
on a 128-sample (40 ms) arrival grid. The default DATA search extends
through 20 s of the observation and through ±18.75 Hz of carrier offset.
It tests the permitted ordinals and all 1,024 words using each measured
grid. The proposal aggregates capped, normalized tone powers across the
entire word and uses the searched DATA allocation for the row floor.
Suppression of persistent spectral lines limits false candidates from
interferers. The normalized aggregate uses a fixed 8.5 proposal cutoff.
The proposed word then has to agree with a separately refined DATA
admission, where unaided evidence remains available alongside optional
pilot-aided scoring. On later slots, predictions come from the previous
DATA fit and the public physical word duration. The prototype leaves
arbitrary clock trajectories and computational service on a continuous
multi-burst backlog unqualified. [Coarse spectrum and word map](../../_appraisal/algorithms-matrixModem/detector-ui/blind-data-search.cpp)
· [Native DATA decisions](../../_appraisal/algorithms-matrixModem/block-reception/block_reception.cpp)

A pair candidate uses nearby lines at the expected spacing across
successive overlapping spectra. Noisy complex phase projections fit
carrier parameters over a fixed initial 8 s aperture. A typical 0.45 s
lead can make pilot lines visible before DATA without making that full
fit available at the first DATA sample. Charge the initial fit up to its
reported ready index. Earlier DATA observations can still enter unaided
scoring or be held within the declared sample budget. A visible line
ending helps estimate Helper occupancy and can differ from the last instant the physical
waveform was present. A canonically gated pair-only record can produce
a legitimate Helper detection. The negative outcome test is absence of
DATA and completed messages. Include an always-on pair as a distinct
control and avoid assigning ownership of the DATA search to its edge.
[Pilot proposals and phase fit](../../_appraisal/algorithms-matrixModem/detector-ui/blind-helper.cpp)

Quiet slots establish the end of the observed DATA burst. A capture that
begins mid-burst can contain a valid full suffix word followed by both
quiet slots. Recovering that word and finding a physical end do not
establish that the preceding payload was seen. A multiword confirmation
rule can reject some partial captures, at the cost of excluding shorter
valid bursts if there is no independent DATA start evidence. Specify the
supported burst lengths and distinguish an observed suffix from exact
original-message recovery. [Earlier completion and missing-data scope](../../docs/robust-manual-capacity.md#physical-completion-and-security)

The interim local Release run recovered both words and confirmed quiet
closure in all 12 DATA cases across four three-capture groups at 26 dB
nominal word `E/N₀`. It produced no DATA proposal or closure in six
diverse no-DATA controls. The flat controls exercised a changed Helper
lead, a separate Helper-off waveform with +0.29 Hz offset, and a late
capture with one complete suffix word. These numbers establish behavior
on the stated draws. The six controls combine different noise, line and
beacon conditions, so they do not certify a common false-lock probability.
Use the measurement record for the revision and specific operating bounds
of later runs. [Local Release results](../../_appraisal/algorithms-matrixModem/detector-ui/blind-fsk-check.md#local-release-results)

The final November 28, 2026 run retained those 12 successful DATA cases and
added a matched moderate capture with Helper removed, giving 13 successful
captures out of 13. All six held-out controls stayed below the coarse
proposal cutoff, with a maximum of 6.448 against 8.5. An independently
generated pair with a different carrier offset preserved DATA timing,
both words and quiet completion with assistance enabled or disabled.
The leading-quarter fade check recovered both words after reducing the
first 2.56 s of wanted signal to `1e-4` amplitude and restoring it over
one tone. Its same-IQ configured-calendar comparator also recovered both
words. The blind onset error was three samples. These controls address
misleading optional assistance and the former mandatory edge gate while
leaving low-SNR reliability and a general deep-fade envelope open. The
exact executable, source snapshot and measurement counts are retained
with the test record. [Final provenance and results](../../_appraisal/algorithms-matrixModem/detector-ui/blind-fsk-check.md#local-release-results)

The final native GUI check also exercised the ordinary Simulation entry
point with Helper Off, optional Helper assistance, and a beacon-only
timeout. The default `--simulate` route uses independent DATA acquisition.
The configured-calendar comparison has an explicitly named mode and
`--simulate-configured` flag. Replay availability includes the measured
filtering, acquisition and fine-scoring work, with a separate raw sample
support boundary. Its complete three-second replay took 3.04 s in the
check. [Native GUI evidence](../../_appraisal/algorithms-matrixModem/detector-ui/blind-fsk-check.md#local-release-results)

## Sensitivity with acquisition

At 2 mW DATA power, 150 dB net loss and −140 dBm/Hz input-referred noise,
the mean DATA `C/N₀` is −6.99 dB-Hz. The same noise density at 180 dB
loss gives −36.99 dB-Hz. In a linear link, 100 mW at 160 dB matches the
DATA `C/N₀` of 10 mW at 150 dB. That equivalence covers blind acquisition
only if received Helper and auxiliary powers, impairments and search
priors match as well. If the 2 mW budget applies to the entire waveform,
the DATA power in these examples has to be reduced by any Helper and
auxiliary allocation. Record the distinct source powers and full
on-air time whenever comparing assisted and unassisted operation.
[Previous link-budget derivation](fsk-weak-link-sensitivity.md#milliwatt-budgets)

At 2 mW and 150 dB loss in that noise density, a 10.24 s word has
only 3.11 dB of mean DATA `E/N₀`. The earlier ten-bit presence and
decoding converse requires at least 74.3 s even with a known normalized
flat-channel waveform for its specified 90% correct-delivery and 1/64
silent-admission criteria. Earlier diffuse calculations and measurements
put the required support longer in several models. A successful short,
higher-power waveform can establish acquisition and DATA integration
logic. Testing the 2 mW link requires additional word support or a
different stated noise, channel gain, payload or reliability target.
[Long-duration bounds and criteria](fsk-long-duration.md#time-and-energy-at-150180-db)

An interim short-burst proposal required each 16-tone edge to exceed 21
normalized power units against 16 expected from independent unit-mean
noise before capping. At the 2 mW, 150 dB reference above, uniform 10.24 s
exposure supplies only about 0.51 units of expected signal energy per
edge, even in the correct aperture with perfectly estimated ambient
noise. Longer or repeated code-map evidence can accumulate over time
while individual short apertures remain below this gate. A strong
middle and one deeply faded edge can likewise give a convincing overall
word. The revised proposal therefore uses the entire word without a
mandatory edge threshold. A near-limit qualification still has to
include deep edge fades and count the sensitivity lost before fine
scoring. Calibrate longer integration and the complete acquisition
search together. [Detector changes and validation record](../../_appraisal/algorithms-matrixModem/detector-ui/blind-fsk-check.md)

The paired configured-calendar trial can estimate a conditional DATA
reference on the same received channel realization. Pair this with the
blind trial's unconditional probability of exact message and confirmed
completion before the observation deadline. Record whether any loss
comes from no lock, incorrect schedule, residual timing or frequency
error, wrong word, or unresolved completion. Acquired records can be a
biased sample of channels if the strongest arrivals are both easiest to
acquire and easiest to decode. Multiplying the measured blind acquisition
rate by a DATA rate from independently selected or oracle-timed records
does not account for that dependence. The existing FT8/WSPR energy
comparisons are useful for DATA reference only with the stated bandwidth,
airtime, spread, message size and correct-decode conventions. Whole-system
comparison also charges any Helper preamble and the scored quiet support. [Earlier
DATA energy comparisons and bounded diffuser tests](fsk-unassisted-hf.md#measured-energy-and-acquisition)
· [Long-duration theoretical and native results](fsk-long-duration.md)

The FT4/FT8 authors measured the gain from several short coherent block
lengths followed by noncoherent scoring and a code decoder. For FT8 with
the baseline BP decoder, block scoring improved the 50% threshold by
0.7 dB in flat AWGN and 0.5 dB in the 1 Hz mid-latitude disturbed model.
Their 10 Hz model left both FT8 BP-only variants without a 50% threshold.
This supports measuring phase combining across the channel and aperture
range. Its measured gain cannot be transferred to long Matrix apertures
without checking residual phase, code and presence calibration. [FT4/FT8
coherent block comparisons, Table 5](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf)

## Blind qualification

| Stratum | Evidence to retain |
| --- | --- |
| Noiseless and seeded strong AWGN | Unknown starts measured in seconds, off-grid fractional samples, independent phase, both frequency and sampling error signs, variable ordinal within the supported public rule, returned timing/ordinal errors, and exact DATA plus quiet closure. Include Helper off and independently varied Helper lead. Check arbitrary input chunks when a continuous receiver entry point is available. |
| Held-out channel | Moderately and more strongly spread/delayed paths, unequal tap cases where supported, nonzero clock and carrier timeseries, cover off and on, and the first measurement following a gap. Include failed acquisition and the paired configured-calendar result. |
| Confusers and unavailable input | Whole-record ambient noise, an unrelated tone within either pilot range, an unrelated pair with the expected spacing but ambiguous timing, a foreign timing mark or ordinal, Helper without DATA, a genuine DATA tail, Helper persisting into quiet DATA slots, dropout, ongoing transmission at EOF and a second later burst. Differentiate an optional Helper frequency proposal from DATA schedule lock, and both from wrong DATA admission. |
| Search and service | Note the public observation length, available channels and clock/rate range, states tried, retries, lock latency, wrong/duplicate bits, close state, useful work time and peak live memory on the same stream. Failures and held-out thresholds are part of the result. |

Take a maximum over the actual permitted scan of each calibration record
if the detector uses that rule. The strict maximum of `M` independent and
exchangeable no-transmission observation scores gives a marginal new-record
exceedance probability of at most `1/(M+1)`, before conditioning on the
realized threshold. For independent and identically distributed continuous
scores, the probability that the realized threshold has true conditional
exceedance greater than `p` is `(1−p)^M`. For example 299 calibration
records give at least 95% confidence of at most 1% exceedance under this
rule. Whole records include all tried times, frequencies,
ordinals, candidate confirmations and reacquisition attempts. Use separate
new full-horizon holdouts for reported false acquisitions. Zero events in
32 such records has a one-sided exact 95% upper probability of about
8.94%, which leaves much rarer and longer-horizon failures unqualified.
The same-record rule also avoids pretending that thousands of overlapping
spectral or timing windows are independent tests. Background interference
and missing-input cases still need their own controls. [Baron and Malov's
transient detection study, 2023](https://pmc.ncbi.nlm.nih.gov/articles/PMC10557625/)
· [Prior receiver presence calibration](fsk-presence-calibration.md)

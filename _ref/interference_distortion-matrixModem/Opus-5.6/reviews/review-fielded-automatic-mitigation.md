# Fields that remove unknown interference automatically: what they learned

27 December 2026 · evidence review · research only, no modem code, interface
or planner value is changed

**Scope.** Radio astronomy flagging, the search for extraterrestrial
intelligence (SETI), pulsar surveys, gravitational-wave detectors,
ambient-noise seismology, amateur weak-signal software, and in brief
satellite navigation receivers, brain recordings and sonar. For each: what
decides that something is interference, how the wanted signal is protected,
and how success is tested. The final options belong to a later note.

**Labels.** `[measured]`, `[derived]`, `[modelled]`, `[standard]`,
`[documentation]`, `[operator report]`, `[proven]`, `[bound]`,
`[simulated]`, `[review inference]`, `[from memory, unverified]`. Arithmetic
of this review is in
[the script](scripts/review-fielded-automatic-mitigation.py) and
[its output](scripts/review-fielded-automatic-mitigation.out.txt). It is
theoretical and is not a modem measurement. Source numbers such as [S5]
refer to section 12, which also says how each source was read.

## 1. Findings

1. **No field examined here found one filter that removes everything.** Every
   mature system uses several stages, each aimed at one structure, and keeps
   a consistency test after the search. The ITU report and Baan's review say
   this directly [S13, S14]. An all-purpose *front end* is realistic. An
   all-purpose *single operation* is not supported by this evidence
   `[review inference]`.
2. **The best discriminator is a property the wanted signal cannot have, not
   strength.** Examples are zero dispersion for pulsars, zero drift and
   presence off-source for SETI, and power concentrated in one part of the
   template for gravitational waves. For the hopped modem the equivalent is
   *staying on one frequency longer than one tone*. That property fails for
   the long-hold profiles, exactly as the brief warns `[review inference]`.
3. **Look for steady lines in the frame where the interferer is steady.**
   Continuous gravitational-wave searches search for artifacts with the
   Doppler correction switched off [S25]. For a retuned satellite receiver
   this means the fixed receiver or ground frequency, before Doppler
   correction `[review inference]`.
4. **Automatic flagging is cheap in clean data and expensive in bad data.**
   Typical figures are 0.5 to 0.6 % false flags at LOFAR `[measured]` [S4],
   0.5 to 5 % of voltage samples replaced at the upgraded GMRT, by band,
   `[measured]` [S9], 5.75 % of the time-frequency plane masked at Arecibo
   `[measured]` [S19] and about 20 % of bandwidth lost at CHIME `[measured]`
   [S11]. One LOFAR station next to an electric fence lost 40 % [S2].
5. **Robust statistics have a hard limit near half contamination.** Median
   and interquartile methods assume that at least half of the reference cells
   are clean. The authors of IQRM saw that assumption fail in real data [S8].
6. **Spectral kurtosis is the wrong primary test for this signal.** It cannot
   see a constant-amplitude tone present for half of the accumulation, at any
   strength `[derived]` [S6, S7]. It also flags a *strong wanted hopped tone*
   in the same direction as intermittent interference (section 3.3).
7. **Whitening and blanking interfere with one another.** A strong line hides
   pulses from a blanker, and blanking a strong line spreads it. Blanked
   holes also spread lines through a whitening filter. Three independent
   fields solved this by separating the lines *before* the blanker decides,
   and by filling the hole rather than zeroing it [S23, S26, S30].
8. **Any filter changes the wanted signal, so the detector should know the
   filter.** The zero-dispersion filter reaches its best sensitivity only
   when the same response is applied to the search template [S10].
9. **Local rescaling of the final statistic is a strong and cheap
   complement.** Dividing each matched-filter score by its locally measured
   spread increased LIGO's searched volume by at least 15 % `[measured]`
   [S23]. It is one number per score stream, not a filter.
10. **Apparent improvement is a trap.** Two amateur tests found that receiver
    noise reduction raised the reported signal-to-noise ratio while the true
    decoding threshold did not move `[operator report]` [S33].
    Only injections into real recordings, and off-source controls, settled
    such questions in every field.
11. **Low precision has been handled before.** Linrad split strong and weak
    signals so that the weak path could run in 16-bit integers. Setting the
    level badly then degraded the weak signal, and 6 dB less attenuation gave
    nearly all of it back `[operator report]` [S29].

## 2. Radio astronomy: flagging in the time-frequency plane

### 2.1 What the phenomenon looks like there

Interference is sorted by shape. Broadband pulses come from sparks, fences
and power lines. Narrow lines come from transmitters and local electronics.
At the GMRT, power-line sparking arrives as bunches of impulses, usually
every 10 ms on a 50 Hz grid, 10 to 20 dB above system noise, stronger in
wind and damp conditions `[measured]` [S9b]. At LOFAR, detected interference
occupied 1.8 % of the 30 to 78 MHz set and 3.2 % of the 115 to 163 MHz set at
0.76 kHz and 1 s resolution `[measured]` [S4].

### 2.2 SumThreshold and AOFlagger

**Decision rule.** The wanted sky is assumed smooth in time and frequency.
The program fits a smooth surface, subtracts it and tests the residual. A run
of M neighbouring samples is flagged when its average exceeds a threshold
that falls as M grows. The fit and test repeat, starting with only the
strongest interference and becoming more sensitive [S1, S2]. A run of
moderately high samples can therefore be found although no single sample
stands out.

| Result | Value | Conditions |
|---|---|---|
| Recognition and false alarms | about 95 % and 0.1 % | simple simulated cases `[simulated]` [S1] |
| Baseline alternative (singular value decomposition) | 71.0 % and 0.6 %, against 99.4 % and 0 % | one simulated test set `[simulated]` [S1] |
| False flags on apparently clean data | 0.5 and 0.6 % | two baselines, 50 min, four polarisation products, at 55 MHz `[measured]` [S4] |
| Same rate in simulation, one product | 0.15 % | `[simulated]` [S4] |
| Cost | about 300 floating-point operations per sample | full pipeline, estimate `[derived]` [S2] |

**Extending the flags.** The scale-invariant rank operator flags any interval
in which at least a fraction 1 − η of samples is already flagged. In a test
with a feature of varying strength, detection alone removed 91.3 % of the
interference power with 0.38 % false flags. The operator reached 100 % with
1.36 % at η = 0.48, and ordinary dilation needed 46 % false flags for the
same result `[simulated]` [S3]. LOFAR used η = 0.2. The cost is linear in the
number of samples and was 1.3 % of the pipeline time `[measured]` [S3].

**Where it fails.**

- An interferer with a smooth time-frequency profile is mistaken for sky and
  kept [S2].
- With intermittent transmitters the rank operator could in theory reach
  40 % false flags at η = 0.2 `[derived]` [S3].
- A changing noise level changes the false-flag rate. Dividing by an accurate
  spread estimate first, then flagging again, lowered total flags from 2.24
  to 1.77 % `[measured]` [S4]. This is a two-pass process.
- Lower resolution raises false flags roughly in proportion [S4].

**Consequence here** `[review inference]`. The protection depends on *wanted
equals smooth*. A wanted FSK tone is the opposite: a short bright line
segment. Direct use of SumThreshold on looks would flag strong wanted tones.
The transferable part is the combination of run length and level. A run much
longer than one tone in one bin is not wanted in the hopped profiles.

### 2.3 Median absolute deviation on the voltage

The GMRT system works on 8-bit samples before any transform. It estimates the
median and the median absolute deviation (MAD) of a block, and replaces
samples beyond a multiple (3σ in the tests) with digital noise, a constant or
zeros [S9, S9b].

- Improvement: up to 7.7 dB in one spectral channel during a burst, a factor
  of four in signal-to-noise ratio for one bright pulsar, and power-line
  harmonics at 100 and 200 Hz reduced by two and four times `[measured]`
  [S9].
- Samples replaced: under 5, 3, 1 and 0.5 % in four bands `[measured]` [S9].
- Side effect: the wanted correlation fell in the worst band, where most
  samples were replaced. In two better bands the effect stayed below 2.5 %
  `[measured]` [S9].
- It targets broadband pulses. Narrow lines need another stage [S9b].

A 3σ limit on clean real Gaussian samples deletes 0.27 % of them `[derived]`,
a cost of about 0.01 dB. A two-stage successor (voltage MAD, then block-wise
narrowband rejection) cut false triggers by 98 % and raised median pulse
signal-to-noise ratio 2.7 times in one observation `[measured]` [S12]. It
rejected its own parameters as universal for other telescopes.

### 2.4 Fast channel masks: IQRM

IQRM computes one contamination measure per channel, such as the standard
deviation, for each block of roughly one second. It compares every channel
with neighbours at several distances and flags those that exceed them by a
robust margin based on the interquartile range. Differences between
neighbours cancel a sloping band shape [S8].

- Average three times more pulses from four known pulsars than with a fixed
  mask `[measured]`, one telescope [S8].
- About 100 times faster than real time on one server processor core, at one
  telescope's data rate `[measured]` [S8].
- It masks *less* than needed when more than half of the channels are bad.
- The right input statistic depended on the receiver. At one telescope,
  strong bursts *reduced* the recorded dynamic range through amplifier
  limits, so standard deviation misled and autocorrelation was used [S8].

The last point transfers directly. A receiver with automatic gain control,
limiting or a 4-bit audio codec can make interference look like *lower*
variance `[review inference]`.

### 2.5 CHIME/FRB: a real-time search fed by an automatic mask

This is the closest match to "cheap filter before an expensive search".
More than 100 operations alternate clipping (5σ, along time and frequency,
with internal repeats at 3 to 5σ) with polynomial and spline detrending
[S11].

- False events fell from about 100,000 to a few per day, counting later
  classifiers as well `[measured]` [S11]. The paper is not entirely explicit
  about how much of this is the mask alone.
- About 20 % of the bandwidth is lost `[measured]` [S11].
- Unusual "storms" escaped the whole chain and gave about one million false
  events in a day `[measured]` [S11].
- Detrenders that *build* the mask do not alter the data passed on. The mask
  is then applied and one detrending is done [S11].
- Residual ripples from an unmasked narrow line can themselves create false
  events [S11].
- Tighter clipping (below 3σ) would cut false events further but bias the
  search against *bright* wanted bursts [S11].
- The authors say their set of operations is probably not optimal, and
  measure the selection effect by injecting synthetic signals in real time
  [S11].

### 2.6 Zero-dispersion filter: remove what the signal cannot be

A pulsar pulse sweeps in frequency, local interference does not. Subtracting
the mean over all channels at each instant removes the latter without a
threshold [S10]. Four new pulsars were found in already searched data
`[measured]` [S10].

- It distorts the wanted pulse predictably. It acts as a high-pass filter
  with a cut near 500/DM hertz for that survey (5 Hz at DM 100) `[derived]`
  [S10].
- Best sensitivity needs the filter's response applied to the template too.
  The authors skipped this in their periodicity search because of cost [S10].
- It fails when the wanted signal is nearly undispersed: at 6.3 GHz the cut
  would be about 230 Hz and hide all but millisecond pulsars `[derived]`
  [S10].
- Arecibo's version weights by the band shape, and lost some significance for
  a pulsar at DM 11 `[measured]` [S19].

The receiver already does something similar: it centres each energy row on
its own mean. The lesson is that the subtraction must be included in the
expected response of a tone and not treated as free `[review inference]`.

### 2.7 Machine-learning flaggers

- A U-Net trained on simulated data reached a best F1 score of about 0.85
  against about 0.75 for one SumThreshold implementation `[simulated]` [S15].
- A later study reports that supervised networks trained on AOFlagger masks
  overfit those masks. Its own method trains on interference-free patches and
  gained 4 % in two accuracy measures on LOFAR data at the cost of more
  missed interference `[measured]` [S16].

Neither paper tests on audio-band FSK. Both depend on labelled or
known-clean data. They do not show that a network is a safe first stage here.

### 2.8 What the reviews recommend

Remove interference as early and at as high a time and frequency resolution
as possible [S14]. Subtraction or cancellation can only reach about the noise
level, because it is limited by how well the interferer can be estimated.
Weaker residues can only be handled after integration [S14]. Mitigation is
generally nonlinear, changes the statistics seen by the next stage, and its
harm to the data (both sources call it toxicity) must be judged together with
the data lost [S13, S14]. Effects of successive stages do not simply add
[S14].

For blanking, the ITU report notes that echoes too weak to detect can still
do harm, so blanking intervals of 10 to 100 times the radar pulse length are
typically needed `[documentation]` [S13]. It gives a template-subtraction
result of about 16 dB on radar pulses and 12 dB on analogue television, far
short of the 20 dB and more achieved when the interferer's code is known
`[documentation]` [S13].

## 3. Spectral kurtosis in detail

### 3.1 The test

For each channel, accumulate power and squared power over M spectra. For
Gaussian noise the estimator has mean 1 and standard deviation about 2/√M
`[proven]` [S5, S6]. The distribution is skewed, so symmetric limits are
wrong for small M [S5]. CHIME spends about 0.7 % of its correlator computing
on it, and flags 16 to 18 % of its band at 5σ over a day `[measured]` [S17].

### 3.2 The blind spot

For a coherent tone of in-channel signal-to-noise ratio ρ present for a
fraction δ of the time, the large-M mean is [S6]

`SK = 1 + δ ρ² (1 − 2δ) / (1 + δρ)²`

It is exactly 1 at δ = 0.5 for every ρ `[derived]`. A steady line gives a
value below 1, a short burst above 1. For *Gaussian* transients the same
paper finds no such crossing: the estimator stays above 1 for all
intermediate duty cycles and peaks at δ = 1/(2 + ρ) `[derived]` [S6]. So the
blind spot belongs to constant-envelope signals, a point summaries often
lose.

Simulations agree. Phase-keyed signals at 50 % duty were poorly flagged.
Signals with power changes inside the channel, including *binary FSK*, were
poorly flagged at higher intrinsic duty `[simulated]` [S7]. Combining
neighbouring cells ("multi-scale") recovered more than 90 % when the combined
width exceeded that of the interferer. A conference version reports up to
2.9 % false flags for a four-channel shape against 0.3 % for the plain test
[S7b]. The journal version found no clean data flagged when *no* interference
was present, and warns of overflagging when the shape is wider than the
interferer [S7].

### 3.3 Why it is unsafe as the primary test here

`[derived]`, [script table 1](scripts/review-fielded-automatic-mitigation.out.txt),
independent looks, large M:

| Case | In-bin SNR | Mean SK | Looks for a 3σ departure |
|---|---:|---:|---:|
| Steady line | 10 dB | 0.17 | 53 |
| Steady line | 0 dB | 0.75 | 576 |
| Tone on half of the time | any | 1.00 | never |
| Line sliding through, on 1/8 | 10 dB | 2.85 | about 10 |
| Wanted hop, 1 of 32 positions | 10 dB | 2.70 | about 13 |
| Wanted hop, 1 of 32 positions | 0 dB | 1.03 | 47,000 |

Two consequences `[review inference]`:

- Weak wanted tones are safe. *Strong* wanted tones look like intermittent
  interference. A two-sided test would excise a good signal.
- A line that slides because the receiver is retuned moves from the "steady"
  side towards the "burst" side and can pass through the blind spot.

A *one-sided* use, flagging only values well below 1, would target steady
lines and spare hopped tones. It still fails on sliding lines and would
delete long-hold tones.

## 4. SETI: a narrowband signal wanted among narrowband interference

### 4.1 What decides

This is the nearest analogue in signal shape. Neither narrowness nor
strength can decide, because the target has both. Three other tests are used:

1. **Position.** A real source appears only when the telescope points at it.
   Five minutes on, five minutes off, three times [S20, S21].
2. **Drift.** A source on another body should drift through Doppler
   acceleration. Zero drift means it is fixed to the ground.
3. **Persistence and statistics over years** for bands and periods [S18].

Measured scale of the problem:

| Survey | Detections | After automatic rules |
|---|---:|---|
| Breakthrough Listen 1.1 to 1.9 GHz, 692 stars | almost 29 million | 11 events, all judged interference `[measured]` [S20] |
| 1,327 stars, L band | 37 million, of which 21.9 million at zero drift | on-off rule, then inspection by eye `[measured]` [S21] |
| UCLA, 31 stars | about 26 million | 99.84 % rejected automatically `[measured]` [S22] |
| UCLA, 2020 to 2023 data | 41.2 million | 99.43 % rejected `[measured]` [S22b] |

At L band, non-zero drifts leaned strongly negative (13.9 against 1.4
million), as expected for satellites passing overhead `[measured]` [S21].
Zero drift therefore catches ground sources but not satellites.

### 4.2 What injections revealed

The UCLA group injected 10,000 drifting tones into raw voltages. Their own
pipeline recovered 94.0 %, or 98.7 % outside dense interference. A process
imitating a widely used rival recovered 5.7 % `[measured]` [S22b]. The cause
was not flagging. Power was summed incoherently over 51 spectra, so a
drifting tone smeared over several channels. Almost all recovered signals had
drifts within ±1 Hz/s [S22b]. A team using the
rival pipeline also reports that its efficiency falls as one over the number
of channels crossed `[simulated]` [S24].

The general lesson: a pipeline can look healthy for years on interference it
rejects while missing most of its target `[review inference]`.

### 4.3 Noise estimation by trimming

The Breakthrough Listen program estimates its noise after dropping the
brightest and dimmest 5 % of values, applied per 2.9 MHz block [S20, S24].
The group found that trimming rules disagree. Repeated 3σ clipping
overestimated the spread of un-averaged data, so injected signals came out
stronger than requested `[measured]` [S24]. An *estimator* mismatch then
looks like a sensitivity change.

### 4.4 SETI@home

- The client first removes spectral structure wider than 2 kHz [S18b]. The
  authors accept that this also removes any wanted signal wider than 2 kHz or
  shorter than 0.5 ms.
- Radar pulses were replaced with noise *shaped to the receiver's spectrum*,
  using a synchronised blanker or correlation with five known radar patterns.
  Loss of sensitivity was about 2.5 % `[measured]` [S18b].
- Interference removal used four tests: persistent frequency zones, presence
  in several beams, low drift and drifting groups. They removed 17.5 % of
  real spikes and 11.4 % of injected test spikes `[measured]` [S18].
- The team *tuned the filters against the injected loss*, keeping it near or
  below 10 % [S18]. That is a design rule: set a budget for damage to the
  wanted signal first.

## 5. Pulsar surveys: zap lists and red-noise whitening

**Zap lists.** Periodic interference is listed by frequency and replaced by
the average of nearby bins before the search. At Arecibo the median spectrum
fraction occupied was 2.9 % (0 to 10 Hz), 5.1 % (10 to 100 Hz) and 0.5 %
(100 to 1000 Hz) `[measured]` [S19]. The list was recomputed for each day,
from medians over many observations, because lines moved within months or
days. On-site electronics caused one long rise and were then switched off.

Two deliberate limits protect the wanted signal [S19]:

- never more than 3 % per frequency decade and 1 % overall;
- brightest first, and leave the rest for later classifiers.

The reason given is that a good later test makes some leftover interference
cheaper than wide holes. Earlier pulsar work also warned that zapping a few
percent of the spectrum risks deleting a pulsar whose harmonic coincides
[S10].

**Whitening.** The local median of the power spectrum, divided by ln 2 to
convert it to a mean for exponential noise, sets the scale. Blocks grow from
6 bins at the lowest frequency to about 40 bins at 6 Hz, then 100 bins
[S19]. The source text says "multiplied by log 2"; the median of an
exponential variable is ln 2 times its mean, so the conversion must be a
division `[derived]`.

**What whitening cannot restore.** Injected pulsars showed sensitivity loss
growing to about ten times for periods above 4 s, mostly from red noise.
About 35 ± 3 % of otherwise detectable pulsars are missed `[measured]`
[S19]. Whitening corrected the *false-alarm rate*. It did not recover the
signal-to-noise ratio lost to coloured noise.

## 6. Gravitational-wave detectors: a matched filter in bad noise

### 6.1 Whitening and its limits

Data are divided by an estimate of the noise spectrum, so loud frequencies
count less [S27]. For Gaussian stationary noise this is optimal `[proven]`.
Three practical results matter:

- **Statistical error.** With N segments in the spectrum estimate the
  fractional loss of squared signal-to-noise ratio is about 0.5/N
  `[derived]` [S23]. N = 25 costs 2 %.
- **Drift.** The variance of matched-filter output differed from expected by
  8 to 9 % (standard deviation) over a run, against 2 % measurement error
  `[measured]` [S23]. Correcting each score by the running local variance
  over about 15 s gained at least 15 % in volume `[measured]` [S23].
- **Why small errors matter in a large search.** For a Gaussian score a 10 %
  scale error multiplies false alarms 25 times at a 6σ cutoff and 77 times at
  7σ `[derived]` (script table 7). The modem's score is not Gaussian, so
  these factors are only indicative.

The running variance must itself be protected from loud events and from real
signals [S23].

### 6.2 Loud transients: gate, then fill

PyCBC whitens, marks samples above a threshold, and multiplies the original
data by a window that falls smoothly to zero. Without this, a loud transient
rings through the filter. With gating plus a consistency test, most false
triggers within ±8 s vanished in the published example `[measured]` [S26].
The whole new analysis, of which gating is only a part, gave 30 % more
sensitive volume for neutron-star pairs [S26].

Later work showed that smooth zeroing is not harmless when strong lines are
present. Lines that are narrower than the inverse of the hole leak power into
neighbouring seconds and frequencies, sometimes doing more harm than the
transient [S23]. In one example the spread stayed above 1.1 for about 2 s on
each side of the gate, and in another leakage near 500 Hz affected 5 s on
either side `[measured]` [S23].

The remedy is to fill the hole with values chosen so that the *twice whitened*
data are exactly zero there. Samples inside the hole then have no influence
on any score `[proven]` for the assumed noise spectrum [S23]. The cost is a
linear solution per hole. A receiver that sums energies in short looks can
instead drop or down-weight whole looks, which avoids leakage at the price of
coarser cuts `[review inference]`.

### 6.3 Lines

- Lines and combs (evenly spaced teeth with an offset) come from mains,
  digital electronics and clocks. Weak ones appear only after averaging days
  or weeks [S28]. Even spacing identifies a *source*, which a single line
  cannot.
- A line found in the data alone is **not** considered safe for a veto,
  because a real source could look the same. It must also be tied to a known
  comb, an auxiliary sensor or a known cause [S28].
- Simple known-line vetoes are costly. Published searches lost 24 % of the
  band in one case and about 30 % of the parameter space in another
  `[measured]`, cited in [S31].
- **A better statistic beat a better filter.** Adding an explicit "line in one
  detector only" hypothesis kept full sensitivity in Gaussian noise. With
  lines it needed up to about half the signal amplitude of the usual veto
  `[simulated, and injected into real data]` [S31].
- With a witness sensor the line can be subtracted. Subtraction improved
  sensitivity to a broad class of signals by 30 % in the second observing run
  `[measured]` [S32]. Slow modulation leaves sidebands around the mains line
  that linear subtraction does not remove [S32b]. The modem has no witness
  channel.
- Lines whose frequency wanders should not be handled by vetoing their whole
  range. One method builds a histogram of detections by frequency *without
  any Doppler correction* and removes bins beyond a robust threshold. Another
  runs the search itself without Doppler correction and looks for near-zero
  drift [S25].

### 6.4 Signal-consistency test

The template is split into p parts that should contribute equal power. A
statistic measures how unequal the observed parts are. A real signal passes,
a loud artifact confined to one part fails [S34]. The score is then lowered
in proportion [S26]. Allen states that the method works well only for
broadband signals [S34].

A hopped word is spread over many tones and several copies, so an equivalent
split over *tones* is possible. A line that crosses a few tones would supply
a few very large terms and a true signal many similar ones. A bounded energy
per tone has a comparable effect at no extra test cost `[review inference]`.
Fading also makes the parts unequal, so a test tuned without fading would
reject real signals.

### 6.5 Background measured, not assumed

False-alarm rates are found by shifting one detector's triggers in time by
more than any real delay, so that every remaining coincidence is accidental
[S26, S35]. The noise keeps all its real defects.

A single receiver cannot do this. The modem has an equivalent: **score the
same recording against schedules that were not transmitted**. Every wrong key
or wrong ordinal is an off-source control containing the real interference
and the real filter `[review inference]`. SETI's off-pointing and this test
play the same role.

## 7. Ambient-noise seismology: strong normalisation of weak coherent signals

A weak coherent wave is recovered by correlating months of noise between two
stations. Earthquakes and one persistent 26 s line are the interference.

| Time-domain method | Reported outcome (year-long, 20 to 100 s period) |
|---|---|
| None, clipping at daily RMS, or 30 min event deletion | noisy correlations `[measured]` [S36] |
| One-bit (sign only) | high signal-to-noise ratio [S36] |
| Running absolute mean | slightly better than one-bit at all five periods tested, 15 stations [S36] |
| Iterative water level | usable, clearly weaker than running mean [S36] |

- The running mean's window worked best near half the longest period of
  interest, and the length could vary considerably [S36].
- A running mean lowers a wide interval around a narrow glitch. One-bit does
  not [S36].
- Weights computed on the *raw* record missed small earthquakes. Weights
  computed on data filtered to the *interferer's* band, then applied to the
  raw record, removed them `[measured]` [S36]. The detector band and the
  signal band need not be the same.
- Order matters because the steps are nonlinear. The published order is
  band-pass, time normalisation, then spectral whitening [S36].
- Whitening was preferred over a band-reject filter for the 26 s line when it
  sufficed, because the notch disturbed later automatic measurement [S36].

**Whitening can amplify a line.** Groos and Ritter found the reverse effect.
A persistent single-frequency source too weak to notice in the raw record
was *amplified* in the stacked result by whitening of short windows. The
effect grew as windows shortened, and they advise at least 12 hours for a
26 s line on continental paths `[measured]` [S37]. A window of a few cycles
cannot resolve the line, so whitening cannot suppress it, while coherent
stacking keeps adding it. The modem's 16 or 32 ms looks have the same
limitation: a line narrower than the look's resolution must be suppressed
using memory over *many* looks `[review inference]`.

**One-bit theory.** For stationary Gaussian noise the one-bit and raw
correlations are linked by a simple invertible relation. A later paper
extends it to many non-stationary and non-Gaussian cases and finds one-bit at
least as good as spectral whitening in a limited range [S38]. This supports
coarse amplitude, *once the interference no longer dominates each sample*.
A steady carrier stronger than the wanted signal captures the sign of every
sample `[review inference]`.

## 8. Amateur weak-signal software

### 8.1 Linrad: the most relevant complete design

The author's pages describe an automatic front end for weak narrow signals,
moonbounce first, in the presence of strong carriers and power-line pulses
[S29, S30, S30b, S30c].

**Order of operations.**

1. A first transform with a high-order sine window finds strong narrow
   signals in an averaged spectrum. Averages over about 15 ms and 0.5 s run
   in parallel in one example.
2. Those bins, *except the user's own passband*, are routed around the
   blanker. They are not deleted.
3. The remaining wideband "weak" signal goes to a pulse subtractor (the
   "smart" blanker), which fits the known impulse response of the receiver,
   and then to a zeroing ("dumb") blanker.
4. The two parts are added again, then transformed at high resolution. A
   second search for strong lines uses this cleaner spectrum.

**Reported numbers** `[operator report]`, one author, mostly synthetic pulses:

| Case | Result |
|---|---|
| Pulses at 800 Hz lifting the floor by 42 dB | zeroing reduced pulses by about 39 or 40 dB |
| Cost of zeroing 15 to 18 % of samples | floor 2 to 3 dB above the original, total loss about 3 to 4 dB |
| Pulse subtraction alone | about 30 dB reduction |
| Both together | only 4 to 6 % of samples cleared, original ratio nearly restored |
| Real power-line noise, 25 dB rise | floor close to the level without the noise |
| Threshold set too low | 47 % of samples cleared while the display still looked good |

**Published failure modes.** These are the most valuable part.

- Without the line separation, each blanked pulse *keys* every strong signal
  and spreads it as clicks.
- With the blanker threshold too low, two strong signals together reach it
  and produce intermodulation.
- With the line threshold too low, part of the noise floor is treated as
  signal and is no longer blanked. The clicks then keep those bins above the
  threshold, so **an excluded frequency stays excluded**. This is a latch.
  Any automatic detector whose own artifacts feed its reference can do this.
- While pulses raise the floor by 25 dB, only lines 25 dB stronger can be
  found in the first spectrum. Hence the second search after blanking.
- Bandwidth: 20 kHz or more was needed to resolve one power-line pulse train.
  At 5 kHz, blanking would cost about 50 % of the signal.

That last item matters here. Audio from a sideband receiver has about
3 kHz, so pulses arrive already stretched to roughly 0.3 ms or longer
`[derived]`, and after automatic gain control. Separate pulses are visible
only when they are further apart than this.

**Integer arithmetic.** The 16-bit path was about three times faster than
floating point. It worked because strong signals were removed or attenuated
first. The costs reported were 12 dB of attenuation next to strong signals
and rounding spurs that floating point did not show. A level setting that was
too low degraded the weak signal, and 6 dB more level nearly restored it
[S29, S30]. The issue was *scaling after separation*, not integers as such.

**Phase-locked spur removal.** Linrad can also track each spur with a loop
and subtract it, up to 1000 spurs in the example. It leaves signals much
wider than the loop bandwidth alone. A 0.2 s time constant gives a notch of
about 5 Hz and would remove steady carriers used for Morse. Many real spurs
were not stable enough for notches below a few hertz [S30d]. For hopped tones
of 31 or 62 Hz width such a notch is narrow. For long holds it is fatal
`[review inference]`.

### 8.2 WSJT-X

- **Blanker.** Zeroes a chosen percentage of the *largest samples*, found
  from a histogram. The guide suggests 0 to 10 % [S39]. An earlier LF/MF
  guide suggests 5 to 15 % in summer [S40]. The percentage is a *quota*, so
  it deletes samples from quiet data as well `[derived from the source code]`
  [S41].
- **Trying several settings.** A negative value makes the decoder try 0, 5,
  10, 15 and 20 %, or 0 to 20 % in steps of 2, but only near the selected
  frequency because of cost [S39]. Blanking level is treated as another
  hypothesis, protected by the final code check. For the modem, each extra
  setting multiplies the blind search and its false alarms.
- **Baseline.** Flattening divides the band into ten segments, takes the
  lowest 10 % of points in each and fits a fourth-degree polynomial in
  decibels [S41]. It removes slopes but **not lines**, and the guide warns
  that a steep filter edge inside the band breaks it [S39].
- **Noise level.** The WSPR decoder uses the 30th percentile, FT8
  synchronisation the 40th [S41]. Low percentiles tolerate more occupied
  bins. With 30 % of cells taken by strong interference, the 10th, 30th and
  50th percentiles are biased upward by 1.7, 2.0 and 2.6 dB, and a mean with
  interference 20 dB above noise by 15 dB `[derived]` (script table 2).
- **Subtraction.** After a decode, the known waveform is rebuilt, its slowly
  varying gain estimated, and it is subtracted. Two or three signals at
  nearly the same frequency can then be decoded [S42]. This applies to
  decodable signals of the same kind only.

No source found here measures the blanker's gain in decibels on LF or MF.

### 8.3 Receiver "noise reduction" is not a gain

Atkins and DL3WDG separately tested recordings with and without the radio's
noise reduction by adding noise until decoding failed. The threshold did not
move, although reported signal-to-noise ratio improved, sometimes by many
decibels `[operator report]` [S33]. The method costs nothing: add known noise
to a recording and find the failure point.

### 8.4 VLF practice

Below 9 kHz the interference is mains hum with hundreds of harmonics plus
lightning impulses. The standard chain in Nicholson's vlfrx-tools is

1. a hum filter that tracks the changing mains frequency;
2. a band-pass about **3 kHz wide** around an 8,270 Hz signal;
3. an impulse blanker;
4. mixing, narrow filtering and decoding [S43, S44].

The wide band before blanking is deliberate. The operator chose the blanker
setting that gave the *lowest noise floor* [S43]. Spectrum Lab's documented
receiver likewise puts the blanker first, at the highest sample rate, before
any decimation [S45].

Nicholson credited the developed blanker with *eventually* 20 dB in
signal-to-noise ratio for very weak narrowband signals `[operator report]`,
second-hand from a memorial slide, with no conditions [S44]. It should not be
used as a design figure. The documentation site did not respond during this
review.

"Lowest noise floor" is an unsafe target in general. Over-blanking lowers the
floor and the signal together, as Linrad's 47 % case shows. Maximising the
ratio of an *injected* signal to noise avoids this `[review inference]`.

## 9. Other fields, briefly

**Satellite navigation.** Robust receivers replace deletion by a bounded
response: samples (or spectrum bins) keep their phase while amplitude is
limited. For Huber's rule the loss on clean data runs from 0 dB at a high
limit to **1.05 dB** when amplitude is discarded entirely `[derived]`, and
simulation agreed [S46]. The figure holds for a weak signal in complex
Gaussian noise that is then summed *coherently*. The modem sums energies, so
its loss would have to be derived separately `[review inference]`.
Applied to frequency bins, it handled a fixed carrier and a sweeping one with
nearly constant performance. An adaptive notch tracked the carrier only above
about 5 dB jammer-to-noise ratio and could not follow the sweep
`[simulated]` [S46]. Frequency-domain
limiting beat time-domain limiting for a swept jammer in a chamber test
`[measured]` [S46].

This is the most attractive alternative to excision: no list, no hard
decision, and a cost on clean data that can be calculated
`[review inference]`. The proof assumes the
wanted signal is far below the noise in the limited cell. A strong hopped
tone would be compressed, not deleted.

**Brain recordings.** Zapline-plus removes mains lines from multichannel
data in time chunks, re-measuring the frequency in each. It then *checks its
own output*: a remaining peak means too weak, a dip below the surrounding
spectrum means too strong. It adjusts and repeats, and "too strong" always
wins `[documentation]` [S47]. The spatial part needs many sensors. The
self-check does not.

**Sonar.** Split-window and ordered-statistic normalisers estimate the
background from both sides of the tested cell. The search returned only
second-hand figures, such as 1 to 3 dB loss for ordered statistics in uniform
noise. No sonar source was opened.

## 10. Order of operations

### 10.1 Evidence

| Order | Works because | Fails when |
|---|---|---|
| Wideband blanking, then narrow filter | pulses are short only in a wide band. Used at GMRT, in VLF chains, by SETI@home [S9b, S43, S18b] | a strong line sets the amplitude statistics, or is keyed by the blanking [S30] |
| Line separation, then blanking | the blanker sees only noise and pulses. Used by Linrad and, in effect, by PyCBC, which detects pulses on whitened data [S26, S30] | pulses raise the spectrum so that lines are hidden, or a pulse inside the transform is mistaken for many lines [S30c] |
| Zeroing, then whitening | simple | lines leak out of the hole for the length of the whitening filter [S23] |
| Whitening, then stacking | equalises the band | a persistent line unresolved by the window is amplified [S37] |
| Doppler correction, then line removal | natural position in a receiver | a fixed line now slides, and its evidence is spread over many bins [S25] |

### 10.2 The common solution

`[review inference]` from sections 2.2, 2.5, 6 and 8.1:

1. Estimate lines from a long, robust record in the receiver's own frame.
2. Use that estimate only to *decide* where pulses are.
3. Remove or fill pulses in the original wide band.
4. Re-estimate the lines on the cleaner data and suppress them.
5. Leave the final score to be scaled by its local spread.

Two passes occur in LOFAR (spread, then flags), Linrad (first and second
spectrum) and CHIME (six clipping
rounds on each side of detrending). No source proves that such iteration
converges to the best answer. CHIME calls its own order empirical, and Linrad
documents a stable *wrong* state.

### 10.3 Simultaneous cases where both orders fail

- Pulses more frequent than the inverse bandwidth: no clean samples remain
  between them. Linrad's 5 kHz example applies.
- Lines filling more than half of the reference cells: robust estimates
  break.
- Interference with neither long persistence nor short duration: sliding
  lines, chirps and keyed carriers of about the tone length. These share the
  time-frequency shape of a wanted tone. Only the schedule separates them.

## 11. What the evidence favours or rules out here

All items are `[review inference]` with the conditions given. They are inputs
to a later options note, not a design.

**Favoured**

1. Decide on *persistence in the receiver frame*, longer than one tone, for
   the hopped profiles. Give long-hold profiles a different rule, or none.
2. Use a robust spectral reference (median or lower percentile) over many
   tone lengths. A mean-power reference that contains the wanted tone also
   suppresses it. With a 0.32 s tone in a 1.94 s reference the loss is 0.7 dB
   for a tone at 0 dB in its bin and 4.2 dB at 10 dB. With a 1.28 s tone it
   is 2.2 and 8.8 dB `[derived]` (script table 3). The field replay's
   reference had about this length and averaged magnitude rather than power,
   so its numbers differ.
3. Prefer attenuation or bounded amplitude to deletion where the cost is
   similar. Excising 1 of 32 positions costs a hopped word about 3 % of its
   tones, near 0.07 dB if they are treated as erased. Six positions cost
   about 0.45 dB `[derived]` (script table 5). Narrow excision is cheap for
   hopping. It is not cheap if the holes are scored as *quiet*.
4. Carry a mask or weight with the data. Every large search does. Quiet-slot
   scoring needs to know how much was removed.
5. Set a maximum fraction that may be removed, and prefer the brightest
   items, as at Arecibo.
6. Rescale the final statistic by its local spread, protected from wanted
   signals.
7. Bring the level into the range of low-precision arithmetic *after*
   separating strong lines.
8. Test with injections into real recordings at random frequency, timing and
   drift, and with untransmitted schedules as controls. Measure clean-input
   loss separately.

**Ruled out, or unsafe as a sole method**

1. Two-sided spectral kurtosis as the primary test.
2. A fixed list of bad frequencies. All fields recompute it, and a retuned
   receiver moves the lines.
3. A smooth-baseline fit alone. It leaves lines in place.
4. Zeroing in audio while a strong line is present.
5. Judging success by a flatter waterfall, a lower floor or a better reported
   signal-to-noise ratio.

**A caution on gain normalisation.** Scaling each look to unit total power
with a line 25 dB above one bin's noise and 64 noise bins lowers the gain by
7.7 dB `[derived]` (script table 6). A common gain does not change ratios
*within* that look. The harm comes from unequal weighting between looks and
from pushing the wanted tone towards the rounding level.

## 12. Sources

"Opened" means the full text was retrieved and the passages used were read,
not that every page was studied.

| No. | Source | Read |
|---|---|---|
| S1 | A. R. Offringa et al., Post-correlation radio frequency interference classification methods, MNRAS, 2010. [arXiv:1002.1957](https://arxiv.org/abs/1002.1957) | opened |
| S2 | A. R. Offringa et al., A LOFAR RFI detection pipeline and its first results, 2010. [arXiv:1007.2089](https://arxiv.org/abs/1007.2089) | opened |
| S3 | A. R. Offringa et al., A morphological algorithm for improving radio-frequency interference detection, A&A, 2012. [arXiv:1201.3364](https://arxiv.org/abs/1201.3364) | opened |
| S4 | A. R. Offringa et al., The LOFAR radio environment, A&A, 2013. [arXiv:1210.0393](https://arxiv.org/abs/1210.0393) | opened |
| S5 | G. M. Nita, D. E. Gary, The generalized spectral kurtosis estimator, MNRAS, 2010. [arXiv:1005.4371](https://arxiv.org/abs/1005.4371) | opened |
| S6 | G. M. Nita, Spectral kurtosis statistics of transient signals, MNRAS, 2016. [arXiv:1603.01158](https://arxiv.org/abs/1603.01158) | opened |
| S7 | E. Smith, R. S. Lynch, D. J. Pisano, Simulating spectral kurtosis mitigation against realistic RFI signals, AJ, 2022. [arXiv:2207.07642](https://arxiv.org/abs/2207.07642) | opened |
| S7b | Same authors, Spectral kurtosis mitigation against realistic RFI signals, URSI RFI 2022. [Proceedings](https://www.ursi.org/proceedings/2022/rfi2022/RFI2022Proceedings.pdf) | opened |
| S8 | V. Morello, K. M. Rajwade, B. W. Stappers, IQRM, MNRAS, 2021/2022. [arXiv:2108.12434](https://arxiv.org/abs/2108.12434) | opened |
| S9 | R. Kale et al., Real-time broadband RFI excision for the upgraded GMRT, NCRA report R1401, 2020. [arXiv:2506.17131](https://arxiv.org/abs/2506.17131) | opened |
| S9b | K. D. Buch et al., Real-time RFI filtering for uGMRT, J. Astrophys. Astron., 2023. [arXiv:2301.07402](https://arxiv.org/abs/2301.07402) | opened in part |
| S10 | R. P. Eatough, E. F. Keane, A. G. Lyne, An interference removal technique for radio pulsar searches, MNRAS, 2009. [arXiv:0901.3993](https://arxiv.org/abs/0901.3993) | opened |
| S11 | M. Rafiei-Ravandi, K. M. Smith, Mitigating radio frequency interference in CHIME/FRB real-time intensity data, 2023. [arXiv:2206.07292](https://arxiv.org/abs/2206.07292) | opened |
| S12 | SPOTLIGHT Collaboration, Real-time RFI mitigation in SPOTLIGHT, 2026. [arXiv:2608.19102](https://arxiv.org/abs/2608.19102) | opened in part, preprint |
| S13 | Report ITU-R RA.2126-2, Mitigation techniques relating to radio frequency interference into radio astronomy, March 2026. [itu.int](https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-RA.2126-2-2026-MSW-E.docx) | opened |
| S14 | W. A. Baan, Implementing RFI mitigation in radio science, J. Astron. Instrum., 2019. [arXiv:2302.14586](https://arxiv.org/abs/2302.14586) | opened |
| S15 | J. Akeret et al., Radio frequency interference mitigation using deep convolutional neural networks, 2017. [arXiv:1609.09077](https://arxiv.org/abs/1609.09077) | opened in part |
| S16 | M. Mesarcik et al., Learning to detect RFI in radio astronomy without seeing it, MNRAS, 2022. [arXiv:2207.00351](https://arxiv.org/abs/2207.00351) | opened in part |
| S17 | J. Taylor et al., Spectral kurtosis based RFI mitigation for CHIME, 2018. [arXiv:1808.10365](https://arxiv.org/abs/1808.10365) | opened in part |
| S18 | D. P. Anderson et al., SETI@home: data analysis and findings, 2025. [arXiv:2506.14737](https://arxiv.org/abs/2506.14737) | opened |
| S18b | E. J. Korpela et al., SETI@home: data acquisition and front-end processing, 2025. [arXiv:2506.14718](https://arxiv.org/abs/2506.14718) | opened in part |
| S19 | P. Lazarus et al., Arecibo pulsar survey using ALFA IV, ApJ, 2015. [arXiv:1504.02294](https://arxiv.org/abs/1504.02294) | opened |
| S20 | J. E. Enriquez et al., The Breakthrough Listen search: 692 nearby stars, ApJ, 2017. [arXiv:1709.03491](https://arxiv.org/abs/1709.03491) | opened in part |
| S21 | D. C. Price et al., Observations of 1327 nearby stars, AJ, 2020. [arXiv:1906.07750](https://arxiv.org/abs/1906.07750) | opened in part |
| S22 | J.-L. Margot et al., A search for technosignatures around 31 Sun-like stars, AJ, 2021. [arXiv:2011.05265](https://arxiv.org/abs/2011.05265) | opened in part |
| S22b | J.-L. Margot et al., A search for technosignatures around 11,680 stars, AJ, 2023. [arXiv:2308.02712](https://arxiv.org/abs/2308.02712) | opened in part |
| S23 | B. Zackay et al., Detecting gravitational waves in data with non-Gaussian noise, 2019. [arXiv:1908.05644](https://arxiv.org/abs/1908.05644) | opened |
| S24 | C. Choza et al., Technosignature search of 97 nearby galaxies, AJ, 2023/2024. [arXiv:2312.03943](https://arxiv.org/abs/2312.03943) | opened in part |
| S25 | P. Astone et al., Method for all-sky searches of continuous gravitational wave signals using the frequency-Hough transform, PRD, 2014. [arXiv:1407.8333](https://arxiv.org/abs/1407.8333) | opened in part |
| S26 | S. A. Usman et al., The PyCBC search for gravitational waves from compact binary coalescence, CQG, 2016. [arXiv:1508.02357](https://arxiv.org/abs/1508.02357) | opened in part |
| S27 | B. P. Abbott et al., A guide to LIGO-Virgo detector noise, CQG, 2020. [arXiv:1908.11170](https://arxiv.org/abs/1908.11170) | opened in part |
| S28 | P. B. Covas et al., Identification and mitigation of narrow spectral artifacts, PRD, 2018. [arXiv:1801.07204](https://arxiv.org/abs/1801.07204) | opened in part |
| S29 | L. Asbrink, Setting signal levels in the frequency domain, 2001. [sm5bsz.com](https://www.sm5bsz.com/linuxdsp/blanker/flevels.htm) | opened |
| S30 | L. Asbrink, The Linrad noise blanker, 16 bit integer vs floating point, 2004. [sm5bsz.com](https://www.sm5bsz.com/linuxdsp/blanker/fp/fpblank.htm) | opened |
| S30b | L. Asbrink, blanker with [narrow](https://www.sm5bsz.com/linuxdsp/blanker/narrow.htm) and [wide](https://www.sm5bsz.com/linuxdsp/blanker/wide.htm) filters, 2001; [Linrad part 3](https://ARRL.org/files/file/Technology/tis/info/pdf/030506qex036.pdf) and [part 4](https://ARRL.org/files/file/Technology/tis/info/pdf/030910qex029.pdf), QEX, 2003 | opened; QEX in part |
| S30c | L. Asbrink, [How to use the Linrad noise blanker](https://www.sm5bsz.com/linuxdsp/blanker/leonids.htm) and [Blanker demo](https://www.sm5bsz.com/linuxdsp/blanker/bldemo.htm), 2001 | opened |
| S30d | L. Asbrink, [Automatic spur cancellation in Linrad](https://www.sm5bsz.com/linuxdsp/spur/autospur.htm), 2010 | opened |
| S31 | D. Keitel et al., Search for continuous gravitational waves: improving robustness versus instrumental artifacts, PRD 89, 064023, 2014. [arXiv:1311.5738](https://arxiv.org/abs/1311.5738) | opened in part |
| S32 | D. Davis et al., Improving the sensitivity of Advanced LIGO using noise subtraction, 2019. [arXiv:1809.05348](https://arxiv.org/abs/1809.05348) | opened in part |
| S32b | G. Vajente et al., Machine-learning non-stationary noise out of gravitational-wave detectors, 2020. [arXiv:1911.09083](https://arxiv.org/abs/1911.09083) | opened in part |
| S33 | B. Atkins KA1GT, with a note by DL3WDG, WSJTX, Q65, SNR and DSP, 2022. [bobatkins.com](https://bobatkins.com/radio/q65_SNR_DSP.html) | opened |
| S34 | B. Allen, A χ² time-frequency discriminator for gravitational wave detection, 2004. [arXiv:gr-qc/0405045](https://arxiv.org/abs/gr-qc/0405045) | opened in part |
| S35 | M. Wąs et al., On the background estimation by time slides, CQG, 2009/2010. [arXiv:0906.2120](https://arxiv.org/abs/0906.2120) | abstract only |
| S36 | G. D. Bensen et al., Processing seismic ambient noise data, Geophys. J. Int. 169, 1239–1260, 2007. doi:10.1111/j.1365-246X.2007.03374.x, [copy](http://ciei.colorado.edu/pubs/2007/2.pdf) | opened |
| S37 | J. Groos, J. Ritter, The unwanted amplification of monochromatic signals by spectral whitening, two-page abstract, year not shown. [KIT](https://publikationen.bibliothek.kit.edu/1000038619/2978424) | opened |
| S38 | S. M. Hanasoge, M. Branicki, Interpreting cross-correlations of one-bit filtered seismic noise, GJI, 2013. [arXiv:1308.3646](https://arxiv.org/abs/1308.3646) | opened in part |
| S39 | WSJT-X 2.7.0 user guide. [sourceforge.io](https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.7.0.html) | opened in part |
| S40 | FST4 and FST4W quick-start guide. [PDF](https://wsjt.sourceforge.io/FST4_Quick_Start.pdf) | opened |
| S41 | WSJT-X source, `blanker.f90`, `flat4.f90`, `baseline.f90`, `sync8.f90`, `wsprd.c`, from an unofficial [mirror](https://github.com/saitohirga/WSJT-X), version not recorded | opened |
| S42 | S. Franke, B. Somerville, J. Taylor, The FT4 and FT8 communication protocols, QEX, July/August 2020. [PDF](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf) | opened in part |
| S43 | J. Rizzo KC3EEY, EbNaut reception at 8,270 Hz, HamSCI group, January 2023. [Post](https://groups.google.com/g/hamsci/c/DI79IBzb0V4) | opened |
| S44 | J. Rizzo, Remembering and honoring Paul Nicholson G8LMD, HamSCI Workshop, 2026. [Slides](https://hamsci.org/sites/default/files/article/Workshop_2026/Remembering%20and%20Honoring%20Paul%20Nicholson%20G8LMD%20Passionate%20VLF%20Enthusiast%20and%20Master%20HamSCI%202026%20Jonathan%20Rizzo%20KC3EEY%204.pdf) | opened; quotes Nicholson |
| S45 | W. Buescher DL4YHF, Spectrum Lab as EbNaut receiver. [qsl.net](https://qsl.net/dl4yhf/speclab/EbNaut_Rcvr.htm) | opened in part |
| S46 | D. Borio, H. Li, P. Closas, Huber's non-linearity for GNSS interference mitigation, Sensors 18(7), 2217, 2018. [PMC6068611](https://www.ncbi.nlm.nih.gov/pmc/articles/PMC6068611/) | opened in part |
| S47 | M. Klug, N. A. Kloosterman, Zapline-plus, Human Brain Mapping 43(9), 2743–2758, 2022. doi:10.1002/hbm.25832, [PMC9120550](https://pmc.ncbi.nlm.nih.gov/articles/PMC9120550/) | opened in part |

## 13. What this review does not establish

- That any of these methods improves Matrix Modem reception. None was run on
  a modem recording.
- A decibel gain to expect. The figures come from other signals, bandwidths
  and interference. Linrad's and Nicholson's are single-author reports.
- How often sliding lines, pulse trains and keyed carriers occur in the
  modem's bands.
- Which reference length, percentile or threshold suits each profile.
- A safe rule for long-hold tones below 9 kHz. All persistence tests fail
  there by construction.
- The effect of removal on quiet-slot completion. No field reviewed has an
  equivalent decision.
- Costs on a GPU or in FP16, INT8 or INT4. Reported costs are for other
  hardware.
- The script assumes independent looks, a tone centred in its bin, uniform
  hopping and Gaussian noise. Twofold zero-padded bins are correlated and
  need more looks than table 1 states.

## 14. Searches not run

The 15-search allowance was used. Not searched:

- AOFlagger or IQRM applied to audio-band or HF data;
- MAP65 and QMAP internal birdie handling (one search gave only operator
  notes);
- sonar split-window and order-truncate-average normalisers by name after the
  first search returned no usable primary source;
- phase noise, reciprocal mixing and AGC recovery (other reviews);
- wavelet or sparse decomposition into lines and pulses together;
- newer transformer or diffusion-based flaggers.

## 15. Sources named but not opened

- P. A. Fridman, W. A. Baan, RFI mitigation methods in radio astronomy, A&A
  378, 327–344, 2001. The publisher returned a web page instead of the
  paper. Later reviews [S13, S14] were used.
- G. M. Nita et al. 2007 and G. M. Nita, D. E. Gary 2010 (PASP), cited
  through S5 and S6.
- J. C. Groos et al., Performance comparison of processing schemes, GJI 188,
  498–512, 2012. Publisher copy refused. Search summaries say it discusses
  running-mean and one-bit methods.
- K. D. Buch et al., J. Astron. Instrum., 2016. A search summary gives about
  10 dB improvement. Conditions not seen.
- vlfrx-tools manual at abelian.org. No response.
- P. Shrestha et al., simultaneous cancellation of narrowband and impulsive
  noise in power-line communication. Only a landing page was retrieved.
- The MAP65 user guide. The copy found was not a readable PDF.

## 16. Contradictions and doubts

**Between sources**

1. *Whitening against a line.* Bensen et al. find it sufficient against the
   26 s line in many cases. Groos and Ritter find that it amplifies the same
   line with windows shorter than 12 hours. Bensen used one-day windows, so
   the two agree once window length is included `[review inference]`.
2. *One-bit against running mean.* Bensen et al. prefer the running mean by a
   small margin. Hanasoge and Branicki recommend one-bit. The difference is
   small and depends on the data.
3. *Multi-scale kurtosis false flags.* The 2022 conference paper gives up to
   2.9 %. The journal paper reports none on interference-free data. The first
   figure counts clean cells beside a real interferer, so both can hold.
4. *Smooth zeroing.* PyCBC presents gating as beneficial. Zackay et al. show
   harm near strong lines. Both can hold: the harm depends on line strength
   and width.
5. *WSJT-X blanking level.* 0 to 10 % in one guide, 5 to 15 % in summer in
   another. A search summary of a tutorial also mentioned a sample recording
   that decodes only at 14 % or more. The pages opened did not contain that
   statement, so it is not relied upon.
6. *Early removal against late tests.* Baan recommends removal as early as
   possible. Arecibo deliberately left interference in for later classifiers.
   The first concerns strong interference at high resolution, the second weak
   periodic residue.

**With the brief**

1. The TO-108 result, 0 of 6 against 6 of 6, holds for *one alignment* of the
   injected signal. The
   [field record](../../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/interference.md#other-recordings-a-general-filter-needs-to-pass)
   gives only 0 of 4 against 1 of 4 at another. The first figure alone
   overstates the evidence for filtering.
2. For RS-44 the same record says attenuation *alone* missed the message on
   one channel, and recentring alone recovered two words. The gain attributed
   to attenuation needed recentring as well.
3. The same record notes that an earlier spectral filter *lost* four
   recoveries on one 432 MHz recording. The brief lists only cases in which
   filtering helped.
4. "Never stays on one frequency longer than one tone" is a safe basis only
   if the reference is much longer than a tone. With 1.28 s tones and a
   reference near 2 s it is not.
5. An all-purpose filter "before" the decoder is plausible as a front end.
   The fields reviewed all keep a second defence inside or after the search.

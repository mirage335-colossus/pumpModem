# HF, LF and terrestrial weak-signal paths: the time structure of interruptions

26 December 2026 · evidence review "HT" of the interleaving research pass ·
research only: no modem code, interface or planner value is changed

This review follows the [research brief](research-brief.md). Its subject is
the non-satellite paths the Matrix Modem FSK uses: below 9 kHz, LF, MF, HF
sky wave and ground wave, and the VHF and UHF weak-signal paths
(Earth-Moon-Earth, troposcatter, meteor scatter, aircraft scatter, aurora).
It asks one question of each: when the signal, or the signal-to-noise ratio,
is lost, **how long does one loss last, how deep is it, how often does it
come back, how regular is it, how are those quantities distributed, and what
part of a transmission does it remove.** Losses caused by rising noise and by
other signals arriving on a quiet frequency are included.

## 1 Scope, method and summary

### 1.1 What earlier research already covers

Earlier notes in this repository describe these channels in depth, mostly
for Doppler spread, delay spread and fading depth within seconds, and for
outage events. This review does not repeat them. It cites them by the short
names below, adds what was found on durations and distributions, and
supplies arithmetic that turns a Doppler spread or a fade count into
durations.

| Short name | Repository note | Used here for |
| --- | --- | --- |
| [O1] | [HF channel from benign to worst case](../../../algorithms-matrixModem/Opus-5.5/01-hf-channel-moderate-to-worst.md) | Doppler-spread categories, outage summary |
| [S1] | [HF channel structure and extremes](../../../algorithms-matrixModem/Sol-6.2/hf-channel-structure-and-extremes.md) | amplitude laws, non-stationarity, fadeout durations |
| [F30] | [Sky wave 1–30 MHz: signal level, absorption and outages](../../../highFidelity-triple_Robust_Modem/Fable-5.2/30-skywave-signal-level-and-outages.md) | absorption events, decile factors, MF dusk and dawn |
| [F31] | [Sky-wave dispersion, mid-latitude](../../../highFidelity-triple_Robust_Modem/Fable-5.2/31-skywave-dispersion-midlatitude-nvis-longhaul.md) | measured beat periods, MF fade counts |
| [F33] | [HF channel models and simulators](../../../highFidelity-triple_Robust_Modem/Fable-5.2/33-hf-channel-models-and-simulators.md) | level-crossing formulas, Watterson's sample selection |
| [F10], [F12] | [Below 9 kHz: propagation](../../../highFidelity-triple_Robust_Modem/Fable-5.2/10-sub9khz-propagation.md), [noise](../../../highFidelity-triple_Robust_Modem/Fable-5.2/12-sub9khz-noise.md) | terminator fades, flare anomalies, sferic bursts |
| [F25] | [Ground wave and other modes at 30 MHz](../../../highFidelity-triple_Robust_Modem/Fable-5.2/25-groundwave-30mhz.md) | troposcatter, aircraft and meteor levels |
| [F40], [F41] | [Earth-Moon-Earth: scattering](../../../highFidelity-triple_Robust_Modem/Fable-5.2/40-eme-lunar-scattering-and-geometry.md), [systems](../../../highFidelity-triple_Robust_Modem/Fable-5.2/41-eme-systems-practice-and-environment.md) | echo widths, Faraday rotation |
| [F50] | [Noise and interference at MF and HF](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md) | occupancy and congestion measurements |
| [MB] | [Meteor burst](../../../algorithms-matrixModem/Fable-5.2/meteor-burst.md) | burst durations and waiting times |
| [OTHR] | [Over-the-horizon radar and interference tolerance](../../../algorithms-matrixModem/Fable-5.2/othr-and-interference-tolerance.md) and [its review](../../../algorithms-matrixModem/Fable-5.2/reviews/review-othr-interference.md) | radar and sounder time structure |
| [NS] | [Non-stationary channel research](../../../resilience-triple_Robust_Modem/Fable-5.2/robust-nonstationary-channel-research.md) | earlier use of the intermediate-variation sources |

A figure "as recorded in [F30]" was not re-read at its source in this pass.

### 1.2 Labels, terms and reading status

Every figure carries one label from the brief: `[measured]`, `[derived]`,
`[modelled]`, `[standard]`, `[documentation]`, `[operator report]`,
`[proven]`, `[bound]`, `[simulated]`, `[review inference]`. "Second-hand"
means the figure was read in a source that cites the original. "Derived
here" marks arithmetic shown in the sentence itself; all other arithmetic is
in the script named in section 11.

Terms used throughout:

- **Doppler spread `D`.** Twice the standard deviation of the Doppler power
  spectrum of the channel gain, in hertz (the convention of Recommendation
  ITU-R F.1487).
- **Level** of a fade. Decibels below the long-term mean power (the "rms
  level"). The median of a Rayleigh-fading signal is 1.59 dB below its rms
  level.
- **Fade.** An interval during which the signal power stays below a stated
  level. **Average fade duration** is the mean length of such intervals.
- **Span.** A stretch of time over which a receiver adds up tone energy: one
  word, or one group of interleaved words.
- **MUF.** Maximum usable frequency: the highest frequency the ionosphere
  returns to a given path at a given moment.

Reading status of every source is given in section 10. Portable document
files were fetched, converted to text locally and read in the passages
cited; that is recorded as `opened`.

### 1.3 Summary of findings

1. **The standard formulas give a fade whose length is inversely
   proportional to the Doppler spread, with a heavy tail.** For Rayleigh
   fading with a Gaussian Doppler spectrum the average fade 10 dB below the
   mean lasts `0.188/D`: 1.9 s at 0.1 Hz, 0.19 s at 1 Hz, 19 ms at 10 Hz
   `[derived]`. One deep fade in a hundred lasts 3.9 times the average and
   one in a thousand 8.6 times `[derived]`, confirmed by simulation
   `[simulated]` (sections 2.1, 2.2).
2. **To keep the time-averaged power of a span within 3 dB of the long-term
   mean in 99% of spans, the span must cover about 8 reciprocal Doppler
   spreads** (`T·D ≈ 8`): 84 s at 0.1 Hz and 14 minutes at 0.01 Hz. For
   1 dB it is about `64/D`. A span of one reciprocal Doppler spread loses
   more than 8.9 dB in 1% of cases `[derived]`, `[simulated]` (section 2.3).
   The quiet path is therefore the hard case for a short span, not the
   disturbed one.
3. **No measured distribution of fade durations for an HF sky-wave path was
   found**, in this pass or in the earlier ones. The measured second-order
   statistics found are for LF and MF at night (lower-decile fades with a
   mean of 3 minutes, 1.5 to 2.6 an hour, gamma-distributed, 1% longer than
   8 to 10 minutes `[standard]` from two years of records) and one industry
   data set of HF signal-to-noise series (section 2.5, 3.1, 6.1).
4. **Measured HF levels vary on at least three slower scales that the
   Rayleigh model does not contain**: swings of 10 to 20 dB over about ten
   seconds `[measured]`, variation over 1 to 10 minutes on a poor link
   `[measured]`, and focusing by travelling ionospheric disturbances with
   periods of 15 minutes to 3 hours `[documentation]`. The usual model of
   the first (4 dB standard deviation, 10 s time constant) still leaves a
   100 s span 4.5 dB short in 1% of cases `[simulated]` (section 3).
5. **Many interruptions are regular, not random.** Two-ray beats remove
   14% of every beat period below −10 dB `[derived]` with measured periods
   of 6 s to 2,000 s `[derived]` from measured mode Doppler shifts; Faraday
   rotation on a linearly polarized Earth-Moon-Earth path at 144 MHz puts a
   null of about 10 minutes every 50 minutes on one measured evening
   `[derived]`; dusk, dawn and the terminator recur daily; radars, sounders
   and digital-mode users transmit on fixed cycles (sections 2.4, 5.2, 7.1).
6. **The events that close a path are longer than most messages and start
   suddenly.** Short-wave fadeouts last a mean of 13 to 39 minutes by flare
   class with 90th percentiles of 30 to 123 minutes `[modelled]`; they
   occupy at least 0.6% of all hours of a solar cycle `[derived]`. Polar
   cap absorption lasts hours to days, storm depressions hours to days,
   and the daily loss of the reflecting layer lasts all night (section 4).
7. **A quiet frequency is quiet only on average.** Measured availability of
   a 3 kHz HF channel was 0.34 to 0.92 by hour at 2–9 MHz in one month at
   one site `[measured]`; one lightning burst shorter than 2 s raised a
   two-minute noise average by 5 to 30 dB at ELF `[measured]`; radars are
   logged for hours `[operator report]` (section 5).
8. **For the weak-signal VHF paths the "interruption" is often the normal
   state.** A meteor-scatter path exists for 6% of the time on a 500 W
   link `[measured]` and, by this repository's calculation, for about two
   usable trails an hour at 100 mW `[derived]`, so 1% of waits exceed
   2.3 hours `[derived]`. Aircraft enhancement lasts a few minutes
   `[operator report]` (section 7).

## 2 Fast fading: what the formulas give and what has been measured

### 2.1 The level-crossing formulas

**The theorem.** For a signal whose complex gain is a stationary Gaussian
process (Rayleigh-fading amplitude), the mean number of times per second
that the amplitude crosses a level `R` downward depends only on the level
and on the second moment of the Doppler spectrum (S. O. Rice, 1944–1948, as
used in [F33]). With a Gaussian Doppler spectrum of spread `D` and
`ρ = R / (rms amplitude)`:

- crossings per second: `N = √π · D · ρ · exp(−ρ²)` `[proven]` for the model;
- average fade duration: `τ̄ = (exp(ρ²) − 1) / (√π · D · ρ)` `[proven]`;
- fraction of time below the level: `1 − exp(−ρ²)` `[proven]`.

The conditions matter. The gain must be Gaussian, stationary, and have a
spectrum with a finite second moment. A Lorentzian spectrum (the "peak"
shape of the Vogler–Hoffmeyer model, as recorded in [S1]) has no finite
second moment, so these formulas do not apply to it. A channel made of a few
steady rays is not Gaussian (section 2.4).

**Evaluated** `[derived]` (script block A). Each cell gives the average fade
duration and, after the bar, the average time from the start of one fade to
the start of the next.

| `D` | −3 dB | −6 dB | −10 dB | −20 dB | −30 dB |
| --- | --- | --- | --- | --- | --- |
| 0.01 Hz | 52 s ∣ 2.2 min | 32 s ∣ 2.4 min | 19 s ∣ 3.3 min | 5.7 s ∣ 9.5 min | 1.8 s ∣ 30 min |
| 0.1 Hz | 5.2 s ∣ 13 s | 3.2 s ∣ 14.5 s | 1.9 s ∣ 20 s | 0.57 s ∣ 57 s | 0.18 s ∣ 3.0 min |
| 0.5 Hz | 1.04 s ∣ 2.6 s | 0.64 s ∣ 2.9 s | 0.38 s ∣ 3.9 s | 0.11 s ∣ 11 s | 36 ms ∣ 36 s |
| 1 Hz | 0.52 s ∣ 1.3 s | 0.32 s ∣ 1.45 s | 0.19 s ∣ 2.0 s | 57 ms ∣ 5.7 s | 18 ms ∣ 18 s |
| 10 Hz | 52 ms ∣ 0.13 s | 32 ms ∣ 0.145 s | 19 ms ∣ 0.20 s | 5.7 ms ∣ 0.57 s | 1.8 ms ∣ 1.8 s |
| 30 Hz | 17 ms ∣ 44 ms | 11 ms ∣ 48 ms | 6.3 ms ∣ 66 ms | 1.9 ms ∣ 0.19 s | 0.6 ms ∣ 0.6 s |
| Share of time below the level | 39.4% | 22.2% | 9.5% | 1.0% | 0.1% |

The fade rate is highest 3 dB below the mean, at `0.76·D` per second. The
gain stays correlated above 0.5 for `0.375/D` (37.5 s at 0.01 Hz, 3.75 s at
0.1 Hz, 0.375 s at 1 Hz, 37.5 ms at 10 Hz) `[derived]`.

The four requested spreads correspond to these conditions in the earlier
notes: 0.1 Hz is the "quiet" test point of Recommendation ITU-R F.1487 and
the upper end of measured quiet mid-latitude one-hop paths; 0.5 and 1 Hz are
its moderate and disturbed mid-latitude points; 10 Hz is its low-latitude
disturbed point ([O1], [F31]). The 0.01 Hz row covers the measured median of
about 0.025 Hz on a 1,558 km 14 MHz path `[measured]`, as recorded in [O1].
For the DAMSON high-latitude campaign the earlier notes record 95th
percentile widths (narrowest band holding 80% of the power) of 49.5 to 73 Hz
on the Harstad–Kiruna path ([O1]). Converted to `D` by dividing by 1.28
(Gaussian shape), that is 39 to 57 Hz, and the average −10 dB fade is 3.3 to
4.9 ms every 35 to 51 ms `[derived]` (derived here: `0.188/D` and
`1/(0.507·D)`).

### 2.2 The distribution of fade durations and of the intervals between fades

A mean is not a distribution. Two results describe the spread.

**Deep fades.** For levels far below the mean, the probability that a fade
lasts longer than `u` times the average is
`F(u) = (2/u) · I₁(2/(πu²)) · exp(−2/(πu²))`, where `I₁` is the modified
Bessel function (Rice, 1958; the form given in Jakes, 1974). The source was
not opened in this pass; the formula is tested below. Evaluated `[derived]`
(script block B):

| Fade longer than | 0.5 × average | 1 × | 2 × | 3 × | 5 × | 10 × |
| --- | --- | --- | --- | --- | --- | --- |
| Probability | 82% | 35% | 6.8% | 2.2% | 0.50% | 0.063% |

The median deep fade is 0.82 of the average; 10% last more than 1.73 times
the average, 1% more than 3.94 times, 0.1% more than 8.58 times `[derived]`.
The tail falls as `2/(πu³)`, a power law, not an exponential. On a 0.1 Hz
path the average −20 dB fade is 0.57 s, but one such fade in a hundred lasts
2.2 s and one in a thousand 4.9 s `[derived]` (derived here: 0.567 s × 3.94
and × 8.58).

**Check by simulation** `[simulated]` (script block C: 1.6 million samples of
a complex Gaussian process with a Gaussian spectrum, 50,000 reciprocal
Doppler spreads long, fixed seed). Crossing rates, average fade durations
and time shares agree with the formulas to within 0.4% at −3, −6, −10 and
−20 dB (8,747 to 37,952 fades per level). At −20 dB the simulated
distribution of durations follows the deep-fade formula closely: 6.8% of
fades longer than twice the average against 6.8% predicted, 2.6% against
2.2% at three times and 0.53% against 0.50% at five times.
At shallower levels the tail between 1.5 and 3 times the average is
heavier (9.1% longer than twice the average at −10 dB; 10.2% at −3 dB) and
the tail beyond 5 times is lighter (0.2%). The longest fades seen were 7 to
11 times the average.

**Intervals between fades** `[simulated]`. At −20 dB the times between fades
are close to exponential (coefficient of variation 0.96, median 0.70 of the
mean): deep fades arrive nearly at random. At −10 dB the coefficient of
variation is 0.89 and at −3 dB 0.76, and very short intervals are rare
(1.3% shorter than a tenth of the mean at −3 dB, where an exponential law
gives 9.5%): shallow fades are more evenly spaced than random arrivals.

### 2.3 How much of a finite span the fading removes

A weak-signal receiver that adds up tone energies with equal weight over a
span collects, from the signal, the time-average of the channel power over
that span. How far that average falls below the long-term mean is the loss a
margin must cover. Under the same model (script blocks C and D):

| Span × `D` | 10% worst spans lose more than | 1% worst | 0.1% worst | Label |
| --- | --- | --- | --- | --- |
| 0.25 | 8.3 dB | 14.7 dB | 19.7 dB | `[simulated]` |
| 0.5 | 6.7 dB | 11.9 dB | 16.0 dB | `[simulated]` |
| 1 | 5.0 dB | 8.9 dB | 12.0 dB | `[simulated]` |
| 2 | 3.5 dB | 6.3 dB | 8.4 dB | `[simulated]` |
| 5 | 2.1 dB | 3.8 dB | 5.1 dB | `[simulated]` |
| 10 | 1.5 dB | 2.6 dB | 3.5 dB | `[simulated]` |
| 20 | 1.0 dB | 1.8 dB | 2.5 dB | `[simulated]`; last value `[derived]` |
| 50 | 0.6 dB | 1.1 dB | 1.5 dB | `[simulated]`; last value `[derived]` |
| 100 | 0.4 dB | 0.8 dB | 1.1 dB | `[simulated]`; last value `[derived]` |
| 1,000 | 0.13 dB | 0.24 dB | 0.32 dB | `[derived]` |

The `[derived]` values use a gamma approximation with
`m = 1/variance` independent looks; for long spans `m → √π · D · T =
1.77·D·T`. The approximation agrees with the simulation within 0.25 dB from
`T·D = 5` upward and is pessimistic for shorter spans (10.7 dB against 8.9 dB
at `T·D = 1`, 1% level).

Turned round, the span needed so that 99% of spans stay within a margin
`[derived]`:

| Margin | Span needed (99%) | at 0.01 Hz | at 0.1 Hz | at 1 Hz | at 10 Hz |
| --- | --- | --- | --- | --- | --- |
| 1 dB | `64/D` | 106 min | 10.6 min | 64 s | 6.4 s |
| 3 dB | `8.4/D` | 14 min | 84 s | 8.4 s | 0.84 s |
| 6 dB | `2.6/D` (about `2.1/D` by simulation) | 4.3 min | 26 s | 2.6 s | 0.26 s |
| 10 dB | `1.1/D` (about `0.8/D` by simulation) | 111 s | 11 s | 1.1 s | 0.11 s |
| 13 dB | `0.7/D` (about `0.4/D` by simulation) | 70 s | 7 s | 0.7 s | 70 ms |

The share of a span spent in fade varies in the same way `[simulated]`. The
long-term share below −10 dB is 9.5%, but in 1% of spans of length `1/D`
more than 56% of the span is below −10 dB, and in 1.7% of such spans more
than half is. At `2/D` the 1% figure is 42%; at `5/D`, 28%; at `10/D`, 22%;
at `50/D`, 14.5%. Below −6 dB (long-term share 22%), 11% of spans of
length `1/D` and 0.9% of spans of length `5/D` have more than half their
time in fade.

These figures hold only for the model: one Rayleigh process, a Gaussian
spectrum, a stationary mean. They assume equal-weight addition; a receiver
that knew the fade pattern could weight the span and lose less.

### 2.4 Regular fading from two rays

When two rays of comparable strength arrive with a steady frequency
difference, the power goes through one null per beat period, and the share
of each period below a level is fixed `[derived]` (script block K):

| Ratio of the two rays | Null depth | Share below −3 dB | −6 dB | −10 dB | −20 dB | −30 dB |
| --- | --- | --- | --- | --- | --- | --- |
| 0 dB (equal) | unbounded | 33% | 23% | 14.4% | 4.5% | 1.4% |
| 1 dB | 21.8 dB | 33% | 23% | 13.9% | 2.6% | 0 |
| 3 dB | 12.5 dB | 32% | 21% | 9.7% | 0 | 0 |
| 6 dB | 7.0 dB | 29% | 12% | 0 | 0 | 0 |
| Rayleigh, for comparison | unbounded | 39% | 22% | 9.5% | 1.0% | 0.1% |

Two equal rays spend more time in deep fade than a Rayleigh signal (4.5%
against 1.0% below −20 dB), and they do so at regular intervals.

Measured periods. From Watterson's 1967 measurements of the Doppler shifts
of the separate components on one mid-latitude path, the earlier note
derived beat periods of 68 and 74 s (ordinary against extraordinary wave,
daytime E mode), 17, 33 and 50 s (night), 5.7 and 9 s (E mode against two-hop
F), and 114 s and about 2,000 s (E against one-hop F) `[derived]` from
`[measured]` shifts, as recorded in [F31]. With equal rays the null below
−10 dB then lasts 0.8 s (5.7 s period), 2.4 s (17 s), 10.6 s (74 s), 16 s
(114 s) and 4.8 minutes (2,000 s) `[derived]`. With the measured 6 dB ratio
of the E and one-hop F modes the ripple is 9.6 dB and the null is 7.0 dB deep
`[derived]`, in agreement with [F31].

The ITU handbook names the same mechanisms (sky wave against ground wave,
several sky-wave reflections, ordinary against extraordinary wave) and says
that interference fading and polarization fading each last from a fraction
of a second to a few seconds `[documentation]` (ITU-R Handbook on the
ionosphere, §6.5.3.1.1–2). That is one to three orders of magnitude shorter
than the periods above; see section 16.

### 2.5 How well measurements follow the formulas

What was found, in order of strength.

- **The formulas were checked against measurement only indirectly at HF.**
  Watterson's validation of the Gaussian model used parts of three intervals
  chosen from about 17 hours as the most nearly stationary (as recorded in
  [F33]). Two searches in this pass for a measured HF
  fade-duration or level-crossing distribution found none; the earlier
  passes also found none ([F31], [O1]).
- **The amplitude law changes with the length of the record.** Over 3 to 7
  minutes distributions close to Rayleigh predominate; over 30 to 60 minutes
  the distribution is log-normal `[standard]` (CCIR text as recorded in
  [F30]). The level-crossing formulas describe the first regime only.
- **A single one-hop F mode is not Rayleigh.** Its amplitude follows a
  Nakagami–Rice law with a small steady component, and its fading stays
  correlated in time over 15 to 25 s `[documentation]` (ITU-R Handbook,
  §6.5.1.2). If that interval is the 1/e point of the gain
  correlation, `D` is 0.018 to 0.030 Hz and the average −10 dB fade would
  last 6 to 10 s every 66 to 110 s `[derived]` (script block G). As more rays
  arrive the amplitude law approaches the Rayleigh law and the correlation
  intervals in time, frequency and space shorten (same section).
- **The handbook relates fade rate to spectrum width** as `N = 2.52·σ`
  maxima of the envelope per second for a spectrum of standard deviation `σ`
  `[documentation]` (§6.5.3.2.2), that is `1.26·D`. This is the same model as
  section 2.1, counted at maxima and not at a level.
- **Measured fade rates** from the historical survey (NBS Technical Note
  133, opened): flutter fading on the 41 and 60 m bands in India rose from 20
  to 30 cycles a minute before sunset to 120 to 140 a minute at night (Rao
  and Somayajulu, 1949) `[measured]`, second-hand; an auroral-reflected
  signal faded at 50 to 200 cycles a second (Gerson, 1954) `[measured]`,
  second-hand; the fading rate at oblique incidence was proportional to
  frequency and to the cosine of the angle of incidence (King, 1958)
  `[measured]`, second-hand. As Doppler spreads these are about 0.6 Hz, 3 Hz
  and 70 to 270 Hz `[derived]` (rate divided by 0.738; the last derived here).
- **In the tropics** ten fades a second are typical of flutter fading at
  15 MHz after sunset, with the rate proportional to frequency; the slower
  and deeper "surge fading" recurs a few times a minute `[documentation]`
  (ITU-R Handbook, §6.5.4.1.2–3). The handbook describes the flutter fades
  as deep enough to bury the signal in noise although its mean strength
  stays high.
- **At LF and MF the measured durations are not those of a Rayleigh
  process.** They are gamma-distributed with means near 3 minutes
  (section 6.1).
- **Measured HF signal-to-noise series show slower structure that the
  formulas omit** (section 3.1).

## 3 Intermediate variation at HF: tens of seconds to an hour

### 3.1 Measured signal-to-noise series

Kille (Isode, 2016; opened) analysed signal-to-noise logs taken about once a
second by HF data modems on three links: a mid-latitude path between Cedar
Rapids, Iowa and Las Cruces, New Mexico on 26–29 August 2014 (two runs of 59
minutes; daytime, according to the summary of the earlier Isode white
paper); a "good" link of about 2,000 miles received in the United
Kingdom (four runs of 168 to 411 minutes); and a "poor" link of about 400
miles (three runs of 315 to 403 minutes). Frequencies are not stated. The
values are a modem's own estimate. On the UK good link they are clipped at
23 dB, and times when the modem was idle with no signal are logged as
−20 dB.

- On the good links the variation was strong over about 10 s (just over
  10 dB on the US link, 15 to 20 dB on the UK link), with weaker variation
  over a few minutes `[measured]`. Logged values typically held for a few
  seconds before changing.
- The poor link was different: less fluctuation over about ten seconds and
  much stronger variation over 1 to 10 minutes, around a level that itself
  moved `[measured]`. The author judged that it did not fit the existing
  models.
- Share of seconds in which the logged level would have supported a given
  data rate `[measured]`, with the caveats above (the level each rate needs
  is not printed):

  | Run | 75 bit/s | 300 bit/s | 1,200 bit/s | 2,400 bit/s |
  | --- | --- | --- | --- | --- |
  | US 1, US 2 (59 min each) | 100%, 100% | 100%, 100% | 100%, 100% | 100%, 100% |
  | UK good 1–4 | 99%, 93%, 90%, 99% | 98%, 84%, 75%, 99% | 97%, 74%, 68%, 98% | 96%, 70%, 64%, 97% |
  | UK poor 1–3 | 98%, 99%, 80% | 53%, 53%, 14% | 23%, 22%, 3% | 15%, 14%, 1% |

  The text says that on the good UK link about 1% of each run passed no data
  at all; the table shows 7% and 10% of seconds lost at the slowest rate in
  runs 2 and 3. Part of either figure may be the idle periods.
- Losses came in blocks: on a real link the lost seconds were grouped far
  more strongly than on the standard simulated channel `[measured]`, one
  five-minute plot. Choosing the data rate from the level one second earlier
  gave 92 to 94% of the best achievable throughput on the good links, from
  two seconds earlier 86 to 89% and from three seconds earlier 79 to 87%; on
  the poor link 83 to 92%, 74 to 85% and 66 to 78% `[measured]`. The level
  is strongly correlated over one to three seconds and less so beyond.
- The analysis treats each second as independent, which assumes a waveform
  block (interleaver) shorter than one second. The author notes that a
  longer interleaver reduces errors but spreads the effect of a loss over a
  longer time.

A separate one-minute recording at 6.7 MHz on a 100 km near-vertical path in
Romania at midday showed brief disappearances of the signal, decreases of
more than 40 dB, `[measured]`, one site, one minute (Bechet et al., 2015;
opened).

### 3.2 The usual model of this variation

Kille reports that the "Walnut Street" model (Johnson, 1997; not opened)
represents the intermediate variation with a standard deviation of 4 dB and
a time constant of 10 s, and that Furman and Koski (2008, 2009; not opened) refined it
into an intermediate-term and a long-term part `[modelled]`, second-hand.
Simulating exactly that (a log-normal level with first-order correlation,
sampled once a second, 23 days, fixed seed) gives `[simulated]` (script
block E):

| Level below the median | Share of time | Excursions per hour | Mean length | 90% shorter than | 99% shorter than | Longest in 23 days |
| --- | --- | --- | --- | --- | --- | --- |
| 3 dB | 22.5% | 188 | 4.3 s | 11 s | 26 s | 77 s |
| 6 dB | 6.6% | 80 | 3.0 s | 7 s | 16 s | 45 s |
| 10 dB | 0.61% | 10 | 2.1 s | 4 s | 10 s | 19 s |
| 13 dB | 0.06% | 1.2 | 1.8 s | 3 s | 7 s | 13 s |

The peak-to-peak swing inside a two-minute window has a median of 16 dB and
exceeds 20 dB in 10% of windows `[simulated]`, which agrees with the
reported 15 to 20 dB changes within a transmission. The time-averaged power
of a span falls short of the long-term mean by more than 9.4 dB in 1% of
10 s spans, 4.5 dB in 1% of 100 s spans, 2.7 dB at 300 s and 1.5 dB at
1,000 s `[simulated]`. This is a model with second-hand parameters; the
poor-link data of section 3.1 do not fit it.

### 3.3 Focusing and defocusing by travelling disturbances

- A travelling ionospheric disturbance tilts and ripples the reflecting
  layer, so the signal is alternately focused and defocused; the average
  period is 20 minutes `[documentation]` (ITU-R Handbook, §2.6.2.2).
- Medium-scale disturbances give HF fading with periods of 15 to 60 minutes,
  more often in autumn and winter; large-scale ones have periods of 1 to 3
  hours `[documentation]` (Miller and Frissell, QST, August 2025; opened).
- Depth: amplitude fluctuations of single propagation modes of 20 to 30 dB
  on mid-latitude oblique chirp-sounding paths, with variations of the
  maximum observed frequency at quasi-periods of 30 minutes to 2 hours
  `[measured]`, second-hand from a search summary of Vertogradov et al.
  (2005); the abstract page did not open. [S1] records the same paper at
  abstract level.
- Davies gives focusing fades of 15 to 30 minutes, as recorded in [F31].
- No distribution of focusing depth or duration was found here or in [S1].

A focusing minimum is a loss of several minutes to tens of minutes that
recurs with a quasi-period. It is neither a Rayleigh fade nor an outage.

### 3.4 Within the hour and from day to day

These are recorded in [F30] and only placed in the time scale here. Within
an hour the lower decile is 8 dB below the median and the upper decile 5 dB
above `[standard]` (Recommendation ITU-R P.842-5 Table 1). From day to day
the lower decile of the hourly median is 8 to 13 dB below the monthly median
at geomagnetic latitudes under 60° and 11 to 17 dB above 60°, largest when
the frequency is 1.0 to 1.2 times the basic MUF `[standard]` (P.842-5
Table 2). Absorption fading can last longer than an hour `[documentation]` (ITU-R
Handbook, §6.5.3.1.3). A day-to-day decile is a
loss that lasts the whole of any transmission made that day.

## 4 Events that close an HF path: minutes to days

The magnitudes, models and occurrence counts of these events are set out in
[F30] §4 and [S1]. This section gives their time course.

### 4.1 Short-wave fadeout

- **Shape.** "The onset of an SWF is always sudden, the recovery is
  gradual" `[measured]` in one example and stated as general (Witvliet,
  2022; opened), who adds that a fadeout can last considerably longer than
  his example. The build-up to maximum absorption is shorter than the decay;
  the duration depends on the peak; lower frequencies are affected first and
  recover last, so they suffer the longest fadeout `[documentation]` (ITU-R
  Handbook, §2.6.1.2).
- **Depth.** An X1.6 flare suddenly attenuated all 7 MHz near-vertical
  signals by more than 40 dB, while the background noise fell 12 dB
  `[measured]`, one event at a remote rural site (Witvliet, 2022). The loss
  of signal-to-noise ratio was therefore about 28 dB or more there
  `[derived]` (derived here: 40 − 12).
- **Duration.** Mean durations of absorption that affects HF are 13, 18, 27
  and 39 minutes for C1, M1, X1 and X10 flares, with 90th percentiles of 30,
  48, 77 and 123 minutes `[modelled]` from more than 25,000 flares, abstract
  only, as recorded in [S1] (Fiori et al., 2023). Events defined by the
  aviation thresholds (X1 and X10) had mean durations of 68 and 132 minutes
  `[measured]`, as recorded in [F30] (Fiori et al., 2022); see section 16. Ionosonde echoes
  disappeared for 15 to 150 minutes for flares above M6 `[measured]`, and
  for up to 3 h 15 min in a 36-year Japanese record `[measured]`, both as
  recorded in [F30]. A typical event is 10 to 20 minutes of blackout plus
  about 40 minutes of recovery, with 3% longer than 90 minutes, as recorded
  in [O1].
- **How often.** About 2,000 flares of class M1 or more, 175 of X1 or more
  and 8 of X10 or more in an 11-year cycle `[documentation]` (NOAA scales,
  as recorded in [F30]). That is one M1 flare every 48 hours on average over
  a cycle, concentrated near solar maximum `[derived]`. At the mean
  durations above, M1-or-greater fadeouts occupy at least 0.62% of all
  hours, or 1.2% of daylight hours `[derived]` (script block J; a lower
  estimate, because stronger flares last longer). Only the sunlit side is
  affected.

### 4.2 Polar cap absorption

- Protons arrive 15 minutes to several hours after the flare. Attenuation at
  HF can exceed 100 dB. The absorption appears above about 60° magnetic
  latitude in daylight and darkness alike, about four times stronger (at
  30 MHz) in the sunlit part. There are 0 to 14 events a year, lasting about
  two days on average and up to four `[documentation]` (ITU-R Handbook,
  §2.3.2.6).
- The same handbook elsewhere gives 10 to 12 events a year near sunspot
  maximum, at geomagnetic latitudes above 64°, lasting up to a few days,
  with major events producing 10 to 20 dB at 30 MHz `[documentation]`
  (§7.3.6.2).
- Mean duration about 8 hours for moderate and 1.6 days for severe events;
  24 and 13 events a cycle `[measured]`, as recorded in [F30] (Fiori et al.,
  2022). Hours per year about `−70 + 4.4·R` for sunspot number `R`, so 1.7%
  of the year at `R = 50` and 8.7% at `R = 190` `[derived]` (script block J)
  from the handbook relation (§2.3.2.6), whose worst surveyed year had 780
  hours, 9% of the year `[documentation]`.

### 4.3 Auroral absorption

- It comes as a series of separate enhancements, each lasting from minutes
  to a few hours and about 30 minutes on average, irregular in time; at
  night an enhancement tends to rise fast and smoothly and to decay slowly
  `[documentation]` (ITU-R Handbook, §7.3.6.1, citing Hargreaves and Cowley,
  1967).
- It is often localized and varies within minutes (§7.3.6.2), over 10° to
  20° of latitude near the auroral zone.
- Event-level means of 5.1 hours (moderate) and 12 hours (severe), 40 and 3
  a cycle, as recorded in [F30] (Fiori et al., 2022). The two descriptions
  differ in what they count: an enhancement, or a disturbed period that
  contains many.

### 4.4 Storm depression of the reflecting layer

Recorded in [F30]: mean 5.5 hours (moderate) and 8.5 hours (severe), 200 and
56 a cycle (Fiori et al., 2022); the critical frequency over Italy near
2 MHz for two whole days in May 2024; bands suppressed for 12 to 15 days
after the September 2017 storm `[measured]`. On long VLF paths at
latitudes of 50° and below, an after-effect of some magnetic storms peaks 2
to 4 days after the storm and can last 10 to 14 days, mainly as more
attenuation at night `[documentation]` (ITU-R Handbook, §4.2.5).

### 4.5 Loss of the reflecting layer at dusk and dawn

- **Skip fading.** Near the skip distance, around sunrise and sunset, the
  basic MUF can oscillate about the operating frequency, and the signal can
  fall abruptly as the skip distance moves out past the receiver, or return
  as it moves back `[documentation]` (ITU-R Handbook, §6.5.3.1.4). The
  handbook gives no rate in decibels per minute.
- **What is left.** On a 7 MHz near-vertical link at night above the MUF the
  transmitter was still received, typically 45 to 50 dB below the daytime
  signal and still 20 dB above the noise at that site `[measured]`, one link
  (Witvliet, 2022). The loss lasts until the
  layer returns: hours, every night, on a fixed frequency. The extraordinary
  wave persists longer than the ordinary one, so around the transition there
  is an interval with one wave only and less fading.
- **Rate.** Two searches found no measured rate of closure in decibels per
  minute for HF. For MF sky wave, the hourly loss factor of Recommendation
  ITU-R P.1147-4 (as tabulated in [F30]) changes by 0.21 dB a minute in the
  hour before sunset and 0.11 dB a minute in the hour after, and by 0.12 and
  0.31 dB a minute in the hours before and after sunrise `[derived]` from
  `[standard]` (script block J): about 19 dB over two hours at dusk and 26 dB
  at dawn. In temperate latitudes the change to night conditions begins at
  least an hour before sunset in winter, and nearer to sunset and faster in
  summer; the rates are almost independent of path length `[documentation]`
  (ITU-R Handbook, §5.2.3).

### 4.6 Sporadic E

Sporadic-E reflections begin and end suddenly, over a small and moving
area, and last minutes or hours `[documentation]` (ITU-R Handbook,
Table 8.1, written for 30 to 300 MHz). They occur mainly on summer days and
evenings at mid-latitudes, and the layer can cause large losses to F-mode
propagation (§2.2.4.1). A review of mostly
VHF measurements gives fades up to 60 dB, 40% of events shorter than 2
minutes, and fading periods of about 5 s `[measured]`, as recorded in [S1]
(Deacon et al., 2021). Recommendation ITU-R P.534-6 (opened) gives the
percentage of time the critical frequency exceeds a value, by region and
season, and no event durations. One search found no duration statistics for
the blanketing of an HF F-layer path.

### 4.7 Evening spread F at low latitudes

Flutter fading begins after local sunset. Its start is sudden and well
defined and its end gradual; the irregularities that cause it are normally
seen between sunset and midnight `[documentation]` (ITU-R Handbook,
§6.5.4.1.2). Occurrence by
season and site is in [O1] and [S1]. For a tone receiver this is a nightly
block of hours in which the fades are fast (section 2.5) and deep.

## 5 Noise and other signals on a normally quiet frequency

### 5.1 Other users: measured occupancy

- **Per-minute availability of 3 kHz channels** `[measured]`, grey
  literature, as recorded in [F50] (Furman, Nieto and Batts, 2015; Belgium,
  November 2014): a channel counted as available for a minute only if it
  stayed free for at least two minutes. Availability averaged 0.68 at
  2–9 MHz (0.34 to 0.92 by hour and frequency), 0.85 at 10–15 MHz and 0.96
  at 16–29 MHz. These are 3 kHz statistics and cannot be scaled to a
  narrower bin ([F50]).
- **Short-time occupancy** `[measured]` (Balint and De Sabata, 2017; opened):
  Timişoara, February–March 2017, one-second spectra in 3 kHz cells,
  threshold 8 dB above a moving-average floor. In a 1,000 s record of 1 MHz
  around 14 MHz at 20:00 local time activity was very low apart from some
  spikes and one steady episode from second 300 to second 850: about 550 s.
  Over more than 7,600 one-second records of 500 kHz at 14 MHz the authors
  report a probability of about 0.85 of finding at least one free 3 kHz
  cell, and of 0.5 of finding more than seven. How "free" is counted in that
  figure is not clear from the text and the figure was not read, so the
  statistic is recorded here and not used further.
- **Congestion models** (Gott, Laycock and co-workers), as recorded in
  [F50], give the fraction of channels above a field-strength threshold by
  allocation, season and hour. They do not give how long a channel stays
  occupied. One search for durations of occupancy and vacancy found the
  1983 paper by Gott, Dutta and Doany only as an abstract, and the fetch of
  related documents failed (section 15).
- **A model, not a measurement**: Poisson arrivals with exponential
  durations of mean 10 s for contest traffic, as recorded in [F50]
  (Mendieta-Otero et al.).
- Occupancy at HF follows propagation: lower bands are busier at night,
  upper bands by day ([F50]). A frequency that is clear when a long message
  starts need not be clear when it ends.

### 5.2 Emitters with a fixed cycle

| Emitter | Time structure | Label and source |
| --- | --- | --- |
| Over-the-horizon radar | sweeps 7 to 83 times a second across the whole passband; logged in bursts of 2.5 to 10 s or persistently for hours; 23 to 66 dB above the noise | `[operator report]`, as recorded in [OTHR] |
| Chirp ionosonde | one pass every 5 to 30 minutes at 100 kHz/s: about 30 ms in a 3 kHz channel | `[documentation]`, `[derived]`, as recorded in [OTHR] and [F50] |
| Oceanographic radar | 117 ms each second at 4.5 MHz; 30 ms each half second at 13.5 MHz | `[derived]` from `[standard]`, as recorded in [F50] |
| FT8 station | 12.64 s of transmission in a 15 s slot, normally in alternate slots: 12.64 s on, 17.36 s off | `[documentation]`, as recorded in the [FT8 review](../../../algorithms-matrixModem/Fable-5.2/reviews/review-ft8-q65-design.md); alternation `[review inference]` |
| MF co-channel broadcast | present all night when the sky wave arrives | `[derived]` from `[standard]`, as recorded in [F50] |

[OTHR] found by simulation that a regular interleaver has exact resonances
with such cycles. That finding is cited, not repeated.

### 5.3 Atmospheric noise: bursts

- **Below 9 kHz and at ELF**, as recorded in [F12]: at Malta every high
  level came from a few bursts shorter than 2 s; one burst raised a
  two-minute average by 5 to 30 dB, and between bursts the background rose by no more than 2 to 3 dB `[measured]` (10–350 Hz). Pulse
  rates were 7 to 13 a second with widths of 3 to 8 ms, a duty factor of 2 to
  7% `[measured]`. At 26 kHz impulses arrive in clusters about 1 s long with
  5 to 10 impulses, 1.7 to 4.7 clusters a second above 20 to 5 times the mean
  envelope, with exponential intervals beyond about 1 s `[measured]`, one
  polar winter site. Non-sferic natural noise at high latitude comes as
  events of hours (polar chorus) or bursts of 1 to 3 minutes on 165 of 210
  winter days at one Finnish site `[measured]`.
- **At HF** the only structure found is second-hand: a lightning flash of
  about 200 ms with about four strokes some 40 ms apart, from a patent, and a
  mean of about 190 µs of 3 MHz radiation per first return stroke in 346
  strokes `[measured]`, both from a search summary; the papers were not
  opened. [F12] notes return strokes about 50 ms apart. Flash rates per
  storm and the duration of a local storm's noise rise at HF were not found.
- Recommendation ITU-R P.372 gives amplitude statistics and their hourly
  and seasonal deciles ([F50]), not durations.

For a receiver that sums energy over a word, a burst is a brief interval in
which the noise, not the signal, changes by tens of decibels. [OTHR] and
the earlier [long-duration note](../../../algorithms-matrixModem/fsk-long-duration.md)
explain why such intervals must be bounded or erased before summing.

### 5.4 Noise that falls with the signal

During the fadeout of section 4.1 the noise fell 12 dB, because most rural
HF noise is itself propagated. Absorption events therefore cost less in
signal-to-noise ratio at a site limited by distant noise than at a site
limited by local man-made noise `[measured]`, one event; the generalization
is `[review inference]` and is also made in [O1].

## 6 LF, MF, VLF and below 9 kHz

### 6.1 Night fading at LF and MF: measured durations

Recommendation ITU-R P.1321-5 (opened) reports two years of night records
on two links at mid-latitudes of the eastern hemisphere at a sunspot number
of about 40: LF, 155 kHz over 1,550 km; MF, 539 kHz over 860 km.

| Quantity | LF 155 kHz | MF 539 kHz | Label |
| --- | --- | --- | --- |
| Fades below the lower decile, per hour, 18 h to 03 h | 1.5 to 2.6 | 1.5 to 2.5 | `[standard]` from `[measured]` |
| Excesses above the median, per hour | 2.3 to 4.6 | 1.8 to 3.5 | `[standard]` |
| Gamma law for lower-decile fade duration (minutes) | α = 2.00, λ = 0.67 | α = 3.30, λ = 1.13 | `[standard]` |
| Mean, median fade | 3.0, 2.5 min | 2.9, 2.6 min | `[derived]` |
| 10% of fades longer than | 5.8 min | 5.1 min | `[derived]` |
| 1% longer than | 9.9 min | 7.9 min | `[derived]` |
| 0.1% longer than | 13.8 min | 10.4 min | `[derived]` |
| Median length of an excess above the median | 5 min | 4 min | `[standard]` |

The counts and the mean durations multiply to 7.5 to 13% of the time, which
agrees with the 10% that "lower decile" means `[derived]` (script block F).
The Recommendation does not state the depth of the lower decile in decibels
for these links. Elsewhere it gives, for night sky-wave modes, hourly
medians that vary from night to night with a semi-interdecile range of 3.5
to 9 dB, and within the hour a log-normal law of about 3 dB standard
deviation per mode and a fading rate of 10 to 30 fades an hour `[standard]`
(§4.3), noting that measurement data are few. For a 3 dB log-normal law the
lower decile is 3.8 dB below the median `[derived]` (derived here:
1.28 × 3).

Where ground wave and sky wave are of similar strength the fading is
particularly severe; this "night fading zone" has often set the range limit
of good MF broadcasting `[standard]` (§3). The ITU handbook
gives about 10 fades an hour at 1 MHz on long E-layer paths in Europe and
about three times that in Japan, proportional to frequency, and faster when
F-layer reflections or two comparable modes are present `[documentation]`
(§5.2.1).

### 6.2 VLF and LF: day and night

By day the sky wave behaves like a mirror reflection with nearly constant
amplitude. At night the amplitude distribution is closer to log-normal than
to Rayleigh, and the fading has two parts: a dominant one with a nearly
constant quasi-period of about 7 minutes, independent of frequency, and a smaller, faster one whose speed is proportional to
frequency and which grows and can dominate during magnetic storms
`[documentation]` (ITU-R Handbook, §4.2.4). The handbook gives no depths.

Below 9 kHz, as recorded in [F10]: night-to-night changes of about ±2 dB on
long paths `[operator report]`; on one 168 km path at 5.17 kHz, night nulls
of 10 to 40 dB lasting tens of minutes `[operator report]`, read from a plot
at 600 s resolution; no published statistics of night fading of a carrier
below 9 kHz were found.

### 6.3 Sunrise and sunset

As recorded in [F10]: when the terminator crosses a long VLF path the
amplitude passes through successive modal minima, 4 to 8 dB deep and of the
order of an hour long at 10.2 to 13.6 kHz on 9 to 10 Mm paths `[measured]`,
plot readings; the whole transition takes about 9 hours each way on an
8.7 Mm path; a minimum of at least 20 dB at local sunrise was seen on the
168 km 5.17 kHz path `[operator report]`. The ITU handbook confirms that
modal interference fixes when the signal minima and the phase steps occur
during sunrise and sunset `[documentation]` (§4.3). These fades
recur every day at predictable times. Section 4.5 gives the MF dusk and
dawn rates.

### 6.4 Sudden disturbances at VLF and LF

- **Solar flares.** The effects usually last some tens of minutes to about
  an hour; the onset (2 to 10 minutes) is much faster than the recovery (0.3
  to 3 hours) `[documentation]` (ITU-R Handbook, §4.2.5). In 500
  sudden phase anomalies at 10.2 kHz the phase peaked in about 6 minutes and
  durations clustered around 40 to 49 minutes; about one a day is seen
  somewhere at a sunspot number near 85 `[measured]`, as recorded in [F10].
  The amplitude can rise or fall (−6 dB to +2 dB in one example at 5.17 kHz,
  [F10]).
- **Polar cap events.** A large event disturbs mid-latitude paths for up to
  a few hours and high-latitude trans-polar VLF paths for 10 to 20 days
  `[documentation]` (same section).
- **Electron precipitation in storms** gives irregular variations at night
  with quasi-periods of tens of minutes (same section).
- **Lightning-induced precipitation**, as recorded in [F10], at 24 to
  41 kHz: amplitude changes of 0.5 to 10 dB with onset in 0.5 to 5 s and
  recovery in 10 to 100 s; 81 events of 0.5 dB or more in four hours on one
  night `[measured]`.

### 6.5 Words that last hours

Below 9 kHz a single word can last hours to days (brief). Against such a
word every item of this section is short: a 3-minute fade, a one-hour
terminator minimum, a 45-minute flare anomaly. Against a 20 s or 123 s word
at LF or MF, a 3-minute fade removes whole words. Which of the two applies
is a property of the chosen waveform, not of the path `[review inference]`.

## 7 VHF and UHF weak-signal paths

### 7.1 Earth-Moon-Earth at 144 and 432 MHz

Source for this section unless stated: the Earth-Moon-Earth chapter of the
ARRL Handbook 2010 by J. Taylor (opened).

- **Libration fading** is Rayleigh fading from the many reflecting regions
  of the Moon. Typical coherence times are several seconds at 144 MHz and a
  few tenths of a second at 1,296 MHz; at 144 MHz peaks last a few seconds,
  long enough for several Morse characters, while at 432 MHz peaks and
  dropouts are about as long as one character `[operator report]`. Fading is fastest with the Moon near the
  meridian and slowest near moonrise and moonset. Measured echo widths at
  half power are 2.3 ± 0.3 Hz at 432 MHz `[measured]`, one station, one day,
  as recorded in [F41]. Treated as a Gaussian spectrum, that is `D` of about
  2 Hz at 432 MHz and, scaled by frequency, about 0.65 Hz at 144 MHz; the
  handbook's own figure for 144 MHz is of order 0.2 Hz. The average −10 dB
  fade is then about 0.1 s every second at 432 MHz and 0.3 to 0.9 s every 3
  to 10 s at 144 MHz `[derived]` (derived here from `0.188/D` and
  `1/(0.507·D)`). The echo spectrum is sharply peaked with weak wings ([F41]),
  not Gaussian, so these are orders of magnitude.
- **Faraday rotation.** A linearly polarized wave is rotated by the
  ionosphere, and a linear antenna receives `cos²` of the misalignment.
  By day the rotation can reach a full turn at 432 MHz and many turns at
  144 MHz; at 432 MHz it may stay nearly constant for several hours, while
  on lower bands it changes significantly within 30 minutes or less, most of
  all near sunrise or sunset at one end `[operator report]`. Measured on
  one evening after sunset at 144 MHz, a station's own echo polarization
  (two passes through the ionosphere) turned through three full
  turns in five hours, and 432 MHz followed at one ninth of that
  `[measured]`, as recorded in [F41]. At that rate a null recurs every 50
  minutes at 144 MHz; the signal is below −3 dB for 25 minutes of each 50,
  below −10 dB for 10 minutes and below −15 dB for 5.7 minutes `[derived]`
  (script block H). At 432 MHz the same turn takes nine times as long: a null
  every 7.5 hours, 92 minutes below −10 dB `[derived]`. The Moon
  depolarizes, so the cross-polarized echo is usually 15 dB or more below
  the principal one and a null need not go deeper than that
  `[operator report]`.
- **One-way propagation.** With widely separated stations the geometric
  polarization offset adds to the Faraday rotation in one direction and
  subtracts in the other, so one station can copy the other and not the
  reverse until the rotation changes `[operator report]`. For a
  one-way link this is simply a long null.
- **Ground reflection.** Reflections can add up to 6 dB at
  elevations where they are in phase `[operator report]`, and cancel in
  between. For a horizontally polarized antenna 10 m above flat ground at
  144 MHz the lobes are about 6° apart, and the Moon near the horizon at
  latitude 45° crosses one in about half an hour `[review inference]`
  (derived here: `λ/(2h)` = 2.07/20 = 0.10 rad; elevation rate at most
  15°/h × cos 45°).
- **Sky noise.** At 144 MHz the sky noise behind the Moon rises to as much
  as ten times its average for about five days each month `[documentation]`, as
  recorded in [F41]: up to 10 dB more noise for days, on a monthly cycle.
- **Scintillation.** Ionospheric scintillation matters mainly on paths
  through the night-time equatorial zone or the auroral regions, with fading
  rates from a fraction of a hertz to several hertz `[operator report]`. The
  ITU handbook, writing of satellite paths in general, gives a fading rate
  of about 0.1 to 1 Hz and events that begin after local sunset and last
  from 30 minutes to hours `[documentation]` (§7.4.2).

### 7.2 Troposcatter

Recommendation ITU-R P.617-6 (opened), written for frequencies above
30 MHz, with fading-rate data at 2 GHz.

- **Fast fading.** Over periods up to about 5 minutes the rapid variations
  are approximately Rayleigh distributed (§4). They run at a few fades a
  minute at the lower frequencies and a few hertz at UHF; the median rate
  rises nearly in proportion to path length and to carrier frequency; the
  few measurements available, at 2 GHz, give median rates of about 20 to 30
  fades a minute when the hourly median loss is above the long-term median
  `[standard]` (Attachment 1, §2). Scaled by frequency alone, that is 4.3 to
  6.5 fades a minute at 432 MHz, 1.5 to 2.2 at 145 MHz and 0.5 to 0.75 at
  50 MHz, and average −10 dB fades of 1.3 to 1.9 s every 13 to 20 s at
  432 MHz, 3.8 to 5.7 s every 40 to 60 s at 145 MHz and 11 to 17 s every 2
  to 3 minutes at 50 MHz `[derived]` (script block G; scaling law from the
  Recommendation, same path length assumed, counts taken as median
  crossings).
- **Fading is fastest when the signal is weakest**: the rate is greatest in
  hours whose median loss exceeds the long-term median, and lowest when
  ducting dominates `[standard]`.
- **Slow variation.** Hourly medians are log-normal with standard deviations
  of about 4 to 8 dB by climate; diurnal range 5 to 10 dB
  in summer on 100 to 200 km land paths, weakest in the afternoon; monthly
  medians 10 to 15 dB higher loss in winter on 150 to 250 km land paths
  `[standard]`.
- **Sudden events.** Sudden, deep and rapid fading has been observed as a
  weather front crosses a link, and aircraft reflections can cause
  pronounced rapid fading `[standard]`. No durations are given.

### 7.3 Meteor scatter

All figures as recorded in [MB]. On a 50 MHz, 1,300 km link with 500 W and
17 dBi antennas, one sample hour had 564 trails with mean duration 413 ms
and mean wait 6.5 s, and the signal was 6 dB or more above the background
for 6.4% of the time `[measured]` (Spann, 1987). 188 of the 564 lasted 50 ms
or less. Arrivals are Poisson and durations exponential `[measured]`.
Durations scale as the inverse square of frequency; under 70 ms is common at
144 MHz. Overdense trails last longer (most returns longer than 1 s; the
longest seen exceeded 40 s) and fade 1 to 2.5 times a second. The rate
varies about 4 to 1 over the day and similarly over the year.

With exponential waits, 10% of waits exceed 15 s and 1% exceed 30 s on that
link `[derived]`. At 100 mW without antenna gain [MB] calculates about two
usable trails an hour; then half of all waits exceed 21 minutes, 10% exceed
69 minutes and 1% exceed 2.3 hours `[derived]` (script block J). On this
path the signal is absent for most of any transmission, and a message is
whatever the trails happen to carry.

### 7.4 Aircraft scatter

An aircraft closely in line between two stations typically gives, for a few
minutes, signals 20 to 30 dB stronger than expected on 400 to 800 km paths
at 144 and 432 MHz; an earlier report gives peaks of 30 dB or more lasting
from a few minutes to tens of minutes `[operator report]` (Moncur, abridged GippsTech 2000
paper; opened). A search summary of another amateur page says the signal
rises or falls within a second or two as the aircraft enters or leaves
`[operator report]`, second-hand. Doppler sweeps through zero during the
pass ([F25]). No statistics of how often a given path is crossed were found.
Between aircraft the path is troposcatter (section 7.2).

### 7.5 Aurora, sporadic E and other ionospheric modes at VHF

From Table 8.1 of the ITU handbook `[documentation]`: auroral reflections
accompany geomagnetic disturbances, typically when the local K index reaches
5 or more; they sound rough because of multiple Doppler shifts, and an
opening normally lasts a few hours, often from afternoon to midnight.
Sporadic-E reflections begin and end suddenly and last minutes or hours.
Meteoric reflections are bursts lasting from a fraction of a second to
several minutes, most frequent at 06 h and least at 18 h local time.

## 8 A terminal that moves on HF or VHF

The search for measurements of an HF terminal on the move found titles and
abstracts only: a 2017 US Navy report on a mobile wideband near-vertical HF
channel (not opened: access refused), a 1984 NTIA report of HF ground-wave
loss measured from a van over paths up to 45 km through open, suburban and
forested terrain (abstract only), and an IEEE paper on a whip on a jeep
whose search summary says that tilting the whip changed the short-path
sky-wave signal by several decibels `[measured]`, second-hand. No fade
durations came from any of them. What follows is standard guidance and
arithmetic.

- **Local multipath at VHF.** Around a receiver the field forms an
  interference pattern whose minima are at least half a wavelength apart; in
  urban or forested areas it is approximately Rayleigh over a few tens of
  wavelengths, and fades of 30 dB or more below the mean are common; moving
  vehicles nearby make even a stationary receiver fade `[standard]`
  (Recommendation ITU-R P.1406-2, §3.3; opened). Turned into time with the
  classical isotropic-scattering model `[derived]` (script block I):

  | Frequency | Speed | Half-wavelength crossed in | Average −10 dB fade | Between such fades |
  | --- | --- | --- | --- | --- |
  | 145 MHz | walk, 1.4 m/s | 0.74 s | 0.20 s | 2.1 s |
  | 145 MHz | vehicle, 25 m/s | 41 ms | 11 ms | 0.12 s |
  | 435 MHz | walk | 0.25 s | 65 ms | 0.69 s |
  | 435 MHz | vehicle | 14 ms | 3.7 ms | 38 ms |
  | 50 MHz | walk | 2.1 s | 0.57 s | 6.0 s |
  | 14 MHz | walk | 7.6 s | 2.0 s | 21 s |
  | 7 MHz | walk | 15 s | 4.0 s | 42 s |
  | 7 MHz | vehicle | 0.84 s | 0.22 s | 2.4 s |
  | 475 kHz | vehicle | 13 s | 3.4 s | 35 s |

  At HF and below the surroundings are seldom many wavelengths across, so
  the lower rows are a bound on how fast local structure can be crossed, not
  a prediction of Rayleigh fading.
- **Shadowing at VHF.** Median levels over about 40 wavelengths are
  log-normal from place to place, with a standard deviation of 5.3 dB at
  145 MHz and 5.9 dB at 435 MHz over a large flat urban area, 2.8 and 3.4 dB
  over a small area, and 8 to 15 dB in rural terrain with 20 to 150 m of
  height variation `[standard]`, `[derived]` (P.1406-2 equations 1 to 3,
  script block I). The Recommendation gives no correlation distance; the
  time a shadow lasts is the size of the obstacle divided by the speed.
  Building entry loss ranges from a few to many tens of decibels and body
  loss depends on frequency and on where the set is worn `[standard]`
  (§6; the body-loss figure is a plot and was not read). At a fixed place
  the level also varies in time with a standard deviation of 3 dB at 50 km
  and 7 dB at 100 km at VHF, and 2 and 5 dB at UHF over land `[standard]`
  (§8, Table 3); no time scale is given. The blockage,
  vegetation and building-entry reviews of this pass cover these in depth.
- **Sky-wave pattern on the ground.** For a single one-hop F mode space
  diversity becomes effective at antenna separations of 1,000 m or more
  `[documentation]` (ITU-R Handbook, §6.5.1.2). A walker covers 1 km in 12
  minutes and a vehicle at 25 m/s in 40 s `[derived]`, so on a quiet path
  motion adds little to the fading for a walker and may add a component of
  tens of seconds for a vehicle `[review inference]`. Ground-level fading
  was found to decorrelate within 32 km, abstract only, as recorded in [O1].
- **Ground wave at LF and MF.** Levels between places about 1 km apart vary
  log-normally with a standard deviation of 3.7 dB; in city streets about
  4 dB; in dense city centres within 1 km of the transmitter 7 to 8 dB;
  inside buildings the extra loss reaches 20 dB in rare cases `[standard]`
  (P.1321-5, §4.2).
- **Whip and body.** A handheld or vehicle whip changes its pattern and
  polarization coupling as it tilts; on sky-wave paths the wave polarization
  itself rotates (section 2.4). No measured time series was found.

## 9 Table by path type

Columns: cause; depth; duration of one loss; time between losses; whether
regular; share of time lost; class (M moderate, S severe, W worst); label;
section. "Model" means the Rayleigh formulas of section 2. Where a cell
says "not found", the searches of this pass and the earlier notes gave no
figure.

### 9.1 HF sky wave, 3 to 30 MHz

| Cause | Depth (dB) | One loss lasts | Between losses | Regular? | Share of time | Class | Label | § |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Fast fading, quiet path (`D` 0.01–0.1 Hz) | 10 for 9.5% of time, 20 for 1% | 1.9–19 s at −10 dB; 1% of deep fades 4× longer | 20–200 s | irregular; deep fades nearly random | 9.5% below −10 dB | M | `[derived]`, model | 2.1–2.2 |
| Fast fading, disturbed (`D` 0.5–1 Hz) | same law | 0.19–0.38 s | 2–4 s | irregular | 9.5% | M | `[derived]` | 2.1 |
| Flutter, high latitude or equatorial (`D` 10–57 Hz) | same law; deep enough to bury the signal | 3–19 ms | 35–200 ms | irregular within a nightly block | 9.5% within the block | S–W | `[derived]`; `[documentation]` | 2.1, 2.5 |
| Two-ray beat (wave pair or mode pair) | 7 (6 dB ratio) to unbounded (equal rays) | 14% of the period: 0.8 s to 4.8 min | 5.7 s to 2,000 s | regular while the modes hold | 14% below −10 dB, 4.5% below −20 dB | M–S | `[derived]` from `[measured]` shifts | 2.4 |
| Intermediate variation, good link | 4 s.d.; swings 10–20 in ≤ 2 min | below −6 dB: mean 3 s, 1% over 16 s | 80 an hour below −6 dB | irregular | 6.6% below −6 dB, 0.6% below −10 dB | M | `[measured]` swings; `[simulated]` durations | 3.1–3.2 |
| Intermediate variation, poor link | not stated | 1–10 min | minutes | irregular | 1–20% of seconds below the slowest data rate | S | `[measured]` | 3.1 |
| Focusing by travelling disturbances | 20–30 on single modes | minutes to tens of minutes | 15–60 min; 1–3 h | quasi-periodic | not found | S | `[documentation]`; depth second-hand | 3.3 |
| Hour-to-hour and day-to-day level | lower decile 8 (hour), 8–17 (day) | an hour; a day | — | not stationary | 10% by definition | M–S | `[standard]` | 3.4 |
| Short-wave fadeout | over 40 at 7 MHz in one X1.6 event; less at higher frequency | mean 13–39 min by class; 90th percentile 30–123 min; up to 3 h | M1 or more: 48 h on average over a cycle; clustered | irregular; sudden onset, slow recovery | at least 0.6% of all hours (M1 or more) | S–W | `[modelled]`, `[measured]`, `[derived]` | 4.1 |
| Polar cap absorption (polar paths) | 10–20 at 30 MHz; over 100 possible at HF | mean 8 h to 1.6 days; up to days | 0–14 a year | irregular | 1.7–8.7% of the year by sunspot number | W | `[documentation]`, `[measured]`, `[derived]` | 4.2 |
| Auroral absorption (auroral paths) | median allowance 16–21 ([F30]) | enhancements of minutes to hours, average 30 min, inside events of 5–12 h | 40 moderate events a cycle; nightly in activity | irregular | not found as a share | S | `[documentation]`, `[measured]` | 4.3 |
| Storm depression | band unusable | mean 5.5–8.5 h; up to days | 200 moderate a cycle | irregular | not found as a share | W | `[measured]` | 4.4 |
| Loss of the layer at dusk; return at dawn | 45–50 with scatter remaining (one 7 MHz link) | all night on a fixed frequency | daily | regular in time of day; abrupt; may oscillate | up to about half of each day | W | `[measured]` one link; `[documentation]` | 4.5 |
| Sporadic-E blanketing or opening | up to 60 (VHF review) | minutes or hours; 40% under 2 min | summer days and evenings | irregular; sudden onset and end | by P.534 maps | M–S | `[documentation]`, `[measured]` | 4.6 |

### 9.2 MF and LF sky wave, and VLF

| Cause | Depth (dB) | One loss lasts | Between losses | Regular? | Share of time | Class | Label | § |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Night fading, LF 155 kHz and MF 539 kHz | below the lower decile (about 4 for a 3 dB log-normal mode) | mean 3 min; 10% over 5–6 min; 1% over 8–10 min | 1.5–2.6 an hour | irregular | 10% by definition | M | `[standard]` from `[measured]`; `[derived]` | 6.1 |
| Night fading zone (ground wave ≈ sky wave) | particularly severe; two-ray | minutes (10–30 fades an hour) | 2–6 min | quasi-regular | up to 14% below −10 dB | S | `[standard]`; `[derived]` | 6.1, 2.4 |
| MF dusk and dawn | 19 at dusk, 26 at dawn over 2 h; 43 day to night ([F30]) | the whole day or night | daily | regular; 0.1–0.3 dB/min | half of each day | W for a fixed plan | `[derived]` from `[standard]` | 4.5 |
| VLF/LF night fading | not given | quasi-period about 7 min | 7 min | quasi-periodic | not found | M | `[documentation]` | 6.2 |
| Short-path night nulls below 9 kHz | 10–40 | tens of minutes | several a night | irregular | not found | S | `[operator report]`, one path | 6.2 |
| Terminator minima, long VLF paths | 4–8; at least 20 on one short path | about 1 h | twice a day | regular | about 8% of a day | M–S | `[measured]`, plot readings | 6.3 |
| Flare anomaly at VLF/LF | amplitude −6 to +2 in one example; mainly phase | onset 2–10 min, recovery 0.3–3 h; typical 40–49 min | about one a day world-wide at sunspot number 85 | irregular | — | M | `[documentation]`, `[measured]` | 6.4 |
| Polar cap and storm effects, polar VLF paths | attenuation rises (not quantified) | hours to 10–20 days | by solar activity | irregular | — | W | `[documentation]` | 6.4 |
| Lightning-induced precipitation | 0.5–10 | onset 0.5–5 s, recovery 10–100 s | up to 81 in 4 h on an active night | irregular | — | M | `[measured]`, 24–41 kHz | 6.4 |

### 9.3 VHF and UHF weak-signal paths

| Cause | Depth (dB) | One loss lasts | Between losses | Regular? | Share of time | Class | Label | § |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Earth-Moon-Earth libration, 144 MHz | Rayleigh law | 0.3–0.9 s at −10 dB | 3–10 s | irregular | 9.5% below −10 dB | M | `[derived]`; `[operator report]` | 7.1 |
| Earth-Moon-Earth libration, 432 MHz | Rayleigh law | about 0.1 s | about 1 s | irregular | 9.5% | M | `[derived]` from `[measured]` width | 7.1 |
| Faraday null, linear antennas, 144 MHz | to about 15 | 10 min below −10 dB on one measured evening | 50 min that evening; changes within 30 min or less | quasi-regular | 20% below −10 dB, 50% below −3 dB | S | `[derived]` from `[measured]`; `[operator report]` | 7.1 |
| Faraday null, 432 MHz | to about 15 | about 1.5 h below −10 dB | hours | slow | same shares over a long time | S | `[derived]` | 7.1 |
| Ground-reflection lobes | +6 to a deep null | minutes | about half an hour near the horizon | regular | — | M | `[operator report]`; `[review inference]` | 7.1 |
| Sky noise behind the Moon, 144 MHz | noise up to 10 higher | about 5 days | monthly | regular | about 16% of the month | S | `[documentation]` | 7.1 |
| Troposcatter fast fading, 145 MHz | Rayleigh law | 3.8–5.7 s at −10 dB | 40–60 s | irregular | 9.5% | M | `[derived]` from `[standard]`, scaled | 7.2 |
| Troposcatter fast fading, 432 MHz | Rayleigh law | 1.3–1.9 s | 13–20 s | irregular | 9.5% | M | `[derived]`, scaled | 7.2 |
| Troposcatter slow variation | s.d. 4–8; diurnal 5–10; seasonal 10–15 | hours to months | — | diurnal and seasonal parts regular | — | M–S | `[standard]` | 7.2 |
| Frontal passage on a troposcatter path | sudden, deep and rapid | not given | weather | irregular | — | S | `[standard]` | 7.2 |
| Meteor scatter, 500 W and 17 dBi | path absent between trails | mean wait 6.5 s; 1% over 30 s | mean burst 0.41 s | random (Poisson) | absent 93.6% | — | `[measured]`; `[derived]` | 7.3 |
| Meteor scatter, 100 mW, no gain | path absent between trails | mean wait 30 min; 1% over 2.3 h | under a second per trail | random | absent nearly always | W | `[derived]` from [MB] | 7.3 |
| Aircraft enhancement | +20 to +30 while present | present a few minutes, to tens of minutes | by air traffic | irregular | — | — | `[operator report]` | 7.4 |
| Auroral scatter | fades at 50–200 a second | opening of a few hours | when K is 5 or more | irregular | — | S | `[documentation]`; `[measured]` second-hand | 7.5, 2.5 |

### 9.4 Noise and other signals, any path

| Cause | Depth (dB) | One loss lasts | Between losses | Regular? | Share of time | Class | Label | § |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Another user on a 3 kHz HF channel | over 10 above the floor (definition) | at least minutes (definition); one 550 s episode seen | — | irregular; follows propagation | 8–66% at 2–9 MHz by hour; 4% at 16–29 MHz | M–S | `[measured]`, grey | 5.1 |
| Over-the-horizon radar | 23–66 above noise | 2.5–10 s bursts, or hours | — | regular sweeps inside a burst | in-band duty 7–70% in the cases simulated in [OTHR] | S–W | `[operator report]` ([OTHR]) | 5.2 |
| Chirp sounder | strong | about 30 ms in 3 kHz | 5–30 min | regular | at most 10⁻⁴ | M | `[derived]` | 5.2 |
| FT8 station on the frequency | by level | 12.64 s | 17.36 s | regular | 42% | M–S | `[documentation]`; `[review inference]` | 5.2 |
| Lightning burst (ELF, below 9 kHz) | lifts a 2-min average 5–30 | under 2 s; clusters about 1 s | 1.7–4.7 clusters a second above 20–5× mean (26 kHz) | irregular, clustered | pulse duty 2–7% | M–S | `[measured]` ([F12]) | 5.3 |
| Lightning at HF | not found | flash about 0.2 s, about four strokes | not found | irregular | not found | — | second-hand | 5.3 |
| High-latitude natural emissions below 9 kHz | masks sferics | bursts of 1–3 min; events of hours | on most winter days at one site | irregular | — | S | `[measured]` ([F12]) | 5.3 |

### 9.5 A moving terminal

| Cause | Depth (dB) | One loss lasts | Between losses | Regular? | Share of time | Class | Label | § |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Local multipath, 145 MHz, walking | Rayleigh law in clutter | 0.2 s at −10 dB | 2 s | irregular | 9.5% | M | `[derived]`, model | 8 |
| Local multipath, 435 MHz, walking | Rayleigh law | 65 ms | 0.7 s | irregular | 9.5% | M | `[derived]` | 8 |
| Local multipath, 145/435 MHz, vehicle | Rayleigh law | 11 ms / 3.7 ms | 0.12 s / 38 ms | irregular | 9.5% | M | `[derived]` | 8 |
| Shadowing at VHF | s.d. 5–6 urban, 8–15 rural terrain | obstacle size ÷ speed | — | irregular | — | S | `[standard]`, `[derived]` | 8 |
| Local structure at HF, walking | not found | at most one half-wavelength: 7.6–30 s at 14–3.6 MHz | — | — | — | M | `[derived]` bound | 8 |
| Place-to-place at LF and MF | s.d. 3.7; 7–8 dense city; up to 20 indoors (rare) | about 1 km of travel | — | irregular | — | M–S | `[standard]` | 8 |

## 10 Sources and reading status

**Opened** (fetched, converted to text, read in the passages cited):

- ITU-R, *Handbook: The ionosphere and its effects on radiowave
  propagation*, 1998 (file dated 2002), 170 pages.
  <https://www.itu.int/dms_pub/itu-r/opb/hdb/R-HDB-32-1998-PDF-E.pdf>.
  Read: §§2.2.4, 2.3.2.6, 2.6.1.2, 2.6.2.2, 4.2.4, 4.2.5, 4.3, 5.2, 6.5,
  7.3.6, Table 8.1. Figures 2.6 and 2.7 (auroral absorption maps) are images
  and were not read.
- Recommendation ITU-R P.1321-5 (07/2015), *Propagation factors affecting
  systems using digital modulation techniques at LF and MF*.
  <https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.1321-5-201507-I!!PDF-E.pdf>.
  Read: §§3, 4, Appendix 2. Equation 1 (median-level excess law) was garbled
  in extraction and is not used.
- Recommendation ITU-R P.617-6 (09/2025), *Propagation prediction techniques
  and data required for the design of trans-horizon radio-relay systems*.
  <https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.617-6-202509-I!!PDF-E.pdf>.
  Read: §4, §7, Attachment 1 §§1–2.
- Recommendation ITU-R P.1406-2 (07/2015), *Propagation effects relating to
  terrestrial land mobile and broadcasting services in the VHF and UHF
  bands*.
  <https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.1406-2-201507-I!!PDF-E.pdf>.
  Read: §§3, 6.
- Recommendation ITU-R P.534-6 (09/2021), *Method for calculating sporadic-E
  field strength*.
  <https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.534-6-202109-I!!PDF-E.pdf>.
  Read: §4 and the figure captions only.
- Report ITU-R F.2061 (2006), HF fixed radiocommunication systems.
  <https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-F.2061-2006-PDF-E.pdf>.
  Read: §2.2; it has no durations and is not otherwise cited.
- Salaman, R. K., *Historical survey of fading at medium and high radio
  frequencies*, NBS Technical Note 133, 1962.
  <https://nvlpubs.nist.gov/nistpubs/Legacy/TN/nbstechnicalnote133.pdf>.
  Read: the survey text; the works it cites are second-hand.
- Kille, S. (Isode Ltd), "Optimizing applications and data links for HF
  radio intermediate term variation: can you ride the wave?". The copy has
  no printed date; its references were accessed in May 2016, and [NS]
  records it as a Nordic HF conference paper of 2016.
  <https://www.isode.com/wp-content/uploads/2025/11/Nordic-ITV-Paper.pdf>.
  Read in full. Grey literature from a vendor.
- Isode Ltd, "Measurements of skywave HF radio intermediate term variation
  and implications for optimizing link performance", white paper, December
  2014 (date from Kille's reference list).
  <https://www.isode.com/whitepaper/measurements-of-skywave-hf-radio-intermediate-term-variation-and-implications-for-optimizing-link-performance/>.
  Read as a tool summary of the web page only.
- Witvliet, B. A., "Near Vertical Incidence Skywave: the propagation
  mechanism, the impact of antenna, backscatter and solar flares", Nordic HF
  conference, 2022.
  <https://ris.utwente.nl/ws/portalfiles/portal/284844584/2022_Witvliet_NVIS_Nordic_HF.pdf>.
  Read: §3.1.
- Miller, E., and Frissell, N. A., "About traveling ionospheric
  disturbances", *QST*, August 2025.
  <https://hamsci.org/sites/default/files/article/file/QST0825%20Miller-Frissell%20About%20TIDs.pdf>.
  Read in full. Popular article by researchers.
- Taylor, J. (K1JT), "Earth-Moon-Earth (EME) communication", chapter 30
  sections of *The ARRL Handbook*, 2010.
  <https://wsjt.sourceforge.io/Hbk_2010_Ch30_EME.pdf>. Read: §§30.9.2–30.9.4,
  30.11.
- Moncur, R. (VK7MO), "Aircraft enhancement: some insights from bistatic
  radar theory", abridged from a GippsTech 2000 paper; magazine and date not
  shown on the copy. <https://n5dux.com/ham/files/pdf/Aircraft%20Enhancement.pdf>.
  Read: introduction, background and conclusions.
- Balint, C., and De Sabata, A., "Measurements of short-time spectrum
  occupancy for ionospheric propagation", 22nd IMEKO TC4 Symposium, Iaşi,
  2017. <https://imeko.org/publications/tc4-2017/IMEKO-TC4-2017-050.pdf>.
  Read in full; the cumulative-distribution figures were not read.
- Bechet, P., et al., "System and measurements for analysis of near vertical
  ionospheric skywave propagation in the high frequency range", *Acta
  Electrotehnica* 56(4), 2015.
  <https://ie.utcluj.ro/files/acta/2015/Number4/paper05_Bechet.pdf>. Read:
  §§3–4.
- Wortendyke, D. R., Barsis, A. P., and Larsen, R. R., NTIA Report 79-30,
  1979. <https://its.ntia.gov/publications/download/79-30_ocr.pdf>. Opened
  and found to concern a 5 GHz microwave link; not used.
- Lombardi, M. A., and Nelson, G. K., "WWVB: a half century of delivering
  accurate frequency and time by radio", *J. Res. NIST* 119, 2014.
  <https://nvlpubs.nist.gov/nistpubs/jres/119/jres.119.004.pdf>. Searched
  for sunrise and sunset fade data; none found; not used.

**Abstract only:**

- Adams, J. E., et al., *Measurements and predictions of HF ground wave
  radio propagation over irregular, inhomogeneous terrain*, NTIA TR-84-151,
  1984. <https://its.ntia.gov/publications/details?pub=2158>.
- Gott, G. F., Dutta, S., and Doany, P., "Analysis of HF interference with
  application to digital communications" (1983), from a search summary.

**Second-hand** (figure read in the citing source named):

- Rao and Somayajulu (1949), Gerson (1954), King (1958): via NBS Technical
  Note 133.
- Hargreaves and Cowley (1967): via the ITU-R Handbook, §7.3.6.1.
- Johnson, E. E., "The Walnut Street model of ionospheric HF radio
  propagation", New Mexico State University, 1997; Furman, W. N., and Koski,
  E., 2008 and 2009: via Kille.
- Vertogradov, G. G., et al., *Radiophysics and Quantum Electronics*, 2005
  (<https://link.springer.com/article/10.1007/s11141-005-0084-8>): via a
  search summary; the page returned an error.
- McArthur (VK3UM), 1985: via Moncur.
- A patent and two papers on lightning radiation at 3 MHz: via a search
  summary; not identified well enough to cite individually.
- Everything marked "as recorded in" a repository note in section 1.1,
  including Fiori et al. (2022, 2023), Liu et al. (2022), Deacon et al.
  (2021), Spann (1987), Watterson et al. (1969), Furman, Nieto and Batts
  (2015), Recommendations ITU-R P.842-5, P.1147-4, P.372 and F.1487, and the
  NOAA space-weather scales. Their links, identifiers and reading status are
  in those notes.

**Formulas recalled, not opened:** Rice, S. O., "Distribution of the
duration of fades in radio transmission: Gaussian noise model", *Bell
System Technical Journal* 37, 1958; Jakes, W. C. (ed.), *Microwave Mobile
Communications*, 1974. The deep-fade law of section 2.2 is tested by the
simulation and matches at −20 dB.

No digital object identifier is recorded in this review, because none was
seen on a source or registry page in this pass.

## 11 Reproduction

All arithmetic is in one standard-library Python 3 script,
[`scripts/review-hf-lf-and-terrestrial-path-interruption-time-structure.py`](scripts/review-hf-lf-and-terrestrial-path-interruption-time-structure.py),
run as `python3 -I <script>`; it takes about 12 seconds and uses fixed
seeds. Its output is
[`scripts/review-hf-lf-and-terrestrial-path-interruption-time-structure.out.txt`](scripts/review-hf-lf-and-terrestrial-path-interruption-time-structure.out.txt).
The values are theoretical or derived, not measurements. Blocks: A level
crossing; B deep-fade duration law; C simulation of the Rayleigh process;
D span against margin; E intermediate-variation model; F LF and MF gamma
laws; G spreads implied by fade counts; H Faraday nulls; I moving terminal;
J slow events; K two-ray fading.

## 12 What a longer span can average out, and what it cannot

This section is `[review inference]` throughout. It sorts the rows of
section 9 by their length against the modem's spans (brief: a word of 5 to
20 s, 123 s or 1,024 s; a group of up to seven interleaved words within
1,024 s; a message of 1 to about 130 words; below 9 kHz a word of hours to
days). It does not design anything.

### 12.1 Three classes

**Class A: short against the span, and statistically steady.** A longer
span averages these, at the rate of section 2.3: the loss shrinks roughly as
the inverse square root of the number of independent fades in the span.

- Fast Rayleigh fading when the span covers many reciprocal Doppler spreads:
  all disturbed HF conditions for any word; quiet HF paths only for spans of
  minutes (3 dB at 99% needs 84 s at 0.1 Hz and 14 minutes at 0.01 Hz).
- Libration fading on Earth-Moon-Earth (fades of 0.1 to 1 s), troposcatter
  fast fading at 432 MHz (seconds), local multipath for a moving VHF
  terminal (tens of milliseconds to a second).
- The ten-second intermediate variation on a good HF link, for spans of
  several minutes (1% loss of 2.7 dB at 300 s under the model).
- Lightning impulses and clusters (under 2 s), chirp-sounder passes and
  oceanographic-radar sweeps, **provided the receiver bounds or erases
  them**; with equal-weight addition one burst can outweigh the whole span
  (section 5.3).
- Below 9 kHz with words of hours: night fading, terminator minima and
  flare anomalies.

**Class B: comparable with a word, short against a long message.** One loss
removes most of a word or several words; only spreading across words, or a
code across words, can average it, and only if the message is several times
longer than the loss.

- Fades on a quiet HF path (2 to 19 s on average at −10 dB, with 1% four
  times longer) against words of 5 to 20 s.
- Two-ray nulls with beat periods of 17 s to 2,000 s (nulls of 2 s to
  5 minutes), and they recur at a fixed spacing.
- Intermediate variation on a poor link (1 to 10 minutes).
- LF and MF night fades (mean 3 minutes, 1% over 8 to 10 minutes, two an
  hour) against 20 s or 123 s words.
- Focusing minima of travelling disturbances (minutes to tens of minutes,
  every 15 to 60 minutes).
- Faraday nulls at 144 MHz (10 minutes in every 50 on the measured
  evening), ground-reflection lobes (about half an hour), troposcatter fades
  at 50 to 145 MHz (4 to 17 s).
- Other users, radar bursts and FT8 transmissions (2.5 s to minutes).
- Waits between meteor trails at useful power (seconds to a minute).

**Class C: as long as the message or longer, or not steady.** No span the
modem can hold averages these. They are a change of state, and the only
remedies in the literature are a different time, frequency or route, or a
message long enough to outlast them.

- Short-wave fadeout (13 to 39 minutes mean, up to hours), polar cap
  absorption (hours to days), auroral absorption events (hours), storm
  depression (hours to days).
- Loss of the reflecting layer at dusk and its return at dawn; the MF day
  and night step; day-to-day deciles of 8 to 17 dB; seasonal and diurnal
  troposcatter changes; sky noise behind the Moon for days; evening
  spread F for hours.
- Meteor waits at 100 mW (half an hour on average, 1% over 2.3 hours);
  Faraday nulls at 432 MHz (about 1.5 hours); a radar that stays for hours.
- Any onset. A fadeout begins within minutes and recovers slowly, so the
  part of a message after the onset is lost as a block; the statistics of
  the first half of a message do not describe the second half.

### 12.2 What can be missing from a transmission of a given length

| Transmission | Losses that can remove a large part of it | Typical part removed |
| --- | --- | --- |
| 10 s (one short word) | one quiet-path fade (2–19 s); one two-ray null (2–11 s); one intermediate excursion (1% over 16 s at −6 dB); a radar burst (2.5–10 s); an FT8 transmission (12.6 s) | up to all of it |
| 2 min (a 123 s word) | quiet-path fading with only 1 to 12 reciprocal spreads in the span (1% lose about 8 dB to 2.5 dB); an LF or MF night fade (3 min); a focusing minimum; a Faraday null at 144 MHz | a tenth to all of it |
| 17 min (1,024 s) | an LF or MF fade (18% typically, about half for 1% of fades); a focusing minimum (a third to all); a fadeout onset (everything after it); a Faraday null at 144 MHz (10 of the 17 minutes below −10 dB); no meteor trail at all at 100 mW (57% of such windows, derived here as exp(−1,024/1,800)) | a fifth to all of it |
| 3 h | a fadeout (10 to 15% at mean M1 and X1 durations; 68% at the X10 90th percentile); dusk or dawn (everything on the wrong side); an auroral absorption event | a tenth to all of it |
| 24 h | the nightly or daily closure of the band (a quarter to a half or more on a fixed frequency); a storm depression (a quarter to all); polar cap absorption on polar paths (a third to all); two terminator passages at VLF (about 8%) | a tenth to all of it |

### 12.3 What the evidence favours or rules out

Each point is an inference from the sections cited, under their conditions.

1. **A margin in decibels and a tolerated fraction of lost time are the same
   quantity only for an equal-weight energy sum and only on average.** Under
   the Rayleigh model a span must cover about `8/D` for 3 dB to cover 99% of
   spans (section 2.3). A span sized to the mean fade is not enough: the
   duration law has a power-law tail (section 2.2).
2. **The span that matters is set by the slowest steady process present,
   and several are present at once.** On HF they are the Doppler spread
   (milliseconds to tens of seconds), the ten-second variation, the
   minutes-scale variation of poor links, and focusing at 15 to 60 minutes.
   A span that averages the first may sit wholly inside a minimum of the
   last.
3. **Regular losses argue against regular placement.** Two-ray nulls,
   Faraday nulls, ground lobes, radar sweeps and slot-timed users repeat at
   fixed spacings from seconds to an hour. A placement with a fixed period
   can coincide with them; [OTHR] found the same by simulation.
4. **Quiet paths are the hard case for short words.** At 0.01 to 0.1 Hz a
   5 to 20 s word contains at most two reciprocal spreads, so in 1% of words
   the whole word is 6 to 20 dB down (section 2.3). A 13 dB reserve covers
   that single-word loss in 99% of cases only when the word is longer than
   about `0.4/D`.
5. **Losing the end, the beginning or the middle are different events.**
   Onsets of fadeouts, dusk, and a radar arriving remove everything after a
   moment; dawn, an aircraft pass and a band opening supply only a
   beginning or a middle. Nothing found suggests that losses favour any
   particular part of a message, which supports treating every part as
   equally exposed.
6. **Noise rises are losses too, and they are the ones a receiver can
   mishandle.** A burst that lifts a two-minute average by 5 to 30 dB costs
   little if it is bounded and nearly everything if it is summed
   (sections 5.3 and [OTHR]).
7. **For meteor scatter and aircraft scatter the design question is
   inverted**: the path is present for a small part of the time, at moments
   nobody chooses, and the evidence to be collected is whatever arrives
   then.

## 13 What this review does not establish

- **A measured distribution of fade durations or of intervals between fades
  for any HF sky-wave path.** Sections 2.1 to 2.3 are a model. The model was
  validated at HF on parts of three selected, near-stationary intervals.
- **Whether real HF fade durations follow the deep-fade law.** Measured
  spectra are often peaked with heavy tails or made of a few lines ([S1]);
  the first breaks the formula, the second gives regular fading.
- **The parameters of the intermediate variation.** The 4 dB and 10 s are
  second-hand; the measured series are a vendor's modem estimates on three
  links, without frequencies, with clipping and an idle transmitter.
- **The rate at which an HF band closes at dusk**, in decibels per minute.
  The MF rates are from a planning curve.
- **Distributions of focusing depth and duration** for travelling
  disturbances; the 20 to 30 dB figure is second-hand from an abstract.
- **How long a narrow HF bin stays occupied or clear.** The occupancy
  measurements are for 1 or 3 kHz channels at a few sites, and give shares of
  time, not durations.
- **The burst structure of atmospheric noise at HF and MF**, and the length
  and depth of the noise rise from a local thunderstorm.
- **Depths for LF and VLF night fading**, and any statistics below 9 kHz
  beyond single paths read from plots.
- **Faraday and libration statistics on Earth-Moon-Earth** beyond one
  measured evening and one day of echo widths.
- **Troposcatter fading rates at 50 to 432 MHz.** They are scaled from
  2 GHz by a proportionality the Recommendation states for the median rate.
- **Any measured time series for a moving HF terminal, or a handheld one.**
- **Joint behaviour.** The rows of section 9 come from different paths,
  years and instruments. Nothing here says how often two of them coincide.
- **Anything about the modem's own performance.** No modem test, simulation
  of the modem or planner value is involved.

## 14 Searches not run

Fourteen web searches were run, on: measured HF fade-duration and
level-crossing distributions; HF interference durations (Gott, Dutta and
Doany); the 2002 low-latitude fading paper of Rao et al.; the rate of band
closure at dusk (twice, differently worded); amplitude effects of travelling
disturbances; busy and idle durations of HF channels (twice); LF sunrise and
sunset fades; aircraft scatter; mobile HF measurements; the "Walnut Street"
model; sporadic-E blanketing durations; lightning at HF.

Not run, for lack of budget:

- The DAMSON campaign papers (Cannon, Angling, Davies and others) for any
  fade-duration or outage-duration statistics beyond the Doppler and delay
  spreads recorded in the earlier notes.
- CCIR Report 266 (fading) and CCIR Report 304, which Kille cites through
  Goodman as the classical sources on longer-period HF variation.
- Watterson's 1970 paper itself, and the sources of Recommendation ITU-R
  F.1487, for any duration statistics.
- The NOAA D-region absorption prediction documentation and its sources
  (already read for [F30]); riometer studies of auroral absorption spike
  events; occurrence of polar cap absorption by cycle.
- Recommendation ITU-R P.372 and the Spaulding and Middleton papers for the
  time structure of impulsive noise; Watt, *VLF Radio Engineering*; the
  Stanford VLF group's papers beyond those in [F10] and [F12].
- Recommendation ITU-R P.684 for LF sunrise and sunset fades.
- Auroral scatter and trans-equatorial propagation at 144 MHz; aircraft
  traffic statistics for scatter paths; meteor-scatter waiting times at
  144 MHz.
- Libration-fading statistics measured on 144 MHz echoes.
- Gott and Laycock occupancy papers by title, and hidden-Markov models of
  HF channel activity.
- Lightning flash rates and the duration of storm-cell noise at MF and HF.
- Handheld and pedestrian measurements at HF.

## 15 Sources named but not opened

- Gott, Dutta and Doany (1983); Gott, Wong and Dutta, "Occupancy
  measurements across the entire HF spectrum" (AGARD, 1982); the AGARD paper
  at <https://apps.dtic.mil/sti/pdfs/ADP006284.pdf> (access refused); the
  IET paper at
  <https://digital-library.theiet.org/content/journals/10.1049/ip-com_19981711>
  (access refused). *Coordinator's note, added after the review:* that
  address is the publisher's page, not an identifier. The registered
  identifier is doi:10.1049/ip-com:19981711, which Crossref gives as
  Pantjiaros, Wylie, Brown, Gott and Laycock, "Extended UK models for high
  frequency spectral occupancy", *IEE Proceedings - Communications* 145,
  p. 168, 1998. The paper itself remains unread.
- Pederick and Cervera, interference model, *Radio Science*, 2016 (access
  refused at the DST site).
- Rao et al., "HF radio signal fading and atmospheric radio noise
  measurements at low latitudes", *Radio Science* 37, 2002.
- Space and Naval Warfare Systems Center Pacific, Technical Report 3075,
  "Mid-latitude mobile wideband HF-NVIS channel analysis: Part 1", 2017
  (<https://apps.dtic.mil/sti/pdfs/AD1039223.pdf>, access refused).
- The IEEE paper on a whip antenna on a jeep
  (<https://ieeexplore.ieee.org/document/1622011>).
- Vertogradov et al. (2005), full text; Chernogor and Garmash (2022) on
  disturbance periods from oblique HF measurements.
- Johnson (1997); Furman and Koski (2008, 2009); Goodman, *HF
  Communications: Science and Technology* (1992).
- NBS Monograph 80 (Davies), sections on focusing and blackout statistics.
- Report ITU-R TF.2487 (2021) on LF time-signal reception.
- Rice (1958) and Jakes (1974).
- NTIA TR-91-277 (Lemmon and Behm), wideband HF noise and interference.
- Rehr, "Aircraft scatter for the microwave enthusiast"; McArthur (1985).
- A page of the Rutherford Appleton Laboratory on day and night changes of
  the MUF (certificate error).

## 16 Contradictions and doubts

1. **How long interference and polarization fades last.** The ITU handbook
   says a fraction of a second to a few seconds (§6.5.3.1). The same
   handbook gives a 15 to 25 s correlation interval for a single mode
   (§6.5.1.2), and Watterson's measured component shifts give beats of 6 s
   to 2,000 s ([F31]). The quiet-path measurements in [O1] and [S1] support
   the long values. The handbook's short values may describe busy
   multi-mode channels; it does not say.
2. **Which amplitude law applies.** Rayleigh over 3 to 7 minutes,
   log-normal over 30 to 60 minutes and at LF and MF at night,
   Nakagami–Rice for one mode, worse than Rayleigh for two equal rays. The
   level-crossing formulas assume the first. The measured LF and MF fades
   (minutes long) do not fit the 10 to 30 fades an hour that the same
   Recommendation quotes if both are read through the Rayleigh formulas:
   10 to 30 an hour implies −10 dB fades of 17 to 50 s `[derived]`, the
   measured lower-decile fades average 3 minutes. The definitions of a
   "fade" differ.
3. **Fade rate proportional to frequency.** The handbook states it for MF
   and for VLF and LF, and gives 10 an hour at 1 MHz. Scaled, that is 5.4 an
   hour at 539 kHz and 1.6 at 155 kHz. Recommendation P.1321-5 measured 1.8
   to 3.5 median crossings an hour at 539 kHz and 2.3 to 4.6 at 155 kHz: the
   LF link fades more often than the MF link, not less.
4. **The intermediate variation.** The model has a 10 s time constant and
   4 dB; Kille's good links fit it; his poor link, with its strong variation
   over 1 to 10 minutes, does not; and the measurements cover three links,
   with dates given only for the four days of the US runs.
5. **Duration of auroral absorption.** About 30 minutes on average
   (handbook, one enhancement) against means of 5.1 and 12 hours
   (Fiori et al., an event defined by a geomagnetic index). Both can be
   true.
6. **Duration and number of polar cap absorption events.** About two days
   on average and up to four, 0 to 14 a year, above about 60° (handbook
   §2.3.2.6); up to a few days, 10 to 12 a year at solar maximum, above 64°
   (handbook §7.3.6.2); 10 to 20 days for trans-polar VLF paths (handbook
   §4.2.5); up to about ten days ([S1]); a mean of 8 hours for moderate
   events (Fiori et al., in [F30]). The observables and thresholds differ.
7. **Period of travelling disturbances.** An average of 20 minutes
   (handbook), 15 to 60 minutes and 1 to 3 hours (Miller and
   Frissell), 30 minutes to 2 hours for the maximum observed frequency
   (Vertogradov, second-hand), 15 to 30 minutes for focusing fades (Davies,
   in [F31]).
8. **Faraday rotation at 432 MHz.** The ARRL handbook says it may stay
   nearly constant for several hours. The measurement recorded in
   [F41] has 432 MHz turning at one ninth of the 144 MHz rate, about 24° an
   hour that evening `[derived]` (derived here: 3 × 360°/5 h/9), which
   changes the coupling of a linear antenna materially within two hours.
9. **Coherence time at 144 MHz on the Moon path.** Several seconds
   (handbook, from a 0.2 Hz spread) against about 1.3 s, the reciprocal of
   the measured 432 MHz half-power width scaled by frequency. [F40] records the same
   disagreement between the handbook and later measurements.
10. **Occupancy and the brief's "quiet frequency".** Every occupancy figure
    found is for a channel hundreds of times wider than one tone bin, and
    [F50] warns against scaling. Whether a narrow bin inside a busy channel
    is hit depends on the kind of emitter; the evidence does not say how
    often.
11. **Signal loss against signal-to-noise loss.** In the one measured
    fadeout the noise fell 12 dB with a 40 dB signal loss. Event depths
    quoted as absorption overstate the loss of signal-to-noise ratio at
    sites limited by distant noise and not at sites limited by local noise.
12. **Kille's share of lost seconds on the UK links** includes times when
    the modem was idle with no signal, so it is an upper estimate of
    propagation loss, and the text (1% of each run without data) and the
    table (up to 10% of seconds lost at 75 bit/s) do not agree; the US runs, which lost nothing at low rates, were
    only 59 minutes each in daytime.
13. **The brief's 1,024 s limit and the phenomena.** The largest
    interleaved group the brief describes (seven words within 1,024 s) is
    shorter than a focusing cycle, an LF or MF fade cycle (two an hour), a
    Faraday cycle at 144 MHz and every event of section 4. This is a
    statement about time scales, not a criticism of that limit, whose
    reasons lie in receiver memory and search.
14. **Duration of a short-wave fadeout by flare class.** Means of 27 and 39
    minutes for X1 and X10 flares (Fiori et al., 2023, in [S1]) against 68
    and 132 minutes for events at the X1 and X10 thresholds (Fiori et al.,
    2022, in [F30]), and against the fixed 60 and 120 minutes that the NOAA
    absorption product assigns to X1 and X5 flares ([F30]). The definitions
    of the event and of its end differ, and none of the three is a measured
    loss of a particular signal.
15. **The short-time occupancy statistic.** Balint and De Sabata report a
    probability of about 0.85 of at least one free 3 kHz cell in 500 kHz
    near 14 MHz, in a band they also describe as having very low activity.
    The two statements are hard to reconcile unless "free" has a narrower
    meaning in that figure; this review could not resolve it.

# HF, LF and terrestrial paths: how they interrupt a signal

26 December 2026 · research note · evidence: review HT with its script
output, and the calculations of this pass · research only: no modem code,
interface or planner value is changed

Paths that do not pass through a satellite interrupt a narrowband signal on
every time scale from milliseconds to days. **No measured distribution of
fade lengths for an HF sky-wave path was found. The HF fade lengths in this
note come from a model, checked at HF only on parts of three selected
intervals.** **Under that model, the time over which a receiver adds up
energy must cover about 8 reciprocal Doppler spreads for its average power
to stay within 3 dB of the long-term mean in 99% of cases, and about 64 for
1 dB: 84 s and 10.6 minutes on a quiet path with a spread of 0.1 Hz**
`[derived]`. The Doppler spread is the width in hertz over which the path
smears a pure tone, and its reciprocal is the unit of time of the fading: 10
s at 0.1 Hz. The quiet path, not the disturbed one, is therefore the hard
case for a short word. A word is ten message bits sent as one unit, about 5
s, 20 s, 123 s or 1,024 s long, or hours at the longest. HF levels also vary
on slower scales that the model does not contain: measured swings of 10 to
20 dB over about ten seconds, measured variation over 1 to 10 minutes on a
poor link, and focusing with documented periods of 15 minutes to 3 hours.
**The events that close a path are longer than most messages and start
suddenly**: a short-wave fadeout lasts 13 to 39 minutes on average
`[modelled]`, polar cap absorption hours to days, and the loss of the
reflecting layer all night. Many losses are regular, not random: beats
between two rays, polarization nulls, sunrise and sunset, radar cycles.
**The user's statement holds: every loss of the wanted signal described here
happens whether or not anyone else uses the frequency, and the frequency
itself is quiet only on average.** The evidence does not say how often one
narrow tone bin is hit. On the weak-signal VHF paths absence is often the
normal state: at 100 mW a meteor-scatter path is calculated to offer about
two usable trails an hour `[derived]`.

## 1. How to read the figures

**Labels.** Each figure keeps the label the review gave it: `[measured]`,
`[derived]` (arithmetic from stated inputs), `[modelled]`, `[simulated]`,
`[standard]` (an ITU-R Recommendation), `[documentation]` (a handbook or
article), `[operator report]`, `[proven]` (for a stated model), `[bound]`,
`[review inference]`. "Second-hand" means the review read the figure in a
source that cites the original. "Earlier note" means the review took the
figure from an earlier research note of this repository and did not read the
original again. Arithmetic done for this note is marked *derived here* and
shown.

**Sources.** HT is the [evidence review][ht] for these paths, and "HT block
D" is a block of its [script output][ht-out]. CALC is the
[calculations][calc] of this pass. RC is the [review of the repository][rc],
cited for the modem's present layout. Section numbers follow each
abbreviation.
External sources are linked once, with the address the review gives. How
each was read is in [HT §10][ht-10].

**Bands and paths.** HF is high frequency, 3 to 30 MHz. LF, MF and VLF are
low, medium and very low frequency; the measurements used here are at 155
kHz, 539 kHz and 10 to 41 kHz. VHF and UHF are very and ultra high
frequency, here 50, 144 and 432 MHz. A sky wave is returned to the ground by
the ionosphere. A ground wave follows the surface. A mode is one route
through the ionosphere, named by the reflecting layer (E or F) and the
number of reflections (hops). The ionosphere splits a wave into two
polarized parts, the ordinary and the extraordinary wave.

**Terms**, each used in one sense:

| Term | Meaning |
| --- | --- |
| Level | Decibels below the long-term mean power of the signal. The median of a Rayleigh-fading signal is 1.59 dB below that mean |
| Fade | An interval during which the power stays below a stated level. The average fade duration is the mean length of such intervals |
| Level-crossing rate | How many times a second the signal falls through a stated level. Its reciprocal is the average time from the start of one fade to the start of the next |
| Rayleigh fading | The fading of a signal that is the sum of many scattered parts, none of them dominant |
| Doppler spread `D` | The width, in hertz, over which the path smears a pure tone: twice the standard deviation of the Doppler power spectrum. It sets how fast the fading is |
| Reciprocal Doppler spread `1/D` | The unit of time of the fading: 100 s at 0.01 Hz, 10 s at 0.1 Hz, 1 s at 1 Hz |
| Decorrelation time | The time over which the path gain stays correlated above 0.5. Under the model it is `0.375/D` |
| Span | A stretch of time over which the receiver adds up tone energy: one word, or one group of words whose tones are interleaved |
| Span loss | How far the time-averaged power of one span falls below the long-term mean, in dB |
| Lower decile | The level a signal is below for 10% of the time |

**Moderate, severe, worst.** The review marks each row of its tables M
(moderate), S (severe) or W (worst) and gives no criteria for the three.
This note keeps the marks and reads them as follows. *Moderate* is what a
working path does on an ordinary day: the signal is present on average, and
the losses are fades that take about a tenth of the time at −10 dB, or a few
decibels of level. *Severe* is a condition of some days, hours or paths that
removes a large part of an interval the size of a word up to a message, or
tens of decibels, while the path stays open in the long run. *Worst* is a
path that is closed, or a signal that is absent, for hours to days, or a
change of state during the transmission.

## 2. A margin in decibels and the span it needs

**A margin in decibels covers fading only if the receiver adds up energy for
long enough, and "long enough" is counted in reciprocal Doppler spreads:
about 8 for 3 dB and about 64 for 1 dB, in 99% of cases** `[derived]`. This
is a result for a model. Of all the review's findings it bears most directly
on the user's wish that a margin of so many decibels should buy tolerance of
that much loss.

### 2.1 What is counted

A receiver that adds tone energies with equal weight over a span collects,
from the signal, the time average of the path's power over that span ([HT
§2.3][ht-23]). The calculations show that for such a receiver only the total
energy that arrives matters, not which tones carried it: a margin of `M` dB
covers every pattern of loss that leaves at least `10^(−M/10)` of a word's
energy ([CALC §1][calc-1]) `[derived]`. Fading defeats a margin when the
span loss exceeds it. The question is how often that happens for a span of a
given length.

The rule holds on six conditions ([CALC §1.2][calc-12]):

1. The loss is constant over each interval the receiver integrates
   coherently before it takes an energy (section 2.5 says how long that
   interval is).
2. A lost interval holds the ordinary noise and nothing else.
3. The receiver adds raw energies with equal weight, with no normalising,
   clipping or saturation.
4. Timing, frequency and drift are known.
5. The noise level is the same in every tone and is known.
6. The surviving tones still tell the words apart. CALC added this
   condition later in the pass.

The sixth condition limits the rule at large losses ([CALC §5][calc-5]). A
word is sent as 32 labels, each a few keyed equations of the ten message
bits, and a rival word agrees with the true word on some of them.
"Separation loss" is the share of the surviving signal energy that lies in
labels where the true word and its nearest rival differ, in decibels below
all of it. A draw is "ambiguous" when some rival agrees with the true word
on every surviving tone, so that no signal power separates them. At a 13 dB
loss a word of 96 tones keeps five tones: the separation loss is 2.2 dB at
the median (0.74 dB with nothing lost) and 4.0 dB in one case in ten, and
4.3 × 10⁻⁴ of draws are ambiguous. A 32-tone word that loses 95% of its
tones is ambiguous in 69% of draws. These figures are for 32 tone
positions; for 64 the same two rows give 4.5 × 10⁻⁵ and 21%. All are
`[derived]`. They are geometry for random draws of the label equations and
of the surviving tones, with the survivors at full strength. They are not
failure rates.

### 2.2 The model

The gain of the path is one stationary complex Gaussian process (Rayleigh
fading) with a Gaussian Doppler spectrum of spread `D` and a steady
long-term mean. The receiver adds with equal weight and knows nothing about
the fade pattern. The review simulated 1.6 million samples covering 50,000
reciprocal Doppler spreads with a fixed seed. It also fitted a gamma
approximation in which a span of length `T` holds `m` independent looks,
with `m` approaching `1.77·D·T` for long spans ([HT §2.3][ht-23]; HT blocks
C and D). An independent look here is one statistically independent sample
of the fading power. It is not the receiver's coherent look of section 2.5.
The loss shrinks roughly as the inverse square root of the number of
independent fades in the span ([HT §12.1][ht-121]).

The model has no time scale except `1/D`, so every result depends only on
the product of span and spread.

### 2.3 What a span of a given length loses

Span loss exceeded in the stated share of spans, in dB ([HT §2.3][ht-23]).
Values are `[simulated]`, except the 0.1% column from 20 upward and the last
row, which are `[derived]` from the gamma approximation. The second column
is *derived here*: the first divided by 0.1 Hz.

| Span × `D` | Span at 0.1 Hz | 10% of spans lose more than | 1% | 0.1% |
| ---: | ---: | ---: | ---: | ---: |
| 0.25 | 2.5 s | 8.3 | 14.7 | 19.7 |
| 0.5 | 5 s | 6.7 | 11.9 | 16.0 |
| 1 | 10 s | 5.0 | 8.9 | 12.0 |
| 2 | 20 s | 3.5 | 6.3 | 8.4 |
| 5 | 50 s | 2.1 | 3.8 | 5.1 |
| 10 | 100 s | 1.5 | 2.6 | 3.5 |
| 20 | 200 s | 1.0 | 1.8 | 2.5 |
| 50 | 500 s | 0.6 | 1.1 | 1.5 |
| 100 | 1,000 s | 0.4 | 0.8 | 1.1 |
| 1,000 | 10,000 s | 0.13 | 0.24 | 0.32 |

A span much shorter than `1/D` sees a single value of the fading: 10 dB or
more down in 9.5% of cases and 20 dB or more in 1% ([HT §2.1][ht-21])
`[derived]`. The share of a span spent in fade varies in the same way. Over
a long time 9.5% is below −10 dB, but in 1% of spans of length `1/D` more
than 56% of the span is, and at `10/D` still 22% `[simulated]`.

### 2.4 The span a margin needs

The length of span, in reciprocal Doppler spreads, for which the span loss
stays within the margin with the stated probability. The first three columns
are the gamma model (HT block D) `[derived]`. The last is the simulation, as
far as the review or its script reports it `[simulated]`.

| Margin | 90% of spans | 99% | 99.9% | Simulation, 99% |
| ---: | ---: | ---: | ---: | --- |
| 1 dB | 20.4 | 63.6 | 111 | loss of 1.1 dB at 50 and 0.8 dB at 100 |
| 2 dB | 5.76 | 17.4 | 30.2 | loss of 2.6 dB at 10 and 1.8 dB at 20 |
| 3 dB | 2.83 | 8.4 | 14.5 | loss of 3.8 dB at 5 and 2.6 dB at 10 |
| 6 dB | 0.835 | 2.57 | 4.43 | about 2.1 |
| 10 dB | any | 1.11 | 1.97 | about 0.8 |
| 13 dB | any | 0.701 | 1.31 | about 0.4 |

"Any" means that a single value of the fading already meets it. The gamma
model is pessimistic below about `2/D`, so for 6, 10 and 13 dB the simulated
figures are the better ones.

The 99% column in units of time (HT block D, gamma model) `[derived]`.
Section 3.1 says which spread belongs to which path.

| Margin | Span needed | at 0.01 Hz | at 0.1 Hz | at 0.5 Hz | at 1 Hz | at 10 Hz |
| ---: | --- | ---: | ---: | ---: | ---: | ---: |
| 1 dB | `64/D` | 106 min | 10.6 min | 2.1 min | 64 s | 6.4 s |
| 3 dB | `8.4/D` | 14 min | 84 s | 17 s | 8.4 s | 0.84 s |
| 6 dB | `2.6/D` | 4.3 min | 26 s | 5.1 s | 2.6 s | 0.26 s |
| 10 dB | `1.1/D` | 111 s | 11 s | 2.2 s | 1.1 s | 0.11 s |
| 13 dB | `0.7/D` | 70 s | 7 s | 1.4 s | 0.7 s | 70 ms |

Two things follow. The span needed grows steeply as the margin shrinks: from
3 dB to 1 dB it grows about 7.6 times (*derived here*: 63.6/8.4). And the
slower the fading, the longer the span. A path with a spread of 0.01 to 0.1
Hz gives a 5 to 20 s word at most two reciprocal spreads, so in 1% of words
the whole word is 6 to 20 dB down ([HT §12.3][ht-123]) `[review inference]`.

### 2.5 Limits

- **It is a model.** One Rayleigh process, a Gaussian spectrum, a steady
  mean. It was validated at HF only indirectly, on parts of three intervals
  chosen from about 17 hours as the most nearly stationary ([HT
  §2.5][ht-25]).
- **Slower processes are not in it.** The usual model of the ten-second
  variation alone leaves a 100 s span 4.5 dB short in 1% of cases and a
  1,000 s span 1.5 dB short `[simulated]` ([HT §3.2][ht-32]). A span that
  averages the fast fading may sit wholly inside a minimum of a slower
  process ([HT §12.3][ht-123]) `[review inference]`.
- **Equal weight, no knowledge.** A receiver that knew the fade pattern
  could weight the span and lose less. The calculations give a figure for a
  related case: knowing which tones were lost outright is worth 0.4 to 4.2
  dB ([CALC §1.3][calc-13]) `[derived]`.
- **Accuracy.** The review says the gamma model agrees with the simulation
  within 0.25 dB from `T·D = 5` upward. The script output bears that out at
  the 10% and 1% levels. At the 0.1% level and `T·D = 5` the difference is
  0.44 dB (*derived here*: 5.57 − 5.13, HT block D).
- **"Within the margin" is not "received".** A word 1 dB short of its
  requirement fails 3 to 6% of the time and a word 3 dB short 59 to 78%
  ([CALC §1.3][calc-13]) `[derived]`.
- **The span is the time over which one word's energy is collected.** For a
  word sent alone that is the word. For a group of interleaved words it is
  the group only if every word receives an even share, which the
  calculations treat separately ([CALC §2][calc-2], [CALC §4][calc-4]).
- **Fading inside one coherent look is outside the rule.** The energy rule
  needs the loss to be constant over each interval the receiver integrates
  coherently, and a loss that covers part of such an interval costs twice
  its decibels: 6.02 dB for half an interval, not 3.01 dB
  ([CALC §1.2][calc-12]). That interval is one look, the stretch the
  receiver integrates coherently before it adds energies. It is not a whole
  tone. A look is 16 ms, or 32 ms on the waveforms whose tone frequencies
  are 31.25 Hz apart ([RC §2.3][rc-23]), and a 1.28 s tone of the waveform
  flown on 26 December 2026 is 40 looks of 32 ms ([RC §2.6][rc-26]). A fade
  inside such a tone covers whole looks and costs its share of the tone's
  energy, as the rule says. The condition fails only where the fading
  changes within one look, or within a longer coherent window on paths
  where the receiver uses one; the [research brief][brief-modem] says it
  has coherent branches where the path allows. That fading inside a look
  falls outside the rule is an inference of this note. Neither source
  calculates the effect for a fading path.
- **A deep loss can leave too few tones.** The rule's sixth condition
  (section 2.1) is not part of the fading model. A span that keeps
  `10^(−M/10)` of its energy because most tones arrive weakened is not the
  case CALC §5 counts, which loses tones outright and keeps the rest at
  full strength; partial attenuation lies between that and no loss
  ([CALC §5.4][calc-5]).

## 3. HF sky wave

**An HF sky-wave path loses signal on five time scales at once: fades of
milliseconds to tens of seconds set by the Doppler spread, regular nulls of
seconds to minutes where two rays beat, variation over ten seconds to ten
minutes, focusing over tens of minutes to hours, and closures of tens of
minutes to days.** Only the first has formulas, and no check of those
against a measured HF distribution of fade lengths was found: two searches
in the review's pass and the earlier passes found no such distribution
([HT §2.5][ht-25]).

### 3.1 Fast fading: a model

**The average fade 10 dB below the mean lasts `0.188/D`, from 19 s at 0.01
Hz to 19 ms at 10 Hz, and the lengths have a heavy tail** `[derived]`. The
formulas are S. O. Rice's for a stationary Gaussian gain. They are
`[proven]` for the model and depend only on the level and on the second
moment of the Doppler spectrum, which is its mean-square width
([HT §2.1][ht-21]). One spectrum shape used in HF channel models (the
Lorentzian, a peak whose skirts fall off slowly) has no finite second
moment, and the formulas do not apply to it. A "test point" in the table
is one of the channel conditions that Recommendation ITU-R F.1487 defines
for testing HF modems.

| `D` | Where the earlier notes place it | Average fade at −3 dB | at −10 dB | at −20 dB | Start of one −10 dB fade to the next | Decorrelation time |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 0.01 Hz | covers the measured median of about 0.025 Hz on one 1,558 km path at 14 MHz | 52 s | 19 s | 5.7 s | 3.3 min | 37.5 s |
| 0.1 Hz | the "quiet" test point of Recommendation ITU-R F.1487; upper end of measured quiet one-hop paths at mid-latitude | 5.2 s | 1.9 s | 0.57 s | 20 s | 3.75 s |
| 0.5 Hz | moderate mid-latitude test point | 1.04 s | 0.38 s | 0.11 s | 3.9 s | 0.75 s |
| 1 Hz | disturbed mid-latitude test point | 0.52 s | 0.19 s | 57 ms | 2.0 s | 0.375 s |
| 10 Hz | disturbed low-latitude test point | 52 ms | 19 ms | 5.7 ms | 0.20 s | 37.5 ms |
| 39 to 57 Hz | 95th percentile on one high-latitude path, converted from a measured width that holds 80% of the power (divided by 1.28, Gaussian shape) | not given | 3.3 to 4.9 ms | not given | 35 to 51 ms | not given |
| Share of time below the level, any `D` | | 39.4% | 9.5% | 1.0% | | |

**How the lengths are spread.** For levels far below the mean, the median
fade is 0.82 of the average, 10% last more than 1.73 times the average, 1%
more than 3.94 times and 0.1% more than 8.58 times `[derived]`. The tail is
a power law, not an exponential. The simulation agrees at −20 dB. At
shallower levels it finds more fades between 1.5 and 3 times the average
(9.1% longer than twice the average at −10 dB, against 6.8% from the
formula) and fewer beyond 5 times. The longest fades seen were 7 to 11 times
the average ([HT §2.2][ht-22]) `[simulated]`. The formula was recalled from
the literature and tested, not read at its source.

**How the fades are spaced.** Deep fades arrive nearly at random. Shallow
fades are more evenly spaced than random arrivals `[simulated]`.

**What measurements say** ([HT §2.5][ht-25]).

- The amplitude law changes with the length of the record: close to Rayleigh
  over 3 to 7 minutes, log-normal over 30 to 60 minutes `[standard]`,
  earlier note. The formulas describe the first only.
- A single one-hop F mode is not Rayleigh, and its fading stays correlated
  over 15 to 25 s `[documentation]` ([ITU handbook on the
  ionosphere][itu-hdb], §6.5.1.2). If that is the point where the
  correlation has fallen to 1/e, `D` is 0.018 to 0.030 Hz and the average
  −10 dB fade lasts 6 to 10 s every 66 to 110 s `[derived]`.
- Fade rates from a historical survey ([NBS Technical Note 133][nbs133],
  a report of the United States National Bureau of Standards),
  second-hand: 20 to 30 cycles a minute before sunset rising to 120 to 140
  at night on two bands in India (1949), and 50 to 200 cycles a second on a
  signal reflected from the aurora (1954) `[measured]`. As spreads these are
  about 0.6 Hz, 3 Hz and 70 to 270 Hz `[derived]`.
- In the tropics ten fades a second are typical of "flutter" fading at 15
  MHz after sunset, deep enough to bury the signal in noise although its
  mean strength stays high `[documentation]` (ITU handbook §6.5.4.1). It
  begins suddenly after local sunset and ends gradually, normally by
  midnight ([HT §4.7][ht-47]).

### 3.2 Regular nulls from two rays

**Two rays of similar strength with a steady frequency difference put one
null in every beat period, and the periods derived from measurement run from
6 s to about 2,000 s** ([HT §2.4][ht-24]). The periods are `[derived]` from
`[measured]` Doppler shifts of the separate components on one mid-latitude
path in 1967, earlier note. With equal rays 14.4% of every period is below
−10 dB and 4.5% below −20 dB, against 9.5% and 1.0% for Rayleigh fading
`[derived]`.

| Pair of rays | Beat period | Null below −10 dB with equal rays |
| --- | --- | --- |
| E mode against two-hop F | 5.7 s, 9 s | 0.8 s, 1.3 s |
| Ordinary against extraordinary wave, night | 17 s, 33 s, 50 s | 2.4 s, 4.7 s, 7.2 s |
| Ordinary against extraordinary wave, daytime E mode | 68 s, 74 s | 10.6 s at 74 s |
| E mode against one-hop F | 114 s, about 2,000 s | 16 s, 4.8 min |

The null lengths are 14.4% of each period, from HT block K `[derived]`; the
review's text gives some of them and the script output the rest. They are
for equal rays. Unequal rays give shallower nulls: 12.5 dB deep at a ratio
of 3 dB, and 7.0 dB at the 6 dB ratio measured for the E and one-hop F
modes. At that measured ratio the null never reaches −10 dB, so the 16 s
and the 4.8 minutes of the last row are what equal rays would give, not
what that pair was measured to do. The nulls recur
for as long as the two modes hold. The ITU handbook names the same
mechanisms and says such fades last a fraction of a second to a few seconds
`[documentation]`, one to three orders of magnitude less (section 12, row
1).

### 3.3 Slower variation: ten seconds to an hour

**Measured HF levels move by 10 to 20 dB over about ten seconds on good
links and vary mainly over 1 to 10 minutes on a poor one. Single modes are
reported to swing by 20 to 30 dB when the ionosphere focuses and defocuses
the signal over tens of minutes.** None of this is in the fast-fading model.

**Measured series.** [Kille (Isode, 2016)][kille] analysed signal-to-noise
logs taken about once a second by HF data modems on three links: two
59-minute runs between Iowa and New Mexico in August 2014, four runs of 168
to 411 minutes on a "good" link of about 2,000 miles received in the United
Kingdom, and three runs of 315 to 403 minutes on a "poor" link of about 400
miles ([HT §3.1][ht-31]) `[measured]`. The values are the modem's own
estimate, from a vendor's paper, without frequencies.

- Good links: strong variation over about 10 s (just over 10 dB on the US
  link, 15 to 20 dB on the UK link), weaker variation over a few minutes.
- Poor link: less variation over ten seconds and much stronger variation
  over 1 to 10 minutes, around a level that itself moved. The author judged
  that it did not fit the existing models.
- Seconds whose level would have supported the slowest rate, 75 bit/s: all
  on the US runs, 90 to 99% on the UK good link, 80 to 99% on the poor link.
  At 2,400 bit/s: all, 64 to 97%, and 1 to 15%. Part of the UK loss may be
  idle time (section 12, row 12).
- Lost seconds came in blocks, far more strongly grouped than on the
  standard simulated channel (one five-minute plot).

A one-minute recording at 6.7 MHz on a 100 km path at midday showed brief
disappearances of the signal, more than 40 dB down `[measured]`, one site
([Bechet et al., 2015][bechet]).

**The usual model.** Kille reports a model with a standard deviation of 4 dB
and a time constant of 10 s `[modelled]`, second-hand. The review simulated
exactly that for 23 days ([HT §3.2][ht-32]) `[simulated]`. Levels in this
table are below the median, which in this model is 1.84 dB below the
long-term mean (HT block E).

| Level below the median | Share of time | Excursions an hour | Mean length | 99% shorter than | Longest in 23 days |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 3 dB | 22.5% | 188 | 4.3 s | 26 s | 77 s |
| 6 dB | 6.6% | 80 | 3.0 s | 16 s | 45 s |
| 10 dB | 0.61% | 10 | 2.1 s | 10 s | 19 s |
| 13 dB | 0.06% | 1.2 | 1.8 s | 7 s | 13 s |

Under this model 1% of spans fall short of the long-term mean by more than
9.4 dB at 10 s, 4.5 dB at 100 s, 2.7 dB at 300 s and 1.5 dB at 1,000 s. The
poor-link data do not fit it.

**Focusing.** A travelling ionospheric disturbance tilts and ripples the
reflecting layer, so the signal is alternately focused and defocused. The
average period is 20 minutes `[documentation]` (ITU handbook §2.6.2.2);
medium-scale disturbances have periods of 15 to 60 minutes and large-scale
ones 1 to 3 hours `[documentation]` ([Miller and Frissell, 2025][miller]).
The depth of 20 to 30 dB is `[measured]` for single propagation modes on
mid-latitude oblique paths, second-hand from a search summary of Vertogradov
et al. (2005); the abstract page did not open. No distribution of depth or
duration was found ([HT §3.3][ht-33]).

**Hour to hour and day to day.** The lower deciles in the table of section
3.5 are `[standard]`, earlier note ([HT §3.4][ht-34]). A day-to-day decile
lasts the whole of any transmission made that day.

### 3.4 Events that close the path

**These events last longer than most messages, and the best documented of
them begins within minutes.**

**Short-wave fadeout.** A solar flare raises the absorption of HF on the
sunlit side of the Earth ([HT §4.1][ht-41]). Flare classes C, M and X are in
rising order of strength.

| Flare class | Mean, absorption that affects HF | 90th percentile | Mean, events at two aviation thresholds |
| --- | ---: | ---: | ---: |
| C1 | 13 min | 30 min | not given |
| M1 | 18 min | 48 min | not given |
| X1 | 27 min | 77 min | 68 min |
| X10 | 39 min | 123 min | 132 min |

The first two columns are `[modelled]` from more than 25,000 flares, read as
an abstract only, earlier note. The last is `[measured]`, earlier note, with
a different definition of the event (section 12, row 14). Echoes of
ionospheric sounders disappeared for 15 to 150 minutes for flares above M6,
and for up to 3 h 15 min in a 36-year Japanese record `[measured]`, earlier
note. An earlier note also records a typical event as 10 to 20 minutes of
blackout plus about 40 minutes of recovery, with 3% of events longer than
90 minutes; the review gives no label for it.

- Shape: the onset is sudden and the recovery gradual. Lower frequencies are
  affected first and recover last `[documentation]`.
- Depth: more than 40 dB on all 7 MHz signals arriving at near-vertical
  incidence (from almost overhead, on short paths) in one X1.6 flare, while
  the background noise fell 12 dB `[measured]`, one event at one remote
  rural site ([Witvliet, 2022][witvliet]). The loss of signal-to-noise ratio
  there was about 28 dB or more `[derived]`.
- How often: about 2,000 flares of class M1 or more in an 11-year cycle
  `[documentation]`, earlier note, one every 48 hours on average and
  concentrated near solar maximum. At the M1 mean duration they occupy 0.62%
  of all hours, or 1.2% of daylight hours `[derived]`. The review calls this
  a lower estimate because stronger flares last longer. It does not count
  whether a given path and frequency is affected by each flare.

**The other closures**, beyond what the table of section 3.5 gives:

- **Polar cap absorption** follows a flare by 15 minutes to several hours
  and acts above about 60° magnetic latitude by day and by night
  `[documentation]`. Hours per year follow `−70 + 4.4·R` for sunspot number
  `R` ([HT §4.2][ht-42]).
- **Auroral absorption** comes as separate enhancements, irregular and often
  local, inside disturbed periods of hours ([HT §4.3][ht-43]).
- **Storm depression** of the reflecting layer lasted two whole days in one
  storm, and bands were suppressed for 12 to 15 days after another
  `[measured]`, earlier note ([HT §4.4][ht-44]).
- **Loss of the reflecting layer at night.** On a fixed frequency above the
  highest one the ionosphere returns to the path, the loss lasts until the
  layer comes back. Around sunrise and sunset the signal can fall abruptly,
  return, or oscillate `[documentation]`. Two searches found no measured
  rate of closure in decibels per minute at HF ([HT §4.5][ht-45]).
- **Sporadic E** reflections begin and end suddenly `[documentation]`.
  [Recommendation ITU-R P.534-6][p534] gives percentages of time and no
  event durations ([HT §4.6][ht-46]).

### 3.5 Summary table for HF sky wave

The review's table ([HT §9.1][ht-91]). "Model" means the formulas of section
3.1. Class is M moderate, S severe, W worst. The levels of the "good link"
row are below the median, the others below the mean.

| Cause | Depth (dB) | One loss lasts | Between losses | Regular? | Share of time | Class | Label | HT § |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Fast fading, quiet path (`D` 0.01–0.1 Hz) | 10 for 9.5% of time, 20 for 1% | 1.9–19 s at −10 dB; 1% of deep fades 4× longer | 20–200 s | irregular; deep fades nearly random | 9.5% below −10 dB | M | `[derived]`, model | 2.1–2.2 |
| Fast fading, disturbed (`D` 0.5–1 Hz) | same law | 0.19–0.38 s | 2–4 s | irregular | 9.5% | M | `[derived]` | 2.1 |
| Flutter, high latitude or equatorial (`D` 10–57 Hz) | same law; deep enough to bury the signal | 3–19 ms | 35–200 ms | irregular within a nightly block | 9.5% within the block | S–W | `[derived]`; `[documentation]` | 2.1, 2.5 |
| Two-ray beat (wave pair or mode pair) | 7 (6 dB ratio) to unbounded (equal rays) | 14% of the period: 0.8 s to 4.8 min | 5.7 s to 2,000 s | regular while the modes hold | 14% below −10 dB, 4.5% below −20 dB | M–S | `[derived]` from `[measured]` shifts | 2.4 |
| Intermediate variation, good link | standard deviation 4; swings 10–20 within 2 min | below −6 dB: mean 3 s, 1% over 16 s | 80 an hour below −6 dB | irregular | 6.6% below −6 dB, 0.6% below −10 dB | M | `[measured]` swings; `[simulated]` durations | 3.1–3.2 |
| Intermediate variation, poor link | not stated | 1–10 min | minutes | irregular | 1–20% of seconds below the slowest data rate | S | `[measured]` | 3.1 |
| Focusing by travelling disturbances | 20–30 on single modes | minutes to tens of minutes | 15–60 min; 1–3 h | quasi-periodic | not found | S | `[documentation]`; depth second-hand | 3.3 |
| Hour-to-hour and day-to-day level | lower decile 8 (hour), 8–17 (day) | an hour; a day | — | not stationary | 10% by definition | M–S | `[standard]` | 3.4 |
| Short-wave fadeout | over 40 at 7 MHz in one X1.6 event; less at higher frequency | mean 13–39 min by class; 90th percentile 30–123 min; up to 3 h | M1 or more: 48 h on average over a cycle; clustered | irregular; sudden onset, slow recovery | at least 0.6% of all hours (M1 or more) | S–W | `[modelled]`, `[measured]`, `[derived]` | 4.1 |
| Polar cap absorption (polar paths) | 10–20 at 30 MHz; over 100 possible at HF | mean 8 h to 1.6 days; up to days | 0–14 a year | irregular | 1.7–8.7% of the year by sunspot number | W | `[documentation]`, `[measured]`, `[derived]` | 4.2 |
| Auroral absorption (auroral paths) | median allowance 16–21 (earlier note) | enhancements of minutes to hours, average 30 min, inside events of 5–12 h | 40 moderate events a cycle; nightly in activity | irregular | not found as a share | S | `[documentation]`, `[measured]` | 4.3 |
| Storm depression | band unusable | mean 5.5–8.5 h; up to days | 200 moderate a cycle | irregular | not found as a share | W | `[measured]` | 4.4 |
| Loss of the layer at dusk; return at dawn | 45–50 with scatter remaining (one 7 MHz link) | all night on a fixed frequency | daily | regular in time of day; abrupt; may oscillate | up to about half of each day | W | `[measured]` one link; `[documentation]` | 4.5 |
| Sporadic-E blanketing or opening | up to 60 (VHF review) | minutes or hours; 40% under 2 min | summer days and evenings | irregular; sudden onset and end | by maps of P.534 | M–S | `[documentation]`, `[measured]` | 4.6 |

## 4. LF, MF, VLF and below 9 kHz

**The only distribution of fade lengths taken from measurement in this
review is here. At LF and MF at night a fade below the lower decile lasts 3
minutes on average, 1% last longer than 8 to 10 minutes `[derived]`, and
there are 1.5 to 2.6 an hour.** The distribution is a gamma law that the
Recommendation fitted to two years of records, `[standard]` from
`[measured]`; the mean and the 1% point are `[derived]` from that law. The
other notes of this pass hold fitted lengths of blocked events and fades at
1.5 to 2.2 GHz ([note 20][n20], section 2), which are outside this review.
The 3 minutes is far longer than the Rayleigh formulas give for the fade
rate of 10 to 30 an hour that the same Recommendation quotes for night
sky-wave modes in general, not for these two paths (section 12, row 2).

### 4.1 Night fading at LF and MF

[Recommendation ITU-R P.1321-5][p1321] reports two years of night records on
two mid-latitude links at a sunspot number of about 40: 155 kHz over 1,550
km and 539 kHz over 860 km ([HT §6.1][ht-61]).

| Quantity | LF 155 kHz | MF 539 kHz | Label |
| --- | --- | --- | --- |
| Fades below the lower decile, per hour, 18 h to 03 h | 1.5 to 2.6 | 1.5 to 2.5 | `[standard]` from `[measured]` |
| Mean and median length of such a fade | 3.0, 2.5 min | 2.9, 2.6 min | `[derived]` from the Recommendation's gamma law |
| 10% of fades longer than | 5.8 min | 5.1 min | `[derived]` |
| 1% longer than | 9.9 min | 7.9 min | `[derived]` |
| 0.1% longer than | 13.8 min | 10.4 min | `[derived]` |
| Excesses above the median, per hour | 2.3 to 4.6 | 1.8 to 3.5 | `[standard]` |
| Median length of an excess above the median | 5 min | 4 min | `[standard]` |

The counts and mean lengths multiply to 7.3 to 12.9% of the time (HT block
F), which agrees with the 10% that "lower decile" means. The Recommendation
does not give the depth of the lower decile for these links. For night
sky-wave modes in general it gives hourly medians that vary from night to
night with a semi-interdecile range of 3.5 to 9 dB `[standard]`, a
log-normal law of about 3 dB standard deviation within the hour, for which
the lower decile is 3.8 dB below the median `[derived]`, and a fading rate
of 10 to 30 fades an hour `[standard]`. It notes that measurement data are
few.

### 4.2 VLF, sunrise and sunset, and sudden disturbances

- **Day and night.** By day the VLF and LF sky wave has nearly constant
  amplitude. At night the fading has a dominant part with a quasi-period of
  about 7 minutes, independent of frequency, and a smaller, faster part that
  grows during magnetic storms `[documentation]` (ITU handbook §4.2.4). No
  depths are given ([HT §6.2][ht-62]).
- **Below 9 kHz.** An earlier note records night-to-night changes of about
  ±2 dB on long paths, and night nulls of 10 to 40 dB lasting tens of
  minutes on one 168 km path at 5.17 kHz `[operator report]`, read from a
  plot at 600 s resolution. No published statistics of night fading of a
  carrier below 9 kHz were found. Apart from the ±2 dB on long paths, that
  one path is all the review has below 9 kHz: these nulls, a minimum of at
  least 20 dB at local sunrise with no stated length `[operator report]`,
  and one flare example in which the amplitude changed by −6 to +2 dB
  ([HT §6.2][ht-62], [HT §6.3][ht-63], [HT §6.4][ht-64]).
- **Sunrise and sunset recur every day at predictable times.** As the line
  between day and night (the terminator) crosses a long VLF path, the
  amplitude passes through successive minima, 4 to 8 dB deep and of the
  order of an hour long `[measured]`, plot readings at 10.2 to 13.6 kHz on
  paths of 9,000 to 10,000 km, earlier note. The whole
  transition takes about 9 hours each way on one 8,700 km path ([HT
  §6.3][ht-63]). At MF the hourly loss factor of a planning Recommendation
  changes by 0.21 dB a minute in the hour before sunset and 0.31 dB a minute
  in the hour after sunrise `[derived]` from `[standard]` ([HT
  §4.5][ht-45]).
- **Sudden disturbances.** In 500 flare-induced phase anomalies at 10.2 kHz
  the durations clustered around 40 to 49 minutes `[measured]`, earlier
  note. These are anomalies of phase. The amplitude can rise or fall: −6 to
  +2 dB in one example at 5.17 kHz, earlier note. On long VLF paths at
  latitudes of 50° and below, an after-effect of some magnetic storms peaks
  2 to 4 days after the storm and can last 10 to 14 days, mainly as more
  attenuation at night `[documentation]` ([HT §6.4][ht-64], [HT
  §4.4][ht-44]).

### 4.3 Summary table for MF and LF sky wave, and VLF

The review's table ([HT §9.2][ht-92]).

| Cause | Depth (dB) | One loss lasts | Between losses | Regular? | Share of time | Class | Label | HT § |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Night fading, LF 155 kHz and MF 539 kHz | below the lower decile (about 4 for a 3 dB log-normal mode) | mean 3 min; 10% over 5–6 min; 1% over 8–10 min | 1.5–2.6 an hour | irregular | 10% by definition | M | `[standard]` from `[measured]`; `[derived]` | 6.1 |
| Night fading zone (ground wave ≈ sky wave) | particularly severe; two-ray | minutes (10–30 fades an hour) | 2–6 min | quasi-regular | up to 14% below −10 dB | S | `[standard]`; `[derived]` | 6.1, 2.4 |
| MF dusk and dawn | 19 at dusk, 26 at dawn over 2 h; 43 day to night (earlier note) | the whole day or night | daily | regular; 0.1–0.3 dB/min | half of each day | W for a fixed plan | `[derived]` from `[standard]` | 4.5 |
| VLF and LF night fading | not given | quasi-period about 7 min | 7 min | quasi-periodic | not found | M | `[documentation]` | 6.2 |
| Short-path night nulls below 9 kHz | 10–40 | tens of minutes | several a night | irregular | not found | S | `[operator report]`, one path | 6.2 |
| Terminator minima, long VLF paths | 4–8; at least 20 on one short path | about 1 h | twice a day | regular | about 8% of a day | M–S | `[measured]`, plot readings | 6.3 |
| Flare anomaly at VLF and LF | amplitude −6 to +2 in one example; mainly phase | onset 2–10 min, recovery 0.3–3 h; typical 40–49 min | about one a day world-wide at sunspot number 85 | irregular | — | M | `[documentation]`, `[measured]` | 6.4 |
| Polar cap and storm effects, polar VLF paths | attenuation rises (not quantified) | hours to 10–20 days | by solar activity | irregular | — | W | `[documentation]` | 6.4 |
| Lightning-induced disturbance | 0.5–10 | onset 0.5–5 s, recovery 10–100 s | up to 81 in 4 h on an active night | irregular | — | M | `[measured]`, 24–41 kHz | 6.4 |

## 5. VHF and UHF weak-signal paths

**On these paths the fast fading is short and steady (0.1 to 6 s at −10 dB
at 144 and 432 MHz), the slow losses are long and regular (10 minutes to
days), and on meteor scatter the path is absent most of the time.**

### 5.1 Earth-Moon-Earth at 144 and 432 MHz

Source: [Taylor, ARRL Handbook 2010][taylor] (the handbook of the
American Radio Relay League), unless stated ([HT
§7.1][ht-71]).

- **Libration fading** is Rayleigh fading from the many reflecting regions
  of the Moon. Libration is the slow apparent rocking of the Moon as seen
  from the station, which changes the path lengths to those regions. The
  fade lengths in the table come from an echo width at half power of 2.3 ±
  0.3 Hz at 432 MHz `[measured]`, one station, one day, earlier note.
  Treated as a Gaussian spectrum, that is a spread of about 2 Hz at 432 MHz
  and, scaled by frequency, about 0.65 Hz at 144 MHz. The handbook's own
  figure for 144 MHz is about 0.2 Hz. The echo spectrum is sharply peaked
  and not Gaussian, so all of these are orders of magnitude. Fading is
  fastest with the Moon near the meridian and slowest near moonrise and
  moonset.
- **Faraday rotation.** The ionosphere turns the polarization of a linearly
  polarized wave, and a linear antenna receives the cosine squared of the
  misalignment. On one evening after sunset the polarization of a station's
  own echo at 144 MHz turned through three full turns in five hours
  `[measured]`, earlier note. At that rate a null recurs every 50 minutes,
  with 25 minutes of each 50 below −3 dB, 10 minutes below −10 dB and 5.7
  minutes below −15 dB `[derived]`. At 432 MHz the rotation is one ninth as
  fast: a null every 7.5 hours, 92 minutes below −10 dB `[derived]`. The
  Moon depolarizes, so a null need not go deeper than about 15 dB `[operator
  report]`. With widely separated stations one direction can be closed while
  the other is open, which for a one-way link is a long null.
- **Ground reflection** adds up to 6 dB where it is in phase and cancels in
  between `[operator report]`. The half hour in the table is for a
  horizontally polarized antenna 10 m above flat ground at 144 MHz, with
  the Moon near the horizon at latitude 45° `[review inference]`.
- **Scintillation** on paths through the night-time equatorial zone or the
  auroral regions fades at a fraction of a hertz to several hertz `[operator
  report]`. The ITU handbook, writing of satellite paths in general, gives
  a fading rate of about 0.1 to 1 Hz and events that begin after local
  sunset and last 30 minutes to hours `[documentation]`.

### 5.2 Troposcatter

Troposcatter is scatter from the lower atmosphere beyond the horizon.
[Recommendation ITU-R P.617-6][p617] says that over periods up to about 5
minutes the fast fading is approximately Rayleigh, and that the few
measurements available, at 2 GHz, give median rates of 20 to 30 fades a
minute, rising nearly in proportion to frequency and to path length
`[standard]` ([HT §7.2][ht-72]). The table rows for 145 and 432 MHz are
scaled from that by frequency alone, with the same path length assumed. At
50 MHz the same scaling gives fades of 11 to 17 s every 2 to 3 minutes
`[derived]`, scaled. Fading is fastest when the signal is weakest. The
sudden fading at a weather front has no stated duration.

### 5.3 Meteor scatter

**The path exists only while a meteor trail reflects, so the interruption is
the normal state** ([HT §7.3][ht-73]). All figures are from an earlier note.
The measured link was at 50 MHz over 1,300 km with 500 W and antennas of 17
dB gain, in one sample hour in 1987: 564 trails, 188 of them of 50 ms or
less, and a signal 6 dB or more above the background 6.4% of the time
`[measured]`. Arrivals are random and trail lengths exponential
`[measured]`, so 10% of waits exceed 15 s and 1% exceed 30 s `[derived]`. At
100 mW without antenna gain the earlier note calculates about two usable
trails an hour. Then half of all waits exceed 21 minutes, 10% exceed 69
minutes and 1% exceed 2.3 hours `[derived]`. Trail lengths scale as the
inverse square of frequency, and the rate varies about 4 to 1 over the day
and over the year.

### 5.4 Aircraft, aurora and sporadic E

An aircraft closely in line between two stations strengthens the signal for
a few minutes on paths of 400 to 800 km at 144 and 432 MHz `[operator
report]` ([Moncur][moncur]; [HT §7.4][ht-74]). No statistics of how often a
path is crossed were found. Between aircraft the path is troposcatter.
Reflections from the aurora come when the local index of geomagnetic
activity (K) reaches 5 or more `[documentation]` ([HT §7.5][ht-75]).

### 5.5 Summary table for VHF and UHF weak-signal paths

The review's table ([HT §9.3][ht-93]). In the two meteor rows the "loss" is
the wait between trails.

| Cause | Depth (dB) | One loss lasts | Between losses | Regular? | Share of time | Class | Label | HT § |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Earth-Moon-Earth libration, 144 MHz | Rayleigh law | 0.3–0.9 s at −10 dB | 3–10 s | irregular | 9.5% below −10 dB | M | `[derived]`; `[operator report]` | 7.1 |
| Earth-Moon-Earth libration, 432 MHz | Rayleigh law | about 0.1 s | about 1 s | irregular | 9.5% | M | `[derived]` from `[measured]` width | 7.1 |
| Faraday null, linear antennas, 144 MHz | to about 15 | 10 min below −10 dB on one measured evening | 50 min that evening; changes within 30 min or less | quasi-regular | 20% below −10 dB, 50% below −3 dB | S | `[derived]` from `[measured]`; `[operator report]` | 7.1 |
| Faraday null, 432 MHz | to about 15 | about 1.5 h below −10 dB | hours | slow | same shares over a long time | S | `[derived]` | 7.1 |
| Ground-reflection lobes | +6 to a deep null | minutes | about half an hour near the horizon | regular | — | M | `[operator report]`; `[review inference]` | 7.1 |
| Sky noise behind the Moon, 144 MHz | noise up to 10 higher | about 5 days | monthly | regular | about 16% of the month | S | `[documentation]` | 7.1 |
| Troposcatter fast fading, 145 MHz | Rayleigh law | 3.8–5.7 s at −10 dB | 40–60 s | irregular | 9.5% | M | `[derived]` from `[standard]`, scaled | 7.2 |
| Troposcatter fast fading, 432 MHz | Rayleigh law | 1.3–1.9 s | 13–20 s | irregular | 9.5% | M | `[derived]`, scaled | 7.2 |
| Troposcatter slow variation | standard deviation 4–8; diurnal 5–10; seasonal 10–15 | hours to months | — | diurnal and seasonal parts regular | — | M–S | `[standard]` | 7.2 |
| Frontal passage on a troposcatter path | sudden, deep and rapid | not given | weather | irregular | — | S | `[standard]` | 7.2 |
| Meteor scatter, 500 W and 17 dB antennas | path absent between trails | mean wait 6.5 s; 1% over 30 s | mean burst 0.41 s | random | absent 93.6% | — | `[measured]`; `[derived]` | 7.3 |
| Meteor scatter, 100 mW, no gain | path absent between trails | mean wait 30 min; 1% over 2.3 h | under a second per trail | random | absent nearly always | W | `[derived]`, earlier note | 7.3 |
| Aircraft enhancement | +20 to +30 while present | present a few minutes, to tens of minutes | by air traffic | irregular | — | — | `[operator report]` | 7.4 |
| Auroral scatter | fades at 50–200 a second | opening of a few hours | when K is 5 or more | irregular | — | S | `[documentation]`; `[measured]` second-hand | 7.5, 2.5 |

## 6. A terminal that moves

**No measured fade durations for a moving or handheld HF terminal were
found. The figures are standard guidance turned into time by a model** ([HT
§8][ht-8]). Around a receiver at VHF the field forms a pattern whose minima
are at least half a wavelength apart, with fades of 30 dB or more common in
urban or forested areas `[standard]` ([Recommendation ITU-R
P.1406-2][p1406]). For a single one-hop F mode the sky-wave pattern on the
ground decorrelates only over 1,000 m or more `[documentation]`, which a
walker at 1.4 m/s covers in 12 minutes and a vehicle at 25 m/s in 40 s
`[derived]`. The blockage, vegetation and building-entry notes of this pass
cover the VHF and UHF cases in depth. The review's table
([HT §9.5][ht-95]), in which walking is 1.4 m/s and a vehicle is 25 m/s
(HT block I):

| Cause | Depth (dB) | One loss lasts | Between losses | Regular? | Share of time | Class | Label | HT § |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Local multipath, 145 MHz, walking | Rayleigh law in clutter | 0.2 s at −10 dB | 2 s | irregular | 9.5% | M | `[derived]`, model | 8 |
| Local multipath, 435 MHz, walking | Rayleigh law | 65 ms | 0.7 s | irregular | 9.5% | M | `[derived]` | 8 |
| Local multipath, 145 and 435 MHz, vehicle | Rayleigh law | 11 ms and 3.7 ms | 0.12 s and 38 ms | irregular | 9.5% | M | `[derived]` | 8 |
| Shadowing at VHF | standard deviation 5–6 urban, 8–15 rural terrain | obstacle size ÷ speed | — | irregular | — | S | `[standard]`, `[derived]` | 8 |
| Local structure at HF, walking | not found | at most one half-wavelength: 7.6–30 s at 14–3.6 MHz | — | — | — | M | `[derived]` bound | 8 |
| Place to place at LF and MF | standard deviation 3.7; 7–8 dense city; up to 20 indoors (rare) | about 1 km of travel | — | irregular | — | M–S | `[standard]` | 8 |

## 7. Interference and noise on a quiet frequency

**An interval with extra noise is not the same event as an interval with no
signal, and the evidence shows both on frequencies that are quiet on
average.** In a fade the signal is missing and the noise is as usual. In an
interference or noise event the signal is still there, and the interval
carries energy tens of decibels above the usual noise. The energy rule of
the calculations covers the first case and not the second: it requires a
lost interval to contain the ordinary noise and nothing else, and the noise
level to be the same at every tone ([CALC §1.2][calc-12]). The review
reaches the same point from the measurements. One burst that lifts a
two-minute average by 5 to 30 dB costs little if the receiver bounds or
erases it, and nearly everything if it is summed ([HT §12.3][ht-123])
`[review inference]`.

### 7.1 Other users

- **Availability of 3 kHz channels** at one site in Belgium in November
  2014, grey literature, earlier note `[measured]`: 0.68 on average at 2 to
  9 MHz (0.34 to 0.92 by hour and frequency), 0.85 at 10 to 15 MHz and 0.96
  at 16 to 29 MHz. A channel counted as available for a minute only if it
  stayed free for at least two minutes. These figures cannot be scaled to a
  narrower bin ([HT §5.1][ht-51]).
- **One-second spectra** in 3 kHz cells at one site in Romania in February
  and March 2017: in a 1,000 s record around 14 MHz the activity was very
  low apart from some spikes and one steady episode of about 550 s
  `[measured]` ([Balint and De Sabata, 2017][balint]).
- **Models of congestion** give the fraction of channels above a threshold,
  not how long a channel stays occupied.
- **Occupancy follows propagation**: lower bands are busier at night, upper
  bands by day. A frequency that is clear when a long message starts need
  not be clear when it ends.

### 7.2 Atmospheric noise

From [HT §5.3][ht-53], earlier notes.

- At 10 to 350 Hz at one site, every high level came from a few bursts
  shorter than 2 s. One burst raised a two-minute average by 5 to 30 dB, and
  between bursts the background rose by no more than 2 to 3 dB. Pulses came
  7 to 13 a second and were 3 to 8 ms wide `[measured]`.
- At 26 kHz impulses arrive in clusters about 1 s long with 5 to 10 impulses
  each `[measured]`, one polar winter site.
- At HF the only structure found is second-hand: a flash of about 200 ms
  with about four strokes. Flash rates per storm and the length of a local
  storm's noise rise were not found. The noise Recommendation gives
  amplitude statistics, not durations.

### 7.3 Noise that changes with the signal

During the fadeout of section 3.4 the noise fell 12 dB, because most rural
HF noise is itself propagated. An absorption event therefore costs less in
signal-to-noise ratio at a site limited by distant noise than at one limited
by local man-made noise `[measured]`, one event; the generalization is
`[review inference]` ([HT §5.4][ht-54]). Behind the Moon the noise rises by
up to 10 dB for about five days a month (section 5.5). In both cases the
noise level is not the constant that the energy rule assumes.

### 7.4 Summary table for noise and other signals

The review's table ([HT §9.4][ht-94]), with two rows added from its table of
emitters with a fixed cycle ([HT §5.2][ht-52]). An over-the-horizon radar
sweeps 7 to 83 times a second across the whole passband. A chirp sounder is
an ionospheric sounder that sweeps steadily in frequency. FT8 is an amateur
digital mode with 15 s slots.

| Cause | Depth (dB) | One loss lasts | Between losses | Regular? | Share of time | Class | Label | HT § |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Another user on a 3 kHz HF channel | over 10 above the floor (definition) | at least minutes (definition); one 550 s episode seen | — | irregular; follows propagation | 8–66% at 2–9 MHz by hour; 4% at 16–29 MHz | M–S | `[measured]`, grey literature | 5.1 |
| Over-the-horizon radar | 23–66 above noise | 2.5–10 s bursts, or hours | — | regular sweeps inside a burst | in-band duty 7–70% in the cases simulated in an earlier note | S–W | `[operator report]`, earlier note | 5.2 |
| Chirp sounder | strong | about 30 ms in 3 kHz | 5–30 min | regular | at most 10⁻⁴ | M | `[derived]` | 5.2 |
| FT8 station on the frequency | by level | 12.64 s | 17.36 s | regular | 42% | M–S | `[documentation]`; alternation `[review inference]` | 5.2 |
| Oceanographic radar (added) | not given | 117 ms at 4.5 MHz; 30 ms at 13.5 MHz | every second; every half second | regular | 11.7%; 6% (*derived here*: 117/1,000 and 30/500) | not classed | `[derived]` from `[standard]`, earlier note | 5.2 |
| MF broadcast on the same channel (added) | not given | all night when the sky wave arrives | daily | regular | not given | not classed | `[derived]` from `[standard]`, earlier note | 5.2 |
| Lightning burst (below 9 kHz) | lifts a 2-min average 5–30 | under 2 s; clusters about 1 s | 1.7–4.7 clusters a second above 20–5× mean (26 kHz) | irregular, clustered | pulse duty 2–7% | M–S | `[measured]`, earlier note | 5.3 |
| Lightning at HF | not found | flash about 0.2 s, about four strokes | not found | irregular | not found | — | second-hand | 5.3 |
| High-latitude natural emissions below 9 kHz | masks the lightning impulses | bursts of 1–3 min; events of hours | on most winter days at one site | irregular | — | S | `[measured]`, earlier note | 5.3 |

The first row needs care. The survey swept each channel once a minute
(earlier note, checked for this note), and its two-minute rule marks a
minute unavailable for any occupancy within it. "At least minutes" is
therefore the resolution of the count, not a measured length, and the shares
are an upper estimate of the time a channel carried a signal. This reading
is an inference of this note.

### 7.5 The user's statement, tested

The statement is: "a quiet frequency not used for transmissions other than
Matrix Modem FSK does not by itself assure against particularly severe
interruptions." The evidence supports it on two separate grounds.

1. **Loss of the wanted signal needs no other user.** Every row of sections
   3 to 6 is propagation. The severe and worst rows (a poor link, focusing,
   a fadeout, absorption, the nightly closure, a Faraday null, the wait for
   a meteor trail) take minutes to days whether or not the frequency is
   otherwise empty.
2. **The frequency does not stay quiet.** Other users arrive with
   propagation. Radars are logged in bursts of 2.5 to 10 s or for hours
   `[operator report]`. Sounders and stations with timed slots transmit on
   fixed cycles. Lightning lifts the noise by tens of decibels for a second
   or two.

The evidence gives no rate for the second ground at the width of one tone.
Every occupancy figure found is for a channel hundreds of times wider than a
tone bin, and an earlier note warns against scaling (section 12, row 10).
The statement is supported as written; how often a narrow bin is hit is not
quantified.

## 8. Steadiness and quality of evidence, by cause

**Most figures in this note rest on one or two links, one site or one event,
and the HF fade lengths rest on a model.**

| Cause | Does the process change during a transmission? | Evidence |
| --- | --- | --- |
| HF fast fading | The model assumes not. In practice the amplitude law and the fade rate change within the hour and across sunset | A model: `[derived]`, `[simulated]`. No measured HF distribution found. Validated on parts of three intervals chosen from about 17 hours |
| Two-ray beats | Regular while the two modes hold | `[derived]` from `[measured]` shifts, one mid-latitude path, 1967 |
| HF variation over seconds to minutes | Yes on the poor link, whose level itself moved | `[measured]` modem estimates, three links, nine runs of 59 to 411 minutes, a vendor's paper; model parameters second-hand |
| Focusing | Yes: quasi-periods of 15 minutes to 3 hours | `[documentation]`; depth second-hand; no distribution found |
| Hour and day level | Yes, by definition | `[standard]` deciles, earlier note |
| Short-wave fadeout | Yes: sudden onset, slow recovery | Durations `[modelled]`, over 25,000 flares, abstract only; depth `[measured]` in one event at one site |
| Polar cap, auroral and storm events | Yes: events of hours to days | `[documentation]`; counts per cycle `[measured]`, earlier note |
| Loss of the layer at night | Yes: abrupt, daily | `[measured]` on one 7 MHz link; no HF rate found |
| LF and MF night fading | The review does not say. Between 18 h and 03 h the hourly count of fades ranges from 1.5 to 2.6, and for night sky-wave modes in general the hourly medians vary from night to night with a semi-interdecile range of 3.5 to 9 dB `[standard]` | `[standard]` from `[measured]`: two links, two years, sunspot number about 40 |
| VLF and below 9 kHz | Steady by day; fading at night; terminator twice a day | `[documentation]` without depths; one path read from a plot; terminator `[measured]` from plots |
| Earth-Moon-Earth | Libration rate follows the Moon's position; by day Faraday rotation at 144 MHz changes within 30 minutes or less | `[measured]` echo width at one station on one day and rotation on one evening; otherwise `[operator report]` |
| Troposcatter | Fastest when weakest; diurnal and seasonal change | `[standard]`, few measurements, at 2 GHz; lower bands scaled |
| Meteor scatter | Rate varies about 4 to 1 over the day | `[measured]` in one sample hour on one link; 100 mW case `[derived]` |
| Aircraft | Present only while an aircraft is in line | `[operator report]` |
| Other users | Yes: occupancy follows propagation | `[measured]`, one site for one month (grey literature) and one site for two months |
| Lightning and radar | Clustered bursts; radar bursts or hours | Lightning `[measured]` at 10 to 350 Hz and at 26 kHz, one site each, HF second-hand; radar `[operator report]` |

## 9. Three classes of loss

**The review sorts the losses into three classes by their length against the
span: those a longer span averages, those the size of a word, and those that
outlast the message or change its conditions** ([HT §12.1][ht-121]) `[review
inference]`.

| Class | What it is | Causes |
| --- | --- | --- |
| A. Short against the span and statistically steady | A longer span averages it, at the rate of section 2 | Fast Rayleigh fading when the span covers many reciprocal Doppler spreads: disturbed HF for any word, quiet HF only for spans of minutes. Libration fading (0.1 to 1 s). Troposcatter fading at 432 MHz (seconds). Local multipath for a moving VHF terminal. The ten-second variation of a good HF link, for spans of several minutes. Lightning impulses, sounder passes and oceanographic-radar sweeps, provided the receiver bounds or erases them. Below 9 kHz with words of hours: night fading, terminator minima and flare anomalies |
| B. Comparable with a word, short against a long message | One loss removes most of a word or several words. Only spreading across words, or a code across words, can average it, and only if the message is several times longer than the loss | Fades on a quiet HF path (2 to 19 s on average at −10 dB, 1% four times longer) against words of 5 to 20 s. Two-ray nulls of 2 s to 5 minutes, at a fixed spacing. Variation of 1 to 10 minutes on a poor link. LF and MF night fades against 20 s or 123 s words. Focusing minima. Faraday nulls at 144 MHz. Ground-reflection lobes. Troposcatter fades at 50 to 145 MHz (4 to 17 s). Other users, radar bursts and slot-timed stations (2.5 s to minutes). Waits between meteor trails at useful power (seconds to a minute) |
| C. As long as the message or longer, or not steady | No span the modem can hold averages it. It is a change of state. The remedies in the literature are another time, frequency or route, or a message long enough to outlast it | Short-wave fadeout, polar cap absorption, auroral absorption events, storm depression. Loss of the layer at dusk and its return at dawn; the MF step between day and night; day-to-day deciles of 8 to 17 dB; seasonal and diurnal troposcatter change; sky noise behind the Moon; evening flutter for hours. Meteor waits at 100 mW; Faraday nulls at 432 MHz; a radar that stays for hours. Any onset: the part of a message after it is lost as a block, and the statistics of the first half of a message do not describe the second half |

One qualification, *derived here*: at 0.5 Hz a 5 s word holds 2.5 reciprocal
spreads, where 1% of words lose between 3.8 and 6.3 dB (section 2.3).
"Disturbed HF for any word" therefore holds for a margin of 6 dB or more,
not for 3 dB.

## 10. Moderate, severe and worst cases side by side

**On all three kinds of link the moderate case takes about a tenth of the
time, the severe case takes minutes at a stretch, and the worst case takes
hours to days.** Each cell is drawn from the rows the review marks with that
class (sections 3.5, 4.3 and 5.5) and keeps their labels and the basis of
each figure. Fade lengths on the HF and VHF rows marked "model" or "scaled"
are not measurements. Column (b) holds MF figures as well as LF and VLF
ones.

| Case | (a) HF sky-wave link | (b) LF, MF or VLF link with words of hundreds to thousands of seconds | (c) Weak-signal VHF path |
| --- | --- | --- | --- |
| Moderate | Fast fading with the ten-second variation of a good link. 10 dB down for 9.5% of the time. A −10 dB fade lasts 0.19 to 19 s on average for spreads of 1 to 0.01 Hz, every 2 s to 3.3 min; 1% of deep fades last four times longer. All `[derived]` from the model, not measured. Swings of 10 to 20 dB within two minutes `[measured]`, modem estimates on the good links of one paper | Night fading below the lower decile at 155 kHz and 539 kHz: 3 min on average and 1% over 8 to 10 min `[derived]` from the Recommendation's gamma law; 1.5 to 2.6 an hour, 10% of the time `[standard]` from `[measured]`, two links; depth not stated for the measured links. A terminator minimum of 4 to 8 dB for about an hour, twice a day `[measured]`, plot readings at 10.2 to 13.6 kHz on paths of 9,000 to 10,000 km. A flare anomaly, mainly of phase, of 40 to 49 min at 10.2 kHz `[measured]`; the amplitude changed by −6 to +2 dB in one example at 5.17 kHz | Libration fading on the Moon path: fades of 0.1 to 0.9 s every 1 to 10 s `[derived]` from one `[measured]` echo width at 432 MHz and an `[operator report]`. Troposcatter fading: 1.3 to 5.7 s every 13 to 60 s `[derived]` from `[standard]`, scaled from 2 GHz by frequency. Both 9.5% of the time below −10 dB, the Rayleigh law |
| Severe | A poor link: variation over 1 to 10 min, 1 to 20% of seconds below the slowest data rate `[measured]`, one link. A focusing minimum of 20 to 30 dB on single modes (`[measured]`, second-hand from a search summary) for minutes to tens of minutes, every 15 to 60 min or 1 to 3 h `[documentation]`. Beats of two equal rays: nulls of 0.8 s to 4.8 min, 14% of every period below −10 dB `[derived]` from `[measured]` shifts on one path; the E and one-hop F pair, which has the longest periods, was measured 6 dB apart, which gives a null of 7.0 dB. Flutter: fades of 3 to 19 ms `[derived]`, model, in a nightly block of hours `[documentation]` | The zone at MF where ground wave and sky wave are equal: fades every 2 to 6 min `[derived]` from the `[standard]` rate of 10 to 30 an hour, up to 14% of the time below −10 dB `[derived]` for two equal rays. Night nulls of 10 to 40 dB for tens of minutes on one 168 km path at 5.17 kHz `[operator report]`, read from a plot at 600 s resolution | A Faraday null with linear antennas: 10 min in every 50 below −10 dB at 144 MHz `[derived]` from one `[measured]` evening, and about 1.5 h at 432 MHz `[derived]` from the same evening. Sky noise up to 10 dB higher for about 5 days a month at 144 MHz `[documentation]`. A weather front on a troposcatter path, no duration given `[standard]` |
| Worst | The path closes. Fadeout: over 40 dB at 7 MHz `[measured]` in one event at one site; 13 to 39 min on average by flare class `[modelled]`, read as an abstract only; up to about 3 h `[measured]`, earlier note; sudden onset `[documentation]`; at least 0.6% of all hours `[derived]`. Polar cap absorption and storm depression: hours to days `[documentation]`, `[measured]`. Night above the usable frequency: all night, every night `[measured]` on one 7 MHz link, `[documentation]` | The MF step between day and night on a fixed plan: 19 dB over two hours at dusk, 26 dB at dawn, half of each day `[derived]` from `[standard]`. Polar cap and storm effects on polar VLF paths: hours to 10 to 20 days `[documentation]`, attenuation not quantified | Meteor scatter at 100 mW without antenna gain: no signal between trails, a wait of 30 min on average and over 2.3 h in 1% of cases `[derived]` from an earlier note's calculation of about two usable trails an hour |

For case (b): against a 123 s word a 3-minute fade covers the word and its
neighbours. Against a 1,024 s word it takes 18% typically, and about half
for 1% of fades ([HT §12.2][ht-122]) `[review inference]`.

## 11. What this means for interruption tolerance

This section is inference: the review's ([HT §12][ht-12]) and, where marked,
this note's. It designs nothing. **Set against the layout, the losses of
this note fall on every scale: inside one coherent look, on single tones,
across a group of words, on whole words, and beyond any message.**

### 11.1 The scales of the layout

From the [synthesis brief][sb-scales]. "Width" is the number of words whose
tones are interleaved: two to seven by profile today, and one, which is no
interleaving across words, for a word longer than half the history budget
([RC §2.3][rc-23]). The history budget is the length of signal the receiver
keeps in memory to search for one group.

| Scale | Size | A loss of this length |
| --- | --- | --- |
| Tone | 16 ms to 1.28 s; thousands of seconds below 9 kHz | Shorter: attenuates every tone alike |
| Stripe (width × tone) | 0.1 s to 9 s at width seven | Between tone and stripe: falls on single tones of whichever words hold those slots ([CALC §4][calc-4]) |
| Word | 5 s, 20 s, 123 s, 1,024 s, hours | |
| Group span (width × word) | up to 143 s, 287 s, 573 s or 1,024 s by profile | Between stripe and group: costs every word of the group the same share |
| Message | one group up to seven words; then several groups | Longer than a group: removes whole words, which nothing rebuilds |

The 143 s, 287 s, 573 s and 1,024 s of the table are the largest spans the
profiles allow. They are caps set by the history budget
([synthesis brief][sb-corr], correction 2), not the spans in use. The span
of a group is its width times its word, which can be much less: seven words
of 5 s span 35 s and seven words of 20 s span 140 s. The seven words of
20.48 s sent on 24 December 2026 would under the present rule be one group
that fills its 143.36 s cap `[derived]`. Seven words of 122.88 s, the word
length of the four-word message sent on 26 December 2026, would be one
group of 860 s under the 1,024 s cap (*derived here*: 7 × 122.88 s; the
review gives the width of seven and the cap). Neither message was sent
striped `[measured]` ([RC §2.6][rc-26]). The comparisons below say which of
these they mean.

The brief has since corrected three other entries of the table
([synthesis brief][sb-scales], corrections under the table). "Attenuates
every tone alike" is true only of a repeated loss much shorter than one
coherent look; a loss inside one look costs twice its decibels (section
2.5). "Costs every word of the group the same share" holds for a loss long
against a stripe; for words of few long tones under repeated fades shorter
than a word, striped words need 0.2 to 1.8 dB more margin than unstriped
words in the cases calculated ([CALC §2][calc-2], Table E, `[derived]`;
section 11.5). "Which nothing rebuilds" describes the present structure,
which has no code across words.

A message of about 130 words lasts 11 minutes with 5 s words, 43 minutes
with 20 s words, 4.4 hours with 123 s words and 37 hours with 1,024 s words
(*derived here*: 130 times the word length).

### 11.2 Where the losses of this note fall

Inference of this note, from the lengths in sections 3 to 7.

| Against the layout | Losses of that length |
| --- | --- |
| Shorter than the shortest tone (16 ms) | Flutter fades at 39 to 57 Hz (3.3 to 4.9 ms); lightning pulses (3 to 8 ms); multipath in a vehicle at 145 and 435 MHz (11 and 3.7 ms). All are shorter than one coherent look of 16 ms, so the level changes within a look, the case of section 2.5 |
| Within the range of tone lengths (16 ms to 1.28 s) | Flutter at 10 Hz (19 ms); a sounder pass (30 ms); disturbed HF fades (0.19 to 0.38 s); libration fades (0.1 to 0.9 s); multipath when walking at VHF (65 ms to 0.2 s); a meteor trail (0.41 s on average); a lightning cluster (about 1 s). A fade of several looks inside a longer tone costs about its share of the tone (section 2.5) |
| Within the range of stripes (0.1 to 9 s) | Quiet-path fades at 0.1 Hz (1.9 s, 1% four times longer); beat nulls of 0.8 to 7 s; excursions of the ten-second variation (about 2 to 4 s); troposcatter fades at 145 and 432 MHz (1.3 to 5.7 s); radar bursts (2.5 to 10 s) |
| Between a stripe and a group span | Quiet-path fades at 0.01 to 0.03 Hz (6 to 19 s); beat nulls of 10 to 16 s; a slot-timed station (12.64 s on, 17.36 s off); troposcatter fades at 50 MHz (11 to 17 s). All of these are shorter than a group of seven 5 s words (35 s). Against the larger caps only: an LF or MF night fade (3 min, shorter than the 287 s cap and above) and the 7-minute quasi-period at VLF (shorter than the 573 s cap and above) |
| Longer than a group span: minutes to a few hours | LF and MF night fades against the shorter spans (35 s, 140 s and the 143 s cap); poor-link variation (1 to 10 min); the 4.8-minute beat null that two equal rays would give at the 2,000 s period (the pair measured at that period was 6 dB apart, which gives a 7.0 dB null); focusing minima; a Faraday null at 144 MHz (10 min in 50) and at 432 MHz (92 min); an occupied channel (one 550 s episode); a short-wave fadeout (13 to 39 min on average); a terminator minimum (about 1 h); meteor waits at 100 mW (30 min on average) |
| Hours to days | The nightly loss of the layer; the MF step between day and night; polar cap absorption and storm depression; sky noise behind the Moon (about 5 days); disturbance of polar VLF paths (10 to 20 days). These outlast every message except the longest of section 11.1 |

**Below 9 kHz the comparison shifts.** Tones last thousands of seconds and
words last hours. Apart from night-to-night changes of about ±2 dB on long
paths, what the review has below 9 kHz is one path, 168 km at 5.17 kHz:
night nulls of 10 to 40 dB lasting tens of minutes `[operator report]`,
read from a plot at 600 s resolution; a minimum of at least 20 dB at local
sunrise, with no stated length `[operator report]`; and one flare example
in which the amplitude changed by −6 to +2 dB. The terminator minimum of
about an hour is from 10.2 to 13.6 kHz on paths of 9,000 to 10,000 km, and
the 40 to 49 minutes are the lengths of flare anomalies of phase at 10.2
kHz ([HT §6.2][ht-62] to [HT §6.4][ht-64]). Carried to a link below 9 kHz,
these lengths are of the order of one tone and short against the word. The
review calls every such item short against a word of hours
([HT §6.5][ht-65]) `[review inference]`. How a loss that covers part of
one tone is felt depends on the length of the coherent look (section 2.5;
[CALC §1.2][calc-12]), which this note does not have for that profile.

### 11.3 The span a margin needs, against the spans the layout has

*Derived here* from section 2.4 (99% of spans, model): a 3 dB margin needs
840 s at 0.01 Hz, 84 s at 0.1 Hz and 8.4 s at 1 Hz; a 1 dB margin needs
6,360 s, 636 s and 64 s. The planner's own default margin is 3 dB; 13 dB is
the default of the satellite panel ([synthesis brief][sb-corr], correction
5).

- At 1 Hz a 3 dB margin needs 8.4 s: a span longer than a 5 s word and
  shorter than a 20 s word or a group of seven 5 s words (35 s).
- At 0.1 Hz it needs 84 s: more than a 5 s or 20 s word alone and more than
  a group of seven 5 s words (35 s); less than a group of seven 20 s words
  (140 s), less than a 123 s word, and less than every group-span cap (143
  s to 1,024 s).
- At 0.01 Hz it needs 840 s: more than a 5 s, 20 s or 123 s word, more than
  a group of seven 5 s or 20 s words, and more than three of the four
  group-span caps (143, 287 and 573 s). A 1,024 s word, a word of hours and
  a group of seven 123 s words (860 s, section 11.1) are longer.
- A 1 dB margin at 0.1 Hz needs 636 s. Of the four caps only the 1,024 s
  one admits that, and a group reaches it only with long words: one 1,024 s
  word, or six or seven 123 s words (737 s and 860 s, *derived here*: 6 and
  7 × 122.88 s). At 0.01 Hz it needs 6,360 s, which is 1.8 hours. No span
  up to 1,024 s holds that. A single word of about 1.8 hours or more would,
  and the scales of section 11.1 include words of hours.
- The review states that a 13 dB reserve covers a single word in 99% of
  cases only when the word is longer than about `0.4/D` ([HT
  §12.3][ht-123]). For the 3 dB default the same test asks for a word, or an
  evenly shared group, longer than about `8.4/D`.

These figures cover the fast fading of the model only. The slower processes
of section 3.3 come on top.

### 11.4 What the evidence favours or rules out

The review's seven points ([HT §12.3][ht-123]) `[review inference]`, each
under the conditions of the sections it rests on.

1. A margin in decibels and a tolerated fraction of lost time are the same
   quantity only for an equal-weight energy sum, and only on average. A span
   sized to the mean fade is not enough, because the fade lengths have a
   power-law tail.
2. The span that matters is set by the slowest steady process present, and
   several are present at once.
3. Regular losses argue against regular placement. Two-ray nulls, Faraday
   nulls, ground lobes, radar sweeps and slot-timed users repeat at fixed
   spacings from seconds to an hour.
4. Quiet paths are the hard case for short words.
5. Losing the end, the beginning or the middle are different events.
   Onsets of fadeouts, dusk, and a radar arriving remove everything after a
   moment; dawn, an aircraft pass and a band opening supply only a
   beginning or a middle. Nothing found suggests that losses favour any
   particular part of a message, which supports treating every part as
   equally exposed.
6. Noise rises are losses too, and they are the ones a receiver can
   mishandle.
7. For meteor scatter and aircraft scatter the question is inverted: the
   path is present for a small part of the time, at moments nobody chooses.

The review also tabulates what can be missing from a transmission of 10 s, 2
minutes, 17 minutes, 3 hours and 24 hours ([HT §12.2][ht-122]). Its
answers are: up to all of it for 10 s; a tenth to all of it for 2 minutes,
3 hours and 24 hours; and a fifth to all of it for 17 minutes.

### 11.5 Check against the calculations

No figure of the review disagrees with a figure of the calculations. The two
never compute the same number: the review uses a fading process, the
calculations use on-off patterns. They meet at these points.

- **Same detector.** The review's span loss is the calculations' lost share
  of a word's energy ([CALC §1][calc-1]). The calculations state the rule
  exactly, for energy and for each word. The review's "only on average"
  refers to the chance element in how much energy a given span receives.
- **Regular losses.** An unmixed regular layout loses every tone of some
  word when a periodic loss has the period of a stripe ([CALC §2][calc-2]).
  That agrees with point 3 above. The present order is mixed: the stripe
  order is pseudo-random. CALC reports that it "never lost a word in these
  cases". The mixing has a cost of its own, because each word draws a
  different share of the loss: the worst of 64 words of 96 tones needs
  3.10 dB where the average loss is 1.76 dB, under a gate 40 s on and 20 s
  off `[derived]`. CALC also finds that for words of 96 tones of 1.28 s
  striping needs more margin than no striping under every periodic gate it
  calculated: 0.2 to 1.8 dB more for groups of seven and 0.2 to 1.1 dB
  more for striping over the whole message. With 1,280 tones of 16 ms the
  three are within 0.2 dB of one another, and striping still wins against
  a loss as long as a word. These are counts of tones at the worst phase,
  not decoding probabilities ([CALC §2][calc-2], Table E, `[derived]`).
- **Slow losses.** When the obstruction is slow against the message nothing
  helps but margin and time ([CALC §3][calc-3]). That is class C.
- **What the calculations add.** A span average is shared evenly between the
  words of a group only on average. For a loss scattered at the scale of
  single tones, the worst of four words of 96 tones is 1.9 dB below its
  share when half the message is lost, with probability 10⁻³ ([CALC
  §4][calc-4]) `[bound]`. Class A of section 9 says nothing of this.
- **What the calculations exclude.** Extra noise during a loss, unequal
  noise between tones, and fading inside a coherently integrated interval,
  which is one coherent look and not one tone (section 2.5). The rule also
  needs a receiver that adds raw energies with equal weight, without
  normalising, clipping or saturation, and known timing, frequency and
  drift ([CALC §1.2][calc-12]). Its sixth condition, added later, is that
  the surviving tones still tell the words apart: at a 13 dB loss a word of
  96 tones keeps five tones, with a separation loss of 2.2 dB at the median
  and 4.0 dB in one case in ten, and 4.3 × 10⁻⁴ of draws ambiguous; a
  32-tone word that loses 95% is ambiguous in 69% of draws `[derived]`,
  geometry for random draws of the label equations and not failure rates
  ([CALC §5][calc-5]; section 2.1). Sections 2.5 and 7 name where the
  phenomena of this note meet those exclusions.

## 12. Contradictions

The review lists fifteen contradictions and doubts ([HT §16][ht-16]). None
is dropped. Five more were found while writing this note, and four more
when the note was checked against its sources (rows 21 to 24).

| # | Subject | One side | Other side | Status |
| --- | --- | --- | --- | --- |
| 1 | Length of interference and polarization fades at HF | A fraction of a second to a few seconds (ITU handbook §6.5.3.1) | A 15 to 25 s correlation interval for one mode (same handbook); beats of 6 s to 2,000 s from measured shifts | Quiet-path measurements in earlier notes support the long values. The handbook may describe busy channels with many modes; it does not say |
| 2 | Which amplitude law applies | Rayleigh over 3 to 7 minutes | Log-normal over 30 to 60 minutes and at LF and MF at night; another law for one mode; worse than Rayleigh for two equal rays | The formulas assume the first. Read through them, 10 to 30 fades an hour imply −10 dB fades of 17 to 50 s, where the measured lower-decile fades average 3 minutes. The definitions of a fade differ. The 10 to 30 fades an hour are the Recommendation's figure for night sky-wave modes in general, not for the two measured links |
| 3 | Fade rate proportional to frequency | Handbook: 10 an hour at 1 MHz, so 5.4 at 539 kHz and 1.6 at 155 kHz | Measured: 1.8 to 3.5 median crossings an hour at 539 kHz and 2.3 to 4.6 at 155 kHz | The LF link fades more often than the MF link, not less |
| 4 | Intermediate variation | Model: 4 dB, time constant 10 s; the good links fit | The poor link varies strongly over 1 to 10 minutes and does not fit | Three links; dates given only for the four days of the US runs |
| 5 | Duration of auroral absorption | About 30 minutes (one enhancement) | Means of 5.1 and 12 hours (an event defined by a geomagnetic index) | Both can be true |
| 6 | Polar cap absorption | About two days on average, up to four, 0 to 14 a year, above about 60° (handbook §2.3.2.6) | Up to a few days, 10 to 12 a year at solar maximum, above 64° (§7.3.6.2); 10 to 20 days on VLF paths across the pole (§4.2.5); up to about ten days (earlier note); mean 8 hours for moderate events | The observables and thresholds differ |
| 7 | Period of travelling disturbances | Average 20 minutes (handbook) | 15 to 60 minutes and 1 to 3 hours; 30 minutes to 2 hours (second-hand); 15 to 30 minutes for focusing fades (earlier note) | A range, not one value |
| 8 | Faraday rotation at 432 MHz | May stay nearly constant for several hours (ARRL handbook) | Measured at one ninth of the 144 MHz rate: about 24° an hour that evening `[derived]` | That changes the coupling of a linear antenna materially within two hours |
| 9 | Coherence time at 144 MHz on the Moon path | Several seconds (handbook, from a 0.2 Hz spread) | About 1.3 s (reciprocal of the measured 432 MHz half-power width, scaled by frequency) | An earlier note records the same disagreement |
| 10 | Occupancy and the "quiet frequency" | Every occupancy figure is for a channel hundreds of times wider than a tone bin | An earlier note warns against scaling | Whether a narrow bin is hit depends on the emitter. The evidence does not say how often |
| 11 | Signal loss against loss of signal-to-noise ratio | 40 dB of signal lost in the one measured fadeout | The noise fell 12 dB | Absorption depths overstate the loss at sites limited by distant noise, not at sites limited by local noise |
| 12 | Kille's lost seconds on the UK links | Text: about 1% of each run passed no data | Table: up to 10% of seconds lost at 75 bit/s | The share includes idle periods, so it is an upper estimate. The US runs were only 59 minutes each, in daytime |
| 13 | The 1,024 s limit and the phenomena | The largest interleaved group in the research brief is seven words within 1,024 s | That is shorter than a focusing cycle, an LF or MF fade cycle, a Faraday cycle at 144 MHz and every event of section 3.4 | A statement about time scales, not a criticism: the limit comes from receiver memory and search. See row 16. "Every event" is too strong by the review's own figures: a class C1 fadeout averages 13 minutes (780 s), 40% of sporadic-E events last under 2 minutes, and one auroral enhancement lasts minutes to hours (sections 3.4 and 3.5) |
| 14 | Fadeout duration by flare class | Means of 27 and 39 minutes for X1 and X10 (2023, modelled) | 68 and 132 minutes at the X1 and X10 thresholds (2022); a fixed 60 and 120 minutes for X1 and X5 in the absorption product of NOAA (the United States National Oceanic and Atmospheric Administration) | Definitions differ. None is a measured loss of a particular signal |
| 15 | The short-time occupancy statistic | A probability of about 0.85 of at least one free 3 kHz cell in 500 kHz near 14 MHz | The same authors describe very low activity | Not resolved. The statistic is recorded and not used |

Found while writing this note, between the review and the briefs, or inside
the review:

| # | Subject | One side | Other side | Status |
| --- | --- | --- | --- | --- |
| 16 | Group span | The review uses the research brief's "seven words within 1,024 s" | The history budget is 143.36, 286.72 or 573.44 s for some profiles and at most 1,024 s for the others; the lane cap, the largest width a profile allows, is four to seven ([synthesis brief][sb-corr], correction 2). These are caps. A group spans its width times its word: 35 s for seven 5 s words and 140 s for seven 20 s words (section 11.1) | Row 13 holds with more force for the shorter budgets, and with more again for groups of short words |
| 17 | Margin | The review tests a 13 dB reserve | 13 dB is the satellite panel's default; the planner's is 3 dB (correction 5) | Section 11.3 restates the test for 3 dB |
| 18 | Word length below 9 kHz | The review cites the research brief for words of "hours to days" below 9 kHz | The research brief gives hours to days for extreme HF paths, and tones of thousands of seconds below 9 kHz | This note uses the synthesis brief's scales: tones of thousands of seconds, words of hours |
| 19 | Class of the quiet path | The review's table marks quiet-path fast fading as moderate | The review also calls quiet paths the hard case for short words | The class describes the path, not its effect on a short word |
| 20 | Small figures | The review gives 7.5 to 13% for the share implied by the LF and MF counts, and labels the 1% fade length `[standard]` in its summary | The script gives 7.3 to 12.9%, and the review's own table labels that length `[derived]` | This note uses the script's figure and the table's label |
| 21 | How the focusing depth was read | HT §3.3: second-hand from a search summary of Vertogradov et al. (2005); "the abstract page did not open" | HT §13: "second-hand from an abstract" | This note uses the wording of HT §3.3 in sections 3.3 and 13. The paper itself was not opened |
| 22 | The longest beat null | 4.8 minutes below −10 dB at the 2,000 s period, for equal rays (HT §2.4, §9.1; "nulls of 2 s to 5 minutes" in §12.1) | The pair with that period, the E and one-hop F modes, was measured 6 dB apart, for which the null is 7.0 dB deep and never reaches −10 dB (HT §2.4) | The 4.8 minutes is what equal rays would give. Sections 3.2, 10 and 11.2 carry it with that condition |
| 23 | What was found below 9 kHz | The review sets a 3-minute fade, a one-hour terminator minimum and a 45-minute flare anomaly against a word of hours below 9 kHz (HT §6.5; class A of §12.1) | Those were found at 155 and 539 kHz, at 10.2 to 13.6 kHz and, as anomalies of phase, at 10.2 kHz. Below 9 kHz the review has night-to-night changes of about ±2 dB on long paths and one 168 km path at 5.17 kHz (HT §6.2 to §6.4) | The review labels the step `[review inference]`. Sections 4.2, 10 and 11.2 give each item with its frequency |
| 24 | Reach of the energy rule | The review treats a margin in decibels and a lost share of a span's energy as the same quantity for an equal-weight energy sum, on average (HT §12.3, point 1) | CALC puts six conditions on the rule. The sixth, added later in the pass, is that the surviving tones still tell the words apart; it fails for words of few tones at large losses (CALC §1.2, §5) | The review's statement stands for energy. Whether the tones that remain identify the word is a separate limit (section 2.1). Neither source computes it for a fading path |

## 13. What this note does not establish

**The largest gap is that no measured distribution of fade lengths at HF
was found.** The list is carried over from the review ([HT §13][ht-13]),
with what was looked for and not found added to each item.

- **A measured distribution of fade durations or of intervals between fades
  for any HF sky-wave path.** Sections 2 and 3.1 are a model, validated at
  HF on parts of three selected, near-stationary intervals. Two searches of
  this pass found no measured distribution, and the earlier passes found
  none. Places where one might be were not searched or not opened: the
  papers of the DAMSON high-latitude campaign, Reports 266 and 304 of the
  CCIR (the International Radio Consultative Committee, which preceded
  the ITU Radiocommunication Sector), Watterson's 1970 paper, and Rao et
  al. (2002) on low-latitude fading (the two lists at the end of this
  section).
- **Whether real HF fade durations follow the deep-fade law.** Measured
  spectra are often peaked with heavy tails or made of a few lines. The
  first breaks the formula; the second gives regular fading.
- **The parameters of the intermediate variation.** The 4 dB and 10 s are
  second-hand. The measured series are a vendor's modem estimates on three
  links, without frequencies, with clipping and an idle transmitter. The
  level each data rate needs is not printed.
- **The rate at which an HF band closes at dusk**, in decibels per minute.
  Two searches found none, and the handbook gives none. The MF rates are
  from a planning curve.
- **Distributions of focusing depth and duration.** The 20 to 30 dB figure
  is second-hand from a search summary of Vertogradov et al. (2005); the
  abstract page did not open ([HT §3.3][ht-33]; section 12, row 21).
- **How long a narrow HF bin stays occupied or clear.** The occupancy
  measurements are for 1 or 3 kHz channels at a few sites and give shares of
  time, not durations. One search found a 1983 paper on durations as an
  abstract only, and related documents could not be fetched. How "free" is
  counted in the short-time statistic is not clear.
- **The burst structure of atmospheric noise at HF and MF**, lightning flash
  rates per storm, and the length and depth of the noise rise from a local
  thunderstorm.
- **Depths for LF and VLF night fading**, including the depth of the lower
  decile on the two measured links, and any statistics below 9 kHz beyond
  single paths read from plots.
- **Faraday and libration statistics on the Moon path** beyond one measured
  evening and one day of echo widths.
- **Troposcatter fading rates at 50 to 432 MHz.** They are scaled from 2 GHz
  by a proportionality the Recommendation states for the median rate. No
  duration is given for the sudden fading at a weather front.
- **Any measured time series for a moving HF terminal, or a handheld one.**
  The search found titles and abstracts only. No correlation distance for
  VHF shadowing, and no time scale for the variation of level at a fixed
  place, is given.
- **Joint behaviour.** The rows come from different paths, years and
  instruments. Nothing here says how often two of them coincide.
- **Anything about the modem's own performance.** No modem test, simulation
  of the modem or planner value is involved. The calculations add that the
  real receiver's scorer normalises and clips, and that acquisition from a
  fragment and the end of a message are not modelled ([CALC][calc]).

**Also looked for and not found.** A search that found nothing does not show
that nothing exists. Duration statistics for sporadic-E blanketing of an HF
path (one search; P.534-6 gives none). Sunrise and sunset fade data in a
history of an LF time-signal station. Statistics of how often an aircraft
crosses a given path. The share of time taken by focusing, auroral
absorption, storm depression, VLF and LF night fading and night nulls below
9 kHz.

**Searches the review did not run**, for lack of budget ([HT §14][ht-14]):
the papers of the DAMSON high-latitude campaign, for fade or outage
durations; CCIR Reports 266 and 304 on fading; Watterson's 1970 paper and
the sources of Recommendation ITU-R F.1487; the NOAA absorption-prediction
documentation, studies of auroral
absorption spikes with riometers (absorption monitors), and the occurrence
of polar cap absorption by cycle; Recommendation ITU-R P.372, the Spaulding
and Middleton papers, Watt's *VLF Radio Engineering* and further Stanford
VLF papers, for the time structure of impulsive noise; Recommendation ITU-R
P.684 for LF sunrise and sunset fades; auroral scatter and trans-equatorial
propagation at 144 MHz, aircraft traffic statistics and meteor waiting times
at 144 MHz; libration statistics measured on 144 MHz echoes; the Gott and
Laycock occupancy papers and hidden-Markov models of HF channel activity;
lightning flash rates and the duration of storm-cell noise at MF and HF;
handheld and pedestrian measurements at HF.

**Sources the review names but did not open** ([HT §15][ht-15]): Gott, Dutta
and Doany (1983); Gott, Wong and Dutta, "Occupancy measurements across the
entire HF spectrum" (1982), a paper of AGARD (the NATO Advisory Group for
Aerospace Research and Development); the AGARD paper at
<https://apps.dtic.mil/sti/pdfs/ADP006284.pdf>, to which access was refused
(the review does not say whether it is the same paper); Pantjiaros, Wylie,
Brown, Gott and Laycock, "Extended UK models for high frequency spectral
occupancy", *IEE Proceedings - Communications* 145, p. 168, 1998,
doi:10.1049/ip-com:19981711, to which access was refused and which remains
unread (the review gives the publisher's page; the coordinator's note in HT
§15 gives the identifier); Pederick and Cervera's interference model (2016);
Rao et al. on low-latitude fading and noise (2002); a 2017 US Navy report on
a mobile wideband near-vertical HF channel; an IEEE paper on a whip antenna
on a jeep; the full text of Vertogradov et al. (2005), and Chernogor and
Garmash (2022); Johnson (1997), Furman and Koski (2008, 2009) and Goodman
(1992); NBS Monograph 80; Report ITU-R TF.2487; Rice (1958) and Jakes
(1974); report TR-91-277 of NTIA (the United States National
Telecommunications and Information Administration); Rehr and McArthur on
aircraft scatter; a Rutherford Appleton Laboratory page on day and night
changes of the maximum usable frequency.

## 14. Open questions

Gathered from the review's closing sections ([HT §13][ht-13] to [HT
§16][ht-16]).

1. Do real HF fade lengths follow the model, on quiet paths above all?
   Section 2 rests on the answer.
2. How long do nulls from two rays last on a quiet HF path: a few seconds,
   as the handbook says, or tens of seconds to minutes, as the measured mode
   shifts imply?
3. What are the true parameters of the variation over ten seconds to ten
   minutes, and how common is the poor-link behaviour?
4. How deep and how long are focusing minima, as distributions?
5. How fast does an HF band close at dusk?
6. How long does a bin as narrow as one tone stay occupied or clear at HF?
7. What is the burst structure of atmospheric noise at HF and MF?
8. How deep are LF and VLF night fades, and what are the statistics below 9
   kHz?
9. Which spread applies to the Moon path at 144 MHz, 0.2 Hz or about 0.65
   Hz, and how does Faraday rotation behave over many evenings?
10. What are the measured troposcatter fade rates at 50 to 432 MHz?
11. How often do two of these causes coincide?
12. How does the real receiver, whose scorer is not a plain energy sum,
    respond to fading that changes within one coherent look and to noise
    bursts? Neither the review nor the calculations address it.

[ht]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md
[ht-out]: reviews/scripts/review-hf-lf-and-terrestrial-path-interruption-time-structure.out.txt
[ht-21]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#21-the-level-crossing-formulas
[ht-22]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#22-the-distribution-of-fade-durations-and-of-the-intervals-between-fades
[ht-23]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#23-how-much-of-a-finite-span-the-fading-removes
[ht-24]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#24-regular-fading-from-two-rays
[ht-25]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#25-how-well-measurements-follow-the-formulas
[ht-31]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#31-measured-signal-to-noise-series
[ht-32]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#32-the-usual-model-of-this-variation
[ht-33]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#33-focusing-and-defocusing-by-travelling-disturbances
[ht-34]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#34-within-the-hour-and-from-day-to-day
[ht-41]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#41-short-wave-fadeout
[ht-42]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#42-polar-cap-absorption
[ht-43]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#43-auroral-absorption
[ht-44]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#44-storm-depression-of-the-reflecting-layer
[ht-45]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#45-loss-of-the-reflecting-layer-at-dusk-and-dawn
[ht-46]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#46-sporadic-e
[ht-47]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#47-evening-spread-f-at-low-latitudes
[ht-51]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#51-other-users-measured-occupancy
[ht-52]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#52-emitters-with-a-fixed-cycle
[ht-53]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#53-atmospheric-noise-bursts
[ht-54]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#54-noise-that-falls-with-the-signal
[ht-61]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#61-night-fading-at-lf-and-mf-measured-durations
[ht-62]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#62-vlf-and-lf-day-and-night
[ht-63]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#63-sunrise-and-sunset
[ht-64]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#64-sudden-disturbances-at-vlf-and-lf
[ht-65]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#65-words-that-last-hours
[ht-71]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#71-earth-moon-earth-at-144-and-432-mhz
[ht-72]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#72-troposcatter
[ht-73]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#73-meteor-scatter
[ht-74]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#74-aircraft-scatter
[ht-75]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#75-aurora-sporadic-e-and-other-ionospheric-modes-at-vhf
[ht-8]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#8-a-terminal-that-moves-on-hf-or-vhf
[ht-91]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#91-hf-sky-wave-3-to-30-mhz
[ht-92]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#92-mf-and-lf-sky-wave-and-vlf
[ht-93]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#93-vhf-and-uhf-weak-signal-paths
[ht-94]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#94-noise-and-other-signals-any-path
[ht-95]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#95-a-moving-terminal
[ht-10]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#10-sources-and-reading-status
[ht-12]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#12-what-a-longer-span-can-average-out-and-what-it-cannot
[ht-121]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#121-three-classes
[ht-122]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#122-what-can-be-missing-from-a-transmission-of-a-given-length
[ht-123]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#123-what-the-evidence-favours-or-rules-out
[ht-13]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#13-what-this-review-does-not-establish
[ht-14]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#14-searches-not-run
[ht-15]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#15-sources-named-but-not-opened
[ht-16]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md#16-contradictions-and-doubts
[calc]: calc/README.md
[calc-1]: calc/README.md#1-the-energy-rule-for-one-word
[calc-12]: calc/README.md#12-conditions
[calc-5]: calc/README.md#5-how-many-labels-must-survive
[calc-13]: calc/README.md#13-results
[calc-2]: calc/README.md#2-retained-energy-of-the-worst-word-by-layout
[calc-3]: calc/README.md#3-delivery-through-random-obstruction
[calc-4]: calc/README.md#4-scattered-loss-and-the-number-of-tones-per-word
[rc]: reviews/review-repository-interleaving-and-field-evidence.md
[rc-23]: reviews/review-repository-interleaving-and-field-evidence.md#23-the-width-rule
[rc-26]: reviews/review-repository-interleaving-and-field-evidence.md#26-worked-examples
[brief-modem]: reviews/research-brief.md#the-modem-as-far-as-a-reviewer-needs-it
[n20]: 20-terrain-buildings-and-the-body.md
[sb-corr]: reviews/synthesis-brief.md#corrections-to-the-research-brief
[sb-scales]: reviews/synthesis-brief.md#scales-of-the-layout-for-the-closing-section-of-each-note
[itu-hdb]: https://www.itu.int/dms_pub/itu-r/opb/hdb/R-HDB-32-1998-PDF-E.pdf
[p1321]: https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.1321-5-201507-I!!PDF-E.pdf
[p617]: https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.617-6-202509-I!!PDF-E.pdf
[p1406]: https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.1406-2-201507-I!!PDF-E.pdf
[p534]: https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.534-6-202109-I!!PDF-E.pdf
[nbs133]: https://nvlpubs.nist.gov/nistpubs/Legacy/TN/nbstechnicalnote133.pdf
[kille]: https://www.isode.com/wp-content/uploads/2025/11/Nordic-ITV-Paper.pdf
[witvliet]: https://ris.utwente.nl/ws/portalfiles/portal/284844584/2022_Witvliet_NVIS_Nordic_HF.pdf
[miller]: https://hamsci.org/sites/default/files/article/file/QST0825%20Miller-Frissell%20About%20TIDs.pdf
[taylor]: https://wsjt.sourceforge.io/Hbk_2010_Ch30_EME.pdf
[moncur]: https://n5dux.com/ham/files/pdf/Aircraft%20Enhancement.pdf
[balint]: https://imeko.org/publications/tc4-2017/IMEKO-TC4-2017-050.pdf
[bechet]: https://ie.utcluj.ro/files/acta/2015/Number4/paper05_Bechet.pdf

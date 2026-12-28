# Review: natural noise and natural signals inside a 1 to 5 kHz passband

28 December 2026 (UTC) · evidence review for the interference and distortion
pass · research only, no modem code or value is changed

Arithmetic: [`scripts/review-natural-noise-and-signals.py`](scripts/review-natural-noise-and-signals.py),
output [`scripts/review-natural-noise-and-signals.out.txt`](scripts/review-natural-noise-and-signals.out.txt).
Labels are those of the [brief](research-brief.md). "Note 12" and "note 50" are
this repository's earlier reviews of [noise below 9 kHz][n12] and of
[noise from 300 kHz to 30 MHz][n50]. They hold most of the levels, and this
review adds structure in time and frequency. A figure marked *via note 12* or
*via note 50* was read there in the primary source and was not re-opened here.

## 1. Findings

1. **Most natural interference is not line-like.** In a passband of a few
   kilohertz, lightning is a train of short broadband pulses. Galactic noise
   and the solar continuum are flat floors that move slowly. Solar bursts are
   flat floors that jump. None of these leaves a narrow stripe on a
   spectrogram. `[review inference from the measurements below]`
2. **There are real natural exceptions, and they are narrow.**
   - *Magnetospheric line radiation*, 1 to 4 kHz: lines 5 to 10 Hz wide
     `[measured; abstract]`, events of about 30 minutes `[measured; abstract]`,
     drifts up to 40 Hz per minute `[measured; second-hand]`.
   - *Auroral roar*, near 2.6 to 3.0 and 4.0 to 4.5 MHz: features no wider
     than 6 Hz `[measured, upper bound]`, lasting tens of milliseconds to tens
     of seconds.
   - *Tweeks*, at night near 1.7 to 1.8 kHz and its multiples: tails of 15 to
     60 ms `[measured; via note 12]`.
   - *Chorus and triggered emissions* below 9 kHz: gliding tones at roughly
     0.15 to 4 kHz per second.

   The first two are mainly high-latitude phenomena.
3. **Peaks stand 20 to 50 dB above the median in the modem's bandwidth.**
   In the standard's amplitude model, 10 MHz atmospheric noise in 3 kHz
   exceeds its own median by about 23 dB for 1% of the time and 37 dB for
   0.01%. For 1 MHz on a summer afternoon the figures are about 30 and 48 dB.
   Gaussian noise gives 8 and 11 dB. `[derived from a standard's model]`
4. **Impulses are clustered, not independent.** At 26 kHz they arrive in
   groups of about 8 to 11 lasting about 1 s, with 1.7 to 4.7 groups per
   second above high thresholds `[measured fit; one polar site, one month]`.
   Counts in 5 s windows would then vary 11 to 18 times more than for
   independent arrivals `[modelled]`.
5. **Discarding whole transforms is not a cheap answer to impulses.** With
   those rates, 33 to 75% of 32 ms looks contain at least one impulse
   `[modelled, 26 kHz case]`. Each pulse lasts about a millisecond or less, so
   removal in the time domain, before the transform, touches far less data
   `[review inference]`.
6. **An average over minutes can be set by one second.** One burst shorter
   than 2 s raised a two-minute average by 5 to 30 dB at Malta, in a
   10 to 350 Hz band `[measured; via note 12]`. Mean power is therefore a poor
   floor estimate, and a median or low quantile is less exposed
   `[review inference]`.
7. **No natural source reviewed here explains a steady line at one VHF
   frequency for a whole pass.** Every natural VHF emission found is tens of
   kilohertz wide or more, or lasts only seconds. The JO-97 line in the brief is
   more consistent with a man-made or receiver-generated source
   `[review inference; not an identification]`.
8. **The evidence is uneven.** VLF statistics are good. HF atmospheric pulse
   timing in a voice bandwidth exists in a 1970 report that was not available.
   For precipitation static on a fixed ground antenna, no spectrum, level or
   pulse rate was found.

## 2. Three classes, because a filter must treat them differently

| Class | Natural members | Appearance in 1 to 5 kHz | What separates it from a wanted tone |
|---|---|---|---|
| **A. Broadband pulse** | Lightning at every band; MF burst wave packets; corona pulses | Vertical stroke, all bins at once, shorter than one look | Fills the band; much shorter than a tone |
| **B. Floor change** | Galactic noise; solar continuum and bursts; polar hiss; Jovian S bursts; the sum of distant lightning | All bins rise together, for 0.1 s to hours | Flat across the band; no single-bin excess |
| **C. Line-like or gliding** | Magnetospheric lines; auroral roar; tweek tails; chorus, whistlers, triggered emissions | One bin or a slanted track | Duration, slope or fixed frequency; **sometimes nothing in a single look** |

This grouping is `[review inference]`. Class membership depends on bandwidth.
A solar stria is a narrow line to a radio telescope and a floor change to a
voice channel, because it is 20 to 100 kHz wide (section 6).

### 2.1 How line-like is each swept signal?

The table uses published sweep rates, a 32 ms look (31.25 Hz bin) and a
2.8 kHz band. `[derived]`, script part 1.

| Signal | Sweep rate | Movement in one look | Time in one bin | Time to cross 2.8 kHz |
|---|---:|---:|---:|---:|
| Magnetospheric line, fastest quoted | 40 Hz/min | 0.02 Hz | 47 s | 70 min |
| Chorus element, Gulmarg | 0.155 kHz/s | 5 Hz | 200 ms | 18 s |
| Chorus element, Jammu | 1.14 kHz/s | 36 Hz | 27 ms | 2.5 s |
| Triggered emission, upper figure | 4 kHz/s | 128 Hz | 8 ms | 0.7 s |
| Auroral roar feature | 100 kHz/s | 3.2 kHz | 0.3 ms | 28 ms |
| Solar stria at 30 MHz | 30 kHz/s | 1 kHz | 1 ms | 93 ms |
| Solar type III at 72 MHz | 2.6 MHz/s | 83 kHz | 0.01 ms | 1 ms |
| Jovian S burst | 20 MHz/s | 640 kHz | 0.002 ms | 0.14 ms |

A rate near 1 kHz/s is the awkward one. The element stays in one bin for about
one look, then moves to the next. That is also what the wanted hopping tone
does, although a chorus element moves to the *adjacent* bin and the wanted
schedule usually does not `[review inference]`.

## 3. Lightning: amplitude statistics

### 3.1 What has been measured, and the models

**Voltage deviation.** Vd is 20 log10 of the rms envelope over the mean
envelope. It is 1.05 dB for Gaussian noise. The standard's amplitude
distributions are indexed by Vd alone `[standard; via note 50]`.

**Bandwidth dependence.** Vd rises with bandwidth. The relation in NTIA Report
85-173 came from MF recordings filtered from 100 kHz down to 6 Hz. Its authors
call it strictly valid only at MF and urge care at LF and below
`[standard; via note 50]`. Converted to 3 kHz it gives about 5.8 dB at 10 MHz
and 7.4 to 10.8 dB at 1 MHz in summer `[derived; via note 50]`.

**Peaks above the median.** Note 50 ported the report's distribution
algorithm. Re-expressed relative to the median:

| Vd in the receiver bandwidth | Example | 1% | 0.1% | 0.01% |
|---|---|---:|---:|---:|
| 1.05 dB | Gaussian | 8 | 10 | 11 |
| 2.8 dB | mild | 17 | 21 | 25 |
| 5.7 dB | 10 MHz in 3 kHz | 23 | 31 | 37 |
| 7.7 dB | 1 MHz, summer night, 3 kHz | 26 | 36 | 42 |
| 10 dB | 1 MHz, summer afternoon, 3 kHz | 30 | 40 | 48 |
| 13 dB | the same, one deviation worse | 33 | 45 | 54 |

Decibels above the median envelope, exceeded for the stated share of time.
`[derived from the CCIR 322 model]`. The maps behind these examples exclude
local thunderstorms `[documentation; via note 50]`, so they are not worst case.

**Fitted heavy-tail models.** Chrissan fitted three laws to one-minute
records, mostly at 15 to 43 kHz in 400 to 2,000 Hz bandwidths
([Chrissan 1998][chr98]; [Chrissan and Fraser-Smith 2000][chr00])
`[measured; via note 12]`:

| Model | Fitted range | Average error | Best where |
|---|---|---|---|
| Hall | m 2.2 to 11, typically 3 to 4 | 10 to 22% | Near heavy lightning |
| Symmetric alpha-stable | α 1.1 to 2.0, typically 1.6 to 2.0 | 5 to 14% | Far from storms, polar |
| Field-Lewinstein | three parameters | 29 to 60% | Neither; its tail falls too fast |

The Hall law gives an independent check on the table above. For m = 3.05,
fitted at 17.5 kHz in 400 Hz with Vd 4.9 dB, the envelope exceeds its median by
19.6, 29.4 and 39.2 dB at 1%, 0.1% and 0.01% `[derived]`, script part 3. At
m = 2.2, the heaviest fit, the figures are 30, 47 and 63 dB. For m of 3 or less
the model's variance is infinite, so the model has no mean power to estimate.
Real noise is finite, so this is a property of the model, not of the noise.

**Middleton classes.** Class A describes interference narrower than the
receiver, and Class B interference that is wider. Lightning is a Class B case
`[via note 12]`. At 3 kHz, in 150 Hz, a Class B law and the Field-Lewinstein
law both fitted Italian and Norwegian data generally well, with errors of 2 to
3 dB in the transition region ([Dinger et al. 1980][din80])
`[measured; via note 12]`. The derivation of near-optimum detectors for both
classes is [Middleton and Spaulding 1983][mid83] `[abstract only]`.

### 3.2 When the noise is nearly Gaussian

- **Quiet polar conditions.** At Tromsø, 3 kHz amplitude distributions were
  Rayleigh in low-noise periods. Clipping then gained little or nothing
  `[measured; opened]`.
- **Background between pulses.** With impulses removed, usually leaving more
  than 95% of samples, Nyquist-spaced samples were well described as white
  Gaussian noise with clipped tails `[measured; via note 12]`.
- **Narrow filters.** Vd falls toward 1 to 2 dB in bandwidths of a few hertz
  `[measured; via note 12]`. That alone does not remove the clustering.

### 3.3 Close thunderstorms

- At Tromsø in June 1977, with a storm within about 100 km, clipping lowered
  the effective 3 kHz noise by 26 dB. A second storm gave 19 dB, from −165 to
  −184 dB re 1 A/m in 1 Hz `[measured; one site, two storms; opened]`.
- The noise fell by about 16 dB when the first storm ended abruptly
  `[measured; opened]`.
- No calibrated HF or VHF level for a nearby storm was found, here or by
  note 50.

## 4. Lightning: structure in time

### 4.1 One flash

- At 3, 30 and 300 MHz in a 300 kHz bandwidth, a flash is a sequence of many
  discrete pulses. They do not merge into a continuum at the higher
  frequencies, and a given pulse tends to appear at all three
  ([Le Vine 1986][lev86]) `[measured; Florida; opened]`.
- Most of these pulses do not match the leader or the return strokes. Le Vine
  attributes them to activity inside the cloud `[measured; author's reading]`.
- The strongest HF and VHF pulses come from compact intracloud discharges.
  Above about 30 MHz they are noise bursts of several microseconds, typically
  4 to 5 µs ([Jacobson et al. 2011][jac11]) `[measured; satellite, 118 to
  141 MHz; opened]`.

At 145 and 435 MHz, lightning is therefore a class A pulse, far shorter than
one 8 kHz sample. What the modem sees is the impulse response of the receiver
`[review inference]`.

### 4.2 After a narrow filter

An isolated pulse in bandwidth B has a peak power proportional to B² and rings
for about 1/B, while the floor grows only as B. Going from 2.8 kHz to a
31.25 Hz bin lowers a pulse by 19.5 dB relative to the floor and stretches it
from about 0.4 ms to 32 ms `[derived]`, script part 5.

The two halves of that statement matter together. Before the transform a pulse
is tall and brief. After it, the same pulse is lower but fills a whole look and
all bins `[review inference]`.

### 4.3 Clusters

The [Clustering Poisson model of Chrissan and Fraser-Smith (2003)][chr03] rests
on hundreds of hours of interval measurements between 10 Hz and 60 kHz
`[abstract only]`. The fitted table is in the [dissertation][chr98], for
Arrival Heights, 25.5 to 27.5 kHz, December 1995, 08 to 16 UT
`[measured fit; opened]`:

| Threshold, × mean envelope | Impulses per cluster | Clusters per second | Mean cluster length | All impulses per second | 32 ms looks hit | 64 ms tones hit |
|---:|---:|---:|---:|---:|---:|---:|
| 5 | 10.9 | 4.71 | 0.78 s | 51 | 75% | 90% |
| 10 | 9.7 | 2.84 | 0.94 s | 27 | 54% | 75% |
| 15 | 8.8 | 2.09 | 1.05 s | 18 | 42% | 62% |
| 20 | 7.8 | 1.71 | 1.12 s | 13 | 33% | 52% |

The third column is the source's. The rest is `[derived]`, and the last two
columns are `[simulated]` from the source's model, script part 4.

- Interval histograms are exponential beyond about 1 s and steeper below it,
  at every threshold and site examined `[measured; opened]`.
- Adjacent amplitudes are uncorrelated. Adjacent intervals correlate at 0.15
  to 0.20 `[measured; opened]`.
- The variance of the count in 5 s is 11 to 18 times the mean `[simulated]`.
  A Poisson process would give 1. Word-to-word damage therefore varies much
  more than the average rate suggests `[review inference]`.
- **Limit.** This is one polar winter case at 26 kHz. No equivalent fit at 1 to
  9 kHz or at HF was found.

### 4.4 HF timing in a voice bandwidth

The best-matched data are [Espeland and Spaulding (1970)][esp70]. They report
amplitude, crossing-rate, pulse-interval and pulse-duration distributions for
atmospheric noise at 0.25, 0.5, 2.5 and 5 MHz in a **4 kHz** bandwidth, by
season and time of day `[abstract only]`. The page offers no file. This is the
most useful single document to obtain.

One HF result shows how independent arrivals fail. A 1993 NTIA analysis of
wideband HF records could reproduce the higher-order statistics only with
bursts about 450 to 550 µs apart. Its authors judged those impulses man-made,
so the figure must not be used for lightning `[measured, five cases; via
note 50]`.

## 5. Natural narrowband signals below 9 kHz

### 5.1 Magnetospheric line radiation: the closest natural match to a birdie

| Property | Value | Source |
|---|---|---|
| Frequency | 1 to 4 kHz | [Matthews and Yearby 1981][mat81] `[measured; abstract only]` |
| Line width | 5 to 10 Hz, often as groups of up to 3 | [Rodger et al. 2000][rod00] `[measured; abstract only]` |
| Line width, earlier work | 20 to 30 Hz | Matthews and Yearby 1981 `[measured; abstract only]` |
| Spacing | under 10 to about 100 Hz, roughly exponential, not tied to 50 or 60 Hz | [Rodger et al. 1999][rod99], 2000 `[measured; abstract only]` |
| Drift | up to 40 Hz/min; rises and falls equally common at Halley; often oscillating | [Nunn et al. 1999][nun99] citing earlier work `[second-hand]`; Rodger et al. 1999 |
| Growth from the noise | 0.1 to 0.2 dB/s | Rodger et al. 2000 `[measured; abstract only]` |
| Event length | about 30 min on average | Rodger et al. 2000 |
| Occurrence | 7.0% of one-minute recordings, June 1995, Halley | Rodger et al. 1999 |

All of these come from L of about 4 (Halley, Siple and their conjugate points).
Whether power systems seed the lines is disputed between these papers.

Consequences, all `[review inference]`:

- Over one word such a line moves far less than one 15.6 or 31.25 Hz bin. It
  is then indistinguishable from a steady carrier, and the same treatment
  applies.
- It grows by 10 dB in 50 to 100 s. An estimator with a 60 s memory would lag
  by 6 to 12 dB, script part 7.
- For the long-hold profiles, line width is a usable discriminator. A wanted
  tone held for minutes is far narrower than 5 Hz.

Lines at exact multiples of 50 or 60 Hz are a separate, man-made class with no
drift `[measured; opened, Nunn et al. 1999]`. They belong to another review.

### 5.2 Tweeks

At night, energy just above each waveguide cutoff arrives late. The tail
settles toward a constant frequency near 1.7 to 1.8 kHz times the mode number.
It lasts 15 to 60 ms, and up to about 100 ms in earlier work. Up to six modes
were seen ([Kumar et al. 2008][kum08]) `[measured; Fiji; via note 12]`.

A tweek tail therefore occupies one bin for one to three 32 ms looks, always at
nearly the same frequency. In a single look it can resemble a wanted tone. Its
partner, the broadband sferic at its start, gives it away
`[review inference]`. Tweeks were seen only at night.

### 5.3 Whistlers

A whistler is a lightning pulse dispersed along the geomagnetic field, falling
in pitch over up to a few seconds `[documentation]`. Under the usual
low-frequency law, delay = D/√f `[from memory, unverified]`, an assumed D of
50 s^½ sweeps from 5 to 1 kHz in 0.9 s. It moves at 14 kHz/s near 5 kHz and
2.3 kHz/s near 1.5 kHz `[derived from an assumed D]`, script part 2. It crosses
a 31.25 Hz bin in 2 to 13 ms.

### 5.4 Chorus, triggered emissions and hiss

- **Chorus at low latitude.** Jammu, 24 February 1999: elements from 1.2 to
  1.96 kHz, 1.14 kHz/s, repeating every 2.5 s ([Singh et al. 2013][sin13])
  `[measured; abstract only; one day]`. Gulmarg: 0.155 kHz/s, about 0.2 s per
  element `[measured; search summary only]`.
- **Triggered emissions.** Usually narrower than 100 Hz, sweeping at 1 to
  4 kHz/s `[search summary only]`. Fallers of about 1 kHz/s triggered by power
  harmonics are shown from northern Finland `[measured; opened, Nunn et al.]`.
- **Polar chorus** near Tromsø appeared at 1 to 4 kHz on about 20% of
  measurement days. One event ran from about 07 to 13 UT. Its amplitude
  distribution was Rayleigh at a much higher level, and clipping gained at most
  3 dB `[measured; opened]`. In 150 Hz, chorus therefore acts as class B.
- **High-latitude emissions above 4 to 6 kHz** came as bursts of 1 to 3
  minutes with structure of about 1 s, on 165 of 210 winter days at one Finnish
  site. They became visible only after the sferics were removed
  `[measured; via note 12]`. Impulse removal can expose a second, different
  natural residual `[review inference]`.
- **Schumann resonances** start near 7.5 to 8 Hz and lie below 50 Hz
  `[documentation; via note 12]`. They are outside this passband.

## 6. MF, HF and above

### 6.1 Auroral emissions, 1.3 to 4.5 MHz

**Auroral roar** is the clearest natural line-like signal at HF.

| Property | Value | Label |
|---|---|---|
| Bands | 2.6 to 3.0 MHz and 4.0 to 4.5 MHz | `[documentation; Shepherd et al. 1999, opened]` |
| Narrowest feature | at most 6 Hz at −3 dB | `[measured, upper bound; opened]` |
| Duration | tens of ms to tens of s; mostly under 1 s | `[measured; opened]` |
| Slope | about −800 to +100 kHz/s; some stationary, some wavy | `[measured; opened]` |
| Spacing of multiple features | about 200 Hz to a few hundred Hz | `[measured; opened]` |

Source: [Shepherd et al., "Further investigation"][she97], from three weeks at
Churchill, Manitoba, in April 1996; bands from [Shepherd et al. 1999][she99].
A related 1995 record at 2.853 MHz showed rising and falling features in a
10 kHz band `[search summary only]`.

Several lines 200 Hz apart, each under 1 s, inside one voice channel is a
serious mimic of an M-ary FSK signal. The published bands miss most of the
amateur 160 and 80 m allocations, so this matters mainly to other frequencies
and to polar sites `[review inference]`.

**MF bursts** are class A. They cover roughly 1.3 to 4.5 MHz, during the
breakup phase of substorms ([LaBelle et al. 1997][lab97])
`[measured; opened]`:

- Groups last 10 to 60 s. Each is made of hundreds of wave packets of 100 to
  300 µs, sometimes spaced quasi-periodically at 1 to 1.5 ms.
- There was no frequency structure inside a 10 kHz band.
- They exceeded the noise level by up to 35 dB at one station while absent at
  another 200 km away.

A spacing of 1 to 1.5 ms corresponds to 670 to 1,000 Hz. If it stayed regular
it would put weak, broad lines in the passband `[review inference]`.

### 6.2 The Sun

| Emission | Bandwidth | Duration | Level | Label |
|---|---|---|---|---|
| Noise-storm continuum | about the observing frequency itself | hours to days | not extracted | `[documentation; Mercier et al., opened]` |
| Type I bursts | about 3% of frequency; 54% under 3 MHz | up to about 0.5 s; in chains of tens of seconds, 1 to 2 s apart | distribution peaks near 25 sfu | `[measured; 39 bursts, 30 to 130 MHz, opened]` |
| Type III | tens of MHz, sweeping | seconds; groups of minutes to over a day | not extracted | `[documentation; opened]` |
| Type IIIb striae, 20 to 80 MHz | 20 to 100 kHz | about 1 s | not extracted | `[measured; opened]` |
| Decimetric spikes, 1 to 1.5 GHz | 3 to 5 MHz | under 20 ms, more than 40 min in total | over 10⁶ sfu | `[measured; 6 December 2006, opened]` |

One solar flux unit (sfu) is 10⁻²² W m⁻² Hz⁻¹. Sources: [Mercier et al.][mer15],
[Sundaram and Subramanian][sun04], [Dąbrowski et al.][dab22],
[Sharykin et al.][sha18], [Gary][gar06].

- **Nothing here is narrower than about 20 kHz.** In a voice channel every
  solar emission is a flat floor change, class B `[review inference]`.
- **Speed.** Curves fitted to published type I bursts at 100 to 500 MHz bound
  the duration at 0.13 to 1.2 s near 145 MHz and 0.05 to 0.5 s near 435 MHz
  `[derived from the fitted curves in Sundaram and Subramanian]`. So a storm
  can modulate the floor on the time scale of a few tones.
- **Rate of large bursts.** Bursts above 1,000 sfu were reported about every
  6 days at solar maximum and 33 days at minimum. After correction for missed
  events the figures are 3.5 and 18.5 days ([Nita et al. 2002][nit02])
  `[measured; abstract only; all frequencies]`. About two per decade might
  exceed 10⁵ sfu ([Giersch et al. 2017][gie17]) `[second-hand, Eos]`.
- **Effect.** With assumed system temperatures of 21,000 K at 30 MHz, 1,000 K
  at 145 MHz and 400 K at 435 MHz, and the Sun in the main beam:

| Flux | 145 MHz, 2.15 dBi | 145 MHz, 12 dBi | 435 MHz, 2.15 dBi | 435 MHz, 12 dBi |
|---|---:|---:|---:|---:|
| 25 sfu | 0.2 dB | 1.7 dB | 0.1 dB | 0.6 dB |
| 1,000 sfu | 4.8 dB | 13 dB | 1.9 dB | 8 dB |
| 10,000 sfu | 13 dB | 23 dB | 8 dB | 17 dB |

  `[derived; the temperatures are assumptions]`, script part 6. A filter cannot
  recover this loss, because the noise is white in the channel
  `[review inference]`.

### 6.3 Jupiter

Decametric emission exists only below about 40 MHz `[documentation; via
note 50]`. S bursts drift at a mean of −20.0 ± 0.4 MHz/s over 32 spectra from
eight storms at 16 to 30 MHz ([Arkhypov and Rucker 2014][ark14])
`[measured; opened]`. Published instantaneous bandwidths range from a few kHz
to about 200 kHz, with 5 to 50 kHz in a 2014 study `[search summary only]`.

In 2.8 kHz an S burst lasts about 0.14 ms by drift alone `[derived]`, so it is
class A or B. L bursts and narrowband N events last longer. No figure for them
was read. No sourced flux at Earth was obtained, so no level is given.

### 6.4 Galactic noise

The whole-sky average varies by about ±2 dB with a small antenna, on the
sidereal day `[standard; via note 50]`. The standard's fit is
52 − 23 log f(MHz) above thermal noise. An earlier satellite review puts it at
about 480 K at 146 MHz and 39 K at 436 MHz `[modelled]`. It is smooth, Gaussian
and slow, and needs no filter `[review inference]`.

### 6.5 The ionosphere acting on an interferer

- An HF interferer that arrives by the ionosphere is spread and faded like a
  wanted signal. Doppler spread exceeded 6 Hz at −10 dB on half of the evenings
  at Kwajalein at solar maximum `[measured; via the
  [HF channel review](../../../algorithms-matrixModem/Opus-5.5/reviews/review-hf-channel.md)]`.
- On selected equatorial satellite passes, one-sigma spreads reached 4.9 Hz
  (95th percentile) at 137.7 MHz `[measured; 11 passes; via the
  [satellite propagation review](../../../satellite/Fable-5.2/reviews/review-propagation-fading-scintillation.md)]`.
- **Use.** A line generated in or beside the receiver does not fade with the
  path and has no path spread. A distant carrier usually has both. Width and
  fading could help separate the two `[review inference, untested]`.

## 7. Precipitation static, corona and storm proximity

The evidence is old, mostly from aircraft, and thin.

- **Mechanisms.** Charge arrives by friction with dry snow, ice or dust, or by
  induction near a charged cloud. Corona from points then radiates close by and
  is not detectable far away ([Jensen 1948][jen48]) `[documentation; opened]`.
- **On the ground.** Jensen reports sparks of at least half an inch from an
  insulated antenna in dry, wind-driven snow `[operator report; opened]`.
- **Two characters.** Spark discharges give separate crashes. Corona gives a
  steadier crying or squealing sound that can drown a range signal
  `[documentation; opened]`.
- **Frequency.** The disturbance was much less troublesome at 100 MHz and
  above than at 200 to 500 kHz `[documentation; opened]`. A newer aviation
  source says sustained VHF and UHF static does occur `[search summary only]`.
- **VHF example.** A repeater owner on 145.27 MHz describes the receiver's
  limiter current rising from about 9 µA to over 40 µA as a storm approached.
  He also describes a tone that rises in pitch between lightning strikes
  ([vendor page][mas]) `[operator report; seller of a remedy; uncalibrated]`.
- **Remedies tried.** Limiters and narrow tuners each gave only partial relief
  on aircraft. Shielded loops and resistive dischargers did better
  `[documentation; opened]`.

**Why it matters to a filter** `[review inference]`: a squeal or a rising tone
means nearly periodic pulses. In a voice channel these make a harmonic comb
whose spacing equals the pulse rate and drifts with the electric field. That is
broadband in origin and line-like in appearance. It would defeat a rule that
assumes every line is a steady carrier. No measured pulse rate was found.

## 8. How fast things change, and what averaging does

| Time scale | Change | Size | Label |
|---|---|---|---|
| under 1 ms | One lightning pulse | 20 to 50 dB above the median | section 3 |
| 0.05 to 1.2 s | Type I solar burst | see section 6.2 | `[derived]` |
| about 1 s | Impulse cluster | 8 to 11 impulses | `[measured fit]` |
| under 2 s | Lightning burst, 10 to 350 Hz | lifts a 2 min average 5 to 30 dB | `[measured; via note 12]` |
| 10 to 60 s | MF burst group | up to 35 dB over the noise | `[measured]` |
| 50 to 100 s | Magnetospheric line grows | 10 dB | `[derived]` |
| 1 to 3 min | High-latitude emission burst | not extracted | `[measured; via note 12]` |
| minutes | Local storm ends | −16 dB | `[measured; one case]` |
| 7 h | Italian summer afternoon, 3 kHz | +5 dB | `[measured; one day]` |
| a day | 3 to 8 kHz, Greenland, January | amplitude ratio near 10, or 20 dB | `[measured; via note 12]` |
| hour to hour | 1 MHz, summer | deciles +16.5 and −11 dB | `[standard; via note 50]` |
| a sidereal day | Galactic noise | ±2 dB | `[standard]` |

What follows for an estimator that averages over time `[review inference]`:

1. **A mean-power floor is biased high by pulses.** At Vd of 6 to 10 dB the
   median envelope sits 11 to 18 dB below the rms `[derived; via note 50]`. A
   threshold set from mean power would sit that much too high for half the
   time.
2. **Averaging longer does not converge as usual.** With Hall m near 3, the sum
   is dominated by its few largest terms.
3. **Two time constants are needed at least.** Pulses need a sub-millisecond to
   millisecond decision. Lines can be learned over seconds to a minute.
4. **Threshold statistics should follow the clusters.** Chrissan's
   experimental receiver updated its noise parameters every 0.01 to 0.2 s
   `[documentation; opened]`. This agrees with clusters of about 1 s.
5. **The noise shape changes, not only the level.** As Vd rose from 1.5 to 9 dB
   in one polar data set, α fell from about 2.0 to 1.2 `[measured; via
   note 12]`. A fixed clipping or blanking level suits only one of these.

## 9. Which models fail

- **Gaussian**, for lightning in a voice bandwidth. It understates the 0.01%
  level by 25 to 36 dB in the 5.7 to 10 dB rows of section 3.1.
- **Field-Lewinstein**, for tails at 15 to 43 kHz: 29 to 60% average error.
  Yet it was generally satisfactory at 3 kHz in 150 Hz. The difference may lie
  in bandwidth or in the fitting method.
- **Any single model everywhere.** The best choice depends on site, season,
  hour, bandwidth and frequency ([Chrissan and Fraser-Smith 2000][chr00])
  `[measured; abstract only]`.
- **Independent (Poisson) arrivals.** They fail below about 1 s at VLF.
- **Amplitude-only models in general.** An amplitude distribution carries no
  time order, so two noises with the same Vd can damage a word very
  differently. Clustering also leaves the power spectrum unchanged
  `[derived; via note 12]`, so a spectrum cannot reveal it.
- **Class A for lightning.** It is the wrong class. In 100 hours at 137 MHz,
  one NTIA case was fitted as Class A and the rest as Class B
  ([Achatz et al. 1998][ach98]) `[measured; man-made noise; opened]`.

## 10. What the evidence favours or rules out

All `[review inference]`, with conditions. This is not a filter design.

1. **Treat pulses before the transform, in the widest bandwidth available.**
   In the tone bins a pulse is 19.5 dB lower relative to the floor and up to
   80 times longer. At 3 kHz, widening the band ahead of the clipper helped up
   to about 140 Hz `[measured; via note 12]`.
2. **Remove strong lines before the nonlinear step, or protect it from them.**
   Chrissan warns that a clipper acting on a band with strong narrowband
   signals harms detection `[via note 12]`. The Lincoln work found the opposite
   hazard: a notch ahead of the clipper rings on large pulses and cost 1 to
   2 dB `[measured; via note 12]`. The order is an open question for bands with
   both.
3. **Do not flag a line from one look.** Tweek tails, chorus elements and
   auroral roar features can fill one bin for one look, as a wanted tone does.
   Persistence over many tones separates steady lines from all of them.
4. **Persistence is unsafe for long-hold profiles.** There, width and drift are
   the available evidence.
5. **A line rule must allow slow drift and growth**, up to about 0.7 Hz/s and
   0.2 dB/s for the natural case.
6. **Do not try to filter class B.** A flat rise in all bins calls for correct
   scaling, not excision.
7. **Scaling each look to unit power has two faces.** It weakens a wanted tone
   beside a strong line, as the brief says. It also limits the weight of a look
   filled by a pulse, which is protective.
8. **On clean input, losses should be near zero** where the noise is already
   Rayleigh. Clipping gained nothing there, so any loss is pure cost.

## 11. Moderate to worst case

| Phenomenon | Moderate | Severe | Worst found |
|---|---|---|---|
| Lightning, HF, 3 kHz | Vd 5.8 dB at 10 MHz | Vd 7 to 11 dB at 1 MHz in summer | Local storm: not quantified |
| Lightning, 3 kHz band | clipping gain 3 to 7 dB, Italy | 10 dB, one March evening | 19 to 26 dB, storm within about 100 km |
| Magnetospheric lines | absent below high latitudes `[review inference]` | 7% of minutes, Halley | several lines under 100 Hz apart for 30 min |
| Auroral roar, MF burst | absent at mid-latitude `[review inference]` | intermittent for an hour in a substorm | bursts 35 dB above the noise |
| Sun, 145 MHz, 12 dBi | 25 sfu: 1.7 dB | 1,000 sfu: 13 dB | 10⁵ sfu: 33 dB, about two per decade at any frequency |
| Precipitation static | none | steady squeal | can drown the signal; no level found |

## 12. What this review does not establish

- Any calibrated level for a nearby thunderstorm at HF, VHF or UHF.
- Cluster statistics at 1 to 9 kHz or at HF, or pulse durations in 3 kHz.
- The spectrum, pulse rate or level of precipitation static on a ground
  antenna.
- Field strengths of magnetospheric lines, chorus or tweeks beside a wanted
  VLF signal.
- How often auroral roar would fall inside a given voice channel.
- Jovian flux at Earth, or the durations of L bursts and N events.
- That natural noise harmed any recording in this repository. No recording was
  analysed here.
- That any method in section 10 works in this modem.

## 13. Searches not run

Fourteen web searches were used of about fifteen. Not run: Halley chorus sweep
statistics; sourced whistler dispersion values; pulse counts per flash at 145
and 435 MHz; regular corona pulse rates; tropical HF pulse-duration data;
sporadic-E and meteor effects on interferers; wind-blown sand and dust charging
of ground antennas. One catalogue query, for archived reports on precipitation
static, returned an error and was not repeated.

## 14. Sources named but not opened

- Espeland and Spaulding 1970: abstract page only, no file offered.
- Middleton, OT Report 76-86: too large for the reader used.
- Recommendation P.372-16: too large; earlier notes read editions 13 to 18.
- Oregon State precipitation-static report (ADA801504): host refused access,
  and no mirror was found.
- Tanner and Nanevicz 1961 on corona interference: citation only.
- Manninen 2005 thesis, with 31 magnetospheric line events: file too large.
- Ryabov et al. 2014 (A&A) and other S-burst papers: hosts refused access.
- Trakhtengerts and others on triggered emissions: host refused access.
- Waiting-time study "Atmospheric Noise Measurements in the Garden": refused.

## 15. Contradictions and doubts

**Between sources**

1. **Line width.** Halley lines are 20 to 30 Hz wide in 1981 and 5 to 10 Hz in
   2000. The later work resolved groups of up to three lines, which may explain
   the difference.
2. **Origin of the lines.** Nunn et al. describe a consensus that power systems
   start them. Rodger et al. found no link with 50 or 60 Hz spacing.
3. **Cluster parameters.** The dissertation's text gives 5 to 10 impulses per
   cluster. Its own table gives 8 to 11.
4. **Blanking or clipping.** Chrissan and the naval work prefer clippers.
   Amateur 8 kHz practice blanks 25 to 35% of samples and reports about 20 dB
   (note 12). The two were not compared on the same data.
5. **Variation within the hour.** The older standard's data give deciles of
   +9.7 and −7 dB. Achatz et al. found almost none at 137 MHz. One set came
   from moving vehicles and the other from parked ones.
6. **Chorus rates.** The two ground figures, 0.155 and 1.14 kHz/s, differ
   sevenfold, and theory papers quote 1 to 10 kHz/s.

**With the brief**

7. The brief treats an interferer as easy to recognise because it is not at the
   FSK rate or spacing. That holds for a steady carrier. It does not hold for
   tweeks, chorus or auroral roar, whose lengths and widths overlap the wanted
   tones.
8. The brief groups natural background with birdies as targets for one filter.
   The evidence separates them. Most natural noise needs a time-domain rule and
   a stable floor estimate. Birdies need a frequency-domain rule.
9. The brief says a strong interferer lowers the gain on the wanted tone when
   looks are scaled to unit power. This is true for a line. For a pulse the
   same scaling helps (section 10, item 7).

**In this review**

10. Several figures are marked `search summary only`. They come from a search
    tool's digest, not from the page, and need checking before use.
11. Reports read through optical character recognition can carry digit errors.
    The Table 4.1 values agree with note 12's separate reading.

## 16. Sources

Access is as marked: *opened* (text read, in part unless stated), *abstract
only*, or *second-hand*.

- [Achatz, R. J., Lo, Y., Papazian, P. B., Dalke, R. A., Hufford, G. A. (1998)][ach98],
  "Man-Made Noise in the 136 to 138-MHz VHF Meteorological Satellite Band",
  NTIA Report 98-355. *Opened.*
- [Arkhypov, O. V., Rucker, H. O. (2014)][ark14], "Dispersion-like phenomena in
  Jovian decametric S-bursts: Tabooed Facts", arXiv:1402.1966. *Opened.*
- [Chrissan, D. A. (1998)][chr98], "Statistical analysis and modeling of
  low-frequency radio noise and improvement of low-frequency communications",
  Stanford dissertation, DTIC ADA360417. *Opened (chapters 2, 4 and 5 through
  text extraction).*
- [Chrissan, D. A., Fraser-Smith, A. C. (2000)][chr00], "A comparison of
  low-frequency radio noise amplitude probability distribution models", Radio
  Science 35(1), 195–208, doi:10.1029/1999RS900085 (as recorded in note 12).
  *Abstract only.*
- [Chrissan, D. A., Fraser-Smith, A. C. (2003)][chr03], "A Clustering Poisson
  model for characterizing the interarrival times of sferics", Radio Science
  38, doi:10.1029/2002RS002693. *Abstract only.*
- [Dąbrowski, B., et al. (2022)][dab22], "Interferometric imaging of the type
  IIIb and U radio bursts observed with LOFAR on 22 August 2017",
  arXiv:2211.12756. *Opened.*
- [Dinger, R. J., Meyers, W. D., Davis, J. R. (1980)][din80], "Experimental
  measurements of ambient electromagnetic noise from 1.0 to 4.0 kHz", NRL
  Report 8413, DTIC ADA088090. *Opened (text extraction).*
- [Espeland, L. R., Spaulding, A. D. (1970)][esp70], "Amplitude and Time
  Statistics for Atmospheric Radio Noise", ESSA ERLTM-ITS 253. *Abstract only.*
- [Gary, D. E.][gar06], "Cause and Extent of the Extreme Radio Flux Density
  Reached by the Solar Flare of 2006 December 06", arXiv:1901.09262. *Opened.*
- [Giersch, O. D., Kennewell, J., Lynch, M. (2017)][gie17], "Solar radio burst
  statistics and implications for space weather effects", Space Weather 15,
  doi:10.1002/2017SW001658. *Second-hand, through the Eos summary.*
- [Jacobson, A. R., Holzworth, R. H., Shao, X.-M. (2011)][jac11], "Observations
  of multi-microsecond VHF pulsetrains in energetic intracloud lightning
  discharges", Ann. Geophys. 29, 1587–1604, doi:10.5194/angeo-29-1587-2011.
  *Opened.*
- [Jensen, J. C. (1948)][jen48], article on precipitation static, Physics
  Today 1(7), from p. 10. *Opened.*
- [Kumar, S., Kishore, A., Ramachandran, V. (2008)][kum08], Ann. Geophys. 26,
  1451–1459, doi:10.5194/angeo-26-1451-2008. *Second-hand, through note 12.*
- [LaBelle, J., Shepherd, S. G., Trimpi, M. L. (1997)][lab97], "Observations of
  auroral medium frequency bursts", J. Geophys. Res. 102(A10), 22221–22231.
  *Opened.*
- [Le Vine, D. M. (1986)][lev86], "Review of measurements of the RF spectrum of
  radiation from lightning", NASA TM-87788. *Opened.*
- [Masters Communications][mas], "Precipitation Static and Corona", vendor web
  page. *Opened.*
- [Matthews, J. P., Yearby, K. (1981)][mat81], "Magnetospheric VLF line
  radiation observed at Halley, Antarctica", Planet. Space Sci. 29(1), 97–106,
  doi:10.1016/0032-0633(81)90142-2. *Abstract only.*
- [Mercier, C., Subramanian, P., Chambe, G., Janardhan, P.][mer15], "The
  structure of solar radio noise storms", arXiv:1412.8189. *Opened.*
- [Middleton, D., Spaulding, A. D. (1983)][mid83], "Optimum Reception in
  Non-Gaussian Electromagnetic Interference Environments: II", NTIA TR-83-120.
  *Abstract only.*
- [Nita, G. M., Gary, D. E., Lanzerotti, L. J., Thomson, D. J. (2002)][nit02],
  "The peak flux distribution of solar radio bursts", ApJ 570, 423–438,
  doi:10.1086/339577. *Abstract only.*
- [Nunn, D., Manninen, J., Turunen, T., Trakhtengerts, V., Erokhin, N. (1999)][nun99],
  "On the nonlinear triggering of VLF emissions by power line harmonic
  radiation", Ann. Geophys. 17, 79–94. *Opened.*
- [Rodger, C. J., Clilverd, M. A., Yearby, K. H., Smith, A. J. (1999)][rod99],
  "Magnetospheric line radiation observations at Halley, Antarctica",
  J. Geophys. Res. 104(A8), 17441–17447, doi:10.1029/1999JA900153.
  *Abstract only.*
- [Rodger, C. J., Clilverd, M. A., Yearby, K. H., Smith, A. J. (2000)][rod00],
  "Temporal properties of magnetospheric line radiation", J. Geophys. Res.
  105(A1), 329–336, doi:10.1029/1999JA900420. *Abstract only.*
- [Sharykin, I., et al. (2018)][sha18], "LOFAR observations of fine spectral
  structure dynamics in type IIIb radio bursts", arXiv:1806.01046. *Opened.*
- [Shepherd, S. G., LaBelle, J., Trimpi, M. L., Brittain, R.][she97], "Further
  investigation of auroral roar fine structure", proceedings paper, pp.
  291–292. *Opened in full.*
- [Shepherd, S. G., LaBelle, J., Carlson, C. W., Rostoker, G. (1999)][she99],
  "Latitudinal dynamics of auroral roar emissions", J. Geophys. Res. 104(A8),
  17217–17232. *Opened.*
- [Singh, S., Singh, K., Singh, A. (2013)][sin13], "Observations of Rising Tone
  Chorus Emissions at Indian Low Latitude Ground Station and Their Generation
  Mechanism", J. Atmos. Electr. 33(1), 9–20. *Abstract only.*
- [Sundaram, G. A. S., Subramanian, K. R. (2004)][sun04], "Frequency and time
  profiles of metric wave isolated type I solar noise storm bursts at high
  spectral and temporal resolution", arXiv:astro-ph/0502368. *Opened.*

[n12]: ../../../highFidelity-triple_Robust_Modem/Fable-5.2/12-sub9khz-noise.md
[n50]: ../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md
[ach98]: https://www.its.ntia.gov/publications/download/TR-98-355.pdf
[ark14]: https://arxiv.org/abs/1402.1966
[chr98]: https://archive.org/details/DTIC_ADA360417
[chr00]: https://doi.org/10.1029/1999RS900085
[chr03]: https://doi.org/10.1029/2002RS002693
[dab22]: https://arxiv.org/abs/2211.12756
[din80]: https://archive.org/details/DTIC_ADA088090
[esp70]: https://its.ntia.gov/publications/details?pub=3022
[gar06]: https://arxiv.org/abs/1901.09262
[gie17]: https://eos.org/editor-highlights/a-survey-of-solar-radio-burst-statistics
[jac11]: https://angeo.copernicus.org/articles/29/1587/2011/
[jen48]: https://aip.brightspotcdn.com/PTO.v1.i7.10_1.online.pdf
[kum08]: https://angeo.copernicus.org/articles/26/1451/2008/
[lab97]: https://superdarn.thayer.dartmouth.edu/downloads/97JA01905.pdf
[lev86]: https://ntrs.nasa.gov/api/citations/19870001225/downloads/19870001225.pdf
[mas]: https://www.masterscommunications.com/products/static-buster/static.html
[mat81]: https://nora.nerc.ac.uk/id/eprint/524729/
[mer15]: https://arxiv.org/abs/1412.8189
[mid83]: https://its.ntia.gov/publications/details?pub=2115
[nit02]: https://digitalcommons.njit.edu/fac_pubs/14692
[nun99]: https://angeo.copernicus.org/articles/17/79/1999/
[rod99]: https://nora.nerc.ac.uk/id/eprint/503781/
[rod00]: https://nora.nerc.ac.uk/id/eprint/502371/
[sha18]: https://arxiv.org/abs/1806.01046
[she97]: https://austriaca.at/0xc1aa5576_0x0015cd58.pdf
[she99]: https://superdarn.thayer.dartmouth.edu/downloads/1999JA900203.pdf
[sin13]: https://www.jstage.jst.go.jp/article/jae/33/1/33_9/_article/-char/en
[sun04]: https://arxiv.org/abs/astro-ph/0502368

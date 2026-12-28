# Removing or de-weighting narrowband interference ahead of a weak-signal detector

27 December 2026 · evidence review · scope: signal processing against steady
lines, drifting lines, many lines and combs · research only

Companions: [robust detection](review-robust-detection.md) (scores, erasures,
impulses), [automatic mitigation in other fields](review-fielded-automatic-mitigation.md)
(radio astronomy, gravitational waves, Linrad),
[low precision](review-low-precision-and-interference.md).
Calculations: [script](scripts/review-narrowband-suppression.py) and
[output](scripts/review-narrowband-suppression.out.txt), cited below as
"calc A" to "calc N".

## 1. Findings

1. **A strong line does most of its damage through the transform, not in its
   own bin.** With no taper, a line midway between bins raises 12 of 256 bins
   above the noise when it is 25 dB above the noise of one bin, 36 bins at
   35 dB and 126 bins at 45 dB. A Hann taper holds this to 4, 6 and 8 bins
   `[derived, calc B]`. The detector described in the brief uses no taper.
2. **A block filter can use a taper without passing its loss to the detector.**
   Overlapped blocks that add back to unity leave a clean input unchanged.
   Tapering inside the detector itself costs 1.76 dB for Hann on one look, or
   about 0.4 dB net if half-overlapped looks are added `[derived, calc A]`.
3. **Removing one or a few of 32 positions is cheap.** Losing 1, 2 or 3 of
   them costs about 0.07, 0.14 or 0.21 dB of tone level in a long energy sum,
   *if* removed cells score as average noise. Scored as zero they cost about
   0.6 dB in the same simulation, because words then differ by how often they
   hit the hole `[derived and simulated, calc D and N]`.
4. **The expensive error is removing clean spectrum or the wanted tone.**
   The most detailed study found of frequency excision names over-excision as
   what limits sensitivity [S5]. A mean-plus-3-sigma rule removes 0.6 % of
   clean bins, but also 41 % of wanted tones that are 6 dB above the noise in
   that bin and 92 % of those at 10 dB `[derived, calc E]`.
5. **Persistence is what separates the two signals, and only for hopping
   tones.** A steady line fills its frequency at all times. A hopped tone
   fills any one position about 1/32 of the time. For a tone held longer than
   the reference window the distinction vanishes, and every method in this
   review can delete it.
6. **Weighting by the inverse noise spectrum is the best supported principle.**
   It is the optimum linear filter for a known signal in Gaussian noise of
   known spectrum. Estimating the spectrum costs little when each estimate
   rests on many more looks than the number scored against it: about 1.5 dB
   when they are equal and 0.2 dB at ten to one `[derived, simulated, calc F2
   and N]`.
7. **Subtraction can go deeper than weighting, but its depth is set by the
   line's stability.** White noise alone allows a depth of about the line's
   energy-to-noise ratio in the fitted interval, less 1.8 dB. An unmodelled
   drift of 17 Hz/s limits a constant-frequency fit to 0.09 s if the residue
   is to stay 30 dB down `[derived, calc I]`. The oscillator stability of the
   observed field lines is not known.
8. **Subtraction is worth its complexity mainly when few positions exist or
   many lines do.** Erasing one of 32 positions costs so little that a perfect
   subtraction could recover at most about 0.07 dB. With 4 positions the
   figure is 0.6 dB and with 2 it is 1.5 dB `[review inference from calc D]`.
9. **Remove a fixed interferer in the frame where it is fixed.** After Doppler
   correction the JO-97 line crossed the band at about 17 Hz/s. Before
   correction it holds still. In the corrected frame it is a chirp. The search
   found published chirp methods (dechirp, then notch) but no source that
   compares the two orders for a satellite downlink.
10. **Classic adaptive notches and line enhancers are serial and have
    transients.** They suit one to a few strong, slowly moving lines. Block
    transform methods fit parallel hardware better. None of this shows that
    one method is best for all cases, and better ones may exist.

## 2. How to read this review

Labels are those of the [brief](research-brief.md): `[measured]`,
`[derived]`, `[simulated]`, `[proven]`, `[documentation]`,
`[review inference]` and so on. "Derived" values come from idealised models:
complex white Gaussian noise and constant-amplitude lines. They are not
measurements of the modem.

**INR** means line power times look length divided by noise density, that is,
the line's height above the noise in the matched untapered bin. It grows with
the transform length `T`. A steady line 25 dB up in a 64 ms transform is 19 dB
up at 16 ms, 22 dB at 32 ms and 32 dB at 320 ms `[derived, calc C]`. An INR
quoted without its transform length means nothing.

**Loss** is quoted two ways. For a direct-sequence signal, whose energy lies
across the whole band, removing a fraction `f` costs `10 log10(1-f)`. For a
long noncoherent sum of weak hopped tones it costs `5 log10(1-f)` in tone
level, when removed cells are neutral. The published literature is nearly all
about the first kind. **Its decibel figures do not carry over directly.**

## 3. Transform-domain excision

### 3.1 The problem: leakage

A finite block of a sinusoid has a sinc-shaped spectrum. Its sidelobes fall
only as one over the distance in bins, so an untapered line stays above the
noise out to about `10^(INR/20)/pi` bins on each side `[derived]`:

| INR in the matched bin | 15 dB | 25 dB | 35 dB | 45 dB | 60 dB |
|---|---:|---:|---:|---:|---:|
| Radius by that formula, bins | 1.8 | 5.7 | 17.9 | 56.6 | 318 |
| Bins above noise, of 256: rectangular | 4 | 12 | 36 | 126 | 256 |
| sine | 2 | 2 | 2 | 2 | 2 |
| Hann | 2 | 4 | 6 | 8 | 12 |
| Hamming | 2 | 4 | 4 | 10 | 84 |
| 4-term Blackman-Harris | 4 | 4 | 6 | 6 | 8 |

*Calc B, line exactly midway between bins.* The midway case flatters the sine
window: its sidelobes have nulls there. At other offsets it leaks more, and
its first sidelobe is only 23 dB down (section 3.2). Use the Hann row as the
general guide.

Jiang's thesis on GPS shows the same thing in practice: with a high-level
line, no threshold separates the leaked energy from the signal without taking
excessive signal too [S3]. This also explains why zeroing the brightest bin
is not enough. A line at 45 dB INR leaves many untouched bins above the noise.

### 3.2 Windows

Figures of merit from Harris's Table I [S1], read from the page image, with
this review's recomputation in brackets:

| Window | Highest sidelobe, dB | Noise bandwidth, bins | Loss at bin centre, dB | Scalloping, dB | Looks at 50 % overlap: correlation |
|---|---:|---:|---:|---:|---:|
| Rectangular | −13 | 1.00 (1.00) | 0 | 3.92 (3.92) | 50 % (0.500) |
| Sine (cosine, α = 1) | −23 | 1.23 (1.23) | 0.91 | 2.10 (2.10) | 31.8 % (0.318) |
| Hann | −32 | 1.50 (1.50) | 1.76 | 1.42 (1.42) | about 16.7 % (0.167) |
| Hamming | −43 | 1.36 (1.36) | 1.34 | 1.78 (1.75) | 23.5 % (0.234) |
| 4-term Blackman-Harris | −92 | 2.00 (2.00) | 3.02 | 0.83 (0.83) | 3.8 % (0.038) |

`[derived, in the source and here]`. Two overlap entries are faint in the
scan and were confirmed by the recomputation.

What this implies `[review inference]`:

- **Dynamic range.** Leakage far from the line is below the noise when the
  sidelobes lie further down than the INR. The rectangular window supports
  very little. Hann falls 18 dB per octave and serves lines of 40 to 60 dB
  INR within a few bins. Hamming falls only 6 dB per octave and gives out
  near 45 dB. Blackman-Harris covers the rest at the price of a main lobe
  twice as wide.
- **Loss in the detector.** Adding half-overlapped tapered looks recovers most
  of the taper's loss: the net is about 0.4 dB for Hann, 0.1 dB for Hamming
  and 1.5 dB for Blackman-Harris `[derived, calc A]`. Those figures ignore
  tone edges. A taper also breaks the orthogonality of tones spaced one bin
  apart, because its main lobe covers the neighbours.
- **Loss in a separate filter.** With Hann or sine windows whose overlapped
  products sum to a constant, an unmodified spectrum returns the input
  exactly. The clean-input loss is then only what the weights remove.

### 3.3 Choosing the bins

Published rules:

- **Fixed share, or fixed threshold.** DiPietro, as reported by Jiang, noted
  that a few cells usually hold nearly all the interference power. One may
  zero those above a threshold or clip them to the background level [S3].
  Jiang says clipping to the background keeps more signal, but needs an
  estimate of the background `[documentation]`.
- **N-sigma above the mean.** A GPS receiver patent describes a 256-point
  transform, a programmable Blackman-Harris window and a threshold at, for
  example, 3 sigma above a rolling average [S6] `[documentation]`. Capozza and
  others built such an excisor on one chip: a 256-point transform at 40
  million complex samples per second, with thresholds from signal statistics
  [S4] (abstract, through a search summary).
- **Adaptive threshold.** Jiang found a fixed multiple inadequate for strong
  interference, and tied it to the despread signal quality [S3].
- **Consecutive mean excision.** Start from the smallest bins, set the
  threshold to a multiple of their mean, add the bins below it and repeat.
  The authors give a detectability test based on the *shape* of the
  interference in the spectrum [S7] (abstract only). The equations could not
  be read. Concentrated interference is what such rules need.
  `[review inference]`

Two failures of mean-based rules `[review inference]`:

1. **Masking.** The strong line itself raises the mean and the sigma. Many
   lines, or one strong untapered line, lift the threshold above the weaker
   ones. Rules built on the median or the smallest bins resist this until
   about half the bins are occupied.
2. **Short observation.** A threshold applied to one block judges a single
   random draw. Calc E gives the consequences for noise-only bins and for a
   wanted tone in its bin:

| Threshold | Above mean noise power | Clean bins removed | Tone at 3 dB removed | 6 dB | 10 dB | 13 dB |
|---|---:|---:|---:|---:|---:|---:|
| mean + 2 sigma | 5.2 dB | 3.7 % | 37 % | 67 % | 98 % | 100 % |
| mean + 3 sigma | 7.1 dB | 0.56 % | 15 % | 41 % | 92 % | 99.9 % |
| mean + 4 sigma | 8.8 dB | 0.055 % | 4.5 % | 18 % | 76 % | 99.5 % |
| mean + 6 sigma | 11.3 dB | 0.00015 % | 0.1 % | 1.3 % | 27 % | 89 % |

`[derived]`. The tone's level in its bin depends on the filter's transform
length, not on the detector's. A tone at 0 dB in a 32 ms bin reaches 10 dB
at 320 ms and 16 dB at 1.28 s, if it lasts that long. **So an instantaneous
threshold in a long transform deletes slow wanted tones, and strong stations
lose more than weak ones.** The fix the literature supports is to judge a bin
over a time much longer than one tone (section 7), not to raise the
threshold.

### 3.4 Losses reported

| Source | Condition | Result |
|---|---|---|
| Jiang 2004 [S3] | GPS L1 software receiver, simulated satellite signal, 1-bit samples, steady line, Blackman-Harris with 50 % overlap, cold start | tolerated line-to-signal ratio 23 dB with taper and overlap against 21 dB without `[measured]` |
| same | AM and FM interferers, cold start | 21 dB (6 dB better than no filter) and 20 dB (5 dB better) `[measured]` |
| same | Blackman-Harris without overlap | 3 dB signal-to-noise loss, matching the 3.02 dB above `[documentation]` |
| MITRE report on the GPS excisor chip, ADA458023 [N1] | 50 % overlap | residual loss about 0.1 dB Hamming, 0.2 dB Kaiser (β = 7), 0.6 dB Blackman-Harris. **Second-hand from a search summary** |
| Korean GPS papers [N2] | with and without overlap | 0.1 against 2.4 dB in one; an unclear "0.6 dB to 3 dB" in another. **Second-hand from a search summary** |

A check on the third-party figures: Jiang describes keeping only the middle
half of each half-overlapped block. That scheme has a derived loss of 0.59 dB
for Blackman-Harris and 0.12 dB for Hamming `[derived, calc A2]`. Both agree
with the chip report. Adding the shifted copies instead gives 0.32 and 0 dB.

Jiang's 1-bit converter also matters: the thesis says such a receiver is
easily captured by a steady line, and that suppression depends on the
converter's effective bits [S3]. That is a limit no later filter can repair.

Young and Lehnert treat this subject most completely: over-excision loss, ten
or more windows, variable overlap, several tones [S5]. Only abstracts were
readable. Their papers would be the first to obtain.

### 3.5 Flattening instead of cutting

- A patented variant discards every bin's magnitude and keeps its phase, with
  a Hamming window and 50 % overlap [S8] `[documentation]`. It gives no loss
  figure. It needs no threshold, but it is a hard limiter in frequency: every
  bin gets equal power, so a wanted tone standing above the noise loses its
  advantage.
- Gevargiz, Das and Milstein compared a transform-domain notch with
  soft-limiting for detecting an unknown spread signal. Both beat a
  conventional detector in measured detection curves [S9] (abstract only).
- Vijayan and Poor, and later work by Poor, use nonlinear prediction, which
  exploits the non-Gaussian form of the spread signal [S10] (record only).

### 3.6 What fails

- Pulses. A click fills all bins of a block, so line-oriented rules either
  miss it or remove the block. See the robust-detection review.
- A line switched on within a block spreads like a short pulse.
- Long transforms resolve a line better but pass more of a wanted tone's
  energy into one bin and smear a drifting line (section 8).
- Notching a block transform with rectangular blocks and no overlap creates
  edge discontinuities.

## 4. Adaptive line enhancers and notch filters

### 4.1 The line enhancer

A linear predictor with a delayed input learns whatever stays correlated over
the delay: lines, not noise. Subtracting the prediction removes the lines.
Widrow and others introduced the approach in 1975 [S11], and Zeidler's review
covers its steady state in terms of bandwidth, input signal-to-noise ratio and
the correlation of the noise [S12] (record and search summary only).

For one line of per-sample power ratio `s` and `L` taps, the ideal static
predictor has gain `Ls/(1+Ls)`. The canceller therefore leaves
`1/(1+Ls)^2` of the line `[derived, calc K]`:

| Line power over total noise power | L = 16 | L = 64 | L = 256 |
|---|---:|---:|---:|
| −20 dB | 1.3 dB | 4.3 dB | 11.0 dB |
| −10 dB | 8.3 dB | 17.4 dB | 28.5 dB |
| −2 dB | 20.9 dB | 32.3 dB | 44.2 dB |
| +10 dB | 44.1 dB | 56.1 dB | 68.2 dB |

The −2 dB row is a line 25 dB above a 64 ms bin in 8 kHz of white noise.
**The depth falls with the line's level, so weak lines are left alone.** That
is what a minimum-error filter should do, and it means an enhancer does not
flatten a weak line that a long integration will later find.

Real adaptation is worse than this table:

- **Misadjustment.** The step size trades extra output noise against speed.
  To first order the excess is proportional to step size, input power and
  number of taps `[from memory, unverified]`. A strong line raises the input
  power, and so forces a smaller step.
- **Convergence** is a sum of decaying exponentials, one per eigenvalue
  [N3] (second-hand). Flores and Widrow confirm that the speed of the
  least-mean-square rule depends heavily on the starting point when the
  eigenvalue spread is high [S13] `[proven for their model]`. Strong lines
  *are* a high eigenvalue spread. The strongest line goes first and weaker
  lines, near the noise, last.
- **Non-Wiener effects.** Han, Zeidler and Ku report that, for chirped input,
  the adaptive predictor can beat the fixed optimum of the same length, more
  so at longer prediction distance [S14] (search summary of the abstract).
  So static theory is not always a bound in tracking.

A hopped tone is new after each hop. If the filter adapts much more slowly
than a tone lasts, the tone passes `[review inference]`. If it adapts within
a tone, the late part of each tone is predicted and removed. A long-held tone
is removed exactly like a line.

### 4.2 The adaptive notch

The one-pole notch for a complex line is `(1 - z0/z)/(1 - k z0/z)`. `z0` sets
its frequency and `k`, the pole contraction factor, its width. The 3 dB width
is about `(1-k) fs/pi` [S15, S16] `[derived]`. (One source writes this as
`(1-k) fs pi/10`, which is the same number within 1.3 %.) Rao and Kung,
Nehorai, and Regalia gave the constrained and lattice forms [S17 to S19]
(records only). Borio and others extended it to two and more poles, with a
detector that uses the adaptation's own convergence to decide whether a line
is present [S20] (abstract only).

Measured behaviour, all from simulated GNSS signals with *swept* jammers
crossing 16 MHz in 20 µs, a carrier-to-noise density of 55 dB-Hz and a
20.46 MHz front end [S16] `[simulated]`:

| Jammer-to-noise | Metric, no filter | Best filter of two loops | Interference-free reference |
|---|---:|---:|---:|
| −1.8 dB | 43.7 dB | 43.4 or 45.6 dB | about 47 dB |
| 18.2 dB | 21.8 dB | 41.2 or 41.9 dB | about 47 dB |
| 25.2 dB | 21.7 dB | 36.6 or 38.0 dB | about 47 dB |

- The filter recovers about 15 to 20 dB of metric and still falls 5 to 10 dB
  short of clean. The companion paper blames distortion by the filter plus
  unremoved interference, and calls the remainder unavoidable [S15]. The
  reference comes from a slightly different setup (46.8 dB) in the same paper.
- For the weak jammer one of the two loops made things slightly *worse* than
  no filter. A notch should be switched in only when a line is detected.
- The pole factor was the only parameter with a strong effect. Useful values
  were 0.8 to 0.9 there. Those are wide notches chosen for a very fast sweep
  and say nothing about the right width for a steady line.

What a notch does to a wanted tone at 8 kHz `[derived, calc J]`, as retained
energy for coherent detection of the whole tone:

| Notch | 3 dB width | Tone | On the line | 15.6 Hz off | 31.25 Hz off | 62.5 Hz off |
|---|---:|---:|---:|---:|---:|---:|
| Two stages, `k` = 0.9865 | 34 Hz each | 32 ms | −30 dB | −8.8 | −3.5 | −0.9 |
| same | | 320 ms | below −60 dB | −7.1 | −2.3 | −0.6 |
| One stage, `k` = 0.995 | 12.7 Hz | 32 ms | −5.0 | −2.0 | −0.4 | −0.1 |
| same | | 320 ms | −22 | −0.7 | −0.2 | 0 |
| One stage, `k` = 0.999 | 2.5 Hz | 32 ms | −1.1 | −0.4 | 0 | 0 |
| same | | 320 ms | −8.9 | 0 | 0 | 0 |
| same | | 1.28 s | −20 | 0 | 0 | 0 |

- The first row is the "ground" filter of the
  [JO-97 replays](../../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/interference.md).
  It costs a neighbouring 31.25 Hz position 2 to 4 dB while the line is near.
- **A notch much narrower than the reciprocal of the tone length hardly
  touches a short tone, even exactly on the line.** The tone ends before the
  notch responds. This is the time-domain form of the persistence argument.
  The price is a response time of 125 ms at 2.5 Hz width, during which a new
  or moved line passes.
- The ringing after each dial step, dropout or level change lasts one to
  several time constants. De Cheveigné lists such artifacts as the main
  drawback of narrow notches [S21].

### 4.3 Several lines

Cascaded notches must be assigned to lines, can lock to the same line, and
interact through their transients. Each needs its own loop. A long predictor
handles several lines at once but shares its taps and its convergence among
them. A block transform treats many lines at no extra cost.
`[review inference]`

## 5. Whitening and inverse-spectrum weighting

### 5.1 The theorem

For a known signal in stationary Gaussian noise with known covariance `R`,
the linear filter with the best output ratio is proportional to `R^-1 s`
([S22] states this for the multichannel case) `[proven]`. In the frequency
domain it is the signal spectrum divided by the noise power spectrum
`[from memory, unverified]`. Weighting *is* the optimum treatment of an
interferer that is Gaussian and known only by its spectrum. No threshold or
line list is needed.

Three limits matter `[review inference]`:

1. **A steady line is not Gaussian noise.** It is predictable. A detector
   that knows its phase can subtract it and use the cell again. Weighting
   discards the cell.
2. **The optimum weight for noncoherent energy is stronger than one
   whitening.** After dividing a cell's energy by its noise power `V`, theory
   asks for a second factor of about `1/V`. The robust-detection review
   derives this (its section 7.1). For few bad cells the difference is small.
3. **Resolution.** Dividing by a spectrum measured with a rectangular block
   divides by the line *and* its leakage. Taper first.

### 5.2 The price of an estimated spectrum

Full covariance, `N` unknown dimensions, `K` signal-free Gaussian looks: the
fraction of the ideal ratio kept follows a beta law with mean
`(K-N+2)/(K+1)`. It depends on `N` and `K` alone, not on the interference. It
equals one half at `K = 2N - 3`, which is the well-known 2N rule of Reed,
Mallett and Brennan [S22, S23] `[proven]`.

| Case | Loss |
|---|---|
| `N` = 32, `K` = 61 | 3.0 dB on average |
| `N` = 32, `K` = 128 | 1.2 dB |
| `N` = 32, `K` = 256 | 0.6 dB |

*Calc F.* Related results:

- **Few strong interferers.** If the interference has rank `r` far above the
  noise, filters limited to that subspace, and diagonally loaded filters,
  follow the same law with `r` in place of `N-1` [S22]. So the needed number
  of looks falls to about twice the number of *lines*, not of bins. The
  loading must lie above the noise level and well below the interference
  eigenvalues. Carlson's 1988 paper is the usual citation for loading [S24]
  (record only).
- **Wanted signal in the training data.** The loss grows by the factor
  `1 + (1-rho) SNR`, where `rho` is the fraction kept without contamination
  and SNR the ideal output ratio [S22] `[proven]`. **The stronger the wanted
  signal, the more it suppresses itself.**
- **Worst case.** For a mismatch matrix with condition number `c` the ratio
  kept can fall to `4c/(c+1)^2` for the least fortunate signal [S25]
  `[proven]`. A 10:1 error in the estimated spectrum between two regions can
  thus cost up to 4.8 dB. (The paper's own worked example quotes a drop of
  over 95 %. That does not follow from its formula, which gives 67 %.)
- **Detection loses more than the ratio.** Nitzberg reports a detection loss
  larger than the ratio loss [N4] (second-hand).

Estimating only the *diagonal*, one power per bin, is far cheaper
`[derived, calc F and F2]`:

| Independent looks per estimate, `K` | 8 | 16 | 32 | 61 | 121 |
|---|---:|---:|---:|---:|---:|
| Loss from uneven weights, energy sum | 0.6 dB | 0.3 | 0.14 | 0.07 | 0.04 |
| Rise of a one-look cutoff at 10⁻⁶ false alarms | 4.3 dB | 2.0 | 1.0 | 0.5 | 0.25 |
| at 10⁻⁹ | 6.8 dB | 3.1 | 1.5 | 0.8 | 0.4 |

The last two rows show the heavy tail that a short estimate produces. This
matters for a search that tests millions of hypotheses.

**A subtler cost.** Looks that share one estimate share its error. If `m`
scored looks use the same `K`-look reference, the variance of an uncentred
sum grows by `1 + m/K`. In simulation, 60 looks per position scored against a
60-look reference lost 1.5 to 1.9 dB *on clean noise as well*. A 600-look
reference lost 0.1 to 0.5 dB, with an uncertainty near 0.2 dB
`[simulated, calc N]`. The modem's own row centring was not modelled and may
remove part of this.

### 5.3 The wanted tone in its own reference

When the reference includes the present tone, the tone is divided by itself.
Power weight relative to a plain noise bin, for a reciprocal-mean-magnitude
rule `[derived, calc G]`:

| Tone over noise in the bin | tone fills 1/32 of the window | 10 % | 16.5 % | 33 % | 66 % | all |
|---|---:|---:|---:|---:|---:|---:|
| 0 dB | −0.1 dB | −0.4 | −0.6 | −1.1 | −2.1 | −3.0 |
| 10 dB | −0.6 | −1.8 | −2.8 | −4.9 | −8.1 | −10.4 |
| 20 dB | −2.2 | −5.6 | −7.9 | −12.0 | −16.9 | −20.0 |

The JO-97 replay used a window of 121 frames, 1.94 s, around each 0.32 s
tone. That is the 16.5 % column. The
[field note](../../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/interference.md)
records the tone's median contrast falling from 19.8 to 13.8 dB. The model
gives 5 to 8 dB for tones of 15 to 20 dB. **The observed 6 dB is therefore
consistent with self-suppression by the filter's own reference**
`[review inference]`. It harms strong tones, which can afford it, far more
than weak ones. A tone of 1.28 s in the same window falls in the 66 % column.

Excluding the current frame alone does not cure this, because neighbouring
frames hold the same tone. The guard must be as long as the tone.

### 5.4 Median and trimmed floors

A median along time ignores what occupies less than half the looks. Its bias
when a share `p` of looks is occupied by something strong `[derived, calc H]`:

| `p` | 1/32 | 0.1 | 0.2 | 0.3 | 0.4 | 0.45 | 0.5 and above |
|---|---:|---:|---:|---:|---:|---:|---|
| Median rises | 0.2 dB | 0.7 | 1.5 | 2.6 | 4.1 | 5.4 | follows the occupant |

- Along **time** at one frequency, a hopping tone is the outlier and the line
  is the median. The estimate then contains the line, as weighting requires,
  and not the tone. This is the wanted behaviour.
- Along **frequency** in one frame, line and tone are both outliers. The
  result is the smooth floor, which is right for *detecting* lines and wrong
  as a weight for removing them.
- The median of exponential noise power lies 1.6 dB below its mean and needs
  that correction. It is also less efficient than the mean and needs roughly
  twice the looks `[from memory, unverified]`.
- A line keyed on for less than half the time escapes a time median.

## 6. Estimating the line and subtracting it

### 6.1 The bound

Rife and Boorstyn derived the bounds and the maximum-likelihood estimator for
one tone, and supported the discrete Fourier transform as the practical route
[S26] (abstract). In large-sample form, with INR = `A^2 T/N0`, the frequency
error is at least `sqrt(6/INR)/(2 pi T)`.

What matters here is the residue. At high INR, fitting `m` real parameters
leaves on average `m/2` noise units of extra energy, where one unit is the
noise in one bin of width `1/T` `[derived]`. **The residue does not depend on
the line's strength.** For phase, amplitude and frequency it is 1.5 units:

| Fit length, line 25 dB up at 64 ms | INR | Frequency error, rms | Depth allowed by noise |
|---|---:|---:|---:|
| 64 ms | 25 dB | 0.34 Hz | 23 dB |
| 320 ms | 32 dB | 0.03 Hz | 30 dB |
| 1 s | 37 dB | 0.006 Hz | 35 dB |
| 4 s | 43 dB | 0.0007 Hz | 41 dB |

*Calc I.* A bound for a perfectly steady line, not a prediction.

### 6.2 What limits it in practice

**Phase noise.** The residue is `1 - exp(-variance)`. A depth of 20, 30 or
40 dB needs an rms phase wander below 0.10, 0.032 or 0.010 rad over the fit.
Power supply lines and switching converters may fail this within a second.
Crystal-derived lines may pass it. The brief's lines have not been
characterised this way.

**Drift.** An unmodelled drift of `r` Hz/s leaves `(pi r T^2)^2/180`:

| Drift | longest fit for −20 dB | −30 dB | −40 dB |
|---|---:|---:|---:|
| 0.1 Hz/s | 2.1 s | 1.2 s | 0.65 s |
| 1 Hz/s | 0.65 s | 0.37 s | 0.21 s |
| 17 Hz/s | 0.16 s | 0.09 s | 0.05 s |
| 100 Hz/s | 0.065 s | 0.037 s | 0.021 s |

*Calc I.* Fitting the drift as a fourth parameter removes this term and
raises the noise residue from 1.5 to 2.0 units.

**The wanted tone.** A tone of length `D` on exactly the line's frequency
loses the fraction `D/T` of its energy: 0.5 dB at one tenth, 3 dB at one half
and everything at one `[derived]`. This matches the robust-detection review's
section 7.4.

### 6.3 Fitting in the presence of other lines and coloured noise

- **CLEAN** removes the brightest line's known response step by step. It
  relies on the response being known exactly, so a drifting or
  phase-noisy line leaves false residues `[from memory, unverified]`.
- **Prony, MUSIC and ESPRIT** resolve lines closer than one bin when the
  number of lines is known and the noise is white. Coloured noise must be
  whitened first, and a wrong model order invents or misses lines
  `[from memory, unverified]`. Rao and Kung studied retrieval in coloured
  noise early on [S17b] (title only). No source was opened on
  their use ahead of a weak-signal detector.
- **Thomson's multitaper F-test** compares the energy explained by a line at
  each frequency with the rest of the energy nearby [S27] (record only). It
  tests for *line shape*, not brightness, so a bump of coloured noise does not
  qualify. **A wanted tone that fills the analysis window passes this test
  too.**

### 6.4 Combs and mains hum

- **CleanLine and ZapLine** (electroencephalography). CleanLine fits
  sinusoids in sliding 4 s windows with 1 s steps and keeps those that pass
  the F-test, at a 0.01 level by default. In one 5-minute, 128-channel
  recording ZapLine removed more mains power, but raised power elsewhere
  below the mains frequency. CleanLine did not `[measured]`. The authors give
  plots, no decibels, and call it a torture test [S28]. ZapLine needs many
  channels, so it does not apply to one audio stream. Its author notes that
  fitting a sinusoid fails when amplitude or phase fluctuates, and that an
  average over exactly one period removes all harmonics at once [S21].
- **ELF and VLF radio.** Cohen, Said and Inan compared adaptive filtering with
  least-squares isolation and subtraction, after tracking the changing mains
  frequency. Least squares worked better overall. The adaptive filter may cope
  better with rapidly changing fundamentals and is cheaper [S29] (abstract
  only). Harmonics reach into the kilohertz range. This is the closest
  published match to the modem's operation below 9 kHz.
- **Coherent line removal** (gravitational waves). Sintes and Schutz build one
  reference from many harmonics of the mains, then subtract all of them
  [S30]. In two minutes of real data the lines disappeared from the spectrum.
  Over the longer record the typical standard deviation fell from 1.50 to
  1.05 V, 3.1 dB of total power `[measured]`. Lines near 1 kHz were 5 Hz wide
  because the mains frequency wandered.
  - *What it protects.* A test signal under one harmonic kept its amplitude
    when that harmonic was left out of the reference. With the harmonic
    included the signal lost 25.4 % of its amplitude, about 2.5 dB
    `[measured, injected signal]`.
  - *What it needs.* Several strong harmonics that stay phase-coherent.
  - *Gaps.* Zeroing bad blocks created sidelobes. Scaling them worked better.

**The comb is the one case where a line can be removed without judging its own
bin** `[review inference]`. The other teeth supply the evidence, as they
supply the reference. A single unknown line has no such witness.

## 7. Methods that use persistence

### 7.1 Medians in the spectrogram

FitzGerald separates steady from percussive sound with two medians: along
time to keep steady lines, and along frequency to keep clicks. Their ratio
forms a binary or soft mask. The settings were a 4096-point transform, 1024
hop, 44.1 kHz and 17-point medians. Quality changed little for lengths of
about 15 to 30. It needs two passes, and ran about twice as fast as the
iterative method it replaced [S31] `[measured by the author, informal
listening]`.

What it does to a hopped tone `[review inference]`:

- 17 frames at that hop span 0.39 s. A tone present in fewer than 9 of them,
  about 0.2 s, vanishes from the time median. A longer one stays and counts as
  a line.
- A hopped tone is narrow in frequency *as well*, so the frequency median
  removes it too. It belongs to neither class. **The two-way mask as published
  is therefore wrong for this problem.** Only the time median carries over.
- FitzGerald reports the matching defect in music: guitar parts whose pitch
  changes were put in the wrong class [S31].

The time median deletes a wanted tone once it occupies half the window. The
rule for safety is a window well over twice the longest time any position can
stay occupied, including repeats of the same position in consecutive tones.

### 7.2 Low rank plus sparse

Candès and others prove that a matrix which is low-rank plus sparse separates
exactly, with probability near one, by one convex program with fixed weight
`1/sqrt(n)` [S32] `[proven]`. The conditions are strict: the low-rank part
must be spread out over rows and columns, and the sparse entries must lie at
random places.

- A keyed hopping tone meets the second condition well.
- **A single steady line fails the first.** Its spectrogram is one bright row:
  rank one, but concentrated in a single row. It is both low-rank and sparse.
  The paper names this kind of ambiguity as the reason for its condition. The
  program may put the line in the *sparse* part, with the wanted signal
  `[review inference]`. The method suits broad, repeating backgrounds better.
- Cost: one partial singular-value decomposition per iteration. Their video
  examples took 36 to 43 minutes for several hundred iterations on a 2009-era
  desktop computer `[measured]`. It is also not causal.
- The theorem assumes no dense noise, while here noise fills every cell. A
  noise-tolerant version exists [N5] (title only).

### 7.3 When a held tone is deleted

| Profile | Reference window that is safe | Consequence |
|---|---|---|
| Tone 16 to 320 ms, 32 or more positions | a few seconds | persistence works well |
| Tone 1.28 s | 10 s or longer | acceptable, but slow to learn a new line |
| Tone held many seconds, few positions | minutes | the line must be steady that long |
| Tone held hundreds to thousands of seconds | none within the word | only prior knowledge works: the line seen before the message, outside the grid, or in a comb |

`[review inference]`. For the last two classes the evidence points to
references taken from *other* times or frequencies, or to a filter that is
switched off.

## 8. Sliding interferers

A receiver following Doppler turns a steady line into a chirp. For JO-97 the
line moved from −601 to +419 Hz over a 61.44 s word, about 17 Hz/s on average
`[derived from the field note]`:

| At 17 Hz/s | |
|---|---|
| Smear in a 16 ms look | 0.3 Hz |
| Smear in a 64 ms block | 1.1 Hz |
| Smear in a 320 ms block | 5.4 Hz |
| Smear in a 1.28 s block | 22 Hz |
| Transform length where smear equals one bin | 0.24 s |
| Time spent in one 31.25 Hz position | 1.8 s |

*Calc L.* Three consequences `[review inference]`:

1. In the corrected frame a time median longer than about 3.7 s no longer sees
   this line as persistent. One shorter than about 2.6 s also removes 1.28 s
   tones. That leaves almost no margin for such tones.
2. Over the word the line visits most positions, so no fixed mask helps. The
   share of cells lost at any instant stays the same, about 1/32 or a few
   thirty-seconds. **Sliding spreads the damage and does not increase it, if
   the removal follows the line.**
3. **In the receiver's own frame the line is steady**, except for dial steps.
   A long reference and a narrow notch both become possible there. A
   satellite-borne carrier behaves the other way: it is steady only *after*
   correction. So neither frame is right for all interferers. The field note
   gives the same advice.

Published methods for chirps:

- The fractional Fourier transform turns a linear chirp into a single peak,
  which is thresholded and transformed back. Simulated error rates improved
  [S33] (abstract only).
- Dechirp, notch, rechirp is reported for GNSS jammers [N6] (second-hand).
- A short-time Fourier transform with a threshold, then subtraction of the
  resynthesised chirp, gave errors in the interferer estimate below 0.01 % and
  a better error rate by more than ten times [S34] (abstract, simulated,
  strong jammers).
- Tracking notches (section 4.2) follow far faster sweeps.

When the receiver's dial record is available the "chirp" is *known*, not
estimated. None of the sources had that advantage.

## 9. Cost, latency and parallel form

Real operations per second for one 8 kHz complex stream `[derived, calc M]`:

| Method | Operations | Delay | Parallel form |
|---|---:|---:|---|
| Transform, weight, inverse; 512 points, hop 256 | 1.4 M/s | 64 ms | batches of blocks |
| same, hop 128 | 2.9 M/s | 64 ms | batches of blocks |
| 8192 points, hop 4096 | 2.1 M/s | 1.0 s | batches of blocks |
| One complex notch, one line | 0.13 M/s | none | serial recursion; one lane per line or stream |
| Least-mean-square predictor, 64 taps | 8.2 M/s | none | taps in parallel, samples serial |
| same, 256 taps | 33 M/s | none | same |
| Time median, `K` frames | small | up to half the window if centred | per bin |
| Fit and subtract, per line | one short correlation per fit | one fit length | per line and block |
| Low rank plus sparse | hundreds of decompositions | whole record | poor fit to a live stream |

**Every practical method here is tiny beside a search over millions of
hypotheses**, provided it runs once per stream `[review inference]`. Cost is
no reason to prefer a weaker one. Delay and serial recursion may be.

Block weighting is a batch of transforms and element-wise products. It
produces a stream whose peak-to-noise ratio is bounded, which is what a later
low-precision stage needs.

## 10. Methods compared

| Method | Assumes | Depth, with conditions | Loss on clean input | Fails when |
|---|---|---|---|---|
| Threshold and zero, one block | line above threshold in one block | limited by leakage: rectangular about 13 dB near the line, Hann 32 dB and falling, Blackman-Harris 92 dB `[derived]` | 0.56 % of bins at 3 sigma: 0.02 dB plus window loss | wanted tone is itself bright; many lines mask each other |
| Clip to the floor | good floor estimate | down to the floor | less than zeroing | as above |
| Discard magnitude | none | down to the average level | not stated by the source; compresses strong tones | tone well above noise |
| Inverse-spectrum weight, mean reference | line persists; reference excludes the tone | line falls to the noise level | 0.04 to 0.6 dB for `K` = 121 to 8, plus shared-reference loss | tone in its own reference; line starts suddenly |
| same, time-median reference | occupancy by the tone below half | as above | somewhat more than the mean at equal `K` | tone or fade fills half the window; keyed lines |
| Full covariance inverse | Gaussian, stationary | not limited by interferer strength | 3 dB at `K` = 2`N` | too few looks; signal in training |
| Loaded or low-rank inverse | few strong lines | same | about 3 dB at `K` near 2`r` | line eigenvalues near the noise |
| Line enhancer | line predictable, tones not | 32 dB for 64 taps and the JO-97-like level, ideal | misadjustment | several unequal lines; held tones |
| Adaptive notch | one to few lines, slow motion | complete on the line once locked | 0 to 4 dB on neighbours within one notch width | no line present; dial steps; crossing lines |
| Fit and subtract | phase-coherent over the fit | INR − 1.8 dB, or the phase-noise limit | none if gated by detection | phase noise, drift, held tones |
| Harmonic reference | many coherent harmonics | below the noise in one data set `[measured]` | small | single lines |
| Low rank plus sparse | spread low-rank part | exact in theory, without noise | unknown here | single line: conditions violated |

## 11. What the evidence favours and rules out here

All of this is `[review inference]`. It lists directions, not a design. Other
combinations may prove better.

**Favoured**

- A tapered, overlapped block transform that restores a clean input exactly,
  run once per stream before the detector. The detector then keeps its
  untapered looks.
- A weight from a reference over time at each frequency, much longer than a
  tone, with a guard at least as long as the tone.
- Handling lines first in receiver (audio) or ground radio frequency, and
  only then correcting Doppler.
- Bypass unless a line is detected. Both the notch literature and the
  covariance theory show a cost on clean input.
- Marking weakened cells for the detector, so they count as neutral evidence.
  A zeroed cell must not look like quiet, nor a hole like a pattern.
- Using comb structure when it exists.

**Conditional**

- Fit and subtract: for profiles with few positions, or many lines, *after*
  the phase stability of real lines has been measured.
- Narrow notches: for a line whose radio frequency is already known.

**Not supported**

- One threshold on one block as the only test.
- One reference length for every profile. No setting serves both 16 ms and
  1,000 s tones.
- The published harmonic-percussive mask, or low-rank separation, unmodified.
- Any claim that filtering fully restores a cell where line and tone coincide,
  unless subtraction is shown to work on that line.

**Possible decisive measurements:** phase wander of the recorded lines over
0.1 to 10 s, which settles whether subtraction can exceed 20 dB; loss on clean
recordings with the filter forced on; recovery with the tone placed on, beside
and away from the line.

## 12. Sources

"Record" means that only the bibliographic record was seen (Crossref unless
stated). DOIs listed were seen on Crossref, the publisher's or the
repository's page.

| | Source | How read |
|---|---|---|
| S1 | F. J. Harris, "On the use of windows for harmonic analysis with the discrete Fourier transform," Proc. IEEE 66(1), 51–83, 1978. [doi](https://doi.org/10.1109/proc.1978.10837), [copy](https://web.mit.edu/xiphmont/Public/windows.pdf) | opened, Table I only |
| S2 | L. B. Milstein, "Interference rejection techniques in spread spectrum communications," Proc. IEEE 76(6), 657–671, 1988. [doi](https://doi.org/10.1109/5.4455) | abstract through a search summary. Divides the field into prediction and transform-domain methods |
| S2b | J. W. Ketchum, J. G. Proakis, IEEE Trans. Commun. 30(5), 913–924, 1982. [doi](https://doi.org/10.1109/tcom.1982.1095542) | record |
| S2c | J. D. Laster, J. H. Reed, "Interference rejection in digital wireless communications," IEEE Signal Process. Mag. 14(3), 37–62, 1997. [doi](https://doi.org/10.1109/79.587051) | record |
| S2d | R. DiPietro, "An FFT based technique for suppressing narrow-band interference in PN spread spectrum communications systems," ICASSP 1989, 1360–1363. [doi](https://doi.org/10.1109/icassp.1989.266690) | second-hand, through S3 and S8 |
| S3 | Z. Jiang, University of Calgary thesis, UCGE Report 20202, 2004. [pdf](https://www.ucalgary.ca/engo_webdocs/GL/04.20202.ZJiang.pdf) | opened: abstract, chapters 2, 3, 7 and 8 in part |
| S4 | P. T. Capozza, B. J. Holland, T. M. Hopkinson, R. L. Landrau, IEEE J. Solid-State Circuits 35(3), 401–411, 2000. [doi](https://doi.org/10.1109/4.826823) | abstract through a search summary |
| S5 | J. A. Young, Purdue PhD thesis, AAI9601611. [record](https://docs.lib.purdue.edu/dissertations/AAI9601611). J. A. Young, J. S. Lehnert, IEEE Trans. Commun. 46(8), 1076–1087, 1998, [doi](https://doi.org/10.1109/26.705409); IEEE Trans. Signal Process. 47(3), 800–812, 1999, [doi](https://doi.org/10.1109/78.747785) | thesis: abstract only; papers: record |
| S6 | US patent 7,894,556. [page](https://patents.google.com/patent/US7894556) | opened, in part |
| S7 | J. Vartiainen, J. Lehtomäki, H. Saarnisaari, M. Juntti, "Analysis of the consecutive mean excision algorithms," J. Electr. Comput. Eng., 2010. [doi](https://doi.org/10.1155/2010/459623) | abstract only |
| S8 | US patent 5,263,048. [page](https://patents.google.com/patent/US5263048) | opened |
| S9 | J. Gevargiz, P. K. Das, L. B. Milstein, IEEE Trans. Commun. 37, 1989. [NTRS](https://ntrs.nasa.gov/citations/19900036476) | abstract only |
| S10 | R. Vijayan, H. V. Poor, IEEE Trans. Commun. 38(7), 1060–1065, 1990. [doi](https://doi.org/10.1109/26.57504) | record |
| S11 | B. Widrow and others, "Adaptive noise cancelling: principles and applications," Proc. IEEE 63(12), 1692–1716, 1975. [doi](https://doi.org/10.1109/proc.1975.10036) | record |
| S12 | J. R. Zeidler, "Performance analysis of LMS adaptive prediction filters," Proc. IEEE 78(12), 1781–1806, 1990. [doi](https://doi.org/10.1109/5.60921) | record and search summary |
| S13 | A. Flores, B. Widrow, "Assessment of the efficiency of the LMS algorithm based on spectral information," 2004. [pdf](https://isl.stanford.edu/people/widrow/papers/c2004assessmentof.pdf) | opened, first page |
| S14 | J. Han, J. R. Zeidler, W. H. Ku, "Nonlinear effects of the LMS adaptive predictor for chirped input signals," EURASIP J. Adv. Signal Process., 2002. [doi](https://doi.org/10.1155/s1110865702000434) | abstract through a search summary |
| S15 | W. Qin, M. T. Gamba, E. Falletti, F. Dovis, IEEE Trans. Aerosp. Electron. Syst. 56(5), 4067–4082, 2020. [doi](https://doi.org/10.1109/TAES.2020.2990148), [copy](https://iris.polito.it/bitstream/11583/2846141/3/Qin-AnAssessment.pdf) | opened, in part |
| S16 | W. Qin, F. Dovis, M. Troglia Gamba, E. Falletti, "A comparison of optimized mitigation techniques for swept-frequency jammers," ION ITM 2019. [pdf](https://zenodo.org/record/3582581/files/ION-ITM_2019.pdf) | opened, in part |
| S17 | D. V. B. Rao, S.-Y. Kung, IEEE Trans. ASSP 32(4), 791–802, 1984. [doi](https://doi.org/10.1109/tassp.1984.1164398). S17b: S.-Y. Kung, D. V. Bhaskar Rao, CDC 1981, 801–807. [doi](https://doi.org/10.1109/cdc.1981.269325) | record |
| S18 | A. Nehorai, "A minimal parameter adaptive notch filter with constrained poles and zeros," ICASSP 1985. [doi](https://doi.org/10.1109/icassp.1985.1168278) | record |
| S19 | P. A. Regalia, "An improved lattice-based adaptive IIR notch filter," IEEE Trans. Signal Process. 39(9), 2124–2128, 1991. [doi](https://doi.org/10.1109/78.134453) | record |
| S20 | D. Borio, L. Camoriano, L. Lo Presti, IEEE Systems J. 2(1), 38–47, 2008. [doi](https://doi.org/10.1109/jsyst.2007.914780) | abstract through a search summary |
| S21 | A. de Cheveigné, "ZapLine: a simple and effective method to remove power line artifacts," bioRxiv, 2019. [doi](https://doi.org/10.1101/782029) | opened, in part |
| S22 | O. Besson, "A short overview of adaptive multichannel filters SNR loss analysis," arXiv, 2021. [arXiv:2102.01421](https://arxiv.org/abs/2102.01421) | opened |
| S23 | I. S. Reed, J. D. Mallett, L. E. Brennan, "Rapid convergence rate in adaptive arrays," IEEE Trans. AES-10(6), 853–863, 1974. [doi](https://doi.org/10.1109/taes.1974.307893) | second-hand, through S22 |
| S24 | B. D. Carlson, IEEE Trans. Aerosp. Electron. Syst. 24(4), 397–401, 1988. [doi](https://doi.org/10.1109/7.7181). Also E. J. Kelly, AES-22(2), 115–127, 1986. [doi](https://doi.org/10.1109/taes.1986.310745) | record |
| S25 | T. Diskin, A. Wiesel, "On the normalized signal to noise ratio in covariance estimation," arXiv, 2024. [arXiv:2409.10896](https://arxiv.org/html/2409.10896v1) | opened |
| S26 | D. C. Rife, R. R. Boorstyn, IEEE Trans. Inf. Theory 20(5), 591–598, 1974. [doi](https://doi.org/10.1109/tit.1974.1055282) | abstract through a search summary; the bound's formula here is derived |
| S27 | D. J. Thomson, "Spectrum estimation and harmonic analysis," Proc. IEEE 70(9), 1055–1096, 1982. [doi](https://doi.org/10.1109/proc.1982.12433) | record |
| S28 | M. Miyakoshi and others, Frontiers in Neuroinformatics, 2020. [page](https://www.frontiersin.org/articles/10.3389/fninf.2020.597079/full). The 0.01 default is from the [R port's manual](https://rdrr.io/github/gjmvanboxtel/eegr/man/cleanline.html), through a search summary | opened |
| S29 | M. B. Cohen, R. K. Said, U. S. Inan, "Mitigation of 50–60 Hz power line interference in geophysical data," Radio Science 45(6), 2010. [doi](https://doi.org/10.1029/2010RS004420) | abstract only |
| S30 | A. M. Sintes, B. F. Schutz, "Coherent line removal," arXiv, 1998. [gr-qc/9810004](https://arxiv.org/abs/gr-qc/9810004) | opened |
| S31 | D. FitzGerald, "Harmonic/percussive separation using median filtering," DAFx-10, 2010. [pdf](https://www.audiolabs-erlangen.com/resources/aps-w23/papers/2010_FitzGerald_HarmonicPercussiveSep_DAFx.pdf) | opened |
| S32 | E. J. Candès, X. Li, Y. Ma, J. Wright, "Robust principal component analysis?", arXiv, 2009. [arXiv:0912.3599](https://arxiv.org/abs/0912.3599) | opened, in part |
| S33 | O. Akay, G. F. Boudreaux-Bartels, Asilomar 1998, 832–837. [page](https://digitalcommons.uri.edu/ele_facpubs/132) | abstract only |
| S34 | S. Aldirmaz, L. Durak, Progress In Electromagnetics Research B 7, 309–320, 2008. [doi](https://doi.org/10.2528/pierb08050803) | abstract only |

## 13. What this review does not establish

- Which method works best on the project's recordings. Nothing was run on
  them, and no modem code was used.
- The line width, phase noise or origin of any observed line.
- Any loss figure for hopped noncoherent tones from the literature. Those here
  are derived or simulated with ideal noise. The simulation ignores leakage,
  fading, receiver gain control and the detector's own row centring.
- Behaviour after gain control, the audio codec or clipping. Those create
  products that a linear filter cannot undo.
- How misadjustment, tracking and notch loss behave together for real lines.
- That no better approach exists. The table lists what this pass examined.

## 14. Searches not run

All fifteen were used. Not searched: Saulnier's lapped transforms and
suppression filters; RELAX and CLEAN residues under phase noise; line tracking
by phase-locked loops in gravitational-wave data; anti-jam receivers for
hopped FSK after 1990; multi-line GNSS excision with several notches; the
rank-limited 2`r` rule in its original papers. arXiv's own query service was
tried and refused further requests.

## 15. Sources named but not opened

- **N1** MITRE, DTIC ADA458023, and a related report, ADA460171. DTIC refused
  automated access. The loss figures quoted come from a search summary.
  [Record address](https://apps.dtic.mil/sti/pdfs/ADA458023.pdf)
- **N2** Two Korean conference papers, 2005 and 2006 (CFKO200533239340655,
  CFKO200636035497589). The host timed out.
- **N3** M. J. Shensa, NOSC TR 312, 1978 (ADA063317), and J. R. Zeidler and
  E. H. Satorius, NOSC TR 193 (ADA053461). Not opened, as for N1.
- **N4** R. Nitzberg, "Detection loss of the sample matrix inversion
  technique." Search summary only.
- **N5** Z. Zhou and others, "Stable principal component pursuit," ISIT 2010.
  [doi](https://doi.org/10.1109/isit.2010.5513535). Record only.
- **N6** arXiv:2604.27768, on fractional Fourier methods for radar, which
  describes the GNSS dechirp-and-notch approach. Search summary only.
- Publisher pages for S7, S14 and S29 refused or failed. Saulnier, Högbom
  (CLEAN), Schmidt (MUSIC) and Roy and Kailath (ESPRIT) were not looked up.

## 16. Contradictions and doubts

**Between sources**

- *Blackman-Harris loss.* 3 dB without overlap (S3), about 0.6 dB with 50 %
  overlap (N1), 0.32 or 0 dB for other ways of recombining (calc A2). These
  agree once the recombination is stated. The Korean figures do not all fit.
- *Theory against practice for notches.* A notch is perfect on the line in
  theory. In simulation with fast sweeps it stayed 5 to 10 dB short of clean
  (S16). The sweeps there are vastly faster than anything in the field notes,
  so the shortfall should not be carried over.
- *Cutting or whitening.* S3 prefers clipping to the floor over zeroing. The
  energy-sum theory in the companion review prefers erasing to *single*
  whitening, for a random interferer. For a steady line the whitened cell has
  a small variance and the difference shrinks. The answer depends on the
  interferer's statistics.
- *Young's thesis.* A PDF and a Word file at Purdue carry this thesis's text,
  but the PDF is a formatting sample with conflicting names and dates. It has
  no usable results, so only the library abstract is cited.
- *S25* contains a numerical example that contradicts its own theorem.

**With the brief**

- *Row scaling.* The brief says a strong interferer lowers the gain of the
  wanted tone when looks are scaled to unit power. True, by 2 to 5 dB for the
  JO-97-like line `[derived, calc C]`. But tone and noise fall together, so a
  *steady* line does not reduce their ratio this way in floating point. Harm
  must come from leakage, from variation between looks, from the line's own
  row, or from coarse rounding after scaling.
- *Line level.* The brief gives roughly 25 dB above the typical bin at 64 ms.
  The field note gives 29 to 30 dB above the median over half a second. A
  perfectly steady line at 25 dB would read about 34 dB there. Different
  windows, medians and definitions may explain the gap, or the line may not
  be coherent for half a second. If the latter, subtraction would be limited.
- *"Fixed receiver frequency."* The note shows a fixed *radio* frequency. In
  the audio it moves with every dial step. A filter in audio coordinates must
  follow the dial record.
- *Long holds.* The brief asks for one all-purpose filter. The evidence here
  does not support one setting for short hops and for tones held for minutes.

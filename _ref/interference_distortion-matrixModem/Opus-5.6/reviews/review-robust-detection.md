# Detecting weak, noncoherently summed M-ary FSK in non-Gaussian, coloured or partly jammed noise: what theory supports

27 December 2026 · evidence review · theory only: nothing here was measured on
the modem, and no filter is designed. Calculations:
[`scripts/review-robust-detection.py`](scripts/review-robust-detection.py),
output [`scripts/review-robust-detection.out.txt`](scripts/review-robust-detection.out.txt)
(tables A to I, cited as "table B" and so on). They are theoretical reference
values with the stated model, not modem results.

## 1 Findings in plain sentences

1. **A plain sum of tone energies has no protection against a strong unrelated
   line, even in exact arithmetic.** A steady tone 25 dB above the noise in one
   of 64 positions costs the sum 16 dB of sensitivity in the large-number limit
   and 17 dB for a word of 160 tones at a false-alarm probability of 1e-6
   `[derived]` (section 5, tables B and D). Low precision is not needed to
   explain a deaf decoder; it can make matters worse (section 5.5).
2. **The loss is almost entirely recoverable in theory, because the line
   occupies few cells.** If the receiver knows which cells are hit and gives
   them almost no weight, 1 of 64 cells lost costs 0.03 dB, 4 of 64 cost
   0.14 dB, and 16 of 64 cost 0.62 dB `[derived]` (table B, "known").
3. **Robust rules that know nothing about the interferer also recover most of
   it.** Limiting each cell at three times the mean noise energy costs 0.19 dB
   in clean noise and 0.42 dB with 1 of 64 cells hit at any strength; a rank
   rule costs 0.62 and 0.76 dB; summing logarithms (product combining) costs
   1.08 dB clean and then rises slowly without limit `[derived]` (tables A, B).
   These hold at the operating point of this modem, a tone below its noise.
4. **Normalising each time row on its own does not remove a line that is
   present in every row.** The literature's praise of self-normalising
   receivers assumes that only some hops are jammed. A steady carrier inside
   the tone grid scales every row by the same factor, so the ratio of its
   excess to the wanted tone is unchanged and the loss stays about 16 dB
   `[derived]` (section 3.4). Normalising each *frequency position* over time
   addresses that case. A 1986 report found the same distinction between
   per-symbol and per-channel weighting in another setting `[modelled]`.
5. **After row scaling, a strong line also squeezes the clean cells into a
   small part of the number range.** With one 25 dB line in a row of 64 the
   clean cells have a standard deviation of 0.025 of the row's, and a rounding
   step of half a row standard deviation then loses between 1 and 28 dB more,
   depending on where the rounding boundary falls `[derived]` (table E).
6. **A clipped or self-normalised sum changes the worst case.** For the plain
   sum the worst interference at a fixed average power is ever more
   concentrated. For clipped rules it is the broadest `[derived]` (table C),
   which agrees with a published statement for the self-normalised receiver
   (abstract).
7. **False alarms can be controlled exactly whatever the interference looks
   like**, because the wanted positions are keyed: given the received score
   matrix, a wrong key is a uniform draw of positions, and the null
   distribution can be computed from that matrix `[proven; elementary]`
   (section 6.3). In a simulated example with a strong line, the usual Gaussian
   cutoff at 1e-4 was wrong by a factor of about 350, and the computed
   saddle-point tail agreed with 200,000 random keys within a factor of 1.6 or
   better `[simulated]` (table I). Exact false alarms do not restore lost
   sensitivity.
8. **The "locally optimum" detector is not automatically safe.** It is best only
   for vanishing signals, many samples and a known noise law. Two reports show
   a simple limiter or other suboptimum rule beating it at higher signal level
   `[simulated]` `[derived]` (section 4.4).
9. **Before the transform, a time-domain limiter is right for impulses and
   wrong for a steady carrier.** It costs at most 1.05 dB in Gaussian noise, but
   under a dominating carrier it lets the carrier through, suppresses a weak
   tone by 6 dB and creates a mirror image of it (section 4.5).
10. **What is impossible is narrower than it may seem.** An interferer with the
    same distribution as the wanted signal under every hypothesis cannot be
    separated from it. An unpredictable interferer in the same cells removes
    those cells. A *predictable* line in the same cells can in principle be
    subtracted. Noise-uncertainty limits bind a test of absolute energy, such as
    a test for quiet, but not a comparison between keyed positions (section 8).

## 2 Terms, model and how to read this review

### 2.1 Labels and reading status

`[derived]` without a source means derived here, from the stated model, by the
script. "Opened" means that the text was read, in part. "Abstract" means a
publisher or registry abstract. Several reports were read as machine-read
scans, whose equations and tables contain errors; where a number depended on
such a table, that is stated. An earlier review of this repository read much of
the combining literature as abstracts
([noncoherent review, section 6](../../../interleaving-matrixModem/Fable-5.2/reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#6-combining-without-side-information-rule-by-rule));
this review does not repeat that table and adds four opened reports.

### 2.2 Model and symbols

One **cell** is the energy `x` of one complex transform bin for one tone time,
scaled to a mean of 1 in clean noise, so `x` is exponential with mean 1.

| symbol | meaning |
|---|---|
| `M` | tone positions examined in each row (time slot) |
| `N` | cells summed for one word |
| `lambda` | signal-to-noise ratio of the wanted tone in its cell |
| `eps` | fraction of a word's cells that also contain interference |
| `rho` | interferer-to-noise ratio (INR) in a hit cell |
| `K` | number of reference cells, or looks summed inside a tone, as stated |
| `alpha` | false-alarm probability of one test |

A steady line in one of `M` positions gives `eps = 1/M`, because the keyed
schedule visits it at random. **INR depends on the transform length:** a steady
line that stands 25 dB above a 64 ms bin stands about 22 dB above a 32 ms bin
and 19 dB above a 16 ms bin, if it is centred `[derived]`. Without a taper it
also leaks into neighbouring positions; `eps` and `rho` then vary by position.

### 2.3 Efficacy and loss

For weak signals, any circularly symmetric cell density `f(x)` changes to first
order as

    f(x | lambda) = f(x) + lambda * d/dx ( x f'(x) ).                      (1)

`[derived]`; it is the heat equation for a random-phase phasor. For a score
`g(x)` summed over cells,

    slope m = integral g(x) d/dx( x f'(x) ) dx = E[ d/dx( x g'(x) ) ],
    efficacy e = m^2 / Var g(x),
    loss in dB of signal power at fixed N = 5 log10( e_ref / e ).          (2)

The factor is 5, not 10, because required `lambda` varies as `1/sqrt(N e)`. An
**asymptotic relative efficiency** (ARE) of 0.75 therefore means 1.25 dB more
time but only 0.62 dB more signal level. Papers on coherent detection use
`10 log10`; comparing the two without conversion doubles or halves a loss. These are limits for
small `lambda` and large `N`.

## 3 Frequency-hopped M-ary FSK under tone, multitone and partial-band interference

### 3.1 The worst case without protection

- Houston (1975) showed that interference concentrated in an optimised fraction
  of the band turns the exponential fall of errors with signal level into an
  inverse-linear one, and Viterbi and Jacobs (1975) showed that optimised time
  diversity restores the exponential. Both second-hand from Levitt, opened.
- **Levitt (1985), JPL Publication 84-90, opened** `[derived]`. Conditions:
  noncoherent energy detection, linear combining, *perfect knowledge of which
  hops are jammed*, no thermal noise, tones aligned with the slots. Uncoded, one
  jamming tone per jammed group of `M` is worse than worst-case partial-band
  noise by 4.3 dB for `M = 2` and 10.5 dB for `M = 16`. With optimum diversity
  the error bound falls as `exp(-delta Eb/NJ)`:

| worst-case interference | M=2 | M=4 | M=8 | M=16 | M=32 |
|---|---|---|---|---|---|
| full-band noise | 0.500 | 1.000 | 1.500 | 2.000 | 2.500 |
| partial-band noise | 0.250 | 0.500 | 0.750 | 1.000 | 1.250 |
| independent tones | 0.368 | 0.550 | 0.576 | 0.524 | 0.438 |
| one tone per group of M | 0.368 | 0.463 | 0.449 | 0.384 | 0.301 |

  Reading the ratios `[derived from the table]`: optimum diversity leaves
  partial-band noise 3 dB worse than full-band noise. One tone per group of 32
  is 6.2 dB worse than partial-band noise and 9.2 dB worse than full-band noise.
  **More tone positions help against noise and stop helping against tones**
  beyond `M` of about 4 to 8. The abstract of Jiang and Wang (2002) likewise reports
  an optimum `M` for self-normalised receivers in multitone jamming.
- *Inference.* A single carrier inside the modem's tone grid has the
  one-tone-per-group geometry in every row, the most harmful class in that
  study. The transfer is of structure only: Levitt's adversary adjusts his level
  to just above the wanted tone, has no thermal noise to hide in, and the wanted
  tone is strong in its cell. An accidental line does not optimise itself.

### 3.2 Which combining rules survive

**Miller, French and Lee (1986), final report on random M-ary FSK, opened in
machine-read form** `[modelled]`. Conditions: worst-case partial-band *noise*,
2 to 3 hops per symbol, `M` = 2, 4, 8, thermal noise included, unjammed bit
error of 1e-5 for a single hop (`Eb/N0` = 13.35, 10.61, 9.09 dB) or `Eb/N0` = 20 dB.
"Random" means that each of the `M` positions hops independently, as in a keyed
grid, so a jammer may hit one position and not the others.

| rule | what the report says |
|---|---|
| plain square-law sum | not effective; jammed hops are not de-emphasised, and performance worsens as hops are added |
| per-channel gain control: divide each position by its own noise power | the ideal reference; makes the interference look Gaussian; best for random hopping |
| per-symbol gain control: divide the whole row by the largest noise power in it | effective, but up to 2 dB worse than per-channel for `M = 4` and 3 hops |
| clipper | a crude per-channel rule; needs the signal and thermal levels to set the threshold; within about 1 dB of the ideal rules in moderate jamming; the worst of all at `Eb/NJ` = 0 dB for `M = 4` |
| self-normalising (row divided by its own sum) | needs no measurement; for `M = 2` nearly equals per-symbol gain control; pays more combining loss in clean noise |
| hard decision, then majority | limits a jammed hop to one vote; viable only at high signal level; its loss in clean noise grows with `M` |

- One statement in it bears directly on this question: when *one* channel is
  jammed, the self-normaliser reduces the *signal* channel's contribution, since
  it divides by the total of the row without recognising which channel is
  jammed; the clipper limits the bad channel and leaves the signal channel
  alone.
- Optimum clip thresholds, chosen for best *unjammed* performance, were 10.2 to
  10.9 in the report's thermal-noise units at 2 hops and 7.9 to 8.2 at 3 hops,
  or 1.8 to 2.2 times the signal level as defined there. These belong to
  strong tones. For tones below the noise the optimum is near 2 to 4 times the
  mean noise (table B). A threshold from this literature must not be copied.

**Other sources, by abstract unless marked.**

- Lee, French and Miller (1984, Part I): under worst-case partial-band noise,
  more hops per bit *raised* the error rate of the plain sum. Lee, Miller and
  Kim (1984, Part II): gain control and soft limiting obtain a diversity gain
  when the reduction of jamming exceeds the noncoherent combining loss. Miller,
  Lee and Kadrichu (1986, Part III): so does self-normalising, with no knowledge
  of levels.
- P. J. Lee (1985): a normalised energy metric without side information saves 2 to
  3 dB over hard decisions and loses little against the plain metric with side
  information (cutoff rate, worst-case partial-band noise) `[derived]`.
- Robertson and Ha (1992): self-normalised binary FSK is protected completely by
  diversity against partial-band interference, but in severe fading the
  conventional receiver is equal or better. Robertson and Lee (1992): for `M`-ary
  use, self-normalising helps when the signal-to-thermal ratio is large enough
  to cover its nonlinear combining loss.
- Ratio statistic: a 1991 thesis (ADA247034, conclusions opened) finds minimal
  jamming loss beyond four hops for binary FSK at 16 dB signal-to-thermal ratio
  and direct-to-diffuse ratio 10; it says that its own `M`-ary bound is too
  loose to trust.
- Noise-normalised: ADA282805 (1994, conclusions opened) notes that
  the exact noise power it assumes cannot be measured in practice, that tone
  jamming was not studied, and that with constant energy per hop the benefit over the
  plain receiver is unclear.
- Product combining against multitone interference: Teh, Kot and Li (1999)
  report good rejection compared with the plain sum for binary FSK under
  moderate and strong interference. Moon and others (2003), search summary only:
  without fading, clipped, normalised, order-statistic-normalised and product
  rules perform alike in worst-case partial-band jamming and only the plain sum
  fails; with fading the clipped rule falls behind.
- Bird and Felstead (1986): a majority vote over hops gives an improvement
  comparable to most error-correcting codes.

**Common ground:** every rule that bounds the influence of one cell or one hop
survives; the unbounded sum does not. The differences between the survivors are
1 to 3 dB in the cases read, and depend on fading, `M` and the thermal margin.

### 3.3 Ratio threshold and erasure

**Viterbi (1982), ADA123559, opened in machine-read form** `[derived]`. A symbol
is marked good when its largest filter output exceeds the second largest by a
factor `theta`. Uncoded reception against an ideal tone jammer needs about 30 dB
`Eb/NJ` (for a bit error near 1e-3 by the report's formula); coding alone brings
that to 14.7 dB at rate 1/4; the quality bit gains another 3 to 6 dB in a coded
system, and practical decoders came within about 1 dB in simulation. He used
`theta` = 3.7 for tones. In fading the gain is much smaller. Baum and Pursley
(1992, abstract) replace the fixed ratio by a Bayesian erasure rule, with large
gains when interference is strong.

*Inference.* The rule needs each symbol to identify its own largest bin. When
the tone is below the noise in its cell, the largest of 32 or 64 bins is nearly
always noise, and the test says little about the wanted tone. It can still flag
a row that contains something strong. **For this modem the soft form, a bounded
score summed over the word, is the relevant one.**

### 3.4 Why a steady line defeats row-wise rules

`[derived]`. Let every row contain the same line of INR `rho`, and score each
cell as its share of the row, `u = x / sum(x)`. For large `rho` or `M` the row
sum is close to `M + rho` in *every* row. All cells of all rows are divided by
nearly the same constant, which changes neither the ranking of words nor the
loss. For `M = 64` and `rho` = 25 dB the loss is 16 dB, as for the raw sum.
Scaling by the row's own standard deviation behaves in the same way. It does cap
the score of the hit cell at `sqrt(M - 1)`: 5.6 for `M = 32`, 7.9 for `M = 64`
`[derived]`; but the clean cells shrink with it.

Row scaling does help when the interference comes and goes *between rows*
(bursts, static crashes): a bad row is then weighted down against good ones.
That is the setting of the hopping literature. The two cases need different axes:

| interference | normalising across positions in a row | normalising over time in a position | bounding each cell |
|---|---|---|---|
| steady line in a few positions | no help | helps | helps |
| broadband burst in a few rows | helps | no help; the burst raises the estimate | helps partly |
| sweeping line, different position each row | little help | little help unless tracked | helps |
| broadband rise that persists | none needed for the contrast between words | same | no gain |

*Inference from the formulas; no source tested this table for this modem.*

## 4 Locally optimum detection and its simple substitutes

### 4.1 The principle

For independent samples with noise density `p(z)` and a known weak signal, the
locally optimum detector is the ordinary correlator preceded by a memoryless
nonlinearity (Spaulding 1984, NTIA Report 84-142, opened) `[derived]`:

    l(z) = - d/dz ln p(z),       processing gain L = integral p'(z)^2 / p(z) dz,
    mismatched or ad hoc rule:   L_eff = L1^2 / L2,
    real hard limiter:           L_eff = 4 p(0)^2,                          (3)

with noise power normalised to 1; `L = 1` for Gaussian noise, so Gaussian noise
is the least favourable at given power. For **noncoherent energy** the
corresponding score follows from (1):

    g_LO(x) = [ x f'(x) ]' / f(x),   efficacy = E[ g_LO^2 ].                (4)

In clean noise `g_LO = x - 1`: **the energy sum is the locally optimum rule in
Gaussian noise.** For a mixture, in which a cell has noise power 1 with
probability `1 - eps` and `V` with probability `eps`,

    g_LO(x) = (1 - w)(x - 1) + w (x/V - 1)/V,   w = P(state is loud | x),   (5)

which follows the cell energy at first and drops back when the cell becomes more
likely loud than clean: a soft blanker. The same form is given for bandpass
Gaussian-Gaussian mixture noise by J. S. Lee Associates (1985, ADA160931,
opened) `[derived]`.

### 4.2 How much there is to gain

| noise and condition | plain correlator, loss | hard limiter, loss | source |
|---|---|---|---|
| Gaussian, real samples, coherent | 0 | 1.96 dB | opened, `[derived]` |
| Class A (few strong overlapping emissions; A = 0.35, Gaussian-to-impulsive power 5e-5), coherent | 41.5 dB | 3.5 dB | Middleton and Spaulding 1983, opened, `[derived]` |
| same, incoherent | 20.8 dB | 1.8 dB | same |
| Class B (broadband impulsive; A = 1.0, alpha = 1.2), coherent | 25.0 dB | 1.3 dB | same |
| same, incoherent | 12.5 dB | 0.7 dB | same |

All are weak-signal, large-sample limits. The incoherent figures are half the
coherent ones in dB because of the square-root relation in section 2.3. For the
limiter, the coherent loss equals 2.24 times (Class A) and 1.35 times (Class B)
the observation time.

- **The gain depends on the noise law, not merely on its being impulsive.** Two
  strongly non-Gaussian examples in the 1984 report gave 37 dB and only 6 dB of
  improvement over the linear receiver `[simulated]`.
- In Class B noise the optimum nonlinearity beat a limiter by less than 3 dB.
  In Class A noise, the model for a few intelligible interferers in a narrow band,
  the limiter can fall far behind.
- Vastola (1984, abstract): a much simpler approximation of the Class A model
  gives nearly optimum weak-signal performance; the model is close to a
  two-component mixture. Miller and Thomas (1972), second-hand from ADA160931:
  piecewise-linear shapes (soft limiter, hard limiter, blanker) come close to
  the locally optimum one.

### 4.3 Clipper against blanker, for summed cell energies

`[derived]`, table A, loss in clean noise, and table B with a steady tone at
25 dB INR, both in dB of signal power:

| score per cell | clean | 1/64 hit | 4/64 hit | 16/64 hit |
|---|---|---|---|---|
| energy (plain sum) | 0 | 15.95 | 18.85 | 21.38 |
| clip at 3 | 0.19 | 0.42 | 1.02 | 2.80 |
| best clip for the row | 0 | 0.41 | 0.96 | 2.25 |
| best blank (above 9.8 or lower, replaced by the mean) | 0 | 0.05 | 0.15 | 0.64 |
| one bit, best level (1.59 times the mean in clean noise) | 0.94 | 1.10 | 1.48 | 2.58 |
| logarithm (product combining) | 1.08 | 1.82 | 3.23 | 5.96 |
| rank within a large pool | 0.62 | 0.76 | 1.18 | 3.11 |
| cell state known | 0 | 0.03 | 0.14 | 0.62 |

- **Blanking wins against strong, sparse hits and loses against weak ones.** At
  an INR of 5 dB in 4 of 64 cells, clipping loses 0.89 dB and the best blank
  1.20 dB. A blank set low is expensive on clean input: 1.40 dB at 3 times the
  mean, 0.42 dB at 5, 0.05 dB at 8; the same clip costs 0.19, 0.03 and 0.00 dB.
- **Moderate interference is the hard case for every rule that must guess.**
  Against Gaussian-like interference in a quarter of the cells, even the locally
  optimum rule is worst near 5 dB INR (1.84 dB), and improves as the interferer
  strengthens.
- **Order of operations matters.** Clipping after `K` looks have been summed in
  a tone costs less in clean noise: clipping at the mean plus one standard
  deviation costs 0.48 dB for `K = 1` and 0.29 dB for `K = 4` (table A2).
  Clipping individual looks is stronger protection against short bursts.
- A blanker can delete a strong wanted tone. A limiter only caps it.
- Monte Carlo at 160 cells confirms the plain-sum entry (15.94 dB against 15.95)
  and gives 0.64 dB for the clip at `lambda` = 0.2 against 0.42 dB in the
  vanishing-signal limit, the difference being curvature at finite level
  (table H).

### 4.4 Limits of the locally optimum idea

- NTIA 84-142 `[simulated]`: with 10 samples per decision, the bandpass limiter
  overtook the locally optimum rule as the signal level rose. The weak-signal
  predictions were right only for many samples and small signals.
- ADA160931 `[derived]`: for bandpass mixture noise (`eps` = 0.1, power ratio
  100), detection probability of the locally optimum rule *dips* at moderate
  signal level, for one sample and for several. The report calls it
  unsatisfactory unless only signals below about 6 dB matter. The cause is
  visible in (5): a strong signal looks like interference and is suppressed.
- *Inference.* The modem's tone is usually below the noise, but the same receiver
  also hears strong stations. A rule that falls back to zero needs a check at
  high signal level; a monotonic rule does not have this failure.

### 4.5 Robust statistics, and nonlinearities before the transform

- Huber (1965, abstract): the most robust test for a mixture with a small
  arbitrary contamination *censors the likelihood ratio at two fixed limits*,
  so that a small minority of observations cannot override the rest. Martin and
  Schwartz (1971) and Kassam and Poor (1985) carry this to known signals in nearly
  Gaussian noise: the limiter-correlator `[from memory, unverified]` for the
  details; the survey's scope was confirmed from its abstract only.
- **Borio, Li and Closas (2018), opened** `[derived]` `[simulated]`: for a complex
  sample limited at magnitude `T`, noise deviation `sigma` per quadrature,

      SNR factor = [1 - e^(-T^2/2s^2) + (T/s) sqrt(pi/8) erfc(T/(s sqrt 2))]^2
                   / (1 - e^(-T^2/2s^2)),   s = sigma.                      (6)

  It tends to pi/4 (-1.05 dB) for a phase-only limiter, and is -0.29 dB at
  `T = 1.345 s` and -0.08 dB at `T = 2 s` (table A3; the paper states the limit
  and that the effect is negligible above 3 `s`). The formula holds for
  any orthonormal transform. The authors apply the limiter *in the domain in
  which the interference is sparse*: time for pulses, frequency for carriers.
- **A steady carrier is not sparse in time.** With a carrier much stronger than
  everything else, a bandpass hard limiter outputs the carrier plus half the
  weak signal's amplitude and an equal image mirrored about the carrier: 6 dB
  suppression relative to the carrier (Amoroso 2003, page opened in part;
  attributed there to earlier work). `[derived]`: the weak-signal-to-*noise*
  loss is smaller, 3 dB, since noise is halved too: only the component in phase
  quadrature with the carrier survives. Jones (1963, abstract) treats the
  general case.
- A limiter driven by impulses lowers its output while it is saturated, so its
  gain varies with the noise; that variation multiplies any carrier present and
  spreads it `[review inference]`.

## 5 Heavy-tailed noncoherent sums

### 5.1 A few cells own the variance

`[derived]`. For the plain sum over keyed positions, with a random hit
probability `eps`,

    steady tone:   Var x = 1 + 2 eps rho + eps (1 - eps) rho^2
    Gaussian-like: Var x = 1 + 2 eps rho + (2 eps - eps^2) rho^2
    loss = 5 log10( Var x ),  about  10 log10(rho) + 5 log10(eps).          (7)

If `K` looks are summed inside each tone and the line stays in the cell,

    loss = 5 log10( 1 + 2 eps rho + eps (1 - eps) K rho^2 ),                (8)

so **longer tones make a steady line worse** for the plain sum, by up to
5 log10 `K` more. With several unequal lines, replace `eps rho` by
`(1/M) sum rho_j` and `eps rho^2` by `(1/M) sum rho_j^2`: the strongest line
dominates.

| INR in the cell | loss, 1 of 64 | 4 of 64 | 16 of 64 |
|---|---|---|---|
| 0 dB | 0.1 dB | 0.4 | 1.1 |
| 5 dB | 0.5 | 1.5 | 3.2 |
| 10 dB | 2.3 | 4.5 | 7.0 |
| 15 dB | 6.2 | 9.0 | 11.6 |
| 20 dB | 11.0 | 13.9 | 16.4 |
| 25 dB | 16.0 | 18.9 | 21.4 |
| 30 dB | 20.9 | 23.8 | 26.4 |

**The transition is near 10 to 15 dB for a single line.** Below 5 dB the plain sum
hardly notices it; above 15 dB every added dB of interference costs a dB.

### 5.2 Finite words are worse than the large-number formula

At a false-alarm probability of 1e-6 the cutoff is set by an unlucky wrong word
that visits the line many times. With a hit count `k` distributed as
Binomial(`N`, `eps`), `[derived]`:

    P(S > t) = sum_k Binom(k; N, eps) P( Gamma_nc(N, k rho) > t ).          (9)

| N = 160, one line in 64 | needed per-tone SNR | loss |
|---|---|---|
| no interference | -3.7 dB | - |
| 10 dB INR | -0.7 dB | 3.1 dB |
| 20 dB INR | +8.3 dB | 12.0 dB |
| 25 dB INR | +13.3 dB | 17.0 dB |
| 25 dB INR, each cell clipped at 3 | -3.3 dB | 0.4 dB |

The excess over (7) is about 1.0 dB at `N` = 160, 1.6 dB at `N` = 40 and
0.6 dB at `N` = 640 (table D). Clipped values are from an exact numerical
convolution (table D2).

### 5.3 Worst duty at fixed average interference power

`[derived]`, table C, average interference equal to the noise (`eps rho` = 1),
Gaussian-like interference, loss in dB:

| fraction of cells hit | plain sum | clip at 3 | cell state known |
|---|---|---|---|
| all | 3.0 | 3.8 | 3.0 |
| 1/2 | 3.9 | 3.1 | 1.3 |
| 1/4 | 5.0 | 2.2 | 0.6 |
| 1/16 | 7.7 | 0.9 | 0.1 |
| 1/64 | 10.6 | 0.4 | 0.03 |
| 1/256 | 13.6 | 0.2 | 0.01 |

The plain sum has no worst fraction in this limit; it only gets worse as power
concentrates. For the bounded rules, broadband interference is the worst case,
and it costs what a rise of the noise floor costs. **No rule recovers sensitivity
from an evenly spread rise.**

### 5.4 Rank, sign and normal scores for noncoherent energy

Al-Hussaini, Badran and Turner (1978, abstract) `[derived]`: with many reference
noise samples and Gaussian background, the ARE is **0.75** for the generalised
sign and Mann-Whitney detectors, **0.868** for rank-squared detectors and **1**
for Savage scores, relative to the parametric detector. Table A reproduces 0.75, 0.868 and 1
from (2) `[derived]`. In dB of signal: 0.62, 0.31 and 0.

- Normal scores give 0.816 for this problem (0.44 dB) `[derived]`. The well-known
  results that normal scores are never less efficient than the *t*-test
  (Chernoff and Savage 1958, abstract) and that Wilcoxon never falls below 0.864
  (Hodges and Lehmann 1956, abstract) are for a *shift of location*. They do
  not carry over to noncoherent energy, where a weak signal acts as a change of
  scale: here Wilcoxon has 0.75, below 0.864.
- Savage scores have no loss in Gaussian noise because they approximate the
  energy itself, `-ln(1 - F)`. They grow only logarithmically with pool size, to
  about `ln n` for the top rank among `n`, so a hit cell is capped `[derived]`.
- **Small reference pools cost more.** Hansen and Olsen (1971, abstract): the loss of
  the generalised sign test depends critically on the number of reference
  samples when few pulses are summed, and is much larger for targets
  fluctuating from pulse to pulse.
- Ranking *within a row* has the same blind spot as other row rules only in part:
  a steady line takes the top rank in every row, but the rank is bounded, so
  the loss is 0.76 dB rather than 16 dB `[derived]`.

### 5.5 What a strong cell does to a scaled, coarsely rounded score

`[derived]`, table E, `M = 64`, one line per row, row centred on its own mean and
divided by its own standard deviation, then rounded to a step expressed in row
standard deviations. These steps are illustrations; they are not the modem's
formats. Range over all positions of the rounding boundary:

| INR | clean-cell deviation | step 1/16 | step 1/4 | step 1/2 |
|---|---|---|---|---|
| none | 1.00 | 0.00 dB | 0.01 | 0.04 to 0.05 |
| 15 dB | 0.24 | 0.01 | 0.15 to 0.23 | 0.4 to 0.9 |
| 20 dB | 0.080 | 0.09 to 0.13 | 0.7 to 2.1 | 0.9 to 7 |
| 25 dB | 0.025 | 0.5 to 1.3 | 1.0 to 11 | 0.9 to 28 |
| 30 dB | 0.008 | 1.0 to 7.8 | 1.0 to 49 | 1.7 to 99 |

This loss is *additional* to that of (7), and it cannot be undone later, whereas
the loss in (7) can. **Coarse arithmetic is therefore harmless after the line has been
bounded and damaging before.** Removing or bounding the line first makes the two
problems separate `[review inference]`.

## 6 False-alarm control when the noise is unknown and changing

### 6.1 Constant false-alarm rate thresholds

For exponential cells, reference length `K`, threshold multiplier `T`
(Rohling 1983, opened; the script reproduces his cell-averaging
thresholds and his loss differences):

    cell averaging (mean of K):     Pfa = (1 + T/K)^(-K)
    order statistic (k-th of K):    Pfa = product_{i=0}^{k-1} (K-i)/(K-i+T) (10)
    loss = 10 log10( E[T Z] / ln(1/Pfa) ).

Loss of a *single-cell* test at `Pfa` = 1e-6 `[derived]` (table F):

| reference cells | mean | order statistic, 3/4 | same, 1 strong interferer | same, 2 | mean with one 20 dB interferer |
|---|---|---|---|---|---|
| 8 | 4.3 dB | 6.2 | 7.3 | 9.2 | 15.6 |
| 16 | 2.0 | 2.9 | 3.5 | 4.2 | 10.6 |
| 24 | 1.3 | 1.9 | 2.3 | 2.8 | 8.4 |
| 32 | 1.0 | 1.5 | 1.8 | 2.1 | 7.1 |
| 64 | 0.5 | 0.7 | 0.9 | 1.0 | 4.6 |

- Rohling finds the order statistic 0.93, 0.63 and 0.48 dB worse than the mean at
  16, 24 and 32 cells, recommends rank near 3/4, and advises about 24 to 32
  cells or more. It tolerates up to `K - k` strong interferers. Ranks above 1/2
  widen the regions treated as interference; ranks below 1/2 narrow them.
- Greatest-of averaging protects against false alarms at noise edges for a small
  extra loss (under 0.3 dB in Rohling) but fails with interferers in the window.
  Gandhi and Kassam (1988, abstract) compare mean, greatest-of, smallest-of, order
  statistic and trimmed mean. Levanon (1988, abstract) gives closed forms for
  the order statistic with strong interferers. The variably trimmed mean report
  (ADA222801, opened in part) presents an adaptive alternative.
- **These losses must not be added once per cell to a long sum.** They are for one cell
  and an extreme quantile. Dividing each summed cell by an independent mean of
  `K` clean references costs only

      loss = 5 log10( K / (K - 2) ):  0.62 dB at 8, 0.29 at 16, 0.14 at 32,
                                      0.03 at 128                          (11)

  `[derived]`. The same formula shows infinite variance at `K <= 2`. Miller and
  others examine a receiver that estimates each channel from two auxiliary
  samples; its performance figure was not readable.

### 6.2 Self-masking

A reference that contains the wanted signal raises its own threshold. For a
position estimated over `L` rows, a keyed tone falls in it in about `L/M` rows at
low level, which biases the estimate by a fraction `lambda/M`: negligible
`[derived]`. If the tone *holds* its position for the whole reference window, the
estimate becomes `1 + lambda`, and a fully adaptive division removes the signal.
This is the theoretical form of the brief's warning on long holds.

### 6.3 The keyed schedule gives an exact null

**Theorem** (Hemerik and Goeman 2018, opened) `[proven]`. If the null
distribution of the data is invariant under a group of transformations, the test
that rejects when the statistic exceeds its `(1 - alpha)` quantile over that
group has level at most `alpha`. With `w - 1` random transformations plus the
identity, `(B + 1)/w` is a valid p-value, where `B` counts the random ones that
do at least as well. Leaving out the identity invalidates it. (The paper writes the
same rule with a different count convention.)

**Application** `[proven; elementary, review derivation]`. Let `a[t,f]` be *any*
score matrix computed from the received stream without the key. If the tested
schedule `F_t` is, under the null hypothesis, independent of the stream and
uniform over the `M` positions in each row, then, conditional on `a`,

    E S = sum_t mean_f a[t,f],     Var S = sum_t (1/M) sum_f (a[t,f] - mean_t)^2,
    CGF:  Kc(s) = sum_t ln( (1/M) sum_f exp( s a[t,f] ) ).                 (12)

No assumption on the noise is used: not Gaussian, not stationary, not
independent between cells. Tail, by Lugannani and Rice (1980, abstract):

    solve Kc'(s) = t;  r = sign(s) sqrt( 2( s t - Kc(s) ) ),  u = s sqrt( Kc''(s) )
    P(S > t) ~ Q(r) + phi(r) ( 1/u - 1/r );                                (13)
    guaranteed bound: P(S >= t) <= exp( Kc(s) - s t )  for any s > 0.

Table I `[simulated]`: 160 rows, 64 positions, steady 25 dB line in one position,
200,000 random keys on the same matrix.

| score | null deviation | keys above cutoff | (13) | Gaussian formula |
|---|---|---|---|---|
| raw energy | 495 | 1e-3 | 9.0e-4 | 4.4e-5 |
| raw energy | 495 | 1e-4 | 7.3e-5 | 2.9e-7 |
| clipped at 3 | 10.9 | 1e-4 | 1.1e-4 | 6.1e-5 |
| each position divided by its own mean | 12.4 | 1e-4 | 1.6e-4 | 4.7e-5 |

The 1e-4 rows rest on 20 exceedances, so they carry about 22% uncertainty.

**Conditions and limits.**

- Preprocessing may use the received stream in any way, including choosing
  weights, thresholds and notches from it, provided that it does not use the key.
  If a weight is chosen *per hypothesis*, the selection belongs in the test.
- The true schedule generator must match the assumed law. If positions are
  constrained (no repeats, sub-bands, related words), (12) must use the actual
  law. A pseudorandom generator is a computational, not an exact, substitute.
- Searches over timing and frequency use shifted matrices. Each hypothesis has
  its own valid tail; the union bound (sum of the tails) covers their dependence
  and is conservative.
- **Validity is not sensitivity.** With raw energies the exact cutoff is simply
  very high. The null deviation in the table shows it: 495 against 12.6 for clean
  noise, a 16 dB loss.
- It tests *whether this key fits better than chance*. Another transmission
  using the same key, or a repeat of the message, is not a false alarm under it.
- The repository already states the related rank rule for decoy blocks and its
  resolution limit, `1/(D + 1)`
  ([presence calibration](../../../algorithms-matrixModem/fsk-presence-calibration.md)).
  Formula (13) avoids that limit at the price of being an approximation; the
  exponential bound is rigorous.

### 6.4 Finding that something is present in a few unknown cells

Donoho and Jin (2004, opened) treat a small fraction `n^(-beta)` of `n` cells
carrying noncentrality `2 r ln n`, explicitly including the chi-square law with
two degrees of freedom, that is, the periodogram `[proven]`. Detection is possible above, and
impossible below,

    r* = beta - 1/2             for 1/2 < beta <= 3/4,
    r* = (1 - sqrt(1 - beta))^2 for 3/4 < beta < 1,                        (14)

and higher criticism attains this without knowing `r` or `beta`. The maximum cell
alone is as good only for the sparsest case (`beta` of 3/4 or more). *Inference:*
for one or two strong lines the largest positions suffice; for many weak lines
near the noise a pooled test sees more. A pooled detection does not say *which*
positions are bad.

## 7 Partly known interference

### 7.1 Erase or weight

`[derived]`. With noise power `V_j` in a cell, the optimum weak-signal weight of
the *raw energy* is `1/V_j^2`, that is, `1/V_j` on the energy already normalised
by its noise. Then

    efficacy = average of 1/V_j^2;   loss = 5 log10( 1 / mean(1/V_j^2) ).  (15)

| rule for a cell of noise `V` | contribution to slope | to variance |
|---|---|---|
| raw | 1 | V^2 |
| normalised once, `x/V` | 1/V | 1 |
| optimum, `x/V^2` | 1/V^2 | 1/V^2 |
| erased | 0 | 0 |

Normalising once is nearly optimum when few cells are bad: with a fraction `eps`
very bad, the efficacy is `(1 - eps)^2`, against `1 - eps` with erasure. At
`eps` = 1/64 that is 0.07 against 0.03 dB, and at 1/4 it is 1.25 against 0.62 dB.
**Whitening leaves useless cells in the sum at full variance; weighting or erasing
removes them.** Erasing a merely degraded cell wastes it: at `V` = 2 the cell
still holds a quarter of its clean efficacy.

### 7.2 Side information

- Levitt's exponents (section 3.1) assume perfect knowledge of jammed hops.
  Keller's 1985 thesis (abstract through a search summary) states that the schemes
  best with perfect side information do *poorly* without it, and proposes clipped
  combining for that case.
- Levitt (1985, abstract of the companion paper): the worst-case
  partial-band solution is not a saddle point; the answer depends on whether the
  interferer or the diversity is chosen first. For *unintentional* interference
  a worst-case design is a safety bound, not a prediction `[review inference]`.

### 7.3 Adaptive detectors that estimate the interference covariance

Forms `[from memory, unverified]`, with `x` the test vector of dimension `N_d`,
`s` the signal shape and `S` the sample matrix of `K` signal-free vectors:

    Kelly GLRT:  |s'S^-1 x|^2 / [ s'S^-1 s (1 + x'S^-1 x) ]
    AMF:         |s'S^-1 x|^2 / ( s'S^-1 s )
    ACE:         |s'S^-1 x|^2 / [ s'S^-1 s  x'S^-1 x ]                      (16)
    mean SNR kept after estimation: (K + 2 - N_d)/(K + 1); 3 dB lost at K of about 2 N_d.

- Confirmed from abstracts: Reed, Mallett and Brennan (1974) show convergence
  that is independent of the eigenvalue spread, that is, of how strong the interferer
  is; Robey and others (1992) present the adaptive matched filter as a limiting
  case of the GLRT; Kraut, Scharf and McWhorter (2001, paper opened, equations
  not readable) place the three in one family, with ACE unaffected by a different
  scale of test and training data.
- For one cell with `K` references, the GLRT reduces to the cell-averaging test
  of (10) `[derived]`.
- *Inference.* These detectors need training data with the same interference and
  without the signal. A keyed, constantly moving tone supplies such data
  naturally, as other tone times at the same frequency. The number of unknowns
  must stay well below the number of training vectors; the per-position variance
  is the one-parameter case, which (11) shows to be cheap.

### 7.4 Subtracting a predictable line

`[derived]`. If a line has constant amplitude, frequency and phase over `L` looks,
projecting it out removes it completely and removes one of `L` degrees of freedom.
A wanted tone that spends `n` of those `L` looks in the *same* position and phase
progression loses the fraction `n/L` of its energy. One 1.28 s tone in a 5 s window
loses at most about 26% (1.3 dB), and only for the tones that visit the line's
position; a tone that fills the window loses everything. If the line's phase
wanders, a remainder stays; its size depends on the line's stability, which is
an empirical question for other reviews. A 20 dB reduction requires a relative
error of 0.1, or about 6 degrees of phase.

The locally optimum entries of table B contain the same message: cells hit by a
tone of *known constant level* still hold about half their information even
without knowing its phase, while cells hit by unpredictable noise hold almost
none.

## 8 What is impossible, and what only looks so

### 8.1 Identical distributions

`[proven; elementary]`. If the received data have the same distribution under
"wanted" and "interference", no test does better than guessing: false-alarm plus
miss probability is at least 1 minus the total variation distance. A single burst
of the right length, frequency and level *is* a wanted tone as far as one cell
shows. Only structure over many cells (schedule, code, timing) distinguishes them.
A keyed schedule supplies that structure against anything that does not know
the key. Conversely, a per-cell or per-row filter cannot be asked to keep
wanted tones and delete interfering ones of the same shape; it can only use
persistence, width, level and spacing.

### 8.2 An unpredictable interferer in the same cells

Under noise-like interference of ratio `rho`, a cell keeps only `1/(1 + rho)^2`
of its efficacy (section 7.1): 0.8% at 10 dB. If all cells are hit, the loss is
`10 log10(1 + rho)`, and no nonlinearity recovers it when the interference is Gaussian
`[derived]`. If the interference is *not* Gaussian or is predictable, part can be
recovered (sections 4.2 and 7.4). Linear receivers cannot do better than
the Gaussian figure at the same power; nonlinear ones sometimes can.

### 8.3 Noise-uncertainty walls

Tandra and Sahai (2008, abstract) and Tandra's thesis (2009, opened) `[proven]`:
if the noise power is known only to lie between `sigma^2/r` and `r sigma^2`, an
energy detector cannot be made reliable at any observation time below

    SNR_wall = r - 1/r,                                                    (17)

| uncertainty | 0.01 dB | 0.1 dB | 0.5 dB | 1 dB |
|---|---|---|---|---|
| wall, per bin | -23.4 dB | -13.4 dB | -6.4 dB | -3.3 dB |

near which the needed samples grow as `1/(SNR - wall)^2`. The thesis also shows
that measuring the noise *at the same time in other degrees of freedom* lowers the wall,
limited by how well noise there represents noise in the signal band, and that no
such calibration is possible if the signal may occupy every degree of freedom.

**When it applies here** `[review inference]`:

- It applies to a test of *absolute energy*: "is this slot quiet?", judged
  against a stored noise level. A slot level known to 0.1 dB cannot support a
  quiet decision for an average in-band signal below about -13 dB.
- It does not apply to the comparison of the keyed positions with the other
  positions of the *same rows*. An unknown common level cancels.
- An unknown but fixed unevenness between positions does not create a wall
  either, if the schedule is uniform: visits to high and low positions average
  out. It acts as extra variance, `1 + 2 d^2` for relative spread `d`: 0.06 dB at 0.5 dB rms,
  0.22 dB at 1 dB rms, 1.5 dB at 3 dB rms (table G). Uniform keying turns a bias
  into noise.
- It returns when the schedule uses few positions, as in long-hold profiles:
  the unevenness is then sampled a few times only and does not average out.

### 8.4 Quiet and interference

`[review inference]` from section 6.3. A word test that is valid under any
interference still loses power when a strong line raises its cutoff. "No word
passes" then means either *quiet* or *unable to tell*. The difference is measurable
without the key: the null deviation of (12) compared with its clean value gives
the present loss as `10 log10( sd / (m sd_clean) )`, with `m` the slope of the
score. A slot whose loss is large carries no evidence of quiet. The reverse
error, noise mistaken for signal, is bounded by the exact null.

## 9 What the evidence favours and rules out

All `[review inference]`, conditional on the model of section 2. Better rules may
exist; the comparison covers only rules found in this literature.

**Favoured**

1. Bounding the influence of each cell before any sum, on a scale taken from the
   data. The cost on clean input is 0.05 to 0.5 dB.
2. Estimating the level of each *frequency position over time*, with a rule that
   tolerates outliers, for steady lines; and of each *time row*, for bursts.
   One axis alone leaves the other case open.
3. Weighting or erasing very bad positions rather than only whitening them, when
   more than a few percent are affected.
4. Doing this before low-precision rounding.
5. Computing the cutoff from the received matrix itself, by (12) and (13), when
   interference is present.
6. Reporting the remaining sensitivity, so that "deaf" is not read as "quiet".

**Ruled out, or unsupported**

1. The plain sum of energies when a line above about 10 dB INR lies in the grid.
2. Row self-normalisation as the *only* protection against a steady line.
3. Copying clip thresholds or ratio thresholds from the hopping literature,
   which assumes strong tones.
4. A time-domain limiter as the remedy for a steady carrier.
5. Gaussian cutoffs on unbounded scores with interference present.
6. Per-position adaptation over a window that a held wanted tone fills.
7. Expecting any filter to recover a uniformly raised noise floor.

**Left open by theory**

- Interference near the noise level spread over a tenth or more of the cells:
  every blind rule loses 1 to 3 dB and none is clearly best.
- Lines that slide after Doppler correction. In their own frame they are steady;
  in the wanted frame they visit each position briefly. The order of correction
  and estimation decides which formula applies.
- Correlated cells: overlapping looks, zero padding and leakage break the
  independence behind sections 4 and 5, but not (12).

## 10 Sources and how each was read

Registry data (OpenAlex, Crossref) were used for bibliographic details and DOIs.

**Opened, at least in the parts used**

- B. K. Levitt, *FH/MFSK Performance in Multitone Jamming*, JPL Publication
  84-90, 1985, [NTRS](https://ntrs.nasa.gov/api/citations/19850015886/downloads/19850015886.pdf);
  journal version IEEE J. Sel. Areas Commun. 3(5), 627-643, 1985,
  [doi:10.1109/jsac.1985.1146253](https://doi.org/10.1109/jsac.1985.1146253).
- J. S. Lee Associates (L. E. Miller, R. H. French, J. S. Lee), *The
  Effectiveness of Random MFSK Frequency-Hopping ECCM Radios against Worst-Case
  Partial-Band Noise Jamming*, 1986, ADA172929,
  [machine-read text](https://archive.org/stream/DTIC_ADA172929/DTIC_ADA172929_djvu.txt).
  Figures not readable.
- A. J. Viterbi, *A Robust Ratio-Threshold Technique to Mitigate Tone and Partial
  Band Jamming in Coded Frequency Hopped Communication Links*, 1982, ADA123559,
  [machine-read text](https://archive.org/stream/DTIC_ADA123559/DTIC_ADA123559_djvu.txt);
  MILCOM version [doi:10.1109/milcom.1982.4805943](https://doi.org/10.1109/milcom.1982.4805943) (abstract).
- Theses under R. C. Robertson, Naval Postgraduate School: *The Effect of
  Rician Fading and Partial-Band Interference on Noise-Normalized Fast
  Frequency-Hopped MFSK Receivers*,
  [ADA282805](https://archive.org/stream/DTIC_ADA282805/DTIC_ADA282805_djvu.txt);
  *Performance of a Fast Frequency-Hopped Noncoherent MFSK Receiver With
  Ratio-Statistic Combining Over Rician Fading Channels With Partial-Band
  Interference*, [ADA247034](https://archive.org/stream/DTIC_ADA247034/DTIC_ADA247034_djvu.txt).
  Conclusions only.
- A. D. Spaulding, *Locally Optimum and Suboptimum Detector Performance in a
  Non-Gaussian Interference Environment*, NTIA Report 84-142, 1984,
  [NTIA](https://its.ntia.gov/publications/download/84-142_ocr.pdf); journal
  version 1985, [doi:10.1109/tcom.1985.1096334](https://doi.org/10.1109/tcom.1985.1096334).
- D. Middleton and A. D. Spaulding, *Optimum Reception in Non-Gaussian
  Electromagnetic Interference Environments: II*, NTIA Report 83-120, 1983,
  [NTIA](https://its.ntia.gov/publications/download/83-120_ocr.pdf). Sections 6.4,
  7.6 and 8.
- J. S. Lee Associates, *Ocean Surveillance Detection Studies, Part 1: Detection
  in Gaussian Mixture Noise*, 1985, ADA160931,
  [machine-read text](https://archive.org/stream/DTIC_ADA160931/DTIC_ADA160931_djvu.txt).
  Sections 1.1, 4.1, 4.3.
- D. Borio, H. Li, P. Closas, *Huber's Non-Linearity for GNSS Interference
  Mitigation*, Sensors 18(7), 2217, 2018,
  [doi:10.3390/s18072217](https://doi.org/10.3390/s18072217).
- H. Rohling, *Radar CFAR Thresholding in Clutter and Multiple Target Situations*,
  IEEE Trans. AES-19(4), 608-621, 1983,
  [doi:10.1109/taes.1983.309350](https://doi.org/10.1109/taes.1983.309350).
- *The Variably Trimmed Mean CFAR Detector for Nonhomogeneous Background*,
  RADC-TR-90-27, [ADA222801](https://archive.org/stream/DTIC_ADA222801/DTIC_ADA222801_djvu.txt),
  skimmed.
- J. Hemerik, J. J. Goeman, *Exact testing with random permutations*, TEST 27(4),
  811-825, 2018 (online 2017), [arXiv:1411.7565](https://arxiv.org/abs/1411.7565),
  [doi:10.1007/s11749-017-0571-1](https://doi.org/10.1007/s11749-017-0571-1).
- D. Donoho, J. Jin, *Higher criticism for detecting sparse heterogeneous
  mixtures*, Ann. Statist. 32(3), 962-994, 2004,
  [arXiv:math/0410072](https://arxiv.org/abs/math/0410072),
  [doi:10.1214/009053604000000265](https://doi.org/10.1214/009053604000000265).
- R. Tandra, *Spectrum Sharing by Cognitive Radios: Opportunities and Challenges*,
  UCB/EECS-2009-192, 2009,
  [Berkeley](https://www2.eecs.berkeley.edu/Pubs/TechRpts/2009/EECS-2009-192.pdf). Chapters 2, 3 in part.
- S. Kraut, L. L. Scharf, L. T. McWhorter, *Adaptive subspace detectors*, IEEE
  Trans. Signal Process. 49(1), 1-16, 2001,
  [doi:10.1109/78.890324](https://doi.org/10.1109/78.890324). Equations not
  readable in the copy.
- F. Amoroso, *Overcoming Hard Limiter Suppression*, Microwave Journal, February
  2003, [page](https://www.microwavejournal.com/articles/3596-overcoming-hard-limiter-suppression), in part.

**Abstract only**

- J. S. Lee, R. French, L. Miller, Part I, IEEE Trans. Commun. 32(6), 645-653, 1984,
  [doi:10.1109/tcom.1984.1096128](https://doi.org/10.1109/tcom.1984.1096128);
  J. S. Lee, L. Miller, Y. Kim, Part II, 32(12), 1243-1250, 1984,
  [doi:10.1109/tcom.1984.1096018](https://doi.org/10.1109/tcom.1984.1096018);
  L. Miller, J. S. Lee, A. Kadrichu, Part III, 34(7), 669-675, 1986,
  [doi:10.1109/tcom.1986.1096609](https://doi.org/10.1109/tcom.1986.1096609).
- P. J. Lee, normalised energy metric, IEEE Trans. Commun. 33(8), 869-877, 1985,
  [doi:10.1109/tcom.1985.1096396](https://doi.org/10.1109/tcom.1985.1096396)
  (registry gives the author as "Pil Lee").
- R. C. Robertson, T. T. Ha, self-normalisation, IEEE J. Sel. Areas Commun. 10(4),
  714-723, 1992, [doi:10.1109/49.136066](https://doi.org/10.1109/49.136066);
  noise normalisation, IEEE Trans. Commun. 40(2), 404-412, 1992,
  [doi:10.1109/26.129202](https://doi.org/10.1109/26.129202). R. C. Robertson,
  K. Y. Lee, JSAC 10(4), 731-741, 1992,
  [doi:10.1109/49.136068](https://doi.org/10.1109/49.136068).
- J. Bird, E. B. Felstead, JSAC 4(2), 216-233, 1986,
  [doi:10.1109/jsac.1986.1146317](https://doi.org/10.1109/jsac.1986.1146317).
- C. Jiang, J. Wang, IEEE Trans. Veh. Technol. 51(5), 1120-1127, 2002,
  [doi:10.1109/tvt.2002.800618](https://doi.org/10.1109/tvt.2002.800618).
- K. C. Teh, A. C. Kot, K. H. Li, IEEE Trans. Veh. Technol. 48(6), 1946-1953, 1999,
  [doi:10.1109/25.806787](https://doi.org/10.1109/25.806787).
- C. W. Baum, M. B. Pursley, IEEE Trans. Commun. 40(7), 1231-1238, 1992,
  [doi:10.1109/26.153368](https://doi.org/10.1109/26.153368).
- B. K. Levitt, *Strategies for FH/MFSK Signaling with Diversity in Worst-Case
  Partial-Band Noise*, JSAC 3(5), 622-626, 1985,
  [doi:10.1109/jsac.1985.1146252](https://doi.org/10.1109/jsac.1985.1146252).
- K. S. Vastola, IEEE Trans. Commun. 32(2), 134-139, 1984,
  [doi:10.1109/tcom.1984.1096037](https://doi.org/10.1109/tcom.1984.1096037).
- P. J. Huber, *A Robust Version of the Probability Ratio Test*, Ann. Math.
  Statist. 36(6), 1753-1758, 1965,
  [doi:10.1214/aoms/1177699803](https://doi.org/10.1214/aoms/1177699803).
- S. A. Kassam, H. V. Poor, Proc. IEEE 73(3), 433-481, 1985,
  [doi:10.1109/proc.1985.13167](https://doi.org/10.1109/proc.1985.13167).
- J. J. Jones, IEEE Trans. Inf. Theory 9(1), 34-42, 1963,
  [doi:10.1109/tit.1963.1057797](https://doi.org/10.1109/tit.1963.1057797).
- E. K. Al-Hussaini, F. M. Badran, L. F. Turner, IEEE Trans. AES-14(2), 242-250,
  1978, [doi:10.1109/taes.1978.308644](https://doi.org/10.1109/taes.1978.308644).
- V. G. Hansen, B. Olsen, IEEE Trans. AES-7(5), 942-950, 1971,
  [doi:10.1109/taes.1971.310335](https://doi.org/10.1109/taes.1971.310335).
- H. Chernoff, I. R. Savage, Ann. Math. Statist. 29(4), 972-994, 1958,
  [doi:10.1214/aoms/1177706436](https://doi.org/10.1214/aoms/1177706436).
  J. L. Hodges, E. L. Lehmann, 27(2), 324-335, 1956,
  [doi:10.1214/aoms/1177728261](https://doi.org/10.1214/aoms/1177728261).
- P. P. Gandhi, S. A. Kassam, IEEE Trans. AES 24(4), 427-445, 1988,
  [doi:10.1109/7.7185](https://doi.org/10.1109/7.7185). N. Levanon, 24(6),
  678-681, 1988, [doi:10.1109/7.18634](https://doi.org/10.1109/7.18634).
- R. Lugannani, S. O. Rice, Adv. Appl. Probab. 12(2), 475-490, 1980,
  [doi:10.2307/1426607](https://doi.org/10.2307/1426607).
- R. Tandra, A. Sahai, *SNR Walls for Signal Detection*, IEEE J. Sel. Topics
  Signal Process. 2(1), 4-17, 2008,
  [doi:10.1109/jstsp.2007.914879](https://doi.org/10.1109/jstsp.2007.914879).
- I. S. Reed, J. D. Mallett, L. E. Brennan, IEEE Trans. AES-10(6), 853-863, 1974,
  [doi:10.1109/taes.1974.307893](https://doi.org/10.1109/taes.1974.307893).
  F. C. Robey and others, 28(1), 208-216, 1992,
  [doi:10.1109/7.135446](https://doi.org/10.1109/7.135446).

**Second-hand**

- S. W. Houston, NAECON 1975, 51-58, and A. J. Viterbi, I. M. Jacobs, *Advances in
  Communication Systems* 4, 279-308, 1975: through Levitt.
- J. H. Miller, J. B. Thomas, IEEE Trans. Inf. Theory 18(2), 241-250, 1972,
  [doi:10.1109/tit.1972.1054787](https://doi.org/10.1109/tit.1972.1054787):
  through ADA160931.
- S. Moon, Y. Yoon, J. Joo, K. Lee, K. Kim, IEICE Trans. Commun. E86-B(4),
  1443-1447, 2003, [page](https://global.ieice.org/en_transactions/communications/10.1587/e86-b_4_1443/_p);
  and C. M. Keller, thesis, University of Illinois, 1985,
  [record](https://www.ideals.illinois.edu/items/69491): search-engine summaries
  of the abstracts only.

## 11 What this review does not establish

- Nothing here was measured on the modem or on a recording. The brief's
  description of the detector was used as given; the source code was not read.
- Which mechanism made the live decoder deaf. The plain-sum loss (section 5) and
  the rounding loss (5.5) are both sufficient in size; which one acts depends on
  what normalisation and formats the decoder already applies.
- The decibel gaps between the robust combining rules at the modem's operating
  point from published curves. The literature read uses 2 to 5 hops, strong tones
  and mostly small `M`. The gaps in tables A to C are derived here, from a model
  with independent cells.
- Performance with correlated looks, leakage, zero padding, fading, or a line
  that drifts across positions. (12) and (13) stay valid for these; the losses do
  not carry over unchanged.
- The behaviour of data-driven thresholds and estimated weights beyond the simple
  case in (11), in particular when the estimate itself is contaminated.
- That a combination of rules reaches the "cell state known" figures in practice.

## 12 Searches not run

Fourteen searches were run. Not searched: saddle-point approximations of
noncentral sums beyond Lugannani and Rice; trimmed-mean CFAR for long noncoherent
integration; sequential or tracking detection of sliding lines; generalised
likelihood ratio for a wanted tone in the presence of a steady line of unknown
amplitude and phase; joint row-and-column normalisation by name; robust quantiser
design for detection; Middleton's 1977 model papers; Hamdi and Stark by name
beyond registry queries (the registry query for Hamdi returned nothing relevant).

## 13 Sources named but not opened

- Houston 1975; Viterbi and Jacobs 1975; Trumpis (cited by Levitt).
- Keller and Pursley, Parts I (1987,
  [doi:10.1109/tcom.1987.1096711](https://doi.org/10.1109/tcom.1987.1096711)) and
  II (1989, [doi:10.1109/26.20082](https://doi.org/10.1109/26.20082)): abstracts
  seen; figures with the decibel comparisons not seen. Gong 1983: abstract seen.
- Spaulding and Middleton 1977, Part I,
  [doi:10.1109/tcom.1977.1093943](https://doi.org/10.1109/tcom.1977.1093943):
  abstract seen; results taken from the 1983 and 1984 reports.
- R. D. Martin, S. C. Schwartz, IEEE Trans. Inf. Theory 17(1), 50-56, 1971,
  [doi:10.1109/tit.1971.1054590](https://doi.org/10.1109/tit.1971.1054590);
  E. J. Kelly, IEEE Trans. AES-22(2), 115-127, 1986,
  [doi:10.1109/taes.1986.310745](https://doi.org/10.1109/taes.1986.310745):
  registry entries only.
- G. Li, thesis, University of Victoria, on maximum-likelihood and ratio-threshold
  combining under partial-band and multitone jamming
  ([record](https://dspace.library.uvic.ca/items/e4f6bfde-ebea-408a-954a-e4ad953f95c5)):
  the site was closed to outside readers until January 2027. **Probably the most useful
  unread source**, since it compares practical rules with the maximum-likelihood limit.
- Work of S. Ahmed, L.-L. Yang and L. Hanzo at Southampton on fast-hopping
  combining schemes, and papers on the Hong Kong repository: their servers refuse automated
  reading; not circumvented.

## 14 Contradictions and doubts

**Between sources**

1. *Is a tone worse than partial-band noise?* Levitt: much worse, growing with
   `M`, with a plain sum and ideal side information. Viterbi: nearly equal once
   a ratio threshold and coding are used. Both hold; the difference is the receiver.
2. *Do more hops help?* Not with the plain sum (Lee and others, Part I); yes with
   any bounded rule (Parts II and III), until noncoherent combining loss takes over.
3. *Is self-normalising immune?* Completely, according to Robertson and Ha for
   binary FSK with partial-band noise. No, in severe fading (same paper), at low
   thermal margin (Robertson and Lee), or with one jammed channel (Miller and
   others). Section 3.4 adds the steady line in every row.
4. *Envelope or energy?* ADA247034 finds the envelope better than the square for
   three or four hops with ratio statistics and strong signals. For weak signals
   in clean noise, energy is optimum and the envelope loses 0.19 dB (table A).
   With interference, the envelope is the more cautious of the two.
5. *Best rank for the order statistic:* 3/4 (Rohling's advice), 7/8 (his minimum
   loss), 4/5 (Purdue lecture notes). The optimum is flat; the choice is set by
   how many interferers must be tolerated.
6. *Limiter nearly optimum or not?* Nearly, for Class B noise; not always, for
   Class A. The 1984 report leaves the Class A finite-sample case open.

**With the brief**

7. The brief says that anything making the null heavy-tailed raises false
   alarms or the cutoff. With keyed positions the first can be excluded exactly
   (6.3). The cost then falls entirely on the cutoff, that is, on sensitivity.
8. The brief lists scaling each look to unit total power as a harm, since it
   lowers the gain on the wanted tone. For a *steady* interferer a gain common to all
   looks changes nothing by itself in exact arithmetic (3.4). For an *intermittent* one, it is
   protective, because jammed looks are weighted down. The harm is real only with
   coarse numbers, or when the interferer is so intermittent that it takes good looks with it.
9. The brief's inference that low precision cannot be the whole explanation is
   supported: exact arithmetic alone gives losses of 10 to 17 dB for lines of 19
   to 25 dB per cell.

**About this review's own material**

10. The formulas assume a uniform schedule over all `M` positions and independent
    cells. Table I is one simulated matrix.
11. Class A and B figures were read from machine-read text of plotted curves used
    in a worked example; they are the report's own readings.
12. "Best" thresholds in table B are optimised for each row with the density
    known, on a grid ending at 9.8. A real receiver would lose somewhat more.

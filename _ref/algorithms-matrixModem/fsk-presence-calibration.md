# Comparing FSK scores and deciding when a message ends

The FSK draft's proposed false-presence target concerns **one complete public block decision**. A search of 1,024 messages, several window lengths and several alignments still yields one decision. A block carrying the wanted signal can produce a miss, an accepted wrong payload, or a correct payload. All three outcomes matter. A detector can have the requested false-presence rate and almost always miss a class of valid signals. The finite example below shows how a seemingly harmless comparison in the receiver does exactly this. The [original proposal](../../_appraisal/matrixModem-FSK.md), [earlier receiver review](Sol-6.2/receiver-and-evaluation-review.md) and [reproducible calculations](../../_appraisal/algorithms-matrixModem/presence-calibration/README.md) give the context.

## How often an operator sees a false word

For a short message that a person will read, the design now uses a provisional target of **10⁻⁴ raw false admissions per quiet public block**. The choice corresponds to roughly one raw indication per day of continuous quiet monitoring on the 10.24 s test calendar. An unattended file or a sequence ending on two quiet slots receives no benefit from a person recognizing an implausible value after decoding. Retain outcomes for the actual consumer of the message. The original brief distinguishes operator display from saving the received data. [Operating brief](../../_appraisal/matrixModem.md)

| Assumed actual probability per quiet block | False blocks per quiet day at 10.24 s | False blocks per quiet day at 655.36 s |
|---:|---:|---:|
| 10⁻⁶ (original sizing reference) | 0.00844 | 0.000132 |
| 10⁻⁴ (attended design target) | 0.844 | 0.0132 |
| 10⁻³ | 8.44 | 0.132 |
| 10⁻² (earlier detector experiment) | 84.4 | 1.32 |

The entries are long-run expected counts for one continuously monitored calendar. Sum the individual false probabilities across actual quiet decisions, including separately displayed calendars. This expectation holds even if false decisions cluster. A search over several templates producing a single decision is already included in the per-block rate. For an expected budget of one raw false block in a listening period with N quiet decisions, a common rate of 1/N meets the budget. Correlation, grouping and the configured two-quiet close determine how many distinct messages appear. With independent quiet decisions of false probability α, a false indication in either of the first two slots after transmission stops delays closure beyond those slots with probability 1−(1−α)². At 10⁻⁴ this is about 0.020%. Record actual false starts and delays on sequences containing interference and fades.

Ten bits help an operator when only a few values make sense in context. If a noise winner is uniform over the 1,024 values **conditional on admission**, a predefined plausible set of V values is hit with probability V/1,024. Sixteen plausible values give one plausible false word per 64 false admissions on average. If every value is a legitimate reading or identifier in the current context, every false word passes that check. The modem specifies no such vocabulary or semantic rejection step. This calculation describes accidental matches to a fixed set.

For example, suppose both one-bit values are meaningful, and a false admission occurs on 10⁻⁶ of quiet one-bit blocks. Under the uniform ten-bit model, a hundredfold relaxation to 10⁻⁴ gives at most the same probability of a plausible false indication per quiet block when ten or fewer ten-bit words fit the context. With eight plausible values that probability is 7.81 × 10⁻⁷. With sixteen it is 1.56 × 10⁻⁶. Compare listening times separately if the block durations differ.

Operator recognition remains unmeasured on the modem. In a laboratory alarm study, the ability to cross-check an indication and the operator's concurrent workload affected responses. A later shape-matching experiment found that the type of error an automated aid made, a false alarm or a miss, had no detectable effect on participants' perceptions of the aid. These tasks measured different outcomes. For this modem the pertinent observation is whether the reader accepts a false word or dismisses a real one in context. [Manzey, Gérard and Wiczorek (2014)](https://pubmed.ncbi.nlm.nih.gov/25224606/) · [Guzman-Bonilla and Patton (2024)](https://doi.org/10.1177/10711813241275093)

At one key and ordinal, write M for the ten-bit keystream mask and W for the winning ciphertext. Decryption displays W XOR M. The chance of membership in a plausible set is the sum of the conditional winner probabilities on the corresponding masked set. A fixed mask preserves both uniformity and any bias in the winners. For a valid transmission decoded with bit-error mask E, the output is the intended plaintext XOR E, so even one changed bit can turn a valid number into another plausible one. This reasoning also applies to the public zero-key schedule. The native trials exercise post-encryption word labels. They measure raw decisions and wrong payloads. Operator recognition, displayed-message grouping and the distribution of admitted wrong-schedule traffic require their own observations. [Specified keystream](Opus-5.5/09-keys-schedules-spectrum-and-stream-contract.md) · [NIST SP 800-38A, Appendix D](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication800-38a.pdf)

The threshold choice also changes the one-bit comparison. At 400 nuisance hypotheses per word and a 0.001 miss probability for the true template, moving from 10⁻⁶ to 10⁻⁴ reduces the ten-bit weak-tone model's required unrounded airtime by 13.3%. If one bit keeps the stricter target and ten bits get the relaxed target, ten bits need only 1.059 times the one-bit airtime. If both get the relaxed target, the ratio is 1.275. The different-target curves cross when the ten-bit allowance is 512 times the one-bit allowance, because the model searches 1,024 versus two values and splits each block's allowance equally among its templates. Winning the payload search is a separate event. Once the transmitter has scheduled a fixed block, changing only the receive threshold saves no airtime. Compare correct weak-word recoveries and wrong winners on the same received samples. The older 10⁻⁶ counterexamples and sizing results below retain their original error criterion. [Selectable-budget calculation](../../_appraisal/algorithms-matrixModem/fsk-lattice/results/admission_tradeoff.md) · [Paired receiver comparison](../../_appraisal/algorithms-matrixModem/block-reception/README.md#false-admission-budgets-for-a-human-read-word)

The bounded sample receiver trained two cutoffs on 19,999 thermal-noise blocks, freezing the largest per-tone and coherent scores. Their strict-exceedance probabilities sum to at most 10⁻⁴ averaged over exchangeable training and test draws. On 30,000 independently generated quiet blocks, one crossed the per-tone cutoff and none crossed the coherent cutoff. The frozen joint rate was estimated at 3.33 × 10⁻⁵, with an exact one-sided 95% upper bound of 1.58 × 10⁻⁴. This misses the prespecified confidence endpoint. At the diagnostic 1% setting, 287 of the same 30,000 blocks were admitted. On fresh signal blocks at 20 Hz and 22 dB, the two settings recovered 46 and 94 of 120 words respectively. At 20 Hz and 18 dB, moving to 1% gained two correct words and two wrong ones. In a separate wrong-schedule control at 36 dB, the thresholds admitted zero and six of 160 blocks respectively. These experiments isolate the cost of changing the receiver threshold at fixed airtime and show why the thermal-noise rate alone cannot predict how many misleading words an operator sees. [Native protocol, counts and uncertainty](../../_appraisal/algorithms-matrixModem/block-reception/README.md#one-false-admission-per-ten-thousand-quiet-blocks)

## One calibrated threshold can still disable the per-tone fallback

Consider one fixed message and alignment in complex AWGN. Write the selected tone measurements as independent `z_i ~ CN(μ_i,1)`, so unit-mean exponential power is the null. Over 64 tones compare the whole-window energy `C = |Σ z_i|²` and the per-tone energy `D = Σ |z_i|²`. Both null means are 64. Their shapes differ strongly. Under the null, `C/64` is unit exponential and `D` is unit-scale Gamma with shape 64. Both statistics use the same observations.

For a common raw threshold on `max(C,D)` at family false-alarm probability ≤10⁻⁶, the whole-window tail alone requires a threshold of at least 884.19. Now give successive tones alternating received means +1 and −1, after the known transmit phase has been removed. This is a constructed received phase sequence with unit energy per tone. The coherent sum cancels exactly. The tail of C is unchanged, and D has mean 128. Its moment generating function gives `Pr(D ≥ t) ≤ exp(−t/2 + 64 ln 2 + 64)` at this energy. The resulting bound on detection probability for the raw maximum is **10⁻⁶ + 1.15 × 10⁻¹⁴⁵** (rounded). An accurately estimated common raw threshold would reproduce the failure.

Allocate 5 × 10⁻⁷ to each branch and use its own null quantile. The threshold for D becomes 111.03. Its noncentral Gamma tail, evaluated by a Poisson mixture, gives **at least 89.32% detection** for the union of the same two branches. The sum of the branch budgets bounds the family false-alarm probability for any dependence between them. This comparison establishes a failure mechanism with one template, two unquantized rungs and known noise scale. It gives no operating sensitivity for a searched modem. The [earlier ladder simulation](../../_appraisal/algorithms-matrixModem/sub9-fsk-rate/coherent_block_mc.cpp) already ranks rungs using a Gamma survival probability for their winning message. It measures message selection with signal present and supplies no calibration of the maximum across messages on absent blocks.

For a general ladder, identical independent complex noise and equal windows of length L give `S/L ~ Gamma(number of windows,1)` per fixed template. Shared bins, estimated scale, erased samples, quantization, tapering, unequal lengths and colored residuals change this law. The sample receiver reserves half the block error budget for each searched family, admits a word when either maximum strictly exceeds its own cutoff and gives an admitted per-tone word priority if the families disagree. A wrong per-tone winner can therefore displace a correct coherent one. The separate per-tone cutoff can also exclude a correct word accepted when that family had the entire budget. Another design could transform the complete family maxima to comparable tail scores and calibrate their joint maximum. Its winner rule and its recovery under disagreement would require a fresh comparison on the same signals. [Measured branch allocation and selection rule](../../_appraisal/algorithms-matrixModem/block-reception/README.md#coherent-branch-and-protected-per-tone-fallback)

Two other claims in the proposal depended on the type of score. If an additive per-tone score lies in [0,b], replacing one term changes a fixed-template sum by at most b. If each complex bin is bounded in magnitude by b, adding one aligned bin to N−1 aligned bins changes their squared coherent sum by (2N−1)b². Preprocessing that refits common scale or masks can also change other terms. Adding a new observation can only improve the optimum *achievable* risk under a known joint model with the option to ignore it. A prescribed mismatched or equally weighted score has no such guarantee.

## Noise reference and wrong-key calibration

In the idealized single-bin power test, a known mean of one gives threshold `t = −ln(10⁻⁶)`. If the receiver substitutes the median of n nearby independent exponential powers divided by ln 2 for that mean, the threshold itself is random. For odd n and order k = (n+1)/2, the false-alarm probability is the Laplace transform of that order statistic. Independence of exponential order-statistic spacings gives

```text
Pr(test power > t × median / ln 2) = ∏[j=n−k+1…n] j/(j + t/(r ln 2)),
```

where r is the mean test-bin power divided by the mean reference-bin power. Some closed-form examples follow.

| Independent reference bins | Matched power, r = 1 | Test bin 3.01 dB hotter, r = 2 |
| ---: | ---: | ---: |
| 31 | 4.297 × 10⁻⁵ | 2.965 × 10⁻³ |
| 63 | 9.798 × 10⁻⁶ | 1.840 × 10⁻³ |

These are single-bin calculations using raw independent references. They establish why an operational calibration must include the actual quantile, placement, guard bins, clipping, dependence and filter state. A local scale estimate is still useful. Calibrating the complete statistic on a matched distribution incorporates its randomness.

Use distinct null controls for physically quiet thermal noise, blank intervals with structured interference, and actual wrong-key/wrong-ordinal transmissions at specified powers. A mismatched position in an ideal P-position example coincides with an independent transmitting position with probability 1/P. If the transmitted energy in its bin is E, the mean wrong-template bin energy before conditioning is 1 + E/P, even when thermal noise has mean one. A strong wrong-key transmission therefore need not produce the thermal null. With multiple messages, maximizing over them also favors accidental matches. Reusing a physical observation with several decoy schedules can probe this conditional behavior at low cost.

If the wanted and D decoy **whole-block scores** are exchangeable under a declared null, a conservative upper-tail rank p-value is `(1 + number of decoys at least as large as wanted)/(D + 1)`. Counting ties matters with discrete scores. The smallest nonrandomized value is 1/(D+1). Resolving 10⁻⁶ by this particular rule requires at least 999,999 decoys. That number is a resolution calculation, not a requirement to run a million decodes per block. An ensemble with a uniformly random address can justify a different statement than a fixed published address on one interference pattern. Shared observations do not by themselves invalidate a rank test, and do not confer exchangeability under each operational null. Hemerik and Goeman give the invariance conditions behind exact random permutation tests. Bates et al. distinguish marginal rank validity from guarantees conditional on calibration data. Gibbs, Cherian and Candès show how stronger conditional coverage for specified groups needs additional structure. Their settings explain the limits of a rank argument here. None supplies a modem-specific null. [Hemerik and Goeman (2018)](https://doi.org/10.1007/s11749-017-0571-1) · [Bates et al. (2023)](https://arxiv.org/abs/2104.08279) · [Gibbs et al. (2025)](https://arxiv.org/abs/2305.12616).

One affordable route is to derive conservative family bounds for a stated noise model, then exercise a relaxed, measurable false rate on held-out complete receiver episodes through all admission and selection steps. Exact marginal bounds with a union budget do not require independent hypotheses. They do require valid single-attempt tails after every data-dependent operation. Model-based numbers should carry their noise law. For comparison, zero exceedances of a *frozen* threshold in n independent, identically distributed null blocks gives a one-sided 95% binomial upper bound of `1−0.05^(1/n)`. A zero-event demonstration needs 29,956 independent quiet blocks at 10⁻⁴ or 2,995,731 at 10⁻⁶. Reuse the frozen threshold on independent new blocks. Multiple keys, overlapping alignments and scores from the same received episode do not multiply the number of independent operating episodes. The count explains the value of proving what is tractable and reporting the attainable holdout bound. [Prior episode-level validation guidance](../highFidelity-triple_Robust_Modem/Fable-5.2/86-statistics-and-calculation-checks.md).

## Coherent opening verification

**Theoretical white-IQ calculation.** Fix the UTC template, onset, affine
correction, carrier, word and dyadic window before observing noise. Assume
independent, zero-mean circular Gaussian samples, white within each
nonoverlapping rectangular cell. The scale may differ between cells.
The selected complex FFT coefficient and its orthogonal references are
independent before common normalization. The two-times oversampled FFT
contributes only every second bin at the same carrier offset. Exclude the
selected bin from the references. For nonzero clock error use disjoint raw
apertures and a unit-modulus rotation fixed by the template. Interpolating
the noise would not preserve the independence assumption.

Let X be the selected power. Order the other m powers and cap each at
the kth smallest, k = floor(7m/8). This limits the influence of a few
strong unrelated bins. Write S for the sum after capping. In units of
the actual mean power, exponential order-statistic spacing j has rate
m − j + 1. [The spacings are independent](https://www.stat.purdue.edu/~dasgupta/orderstats.pdf#page=12).
Each spacing through j = k
appears exactly m − j + 1 times in S, so S has the Gamma(k,1) law.
Independence of X gives P(X/S ≥ r) = (1 + r)⁻ᵏ by the gamma Laplace
transform. Thus q = k log(1 + X/S) has the unit exponential law. The
selected phase remains uniform and independent of q. Compare the
single-order-statistic calculation above and the background in
[Rohling, 1983](https://ece.iisc.ac.in/~cmurthy/E1_244/Slides/Rohling.pdf#page=9).

To limit the influence of a single interferer, set
`q' = −log(exp(−8) + (1 − exp(−8)) exp(−q))`.
The new phasor has the keyed, carrier-corrected phase and magnitude
√q′. This is exactly a unit circular Gaussian conditioned on power
below eight under the model. Simply clipping at eight would create an
atom there. Sum the phasors within each of g disjoint groups, including
any partial last group. T is the sum of their squared magnitudes divided
by the individual group lengths. Before conditioning, T is Gamma(g,1).
For N tones the probability of all caps holding is (1 − exp(−8))ᴺ.
Consequently the conditioned upper tail is bounded by

```text
min(1, exp(−T) × Σ[j=0…g−1] T^j/j! / (1 − exp(−8))^N).
```

Compare its negative log with the log of the full public trial count
over the longer of one day and 10,000 word durations, charging the
coherent branch its share. This union bound requires no independence
between overlapping hypotheses. Checking the selected winners only is
safe for this upper bound because they are a subset of the charged
templates. The code uses the trivial bound one when T ≤ g. The
[paired calculation](../../_appraisal/algorithms-matrixModem/coherent-openings/README.md)
estimates the full-window contribution at the center carrier and nominal
clock using the native scorer.

These assumptions are stronger than mere absence of a wanted signal.
Passband ripple, persistent emissions, clipping, noncircular noise,
overlapping apertures and other forms of correlation can change the
tail. The calculation is for exact arithmetic. It does not bound a
particular sound card or an active wrong-key signal.

### Conditional check under strong interference

A high-power unrelated FSK signal can contribute a few direct matches
and many correlated sidelobes. The noise calculation alone need not
describe their sum. The supplementary check conditions on the entire
measured spectrum for each tone, including the selected bin. This follows
the normalization principle in [Koning, Measuring Evidence against
Exchangeability and Group Invariance with E-values](https://arxiv.org/abs/2310.01153).
[Chen and Wang's FFH/MFSK analysis](https://hub.hku.hk/handle/10722/42925)
also motivates limiting the influence of concentrated interference. Its
error calculations concern a different detector.

Fix a public onset, address, coded word, carrier, affine correction and
window length. Assume the unrelated capture is independent of the receive
key and that each physical tone has an independent uniform placement among
its P allowed positions and an independent uniform quarter turn. The
[schedule](../../src/matrix/modem.cpp) uses separate streams for these
choices. Use the common projected row even on clock trials. A projection
rotated specifically for the selected position could leak that choice
into the conditioning data.

For each row compute the capped sum S and order k above with **all P**
powers. Apply the same bounded-power transform to every coefficient,
keeping its phase. Call a bin loud when its power exceeds 32 S/k. Use
the conditional check if at least one eighth of rows contain a loud bin
or if the [concentration condition](#asynchronous-tone-transitions) below
holds. Both triggers depend on the spectra alone. Use two versions of the row z,
one retaining the bounded phasors and one setting loud phasors to zero.
For trial charge C in natural logs and N tones, fix λ = 2√(C/N).
For each of 16 equally spaced directions d around the circle compute

```text
w(z,d) = exp(λ Re(z exp(−i d)))
R(t,d) = w(z[t,selected] × undo_phase,d)
         / mean_{p=1…P,q=0…3} w(z[t,p] × i^q,d)
E(model) = product_{disjoint windows G} mean_d product_{t in G} R(t,d)
E = (E(bounded) + E(blanked)) / 2
```

The denominator includes the blanked positions with weight one. The
deterministic half-bin phase reversal just permutes the four rotations.
Each ratio has conditional mean one, which the disjoint products and
fixed averages preserve. Markov's inequality gives
`Pr(log E > C | spectra) ≤ exp(−C)` for this fixed hypothesis. The
existing trial charge covers the candidate menu. Picking the best angle
or model for free would invalidate the argument. The check applies only
to a coherent finalist already passing the white-noise rule and meeting
one of the spectral triggers. No independence between these two checks
is assumed. The conditional bound does not cover openings with neither
trigger active, a specific fixed key against arbitrary traffic,
or deliberate use of the receiver's key.

### Asynchronous tone transitions

An FFT aperture that straddles an unrelated FSK transition can contain
two partial tones and substantial sidelobes. Both peaks can fall below
the loud-bin threshold because the sidelobes also raise S. Asynchronous
partial hits also occur in [Tan and Shea's slow FHSS analysis](https://citeseerx.ist.psu.edu/document?doi=0492e7f7688ae0b19c253736001b110e10561b65&repid=rep1&type=pdf).
Their binary FSK detector and its performance figures do not calibrate
this receiver.

On grids with P ≥ 32, count a row if the strongest ⌈P/8⌉ powers together
exceed 70% of total **uncapped** power. Require at least three quarters
of rows to meet this condition. The scale calculation already partitions
these powers. Including the selected bin in the total and in the same
ranking as all other bins keeps the trigger invariant under relabeling.
It only activates the conditional check. It never admits a word.

For a fixed row of 32 independent circular white Gaussian coefficients
the normalized powers are uniform on the simplex. The share of a fixed
four-bin subset is Beta(4,28) by independence of the two gamma sums.
A union bound over subsets gives
`choose(32,4) × sum(j=0…3) choose(31,j) 0.7^j 0.3^(31−j) ≈ 1.33e−7`.
This is a reference for how selective the trigger is in white noise.
It is neither the probability for an already selected finalist nor a
bound on admissions under interference. The cutoff is empirical. The
[matched controls](../../_appraisal/algorithms-matrixModem/coherent-openings/README.md#asynchronous-overlap)
also show why a more permissive trigger can damage reception.

## Two consecutive quiet decisions

Continue the public calendar and decide each observed slot. Confirm completion only after two consecutive physically scored absences. Erasure, missing input and resource exhaustion supply no evidence of physical quiet. Test resumed transmission after an interior fade and continue through the channel and receiver filter tails after the final payload. Score exact payload and completion by a stated horizon. A deep enough fade of a still-transmitting source really can yield receiver observations indistinguishable from quiet. [Physical-completion contract](../../docs/robust-manual-capacity.md#physical-completion-and-security).

For stationary missed active blocks with marginal rate p and conditional persistence `q = Pr(next miss | miss)`, a particular adjacent pair is missed with probability pq. At p = 10⁻³ and q = 0.5 the pair rate is 5 × 10⁻⁴. Independent misses with the same marginal rate give 10⁻⁶. The finite calculation also evaluates a stationary two-state Markov example across 100 continuously active blocks. The probability of any adjacent missed pair is 2.47% for q = 0.5 versus 0.00989% for independent misses. The illustrated q values describe constructed persistence, without a claim of measured ionospheric statistics. Hold out whole channel histories when testing premature completion. Report false presence on genuinely absent slots, failure to detect an active slot, accepted wrong payload, false end during a source message, and delayed or missing end after the source stops.

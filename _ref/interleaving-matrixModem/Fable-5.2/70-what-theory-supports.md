# What theory supports about the margin target, and what it does not

26 December 2026 · topic note of the interleaving research pass · synthesis of two evidence reviews and the pass's calculations, with no new web research · theoretical only: idealised models, no modem code read or changed, nothing measured on the air

Built from the [coding-theory review][ct] (CT) and the [noncoherent-detection review][nc] (NC), each read in full with its script output ([CT output][ct-out], [NC output][nc-out]), and from the [calculations][calc] (CALC) with their outputs. One statement about the present width rule, in section 4, is taken from the [repository review][rc] (RC). The note was corrected on 26 December 2026 against an [independent audit][audit] and against CALC as revised that day in its sections 2, 3 and 4.3. The question and the modem facts are in the [research brief][brief], as corrected by the [synthesis brief][synth]. Possible implementations are in [note 90](90-possible-implementations.md); this note proposes none.

The operator's target is that a margin of `M` dB should cover any loss that leaves `10^(−M/10)` of the signal: with 3 dB, any half of the message. **For a receiver that adds raw tone energies with equal weight, the exchange is exact for one word, and the receiver does not need to know what was lost** `[derived]`. **It is exact only under conditions** ([CALC §1.2][calc-12], [§5][calc-5]; section 2.2): nothing is normalised or clipped; the noise is steady, equal in every tone and of known level; the loss is constant over each interval the receiver integrates coherently before it takes an energy; timing and frequency are already known; and enough tones survive to tell the candidate words apart. The last condition limits large margins: a word of 96 tones that loses 95 % keeps five tones, and the exchange is then no longer exact (section 2.3). This is an elementary result worked out in this pass from a standard property of the detector's statistics and checked by simulation; no source opened in this pass states it for a lost signal.

**The rule holds for one word decision at a time, so a message meets the target only if every word receives the same share of what arrives** `[derived]` ([NC §4.5][nc-45]; [CALC §2][calc-2]). **A word whose tones lie in only part of the message is destroyed by a loss covering that part, whatever the margin** `[proven]` (B1, [CT §9.2][ct-92]). "Any half" therefore has three meanings that must not be merged. It is exact for the energy sum, under the conditions above, when every word's share equals the message's. It holds in probability over a key (a secret the two ends share, which sets where tones are placed), at a cost in the worst word's share, when the loss does not depend on the key: so that every word of a message of 2 to 130 words keeps its share with probability 0.999 over the key, 0.3 to 0.6 dB of extra margin is needed for words of 1,280 tones and 1.1 to 2.5 dB for words of 96 tones at a loss of half `[derived]` (A4). Those figures are for a placement drawn uniformly at random over the whole message against any fixed loss; a striped layout has the same fluctuation against a loss scattered at the scale of single tones and removes it against one contiguous loss that is long against a stripe. It is literal for every pattern only for a code across words.

Spreading is not free in whole tones. For words of 96 tones of 1.28 s under a periodic on/off fade, words striped together need more margin than unstriped words under every gate calculated, 0.2 to 1.8 dB more in the present groups of seven and 0.2 to 1.1 dB more in a whole-message layout; with 1,280 tones of 16 ms the layouts are within 0.2 dB; and striping still wins against a loss as long as a word `[derived]`, in tone counts and not decoding probabilities ([CALC §2][calc-2], layout Table E; section 5.3). **A code across words guarantees against the loss of whole words whose positions are known, but it spends margin before any loss occurs: with a hard decision on each word and a 13 dB budget, the least favourable pattern defeats it after removing 60 % of the energy, where an ideal even spreading of the same budget tolerates 95 % in energy terms** `[derived]` (C2).

Seven limits are set out in section 7, and they are not of equal standing. Three are theorems: a least energy per bit `[proven]`, recalled and second-hand (D1); no fixed-rate one-way code has zero outage when the channel can be bad for the whole transmission `[proven]`, opened (D4); and no code survives more lost blocks than the blockwise Singleton bound allows `[proven]`, proof read (D3). Two are derived in this pass for one detector `[derived]`: for a receiver that adds energies without knowing the loss, a loss that leaves less than `10^(−M/10)` of the message acts as a uniform attenuation beyond the margin, and no layout or code can exceed that limit with that detector and margin, though a receiver that knows the loss covers more (D2; section 3.1); and a loss inside a coherently integrated interval costs twice in decibels (D7). Two rest on review inferences `[review inference]`: a receiver that ends a message on quiet cannot tell a fade from the end of the transmission while the signal is absent, which is a property of that completion rule and not of every code (D6); and no code over the message helps a receiver that cannot find it, where only the energy price of unknown timing is a theorem, read as an abstract (D5). Apart from all this, and unchanged by interleaving, the energy-summing word model needs 10.4 to 18.6 dB more energy per bit than the Shannon limit, the least energy per bit at which any code can be reliable `[derived]`.

## 1. How to read the figures

- **Labels** are the sources' own and cover the figures before them in a sentence, bullet or table cell: `[proven]` (a theorem), `[bound]` (a limit that need not be attained, or an attainable rate that need not be the best), `[derived]` (arithmetic from a stated model), `[simulated]` (Monte Carlo), `[documentation]`, `[measured]`, `[review inference]` (a reading that can be wrong). CALC labels every one of its figures `[derived]`, its Monte Carlo checks included. *Derived here* marks arithmetic done in this note, with the sum shown. Where two sources label one statement differently, this note uses the weaker label and names the other.
- **How a statement was read** follows the label, because a theorem is worth only as much as the reading of it:
  - *proof read*: the theorem and its proof or proof outline were read in the opened source;
  - *opened*: the passage that states the result was read in the source's text;
  - *abstract only* or *second-hand*: an abstract or index record was read, or another opened source reports the result;
  - *recalled*: stated from a reviewer's memory of a standard result and not verified in this pass;
  - *this pass*: a proposition, calculation or simulation made for this pass, in CALC or in a review's script. It is not a result of the literature.
- **Citations** give the source and section, for example ([CT §4.3][ct-43]). CT numbers its conclusions A1 to A5, B1 to B4, C1 to C6 and D1 to D7 ([CT §9][ct-9]); this note uses those tags. "CT Table" means a table of the CT script output (A to I), "NC Part" a part of the NC script output (A to H), "CALC Table" a table of the CALC outputs (1 to 5 for the energy rule, "layout" A to E for retained energy). External sources are linked once, with the address the review gives.
- **Losses are measured by the share of energy removed.** Four reference losses recur: half (3.01 dB), three quarters (6.02 dB), nine tenths (10 dB) and 95 % (13.01 dB). The margins 3 dB and 13 dB recur because they are the planner's default and the satellite panel's default ([synthesis brief, correction 5][synth]). This note does not grade paths as moderate, severe or worst and has no durations of its own; those are in the notes on the phenomenon, and section 11 sets them against the layout.
- **Everything here is theoretical.** No figure is a decoding probability of the modem's receiver.

| Term | Meaning in this note |
|---|---|
| Word, tone | Ten message bits coded as one unit and scored against all 1,024 candidate words; one frequency held for one tone duration. A word has `N` tones |
| Energy summation | Scoring a candidate word by adding, with equal weight, the measured energies of the tone positions it names. Also called square-law or noncoherent combining. *Coherent* combining adds amplitudes in phase before an energy is taken |
| Noncentrality | The one parameter of the sum's probability law (noncentral chi-square) that carries the signal: twice the total signal energy that arrived, over the noise density |
| Margin | `M` dB of energy beyond what the receiver needs with nothing lost; `m = 10^(M/10)` is the same margin as a ratio (3.01 dB is 2, 13 dB is 20) |
| Retained share | `f`, the share of the transmitted energy that arrived; `p = 1 − f` is the share lost |
| Energy rule | Success whenever `f >= 1/m`. It is the operator's target written as a test |
| Shortfall | The decibels by which the worst word's retained share falls below the share the whole message kept |
| Span | The stretch of the transmission over which the tones that carry one word are spread |
| Block | A stretch of the transmission that shares one fate: one gain, or lost together |
| Group, stripe | The words whose tones are interleaved together; one run of tone slots holding one tone of each word of the group |
| Erasure | A lost symbol. *Flagged*: the receiver is told which. *Unflagged*: the symbol is replaced by noise at the usual level and the receiver is not told. A weak-signal receiver faces unflagged loss unless it can estimate the loss |
| Maximum-distance-separable code | A code of `n` symbols carrying `k`, from which any `k` received symbols at known positions recover the message. Reed-Solomon codes are the standard example. Its rate is `r = k/n` |
| Outage | The event that the channel, as it turned out for this transmission, cannot support the rate of the code. No decoder recovers the message then |
| Label of a word | One of the 32 code symbols of a word on the compact coded waveforms: a small set of keyed equations of the ten message bits (five for 32 tone positions, six for 64), carried by one tone. Each label is sent `L` times, so a word has `N = 32 L` tones (section 2.3). It is not an evidence label, which stands in square brackets |
| Keyed | Set by a secret key that the two ends share and that whatever causes a loss does not know |
| M-ary frequency-shift keying | Signalling in which each tone is sent at one of several frequency positions. The "M" of the customary name stands for the number of positions, which this note writes `P`; it is not the margin `M` |
| Admission threshold | The score that the best candidate word must exceed before the receiver accepts it. CALC sets it so that a word slot holding only noise is admitted with probability 10⁻⁴, which its output calls "quiet false admission per block"; that "block" is one word slot, not the block defined above |
| Union bound; semi-analytic | *Union bound*: the probability that any of several events occurs is at most the sum of their probabilities. *Semi-analytic*: computed from the probability law of the scores under stated simplifications, not by counting random trials |
| Hypergeometric, binomial | The laws of the number of a word's tones that survive when its slots are drawn without replacement from all slots of the message (hypergeometric) or independently, one in each stripe (binomial) |
| Shannon limit | The least received energy per information bit, over the noise density, at which any code can be reliable: `ln 2`, that is −1.59 dB (section 7) |
| Nat | A unit of information: one nat is `1/ln 2`, about 1.44, bits |
| Look; periodic gate | A *look* is one short energy measurement inside a tone; a tone may hold one or many. A *periodic gate* is a model loss in which the signal is off for a fixed part of every period |

## 2. Is a decibel of margin a decibel of lost energy?

**Yes, exactly, for one detector and under stated conditions: equal-weight summation of raw tone energies over one word, with nothing normalised or clipped, in noise that is steady, equal in every tone and of known level, with the loss constant over each interval the receiver integrates coherently, with timing and frequency already known, and with enough surviving tones to tell the candidate words apart (section 2.2, conditions 1 to 6). For it, losing any half of a word's tones and receiving every tone 3.01 dB weaker are the same event, and the receiver needs no knowledge of the loss.** The exchange changes, or is not shown, when the receiver integrates coherently across the loss, when few tones survive, when a high-rate code works on strong symbols, when the noise is not steady, when the scorer is not a plain sum, and when timing is unknown.

### 2.1 The statement and how it was established

Take one word of `N` tones. In the position the true word names for tone `i`, the receiver measures the energy `E_i = |sqrt(a_i g) + n_i|²`. Here `g` is the signal-to-noise ratio of one tone with nothing lost, `a_i` between 0 and 1 is the share of that tone's power that arrived (0 for a lost tone), and `n_i` is complex Gaussian noise of unit variance. The receiver adds the `N` energies with equal weight and knows nothing of the `a_i`.

Twice that sum is noncentral chi-square with `2N` degrees of freedom and noncentrality `2 g Σ a_i` `[proven]`, a standard property; the channel model behind it was read in [Bar-David and Butman (1973)][src-bdb], opened ([NC §2.1][nc-21]). The true word's score therefore depends on the pattern of loss only through `Λ = g Σ a_i`, the total signal energy that arrived over the noise density. A wrong word that names other positions reads noise. So the probability of failure is the same for every pattern with the same `Λ`, and, under the conditions of section 2.2, a margin of `M` dB covers every pattern that leaves `10^(−M/10)` of the word's energy ([CALC §1.1][calc-11], [CT §4.3][ct-43], [NC §4.4][nc-44]). For a partial attenuation the same property gives: the plain sum behaves as if every tone had the mean power gain ([NC §4.5][nc-45]).

**This is a calculation of this pass, not a result found in the literature.** CT states it as a proposition with its own proof (`[proven; elementary]`), NC as `[derived]` from the `[proven]` distribution property, CALC as `[derived]`; this note uses `[derived]`, exact in the model, that is, under the conditions of section 2.2. NC records that no opened source states it for a lost signal, and that the interference literature finds the opposite for its own case: against a worst-case concentrated interferer, plain summation without knowledge of the interference gained nothing from repetition, and more repetitions per bit made errors more likely (Lee, French and Miller 1984, abstract only) ([NC §11.1][nc-111], [§6.1][nc-61]). Three numerical checks agree with the statement:

| Check | Setting | Result | Label |
|---|---|---|---|
| CALC Table 3 | Explicit random code book, 32 positions, coincident positions included; seven patterns with the same `Λ`, from every tone equal to seven eighths lost | Failure 0.0496 to 0.0503 at 64 tones (200,000 trials each, two standard errors 0.0010) and 0.0477 to 0.0499 at 320 tones (40,000 trials, 0.0022); semi-analytic 0.0502 and 0.0503 | `[derived]` (Monte Carlo), this pass |
| CT Table A | Two candidates, 8 energies, total 10.79 dB; uniform, half lost, seven eighths lost, a ramp | 0.0202 to 0.0210 against a closed form of 0.02080; two standard errors 0.0005 | `[simulated]`, this pass |
| NC Part A | 64 tones, exact formula, one total split four ways from all equal to one tone carrying everything | 2.198442 × 10⁻³ in every case | `[derived]`, this pass |

One CALC row (320 tones, seven eighths lost, 0.0477 ± 0.0021) lies 0.0026 below the semi-analytic value, a little more than two standard errors. Among fourteen rows that is unremarkable.

### 2.2 Conditions

Each is a place where the real receiver can differ ([CALC §1.2][calc-12]; [NC §4.4][nc-44], [§12][nc-12]; [CT §9.1][ct-91]).

1. The loss is constant over each interval the receiver integrates coherently before it takes an energy.
2. A lost interval holds ordinary noise and nothing else.
3. The receiver adds raw energies with equal weight. Nothing is normalised, clipped or saturated, and no level is estimated from the same tones.
4. Timing, frequency and drift are known, so the same bins are read with or without the loss.
5. The noise level is the same in every tone and is known.
6. The surviving tones still tell the words apart. Two candidate words that agree on some tones are separated only by the energy in the tones where they differ, so the rule holds with the sum taken over those tones ([CT §4.3][ct-43]). A loss that falls mostly on them is worse than the average ([NC §12][nc-12]). Section 2.3 gives CALC's figures.
7. The loss falls inside the tones of one word decision, and each word loses no more than its share ([NC §4.5][nc-45]). This is the condition a layout has to meet.
8. The margin is reckoned against this detector's own requirement, which rises with the number of tones (section 8). Section 3.1 gives the same exchange in copies of a tone instead of decibels.

### 2.3 What changes the exchange

| What departs from the model | What happens | Figures | Label and source |
|---|---|---|---|
| The loss covers part of one coherently integrated interval | Amplitudes add, so a share `q` of the interval present leaves `q²` of its energy | Half an interval costs 6.02 dB, not 3.01 dB; a quarter present costs 12.04 dB, not 6.02 dB | `[derived]`, this pass (CALC Table 5, [§1.2][calc-12]). CT's D7 labels the same statement `[proven]` |
| A candidate's tone outputs are added in phase across tones | An unknown loss of a share `p` costs `20 log10(1/(1−p))` dB, a known one `10 log10(1/(1−p))` dB | Half lost: 6.02 dB unknown, 3.01 dB known. A 3.01 dB margin covers 29.3 % lost, 13 dB covers 77.6 % | `[derived]`, this pass ([NC §4.5][nc-45]). CT reaches the same law as a `[bound]` of its own, not checked against a source: a rate one simple receiver achieves, not a limit on all receivers ([CT §8.3][ct-83]) |
| Few tones survive | A rival word may agree with the true word on most or all surviving tones | Table below | `[derived]`, this pass ([CALC §5][calc-5]) |
| Symbols are strong and the code rate is high (ideal coherent code, gains known) | An on/off loss is the worst pattern for a given energy, and a decibel buys less | With 3 dB of margin the share that may be lost is 49.8 % at −20 dB per symbol, 41.4 % at 0 dB, 25.2 % at 10 dB and 14.8 % at 20 dB | `[derived]`, this pass ([CT §2.5][ct-25], Table H3) |
| A noncoherent code works near its best rate, not at a low rate | The surviving symbols must carry a higher rate. A loss beyond `1 − R/log2 P` cannot be paid for at any signal-to-noise ratio (`R` bits per symbol, `P` tone positions) | A known loss of half costs 3.58 dB and an unknown one 4.71 dB at 6 dB per tone and 256 positions, where the energy removed is 3.01 dB | `[simulated]`, this pass ([NC §11.2][nc-112], Part D) |
| The noise is not steady: a loud signal, a burst, a level that differs between tones | Not covered. A loud symbol can outweigh many clean ones in a plain sum, which is why the interference literature clips, normalises and erases | None for this modem | `[review inference]` ([NC §2.3][nc-23], [§6.3][nc-63]); [CT §9.4][ct-94] D7 |
| The scorer normalises, clips or saturates | It is a different detector. Rules that normalise per tone discard amplitude information that a weak-signal receiver needs | None. The planner carries a saturation correction for lost tones, which CALC does not model | `[review inference]` ([NC §6.3][nc-63]); [CALC §1.2][calc-12] |
| Timing, frequency or drift is unknown | The rule assumes the bins are known. Finding a message from a fragment is not modelled | None | [CALC §1.2][calc-12]; [CT §9.5][ct-95] |
| The loss is concentrated on one word | The rule is per decision. A loss that removes a word is covered by no margin | Section 4 | [NC §4.5][nc-45] |

**When few tones survive.** CALC models the label code of the compact coded waveform (32 labels, each five keyed equations of the ten bits for 32 tone positions, each label sent `L` times, one keyed shuffle of the `32 L` tones) and counts how much of the surviving energy lies in labels where the true word and its nearest rival differ. That *separation loss* is geometry, not an error probability. With nothing lost it is 0.74 dB at the median, and the required energies of section 8 already contain an effect of that size ([CALC §5][calc-5]) `[derived]`, this pass:

| Tones per word | Lost | Tones left | Separation loss: median, 90th, 99th percentile | Some rival agrees on every surviving tone |
|---:|---|---:|---|---|
| 32 | half | 16 | 1.25, 1.25, 1.63 dB | none seen in 200,000 trials |
| 32 | 95 % | 2 | ambiguous | 69 % |
| 96 | half | 48 | 0.90, 1.13, 1.37 dB | none seen |
| 96 | 90 % | 10 | 1.55, 2.22, 3.01 dB | none seen |
| 96 | 95 % | 5 | 2.22, 3.98, 6.99 dB | 4.3 × 10⁻⁴ |
| 320 | 95 % | 16 | 1.63, 2.04, 2.50 dB | none seen |
| 1,280 | 95 % | 64 | 0.99, 1.25, 1.53 dB | none seen |

So at a loss of half the effect is small at every size, and at a loss of 95 % a word of 96 tones is not protected by its energy alone: the exact "13 dB for any 95 %" of the model needs many tones per word. Five limits apply ([CALC §5.4][calc-54]). The figures are for equations drawn afresh in each trial; a particular key gives one code, which may be better or worse. They are for a loss that does not depend on the key; a loss aligned with the labels is worse than a random subset, and with a keyed order that needs knowledge of the key. A separation loss is not a failure probability: where the admission threshold limits a word, and not its nearest rival, the effect on failure is smaller, and CALC's own Monte Carlo check with 8 of 64 tones left saw no difference between patterns at a failure of 5 %. The surviving tones are taken at full strength; a partial attenuation lies between these figures and no loss. And only the compact coded waveform is modelled. CALC adds that the figures agree with an earlier exact enumeration in the repository for a related code, in which the shortest contiguous erasure that caused an ambiguity was 30 of 32 hops `[derived]` there. The count of five equations per label at 32 positions and six at 64 is the one the synthesis brief records for the compact coded waveforms ([correction 6][synth]).

### 2.4 The same exchange in two other settings, and what a decibel buys in each regime

- **Coherent reception with gains known to the receiver.** One code exists that is reliable on every realisation of `L` blocks for which `(1/L) Σ log2(1 + g_l γ) > R`, where `g_l` is the power gain of block `l`, `γ` the nominal signal-to-noise ratio and `R` the rate in bits per symbol (in this formula `L` counts blocks, not the copies of a label) `[proven]`, opened, asymptotic in block length ([Tse and Viswanath 2005][src-tse], section 5.4.4). At low signal-to-noise ratio per symbol that condition becomes `(1/L) Σ g_l >= 1/m`, the energy rule `[derived]` by CT ([CT §2.5][ct-25], A2). No noncoherent counterpart of that theorem was found.
- **Flagged erasure of whole blocks.** A code that meets the Singleton bound of section 4 at block granularity decodes if and only if a share at least `r` of the blocks survives, and no code does better `[proven]`, opened ([Guillén i Fàbregas 2006][src-gif]; [CT §2.3][ct-23], A3).

CT's small-signal reading of one noncoherent tone, `I(γ) ≈ (1 − 1/P) γ²/2` nats of information at signal-to-noise ratio `γ`, gives three laws for an on/off loss that leaves a share `f` of weak tones `[derived]` by CT, not taken from a source ([CT §4.2][ct-42]). NC obtains the same capacity law independently ([NC §3.5][nc-35]).

| Receiver | Condition for success | Share that may be lost with 3.01, 6.02, 13 dB |
|---|---|---|
| Noncoherent, loss unflagged and without memory (each tone lost independently) | `f >= 1/m` | 50 %, 75 %, 95.0 % |
| Noncoherent, loss known | `f >= 1/m²` | 75 %, 93.7 %, 99.7 % |
| Coherent across the loss, loss unknown (amplitudes add) | `f >= 1/sqrt(m)` | 29.3 %, 50 %, 77.6 % |

The third law is weaker than the other two. CT marks its row as a bound: it rests on the `[bound]` of [CT §8.3][ct-83], a rate that one simple receiver achieves and not a limit on all receivers, as section 2.3 says of the same law.

## 3. What does it cost not to know which tones were lost?

**Nothing, against the energy rule: the rule is the performance of a receiver that knows nothing of the loss. Knowledge is a gain on top, at most half the loss in decibels (1.5 dB for a loss of half) when tones are weak and about 1.0 to 1.3 dB for a loss of half at the tone counts calculated. A receiver can obtain it only at the scale of a large part of a word when the word is near its threshold, and partly, without being told, when losses come in long blocks.**

### 3.1 The size of the gain

Cost of losing a share of a word's tones, in decibels of extra energy. "Unknown" is the plain sum over all tones; "known" sums only the survivors.

| Tones `N` | Share lost | Unknown, all three sources | Known, CALC Table 4 | Known, CT Table C | Known, NC Part A |
|---:|---|---:|---:|---:|---:|
| 64 | half | 3.01 | 2.02 | 1.97 | 1.97 |
| 320 | half | 3.01 | 1.79 | 1.76 | 1.79 at 256 tones |
| 1,280 | half | 3.01 | 1.67 | 1.65 | 1.67 at 1,024 tones |
| 64 | 90 % | 10.00 | 7.19 | 7.18 | not computed |
| 1,280 | 90 % | 10.00 | 5.77 | 5.70 | not computed |
| weak-tone limit | half, 90 % | 3.01, 10.00 | | | 1.51, 5.00 |

All `[derived]`, this pass. CALC is for a failure of 10⁻³ with 1,024 candidates, a random code book and an admission threshold; CT for its closed form with a union bound at 10⁻³; NC for a pairwise error of 10⁻⁶. CT is 0.01 to 0.07 dB below CALC, and NC equals CT at 64 tones. At a pairwise error of 10⁻³ NC's figures are up to 0.2 dB lower for a loss up to half (1.85 dB at 64 tones) and up to 0.55 dB lower beyond, which shows how weakly the cost depends on the target ([NC §4.5][nc-45]). The gain from knowledge is thus 0.4 to 4.2 dB over CALC's cases ([CALC §1.3][calc-13]) and at most `5 log10(1/(1−p))` dB ([NC §11.2][nc-112]); for a loss of half it is 0.99 dB at 64 tones and 1.34 dB at 1,280 (derived here: 3.01 − 2.02 and 3.01 − 1.67). For a partial attenuation, the plain sum behaves as a uniform gain equal to the mean power gain, exactly, and a receiver that weights each tone by its known gain behaves, in the small-signal regime, as a uniform gain equal to the root-mean-square gain: half the tones 6 dB down costs 2.04 dB plain and 1.37 dB ideally weighted ([NC §4.5][nc-45]).

The same exchange in copies of a tone instead of decibels: if the per-tone ratio is fixed and half of all tones will be lost, the number of tones summed must grow by a factor of 2.8 (16 tones) to 3.9 (16,384 tones), with a limit of 4, when the loss is unknown, and by exactly 2 when it is known. A uniform 3 dB attenuation needs the same factor as the unknown loss `[derived]`, this pass ([NC §4.5][nc-45]).

The same results as the share a margin pays for (CT Table C; NC Part H for 3,200 tones; the two agree at 320 tones):

| Margin | Unknown | Known, 64 tones | 96 | 320 | 1,280 | 3,200 | Known, weak-tone limit |
|---|---:|---:|---:|---:|---:|---:|---:|
| 3 dB | 49.9 % | 64.1 % | 65.6 % | 68.4 % | 71.2 % | 72.3 % | 74.9 % |
| 6 dB | 74.9 % | 85.9 % | 86.5 % | 89.1 % | 91.0 % | 91.9 % | 93.7 % |
| 10 dB | 90.0 % | 95.3 % | 95.8 % | 96.9 % | 97.8 % | 98.2 % | 99.0 % |
| 13 dB | 95.0 % | 96.9 % | 97.9 % | 98.8 % | 99.1 % | 99.3 % | 99.7 % |

The entries at 13 dB for 64 and 96 tones leave about two tones (derived here: 64 × 0.031 and 96 × 0.021). CT reads them as "the energy would allow it", not as attainable: its model lets one surviving tone separate all 1,024 words, and at least `ceil(10 / log2 P)` tones must survive whatever the energy, two for 32 positions ([CT §4.4][ct-44]). CALC shows that this floor is far from enough, since two surviving tones of a 32-tone word leave the word ambiguous in 69 % of cases (section 2.3).

### 3.2 No rule is known to do materially better than the plain sum on weak tones when the loss has no memory

When each tone is lost independently and without a flag, no combining rule is known to do materially better than the plain sum on weak tones. Two results of this pass say so, neither is from the literature, and the general statement is NC's `[review inference]` from its own figures ([NC §6.3][nc-63]).

- CT bounds the information one tone can carry by `f² (I0(2γ) − 1)` nats for any decoder, `I0` being the modified Bessel function of order zero. It falls as the square of the mean received energy, which is the energy rule up to a constant `[bound]`, derived by CT; the identity under it was checked numerically and the argument around it was not reviewed ([CT §4.2][ct-42], Table I, [§14][ct-14] item 11). The constant measures how far a scheme is from the bound when nothing is lost, and the bound is twice CT's own small-signal estimate of what a tone carries. The bound is loose for strong tones: at 0 dB per tone it gives 1.28 nats, and at 5 dB it exceeds the 3.47 nats a 32-position tone can carry at most. It says nothing about losses with memory.
- NC computes the capacity of that channel: at −4 dB per tone and 256 positions an unknown loss of half costs 3.04 dB and of three quarters 5.91 dB, against 3.01 and 6.02 dB for the plain sum `[simulated]`, statistical error about 0.1 dB ([NC §6.3][nc-63], Part D). For 64 positions the same output gives 3.05 and 5.94 dB, and for 16 positions 3.08 and 6.02 dB; these are the rows that bracket the 32 or 64 positions of the compact coded waveforms ([synthesis brief, correction 6][synth]).

The rules of the interference literature (clipping, self-normalising, ratio tests, erasure insertion) exist to stop a loud symbol from dominating a sum. A lost tone is not loud, so against a lost signal in steady noise they have nothing to remove `[review inference]` ([NC §6.3][nc-63]). NC read those papers as abstracts and saw none of their decibel figures.

### 3.3 Can the receiver find out?

**Per tone, no; per large part of a word, yes; and long losses reveal themselves in part.**

- **How many tones must be pooled.** A plain energy test over tones whose positions are already known needs 0.3 to 0.65 of the tones of a decodable word before it can tell present from absent; the counts are `[derived]`, this pass, and the general statement is a `[review inference]` from them ([NC §7.4][nc-74], Part E): 3 to 7 tones at +6 dB per tone, where 11 decode a word; 251 to 569 at −6 dB, where 884 do. The range is for a false alarm of 10⁻² with detection 0.9 up to 10⁻³ with 0.99.
- **The margin changes the scale.** A word at its threshold has a per-tone ratio between +3.8 dB (32 tones) and −8.1 dB (3,200 tones) by CALC Table 1; with its margin intact each tone is `M` dB stronger, for example +13.6 dB for 96 tones and 13 dB. In the clear parts of an on/off loss a stretch of several tones is then detectable in principle, and near threshold or under partial attenuation only stretches comparable with a word are `[review inference]` ([CT §8.5][ct-85]). The two reviews fit together once NC's fraction is read as a fraction of the tones needed at that per-tone ratio, not of the word as sent (this note's reading).
- **Losses in blocks.** When a word is cut into time blocks of which an unknown half is lost, a rule that adds the per-block likelihood recovers part of the gap between the plain sum (3.0 dB) and a receiver told the positions (1.5 dB): 1.88 dB with two blocks per word, 2.47 dB with eight, 2.86 dB with sixty-four `[simulated]`, this pass, with Gaussian block statistics and a known loss probability; NC calls its ranking robust and its decibels indicative ([NC §6.3][nc-63], Part G, [§15.6][nc-156]). The principle is that capacity without knowledge of the channel state grows with the length over which the state persists `[proven]`, abstract only (McEliece and Stark 1984; [NC §5.5][nc-55]). CT recalls the stronger form, that it approaches the capacity with knowledge as blocks grow long ([CT §8.5][ct-85]).
- **Interleaving and learning pull in opposite directions.** An ideal interleaver makes the channel look memoryless to the decoder, which removes the memory a receiver would learn from. The literature's answer is to estimate the state per time block before de-interleaving `[review inference]` on abstracts ([NC §5.5][nc-55], [§6.1][nc-61] rule R9).

## 4. Why spreading over part of a message cannot reach the target

**Because the margin scales the tolerance inside a span and cannot extend it beyond the span. If the information of a word is carried only by tones inside part of the message, a loss covering that part leaves nothing about that word, and no decoder or margin recovers it** `[proven]` (B1, [CT §9.2][ct-92]). Three results make this exact.

- **Blockwise Singleton bound** `[proven]`, proof read. Any code of rate `R` bits per symbol whose code words are `F` blocks of symbols from an alphabet `S` has block diversity `d <= 1 + floor(F (1 − R / log2|S|))`, where the block diversity `d` is the smallest number of blocks in which two code words differ. A decoder can then survive at most `d − 1` lost blocks ([Knopp and Humblet 1997][src-knopp], Theorem 1; restated in [Guillén i Fàbregas and Caire 2006][src-gc] and [Boutros and others 2010][src-boutros]; [CT §2.2][ct-22]). With `r = R / log2|S|`: 7 blocks at `r = 1/2` can lose 3; 130 blocks at `r = 1/20` can lose 123; any number at `r = 1` can lose none (CT Table F2). Words or groups with no code joining them are blocks at `r = 1` (B2). Knopp and Humblet caution that block diversity is an asymptotic indicator and can be pessimistic at low signal-to-noise ratio ([CT §2.2][ct-22]).
- **Contiguous loss covered by a group** `[derived]`, this pass. Under the energy rule, groups of `G` words in a message of `W` words cover a contiguous loss of at most `(G/W)(1 − 10^(−M/10))` of the message (B3, [CT §5.5][ct-55]).
- **Streaming codes** `[proven]`. If each piece of information must be decoded from a window of `T + 1` consecutive units, and one burst of `B` units may be erased, the largest rate is `T/(T + B)`; so the longest burst covered is `T (1 − R)/R` units, which at rate 1/2 is the delay `T` itself (B4). In this bullet `R` is the code rate as a share between 0 and 1, not a number of bits per symbol. Martinian and Sundberg (2004) are second-hand; the extension to a burst or a number `N` of isolated erasures in a window (this `N` does not count tones) is `(R/(1−R)) B + N <= T_eff + 1`, where `T_eff` is the delay `T` or one less than the length of the window, whichever is smaller, in [Badr and others (2017)][src-badr], Theorem 1, opened with the proof of the upper bound read, `[bound]`; it is shown tight by [Fong and others (2018)][src-fong], Theorem 1, opened ([CT §5.4][ct-54], [§10][ct-10]). A history budget is a span in this sense `[review inference]`.

| Message and grouping | Largest contiguous loss covered, 3 dB | 13 dB | Source |
|---|---:|---:|---|
| 7 words, one group | 49.9 % | 95.0 % | CT Table F1 |
| 8 words, groups of 4 | 24.9 % | 47.5 % | CT Table F1 |
| 16 words, groups of 4; 28 words, groups of 7 | 12.5 % | 23.7 % | CT Table F1 |
| 64 words, groups of 4 | 3.1 % | 5.9 % | CT Table F1 |
| 130 words, groups of 7 | 2.7 % | 5.1 % | CT Table F1 |
| 130 words, one group | 49.9 % | 95.0 % | CT Table F1 |
| Present rule, 96 tones per word: 8, 16 or 28, 64, 128 words | 24.1 %, 12.0 %, 3.0 %, 1.5 % | 47.0 %, 23.5 %, 5.9 %, 2.9 % | CALC layout Table C |
| One group as long as the message (a model), 2 to 128 words | 47.9 to 48.4 % | 93.8 to 94.3 % | CALC layout Table C |

CALC is lower than CT because it counts whole tone slots of 96-tone words: by up to 2.0 percentage points for one group (49.9 against 47.9 to 48.4 % at 3 dB, and 95.0 against 93.8 to 94.3 % at 13 dB) and by up to 0.8 for the grouped rows (24.9 against 24.1 %); otherwise the two agree.

The row "Present rule" is CALC's layout `seven`, which caps a group at seven adjacent words and does not apply the other limits of the width rule. Three limits act there and the smallest wins: a lane cap, a cap on rounds and a history budget ([synthesis brief, correction 2][synth]). For the word that the same calculation uses in its Tables D and E, none of the three stops a group of seven: with three copies of 1.28 s tones on the 31.25 Hz lattice at 40 looks per tone (96 tones, 122.88 s per word) the lane cap is seven, the cap on rounds allows 66 words (200/3, rounded down), and the history budget is 1,024 s against a seven-word span of 860 s `[derived]` in the repository review ([RC §2.3][rc-23], table; [§2.6][rc-26]). The row does not hold for every word of 96 tones: for words of one or two looks per tone the lane cap is the copy count held between four and seven `[code]` ([RC §2.3][rc-23]), which is four words for the three copies of a 96-tone word (derived here).

The classical forms of the same limit are older: a linear block code that corrects every burst of length `l` or less at unknown position needs `n − k >= 2l` check symbols (Reiger 1960) `[proven]`, second-hand through a Wikipedia page and through García Villalba and others (2011), both read through an automatic summary; `l` suffice when the position is known `[proven]`, recalled; interleaving `λ` code words of a code that corrects bursts of length `l` gives a code that corrects bursts of length `λ l` with unchanged efficiency `[proven]`, from the same Wikipedia page; and on a channel of bursts separated by clean guard spaces the guard must be `(1 + R)/(1 − R)` bursts long when positions are unknown and `R/(1 − R)` when known, at a code rate `R` between 0 and 1 (Gallager) `[bound]`, recalled ([CT §5.2][ct-52], [§5.3][ct-53]).

Two readings of CT bear on the present structure `[review inference]` ([CT §2.6][ct-26]). The Singleton bound is slack for ten bits spread over many tones: what prevents tolerance of a lost span is the product structure of independent words, not the bound. And because each word is decoded by comparing all 1,024 candidates, a word is recoverable from any set of blocks in which it has enough tones; no iterative-decoding structure is needed for that.

## 5. What "any half" can mean

**It can mean three things, and the literature supports each in a different sense** ([CT §14][ct-14] item 10).

| Sense | What holds | What it needs | Label |
|---|---|---|---|
| Exact | Every pattern that leaves `1/m` of each word's energy is tolerated | The energy-summing detector under conditions 1 to 6 of section 2.2 (raw energies with equal weight, nothing normalised or clipped; steady and equal noise; loss constant over each coherently integrated interval; timing and frequency known; enough surviving tones to tell words apart), and every word's retained share equal to the message's | `[derived]`, this pass (A1) |
| In probability over a key | Each fixed pattern acts on the code as a uniformly random pattern of the same weight; each word's share is the message's, less a fluctuation | A placement drawn uniformly at random, known to both ends and independent of the loss | `[proven; elementary]`, CT's own proof (A4); fluctuation `[derived]` and `[bound]`, this pass |
| Literal, every pattern | Any `k` of `n` symbols recover the message | A maximum-distance-separable code across words, with positions known | `[proven]`, classical, recalled by CT (C1; section 6.1) |
| Not possible | A loss of the slots of one word, a share `1/W` of the message, loses that word | Independently coded words and a layout the pattern can match | `[proven; trivial]` (A5) |

### 5.1 Who chooses the loss

Theory distinguishes a loss drawn from a known law (*random*), a pattern fixed in advance without knowledge of the transmitted code word or of any key (*oblivious*), one chosen symbol by symbol with knowledge of the code word so far (*causal*), and one chosen with knowledge of the whole code word (*omniscient*). CT takes nature to be at worst oblivious; the hostile models bound what "any" can literally mean. Largest rates for a share `p` of the symbols lost, in units of what the alphabet could carry, block length tending to infinity ([CT §3.3][ct-33]; read in the opened introductions of [Chen, Jaggi and Langberg 2015][src-cjl], [Bassily and Smith 2014][src-bassily] and [Dey, Jaggi and Langberg 2008][src-djl]):

| Who chooses | Binary symbols, flagged | Large alphabet, flagged | Large alphabet, symbols replaced without a flag |
|---|---|---|---|
| Random, independent | `1 − p` `[proven]` | `1 − p` `[proven]` | not read |
| Oblivious | `1 − p` `[proven]` | `1 − p` `[proven]` | `1 − p` for additive errors `[proven]` |
| Causal | `1 − 2p`, zero from `p = 1/2` `[proven]` | `1 − p` `[proven]` | `1 − 2p`, zero from `p = 1/2` `[proven]` |
| Omniscient | open; zero from `p = 1/2` `[bound]` | `1 − p`, met by maximum-distance-separable codes `[proven]` | `1 − 2p` `[proven]` |

For flagged losses, "any half" is a boundary only for binary symbols against a causal or omniscient chooser. For symbols replaced without a flag it is a boundary for a large alphabet too, when the chooser sees the symbol it replaces. With large symbols and flags there is no boundary below `p = 1`, and a reader must not carry the binary limit over to ten-bit words with flags. CT's full table also has bit flips and a row for a causal chooser that acts only after a positive delay.

Two conditions go with the last column. The entry `1 − p` for an oblivious chooser is `[proven]` in CT's table "by inclusion in the next row", the delayed row that this table leaves out: against a chooser with any positive delay, additive errors cost `p`, and overwriting errors cost `p` while `p` is below the delay (as a share of the block length) and more beyond it ([CT §3.3][ct-33]). And the result rests on a keyed tag inside each symbol, which lets the receiver detect a replaced symbol and treat it as an erasure. The tag costs rate: a detection failure probability of `2^(−b)` needs about `b` bits per symbol, which is negligible asymptotically and not at ten bits per word `[review inference]` ([CT §8.2][ct-82]). Ten-bit words do act as a large alphabet for flagged losses, since Reed-Solomon codes over ten-bit symbols exist up to length 1,023 (section 6.1); for symbols replaced without a flag they do so only at that cost.

### 5.2 What a keyed placement gives, and its limits

If the positions of the code symbols are permuted by a permutation drawn uniformly at random, known to both ends and independent of the loss, then every fixed set of lost positions hits a uniformly distributed set of code symbols `[proven; elementary]`, CT's own proof ([CT §3.4][ct-34]). Consequences:

1. It removes the question whether some pattern happens to match the layout. A public, fixed layout of independent words always has such a pattern. CALC has an instance: an unmixed round robin loses every tone of some word when a periodic gate has the stripe period, and the present mixed order lost no word in the same cases ([CALC §2][calc-2], layout Table E). The same table has a less favourable half, set out in section 5.3. For words of 96 tones of 1.28 s the mixed striped layouts need 0.2 to 1.8 dB more margin than unstriped words under every gate calculated. And in the two gates that do not resonate with it the unmixed round robin stays within 0.1 dB of the unstriped word (2.04 against 2.04 dB, and 2.58 to 2.75 against 2.66 dB), where the mixed orders need 2.26 to 3.10 dB and 3.49 to 3.80 dB.
2. The guarantee is in probability over the key, not for every pattern (section 5.3).
3. Against an oblivious pattern a key is not needed for capacity, since good fixed codes exist (section 5.1, oblivious row); its value is that it gives the property to a simple structure at finite length. A shared key is what makes the random-code capacity available against every sequence of channel states, including one chosen with knowledge of everything but the key `[proven]`, recalled.
4. A pseudo-random permutation is not a uniform one. The proposition holds as far as natural losses cannot be correlated with the generator's output, which CT calls a safe assumption for a cryptographic generator and an untested one otherwise `[review inference]`.
5. The proposition concerns the dimension that is permuted. A key that selects only frequency positions does nothing for an interruption in time. CT did not establish which dimensions the modem's key covers; the synthesis brief records that in the coded M-ary frequency-shift-keying family, the only one that stripes across words, the `32L` tone slots of a word are in one keyed shuffle ([correction 1][synth]).

### 5.3 The cost: fluctuation of the worst word

**A keyed placement reaches the energy rule only when a word has many tones left.** Extra margin needed so that, with probability 0.999 over the key, every word keeps its fair share. First figure: CT Table D, a uniformly random permutation of all slots against any fixed loss (hypergeometric law) `[derived]`. Second figure: CALC, stripes with an independent random order in each, against a loss taking the same share of every stripe, which is the worst pattern that does not depend on the placement (binomial tail) `[bound]` ([CT §7.3][ct-73]; [CALC §4.2][calc-42]). That the binomial is the worst case is a theorem of Hoeffding (1956), which CALC labels `[proven]` and cites in its program and in [CALC §4.1][calc-41]; CALC records no reading of the paper, so here it is a cited classical result and not one verified in this pass. "None" means some word keeps no tone with probability above 10⁻³.

| Tones per word | Loss | 2 words | 16 words | 64 words | 130 words (CT), 128 (CALC) |
|---:|---|---|---|---|---|
| 32 | half | 2.04, 3.60 dB | 4.26, 4.27 | 5.05, 5.06 | 6.02, 6.03 |
| 96 | half | 1.13, 1.77 | 2.04, 2.05 | 2.34, 2.35 | 2.50, 2.51 |
| 320 | half | 0.61, 0.88 | 1.00, 1.05 | 1.14, 1.15 | 1.18, 1.19 |
| 1,280 | half | 0.29, 0.42 | 0.47, 0.49 | 0.53, 0.54 | 0.56, 0.56 |
| 96 | 90 % | 5.05, 6.81 | 9.82, 9.82 | none, none | none, none |
| 320 | 90 % | 2.04, 3.01 | 3.59, 3.91 | 4.26, 4.26 | 4.26, 4.64 |
| 1,280 | 90 % | 0.94, 1.34 | 1.53, 1.58 | 1.73, 1.73 | 1.83, 1.83 |
| 320 | 95 % | 3.59, 5.06 | 6.02, 7.28 | 7.27, 7.28 | 9.03, 9.04 |
| 1,280 | 95 % | 1.43, 2.05 | 2.38, 2.51 | 2.75, 2.76 | 2.88, 2.89 |

- **Where the two agree and where they differ.** At 64 words they agree within 0.01 dB in every cell, which is the comparison CT makes. At 16 words they agree within 0.05 dB for a loss of half; for deeper losses they differ by up to 1.26 dB (320 tones at 95 %), which is one surviving tone, three against four of a mean of sixteen (derived here: `10 log10(16/3)` is 7.27 dB and `10 log10(16/4)` is 6.02 dB). At two words the hypergeometric figures are 0.13 to 1.56 dB smaller for a loss of half. The models differ: drawing a word's `N` slots from only `W N` without replacement narrows the spread by the factor `(W N − N)/(W N − 1)` on the variance, about one half for two words and 0.98 for 64 (derived here from the hypergeometric variance); the binomial bound has no such factor. CT's remark that the striped and the fully random layout fluctuate alike under scattered loss is therefore shown for 64 words and does not hold for two.
- **The shortfall is set by the tones a word has left, `f N`.** For at most 1 dB a word needs 124 to 216 tones left at a loss of half and 213 to 371 at nine tenths, for 2 to 128 words; for 0.5 dB, 451 to 782 and 797 to 1,381 `[bound]` ([CALC §4.2][calc-42]). A single word has no fluctuation. The number that matters is the count of separate times at which a word is sent, not its energy: a tone held for many short looks at one frequency counts once ([CALC §4.4][calc-44]).
- **Stripes remove the fluctuation only for losses long against a stripe.** One contiguous loss of half costs the worst word 3.10 dB against an ideal 3.01 dB at 96 tones per word ([CALC §2][calc-2]), where a fully random placement in a 130-word message needs 5.5 dB in total by CT's table (3.01 + 2.50). Stratified sampling (drawing a fixed number from each of several parts, here one tone of every word from each stripe) has no larger variance than simple random sampling, apart from small terms; recalled ([CT §7.3][ct-73]). A repeated loss is a different case, even when each loss is longer than a stripe; the next item gives it.
- **In whole tones, striping costs few-tone words margin under a repeated fade** `[derived]`, this pass ([CALC §2][calc-2], layout Table E). A word sent on its own is long against a periodic gate and samples it evenly. A striped word meets the gate one tone at a time, at phases set by the stripe order. Two effects appear with 96 tones of 1.28 s. A gate edge costs whole tones, so 3 s off in every 10 s costs a single word 2.66 dB against 1.55 dB on average. And a pseudo-random stripe order gives each word a different draw, so the worst of 64 words needs 3.10 dB where the average loss is 1.76 dB (40 s on, 20 s off), which CALC notes is in keeping with the bound above ([CALC §4.2][calc-42]). Margin the worst word needs, in dB, over 4, 16 and 64 words:

| Gate, 96 tones of 1.28 s | Average loss | Unstriped | Groups of seven | Whole message | Unmixed round robin |
|---|---:|---:|---:|---:|---:|
| 40 s on, 20 s off | 1.76 | 2.04 | 2.26 to 2.34 | 2.26 to 3.10 | 2.04 |
| 7 s on, 3 s off | 1.55 | 2.66 | 3.49 to 3.80 | 3.49 to 3.80 | 2.58 to 2.75 |
| Period 5.12 s, half off | 3.01 | 6.02 | 7.04 to 7.78 | 7.04 | word lost |
| Period 20.48 s, half off | 3.01 | 3.59 | 4.26 to 4.38 | 4.26 to 4.38 | 6.02, or word lost |

- **What the table shows.** Striped words need more margin than unstriped words under every one of these four gates: the present groups of seven 0.2 to 1.8 dB more, and the whole-message layout 0.2 to 1.1 dB more (derived here: 2.26 − 2.04 and 7.78 − 6.02; 2.26 − 2.04 and 3.80 − 2.66). Between the two striped layouts the difference goes both ways: the whole-message layout needs up to 0.8 dB more (40 s on, 20 s off, 64 words: 3.10 against 2.34), up to 0.2 dB more (7 s on, 3 s off, 64 words: 3.69 against 3.49), up to 0.7 dB less (period 5.12 s, 16 words: 7.04 against 7.78), and the same at a period of 20.48 s. An unmixed round robin matches the unstriped word in one gate, is within 0.1 dB of it in another, and in the two gates tied to a stripe period loses a whole word or needs 6.02 dB against 3.59 dB. With 1,280 tones of 16 ms, under the three gates calculated for them, the three layouts are within 0.2 dB of one another (the largest difference is 0.16 dB, 5.80 against 5.64 at 2 s on, 5 s off). Striping still wins against a loss as long as a word: one contiguous loss of half the message costs the worst word 3.10 dB when the message is striped as one group, and leaves some word no tone when two or more words are sent unstriped (layout Tables B and C). The figures count every slot that a gate edge touches as lost, at the worst phase; they are tone counts for four gates and not decoding probabilities.
- **What literature exists on the same question** for binary and convolutional codes (Lapidoth 1994, not opened; Zummo, Yeh and Stark 2005, abstract only) was not obtained in numbers.

## 6. What a code across whole words gives and gives up

**It gives the only literal guarantee: any `k` of `n` words recover the message, given the positions of the words received, whatever the pattern of whole-word loss, including a late start and a loss longer than any group** `[proven]`, classical, recalled by CT (C1). **It gives up margin before any loss occurs, and with a hard decision on each word its guarantee is smaller than that of an ideal even spreading of the same budget, in energy terms, against the least favourable pattern and against uniform attenuation** `[derived]` (C2). **The two structures answer different losses, and the theory read does not make either a substitute for the other** (C6, `[review inference]`).

### 6.1 What it gives

- **Any `k` of `n`** `[proven]`. A maximum-distance-separable code recovers from `e` missing and `t` wrong symbols whenever `2t + e <= n − k`; classical, recalled by CT, and stated for one Reed-Solomon code (51 erasures against 25 errors) in [Franke and Taylor (2016)][src-franke], opened ([CT §5.1][ct-51]; [NC §7.3][nc-73]). Reed-Solomon codes over the field of 1,024 elements have ten-bit symbols and length at most 1,023 ([MacKay 2005][src-mackay], opened; extensions to 1,024 and 1,025 recalled).
- **Sizes** `[derived]`, this pass (CT Table G). With length at most 1,023, a message of 130 words can be coded at a rate as low as 0.127, so any 87.3 % of the words may be lost (8.96 dB); 51 words reach rate 1/20 (95 %); 16 words reach 98.4 %.
- **Fountain codes at this size.** A random linear code over a field of `q` elements, decoded by maximum likelihood with `δ` symbols beyond `k`, fails with probability between `q^(−δ−1)` and `q^(−δ)/(q − 1)` `[bound]`, second-hand (Liva, Paolini and Chiani 2010 through [Lázaro and others 2013][src-lazaro]). Over 1,024 elements that is about 9.8 × 10⁻⁴, 9.5 × 10⁻⁷ and 9.3 × 10⁻¹⁰ for 0, 1 and 2 extra words, at any `k` and beyond length 1,023. Over two elements the success probability at exactly `k` packets is 0.289 `[proven]`, opened. Sparse-graph fountain codes are reported for about 10,000 packets with about 5 % overhead `[simulated]` and their overhead grows as the square root of `k` times logarithms, which is not small at 1 to 130 words `[review inference]` ([CT §6][ct-6]).
- **Rateless codes without feedback** `[review inference]`. The literature defines a rateless code by its ending: transmission stops when the receiver acknowledges ([Castura and Mao 2007][src-castura], opened). Without feedback it is a fixed-rate code whose rate is the number of symbols the sender chooses to send. What survives is the structural property of decoding from any large enough subset, including one without the beginning. The construction of [Erez, Trott and Wornell][src-erez] for the Gaussian channel assumes a receiver that knows gain and noise variance, starts from the first block, and uses feedback for time-varying channels ([CT §6.4][ct-64], [§6.5][ct-65]).

### 6.2 What it gives up against spreading

Take an outer code of rate `r` over whole words, each word sent with its own margin `m_i`, so that the whole budget is `m_tot = m_i / r`; no interleaving; a word counts as lost when it keeps less than `1/m_i` of its energy ([CT §7.2][ct-72]) `[derived]`, this pass:

- against uniform attenuation it survives only `10 log10(m_i)` dB, having spent `10 log10(1/r)` dB before any loss;
- the least favourable pattern defeats it after removing a share `(1 − r)(1 − 1/m_i)` of the message energy, where an ideal even spreading of the same budget tolerates `1 − r/m_i` in energy terms, under the energy rule. The best split is `m_i = sqrt(m_tot)`. That pattern is not exotic: it takes a little more than the inner margin out of most words, as a repeated fade with a period shorter than a word does.

| Budget | Split | Even spreading | Whole words | Least favourable pattern | Uniform attenuation |
|---|---|---:|---:|---:|---:|
| 3 dB | best: 1.5 dB inner, rate 0.708 | 49.9 % | 29.2 % | 8.5 % | 1.5 dB |
| 3 dB | all outer, rate 1/2 | 49.9 % | 49.9 % | 0 % | 0 dB |
| 6 dB | 3 dB inner, rate 1/2 | 74.9 % | 50.0 % | 24.9 % | 3.0 dB |
| 13 dB | 10 dB inner, rate 1/2 | 95.0 % | 50.0 % | 45.0 % | 10.0 dB |
| 13 dB | best: 6.5 dB inner, rate 0.224 | 95.0 % | 77.6 % | 60.2 % | 6.5 dB |
| 13 dB | all outer, rate 1/20 | 95.0 % | 95.0 % | 0 % | 0 dB |

CALC asks the same question another way: the probability that a whole message arrives through a two-state random obstruction, at equal airtime and energy, 40,000 trials per cell ([CALC §3][calc-3]) `[derived]`, this pass. For 48 information words with the signal lost entirely half the time:

| Margin | Clear-and-obstructed cycles per message | Contiguous words | Groups of seven | Even spreading | Contiguous words, rate-1/2 code | Groups of seven, rate-1/2 code |
|---|---:|---:|---:|---:|---:|---:|
| 6 dB | 0.3 | 0.280 | 0.326 | 0.614 | 0.502 | 0.499 |
| 6 dB | 3 | 0.003 | 0.101 | 0.891 | 0.511 | 0.517 |
| 13 dB | 0.3 | 0.283 | 0.342 | 0.705 | 0.504 | 0.516 |
| 13 dB | 3 | 0.004 | 0.230 | 0.994 | 0.563 | 0.769 |
| 13 dB | 10 | 0.000 | 0.691 | 1.000 | 0.765 | 0.992 |

By construction of the model, even spreading equals the limit, the probability that the message as a whole kept `10^(−M/10)` of its energy, in every cell: the program spreads a word perfectly evenly in continuous time. CALC states that no layout or code can exceed that limit with this detector and margin. It also states that the equality says what the limit is and does not show that a layout of whole tones reaches it: the tone-count deficits are small for one contiguous loss and larger for few-tone words under repeated fades ([CALC §3][calc-3]; section 5.3). At rate 1/2 a 3 dB margin is spent before any loss occurs. For 12 words the groups of seven do better than for 48 (0.912 and 0.999 at three and ten cycles with 13 dB), because two groups cover the message. The code does recover messages that contiguous words lose (0.827 against 0.564 at 6 dB, a fifth of the time lost, 0.3 cycles). Against a 10 dB attenuation with 13 dB of margin every uncoded layout always delivers, and the rate-1/2 code with contiguous words delivers 0.505 at 0.3 cycles. CT's worst-case shares and CALC's delivery probabilities are different quantities and do not conflict: both show the code spending `10 log10(1/r)` dB first.

**A few parity words added to an evenly striped message, under scattered loss** ([CALC §4.3][calc-43]; hard word failures taken as independent, which is an approximation and not a bound; parity airtime charged) `[derived]`, this pass. Worst-word shortfall in dB, with the gain derived here by subtraction:

| Case | No parity | Best with parity (parity words) | Gain |
|---|---:|---:|---:|
| 96 tones, 4 words, half lost | 1.91 | 2.35 (1) | none |
| 96 tones, 4 words, three quarters lost | 3.82 | 3.41 (1) | 0.41 |
| 96 tones, 16 words, half lost | 2.05 | 1.77 (1 or 2) | 0.28 |
| 96 tones, 64 words, half lost | 2.35 | 1.51 (4 or 8) | 0.84 |
| 96 tones, 64 words, three quarters lost | 4.79 | 2.36 (4 to 16) | 2.43 |
| 1,280 tones, 64 words, half lost | 0.54 | 0.48 (1) | 0.06 |
| 1,280 tones, 64 words, three quarters lost | 0.96 | 0.76 (2) | 0.20 |

At nine tenths lost the same output gives a gain of 3.01 dB from one parity word for four words of 96 tones (9.82 against 6.81 dB) and a best gain of 0.53 dB for 64 words of 1,280 tones (1.73 against 1.20 dB with four parity words); for 16 words of 96 tones at three quarters lost the best gain is 1.60 dB (4.28 against 2.68 dB). CALC §4.3 quotes these since its correction of 26 December 2026 (section 12, items 30 and 31).

### 6.3 What hard word decisions cost, and what is known about soft decoding across words

- **A wrong word costs twice a missing one** (`2t + e <= n − k`). A word whose tones are all lost presents noise to the scorer, and the best of the 1,024 candidates is then a random word; whether it is admitted depends only on the admission test, with probability about `1,024 a` for a per-candidate false-alarm probability `a` `[derived]` ([NC §11.5][nc-115]). A decoder that can declare "no decision" turns the wrong word into an erasure.
- **The gap of section 6.2 is the price of the hard decision, not of the outer code as such.** A decoder that kept each word's 1,024 scores and chose the outer code word with the largest total would add partial energy across words. Two messages at the code's minimum distance differ in `n − k + 1` words, so a pattern would have to remove the energy from those words, a share of about `1 − r` of the message `[review inference]`. CT found no source, analysis or cost estimate for such a decoder at these sizes, and CALC did not calculate it ([CT §7.2][ct-72], [§11][ct-11]; [CALC §4.3][calc-43]).
- **What the literature read does say.** Generalised minimum distance decoding erases the least reliable symbols in successive trials; recalled ([CT §7.1][ct-71]). On noisy block-fading channels the blockwise maximum-distance-separable property is necessary to approach the outage limit and does not suffice; opened, for coherent reception and long blocks ([CT §2.3][ct-23]). For one fielded 64-tone mode with a Reed-Solomon code, soft-decision decoders are about 2 dB better than hard decisions on white noise `[simulated]`, and for weak signals the decoder falls back on a plain energy sum over each candidate word's tones, accepting a word when it stands clear of the second best (Franke and Taylor 2016, opened; [NC §7.3][nc-73]). Under simulated slow Rayleigh fading its hard-decision decoder degraded severely and the soft decoders much less; near threshold the soft decoder succeeded slightly more often with the slowest fading than without fading `[simulated]`. Its per-symbol ratio is near +6 dB, which is not this modem's regime at threshold, and the paper does not cover on/off blockage.
- **What the outer code needs that the theory assumes** `[review inference]` (C5): a flag for each lost word or spare redundancy to find wrong ones, the position of each surviving word in the code, and the code's dimensions. A transmission with no length field supplies the last two only through its calendar and through hypotheses.

## 7. What no code or layout can achieve, and which of these limits are theorems

**Seven limits are tabled, and they are not of equal standing. Three are theorems that hold whatever is built: energy per bit, outage of a one-way fixed-rate link, and lost blocks. Two are derived in this pass for the energy-summing receiver: a loss beyond the margin, and a loss inside a coherently integrated interval or one that brings noise. One is a review inference that belongs to a completion rule based on quiet, not to every code: a fade that looks like the end. One is mixed: the energy price of unknown timing is a theorem read only as an abstract, and that no code helps a receiver which cannot find the message is a review inference.**

| Limit | Statement | Label and reading | Source |
|---|---|---|---|
| Energy per bit | `K` bits need a received energy of at least `K N0 ln 2`, that is −1.59 dB per bit over the noise density `N0`, with or without receiver knowledge of fading. Without feedback, reaching −1.57 dB needs coding over at least 10⁶ bits | `[proven]`; Shannon recalled, Verdú (2002) second-hand; the finite-size figure from [Polyanskiy, Poor and Verdú (2011)][src-ppv], abstract only | D1, [CT §4.1][ct-41], [§4.5][ct-45] |
| Outage of a one-way fixed-rate link | With a channel that can be bad for the whole transmission and no feedback, no fixed-rate code has zero outage: the strict capacity of the block-fading channel is zero. The margin sets where outage begins and does not abolish it | `[proven]`, opened (Tse and Viswanath 2005; Boutros and others 2010). For slow fading the outage limit is also a sharp proxy at finite block length; [Yang and others (2014)][src-yang], abstract only | D4, [CT §2.1][ct-21], [§4.5][ct-45] |
| Lost blocks | No code of rate `r` over `F` blocks survives more than `floor(F(1 − r))` lost blocks | `[proven]`, proof read | D3, section 4 |
| A loss beyond the margin | For a receiver that adds energies without knowing the loss it acts as a uniform attenuation of the same total, and no layout or code can exceed the limit `10^(−M/10)` with that detector and margin. A receiver that knows the loss covers more (section 3.1) | `[derived]`, this pass | D2, CALC Table 2, [CALC §3][calc-3] |
| A fade and the end of a transmission | During a fade that removes the signal the observations are noise; after the end they are noise; no statistic of them separates the two. They are told apart only by what is known beforehand and by what comes afterwards. This is a property of the completion rule, not of any code: a code across the message could expose the difference only if its structure shows that the message is incomplete | `[review inference]` | D6; [NC §9.2][nc-92] |
| Not knowing when the message is | Sending `B` bits without known timing costs at least `(B + H) k_sync`, `k_sync` being the cost per bit with known timing and `H` a measure of the timing uncertainty. Every erasure result above assumes the receiver knows which symbol is which. If the part of the message that survives is too weak to be found, no code over the message helps | `[proven]`, abstract only ([Chandar, Tchamkerten and Tse][src-chandar]), for the energy price; `[review inference]` for the last sentence | D5 |
| Loss inside a coherent interval; loss that brings noise | Costs twice in decibels; not covered by any energy rule | `[derived]`, this pass (section 2.3) | D7 |

- **The margin is a cliff a few decibels wide, not an edge** `[derived]`, this pass ([CALC §1.3][calc-13], Tables 1 and 2). From a failure of 0.5 to 10⁻³ takes 2.93 dB at 32 tones, falling to 2.17 dB at 3,200 tones; for 64 to 1,280 tones it takes 2.25 to 2.75 dB (Table 1). A word of 64 to 1,280 tones that is 1 dB short of its requirement fails 3 to 6 % of the time, 2 dB short 23 to 39 %, 3 dB short 59 to 78 % (Table 2).
- **Outage in figures** `[derived]`, this pass ([CALC §3][calc-3]). When the obstruction is slow against the message, nothing helps this detector but margin and time: at 0.3 cycles per message, half the time lost and 13 dB of margin, the model's perfectly even spreading, which equals the limit by construction (section 6.2), delivers 0.705. With 3 dB of margin and half the time lost it delivers about one half at every rate of change (0.485 to 0.499), because the message keeps half its energy only half the time.
- **How a faded slot looks to a quiet test** `[derived]`, illustrative, this pass ([NC §9.3][nc-93], Part F). A slot of `N` tone positions is called occupied above a threshold that a quiet slot exceeds with probability 10⁻³, and the signal is sized so that an unfaded slot is called occupied with probability 0.999. Positions are known and no candidates are searched.

| Fade over the slot | 320 tones: scored quiet | two such slots in a row | 3,200 tones: scored quiet | two in a row |
|---|---:|---:|---:|---:|
| 2 dB | 0.145 | 0.021 | 0.183 | 0.034 |
| 3 dB | 0.386 | 0.149 | 0.456 | 0.208 |
| 6 dB | 0.903 | 0.816 | 0.927 | 0.860 |
| 10 dB | 0.991 | 0.981 | 0.993 | 0.985 |

- **What change-detection theory offers** is a test for a change of finite, known duration, with bounds on the false-alarm rate over a stated period and an upper bound on the worst-case probability of a miss `[bound]`, abstract only (Guepie, Fillatre and Nikiforov 2012). For a change of unknown duration, [Sokolov and others (2023)][src-sokolov], abstract only and without a label in NC, argue for controlling the local probability of a false alarm instead of the average run length, and show that the cumulative-sum, window-limited cumulative-sum and moving-average tests are maximum-likelihood stopping rules. NC's reading is that the first formulation makes the window an explicit quantity tied to the longest fade to be ridden through `[review inference]`. NC's lookups found no treatment of ending a message without an end marker on a fading channel, which is a statement about the lookups ([NC §9.1][nc-91], [§9.2][nc-92]).
- **The closest fielded analogue NC found** is an analysis written before the landings it concerns. The link sent one of 256 tones at a time and was expected to vanish for tens of seconds (a complete outage of about 30 s on an earlier mission `[measured]`, second-hand in the source) and to swing by about 20 dB `[modelled]`. Its designers planned that a tone may be lengthened to 20 s against variable strength and that the recorded signal be tracked backwards in time to the end of an outage `[documentation]`, and the source accepts the loss of tones inside the outage, the format having no code to recover them. That summary of what the designers did is NC's `[review inference]` ([Satorius and others 2003][src-satorius], opened; [NC §8.3][nc-83]).

## 8. How far the operating point is from the limits

**This is a separate matter from interleaving. Interleaving moves a word's tones in time and does not change their number, so it neither incurs nor relieves the costs below** ([CALC §1.3][calc-13]). They are reported because they set what a margin is measured from, and because the number of tones per word also sets the fluctuation of section 5.3 and the separation loss of section 2.3.

### 8.1 Energy the word model needs, and an open difference of about 1 dB

Total received energy of one ten-bit word over the noise density, for a failure of 10⁻³, all `[derived]`, this pass. Energy per bit is the total less 10 dB for ten bits, and the last column adds 1.59 dB (CT gives the end values; the rows between are derived here in the same way).

| Tones `N` | CALC Table 1 | CT Table B | CT less CALC | NC Part A | Per tone at threshold (CALC) | Energy per bit (CALC) | Above the Shannon limit |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 32 | 18.84 dB | 17.71 dB | −1.13 dB | 17.71 dB | +3.79 dB | 8.84 dB | 10.43 dB |
| 64 | 19.83 | 18.76 | −1.07 | 18.75 | +1.77 | 9.83 | 11.42 |
| 96 | 20.46 | 19.41 | −1.05 | | +0.64 | 10.46 | 12.05 |
| 320 | 22.52 | 21.53 | −0.99 | | −2.53 | 12.52 | 14.11 |
| 1,280 | 25.15 | 24.20 | −0.95 | | −5.92 | 15.15 | 16.74 |
| 3,200 | 26.99 | 26.05 | −0.94 | | −8.06 | 16.99 | 18.58 |

**The difference between CALC and CT is open.** CT's closed form needs 0.94 to 1.13 dB less than CALC at every size, and CT did not reconcile the two term by term ([CT §4.3][ct-43], [§14][ct-14] item 8). The models are:

- **CALC**: 1,024 candidate words from a random code book whose words can share tone positions; the true word must also pass an admission threshold set so that a word slot holding only noise is admitted with probability 10⁻⁴ (CALC's "quiet false admission per block"); failure counts missed admission and wrong words; semi-analytic, checked by Monte Carlo.
- **CT**: words whose tone positions are disjoint; a closed-form pairwise error (recalled from a textbook and checked by Monte Carlo in CT Table A); a union bound over 1,023 wrong words; no admission threshold.
- **NC**: the same pairwise model at an error of 10⁻⁶, no union bound and no admission threshold. It agrees with CT within 0.01 dB at 32 and 64 tones.

Both of CALC's additions raise the requirement, so the sign is as expected; the size has not been accounted for. The three agree on the growth with `N`: 5.32 dB from 64 to 1,280 tones in CALC and 5.44 dB in CT. None models the modem's scorer.

### 8.2 The noncoherent combining loss

Spreading the same information over more, weaker tones costs energy with this detector. Against a single detection, the total energy needed for a pairwise error of 10⁻⁶ rises by 1.8 dB at 8 tones, 3.5 dB at 32, 5.7 dB at 128, 9.6 dB at 1,024, 12.4 dB at 4,096 and 21.2 dB at 262,144. The local exponent of the gain from adding tones (the slope of the gain against the number of tones, both in decibels, between neighbouring tone counts) falls from 0.77 to 0.50, where 1 would be coherent `[derived]`, this pass ([NC §4.4][nc-44]). In the detection formulation (NC Part B: detection probability 0.9, false-alarm probability 10⁻⁶) the exact square-law values agree with Albersheim's radar approximation within 0.35 dB from 1 to 262,144 tones `[derived]`, this pass. [Richards (2010)][src-richards], opened, supports the trend and the limit of 0.5 at very low single-sample ratio; radar practice quotes 0.6 to 0.8 for its own range ([MathWorks page][src-mathworks], read through a summariser) `[documentation]` ([NC §4.1][nc-41]). Whether the loss appears depends on what is held fixed: adding copies of a tone of fixed length always adds energy and always helps, and cutting a word of fixed energy into more, shorter tones thins the energy and costs ([NC §15.1][nc-151]).

### 8.3 Capacity of noncoherent M-ary frequency-shift keying and the efficient per-tone ratio

NC computed the capacity of the textbook channel by Monte Carlo because the published tables could not be opened: equally likely tones, steady Gaussian noise, no fading, a receiver that knows the tone's signal-to-noise ratio; grid step 1 dB, statistical error about 0.1 dB, not compared with the published tables `[simulated]`, this pass ([NC §3.5][nc-35]).

| Tone positions | Lowest energy per bit | Reached at a per-tone ratio of | Capacity there | Share of the uncoded bits |
|---:|---:|---:|---:|---:|
| 2 | 6.6 dB | 3 dB | 0.44 bit per tone | 0.44 |
| 4 | 4.2 dB | 4 dB | 0.96 | 0.48 |
| 16 | 2.1 dB | 5 dB | 1.95 | 0.49 |
| 64 | 1.1 dB | 6 dB | 3.08 | 0.51 |
| 256 | 0.6 dB | 7 dB | 4.41 | 0.55 |

So there is a best code rate near one half, larger alphabets need less energy per bit, and **the efficient tone is several decibels above the noise**. For hard decisions Bar-David and Butman (1973), opened, find a best number of frequencies that never falls below 7 `[derived]` by the source, and that the normalised capacity is zero below a signal-to-noise ratio of `ln 2` per bit as the number of frequencies grows without limit `[proven]` in the source ([NC §3.1][nc-31]). Below the best ratio the capacity falls as the square of the per-tone ratio `s`: `C = (1 − 1/P) s² / (2 ln 2)` bits per tone, so the energy per bit needed is `2 ln 2 / ((1 − 1/P) s)` and grows without limit as tones weaken `[derived]`, this pass: 7.4, 11.4 and 21.4 dB at −6, −10 and −20 dB per tone for 256 positions (7.7, 11.7 and 21.7 dB for 16), an excess of 6.9, 10.9 and 20.9 dB over the best point of 256 positions; NC notes that its −6 dB figures slightly understate the requirement. The literature's design rule is to make each tone as long as the channel's coherence allows and only then to repeat (Butman and others 1976, [abstract and record][src-butman] only; [NC §3.2][nc-32]).

### 8.4 Where that leaves the word model

- On fading channels the least energy per bit is −1.59 dB whether or not the receiver knows the fading, and without that knowledge it is approached only by signalling that concentrates energy in rare, strong symbols `[proven]` (Verdú 2002, read as an abstract through an index record and second-hand through the introduction of Gursoy, Poor and Verdú, itself read through an automatic summary). On the noncoherent Rician fading channel with limited peakedness (a limit on how far the signal's energy may be concentrated in a few strong symbols) the least energy per bit, at vanishing spectral efficiency, is `(1 + 1/K) ln 2`, `K` being here the ratio of the fixed to the scattered component of the path; for Rayleigh fading, where `K` is zero, it is unbounded `[proven]`, read through an automatic summary ([Gursoy, Poor and Verdú 2005][src-gursoy]; [CT §4.1][ct-41]). Both results are for fading channels. For the channel without fading CT recalls, without opening a source, that orthogonal signalling with a growing number of positions reaches −1.59 dB with coherent or with noncoherent detection. That the limit is reached only with unbounded block length and either phase and gain knowledge or energy concentrated in strong symbols is CT's own reading of these results, which it gives without a label ([CT §4.1][ct-41], [§4.5][ct-45]). CT states the 10.4 to 18.6 dB gap to place the detector on the map, not as a gap that can be recovered ([CT §4.5][ct-45]).
- The noncoherent optimum itself sits 2.2 to 3.7 dB above the Shannon limit for 256 to 16 positions (derived here: 0.6 + 1.59 and 2.1 + 1.59). The compact coded waveforms have 32 or 64 positions per tone, not 256 ([synthesis brief, correction 6][synth]), so the rows for 16 and 64 positions are the ones that bracket them; NC's figures at 256 positions describe the textbook channel.
- At threshold the model word's tones are about 1 to 14 dB weaker than the efficient 5 to 6 dB of 16 to 64 positions (derived here: 5 − 3.79 for 32 tones against 16 positions; 6 + 8.06 for 3,200 tones against 64). With the margin intact they are `M` dB stronger.
- The two matters touch at one point. More, shorter placements per word cost combining loss, yet they are what reduces the fluctuation under scattered loss and the separation loss when few tones survive. CALC names this and does not evaluate it ([CALC §4.4][calc-44], [§5.3][calc-53]).

## 9. What is proven, what is derived here, what is only inferred

| Statement | Label | How read | Conditions | Section |
|---|---|---|---|---|
| A sum of `N` tone energies is noncentral chi-square with noncentrality equal to the total signal energy | `[proven]` | Standard property; channel model opened (Bar-David and Butman); CT's closed form recalled | Gaussian noise, equal and known level, independent bins | 2.1 |
| Energy rule: failure depends on the loss only through the energy that arrived in the tones where candidates differ; `M` dB covers any pattern leaving `10^(−M/10)` | `[derived]` (CT: `[proven; elementary]`) | This pass; no opened source states it for a lost signal | Conditions 1 to 8 of section 2.2 | 2 |
| Its numerical checks | `[simulated]`, `[derived]` | This pass | Two to 1,024 candidates, 8 to 320 tones | 2.1 |
| Separation loss and ambiguity when few tones survive | `[derived]` | This pass | Label equations drawn at random; loss independent of the key; geometry only | 2.3 |
| A universal code is reliable on every block-fading realisation outside outage | `[proven]`, asymptotic | Opened | Coherent; receiver knows gains; code across all blocks | 2.4 |
| At low signal-to-noise ratio that outage condition is the energy rule | `[derived]` | This pass (CT) | Same | 2.4 |
| Known loss costs between `5 log10(1/(1−p))` and `10 log10(1/(1−p))` dB | `[derived]` | This pass, three sources | Model of section 2; survivors summed | 3.1 |
| No decoder does materially better than the energy rule for a memoryless unflagged loss of weak tones | `[bound]`; `[simulated]`; the general statement is NC's `[review inference]` | This pass; CT's argument not reviewed | Loss independent from tone to tone; weak tones; up to a constant | 3.2 |
| Presence can be judged only over 0.3 to 0.65 of the tones of a decodable word | `[review inference]` on `[derived]` counts | This pass | Positions known; plain energy test | 3.3 |
| A per-block rule recovers part of the gain without being told | `[simulated]` | This pass; indicative | Gaussian block statistics; known loss probability | 3.3 |
| Capacity without state knowledge grows with the persistence of the state | `[proven]` | Abstract only (NC); stronger form recalled (CT) | Block-interference channel | 3.3 |
| A word carried only inside a span is lost with the span | `[proven]` | Elementary | Any decoder, any margin | 4 |
| Blockwise Singleton bound | `[proven]` | Proof read | Any code; blocks of symbols from a finite alphabet | 4 |
| Largest contiguous loss covered by groups: `(G/W)(1 − 10^(−M/10))` | `[derived]` | This pass, CT and CALC | Energy rule; even spreading inside a group | 4 |
| Streaming limit `T (1 − R)/R` | `[proven]` | Second-hand; the extension opened with the proof of its bound read, and its tightness opened | Erasures flagged; bursts well separated | 4 |
| A uniformly random keyed placement turns every fixed pattern into a random one | `[proven; elementary]` | This pass (CT's proof) | Uniform permutation; independent of the loss | 5.2 |
| Worst-word fluctuation figures | `[derived]`, `[bound]` | This pass | Probability 0.999 over the key; loss independent of the placement | 5.3 |
| For 96 tones of 1.28 s, striped words need more margin than unstriped words under each of four periodic gates; with 1,280 tones of 16 ms the layouts are within 0.2 dB | `[derived]` | This pass (CALC layout Table E) | Tone counts at the worst phase, every slot touched by a gate edge counted as lost; four long-tone and three short-tone gates; not decoding probabilities | 5.3 |
| Rates against oblivious, causal and omniscient loss | `[proven]`, `[bound]` | Opened introductions | Block length tending to infinity | 5.1 |
| Any `k` of `n`; `2t + e <= n − k` | `[proven]` | Classical; recalled, and opened for one code | Positions and dimensions known | 6.1 |
| Blockwise maximum-distance-separable codes are optimal on the block-erasure channel | `[proven]` | Opened | Noise-free surviving blocks; flags | 2.4 |
| Outer code with hard decisions guarantees `(1 − r)(1 − 1/m_i)` | `[derived]` | This pass (CT) | No interleaving; energy rule per word | 6.2 |
| An outer code is not a substitute for spreading at equal airtime | `[derived]` | This pass (CALC) | Two-state exponential obstruction; hard threshold; spreading perfectly even in continuous time | 6.2 |
| Even spreading equals the limit, the probability that the whole message kept `10^(−M/10)` of its energy | `[derived]` | This pass (CALC) | By construction of the same model; not shown for a layout of whole tones | 6.2 |
| Gains from a few parity words | `[derived]` | This pass (CALC) | Independence approximation, not a bound | 6.2 |
| Joint soft decoding across words would tolerate about `1 − r` | `[review inference]` | No source found | Not analysed | 6.3 |
| Failure of random linear fountain codes over 1,024 elements | `[bound]` | Second-hand | Maximum-likelihood decoding; flags | 6.1 |
| A rateless code without feedback is a fixed-rate code | `[review inference]` | | | 6.1 |
| −1.59 dB per bit; −1.57 dB needs 10⁶ bits | `[proven]` | Recalled and second-hand; abstract only | Gaussian noise; no feedback | 7 |
| No one-way fixed-rate code has zero outage | `[proven]` | Opened | Block fading; no transmitter knowledge | 7 |
| No layout or code exceeds the limit `10^(−M/10)` for a loss beyond the margin | `[derived]` (CT's D2: `[proven]`) | This pass (CALC, CT) | A receiver that adds energies without knowing the loss; a receiver that knows the loss covers more | 6.2, 7 |
| Unknown timing has a price in energy | `[proven]` | Abstract only | | 7 |
| No code over the message helps a receiver that cannot find it | `[review inference]` | CT's reading (D5) | | 7 |
| A fade and the end of a transmission cannot be told apart from the absent interval | `[review inference]` | | A completion rule based on quiet; a code could expose the difference only if its structure shows that the message is incomplete | 7 |
| Combining loss and required energy by tone count | `[derived]` | This pass; trend supported by an opened memorandum | Models of section 8.1 | 8 |
| Capacity minima of noncoherent M-ary frequency-shift keying | `[simulated]` | This pass; not compared with published tables | No fading; receiver knows the per-tone ratio | 8.3 |

## 10. Gaps between what is proven and what the modem needs

CT's table, kept whole ([CT §9.5][ct-95]). "The brief" is the research brief.

| What the theory assumes | What the brief describes | Status |
|---|---|---|
| The receiver knows the timing of every symbol | Blind acquisition of timing, frequency and drift | Open. D5 says there is a price; none of the erasure theorems includes it |
| Erasures are flagged | Lost tones are noise at the usual level | Closed for equal-weight energy sums (A1). Open for the real scorer, which normalises and clips (CALC) |
| Block length tends to infinity | Ten-bit words of 32 to a few thousand tones, 1 to 130 words | Partly closed: exact error formulas for the energy sum; maximum-distance-separable codes have no length penalty; sampling fluctuation quantified (section 5.3 here). Not closed for joint decoding across words |
| The receiver knows the gains (coherent theory) | Mostly noncoherent energy detection | A1 is the noncoherent counterpart. No noncoherent counterpart of the universal-code theorem (A2) was found in this pass |
| Losses are independent, Rayleigh or two-state | Long-tailed, non-stationary obstruction (other reviews) | Open here; the theorems on arbitrary patterns do not need a law, the outage figures do |
| Code dimensions are known | No header, no length field | Open (C5) |
| Noise is stationary | Transponder gain changes, interference | Open (D7) |
| The receiver starts at the first block (Erez and others) | A receiver may join late | Covered in principle by "any `k` of `n`" codes (C1), given positions |
| Unlimited decoder | A computational ceiling that is the first design objective | Not treated in CT (left to the review of interleaver constructions) |

## 11. What this means for interruption tolerance

*Inference, and no design.* This note has no durations of its own. It says what theory gives for a loss of each length, set against the five scales of the layout in the [synthesis brief][synth-scales]; how often losses of each length occur is in the notes on the phenomenon.

| A loss that is | Scale | What the theory of this note says |
|---|---|---|
| Much shorter than a tone (tones are 16 ms to 1.28 s; thousands of seconds below 9 kHz) | Tone | It attenuates every tone alike and causes no shortfall between words. The energy rule charges the mean power lost, unless the receiver integrates coherently across it, in which case it costs twice in decibels (section 2.3). A fade comparable with a tone lies between this row and the next ([CALC §4.4][calc-44]) |
| Between a tone and a stripe (stripe: 0.1 s to 9 s at width seven) | Stripe | It falls on single tones of whichever words hold those slots. Each word's share fluctuates about the message's, by an amount set by the tones the word has left: 2.35 dB for the worst of 64 words of 96 tones at a loss of half, 0.54 dB for 1,280 tones `[bound]`, for a random order in each stripe (section 5.3). A random order does not remove this. Whether a placement balanced by construction, or more and shorter placements per word, would remove it was not evaluated ([CALC §4.4][calc-44]); the one unmixed order calculated, a round robin, avoids the draw and loses a whole word when a periodic loss has the stripe period. For few-tone long words a short repeated loss costs striped words more than unstriped ones: with 96 tones of 1.28 s, 0.2 to 1.8 dB more margin in groups of seven and 0.2 to 1.1 dB more in a whole-message layout under every periodic gate calculated, in tone counts; with 1,280 tones of 16 ms the layouts are within 0.2 dB `[derived]` (section 5.3). Near threshold the receiver cannot learn a loss this short (section 3.3) |
| Between a stripe and a group span (span up to 143 s, 287 s, 573 s or 1,024 s by profile; 860 s for seven words of 96 tones of 1.28 s) | Word and group | One contiguous loss costs every word of the group the same share within one tone slot (3.10 dB against 3.01 dB for half, 96 tones per word). For the energy-summing model, under the conditions of section 2.2, margin then converts to tolerated loss decibel for decibel, up to a loss of `(1 − 10^(−M/10))` of the group span at its worst position; a longer loss that falls inside one group can fail (section 4). This is where striping wins: a word sent unstriped is lost by a loss as long as itself. A repeated loss is not covered by that statement: with 20 s off in every 60 s, which is longer than a stripe of seven words of 1.28 s tones, the worst word of 96 tones in groups of seven needs 2.26 to 2.34 dB where the average loss is 1.76 dB and an unstriped word needs 2.04 dB (section 5.3). A loss this long is the kind a receiver can partly learn, for a gain of at most 1.5 dB at a loss of half (section 3) |
| Longer than a group span | Message | At its worst position, on one group, it leaves the words of that group nothing, whatever the margin. The largest contiguous loss covered at every position is `(G/W)(1 − 10^(−M/10))` of the message, which is `(1 − 10^(−M/10))` of one group span (section 4). Only tones or code symbols outside the lost span can restore those words, which means a span as long as the message or a code across words; the two answer different losses (section 6) |
| Comparable with the whole message, or longer | Beyond the layout | Outage, in two statements that must be kept apart. The strict one is a theorem and names no figure: when the channel can be bad for the whole transmission and there is no feedback, no fixed-rate code has zero outage `[proven]`, opened (D4). The figure is for one detector: for a receiver that adds energies without knowing the loss, a message of which less than `10^(−M/10)` arrives is beyond the margin, and no layout or code can exceed that limit with that detector and margin `[derived]` (D2; [CALC §3][calc-3]). A receiver that is told which tones were lost covers more in the model of section 3.1: 64.1 to 74.9 % at 3 dB, and 98.8 to 99.7 % at 13 dB for words of 320 tones or more. Near the edge failure rises over a few decibels (section 7) |
| At the end of the message, as long as the quiet rule | Beyond the layout | It gives the same observations as the end of the transmission (section 7). A fade of 3 dB over a slot already scores quiet 39 to 46 % of the time in NC's illustration |
| Before the receiver has found the message | Beyond the layout | Outside every erasure theorem read. A code with the "any `k` of `n`" property covers a late start in principle, given the positions of the words it holds. That no code over the message helps when the surviving part is too weak to be found is CT's `[review inference]` (D5) |

Three consequences, all `[review inference]`. First, the evidence locates the gap between the margin chosen and the interruption tolerated in how a loss is distributed over word decisions, not in the combining rule ([NC §11.6][nc-116]). Second, where words are few-toned and long, as at 96 tones of 1.28 s, the exact exchange of the model is limited in three ways by the count of tones. At large margins the few surviving tones separate the true word from its nearest rival less well, and this does not depend on the layout across words (section 2.3; [CALC §5.3][calc-53]). Words striped together fluctuate about the message's share under a scattered loss, which a single word does not (section 5.3). And under a repeated fade the striped layouts need 0.2 to 1.8 dB more margin, in tone counts, than unstriped words, in every gate calculated, while striping wins against a loss as long as a word (section 5.3). Third, a coherent branch loses twice the decibels of an energy-summing branch under an unknown loss, so where both exist the energy-summing branch is the one that degrades in proportion to the energy lost.

## 12. Contradictions and doubts

Items 1 to 13 are CT's ([CT §14][ct-14]), 14 to 26 are NC's ([NC §15][nc-15]), and 27 to 38 were found in writing this note. Items 39 and 40 were added on 26 December 2026 from the [independent audit][audit] of this note, and items 10, 30 and 31 were revised then.

| No. | Between | The difference | How it stands |
|---:|---|---|---|
| 1 | Sources on adversaries | A causal chooser costs more than an oblivious one for binary symbols (`1 − 2p` against `1 − p`); for a large alphabet erasures cost `p` in every model, and a causal chooser is as strong as an omniscient one for replaced symbols | Consistent once alphabet and flagging are kept apart. "Any half is the limit" must not be carried from binary symbols to ten-bit words with flags |
| 2 | Guillén i Fàbregas 2006; Boutros and others 2010 | Is a blockwise maximum-distance-separable code enough? Exactly optimal on the block-erasure channel; necessary and not sufficient on noisy block-fading channels | Both right. The second applies when surviving blocks are noisy, which is this modem's case |
| 3 | Tse and Viswanath, Erez and others; CALC Table 1, CT Table B | Repetition is nearly optimal at low rate with coherent combining, yet spreading over more noncoherent tones costs 5.3 to 5.4 dB from 64 to 1,280 tones | No conflict: coherent with known gains against noncoherent. "Repetition is free at low signal-to-noise ratio" must not be carried to energy summation |
| 4 | Guillén i Fàbregas and Caire 2006, reference list | It gives Knopp and Humblet's paper the volume and pages of another paper | Boutros and others and Crossref give 46(1):189-205, 2000 |
| 5 | Lázaro, Garrammone and Liva, preprint | The digital object identifier (DOI) printed on the preprint is not registered | The registered one is in [CT §10][ct-10] |
| 6 | CT's scope; source | The scope names "Zummo and Stark 2006"; the paper is Zummo, Yeh and Stark, November 2005 | Corrected in CT |
| 7 | CT's scope; sources | The scope writes the Singleton bound with `R`; the sources divide `R` by the bits per symbol | They agree when `R` is the normalised rate |
| 8 | CT; CALC | CT's required energy is about 1 dB below CALC Table 1 | Open (section 8.1) |
| 9 | Research brief; CALC Table 1 | The brief says a tone is often far below the noise in its bin. At threshold a tone is between +3.8 and −8.1 dB, and 13 dB stronger with a 13 dB margin intact | The sentence describes the threshold with many tones per word `[review inference]`. It bears on section 3.3 |
| 10 | Senses of "any half" | Exact for the energy sum, under the conditions of section 2.2 and given that each word's retained share equals the message's; in probability over a key; literal only for a code across words | Three senses, not to be merged (section 5) |
| 11 | CT's own derivations | The small-signal law, the chi-square bound and the mismatched coherent bound were derived by CT and not checked against a source | NC is to be preferred where it gives exact curves; the two agree on the small-signal law |
| 12 | CT's recalled statements | Compound and arbitrarily-varying-channel theorems, Ahlswede's dichotomy, erasure-channel dispersion, the Gallager bound, burst erasures of cyclic codes, generalised minimum distance decoding, McEliece and Stark's result | Standard, none verified in this pass |
| 13 | CT's reading | Several pages were read through an automatic summariser; the Wikipedia summary of the arbitrarily varying channel was partly garbled | CT's formulas there are the standard ones, not the page's |
| 14 | Lee, French and Miller, Levitt, Viterbi, Richards; Gulliver and Felstead 1993 | Is the noncoherent combining loss real? The last call it a misconception | Resolved by what is held fixed: energy per repetition or energy per bit (section 8.2) |
| 15 | Richards; MathWorks page | Is the integration exponent 0.5? Radar quotes 0.6 to 0.8 and an example of 0.83 | No conflict: overall exponents near 0 dB per sample against the local exponent of 0.50 to 0.53 for tones 10 to 20 dB below the noise |
| 16 | Stark, Pursley, Keller, Baum, Kwon; Gulliver and Felstead; Cheun and Stark | Does knowledge of the channel state help? Valued by the first group, though Kwon finds imperfect and perfect knowledge equivalent with soft decisions; found of little value by the second once good nonlinear combining is used; and erasing with perfect knowledge found worse than hard decisions by the third | Knowledge is worth most where loud symbols would otherwise dominate; a merely weak symbol is better weighted than erased. For a lost signal the value is at most `5 log10(1/(1−p))` dB |
| 17 | Levitt 1985; Levitt's companion paper; Crepeau 1990; Pursley and Stark 1985 | The 3 dB cost of a worst-case concentrated interferer under best repetition | It holds for one order of play, without fading, from bounds the last source calls very poor for M-ary signalling. Quote it with those three qualifications, and not as the cost of a given share lost |
| 18 | NC; the brief as NC reports it | A lost symbol is the milder case than a jammed one | Supported for plain summation. Not for obtaining knowledge: a jammed symbol announces itself, a lost weak tone does not. The sentence is not in the research brief as filed |
| 19 | Research brief; NC | "Any half of the message" includes the first or the middle half, which removes whole words | No combining rule addresses that; within a word the target is met exactly in the model |
| 20 | Research brief; NC | The receiver has coherent branches where the path allows | The energy-sum results do not transfer to them (section 2.3) |
| 21 | Research brief; capacity literature | Tones far below the noise, against an efficient point several decibels above it | The gap is an energy-per-bit penalty. Whether the modem's tones are as long as coherence allows is a question for other reviews |
| 22 | NC's reading of Levitt 1985 and of a 1997 thesis | Both were read as extracted text of scans. The error rate attached to Levitt's 35 dB example differs between body text and a scanned caption | NC followed the body text |
| 23 | NC's reading of the MathWorks page | Read through a page summariser | To be re-read at the address before being relied on in detail |
| 24 | NC's attributions | A 1981 conference paper is attributed to Stark, and two statements to his thesis, on search-result summaries | Not confirmed |
| 25 | NC's per-block rule | Simulated with Gaussian block statistics and a known loss probability | Ranking robust, decibels indicative |
| 26 | NC's identifiers | Fifteen DOIs were seen in an index record and not at the registry | Listed in section 13 |
| 27 | NC; CT with CALC | NC places the modem in the small-signal regime; CALC Table 1 puts a word of 32 to 320 tones at +3.8 to −2.5 dB per tone at threshold and `M` dB higher with margin | The weak-tone limits (1.5 dB gain at a loss of half) are limits. At 64 to 1,280 tones the gain is 1.0 to 1.3 dB |
| 28 | CT §8.5; NC §7.4 | A loss of several tones is detectable in principle, against side information existing only at the scale of a large part of a word | Reconciled in section 3.3: NC's fraction is of the tones needed at that per-tone ratio |
| 29 | CT Table D; CALC §4.2 | Hypergeometric and binomial fluctuation differ by 0.13 to 1.56 dB at two words for a loss of half, and by up to one surviving tone at 16 words for deeper losses | Different layouts and laws (section 5.3). CT's statement that they agree is shown for 64 words |
| 30 | CT §7.2; CALC output | CT quotes the gain from parity words as 0.8 to 2.4 dB for 16 to 64 words of 96 tones | The output gives 0.28 dB for 16 words at a loss of half; 0.84 and 2.43 dB are the 64-word rows (section 6.2). CALC §4.3 first gave the range without saying that it was for 64 words; since its correction of 26 December 2026 it gives 0.28 and 1.60 dB for 16 words at 3 dB and 6 dB lost |
| 31 | CALC §4.3 as first written; its output | It said without limit that parity words "do not help a short message", and gave only 0.06 dB at 1,280 tones. That was true at a loss of half only: at three quarters lost one parity word helps four 96-tone words by 0.41 dB, and the 1,280-tone gain is 0.20 dB | Corrected in CALC on 26 December 2026, after this note was written; the output was right and is unchanged. CALC §4.3 now limits both statements to a loss of 3 dB. It gives, for four words of 96 tones, a gain from one parity word of 0.41 dB at 6 dB lost and 3.01 dB at 10 dB lost, and for 64 words of 1,280 tones a best gain of 0.06 dB at 3 dB lost, 0.20 dB at 6 dB lost and 0.53 dB at 10 dB lost (section 6.2) |
| 32 | CT §8.5; NC §5.5 | CT recalls that capacity without state knowledge approaches that with it; NC's abstract says only that it grows with memory | The weaker form is the one read |
| 33 | CT D7; its support | D7 is labelled `[proven]`; the support is CALC Table 5 `[derived]` and CT's own bound | This note uses `[derived]` |
| 34 | CT §4.2 text; CT Table I | The text calls the bound vacuous from about 0 dB per tone; the table has 1.28 nats at 0 dB, below the 3.47 nats a 32-position tone can carry, and exceeds that at its next row, 5 dB | The table is followed (section 3.2) |
| 35 | CT §4.4, NC Part H; CALC §5 | A floor of two surviving tones for 32 positions; NC's 32-tone entries at 13 and 20 dB leave one tone | Two tones leave the word ambiguous in 69 % of cases; entries near the floor are not attainable |
| 36 | NC §11.6; CALC §5 | "13 dB for any 95 percent" is exact in the model | For 96-tone words five tones are left, with a separation loss of 2.2 dB at the median and 4.0 dB in one case in ten |
| 37 | CALC §1.1; CT §4.3, NC §12 | CALC's statement treats a wrong word as reading noise | CALC's later condition 6 and section 5 correct the reach of the statement at large losses |
| 38 | Research brief; synthesis brief | Order inside a word, the width limit, the 26 December join time, spreading in long holds, the default margin, and the bits per label | The synthesis brief's six corrections apply; this note uses 3 dB and 13 dB as corrected. The sixth was added after the writers had the list: a label has five bits at 32 positions and six at 64 on the compact coded waveforms, as CALC §5 assumes, so NC's figures at 256 positions are textbook figures and not the coded waveforms' |
| 39 | CALC §3; CALC §2, layout Table E | CALC §3 as first written, and this note with it, said that even spreading reaches the limit in every cell. The equality belongs to a model that spreads a word perfectly evenly in continuous time. In tone counts, words of 96 tones of 1.28 s under a periodic gate need 0.2 to 1.8 dB more margin when striped in groups of seven, and 0.2 to 1.1 dB more in the whole-message layout, than when sent unstriped, under every gate calculated | CALC §3 now says "by construction" and that the equality does not show that a layout of whole tones reaches the limit; CALC §2 now tables the comparison. The conclusion that even spreading equals the limit holds in energy terms, and within one tone slot for one contiguous loss (3.10 against 3.01 dB). It does not hold in tone counts for few-tone words under repeated fades. With 1,280 tones of 16 ms the layouts are within 0.2 dB (sections 5.3 and 6.2) |
| 40 | CT D4; CT D2, CALC §3 and CT Table C | D4 ends, under the label `[proven]` and without a condition, "A loss of the whole message, or of all but less than `10^(−M/10)` of it, is lost". D2 and CALC §3 state that figure for the energy-summing detector, and CT Table C has a receiver that knows the loss covering 64.1 to 74.9 % at 3 dB | The theorem in D4 is that no fixed-rate one-way code has zero outage; it names no figure. The figure `10^(−M/10)` is `[derived]` for a receiver that adds energies without knowing the loss (sections 7 and 11) |

## 13. What this note does not establish

**About the receiver and the modem** ([CT §11][ct-11]; [NC §12][nc-12]; [CALC, closing section][calc-not]).

- **Anything about the real receiver.** The energy rule is exact for plain equal-weight energy summation only, under the conditions of section 2.2. The modem's scorer, which normalises and clips, its coherent branches, its admission and quiet decisions and its blind search over timing, frequency, drift and several layouts were not examined or modelled.
- **How the real code distributes a loss.** A random code book stands in for the keyed code in CALC sections 1 to 4. Section 5 models the label equations of one waveform family, drawn at random, and gives geometry only; the long-hold, hopped and sub-9 kHz forms build their labels differently. How the label code and copy order distribute a loss over competing words was not examined.
- **Acquisition from a fragment, and its cost.** Only the abstract of one paper on communication without known timing was read. Nothing quantifies the search the modem performs.
- **The end of a message.** Theory names the problem and offers tests; no tested procedure for ending a message without an end marker on a fading path was found.
- **A wire format.** The whole-message layout and the outer code are models. How a receiver that does not know the message length would find them, and at what cost, is not estimated.
- **That a layout of whole tones reaches the limit of even spreading.** The equality of section 6.2 holds by construction of a model that spreads a word perfectly evenly in continuous time ([CALC §3][calc-3]). In tone counts, few-tone words fall short of it under repeated fades (section 5.3), and that was calculated for four periodic gates at the worst phase only.
- **What a placement balanced by construction, or more and shorter placements per word, would give under scattered or repeated loss.** CALC names both as ways out and evaluates neither ([CALC §4.4][calc-44]).
- **Receiver computation and memory.** Not treated in these sources.
- **How losses behave in nature.** Every pattern here is arbitrary within a budget or idealised; CALC's two-state exponential process is a textbook stand-in, and measured blockage durations are long-tailed.
- **Whole-word loss in NC.** NC addresses no loss that removes one or more whole words; sections 4 to 6 of this note rest on CT and CALC for that.
- **Anything measured about signal loss in a noncoherent coded system.** The statements for a lost signal are calculations and simulations in a textbook model. The model excludes interference, an unequal or drifting noise level, fading within a tone, frequency and timing error, leakage between bins, and normalisation by a level estimated from the same data. Error targets and detection settings are illustrative and are not the modem's.

**About the theory.**

- **That any structure is best.** The theorems bound what is possible and show what particular structures guarantee. They do not show that spreading over the whole message, an outer code, or their combination is the best achievable for this modem, and better structures may exist. In particular no result was found for a short, noncoherent, blind transmission that is at once near the energy rule for partial losses and literal for the loss of whole spans.
- **A noncoherent universal-code theorem.** The statement that one code is reliable on every realisation outside outage was read only for coherent reception with gains known.
- **A converse for unflagged loss with memory.** CT's bound is its own, holds only for losses independent from tone to tone, and fixes the exchange only up to a constant. Losses with memory are the losses the operator describes, and for them no bound was obtained.
- **The joint soft decoder across words.** Its tolerance is an inference with no analysis, cost estimate or source.
- **Numbers for finite interleaving of real codes** (Lapidoth 1994; Zummo, Yeh and Stark 2005), and **the energy penalty of short blocks as a curve**, with its noncoherent counterpart: not obtained.
- **Stark's capacities, cutoff rates, best code rates and worst-case fractions** for M-ary frequency-shift keying, and the decibel difference between reception with and without knowledge of the interference: Parts I and II were read as abstracts, and no number from them appears here.
- **The decibel gaps between combining rules** (clipped, self-normalising, noise-normalised, ratio-statistic, product, order-statistic) and the ideal: in figures that were not seen.
- **The published capacity tables.** NC's capacities are Monte Carlo estimates with about 0.1 dB of statistical error and were not compared with them.

**About the reading.**

- **Stated from memory, not verified** (CT): the compound-channel and arbitrarily-varying-channel theorems; Ahlswede's dichotomy and the small shared randomness it needs; Shannon's limit and its attainment by orthogonal signalling; the erasure-channel dispersion; the errors-and-erasures condition and the extended Reed-Solomon lengths; the burst-erasure capability of cyclic codes; the Gallager bound; generalised minimum distance decoding; mismatched decoding (Merhav and others); McEliece and Stark's result in its stronger form; the variance of stratified sampling; the closed-form pairwise error (checked by Monte Carlo). NC recalls, unverified and unused here, a best mean energy per branch of about three times the noise density for noncoherent diversity in Rayleigh fading.
- **Read as abstracts or records only** (CT): Yang and others 2014; Polyanskiy, Poor and Verdú 2011; Chandar, Tchamkerten and Tse; Dey, Jaggi, Langberg and Sarwate 2013; Langberg 2006; Lapidoth and Shamai 2002; Verdú 2002; Zummo, Yeh and Stark 2005; Forney 1971. Read through an automatic summary: Gursoy, Poor and Verdú 2005; two Wikipedia pages; García Villalba and others 2011. Formula symbols were lost in the text extraction of Guillén i Fàbregas and Caire's Theorem 1 and of two equations of Tse and Viswanath.
- **Second-hand** (CT): Martinian and Sundberg 2004, through Badr and others and Fong and others; Reiger 1960, through a Wikipedia page and García Villalba and others, both read through an automatic summary; Liva, Paolini and Chiani 2010, through Lázaro and others; Singleton 1964, through Knopp and Humblet. **Opened in part** (CT): the three papers on adversaries (abstracts with introductions, or theorems with a proof outline); Guillén i Fàbregas 2006, sections I to III; Fong and others 2018, three subsections ([CT §10][ct-10]).
- **Cited with no reading recorded** (CALC): Hoeffding 1956, the theorem under the binomial bound of section 5.3, which CALC labels `[proven]`.
- **Read as abstracts only** (NC): every item 9 to 50 of [NC §10][nc-10], among them Stark 1985 Parts I and II and his Rician paper; McEliece and Stark 1984; Stark and McEliece 1988; Pursley and Stark 1985; Keller and Pursley 1987 and 1989; the Lee, French, Miller, Kim and Kadrichu series; Viterbi 1982; Baum and Pursley 1992; Kwon 1990; Crepeau 1990; Butman and others 1976; Omura and Levitt 1982; Kang and Stark 1998; Cheng, Valenti and Torrieri 2007 and 2008; Valenti and Cheng 2005; Guillen i Fabregas and Grant 2007; Albersheim 1981; the change-detection and satellite-navigation papers. Second-hand or from a snippet: Viterbi and Jacobs 1975, Houston 1975, Stark's 1982 thesis, the 1981 conference paper, and the Handbook of Simon, Omura, Scholtz and Levitt. Sources named and not opened at all are listed in [CT §13][ct-13] and [NC §14][nc-14].
- **Identifiers NC saw only in an index record**, not at the registry ([NC §15.6][nc-156]): 10.1109/JSAC.1985.1146253, 10.1109/TCOM.1985.1096223, 10.1109/TCOM.1985.1096224, 10.1109/18.2642, 10.1109/TCOM.1984.1096018, 10.1109/MILCOM.1983.4794654, 10.1109/MILCOM.1995.483273, 10.1109/TCOMM.2008.060549, 10.1109/TCOM.1976.1093213, 10.1109/JSAC.1985.1146252, 10.1109/49.56382, 10.1109/49.56393, 10.1155/2018/7318043, 10.1109/25.155973, 10.1109/AERO.2013.6496816. The pass's later [identifier check][ids] found each of the fifteen registered at Crossref under the title NC gives, where NC gives one. That confirms that the identifiers exist; it does not confirm volumes, pages or what NC reports of the papers.

## 14. Open questions

1. **How far does the real scorer depart from the energy rule?** It normalises and clips, and no result here covers it. This is the first gap of section 10.
2. **Why does CALC need about 1 dB more than CT and NC for the same word?** The admission threshold and the shared positions of a random code book point the right way; their sizes have not been separated (section 8.1).
3. **What does an unflagged loss with memory cost, and what can a receiver recover from it without being told?** The memoryless bound and one simulated per-block rule are all there is.
4. **What would a decoder that keeps every word's scores gain across words, and what would it cost to run?** No analysis or source at 1 to 130 ten-bit words.
5. **Is there a noncoherent counterpart of the universal-code theorem**, or a result for a short blind transmission that meets the energy rule for partial losses and the literal guarantee for whole spans?
6. **What does not knowing the timing cost under loss?** The one abstract read gives a form, not a figure.
7. **How long a fade must the end-of-message rule ride through?** Theory makes the window explicit; the durations are in the other notes.
8. **Are the modem's tones as long as the path's coherence allows?** The capacity results make this the condition for avoiding the tone-weakness penalty of section 8.3; it is a question for the propagation and repository reviews.
9. **What do more and shorter placements per word, or a placement balanced by construction, give under scattered loss?** CALC names both and evaluates neither. Its layout Table E has one unmixed order, a round robin, which avoids the random draw and loses a whole word when a periodic loss has the stripe period (section 5.3).
10. **How does a particular key's code behave when few tones survive?** CALC's figures are for equations drawn afresh in each trial.

Searches the reviews did not run, which would bear on these ([CT §12][ct-12]; [NC §13][nc-13]):

- noncoherent block-fading outage and diversity with square-law combining, for example Stark's work on frequency-hopped coded systems;
- soft-decision or list decoding of Reed-Solomon codes at short length (Koetter and Vardy; ordered-statistics decoding), and joint decoding of concatenated codes with orthogonal inner signalling;
- codes for channels with unknown or random start time beyond the one abstract (Tchamkerten, Chandar and Wornell on strong asynchronism; frame-synchronisation bounds);
- finite-block-length bounds for noncoherent orthogonal signalling and for block fading with few blocks;
- unequal error protection, priority encoding transmission and multiple-description approaches to graceful degradation;
- the RaptorQ specification's failure probabilities at small block size;
- a citable source for the burst-erasure capability of cyclic codes, the text of Gallager's bound, and Wesel and Cioffi (1995) on the Singleton bound with finite interleaving;
- the Handbook's treatment of pulsed interference with interleaving;
- the radar texts (Marcum and Swerling, DiFranco and Rubin, Barton, Skolnik) on the loss from integrating noise-only samples with signal samples, and any radar treatment of counting threshold crossings at per-sample ratios far below 0 dB;
- best diversity for noncoherent orthogonal signalling in Rayleigh fading (Pierce; Wozencraft and Jacobs);
- Hagenauer and Lutz on erasure declaration for mobile satellite channels;
- signal blockage during long noncoherent accumulation in satellite-navigation receivers;
- end-of-transmission and departure detection in spectrum sensing, and hang-time rules in voice and packet systems;
- flight results of the Deep Space One beacon experiment and the Mars Science Laboratory entry report beyond its abstract;
- order-statistic and product combining by name, and the amateur weak-signal literature beyond one paper.

[ct]: reviews/review-coding-theory-erasure-outage-and-margin.md
[ct-out]: reviews/scripts/review-coding-theory-erasure-outage-and-margin.out.txt
[ct-21]: reviews/review-coding-theory-erasure-outage-and-margin.md#21-the-model-and-the-outage-probability
[ct-22]: reviews/review-coding-theory-erasure-outage-and-margin.md#22-diversity-order-and-the-blockwise-singleton-bound
[ct-23]: reviews/review-coding-theory-erasure-outage-and-margin.md#23-the-block-erasure-channel-blockwise-mds-codes-meet-the-outage-limit
[ct-25]: reviews/review-coding-theory-erasure-outage-and-margin.md#25-low-signal-to-noise-ratio-outage-becomes-a-condition-on-energy
[ct-26]: reviews/review-coding-theory-erasure-outage-and-margin.md#26-what-this-implies-here-review-inference
[ct-33]: reviews/review-coding-theory-erasure-outage-and-margin.md#33-loss-of-a-share-p-of-the-symbols-by-what-the-adversary-knows
[ct-34]: reviews/review-coding-theory-erasure-outage-and-margin.md#34-what-a-keyed-pseudo-random-placement-buys-in-these-models
[ct-41]: reviews/review-coding-theory-erasure-outage-and-margin.md#41-capacity-per-unit-energy
[ct-42]: reviews/review-coding-theory-erasure-outage-and-margin.md#42-the-exchange-between-lost-symbols-and-decibels-depends-on-the-shape-of-the-per-symbol-information
[ct-43]: reviews/review-coding-theory-erasure-outage-and-margin.md#43-the-exact-property-of-equal-weight-energy-summation
[ct-44]: reviews/review-coding-theory-erasure-outage-and-margin.md#44-what-knowledge-of-the-loss-is-worth
[ct-45]: reviews/review-coding-theory-erasure-outage-and-margin.md#45-finite-block-length
[ct-51]: reviews/review-coding-theory-erasure-outage-and-margin.md#51-the-singleton-bound-and-reed-solomon-codes
[ct-52]: reviews/review-coding-theory-erasure-outage-and-margin.md#52-burst-correcting-block-codes
[ct-53]: reviews/review-coding-theory-erasure-outage-and-margin.md#53-the-classic-bursty-channel
[ct-54]: reviews/review-coding-theory-erasure-outage-and-margin.md#54-streaming-codes-the-price-of-a-limited-span
[ct-55]: reviews/review-coding-theory-erasure-outage-and-margin.md#55-what-this-implies-here-review-inference
[ct-6]: reviews/review-coding-theory-erasure-outage-and-margin.md#6-rateless-and-fountain-codes-at-short-length
[ct-64]: reviews/review-coding-theory-erasure-outage-and-margin.md#64-rateless-coding-on-gaussian-and-fading-channels
[ct-65]: reviews/review-coding-theory-erasure-outage-and-margin.md#65-what-this-implies-here-review-inference
[ct-71]: reviews/review-coding-theory-erasure-outage-and-margin.md#71-concatenation-and-generalised-minimum-distance-decoding
[ct-72]: reviews/review-coding-theory-erasure-outage-and-margin.md#72-what-declaring-whole-words-lost-gives-up
[ct-73]: reviews/review-coding-theory-erasure-outage-and-margin.md#73-finite-interleaving-depth-how-evenly-a-random-placement-samples-the-message
[ct-82]: reviews/review-coding-theory-erasure-outage-and-margin.md#82-adversarial-view-the-factor-disappears-when-the-corruptor-cannot-see-the-symbol
[ct-83]: reviews/review-coding-theory-erasure-outage-and-margin.md#83-mismatched-decoding-a-coherent-receiver-that-assumes-no-loss
[ct-85]: reviews/review-coding-theory-erasure-outage-and-margin.md#85-can-the-loss-be-learned
[ct-9]: reviews/review-coding-theory-erasure-outage-and-margin.md#9-what-the-literature-supports-about-the-four-claims
[ct-91]: reviews/review-coding-theory-erasure-outage-and-margin.md#91-claim-a-with-spreading-over-the-whole-message-any-loss-that-leaves-10-m10-of-the-energy-is-tolerated
[ct-92]: reviews/review-coding-theory-erasure-outage-and-margin.md#92-claim-b-an-interleaver-spanning-only-part-of-the-message-cannot-achieve-that
[ct-94]: reviews/review-coding-theory-erasure-outage-and-margin.md#94-claim-d-what-no-code-can-achieve
[ct-95]: reviews/review-coding-theory-erasure-outage-and-margin.md#95-gaps-between-what-is-proven-and-what-the-modem-needs
[ct-10]: reviews/review-coding-theory-erasure-outage-and-margin.md#10-sources-and-how-each-was-read
[ct-11]: reviews/review-coding-theory-erasure-outage-and-margin.md#11-what-this-review-does-not-establish
[ct-12]: reviews/review-coding-theory-erasure-outage-and-margin.md#12-searches-not-run
[ct-13]: reviews/review-coding-theory-erasure-outage-and-margin.md#13-sources-named-but-not-opened
[ct-14]: reviews/review-coding-theory-erasure-outage-and-margin.md#14-contradictions-and-doubts
[nc]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md
[nc-out]: reviews/scripts/review-noncoherent-mfsk-partial-loss-and-combining.out.txt
[nc-21]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#21-the-detection-statistic-theorem
[nc-23]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#23-what-is-different-when-the-signal-not-the-noise-changes
[nc-31]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#31-bar-david-and-butman-1973-opened
[nc-32]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#32-butman-bar-david-levitt-lyon-and-klass-1976-abstract-only
[nc-35]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#35-capacity-computed-for-this-review
[nc-41]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#41-radar-integration-richards-2010-opened-mathworks-page-opened
[nc-44]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#44-the-loss-computed-exactly-and-the-pattern-independence-result
[nc-45]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#45-half-the-tones-lost-against-all-tones-3-db-weaker
[nc-55]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#55-channels-with-block-interference-abstracts-only
[nc-61]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#61-the-rules-and-what-each-needs
[nc-63]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#63-what-transfers-to-signal-loss
[nc-73]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#73-soft-information-for-a-reed-solomon-coded-64-tone-weak-signal-mode-franke-and-taylor-2016-opened
[nc-74]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#74-what-side-information-is-practical-when-each-tone-is-below-the-noise
[nc-83]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#83-deep-space-tones-under-dynamics-and-fading-satorius-and-others-2003-opened
[nc-91]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#91-what-change-detection-theory-offers-abstracts-only
[nc-92]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#92-what-this-means-for-a-signal-that-disappears-and-may-return
[nc-93]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#93-how-a-faded-slot-looks-to-an-energy-test
[nc-10]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#10-sources-and-how-each-was-read
[nc-111]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#111-loss-unknown-to-the-receiver-plain-energy-summation
[nc-112]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#112-loss-known-to-the-receiver
[nc-115]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#115-what-noise-only-tones-do-to-false-admission-and-to-the-detection-of-quiet
[nc-116]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#116-what-the-evidence-favours-and-rules-out-inference-with-conditions
[nc-12]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#12-what-this-review-does-not-establish
[nc-13]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#13-searches-not-run
[nc-14]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#14-sources-named-but-not-opened
[nc-15]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#15-contradictions-and-doubts
[nc-151]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#151-is-the-noncoherent-combining-loss-real
[nc-156]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md#156-doubts-about-this-reviews-own-material
[calc]: calc/README.md
[calc-11]: calc/README.md#11-statement
[calc-12]: calc/README.md#12-conditions
[calc-13]: calc/README.md#13-results
[calc-2]: calc/README.md#2-retained-energy-of-the-worst-word-by-layout
[calc-3]: calc/README.md#3-delivery-through-random-obstruction
[calc-41]: calc/README.md#41-model-and-bound
[calc-42]: calc/README.md#42-results
[calc-43]: calc/README.md#43-a-few-parity-words-across-the-message
[calc-44]: calc/README.md#44-what-follows-and-what-does-not
[calc-5]: calc/README.md#5-how-many-labels-must-survive
[calc-53]: calc/README.md#53-what-follows
[calc-54]: calc/README.md#54-limits
[calc-not]: calc/README.md#what-these-calculations-do-not-establish
[rc]: reviews/review-repository-interleaving-and-field-evidence.md
[rc-23]: reviews/review-repository-interleaving-and-field-evidence.md#23-the-width-rule
[rc-26]: reviews/review-repository-interleaving-and-field-evidence.md#26-worked-examples
[audit]: reviews/audit-note-70.md
[brief]: reviews/research-brief.md
[synth]: reviews/synthesis-brief.md#corrections-to-the-research-brief
[synth-scales]: reviews/synthesis-brief.md#scales-of-the-layout-for-the-closing-section-of-each-note
[ids]: reviews/scripts/verify_identifiers.out.txt
[src-bdb]: https://ipnpr.jpl.nasa.gov/progress_report/XIII/XIIIN.PDF
[src-tse]: https://web.stanford.edu/~dntse/Chapters_PDF/Fundamentals_Wireless_Communication_chapter5.pdf
[src-gif]: https://www.upf.edu/documents/221459052/223029041/bbec_letter_it_final.pdf
[src-knopp]: https://www.eurecom.fr/publication/31/download/cm-knopra-971223.pdf
[src-gc]: https://www.upf.edu/documents/221459052/223029041/bcc_final_it.pdf
[src-boutros]: https://arxiv.org/abs/0710.1182
[src-badr]: https://arxiv.org/abs/1308.3827
[src-fong]: https://arxiv.org/abs/1801.04241
[src-cjl]: https://arxiv.org/abs/1412.6376
[src-bassily]: https://arxiv.org/abs/1409.3893
[src-djl]: https://arxiv.org/abs/0811.2850
[src-franke]: https://wsjt.sourceforge.io/FrankeTaylor_QEX_2016.pdf
[src-mackay]: https://www.inference.org.uk/mackay/fountain.pdf
[src-lazaro]: https://arxiv.org/abs/1909.08545
[src-castura]: https://www.site.uottawa.ca/~yymao/impact/CasturaMaoRatelessSP.pdf
[src-erez]: https://arxiv.org/abs/0708.2575
[src-ppv]: https://dspace.mit.edu/handle/1721.1/81369
[src-yang]: https://arxiv.org/abs/1311.2012
[src-chandar]: https://arxiv.org/abs/1007.4872
[src-sokolov]: https://arxiv.org/abs/2210.17342
[src-satorius]: https://ipnpr.jpl.nasa.gov/progress_report/42-153/153A.pdf
[src-richards]: https://e2e.ti.com/cfs-file/__key/communityserver-discussions-components-files/1023/Noncoherent_2D00_Integration_2D00_Gain_2D00_Approximations.pdf
[src-mathworks]: https://de.mathworks.com/help/radar/ug/introduction-to-integration-and-fluctuation-losses-in-radar.html
[src-butman]: https://ntrs.nasa.gov/citations/19760064511
[src-gursoy]: https://ar5iv.labs.arxiv.org/html/cs/0501067

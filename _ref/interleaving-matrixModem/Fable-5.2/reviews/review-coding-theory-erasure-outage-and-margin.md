# Coding theory for interruption: erasures, outage, diversity and what a decibel of margin can buy

26 December 2026 · evidence review "CT" of the interleaving research pass ·
literature and theoretical arithmetic only: no modem code was read, run or
changed, and nothing here was measured on the air

This review collects the theorems and bounds that say how much interruption a
one-way coded transmission can tolerate, and under which conditions the
target stated in [`research-brief.md`](research-brief.md) can be met: the
operator chooses a margin in decibels, and the message arrives whenever the
signal as a whole has not lost more than that margin; with 3 dB, any half of
the message should be enough.

Arithmetic is in
[`scripts/review-coding-theory-erasure-outage-and-margin.py`](scripts/review-coding-theory-erasure-outage-and-margin.py)
with its output
[`scripts/review-coding-theory-erasure-outage-and-margin.out.txt`](scripts/review-coding-theory-erasure-outage-and-margin.out.txt)
("the script", Tables A to I). The pass's own calculations in
[`../calc/README.md`](../calc/README.md) are cited as "CALC".

## 1 Scope, method and conventions

### 1.1 What is covered and what is left to other reviews

Covered: the block-fading channel (outage, diversity, the Singleton-type
bound); channels whose state is unknown, arbitrary or hostile; the
power-limited regime and the exchange between lost symbols and decibels;
burst and erasure bounds for block and streaming codes; rateless codes at
short length; an outer code over whole words; and decoding without knowing
which symbols were lost.

Left to other reviews: noncoherent M-ary frequency-shift-keying detection,
combining rules and anti-jam results in detail (review NC); interleaver
constructions and receiver computation (review IC); fielded systems (review
FS); the physical phenomenon (reviews BS, BE, VW, SP, HT). Where this review
touches those subjects it does so only to state what a theorem assumes.

### 1.2 How sources were read

Section 10 lists every source with one of four statuses. `opened` means the
text was fetched and the passages named were read (PDF text extracted with
`pdftotext`; mathematical symbols are sometimes lost in extraction, and where
that happened it is said). `abstract only` means an abstract or repository
record was read. `second-hand` names the opened source that reports the
result. `not opened` means the result is stated from the reviewer's memory of
a standard result; every such statement is marked "(recalled)" where it is
used and should be checked before it carries weight. DOIs were recorded only
when printed on the opened source or returned by the Crossref registry for
the exact title on 26 December 2026.

### 1.3 Terms and symbols

- **Margin.** `M` decibels; `m = 10^(M/10)` is the same margin as a power
  ratio (3.01 dB is `m = 2`, 13 dB is `m = 20`).
- **Retained share.** `f` is the share of the transmitted signal energy
  (or of the tones, for an on/off loss) that still arrives. The target of
  the brief is success whenever `f >= 1/m`. This review calls that the
  **energy rule**.
- **Erasure.** A symbol the receiver knows to be lost (the classical
  erasure channel delivers a flag). **Unflagged loss**: the symbol is
  replaced by noise at the usual level and the receiver is not told. A
  weak-signal receiver faces unflagged loss unless it can estimate the loss.
- **Pattern of loss.** *Random*: drawn from a known probability law.
  *Oblivious* (fixed but unknown): any pattern within a budget, chosen
  without knowledge of the transmitted codeword (and, where a key exists,
  of the key). *Causal*: chosen symbol by symbol knowing the codeword so
  far. *Omniscient*: chosen knowing the whole codeword. Nature is at worst
  oblivious; the hostile models bound what "any pattern" can literally mean.
- **Block.** A stretch of the transmission that shares one fate (one fading
  value, or lost together). **Block diversity** of a code is the smallest
  number of blocks in which two different codewords differ.
- **Maximum-distance-separable (MDS) code.** A code of `n` symbols carrying
  `k` information symbols from which any `k` received symbols recover the
  message. Reed-Solomon codes are the standard example.
- **Normalised rate** `r`: information bits divided by the bits the symbols
  could carry if received without noise.
- **Word, tone, group.** As in the brief: a ten-bit word is sent as `N`
  tones (`N = 32 L`); a group is a set of words whose tones are interleaved
  together.

### 1.4 Main findings in brief

1. **Energy rule, exact case.** For a receiver that adds tone energies with
   equal weight in stationary noise, the error probability between two
   candidate words depends on the loss pattern only through the signal
   energy that arrived in the tones where the two candidates differ
   `[proven]` (sections 4.3, 9.1). For that detector the target "M dB of
   margin covers any loss that leaves `10^(-M/10)` of the energy" holds
   exactly, with no knowledge of the loss, provided every word's tones
   sample the whole message evenly.
2. **Span limit.** Whatever the code, a transmission in which a piece of
   information is carried only inside part of the message is defeated by a
   loss covering that part. The blockwise Singleton bound makes this exact:
   a code of normalised rate `r` over `F` blocks can lose at most
   `floor(F(1 - r))` blocks `[proven]` (sections 2.3, 9.2). Words with no
   code across them have `r = 1` across words and can lose none.
3. **An outer MDS code over words** gives the literal "any `k` of `n`
   words" guarantee `[proven]`, which no interleaver of independent words
   can give, but by itself it converts margin into tolerance of whole-word
   losses only: the least favourable pattern defeats it after removing a
   share `(1 - r)(1 - 1/m_i)` of the energy, against `1 - r/m_i` for even
   spreading of the same budget `[derived]` (section 7.2).
4. **What a decibel buys depends on the regime** `[derived]`: one decibel
   for one decibel of energy lost when losses are unflagged and energies
   are summed; up to two for one when the receiver knows which weak tones
   were lost; one for two when a loss falls inside a coherently integrated
   interval; and much less than one for one when the tones are strong and
   the code rate is high (sections 4.2, 4.4).
5. **Limits no code removes** `[proven]` or `[bound]`: received energy
   below `ln 2` times the noise density per information bit; more lost
   blocks than the Singleton bound allows; and the cost of not knowing
   when the message is, which the capacity results on erasures all assume
   away (sections 4.5, 9.4).

## 2 The block-fading channel: outage, diversity and the Singleton bound

### 2.1 The model and the outage probability

The block-fading channel sends a codeword over a fixed, finite number `F` of
blocks; within a block the gain is constant, and the gains of different
blocks are random. The model is credited to Ozarow, Shamai and Wyner (1994)
and elaborated by Biglieri, Proakis and Shamai (1998) (both second-hand
here, through Boutros and others 2010 and Guillén i Fàbregas and Caire 2006).

Because `F` is finite the mutual information of one realisation,
`I = (1/F) Σ_b I_awgn(γ g_b)`, is itself random (`γ` the nominal
signal-to-noise ratio, `g_b` the power gain of block `b`). The channel is
"nonergodic": its capacity in Shannon's strict sense is zero, because with
non-zero probability the realisation cannot support the rate. The **outage
probability** `P_out(γ, R) = Pr{I < R}` is a lower bound on the word error
rate of any code at large block length, and is approached by good codes
`[proven]` (Boutros and others 2010, equations 2 and 3 and the surrounding
text, opened; Tse and Viswanath 2005, section 5.4.1, opened). The receiver
is assumed to know the gains. The transmitter does not.

Tse and Viswanath (2005, section 5.4.4, opened) state the same for time
diversity over `L` coherence periods: outage occurs when
`Σ_l log2(1 + g_l γ) < L R` (their equation 5.81), and information theory
guarantees a single code that is reliable at rate `R` on every realisation
that satisfies the opposite inequality `[proven]` (their equations 5.82 and
5.83). They call such a code *universal* for the class of channels not in
outage, and they stress that it must code across the periods: separate
codes per period fail whenever one period is bad.

### 2.2 Diversity order and the blockwise Singleton bound

For Rayleigh fading the error probability at high signal-to-noise ratio
falls as `γ^(-d)`, where `d` is the block diversity of the code: the
smallest number of blocks in which two codewords differ (Guillén i Fàbregas
and Caire 2006, introduction, opened; Boutros and others 2010, section II,
opened). Boutros and others add the reading that matters here: a
maximum-likelihood decoder of a code with block diversity `d` decodes
correctly in the presence of `d - 1` deep fades, which may be thought of as
block erasures.

**Theorem (blockwise Singleton bound)** `[proven]`. Any code of rate `R`
bits per symbol whose codewords consist of `F` blocks of `N` symbols from an
alphabet `S` has block diversity

`d <= 1 + floor( F (1 - R / log2|S|) )`.

Source: Knopp and Humblet, Theorem 1, read in the December 1997 Eurecom
report that was the submitted version of their 2000 paper (opened; the
proof is a counting argument: group the `N` symbols of a block into one
super-symbol and apply Singleton's 1964 bound to the resulting code of
length `F`). The same bound is equation 13 of Guillén i Fàbregas and Caire
(2006) and is restated by Boutros and others (2010) and by Guillén i
Fàbregas (2006). Knopp and Humblet note that the bound for binary codes
with finite interleaving was also given by Wesel and Cioffi (1995, not
opened).

Consequences stated in the same sources:

- The highest rate at which `d = F` (every block alone identifies the
  codeword, "full diversity") is `log2|S| / F` bits per symbol. It is
  reached by repeating one symbol sequence in every block and combining the
  blocks by maximal ratio `[proven]` (Knopp and Humblet 1997, section 4.1
  and 4.2.1).
- At half the alphabet's rate (`r = 1/2`) at most `floor(F/2)` blocks may
  be lost. Knopp and Humblet's example: `F = 8` blocks at 0.5 bit per
  dimension with binary modulation gives a largest diversity of 5, the
  value reached by the full-rate GSM speech code `[proven; their worked
  example]`.
- The bound is about the alphabet, not about power. With an unconstrained
  (Gaussian) input the diversity exponent is `F` at any fixed rate and any
  block length `[proven]` (Guillén i Fàbregas and Caire 2006, Lemma 1). For
  a finite signal set of `2^M` points their Theorem 1 shows that random
  codes, and bit-interleaved coded modulation, reach the Singleton
  exponent when the block length grows faster than linearly in the
  signal-to-noise ratio in decibels `[proven]`. (The formula symbols of
  Theorem 1 were lost in text extraction; the statement was read, the
  formula is the one above.)
- Knopp and Humblet caution that block diversity is an asymptotic
  indicator and can be pessimistic at low signal-to-noise ratio.

Script Table F2 `[derived]` tabulates `d - 1`: for example 7 blocks at
`r = 1/2` can lose 3, 130 blocks at `r = 1/20` can lose 123, and any number
of blocks at `r = 1` can lose none.

### 2.3 The block-erasure channel: blockwise MDS codes meet the outage limit

Guillén i Fàbregas (2006, opened) studies the limit in which each of `B`
blocks is either received without noise or erased, independently with
probability `ε`, the receiver knowing which. The mutual information of a
pattern is the share of unerased blocks times `log2 M`. He defines a code
as *blockwise MDS* when its block diversity meets the Singleton bound with
equality and shows that such a code has word error probability equal to
the outage probability, which is the cumulative distribution of a binomial
count of surviving blocks, and that no code does better `[proven]`. Boutros
and others (2010) restate this and add that on noisy block-fading channels
the blockwise MDS property is necessary to approach the outage limit and
does not suffice (their attribution is to Guillén i Fàbregas and Caire
2006).

In the terms of the brief: on the block-erasure channel the statement "any
share `r` of the blocks is enough" is exactly the MDS property at block
granularity, and it is attainable `[proven]`, by Reed-Solomon codes over an
alphabet as large as a block's content (Guillén i Fàbregas and Caire 2006,
introduction, citing Malkamäki and Leib 1999 for the binary case; second-hand).

### 2.4 What full diversity asks of the code and of the interleaver

- **Every pair of codewords must differ inside every block.** Boutros and
  others (2010, Definition 1) define full diversity as a non-zero minimum
  blockwise weight: every non-zero codeword of a linear code has non-zero
  weight in every block. For a binary code of rate at most 1/2 on two
  blocks this holds if and only if each half of the parity-check matrix
  has full rank (their Proposition 1), that is, either block alone
  determines the codeword `[proven]`.
- **The assignment of symbols to blocks is part of the code.** On an
  independently fading channel a permutation of the code symbols changes
  nothing; on a block-fading channel it changes the blockwise distance, and
  a code with large ordinary distance can have small blockwise distance.
  An off-the-shelf code therefore needs a chosen permutation (Boutros and
  others 2010, introduction; Knopp and Humblet 1997 discuss the same as
  the design of the mapping onto blocks) `[proven as a property; the
  design is by search]`.
- **Random does not mean full diversity for iteratively decoded codes.**
  Random low-density parity-check ensembles designed for the ergodic
  channel do not have full diversity; codes designed to have it under
  maximum-likelihood decoding can lose it under iterative decoding; the
  "root" construction restores it by connecting every information bit to a
  check whose other bits lie in the other block (Boutros and others 2010,
  sections III and IV) `[proven for the block-erasure channel and for
  rate 1/F constructions; simulated near-outage performance on Rayleigh
  block fading]`.
- **Finite interleaving of convolutional codes** on the block-erasure
  channel, with periodic and pseudo-random interleavers and searches for
  matched code and interleaver pairs, was analysed by Lapidoth (1994, not
  opened; described so by Guillén i Fàbregas 2006 and Boutros and others
  2010). Zummo, Yeh and Stark (2005, abstract only) give a union bound for
  binary codes on block-fading channels under uniform interleaving that
  covers coherent receivers with perfect and imperfect side information
  and noncoherent receivers with square-law combining, and use it to study
  the trade between diversity and channel estimation.

### 2.5 Low signal-to-noise ratio: outage becomes a condition on energy

Tse and Viswanath (2005, opened) give two results for low signal-to-noise
ratio. First, the outage capacity of a single slow-fading block is
`C_ε ≈ F^{-1}(1 - ε) · γ · log2 e` (their equation 5.60): it is
proportional to the received energy, so fading costs a multiplicative
factor in rate, and they remark that the impact of fading on outage
capacity is larger at low than at high signal-to-noise ratio. Second,
where they compare a repetition scheme with the best scheme over `L` uses
of a channel (their section 5.4.3, in which the `L` uses are `L` transmit
antennas taken in turn), repetition needs the signal-to-noise ratio raised
by the factor `(2^{LR} - 1) / (L(2^R - 1))`, and this factor tends to one
as the rate `R` tends to zero (their equations 5.75 and 5.76; the layout
of the fraction was lost in text extraction and is written here as the
algebra requires): repetition is nearly optimal at low signal-to-noise
ratio and wasteful at high `[proven]`. Erez, Trott and Wornell (2012 paper, arXiv version
opened, equation 30) give the same limit for layered repetition of a base
code of rate `r` bits per complex symbol: the loss tends to
`(2^r - 1)/(r ln 2)`, which they evaluate as at most 0.78 dB at 1/2 bit and
1.6 dB at 1 bit `[proven]`. Script Table H1 `[derived]` extends the list:
3.35 dB at 2 bits, 0.38 dB at 1/4 bit, 0.02 dB at 0.01 bit.

Applying `log2(1 + x) ≈ x log2 e` to the no-outage condition of section 2.1
gives `(1/L) Σ_l g_l >= 1/m`, where `m` is the factor by which the nominal
signal-to-noise ratio exceeds what the rate needs without fading
`[derived]`. That is the energy rule: at low signal-to-noise ratio per
symbol, with a receiver that knows the gains and a code across all the
blocks, the outage event is "the average power gain over the message fell
below `10^(-M/10)`", whatever the pattern. Script Table H3 `[derived]`
shows how the rule degrades as the symbols become strong: for an ideal
coherent code with 3 dB of margin the share of symbols that may be lost
entirely is 49.8 % at -20 dB per symbol, 48.7 % at -10 dB, 41.4 % at 0 dB,
25.2 % at 10 dB and 14.8 % at 20 dB.

### 2.6 What this implies here (review inference)

1. A message of `W` words with no code across words and each word occupying
   its own stretch of time is, in this theory, a code of block diversity 1
   over `W` blocks: two messages that differ in one word differ in one
   block. No decoder can recover a word whose whole stretch is lost
   `[proven as a consequence of section 2.2 with r = 1 across words]`.
2. The Singleton bound is slack for this modem inside a word and across
   the message as a whole: ten bits spread over `N` tones of several bits
   each is a very low normalised rate. The bound would allow a code that
   survives the loss of all but a few tones, or all but a small share of
   the message. What prevents it is the product structure (independent
   words), not the bound `[review inference]`.
3. Because each word is decoded by exhaustive comparison of its 1,024
   candidates (maximum likelihood), the easy half of section 2.4 applies:
   full diversity over a set of blocks needs only that every word have
   tones in every block. No iterative-decoding structure is required for
   the inner word `[review inference]`.
4. The low-rate results of section 2.5 say that, once the receiver knows
   the gains, spreading and combining is within a fraction of a decibel of
   an ideal code. They are coherent results. Section 4 treats the
   noncoherent case.

## 3 Channels whose state is unknown or hostile

### 3.1 The compound channel

A compound channel is a family of channels of which one is selected for
the whole transmission, unknown to the transmitter. Its capacity is the
best over input distributions of the worst mutual information in the
family, `max_P inf_s I(P; W_s)`, and knowledge of the state at the receiver
does not raise it `[proven]` (Blackwell, Breiman and Thomasian 1959;
surveyed by Lapidoth and Narayan 1998; both not opened, recalled). The
universal code of section 2.1 is the block-fading instance (Tse and
Viswanath 2005, opened). The limit of this model: the state is one of a
family that does not grow exponentially with the block length. A loss
pattern that may differ at every symbol is not a compound state.

### 3.2 The arbitrarily varying channel

In an arbitrarily varying channel the state may change at every symbol in
an arbitrary, unknown way (introduced by Blackwell, Breiman and Thomasian;
Wikipedia page read through an automatic summary; originals not opened).
The standard results (recalled, and consistent with that page):

- With randomness shared by transmitter and receiver and unknown to the
  state selector, the capacity is the *random-code capacity*: the best
  input distribution against the worst averaged channel, the average being
  over state distributions allowed by the constraint `[proven]`.
- Without shared randomness and under average error, the capacity is
  either zero or equal to the random-code capacity (Ahlswede 1978, not
  opened), and it is zero exactly when the channel is *symmetrizable*, that
  is, when the state selector can make the output look as if another
  codeword had been sent (Csiszár and Narayan 1988; index record and
  Wikipedia summary only). Under a state constraint the deterministic
  capacity can be positive yet below the random-code capacity (same
  paper, index record).
- Ahlswede's argument also shows that the shared randomness needed is
  small: of the order of the logarithm of the block length in bits
  (recalled, not opened).

### 3.3 Loss of a share `p` of the symbols, by what the adversary knows

The following were read in the opened introductions of Chen, Jaggi and
Langberg (2015), Bassily and Smith (2014) and Dey, Jaggi and Langberg
(2008 preprint of their 2013 paper). Rates are in units of the alphabet's
capacity, block length tending to infinity.

| Adversary | Binary erasures (flagged) | Binary flips (unflagged) | Large alphabet, erasures | Large alphabet, symbols replaced |
| --- | --- | --- | --- | --- |
| Random, independent | `1 - p` `[proven]` | `1 - H(p)` `[proven]` | `1 - p` `[proven]` | not read |
| Oblivious (any pattern, chosen without the codeword) | `1 - p` `[proven]` | `1 - H(p)` `[proven]` | `1 - p` `[proven]` | `1 - p` for additive errors `[proven]`, by inclusion in the next row |
| Causal with a positive delay `d` (decides on symbol `i` knowing only symbols up to `i - dn`) | not read | not read | `1 - p` `[proven]` | additive errors `1 - p`; overwriting `1 - p` if `p < d`, `1 - 2p + d` if `d < p < 1/2` `[proven]` |
| Causal, no delay | `1 - 2p` for `p < 1/2`, else 0 `[proven]` | closed formula, 0 for `p >= 1/4` `[proven]` | `1 - p` `[proven]` | `1 - 2p` for `p < 1/2`, else 0 `[proven]` |
| Omniscient | open: between `1 - H(p)` (Gilbert-Varshamov) and the linear-programming bound; 0 for `p >= 1/2` `[bound]` | open; 0 for `p >= 1/4` `[bound]` | `1 - p` (Singleton, met by MDS codes) `[proven]` | `1 - 2p` `[proven]` |

Notes on the table.

- The oblivious results come from the arbitrarily-varying-channel
  literature and hold for patterns chosen by an adversary who knows the
  code book but not the transmitted codeword; with a stochastic encoder
  they hold for every message, not only on average (Chen, Jaggi and
  Langberg 2015, section 1.2 and its first footnote, opened). Langberg
  (2008, not opened; 2006 conference abstract read) gave another proof for
  bit flips.
- The causal binary erasure capacity `1 - 2p` is Theorem 1.2 of Chen, Jaggi
  and Langberg; Bassily and Smith had shown the upper bound, that the
  capacity is zero from `p = 1/2`, and that causal erasures are strictly
  harder than random ones for every `p`. In Bassily and Smith's model no
  secret randomness is shared.
- For a large alphabet, erasures cost `p` under every adversary because an
  MDS code exists `[proven; Singleton bound]` (stated for erasure codes in
  Dey, Jaggi and Langberg, proof outline of their Theorem 2). Replaced
  symbols cost `2p` against a causal or omniscient adversary (their
  Theorem 1) and only `p` when the adversary acts with any positive delay
  and the error is additive (their Theorem 2); for overwriting errors
  their Theorem 3 gives the intermediate formula of the table. Their
  construction for the additive case is the instructive part: an erasure code plus a short random
  authentication tag inside each symbol, so that the receiver can detect
  the corrupted symbols and treat them as erasures.
- "Any half" is a boundary in two of these models: binary erasures chosen
  by an omniscient adversary, and binary erasures chosen by a causal one,
  both have zero capacity from `p = 1/2`. With a large alphabet and flagged
  erasures there is no such boundary below `p = 1`.

### 3.4 What a keyed, pseudo-random placement buys in these models

**Proposition (permutation makes every pattern a random pattern)**
`[proven; elementary]`. Let the positions of the code symbols in the
transmission be permuted by a permutation drawn uniformly at random, known
to both ends, and independent of the loss pattern. Then for every fixed
set `S` of lost positions, the set of lost code symbols is uniformly
distributed over all sets of the same size. Hence the decoder's failure
probability for the pattern `S` equals its failure probability for a
uniformly random pattern of the same weight. (Proof: the image of a fixed
set under a uniform permutation is a uniform set of that size.)

Consequences and limits.

1. Against any pattern that does not depend on the key, a keyed placement
   removes the question "is there a pattern that happens to match my
   layout?". A public, deterministic layout of independently coded words
   always has such patterns: the set of slots of one word is a loss of
   only a share `1/W` of the message and destroys that word `[proven;
   trivial]`. CALC section 2 gives an instance: an unmixed round robin
   loses every tone of some word when a periodic gate has the stripe
   period.
2. The guarantee is in probability over the key, not for every pattern.
   A word's surviving tones are a random sample of the message, so their
   number fluctuates (section 7.3 and script Table D).
3. In the theory of section 3.2 a shared key is what makes the
   random-code capacity available against every state sequence, including
   one chosen by an adversary who knows everything except the key
   `[proven]` (recalled). Against an *oblivious* pattern the key is not
   needed for capacity (section 3.3, oblivious row): good deterministic
   codes exist. The key's value is constructive: it gives the property to
   a simple structure at finite length.
4. A pseudo-random permutation derived from a key is not a uniformly
   random one. The proposition then holds to the extent that natural loss
   patterns cannot be correlated with the generator's output, which is a
   safe assumption for a cryptographic generator and an untested one
   otherwise `[review inference]`.
5. The proposition concerns the dimension that is permuted. A key that
   selects the *frequency position* of each tone randomises
   frequency-selective loss; it does nothing for an interruption in time
   unless the *time order* of the words' tones is also keyed. The brief
   says the key sets tone placement; this review did not establish which
   dimensions that covers (the repository review of this pass is the place
   to look) `[review inference]`.

## 4 The power-limited regime: energy, not symbols

### 4.1 Capacity per unit energy

On the white Gaussian noise channel with unlimited bandwidth the capacity
is `P/(N0 ln 2)` bits per second, so reliable communication needs a
received energy per information bit of at least `N0 ln 2`: -1.59 dB
relative to the noise density `[proven]` (Shannon; not opened). Orthogonal
signalling with a growing number of positions (pulse-position modulation,
Golay 1949, or M-ary frequency-shift keying) reaches it in the limit, with
coherent or noncoherent detection (recalled; not opened).

Verdú (2002; abstract through an index record, and second-hand through the
introduction of Gursoy, Poor and Verdú 2005, itself read through an
automatic summary) shows for fading channels with Gaussian noise that the
minimum received energy per bit is -1.59 dB whether or not the receiver
knows the fading; that the *wideband slope*, the rate at which spectral
efficiency grows as the energy per bit rises above the minimum, is positive
with perfect receiver knowledge and zero without it; and that without
receiver knowledge the minimum is approached only by "flash" signalling,
which concentrates energy in rare, strong symbols, at a heavy cost in
bandwidth and peak power `[proven]`. Gursoy, Poor and Verdú (2005) show
that when peakedness is limited (a fourth-moment or peak constraint) the
noncoherent Rician channel needs `(1 + 1/K) ln 2` per bit at vanishing
spectral efficiency, `K` being the ratio of the fixed to the scattered
component; for Rayleigh fading (`K = 0`) that is unbounded, which means the
capacity grows no faster than the square of the signal-to-noise ratio
`[proven]`.

The implication for this review: "capacity is proportional to received
energy" is exact in the limit and is the reason the energy rule is the
natural target. It is exact for a practical receiver only when the receiver
can use the energy linearly, which needs phase and gain knowledge, or
energy concentrated in strong symbols.

### 4.2 The exchange between lost symbols and decibels depends on the shape of the per-symbol information

Let `I(γ)` be the information one symbol can carry at signal-to-noise ratio
`γ`, and consider an ideal code over `n` symbols and a receiver that knows
the pattern of gains `a_i` (each between 0 and 1). Decoding is possible when
`Σ_i I(a_i γ)` is at least the information required. A margin `m` means the
requirement is `n I(γ/m)`. Then `[derived]`:

- If `I` is **linear** in `γ`, the sum depends only on `Σ a_i`: the energy
  rule holds for every pattern.
- If `I` is **concave** (coherent reception at moderate or high
  signal-to-noise ratio, where `I = log2(1 + γ)`), a uniform attenuation is
  the *best* pattern for a given energy and an on/off loss the worst. The
  share that may be lost entirely is `1 - I(γ/m)/I(γ)`, less than
  `1 - 1/m` (script Table H3).
- If `I` is **convex** (noncoherent reception of weak symbols), a uniform
  attenuation is the *worst* pattern for a given energy, and an on/off loss
  known to the receiver costs less than the energy rule says.

For one tone of M-ary frequency-shift keying with `P` positions received
noncoherently, a small-signal expansion of the likelihood ratio
`exp(-γ) I0(2 sqrt(γ z))` gives `I(γ) ≈ (1 - 1/P) γ²/2` nats: quadratic in
`γ` `[derived by this review; not taken from a source; review NC covers the
exact curves]`. Three laws follow for an on/off loss that leaves a share `f`
of weak tones `[derived]`:

| Receiver | Information left | Condition for success | Share that may be lost with 3.01 / 6.02 / 13 dB |
| --- | --- | --- | --- |
| Noncoherent, loss unflagged and memoryless (each tone lost independently, receiver cannot tell) | per tone `(1 - 1/P)(f γ)²/2` | `f >= 1/m` | 50 % / 75 % / 95.0 % |
| Noncoherent, loss known | `f` times `(1 - 1/P) γ²/2` | `f >= 1/m²` | 75 % / 93.7 % / 99.7 % |
| Coherent across the loss, loss unknown (amplitudes add) | `f² γ` (bound, section 8.3) | `f >= 1/sqrt(m)` | 29.3 % / 50 % / 77.6 % |

The first row is more than a description of an energy-summing detector.
For a loss that strikes each tone independently and without a flag, the
mutual information carried by one tone is at most `f² (I0(2γ) - 1)` nats
for any decoder, `I0` being the modified Bessel function of order zero;
for weak tones that is `f² γ²` `[bound; derived by this review from the
chi-square divergence between the received law and pure noise; script
Table I, which also checks numerically the identity the bound rests on]`.
The information therefore falls as the square of the mean received energy,
and no decoder can make a memoryless, unflagged loss of weak tones cost
less than decibel for decibel, apart from a constant that measures how far
the scheme is from the bound when nothing is lost. The bound is twice the
small-signal estimate of the table, it is vacuous for strong tones (from
about 0 dB per tone upward it exceeds what a tone can carry), and it says
nothing about losses with memory. More than the energy rule is available
only by learning the loss, which needs losses that last long enough to be
estimated (section 8.5).

### 4.3 The exact property of equal-weight energy summation

**Proposition** `[proven; elementary]`. Let a candidate word be scored by
the sum, with equal weights, of the squared magnitudes of `N` tone bins;
let the noise be complex Gaussian, independent and of the same known
variance in every bin; let the signal in bin `i` have energy `a_i g` and
any phase. Then twice the true word's score is noncentral chi-square with
`2N` degrees of freedom and noncentrality `2 g Σ a_i`, and a wrong word's
score over bins the true word does not occupy is central chi-square. The
probability that a wrong word outscores the true one therefore depends on
the `a_i` only through `Σ a_i`. If the two words share some bins, those bins
contribute equally to both scores, and the statement holds with the sum
taken over the bins where the two words differ.

This is the energy rule of CALC section 1.1, which also lists the
conditions (loss constant over each coherently integrated interval, lost
intervals contain ordinary noise only, raw energies with equal weight,
timing and frequency known, noise level equal and known). This review adds
only the remark on shared bins and an independent check:

- Script Table A `[simulated]`: for eight looks and a total
  signal-to-noise ratio of 10.79 dB the closed-form pairwise error is
  0.02080; four patterns with the same total (uniform, half lost, seven
  eighths lost, a ramp) gave 0.0202 to 0.0210, each within two standard
  errors (0.0005) of it.
- Script Table B `[derived]`: with a union bound over 1,023 wrong words
  whose bins are disjoint, the word needs a total of 18.76 dB at 64 tones
  and 24.20 dB at 1,280 tones for a failure of 10⁻³. CALC Table 1 has 19.83
  and 25.15 dB. The difference, 0.94 to 1.13 dB at every size, is
  consistent with CALC's additional admission threshold and its random
  code book; the growth with the number of tones agrees (5.44 dB here,
  5.32 dB in CALC, from 64 to 1,280 tones).

### 4.4 What knowledge of the loss is worth

Script Table C `[derived]` computes, with the closed form, the largest
share of a word's tones that may be lost entirely when the receiver sums
only the surviving tones:

| Margin | Unflagged (energy rule) | Known, 64 tones | Known, 96 | Known, 320 | Known, 1,280 | Known, weak-tone limit `1 - 1/m²` |
| --- | --- | --- | --- | --- | --- | --- |
| 3.0 dB | 49.9 % | 64.1 % | 65.6 % | 68.4 % | 71.2 % | 74.9 % |
| 6.0 dB | 74.9 % | 85.9 % | 86.5 % | 89.1 % | 91.0 % | 93.7 % |
| 10.0 dB | 90.0 % | 95.3 % | 95.8 % | 96.9 % | 97.8 % | 99.0 % |
| 13.0 dB | 95.0 % | 96.9 % | 97.9 % | 98.8 % | 99.1 % | 99.7 % |

The model lets one surviving tone separate all 1,024 words, which a real
tone with `P` positions cannot do: at least `ceil(10 / log2 P)` tones must
survive whatever the energy (two for 32 positions). The entries at 13 dB
for 64 and 96 tones are at or near that floor and should be read as "the
energy would allow it", not as attainable. The same script reproduces CALC
Table 4 within 0.07 dB (for example, losing half of 64 tones costs 1.97 dB
here and 2.02 dB there, against 3.01 dB unflagged).

So knowledge of the loss is a gain over the energy rule, never a
requirement for it: 0.4 to 4.2 dB at these sizes `[derived]` (CALC
section 1.3), and up to the whole margin again in the limit of many very
weak tones `[derived]`.

### 4.5 Finite block length

- **Erasures.** For independent erasures of probability `δ` on a `q`-ary
  channel the best rate at block length `n` and error probability `ε` is
  about `C - sqrt(V/n) Q^{-1}(ε)` with `C = (1 - δ) log q` and
  `V = δ(1 - δ) log² q` `[proven]` (Polyanskiy, Poor and Verdú 2010; not
  opened, recalled). The whole penalty is the fluctuation of the *number*
  of erasures. For a fixed number of erasures an MDS code has no penalty
  at any length up to the alphabet's limit `[proven; Singleton]`.
- **Slow fading.** For quasi-static fading the channel dispersion is zero
  whether the fading is known to both ends, one or neither, and the outage
  capacity is a sharp proxy for the finite-block-length limit `[proven]`
  (Yang, Durisi, Koch and Polyanskiy 2014; abstract only). In words: when
  the dominant uncertainty is the slow state of the channel rather than
  the noise, short blocks lose little against the outage limit.
- **Energy per bit at finite size.** Without feedback, reaching an energy
  per bit of -1.57 dB needs coding over at least 10⁶ information bits
  `[proven]` (Polyanskiy, Poor and Verdú 2011; abstract only). The full
  text, with the curve for small numbers of bits, was not obtained.
- **Where the energy-summing word sits.** From CALC Table 1 the word needs
  18.84 to 26.99 dB of total energy over the noise density for its ten
  bits (32 to 3,200 tones), that is 8.8 to 17.0 dB per bit, or 10.4 to
  18.6 dB above -1.59 dB `[derived from CALC]`. With this script's
  slightly more lenient model the gap is 9.3 to 17.6 dB (Table B). This
  gap is stated to place the detector on the map. It is not a claim that
  the gap can be recovered: the limit assumes unbounded block length and
  either phase knowledge or flash signalling.

## 5 Burst and erasure bounds for block and streaming codes

### 5.1 The Singleton bound and Reed-Solomon codes

A code of length `n` with `q^k` codewords has minimum distance at most
`n - k + 1` (Singleton 1964; second-hand through Knopp and Humblet 1997). A
code that meets it (MDS) recovers from any `n - k` erasures, and from `t`
errors and `e` erasures whenever `2t + e <= n - k` `[proven]` (classical;
recalled). Reed-Solomon codes are MDS and exist for lengths below the
alphabet size (MacKay 2005, opened). Over the field of 1,024 elements,
whose symbols are ten bits, the length is at most 1,023 (extensions to
1,024 and 1,025 exist; recalled).

Script Table G `[derived]`: with `n <= 1023` a message of 130 ten-bit words
can be coded at a rate as low as 0.127 (any 87.3 % of the words may be
lost, the equivalent of 8.96 dB); 51 words reach rate 1/20 (95 %, 13 dB);
16 words reach 98.4 %. A lower rate for a long message needs a larger
field, repetition of the code, or a code without the MDS property.

MacKay's remark on cost: standard Reed-Solomon encoding and decoding take
of the order of `k (n - k) log2 n` symbol operations, which he calls
practical only for small `k`, `n` and `q`. The sizes here are small in that
sense.

### 5.2 Burst-correcting block codes

- **Reiger bound** `[proven]`: a linear block code that corrects every
  burst of length `l` or less, at unknown position, needs `n - k >= 2l`
  (Reiger 1960; second-hand through the Wikipedia page "Burst
  error-correcting code", read through an automatic summary, and through
  García Villalba and others 2011).
- **Burst erasures** `[proven; recalled]`: when the position of the burst
  is known, `n - k >= l` suffices, and every cyclic `(n, k)` code corrects
  any single burst erasure of length up to `n - k`, including one that
  wraps around the block end, because any `k` cyclically consecutive
  positions of a cyclic code form an information set. The Wikipedia page
  states the related detection fact (every cyclic code detects all bursts
  up to `n - k`); the erasure statement itself was not found on an opened
  page.
- **Interleaving** `[proven]`: interleaving `λ` codewords of a code that
  corrects bursts of length `l` gives a code that corrects bursts of
  length `λ l`, with unchanged efficiency (Wikipedia page).

### 5.3 The classic bursty channel

Forney (1971; abstract through an index record) defines the classic bursty
channel, on which bursts of bounded length are separated by clean guard
spaces, bounds the best performance and exhibits asymptotically optimal
schemes. The bound usually attached to it is Gallager's: correcting all
bursts of length `b` separated by guard spaces of length `g` at rate `R`
needs `g/b >= (1 + R)/(1 - R)` when the bursts' positions are unknown, and
`g/b >= R/(1 - R)` when they are known (erasure bursts) `[bound]`
(Gallager 1968 and Forney 1971; not opened, recalled; García Villalba and
others 2011, read through a summary, name the Gallager bound as the right
efficiency measure for burst-correcting codes without giving the formula).
At rate 1/2 these are a guard of three bursts and of one burst. The
erasure form agrees with the streaming results below, which were read.

### 5.4 Streaming codes: the price of a limited span

Martinian and Sundberg (2004; second-hand through Badr and others 2017 and
Fong and others 2018, both opened) consider packets that must each be
decoded within a delay of `T` packets on a channel that erases one burst of
at most `B` packets, bursts being well separated. The largest rate is

`R = T / (T + B)` for `B <= T`, and zero otherwise `[proven]`.

Badr, Patil, Khisti, Tan and Apostolopoulos (2017, Theorem 1, opened)
extend the model to a sliding window of `W` packets containing either one
burst of up to `B` erasures or up to `N` isolated erasures, and prove
`(R/(1-R)) B + N <= T_eff + 1` with `T_eff = min(T, W - 1)` `[bound]`,
by reduction to a periodic erasure channel. Fong, Khisti, Li, Tan, Zhu and
Apostolopoulos (2018, Theorem 1, opened) show the bound is tight: the
capacity is `(T - N + 1)/(T + B - N + 1)` under their standing conditions
(among them a window of at least `T + 1`) `[proven]`, attained by block
codes interleaved periodically, over a field whose size they bound.

Read as a statement about span: a code whose decoding of each piece of
information may use only a window of `T + 1` consecutive units cannot
recover a burst longer than `T (1 - R)/R` units `[proven]`. At rate 1/2 the
burst may be as long as the delay and no longer. Badr and others point out
the contrast with block codes: for a block code the capacity depends only
on the share of erasures, but once a delay is imposed the pattern matters.

### 5.5 What this implies here (review inference)

1. The largest contiguous loss a layout with interleaving groups of `G`
   words in a `W`-word message can cover under the energy rule is
   `(G/W)(1 - 1/m)` of the message `[derived]` (script Table F1). For
   groups of 4 in 64 words and 13 dB that is 5.9 %, and for groups of 7 in
   28 words 23.7 %; CALC section 2, which counts whole tone slots of the
   present layout, has 5.9 % and 23.5 %. Whole-message spreading gives
   95.0 %.
2. The streaming bound is the same fact in code form: tolerance to a burst
   is bounded by the span over which a piece of information is spread,
   times `(1 - R)/R`. A history budget is a span.
3. A Reed-Solomon code over ten-bit symbols fits the word size and message
   lengths of the brief without overhead, up to the rate limits of Table G.

## 6 Rateless and fountain codes at short length

### 6.1 Luby-transform and Raptor codes

A fountain code produces an unlimited stream of coded symbols, any
sufficiently large subset of which recovers the `k` source symbols.
MacKay (2005, opened) reports for Luby-transform codes that a file of about
10,000 packets is recovered in practice with an overhead of about 5 %
`[simulated; the source's own experiments]`, and
gives Luby's sufficient number of packets, `k + 2 ln(S/δ) S`, with `S` of
the order of `sqrt(k)` times a logarithm; these codes are designed for large
`k`. Nothing in the opened text supports their use at `k` from 1 to 130:
the overhead term grows as `sqrt(k)` times logarithms, which is not small
against `k` at these sizes `[review inference from the formula]`.

### 6.2 Random linear fountain codes over a field of `q` elements

MacKay (2005): for the binary random linear fountain the probability of
failing to decode after `E` packets beyond `k` is at most `2^(-E)` for any
`k`, and exactly at `k` packets the success probability is only 0.289;
encoding costs `k/2` packet operations per packet and decoding about `k³`
bit operations `[proven]`. Liva, Paolini and Chiani (2010; second-hand
through Lázaro, Garrammone and Liva 2013, opened) bound the failure
probability of a random linear fountain code over a field of `q` elements,
under maximum-likelihood decoding with `δ` symbols beyond `k`, by

`q^(-δ-1) <= P_f(δ, q) < q^(-δ) / (q - 1)` `[bound]`.

Script Table G `[derived]` evaluates it: over 1,024 elements the failure
probability is about 9.8 × 10⁻⁴ with no extra symbol, 9.5 × 10⁻⁷ with one
and 9.3 × 10⁻¹⁰ with two, independent of `k`; over two elements it is
between 0.5 and 1 with no extra symbol. A large field makes random linear
codes nearly MDS at any length, including lengths beyond 1,023.

### 6.3 Reed-Solomon codes as the zero-overhead case, and their combination with fountain codes

A Reed-Solomon code fails with probability zero from any `k` symbols but
has a fixed, bounded length and its rate must be chosen in advance
(MacKay 2005). Lázaro, Garrammone and Liva (2013) combine the two: an MDS
code in parallel with a random linear fountain code over the same field, so
that the first symbols enjoy the MDS property and the stream can continue
without limit; for a (15, 10) Reed-Solomon code over 16 elements and an
erasure probability of 0.05 they report a failure probability four orders
of magnitude below the fountain code alone at the same overhead
`[proven bounds and simulated]`.

### 6.4 Rateless coding on Gaussian and fading channels

Erez, Trott and Wornell (arXiv version opened) construct rateless codes for
the Gaussian channel from one base code by layering, repetition and
time-varying weights, capacity-achieving if the base code is. Three of
their assumptions matter here: the receiver knows the channel gain and the
noise variance; the receiver always starts from the first block and does
not receive an arbitrary subsequence; and their extension to time-varying
channels relies on feedback of the past channel state. Their result on the
loss of pure repetition is in section 2.5.

Castura and Mao (2007 magazine article, opened; their 2006 letter not
opened) define a rateless code by its termination: transmission stops when
the receiver acknowledges decoding over a feedback channel. They also remark
that, as it appears to them, no fixed-rate system drives the outage
probability to zero without channel knowledge at the source, and that a
fixed-rate system is robust to variation of the channel statistics only
when it operates at a low rate (a remark, not a theorem).

### 6.5 What this implies here (review inference)

1. Without feedback a rateless code is a fixed-rate code whose rate is the
   number of symbols the transmitter decides to send. The property that
   survives is the structural one: decoding from *any* sufficiently large
   subset, including one that does not contain the beginning.
2. For 1 to about 130 ten-bit words the evidence favours algebraic codes
   over the 1,024-element field: Reed-Solomon where the length allows
   (zero overhead), random linear combinations where it does not (failure
   near 10⁻³ per attempt with no extra word, 10⁻⁶ with one). Sparse-graph
   fountain codes are designed for much larger `k`.
3. All of these assume flagged erasures: the receiver knows which words it
   holds and which it does not, and at which positions of the code they
   sit. Sections 7 and 8 treat what that assumption costs.

## 7 An outer code over whole words against symbol interleaving

### 7.1 Concatenation and generalised minimum distance decoding

Forney's concatenated codes (1966; not opened) place an outer code over
large symbols, typically Reed-Solomon, around an inner code that delivers
those symbols with occasional errors. His generalised minimum distance
decoding (1966; not opened, recalled) uses the inner decoder's reliability
for each symbol: the least reliable symbols are erased in successive
trials and an errors-and-erasures decoder is run each time; it succeeds
whenever the reliability-weighted distance to the transmitted codeword is
below half the minimum distance. An errors-and-erasures decoder corrects
whenever `2t + e <= n - k`: an unflagged wrong symbol costs twice what a
flagged one does `[proven]`.

### 7.2 What declaring whole words lost gives up

Consider an outer MDS code of rate `r` over whole words, each word sent
with an inner margin `m_i`, so that the total energy is `m_tot = m_i / r`
times the bare requirement of the information words; no interleaving; a
word counts as lost when it keeps less than `1/m_i` of its energy (energy
rule); the message is lost when more than a share `1 - r` of the words is
lost. Then `[derived]`:

- **Whole-word losses**: any share up to `1 - r` of the words `[proven]`.
  This is a literal guarantee for every pattern at word granularity, and
  it includes cases no interleaver of independent words covers: a
  receiver that joins late, or a loss longer than any group.
- **Uniform attenuation**: only `10 log10(m_i)` dB, not
  `10 log10(m_tot)`. The outer code spends `10 log10(1/r)` dB of the
  budget before any loss occurs (the same statement as CALC section 3).
- **Least favourable pattern**: to defeat the code the pattern must take
  more than `1 - 1/m_i` of the energy of more than `1 - r` of the words,
  so it must remove at least a share `(1 - r)(1 - 1/m_i)` of the message
  energy. Even spreading of the same budget tolerates `1 - r/m_i`.

Script Table E `[derived]`:

| Budget | Split | Even spreading | Whole words | Least favourable pattern | Uniform attenuation |
| --- | --- | --- | --- | --- | --- |
| 3 dB | best split (1.5 dB inner, rate 0.708) | 49.9 % | 29.2 % | 8.5 % | 1.5 dB |
| 3 dB | all outer (rate 1/2) | 49.9 % | 49.9 % | 0 % | 0 dB |
| 6 dB | 3 dB inner, rate 1/2 | 74.9 % | 50.0 % | 24.9 % | 3.0 dB |
| 13 dB | 10 dB inner, rate 1/2 | 95.0 % | 50.0 % | 45.0 % | 10.0 dB |
| 13 dB | best split (6.5 dB inner, rate 0.224) | 95.0 % | 77.6 % | 60.2 % | 6.5 dB |
| 13 dB | all outer (rate 1/20) | 95.0 % | 95.0 % | 0 % | 0 dB |

The best split is `m_i = sqrt(m_tot)`, giving `(1 - 1/sqrt(m_tot))²`. The
least favourable pattern is not exotic: it is a loss that takes a little
more than the inner margin out of most words, which is what a repeated
fade with a period shorter than a word does.

CALC section 4.3 `[derived]` puts figures on the mixed case of a few
parity words added to an evenly striped message under scattered loss, with
hard word failures and the parity airtime charged: a gain of 0.8 to 2.4 dB
for 16 to 64 words of 96 tones, none for four words, and 0.06 dB for words
of 1,280 tones.

The gap is the price of the hard decision, not of the outer code as such.
A decoder that kept each word's 1,024 scores and chose the outer codeword
with the largest total score would accumulate partial energy across words;
for it, two messages at the outer code's minimum distance differ in
`n - k + 1` words, so every pattern would have to remove the energy from
those words, a share of about `1 - r` of the message `[review inference;
no source for such a decoder at these sizes was found in this pass]`. The
literature read here that combines an MDS property with soft accumulation
is the coherent, large-block kind of section 2.

### 7.3 Finite interleaving depth: how evenly a random placement samples the message

When each word's `N` tones are placed by a uniformly random permutation of
all `W N` slots of the message (section 3.4), the number of a word's tones
that survive a loss of a share `1 - f` of the slots is hypergeometric, with
mean `f N` and standard deviation close to `sqrt(N f (1 - f))`. Script
Table D `[derived]` gives the extra margin, beyond `10 log10(1/f)`, needed
so that with probability 0.999 over the key *every* word keeps what the
energy rule asks:

| Loss | Tones per word | 2 words | 7 words | 16 words | 64 words | 130 words |
| --- | --- | --- | --- | --- | --- | --- |
| half | 32 | 2.04 dB | 3.59 dB | 4.26 dB | 5.05 dB | 6.02 dB |
| half | 96 | 1.13 dB | 1.76 dB | 2.04 dB | 2.34 dB | 2.50 dB |
| half | 320 | 0.61 dB | 0.90 dB | 1.00 dB | 1.14 dB | 1.18 dB |
| half | 1,280 | 0.29 dB | 0.43 dB | 0.47 dB | 0.53 dB | 0.56 dB |
| 90 % | 96 | 5.05 dB | 9.82 dB | 9.82 dB | no bound | no bound |
| 90 % | 320 | 2.04 dB | 3.29 dB | 3.59 dB | 4.26 dB | 4.26 dB |
| 90 % | 1,280 | 0.94 dB | 1.39 dB | 1.53 dB | 1.73 dB | 1.83 dB |
| 95 % | 320 | 3.59 dB | 6.02 dB | 6.02 dB | 7.27 dB | 9.03 dB |
| 95 % | 1,280 | 1.43 dB | 2.15 dB | 2.38 dB | 2.75 dB | 2.88 dB |

"No bound" means that with probability above 0.001 some word keeps no tone
at all. Two readings `[review inference]`:

1. The exchange "M dB for a share `1 - 10^(-M/10)`" is reached by random
   placement only when a word has many tones compared with `m`: the
   surviving count `N/m` must itself be large. With 96 tones and a 13 dB
   margin a word expects fewer than five surviving tones at the edge of
   the margin, and the sample is too small to be even.
2. A random placement is not the most even one. Against one contiguous
   loss, a placement in stripes, each holding one tone of every word,
   keeps each word within one tone of the mean (CALC section 2: 3.10 dB
   against an ideal 3.01 dB for a loss of half, 96 tones per word), where
   a fully random placement of 96-tone words in a 130-word message needs
   5.5 dB in total for the same loss by the table above. With
   proportional allocation, stratified sampling has no larger variance
   than simple random sampling, apart from terms of the order of the
   reciprocal of the stratum size (standard sampling theory; recalled).
3. The advantage of stripes holds only for losses that are long against a
   stripe. For a loss scattered at the scale of single tones the striped
   layout with a random order inside each stripe has the same fluctuation
   as the fully random one: CALC section 4.2 bounds it with a binomial
   tail and obtains, for 64 words, 2.35, 1.15 and 0.54 dB at a loss of
   half for 96, 320 and 1,280 tones `[bound]`, where the hypergeometric
   figures above are 2.34, 1.14 and 0.53 dB; at losses of 90 % and 95 %
   the two agree within 0.01 dB wherever both give a figure. An unmixed
   order inside stripes removes the draw but resonates with a periodic
   loss of the stripe period (CALC section 2, Table E).

Zummo, Yeh and Stark (2005, abstract only) and Lapidoth (1994, not opened)
are the literature's treatment of the same question for binary and
convolutional codes on block-fading and block-erasure channels; their
numbers were not obtained.

## 8 Decoding when the receiver does not know which symbols were lost

### 8.1 Algebraic view: a factor of two

Unflagged wrong symbols cost twice what flagged ones do: `2t + e <= n - k`
(section 7.1); a burst needs redundancy of twice its length when its
position is unknown and once when known (section 5.2); the guard space on
the classic bursty channel is `(1 + R)/(1 - R)` bursts against
`R/(1 - R)` (section 5.3, recalled). All `[proven]` or `[bound]` for
worst-case patterns.

### 8.2 Adversarial view: the factor disappears when the corruptor cannot see the symbol

Section 3.3: for a large alphabet, replaced symbols cost `2p` against an
adversary that sees the symbol it replaces, and only `p` when it does not,
because a keyed tag inside each symbol lets the receiver detect the
replacement and turn it into an erasure (Dey, Jaggi and Langberg, Theorem 2
and its proof outline, opened) `[proven]`. The tag costs rate: a detection
failure probability of `2^(-b)` needs about `b` bits per symbol, which is
negligible asymptotically and not at ten bits per word `[review
inference]`.

### 8.3 Mismatched decoding: a coherent receiver that assumes no loss

Merhav, Kaplan, Lapidoth and Shamai (1994; not opened) established the
generalised mutual information as a rate achievable with a decoder that
uses a metric not matched to the channel. Lapidoth and Shamai (2002;
abstract of the Technion report version opened, cut short at its last
line) apply it to fading known imperfectly: Gaussian code books with a
scaled nearest-neighbour decoder, optimal under perfect knowledge, are not
robust to estimation error, and the error must be small compared with the
reciprocal of the signal-to-noise ratio to avoid degradation.

For an on/off loss of unknown position seen by a coherent receiver, the
standard worst-case-noise argument (the receiver uses the mean gain `f` and
treats the remainder as noise) gives the achievable rate
`log2(1 + f² γ / (1 + f(1 - f) γ))` `[bound; derived by this review with
that argument, in the spirit of the papers above, whose formulas were not
read]`. Script Table H2 `[derived]`: at low signal-to-noise ratio this is a
share `f` of what a receiver that knows the pattern obtains (0.501 at
-20 dB for `f = 0.5`; 0.100 for `f = 0.1`). The reason is that amplitudes,
not energies, are averaged: the useful power falls as `f²`. CALC Table 5 is
the same law for a single coherently integrated interval (half the interval
lost costs 6.02 dB). The bound is an achievable rate for one simple
receiver, not a limit on all receivers.

### 8.4 Noncoherent energy summation: no penalty against the energy rule

Section 4.3: an equal-weight energy sum needs no knowledge of the loss to
meet the energy rule exactly, because lost tones add only their noise and
the retained energy adds linearly in the noncentrality `[proven]`. Here the
unflagged case is the baseline, and knowledge is a gain (section 4.4).

### 8.5 Can the loss be learned?

McEliece and Stark (1984; not opened, recalled) show for channels whose
interference state is constant over blocks that the capacity without side
information approaches the capacity with it as the blocks grow long: a
state that persists can be learned at vanishing cost. The compound-channel
result of section 3.1 says the same for a state that lasts the whole
transmission. Both are asymptotic.

For this modem `[review inference]`: learning that a stretch was lost
means detecting the absence of signal energy over that stretch. From CALC
Table 1 `[derived]` a tone at the decoding threshold has a signal-to-noise
ratio between +3.8 dB (32 tones) and -8.1 dB (3,200 tones); with the margin
intact it is `M` dB stronger, for example +13.6 dB per tone for 96 tones
and 13 dB. So before a loss, and in the clear parts of an on/off loss,
individual tones are not weak when the margin is large, and a loss lasting
several tones is in principle detectable; near the threshold, or for
partial attenuation, only stretches comparable with a word are. This
bears on a sentence of the brief (section 13).

## 9 What the literature supports about the four claims

Each statement gives its label and its conditions. "The energy rule" is
success whenever the retained share of energy is at least `10^(-M/10)`.

### 9.1 Claim (a): with spreading over the whole message, any loss that leaves `10^(-M/10)` of the energy is tolerated

**A1 `[proven]` (noncoherent, exact).** For equal-weight summation of tone
energies in stationary Gaussian noise of known, equal level, with timing
and frequency known, the probability that a wrong word outscores the true
word depends on the loss only through the signal energy that arrived in the
tones where the two words differ (section 4.3; CALC section 1; script
Table A). The receiver needs no knowledge of the loss. Uniform attenuation
by `M` dB and any on/off or graded pattern leaving the same energy in
those tones are equivalent.

**A2 `[proven]`, asymptotic (coherent, receiver knows the gains).** A
single code exists that is reliable on every realisation of `L` blocks for
which `(1/L) Σ log2(1 + g_l γ) > R` (Tse and Viswanath 2005). At low
per-symbol signal-to-noise ratio this condition is the energy rule
`[derived]`; at higher values an on/off loss is tolerated only up to
`1 - log2(1 + γ/m)/log2(1 + γ)` (script Table H3: 25 % instead of 50 % at
10 dB per symbol and 3 dB of margin). In the low-rate regime repetition
with maximal-ratio combining is within `(2^r - 1)/(r ln 2)` of ideal
(section 2.5).

**A3 `[proven]` (block erasures).** On a channel that erases whole blocks
with flags, a blockwise MDS code of normalised rate `r` decodes if and
only if a share at least `r` of the blocks survives, and no code does
better (Guillén i Fàbregas 2006). With `r = 10^(-M/10)` this is claim (a)
at block granularity.

**A4 `[proven]`, in probability (what "any" can mean for independently
coded words).** With a uniformly random keyed placement, every fixed loss
pattern acts on the code as a uniformly random pattern of the same weight
(section 3.4). The energy rule then holds for each word up to the sampling
fluctuation of section 7.3 `[derived]`: 0.3 to 0.6 dB for 1,280 tones per
word and a loss of half (1.4 to 2.9 dB for a loss of 95 %), 1.1 to 2.5 dB
for 96 tones and a loss of half, and no bound for 96 tones and a loss of
90 % in messages of 64 words or more. For a single word (`W = 1`) there is
no fluctuation. A striped layout removes the fluctuation for losses long
against a stripe and keeps it for losses scattered at the scale of single
tones (CALC section 4; section 7.3).

**A5 `[proven]` (what "any" cannot mean).** For independently coded words
and any layout known to the pattern, a loss of the slots of one word, a
share `1/W` of the message, loses that word. A literal worst-case
guarantee at the level of the whole message needs a code across words
(section 9.3) or a pattern that is independent of the key.

**Conditions that every form of (a) shares.** The loss must not raise the
noise or add another signal. The loss must be constant over each
coherently integrated interval, or it costs twice in decibels (CALC
Table 5; section 8.3). The receiver must already know where the message is
in time and frequency. The margin must be reckoned against the same
detector's own requirement, which for an energy sum rises with the number
of tones (section 4.3).

### 9.2 Claim (b): an interleaver spanning only part of the message cannot achieve that

**B1 `[proven]`.** If the information of some word is carried only by
symbols inside a part of the message, a loss covering that part leaves
zero mutual information about that word; no decoder recovers it, whatever
the margin.

**B2 `[proven]` (Singleton form).** A code of normalised rate `r` over `F`
blocks has block diversity at most `1 + floor(F(1 - r))` (Knopp and
Humblet). Groups of words with nothing joining them are `F` blocks at
`r = 1`: block diversity 1, no group may be lost.

**B3 `[derived]`.** Under the energy rule the largest contiguous loss
covered is `(G/W)(1 - 10^(-M/10))` of the message for groups of `G` words
in a `W`-word message (script Table F1; CALC section 2 for the present
layout). The margin scales the tolerance inside a group; it cannot extend
it beyond the group.

**B4 `[proven]` (streaming form).** With a decoding span of `T` units and
rate `R` the longest burst erasure that can be corrected is `T(1 - R)/R`
units (Martinian and Sundberg; Badr and others; Fong and others).

### 9.3 Claim (c): a code over whole words achieves the same exchange at word granularity, and what it loses

**C1 `[proven]`.** An MDS code of `n` words carrying `k` recovers the
message from any `k` words whose positions are known, and from `e` missing
and `t` wrong words when `2t + e <= n - k`. Over ten-bit symbols such
codes exist for `n <= 1023` (extensions aside). With `k/n = 10^(-M/10)`
this is the exchange of claim (a) at word granularity, and it is literal:
it holds for every pattern of whole-word loss, for a late start, and for
losses longer than any interleaving group.

**C2 `[derived]`.** With hard word decisions and no interleaving it
guarantees only `(1 - r)(1 - 1/m_i)` of the message energy against the
least favourable pattern, and only `10 log10(m_i)` dB against uniform
attenuation, where `m_i` is the margin left to each word (section 7.2).
For a 13 dB budget the best split guarantees 60 % where even spreading
gives 95 %.

**C3 `[derived]` (CALC section 3).** At equal airtime and energy an outer
code is not a substitute for spreading; against partial attenuation deeper
than the words' reduced margin it is worse than no code.

**C4 `[proven]`.** Fountain alternatives at this size: a random linear
code over 1,024 elements fails with probability between `q^(-δ-1)` and
`q^(-δ)/(q-1)` with `δ` words beyond `k` (Liva, Paolini and Chiani,
second-hand): about 10⁻³, 10⁻⁶ and 10⁻⁹ for 0, 1 and 2 extra words. Binary
fountain codes need `log2(1/δ)` extra packets (MacKay). Sparse-graph
fountain codes are reported for `k` near 10,000 (MacKay).

**C5 `[review inference]`.** The outer code needs what the classical
erasure channel provides for free: a flag for each lost word, or spare
redundancy to find wrong words; the position of each surviving word in the
code; and the code's dimensions. A transmission with no length field
supplies the last two only through its calendar and through hypotheses.

**C6 `[review inference]`.** The two structures answer different patterns:
spreading answers partial and repeated losses and uniform attenuation at
no cost in margin; a code across words answers the loss of whole spans,
including spans longer than the spreading. The theory read here does not
make either a substitute for the other, and it does not say that a
combination is the best structure available.

### 9.4 Claim (d): what no code can achieve

**D1 `[proven]`.** Reliable decoding of `K` bits needs a received energy
of at least `K N0 ln 2` (-1.59 dB per bit), with or without receiver
knowledge of fading (Shannon; Verdú 2002, second-hand). At finite size the
requirement is higher: -1.57 dB needs 10⁶ bits without feedback
(Polyanskiy, Poor and Verdú 2011, abstract).

**D2 `[proven]`.** For the energy-summing detector a loss beyond the
margin is a shortfall like any other: by A1 its failure probability is
that of a uniform attenuation of the same total. CALC Table 2 gives the
curve: 3 to 6 % failures at 1 dB short, 59 to 78 % at 3 dB short
`[derived]`.

**D3 `[proven]`.** No code of normalised rate `r` over `F` blocks survives
the loss of more than `floor(F(1 - r))` blocks (Singleton). With binary
symbols and a pattern chosen with knowledge of the codeword, nothing
survives a loss of half (section 3.3); with large symbols and flags the
limit is `1 - r`.

**D4 `[proven]`.** Without feedback and with a channel that can be
arbitrarily bad for the whole transmission, no fixed-rate code has zero
outage: the strict capacity of the block-fading channel is zero (Tse and
Viswanath; Boutros and others). The margin sets where the outage begins;
it does not abolish it. A loss of the whole message, or of all but less
than `10^(-M/10)` of it, is lost.

**D5 `[proven]`, by abstract.** Not knowing when a transmission occurs has
a price in energy: the minimum cost of sending `B` bits asynchronously is
`(B + H) k_sync`, `k_sync` being the synchronous cost per bit and `H` a
measure of the timing uncertainty, equal to its entropy for most arrival
laws (Chandar, Tchamkerten and Tse; abstract only). Every erasure result
above assumes that the receiver knows which symbol is which. If the part
of the message that survives is too weak to be found, no code over the
message helps `[review inference]`.

**D6 `[review inference]`.** A receiver that ends a message on physical
quiet cannot distinguish a loss that lasts as long as its quiet rule from
the end of the message. This is a property of the completion rule, not of
any code; a code across the message could expose the difference only if
its structure reveals that the message is incomplete.

**D7 `[proven]`.** A loss inside a coherently integrated interval costs
twice in decibels (amplitudes add), and a loss that brings extra noise is
not covered by any energy rule (CALC section 1.2; section 8.3).

### 9.5 Gaps between what is proven and what the modem needs

| What the theory assumes | What the brief describes | Status |
| --- | --- | --- |
| The receiver knows the timing of every symbol | Blind acquisition of timing, frequency and drift | Open. D5 says there is a price; none of the erasure theorems includes it. |
| Erasures are flagged | Lost tones are noise at the usual level | Closed for equal-weight energy sums (A1). Open for the real scorer, which normalises and clips (CALC). |
| Block length tends to infinity | Ten-bit words of 32 to a few thousand tones, 1 to 130 words | Partly closed: exact error formulas for the energy sum; MDS codes have no length penalty; sampling fluctuation quantified (section 7.3). Not closed for joint decoding across words. |
| The receiver knows the gains (coherent theory) | Mostly noncoherent energy detection | A1 is the noncoherent counterpart. No noncoherent counterpart of the universal-code theorem (A2) was found in this pass. |
| Losses are independent, Rayleigh or two-state | Long-tailed, non-stationary obstruction (other reviews) | Open here; the theorems on arbitrary patterns (sections 3 and 5) do not need a law, the outage figures do. |
| Code dimensions are known | No header, no length field | Open (C5). |
| Noise is stationary | Transponder gain changes, interference | Open (D7). |
| The receiver starts at the first block (Erez and others) | A receiver may join late | Covered in principle by "any `k` of `n`" codes (C1), given positions. |
| Unlimited decoder | A computational ceiling that is the first design objective | Not treated here (review IC). |

## 10 Sources and how each was read

Opened (passages named):

1. R. Knopp and P. A. Humblet, "On Coding for Block Fading Channels",
   Institut Eurécom Technical Report 34, 23 December 1997 (submitted
   version of IEEE Trans. Inf. Theory 46(1):189-205, 2000,
   DOI 10.1109/18.817517). Abstract, introduction, section 4.1 with
   Theorem 1 and proof, section 4.2.1.
   <https://www.eurecom.fr/publication/31/download/cm-knopra-971223.pdf>
2. A. Guillén i Fàbregas and G. Caire, "Coded modulation in the
   block-fading channel: coding theorems and code construction", IEEE
   Trans. Inf. Theory 52(1):91-114, 2006, DOI 10.1109/TIT.2005.860414.
   Abstract, introduction, Lemma 1, Theorem 1 (symbols lost in extraction).
   <https://www.upf.edu/documents/221459052/223029041/bcc_final_it.pdf>
3. J. J. Boutros, A. Guillén i Fàbregas, E. Biglieri and G. Zémor,
   "Low-density parity-check codes for nonergodic block-fading channels",
   IEEE Trans. Inf. Theory 56(9):4286-4300, 2010,
   DOI 10.1109/TIT.2010.2053890. Introduction, section II, Propositions 1
   to 3, section IV-A. <https://arxiv.org/abs/0710.1182>
4. A. Guillén i Fàbregas, "Coding in the block-erasure channel", IEEE
   Trans. Inf. Theory 52(11):5116-5121, 2006, DOI 10.1109/TIT.2006.883556.
   Abstract, sections I to III.
   <https://www.upf.edu/documents/221459052/223029041/bbec_letter_it_final.pdf>
5. D. Tse and P. Viswanath, *Fundamentals of Wireless Communication*,
   Cambridge University Press, 2005, chapter 5, sections 5.4.1, 5.4.3,
   5.4.4 and 5.4.5.
   <https://web.stanford.edu/~dntse/Chapters_PDF/Fundamentals_Wireless_Communication_chapter5.pdf>
6. Z. Chen, S. Jaggi and M. Langberg, "A characterization of the capacity
   of online (causal) binary channels", STOC 2015,
   DOI 10.1145/2746539.2746591. Abstract, sections 1.1 and 1.2.
   <https://arxiv.org/abs/1412.6376>
7. R. Bassily and A. Smith, "Causal erasure channels", SODA 2014,
   DOI 10.1137/1.9781611973402.133. Abstract and introduction.
   <https://arxiv.org/abs/1409.3893>
8. B. K. Dey, S. Jaggi and M. Langberg, "Codes against online
   adversaries", preprint 2008 (journal version "…: large alphabets", IEEE
   Trans. Inf. Theory 59(6):3304-3316, 2013, DOI 10.1109/TIT.2013.2245717).
   Abstract, Theorems 1 to 3, proof outline. <https://arxiv.org/abs/0811.2850>
9. U. Erez, M. D. Trott and G. W. Wornell, "Rateless coding for Gaussian
   channels", arXiv version of 2011 (journal: IEEE Trans. Inf. Theory,
   2012; volume and DOI not confirmed). Abstract, introduction, channel
   model, equation 30 and its text, the part on time-varying channels.
   <https://arxiv.org/abs/0708.2575>
10. D. J. C. MacKay, "Fountain codes", IEE Proceedings Communications
    152(6):1062-1068, 2005, DOI 10.1049/ip-com:20050237. Sections on
    Reed-Solomon codes, the random linear fountain, Luby-transform codes.
    <https://www.inference.org.uk/mackay/fountain.pdf>
11. F. Lázaro, G. Garrammone and G. Liva, "Parallel concatenation of
    non-binary linear random fountain codes with maximum distance separable
    codes", IEEE Trans. Commun. 61(10):4067-4075, 2013,
    DOI 10.1109/TCOMM.2013.090513.120834 (Crossref lists the first author
    as Blasco; the DOI printed on the preprint is an earlier form that
    Crossref does not know). Abstract and introduction.
    <https://arxiv.org/abs/1909.08545>
12. A. Badr, P. Patil, A. Khisti, W.-T. Tan and J. Apostolopoulos, "Layered
    constructions for low-delay streaming codes", IEEE Trans. Inf. Theory
    63(1):111-141, 2017, DOI 10.1109/TIT.2016.2618924. Abstract,
    introduction, Theorem 1, Lemma 2, proof of the upper bound.
    <https://arxiv.org/abs/1308.3827>
13. S. L. Fong, A. Khisti, B. Li, W.-T. Tan, X. Zhu and J. Apostolopoulos,
    "Optimal streaming codes for channels with burst and arbitrary
    erasures", arXiv 2018 (conference version ISIT 2018,
    DOI 10.1109/ISIT.2018.8437832). Sections I-C, I-D, II-C.
    <https://arxiv.org/abs/1801.04241>
14. J. Castura and Y. Mao, "Rateless coding and relay networks", IEEE
    Signal Processing Magazine 24(5):27-35, 2007,
    DOI 10.1109/MSP.2007.904814. Background and the part headed
    "Rateless coding".
    <https://www.site.uottawa.ca/~yymao/impact/CasturaMaoRatelessSP.pdf>
15. Repository: [`../calc/README.md`](../calc/README.md) and
    [`../calc/word_energy_rule.out.txt`](../calc/word_energy_rule.out.txt).

Opened through an automatic summary of the page (not read line by line):

16. M. C. Gursoy, H. V. Poor and S. Verdú, "The noncoherent Rician fading
    channel, part II: spectral efficiency in the low-power regime", IEEE
    Trans. Wireless Commun. 4(5):2207-2221, 2005,
    DOI 10.1109/TWC.2005.853971.
    <https://ar5iv.labs.arxiv.org/html/cs/0501067>
17. Wikipedia, "Arbitrarily varying channel" and "Burst error-correcting
    code", read 26 December 2026.
    <https://en.wikipedia.org/wiki/Arbitrarily_varying_channel>,
    <https://en.wikipedia.org/wiki/Burst_error-correcting_code>
18. L. J. García Villalba and others, "Efficient algorithms for searching
    optimal shortened cyclic single-burst-correcting codes", 2011.
    <https://ar5iv.labs.arxiv.org/html/1101.5411>

Abstract only:

19. W. Yang, G. Durisi, T. Koch and Y. Polyanskiy, "Quasi-static
    multiple-antenna fading channels at finite blocklength", IEEE Trans.
    Inf. Theory 60(7):4232-4265, 2014, DOI 10.1109/TIT.2014.2318726.
    <https://arxiv.org/abs/1311.2012>
20. Y. Polyanskiy, H. V. Poor and S. Verdú, "Minimum energy to send k bits
    through the Gaussian channel with and without feedback", IEEE Trans.
    Inf. Theory 57(8):4880-4902, 2011, DOI 10.1109/TIT.2011.2159041.
    <https://dspace.mit.edu/handle/1721.1/81369>
21. V. Chandar, A. Tchamkerten and D. Tse, "Asynchronous capacity per unit
    cost", arXiv 2010, revised 2012 (conference version ISIT 2010,
    DOI 10.1109/ISIT.2010.5513323). <https://arxiv.org/abs/1007.4872>
22. B. K. Dey, S. Jaggi, M. Langberg and A. D. Sarwate, "Upper bounds on
    the capacity of binary channels with causal adversaries", IEEE Trans.
    Inf. Theory 59(6):3753-3763, 2013, DOI 10.1109/TIT.2013.2245721.
    <https://arxiv.org/abs/1204.2587>
23. M. Langberg, "Oblivious channels", ISIT 2006,
    DOI 10.1109/ISIT.2006.261560. <https://arxiv.org/abs/cs/0601041>
24. A. Lapidoth and S. Shamai (Shitz), "Fading channels: how perfect need
    'perfect side information' be?", IEEE Trans. Inf. Theory
    48(5):1118-1134, 2002, DOI 10.1109/18.995552; abstract of the Technion
    CCIT Report 305 version.
    <https://ece.technion.ac.il/wp-content/uploads/2021/01/publication_abstract_305-1.pdf>
25. Through index records returned by a search (the pages themselves
    refused or were gone): S. Verdú, "Spectral efficiency in the wideband
    regime", IEEE Trans. Inf. Theory 48(6):1319-1343, 2002,
    DOI 10.1109/TIT.2002.1003824; S. A. Zummo, P.-C. Yeh and W. E. Stark,
    "A union bound on the error probability of binary codes over
    block-fading channels", IEEE Trans. Veh. Technol. 54(6):2085-2093,
    November 2005, DOI 10.1109/TVT.2005.858173; G. D. Forney, "Burst-correcting
    codes for the classic bursty channel", IEEE Trans. Commun. Technol.
    19(5):772-781, 1971, DOI 10.1109/TCOM.1971.1090719.

Second-hand and not opened are listed in section 13.

## 11 What this review does not establish

- **Anything about the real receiver.** The energy rule is exact for plain
  equal-weight energy summation. The modem's scorer, its coherent
  branches, its admission and quiet decisions and its blind search were
  not examined.
- **That any structure is best.** The theorems bound what is possible and
  show what particular structures guarantee. They do not show that
  whole-message spreading, an outer code, or their combination is the
  best achievable for this modem, and better structures may exist. In
  particular no result was found for a short, noncoherent, blind
  transmission that is simultaneously near the energy rule for partial
  losses and literal for whole-span losses.
- **A noncoherent universal-code theorem.** The statement that one code is
  reliable on every block-fading realisation outside outage was read only
  for coherent reception with receiver knowledge of the gains.
- **A converse for unflagged loss beyond the memoryless case.** The bound
  of section 4.2 (script Table I) is this review's own, holds only for
  losses that are independent from tone to tone, and fixes the exchange
  only up to a constant. For losses with memory, which are the losses the
  brief describes, no bound was obtained.
- **The joint soft decoder of section 7.2.** Its tolerance is an
  inference; no analysis, complexity estimate or source was obtained.
- **Numbers for finite interleaving of real codes** from Lapidoth (1994)
  and Zummo, Yeh and Stark (2005): not obtained.
- **The energy penalty of short blocks** as a curve (Polyanskiy, Poor and
  Verdú 2011, full text) and its noncoherent counterpart: not obtained.
- **The cost of acquisition under loss.** Only the abstract of one paper
  on asynchronous communication was read; nothing here quantifies the
  search the modem performs.
- **How losses behave in nature.** Every pattern here is either arbitrary
  within a budget or idealised. The other reviews supply durations.

## 12 Searches not run

Fourteen web searches were run (block-fading coding theorems; Knopp and
Humblet; Lapidoth and Narayan; Verdú 2002; minimum energy for `k` bits;
Forney 1971; fountain codes over large fields; Martinian and Sundberg;
Zummo, Yeh and Stark; Lapidoth and Shamai; Langberg with Csiszár and
Narayan; Malkamäki and Leib; Lapidoth 1994; Castura and Mao). Not run:

- Noncoherent block-fading outage and diversity with square-law combining
  (for example Stark's work on frequency-hopped coded systems with
  partial-band interference); left to review NC.
- Soft-decision or list decoding of Reed-Solomon codes at short length
  (Koetter and Vardy; ordered-statistics decoding) and joint decoding of
  concatenated codes with orthogonal inner signalling.
- Codes for channels with unknown or random start time beyond the one
  abstract (Tchamkerten, Chandar and Wornell on strong asynchronism;
  frame synchronisation bounds).
- Finite-block-length bounds for noncoherent orthogonal signalling and for
  block-fading with few blocks.
- Unequal error protection, priority encoding transmission, and
  multiple-description approaches to graceful degradation.
- The RaptorQ specification's failure probabilities at small block size.
- Burst-erasure capability of cyclic codes (a citable source for the
  recalled statement of section 5.2) and the text of Gallager's bound.
- Wesel and Cioffi (1995) on the Singleton bound with finite interleaving.

## 13 Sources named but not opened

Results attributed to these are from memory or second-hand as marked in
the text. DOIs are from Crossref for the exact title.

- L. H. Ozarow, S. Shamai and A. D. Wyner, "Information theoretic
  considerations for cellular mobile radio", IEEE Trans. Veh. Technol.
  43(2):359-378, 1994, DOI 10.1109/25.293655 (second-hand: sources 2, 3).
- E. Biglieri, J. Proakis and S. Shamai, "Fading channels:
  information-theoretic and communications aspects", IEEE Trans. Inf.
  Theory 44(6):2619-2692, 1998, DOI 10.1109/18.720551 (second-hand: 2, 3).
- E. Malkamäki and H. Leib, "Coded diversity on block-fading channels",
  IEEE Trans. Inf. Theory 45(2):771-781, 1999, DOI 10.1109/18.749028, and
  "Evaluating the performance of convolutional codes over block fading
  channels", 45(5):1643-1646, 1999, DOI 10.1109/18.771235 (second-hand: 2).
- A. Lapidoth, "The performance of convolutional codes on the block
  erasure channel using various finite interleaving techniques", IEEE
  Trans. Inf. Theory 40(5):1459-1473, 1994, DOI 10.1109/18.333861
  (second-hand: 3, 4).
- R. C. Singleton, "Maximum distance q-nary codes", IEEE Trans. Inf.
  Theory 10(2):116-118, 1964, DOI 10.1109/TIT.1964.1053661 (second-hand: 1).
- D. Blackwell, L. Breiman and A. J. Thomasian, "The capacity of a class of
  channels", Ann. Math. Statist. 30(4):1229-1241, 1959,
  DOI 10.1214/aoms/1177706106, and "The capacities of certain channel
  classes under random coding", 31(3):558-567, 1960,
  DOI 10.1214/aoms/1177705783 (recalled).
- R. Ahlswede, "Elimination of correlation in random codes for arbitrarily
  varying channels", Z. Wahrscheinlichkeitstheorie verw. Gebiete
  44:159-175, 1978, DOI 10.1007/BF00533053 (recalled).
- I. Csiszár and P. Narayan, "The capacity of the arbitrarily varying
  channel revisited: positivity, constraints", IEEE Trans. Inf. Theory
  34(2):181-193, 1988, DOI 10.1109/18.2627 (index record and source 17).
- A. Lapidoth and P. Narayan, "Reliable communication under channel
  uncertainty", IEEE Trans. Inf. Theory 44(6):2148-2177, 1998,
  DOI 10.1109/18.720535 (index record).
- M. Langberg, "Oblivious communication channels and their capacity", IEEE
  Trans. Inf. Theory 54(1):424-429, 2008, DOI 10.1109/TIT.2007.911217
  (second-hand: 6).
- C. E. Shannon's capacity papers (1948, 1949); M. J. E. Golay, "Note on
  the theoretical efficiency of information reception with PPM", Proc.
  IRE, 1949 (recalled; no DOI found).
- Y. Polyanskiy, H. V. Poor and S. Verdú, "Channel coding rate in the
  finite blocklength regime", IEEE Trans. Inf. Theory 56(5):2307-2359,
  2010, DOI 10.1109/TIT.2010.2043769 (recalled).
- S. H. Reiger, "Codes for the correction of
  'clustered' errors", IRE Trans. Inf. Theory 6(1):16-21, 1960,
  DOI 10.1109/TIT.1960.1057558 (second-hand: 17, 18).
- R. G. Gallager, *Information Theory and Reliable Communication*, Wiley,
  1968 (recalled).
- E. Martinian and C.-E. W. Sundberg, "Burst erasure correction codes with
  low decoding delay", IEEE Trans. Inf. Theory 50(10):2494-2502, 2004,
  DOI 10.1109/TIT.2004.834844 (second-hand: 12, 13).
- M. Luby, "LT codes", FOCS 2002, DOI 10.1109/SFCS.2002.1181950;
  A. Shokrollahi, "Raptor codes", IEEE Trans. Inf. Theory 52(6):2551-2567,
  2006, DOI 10.1109/TIT.2006.874390 (second-hand: 10, 11).
- G. Liva, E. Paolini and M. Chiani, "Performance versus overhead for
  fountain codes over F_q", IEEE Commun. Lett. 14(2):178-180, 2010,
  DOI 10.1109/LCOMM.2010.02.092080 (second-hand: 11).
- J. Castura and Y. Mao, "Rateless coding over fading channels", IEEE
  Commun. Lett. 10(1):46-48, 2006, DOI 10.1109/LCOMM.2006.1576565 (not
  used for any statement).
- G. D. Forney, *Concatenated Codes*, MIT Press, 1966, and "Generalized
  minimum distance decoding", IEEE Trans. Inf. Theory 12(2):125-131, 1966,
  DOI 10.1109/TIT.1966.1053873 (recalled).
- N. Merhav, G. Kaplan, A. Lapidoth and S. Shamai (Shitz), "On information
  rates for mismatched decoders", IEEE Trans. Inf. Theory
  40(6):1953-1967, 1994, DOI 10.1109/18.340469 (recalled).
- R. J. McEliece and W. E. Stark, "Channels with block interference", IEEE
  Trans. Inf. Theory 30(1):44-53, 1984, DOI 10.1109/TIT.1984.1056848
  (recalled).
- R. D. Wesel and J. M. Cioffi (1995), as cited by Knopp and Humblet.
- J. G. Proakis, *Digital Communications* (the closed form used in the
  script; recalled, and checked by Monte Carlo in script Table A).

## 14 Contradictions and doubts

**Between sources.**

1. *Does a causal adversary cost more than an oblivious one?* For binary
   symbols yes (erasure capacity `1 - 2p` against `1 - p`: Chen, Jaggi and
   Langberg; Bassily and Smith). For a large alphabet Dey, Jaggi and
   Langberg find that a causal adversary with no delay is as strong as an
   omniscient one for replaced symbols, while erasures cost `p` in every
   model. These are consistent once alphabet and flagging are kept apart,
   but a reader who carries "any half is the limit" from the binary
   results to ten-bit symbols with flags would be wrong.
2. *Is a blockwise MDS code enough?* On the block-erasure channel it is
   exactly optimal (Guillén i Fàbregas 2006). On noisy block-fading
   channels it is necessary and not sufficient (Boutros and others 2010,
   crediting Guillén i Fàbregas and Caire 2006). Both are right; the
   second is the one that applies when surviving blocks are noisy, which
   is this modem's case.
3. *Is repetition good or bad?* Tse and Viswanath, and Erez, Trott and
   Wornell, find it nearly optimal at low rate with coherent combining.
   CALC Table 1 and script Table B find that spreading a fixed amount of
   information over more noncoherent looks costs 5.3 to 5.4 dB from 64 to
   1,280 tones. There is no conflict: the first is coherent with known
   gains, the second noncoherent. But "at low signal-to-noise ratio
   repetition is free" must not be carried over to energy summation.
4. *A citation slip in a source.* The reference list of Guillén i Fàbregas
   and Caire (2006) gives Knopp and Humblet's paper the volume, issue and
   pages of Malkamäki and Leib's 1999 correspondence. Boutros and others
   (2010) and Crossref give 46(1):189-205, 2000, used here.
5. *A preprint DOI that is not registered.* The DOI printed on the arXiv
   copy of Lázaro, Garrammone and Liva is not known to Crossref; the
   registered one is given in section 10.

**Between sources and the brief or the calculations.**

6. *Date of one item.* The scope names "Zummo and Stark 2006"; the paper
   is by Zummo, Yeh and Stark, November 2005.
7. *Form of the Singleton bound.* The scope writes `1 + floor(F(1 - R))`.
   In the sources `R` is divided by the bits per symbol of the alphabet;
   the two agree when `R` is the normalised rate.
8. *Required energy.* This review's closed form with a union bound gives
   about 1 dB less than CALC Table 1 at every size (section 4.3). The
   models differ (CALC adds an admission threshold and a random code book)
   and the difference is in the expected direction, but it was not
   reconciled term by term.
9. *"an individual tone is often far below the noise in its own bin".* By CALC Table 1 a
   tone at the decoding threshold is between +3.8 dB and -8.1 dB against
   the noise in its bin, and with a 13 dB margin intact it is 13 dB
   stronger. The brief's sentence therefore describes the threshold
   condition with many tones per word, not a transmission received with
   its margin. This matters for whether a receiver could learn which tones
   were lost (section 8.5) `[review inference]`.
10. *"Any half."* The literature supports the target in three distinct
    senses that should not be merged: exactly, for an energy sum, given
    that each word's retained share equals the message's (A1); in
    probability over a key, for independently coded words (A4); and
    literally for every pattern only at the granularity of an MDS code's
    symbols (C1). For independently coded words the literal sense is
    impossible (A5).

**Doubts about this review's own statements.**

11. The small-signal information law and the chi-square bound of section
    4.2, and the mismatched bound of section 8.3, were derived here and
    not checked against a source. The identity under the chi-square bound
    was checked numerically (script Table I); the argument around it was
    not reviewed by anyone else. Review NC should be preferred where it
    gives exact curves.
12. Statements marked "(recalled)" rest on memory: the compound-channel
    and arbitrarily-varying-channel theorems, Ahlswede's dichotomy, the
    erasure-channel dispersion, the Gallager bound, the burst-erasure
    capability of cyclic codes, generalised minimum distance decoding, and
    McEliece and Stark's result. They are standard, but none was verified
    in this pass.
13. Several opened pages were read through an automatic summariser that
    declined to quote at length; where the extracted PDF text was read
    directly this is said in section 10. The Wikipedia summary of the
    arbitrarily varying channel was partly garbled, and the formulas in
    section 3.2 are the standard ones rather than that page's.

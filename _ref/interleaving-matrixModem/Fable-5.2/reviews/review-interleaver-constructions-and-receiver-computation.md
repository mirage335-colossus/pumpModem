# Interleaver constructions and what they cost a receiver: spread, length-agnostic layouts, memory, synchronisation and fast decoding

26 December 2026 · evidence review for the Fable-5.2 interleaving research pass ·
research only: no modem code, interface or planner value is changed

Companion arithmetic: `scripts/review-interleaver-constructions-and-receiver-computation.py`
and its output `scripts/review-interleaver-constructions-and-receiver-computation.out.txt`
(standard-library Python 3, run with `python3 -I`, about 30 s). Script
sections are cited as "script A" to "script J". Everything the script prints
is theoretical placement arithmetic, labelled `[derived]` (one table is
`[modelled]`); none of it is a measurement of the modem.

## 1 Scope, terms and reading conventions

### 1.1 Scope

This review covers the constructions by which the symbols of a message can be
spread over its whole duration, and what each construction costs a receiver
that (a) does not know the message length or start in advance, (b) keeps a
bounded history, and (c) should do its heavy work as fast Fourier transforms
and dense matrix products. It follows the seven ranked items of its scope:
convolutional interleavers; prunable, nested and variable-length
interleavers; spread guarantees and low-discrepancy placement; interleaving
matched to burst erasures, block fading and periodic fades; receiver memory
and late entry; finding the start and length without a header; and fast
decoding. Information theory, noncoherent detection, propagation and fielded
practice belong to other reviews and are mentioned only where a source read
here speaks to them.

### 1.2 Terms used here

- **Symbol**: one transmitted tone visit. **Word** (or codeword): the group
  of `n` symbols that is decoded together; in the brief's terms `n = 32L`.
  **Message**: `W` words, `N = W·n` symbol slots.
- **Layout**: the rule that says which word and which symbol of that word
  occupies each slot of the airtime. An interleaver is one way to state a
  layout.
- **Span** of a word: the time from its first to its last symbol.
- **Pairwise spread** `S`: any two symbols that are close in code order are
  at least `S` apart on the channel (precise forms in section 2).
- **Discrepancy** of a word's positions: the largest difference, over all
  contiguous intervals of the airtime, between the number of that word's
  symbols inside the interval and the number it would hold if the word were
  perfectly evenly spread. It is counted in symbols.
- **Shortfall** (this review's measure, in decibels): for a given loss
  pattern, `10·log10(mean surviving fraction over all words / surviving
  fraction of the worst word)`. A shortfall of 0 dB means the worst word
  lost exactly the same share as the message as a whole, so a margin of
  `m` dB would be spent entirely on the loss itself. It is an energy
  bookkeeping measure only; whether a noncoherent receiver converts
  surviving energy into decoding at that rate is another review's subject.
- **Layout hypothesis**: one candidate (length, start) pair for which the
  receiver must regroup its tone evidence and rescore the words.
- **Fixed gather**: a deinterleaving step that is a table lookup with no
  arithmetic on the data, and whether one table serves many hypotheses.

A margin of `m` dB corresponds to a tolerable lost fraction
`f = 1 − 10^(−m/10)`: 3 dB to 49.9 %, 6 dB to 74.9 %, 10 dB to 90.0 %,
13 dB to 95.0 % `[derived]` (script J).

### 1.3 Evidence labels and how sources were read

Labels follow the brief. Reading status is stated per source in section 12
with these meanings: **opened** means I read the text of the document
(usually extracted from the PDF); **opened (tool summary)** means the page
was fetched but its content reached me as a summary written by the fetch
tool, so wording and numbers are one step removed and are flagged where they
matter; **abstract only**; **second-hand** (the citing source is named);
**not opened**. To respect quotation limits this review paraphrases
throughout and contains one short direct quotation (section 6.5).

### 1.4 The findings in brief

1. Two different properties are both called "spread". The pairwise spread
   used for turbo-code interleavers is bounded by `√(2N)` `[proven]`
   (second-hand), which is 1.1 % of the airtime for a 130-word message of
   128-symbol words `[derived]`. It says nothing about an outage of a large
   fraction of a message. What governs that case is the discrepancy of each
   word's positions (section 2).
2. A convolutional (stream) interleaver needs no length, has one layout and
   stores about half of what a block interleaver stores, but its span is
   fixed in advance, a finite message pays a flush equal to the full
   end-to-end delay `[standard]`, and an outage longer than the span erases
   whole words `[derived]` (section 3).
3. Layouts that place one symbol of every word in every round are exactly
   balanced against any single contiguous outage at every message length
   (0.00 to 0.07 dB shortfall for every length from 2 to 130 words)
   `[derived]`, but every regular deterministic layout tested has periodic
   gating patterns that erase a whole word; pseudo-random ordering inside
   the rounds had none among about 12,000 sampled patterns per case
   `[derived]` (sections 5 and 6).
4. A fully random layout pays a statistical price that grows with the
   margin: for 128-symbol words and 130 words, 1.7 dB at a 50 % loss, 3.3 dB
   at 75 %, 8.1 dB at 90 %, and at 95 % some word is left with no symbol at
   all with more than 1 % probability `[derived]` (section 6.4).
5. A length-dependent layout costs a blind receiver 130 hypotheses, or
   8,515 with late entry by whole words, unless both ends of the message are
   observed `[derived]`; the fielded systems read here avoid the search with
   periodic markers or signalled parameters, which this modem does not have
   (sections 7 and 8).
6. At these sizes (at most about 130 ten-bit words) every decoding step
   downstream of the tone energies is small: deinterleaving by a fixed
   permutation adds no arithmetic, and erasure decoding of an outer code
   over the words is at most about a million field operations, so the
   asymptotically fast Reed-Solomon algorithms are not needed `[derived]`
   (section 9).

## 2 Two properties called "spread"

### 2.1 Ramsey's separation definition

Ramsey (1970, MIT RLE Technical Report 478, section 6.1; opened) defines an
`(n2, n1)` interleaver as one whose output never has, inside any `n2`
consecutive symbols, two symbols that were fewer than `n1` apart at the
input `[proven definitions and theorems in that report]`. He notes that the
matching deinterleaver ("unscrambler") is itself an `(n1, n2)` interleaver,
and that the delay of the interleaver, of the unscrambler and of the pair
are all the same number `D`. This is a statement about pairs of nearby
symbols: a channel burst of at most `n2` symbols touches code symbols that
are at least `n1` apart.

### 2.2 Spread in the turbo-code literature

- **S-random** interleavers (Divsalar and Pollara 1995; not opened) require
  that inputs within `S` of each other map to outputs more than `S` apart.
  Takeshita's survey (arXiv cs/0601048; opened, tool summary) reports that
  they typically reach a spread of about `√(N/2) + 1`, under half of the
  upper bound `[second-hand]`.
- With spread defined as the minimum over pairs of `|i − j| + |π(i) −
  π(j)|`, the upper bound is `√(2N)`; the same survey attributes an
  analytical proof to Boutillon and Gnaedig `[proven]` (second-hand), says
  Dolinar and Divsalar found linear interleavers that reach or approach the
  bound, and that such maximum-spread linear interleavers are too regular
  to be good turbo interleavers `[second-hand]`.
- **High-spread and dithered relative prime** interleavers (Crozier 2000;
  Crozier and Guinand 2001; not opened) are described by the same survey as
  among the best turbo interleavers, needing roughly 10 to 18 stored
  integers, and as usually not maximum-spread when tuned for error rate
  `[second-hand]`.
- Xie, Wang and Li (opened, full text) evaluate length-128 interleavers
  with a turbo-decoder correlation metric. The S-random interleavers they
  constructed at that length have spread 7 (five of them) or 8 (one); they
  describe the golden relative-prime interleaver (step 79 for length 128)
  as good at short lengths while noting that its regularity may produce
  repeated, periodic error patterns
  `[simulated, turbo code with component code 1, 5/7, at 3.0 dB]`.

### 2.3 Why this is the wrong measure for a long interruption

A spread of `S` guarantees that a burst of at most `S` slots hits symbols
that are at least `S` apart in code order. For a burst longer than `S` it
guarantees nothing. The bound `√(2N)` is 64 slots for `N = 2,048`
(3.1 % of the airtime), 182 slots for `N = 16,640` (1.1 %, or 1.4 word
periods) and 577 slots for `N = 166,400` (0.35 %) `[derived]` (script J).
An interruption of a quarter or a half of a message is one to two orders of
magnitude longer than any pairwise-spread guarantee can cover
`[review inference]`.

What an interruption of a large fraction needs is that every word's symbols
be **evenly distributed over the whole airtime**: if word `w` has
discrepancy `D_w` symbols, then any contiguous outage covering a fraction
`f` of the airtime removes at most `f·n + D_w` of its `n` symbols, and the
shortfall is at most `−10·log10(1 − D_w / (n(1 − f)))` `[derived]` from the
definition. The rest of this review therefore reports discrepancy and
shortfall, and treats pairwise spread as a separate, weaker property that
matters only for the separation of the copies of one symbol (section 5.4).

## 3 Convolutional (periodic, stream) interleavers

### 3.1 Ramsey 1970: four realisations and their optimality

Source: Ramsey, "Cascaded Tree Codes", MIT RLE Technical Report 478,
1 September 1970, section VI "Realization of optimum interleavers" (opened;
optical character recognition text, formulas checked against the summary
table). The journal paper of the same title (IEEE Transactions on
Information Theory, May 1970) was not opened.

- Each realisation is a tapped shift register with a commutator. An
  interleaver is called *uniform* when the members of every set of `n2`
  consecutive outputs are mutually at least `n1` apart at the input and no
  set of `n2 + 1` is; otherwise *nonuniform*.
- Encoding delay, which also equals the combined storage of interleaver
  and unscrambler in the reduced-storage form (the report's Table 10)
  `[proven]`:

  | Type | Delay and combined storage | Optimal when | Condition |
  | --- | --- | --- | --- |
  | I | `n2(n1 − 1)` | `n2 < n1 < 2·n2` | `n1` and `n2 + 1` relatively prime |
  | II | `n1(n2 − 1)` | `n1 < n2 < 2·n1` | `n2` and `n1 + 1` relatively prime |
  | III | `(n2 − 1)(n1 + 1)` | `n1 ≥ 2·n2` | `n1` and `n2` relatively prime |
  | IV | `(n1 − 1)(n2 + 1)` | `n2 ≥ 2·n1` | `n1` and `n2` relatively prime |

- Theorem 8: a nonuniform `(n2, n1)` interleaver has delay at least
  `n2(n1 − 1)`. Theorem 9: a uniform one has delay at least
  `(n2 − 1)(n1 + 1)`. Theorem 11: the storage of interleaver plus
  unscrambler is at least the delay `D`; the reduced-storage realisations
  use `D + 2` `[proven]`. Example 5 of the report (`n1 = 7`, `n2 = 3`)
  needs 10 register stages instead of 19.
- Ramsey states that Forney obtained similar results independently.

What this establishes: separating every `n2` consecutive channel symbols by
`n1` in code order costs a delay, and a total memory, of about `n1·n2`
symbols, and no interleaver of any kind can do it for less. Block
interleavers are a special case of his "synchronous" class and cannot beat
these bounds.

### 3.2 Forney 1971 and the fielded forms

Forney's paper (IEEE Transactions on Communication Technology, October
1971) was not opened; it is the reference cited by the standard below.

- **DVB-S, ETSI EN 300 421 V1.1.2 (1997-08), clause 4.4.2** (opened)
  `[standard]`: the outer interleaver follows the Forney approach, stated to
  be compatible with Ramsey type III, with `I = 12` branches; branch `j` is
  a first-in first-out register of `M·j` cells with `M = 17 = N/I`,
  `N = 204` bytes being the Reed-Solomon protected packet; cells hold one
  byte; the packet synchronisation byte always travels in branch 0, which
  has no delay.
- `[derived]` (script D): memory `M·I(I − 1)/2 = 1,122` bytes at each end;
  end-to-end delay `M·I(I − 1) = 2,244` bytes. A brute-force check of the
  structure shows that any 12 consecutive channel bytes were at least 203
  apart at the input, so it is a `(12, 203)` interleaver in Ramsey's
  notation, and Ramsey's type III delay `(12 − 1)(203 + 1) = 2,244` agrees.
  A channel burst of `b` bytes puts at most `⌈b/12⌉` bytes into any one
  204-byte packet (8 for a 96-byte burst, 17 for a 204-byte burst).
- **CCSDS 142.0-B-1 (August 2019), section 3.9** (opened) `[standard]`: the
  high-photon-efficiency telemetry signal interleaves pulse-position
  symbols with a convolutional interleaver of `N` rows, row `i` being a
  register of `i·B` symbols. `N` and `B` are *managed parameters* (agreed
  out of band, not signalled), chosen so that `B·N` is a multiple of the
  codeword length `S` in symbols and `S` is a multiple of `N`.

### 3.3 Memory and delay against a block interleaver

For the same protection of codewords of `I·M` symbols, a row-column block
interleaver holds `I × (I·M)` cells at each end. `[derived]` (script D):
DVB, 2,448 cells per end against 1,122, a ratio of 0.458 for the pair; the
MathWorks example of the CCSDS interleaver (`N = 18`, `B = 840`;
`[documentation]`, opened as tool summary), 272,160 against 128,520 symbols
per end, ratio 0.472. Sources summarise this differently: a factor of one
half (Wikipedia, "Burst error-correcting code", opened as tool summary; and
ETSI TS 102 584 clause 10.2, opened, which says the convolutional approach
typically halves the memory), or one quarter (the background of US patent
7,024,597, opened as tool summary). The difference is whether the block
interleaver is counted with one buffer or two per end (section 16).

Inside the interleaver alone the delay is not uniform: branch 0 is not
delayed at all and the last branch is delayed by the full `D`; the
deinterleaver supplies the complement, so that end to end every symbol is
delayed by `D`. A block interleaver delays everything by about the block.

### 3.4 Synchronisation

The deinterleaver's commutator must be in step with the interleaver's, so
without help there are `I` phase hypotheses. The fielded systems remove
them with framing: DVB routes its periodic synchronisation byte through the
undelayed branch `[standard]`; CCSDS prepends a codeword synchronisation
marker to every interleaved codeword and constrains `B·N`, `S` and `N` so
that codeword boundaries coincide with the commutator cycle `[standard]`.
Neither mechanism exists in a transmission with no markers. In such a
system the commutator phase has to be tied to something the receiver
already searches for, for example the word-slot timing
`[review inference]`.

### 3.5 Starting and ending a finite message: the flush

CCSDS 142.0-B-1 section 3.9.4 and 3.9.5.2 (opened) `[standard]`: the
registers may hold anything when interleaving starts; after the last data
symbol the interleaver is run a further `B·N·(N − 1)` steps, so the output
is longer than the input by exactly that many symbols, whose values at the
head and tail are arbitrary. The flush therefore equals the end-to-end
delay and does not depend on the message length. For the `N = 18`,
`B = 840` example that is 257,040 symbols. A codeword of that standard is
15,120 code bits, `15,120 / log2(M)` symbols at `M` pulse positions, so the
flush is `17·log2(M)` codewords: 68 at 16 positions, 136 at 256
`[derived]`.

Consequence for a finite message `[derived]` (script D): if a stream
interleaver spreads each word over `S` word periods, a message of `W` words
occupies `W + S − 1` word periods, and `(S − 1)` word periods' worth of
slots at the head and tail carry no message symbol. If those slots are
filled with transmitted power, the share of energy spent on fill is
`(S − 1)/(W + S − 1)`: 46 % for `S = 7`, `W = 7`; 27 % for `S = 7`,
`W = 16`; 48 % for `S = W = 16`; 50 % for `S = W = 130`. With `S = W` the
loss approaches 3 dB, as large as the whole benefit of tolerating a
half-message outage. If instead the fill slots are left silent, no energy
is wasted but the airtime nearly doubles and the head and tail of the
transmission are thinned rather than whole-slot quiet, which interacts with
a receiver that closes a message on scored quiet in whole word slots
`[review inference]`.

### 3.6 Helical interleavers

US patent 4,559,625 (Berlekamp, with Tong named in the assignment records;
filed 28 July 1983; opened as tool summary of the first part) describes
interleaving codewords of length `n` to depth `i < n` so that correspondingly
positioned symbols of successive codewords are a fixed number of symbol
intervals apart, forming a staircase. Properties stated there
`[documentation]`: synchronisation is needed only modulo `n` rather than
modulo `n × i`; a detected error in one symbol can be used to mark the next
channel symbol as an erasure ("burst forecasting"), allowing bursts up to
the redundancy times the depth to be decoded; for depth `n − 1` the
abstract gives the total delay as `2(n − 1)n`, while the tool summary of
the body reports a different expression, `2(n − 1)(i − 1)`, which I could
not reconcile without the full text. The background of patent 7,024,597 adds that
helical interleaving restricts the depth to one more or one less than the
codeword length `[second-hand]`. Memory and delay comparisons against
Ramsey and Forney were not found in the parts read.

### 3.7 What a fixed span does and does not do

`[derived]` (script E and G), for a message of `W` words of 128 symbols and
a stream layout with span `S` word periods (slot `j` of word period `k`
carries a symbol of word `k − (j mod S)`, that is, `S` branches delayed by
0 to `S − 1` word periods, the structure of section 3.2 at word scale):

- `S = 7`, `W = 16`, idle fill: a contiguous outage of 25 % of the airtime
  leaves the worst word 21 % of its symbols while the average word keeps
  far more (shortfall 6.0 dB); an outage of 50 % erases words completely.
- `S = W = 16`, idle fill: 25 % outage, shortfall 2.3 dB; 50 % outage,
  worst word keeps 3 % (12 dB). Each word still occupies only `S` of the
  `2W − 1` word periods on the air.
- With the span capped at 32 word periods and the tail wrapped into the
  head, an outage of half the airtime erases a whole word at every message
  length from 64 to 130 words (67 of 129 lengths), and just below that
  (63 words) the shortfall is 15 dB.

A fixed-span stream interleaver therefore protects against outages shorter
than its span, at every message length and with a single layout, and
against nothing longer. The repository's own placement table agrees in
kind: with stripes over seven 20.48 s words, a 60 s blackout leaves at
least 743 of 1,280 tones, and a group cannot borrow from outside its
143 s span `[documentation]` (`docs/matrix-modem.md`, "Cross-word
interleaving for coded MFSK").

### 3.8 Wrapping the tail into the head

If the delayed symbols of the last words are placed in the empty head
slots, the layout becomes a block layout: with `S = W` it is the diagonal
layout "slot `j` of frame `k` carries word `(k − j) mod W`", which is as
balanced against contiguous outages as a row-column interleaver (0.05 to
0.14 dB, script E) and uses no extra airtime. It then depends on `W`
again, but only in the first `S − 1` frames; the frames after them are
laid out identically for every length `[derived]`, `[review inference]`.
This review did not search for literature on such tail-biting interleavers.

## 4 Prunable, nested and variable-length block interleavers

### 4.1 Pruned bit-reversal interleavers

Mansour, "Pruned bit-reversal permutations: mathematical characterization,
fast algorithms and architectures" (arXiv 1410.4954; journal details from a
search summary: IEEE Transactions on Signal Processing 61(12), 2013; opened
as tool summary in two parts, with part of the paper not covered).

- Definition `[proven/defined]`: the mother permutation reverses the bits
  of `m`-bit addresses, `2^m` being the smallest power of two not below the
  wanted length; addresses whose reversal falls outside the wanted length
  are skipped and the next address is tried. The permutation for a shorter
  length is thus the mother sequence with entries deleted and the order of
  the rest unchanged.
- Cost of the index: finding the `x`-th valid address serially is linear in
  the mother size; the paper gives a recursion that counts the skipped
  addresses in about `log2` of the mother size steps, which allows the
  interleaver to be evaluated in parallel `[proven]` (as summarised).
- Spread: the paper says that pruning changes the spread of the mother
  interleaver and gives a lower bound for the pruned minimum spread in
  terms of the mother's; its quadratic-polynomial example has mother spread
  64, a bound of 58 after pruning 20 positions and an actual value of 62
  `[derived by the source]` (as summarised). I found no guarantee, in the
  parts read, that holds at every pruned length.
- Use: Mansour's patent US 8,127,105 (Qualcomm; opened as tool summary)
  says a pruned bit-reversal channel interleaver is used in the physical
  layer of emerging wireless standards for packets whose length is a
  multiple of 8, that it had been avoided because addresses must be
  generated serially, and cites a paper on parallel channel interleavers
  for 3GPP2 Ultra Mobile Broadband. The 3GPP2 specification itself was not
  opened, so the attribution to Ultra Mobile Broadband is second-hand.

`[derived]` properties of the underlying bit-reversal (van der Corput)
order are in section 5.3. As a whole-message layout it stays within
0.28 dB of perfect balance for a half-airtime outage at every length from
2 to 130 words of 128 symbols (script G). When the sizes are powers of two
it is the row-column layout with the words relabelled, and it inherits that
layout's resonance at a gating period of two slots (script E).

### 4.2 Prunable S-random and other variable-size turbo interleavers

- Ferrari and Bellini, "Prunable S-random interleavers" (ICC 2002;
  abstract-level, via a search summary of the CNR repository record):
  a variant of the S-random construction whose spread is kept when the
  permutation is pruned, motivated by flexible block sizes and rates
  `[second-hand]`. The author list differs between sources (section 16).
- Dinoi and Benedetto 2005 (variable-size interleavers for parallel turbo
  decoders) and Daneshgaran and Laddomada (prunable single-cycle
  interleavers) were not found by the one search spent on them and were not
  opened. Nothing is claimed here about their guarantees.

### 4.3 Permutation-polynomial and almost-regular interleavers

- Takeshita, "On maximum contention-free interleavers and permutation
  polynomials over integer rings" (arXiv cs/0506093; abstract only; the
  arXiv page lists the related DOI 10.1109/TIT.2005.864450): permutation
  polynomials generate maximum contention-free interleavers, meaning that
  every factor of the length can be used as a degree of parallel decoding
  `[proven]` (abstract).
- Takeshita's survey (cs/0601048; tool summary): an exhaustive search over
  lengths 2 to 4,096 finds that the quadratic polynomials with the largest
  spreads mostly lie between `√N` and `√(2N)`, and gives an infinite family
  that reaches the bound `[derived by the source]`.
- Sun and Takeshita 2005 and Berrou and others 2004 (almost regular
  permutations) were not opened. A patent cited in a search summary says
  the almost-regular design can meet the contention-free criterion under
  conditions on the length `[second-hand]`.

These families are defined per length (their coefficients depend on `N`);
they are compact to store but are not nested, and their guarantee is a
pairwise spread (section 2.3) plus a parallel-access property that matters
for iterative decoders sharing a memory, not for a gather.

### 4.4 Which property holds for every prefix or every length

| Construction | Holds for every prefix of the code order | Holds at every length | Source and label |
| --- | --- | --- | --- |
| Row-column over `W` words | not applicable (order is by rounds) | exact balance of every word in every window, any `W` | `[derived]` script E, G |
| Bit reversal, unpruned | first `n` points: gaps between 0.50 and 2.00 of the ideal `1/n` for every `n` up to 4,096; discrepancy 1.00 symbol at powers of two and 1.75 at `n = 1,280` (other `n` not tabulated) | — | `[derived]` script B, C |
| Bit reversal, pruned | order of surviving entries unchanged | a valid permutation at every length; spread bound relative to the mother (conditions) | Mansour (tool summary) |
| Golden-ratio step | *any* `n` consecutive code symbols, not only prefixes: gaps between 0.447 and 1.894 of the ideal | needs a step relatively prime to `N`, or the sorted "golden vector" form | `[derived]` script A; patent US 6,339,834 |
| Prunable S-random | — | pairwise spread kept under pruning (claimed) | Ferrari and Bellini, second-hand |
| Quadratic polynomial | — | per-length coefficients; contention-free for every factor of `N` | Takeshita, abstract |
| Convolutional | the separation of section 3.1 at all times | no length involved | Ramsey, `[proven]` |

## 5 Spread guarantees and low-discrepancy placement

### 5.1 Golden-ratio placement and the three-distance theorem

- **Theorem** (conjectured by Steinhaus; proved by Sós, Surányi and
  Świerczkowski in the late 1950s; Wikipedia "Three-gap theorem", opened as
  tool summary) `[proven]`: the points `α, 2α, …, nα` on a circle leave at
  most three distinct gap lengths, and when there are three the largest is
  the sum of the other two. The theorem holds for every rotation `α`; the
  golden ratio is singled out because it is the hardest number to
  approximate by fractions.
- **Golden interleavers**: US patent 6,339,834 (Crozier, Hunt, Lodge,
  Guinand; filed 27 May 1999; opened as tool summary), from the authors of
  the 1999 conference paper that was not opened. It defines
  `g = (√5 − 1)/2`, the relative-prime interleaver `i(k) = s + k·p mod N`
  with `p` the integer relatively prime to `N` nearest to a golden multiple
  of `N`, and the "golden vector" form that sorts the real values
  `s + k·c mod N`. It states that with golden increments the minimum
  distance between points is a power of `g`, falls by no more than a factor
  `g` when it falls, and that the result holds for all numbers of points at
  once; its stated aim is to spread error bursts from a bursty channel or
  decoder whatever their length `[documentation]`.
- `[derived]` (script A), for the first `n` points of `frac(k·g)`, every
  `n` from 2 to 4,096: never more than three gap lengths; smallest gap at
  least `0.447/n` (the limit is `1/√5 = 0.4472`); largest gap at most
  `1.894/n` (the limit is `φ³/√5 = 1.8944`, `φ` the golden ratio);
  largest-to-smallest ratio at most 2.618. At 128 points the gaps are 0.64
  to 1.68 of the ideal, at 1,280 points 0.58 to 1.52. The gap pattern
  depends only on `n` and not on which `n` consecutive indices are taken,
  so the property belongs to every word of a word-serial stream, not only
  to the first.

### 5.2 The van der Corput sequence (bit reversal)

The sequence reverses the binary digits of the natural numbers (van der
Corput 1935); it is dense and equidistributed, and its discrepancy is
bounded by a constant times `log N / N` (Wikipedia "Van der Corput
sequence" and "Low-discrepancy sequence", opened as tool summaries)
`[proven]` (second-hand).

`[derived]` (script B and C): for prefixes of every length from 2 to
4,096 the smallest gap is between 0.50 and 1.00 of the ideal and the
largest between 1.00 and 2.00, and the discrepancy is 1.00 symbol at
powers of two and 1.75 at 1,280. For an arbitrary window of consecutive
indices the picture splits: the discrepancy stays below about 2.7 symbols,
but two points can be almost coincident (smallest gap down to 0.001 to
0.03 of the ideal for windows of 5 to 128). Bit reversal therefore balances
an outage for any word, but it does not keep the copies of one symbol apart
unless that symbol's copies are a prefix.

### 5.3 Discrepancy of one word's positions

`[derived]` (script C), largest excess number of one word's symbols that
any contiguous outage can contain:

| Symbols per word `n` | Equal spacing | Golden ratio | Bit reversal (prefix) | Random: median / 95th percentile |
| ---: | ---: | ---: | ---: | ---: |
| 32 | 1.00 | 2.21 | 1.00 | 6.7 / 9.5 |
| 128 | 1.00 | 2.66 | 1.00 | 13.5 / 19.9 |
| 512 | 1.00 | 3.36 | 1.00 | 27.7 / 39.3 |
| 1,280 | 1.00 | 3.38 | 1.75 | 42.7 / 65.3 |

Golden-ratio placement never exceeded 4.29 symbols for any `n` up to
4,096. Random placement grows like `1.2·√n` (median). Theory agrees in
kind: a placement that must be good for every prefix at once cannot have
bounded discrepancy and pays an amount of order `log n` (Schmidt 1972, as
reported by the low-discrepancy article in an equivalent form; second-hand,
not opened), whereas a placement designed for one known `n` can have
discrepancy 1 `[proven]` (second-hand).

### 5.4 Best achievable separation between the copies of one symbol

Let one symbol be sent `L` times in an airtime of `N` slots.

- **Known `L` and `N`, one contiguous window.** Equal spacing `N/L` is
  optimal; a window shorter than `N/L` then contains at most one copy
  `[derived]` (elementary).
- **Every prefix, copies added one at a time.** Equal spacing cannot be
  kept. The golden-ratio rule keeps the smallest separation at least 0.447
  of `N/L` for every `L` simultaneously, and for 2, 3, 4, 5, 8, 16, 32 and
  40 copies on a 4,096-slot grid gives 0.76, 0.71, 0.58, 0.73, 0.72, 0.55,
  0.68 and 0.52 of `N/L` `[derived]` (script A). Bit reversal gives 0.50
  to 1.00 for prefixes. From memory and not opened in this pass: `1/√5` is
  the best constant any fixed rotation can guarantee (Hurwitz), and for
  arbitrary sequences de Bruijn and Erdős (1949) showed the best possible
  constants are `1/ln 4 ≈ 0.72` for the smallest gap and `1/ln 2 ≈ 1.44`
  for the largest. If that recollection is right, constructions somewhat
  better than both golden ratio and bit reversal exist for the nested case;
  this needs verification before use.
- **Periodic gating.** No fixed placement of `L` copies survives every
  periodic gate. For two copies the gate period equal to their separation
  is fatal. In general, Dirichlet's simultaneous approximation theorem
  gives, for any `L − 1` separations and any `Q`, a gate frequency of at
  most `Q^(L−1)` cycles per airtime at which every separation is within
  `1/Q` of a whole number of periods, so all copies fall inside a fraction
  `2/Q` of the period; a gate that is off for that fraction or more erases
  them all `[proven]` (this review's application of a standard theorem;
  `[review inference]` as to its use here). The resonant frequency grows
  exponentially with `L`, and periods shorter than about two symbol slots
  no longer erase whole symbols, so for many copies the resonances that
  matter are few; for two to four copies they are long and physically
  plausible. What can be had instead is a probabilistic statement: with a
  pseudo-random placement the chance that a gate fixed in advance removes
  all `L` copies is about the off-fraction to the power `L` for fast gates
  `[review inference]`.

## 6 Interleaving matched to burst erasures, block fading and periodic fades

### 6.1 Cluster errors in more than one dimension

Blaum, Bruck and Vardy (IEEE Transactions on Information Theory 44(2),
1998; abstract only, via the Caltech record of the 1995 technical report):
a `t`-interleaved array is an array of integers in which every connected
cluster of `t` cells contains distinct integers; each integer names a
codeword. Their two-dimensional constructions use the fewest possible
integers (the lowest interleaving degree), and in three dimensions they
give bounds from a lattice result of Minkowski `[proven]` (abstract). In
one dimension the statement reduces to the familiar one: a burst of length
`t` needs `t` distinct codewords, which a round-robin over `t` words
supplies. The two-dimensional result would bear on a fade that is a blob
in time and frequency (for example across hop frequencies), which this
review did not pursue `[review inference]`.

### 6.2 Block fading, the Singleton bound and why random multiplexing falls short

Boutros, Calvanese Strinati and Guillén i Fàbregas, "Turbo code design for
block fading channels" (Allerton 2004; opened, full text). The scope named
a 2005 paper by the same authors with a different title, which was not
found; this is the closest work obtained.

- **Model**: a codeword of `n_c·N` binary symbols sees `n_c` independent
  Rayleigh fades, each constant over `N` symbols; binary phase-shift
  keying; coherent detection with maximum-likelihood or iterative decoding.
  The diversity of a codeword is the number of fading blocks in which it
  has nonzero weight.
- **Bound** (attributed there to Knopp and Humblet 1997 and 2000;
  second-hand) `[bound]`: the diversity of a rate-`R` code over `n_c`
  blocks is at most `1 + ⌊n_c(1 − R)⌋`. Read as an erasure statement: a
  code of rate `R` spread over `n_c` equal blocks can lose at most
  `⌊n_c(1 − R)⌋` whole blocks, whatever the interleaver.
- **Multiplexers**: "horizontal" (each encoder output stream on its own
  block), "vertical", "diagonal" (the block index advances cyclically with
  time and with the output stream) and "random". Proposition 1
  `[proven]`: diagonal multiplexing of a full-span rate-`1/n_c`
  convolutional code achieves full diversity; the authors add that this is
  also true of horizontal and false for vertical and random multiplexing.
  Proposition 2 `[proven for that ensemble]`: with random multiplexing of a
  rate-1/3 turbo code over three blocks, the expected number of low-weight
  codewords with incomplete diversity is about 0.168 and does not fall as
  the code grows; the authors conclude that random multiplexing does not
  guarantee full diversity.
- **Results** `[simulated]`: with their structured multiplexers, word error
  probability within 1 dB of the outage probability at information lengths
  400 and 6,400, with little dependence on length; a convolutional code
  with diagonal multiplexing 2 to 3 dB from it. The authors also report
  that random multiplexing performs well for word error probabilities
  above about `10^-5`, because the expected number of deficient codewords
  is small. What random multiplexing loses is the guarantee, not the
  typical performance.

What it implies here `[review inference]`: the structured multiplexer that
works is the one in which every block of time receives an equal share of
every codeword, which is the round-robin idea of section 4.4, and a random
assignment loses a guaranteed property that the structured one has. The
channel, modulation and decoder differ from this modem's, so only the
combinatorial lesson transfers.

### 6.3 Resonance between a regular layout and a periodic fade

No source addressing this directly was found by the searches spent
(section 14). The following is `[derived]` (script E): messages of 16 and
32 words of 128 symbols; gates that are off for 50 % or 75 % of each
period, with real-valued periods from 2 slots up to the whole airtime and 8
phases each (about 12,000 to 12,800 patterns per case); a slot counts as
lost when its centre lies in the off part; shortfall as defined in 1.2.

| Layout | Contiguous outage 25 / 50 / 75 % of airtime (dB) | Gate 50 %: patterns erasing a whole word | Gate 50 %: median / 99th percentile / worst (dB) |
| --- | --- | --- | --- |
| Word-serial, no interleaving | words erased | 34 to 39 % of patterns | — |
| Stripes within groups of at most 7 (idealised) | words erased | 3.6 to 6.7 % | — |
| Row-column over the whole message | 0.00 / 0.00 / 0.00 | 48 of 12,040; 80 of 12,840 | 0.08–0.09 / 1.25–1.76 / whole word |
| Pruned bit reversal (power-of-two sizes) | same as row-column | same | same |
| Golden relative-prime step | 0.05–0.14 / 0.07 / 0.14–0.28 | 40; 23 | 0.21–0.25 / 1.4–3.0 / whole word |
| Row-column with golden-ratio rotation of each round (no key) | 0.05 / 0.07 / 0.14 | 8; 15 | 0.16–0.21 / 1.4–1.5 / whole word |
| Diagonal (tail-biting stream, span = message) | 0.05 / 0.07 / 0.14 | 16; 24 | 0.11–0.13 / 1.2–1.6 / whole word |
| Uniform pseudo-random permutation (2 seeds) | 0.6–0.8 / 1.2–1.3 / 1.8–2.8 | none | 0.69–0.85 / 1.4–1.5 / 1.9–2.2 |
| One symbol of each word per round, pseudo-random order in the round (2 seeds) | 0.05 / 0.07 / 0.14 | none | 0.28–0.42 / 1.25–1.35 / 2.1–2.4 |

For gates that are off 75 % of the time the pseudo-random layouts again
lost no whole word; their median, 99th-percentile and worst shortfalls were
0.6–0.9, 2.3–2.5 and 3.6–4.6 dB (stratified) and 1.3–1.6, 2.6–3.0 and
3.3–4.9 dB (uniform).

Reading of the table `[review inference]`:

- Every *regular* deterministic layout has resonant gating periods at which
  some word loses every symbol while the message as a whole keeps half its
  energy. For the row-column layout the plainest case is a gate period of
  two slots, which removes every second tone and with it every second word
  when `W` is even. The golden-ratio layouts resonate at periods related to
  their step (for the rotated form, at a period near `W` divided by the
  golden section). The resonant patterns are a small fraction of those
  sampled (0.07 to 0.6 % at a 50 % gate, 0.3 to 1.5 % at a 75 % gate) but
  they are total.
- Layouts whose order is pseudo-random showed no such pattern. Their loss
  under a gate behaves like a sum of `n` nearly independent trials, so the
  worst word typically sits 2 to 3 standard deviations, `√(n·f(1 − f))`
  symbols each, below the mean.
- Placing one symbol of every word in every round keeps the exact balance
  against a contiguous outage (at most one symbol more than a row-column
  layout loses) and adds the pseudo-random behaviour under gating.
- The search is a finite sample, not a proof. A related theorem says that
  perfection is impossible in principle: for two colours on `N` positions,
  some arithmetic progression is always unbalanced (Roth 1964), and
  Matoušek and Spencer (1996) showed the unavoidable imbalance is tight
  (Wikipedia "Discrepancy of hypergraphs", opened as tool summary, names
  both results; the order `N^(1/4)` is from memory and was not shown on the
  page). Relative to the number of symbols per word that imbalance is
  small, so near-perfect balance against all periodic gates is not ruled
  out; the constructions that achieve the bound are not the regular ones.

### 6.4 The statistical cost of a fully random layout

`[derived]` (script F): with a uniformly random layout and any loss pattern
fixed without knowledge of it, the number of surviving symbols of a word is
hypergeometric. The table gives the surviving symbols of the worst of 130
words that is exceeded with 99 % probability, the resulting shortfall, and
for comparison the guaranteed figure for a one-symbol-per-round layout
under one contiguous outage.

| Symbols per word | Lost fraction (margin) | Mean surviving | Random: worst word, shortfall | One per round: worst word, shortfall |
| ---: | --- | ---: | --- | --- |
| 32 | 50 % (3 dB) | 16 | 6, 4.3 dB | 15, 0.28 dB |
| 32 | 75 % (6 dB) | 8 | 0, word lost | 7, 0.58 dB |
| 128 | 50 % | 64 | 43, 1.7 dB | 63, 0.07 dB |
| 128 | 75 % | 32 | 15, 3.3 dB | 31, 0.14 dB |
| 128 | 90 % (10 dB) | 12.8 | 2, 8.1 dB | 11, 0.66 dB |
| 128 | 95 % (13 dB) | 6.4 | 0, word lost | 5, 1.07 dB |
| 1,280 | 50 % | 640 | 573, 0.5 dB | 639, 0.01 dB |
| 1,280 | 90 % | 128 | 89, 1.6 dB | 127, 0.03 dB |
| 1,280 | 95 % | 64 | 37, 2.4 dB | 63, 0.07 dB |

Two things follow `[review inference]`. First, the larger the margin the
operator asks for, the fewer symbols of each word survive a loss that uses
it up, and the more the evenness of the layout matters: at a 13 dB margin a
word of 128 symbols is left with about 6, and one symbol more or less is
1 dB. Second, a layout can be within about 0.1 to 1 dB of "margin in
decibels equals fraction lost" for a contiguous outage only if it is
equidistributed by construction; a purely random one cannot at small `n`.

### 6.5 Interleaving as averaging, and what an erasure costs a real code

ETSI TS 102 584 V1.1.1 (2008-12), DVB-SH implementation guidelines
(opened) `[standard]`, a planning document, not a measurement:

- Clause 7.2.3.1 says, in its own words, "Interleaving can be seen as
  time-averaging of the received C/N", and warns that with a margin below
  about 4 dB a long interleaver (it gives 10 s as an example) may make
  reception worse because it spreads short errors over a long span, while
  with a margin above about 7 dB it can improve reception strongly.
- Clause 7.2.2.6.4, Table 7.8, gives the ideal performance of its rate-1/3
  turbo code (quadrature phase-shift keying, word error rate `10^-3`) when
  part of each codeword is erased before the deinterleaver: 25 % erased
  costs 2.3 dB, 33.3 % costs 2.7 dB and 50 % costs 5.3 dB more than no
  erasure. The energy removed is only 1.25, 1.76 and 3.01 dB, so the code
  pays an excess of 1.05, 0.94 and 2.29 dB for operating at a higher
  effective rate `[derived]` (script J).

For this review the second point is a caution `[review inference]`: "a
margin of 3 dB tolerates the loss of half the message" is an energy
statement that a code of moderate rate does not meet even with ideal
interleaving. How close a very low-rate word code with noncoherent
combining comes is for the coding and detection reviews.

## 7 Receiver memory and late entry with long interleavers

### 7.1 DVB-SH receiver classes

ETSI TS 102 584 V1.1.1, clauses 7.2.3.2 and 10.2 (opened) `[standard]`:

- Class 1 receivers handle up to 6,528 interleaver units of 126 bits, half
  of one frame, with about 4 Mbit of memory; interleaver lengths up to
  240 ms (quadrature phase-shift keying) or 120 ms (16-level modulation).
- Class 2 receivers handle up to 417,792 units of 126 bits, the capacity of
  32 frames, with 256 Mbit; lengths up to 30 s or 15 s.
- Both figures already assume the convolutional form, which the clause says
  typically halves the memory.
- `[derived]` (script H): both classes come to 4.86 bits of memory per
  stored code bit, which implies soft values of four to five bits. The
  passages read do not state the soft-value width, and a text search of the
  document for "quantis/quantiz" found nothing on it.
- A codeword is cut into up to 48 pieces, one per interleaver tap; the tap
  delays are signalled to the receiver, which must discard taps beyond its
  memory and check that the remaining code rate is still below 1.

### 7.2 Late entry: the uniform-late profile

Same document, clauses 7.2.3.2.2 and 7.2.3.5 `[standard]`: in the
uniform-late profile a large part of each codeword is sent in a "late"
burst that the receiver needs to delay only briefly, so that a receiver
that has just tuned in, or has just come out of a dropout, can decode from
the late part alone in good conditions and gains robustness as the
uniformly spread parts arrive. If half of the 48 taps are in the late part,
decoding from that part alone costs 5.3 dB (effective rate 2/3 instead of
1/3). The guideline's rule for "reduced diversity decoding" is that
decoding may be attempted as soon as the received share of a codeword
brings the effective rate below 1; its example is 40 % received at rate
1/3, an effective rate of 5/6. Receiver-side interleaver synchronisation
(clause 7.2.3.4.3) is left to a later release of that document.

What it implies here `[review inference]`: the trade is between tolerance
of long interruptions (spread everything evenly) and the ability of a
late-entering or memory-limited receiver to decode something from a
contiguous part. With every word spread evenly over a whole message, a
receiver that joins late receives a share of every word instead of all of
the later words and none of the earlier ones; whether that share is enough
is the margin question again.

### 7.3 The CCSDS optical convolutional interleaver

CCSDS 142.0-B-1 (opened) `[standard]` and Downey, Shalkhauser and Bizon,
NASA Glenn Research Center, "Parallelized convolutional interleaver
implementation for efficient DDR memory access" (NTRS 20210026504; opened;
venue and year not shown in the extracted text):

- Memory at each end is `B·N·(N − 1)/2` pulse-position symbols `[derived]`
  from the standard's structure. The interleaver's purpose is given as
  correcting burst errors from atmospheric fades and scintillation, with
  its size set by the channel coherence time and the data rate
  `[documentation]`.
- The missions concerned need interleavers larger than the block memory of
  the gate array, so external dynamic memory is used; one large interleaver
  is shown to equal several smaller ones in parallel, which makes wide
  memory words efficient `[documentation]`.
- With hard decisions a symbol is 8 bits. With soft decisions at 3 bits per
  pulse-position slot a symbol is 48 bits for 16 positions and 768 bits for
  256 positions; the soft deinterleaver was tested at 50 MHz symbol rate
  for 16 positions `[measured, implementation test]`.

The lesson that carries over `[review inference]`: a deinterleaver for an
orthogonal `M`-position symbol that keeps soft information stores `M`
values per symbol, not one.

### 7.4 DVB-T2 and DVB-NGH

Not opened. One search summary quotes a patent that puts a DVB-T2 time
deinterleaver of 2^19 cells at 12 to 15 Mbit for 24 to 30 bits per cell
`[second-hand, a patent's example]`.

### 7.5 What the same arithmetic gives for this modem's documented budgets

`[derived]` (script H) from `[documentation]` figures in the brief and in
`docs/matrix-modem.md`:

- The present history budget of 35,840 search rows is seven 20.48 s words
  at 4 ms per row, 5,120 rows per word. Holding a whole message of such
  words needs 81,920 rows for 16 words, 163,840 for 32 and 665,600 (44
  minutes) for 130, which is 2.3, 4.6 and 18.6 times the present budget.
  The bytes per row depend on the number of frequency bins kept, which the
  brief does not give.
- If, once timing and frequency are resolved, only the energies at the
  possible tone positions were kept (256 per tone, taking the brief's
  eight-bit labels at face value), a word of 128 tones needs 33 to 66 kB at
  8 or 16 bits per value and 130 words 4 to 9 MB; with 1,280 tones per word
  the 130-word figure is 43 to 85 MB.
- A stream layout of span `S` words would hold `S` words of rows whatever
  the message length (35,840 rows for 7, 163,840 for 32).

Whole-message interleaving also has an inherent latency: no word can be
decoded before the last round of the message has arrived
`[review inference]`.

## 8 Finding the start and the length without a header

### 8.1 Frame synchronisation with a known pattern

- Massey 1972 (IEEE Transactions on Communications, April 1972;
  second-hand via a search summary): the optimum rule for locating a
  synchronisation word embedded in random data on a Gaussian channel is the
  correlation with a correction term that accounts for the random data
  around the word `[proven]` (second-hand). Nielsen 1973 gave simplified
  high and low signal-to-noise forms `[second-hand]`.
- Robertson 1992, "Maximum likelihood frame synchronization for flat fading
  channels" (search summary of the abstract only): derives the
  maximum-likelihood rule when the pattern is disturbed by flat fading as
  well as noise `[second-hand]`.
- Chandar, Tchamkerten and Wornell, "Optimal sequential frame
  synchronization" (arXiv 0708.2911; abstract only) `[proven]` (abstract):
  a pattern of length `N` can be located exactly when the window in which
  it may start grows no faster than exponentially in `N` with an exponent
  below a channel-dependent threshold, and above that threshold every
  decoder fails with probability approaching one.

### 8.2 Synchronisation from the code's own structure

- Imad, Houcke and Douillard, "Blind frame synchronization on Gaussian
  channel" (EUSIPCO 2007; opened, figures not transcribed): a window of `K`
  codewords slides over the received stream; at each of the `n_c` possible
  offsets the syndromes are computed from the parity-check matrix and the
  offset with the fewest unsatisfied checks (hard decisions) or the
  smallest sum of syndrome reliabilities (soft decisions) is chosen. No
  sequence is added to the transmission. Tested on low-density parity-check
  codes of length 511 and rate 0.7 and on convolutional codes; the soft
  rule gains about 0.6 to 0.7 dB over the hard one `[simulated]`.
- Imad, Sicot and Houcke (IEEE Transactions on Communications 2009;
  abstract via search summary): the same idea as a maximum a posteriori
  rule, stated to suit codes with sparse parity-check matrices
  `[second-hand]`.
- Sun and Valenti on preamble-less synchronisation of turbo-coded packets
  was not obtained; a search found only the table of contents of Sun's 2004
  dissertation.

What these imply here `[review inference]`: the method needs one statistic
per candidate offset and works because a wrong offset satisfies each check
with probability one half. A code of very low rate offers far more checks
per information bit than the rate-0.7 codes tested, so in principle its
own structure is a strong synchronisation statistic; the sources read do
not test anything at the sub-noise symbol energies of this modem.

### 8.3 Blind recognition of interleaver parameters

All second-hand, from one search summary: Sicot, Houcke and Barbier (Signal
Processing 2009) and Burel and Gautier (2003) estimate block interleaver
size from the rank deficiency of matrices built from intercepted coded
data; Lu, Li and Guan (2009) and Gan and others (2013) extend this to the
period and depth of convolutional interleavers; later work treats helical
interleavers and noisy data. These methods are for an interceptor with many
codewords of hard decisions at moderate error rates. Nothing read suggests
they apply when single symbols are far below the noise, so they are not a
route to learning a layout from the signal; the family of layouts has to be
public and enumerable `[review inference]`.

### 8.4 How many layouts a blind receiver must be able to form

`[derived]` (script H, I, J), for at most 130 words:

- A layout that depends on the length: 130 hypotheses if the start is
  known; 8,515 (length, missed-words) pairs if the receiver may have joined
  late by a whole number of words; one if both the start and the scored
  quiet at the end are observed.
- A stream layout with a fixed span: one, at every length.
- Rescoring a whole message under one layout costs `W × 32L × 1,024`
  additions: 17 million for 130 words and four copies. Charging every
  hypothesis at that 130-word cost, an upper bound, 130 lengths come to
  `2.2 × 10^9` and 8,515 pairs to `1.5 × 10^11`. The tone energies
  themselves, the expensive spectral work, are shared by all hypotheses;
  only the grouping changes.
- Testing more hypotheses also raises the decision threshold. In a generic
  model with one Gaussian statistic per hypothesis, a false-alarm
  probability of `10^-3` overall and 90 % detection, 130 hypotheses cost
  2.2 dB and 8,515 cost 3.4 dB against a single hypothesis `[modelled]`.
  This is not a model of the modem's detector and is given only for scale.

Whether a late-entering receiver can identify its position from the keyed
address that each word carries, without such a search, was not examined;
the documentation says each word keeps a keyed time address
`[documentation]`.

### 8.5 Synchronisation patterns distributed through the frame

The one search that included this item returned nothing on patterns
deliberately distributed so as to survive an interruption. The fielded
answer in the standards read is a marker repeated with every codeword
(DVB synchronisation bytes, CCSDS codeword markers) `[standard]`.

## 9 Fast decoding that fits FFT and matrix-product hardware

### 9.1 Deinterleaving as a gather, and the matrix form of word scoring

Any interleaver that is a fixed permutation of tone slots only decides
which stored energies are read; it adds no arithmetic. Taking the brief's
description at face value (32 labels, `L` copies, 256 positions per tone,
1,024 candidates), scoring all candidates of one word is `32L × 1,024`
additions, 131,072 for four copies; written as a dense product it is a
fixed 0/1 matrix of 1,024 rows and `8,192·L` columns, with `32L` ones per
row, multiplying a block of tone energies with one column per timing or
frequency hypothesis `[derived]` (script I). A change of layout permutes
the columns of that matrix. This counts operations only and assumes
nothing about the modem's implementation.

### 9.2 Transform decoding of short linear codes

The first-order Reed-Muller (augmented Hadamard) code `[32, 6, 16]` flown
on Mariner 9 was decoded by a transform circuit known as the Green machine
(Wikipedia "Hadamard code", opened as tool summary; the article calls the
transform a fast Fourier transform) `[documentation]`. The general idea,
that all `2^k` codeword correlations of a binary linear code can be
obtained from one Walsh-Hadamard transform of length `2^k` after the
received values are accumulated by generator column (Be'ery and Snyders
1986; not opened, from memory), does not obviously help a word code whose
symbols are 256-position tones: per label it needs a 256-point transform,
and the count comes to 83,968 additions for one copy against 32,768 for
the direct gather; combining the copies of a label before the gather, when
they share a mapping, reduces the direct count to 57,344 for four copies
`[derived]` (script I).

### 9.3 Erasure decoding of an outer Reed-Solomon code

- Lin, Chung and Han (arXiv 1404.3458; abstract only): a new polynomial
  basis over fields of characteristic two gives Reed-Solomon encoding in
  `O(n log k)` and erasure decoding in `O(n log n)` field operations, which
  the authors state is the first such result for those fields `[proven]`
  (abstract).
- Lin, Al-Naffouri and Han (arXiv 1503.05761; abstract only): error
  decoding in `O(n log(n − k) + (n − k) log²(n − k))` and a decoder about
  50 times faster than the conventional one for a code of length `2^16`
  `[simulated]` (abstract).
- Didier (arXiv 0901.1886; abstract only): erasure decoding over a binary
  field of `q` elements in `O(q log² q)` using a few Walsh transforms, with
  a small constant.
- Blömer and others 1995 and Plank (exclusive-or-only Cauchy codes): not
  opened; the address tried for the 1995 report returned "not found".

`[derived]` (script I): a field of 1,024 elements gives one symbol per
ten-bit word and codes up to 1,023 symbols long. For 130 data words,
solving the erasures by elimination is about 750,000 field operations,
`n log n` is about 2,100, the Walsh route is a fixed 102,400, and written
over bits it is a 1,300 by 1,300 binary matrix times a vector. All are
small beside the 17 million additions of scoring the words once. The
asymptotically fast algorithms matter for codes of tens of thousands of
symbols, not here.

### 9.4 Soft-input decoding of the outer code

- Generalised minimum distance decoding (Forney 1966; not opened) erases
  the least reliable symbols in steps and runs an errors-and-erasures
  decoder each time. Ordered-statistics decoding (Fossorier and Lin 1995;
  not opened) re-encodes from the most reliable positions and tests a
  bounded number of changes. Nothing is asserted here about their gains.
- Koetter and Vardy 2003 (not opened): their patent, US 6,634,007 (opened
  as tool summary of the first part), describes converting a matrix of
  symbol posterior probabilities into interpolation multiplicities, with
  complexity polynomial in the code length and one parameter trading
  complexity for gain; it says the method significantly outperforms
  hard-decision, list and generalised-minimum-distance decoding in its
  example but the part read gives no figure in decibels. A search summary
  of Jiang and Narayanan (arXiv cs/0611090; abstract only) records the
  opposite emphasis, that such gains can be modest in some settings.

What it implies here `[review inference]`: a receiver that already scores
all 1,024 candidates of a word holds exactly the symbol-level reliabilities
these decoders take as input, so declaring a word simply "erased" discards
information an outer decoder could use. How much that is worth for this
code is not established by anything read here.

## 10 Summary by construction

Memory is per end, in symbols, for `W` words of `n` symbols. "Hypotheses"
assumes at most 130 words and no markers.

| Construction | Guarantee and conditions | Memory | Added delay | Must the receiver know the length? | Layout hypotheses | Fixed gather shared across hypotheses? |
| --- | --- | --- | --- | --- | --- | --- |
| Word-serial (none) | none | one word | none | no | 1 | yes |
| Stripes within fixed groups | balance inside a group; an outage as long as a group erases words `[derived]`, `[documentation]` | one group | one group | group widths are searched `[documentation]` | per group | history shared |
| Row-column over the message | every word within one symbol of perfect balance for any contiguous outage, any `W` `[derived]`; total loss at resonant gating periods | `W·n` | whole message | yes | 130, or 8,515 with late entry, or 1 if both ends seen | index is arithmetic; energies shared |
| Golden relative-prime | within 0.43 dB at every `W` for a half outage; gaps 0.447 to 1.894 of ideal for any word `[derived]`; resonant periods | `W·n` | whole message | yes (step depends on `N`) | as above | one formula per `N` |
| Pruned bit reversal | within 0.28 dB at every `W` `[derived]`; valid at every length; resonance at two slots | `W·n` | whole message | yes | as above | one mother table; index serial or logarithmic (Mansour) |
| S-random, dithered relative prime, polynomial, almost regular | pairwise spread at most `√(2N)` `[proven]`; nothing for longer outages | `W·n` | whole message | yes | as above | table or a few integers per `N` |
| Uniform pseudo-random | statistical only: 1.7 dB at 50 %, 8 dB at 90 % for 128 symbols, 130 words `[derived]`; no resonance found | `W·n` | whole message | yes | as above | one permutation per `N` |
| One symbol of each word per round, pseudo-random order | at most one symbol worse than row-column for a contiguous outage; binomial under gating; no resonance found `[derived]` | `W·n` | whole message | yes | as above | per-round order from a generator |
| Convolutional, `I` branches | Ramsey separation `[proven]`; span fixed; longer outages erase words `[derived]` | `M·I(I − 1)/2` | `M·I(I − 1)`, and the same again as flush | no | 1 (plus `I` commutator phases if not tied to the slot grid) | yes, identical at every length and start |
| Tail-biting convolutional, span = message | as row-column for contiguous outages; resonant periods `[derived]` | `W·n` | whole message | only for the first `S − 1` frames | as row-column for the head | interior shared by all lengths |
| Helical | depth restricted to codeword length ± 1; synchronisation modulo `n` `[documentation]` | not established | `2(n − 1)n` at depth `n − 1` | no | `n` phases | yes |

## 11 What the evidence favours and what it rules out (review inference)

These are inferences from the sources and arithmetic above, under the
energy-bookkeeping measure of section 1.2. They are not a design, and
better constructions than any listed here may exist.

1. **Ruled out as a route to tolerance of long interruptions**: choosing a
   layout by the pairwise-spread measures of the turbo-code literature
   (section 2.3), and any stream interleaver whose span is shorter than the
   message (section 3.7). A stream interleaver whose span equals the
   message either doubles the airtime or, if its fill carries power, gives
   back about 3 dB (section 3.5).
2. **Ruled out at large margins or few symbols per word**: a purely random
   layout (section 6.4).
3. **Not ruled out but conditional**: regular whole-message layouts
   (row-column, bit reversal, golden step, diagonal) are within 0.0 to
   0.4 dB of ideal for one contiguous outage at every length, but each has
   gating periods that erase a word. Whether such periods occur on real
   paths is a question for the propagation reviews; a gate period of two
   symbol slots is the simplest example.
4. **Favoured by this evidence**: layouts that give every word one symbol
   in every round, with an order inside the round that has no arithmetic
   regularity. They matched the best contiguous-outage figures and showed
   no total loss under about 12,000 sampled gates per case, with a worst
   shortfall near 2 dB at a 50 % gate for 128-symbol words. The cost is
   that the layout depends on the number of words, with the memory, latency
   and hypothesis counts of sections 7.5 and 8.4.
5. **The length dependence is the main receiver cost**, and the fielded
   systems read here do not face it: they signal the interleaver
   parameters or fix them by management, and they repeat markers. For a
   transmission with neither, the count of layouts is 1 only when both ends
   of the message are observed; a design that needs the length is exposed
   when the start or the end is itself lost in the interruption.
6. **Open possibilities this review can only point to**: nested placements
   closer to the theoretical constants of section 5.4; layouts balanced in
   time and in gate phase at once; a wrapped stream layout whose interior
   does not depend on the length (section 3.8); and coding across words,
   which changes what the interleaver has to guarantee and is for the
   coding review.

## 12 Sources

Reading status in brackets. Links are those used.

**Convolutional and helical interleavers**

- J. L. Ramsey, "Cascaded Tree Codes", MIT Research Laboratory of
  Electronics Technical Report 478, 1 September 1970, section VI;
  NASA NTRS 19710001795,
  <https://ntrs.nasa.gov/api/citations/19710001795/downloads/19710001795.pdf>
  [opened, text from optical character recognition].
- J. L. Ramsey, "Realization of optimum interleavers", IEEE Trans. Inf.
  Theory, May 1970, pp. 338–345 (pages from patent citations in a search
  summary) [not opened].
- G. D. Forney, "Burst-correcting codes for the classic bursty channel",
  IEEE Trans. Commun. Technol., COM-19, October 1971, pp. 772–781
  (as cited in EN 300 421) [not opened].
- ETSI EN 300 421 V1.1.2 (1997-08), DVB framing structure, channel coding
  and modulation for 11/12 GHz satellite services, clause 4.4.2,
  <https://www.etsi.org/deliver/etsi_en/300400_300499/300421/01.01.02_60/en_300421v010102p.pdf>
  [opened].
- CCSDS 142.0-B-1, "Optical Communications Coding and Synchronization",
  Blue Book, August 2019, sections 3.9 and 4.7, Table 5-1,
  <https://ccsds.org/Pubs/142x0b1.pdf> [opened].
- MathWorks, "CCSDS Optical High Photon Efficiency Telemetry Waveform
  Generation",
  <https://www.mathworks.com/help/satcom/ug/ccsds-optical-high-photon-efficiency-telemetry-waveform-generation.html>
  [opened, tool summary].
- J. N. Downey, M. J. W. Shalkhauser, T. P. Bizon, "Parallelized
  convolutional interleaver implementation for efficient DDR memory
  access", NASA Glenn Research Center, NTRS 20210026504,
  <https://ntrs.nasa.gov/citations/20210026504> [opened].
- E. R. Berlekamp (assignment records also name P. Tong), "Interleavers for
  digital communications", US patent 4,559,625, filed 28 July 1983,
  <https://patents.google.com/patent/US4559625> [opened, tool summary of
  the first part].
- K. Cameron, "Generalized convolutional interleaver/deinterleaver", US
  patent 7,024,597, <https://patents.google.com/patent/US7024597>
  [opened, tool summary].
- Wikipedia, "Burst error-correcting code",
  <https://en.wikipedia.org/wiki/Burst_error-correcting_code>
  [opened, tool summary].

**Prunable and algebraic interleavers; spread**

- M. M. Mansour, "Pruned bit-reversal permutations: mathematical
  characterization, fast algorithms and architectures", arXiv:1410.4954,
  <https://arxiv.org/abs/1410.4954>; IEEE Trans. Signal Process. 61(12),
  pp. 3081–3099, 2013 (journal details from a search summary of dblp)
  [opened, tool summary of the ar5iv text, incomplete].
- M. Mansour, "Parallel pruned bit-reversal interleaver", US patent
  8,127,105, <https://patents.google.com/patent/US8127105>
  [opened, tool summary].
- M. Ferrari, S. Bellini, "Prunable S-random interleavers", IEEE ICC 2002,
  record at <https://iris.cnr.it/handle/20.500.14243/236058>
  [abstract level, via search summary].
- O. Y. Takeshita, "On maximum contention-free interleavers and permutation
  polynomials over integer rings", arXiv:cs/0506093,
  <https://arxiv.org/abs/cs/0506093>, related DOI as shown on that page
  10.1109/TIT.2005.864450 [abstract only].
- O. Y. Takeshita, "Permutation polynomial interleavers: an
  algebraic-geometric perspective", arXiv:cs/0601048,
  <https://arxiv.org/abs/cs/0601048> [opened, tool summary].
- K. Xie, W. Wang, J. Li, "On the analysis and design of good algebraic
  interleavers",
  <https://wordpress.lehigh.edu/tjl3/files/2019/05/Turbo2006_interleaver.pdf>
  (the file name suggests a 2006 turbo-coding symposium; venue not printed
  on the pages) [opened, full text].
- S. N. Crozier, A. Hunt, J. Lodge, P. Guinand, "Interleaving with golden
  section increments", US patent 6,339,834, filed 27 May 1999,
  <https://patents.google.com/patent/US6339834> [opened, tool summary of
  the first part].
- S. Crozier, J. Lodge, P. Guinand, A. Hunt, "Performance of turbo codes
  with relative prime and golden interleaving strategies", Sixth
  International Mobile Satellite Conference, June 1999 (as cited by Xie,
  Wang and Li) [not opened].
- Wikipedia, "Three-gap theorem",
  <https://en.wikipedia.org/wiki/Three-gap_theorem>; "Van der Corput
  sequence", <https://en.wikipedia.org/wiki/Van_der_Corput_sequence>;
  "Low-discrepancy sequence",
  <https://en.wikipedia.org/wiki/Low-discrepancy_sequence>; "Discrepancy of
  hypergraphs", <https://en.wikipedia.org/wiki/Discrepancy_of_hypergraphs>
  [all opened, tool summaries].

**Burst erasures and block fading**

- M. Blaum, J. Bruck, A. Vardy, "Interleaving schemes for multidimensional
  cluster errors", IEEE Trans. Inf. Theory 44(2), pp. 730–743, 1998
  (journal details from a search summary; DOI not recorded because it was
  not seen on a registry page); Caltech technical report record
  <https://authors.library.caltech.edu/26066> [abstract only].
- J. J. Boutros, E. Calvanese Strinati, A. Guillén i Fàbregas, "Turbo code
  design for block fading channels", Allerton Conference 2004,
  <https://guillen.eng.cam.ac.uk/files/conferences/allerton2004.pdf>
  [opened, full text].
- R. Knopp, P. A. Humblet, "Maximizing diversity on block fading channels",
  ICC 1997; "On coding for block fading channels", IEEE Trans. Inf. Theory
  46(1), 2000 [second-hand, via Boutros and others].

**Receiver memory and late entry**

- ETSI TS 102 584 V1.1.1 (2008-12), "DVB-SH Implementation Guidelines",
  clauses 7.2.2.6.4, 7.2.3 and 10.2,
  <https://etsi.org/deliver/etsi_TS/102500_102599/102584/01.01.01_60/ts_102584v010101p.pdf>
  [opened].
- Repository documentation, `docs/matrix-modem.md`, "Cross-word
  interleaving for coded MFSK" [opened].

**Synchronisation**

- J. L. Massey, "Optimum frame synchronization", IEEE Trans. Commun.
  COM-20(2), April 1972; P. T. Nielsen 1973; P. Robertson, "Maximum
  likelihood frame synchronization for flat fading channels", 1992
  [all second-hand, via one search summary].
- V. Chandar, A. Tchamkerten, G. Wornell, "Optimal sequential frame
  synchronization", arXiv:0708.2911, <https://arxiv.org/abs/0708.2911>
  [abstract only].
- R. Imad, S. Houcke, C. Douillard, "Blind frame synchronization on
  Gaussian channel", EUSIPCO 2007,
  <https://www.eurasip.org/Proceedings/Eusipco/Eusipco2007/Papers/a4p-j07.pdf>
  [opened; figures not transcribed].
- R. Imad, G. Sicot, S. Houcke, "Blind frame synchronization for error
  correcting codes having a sparse parity check matrix", IEEE Trans.
  Commun., 2009, <https://hal.archives-ouvertes.fr/hal-02117781>
  [abstract via search summary; page refused automated access].
- G. Sicot, S. Houcke, J. Barbier, "Blind detection of interleaver
  parameters", Signal Processing 89, pp. 450–462, 2009, and the related
  works named in section 8.3 [second-hand, via one search summary].

**Fast decoding**

- S.-J. Lin, W.-H. Chung, Y. S. Han, "Novel polynomial basis and its
  application to Reed-Solomon erasure codes", arXiv:1404.3458,
  <https://arxiv.org/abs/1404.3458> [abstract only].
- S.-J. Lin, T. Y. Al-Naffouri, Y. S. Han, "FFT algorithm for binary
  extension finite fields and its application to Reed-Solomon codes",
  arXiv:1503.05761, <https://arxiv.org/abs/1503.05761> [abstract only].
- F. Didier, "Efficient erasure decoding of Reed-Solomon codes",
  arXiv:0901.1886, <https://arxiv.org/abs/0901.1886> [abstract only].
- R. Koetter, A. Vardy, "Algebraic soft decoding of Reed-Solomon codes", US
  patent 6,634,007, <https://patents.google.com/patent/US6634007>
  [opened, tool summary of the first part]; their 2003 paper, IEEE Trans.
  Inf. Theory 49, pp. 2809–2825 (details from a search summary)
  [not opened].
- J. Jiang, K. R. Narayanan, "Algebraic soft-decision decoding of
  Reed-Solomon codes using bit-level soft information", arXiv:cs/0611090,
  <https://arxiv.org/abs/cs/0611090> [abstract only].
- Wikipedia, "Hadamard code", <https://en.wikipedia.org/wiki/Hadamard_code>
  [opened, tool summary].

## 13 What this review does not establish

- No decoding probability. Every shortfall figure counts surviving symbols;
  none models noise, noncoherent combining, tracking or the modem's
  decoder.
- No statement that periodic gating at the resonant periods found occurs on
  any real path, nor how often.
- The gating search is a finite sample of periods, phases, two duty cycles,
  two message sizes and two seeds. Absence of a total-loss pattern in the
  sample is not a proof of absence.
- The idealised "stripes within groups of at most 7" layout in the script
  is not the modem's exact stripe permutation or group-splitting rule.
- The primary papers of Forney 1971, Ramsey's journal version, Divsalar
  and Pollara, Crozier, Dinoi and Benedetto, Daneshgaran and Laddomada, Sun
  and Takeshita, Berrou and others, Knopp and Humblet, Massey, Robertson,
  Sun and Valenti, Koetter and Vardy, Fossorier and Lin, and Forney's
  generalised minimum distance paper were not opened; statements about them
  are second-hand or absent as marked.
- The recollected results in section 5.4 (Hurwitz; de Bruijn and Erdős) and
  the `N^(1/4)` order in section 6.3 were not verified in this pass.
- Memory in bytes for the spectral history, because the number of bins per
  row was not available to this review.
- Anything about soft-value width in DVB-SH beyond the derived 4.86 bits
  per code bit.
- Whether the modem's word code, with a given layout, achieves the
  block-fading diversity that the Singleton bound allows.
- Fountain, rateless or sliding-window erasure codes across words, which
  need no length and may suit a stream; they were outside the items
  searched.

## 14 Searches not run

The 14 searches were spent on: Ramsey and Forney; pruned bit reversal;
prunable S-random and variable-size interleavers; golden interleavers;
permutation-polynomial and almost-regular interleavers; Blaum, Bruck and
Vardy; block-fading multiplexers; DVB-SH memory; the CCSDS optical
interleaver; blind frame synchronisation; soft Reed-Solomon decoding and
ordered statistics; blind recognition of interleaver parameters; Massey,
Robertson and distributed patterns; S-random and high-spread bounds.

Not run: a direct search for resonance between regular interleavers and
periodic fading; tail-biting or cyclic convolutional interleavers;
Dinoi and Benedetto and Daneshgaran and Laddomada individually; Sun and
Valenti individually; Fossorier and Lin; Forney's generalised minimum
distance decoding; Be'ery and Snyders; Blömer and others and Plank;
DVB-T2 and DVB-NGH time-interleaver memory; the 3GPP2 Ultra Mobile
Broadband specification; the LTE interleaver length table; de Bruijn and
Erdős, Hurwitz, Roth, Matoušek and Spencer, Schmidt; two-dimensional
low-discrepancy constructions; streaming or sliding-window erasure codes.

## 15 Sources named but not opened

Ramsey, "Realization of optimum interleavers", IEEE Trans. Inf. Theory,
May 1970 (the technical-report version was opened instead). Forney 1971.
Divsalar and Pollara 1995. Crozier 2000. Crozier and Guinand 2001. Crozier,
Lodge, Guinand and Hunt 1999 (their patent was read instead). Dinoi and
Benedetto 2005. Daneshgaran and Laddomada. Sun and Takeshita 2005. Berrou
and others 2004. 3GPP2 C.S0084. Knopp and Humblet 1997 and 2000. Boutros,
Guillén i Fàbregas and Calvanese Strinati 2005 under the title given in
the scope. Boutros, Guillén i Fàbregas, Biglieri and Zémor (arXiv
0710.1182). Massey 1972. Nielsen 1973. Robertson 1992 and 1995. Sun and
Valenti. Imad, Sicot and Houcke 2009 (the repository page refused
automated access). Sicot, Houcke and Barbier 2009; Burel and Gautier 2003;
Lu, Li and Guan 2009; Gan and others 2013; Swaminathan and Madhukumar.
Koetter and Vardy 2003. Forney 1966. Fossorier and Lin 1995. Be'ery and
Snyders 1986. Blömer and others 1995. Plank. DVB-T2 and DVB-NGH
specifications. Boutillon and Gnaedig; Dolinar and Divsalar (TDA Progress
Report 42-122). Hurwitz 1891; de Bruijn and Erdős 1949; Schmidt 1972; Roth
1964; Matoušek and Spencer 1996.

## 16 Contradictions and doubts

1. **Memory saving of convolutional over block interleaving.** One half
   (Wikipedia; ETSI TS 102 584 clause 10.2), one quarter (background of US
   7,024,597), and 0.46 to 0.47 by this review's count with one buffer per
   end. The figures differ by how the block interleaver is counted, not by
   disagreement about the convolutional one, whose memory Ramsey proved
   minimal.
2. **What bounds the spread of an S-random interleaver.** Xie, Wang and Li
   say `√(2N)`; Takeshita's survey gives `√(N/2) + 1` as what S-random
   designs reach and `√(2N)` as the bound for any interleaver; a search
   summary of a third paper gives `√N`. These use different definitions of
   spread.
3. **Golden interleavers and bursts.** The patent states the aim of
   spreading bursts whatever their length; Xie, Wang and Li warn that the
   regularity can give repeated periodic error patterns; this review's
   arithmetic finds near-ideal behaviour for one contiguous outage and
   total loss of a word at particular gating periods. The statements are
   compatible once "burst" is read as a single contiguous burst.
4. **Long interleaving can hurt.** The DVB-SH guideline says a long
   interleaver may worsen reception when the margin is under about 4 dB.
   The user's position is that incomplete interruption tolerance is never
   preferable. The guideline's case is a stream of many codewords each of
   which is wanted on its own, where spreading a short fade turns one lost
   codeword into many marginal ones. For a message that is useless unless
   every word is received the comparison is different, but one consequence
   remains: with whole-message interleaving a loss beyond the margin
   leaves nothing decodable, where a word-serial layout would have
   delivered the unaffected words.
5. **Scope against sources.** The scope names Robertson 1995 on flat
   fading; the search found Robertson 1992 with that subject. It names
   Ferrari, Scanavino and Bellini; the repository record lists Ferrari and
   Bellini and patents cite Ferrari, Scalise and Bellini. It names a 2005
   paper by Boutros and others; the paper obtained is their Allerton 2004
   paper with a different title.
6. **A presumption of mine that the source did not support.** One search
   query assumed the CCSDS optical interleaver has 47 rows; the standard
   fixes no values and makes both parameters managed.
7. **Green machine.** The Wikipedia article describes its transform as a
   fast Fourier transform; for a first-order Reed-Muller code the transform
   is the Walsh-Hadamard transform, which is a Fourier transform over a
   different group. Terminology only.
8. **Positions per tone.** This review took "eight-bit labels" to mean 256
   candidate positions per tone for its operation and memory counts. The
   documentation says the available tones limit some profiles, so the
   figure may differ by profile.
9. **Helical interleaver delay.** The abstract of US 4,559,625 gives
   `2(n − 1)n` for depth `n − 1`; the tool summary of its body reports
   `2(n − 1)(i − 1)` for an optimised block interleaver. These may describe
   different things; the full text was not read, so the helical row of the
   table in section 10 should be treated as unverified.
10. **Tool summaries.** Several sources reached me as summaries produced by
   the fetch tool (marked in section 12). Formulas quoted from them,
   notably from Mansour's paper, should be checked against the originals
   before they are relied on.

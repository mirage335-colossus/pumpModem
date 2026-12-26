# Possible implementations

26 December 2026 · research note · options only

**Nothing in this note has been built, simulated with the modem's code or
sent on the air. It is a map of options, with what each would give, what
it would cost the receiver and what is not known.** Better arrangements
than any listed here may exist, and section 9 says where to look for them.

The main points:

- **No arrangement that confines a word to part of the message reaches
  the requirement** `[proven]` ([note 70 §4][n70]). Spreading each word's
  tones over the whole message removes that confinement, and it is not
  enough by itself. With tones counted it comes within 0.1 to 0.8 dB of
  the limit set by the message's energy for one contiguous loss. For
  words of few long tones under repeated fades, both it and the present
  groups need more margin than words sent one after another: 0.2 to
  1.1 dB and 0.2 to 1.8 dB more in the four cases calculated
  (section 5.2). A short proof shows that such an arrangement must depend
  on the message length, or leave slots unused (section 3).
- **Spreading and a code across words answer different losses, and neither
  replaces the other.** Spreading answers partial and repeated loss at no
  cost in transmitted energy; finding a spread message costs the receiver
  search and threshold. A code across words answers the loss of whole
  spans and the pattern that happens to fall on one word, and it can show
  that a message is incomplete.
- **The receiver's costs are memory and timing search, both of which
  grow with the span, the number of layouts it must try, and rescoring
  under each.** Which of these dominates was not measured.
- **Several measures need no change to what is sent.** They do not meet
  the requirement, but they bear on both on-air failures.
- **The count of separate times at which a word is sent matters as much as
  the span.** Under a pseudo-random order a word of 96 long tones does
  not share a scattered loss evenly. An order balanced by construction
  might, and was not evaluated.

The requirement and the present structure are in [note 10][n10]. The
evidence behind each statement here is in the reviews and calculations
named beside it.

## 1. How to read this note

**Labels.** As in the other notes: `[proven]`, `[bound]`, `[derived]`,
`[simulated]`, `[standard]`, `[documentation]`, `[measured]`, `[code]`,
`[modelled]`, `[review inference]`. *Derived here* marks reasoning that is
this note's own and has not been checked by a calculation or a review.

**Sources.** CT is the [coding-theory review][ct], NC the [noncoherent
detection review][nc], IC the [interleaver review][ic], FS the
[fielded-systems review][fs], RC the [repository review][rc], HT the
[HF and terrestrial review][ht], CALC the [calculations][calc], MEAS the
[fade record][meas].

**Each option is given in three parts**: what it would give against the
requirement, what it would cost, and what is not known.

**Terms** are those of [note 10 §1][n10]: word, tone, label, copy, look,
width, group, stripe, lane, span, margin, shortfall, calendar, cursor,
address bank, clock-slope trial, admission cutoff. Further terms:

- A *layout* is the rule that puts each word's tones into time slots. A
  *layout hypothesis* is one layout a receiver must try because it does
  not know which was used.
- A *gate* is a loss that switches the signal off and on at a fixed
  period. A half-on gate is off half the time.
- A *hard* decision passes on one value per word. A *soft* decision
  passes on the scores of all 1,024 values.
- A *maximum-distance-separable* code over `W + P` words recovers the
  message from any `W` of them. A *rateless* code can go on producing
  further words of that kind.
- *Block fading* is a model in which the level is constant over a block
  and changes between blocks.
- A *row-and-column layout* writes the tones into a table one word to a
  row and sends the table column by column, with no mixing.
- A *frame*, in the sliding layouts of sections 5.3 and 5.4, is one
  round of `S` consecutive slots, each carrying a tone of a different
  word. It is the sliding layout's counterpart of a stripe
  ([IC §3.8][ic]).
- *Satellite Auto* is the planner's automatic choice of waveform for a
  satellite pass. It forms a public menu of at most seven calendars.
- DVB-SH is a satellite broadcast standard for handheld receivers. JT65
  is an amateur weak-signal mode. *Fulfilment* is DVB-SH's quality
  measure: the share of 20 s windows with at most one errored second.

## 2. What any implementation has to decide

| Decision | Choices |
|---|---|
| Span over which a word is spread | Its own time; a group; a fixed sliding window; the whole message |
| How the receiver learns the layout | It is fixed; it tries a menu; it is signalled; both ends of the message are seen |
| Order of words inside a stripe | Regular; pseudo-random; balanced by construction |
| Separate times per word | Few long tones or many short ones, for the same energy |
| What joins the words | Nothing; a few parity words; a strong code; one code over the whole message |
| What the receiver assumes about the loss | Nothing; an estimate of level over large parts of a word |
| How a message is found and ended | From any word; from one probe word; from a marker; ended by scored quiet or by the layout |

The present structure chooses: a group of at most seven words; a menu of
up to seven widths; a rotation chosen by a public hash; whatever the
waveform gives;
nothing; nothing; any word and scored quiet ([note 10 §4][n10]).

**Every option below assumes a receiver that follows the energy rule**
([note 10 §3][n10]). That has not been tested on the modem's scorer.
Two departures are already known. Adding energies with equal weight
"has no protection" against a strong unrelated signal
([NC §6.3, §11.6][nc]), and a loss inside one coherently integrated
interval costs twice its decibels ([CALC §1.2][calc]). Section 8 puts
that test first.

## 3. A constraint on every layout

**A layout that fills its airtime without gaps and does not depend on the
message length puts every word in its own block of time.** *Derived
here.* An independent reader checked the proof and listed its premises
([audit][audit], "The proof in note 90 §3"):

1. One tone occupies one slot, and the slots form one sequence in time.
2. Every word has the same number of tones `N`, whatever the length.
3. Nothing else is sent: no parity word, marker or fill.
4. Slots are counted from the first slot of the message, and the message
   occupies exactly the first `W N` of them.
5. The property is required for every length from one word up.

Suppose a message of `W` words of `N` tones occupies exactly the first
`W N` slots, for every `W`, and the slot of each tone does not depend on
`W`. A one-word message fills slots 0 to `N − 1`. In a two-word message
the first word is where it was, so the second fills `N` to `2N − 1`. By
the same step every word fills its own block of `N` slots. Only the order
inside the block is free.

If only multiples of `g` words are allowed, the same step shows that each
successive set of `g` words fills its own block. That is the present
group structure.

So any spreading of a word beyond its own block gives up one of the
premises. Three exits give up the fourth or the fifth:

1. **The layout depends on the length.** The receiver must know the
   length, or try a menu of lengths. The present structure does this in a
   small way with its menu of widths.
2. **Slots are left unused or filled.** A sliding (stream) layout needs no
   length but runs past the end of the message by its own span
   ([IC §3.5][ic]).
3. **The message is padded to one of a few sizes.** This is the first exit
   with a short menu.

Giving up the second or third premise is a further exit: parity words,
a marker lane or words of unequal size (options 5.5, 5.6 and 5.9).

This is consistent with the interleaver review's own count: the fielded
systems that use length-dependent layouts signal the parameters or
repeat markers, and a blind receiver otherwise has one hypothesis per
length ([IC §8.4][ic]). That review calls the dependence on length "the
main receiver cost" `[review inference]` ([IC §11][ic] item 5).

## 4. Measures that change only the receiver

These leave the transmitted signal as it is. None gives whole-message
tolerance. Each bears on something that failed on the air.

### 4.1 Score a word whose beginning was not captured

**Would give.** On 26 December the first word was recovered from 57 of 96
placements, a 2.26 dB loss by tone count ([CALC §2][calc] Table D), but
only when the 48.7 s of the word that was never recorded was represented
with zero samples in memory. The control that left the gap out lost the
word and rendered wrong text ([RC §4.1][rc]) `[measured]`. Treating time before the
capture as lost tones, not as absent time, is the receiver-side form of
the energy rule.

**Would cost.** Start hypotheses reaching back before the capture by up to
one span. The count was not estimated.

**Not known.** Whether the receiver does this for a striped group. Nothing
read tests it ([RC §6][rc] item 14).

### 4.2 Estimate the level over large parts of a word, and weight

**Would give.** A receiver that knows which tones were lost needs less
than the energy rule asks: for half the tones lost, 1.7 to 2.0 dB at 64
to 1,280 tones per word instead of 3.0 dB, and between 1.5 and 2.3 dB over
the range of tone strengths ([CALC §1.3][calc]; [NC §11.2][nc])
`[derived]`. The saving is at most
`5 log10(1/(1 − p))` dB for a lost share `p`.

**Would cost.** A second pass: decode, estimate the received level by time
from the tones of decoded words, weight, and decode the weak words again.
Nothing of that kind was done in this pass. The fade record is a blind
estimate of level against time at each receiver, from the strongest
spectral line in each slot, with nothing decoded or weighted
([MEAS §4][meas]).

**Not known.** How much is recoverable in practice. With tones below the
noise the estimate works only at the scale of a large part of a word: a
soft-limited rule recovers about three quarters of the gap when a word
holds two blocks of constant level and about a tenth when it holds
sixty-four ([NC §11.3][nc]) `[derived]`, `[simulated]`. Per-tone erasure
decisions are not supported for tones below the noise ([NC §11.6][nc]).

Tones are not always below the noise. A word at its threshold has tones
between +3.8 and −8.1 dB, by its number of tones, and 13 dB more with the
margin intact ([CT §14][ct], from [CALC §1.3][calc]) `[derived]`. On
26 December the line of each 1.28 s tone stood 14.5 to 25.8 dB over the
median noise bin at the better receiver, as medians over 20.48 s
([MEAS §2.1][meas]) `[measured]`. For long-tone profiles with margin in
hand, the level could therefore be followed tone by tone while the path
is clear. *Derived here*, from one receiver on one pass. At the other
receiver the tone was found in 34 to 73 % of the slots of each word, and
a tone below the 14 dB floor cannot be told from an absent one
([MEAS §2.2, §6][meas]). The gain from knowing the loss is smallest when
tones are strong, because strong surviving tones lose little to the
noise of the lost ones ([NC §11.2][nc]).

### 4.3 Weigh the end-of-message rule against fades

**Would give.** On 24 December two faded words were scored as quiet and
the message was closed after three of seven words ([RC §4.1][rc])
`[measured]`. During a fade that removes the signal the observations are
the same as after the end of the transmission ([NC §9.2, §11.5][nc])
`[review inference]`; it follows from what a complete loss is. Five
quiet slots, the present satellite setting, would not have closed at
word 4, "but words 4 to 7 would still have been missing unless word 6
decoded in the stream" ([RC §4.4][rc]) `[review inference]`.

**Would cost.** Longer listening after every message.

**Not known.** The right number. It depends on how long real fades last
against a word, which is the subject of notes 20 to 50. No rule based on
absence alone can tell the two cases apart ([CT §9.4][ct] D6).

### 4.4 Tell the reader what was not heard

**Would give.** Both failures produced well-formed wrong text with no
warning. A receiver that joined late can know that it joined late only if
something in the signal says where a message begins. Today nothing does
([RC §2.9][rc]) `[code]`.

**Not known.** Whether the keyed address that each word carries can
identify a late joiner's position. The interleaver review could not
examine it ([IC §8.4][ic]).

### 4.5 Two matters outside interleaving

No site decoded the 26 December transmission with the stock frequency
search: the carrier lay about 406 Hz and 1,615 Hz from the predicted
centre ([RC §4.1][rc]) `[measured]`. And one receiver's audio filter
removed 11 % of the tones ([MEAS §2.4][meas]) `[measured]`. Neither is an
interruption in time and no layout addresses them. They are listed because
they were the first failures on that pass.

## 5. Options that change what is sent

### 5.1 Raise the present width limits

Keep the mechanism and allow wider groups: more lanes, more rounds per
group, a longer history.

**Would give.** Whole-message tolerance of one contiguous loss for every
message that then fits one group. Inside one group the present placement
is within about 0.02 of the required share for one contiguous loss
([note 10 §5.1][n10]) `[derived]`. For words of few long tones a wider
group also has a longer stripe, with the cost under repeated fades that
5.2 describes.

**Would cost.** What width seven costs today, more of it
([RC §2.8][rc]) `[code]`:

- a cursor and an address bank per width;
- clock-slope trials summed over widths, each growing with that width's
  span;
- a spectral history as long as the widest group. A whole message of 130
  words of 20.48 s needs 18.6 times the present row budget
  ([IC §7.5][ic]) `[derived]`;
- a higher admission cutoff, and longer listening after the data.

**Not known.** Where the complete receiver's ceiling lies as width grows.
The guide's main throughput table is for an earlier receiver of two
layouts and predates the seven-width one. An earlier, wider history ran
at 1.484 receiver seconds per input second on the reference laptop, and
a later run of the same case at 0.772 mean and 0.965 worst. The
repository says that none of the stress-case figures qualifies the
present receiver's full multi-width search. A blind search of seven
calendars averaged 0.583 with other jobs running, and the record states
no limit on what that covers ([RC §2.8][rc]) `[documentation]`. No
current measurement at the widest history was found.

### 5.2 One block over the whole message, with a menu of lengths

Every stripe holds one tone of every word of the message. The receiver
tries each length on the menu.

**Would give.** For one contiguous loss, with tones counted, it comes
close to the limit set by the message's energy: 0.48 of the message at
3 dB and 0.94 at 13 dB at every length from 2 to 128 words
([CALC §2][calc] Table C) `[derived]`. The interleaver review finds the
same from its own count: 0.00 to 0.07 dB from ideal at every length from
2 to 130 words for a loss of half the message ([IC §1.4][ic])
`[derived]`. At 75, 90 and 95 % lost the deficit of one symbol is 0.14,
0.66 and 1.07 dB for words of 128 symbols ([note 85 §13][n85] row 5).

In the model of random obstruction its delivery equals the limit
([CALC §3][calc]). That equality is built in: the model spreads a word
perfectly evenly in continuous time, so it shows what the limit is and
not that a layout of tones reaches it.

Three consequences would follow, in energy terms only, for a receiver
that already knows the length, the start, timing and frequency. *Derived
here.* Finding those from a fragment is the open problem below, and a
design that needs the length "is exposed when the start or the end is
itself lost" ([IC §11][ic] item 5).

- **The beginning is not special.** A receiver that joins late, or loses
  the start, holds the same share of every word.
- **Position is known.** The layout says which word is which, so text from
  a partial message cannot be mistaken for a whole one.
- **With margin in hand, words become decodable before the end.** With
  margin `M` and nothing lost, every word holds its required energy once
  `10^(−M/10)` of the message has arrived: about a twentieth of the
  airtime at 13 dB. The sixth condition of the energy rule limits this:
  at a twentieth, a 96-tone word holds about five tones
  ([CALC §5.2][calc]). With no margin to spare, no word can be decoded
  before the last stripe ([IC §7.5][ic]) `[review inference]`.

**Would cost.**

- *Layouts to try.* One per length: 130, or 8,515 pairs of length and
  missed words if a late joiner is counted by whole words, or one if both
  ends of the message are seen ([IC §8.4][ic]) `[derived]`. The count of
  130 is the research brief's longest message; a text message is at most
  84 words, for which the counts are 84 and 3,570 ([note 85 §7.2][n85]).
  A menu of lengths cuts the count. Sizes in a ratio of two give eight
  layouts up to 128 words; the unused share of the block is then up to a
  half. A public menu of this kind already exists on satellite paths:
  Auto forms word classes for 1, 2, 4 and so on up to 128 words and
  keeps at most seven calendars, and the squared threshold rises by
  `2 ln 7` for them ([RC §2.8, §3.3][rc]).
- *Padding.* Unused lanes can be left silent, which lengthens the airtime,
  or filled with parity words (option 5.5), which uses it. *Derived here.*
- *Threshold.* More hypotheses raise the decision threshold. A generic
  model, not the modem's detector, puts 130 at 2.2 dB and 8,515 at 3.4 dB
  ([IC §8.4][ic]) `[modelled]`. The present receiver already pays for
  seven widths.
- *Arithmetic.* Rescoring 130 words under one layout is about 17 million
  additions with four copies per word and 170 million with forty, which
  is 1,280 tones. Charging every hypothesis the full message, 130
  lengths come to 2.2 × 10⁹ and 2.2 × 10¹⁰, and 8,515 pairs to
  1.5 × 10¹¹ and 1.5 × 10¹², for each timing or frequency hypothesis
  ([IC §8.4][ic]; [note 85 §7.3][n85]) `[derived]`. The tone energies
  are shared by every layout. No source compares these counts with the
  spectral work, the memory or the timing search.
- *Stripe length.* A stripe lasts the word count times the tone: 20 s
  for 16 words of 1.28 s tones and 82 s for 64. A fade shorter than the
  stripe falls on scattered single tones of each word. For 96 tones of
  1.28 s under a gate of 40 s on and 20 s off, the worst word of a
  whole-message layout needs 2.66 dB at 16 words and 3.10 dB at 64. The
  present groups of seven need 2.34 dB, words sent one after another
  2.04 dB, and the average loss is 1.76 dB ([CALC §2][calc] Table E;
  [note 10 §5.3][n10]) `[derived]`. A longer stripe moves fades of tens
  of seconds into the scattered range for long-tone words. A longer
  stripe is not always worse: under a gate of period 5.12 s the
  whole-message layout needs 7.04 dB where the groups of seven need up
  to 7.78 dB. With 1,280 tones of 16 ms the three layouts are within
  0.2 dB.
- *Memory.* As in 5.1 before the message is found. Once timing and
  frequency are known, only the energies at the possible tone positions
  need be kept: 4 to 9 MB for 130 words of 128 tones and 43 to 85 MB for
  1,280 tones ([IC §7.5][ic]) `[derived]`. Those figures assume 256
  positions per tone. The coded waveforms have 32 or 64, an eighth or a
  quarter of that ([note 85 §13][n85]).
- *Timing search.* Clock-slope trials grow with the span, because the
  slip across the span is what is searched ([RC §2.8][rc]) `[code]`. The
  largest present grid has 11 trials and covers a slip of 15 hops. A
  message of 130 words of 20.48 s slips 13.3 hops at 20 parts per
  million and 66.6 at 100 ([note 85 §7.3][n85]), derived there.
- *Nothing appears until the message can be decoded as a whole.*
- *All or nothing.* A loss larger than the margin's share takes every
  word. Words sent one after another would have delivered the ones
  outside the loss. At 3 dB of margin with half the time lost, even
  spreading delivers the whole message about half the time
  ([CALC §3][calc]) `[derived]`. The DVB-SH guidelines make the same
  point about their own interleaver: with a margin below about 4 dB a
  long one may make reception worse, and above about 7 dB it helps
  strongly ([IC §6.5][ic]) `[standard]`. Their case is a stream of code
  words each wanted alone. In the continuous-time model, what even
  spreading gives up is partial delivery and not the chance of complete
  delivery ([CALC §3][calc]). With tones counted that does not hold for
  few-tone words under repeated fades (stripe length, above).

**A way to hold the search cost down.** *Derived here; not evaluated.* The
receiver need not score every word at every trial. It can search on the
tones of one lane, at the cost of one word per trial as today, and score
the other words once that lane is found. Under even spreading every lane
has the same share of what arrived on average, so the probe is no weaker
than the rest on average. The worst of 4 to 64 words is 1.9 to 2.35 dB
below its share at 96 tones with half lost ([CALC §4.2][calc]). The
lane's slots depend on the length, so there is still one probe per
length. The first word found already needs more than later ones: the
replay's cutoff setting was 8.73 for the first word and 6.70 after it, a
relative figure without units ([MEAS §2.6][meas]). The premium in
decibels is not known. A probe on one lane would make it the limit of
the whole message unless several lanes are combined.

**Not known.** Whether a receiver can find such a message at all, from a
fragment, at acceptable cost. No calculation or review here establishes
it, and no fielded system does it: every system read has framing, a known
epoch or a synchronisation pattern ([FS §11][fs] item 7). How the public
calendar and the rule that a message ends on scored quiet would apply to a
block whose length is a hypothesis is for the maintainers to decide.

### 5.3 A sliding layout with a fixed span

Each word is spread over the next `S` word periods, whatever the message
length. This is the stream, or convolutional, interleaver.

**Would give.** One layout at every length and every start, with no length
to learn. In a classical deinterleaver its register memory is 0.46 to
0.47 of a block's for the same protection `[derived]`; sources state the
ratio as a half or a quarter ([IC §3.3, §16][ic]). For this modem the
history is what counts, and a stream of span seven holds 35,840 rows,
the same as today ([IC §7.5][ic]). A loss of duration `D` costs each
word about `D` divided by the span.

**Would cost.** The tolerance is in seconds, not in share of the message:
a loss longer than the span erases whole words. With a span of 32 words
and the tail wrapped into the head, every length from 64 to 130 words
loses a word to a loss of half the airtime ([IC §3.7][ic]) `[derived]`. A finite message runs on for
`S − 1` word periods. If those slots carry power, they take 46 % of the
energy for seven words at a span of seven and about half when the span
equals the message. If they are silent, the airtime nearly doubles
([IC §3.5][ic]) `[derived]`.

**Not known.** How the thinned head and tail interact with a receiver
that ends a message on whole quiet slots.

### 5.4 A sliding layout whose tail is wrapped into its head

**Would give.** A block layout with no extra airtime, in which only the
first `S − 1` frames depend on the length ([IC §3.8][ic]) `[derived]`.
The two properties do not come together. The balance against one
contiguous loss (0.05 to 0.14 dB) holds when the span equals the
message, and then nearly the whole layout depends on the length. With a
shorter span the interior is the same at every length, and a loss of
half the airtime erases a whole word at 64 to 130 words
([IC §3.7][ic]).

**Would cost.** As 5.2, for the head.

**Not known.** Almost everything. The interleaver review did not search
the literature on such layouts, and whether the shared interior helps a
blind receiver is untested.

### 5.5 A code across words

Ten-bit words are single symbols of the field of 1,024 elements, over
which maximum-distance-separable codes exist up to 1,023 symbols
([CT §9.3][ct] C1) `[proven]`. Add `P` parity words to `W` message words.

**Would give.**

- The message from any `W` of the `W + P` words whose positions are known,
  for every pattern of whole-word loss, including a late start and a loss
  longer than any group ([CT §9.3][ct] C1) `[proven]`. No layout of
  independent words can give this.
- Detection of wrong words, and a sign that a message is incomplete: the
  code corrects `e` missing and `t` wrong words when `2t + e ≤ P`.
- Relief from the scattered-loss shortfall for long messages of few-tone
  words. For 16 and 64 words of 96 tones, one to eight parity words gain
  0.3 and 0.8 dB at half lost, and 1.6 and 2.4 dB at three quarters lost
  ([CALC §4.3][calc]) `[derived]`, with word failures taken as
  independent, which is an approximation and not a bound.

**Would cost.**

- Margin. The parity airtime is taken from every word. At rate 1/2 a 3 dB
  margin is gone before any loss ([CALC §3][calc]) `[derived]`.
- Without spreading it is much weaker than spreading the same budget.
  With hard word decisions and a 13 dB budget, the best split guarantees
  60 % of the message energy against the least favourable pattern, where
  even spreading covers 95 %. That pattern is a repeated fade shorter than
  a word ([CT §7.2][ct]) `[derived]`.
- Against a partial attenuation deeper than the words' reduced margin it
  is worse than no code. With 13 dB of margin and an obstruction of
  10 dB every uncoded layout always delivers, where a rate-1/2 code over
  contiguous words delivers 0.505 at the slowest rate of change
  calculated ([CALC §3][calc]) `[derived]`.
- At half lost, for four words every parity word costs more than it
  recovers, and for 64 words of 1,280 tones the gain is 0.06 dB. At
  deeper loss both gain a little: 0.4 dB and 0.2 dB at three quarters
  lost ([CALC §4.3][calc]) `[derived]`.
- Erasure decoding is cheap when the positions and the dimensions are
  known: at most about 750,000 field operations for 130 words
  ([IC §9.3][ic]) `[derived]`. The soft decoding that the last paragraph
  of this section calls for is not costed ([IC §9.4][ic]), and neither
  are trials over unknown dimensions.

**What the precedent says.** In the one system for which both were
compared, DVB-SH, long interleaving with soft decisions did better than
a packet erasure code of the same span and total rate in every pair
given. In five pairs the packet code reached 6.8 to 89.7 % fulfilment
where the long interleaver reached 88.0 to 100 %; the widest gap was
13.3 against 100 %. At walking speed the gap was 62.1 against 88.0 % in
one comparison and 87.6 against 89.3 % in another at equal
carrier-to-noise ratio, and no configuration met the 90 % target
([FS §2.4][fs]) `[standard, simulated]`. These are
simulations on a model channel for S-band at 40° elevation, mostly at
50 km/h, for a framed stream with strong symbols. Whether the result
transfers to tones below the noise is not shown ([FS §11][fs] item 4).

**Not known.** How much a decoder that uses each word's 1,024 scores,
instead of a pass or fail per word, would recover. In principle it
accumulates partial energy across words ([CT §7.2][ct]) `[review
inference]`. No source for such a decoder at these sizes was found, and
the published gains of soft outer decoding are described both as large and
as modest, in a patent summary and an abstract ([IC §9.4][ic]). The code also needs the position of each word
and its own dimensions, which a transmission with no length field supplies
only through its calendar and through hypotheses ([CT §9.3][ct] C5).

### 5.6 Repeat the message, or send parity for as long as airtime allows

**Would give.** What 5.5 gives, with the redundancy chosen at transmit
time. Random combinations of the message words over the field of 1,024
elements fail with probability near 10⁻³ with no extra word and 10⁻⁶ with
one ([CT §9.3][ct] C4), a result the review holds second-hand. The
receiver needs any sufficient subset, not the beginning.

It may also offer a way to learn the length that needs no layout search.
*Derived here; not evaluated.* If each word sits in its own block, the
layout does not depend on the length, and the length might be read from
the words themselves, because the received words satisfy the code's
relations only for some dimensions. Three conditions apply. Codes of the
Reed-Solomon kind on the same positions are nested, so a code word of
one dimension also satisfies the relations of every larger one, and the
check finds the smallest dimension that fits, not a unique one. It needs
more correct words than that dimension. And it needs the position of
each word ([CT §9.3][ct] C4, C5).

**Would cost.** Without a return channel a rateless code is a fixed-rate
code whose rate the transmitter picks ([CT §6.5][ct]). Each copy that is
only partly received is wasted unless the receiver combines copies
([FS §10][fs] 10.4). It has the granularity of whole words, as 5.5.

**What the precedent says.** Most one-way systems read do exactly this:
short self-contained messages repeated at separate times, with no
protection inside one transmission ([FS §1.4][fs] finding 5).

**Not known.** Whether word-level decisions lose too much for it to stand
beside spreading. The calculations say they do when used alone
([CALC §3][calc]).

### 5.7 More and shorter placements per word

Send the same energy as more tones at more separate times: for instance
the looks of one long tone placed separately.

**Would give.** A smaller scattered-loss shortfall. With half the message
lost in a scattered pattern the worst of 64 words is 2.35 dB short at 96
tones per word, 1.15 dB at 320 and 0.54 dB at 1,280
([CALC §4.2][calc]) `[bound]`. A stripe also becomes shorter, so more
losses count as long against a stripe and are shared exactly.

It also keeps enough labels alive at large margins. A 13 dB loss leaves
five tones of a 96-tone word, and the word's nearest rival then shares
two of them at the median; it leaves 64 tones of a 1,280-tone word,
spread over 28 of the 32 labels ([CALC §5.2][calc]) `[derived]`. More
copies of the same 32 labels raise the count of surviving tones but not
the count of different labels. Sending different equations in each copy
would raise both. The repository's earlier research already records
this as an equal-airtime option, "Independent labels in place of
repeated ones", and says of it that "The noisy comparison remains open"
([RC §5.4][rc]) `[documentation]`. Some other waveforms
already draw fresh equations for each round: two-visit wide-offset and
sub-9 kHz words, subdivided rolling words and long words with more than
four copies ([RC §2.2][rc]) `[code]`. It would cost the receiver the
step that adds the copies of a label before the word search.

**Would cost.** Nothing in detection energy if the looks stay the same
length: the combining loss depends on the number of energies added, not on
where they are placed ([CALC §1.3][calc]; [NC §11.4][nc]) `[derived]`. If
the looks are shortened to make more of them, it costs energy: 5.3 dB
from 64 to 1,280 energies per word ([CALC §1.3][calc]). It changes the
waveform: tones switch more often, and timing must be known more finely.

**Not known.** Why each present profile holds its tones as long as it
does, and what shorter holds would do to acquisition, to occupied
bandwidth and to tolerance of timing error. The repository review did not
examine it.

### 5.8 The order inside a stripe

**What is known.**

- Every regular layout tested has gating periods that erase a whole word
  while the message keeps half its energy. The plainest is a gate period
  of two slots against a row-and-column layout. Such patterns were 0.07 to
  0.6 % of the half-on gates sampled ([IC §6.3][ic]) `[derived]`, a finite
  sample and not a proof.
- A pseudo-random order inside each stripe lost no word in about 12,000
  sampled gates per case, with a worst shortfall of 2.1 to 2.4 dB at a
  half-on gate for 128-tone words ([IC §6.3][ic]) `[derived]`. The
  present order is narrower than the ones tested: a cyclic rotation of
  the lanes in each stripe, chosen by a public hash. It has been tried
  against seven gates only ([CALC §2][calc]; [note 85 §12][n85]).
- A fully random layout, with no stripes, is ruled out at large margins or
  few tones per word: 8.1 dB short at 90 % lost for 128 tones and 130
  words ([IC §6.4][ic]) `[derived]`.
- "No fixed placement of `L` copies survives every periodic gate". This
  is about the copies of one symbol, and for many copies "the resonances
  that matter are few" ([IC §5.4][ic]) `[review inference]`. For layouts
  as a whole, "near-perfect balance against all periodic gates is not
  ruled out" ([IC §6.3][ic]).

**Options.** Keep the pseudo-random order; make it keyed, so that no fixed
gate period is bad for every message; or build an order that is balanced
by construction, in which every word takes every position in the stripe
equally often.

**Not known.** Whether a balanced order does better than a pseudo-random
one against real fades, and whether layouts balanced in time and in gate
phase at once exist. The interleaver review names the second as open
([IC §11][ic] item 6), and the calculations name the first as a way out
that was not evaluated ([CALC §4.4][calc]). A random interleaver does
not guarantee full diversity on a block-fading channel, although it
performs well above a word error probability of about 10⁻⁵; that result
is a simulation of coherent binary turbo codes ([IC §6.2][ic]).

### 5.9 A marker lane

Give one lane of every stripe to known, keyed tones.

**Would give.** A way to find timing, frequency and length that does not
need 1,024 candidates per trial, from any fragment of the message.
*Derived here; not evaluated.* Fielded systems do this with reinserted
preambles and distributed headers ([FS §10][fs] 10.8).

**Would cost.** Energy that carries no message: one word's worth in
`W + 1`, which is half the energy of a one-word message and under 2 % of a
64-word one. A piece that must be received is a single point of failure
unless it is spread like the rest ([FS §10][fs] 10.8).

**Not known.** Whether it is compatible with the modem's rule of no
headers or markers. The interleaver review found no source on
synchronisation patterns distributed to survive interruption
([IC §8.5][ic]).

### 5.10 Waveforms that are not striped today

| Waveform | Today ([RC §2.6][rc]) `[code]` | What whole-message tolerance would mean |
|---|---|---|
| Single word | Spread over its own duration by one keyed shuffle | Already one low-rate code over the whole transmission. The energy rule applies inside it. Satellite Auto stretches it toward half a pass |
| Coded MFSK with frequency hopping | Width one | Hopping spreads in frequency. Blockage is the same at every frequency in a narrow channel ([FS §10][fs] 10.9). Spreading in time would have to be added |
| Long-hold HF words | Up to 64 visits inside one word; words not joined | Words of hours. A loss as long as a word is ordinary there (note 50) |
| Below 9 kHz | At most two rounds; a third of a word planned as lost | Tones of thousands of seconds; few separate times per word, so section 5.7 applies with most force |

The single word deserves a remark. **A one-word message already has the
structure the weak-signal modes use to tolerate the largest losses: one
low-rate code word spanning the whole transmission**
([FS §1.4][fs] finding 3). JT65, with a rate of 0.19, is documented to
decode from 10 to 15 s of 46.8 s. That figure is its designer's
statement for signals that are strong while present ([FS §4.2][fs]). The
precedent has limits: "No fielded coded system reviewed here achieves
'loss up to the margin'" ([FS §16][fs] item 13), and "Synchronisation
fails before the code does" ([FS §11][fs] item 2). What multi-word
messages lack is the same property across words.

### 5.11 A longer message

Send the same words over more time, with more copies or longer tones.

**Would give.** More fades inside the message, so that the energy the
message as a whole receives is closer to the average. No layout can
deliver more than the message's own energy. When the path changes slowly
against the message, that is what limits delivery: with half the time
lost, 13 dB of margin and 0.3 obstruction cycles per message, even
spreading delivers 0.705 ([CALC §3][calc]) `[derived]`. For a fading
path with Doppler spread `D`, the average power of a span stays within
3 dB of its long-term mean in 99 % of spans only when the span covers
about `8.4 / D`: 84 s at 0.1 Hz and 14 minutes at 0.01 Hz
([HT §2.3][ht]; [note 50 §2][n50]) `[derived]`, by a gamma approximation
under the Rayleigh model for an equal-weight sum.

**Would cost.** Airtime, and on a satellite the pass is finite. Satellite
Auto already stretches a short message toward half a typical pass
([RC §3.3][rc]) `[code]`.

**Not known.** The fade statistics of the paths in use, which decide how
long is long enough (notes 20 to 50).

## 6. Which loss each option answers

All entries are `[review inference]` from the sections above, in tone
counts and energy. None is a tested behaviour of a receiver. "Limit"
means the limit set by the energy that arrived, to within the whole-tone
deficits of section 5.2. "Full margin" leaves out the rise in threshold
that more layout hypotheses bring ([RC §2.8][rc]; [IC §8.4][ic]).

| Loss | Present, one group | Wider groups (5.1) | Whole-message block (5.2) | Sliding, fixed span (5.3) | Code across words alone (5.5, 5.6) | Block plus a few parity words |
|---|---|---|---|---|---|---|
| One loss, short against a group | Limit | Limit | Limit | Limit if shorter than the span | To word granularity | Limit |
| One loss, a large share of a long message | Words lost | Limit if the message fits a group | Limit | Words lost | Up to the parity share | Limit |
| Loss of the beginning | Not tested for a striped group. Wrong text was seen on an unstriped transmission | As present unless position is known | Limit in energy, if the message is found; position then known | Words lost | Covered if positions are known | Limit in energy, if found |
| Repeated fades shorter than a word, many short tones | Limit in a group | Limit | Limit | Limit | Weak: the least favourable case | Limit |
| Repeated fades shorter than a word, 96 tones of 1.28 s | 0.2 to 1.8 dB worse than words sent one after another | Not calculated | 0.2 to 1.1 dB worse than words sent one after another; against the present groups, from 0.7 dB better to 0.8 dB worse | Not calculated | Weak | Not calculated |
| Loss scattered at the scale of tones | Short by 1 to 5 dB at 96 tones for losses up to 6 dB; by 9.8 dB or without bound at 10 to 13 dB | Same | Same | Same | Not addressed | Better by 0.3 to 2.4 dB for 16 to 64 words |
| A pattern that falls on one word | Word lost | Word lost | Word lost | Word lost | Covered | Covered |
| Uniform attenuation | Full margin | Full margin | Full margin | Full margin less the fill | Margin less the parity share | Margin less a small parity share |
| Loss that looks like the end | Not tested on the air for a striped group. An early close was seen on an unstriped transmission; a simulated loss of a whole group did not close early | As present | Length is a hypothesis | As present | Incomplete message detectable | Both |

## 7. Receiver cost in outline

Figures are from [IC §7.5, §8.4, §9][ic] and [RC §2.8][rc], with the
megabytes of history and the clock slip from [note 85 §6, §7][n85],
which derives them from the repository review's row size and clock rule.
They count operations and rows. They are not measurements of the modem.
The multiples of history hold for 20.48 s words at a 4 ms hop.

| Quantity | Present, width seven | Whole message, 130 words of 20.48 s |
|---|---|---|
| History before the message is found | 35,840 rows of span, 39,967 with its other terms: about 28 to 31 MiB for one workspace term with six frequency windows | 665,600 rows of span, 18.6 times: about 518 MiB by the same scaling |
| Memory after it is found | Not stated | 4 to 9 MB at 128 tones, 43 to 85 MB at 1,280, if 256 positions per tone are kept; an eighth or a quarter of that for 32 or 64 positions |
| Layouts to try | 7 widths | 130, or 84 for text; fewer with a menu; 8,515 or 3,570 pairs with late entry by words |
| Rescoring all words under one layout | — | 170 million additions for these words of 1,280 tones; 17 million for words of four copies |
| Rescoring over every length, charging each the full message | — | 2.2 × 10¹⁰ for 130 lengths and 1.5 × 10¹² for 8,515 pairs, per timing or frequency hypothesis; a tenth of that for four copies |
| Erasure decoding of a code across words, positions known | — | At most 750,000 field operations |
| Timing trials | 25 at 100 ppm for 40 copies of 16 ms tones, summed over seven widths | The slip is 66.6 hops at 100 ppm and 13.3 at 20 ppm, against the 15 hops that the largest present grid of 11 trials covers |
| Listening after the data | Up to nine word periods | Not calculated |

**The spectral work is shared by all layouts. History, timing trials and
the number of layouts grow with span and length.** How these compare in
running time is not known: the sources give "row counts and trial
counts, not timings" ([RC §8][rc]). A longer span is a question of how
many rows are held, how many timing slopes are tried, how many layouts
are formed, and whether those can be moved inside the decode instead of
being repeated around it. That was not examined in this pass.

**The counts of layouts may not have to be multipliers of a decode.**
*Derived here; not evaluated.* The evidence so far points the other way.
The interleaver review calls the dependence on length "the main receiver
cost" ([IC §11][ic] item 5). In the present receiver each width has its
own cursor, address bank, detector rows and clock trials, and its count
of rescorings is therefore a floor ([note 85 §7.3][n85]). And the
decision threshold rises with the number of hypotheses whatever
arithmetic they share ([IC §8.4][ic]; [RC §2.8][rc]). Against that: the
upper bound in [IC §8.4][ic] charges each layout a full rescoring of the
longest message, which repeats work the layouts share. A layout only
decides which stored energies are added for each word. Layouts built to
nest, so that the stripes of a shorter message are a subset of a longer
one's, could share partial sums as well. The modem's specification asks for
redundant computation to be removed "through reuse or equivalent
algorithms", and for every configured hypothesis to be kept
([specification][spec], "How work is rebalanced"). Whether message
length, timing slope and layout can be searched as one transform or
dense product across energies gathered once, as frequency and drift
are, is the first question to settle before any option here is costed.

## 8. What would have to be found out first

In order of cost, cheapest first. Each is a check, not a development
step.

1. **Does the real scorer follow the energy rule?** Apply several loss
   patterns of equal total energy to one word in the native simulator and
   compare with uniform attenuation. Every option above rests on this.
   No noisy result exists for the present coded waveforms under a long
   erasure ([RC §5.9][rc]). Two known departures should be in the test.
   Plain summation "has no protection" against a strong unrelated
   signal ([NC §6.3, §11.6][nc]), and other signals were found in 6 to
   20 % of slots at one receiver on 26 December ([MEAS §2.5][meas]). And
   a loss inside one coherent look costs twice its decibels
   ([CALC §1.2][calc]).
2. **Does the receiver recover a striped group that it joined late?**
3. **What did real fades do to the modem's own signal?** Read the energy
   at each tone's own position from the archived recordings with the keyed
   schedule ([MEAS §7][meas]), and repeat on later passes.
4. **What does the complete multi-width receiver cost at its widest
   history today**, on the reference processors?
5. **How does that cost grow with span**, and how much of it is history,
   how much timing trials and how much layouts?
6. **How large is the scattered-loss shortfall with the real rotation**
   and the real code, for the long-tone satellite profiles? And how much
   does the nearest wrong word gain when few labels survive
   ([CALC §5][calc])? Both can be counted exactly for a given key, as
   the earlier identifiability work did for its codebooks.
7. **What does a decoder that uses word scores gain from a few parity
   words**, for ten-bit words at the modem's sizes?

## 9. Where something better may be found

None of these was examined beyond what is said.

- **One code over the whole message, decoded from tone energies.** The
  fielded evidence points here ([FS §11][fs] item 2), and theory proves
  that a single code can be reliable on every pattern that leaves enough
  capacity, as the code length grows without limit, for a coherent
  receiver that knows the gains ([CT §9.1][ct] A2). No noncoherent counterpart of that theorem was found
  ([CT §9.5][ct]). The obstacle is decoding: 1,024 candidates per word
  become `1,024^W` for `W` words unless the code has structure.
- **Soft decoding of a code across words**, between a pass or fail per
  word and a full search (5.5).
- **Layouts balanced in time and in gate phase at once**, and nested
  placements near the theoretical constants, which the review recalls
  and did not verify ([IC §5.4, §11][ic] item 6).
- **A layout with an early part.** DVB-SH sends part of each code word
  undelayed so that a receiver can start quickly, at a cost of up to 4 dB
  there ([FS §10][fs] 10.1). A message with a short-span part for finding
  and a long-span part for tolerance was not examined.
- **Timing slopes and lengths as transforms inside the decode**, instead
  of repeated searches around it.
- **Position from the keyed address** that each word already carries
  ([IC §8.4][ic]).
- **Several receivers, or the next pass.** Combining sites does not help a
  loss on the uplink or at the satellite, which is what the common dip of
  26 December suggests ([MEAS §2.3][meas]). Repeating on a later pass is
  what most one-way systems rely on.

## 10. What this note does not establish

- **That any option works.** Every figure counts tones or energy, uses a
  hard threshold, or comes from another system. None is a decoding
  probability of this modem.
- **That any option fits the receiver's computational ceiling.** Costs
  are operation and row counts. Section 8 lists the measurements needed.
- **That the list is complete.** It reflects what four reviews found in
  one pass, each with a limited number of searches and many sources read
  only in abstract (see their closing sections).
- **A choice.** For losses as long as a word or longer, the evidence
  favours the message as the unit over which a word's energy is shared
  ([RC §6][rc]; [IC §11][ic]; [CT §9.3][ct] C6). For words of few long
  tones under repeated shorter fades, the calculations point the other
  way (section 5.2). The evidence does not say which arrangement pays
  the receiver's price best, or how the two kinds of loss should be
  weighed.
- **Compatibility** with the modem's rules on headers, public geometry and
  physical completion. Several options touch them.

[n10]: 10-the-requirement-and-the-present-structure.md
[spec]: ../../../_appraisal/matrixModem-FSK.md
[n50]: 50-hf-lf-and-terrestrial-paths.md
[n70]: 70-what-theory-supports.md
[ht]: reviews/review-hf-lf-and-terrestrial-path-interruption-time-structure.md
[audit]: reviews/audit-notes-10-60-90.md
[n85]: 85-interleaver-constructions-and-receiver-cost.md
[ct]: reviews/review-coding-theory-erasure-outage-and-margin.md
[nc]: reviews/review-noncoherent-mfsk-partial-loss-and-combining.md
[ic]: reviews/review-interleaver-constructions-and-receiver-computation.md
[fs]: reviews/review-fielded-systems-interleaving-and-interruption-practice.md
[rc]: reviews/review-repository-interleaving-and-field-evidence.md
[calc]: calc/README.md
[meas]: measurements/rs44-20261226-fade-record/README.md

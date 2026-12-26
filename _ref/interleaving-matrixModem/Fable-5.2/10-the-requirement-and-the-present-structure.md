# The requirement, and what the present structure does

26 December 2026 · research note · source state: branch `main`, commit
`9896a34f`

The operator's requirement can be written as a test: **with a margin of
`M` dB, a message must be received whenever at least `10^(−M/10)` of its
transmitted energy arrives, whatever the pattern of the loss.** For the
kind of detector the modem uses, that test can be met for one word, on
stated conditions `[derived]`. One of them bites at large margins: the
handful of tones that a 13 dB loss leaves of a few-tone word identifies
it less well, and for a word with one copy of each label often not at
all. Meeting the test for a message needs every word to receive the same
share of what arrives.

**The present structure does that only inside one group of at most seven
adjacent words, only for fixed-frequency coded MFSK, and only for losses
that are long against a few tones.** Beyond one group the tolerance falls
with message length: with 13 dB of margin a 16-word message tolerates a
single loss of 24 % of its duration and a 64-word message 6 %, where the
requirement asks for 95 % `[derived]`. Margin is budgeted per word against
one design gap per relay. No rule that ties it to a share of the message
was found. There is no code across words, so a lost word is never rebuilt.

**In both RS-44 transmissions that were received, some words were
starved while their neighbours had energy to spare** `[measured]`. That
is the kind of failure the requirement is meant to prevent `[review
inference]`. On 26 December a late start, a frequency search that missed
and a receiver that changed band also took part. Neither transmission
used the present striping, and no transmission ever has.

This note states the requirement, shows why it is reachable, and sets the
present structure against it. It proposes nothing. Options are in
[note 90](90-possible-implementations.md).

## 1. How to read this note

**Labels.** `[code]` is source text. `[documentation]` is repository
prose. `[measured]` is a recording or a replay of one. `[simulated]` is a
synthetic test. `[derived]` is arithmetic from a stated model, reproduced
by a program in this directory. `[proven]` and `[bound]` are mathematical
results. `[review inference]` is a reading that can be wrong.

**Sources.** RC is the [repository review][rc]. CALC is the
[calculations][calc]. MEAS is the [fade record][meas] measured in this
pass. Section numbers follow each abbreviation.

**Terms**, each used in one sense:

| Term | Meaning |
|---|---|
| Word | Ten message bits, coded and sent as one unit. The receiver scores all 1,024 values |
| Tone | One transmitted placement: one frequency held for one tone duration |
| Label | One of a word's 32 coded symbols: a few keyed XOR equations of the ten bits, sent as the frequency position of one tone |
| Copy | One repetition of a word's 32 labels. A word of `L` copies has `32 L` tones |
| Look | One short energy measurement inside a tone. A tone may hold 1 to 160 looks |
| Width | The number of adjacent words whose tones are striped together. The code calls it depth |
| Group | One such set of words |
| Stripe | A run of `width` consecutive tone slots holding one tone of each word of the group |
| Lane | One word's place in the stripes of its group |
| Span | The duration of a group: width times the word duration |
| Margin | Energy available beyond what the receiver needs, in dB. The planner calls the requested part reserve |
| Retained share | The fraction of a word's or a message's energy that arrived |
| Shortfall | Margin less the loss actually tolerated, in dB |
| Coded MFSK | The waveform family in which each tone carries one label by its frequency position. The hopping profile also moves its radio frequency from dwell to dwell |
| Relay | A satellite transponder that repeats the signal |
| Calendar | One public schedule of word timing and waveform that a receiver searches. Auto is the planner's automatic choice |
| Replay | A recording run through the receiver afterwards. The stock search is the receiver's default frequency search |
| Cursor, address bank, clock-slope trial, admission cutoff | Parts of the blind search: the receiver's position in one layout hypothesis, its table of expected tone positions, one trial value of sample-clock error, and the score a candidate must exceed |

## 2. The requirement

### 2.1 In the operator's words

> Preferably, the operator should be able to choose a margin in decibels,
> and interleaving should do the remainder to ensure that no matter how
> some decibels are attenuated or otherwise lost, the message gets through
> as long as the overall signal is not lost more than the margin set in
> decibels allowed for. If there was 3dB margins beyond the SNR otherwise
> achieve, preferably, losing any half of the message should still be
> enough for reception.

> At the very least, very nearly the margin expressed in decibels should
> be achieved in interruption tolerance.

> There is no situation in which less than complete interruption tolerance
> across a transmitted message is acceptable rather than at best a terrible
> necessary extremely unfortunate compromise.

The same request names a second objective beside the first: the structure
must "maximize tolerance for interruption and maximize computational
ceiling". The repository's standing rule makes the receiver's computational
ceiling the first design objective in automatic mode. The request does
not say how the two are to be weighed against each other. This note
treats both as required.

### 2.2 As a test

1. **Energy criterion.** With margin `M` dB the message is received
   whenever the energy that arrives, summed over the whole transmitted
   message, is at least `10^(−M/10)` of what was sent.
2. **Any pattern.** The loss may be one long interval at the start, in the
   middle or at the end; many short ones; a periodic gate; a partial
   attenuation of some or all of the message; or a mixture.
3. **Whole message.** The criterion holds for every message length and
   every waveform. Any case where it does not is a named compromise with a
   stated shortfall.
4. **Very nearly.** A design is judged by its shortfall in dB, for each
   kind of pattern and each message length. The target is zero. The
   operator allows "very nearly the margin" "at the very least", and
   calls anything less than complete tolerance "at best a terrible
   necessary extremely unfortunate compromise". This note reads that as
   follows: a small shortfall is a compromise to be stated, and an
   unbounded one fails the test.
5. **Receiver cost.** The receiver's work and memory are stated for every
   option, and the ceiling is not lowered without need.

| Margin `M` | Share that must arrive | Share that may be lost |
|---:|---:|---:|
| 1 dB | 79.4 % | 20.6 % |
| 3 dB | 50.1 % | 49.9 % |
| 6 dB | 25.1 % | 74.9 % |
| 10 dB | 10.0 % | 90.0 % |
| 13 dB | 5.0 % | 95.0 % |
| 20 dB | 1.0 % | 99.0 % |

### 2.3 Two strengths of "any pattern"

The phrase can be read in two ways, and they need different machinery.

- **Any pattern that does not depend on the layout.** Terrain, buildings,
  foliage, a tumbling satellite and a walking operator know nothing of
  where each word's tones were placed. This is the natural reading and the
  one the physical evidence supports.
- **Any pattern at all**, including one that removes exactly the slots of
  one word. Such a pattern takes only `1/W` of a `W`-word message and
  destroys one word. No arrangement of tones prevents it. Only a code in
  which other words carry information about the lost one does
  ([CALC §4.4][calc]) `[derived]`.

A periodic loss sits between the two. It does not know the layout, but a
regular layout can fall into step with it. Table E of the calculations
shows an unmixed round-robin layout losing every tone of one word when the
gate period equals the stripe period ([CALC §2][calc]) `[derived]`.

### 2.4 What the test leaves out

- A loss of everything, or of more than the margin covers.
- Noise or another signal that arrives during the loss. The energy
  criterion counts only what was lost.
- Whether the receiver can find the message from the part it heard, and
  whether it can tell a lost ending from the end. This note treats them
  as separate requirements. Both failed on the air (section 8).

Leaving these out narrows the request. The operator's words are that
"the message gets through", which excludes neither finding the message
nor closing it correctly. The test above is the part of the request
that a layout can answer.

## 3. Why the target is reachable for one word

### 3.1 The energy rule `[derived]`

Take a receiver that measures an energy at each of a word's tones and adds
them with equal weight, knowing nothing about which were lost. Its
statistic for the true word depends on the loss pattern only through the
total energy that arrived. A wrong word reads noise and does not depend on
the pattern at all. So a margin of `M` dB covers every pattern that leaves
at least `10^(−M/10)` of the word's energy: any half for 3 dB, any 95 % for
13 dB ([CALC §1.1][calc]).

A direct simulation agrees. Seven loss patterns with the same total
energy, from "every tone equal" to "seven eighths lost", gave failure
rates of 0.0496 to 0.0503 against a calculated 0.0502 for words of 64
tones, and 0.0477 to 0.0499 against 0.0503 for words of 320 tones, where
two standard errors are 0.002 ([CALC §1.3][calc]). The simulation uses a
random codebook and known timing, not the modem's label code.

Six conditions are needed, and each is a place where the real receiver
can differ ([CALC §1.2][calc]):

1. The loss is constant over each interval the receiver integrates
   coherently. A loss covering half of one coherent interval costs 6.02 dB
   of it, not 3.01 dB. On the coded MFSK profiles read, that interval is
   one look of 16 ms, or 32 ms at 31.25 Hz spacing, and a tone of 1.28 s
   is 40 looks, so a fade inside such a tone removes whole looks and
   costs its share (RC §2.3). Where a branch of the receiver integrates
   coherently for longer, the doubled cost applies over that longer
   interval. The coherent length of the profile below 9 kHz was not
   read in this pass.
2. A lost interval contains only the ordinary noise.
3. The receiver adds raw energies with equal weight. The real scorer
   normalises and limits its energies.
4. Timing, frequency and drift are known.
5. The noise level is the same at every tone and is known.
6. The surviving tones still tell the words apart. A wrong word agrees
   with the true word on some of the 32 labels, and only the energy in
   the labels where they differ separates them. This is small while many
   labels survive and large when few do ([CALC §5][calc]).

**The sixth condition limits the target at large margins for words of
few tones.** A 13 dB loss leaves five of a 96-tone word's tones. The
calculation draws label equations at random in the way the code draws
them for 32 tone positions, and takes the survivors as a random subset
at full strength. The nearest wrong word then shares two of the five at
the median, so 2.2 dB of the surviving energy does not work against it,
1.5 dB more than with nothing lost. In one case in ten it is 4.0 dB. In
about four cases in ten thousand a wrong word agrees on all five, which
no signal power resolves. A word sent with one copy of each label cannot
lose 95 % of its tones: the two tones left are ambiguous in 69 % of
draws at 32 positions and 21 % at 64. With 1,280 tones per word the
effect is under 0.3 dB. At a 3 dB loss it is at most 0.5 dB at every
size ([CALC §5.2][calc]) `[derived]`. These are figures of geometry for
random draws, not failure rates and not one key's code.

Two further results bear on "very nearly".

- **The threshold is a cliff a few decibels wide.** From a failure rate of
  one half to one in a thousand takes 2.2 to 2.9 dB. A word 1 dB short of
  its requirement fails 3 to 6 % of the time and 3 dB short 59 to 78 %
  ([CALC §1.3][calc]). A shortfall of 1 dB is therefore not harmless.
- **Knowing which tones were lost is worth more than the rule.** A receiver
  that sums only the surviving tones pays 1.67 to 2.02 dB for losing half,
  not 3.01 dB, and 5.77 to 7.19 dB for losing nine tenths, not 10 dB
  ([CALC §1.3][calc]). The energy rule is the performance with no
  knowledge of the loss. Whether a receiver can learn which tones were
  lost when each is below the noise is a separate question.

### 3.2 What the rule asks of a layout

The rule holds per word. A message survives when its worst word keeps
enough energy. So the layout must give every word the same share of
whatever arrives. How well a layout can do that depends on the length of
the loss against four scales of the layout ([CALC §2, §4][calc])
`[derived]`:

| Loss length | Effect on an evenly striped group |
|---|---|
| Much shorter than a tone | Every tone is attenuated alike. No word is favoured |
| Between a tone and a stripe | Falls on single tones of whichever words hold those slots. The worst word can be well below its share when a word has few tones |
| Between a stripe and the group span | Removes whole stripes. Every word of the group loses the same share, to within a tone or two |
| Longer than the group span | Removes every tone of every word in the group |

The second row has a price that energy does not show. With 96 tones per
word and half the message lost in a scattered pattern, the worst of four
words is 1.9 dB short of its share with probability 10⁻³; with 1,280 tones
per word and 64 words it is 0.54 dB short ([CALC §4.2][calc]) `[bound]`.
What counts is the number of separate times at which a word is sent.

## 4. The present structure

All of this section is from [RC §2][rc], which quotes the source.

### 4.1 Inside one word `[code]`

A word is 32 labels, each a keyed set of XOR equations of the ten payload
bits, sent `L` times. A label has five equations at 32 tone positions and
six at 64 on the compact coded waveforms, and eight on the standard
waveform. The copies of a label carry the same equations. For coded MFSK
the `32 L` tone slots are in one keyed shuffle. Copies of one label have
no guaranteed separation `[review inference]`.
Round structure exists only for the hopping profile, the two-visit word
below 9 kHz and long-hold words with several copies (RC §2.2).

### 4.2 Across words `[code]`

Only fixed-frequency coded MFSK is striped across words. The width is the
smallest of three limits (RC §2.3):

- a lane cap of seven. Words of one or two looks get the copy count held
  between four and seven, and ten-look words with 25 or more copies get
  four;
- a cap on rounds per group, 280 or 200 divided by the copy count;
- a history budget divided by the word length. The budget is 143.36 s,
  286.72 s or 573.44 s below ten looks per tone, and at most 1,024 s from
  ten looks.

The width that results is two to seven by profile: 12 copies of 1.28 s
tones give two. A message is cut into groups of that width from the
front. The last two
groups are balanced: eight words become 4 + 4 and sixteen become 7 + 4 + 5
(RC §2.4). Only the sender knows the word count.

Inside a group each stripe of `width` slots holds one tone of each word,
and the order within the stripe is rotated by a public hash of the stripe
number. Each word also visits its 32 positions in a different public order,
which exists to stop a blind search locking one word onto another's lane
(RC §2.5). A word's tones never leave its group.

The order across words is therefore public and fixed. Only the order
inside a word is keyed. For a natural loss this does not matter, because
the loss does not depend on the order whether or not the order is
secret. A loss placed by someone who knows the order can fall on one
word's slots, which is the second meaning of "any half" in section 2.2.

### 4.3 What is not striped `[code]`

Width is one, so each word occupies its own contiguous time, for (RC §2.6,
§6):

- a single-word message;
- coded MFSK with frequency hopping;
- every waveform that is not coded MFSK: long-hold HF words, the profile
  below 9 kHz and the two-tone hopping profile. These spread only inside
  one word, by up to 64 visits, or two rounds below 9 kHz;
- any word longer than half its history budget: above 71.68 s with 16 ms
  one-look tones, above 143.36 s with two or four looks at 62.5 Hz
  spacing, above about 512 s with ten looks or more;
- a group that contains an explicit quiet transmit slot.

### 4.4 What does not exist `[code]`

There is no code across words, no word index, no length and no start
marker. Each word is decoded alone and the text decoder accepts any
contiguous run of words (RC §2.9). The end of a message is inferred from
scored quiet slots, five on satellite calendars.

### 4.5 The specification asks for more `[documentation]`

The specification already requires, for a message of several words, to
"distribute copies of the entire payload or outer-code redundancy across
the configured interval", a declared lost fraction with the longest bursts
to survive, and for intermittent contacts recovery "from every allowed
window". It asks further (RC §2.10):

- to "balance a keyed, aperiodic placement across the span". The present
  placement across words is public and fixed, and its span is one group;
- for more than a shuffle: "A random shuffle or an average lost fraction
  alone gives no recovery guarantee";
- to "Establish that each required surviving footprint distinguishes all
  words, by a bound or a count". This is the specification's form of the
  sixth condition of section 3.1. Exact counts exist only for an older
  geometry of 16 positions (RC §5.1);
- that a receiver which joins late "Report the recovered segment and any
  missing coverage".

None of that was found in the source read.

## 5. What the present structure tolerates

### 5.1 One contiguous loss `[derived]`

The largest single loss, as a share of the message, for which every word
keeps `10^(−M/10)` of its tones. Present rule at width seven, 96 tones per
word (RC §2.7; [CALC §2][calc] Table C):

| Words | Groups | 3 dB | 6 dB | 10 dB | 13 dB |
|---:|---|---:|---:|---:|---:|
| 1 to 7 | one | 0.48 to 0.49 | 0.73 to 0.74 | 0.89 to 0.90 | 0.94 to 0.95 |
| 8 | 4 + 4 | 0.24 | 0.37 | 0.44 | 0.47 |
| 16 | 7 + 4 + 5 | 0.12 | 0.18 | 0.22 | 0.24 |
| 28 | 7 + 7 + 7 + 7 | 0.12 | 0.18 | 0.22 | 0.24 |
| 64 | ten groups | 0.03 | 0.05 | 0.06 | 0.06 |
| 84 | twelve groups | 0.04 | 0.06 | 0.07 | 0.08 |
| Requirement | | 0.50 | 0.75 | 0.90 | 0.95 |

**Inside one group the present placement is within about 0.02 of the
requirement.** Beyond one group the figure is the shortest group's share
of the message times that. A loss of a quarter of a 16-word message, or a
tenth of a 64-word one, leaves some word with no tones, and then no margin
is enough. A model layout that stripes over the whole message keeps 0.48
at 3 dB and 0.94 at 13 dB for every length from 2 to 128 words
([CALC §2][calc]).

### 5.2 Random obstruction `[derived]`

A two-state path, clear or fully blocked, with exponential durations, and
a hard energy threshold per word ([CALC §3][calc]). Probability that a
48-word message arrives whole with 13 dB of margin and half the time lost:

| Changes of state per message | Contiguous words | Present groups of seven | Striped over the message |
|---|---:|---:|---:|
| 3 cycles | 0.004 | 0.230 | 0.994 |
| 10 cycles | 0.000 | 0.691 | 1.000 |

The whole-message column equals the limit set by the message's own
energy by construction: this model spreads a word perfectly evenly in
continuous time. Where tones are counted, even striping falls a little
short of the limit: by 0.1 to 0.8 dB for one contiguous loss
([CALC §2][calc] Table B), and by more for few-tone words under repeated
fades (section 5.3). When the obstruction is slow against the message,
nothing helps but margin and time: at 0.3 cycles per message the
whole-message model delivers 0.705.

### 5.3 Scattered loss `[bound]`

Section 3.2 gave the figures. The bound is for an order drawn
independently for each stripe. The present rotation is a public hash
that picks one of `width` cyclic shifts, and the bound is assumed to
carry over to it. That was not tested. The flown 26 December waveform
had 96 tones per word.

**For words of few, long tones, striping costs something against
repeated fades shorter than a word** ([CALC §2][calc] Table E)
`[derived]`. A word sent on its own is long against such a fade and
samples it evenly. A striped word meets it at scattered single tones.
Margin the worst word needs, in dB, with 96 tones of 1.28 s, at the
worst phase of the gate, over 4, 16 and 64 words:

| Gate | Average loss | Unstriped | Present groups of seven | Whole-message model |
|---|---:|---:|---:|---:|
| 40 s on, 20 s off | 1.76 | 2.04 | 2.26 to 2.34 | 2.26 to 3.10 |
| 7 s on, 3 s off | 1.55 | 2.66 | 3.49 to 3.80 | 3.49 to 3.80 |
| Period 5.12 s, half off | 3.01 | 6.02 | 7.04 to 7.78 | 7.04 |
| Period 20.48 s, half off | 3.01 | 3.59 | 4.26 to 4.38 | 4.26 to 4.38 |

- The present groups need 0.2 to 1.8 dB more than unstriped words in
  these four cases, and the whole-message model 0.2 to 1.1 dB more.
- Between the two striped layouts it goes either way. The whole-message
  model needs up to 0.8 dB more than the groups in the first case, up
  to 0.7 dB less in the third, and the same in the fourth.
- With 1,280 tones of 16 ms the three are within 0.2 dB in the three
  gates calculated.
- A round robin with no mixing matches the unstriped word in the first
  case and loses a whole word in the last two. That is the resonance of
  section 2.3.
- Striping wins against a loss as long as a word, which takes an
  unstriped word whole (section 5.1). The two kinds of loss pull a
  few-tone word in opposite directions.

### 5.4 Where tolerance is less than whole-message

The repository review lists sixteen situations (RC §6). Grouped:

1. **More groups than one.** Any message longer than the width.
2. **Balanced tail groups.** Some words span four word periods although
   the profile allows seven. A single trailing word at width two.
3. **Width one by rule.** Section 4.3.
4. **Loss of a whole group.** Nothing rebuilds it.
5. **Loss of the start before capture begins.** Section 8.2.
6. **Loss that imitates the end.** Enough consecutive lost words look like
   quiet slots. Section 8.1.
7. **A capture discontinuity.** The receiver resets its lock.
8. **A sender and receiver built with different rules.** The width is part
   of the wire order.

## 6. How margin and interruption are budgeted today

From [RC §3][rc]. The rules quoted are `[code]`. That no further rule
exists is a `[review inference]` from the parts of the planner that were
read.

- **Margin is a uniform level allowance per word.** The planner rejects a
  candidate whose margin is below the requested reserve. Nothing was
  found that converts the reserve into a tolerated loss of time.
- **Interruption is one design gap per word.** RS-44 is given one 10 s
  fade per word, AO-73 one 1 s gap, TO-108 a cycle of 2 s on in 7 s with
  at least eight cycles per word. The source calls these "single-event
  engineering cases, not guaranteed fade durations".
- **The charge for a retained share `f` is `−10 log10 f` plus a small
  saturation term**, with lost tones still counted as noise. That is the
  energy rule of section 3, applied to one word.
- **The only rule that turns margin into a lost fraction grants a third of
  the surplus**, `(1 − 10^(−M/10)) / 3`: 0.166 at 3 dB and 0.317 at 13 dB,
  against 0.499 and 0.950. It is used for the plan below 9 kHz and in test
  suites, and it never exceeds a third of one word.
- **The planner has no input for message length in its interruption
  charge.** The group split is decided at transmit time from the sender's
  word count.
- **Three measures do act on the message as a whole** (RC §3.2, §3.3,
  §3.5). On satellite paths Auto stretches the message toward half a
  typical pass, giving as its reason that "One deep fade can erase a
  short message even if the interleaver spreads every word perfectly".
  Among candidates within 10 % of the shortest airtime the planner
  prefers a striped one. For a gated relay it takes the worst phase of
  the gate over every width and lane.

The evidence behind the design gaps is thin, and the repository says so:
one operator account for RS-44, with no measured period or distribution
(RC §3.3). The recorded RS-44 fade of 24 December lasted about 41 s
against the 10 s allowance.

## 7. What the receiver pays for the present width

From [RC §2.8][rc]. Any wider structure starts from these costs.

| Cost | Present form `[code]` | Example `[derived]` |
|---|---|---|
| Layout hypotheses | One cursor and one address bank per width from 1 to the maximum | Seven at width seven |
| Clock-slope trials | Summed over widths | 25 trials at 100 ppm for 40 copies of 16 ms tones |
| Spectral history | As long as the widest group | 39,967 to 130,180 rows |
| Admission cutoff | Raised for the number of trials. On satellite calendars the squared threshold also rises by `2 ln 7` for seven public profiles | Not worked out in decibels |
| Energy requirement | "Stronger interleaving has a cost" `[documentation]`. The record does not say by what mechanism | One preset went from 28 to 30 copies, and one indoor-loss case no longer qualified |
| Listening after the data | Up to nine word periods before a satellite message can close | 1,105.92 s for the 26 December waveform at width seven, against 614.4 s unstriped |

A stress case at an earlier, wider history ran at 1.484 receiver seconds
per input second on the reference laptop processor, and the present row
budget appears to have been set to bring it under one `[review
inference]`. A later run of that case kept up, at 0.772 mean and 0.965
worst. The repository says of the stress-case figures that they are
from earlier wire and receiver layouts and that none qualifies the
present receiver's full multi-width search. Its main throughput table
is for an earlier receiver of two layouts and predates the seven-width
one. A blind search of seven calendars averaged 0.583, between 0.477
and 0.716, with other jobs running; the record states no limit on what
that figure covers. No current measurement of the complete multi-width
receiver at its widest history was found (RC §2.8).

## 8. Field evidence

### 8.1 24 December 2026, RS-44 `[measured]`

Seven 20.48 s words in contiguous order. For each word the archived
record gives a ratio: the energy on the expected tones against the
energy on the other 31 frequencies, less one. It is a signal-to-noise
figure from a statistic that knows the message, not a share of the
transmitted energy, and a value of one is not full strength. The seven
values were 0.80, 1.41, 0.89, 0.05, 0.15, 0.35 and 0.01: about 61 s
strong, 41 s of deep loss, 20 s partial and 20 s of deep loss. The
record warns that the values for words 4 and 7 may be noise, so those
two are upper bounds. No clear-path level exists for that pass. The
replay decoded words 1 to 3, took the faded words for quiet, closed, and
rendered `AB`. Word 6 was recovered only by a separate restart
(RC §4.1).

Striped over all seven words, each would have received the mean ratio,
0.52. That is 1.8 dB below word 1, 4.3 dB below the best word and 3.0 dB
below the mean of the three strong words `[derived]`. A simulation
fitted to the recording recovers all seven words in the present layout
`[simulated]` (RC §4.3). It sets intervals 4 and 7 to zero, uses a
synthetic transmission and runs two noise seeds. The recording cannot
say whether a real receiver would have decoded at 0.52: word 6, 1.8 dB
below that mean, decoded only on a restart (RC §4.4).

### 8.2 26 December 2026, RS-44 `[measured]`

Four 122.88 s words of 96 tones, sent unstriped ("interleave 1"). That
the field build still used the rule of the day before is a `[review
inference]` (RC §2.6, §11). Both useful recordings began 48.7 s into the
first word.

- New Mexico recovered all four words, the first from 57 of its 96
  placements and only when the missing lead-in was represented as
  silence. Its recovery needed interference attenuation, and its
  receiver changed band before the message could complete.
- New York recovered words 2 to 4, closed normally and rendered `bdpi`
  for `ab3pi`.
- No site decoded anything with the stock frequency search (RC §4.1).

The fade record measured in this pass adds the energy each word received
([MEAS §2.6][meas]):

| Site | Word 1 | Word 2 | Word 3 | Word 4 |
|---|---:|---:|---:|---:|
| New Mexico, summed Es/N0 | 34.4 dB (57 of 96 slots) | 40.6 dB | 40.2 dB | 35.0 to 35.3 dB |
| New York, summed Es/N0 | 12.8 to 29.7 dB (57 of 96 slots) | 34.4 to 35.3 dB | 37.2 to 37.6 dB | 29.7 to 33.2 dB |

The ranges are bounds from a blind tracker `[measured, with a derived
scale]`. The lower figure counts only the slots where a tone was found,
and the upper adds the other slots at the 14 dB detection floor. Levels
are relative to each recording's own noise after gain control, and weak
New Mexico tones may be other signals ([MEAS §2.5, §2.6, §6][meas]).

New Mexico's four words differed by up to 6.2 dB, and New York's three
admitted words by about 4 to 8 dB. Shared evenly, New York's received
energy comes to 33.5 to 34.8 dB per word, at or above its weakest
decoded word `[derived]`. The measurement supports
the direction of the requirement for one real pass. It does not show that
such a receiver would have decoded all four words ([MEAS §2.6][meas]).

The losses on that pass were slow: a site with nothing for the first 73 s
it recorded, a dip of about a minute seen at both sites, and several dB of
change between words. The better receiver showed no deep fade lasting one
or two tones ([MEAS §2][meas]).

### 8.3 Other records

- **23 December 2026, two earlier attempts** `[measured]`. On RS-44 no
  transmission was confirmed. Through JO-97 a transmission occurred and
  no word was decoded at either receiver. The review does not count them
  as interruption evidence, because the transmitted state or the
  received level is unknown (RC §4.1, §4.4).
- **23 December 2026, other stations through RS-44** `[measured]`. A
  table of FT4 signal reports covers 77 slots of 7.5 s. One station fell
  by about 10 dB for 30 s or more, twice in three minutes, while another
  through the same transponder did not. The review reads that as a loss
  on that station's own path `[review inference]` (RC §4.2).

### 8.4 What the two transmissions have in common `[review inference]`

- Energy that arrived was not shared between words.
- A lost beginning or a faded middle produced well-formed wrong text, with
  no sign to the reader that anything was missing.
- The present striping was used in neither. All evidence for it is
  synthetic, mostly with a known opening (RC §4.3).

## 9. Where the present structure stands against the test

| Test item (section 2.2) | Present structure |
|---|---|
| Energy criterion | Applied per word in the planner, for one design gap. Not applied to the message |
| Any pattern | One contiguous loss inside one group is covered to within about 0.02 of the share. Periodic gates are checked for TO-108. Scattered loss is limited by tones per word, and for few-tone words striping costs 0.2 to 1.8 dB against repeated fades shorter than a word (section 5.3) |
| Whole message | Up to the profile's width, two to seven words, of fixed-frequency coded MFSK whose word fits the history budget. Not for longer messages, hopping, long holds, the profile below 9 kHz or single words |
| Very nearly | Shortfall near zero inside one group for a contiguous loss, by energy. Unbounded outside it: a word can be left with nothing. At large margins a word of few tones is further limited by how many of its labels survive (section 3.1, sixth condition) |
| Receiver cost | Stated for width seven. Not measured for the complete multi-width receiver |

## 10. What this note does not establish

- **That the real receiver follows the energy rule.** Its scorer
  normalises and limits energies and searches timing, frequency, drift and
  several widths. The rule is exact for plain energy summation only.
- **That any wider structure can be acquired.** No calculation or test
  here covers finding a message from a fragment, or joining a striped
  group after its opening.
- **Decoding probabilities.** The tables of section 5 count tones or use a
  hard threshold.
- **How often real losses of each length occur.** The other notes of this
  directory gather that evidence.
- **The whole source.** The repository review read the parts of the
  source that it cites. The modem and planner sources were read in line
  ranges. Parts of the specification, some result files of 26 December
  and one replay test were not opened (RC §9).

## 11. Open questions

1. How far does the real scorer depart from the energy rule when half or
   nine tenths of a word's tones are lost? No noisy result exists for the
   present 32- and 64-position coded waveforms under a long contiguous
   erasure (RC §5.9).
2. Does the receiver recover a striped group whose opening precedes its
   capture? Nothing read tests it (RC §6 item 14).
3. What does the complete multi-width receiver cost at its widest history
   on the reference processors?
4. What do the planner's Auto choices give today for each relay and word
   count? The planner was not run in this pass.
5. Why was the specification's whole-payload spreading set aside, and was
   the earlier recommendation to keep a word's looks inside its own slot
   weighed against striping? No record of either decision was found
   (RC §11 items 7 and 8).

[rc]: reviews/review-repository-interleaving-and-field-evidence.md
[calc]: calc/README.md
[meas]: measurements/rs44-20261226-fade-record/README.md

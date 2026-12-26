# Theoretical calculations: interruption, retained energy and layout

26 December 2026 · five standalone programs with their outputs · theoretical
only: idealised models, no modem code, nothing measured on the air

These calculations are research material. They bound what an interleaving
layout can and cannot do, and they are the reference a later simulation or
implementation should be checked against. Every figure here is `[derived]`
from the stated model. None is a decoding probability of the real receiver.

| Program | Question | Output |
| --- | --- | --- |
| [`word_energy_rule.cpp`](word_energy_rule.cpp) | For a receiver that sums tone energies over one word, does it matter which tones were lost? | [`word_energy_rule.out.txt`](word_energy_rule.out.txt) |
| [`layout_retained_energy.cpp`](layout_retained_energy.cpp) | How much of the worst word's energy survives an interruption under each layout? | [`layout_retained_energy.out.txt`](layout_retained_energy.out.txt) |
| [`outage_span.cpp`](outage_span.cpp) | How often does a whole message arrive through random obstruction, by layout and margin? | [`outage_span.out.txt`](outage_span.out.txt) |
| [`scattered_loss_shortfall.cpp`](scattered_loss_shortfall.cpp) | How far can the worst word fall below its fair share when the loss is scattered at the scale of single tones? | [`scattered_loss_shortfall.out.txt`](scattered_loss_shortfall.out.txt) |
| [`surviving_label_distance.cpp`](surviving_label_distance.cpp) | When few of a word's tones survive, how much of the surviving energy still separates the true word from its nearest rival, and how often can no power separate them? | [`surviving_label_distance.out.txt`](surviving_label_distance.out.txt) |

Build each with `g++ -O2 -std=c++17 -fopenmp <name>.cpp -o <name>` (GCC 14.2
here) and redirect its standard output to the `.out.txt` file. The first
takes about 80 s on a twelve-thread laptop and the last about 30 s; the
others take seconds. The
Monte Carlo parts use fixed seeds but the thread count changes the stream, so
those digits repeat only within their stated error.

## 1. The energy rule for one word

### 1.1 Statement

Take one coded word of `N` tones. For tone `i` the receiver holds an energy
`E_i = |sqrt(a_i g) + n_i|²` at the position the true word selects, where
`n_i` is complex Gaussian noise of unit variance, `g` is the per-tone
signal-to-noise ratio with nothing lost, and `a_i` between 0 and 1 is the
share of that tone's power that arrived. A lost tone has `a_i = 0`: noise
only, at the usual level. The receiver adds the `N` energies with equal
weight and knows nothing about the `a_i`.

Then `2 E_i` is noncentral chi-square with two degrees of freedom and
noncentrality `2 a_i g`, the tones are independent, and a sum of independent
noncentral chi-squares is noncentral chi-square with the degrees of freedom
and the noncentralities added. **The statistic of the true word therefore
depends on the loss pattern only through `Λ = g · Σ a_i`, the total signal
energy that arrived, divided by the noise density.** A wrong word reads
noise, so its statistic does not depend on the pattern at all. Missed
admission and wrong-word error are the same for every pattern with the same
`Λ`.

This is a property of the detector, not an approximation. It says that for
this detector an operator's margin of `M` dB covers every pattern of loss
that leaves at least `10^(−M/10)` of the word's energy: any half for 3 dB,
any three quarters for 6 dB, any 95 % for 13 dB.

### 1.2 Conditions

The statement needs all of these, and each is a place where the real
receiver can differ:

1. The loss is constant over each interval the receiver integrates
   coherently before taking an energy. A loss covering a share `1 − q` of
   one coherent interval leaves `q²` of its energy, not `q` (Table 5: half
   an interval costs 6.02 dB, not 3.01 dB).
2. A lost interval contains the ordinary noise and nothing else. Extra
   noise or another signal during the loss is not covered.
3. The receiver adds raw energies with equal weight. A scorer that
   normalises, clips or saturates per bin or per block is a different
   detector. The repository's planner already carries a saturation
   correction for lost tones; this calculation does not model it.
4. Timing, frequency and drift are known, so the same tone bins are read
   with or without the loss. Acquisition from a fragment is not modelled.
5. The noise level is the same in every tone and is known.
6. The surviving tones still tell the words apart. *Added later in the
   pass.* The statement above treats a wrong word as reading noise. A
   real wrong word agrees with the true word in some labels, and only the
   energy in the labels where they differ separates the two. With many
   labels left this is a fixed, small effect that the required energy
   already includes. When a loss leaves a handful of tones it is not
   small, and it can be total. Section 5 gives figures for the code as
   implemented.

### 1.3 Results

- **Monte Carlo check (Table 3).** With an explicit random codebook, 32
  positions, coincident positions and shared energies included, seven loss
  patterns with the same `Λ` gave failure 0.0496 to 0.0503 at 64 tones
  (200,000 trials each, two standard errors 0.0010) and 0.0477 to 0.0499 at
  320 tones (40,000 trials, 0.0022). The patterns ran from "every tone
  equal" to "seven eighths lost". The semi-analytic value was 0.0502 and
  0.0503.
- **Required energy (Table 1).** For a failure of 10⁻³ with 1,024 candidate
  words and a quiet false admission of 10⁻⁴ per block, the word needs
  `Λ` = 19.83 dB at 64 tones, 20.46 dB at 96, 22.52 dB at 320 and 25.15 dB
  at 1,280. Spreading the same information over more, weaker tones costs
  energy with this detector (5.3 dB from 64 to 1,280 tones). That is the
  noncoherent combining loss. Interleaving does not change `N` and so does
  not incur it.
- **How sharp the threshold is (Tables 1 and 2).** From a failure of 0.5 to
  10⁻³ takes 2.2 to 2.9 dB, for 3,200 down to 32 tones (2.25 to 2.75 dB
  for 1,280 down to 64). A word 1 dB short of its requirement fails
  3 to 6 % of the time, 2 dB short 23 to 39 %, 3 dB short 59 to 78 %;
  those percentages are for 64 to 1,280 tones. A margin is a cliff a few
  decibels wide, not a hard edge.
- **Knowing which tones were lost (Table 4).** A receiver that sums only
  the surviving tones needs less than the rule: losing half the tones costs
  2.02 dB at 64 tones and 1.67 dB at 1,280, against 3.01 dB when unknown;
  losing 90 % costs 7.19 and 5.77 dB against 10 dB. The rule is therefore
  the performance without any knowledge of the loss, and knowledge is worth
  0.4 to 4.2 dB at these sizes. Whether a receiver can learn which tones were
  lost when each tone is below the noise is a separate question.

## 2. Retained energy of the worst word by layout

By section 1 a message survives an interruption when its worst word keeps
enough energy. This program counts tone slots. It copies the arithmetic of
the present layout from `include/datapump/matrix/modem.hpp` at commit
`9896a34f` (`mfsk_group`, `mfsk_visit`, `mfsk_rotation`,
`mfsk_interleaved_tone`) and compares three layouts: `one` (every word
contiguous), `seven` (the present rule: stripes over groups of at most seven
adjacent words) and `whole` (hypothetical: one stripe group as long as the
message). `whole` beyond seven words is a model of even spreading, not a
proposed wire format.

- **The copy is faithful (Table A).** All 35 entries of the repository's
  documented placement bound (minimum intact tones of 1,280 for blackouts of
  5 to 60 s and groups of one to seven words) are reproduced exactly.
- **Up to seven words the present rule already spreads over the whole
  message (Tables B and C).** One contiguous loss of half the message costs
  the worst word 3.10 dB (ideal 3.01 dB); a 13 dB margin covers a loss of
  93.9 to 94.3 % (ideal 95.0 %). The small gap is whole tone slots: 96 per word.
- **Beyond seven words the tolerance falls with message length.** The worst
  case is a loss placed on one group. With the present rule and a 13 dB
  margin the largest contiguous loss covered is 47.0 % of the message at 8
  words, 23.5 % at 16 and 28, 5.9 % at 64 and 2.9 % at 128. With 3 dB it is
  24.1 %, 12.0 %, 3.0 % and 1.5 %. A loss of a quarter of a 16-word
  message, or a tenth of a 64-word message, leaves some word with no tones
  at all, and then no margin is enough. With every word contiguous the same
  happens as soon as the loss covers one word.
- **Even spreading keeps the figure for every length.** In the `whole`
  model the largest loss covered is 47.9 to 48.4 % at 3 dB and 93.8 to
  94.3 % at 13 dB for 2 to 128 words.
- **The 26 December 2026 message (Table D).** Four words of 96 tones, sent
  with every word contiguous. Missing the first 48.7 s left the first word
  57 of 96 tones (2.26 dB). Missing the first 122.88 s left it none. Striped
  as one four-word group, the same two losses would have left every word 86
  or 87 tones (0.48 dB) and 72 tones (1.25 dB). Missing the first three
  quarters would have left every word 24 tones (6.02 dB).
- **Periodic gates (Table E).** With 1,280 short tones per word every
  layout stays within 0.4 dB of the average energy lost. With 96 long tones
  per word, two effects appear. A gate edge costs whole tones, so 3 s off in
  10 s costs 2.66 dB for a single word against 1.55 dB on average. And a
  pseudo-random stripe order gives each word a different draw: the worst of
  64 words needs 3.10 dB where the average loss is 1.76 dB (40 s on, 20 s
  off). An unmixed round robin avoids that draw but resonates: when the gate
  period equals the stripe period it removes every tone of some word. The
  present mixed order never lost a word in these cases.
- **For 96 long tones, striping needs more margin than no striping under
  every gate calculated (Table E).** *Stated explicitly on 26 December
  2026 after an independent reader pointed out that the notes had not
  drawn it from the table.* A word sent on its own is long against the
  gate and samples it evenly. A striped word meets it one tone at a
  time, at phases set by the stripe order. Margin the worst word needs,
  in dB, over 4, 16 and 64 words:

  | Gate, 96 tones of 1.28 s | Average loss | Unstriped | Groups of seven | Whole message | Unmixed round robin |
  | --- | ---: | ---: | ---: | ---: | ---: |
  | 40 s on, 20 s off | 1.76 | 2.04 | 2.26 to 2.34 | 2.26 to 3.10 | 2.04 |
  | 7 s on, 3 s off | 1.55 | 2.66 | 3.49 to 3.80 | 3.49 to 3.80 | 2.58 to 2.75 |
  | Period 5.12 s, half off | 3.01 | 6.02 | 7.04 to 7.78 | 7.04 | word lost |
  | Period 20.48 s, half off | 3.01 | 3.59 | 4.26 to 4.38 | 4.26 to 4.38 | 6.02, or word lost |

  The groups of seven need 0.2 to 1.8 dB more than unstriped words and
  the whole-message layout 0.2 to 1.1 dB more. Between the two striped
  layouts it goes either way: the whole-message layout needs 0.8 dB
  more than the groups in the first case at 64 words (3.10 against
  2.34), 0.2 dB more in the second (3.69 against 3.49), 0.7 dB less in
  the third at 16 words (7.04 against 7.78), and the same in the fourth.
  With 1,280 tones of 16 ms the three are within 0.2 dB of one another
  under the three short-tone gates. Striping still wins
  against a loss as long as a word (Tables B and C). The figures count
  every slot that a gate edge touches as lost, at the worst phase, and
  are tone counts and not decoding probabilities.

## 3. Delivery through random obstruction

A two-state path (clear, obstructed) with exponential durations is drawn
40,000 times per cell. A word arrives when the mean power over the time its
tones occupy is at least `10^(−m/10)`, with a hard threshold. All schemes
have the same airtime and energy. An outer code of rate `R` over whole words
(any `k` of `n` words recover the message) sends `k/R` words in the same
time, so each word has margin `M + 10 log10(R)`.

- **Even spreading reaches the limit in every cell, by construction.**
  The column `whole` equals the column `limit`, the probability that the
  message as a whole kept `10^(−M/10)` of its energy. No layout or code
  can exceed that with this detector and margin. The equality says what
  the limit is. It does not show that a layout of whole tones reaches
  it: this program spreads a word perfectly evenly in continuous time
  (the comment in `outage_span.cpp` says so), and section 2 shows the
  tone-count deficits, which are small for one contiguous loss and
  larger for few-tone words under repeated fades.
- **The present groups fall short for long messages.** For 48 information
  words, half the time lost entirely and 13 dB of margin: at three cycles
  per message, 0.004 for contiguous words, 0.230 for groups of seven and
  0.994 for even spreading; at ten cycles 0.000, 0.691 and 1.000. For 12
  words the groups of seven do better (0.912 and 0.999) because two groups
  cover the message.
- **When the obstruction is slow against the message, nothing helps but
  margin and time.** At 0.3 cycles per message, half the time lost and 13 dB
  of margin, even spreading delivers 0.705; the rest is the chance that
  almost the whole message fell in one obstruction. At 3 dB of margin and
  half the time lost, even spreading delivers about one half at every rate
  of change, because the message keeps half its energy only half the time.
- **An outer code over words is not a substitute for spreading.** It spends
  `10 log10(1/R)` of the margin before any loss occurs: at rate 1/2 a 3 dB
  margin is gone, and with 6 dB it delivers 0.50 to 0.55 where even
  spreading delivers 0.61 to 1.00 (48 words, half the time lost
  entirely). It does
  recover messages that contiguous words lose (0.827 against 0.564 at 6 dB,
  a fifth of the time lost, 0.3 cycles). Against a partial attenuation
  deeper than the words' reduced margin it is worse than no code: with 13 dB
  of margin and a 10 dB obstruction every uncoded layout delivers always,
  while the rate-1/2 code with contiguous words delivers 0.51 to 1.00
  (48 words: 0.505 at 0.3 cycles and half the time obstructed).

## 4. Scattered loss and the number of tones per word

Sections 2 and 3 treat losses that are long against one stripe of the
layout. Such a loss removes whole stripes, each of which holds one tone of
every word, so an even layout costs every word the same share. This section
treats the opposite case: a loss that comes and goes at the scale of single
tones, such as a spin fade of a few seconds against tones of about a second.

### 4.1 Model and bound

A message of `W` words with `N` tones per word is sent in `N` stripes, one
tone of every word per stripe, in an order drawn independently for each
stripe and unknown to whatever causes the loss. The modem's present
order is narrower than this model, and it is public and not keyed: a
fixed hash of the stripe number picks one of `width` cyclic shifts of
the lanes (the repository review, section 2.5). For a natural loss what
the model needs is that the loss does not depend on the order, which
holds whether or not the order is secret. Against a deliberate
interferer who knows the public order the model does not apply. If stripe `s` keeps a share
`p_s` of its slots, a given word keeps its tone there with probability
`p_s`. The number of tones a word keeps is a sum of independent Bernoulli
variables with mean `f N`, where `f` is the share of the message that
arrived.

Among such sums with a given mean, the binomial has the largest lower tail
(Hoeffding 1956, doi:10.1214/aoms/1177728178, cited in the source file)
`[proven]`. The theorem is recalled; the paper was not opened in this
pass, and only its identifier was checked. A loss that takes the
same share of every stripe is therefore the worst pattern for this layout
among all patterns that do not depend on the placement. A union bound over
the `W` words then bounds the chance that any word falls to a given count.

### 4.2 Results

Worst-word shortfall against its fair share, exceeded with probability at
most 10⁻³ `[bound]`:

| Loss of the message | 96 tones per word, 4 words | 96 tones, 64 words | 320 tones, 64 words | 1,280 tones, 64 words | 3,200 tones, 64 words |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 dB | 0.90 dB | 1.19 dB | 0.57 dB | 0.27 dB | 0.17 dB |
| 3 dB | 1.91 dB | 2.35 dB | 1.15 dB | 0.54 dB | 0.33 dB |
| 6 dB | 3.82 dB | 4.79 dB | 2.06 dB | 0.96 dB | 0.58 dB |
| 10 dB | 9.82 dB | none | 4.26 dB | 1.73 dB | 1.04 dB |
| 13 dB | none | none | 7.28 dB | 2.76 dB | 1.56 dB |

"None" means a word left with no tone at all is more likely than 10⁻³.

- **The shortfall is set by how many tones a word has left, `f N`.** For a
  worst-word shortfall of at most 1 dB a word needs 124 to 216 tones left
  at half the message lost and 213 to 371 at nine tenths lost, for 2 to 128
  words. For 0.5 dB it needs 451 to 782 and 797 to 1,381.
- **A word of 96 tones cannot turn margin into tolerance of scattered
  loss.** With half the message lost in a scattered pattern, the worst of
  four words is 1.9 dB short. At 10 dB of loss it is left with one tone or
  none.
- **This agrees with Table E of the layout calculation.** There the even
  layout with pseudo-random lane order needed 3.10 dB for the worst of 64
  words of 96 tones under a 40 s on, 20 s off gate whose average loss is
  1.76 dB.

### 4.3 A few parity words across the message

The second table of the output adds `P` parity words of an
erasure-correcting code over words, at equal airtime and energy, so each
word has fewer tones. A word fails when it keeps too few tones, and the
message survives when at most `P` words fail. Word failures are taken as
independent, which is an approximation and not a bound. The parity airtime
is charged in the figures.

Shortfall in dB at a failure probability of 10⁻³ `[derived]`:

| Case | No parity | 1 | 2 | 4 | 8 | 16 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 96 tones, 4 words, 3 dB lost | 1.91 | 2.35 | 2.84 | 3.81 | 5.36 | 7.28 |
| 96 tones, 16 words, 3 dB lost | 2.05 | 1.77 | 1.77 | 2.05 | 2.51 | 3.40 |
| 96 tones, 64 words, 3 dB lost | 2.35 | 1.77 | 1.64 | 1.51 | 1.51 | 1.77 |
| 96 tones, 64 words, 6 dB lost | 4.79 | 3.41 | 3.03 | 2.36 | 2.36 | 2.36 |
| 1,280 tones, 64 words, 3 dB lost | 0.54 | 0.48 | 0.49 | 0.56 | 0.76 | 1.15 |

- **A few parity words help a long message of few-tone words, and do not
  remove the shortfall.** For 64 words of 96 tones the best gain is
  0.84 dB at 3 dB lost and 2.43 dB at 6 dB lost. For 16 words it is
  0.28 dB and 1.60 dB. The best count is small: one or two for 16 words,
  four to eight for 64.
- **They do not help a short message at 3 dB lost.** For four words every
  parity word then costs more airtime than it recovers. At deeper loss
  one parity word does help four words of 96 tones: by 0.41 dB at 6 dB
  lost and 3.01 dB at 10 dB lost (rows of the output that the table
  above leaves out).
- **They help little when a word already has many tones.** For 64 words
  of 1,280 tones the best gain is 0.06 dB at 3 dB lost, 0.20 dB at 6 dB
  lost and 0.53 dB at 10 dB lost.
- *These three bullets were corrected on 26 December 2026.* They first
  gave the range 0.8 to 2.4 dB without saying it was for 64 words, and
  said without limit that parity does not help a short message or a
  many-tone word. The output was right and is unchanged.
- These figures assume the outer decoder is told only which words failed.
  A decoder that uses each word's scores could do better. That is not
  calculated here.

### 4.4 What follows, and what does not

The number that matters is the count of separate times at which a word is
sent, not its energy. A tone held for many short looks at one frequency
counts once. Three ways out exist in principle: more and shorter placements
per word, a placement that is balanced by construction instead of drawn at
random, and a code across words. Section 4.3 puts a first figure on the
third. The other two are not evaluated here.

The bound is for a loss that does not depend on the placement. A loss
chosen with knowledge of the placement can remove every tone of one word
while taking only `1/W` of the message. No placement prevents that. Only a
code in which other words carry information about the lost one does.

The bound treats a tone as kept or lost. A loss much shorter than a tone
attenuates every tone alike and causes no shortfall. Real fades between
these cases lie between the two results.

## 5. How many labels must survive

*Added later in the pass, after the first four sections were in use by
the notes.* It corrects the reach of section 1 at large losses and takes
nothing back at small ones.

### 5.1 Model

The code is modelled after the compact coded MFSK branch of
`make_addressed_schedule` in `src/matrix/modem.cpp` at commit `9896a34f`
`[code]`. A word has 32 labels. Label `j` is `b` keyed XOR equations of
the ten message bits, with `b = 5` for 32 tone positions and `b = 6` for
64. The rows are redrawn until they are linearly independent. Each label
is sent `L` times, and every copy carries the same label value: the
scorer adds the copies of a label before it searches the 1,024 words. The
`32 L` tones are placed by one keyed shuffle.

Two words agree on a label exactly when their difference lies in the null
space of that label's equations. Every label therefore has 31 rival words
that agree with the true word on it when `b = 5`, and 15 when `b = 6`.

A share of the word's tones is lost and the rest arrive at full strength.
The surviving tones are a uniformly random subset. Because the order is a
keyed shuffle, that describes any loss that does not depend on the key: a
contiguous part of the word, or an equal share of every stripe of a
striped group. Each row is 200,000 trials, each with a new code and a new
loss.

Two outputs:

- **Ambiguous.** The probability that some rival agrees with the true
  word on every surviving tone. No signal power separates them.
- **Separation loss.** The share of the surviving signal energy that lies
  in labels where the true word and its nearest rival differ, in decibels
  below all of it. It is geometry, not an error probability.

### 5.2 Results

With nothing lost the nearest rival agrees on 5 of 32 labels at the
median for 32 positions and on 4 for 64: a separation loss of 0.74 and
0.58 dB. The required energies of section 1 are for a random codebook
and already contain an effect of this size. What matters is the increase
over that baseline.

Separation loss in dB at the median, 90th and 99th percentile, with the
probability of ambiguity, for 32 positions (`b = 5`):

| Tones per word | Lost | Tones left | Labels left | Median | 90 % | 99 % | Ambiguous |
| ---: | --- | ---: | ---: | ---: | ---: | ---: | --- |
| 32 | half | 16 | 16.0 | 1.25 | 1.25 | 1.63 | none seen |
| 32 | 90 % | 3 | 3.0 | 4.77 | 4.77 | ambiguous | 2.8 % |
| 32 | 95 % | 2 | 2.0 | ambiguous | ambiguous | ambiguous | 69 % |
| 96 | half | 48 | 28.1 | 0.90 | 1.13 | 1.37 | none seen |
| 96 | 75 % | 24 | 18.6 | 1.25 | 1.50 | 2.04 | none seen |
| 96 | 90 % | 10 | 9.1 | 1.55 | 2.22 | 3.01 | none seen |
| 96 | 95 % | 5 | 4.8 | 2.22 | 3.98 | 6.99 | 4.3 × 10⁻⁴ |
| 128 | 95 % | 6 | 5.7 | 3.01 | 3.01 | 4.77 | 7 × 10⁻⁵ |
| 320 | 90 % | 32 | 21.0 | 1.25 | 1.43 | 1.83 | none seen |
| 320 | 95 % | 16 | 13.0 | 1.63 | 2.04 | 2.50 | none seen |
| 1,280 | 90 % | 128 | 31.6 | 0.90 | 1.12 | 1.34 | none seen |
| 1,280 | 95 % | 64 | 28.0 | 0.99 | 1.25 | 1.53 | none seen |

For 64 positions (`b = 6`) the same rows are milder: with 96 tones and
95 % lost, 2.22, 3.98 and 3.98 dB with ambiguity 4.5 × 10⁻⁵; with 32
tones and 95 % lost, ambiguity 21 %. The output has every row.

"None seen" means none in 200,000 trials.

### 5.3 What follows

- **At a 3 dB loss the effect is small at every size**: at most 0.5 dB
  over the baseline at the median, and 0.2 dB or less from 96 tones per
  word up.
- **At a 13 dB loss a word of few tones is not protected by its energy.**
  With 96 tones, five are left. The nearest rival then shares two of them
  at the median, so only three fifths of the surviving energy works
  against it: 2.2 dB, or 1.5 dB more than the baseline. In one case in
  ten it is 4.0 dB.
- **A word sent once cannot lose 95 % of its tones whatever its power.**
  Two tones are ten equations for ten bits, and they are dependent more
  often than not.
- **With 1,280 tones per word the effect stays within 0.3 dB of the
  baseline at the median** even at 95 % lost.

This is a second reason, beside the scattered-loss shortfall of
section 4, why the count of surviving tones per word matters at large
margins, and it does not depend on the layout across words. It has the
same remedies: more separate placements per word, or a code across
words.

It agrees with the repository's earlier exact enumeration for a related
code: four ten-bit codebooks with two tones per hop had minimum hop
distances of 27 or 28 in 32, and the shortest contiguous erasure that
caused an ambiguity was 30 of 32 hops
([fsk-code-identifiability.md](../../../algorithms-matrixModem/fsk-code-identifiability.md))
`[derived]` there.

### 5.4 Limits

- The separation figure is not a failure probability. Where the
  admission threshold limits a word, and not its nearest rival, the
  effect on failure is smaller than the figure. Section 1's Monte Carlo
  check, with a random codebook and 8 of 64 tones left, saw no difference
  between patterns at a failure rate of 5 %.
- The equations are drawn afresh in each trial. A particular key gives
  one code, whose worst pattern may be better or worse.
- A loss aligned with the labels is worse than a random subset. With a
  keyed order that needs knowledge of the key.
- Surviving tones are taken at full strength. Partial attenuation lies
  between this and no loss.
- Only the compact coded MFSK branch is modelled. The long-hold, hopped
  and sub-9 kHz forms build their labels differently.

## What these calculations do not establish

- **The real receiver.** Its scorer normalises and clips, searches timing,
  frequency, drift and several layouts, and decides quiet. None of that is
  modelled. The energy rule is exact for plain energy summation only.
- **Acquisition from a fragment.** The receiver must find a message of
  which it may hear a small part. No calculation here addresses whether it
  can, or what the search costs.
- **The end of a message.** A loss at the end looks like quiet. Not
  modelled.
- **The actual codebook.** In sections 1 to 4 a random codebook stands in
  for the keyed 32-label code. Words of the real code can agree in some
  labels, which matters when few tones survive. Section 5 models the
  label equations of the compact coded MFSK branch, drawn at random, and
  gives geometry only.
- **A wire format.** The `whole` layout and the outer code are models. How
  a receiver that does not know the message length would find such a layout
  is the open design question, and its cost is not estimated here.
- **Real obstruction statistics.** The two-state exponential process is a
  textbook stand-in. Measured blockage durations are long-tailed
  ([note 20](../20-terrain-buildings-and-the-body.md), section 3). A
  long-tailed law of the same mean puts more of the obstructed time into
  a few long events, which widens the spread of the share that one
  message loses. That lowers the probability of delivery where the
  average loss is inside the margin and raises it where the average loss
  is beyond it. Neither effect is computed here. The depth is also
  simplified: an obstruction here removes the signal or costs 10 dB,
  where the measured blocked level at 1.5 to 2.2 GHz is 10 to 18 dB with
  a spread of 2 to 5 dB.
- **Receiver computation and memory.** Not calculated.

# Interruption tolerance and interleaving for Matrix Modem FSK

26 December 2026 · research pass · Fable 5.2

**The operator's target, a margin in decibels that buys the same number
of decibels of lost signal anywhere in a message, is reachable in
principle with this modem's detector, under conditions that have not
been tested on the modem. The present layout comes close to it only for
one contiguous loss, in a message of two to seven words of one waveform
family.** Outside that case tolerance falls as the message grows, and
for several waveforms there is no spreading across words at all. Wider
spreading is not free of loss either: for words of few long tones it
cost 0.2 to 1.8 dB against repeated fades shorter than a word, in the
four cases calculated.

This directory holds the research behind that statement: what the
literature and the repository support about how signals are interrupted,
what theory and fielded practice say can be done about it, what it costs
a receiver, and a map of possible implementations. Nothing here changes
the modem. No option described here has been built or tested.

## The question

The operator asked for research on interruption tolerance, starting from
the natural phenomenon. The target, in the operator's words:

> Preferably, the operator should be able to choose a margin in decibels,
> and interleaving should do the remainder to ensure that no matter how
> some decibels are attenuated or otherwise lost, the message gets
> through as long as the overall signal is not lost more than the margin
> set in decibels allowed for. If there was 3dB margins beyond the SNR
> otherwise achieve, preferably, losing any half of the message should
> still be enough for reception.

And the standard set for it:

> There is no situation in which less than complete interruption
> tolerance across a transmitted message is acceptable rather than at
> best a terrible necessary extremely unfortunate compromise.

The operator also asked that tolerance and the receiver's computational
ceiling both be maximised, and that possible implementations not be
overstated.

## Reading order

| Note | What it answers |
|---|---|
| [10 The requirement and the present structure](10-the-requirement-and-the-present-structure.md) | What exactly is asked, as a test. What the code does today. Where the two differ. What happened on the air |
| [20 Terrain, buildings and the body](20-terrain-buildings-and-the-body.md) | Blockage, skylines, going indoors, carrying position |
| [30 Vegetation, wind and walking](30-vegetation-wind-and-walking.md) | Forest loss, wind fading, walking through multipath, clear-air turbulence |
| [40 Satellite paths](40-satellite-paths.md) | Rotation, gating, masks, low elevation, the ionosphere, the two recorded passes |
| [50 HF, LF and terrestrial paths](50-hf-lf-and-terrestrial-paths.md) | Fading against Doppler spread, path closure, noise on a quiet frequency |
| [60 Situations from moderate to worst](60-situations-moderate-to-worst.md) | All causes side by side by length, depth and share of a message |
| [70 What theory supports](70-what-theory-supports.md) | The energy rule and its conditions, the span limit, what "any half" can mean, what no code achieves |
| [80 Fielded practice](80-fielded-practice.md) | What other systems do, what it cost, how well it worked |
| [85 Interleaver constructions and receiver cost](85-interleaver-constructions-and-receiver-cost.md) | Known layouts, what each guarantees, what each costs a receiver |
| [90 Possible implementations](90-possible-implementations.md) | Options, with what each would give, cost and leave unknown |

A reader with ten minutes should read note 10, section 5 of note 60 and
sections 6 and 8 of note 90.

Notes 20 to 50 and 70 to 85 are long, 58 to 124 kB each. Each opens with
its findings and closes with a section on what its subject means for
interruption tolerance, the contradictions it found, what it does not
establish and its open questions. The middle is the evidence, with the
conditions of every figure.

Supporting material:

- [calc/](calc/README.md): five theoretical calculations with their
  programs and outputs.
- [measurements/rs44-20261226-fade-record/](measurements/rs44-20261226-fade-record/README.md):
  a fade record made from the archived recordings of the 26 December
  RS-44 pass.
- [reviews/](reviews/): ten evidence reviews with their scripts, the two
  briefs they were written to, the identifier check and the audits.

## Findings

Each finding names the note that carries its evidence and conditions.
Labels such as `[proven]` and `[derived]` are explained in note 10.

### The requirement

1. **The target is a statement about energy, and for a detector of this
   kind it is exact.** A word decided by adding tone energies with equal
   weight depends on a loss pattern only through the total energy that
   arrived `[derived]`. Half the tones lost is the same as every tone
   3 dB weaker (notes 10 and 70).
2. **It holds under six conditions.** The noise must be steady and
   equal across tones, the loss must be constant over each coherent
   look, lost looks must hold only ordinary noise, the scorer must add
   raw energies with equal weight, timing and frequency must be known,
   and enough labels must survive to tell the words apart. The last
   fails at large losses for words of few tones: a 96-tone word that
   loses 95 % keeps five tones and gives up a further 2.2 dB at the
   median, and a 32-tone word is then ambiguous in 69 % of random draws
   `[derived]` (calc §1.2, §5). The modem's scorer normalises and
   clips, and whether it follows the rule has not been tested
   (note 10 §3; note 90 §8).
3. **A margin is a cliff 2 to 3 dB wide, not a hard edge** `[derived]`
   (calc §1).
4. **At large margins a word of few tones is not protected by its
   energy.** A 13 dB loss leaves five tones of a 96-tone word. The
   nearest wrong word then shares two of them at the median, and in
   about four cases in ten thousand it shares all five, which no power
   resolves. A word with one copy of each label cannot lose 95 % of its
   tones at all. With 1,280 tones per word the effect is under 0.3 dB
   `[derived]`, as geometry for the code as implemented (calc §5).

### The present structure

5. **Spreading across words exists only for coded MFSK at a fixed
   frequency, in groups of two to seven words by profile** `[code]`. Single words, frequency hopping, long-hold
   HF words and the profile below 9 kHz have none. Nothing joins words:
   there is no code across them (note 10 §4).
6. **Inside one group the layout is close to ideal for one contiguous
   loss**: it tolerates 0.48 of the message at 3 dB and 0.94 at 13 dB.
   For 16 or 28 words the figures are 0.12 and 0.24, and for 64 words
   0.03 and 0.06 `[derived]` (note 10 §5).
7. **No rule was found in the planner that ties margin to a tolerated
   share of the message.** It charges one design gap per word. Its
   measures for the message as a whole are a stretch toward half a pass
   and a preference for striped profiles `[review inference]`
   (note 10 §6).
8. **No transmission has used the present layout.** Both transmissions
   that were received were sent with words one after another. In both,
   some words were starved while their neighbours had energy to spare
   `[measured]`. On 24 December the mean level over the message was
   about 3 dB below that of its three strong words, and the message was
   rendered as two characters. No clear-path level exists for that
   pass, so its loss against the planned reserve is not known
   (note 10 §8).

### The phenomenon

9. **The causes found mostly remove a few long contiguous stretches of
   seconds to minutes**, begun at moments unrelated to the message, with
   heavy tails and no bounded longest case `[review inference]`.
   Scintillation and a fast tumble are the exceptions (note 60).
10. **Every situation the operator named is supported**, with one
    correction: "atmospheric turbulence interacting with vegetation" is
    supported as wind moving vegetation. Clear-air turbulence alone was
    0.2 dB or less at 400 MHz above 2° elevation in the one measurement
    found (notes 30 and 60).
11. **The shares lost are large**: 26 to 36 % of an overhead pass below a
    10° mask, 71 % under one relay's gate, and 40 to 75 % of distance in
    a city street by a model at 2.2 GHz. As energy these are 1 to 6 dB
    (note 60 §5).
12. **A quiet frequency prevents none of this**, and noise and other
    signals arrive on quiet frequencies as well (notes 50 and 60).
13. **Some losses no arrangement covers**: any loss larger than the
    margin's share of the whole message, such as most of a pass after a
    relay stops or a band closes (note 60 §5.4).
14. **One recorded pass, measured here at two receivers, showed slow
    change and no deep short fades at the better receiver**: 11 dB of
    movement over minutes, a dip of about a minute common to receivers
    2,975 km apart, 73 s of nothing at low elevation, and a receiver
    filter that removed 11 % of tones `[measured]`, from a blind tracker
    with a 14 dB detection floor (measurements).
15. **On HF the span that a word needs is set by how slowly the path
    fades, and quiet paths are the hard case.** Under a Rayleigh fading
    model a span of about 8.4 reciprocal Doppler spreads stays within
    3 dB of the mean in 99 % of cases: 84 s at a spread of 0.1 Hz and
    14 minutes at 0.01 Hz `[derived]`. No measured distribution of HF
    fade lengths was found. Fadeouts and the nightly loss of the
    reflecting layer close a path for tens of minutes to hours
    (note 50 §2, §3).

### What theory supports

16. **Spreading over part of a message cannot reach the target.** A code
    of rate `r` over `F` blocks can lose at most `F(1 − r)` of them, and
    words with no code across them can lose no block `[proven]`
    (note 70).
17. **"Any half" has two meanings.** Against one contiguous loss that
    does not depend on the layout, spreading every word over the whole
    message comes within 0.1 to 0.8 dB of the limit set by the message's
    energy, with tones counted `[derived]`. Repeated fades are a
    different case (finding 19). Against every pattern whatever, a
    pattern that falls on one word's slots takes that word, and only a
    code across words answers it `[proven]` (notes 10 and 70).
18. **Under a pseudo-random order, scattered loss is limited by the
    number of tones per word.** With half lost, the worst of 64 words is
    2.35 dB short at 96 tones per word and 0.54 dB short at 1,280
    `[bound]`. An order balanced by construction might avoid this and
    was not evaluated (calc §4).
19. **For words of few long tones, striping costs something against
    repeated fades shorter than a word.** A word sent on its own is long
    against such a fade and samples it evenly; a striped word meets it
    at scattered single tones. With 96 tones of 1.28 s, the present
    groups of seven need 0.2 to 1.8 dB more margin than unstriped words
    under the four gates calculated, and a whole-message layout 0.2 to
    1.1 dB more. Between those two it goes either way by case. With
    1,280 tones of 16 ms all three are within 0.2 dB of one another.
    Striping still wins against a loss as long as a word
    `[derived]` (calc §2 Table E; note 10 §5.3).
20. **Not knowing which tones were lost costs exactly the energy lost.
    Knowing saves at most half of that in decibels**, and the receiver
    can find out only at the scale of a large part of a word when tones
    are below the noise `[derived]` (note 70).
21. **A code across words alone is weaker than spreading**: with hard
    word decisions and a 13 dB budget it guarantees 60 % against the
    least favourable pattern where even spreading would cover 95 % in
    energy terms `[derived]`. Against an attenuation deeper than its
    words' reduced margin it is worse than no code. The two answer
    different losses (notes 70 and 90).
22. **A fade and the end of a transmission give the same observations**
    while the signal is absent `[review inference]`; it follows from
    what a complete loss is. No rule based on absence can tell them
    apart (note 70).

### What practice shows

23. **No fielded system read does what is asked**: unframed, blind,
    one-way messages with tolerance of any loss up to an operator's
    margin. All have framing, a known epoch or a synchronisation pattern
    (note 80).
24. **The nearest precedents are one low-rate code word across the whole
    transmission, and repetition.** Coded systems are capped at a lost
    share of one minus the code rate whatever the margin. Only one of
    those read, JT65, documents a loss near its cap, and in the systems
    read synchronisation fails before the code does (note 80).
25. **In the one system where both were compared, long interleaving
    with soft decisions did better than a packet erasure code of the
    same span and rate in every pair given** `[standard, simulated]`,
    on a model channel, for a framed stream with strong symbols. At
    walking speed the gap was 2 points in one comparison and 26 in
    another, and neither scheme met the target (note 80).

### What it costs a receiver

26. **The costs that grow with span are spectral history and timing
    trials. The count of layouts to try grows with the range of message
    lengths.** Rescoring 130 words under one layout is 17 to 170 million
    additions, and the tone energies are shared by all layouts. How
    these compare in running time was not measured (note 85).
27. **A whole message of 130 words of 20.48 s needs 18.6 times the
    present span of spectral history** before the message is found, about
    518 MiB against 28 MiB for one workspace term, and its clock slip at
    100 parts per million is more than four times what the largest
    present grid of trials covers `[derived]` (note 85 §7).
28. **No measurement was found of what the present multi-width receiver
    costs as a whole, at its widest history.** The guide's throughput
    table predates it, and the repository says its later stress-case
    figures do not qualify that search. One blind search of seven
    calendars averaged 0.583 receiver seconds per input second
    (note 10 §7).

### Possible implementations

29. **A layout that fills its airtime and does not depend on the message
    length keeps every word in its own block.** Spreading beyond the
    word therefore needs a known or hypothesised length, unused slots,
    or something sent besides equal words, such as parity words or a
    marker (note 90 §3; derived in this pass, its premises listed there,
    checked by one independent reader and not reviewed elsewhere).
30. **Note 90 sets out measures that change only the receiver and
    options that change what is sent**, each with what it would give,
    what it would cost and what is not known. For losses as long as a
    word or longer the evidence favours the message as the unit over
    which a word's energy is shared. For words of few long tones under
    repeated shorter fades the calculations point the other way. The
    evidence does not say which arrangement pays the receiver's price
    best.
31. **Spreading every word over the whole message gives up partial
    delivery.** A loss beyond the margin's share then takes every word,
    where words sent in sequence would have delivered those outside it
    (note 90 §5.2). In the continuous-time model of delivery, even
    spreading equals the limit for the whole message, but that equality
    is built into the model (calc §3). The
    guidelines of one fielded system warn that a long interleaver may
    make reception worse below about 4 dB of margin; their case is a
    stream of code words each wanted alone (note 80 §11).
32. **Better arrangements than any listed may exist.** Note 90 §9 lists
    where to look.

## How the pass was done

1. **Reading.** The modem's interleaving code, its specification, its
   planner and the records of the on-air attempts were read first
   (review RC).
2. **Calculations.** Five standalone C++ programs give the energy rule,
   the retained energy of the worst word by layout, delivery through
   random obstruction, the shortfall under scattered loss, and how many
   labels must survive. They are theoretical, with stated assumptions
   ([calc/](calc/README.md)). The fifth was added late in the pass, after
   the reviews were written. Notes 10, 70, 80, 85 and 90 use it.
3. **Ten evidence reviews**, each written to
   [one brief](reviews/research-brief.md) by a separate reader with a
   limited number of searches: blockage, building entry, vegetation,
   satellite paths, HF and terrestrial paths, coding theory, noncoherent
   detection, fielded systems, interleaver constructions, and the
   repository. Each records how every source was read (opened, abstract
   only, second-hand, from memory) and ends with what it does not
   establish.
4. **A measurement.** The archived recordings of 26 December were
   analysed for the level of the modem's own tones at two receivers
   ([measurements/](measurements/rs44-20261226-fade-record/README.md)).
5. **Topic notes** 20 to 50 and 70 to 85 were each written from the
   reviews to [a second brief](reviews/synthesis-brief.md). Notes 10, 60
   and 90 and this file were written by the coordinator.
6. **Checks.** Every DOI and arXiv identifier cited was looked up
   ([output](reviews/scripts/verify_identifiers.out.txt)). Five
   independent readers then compared every note with the reviews, the
   calculations and the measurement, and recorded 243 findings:
   [notes 10, 60 and 90](reviews/audit-notes-10-60-90.md) (86),
   [notes 20 and 50](reviews/audit-notes-20-50.md) (36),
   [notes 30 and 40](reviews/audit-notes-30-40.md) (45),
   [note 70](reviews/audit-note-70.md) (35) and
   [notes 80 and 85](reviews/audit-notes-80-85.md) (41). Each finding
   was checked against its source and the note corrected in place. The
   audit files are kept as written, so they describe the notes as they
   stood before correction. All 243 findings were upheld on checking
   and none was declined; about thirty were applied in a different form
   from the one suggested. In three places the audit itself was
   imprecise, and the notes follow the source instead: a count of
   DVB-SH cases, the word "keyed" for the stripe order, and a summary
   of the gate table that made the whole-message layout uniformly
   worse than the present groups. The audits sampled; they did not
   re-read the papers behind the reviews.
7. **Last run of the checks.** 150 identifiers: 122 found at Crossref,
   26 at arXiv, one registered elsewhere, one not found (below). 644
   local links and section anchors resolve; the three labels the check
   reports as undefined are quoted as examples inside the synthesis
   brief and one audit. Every table has a consistent column count.

## Corrections recorded during the pass

- **The research brief was wrong in six places** about the present
  structure. The sixth, the number of bits in a label, was found late:
  the interleaver review's memory figures assume 256 positions per tone
  where the coded waveforms have 32 or 64. The corrections are at the end of the
  [synthesis brief](reviews/synthesis-brief.md) and in review RC §11.
  The brief is kept as the reviewers received it.
- **The first fade record used too narrow a search band** and produced
  false dropouts. The measurement note records the error and the fix
  (its section 5).
- **One identifier did not resolve**: a publisher's page address in
  review HT, cited as not opened. The registered identifier has been
  added beside it.
- **The energy rule gained a sixth condition late in the pass**: enough
  labels must survive for words to be told apart (calc §5). Reviews CT
  and NC were written without it. Note 70 §12 records where their
  figures for very few surviving tones do not hold.
- **Three sentences on parity words in the calculation README claimed
  more than its output shows.** They were corrected against the
  unchanged output (calc §4.3).
- **The fade record's README counted missed slots one way only.** It now
  gives the runs of misses both within the receiver's passband and over
  all slots (its section 2.2).
- **Independent readers audited every note against its sources** and
  found errors of substance as well as of wording. The largest were in
  the coordinator's notes: the level series of 24 December had been read
  as a share of transmitted energy, which it is not; whole-message
  spreading had been said to reach the limit "in every case", which is
  true only of a model that assumes it; and the cost of striping for
  few-tone words under repeated fades, which the calculations already
  showed, had not been stated. The audits are in `reviews/audit-*.md`
  and the notes now carry the corrections.
- **The reviews are kept as written, with their errors recorded in the
  notes.** Checking the audits turned up further slips inside reviews:
  a parity gain in review CT that the calculations have since corrected,
  three different quantities set side by side as one ratio in review FS,
  a beat null in review HT listed deeper than its own measured ratio
  allows, and a summary in review RC that applies "predates the present
  receiver" to more throughput figures than its own section does. Each
  is in the contradictions section of the note that uses the review.
- **The table of layout scales in the synthesis brief was too short in
  four places.** The corrections are recorded under the table; the
  topic notes carry them.
- **Each topic note lists the contradictions it found** between reviews,
  calculations and briefs in its own closing section, including figures
  in a review that its writer judged wrong. The reviews are left as
  written.

## What this pass does not establish

- **That the modem's scorer follows the energy rule**, or what any
  layout delivers through noise with the real code. Every tolerance
  figure counts energy or tones.
- **How often any loss occurs.** Few sources give rates.
- **Fade statistics for the relay that failed.** No measured period,
  depth or duration distribution was found for RS-44. Satellite
  observation archives were not searched.
- **How contiguous loss and repeated short fades should be weighed.**
  For words of few long tones the two pull the layout in opposite
  directions (finding 19), and no source says how often each occurs on
  the paths this modem is used on.
- **Blockage durations at 145 or 435 MHz**, or for a person on foot.
  Those figures are converted from vehicle measurements at 860 MHz and
  above.
- **The energy a word needs, to better than a decibel.** The coding
  review's closed form is 0.94 to 1.13 dB below the calculation's table
  at every word size. The direction is explained and the size is not
  (note 70 §8.1).
- **Delivery under measured blockage statistics.** The calculation of
  delivery uses exponential durations; measured ones are long-tailed
  (calc §3 and its limits; note 20 §3).
- **That any option in note 90 works or fits the receiver.**
- **Completeness.** Each review used about fourteen searches, and many
  sources were read only as abstracts. Each review lists what it could
  not obtain.

## Open questions, in order of how much rests on them

1. Does the native scorer follow the energy rule for losses of equal
   total energy?
2. What are the fade statistics of RS-44, measured over whole passes at
   more than one site?
3. What does the complete multi-width receiver cost today, and how does
   that cost grow with span?
4. Does the receiver recover a striped group that it joined late?
5. Can a receiver find a message spread over its whole length from a
   fragment, at acceptable cost?
6. How much does a decoder that uses word scores gain from a few parity
   words?
7. How large is the scattered-loss shortfall for the long-tone satellite
   profiles with the real rotation and code?
8. For words of few long tones, does a stripe order exist that keeps
   the gain against a long loss without the cost against repeated
   short fades?

Note 90 §8 gives the cheapest check for each.

## Files

| Path | Contents |
|---|---|
| `10-…md` to `90-…md` | The ten notes listed above |
| `calc/` | `word_energy_rule.cpp`, `layout_retained_energy.cpp`, `outage_span.cpp`, `scattered_loss_shortfall.cpp`, `surviving_label_distance.cpp`, their `.out.txt` outputs and a README |
| `measurements/rs44-20261226-fade-record/` | `tone_envelope.cpp`, `fade_record.py`, per-receiver line lists and spectra, `fade_record.out.txt` and a README |
| `reviews/research-brief.md` | The brief given to the ten reviewers |
| `reviews/synthesis-brief.md` | The brief given to the note writers, with corrections to the first |
| `reviews/review-*.md` | The ten evidence reviews |
| `reviews/scripts/` | Each review's arithmetic script and output; `verify_identifiers.py` and its output |
| `reviews/audit-*.md` | Independent checks of the notes against the reviews |

## Keeping this material

This directory is research material under the repository's rule for
`_ref/`. The reviews, notes, calculations and the measurement are to be
kept, and later work should add corrections and cross-references to them
instead of replacing them.

Two kinds of file can be regenerated and are not research in
themselves: `reviews/scripts/verify_identifiers.cache.json`, which only
saves repeated look-ups, and the per-receiver line lists and spectra in
the measurement directory, which `tone_envelope.cpp` reproduces from the
archived recordings. No compiled program is stored here.

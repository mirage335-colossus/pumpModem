# Synthesis brief: writing a topic note from the evidence reviews

26 December 2026 · brief given to every writer of a topic note in this pass

Read [`research-brief.md`](research-brief.md) first: it states the user's
question and the modem facts. This brief says how a topic note is built from
the evidence reviews. A note is what a later reader opens; a review is the
evidence behind it.

## Sources a writer may use

- The reviews named in the writer's scope, read in full, with their script
  outputs under [`scripts/`](scripts/).
- [`../calc/README.md`](../calc/README.md) and the four outputs beside it:
  the theoretical calculations of this pass (the energy rule for one word,
  retained energy by layout, delivery through random obstruction, and the
  worst-word shortfall under a loss scattered at the scale of single tones).
  *Added later:* a fifth calculation, on how many labels must survive for
  words to be told apart (`../calc/README.md` section 5), was written
  after the note writers were briefed. Notes 70, 80 and 85 took it up
  before they finished; notes 20 to 50 were written without it.
- [`../measurements/rs44-20261226-fade-record/README.md`](../measurements/rs44-20261226-fade-record/README.md):
  received tone strength per 1.28 s slot at two receivers for the RS-44
  transmission of 26 December 2026, measured in this pass.
- Repository documents a review cites, when a figure needs checking.
- **No new web research.** A gap in a review stays a gap and is listed.

## Abbreviations for citing reviews

| Abbreviation | Review |
| --- | --- |
| BS | `review-blockage-shadowing-state-statistics.md` |
| BE | `review-building-entry-body-and-pedestrian-transitions.md` |
| VW | `review-vegetation-wind-and-forest-paths.md` |
| SP | `review-satellite-path-interruption-time-structure.md` |
| HT | `review-hf-lf-and-terrestrial-path-interruption-time-structure.md` |
| CT | `review-coding-theory-erasure-outage-and-margin.md` |
| NC | `review-noncoherent-mfsk-partial-loss-and-combining.md` |
| FS | `review-fielded-systems-interleaving-and-interruption-practice.md` |
| IC | `review-interleaver-constructions-and-receiver-computation.md` |
| RC | `review-repository-interleaving-and-field-evidence.md` |
| CALC | `../calc/README.md` and its outputs |
| MEAS | `../measurements/rs44-20261226-fade-record/README.md` and its output |

Cite as `([BS §3.2][bs-32])` with reference-style links collected at the end
of the note, pointing at the review file (a section anchor if the heading
allows one). Link each external source once, with the address the review
gives.

## Rules

1. **Trace every figure** to a review section or a calculation table. If
   you cannot find where a figure comes from, leave it out and say so in
   your hand-back.
2. **Keep the evidence label** the review gave (`[measured]`, `[derived]`,
   `[modelled]`, `[standard]`, `[documentation]`, `[operator report]`,
   `[proven]`, `[bound]`, `[simulated]`, `[review inference]`). Never
   strengthen one. Arithmetic you do yourself is marked *derived here* and
   shown.
3. **Keep the conditions** with the figure: frequency, elevation,
   environment, speed, sample size, year, one pass or many, what the
   receiver was assumed to know. A figure scaled to another frequency keeps
   the word "scaled" and the law.
4. **Keep the caveats and the not-found lists.** The note ends with "What
   this note does not establish" (gathered from the reviews' closing
   sections, not shortened to nothing) and "Open questions".
5. **Durations first.** The pass is about interruption. For every
   impairment give depth, duration of a loss, time between losses, how
   regular it is, the share of time lost and whether the process is steady
   or changes during a transmission. Give distributions where the review
   has them. Use one convention for "moderate / severe / worst" throughout
   and say what it is.
6. **Relate to message time scales, without designing.** A closing section
   "What this means for interruption tolerance" sets the durations found
   against tone lengths (16 ms to 1.28 s; thousands of seconds below 9 kHz),
   word lengths (5 s, 20 s, 123 s, 1,024 s, hours) and message lengths (one
   word to about 130 words). Say which losses are short against a word,
   which are comparable with a word or a group of seven words, which are
   comparable with a whole message, and which outlast any message. Mark
   this section as inference. Possible implementations are written in a
   separate note; do not propose a design.
7. **Check against the calculations** wherever a review's figure and a
   calculation address the same quantity, and report any disagreement.
8. **Write for a reader new to the subject.** Open with a short paragraph
   that states the main findings in full sentences, the most important ones
   in bold. Then a section "How to read the figures" (labels, terms,
   conventions). Define each term once and keep to it. Use tables for
   numbers that are compared, prose for reasoning. No shorthand, no
   undefined abbreviations, no arrows in prose. Headings in sentence case.
   Typical length 20 to 40 kB.
9. **Do not overstate.** One pass, one site, one author or one model is
   said to be so. "Not found" is not "does not exist".
10. **One file.** Write only the note named in your scope. Edit nothing
    else. Do not commit.

## Hand-back

Reply with: the file path; the main findings in five lines; every
contradiction you found between reviews, or between a review and the
calculations or the research brief; figures you left out because you could
not trace them; and anything in a review you think is wrong.

## Corrections to the research brief

Added 26 December 2026 after the repository review (RC §11) reported back.
The research brief is left as it was given to the reviewers. Where it and
this list differ, this list is right.

1. **Order inside a word.** For coded MFSK, the only family that stripes
   across words, the `32L` tone slots of a word are in one keyed shuffle
   with no round structure and no guaranteed separation of copies. Rounds
   one full round apart exist only for the hopping profile, the two-visit
   word below 9 kHz and long-hold words with several copies (RC §2.2).
2. **Width limit.** Three limits act and the smallest wins: a lane cap of
   four to seven; a cap of 280 or 200 rounds per group; and a history
   budget of 35,840 search rows times a hop of 4, 8 or 16 ms below ten
   looks (143.36, 286.72 or 573.44 s), or the smaller of 128,000 rows times
   the hop and 1,024 s from ten looks (RC §2.3).
3. **26 December 2026.** New Mexico and New York joined during the first
   word, 48.7 s into its 122.88 s, not after it. The message was sent
   unstriped ("interleave 1"). The present rule was committed after that
   pass and would stripe those four words as one group (RC §2.6, §4.1).
4. **Long holds** have no cross-word interleaving but do spread inside the
   word, by up to 10, 16 or 64 visits depending on the route (RC §2.6).
5. **Margin default.** 13 dB is the satellite panel's default. The
   planner's own default is 3 dB (RC §3.1).
6. **Bits per label.** *Added later, after the note writers had this
   list.* A label has eight bits only on the standard waveform. On the
   compact coded MFSK waveforms it has as many bits as a tone has
   positions: five at 32 positions and six at 64, with the equations of
   one label drawn linearly independent. Below 9 kHz it has ten bits
   reduced to five positions (`src/matrix/modem.cpp`, `label_bits` in
   `make_addressed_schedule`, read at commit `9896a34f`). Figures in the
   reviews that assume 256 positions per tone are therefore four or
   eight times too large for the coded waveforms (IC §7.5, §9.1, §9.2).

## Scales of the layout, for the closing section of each note

Use these five scales when setting a loss duration against the waveform
(rule 6). "Width" is the number of words striped together, at most seven
today.

| Scale | Size | A loss of this length |
| --- | --- | --- |
| Tone | 16 ms to 1.28 s; thousands of seconds below 9 kHz | Shorter: attenuates every tone alike |
| Stripe (width × tone) | 0.1 s to 9 s at width seven | Between tone and stripe: falls on single tones of whichever words hold those slots (CALC §4) |
| Word | 5 s, 20 s, 123 s, 1,024 s, hours | |
| Group span (width × word) | up to 143 s, 287 s, 573 s or 1,024 s by profile | Between stripe and group: costs every word of the group the same share |
| Message | one group up to seven words; then several groups | Longer than a group: removes whole words, which nothing rebuilds |

*Corrections to this table, added on 26 December 2026 after the notes
were audited. The table is left as the writers had it.*

- **The first row is too short.** "Attenuates every tone alike" is true
  only of a repeated loss much shorter than one coherent look. A loss
  inside one look costs twice its decibels: half of a look lost costs
  6.02 dB (CALC §1.2). A look is 16 ms, or 32 ms on the 31.25 Hz
  lattice. A tone of 1.28 s on the flown satellite waveform is 40 looks,
  so a fade inside that tone removes whole looks and costs its share.
- **The group spans are the largest the profiles allow**, not the spans
  in use. A group spans its width times its word: 35 s for seven 5 s
  words and 143 s for seven 20.48 s words. The width is two to seven by
  profile (correction 2 above).
- **"Costs every word of the group the same share" holds for a loss long
  against a stripe.** For words of few long tones under repeated fades
  shorter than a word, striped words need 0.2 to 1.8 dB more margin
  than unstriped words in the cases calculated (CALC §2, Table E).
- **"Nothing rebuilds" describes the present structure.** A code across
  words would rebuild lost words; none exists today (note 90 §5.5).

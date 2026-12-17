# Morse code decoder research (Opus 5.5 pass)

This directory holds a literature and public-data research pass on decoding
real, often sloppy, Morse code (CW), compiled on 2026-12-17. It starts with the
phenomenon itself: how people send Morse, how instruments and motor timing
shape it, how people read it, and what the radio and equipment channel does to
it, from moderate through worst-case conditions. It then assesses machine
decoding, content and context modelling, available data, and possible
implementations.

This is research material. Nothing here was implemented or tested in this
repository. The implementation options are hypotheses, and better designs and
better sources may still be found. Correct and cross-reference this material
rather than pruning it.

## Start here

| Document | What it answers |
| --- | --- |
| [00 — phenomenon and literature synthesis](00-phenomenon-and-literature-synthesis.md) | What the literature establishes about sending timing, instruments, human reception and the channel; how thoroughly each part was studied; a combined moderate/hard/worst-case scenario taxonomy; unknowns; requirements the phenomenon places on a decoder |
| [01 — decoding approaches and implementation options](01-decoding-approaches-and-implementation-options.md) | What machine decoders have demonstrated; where context helps and where it harms; what data exist; ten candidate designs, all hypotheses; a benchmark and data-collection plan |

## Research notes

Each note is organized by key question (takeaway, cited findings, inferences,
gaps), labels every number (measured, derived, modelled, theoretical,
anecdotal or claimed) and classifies every source.

| Note | Subject |
| --- | --- |
| [10](research_notes/10-hand-sending-timing-measurements.md) | Measured timing of hand-sent Morse: ratios, jitter, drift, failure modes, fist identification |
| [11](research_notes/11-keying-instruments-and-motor-timing.md) | Straight keys, bugs, paddles and keyers, machine-sent imperfections, motor-timing science; a generative model per instrument class |
| [20](research_notes/20-human-reception-and-cognition.md) | Human perception, learning, confusions, copy thresholds in noise, human versus machine |
| [30](research_notes/30-channel-and-equipment-impairments.md) | HF fading, Doppler, echoes, noise, crowding, transmitter and receiver artifacts, FM repeater IDs, other paths; theoretical detection limits |
| [40](research_notes/40-machine-decoding-literature.md) | Machine decoders from 1959 to 2026, their evaluations and the theory of the problem |
| [50](research_notes/50-content-and-context-modelling.md) | QSO and contest structure, fixed messages, callsign statistics, language-model decoding methods and risks |
| [60](research_notes/60-data-sources-and-datasets.md) | Timing-record formats, datasets, recordings with ground truth, RBN and contest logs, simulators |
| [70](research_notes/70-usage-prevalence-and-premises.md) | Mode prevalence, spectral and energy efficiency, speeds, automatic and non-amateur Morse |

The [calculations/](calculations/) directory holds small standard-library
Python programs and their outputs. They back the values labelled
[derived] or [theoretical] in the notes, and the notes state their
assumptions. Their filename prefixes match the note numbers.

## Main conclusions

- **Not as thoroughly studied as expected.** The channel, noise,
  psychoacoustics and laboratory motor timing are well studied, but mostly for
  other purposes. International Morse hand-sending timing rests on about five
  bodies of work:
  - Bell's 1975 and 1977 Naval Postgraduate School theses, including the
    inaccessible 1976 TSC report that Bell summarizes;
  - Hagger's 1979 thesis on intercept tapes;
  - the 2026 TEMPO off-air measurements;
  - single-sample analyses;
  - assistive-technology papers, which report recognition rates only.

  No designed study has recorded key contacts across a defined population of
  operators and instruments.
- **What the evidence agrees on.**
  - Hand-sent timing is specific to each operator and changes over time.
  - It drifts in speed at the word and segment level.
  - Its jitter depends on position within the character.
  - Within-recording variation dominates: 84% of the word-to-word dash:dot
    ratio variance in TEMPO lies within recordings.
  - The within-word dot–dash correlation, fatigue, effects of text type and
    error-sign frequencies have not been measured.
  - Off-air timing data mix the sender with the channel and the detector.
- **Machines and humans.**
  - Machines copy keyer- and computer-sent Morse acceptably, and hand-sent
    Morse much worse.
  - Every assessment from 1975 to 2026 agrees, but no controlled modern test
    on a shared real hand-sent corpus has measured the gap.
  - Bell's joint Bayesian decoder still left about 11–14% letter error for
    poor senders at high SNR, in simulation and without linguistic context.

## The user's three proposed improvements

| Proposal | Finding |
| --- | --- |
| Common words, abbreviations and phrases | Strongly supported for procedure, contest exchanges and fixed messages (repeater IDs, beacons, fox-hunt transmitters, navaid idents). Moderately supported for conversational text, but no published corpus of real CW QSO text was found. |
| Choose content hypotheses from context and behavior | Helpful where traffic is formulaic. A naive typical-content prior is harmful for callsigns, serial numbers, names and reports, which carry the information. In CQ WW CW 2013, 43.7% of unique logged calls were genuine rare stations. Safer context comes from repetition within the transmission, per-station state and turn grammar. The only measured Morse language-model gain found is a hobby project's 11.4% relative character-error reduction on machine-timed prose, alongside documented harms. |
| Curated archives of polite on/off timing records | Not found. The on/off millisecond record format exists in CWCom, MorseKOB, Vail and PyKOB, but no curated archive was found. Polite machine-sent Morse can be synthesized from text. Human-sent timing with ground-truth text is the scarce resource. The best public sources are the `cw-morse1` dataset (December 2026, measured from audio, consensus labels), TEMPO 2026, and HamSCI SEQP 2017 I/Q aligned with contest logs and RBN spots. |

The background premises are assessed in
[00 §8](00-phenomenon-and-literature-synthesis.md) and
[01 §2](01-decoding-approaches-and-implementation-options.md):
- **PSK31 at least as common as Morse:** contradicted by every mode-share
  dataset found from 2006 on (1998–2005 is unmeasured).
- **Comparable spectral efficiency:** same order of magnitude, but CW is about
  3–5 times lower per hertz.
- **Basic decoders handle sloppy Morse poorly:** supported, but never
  quantified.
- **Firmware Morse IDs:** supported as regulated practice, with no count of how
  common they are.

## Limits of this pass

- **Search budget.** The session's shared web-search budget ran out while the
  notes were being written. Each note and both reports separate topics that
  were not searched from topics that were searched without result. Their
  absences are graded accordingly. The largest unsearched areas are:
  - trade-magazine measurements of fists and swing styles (QST, QEX, CQ,
    RadCom, SPRAT);
  - chirp, hum and backwave magnitudes;
  - FM capture and picket-fencing measurements;
  - fatigue and tremor effects on keying;
  - patents and commercial decoder internals;
  - non-US identification rules.
- **Inaccessible sources.** DTIC returned HTTP 403 for every report requested.
  The 1976 TSC report, the Gold, Blair and Guenther full texts, and several
  psychology papers were not accessed. Values from them come only through
  secondary sources and are marked as such.
- **Citation check.** All 229 DOI strings in the notes were checked against
  the doi.org handle API on 2026-12-17. 228 resolved. The remaining one was a
  mistyped prefix in note 30, now corrected there. The one DOI that appears
  only in the reports also resolves. The researchers matched titles against
  Crossref for most DOIs.

## Cross-reference to older repository research

[00 §12](00-phenomenon-and-literature-synthesis.md) records one issue in
research outside this directory, which was not edited:
[Fable-5.2 chapter 50](../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md)
§6 gives an impulse response of about 0.25 s for a 250 Hz filter, where order
1/B ≈ 4 ms is expected. Whether the figure was mistranscribed from Le Vine
(NASA TM-87788) or is stated there under other conditions was not checked.

## Material lifecycle

- **Kept as research material:** the notes, reports and calculation programs
  with their outputs.
- **Not stored:** bulk inputs that can be downloaded again. Each calculation
  output records its source so it can be rerun. These inputs are:
  - Reverse Beacon Network daily archives;
  - `MASTER.SCP` release 2026.12.11;
  - the Club Log `modes.csv`;
  - HamSCI SEQP logs;
  - the `smacof` package's `morse2` dataset.
- **Discarded:** temporary downloads used during the pass were kept only in a
  session scratchpad.

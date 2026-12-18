# Brief shared by the synthesis notes

17 December 2026 · written by the coordinating session after the evidence
reviews returned, and kept so that each note's scope can be read against what
it was asked. Read [`research-brief.md`](research-brief.md) first for the
project context and the evidence labels.

## What a synthesis note is

The reviews in this directory hold the evidence in full, each about 6,000 to
12,000 words. A synthesis note is the shorter document a reader opens first:
it states what the evidence supports on one question, from moderate through
worst case, in the modem's own terms, and says plainly what is not
established. It is written from the reviews and from the theoretical
calculations in [`../calc/`](../calc/README.md). It adds no new facts.

## Rules

**Sources.** Use only the reviews named in your brief, the other reviews where
your brief points to them, the calculation outputs in `../calc/`, the review
scripts' outputs in `scripts/`, and the repository's own documents for the
modem's terms (start from
[`review-matrix-modem-repository-context.md`](review-matrix-modem-repository-context.md)).
Do no web research: the session's search allowance is spent. If a fact you
need is not in those sources, list it under what is not established; do not
supply it from memory.

**Every figure keeps its label and its trail.** After each quantitative or
factual claim give the evidence label the review gave it (`[measured]`,
`[derived]`, `[modelled]`, `[standard]`, `[documentation]`,
`[operator report]`, `[review inference]`), the count behind it where the
review gives one ("one satellite, two passes"), and a link to the review
(file, and section anchor where one exists). Where the review links a primary
source for the claim, carry that link too, copied exactly. Never retype or
alter a DOI or arXiv identifier. Figures from `../calc/` are `[modelled]`
(theoretical) and cite the output file and table.

**Reconcile, do not average.** Where two reviews, or a review and a
calculation, give different figures for the same thing, show both and say why
they differ (different assumptions, different geometry, one unit against a
survey). Known examples: overhead Doppler rate at 400 km is 201 Hz/s at
435 MHz with Earth rotation ignored and 185 Hz/s for a 51.6° prograde orbit
seen from 40° N; several reviews use 435.5 or 435.6 MHz where the
calculations use 435.1 MHz.

**Do not overstate.** Ranges, not single typical values. Say how many units,
passes or days stand behind each figure. A source not found is not evidence of
absence: the reviewers' web searches were cut short by a shared session limit
and each review lists what it could not search or open. Carry the important
"not opened" items into your note's limits. Do not recommend a design; state
what the evidence allows and rules out. Possible implementations are collected
in a separate note and must not be presented as settled or best.

**The modem's terms.** Use the repository's words: tone, cell, hold, word,
copy, block, profile, spacing, tone rate, Doppler/delay spread declaration,
carrier offset, drift, slew. Use these terms consistently across notes:

- *one-way*: one hop between a ground station and the satellite;
- *loop*: a station's own signal returned to it through the transponder;
- *link*: station A up, station B down;
- *translation oscillator*: the transponder's frequency-conversion oscillator;
  its error moves every signal in the passband together;
- *timing error* (δt): the amount by which the predicted Doppler curve is early
  or late, whatever the cause (along-track orbit error, computer clock,
  station position along the track, audio or radio-control latency);
- *residual*: what is left after the predicted Doppler has been removed;
- *pedestal*: the transponder's own noise as radiated on the downlink.

**Style.** Follow the existing notes of this kind, for example
`/home/user/___quick/p/_cur/dataPump/pumpModem/_ref/oscillator/Fable-5.2/31-tcxo-transceivers.md`
(read it as a model of tone, structure and labelling). Title; one line with
the date, the kind of evidence, and "research only: no modem code changed";
a short orientation paragraph; sections with sentence-case headings; tables
for moderate / severe / worst case where they help; then
`## What this note does not establish` and `## Open questions`. Plain,
measured prose; define a term where it first appears; no promotional language.
Paraphrase sources; no quotation over fourteen words. Relative links only
(the note lives in `_ref/satellite/Fable-5.2/`, the reviews in `reviews/`,
the calculations in `calc/`). Length 1,800 to 3,500 words.

**Sibling notes** (link to them where a topic belongs there instead of
repeating it):

| File | Subject |
| --- | --- |
| `10-doppler-over-a-pass.md` | Kinematics: shift, rate, higher derivatives, two hops, time scale |
| `20-orbit-prediction-and-timing-error.md` | How good predictions are, how they fail, clock and position |
| `30-satellites-and-transponders.md` | Which satellites exist, their oscillators, beacons and quirks |
| `40-propagation-fading-and-noise.md` | Scintillation, Faraday rotation, spin, multipath, noise |
| `50-link-budget-coexistence-and-rules.md` | What reaches an omni antenna, power sharing, guidelines, regulation |
| `60-station-radio-clock-and-control.md` | The IC-7100 station, stepped tuning, latency |
| `65-receiving-under-residual-doppler.md` | Estimation limits, search structures, M-FSK loss |
| `70-compensation-routes-against-the-evidence.md` | The four routes weighed |
| `80-situations-moderate-to-worst.md` | Combined error budgets by situation |
| `85-satellite-tab-data-and-software.md` | Data sources, formats, propagators, user-interface precedents |
| `90-possible-implementations.md` | Options, with what could go wrong |

**Output.** Write exactly one file, the note named in your brief, in
`/home/user/___quick/p/_cur/dataPump/pumpModem/_ref/satellite/Fable-5.2/`.
Create or edit nothing else. Do not commit.

**Your final message** (200 to 350 words): contradictions you found between
sources; figures or caveats in the reviews that you chose to leave out and why;
anything in the index below that the reviews contradict; and links you could
not make resolve.

## Index of cross-cutting figures

An index only. Verify each against the review or output named before using it;
the review is the authority, this list is not.

Kinematics, `../calc/doppler_pass_kinematics.out.txt` and
`../calc/README.md`:

- one-way shift about ±2.9 to ±3.5 kHz at 145.9 MHz and ±8.6 to ±10.4 kHz at
  435.1 MHz for 400–1500 km orbits; largest rate at closest approach on an
  overhead pass 185, 159, 129, 92, 56, 43 Hz/s at 435.1 MHz for 400, 500, 600,
  800, 1175 × 1510 (perigee) and 1450 km; second derivative 2.85, 2.03, 1.35,
  0.70, 0.28, 0.17 Hz/s²; low passes have about 40 % of the overhead rate;
- co-located stations through an inverting 145.9/435.1 MHz transponder see the
  shift of a 289.2 MHz carrier; non-inverting, of the sum;
- time scale up to ±24 ppm one-way; one-way delay 1.4 to 15 ms;
- timing error leaves (rate × δt) offset and (second derivative × δt) drift:
  at 500 km overhead and 435.1 MHz, 16 Hz and 0.2 Hz/s per 0.1 s;
- low-perigee elliptical examples (no such amateur transponder exists) reach
  293 to 421 Hz/s at 435.1 MHz with perigee overhead.

Tone loss, `../calc/tone_loss_under_residual_doppler.out.txt`: drift sweeping
β = r·T² bins in a tone costs 0.24 dB at β = 1 and 4.0 dB at β = 4; a quarter
bin of static error costs 0.9 dB.

Shared visibility, `../calc/shared_visibility.out.txt`: windows per day and
waits between windows for two stations; longest waits of 10–13 hours for one
satellite.

From the reviews (as their authors summarised them):

- orbit prediction: error almost all along-track; 1 km ≈ 0.13 s; about
  1.5 km/day growth above 700 km; at 450–600 km medians of 3–5 km at one day
  and 16–100 km at seven; storms add seconds within days; amateur-group
  element age median 11.5 h (one snapshot); five-digit catalogue numbers ran
  out on 11 July 2026;
- satellites: six linear transponders reported in use in mid-December 2026;
  RS-44 and QO-100 continuous with a beacon; FO-29's licence covers CW and SSB
  only; twenty re-entered since March 2023;
- oscillators outside the orbit model: FO-29 translation 3.6–4.2 kHz high (one
  pass); FUNcube passband moves up to 15 kHz with temperature; RS-44 showed
  200–350 Hz of wander under computer correction (two passes, one operator);
  two ±0.5 ppm stations can differ by 291 Hz on a V/U transponder;
- station: IC-7100 has no satellite mode and is not full duplex; minimum power
  about 1–2 W; turnaround 30/22 ms; DDS and multipliers with no PLL; CI-V
  19,200 baud; no external reference input;
- practice: computer tuning is a staircase (1 Hz granularity, 1–10 updates per
  second); 3GPP NTN budgets ±0.1 ppm after pre-compensation;
- link: an omni station is downlink-limited; a signal 15 dB under the pedestal
  reaches an omni at about 3–16 dB-Hz (modelled, assumed transponder gains);
- estimation: 1 dB grid steps of 0.52/T in frequency and 4.1/T² in rate;
  the Mars-landing tone links as the closest precedent;
- refinement: one pass at one station fixes the time of closest approach and
  one range-like quantity; time bias and constant offset separate only over
  the curved part of a pass; no precedent found for a user sounding a
  low-orbit amateur transponder or using other users' signals.

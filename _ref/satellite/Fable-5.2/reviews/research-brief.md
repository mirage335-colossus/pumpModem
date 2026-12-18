# Research brief shared by the evidence reviews

17 December 2026 · written by the coordinating session before the reviews were
commissioned, and kept so that each review's scope can be read against what it
was asked. Each review also reproduces its own key questions.

## What is being studied

Data Pump is an open-source native C++ radio modem application. Its Matrix
Modem is a weak-signal M-FSK modem:

- one constant-amplitude tone at a time on a frequency lattice inside an
  ordinary SSB audio passband (about 2.2 to 2.8 kHz);
- tone spacing and tone rate chosen independently from 6.25, 15.625, 31.25 and
  62.5 Hz (125 Hz spacing as an exception); the reference one-cell tone lasts
  160 ms at 6.25 Hz; a ten-bit word takes about 5 to 13 s at the HF reference
  profile, and much longer holds exist for very weak links;
- the receiver searches timing, UTC address, carrier offset, drift and spread
  hypotheses and combines per-tone energy and coherent windows; a spacing of at
  least twice the declared Doppler width is the planning rule;
- it is used with ordinary SSB transceivers through their audio interfaces.
  For now the radio is an Icom IC-7100 (±0.5 ppm TCXO), controlled from a
  computer.

The user wants to use this modem through amateur-radio SSB (linear)
satellite transponders, with omnidirectional antennas at both stations, as a
very reliable and convenient low-rate paging-like service, at power low enough
not to noticeably occupy the transponder for other amateur users.

The obstacle is the extreme and rapidly changing Doppler shift of satellites.
Four compensation routes are under study:

1. open-loop prediction from the station's location and orbit predictions made
   hours or days ahead (preferred by the user);
2. the measured Doppler of the satellite's beacon, where there is one;
3. a radar-like transmission and reception through the satellite, used
   sparingly, with the result used to update the predictive orbit model so
   other users are not bothered more than necessary;
4. the transmissions of other users of the satellite.

The user's instruction for this pass: research first. The problem is to be
approached through a very serious, extensive understanding of the chaotic,
complex natural phenomenon and of the operating situations from moderate
through worst case. Document what the academic literature supports and what
implementations are possible, without overstating any implementation; better
ones may exist.

## Rules for every review

**Date.** Today is 17 December 2026. Satellite status, element formats and
software change quickly: give the date of each status source.

**Output.** Write exactly one Markdown file, at the path given in your brief,
under `/home/user/___quick/p/_cur/dataPump/pumpModem/_ref/satellite/Fable-5.2/reviews/`.
You may also save small scripts that reproduce numbers you derive, with their
output, as `reviews/scripts/<your-review-name>-<what>.py` (stdlib-only Python
run as `python3 -I`, or standard-library C++; the host has no numpy or scipy)
and `...out.txt`. Create or edit nothing else in the repository. Do not commit.
Use `/tmp/claude-1000/s/569087198149/scratchpad/<your-review-name>/` for
temporary files and downloads; run Python that reads downloaded files with
`-I`.

**Privacy.** Send nothing about the user or this project to any outside
service. Use a generic client name if a service asks for contact details.

**Evidence labels.** Put one after every quantitative or factual claim:

- `[measured]` a real system measured against a stated reference
- `[derived]` computed from stated inputs (show the arithmetic or script)
- `[modelled]` from a simulation or theoretical model
- `[standard]` a standard, recommendation or regulation
- `[documentation]` a manual, datasheet, source code or operator document
- `[operator report]` an individual's account, forum post or blog
- `[review inference]` your own reading across sources

Add the unit count where it matters ("one satellite, one pass").

**Sources.** Prefer peer-reviewed literature, standards bodies (ITU-R, CCSDS,
3GPP, IARU), agency reports and theses; then well-documented amateur technical
sources (AMSAT Journal and symposium proceedings, AMSAT-DL, AMSAT-UK, software
manuals and source code); then operator reports, marked as such. Link every
source. Mark each as **opened** (you read the relevant part), **abstract
only**, or **second-hand** (cited through another source, which you name).
Give a DOI or arXiv identifier only when you saw it on the publisher, Crossref
or arXiv page; never build one from a pattern. All identifiers will be checked
by script afterwards.

**Do not overstate.** Report ranges from moderate through severe to worst
case, not a single typical value. Say how many units, passes or days stand
behind a figure. Report disagreements between sources. A source not found is
not evidence that none exists.

**Copyright.** Paraphrase. Do not reproduce passages; any quotation must be
under fifteen words and attributed.

**Structure of the review file.**

1. `# Review: <topic>` and a line with the date, scope and how the search was
   done (roughly how many searches and pages).
2. A short summary of the most important findings.
3. Findings by sub-topic, with tables of key numbers (moderate / severe /
   worst case) where they help.
4. `## Implications for the four compensation routes`: modest, stating
   uncertainty; options and constraints, not recommendations.
5. `## What this review could not establish`.
6. `## Sources`: grouped, each with its mark, plus `### Not opened` listing
   what was paywalled, refused or not found.
7. `## Brief`: the key questions you were given, reproduced.

Aim for depth: roughly 3,000 to 7,000 words, more if the material warrants.

**Your final message** to the coordinator: 300 to 500 words with the most
important numbers, surprises, contradictions between sources, and gaps. The
file is the deliverable; the message is the index to it.

# Methods, data and publication notes

[Working manuscript](README.md) · [Decision and fixture record](case-record.md) ·
[Manifest](sources.csv) · [Observations](cases.csv) · [Analysis](reproduce.py)

## What the evidence can answer

The appropriate primary discipline is empirical software engineering, with
software testing and human–AI interaction as the topics. The modem supplies
a setting in which a plausible program output can still be wrong. A
case-study or experience-report venue would allow readers to inspect how
requirements were refined, what changed in the tests and which competing
explanations survived. A communications performance paper would require a
different sample and independent channel validation.

The case is one development conversation and its associated repository.
The unit of interpretation is an **operator decision**. The 13 episodes
in the [case record](case-record.md#decisions-preserved-from-the-conversation)
are a retrospective selection. Keep an episode when a stated risk or
constraint can be connected to a rule, a test, an observation or a
subsequent challenge. Group related follow-ups under the same question.
Include failures of the test design and limitations that survived a change.
This selection favors traceable decisions. It cannot measure how often
suggestions were useful, who wrote most code or what unreported work cost.

Use these distinctions when quoting the record.

| Evidence | What can be asserted | Example |
|---|---|---|
| Operator request | Desired behavior, terminology or priority | Keep the routine suite a practical single pass |
| Submitted observation | What a particular report displayed | A32 contains four exposure shortfalls |
| Review or assistant interpretation | A hypothesis that needs checking | A lower GPU assignment share may indicate a scheduling problem |
| Inspected implementation | A rule at the named revision | How the harness checks late entry into a lead-in |
| Recorded investigation | A result with the original experiment's scope | Receiver versions compared on the same overlapping signals |
| Derived result | A calculation that can be repeated from these files | A28 minus A26 planned loss by matched label |

When evidence conflicts, preserve both observations and identify the
distinguishing condition. For example, join a miss to a fixture by its
opening and seed before comparing outage positions. A similar band name
and loss are insufficient. In a draft, attribute a reported inference to
its source even if it agrees with a local calculation. Several sources
describe the same events.

## Corpus and extraction

A01–A33 enumerate the 33 named plain-text submissions in their order
in the conversation, including order within a message. This order does
not establish run dates. The manifest distinguishes nine reviews and 24
log submissions. A33 and A32 have identical SHA-256 digests. Count A32
once. No fuzzy matching or grouping by similar pass results was applied.
The 23 remaining log files comprise 21 suite reports and two failure
extracts. The two separately preserved [inline observations](case-record.md#failure-records-that-can-still-be-located)
are outside this sample. Screenshots, commands, review tables, development
replays reported in repository notes and new local checks add no rows.

For each distinct log, take every line carrying the explicit verdict
`Passed` or `Failed` between middle dots. Associate it with its preceding
suite or round heading. Use the following scheduled-interruption line in
the twelve Sub9 exports. Keep a failed row even if its explanation later
changes. Do not impute a result for a queued, skipped, omitted or
unreported case. A failure-only extract with zero visible passes says
nothing about the number of successful trials. The extractor implements
these historical formats only.

| File and field | Meaning |
|---|---|
| `sources.csv` · `source`, `kind`, `review_title` | Stable local label, material type and title for narrative reviews |
| `sha256`, `duplicate_of` | Digest of original bytes and first identical submission, if any |
| `passed`, `failed` | Numbers of retained verdicts in that source. Blank for excluded material |
| `suite_wall_s`, `compatible_gpus`, `worker_lane_budget` | Reported suite elapsed seconds, compatible devices and software budget when printed. Availability does not establish execution |
| `cases.csv` · `source`, `line`, `round` | Source label and one-based line of the result in the original. A round is retained when explicit |
| `suite`, `condition` | Original group and spread or negative control. Historical names are preserved |
| `loss_db`, `data_duration`, `margin_db` | Planned loss, displayed DATA airtime including unit, and modeled margin before the logged interruption |
| `result`, `detail` | Original verdict and first diagnostic field. Exposure shortfalls are reduced to `incomplete exposure` |
| `case_wall_s` | Elapsed seconds for this case. Cases can overlap, so summing this field does not give suite time |
| `muted_tones`, `energy_margin_db` | Count of visits muted in the 32-visit word and remaining energy-only margin, extracted only for A11–A22 |

Blank numeric fields mean unavailable or outside the extraction scope.
All recorded numbers retain their displayed precision. A zero in a time
field can be a rounded value. Log line numbers refer to the original
UTF-8 text including headings and blank lines. Preserving only fields
needed for the analyses excludes raw user paths, device identifiers,
session links and key material.

## Reproducing the descriptive results

From this directory use Python 3.10 or later with the standard library.
No application build, access to a radio, cloud service or original
attachment is needed to analyze the retained data.

```sh
python3 reproduce.py
work=$(mktemp -d)
python3 reproduce.py --figure "$work/sub9.svg"
cmp sub9.svg "$work/sub9.svg"
```

The script checks source order, duplicate provenance, outcome counts,
unique row locators and case coverage. It prints the counts behind Tables
1–3, the matrix behind Figure 2 and details of the negative tests.
The expected first line is `33 submissions, 32 distinct files, 766 terminal rows`.
The SVG uses text and vector shapes. Figure 1 is editable Mermaid source
in the manuscript. Its alternative reading is that an operator defines a
risk and a pass condition, the software runs the scenario, and the team
checks the disturbance, detector and propagation assumptions separately
before saving the next test.

A custodian with the exact original files can additionally provide them
under their manifest labels, `A01.txt` through `A33.txt`, in a separate
directory. Use `python3 reproduce.py --originals /path/to/that/directory`.
The command verifies all 33 digests, reads the resource fields from the
log headers and compares every re-extracted observation with the CSV.
Resaving a file with different newlines changes its digest. The digests
permit comparison for someone with the originals. They cannot restore
the missing text. No private archive is distributed here.

### Figure 2 and the outage audit

Each column is one export. Each row is one reference and spread.
`P` and `F` denote reported passes and failures. The gap separates
the two exports that explicitly printed the revised energy-loss limit.

```text
Source A       11 12 13 14 15 16 17 18 19 20   21 22
TCXO None       P  P  P  P  P  P  P  P  P  P    P  P
TCXO Best       P  P  P  P  P  P  P  P  P  P    P  P
TCXO Moderate   F  F  P  P  F  P  P  P  P  P    P  P
OCXO None       P  P  P  P  P  P  P  P  P  P    P  P
OCXO Best       P  P  P  F  P  P  P  P  P  P    P  P
OCXO Moderate   P  F  F  F  P  F  F  F  F  F    F  F
```

The figure prints the muted visit counts in the corresponding cells.
The 14 misses have reported *post-interruption* energy margins of 6.17
to 9.50 dB. The inline Best miss I1 with 9.70 dB remaining was supplied
separately. It does not change that range.

For Table 2 use only A13–A20, the eight reports submitted together when
the operator challenged the interruption rule. The calculation is
retrospective. For each row set `M` to its *uninterrupted* modeled margin.
There was no additional sensitivity attenuation in this block. Compute
`floor(32 × (1 − 10^(−M/10)) / 3)`. Compare the actual muted count to
that integer, including equality within budget. The script verifies
that varying each printed margin by ±0.005 dB does not change the integer.
Of 14 cases above budget, seven passed and seven failed. Of 34 within,
32 passed and two failed. These are classifications of historical inputs.
A counterfactual outcome with a shorter interruption requires a replay.

### Planner comparison and failure extracts

Match A23, A26 and A28 on the exact pair `(suite, condition)`. Require
130 distinct pairs per export and identical key sets. Compare planned
losses in dB before looking at verdicts. The script reports the number
of changed pairs by configuration, minimum and maximum differences, and
the original no-spread durations. The plans vary in more ways than loss.
These observations cannot isolate the effect of GPS lock or hardware.

For A31 and A32, retain the tested condition and distinguish `False DATA`
from `incomplete exposure`. Timing in the former is the reported simulated
event time. The latter did not establish the required length of searched
silence. Interpreting them as identical reception errors would distort the
result. Do not pool reports, infer an opening rate per day or compute
confidence intervals assuming independent repetitions.

## Checking the software record

From the repository root use the pinned source tree for implementation
claims. The relative links in the manuscript point into the reader's
checkout and can move as the project evolves.

```sh
base=f85eca35ac53a30b32234a941e651e19489878a0
git show "$base:src/gui/matrix/test_suite.hpp"
git show "$base:src/gui/matrix/test_suite_plan.hpp"
git show "$base:docs/matrix-modem.md"
git show --stat befe360e
git diff 563073e8 "$base" -- tests/test_gui_matrix.cpp tests/test_wasm_runtime.mjs
```

Table 4 is a separate manual linkage. Read the source line indicated in
the table and the outage immediately below it when present. Match the
UTC value and propagation seed to the named test. Remove C++ digit
separators when comparing integers. For EME use the suffix opening. For
A21 and A22 compare the gap in seconds across the change in visit length.
The case record preserves the matching keys that the smaller CSV omits.
Verifying the original transcription independently requires the source
logs. No temporary encryption key or background samples are available
for bit-identical replay.

For the native checks use the [build guide](../../../docs/building.md)
with the source at the pinned revision. After configuring the normal
`build/dev` profile with `./build.sh`, the targeted commands are

```sh
cmake --build build/dev --target test_matrix_simulation test_gui_matrix
build/dev/test_matrix_simulation --sub9
build/dev/test_gui_matrix --eme-suite
build/dev/test_matrix_simulation --coherent-openings
```

All three checks passed locally during preparation of this record on
17 December 2026. The CSV analysis and optional comparison with all
original submissions also passed. These are checks of selected surviving
regressions and transcription. The historical campaigns were not rerun,
and these checks make no GPU, field reliability or release qualification
claim.

## References and publication checks

The following works address the study design, the test oracle problem
and the relationship to research on code generation. They do not
independently validate the project's measurements.

1. Per Runeson and Martin Höst (2009). [Guidelines for conducting and reporting case study research in software engineering](https://link.springer.com/article/10.1007/s10664-008-9102-8).
   *Empirical Software Engineering* 14, 131–164.
2. Earl T. Barr, Mark Harman, Phil McMinn, Muzammil Shahbaz and Shin Yoo
   (2015). [The Oracle Problem in Software Testing: A Survey](https://doi.org/10.1109/TSE.2014.2372785).
   *IEEE Transactions on Software Engineering* 41(5), 507–525.
3. Jiawei Liu, Chunqiu Steven Xia, Yuyao Wang and Lingming Zhang (2023).
   [Is Your Code Generated by ChatGPT Really Correct? Rigorous Evaluation of Large Language Models for Code Generation](https://proceedings.neurips.cc/paper_files/paper/2023/hash/43e9d647ccd3e4b7b5baab53f0368686-Abstract.html).
   *Advances in Neural Information Processing Systems* 36.
4. Sarah Fakhoury, Aaditya Naik, Georgios Sakkas, Saikat Chakraborty and
   Shuvendu K. Lahiri (2024). [LLM-Based Test-Driven Interactive Code Generation: User Study and Empirical Evaluation](https://doi.org/10.1109/TSE.2024.3428972).
   *IEEE Transactions on Software Engineering* 50(9), 2254–2268.
5. Moritz Mock and Barbara Russo. [Vibe Coding: An experiment with test-driven development](https://link.springer.com/article/10.1007/s10664-026-10950-z).
   *Empirical Software Engineering*, published online 9 October 2026,
   assigned to volume 32, article 40 (2027).

### Before submitting a manuscript

- Confirm permission to quote the conversation, redistribute any extracts
  and identify the project. Verify attribution of supplied reviews and the
  applicable research ethics and venue requirements. The excerpts and
  digests can be linkable to the original material.
- Identify accountable human authors and their actual roles. Disclose
  AI assistance in development, reconstruction, writing and data analysis.
  Do not infer model versions, person-hours or division of labor from Git
  authorship. Resolve funding, conflicts and data availability explicitly.
- Have another reader trace the decisions against the authorized originals,
  check the omitted cases and report disagreements. The reconstruction has
  no independent annotation or blinded adjudication. Check terminology
  with the operator and preserve any disagreement with the interpretation.
- Freeze the cited revision and research materials separately at submission.
  The software revision precedes the manuscript. Provide a permitted,
  persistent artifact location and record precisely which data are shared.

A stronger causal question would require a new study. One possible design
would allocate comparable maintenance tasks to AI-assisted teams with
operator-curated tests or equally resourced automatically generated tests,
counterbalancing task order and fixing model access and time budgets.
Use unseen defects and blinded assessment of correct repairs, collateral
regressions, test maintenance effort and elapsed time. To isolate the
effect of AI assistance itself, vary access to AI separately. This
proposal concerns a future study and leaves the operator's one-pass
workflow intact.

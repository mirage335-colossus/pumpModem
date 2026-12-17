# What counts as a pass? Human curation of regression tests during AI-assisted modem development

**Working manuscript and research materials · Empirical software engineering · 17 December 2026**

This is a retrospective, embedded single-case study of Matrix Modem in Data Pump.
The [case record](case-record.md) preserves the operator's decisions and the
links from reported failures to executable tests. The [methods and data guide](methods.md)
provides the source inventory, extraction rules, reproducible analyses, and
publication checks. The evidence stops at Git revision
`f85eca35ac53a30b32234a941e651e19489878a0`. Later software changes should
be studied separately.

## Abstract

Who decides what a coding assistant must get right when the software
operates in a noisy, changing environment? We trace how one operator and
an AI coding assistant developed regression tests for a weak-signal modem.
We compare selected exchanges with repository history, native test fixtures
and 766 terminal result rows extracted from 23 distinct supplied log files.
The operator specified operating conditions, revised the disturbance budget,
and separated expected reception from tests in which the receiver should
remain silent. Applying a clarified interruption rule to 48 earlier rows
identified 14 excessive interruptions. Seven of nine misses exceeded that
budget. Two occurred within it. The distinction motivated separate checks
of the simulator and receiver. In another case, a clean 130-row report
coexisted with unresolved questions about which operating conditions the
planner had accepted. We give concrete examples of preserving a failure's
geometry while renewing its noise, testing competing explanations, and
retaining counterexamples after a change. The record supports an account
of how human judgment shaped what software tests could detect. It cannot
estimate the causal effect of AI assistance or human curation on
productivity, defect frequency or radio reliability.

**Keywords** — software testing, test oracles, human–AI collaboration,
regression testing, simulation validity, empirical software engineering

## 1. The problem

A radio receiver can pass every test by being tested on easier links.
A simulator can fail a sound receiver by interrupting the transmitter
longer than intended. A receiver can also improve its apparent sensitivity
by accepting noise. All three possibilities arose in the development
discussion. Each calls for a different check.

Matrix encodes data in ten-bit words using frequency-shift keying (FSK).
The receiver searches for a sequence of expected tones across uncertain
arrival times, frequencies and clock errors. It has to recover the intended
word at the correct scheduled address and recognize the end of a message
from observed quiet. The software also chooses an operating profile from
the declared equipment and link conditions. A change to this planner can
alter the difficulty, airtime and computational cost of a test before a
receiver processes a single sample.

The operator repeatedly asked that the user-facing suite remain “a one time
pass/fail test usually used by users as a quick regression test on their own
hardware”. The same operator also wanted rare failures to surface during
unattended repetition. How the project reconciled these requirements is
central to the case.

### Research questions

1. **Specification.** Which decisions did the operator supply that a request
   to make the receiver pass would have left unspecified?
2. **Diagnosis.** How did developers distinguish faults in a test, a receiver,
   and a model of the operating environment?
3. **Maintenance.** Which features of an observation survived as repeatable
   regression checks, and which sources of uncertainty remained?

## 2. Relationship to existing work

A test oracle determines whether an observed execution is acceptable.
[Barr et al.](https://philmcminn.com/publications/barr2015.pdf) describe the
cost of supplying that judgment, including the role of people when a
formal specification is incomplete. Here the operator helped define both
the inputs and the distinctions the oracle needed to make.

[TiCoder](https://arxiv.org/abs/2404.10100) studied interactive clarification
of programmer intent through tests, including a study with 15 programmers.
[EvalPlus](https://proceedings.neurips.cc/paper_files/paper/2023/hash/43e9d647ccd3e4b7b5baab53f0368686-Abstract.html)
showed how expanding test inputs can expose incorrect generated programs
and change model rankings. Automated expansion is a credible alternative
for exploring a *specified* space. In this case the operator repeatedly
changed the space itself, including what counts as an admissible interruption
and when to require silence.

[Mock and Russo](https://link.springer.com/article/10.1007/s10664-026-10950-z)
compare human and conversational-model workflows in test-driven development.
They report different strengths for rapid implementation and test organization.
Their comparison motivates keeping development speed and test quality separate
here. This record follows one evolving application. It does not establish a
controlled comparison of workflows, or that tests always preceded implementation.

## 3. Case and method

Following the case-study guidance of
[Runeson and Höst](https://link.springer.com/article/10.1007/s10664-008-9102-8),
the case boundary is the development of Matrix's operator-run suites and
associated checks in a single extended conversation. The embedded units
are **decisions** such as changing an outage budget or requiring an
unrelated-key control. The 766 rows are observations nested within those
decisions. They are neither 766 developers nor 766 independent experiments.

We reconstructed the sequence from user requests, pasted critiques and
logs, Git changes, maintained experiment notes, and executable checks.
An episode qualified for detailed treatment when an operator decision
could be paired with a changed rule or a discriminating check. We retained
counterexamples and unresolved outcomes. We distinguish a request, a
supplied observation, an implemented rule and a recorded replay. A test
body alone establishes what the test asks. Its presence cannot establish
a historical pass.

The record includes nine narrative reviews and 24 log submissions. One
failure report was pasted twice. Exact-byte deduplication leaves 23 logs.
Table 1 describes the retained rows. The [source manifest](sources.csv)
preserves the counts and fingerprints. No original chat archive, private
keys, screenshots or machine identifiers are required to reproduce the
descriptive tables from the [case data](cases.csv).

**Table 1. Result rows in the supplied material, grouped by purpose.**
An extract containing only failures cannot supply the denominator of its
run. The table deliberately omits a pooled success percentage.

| Material | Distinct logs | Rows marked Passed | Rows marked Failed | Interpretation |
|---|---:|---:|---:|---|
| HF, four oscillator configurations | 5 | 260 | 0 | All five have 52 passes despite differences in cost and planning |
| Sub9, two oscillator configurations | 12 | 58 | 14 | Submitted examples under two interruption rules |
| All-band single passes | 3 | 386 | 4 | Same 130 case labels, differing plans and draws |
| EME lead-in failure extract | 1 | — | 3 | Successful cases absent by design |
| False Admissions, complete menu | 1 | 32 | 2 | Both failures were unrelated-key DATA |
| False Admissions, failure extract | 1 | — | 7 | Three false DATA events and four incomplete exposures |

## 4. How the suite was curated

The operator chose representative radios, propagation conditions, bandwidth
limits and use cases. A test case then asked the same native planner used
by the application to select a feasible waveform. The simulator rendered
the selected conditions. The receiver worked from the resulting samples.
The test harness compared receiver events with the intended transmission.

```mermaid
flowchart TD
    A["Operator identifies an operating risk"] --> B["Define a scenario and an expected outcome"]
    B --> C["Plan and simulate with the native application"]
    C --> D["Inspect decisions, exposure, cost and resource limits"]
    D --> E{"What might explain the result?"}
    E --> F["Test setup · recalculate the interruption budget"]
    E --> G["Receiver · compare two versions on the same samples"]
    E --> H["Channel · remove the restart or restore lost power"]
    F --> I["Retain the conditions, controls and remaining limits"]
    G --> I
    H --> I
    I --> B
```

**Figure 1. How operating concerns became regression checks.** The branches
show three investigations in this record. The loop is a retrospective
interpretation. Individual exchanges sometimes skipped a step or left
the explanation open.

The design separates four activities.

- **Ordinary reception.** Run each enabled case once per selected condition.
  Require the expected DATA, correct address, scored completion and no
  unexpected DATA or unplanned input gaps. A tuning test may join a lead-in
  late. Its success rule explicitly checks acquisition and the payload.
- **Negative controls.** With no intended transmission, a single admitted
  word or closure is a failure. A run that ends before the specified
  exposure is incomplete. Both can produce red rows, for different reasons.
- **Failure discovery.** Optional **Test to Fail** repeats until cancelled.
  It records failed rows and keeps status counters. The name can mislead
  readers into expecting a stop at the first failure.
- **Development investigations.** Replay a selected scenario, alter one
  condition where possible, and check both wanted and unwanted reception.
  These comparisons can be much more extensive than an operator's pass.

The [suite inventory](case-record.md#the-executable-design) distinguishes
the original one-run exports from later combinations of overlapping
transmissions, frequency hopping, filter settings and helper carriers.

### How the operator challenged the assistant

One exchange captures the distinction between answering a question and
choosing a useful test. The operator's message preserved both a question
about what “requires the daily carrier-motion model” meant and an earlier
explanation of a successful 176.2 dB simulation. The explanation allowed an unknown starting
frequency, swing and phase. A single daily curve still had to describe
the oscillator throughout a 9.71-day word. The operator supplied concrete
counterexamples, including changes in sunlight, airflow and heating by
nearby equipment. A subsequent request included a radio returning from
a power cycle at another frequency within tolerance.

The challenge changed what a developer needed to demonstrate. A receiver
could succeed on many randomized daily curves and still exclude physically
plausible motion. In a [separate calculation](../fsk-long-duration.md#daily-motion-search-and-spectral-loss)
for a 116.51-hour word, even a smooth 30-hour curve within the earlier
amplitude and slope bounds exceeded the allowed residual by about 74
times at one point. The project retained the earlier pass as conditional
and added [bounded drift and restart checks](../../../docs/matrix-modem.md#carrier-slew-without-a-prescribed-shape).
The human contribution visible here was specifying which variation the
model had to admit. The record does not identify the author of every
algorithm or establish how an unaided developer would have responded.

## 5. Findings

### 5.1 A specification error could explain some misses

The operator requested one random interruption per word, then clarified
that its size should follow the link margin. The earlier generator allowed
a loss of up to one third of *all* transmitted energy. The alternative
limits loss to one third of the energy above the modeled threshold.

For uninterrupted margin *M* in decibels after any test attenuation, the
threshold requires the fraction 10^(−M/10) of nominal energy. For *M* > 0,
the permitted muted fraction is therefore (1 − 10^(−M/10)) / 3. With *N*
equal-energy visits the generator rounds the product down to whole visits.
At 3 dB, five of 32 visits fit, compared with ten under the earlier rule.
This calculation assumes constant power and equal visit durations. A
positive energy balance cannot tell the decoder which observations survived.

![Twelve Sub9 exports by oscillator and spread, with mute counts and failures](sub9.svg)

**Figure 2. Interruption length and reported result in every supplied
six-case Sub9 export.** Numbers are muted visits out of 32. Dark cells
are failures. TCXO and OCXO denote temperature-compensated and oven-controlled
oscillators in GPS-disciplined references. Ten of the 14 misses occur
in the OCXO Moderate row. The dividing line marks a change in the reported
outage rule. The last two columns still contain misses. The columns were
selected for discussion and do not form a controlled time series.
[Text equivalent and construction](methods.md#figure-2-and-the-outage-audit)

**Table 2. Applying the later rule retrospectively to the eight logs
submitted together, A13–A20.** The 48 original results are preserved.
Reclassification concerns eligibility of the disturbance.

| Interruption relative to later limit | Passed | Failed | Total |
|---|---:|---:|---:|
| Within | 32 | 2 | 34 |
| Above | 7 | 7 | 14 |

These counts reproduce the [project's earlier audit](../../../docs/matrix-modem.md#test-suites)
from the pasted observations. The project also recorded two fresh-noise
replays for each of the seven excessive-interruption misses. Three of 14
recovered at the original lengths and eight of 14 at the capped lengths.
The examples were selected for failure and the noise differed. Shortening
the interruption left a substantive detection problem.

### 5.2 A failing case became an executable check

A later inline report described a Sub9 Best word with nine interrupted
visits, 9.70 dB of remaining energy margin and no decoded DATA. The
[fixture](../../../tests/test_matrix_simulation.cpp) named
`sub9_best_interrupted_acquisition` preserves its UTC opening, propagation
seed, outage position and payload. It also requires silence with an
unrelated key. The [experiment record](../../../docs/matrix-modem.md#sub9-waveform-and-carrier)
reports zero recoveries in five fresh-noise replays before the change
and 16 in 16 afterwards. Fifteen recoveries used a check of how consistently
energy occupied the expected tone positions. The transmission duration
and interruption stayed fixed.

A different Sub9 Moderate series illustrates why a single successful repair
is insufficient. The recorded receiver update changed recovery from 4/48
to 23/48 on varied cases. A subsequent change distributed observations
across 64 shorter visits in the same total airtime and recovered 48/48 on
that set. For two reported failures, the maintained regression doubles the
visit indices and lengths of the gaps to preserve their **physical times**.
Keeping the same integer indices would have halved the interruption.
These fresh-noise results describe the tested geometries. They do not
establish a field delivery probability.

### 5.3 A clean run did not settle the sensitivity question

Three all-band exports contain the same 130 pairs of suite and condition.
A23 and A26 list identical planned losses and report 128 and 130 passes,
respectively. A28 reports 128 passes. Relative to A26, the 39 higher
planned losses in A28 all belong to GPS-disciplined HF, VHF and UHF
configurations. All 91 other planned losses are unchanged. The operator
had asked Auto to recognize verified lock before communication. A28
declares that assumption explicitly. Other software and resource settings
also differed.

**Table 3. What changed when comparing two complete exports.** Ranges
are minimum and maximum differences in planned loss across 13 matched
spread labels per row. Airtimes are the displayed durations for the
no-spread case only. A day is 24 simulated hours.

| Configuration | A28 minus A26, dB | No-spread loss, dB | No-spread DATA airtime |
|---|---:|---|---|
| HF GPSDO | +0.9 to +14.2 | 179.8 → 194.0 | 9.7 d → 24.3 d |
| VHF GPSDO | +22.5 to +28.8 | 203.2 → 231.8 | 98.3 s → 12.1 d |
| UHF GPSDO | +24.7 to +31.1 | 200.8 → 231.8 | 98.3 s → 12.1 d |

The planner was willing to attempt substantially more difficult links,
sometimes by spending days on a word. Measuring receiver sensitivity would
require holding the profile, channel, available energy and acceptance
criterion fixed or explicitly estimating their trade-off.

### 5.4 Competing explanations changed the required evidence

**An interruption coincided with a deep fade.** A reported 201.4 dB UHF
miss included a large frequency change on return. Removing the jump still
gave a miss. The recorded simulated channel-center power was about 12.6 dB
below nominal. Restoring approximately the lost power recovered the DATA
and quiet with the jump present. The original failure remains a failure.
This comparison argues against attributing the whole result to the restart
search. [Channel diagnostics](../../../docs/matrix-modem.md#test-suites)

**An unrelated transmission defeated a high-margin link.** A nearby
Acoustic case had 69.77 dB modeled margin over background noise. A competing
station 20 dB stronger than the wanted signal still defeated it. In a
[development comparison](../../../_appraisal/algorithms-matrixModem/keyed-overlap/README.md#replay-checks),
two receiver versions processed identical captured complex samples. On 24
additional one-word captures the earlier version recovered 11 and the
updated version recovered all 24. Three-word messages at eight offsets
went from four to eight completions. The examples informed the repair.
A separate low-margin case still missed. A timing check on two unrelated
stations increased from 1.559 to 1.974 seconds of processing for 3.136
seconds of input. These observations preserve both the benefit and a cost.

**The receiver was meant to remain silent.** A31 records a clean noise
control on all 17 presets, yet the unrelated-key EME hobbyist XO and
Acoustic cases admitted DATA after 509.582 and 2.462 seconds. The
[coherent-opening investigation](../../../docs/matrix-modem.md#coherent-openings-under-strong-unrelated-transmissions)
used constructed interference, wanted-signal controls and fresh trials.
The ephemeral keys and noise were unavailable for an identical replay.
A separate failure-only extract, A32, contains three false openings and
four shortfalls in completed exposure. Treating all seven as false
openings would conflate receiver decisions with compute limits.

## 6. Interpretation and limits

The most informative human contributions concerned **what to hold fixed**.
An outage could change its representation while retaining physical duration.
A GPS-locked scenario could legitimately change the planner's assumptions
if the change was visible. For a detector comparison, holding the received
samples fixed made a stronger claim possible. For routine testing, fresh
noise kept the software from repeatedly seeing a favored realization.

This division of work suggests a practical design for AI-assisted maintenance.
Ask the operator to name a costly mistake and a condition that could conceal
it. Give the assistant an executable success rule, a failing example, and a
control that would expose an overly permissive repair. Preserve the original
outcome when the scenario is revised. Make the tests convenient enough to
run again. The [decision record](case-record.md) includes an example in
which the outdated expectation belonged to a GUI test itself.

Several rival explanations remain. An experienced unaided developer might
have proposed the same tests. Automated input generation might have found
other failures more cheaply. Both the test and receiver depend on shared
models, and tuning to known failures can improve those cases without
improving unseen ones. The operator selected the excerpts, developer notes
often describe the same observations, and the reconstruction was AI-assisted.
No independent coding, complete execution census, controlled productivity
study or over-the-air validation is available for this case.

## 7. Conclusion

In this record, human curation made three engineering decisions inspectable.
It specified which disturbances were fair, what the receiver had to reject,
and which conditions a later repair had to preserve. The strongest evidence
is the path from a reported failure to a changed check whose inputs and
success criteria can still be examined. The broader question of whether
this method outperforms alternative development workflows remains open.

[Reference details, authorship and publication checks](methods.md#references-and-publication-checks)

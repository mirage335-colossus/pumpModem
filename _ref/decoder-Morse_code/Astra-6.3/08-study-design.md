# A study that could separate the hand, the radio and the words

**Proposed study, not work already performed.** The [available-data audit](10-timing-audit.md) can describe accepted receiver annotations. It leaves three important causes confounded. A sender may produce an unusual interval. A channel may obscure it. A reader may choose an attractive spelling and draw its boundaries accordingly. The smallest useful new collection would measure the same event at multiple points and retain disagreement.

## Questions to settle in order

| Question | Decisive comparison | What would change the next step |
| --- | --- | --- |
| Is duration-only storage adequate? | Direct output, estimated run list, soft frames and waveform on the same events | If recoverable alternatives disappear in the runs, retain richer evidence for the affected cases |
| How variable is the physical sending? | Repeated operators, devices, phrases and positions, with direct transitions | If style changes across devices more than across people, condition on device before learning long-term individual profiles |
| Is one clock adequate? | Single rate versus separate rate, weighting and spacing states | A loss concentrated at boundaries suggests a spacing model. Loss at all transitions suggests a different cause |
| Do words and turns help? | Same acoustic observations with progressively more and deliberately misleading context | A net gain confined to common words must be weighed against exact-field corruption |
| What remains under severe conditions? | Simultaneous sender and receiver views plus independent listeners and forced ablations | Separate missed detection, wrong track, lost alternatives, wrong ranking and true ambiguity |
| Is it usable live? | Continuous streams at real arrival times, including quiet, backlog and handoffs | Good cropped-file scores with frequent revisions or long delays call for a different commitment strategy |

## Sampling the phenomenon

A **pilot** should establish feasibility of synchronization, independent transcription and the desired within-person comparisons. For example, recruit volunteers across straight key, sideswiper, mechanical bug, paddle/keyer and keyboard or memory sending. Seek both infrequent and experienced operators. Some people use several devices, others should use only their usual one. Record which conditions are genuinely crossed. Forcing everyone to use an unfamiliar bug would measure acquisition of that device. Firmware IDs are a separate device/configuration sample. Include both fixed and variable controller messages.

Use more than one day per consenting sender. Include separate blocks for the following tasks. Rotate the order of blocks and prompts across people, record rest periods and preserve time within session. Changes with time can also reflect adaptation, topic, fading or practice. Do not equate them with fatigue without an independent measure.

1. **Known mechanism controls.** Replay a programmed stream with its event schedule and known test clock. Include normal and deliberately varied ratios, fixed keying compensation, widened character/word spacing, abrupt changes and mixed memory/paddle boundaries. Capture at the *output* too. The actual hardware may depart from its schedule.
2. **Matched production.** Send repeated short groups containing dot and dash runs, both orders of unlike neighbors, difficult transitions, starts, endings, numerals and punctuation. Match the same characters in several positions. Include CQ, TEST, NV and unfamiliar plausible alternatives in different contexts. Hold some strings back from all training. Preserve literal mistakes, false starts and self-corrections.
3. **Prompted versus spontaneous.** Compare copying supplied text, answering a question, sending a structured exchange and a free conversation. Where reasonable, ask a sender to repeat part of a previous spontaneous exchange later as supplied text. The repetition is a new task with possible memory effects. Its value is in matching the content, not proving how the first attempt was planned.
4. **Interaction.** Record requests to slow down, fills, changed reports, interruptions, unanswered calls, two parties with similar pitch/speed, and one-sided captures. Ask for a repeat only in designed trials. Tag deliberate interventions separately from naturally occurring ones. Keep the full lead-in and quiet tail, including non-responses.
5. **Received-only coverage.** Sample continuous windows independently of detection success. Stratify by band, day, local activity, event, receiver and known traffic type where feasible. Include crowded and apparently empty windows. A corpus triggered by a spot cannot reliably estimate the missed-spot rate. Include a separate adverse-case collection with intentionally enriched failures. Never use its raw proportions as a prevalence estimate.
6. **Repeater controls.** Use permitted recordings or local audio replay with known controller output. Cover IDs alone, under speech, partial speech overlap, other tones, noise gating, wrong expected ID and no ID. Record tone pitch, speed, mixing level, output gain and the true ID interval where known. Keep all captures of an identical configuration together for an unknown-device test.

For polite material, use consented prompts and a documented review policy. An innocuous technical conversation can include identifying details. Keep participation consent, permission to train, permission to publish and public transcription rights as separate fields. A timing sequence can be decoded back into content. Replacing callsigns in a text file does not anonymize the corresponding timings. If a span must be removed, retain a redaction marker and elapsed time where permitted. Never silently substitute clean timing or report the result as continuous original keying. Use separate permission and review for publishing audio that includes other voices. No outreach or recording was undertaken for this review.

## The small record and the evidence beside it

The following is an illustrative exchange format for research, independent of the on-air protocol. A minimal event track needs a clock, a starting state, ordered lengths and explicit discontinuities. Use integer ticks with a stated rate, monotonic time within a segment and half-open intervals. Store a start offset if there are several tracks. Mark a cut in an existing run so it cannot be mistaken for an observed edge. A duration of zero is not a substitute for lost observations.

```json
{
  "capture": "example-01",
  "track": "keyer-output",
  "ticks_per_second": 1000000,
  "origin_tick": 0,
  "first_state": "on",
  "durations": [60000, 60000, 180000, 180000, 60000],
  "left_censored": false,
  "right_censored": false,
  "end_reason": "capture_stopped"
}
```

The example, invented at a 60 ms unit, records dot, short gap, dash, letter gap, dot. It is compatible with AE. Its last release was observed. There is no measured following gap or proof that the message ended there. A recorder starting halfway through the first mark would set the left flag and store the observed remainder. For a packet loss, close a segment, record an unknown interval with time bounds, and restart with the next observed state. Do not concatenate equal states across the missing span. Represent simultaneous channels with separate tracks. A single alternating list cannot encode two overlapping emitters uniquely.

For raw contacts, keep a separate track per paddle where possible. One can close before the other opens. Their union erases ordering and squeeze information. Keep the raw electrical edges, a debounced view with algorithm/settings and the output of the keyer. Apply a documented convention to break simultaneous events or declare them unordered within clock precision. Clock tick size, jitter, capture uncertainty and physical switching accuracy are different quantities.

A companion manifest should cover at least these relationships.

| Record | Minimum information useful for interpretation |
| --- | --- |
| Source and permission | Pseudonymous participant and session keys, task, consent and reuse scope, capture date or suitably coarsened period, permitted retention and omissions |
| Device | Key type, model, firmware, settings, weight and ratio, autospace, memory use, sidetone and feedback path, changes with timestamps |
| Observation | Point in chain, receiver, sample rate, channel and filter settings, gain control, gating or clipping, center/pitch convention, noise and interference estimates with bandwidth |
| Synchronization | Clock identifier, sample counter, anchor pairs, offset and drift fit, residual uncertainty, unknown segments and discontinuities |
| Annotation | Time span, track assignment or alternatives, observed element candidates, literal spacing and text, joined signs, uncertain characters, annotator, method, confidence, revision history |
| Interaction | Speaker role if known, suspected field, repeats and corrections linked to earlier spans, uncertain scope, tentative normalized value, later confirmation |
| Lineage | Original recording ID and checksum, window and parent time range, transformation version, synthetic seed, shared noise and replay parents, partition and reason for any rejection |

The compact timing archive can carry a link to richer evidence. Maintain a rights-controlled subset with local oscillator or RF monitor and simultaneous receiver audio or complex samples. A timing-only subset is defensible for the direct sending question even if audio cannot be distributed. Explicitly document where the chain becomes unobservable.

## Synchronization and measurement

Prefer a common timebase or distributed recorded markers. With separate clocks, estimate t_receiver = a + b·t_source from several independent anchors, inspect residuals over time and fit segments only when the residual structure warrants it. Report uncertainty on each mapped edge. Do not use the text of the test message to choose the alignment that gives the decoder its best score. A constructed example illustrates the risk. At 20 parts per million of relative clock error, uncorrected drift over 20 minutes reaches 24 ms, longer than an ideal 60 WPM dot.

Measure the timing path on known output before involving human subjects. Sweep mark length, adjacent gap, different amplitudes, starting phase, pitch, receiver bandwidth and gain settings. Inspect edge bias, resolution and miss rates separately for onsets and offsets. Two threshold choices applied to the same waveform are useful comparisons, not independent observations. Include clipped and censored runs. Estimate the probability of a missed or spurious edge as well as jitter conditional on finding one.

Use an order-preserving correspondence allowing insertions and deletions. Specify allowed temporal mismatch from measured clock and detector uncertainty. When plausible alignments disagree, retain the affected interval and measure sensitivity to the matching policy. Nearest-neighbor matching without a one-to-one constraint can pair several detected edges to the same reference and make a fragmented mark look accurate. For two receivers hearing the same emission, distinguish a physical delay from a change of sample clock and from the receiver's own processing latency.

Specify SNR completely. Key-down power, average power including gaps, nominal filter bandwidth, equivalent noise bandwidth and time span all matter. For white noise and identical signal power, changing reference bandwidth from 250 Hz to 2,500 Hz lowers the numerical SNR by 10 dB. This conversion is not valid for arbitrary adjacent keyed interference. Report interferer-to-signal ratio, offset, temporal overlap and receiver saturation separately. Preserve continuous fading and gain state across words and across artificial chunk boundaries where the operating receiver would.

## Reference text and difficult disagreements

Use separate layers for what the sender planned, what the output shows, what survived at the receiver, what the listeners understood and what a contact log says. A typed prompt is evidence about the first. A physical recording supports the second but can leave the intended segmentation ambiguous. A log often records a normalized or administratively corrected value. Each answers a different question.

1. Have independent annotators transcribe literal received material first, without prompts, call lists, model predictions or later confirmations. Record whether replay, speed change, filtering or future audio was available. Include an unresolved token distinct from the literal Morse question mark. Preserve original spacing decisions.
2. Obtain a separate reading with the source traces where permitted. Align boundaries to the traces without forcing the expected spelling. Record omitted or added elements, uncertain joins, possible collisions, corrections and genuinely non-Morse intervals. Preserve multiple acceptable readings if the evidence does not decide.
3. Adjudicate and publish the basis of each change. Separate context-assisted or cross-receiver resolutions from those available to the tested receiver. Freeze references before comparing systems. Classify confirmed signal, confirmed absence, ambiguous, missing data and unreviewed separately. Do not silently score all unreviewed regions as silence.
4. Report pairwise disagreements on boundaries and literal strings before adjudication. Score clear references, then give sensitivity to alternate admissible readings and the coverage of disputed intervals. A forgiving best-reference score alone can hide unsupported insertions. For a genuinely erased field, score calibrated uncertainty or abstention separately from accidental agreement with the source.
5. Include live-copy and replay-assisted listener baselines on the *same* audio, with matched context, interface and delay when comparing machine and human performance. Randomize order and avoid showing the same participant a clean version before the impaired one. Familiarity with a station can affect recognition. Record it.

## Estimating real variation

Define the target population and estimand before choosing a summary. A random transmitted mark gives heavy senders more weight. A random operator with equal operator weights answers a different question. Present both when supported. For one operator, distinguish changes among days, tasks, contiguous turns, lexical positions and individual marks. Keep exact repetitions linked. Avoid choosing a local time unit using the same interval whose residual is being tested without measuring the resulting bias.

A possible starting analysis uses log durations by mark/gap class with separate sender, device and session effects and a local time trend. Test predictors for position in character, preceding and following class, repetition length, familiar versus new text, prompting, turn phase and the interaction of key type with element transitions. Compare a model allowing correlated class changes with a shared clock and one with independent residuals. Add an absolute edge-shift term or perform the analysis on contact transitions if the [edge-error calculation](00-real-situations.md#a-shared-edge-can-manufacture-apparent-behavior) is material. Examine distributions and tail plots by source. A mean ratio alone cannot reveal several regimes.

For the specific within-word question, compare corresponding marks in repetitions of the same group. Analyze residual dot–dash pairs at fixed lag and position, both directions, conditioning on a rate estimated outside the pair. Also measure how mean dot and dash change between portions of a word, as in the [archive analysis](10-timing-audit.md). These are different estimands. Test remaining serial dependence with within-sender, within-device comparisons that preserve class counts and task. Random shuffling of the entire archive would destroy source mixtures and exaggerate evidence for dependence. A strong association that vanishes on direct key output is evidence against a simple motor interpretation.

A model for simulation should reproduce distributions of class lengths, adjacent dependence, long pauses, speed changes, repairs, number and types of lost transitions, error bursts and the interaction of timing with the lexical task. Fit one source subset and predict another without changing the generator after seeing the test. Include a simple independent-jitter control. Replay the same measured timing through different paths, and different timing through the same path. Treat deliberately extreme synthetic stress cases as tests of behavior, not estimates of event frequency.

## An evaluation that can falsify a design

**Split the parents first.** Assign entire operators and recordings before deriving clips or simulations. Link the two directions of a contact, rebroadcasts, multiple receivers, time-adjacent crops, shared raw noise and augmented copies so they cannot leak between splits. Construct separate challenges for new operators, new text or templates, new receivers, new days and new operating events. A known-ID test can intentionally reuse the ID if it withholds sessions and interfering material. An unknown-ID test needs disjoint IDs. Use a time-frozen directory for a realistic list test, add omissions and plausible distractors, and label any oracle list containing every true call.

**Use matched interventions.** Keep the candidate front end fixed while varying context. Compare the timing baseline, soft timing search, character model, exact group cache, phrase model, exchange roles and repetition. Then keep text scoring fixed while changing the front end. Include reversed or shuffled history, a convincingly wrong event, nearby calls that differ at one boundary, changed serials, colloquial abbreviations and unseen languages. Compare cropped with uninterrupted replay and an externally reset diagnostic with an autonomous handoff. Report whether the reference is absent from the candidate list, present but misranked, or correct then wrongly rewritten.

**Score what a listener receives.**

| Level | Report, with denominators |
| --- | --- |
| Acquisition and attribution | Target intervals found and missed, false tracks per listening hour, station switches, time to acquire and reacquire, prefix loss |
| Timing | Edge precision/recall, onset and offset residual quantiles, inserted and deleted runs, gap confusion, split and merge rates conditional on class |
| Literal transcription | Substitutions, deletions, insertions and CER = (S + D + I)/reference characters, with explicit spacing and prosign tokenization. CER can exceed one |
| Grouping and fields | Word errors, boundary precision/recall, exact call, suffix, report, serial and name, whole-turn success and correction scope. Preserve literal and normalized scores |
| Context impact | Corrected, damaged and unchanged fields for paired inputs. Count a plausible wrong field separately from an explicit unknown. Stratify by novelty and misleading context |
| No target | Inserted characters, calls and false ID events per verified negative hour, with definition of event merging. CER on an empty reference is undefined |
| Confidence | Coverage versus error among accepted fields, reliability curves by stratum, Brier score for explicit correctness events, alternative-list coverage and uncertainty on disputed spans |
| Live operation | Time from physical final mark to first display and to permanently correct display, revisions, withdrawals, queue delay, dropped samples, start-up and peak memory. Count end-of-file-only, missed and wrong outputs separately |

Report micro totals, per-source summaries and severe strata. Include unsuccessful detections, quiet windows, acquisition, context and finalization in runtime. Faster-than-real-time average processing can coexist with bursts of growing backlog. Test paced uninterrupted input with declared resources and finite histories. For latency, a low percentile over only correct, in-stream keys can hide many misses. Also report the proportion of **all** reference keys committed correctly by each delay.

For a binary statement such as “this entire call is correct,” the Brier loss is (p−y)² for confidence p and verified outcome y. Assess calibration on held-out operators and under wrong priors. Fit any recalibration on a separate development set. [Gneiting and Raftery](https://doi.org/10.1198/016214506000001437) give the general basis for proper scoring rules, and [Guo et al.](https://proceedings.mlr.press/v70/guo17a.html) illustrate modern model miscalibration. Neither provides Morse-specific assurance.

**Specify uncertainty and stopping before the confirmatory stage.** Choose the primary endpoint for the intended listener, a practically important benefit, unacceptable added harm for critical fields, the maximum number of independent sources, and what constitutes inconclusive evidence. Estimate variability of *paired source differences* in the pilot, then design the confirmatory sample size around those differences. For an illustrative equally weighted mean with independent sources and standard deviation s, the rough normal-approximation half-width is 1.96s/√n. This is not a prescription for sparse errors or a correlated population. Repeated marks within one source do not supply n independent replications.

Resample matched data together at the highest defensible independent level. If stations share a contest or a single day of propagation, consider holding out whole events or reporting event-level sensitivity. [Liu et al., Interspeech 2020](https://www.isca-archive.org/interspeech_2020/liu20c_interspeech.html) address such dependence for speech-recognition comparisons. With very few independent sources show the individual effects and leave-one-source-out range. A bootstrap cannot create missing diversity. For an intentionally enriched difficult set, report it separately or use defensible sampling weights. Freeze the benchmark, stop at the planned sample or a predeclared sequential rule, and call uncertain results inconclusive. Repeatedly tuning on the final set makes it a development set.

**A defensible conclusion** states the input and supports it actually had, the populations represented, the time and resource envelope, the improvement and harms with uncertainty, and the missing cases. By that standard a useful fixed-ID recognizer could be established well before a general natural-CW transcriber. A negative result on a weak baseline, a convenient generator or one recording need not settle the broader problem.

# Candidate implementations and how to tell them apart

**Status.** This is a design comparison for research. None of the following systems has been built or qualified here. The archive calculations use supplied labels. They cannot choose a winning receiver. Better representations, better data, simpler methods and different divisions of work may all change the conclusions. The suggested starting point is chosen for how much a comparison can teach.

## Start with the observable task

An embedded board sending an ID can have very little state. A listener trying to discover an unknown ID under voice has a different problem. A known-ID verifier can be dramatically simpler than a general transcriber. The convenience of firmware *sending* a message does not imply that decoding has to run on that board.

| Task | Input actually available | Desired output | Particularly misleading shortcut |
| --- | --- | --- | --- |
| Timing analysis | Direct keyer output or a supplied run list | Element, character and group alternatives with times | Calling these observations unambiguous intention |
| Configured ID check | Demodulated audio plus a known pattern | Present, absent or uncertain, evidence for deviations | Displaying the configured call as a decoded call |
| Unknown ID or message | Demodulated audio, perhaps voice and other tones | Literal time-aligned copy with unknown spans | Assuming a familiar identifier must be present |
| Single HF station | Audio or complex samples, selected pitch or region | Stable copy and probable station changes | Assuming the strongest line always belongs to the target |
| Band monitoring | Wider samples, multiple targets and interference | Activity, separate tracks and text with source alternatives | Splicing a call from two sources or reporting only successes |
| Assisted conversation | One or both directions, uncertain history | Literal turns and separately interpreted fields | Treating inferred roles, logs or a directory as reception evidence |

A candidate should say which side information it uses. Known carrier, known word onset, known speed, selected station, known list, complete clip and knowledge of the next turn are all forms of assistance. They can each be legitimate for a particular use. An assisted result does not establish the unassisted one.

## A small comparison with useful failure modes

**A. Adaptive timing baseline.** For a single track, keep a short causal history of plausible dot lengths from short marks and from long marks divided by three. Use a robust middle estimate and record dispersion. Require support from multiple observations before a large update. Keep separate estimates of intra-character, character and word gaps. A long gap can contribute to a pause model without resetting the clock automatically. Decode legal prefixes using the [International alphabet](https://www.itu.int/rec/R-REC-M.1677-1-200910-I/en). Include endings that are also prefixes. E is a complete letter and the start of I, S, H and 5. A clean mark alone cannot authorize a final E.

This is a comparator. A single center can fail at startup on all dashes, on an abrupt speed change, when the receiver changes station, or when wrong decisions feed its adaptation. Also run a fixed-unit version on known-unit controls. It separates poor estimation of speed from poor classification at a known speed. [Shih and Luo](https://pubmed.ncbi.nlm.nih.gov/9291010/) and [Hsieh, Luo and Mao](https://pubmed.ncbi.nlm.nih.gov/11001520/) provide direct precedents for adaptive switch-based recognition. Their reported performance is conditional on a different input process.

**B. Template or sequence alignment.** For a known ID, produce a family of possible tone/gap trajectories, including alternative timing scales and a range of start times. Compare alignment to the expected ID, a free Morse alternative, confusing near-neighbor IDs and background alone. Use bounded local stretch with penalties for skipped evidence, changes of rate, extra marks and truncated ends. Fully unconstrained warping can match the wrong identifier by stretching a dot into a dash. [Sakoe and Chiba's dynamic programming approach](https://jeffe.cs.illinois.edu/teaching/compgeom/refs/Sakoe-Chiba-DTW.pdf) is a methodological precedent from speech. The local costs and admissible paths for Morse require separate tests. For a stable clock, ordinary correlation over a small grid may win on simplicity.

**C. Explicit duration and uncertain boundaries.** Carry several plausible rates, weights, prefix states and boundary choices. Let the next evidence disambiguate earlier choices before committing text. Compare an event-based variant with a frame-based version on exactly the same signals. Bell's [1977 study](https://archive.org/details/optimalbayesiane00bell) supplies a direct probabilistic precedent. [Yu's review of hidden semi-Markov models](https://doi.org/10.1016/j.artint.2009.11.011) describes general explicit-duration methods. Neither establishes the best distributions or pruning strategy for this application.

**D. Learned recognition.** Compare a small causal convolutional or recurrent encoder with a larger attention-based encoder using the same input, labels and lookahead. Predict frame evidence for a duration model, or text directly through [connectionist temporal classification (CTC)](https://www.cs.toronto.edu/~graves/icml_2006.pdf). Include space, procedural tokens and a way to report uncertain material. A CTC blank is an alignment convention. It does not certify physical silence. Two identical consecutive output labels require an intervening blank path in standard CTC. At aggressive subsampling, the number of frames can fall below the minimum needed to emit a target with repeats. For a target of length L with R pairs of identical neighboring labels, check for at least L + R output frames before attributing a failure to learning.

A direct model can exploit cues a duration list discarded. It can also internalize the training vocabulary and crop conventions. Challenge it on real handoffs, partial first and final letters, new text, noise alone, changes of receiver and unfamiliar normalizations. A bidirectional offline model is a useful diagnostic if reported with its access to future samples. The [published evidence](06-machine-evidence.md) includes sizable gains and regressions under different test conditions.

**E. Hybrid.** Use a learned tone, edge or interference estimator and a transparent timing search, or use a neural model to rescore an independently generated list. A missed true hypothesis in that list cannot be recovered by rescoring it. Do not count two scores derived from the same waveform as independent sensor readings. Measure whether either adds information after conditioning on the other. A smaller hybrid can be preferable to a large end-to-end system where training data are scarce, or a single network may outperform both. This is open.

## What reaches the timing stage?

For HF, compare a selected-tone quadrature detector with a bank of overlapping frequency channels. A modest frequency drift hypothesis can follow a slowly changing pitch. A hard tracker that jumps to a stronger station during a gap can make the text worse even if average tone energy improves. A practical comparison would keep a quiet or lost-track state, demand evidence for acquisition, and let a new track compete with continuation. Disagreement between phase continuity, amplitude and timing is useful. Do not require continuous RF phase through key-up from every transmitter.

For a demodulated FM ID, search in the audio for narrow tonal evidence and its local spectral contrast against speech, noise and other signalling. Preserve the original time axis when squelch cuts the signal. An RF carrier detector measures the wrong event for a continuously keyed FM transmitter. If the source is already direct key timing, bypass frequency estimation entirely. Keep the same downstream scoring path for comparing inputs.

A possible frame record carries sample index, timebase, frequency hypotheses, tone and neighborhood energies, uncertainty, gain or clipping flags, and observation availability. A possible event record adds candidate start and end ranges, a likelihood or score, track and reference to the supporting frames. Keep a limited interval of the original evidence to reconsider a weak split or merge. A compact duration record remains useful when physical timings are measured well or storage dominates. It cannot recreate phase, competing pitches, a quiet-noise baseline, or a near-threshold shoulder.

Choose resolution against plausible dot lengths. A 10 ms hop gives only two nominal positions per 20 ms dot at 60 WPM. A 40 ms rectangular integration includes two of those dots' worth of time. This arithmetic illustrates why a long observation that stabilizes frequency may blur a short break. It is not a universal resolution limit. Overlapping measurements can support sub-hop estimation but share noise. Compare shorter windows, multi-resolution features, local edge refinement and integration over whole proposed marks. Test at different offsets relative to the grid.

## A worked duration model

This is one falsifiable candidate. Its value is that individual assumptions can be disabled. A model that works on marks alone might need fewer states.

Let c denote a class, with nominal multipliers q = (1, 3, 1, 3, 7) for dot, dash, internal, character and word gaps. Let u be positive local dot time. One possible positive-duration family uses

```text
log duration = log u + log q[c] + offset[c, device, position]
               + local style deviation[c] + residual[c]
```

Set a reference offset, for example zero for dots. Otherwise scale and class offsets are not identifiable. Allow character and word spacing to depart from the mark clock. Treat pause and unknown as separate alternatives, not as arbitrarily stretched dots. Compare a narrow central distribution plus an outlier component with a single broad distribution. Fit on suitable training observations and compare predictive likelihood and text errors on held-out cases. A smooth log-rate walk and an occasional reset are hypotheses. A rare true transition should remain possible after a long steady passage.

The multiplicative model is inadequate for fixed-millisecond effects. A comparison can shift each ideal key transition by a signed delay conditional on rise/fall, then form intervals from adjacent shifted times. That preserves the [shared-edge covariance](00-real-situations.md#a-shared-edge-can-manufacture-apparent-behavior) and can represent delay cancellation. If two shifted edges cross, treat the observed disappearance as a possible missing run. Do not allow negative durations. Separate first-element extension, weighting, and a device change before explaining them by a very broad error law.

For a frame-based implementation, one segment might be a mark, a gap, or a background state. A state s records the current code prefix, timing hypothesis, source track and enough linguistic history to score future transitions. For observations through frame t, a schematic log-score recurrence is

```text
F(t,s) = combine over allowed (p,d) of
    F(t-d,p) + transition(p,s)
             + log duration_mass(d | p,s)
             + observation_score(frames t-d+1 ... t | p,s,d)
             + text_score(labels emitted by p -> s)
```

Use positive durations and explicit initial states for uncertain onset, background and clipped starts. The duration mass is a probability over the frame bin, if a probability model is intended. Give the ongoing last segment a survival term when only a lower bound on its duration has been seen. An unfinished 150 ms mark is not a finished 150 ms mark. A terminal crop can similarly leave an incomplete character. Stopping the input need not resolve it.

For a best **path**, combine by maximum and retain backpointers. For summed probability mass under a normalized model use log-sum-exp. Several paths can yield the same text. Suppose two alternatives spelling X have probabilities .30 and .25 and the only path spelling Y has .45. Best path chooses Y. Best text by summed mass chooses X. Normalizing scores on a pruned list ignores the mass that was dropped. In a heuristic, context-weighted search, score gaps should be reported as scores until calibrated against actual outcomes.

A simple hidden Markov state with constant self-loop probability has a geometric dwell distribution. Explicit duration costs let the model prefer characteristically long or short stays. A series of substates is an alternative approximation. For event input, replace frame spans by candidate run arcs. Include inexpensive alternatives for deleting an unsupported short event, merging two observed marks around a fade and splitting one long observed run where evidence supports a missed gap. Charge the evidence once. A transition detector and a template fitted to its own output may otherwise reward the same interval twice. Preserve a literal uncertain span when no edit has enough support.

### A numerical stress test for context

Suppose the acoustic and timing evidence is six times as likely under reading A as B. Suppose the independent task prior favors B by ten to one. With only these alternatives the posterior odds for B against A are 10/6 and B has probability 0.625. If the expected traffic context was wrong, switching to that popular reading can spoil the better acoustic choice. These numbers are constructed, and a fitted model's score ratio need not be a likelihood ratio.

If the output is a calibrated exact field with correctness probability p, a wrong field costs C and an explicit unknown costs U, a simple decision under zero cost for correct output is to commit only when (1−p)C ≤ U. A different application can choose different costs. The calculation requires a usable calibration and does not dictate any particular threshold. A live user may prefer provisional text immediately and a slower, high-confidence field record.

## Using context without rewriting the transmission

1. **Keep literal code distinct from meaning.** The same `.-.-.` can denote a plus sign or a joined procedural signal. Likewise `5NN`, a hypothesized 599 report, a copied 599 in a log, and a confirmed 599 exchange are different records. A transcription can be correct while the interpretation is wrong.
2. **Start local.** Estimate character sequences with smoothing and an open path for arbitrary strings. Compare this with exact group recurrence, procedure abbreviations and a model of complete phrases. A weighted finite-state transducer can combine a Morse spelling graph, an error process, a lexicon and a backoff language model. [Mohri, Pereira and Riley](https://research.google/pubs/weighted-finite-state-transducers-in-speech-recognition-3/) describe the general machinery. Preserve rare and incomplete prefixes when pruning. Phrase matches can span multiple words and require uncertain word edges.
3. **Use uncertain exchange roles.** A possible state mixture includes calling, answering, giving a report, repeating, informal text, formal traffic, correction and unknown. A single CQ should change probabilities without irreversibly selecting contest mode. Let previous calls compete by role, recency and compatibility with the track. A split-frequency reply may be missing. Let the model abandon a mistaken early role.
4. **Treat repetitions as related, fallible observations.** Align candidate spans with insertion, deletion and changed-field possibilities. Maintain a shared latent field only while repetition is plausible. A caller may be correcting a wrong copy or advancing a serial. Condition on shared receiver dropout, sender, macro and source. Seeing the same stored clip twice adds no independent evidence. Test a complete turn model against a short repetition cache before accepting its cost.
5. **Reserve probability for unfamiliar fields.** An explicit mixture of an open spelling model and a known-list model allows a call absent from a directory. The mixture weight should vary with field and evidence for the event. Check suffixes, portable operation, contest specials, improbable serials, code switching and unknown words. The [Reverse Beacon Network's account of pattern files and validation](https://reversebeacon.blogspot.com/2021/09/how-skimmer-server-decides-what-to-spot.html) shows how familiarity can affect which calls become visible at all. A model trained only on accepted spots could reinforce those omissions.
6. **Audit fusion.** A transcription network trained on real text already incorporates some text preferences. Adding an external model with a tunable weight is a heuristic. Compare no fusion, shallow fusion, and where applicable a correction for the training distribution. [McDermott, Sak and Variani](https://arxiv.org/abs/2002.11268) motivate density ratios for speech under domain shift. They do not establish the correct internal prior for a Morse network. A prose model can reward the wrong expansion of radio shorthand. A powerful generative model should have a constrained rescoring comparison, with non-supported completions counted and shown separately.
7. **Make abstention and rollback visible.** Expose stable copy, provisional tail, alternatives with time spans, and optional interpreted fields. A later repair can supersede a field without falsifying the original copy. An arbitrary speaker's message is data. It must never configure the receiver, execute an action, or become an instruction for a contextual tool. Compare false characters over long quiet periods with and without language scoring.

## Search cost and streaming behavior

With T frames, S discrete states, at most K predecessor arcs per state and D possible dwell lengths, a direct recurrence with constant-time segment scores needs at most order T·S·K·D candidate evaluations. A rolling D-frame score history costs order S·D, excluding traceback and feature buffers. If each segment must be rescored sample by sample, that constant-time assumption fails. Prefix sums only help for additive features with compatible conditioning. Source-track combinations, timing bins and language history can multiply S. Unlimited user text or session length must not create unbounded histories.

An approximate beam with B live histories and at most A proposals per history has order B·A expansions per update, plus candidate construction, pruning and possibly expensive neural evaluation. A beam-width test should measure correct-path loss, memory, change in field accuracy and stable-output latency. On small examples exhaustively sum legal paths to separate model failure from search failure. Keep explicit limits for active tracks, unresolved history, waveform storage and retries. At an overload report lost evidence, a gap or deferred work. Avoid silently presenting a continuous transcript across an unobserved interval.

For a future implementation in this project, [the native processing contract](../../../docs/development.md#native-processing-and-integration) favors one compiled C++ path, in-process libraries, bounded shared buffers and explicit state ownership. A source track can own mutable filter, timing and history state, while immutable input blocks feed independent candidate scorers. Merge time-dependent results in order. An application can batch compatible frequency or encoder work across tracks within actual latency and memory bounds. A selected single tone may offer too little parallel work to justify a GPU. No hardware winner, feasible beam size, precision choice or real-time performance follows from this document. The retained research script analyzes measurements only.

## What would favor each alternative?

| Evidence from matched tests | Candidate worth pursuing | Result that would change the choice |
| --- | --- | --- |
| Frequent known, regular firmware IDs | Correlator or constrained template aligner | High false matches on speech and similar IDs, changing message content |
| Clean marks, speed changes dominate | Adaptive threshold and separate spacing clocks | Repeated local misclassification after abrupt changes |
| Boundary alternatives survive detection, errors cluster at joins | Explicit timing search, bounded context | Little headroom in the correct-path list or poor coverage of unknown fields |
| Hard decisions lose too many real marks | Frame-based estimator or learned front end | Direct timing and waveform results nearly identical at matched resource limits |
| Larger paired corpus generalizes across senders and rigs | Direct streaming network or neural hybrid | Synthetic gains vanish on held-out radio, latency or false text worsens |
| Multiple near-coincident stations dominate error | Competing tracks or joint separation | Site and source assignments still indistinguishable, or severe identity switches |

A good first comparison is A against C on the same direct and observed timings, plus B on the known-ID task. Compare the resulting mistakes with D or E on the same naturally recorded cases as data allow. Retain a simpler method whenever it answers the particular task at lower cost and comparable reliability. Revisit this ordering if the [paired study](08-study-design.md) points elsewhere.

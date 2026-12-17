# When the same marks say different things

Consider an operator calling in a contest. The receiver makes out one dash, four dots and one dash. There is ample signal. What was said?

```text
T   E   S     T           N     V
-   .   ...   -           -.    ...-
   TEST                       NV

marks alone in each case       -....-
gaps for TEST, in dot units    3  3  1  1  3
gaps for NV, in dot units      1  3  1  1  1
```

The gap rows follow [ITU-R M.1677-1, Annex 1, Part I](https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I!!PDF-E.pdf). At a nominal 20 words per minute the first and last gaps differ by 120 ms each. Compress those two boundaries and an error-free mark classifier can confidently deliver the wrong text. With no letter breaks at all those same six elements form the ITU hyphen. The double-hyphen signal `-...-` is a **different** sequence, one dot shorter. A dropout can make that a third candidate. The exact mark count matters.

This is more than a puzzle invented for a model. F. H. Schnell described the TEST/NV confusion, CQ sounding like NN GT, and lengthening the third dash of the digit 8 in [*How's Your Fist?*, QST, February 1934, printed p. 18 and following](https://www.worldradiohistory.com/INTERNATIONAL/QST/QST-1934-02.pdf#page=20). The article discusses mechanical tape records of amateur transmissions and compares them with automatic sending. It also describes straight-key operators whose signals sounded mechanical. It is a period observation with illustrative records, no probability sampling or modern effect sizes. The examples still provide excellent checks on what a receiver represents.

A whole-group model could favor TEST in `CQ TEST`. It might favor NV in a field accepting a US state abbreviation. It could be wrong either way in a callsign fragment. Reliable evidence for a nearby contest, the role of the field, the operator's previous spacing and the particular gap shapes all matter. A genuine contradiction is worth showing to the person listening.

## What changes from one instant to the next?

People use *fist* for the recognizable manner in which someone sends. *Swing* describes distinctive rhythm, sometimes cultivated. These terms are useful observations. They do not define classes with known boundaries. Compare Schnell with [Pierpont's chapter on timing](https://www.qsl.net/w5sf/n0hff_morse_article/c15.htm), which describes various named swings and emphasizes particular marks in particular characters. Such accounts document that operators notice and discuss these patterns. They do not establish how frequently a sender repeats them, whether listeners identify strangers reliably, or whether the same timing survives changing keys.

Natural irregularity has several time scales. The following is a synthesis and a list of discriminating measurements. An effect can have several causes.

| Scale | Example observable | Possible causes | Comparison that helps separate them |
| --- | --- | --- | --- |
| One edge | A threshold crossing shifts late | Finger, switch bounce, shaping, fading, tuning or filtering | Align raw contact, keyer output and separate receiver levels |
| Two runs | Long mark followed by short gap | Weighting, fixed compensation, a delayed release edge, purposeful emphasis | Compare onset-to-onset time with mark length as speed and threshold change |
| One character | Regular train of dots, variable following dash | Bug mechanism, operator preference, class-dependent timing or one local fade | Compare same transitions across key types, on key and over air |
| Several characters | A compact phrase and a drawn-out name | Motor chunking, a stored memory, unfamiliar spelling, thinking time | Repeat the same text as copy, prompted response and free exchange |
| One turn | Report speeds up, explanation slows, correction interrupts | Change of device, deliberate clarity, improvisation, request to slow down | Log keyer mode and intended task, annotate repairs separately |
| Adjacent turns | Two distinct clocks at nearly one pitch | New sender, relay, return to a stored message, frequency drift | Preserve the handoff, direction and competing pitch tracks |
| Session or day | A distinctive ratio appears to recur or drift | Habit, setting, fatigue, learning, rig or path | Repeat operators and texts across days, swap devices and monitor both ends |

Specific content can drive timing. An expected serial can be filled in automatically. A name might be sent twice or spelled slowly. A request for a repeat can change the next rendition. Conversely, the uncertainty in the received physics can drive the next content through a request for a fill. The two processes need not be independent. Treating every pause as random timing jitter would erase interaction information. Treating every pause as a word would invent words.

The [sending studies](01-sending.md) establish several components under particular conditions. The [data audit](10-timing-audit.md) examines short-range change without identifying its cause. There is insufficient evidence here to call this *deterministic chaos*, to diagnose fatigue from a slowdown, or to assign physiological labels from a received signal. Nonstationarity, changing mechanisms, deliberate action and missing observations suffice to explain many apparent irregularities.

## Two well-formed signals that defeat one speed estimate

**Deliberate wide spacing.** The [ARRL Farnsworth timing standard](https://www.arrl.org/files/file/Technology/x9004008.pdf) keeps element timing fast and distributes extra time over character and word gaps. In a PARIS reference word, 31 units belong to the characters and their internal gaps. The four character gaps and final word gap account for the remaining 19. For character speed C and overall speed W ≤ C, one possible spacing unit is

```text
u = 1.2 / C seconds
v = (60 / W − 31u) / 19 seconds
inside gap u, character gap 3v, word gap 7v
```

For C = 20 and W = 10, u = 60 ms, v ≈ 218 ms. The character gap is about 654 ms, almost 11 ordinary dots. A fixed five-dot separator will introduce a word break after every character. An estimator that instead fixes u at the overall 10 WPM value of 120 ms risks confusing a 180 ms dash with a dot. The numbers illustrate the formula, not a prevalence claim or a requirement that every instructor use this profile.

**Compensation at the keyer.** The [WinKeyer3 IC manual, revision 1.3, first extension, key compensation and autospace](https://k1elsystems.com/files/WK3_Datasheet_v1.3.pdf#page=12) documents adjustments with different effects. One can lengthen a first element, another transfers a fixed time from spacing to marks, and autospace can hold paddle events for later emission. Suppose a 60 ms dot and 180 ms dash each gain 12 ms and adjacent internal gaps lose 12 ms. The observed ratio becomes 192/72 ≈ 2.67, with 48 ms gaps and unchanged onset periods for these pairs. At a 30 ms dot it becomes 102/42 ≈ 2.43. Both examples are ideal electrical commands. Radio switching might cancel some or all of the adjustment. A fixed absolute time offset creates a speed-dependent ratio without any change of human skill.

These cases can separate competing explanations in a controlled recording. Vary C at constant compensation, then compensation at constant C. Compare absolute edge shifts and proportional shifts. Repeat with a deliberately late detector release. If only the final durations are saved, physically distinct mechanisms can produce the same numbers.

## A shared edge can manufacture apparent behavior

Write the measured time of transition i as tᵢ + eᵢ. The observed duration between successive transitions is its true duration plus eᵢ₊₁ − eᵢ. For independent zero-mean edge errors with variance s², independent also of the true durations, the **error component** of each duration has variance 2s² and that of adjacent durations has covariance −s². Their error correlation is −1/2. The common error cancels on adding the two intervals. This short derivation assumes that no transitions are inserted or deleted. It does not predict a correlation of −1/2 in the observed traffic, whose true intervals can be variable and dependent.

Motor timing research confronts a related issue. [Wing and Kristofferson (1973)](https://doi.org/10.3758/BF03198607) studied serial dependence in repeated timed responses and separated timing and response delays under a model. Their [companion paper](https://doi.org/10.3758/BF03205802) describes limitations of candidate accounts of variability. Those are periodic motor tasks, not alternating marks, semantic gaps and contest exchanges. Here the same algebra can apply at the detector with a perfectly repeatable source. A claim about motor control needs evidence upstream of that detector.

## The operating situations that a benchmark must keep apart

The following cases are proposed tests synthesized from the [radio evidence](03-radio-path.md), [operating evidence](04-language.md) and [decoder reports](06-machine-evidence.md). Severity is relative to what information remains. These are not quantiles of amateur traffic, a universal ordering, or a claim that the difficult cases occur at one particular SNR.

### 1. Moderate irregularity with a strong isolated signal

A person alternates regular dot trains and individually formed dashes. Larger gaps stretch slightly as a new phrase begins. Most element classes separate well. A fixed-speed program may already work. A local adaptive method should earn its complexity by improving new senders without inducing oscillations after a single long dash. Observe whether wrong decisions cluster at beginnings, endings, dot-to-dash transitions or a particular sign. Compare a keyer's output with the same operator's manual rendition before attributing this to ability.

### 2. Adequate marks with unstable boundaries

The operator clips the gap between two familiar characters and hesitates inside a less familiar one. An immediate decoder might turn TEST into NV, or one group into several. Check whether the right spelling survives in a list before applying context. If it vanished at the first threshold, a later spell checker must reconstruct the missing alignment. Conversely an operator really can send NV. Feed both versions with misleading prior text. Measure how often the prior reverses a correct timing decision.

### 3. A routine opening followed by unfamiliar material

A computer sends a stable call. A person takes over for the report, changes pace, asks for a repeat and adds a mixed-language sentence. The early part supplies excellent time and frequency evidence but may be a poor guide to later spacing. Keep pitch continuity and timing-style continuity as separate questions. Compare a model that slowly follows one clock with one that can start a new clock at a cost. A long pause inside a name must not force a station change. A change of station need not have a long pause.

### 4. Correctly heard mistake, repair or change of mind

A sender transmits a wrong digit, sends the eight-dot error signal or simply stops and starts again. Another station asks for the last field. An application that reports only the eventual value can conceal both a true reception and an incorrect interpretation of repair scope. Evaluate three records separately, the emitted sequence, what a listener could recover at that time, and the final field after any confirmed correction. An error in the source is not a license for a decoder to silently edit the literal copy.

### 5. Firmware ID under a live conversation

The repeater carrier stays up. A low-level keyed tone mixes with speech. A courtesy beep precedes a noise tail. RF carrier presence is useless for locating the individual marks. A fixed-ID detector can align the known pattern across occurrences and compare it with a generic ID, competing ID, speech and no-ID alternatives. Test wrong configuration, stale identity, time changes, speech alone, a nearly matching callsign and a clipped start. A suspected known ID and a fully copied unknown string are different outputs. Repeating an inference about the same cached audio provides no new evidence.

### 6. Weak but regular CW amid impulsive noise

One long mark falls below threshold in its middle. A click rings through a narrow filter during a gap. Now an observed pair of dots can be a single dash interrupted by fading, or a real pair. A short event can be a genuine high-speed dot. Test repair using the envelope and tone coherence before and after the interruption. A table of cleaned on/off lengths may have thrown away exactly the evidence needed to decide. Compare against a clean copy of the same keying with the same receiver settings.

### 7. Crowding, changing dominance and split listening

In a pileup two stations answer almost together, one stronger only during part of the call. A receiver may follow one station's prefix and another's suffix. A perfectly legal, familiar callsign could result even if neither station sent it. Test track identity and false joins, including cases in which the other half of the contact is outside the passband. Retain independent hypotheses for a reply, unrelated traffic and a collision. A role grammar cannot make an absent return channel audible.

### 8. Compound failure and genuine non-identifiability

An unknown sender comes into the passband mid-character, with a clipped prefix, a speed change, a fade over a numeral, a competing tone and an interrupted ending. A later repeat changes the numeral. Several readings can fit different subsets of the evidence. Mark the ambiguous interval, the text that is common to plausible readings, and whether a later interpretation is a repair or a second observation. A receiver that reports a polished complete field from this alone can be less useful than one that preserves an erasure.

There are exact limits as well as hard cases. If the observation process erases all samples that differ between two valid transmissions, the recorded observations cannot distinguish them under that model. With two equally probable alternatives and identical observation distributions, any forced choice has error probability one half. More generally the conditional best single answer has error one minus the largest conditional probability. External evidence can change the probabilities. It cannot recreate an independent observation of the erased mark. For a single clipped 180 ms tone with unknown scale and no context, an ideal dash at 20 WPM and an ideal dot at about 6.67 WPM are already indistinguishable by duration alone. This is why a universal worst-case transcription guarantee would be misleading.

## What would change the design decision?

- If paired clean contacts and audio have similar boundary errors, test richer timing and text hypotheses before increasing spectral complexity.
- If contacts are readable but audio loses true alternatives early, improve tracking, front-end dynamic range or edge evidence. More linguistic confidence cannot repair a missing target track reliably.
- If whole-group ranking helps ordinary words but creates credible wrong calls, restrict its influence by field and show alternatives. Measure unchanged wording, rejected fields and introduced errors.
- If ambiguity persists even for synchronized human listeners and direct key records, disagreeing references and uncertainty belong in the output and in the evaluation. Changing an annotation by majority vote is not a physical measurement.

These discriminators connect the phenomena to [implementation alternatives](07-implementation-options.md) and the [study design](08-study-design.md).

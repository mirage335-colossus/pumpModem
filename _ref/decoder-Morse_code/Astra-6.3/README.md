# Decoding natural Morse code

**Research review and exploratory measurements · 17 December 2026 · Astra-6.3**

An operator sends a dash, four dots and a dash. The marks are perfectly clear. With one rhythm they read **TEST**, with another **NV**, and with no letter breaks they form **a hyphen**. This particular TEST/NV confusion was already discussed in [QST in 1934, printed p. 18](https://www.worldradiohistory.com/INTERNATIONAL/QST/QST-1934-02.pdf#page=20). It is still a good test for a decoder. Can the software keep more than one reading alive, use the conversation to choose between them, and recognize when it lacks enough evidence?

[Start with the eight operating situations](00-real-situations.md) for a progression from uneven but clear sending to an unrecoverable collision. For the new numerical work, see [the timing and context study](10-timing-audit.md). For a design decision, read [what earlier decoders demonstrated](06-machine-evidence.md) before [the implementation options](07-implementation-options.md).

## What the evidence supports

**How thoroughly has natural sending been studied?** There is a long research tradition, spread across telegraph training, motor timing, communications engineering, psychology, assistive input and more recent machine learning. It gives valuable measurements at different points in the chain. For example, [Taylor's 1943 Table V](https://morsecode.ninja/files/The-Learning-of-Radiotelegraphic-Code.pdf#page=18) concerns selected characters sent by learners to a recorder. [Hindman and Cantley's TEMPO experiment 4](https://doi.org/10.1088/2634-4386/ae84f7) measures words in processed amateur recordings. Neither describes the joint behavior of a representative population of operators changing keys, content, speed and conversational role over time. The documented practice is richer than the available estimates of how often each behavior happens.

**How irregular can the timing be?** The familiar 1, 3 and 7 units are [standard reference lengths](https://www.itu.int/rec/R-REC-M.1677/en). An operator can make excellent dots and irregular dashes on a mechanical bug. A keyer can regularize both while leaving much of the spacing to the operator. A long pause can be a deliberate hesitation. A detector can also lose an entire intervening mark. Even errors at a single shared transition can make one duration longer and its neighbor shorter. Measuring at the key, the keyer output and the receiver answers three different questions.

**Are there real, compact data?** Yes. There are timing protocols, local recorders, historical measurements, released distributions and a large database of marks inferred from received signals. This search did **not** establish a broad, representative public archive that combines direct electrical key transitions, checked transcripts, known equipment and operators, conversational context, explicit content screening and suitable reuse terms. Politeness, permission, timing quality and transcription accuracy each need their own check. A decodable duration list can reveal the content it encodes.

**Do common words and phrases help?** They can. [Operating practice](04-language.md) gives strong reasons to distinguish a general call, a report, a request to repeat, a serial number and an informal conversation. [Controlled studies of listeners](02-human-copy.md) show that pause cues and learned sequence regularities can conflict. A simple experiment below finds a benefit from longer context on a constrained problem and counts the damage it causes. A familiar call, an expected identifier or a plausible completed sentence can still be wrong. Keep the literal copy separate from a normalized interpretation and from a later correction.

**What about existing software and activity levels?** Historical studies and modern projects show real successes on particular tasks. Their choices of input, signal selection, labels, rejection and scoring vary enough to preclude one general accuracy claim. The [activity evidence](09-mode-comparisons.md) also gives little support to the suggested historical dominance of PSK31 over CW in the sampled populations. FT8 rose rapidly in uploaded logs. Those logs do not measure conversational minutes or establish why people changed modes. Comparing spectral efficiency requires a specified message, speed, emission shaping, bandwidth definition and error criterion.

## What we measured in public annotations

The [analysis](10-timing-audit.md) uses only eligible training annotations from [cw-morse1](https://huggingface.co/datasets/parsimo2010/cw-morse1/tree/74b21bb270716bbc78659eb51fa16f8641a1962c) and four published [TEMPO measurement arrays](https://github.com/tessercode/tempo/tree/cfd40576c9803e06e19678f16734cb06d45e5d45/analysis). No raw radio signal was decoded. A *group* is a space-delimited string in a clip. It can be a fragment, a callsign, an abbreviation or a number.

| Question | Observation | Main limit |
| --- | --- | --- |
| How much does weighting vary? | Among 135,405 groups with at least two dots and two dashes, the median ratio of mean dash to mean dot was 2.947. The middle 80% lay between 2.740 and 3.290. | The 1,551,968 marks in the broader aligned sample come from selected, dependent clips. The ratio cannot isolate hand motion. |
| Is the ratio constant inside one group? | In 32,318 groups with enough of both marks in both halves, the larger half-ratio divided by the smaller had median 1.026 and 90th percentile 1.097. Even adjacent identical spellings varied. | Character composition, measurement error and real changes in sending can all contribute. |
| Do two sources have similar extremes? | With at least one of each mark, the 99th percentile was 4.307 in cw-morse1. It was 9.644 in the published TEMPO main ratio array. | Inclusion rules, devices, traffic and extraction differ. A single fitted noise distribution could badly misrepresent one source. |
| Does the surrounding word help? | With one gap erased and the rest supplied, whole-group counts corrected 45,020 local decisions and spoiled 4,994 over 1,075,668 eligible sites. | Reference spellings, marks and other boundaries were given. The rule cannot rescue a true spelling absent from the other recordings. |
| Can nearby context supply something a dictionary lacks? | With the previous group supplied, an exact-repeat rule repaired 127 decisions on previously unseen spellings. It also damaged 70 decisions across the cases where the group changed. | The preceding spelling was known perfectly. In live reception it may be uncertain, and an apparent repetition may be a correction. |

These are new descriptive calculations and constructed tests, separate from the findings of the cited authors. Site counts are highly dependent. **None of these numbers is an on-air decoder accuracy.** The [analysis script](timing_audit.py), [aggregate output and input hashes](timing_audit.txt) and [reproduction instructions](10-timing-audit.md#reproduction) are retained here. The underlying third-party files are obtainable from the cited sources subject to their terms.

## Where to look

| Chapter | Question it answers |
| --- | --- |
| [00 · Operating situations](00-real-situations.md) | How do the same marks acquire different meanings, and when is recovery impossible? |
| [01 · Sending](01-sending.md) | What do direct recordings, historical studies and modern off-air estimates say about fist, timing and key type? |
| [02 · Human copy](02-human-copy.md) | What do learners and experts hear, retain and infer? Where does transfer to software break down? |
| [03 · Radio path](03-radio-path.md) | How do filtering, propagation, noise, other stations, gain control and speech mixed with an ID change the evidence? |
| [04 · Language and interaction](04-language.md) | How do abbreviations, joined signs, cut numbers, turns, repeats, corrections and local practice constrain a reading? |
| [05 · Available data](05-data.md) | Which sources contain original intervals, derived labels, audio, logs, summaries or synthetic examples? |
| [06 · Machine evidence](06-machine-evidence.md) | What was scored, on which senders and recordings, with how much assistance? |
| [07 · Implementation options](07-implementation-options.md) | Which competing approaches suit each use, and what results could change that choice? |
| [08 · Study design](08-study-design.md) | How could a compact duration record, synchronized observations and independent labels support a fair test? |
| [09 · Mode comparisons](09-mode-comparisons.md) | What do participation surveys, contact logs, message formats and bandwidth calculations establish? |
| [10 · Timing and context study](10-timing-audit.md) | How were the within-group, between-group, spacing and contextual results computed? |
| [11 · Further timing and practice sources](11-coverage-review.md) | How well do trained rhythm tasks and repeated French practice broadcasts represent natural sending? |

## A practical research priority

The most informative comparison would record **the same event at several points**. Take electrical transitions, keyer output and, where permitted, a synchronized received signal. Preserve an independent record of the intended message, errors actually sent, corrections and what listeners could recover. Collect ordinary operation separately from deliberately difficult cases. Include the silence, missed signals and disputed intervals that a collection built from successful decodes would omit. The [small example record](08-study-design.md#the-small-record-and-the-evidence-beside-it) shows how to start with on/off durations without discarding the meaning of a missing observation.

Then test how much is lost at each step. On stable firmware IDs compare ordinary pattern matching with bounded timing alignment and wrong-ID controls. On manual traffic compare simple adaptive timing with alternatives that defer uncertain boundaries, then add words, repetitions and turn history one at a time. On mixed signals first check whether the right station survives tracking. Count wrong calls and numbers, invented text in quiet periods, omissions and time to a stable answer. Report what fraction of the traffic was actually attempted.

These are proposed comparisons. A simpler implementation may be sufficient for a particular receiver. Better implementations may emerge from other approaches or new data. No production decoder, collection campaign or receiver qualification was undertaken here.

## How to read the sources

This is a targeted narrative review with a reproducible numerical supplement. Searches covered hand and automatic telegraphy, Morse timing and recognition, human copy and learning, HF propagation, repeater controllers, operator language, contest records, timing protocols, datasets and recent receiver projects. Historical references were followed through journal articles, scanned theses and training sources. The search included some non-English leads and was predominantly English-language. It is neither a systematic multilingual census nor a pooled meta-analysis. Unindexed archives, private collections and inaccessible full texts remain gaps.

Citations are next to the claims they support. Sections identify abstract-only evidence, secondary reports and project self-evaluations where relevant. A standard establishes a convention. A manual documents a possibility. An operator's account can suggest a failure case. A controlled study measures a defined task. A released array permits a check of its numbers. These roles are different. The [earlier Opus research](../Opus-5.5/README.md) provided leads, including details of Hagger's thesis that could only be checked against secondary notes here. This review adds new calculations and separate source checks, and leaves that earlier material intact.

**Terms.** CW is the amateur shorthand for continuous-wave keyed Morse. HF denotes high frequency, RF radio frequency, and IQ the in-phase and quadrature samples of a signal. A QSO is a radio contact. An ID identifies a station. WPM is the conventional words-per-minute speed. SNR compares signal and noise power in a specified bandwidth. CER is character error rate, usually the sum of substitutions, insertions and deletions divided by the reference character count. Older reports sometimes use different scores.

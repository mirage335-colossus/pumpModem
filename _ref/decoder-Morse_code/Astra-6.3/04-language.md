# What operators send, and what a decoder can infer

This chapter concerns the content of a transmission and the interaction that produces it. It treats International Morse used by radio amateurs as the main case. A repeater identifier, a contest exchange, a formal radiogram and a long conversation have different purposes, even when all use the same alphabet. A reader can use this chapter independently of the timing and channel studies.

## Strength of the evidence

There is substantial documentation of conventions. IARU and ARRL operating guides describe recommended practices, and contest rules specify fields for particular events. These are useful evidence that a convention exists and for interpreting its intended use. They do not measure the frequency with which operators follow it. An actual transmitted exchange can omit, repeat, reorder or miscopy a field.

Historical work by Kristen Haring documents the social use of radio jargon, including its spread from Morse into voice and writing. Carlo Consoli, with a contribution from linguist Augusto Ancillotti, analyzes the lexicon and procedural patterns in an amateur teaching book. Both are valuable qualitative sources. Neither supplies a representative, time-aligned corpus from which to estimate present-day phrase probabilities. Consoli explicitly labels the contact in his worked example hypothetical. The cited amateur video with a keyer-side transcript is closer to a real exchange, but represents one side of one contact, with the author's transcription and no independent timing verification here.

An experiment that enrolled 25 experienced Morse users and retained 21 for analysis examined comprehension, transcription and immediate recall. It provides evidence that meaningful interpretation and letter transcription can dissociate. It does not measure the probability of any phrase on the amateur bands or demonstrate that a language model improves noisy radio decoding. See [Comprehension of Morse Code Predicted by Item Recall From Short-Term Memory](https://pmc.ncbi.nlm.nih.gov/articles/PMC8642092/), Methods and Discussion.

The useful conclusion is that contextual regularities are plausible and in some settings documented. Their strength, variation by station and incremental value over a timing-only decoder remain empirical questions.

## Several kinds of traffic

| Setting | What constrains content | What remains uncertain |
| --- | --- | --- |
| Automatic station identification | A configured identifier and possibly a repeated schedule | Actual identifier, device configuration, interval, other traffic, and whether the transmission is an ID |
| Calling CQ | A general call, often followed by the calling station and an invitation | Repetition count, omission of DE or K, special event suffixes and other callers |
| Brief contact or DX operation | Callsigns, reports and acknowledgments often suffice | Callsign spelling, whether the reply is addressed to this station, report and exchange |
| Contest | Rules constrain some fields for a particular event and edition | Actual received text, number of repeats, unusual calls and even which contest is active |
| Ragchew | Shared operating conventions and conversation history suggest topics | Arbitrary names, languages, personal experiences and topic changes |
| Formal traffic net | Message structure, directed turns and checks are defined by the applicable procedure | Actual message text, spelling, corrected groups, missing or duplicated words |

The categories can overlap. A contest contact may become a longer conversation, a station may send an ID while other stations are audible, and a formal net can contain casual coordination. Do not force a classification from a single CQ or 73. The [IARU operating procedures](https://www.iaru-r1.org/on-the-air/eop/) provide examples of contact styles and abbreviations. The [ARRL NTS sending-on-CW guide](https://www.arrl.org/files/file/Public%2520Service/MPG304A.pdf) describes a narrower formal-message setting. Their conventions serve different purposes.

In the United States [47 CFR 97.119](https://www.ecfr.gov/current/title-47/chapter-I/subchapter-D/part-97/subpart-B/section-97.119) requires identification at the end of a communication and at least every ten minutes during a communication for the stations covered by paragraph (a). Paragraph (b)(1) permits CW and limits an automatic device used only for identification to 20 words per minute. These provisions do not require every station to use Morse, specify one universal repeater schedule, or establish how frequently firmware generates an ID. A repeater's controller may insert an ID into otherwise voice traffic. The [ARRL auxiliary station FAQ](https://www.arrl.org/auxiliary-station-faq) explains one reason an automatically generated ID can be needed.

Other automatic identifications have different purposes. The [FAA Aeronautical Information Manual, §1-1-1](https://www.faa.gov/air_traffic/publications/ATPubS/AIM_html/chap1_section_1.html) describes coded identification of navigation aids, including VOR and NDB. It also notes that equipment may display an expected identifier from a database. That is not equivalent to receiving it from the signal. The FAA's practices are specific to navigation aids and do not supply an amateur-radio traffic distribution.

## A contact as an interaction

The following is a constructed example, with invented station labels A and B. The lines show plausible functions, not a requirement that a contact use this exact order.

~~~text
A: CQ CQ DE A A K
B: A DE B B K
A: B DE A UR RST 579 NAME LEE K
B: R 579 TNX NAME KAI K
A: R TNX 73 B DE A <SK>
~~~

The opening invites a response, the reply proposes a correspondent, and subsequent turns can acknowledge information and offer new information. A station may repeat the other call, repeat its own call, omit a previously supplied field, or ask for a fill. The same operator can send several parts before yielding. A pause may mean thinking, listening, equipment trouble, a lost signal, or a turn boundary. The state of the exchange is therefore uncertain.

Consoli's [*Zen and the Art of Radiotelegraphy*, pp. 85–93](https://cwops.org/wp-content/uploads/2019/06/Zen_and_Art_of_Radio_Telegraphy-Morse_code-r20101008m.pdf) gives a hypothetical call, reply, report, location, equipment and closing sequence and discusses evolving vocabulary and regional practice. It is a practitioner account with linguistic interpretation, including collaboration with a linguist. Its claims about syntax and the relationship to natural language are observations and arguments, not a measured grammatical model. In particular the account's broad claims about the language should not be converted into hard constraints.

An actual but narrow example is [AA4OO's account of a contact with W1SFR](https://www.youtube.com/watch?v=1sHX6hN_UrM). The description supplies the author's captured keyer-side text and describes weather, equipment, a correction and a closing. It is not a transcript of every signal at the remote receiver. Its sample demonstrates possible mixtures of ordinary sentences, abbreviations and corrections. It cannot establish population rates or physical timings.

The distinction between speaker and addressee matters. In a conventional sequence X DE Y, X is the addressed station and Y is the sender. Yet a bare callsign can be a call, a repeated copy, a correction, or the station being sought. A call heard in one direction can suggest an alternative in the other direction. It cannot prove which station actually transmitted a later signal. A pileup can contain several overlapping callers and a station may use split frequencies.

### Roles and turns

Useful candidate states include general call, response, report, information exchange, request for repetition, acknowledgment and close. These are proposed states for an experiment. Their boundaries are often uncertain. Examples include a repeated call after no response, an interrupted exchange, a report without an explicit report label, a partial copy and a retry. The model should allow a transition back to earlier states and an unclassified state.

The following constructed example illustrates the value of delayed commitment.

~~~text
heard:  ... DE [K?]7ABC K
later:  K7ABC DE [other call] ...
~~~

The later repetition could support K7ABC if the same call and role are supported by the signal. It could also be a different station's call, a mistaken copy, or a correction. A decoder can retain both readings and display the evidence for each. A repeated call copied from a memory keyer is not necessarily an independent observation of the underlying information. Multiple receivers can also share the same interference or use the same upstream spot.

## Abbreviations and procedural signals

Keep the transmitted characters, the operating interpretation and the expanded wording as separate representations. For example, TNX may mean thanks, but a literal copy should remain TNX. The expansion can vary with context. A typographic abbreviation in a manual does not always describe the exact transmitted symbol stream.

| Form | Typical amateur interpretation | Caution |
| --- | --- | --- |
| CQ | General call | Can appear inside a quoted or repeated message |
| DE | From, commonly between addressed and sending calls | Ordinary letters can also occur inside words and calls |
| RST | Readability, strength and tone report | A report can be omitted or transmitted without a label |
| QTH | Location | With a question mark it can ask for a location |
| QRS | Send more slowly | Some contexts use a request, others a statement or instruction |
| QRM / QRN | Interference / atmospheric noise | Usage and precision vary among operators |
| QSB | Fading | May be a comment on reception |
| QSL | Acknowledge or confirm | May refer to a confirmation or a card |
| TNX, PSE, AGN, ES | Thanks, please, again, and | Spelling variants and complete words coexist |
| RIG, ANT, PWR, WX | Equipment, antenna, power, weather | Often introduce free-form values |
| 73 | Conventional closing regards | Numeric characters are still possible in other contexts |

The [IARU Region 1 operating guide](https://www.iaru-r1.org/on-the-air/eop/) and [ARRL operating aids](https://www.arrl.org/operating-aids) document amateur interpretations. [ITU-R M.1172, Annex 1](https://www.itu.int/rec/R-REC-M.1172-0-199510-I/en) specifies a maritime Q code, including how questions and supplementary groups are expressed. Its service scope matters. Do not assume every amateur usage has the same expansion as the maritime definition.

Procedural signs can be sent without the ordinary character gap between their constituent letters. Conventional written names such as `<AR>`, `<BT>`, `<SK>` and `<HH>` are not necessarily a request to emit the corresponding separately spaced letters. Some patterns coincide with punctuation or with letter sequences when boundaries are uncertain. For instance the International Morse plus sign and the joined AR pattern have the same element sequence. Their interpretation depends on use. The [ITU-R M.1677-1 recommendation](https://www.itu.int/rec/R-REC-M.1677-1-200910-I/en) defines signals and spacing. The [ARRL NTS guide](https://www.arrl.org/files/file/Public%2520Service/MPG304A.pdf) gives service-specific sending practices. K is an ordinary letter pattern used as an invitation to transmit. Treating every named procedural expression as an inseparable sign would lose real alternatives.

Haring's historical account describes the cultural role of such jargon and its movement into speech and writing. The historical examples include disagreement over appropriate use. See [*Ham Radio's Technical Culture*, excerpt “The Rich History of Ham Radio Culture”](https://thereader.mitpress.mit.edu/the-rich-history-of-ham-radio-culture/), sections on Morse and “Secret Language.” This helps explain why a convenient glossary can contain forms familiar to operators even when they are not dictated by an international standard.

## Cut numbers and literal letters

Operators sometimes shorten figures, especially in contests. A documented example mapping is T for 0, A for 1, E for 5 and N for 9. Other cut-number conventions exist. The [IARU third-edition guide, §II.9.22](https://www.iaru-r1.org/wp-content/uploads/2021/01/Eth-operating-IARU-ENGLISH-version3-2010-amended-2021.pdf) gives examples and describes differing forms. The [CQ WW rules FAQ](https://cqww.com/rules/faq.htm) explicitly discusses converting cut numbers to zone numbers for logging. These sources describe practice and logging expectations, not measured prevalence.

The distinction is particularly consequential because T and 0 are different Morse patterns. A short T can be intentional cut zero, an ordinary letter, or a distorted observation of another character. An N may represent a literal N in a callsign and a 9 in a report. The field context can help interpret it. An output intended as a faithful transcript should preserve the observed cut letters, with a separate normalized field when appropriate.

Consider these constructed cases.

- In a known report field, a plausible literal 5NN may normalize to 599. The same N characters in a callsign must remain candidates for N.
- In a contest zone field, A4 could be a shortened 14 under one operator's convention. Without a known field or reliable mapping, A4 can be literal text.
- In a name or serial number, a previous repetition may resolve an ambiguity. An unusual value should survive when its timing evidence is strong, even if a common value is more likely beforehand.

The [ARRL NTS guide](https://www.arrl.org/files/file/Public%2520Service/MPG304A.pdf), §3.3.2, discusses a shortened zero in figure groups. It also warns that spacing and grouping affect meaning and the check count. This is evidence that even formal traffic can involve shorthand with a narrower local interpretation.

## Contest exchanges

Contest rules offer unusually clear examples of conditional structure. The [2026 CQ WW rules, §III](https://cqww.com/rules/) specify an RST report and CQ zone for CW. [ARRL November Sweepstakes rules](https://www.arrl.org/files/file/Contest%20Rules%20PDFs/2022/November%20Sweepstakes%20Rules%201_07%283%29.pdf) for 2022 specify a serial, precedence, call, check and section. Their different fields demonstrate why one universal contest grammar would be inadequate. Rules can change, so record the event and edition with any inferred structure.

The CQ WW FAQ tells entrants to log a zone based on location in certain circumstances even if a station sent something else. This is important for evaluation. A correct submitted log may contain an administratively corrected value that was never transmitted. Conversely, a miscopied log may preserve neither the intended nor the received value. Log matching is useful for identifying candidate contacts and comparing fields, but it cannot by itself establish a word-for-word ground truth.

[CQ WW public logs](https://cqww.com/results/) and [ARRL's Cabrillo tutorial](https://www.arrl.org/cabrillo-format-tutorial) provide routes to structured contact records. The latter includes example fields and explains their meaning. Such logs usually lack CQ repetitions, prosigns, mistakes, spacing and audio. A model trained on them can learn field distributions and call structure while remaining unqualified on literal over-the-air text. Split by event and station when testing generalization, and avoid making a log from the test event available as a privileged prior unless that is a separately declared scenario.

### What log checking can reveal

Scott Tuthill's [2017 ARRL 10 Meter Contest results, pp. 8–12](https://contests.arrl.org/ContestResults/2017/10M-2017-FinalFullResults.pdf#page=8) analyze cross-checked contest logs. The report says 71,174 of 98,105 reported contacts could be cross-checked, with 2,212 showing some error. Its table reports CW exchange errors of 0.75% for letter exchanges and 3.61% for serial-number exchanges. These are log-checking rates in that event and its conditions. They combine human copying, software assistance, data entry and other errors. They are not measured error probabilities for isolated Morse characters. The report explicitly discusses prefilled logging fields and cut numbers as possible contributors.

The report also describes calls logged with a final K that may have been the invitation to transmit. This is a proposed explanation for particular log discrepancies. Without the original audio and timing, it cannot establish what was sent or why each error occurred. It illustrates how a plausible callsign and a procedural sign can compete at a boundary. The author also notes cases compatible with keyboard slips and acknowledges uncertainty about their cause.

For a study of context, the result motivates measuring exact exchange fields separately from callsigns. It does not prove that a restricted list of regions causes the lower error rate. Letter and serial exchanges differ in length, variability, operator population and availability of prefill. A controlled experiment would hold the acoustic evidence fixed while varying the information supplied to the decoder.

## Conversation and local variation

After an initial exchange, a ragchew can include location, weather, equipment, antennas, hobbies and arbitrary personal topics. These are examples documented in operating literature and the cited contact, with no verified population frequency. The use of short forms reflects both convenience and community convention. A sender may spell out a familiar abbreviation, use an idiosyncratic spelling, switch languages, or use a computer macro for a familiar part and a key for the rest.

An English-based abbreviation inventory cannot define all messages. International Morse is a symbol code, and the same letters can carry different language content. National extensions and other Morse systems require explicit interpretation choices. [ITU-R M.1677-1](https://www.itu.int/rec/R-REC-M.1677-1-200910-I/en) lists the international signals. The IARU guide discusses contacts across language boundaries. A language prior may be uncertain even when the character sequence is clear. Romanization, omitted accents and mixed-language phrases can create multiple expansions of one literal sequence.

For example, the constructed sequence “R QTH ...” may precede a location, while “R” in a callsign is a letter. A heard “HI HI” can indicate laughter in amateur usage, as Haring documents, but those letters may also occur in other text. A decoder should keep the original sequence and present semantic annotations as optional interpretations.

Context operates at different scales. A neighboring character may help resolve a gap. A word may favor one segmentation. The current turn may identify a report field. Earlier turns may supply a repeated name. The station's past behavior may suggest a preferred greeting. Each additional scale brings a possible failure if the earlier inference was wrong. No study cited here establishes the magnitude or persistence of individual operator phrase preferences.

## Repairs, repeats and disagreements

Formal traffic procedures give unusually specific evidence about repairs. The [ARRL NTS CW guide, §3.3.2.4–3.3.2.7](https://www.arrl.org/files/file/Public%2520Service/MPG304A.pdf) distinguishes repetition for clarity from correction, recommends marking doubtful groups, and discusses requests for fills. It notes that an error prosign or repeated I can be used conversationally while prescribing a query for the formal message procedure. [ITU-R M.1677-1, Annex 1, Part I, §1.1.3](https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I%21%21PDF-E.pdf) defines an eight-dot error signal. Its presence alone does not specify how far to roll back a conversational transcript. Real operators may stop, repeat a letter, repeat a word, or make a longer correction.

The following constructed examples have different possible interpretations.

~~~text
NAME LEE LEE
NAME LE [error signal] LEE
NAME LEE CORRECTION LEA
NAME LEE ... NAME LEA
~~~

The first may be a deliberate repeat. The second may cancel an incomplete attempt. The third explicitly changes a value. The last may reflect a correction, another person's name, or a second sender. Preserve the transmitted sequence and separately record any inferred correction and the evidence for its scope. Repetition alone should not silently delete text.

Formal requests can identify a word before or after a reference word. Such interaction can provide new evidence, but an offline recording may capture only one direction or miss the answer. A decoder must allow unanswered questions and partial fills. In a live system, later corrections should be visible as revisions with timing and confidence, especially when a name, call, number or location changes.

## A practical contextual experiment

The [erased-gap experiment](10-timing-audit.md#what-a-single-missing-boundary-can-reveal) measures one restricted contextual effect using reference text. The following broader, signal-based experiment remains a proposal.

1. Retain timing-derived alternatives and their acoustic scores before applying a content model. Include unrecognized spans and non-text observations.
2. Compare an unconstrained character model, a modest abbreviation lexicon, and a probabilistic contact-state model on the same held-out recordings. Give each an open path for arbitrary text.
3. Add a separate repetition model that aligns repeated spans and permits changes. Keep the source of each piece of evidence explicit so correlated repetitions are not counted as independent confirmations.
4. Test each model with correct, absent and deliberately wrong context. Include uncommon callsigns, rare names, random groups, multilingual text, abrupt changes, and copies with missing turns.
5. Score literal character and word errors, exact callsign and numeric-field errors, false insertions, calibrated confidence, latency and revision frequency. Report by traffic type and sender. Measure how often context fixes a timing error and how often it changes a correct reading into an incorrect one.

For a concrete falsifier, suppose the timing evidence supports two calls equally and the contact model strongly favors the more common one. If held-out rare calls are systematically replaced, reduce or gate that prior and retest on a separate set. If the model cannot recover a missing symbol without inventing data, show an erasure or alternatives. A higher average text score can conceal worse exact-field accuracy.

Possible implementation choices include a weighted finite-state model of fields, a character or word language model, a constrained search over timing alternatives, and a learned sequence model. Each can be implemented with a fallback path. Field models are interpretable but can become brittle when the event is unknown. Learned models can represent longer context but require representative data and careful calibration. A hybrid can combine evidence, while its score weights and dependence assumptions need validation. No candidate here is established as the best decoder.

## Research design for actual frequencies

Collect consented keyer-side or transmitter-side transcripts together with received audio where practical. Identify operator, session, keying device, operating setting, language and whether macros are used. Separate the intended text, emitted text, corrected text, received observations and independently annotated transcript. A keyer log may omit a hand-keyed mistake or contain edited text. A receiver-side transcript can incorporate a listener's interpretation.

Use a sampling plan that includes casual contacts, contests, nets, automated IDs and difficult reception. Operators who volunteer clean examples are likely to differ from the target population. Record selection and missingness, including unintelligible material. Avoid estimating a universal phrase distribution from training examples, polished teaching recordings or contest logs. Public availability does not establish permission to redistribute a recording or personal information.

Count occurrences by opportunity as well as by total time. For example, estimate the distribution of forms at a report opportunity, and separately estimate how often a report opportunity occurs. Report uncertainty across operators and sessions, not only across many correlated characters. For a context model, distinguish evidence from the current signal from outside information such as a callsign database. Assess the effect of stale or wrong external information.

The user's intuition that detailed linguistic patterns must be extensively measured remains an open empirical question. Searches for Morse amateur discourse, CW corpora and linguistic analyses found the qualitative sources above and structured contest records. They did not establish a representative, independently transcribed corpus of natural CW conversations. A broader historical or non-English literature search could change that conclusion.

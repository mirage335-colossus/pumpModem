# Morse messages for Data Pump

[**Decoder context and factual references**](context/README.md) supplement the examples with real repeater names and calls, documented Morse IDs, scheduled beacons, vocabulary, shorthand, phrase patterns and competing interpretations. The [coverage audit](context/COVERAGE.md) explains N5OAK, the broader FM and club callsign sources, and the comparison against independent practice texts. The [combined lookup](context/lookup.tsv) groups candidates with identical marks so that spacing, frequency and conversational cues can be compared. Its sources and reuse notes are separate from the fictional messages below.

## Practice messages

[**messages.txt**](messages.txt) contains 400 distinct, polite English and amateur-radio practice messages. It is the canonical list. [**morse.txt**](morse.txt) gives the corresponding International Morse on the same line numbers. Use either list by itself or pair the lines for a reference transcription. A single-letter acknowledgment is an intentional example.

## Reuse and origin

**SPDX-License-Identifier: CC0-1.0**

The messages, their arrangement, the Morse rendering and the optional templates use the project's [CC0 1.0 Universal dedication](../../../LICENSE). They may be edited, shortened, combined, converted into tables or other derivatives, embedded in a compiled binary and redistributed, including commercially. This collection adds no attribution, share-alike or source-disclosure condition. [Creative Commons describes the scope and limitations of CC0](https://creativecommons.org/publicdomain/zero/1.0/).

These examples were generated with AI for Data Pump on 17 December 2026 and reviewed for courteous, general-audience use. No third-party message collection, practice text, recording, QSO log, book excerpt, lyric or quotation was used as source material for the lines. Ordinary words, radio abbreviations and short conventional exchanges such as `QSL` and `TU 73` can occur independently elsewhere. CC0 covers the rights the project can grant. It provides no warranty of uniqueness or clearance of unrelated third-party rights. The project license leaves other software components under their own terms.

These 400 messages are fictional examples for software and practice. Reports, schedules and device states are illustrative. The practice pairs contain no recorded timings or actual contact records. Their distribution of words, signal reports and conversation styles was chosen for variety and cannot estimate their prevalence on the air.

## File format

All three text files use plain ASCII with one record per line, LF endings, a final LF, no header and no blank records. Treat the line terminator as a record boundary. In the fixed lists the longest text is 90 bytes and the longest Morse line is 292 bytes, excluding the terminator. There are 320 messages using only uppercase letters, digits and spaces.

- In the text, a single space separates groups. The repertoire is A–Z, 0–9, space, period, comma, question mark, hyphen, slash and equals sign.
- In the rendering, one space separates characters and ` / ` separates groups. Each dot or dash is an element. For example, `WX?` is `.-- -..- ..--..`. A literal slash as in `1/2` is encoded as `-..-.`. The equals sign represents the single double-hyphen signal `-...-` often used as a separator. There is no automatic joining of letter pairs into procedural signs.
- The symbol reference is [ITU-R M.1677-1, Annex 1, Part I](https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I!!PDF-E.pdf). The notation stores no speed, envelope or operator-specific spacing.
- If changing the list, keep aligned rows together. Check distinct nonempty lines and exact decoding back to the text, including punctuation. All 400 pairs were checked this way with a separate Morse tree decoder.

## Finding examples

Line numbers start at 1. Each range contains 20 messages.

| Lines | Content |
| ---: | --- |
| 1–20 | Openings and invitations |
| 21–40 | Acknowledgments and copy |
| 41–60 | Readability and signal reports |
| 61–80 | Requests for a fill |
| 81–100 | Repeats and corrections |
| 101–120 | Pace and learning |
| 121–140 | Radios and keys |
| 141–160 | Portable operating |
| 161–180 | Antennas and the workbench |
| 181–200 | Band conditions |
| 201–220 | Weather shorthand and measurements |
| 221–240 | Device and repeater examples |
| 241–260 | Nets and club traffic |
| 261–280 | Contest and numbered exchanges |
| 281–300 | Times and schedules |
| 301–320 | Hobbies and everyday life |
| 321–340 | Outdoors and seasons |
| 341–360 | Longer conversational turns |
| 361–380 | Four conversations in five turns each |
| 381–400 | Thanks and signoffs |

Lines 361–365, 366–370, 371–375 and 376–380 are separate exchanges. In each, two speakers alternate A, B, A, B, A. Keep each exchange in order when testing context. One operator mishears a place name and receives a spelling correction. Both readings belong in the literal text.

## Optional callsign templates

[**callsign-templates.txt**](callsign-templates.txt) adds 20 patterns for calls, replies, reports, signoffs and device identifiers. It is separate from the 400 pairs. Replace `{ME}` with the sending station's base callsign and `{DX}` with the other station's callsign before encoding. Use suitable test values for local practice. For example, with `{ME}` set to `DEMO1`, the template `{ME} RPT` becomes `DEMO1 RPT`. The braces are template syntax and never go into the Morse encoder. The portable template already supplies its own `/P` suffix. The fixed examples require no substitutions.

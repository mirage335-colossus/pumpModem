# Morse context for Data Pump

Start with [lookup.tsv](lookup.tsv) for **23,153 distinct candidate spellings** and their International Morse. Read the [coverage audit](COVERAGE.md) for what was missed, the new sources and limits, and [N5OAK in Austin](COVERAGE.md#oak-hill). Use [frames.tsv](frames.tsv) and [activity-frames.tsv](activity-frames.tsv) to identify fields, then check an identifier against [the station evidence](#station-evidence). The [400 practice messages](../messages.txt) remain separate. This directory is a reference for interpreting received signals. Loading the tables does not establish what a station sent.

The [FM candidates](fm-calls.tsv) and the [U.S. club register](us-clubs.tsv) serve different purposes. The former supplies possible frequencies. The latter establishes only a license record. Together with the individual station sources there are **8,496 repeater-related calls on 13,143 distinct call/output pairs**. Only 16 source rows specify complete Morse IDs. The broader station vocabularies are optional. See [reuse and checks](#reuse-and-checks) for smaller builds.

## A real ambiguity

Three repeater calls differ only in the placement of one character boundary within a run of six dots. The third surfaced when the original list was checked against a wider sample.

| Call | Marks with letter spaces | Listed output | Operator evidence |
| --- | --- | ---: | --- |
| GB3IH | `--. -... ...-- .. ....` | 439.725 MHz | [South Anglia Repeater Group](https://sargroup.co.uk/) lists the Ipswich Hospital station. The listing does not establish its complete Morse text. |
| GB3SS | `--. -... ...-- ... ...` | 145.600 MHz | [Moray Firth Amateur Radio Society](https://www.mfars.club/gb3ss/) lists analog and digital voice. Exact keyed text remains unknown. |
| GB3HI | `--. -... ...-- .... ..` | 145.700 MHz | [Central Scotland FM Group](https://www.csfmg.com/GB3/GB3HI.htm) describes the Isle of Mull station and its Morse ID `GB3HI G`. The last G is a tone letter. |

If all six dots are distinct but their spacing is unclear, compare gaps after the second, third and fourth dots. Receiver tuning and approximate location can help. A separate G is further evidence for GB3HI. It could be clipped, or it could belong to another transmission. With an unlabeled audio clip, the audio pitch does **not** identify which radio frequency was tuned. Preserve all three calls and alternatives outside the list.

This issue occurs throughout the collection. Removing gaps gives **1,723 mark strings shared by 3,807 spellings** in the full index, versus 299 shared by 719 spellings in the smaller curated index. The calculation groups exact dot/dash sequences and ignores every character and word gap. It includes aliases and punctuation, and says nothing about how often people confuse those readings. For example, `TEST`, `NV`, `DIT` and a literal hyphen all yield `-....-`. A contest invitation, a state field, keying instruction and a hyphenated expression favor different answers.

## Files and provenance

The tables are UTF-8 TSV with a header, literal tabs and LF records. Fields have no quoting or backslash escaping. The [combined lookup](lookup.tsv) is entirely ASCII. One form can have multiple meanings. Counts below refer to data rows in each source table and overlap across files. Public reference pages and rule editions were consulted on **17 December 2026**. The URLs in individual rows and the sources below are for checking the facts. The lookup needs no network access.

| File | What it contributes |
| --- | --- |
| [words.tsv](words.tsv) and [word-extensions.tsv](word-extensions.tsv) | 2,480 original words plus 195 additional words and spellings grouped by topic. Includes ordinary connective words, inflections, punctuation-free contractions, numbers, local time, weather, geography, social conversation, equipment and station messages. |
| [phrases.tsv](phrases.tsv) | 830 short expressions and phrase fragments in 17 settings, including invitations, turns, signal reports, fills, common prose, club activities, cards and closing exchanges. |
| [abbreviations.tsv](abbreviations.tsv) | 298 uses of 282 forms. Includes conversational variants and older telegraph language. The historical category deserves a separate prior. |
| [operator-usage.tsv](operator-usage.tsv) | 138 additional procedure and traffic readings, including all 87 assigned ARL numbers in the January 2025 reference and seven basic HX handling instructions. |
| [q-codes.tsv](q-codes.tsv) | 115 senses of 98 signals. Separates ITU radio meanings, ARRL traffic-net signals and amateur shorthand. |
| [radio-terms.tsv](radio-terms.tsv) | 306 technical terms, activity and club names, equipment, propagation, units, scheduled station clues and report examples. |
| [regional.tsv](regional.tsv) | 122 entries about French, Spanish, Italian, German and Japanese practice. Includes proposed expressions, contest vocabulary and teaching labels, each with context. |
| [signals.tsv](signals.tsv) | 32 procedural and punctuation readings with exact mark sequences. Includes joined and spaced alternatives and Japanese code changes. |
| [contest-fields.tsv](contest-fields.tsv) | 111 event-specific readings, invitations, cut numbers and examples of possible fields. Rules are evidence for structure. Example numbers do not estimate their frequency. |
| [frames.tsv](frames.tsv) and [activity-frames.tsv](activity-frames.tsv) | 62 general pattern rows and 30 activity-specific rows. A single pattern may apply to several events. |
| [locations.tsv](locations.tsv) | 105 location interpretations, including 85 ARRL/RAC sections, US and Canadian postal forms and two former section codes. |
| [call-series.tsv](call-series.tsv) | 952 international allocation ranges grouped under 205 labels. See [split and shared allocations](COVERAGE.md#international-call-series) before matching amateur calls. |
| [call-prefixes.tsv](call-prefixes.tsv) and [call-qualifiers.tsv](call-qualifiers.tsv) | 185 selected international prefixes and 36 narrower usage clues, separate from whole words. |
| [repeaters-na.tsv](repeaters-na.tsv), [repeaters-eu.tsv](repeaters-eu.tsv), [repeaters-world.tsv](repeaters-world.tsv), [repeaters-texas.tsv](repeaters-texas.tsv) and [repeaters-id.tsv](repeaters-id.tsv) | Named repeater systems, sites, output frequencies and documented ID or courtesy behavior where available. |
| [fm-calls.tsv](fm-calls.tsv) | 8,439 distinct call candidates with 13,038 possible FM output frequencies paired to calls, including conflicting and inactive reports. |
| [us-clubs.tsv](us-clubs.tsv) | 11,945 distinct active amateur club calls from the December 13, 2026 FCC snapshot. The numeric key identifies the license. |
| [ibp.tsv](ibp.tsv) | 18 International Beacon Project identifiers with locations, locators and schedule offsets. |
| [practice-counts.tsv](practice-counts.tsv), [practice-coverage.tsv](practice-coverage.tsv) and [practice-audit.tsv](practice-audit.tsv) | Observed use of selected words in a small, separately identified set of practice texts. [Method and denominators](#which-words-are-common). |

**Three kinds of evidence matter.** A station operator can document a particular identifier. A contest organizer or handbook can document a convention. A plausible combination of these facts is still a hypothesis. In particular, the English vocabulary and phrases are independently curated candidate lists. They combine everyday language, conventional short expressions and newly assembled variants. No claim is made that every combination was heard on air or that the list is a frequency ranking. Compare the [SKCC contact guide](https://www.skccgroup.com/member_services/beginners_corner/), [IARU operating guide, chapter II.9](https://www.arrl.org/files/file/DXCC/Eth-operating-EN-ARRL-CORR-JAN-2011.pdf#page=22), [ARRL CW traffic procedures](https://www3.arrl.org/files/file/Public%20Service/MPG304A.pdf) and [CWops practice instructions](https://cwops.org/wp-content/uploads/2024/01/Practice-Instructions-and-Homework-Assignments-Beginner-CW-Rev-4.2.7.2.pdf#page=42). A source in a TSV row supports the underlying concept, code or convention. The interpretation cues and the construction of illustrative exchanges are editorial judgments.

## Station evidence

The five individually sourced repeater tables cover **136 calls on 199 distinct call/output pairs** spanning North America, Europe, Oceania, East Asia, southern Africa and Brazil. The sample is selective. A club can reuse a call at several sites or on different bands. A site name sometimes describes a coverage area or network. Use it as metadata unless there is evidence that the name was keyed. Here `output_mhz` is the output frequency in MHz. In the wider [FM table](fm-calls.tsv), `outputs_hz` is a list of integer Hz. Read each frequency with its corresponding flag. The [audit](COVERAGE.md#the-wider-fm-table) explains why the two collections overlap only partially.

| Value in `evidence` | Rows | Interpretation of `morse_text` |
| --- | ---: | --- |
| `text` | 16 | The operator or club specifies Morse ID text, in some cases in a historical or test configuration. |
| `fragment` | 6 | Only a stable portion of a longer CW message is used. |
| `courtesy` | 7 | A separate character or short group associated with access, between transmissions or with a controller state. |
| `cw` | 15 | A source describes CW identification or capability, without establishing an exact, reliable string. |
| `listed` | 157 | Station details only. Some services are digital or identify by voice. |

A dash in the text column is a missing value. Two W3GA rows describe one service, with separate site and conditional Morse evidence. The two GB3TD courtesy rows also describe one service. Its [operating guide](https://www.rrg.org.uk/gb3td/GB3TD_userguide_2022.pdf#page=1) gives K on normal access and P under battery backup. A [VK2RMP description](https://www.iars.org.au/?page_id=2427) gives a changing temperature and voltage after identification. The [Quinte club report](https://www.quintearc.ca/qrm/2025/QRM%202025-10.pdf#page=4) even describes an incorrect CW ID. A database match cannot resolve a contradiction with strong acoustic evidence by itself.

Recheck the linked operator source, local reception and service status before using an entry as a strong prior. Record the date of an actual reception separately. These are documentary snapshots, with no live reception verification. A frequency match alone should not produce an ID, and a known call should not complete a clipped ending without an uncertainty indication.

### Scheduled messages

For the [NCDXF/IARU beacon schedule](https://www.ncdxf.org/beacon/beaconschedule.html), the frequencies in kHz, in order, are **14100, 18110, 21150, 24930, 28200**. Let b be the zero-based index in this list. The expected start, in seconds modulo 180 from the UTC hour, is `(start_s_14100khz + 10*b) mod 180`. For example, W6WX has a nominal start at 20 seconds on the first frequency and at 60 seconds on the last. The announced pattern is the call at 22 WPM and four one-second dashes. Nominal power is 100 W for the call and first dash, then 10, 1 and 0.1 W. A missing last dash is unsurprising on a weak path. The [project's current schedule](https://www.ncdxf.org/beacon/) and [location table](https://www.ncdxf.org/beacon/beaconlocations.html) are separate from actual reception. Preserve silent slots when a beacon is off. Do not compress the schedule.

The [W1AW operating schedule](https://www.arrl.org/w1aw-operating-schedule) distinguishes 18 WPM bulletins from practice at several speeds. It lists 1.8025, 3.5815, 7.0475, 14.0475, 18.0775, 21.0675, 28.0675, 50.350 and 147.555 MHz for Morse transmissions. Time of year matters because the local schedule stays fixed. A copied `QST DE W1AW` can close a practice item.

In [IARU Region 1 ARDF rules, 2025](https://www.iaru-r1.org/wp-content/uploads/2025/01/ARDF-Rules_B_2025.pdf), five fox transmitters use MOE, MOI, MOS, MOH and MO5. One through five trailing dots identify the sequence. The middle character is letter O. The classic cycle gives each transmitter one minute of five. The sprint sequence gives each twelve seconds of sixty. Do not apply the international beacon clock to these signals.

## How to use the lookup

`form` preserves spelling. Spaces in `morse` separate characters. A slash surrounded by spaces denotes a group boundary. A literal slash encodes as `-..-.`. Angle brackets mean one joined procedural signal. Thus `SK` is `... -.-`, and `<SK>` is `...-.-`. A form such as `E E` is one possible written grouping of two final dits. The notation specifies no measured length of the intervening silence.

`uses` is a comma-separated set of table or table-and-domain labels. Look up the form in the named table for senses, cues and references. The repeater labels require a join on `call` for `repeater:call` and on `morse_text` for the other repeater labels. Use the evidence column to distinguish what the string means. Lookup order puts identical mark strings together after stripping the grouping symbols. Neither the number of labels nor row order denotes probability. Repeated citations are not independent observations.

Use one or more literal alternatives from the signal, then compare the retained mark, gap and speaker evidence with these cues.

| What may have been heard | Evidence worth retaining |
| --- | --- |
| `DE`, `B`, `TS` | The same dash and three dots. Between two calls, DE often puts the addressee first and the sender second. In a section, DE may be Delaware. |
| `5NN AE` | In an appropriate contest, 599 and zone 15 are possible. In ordinary text AE may be letters. The [worked example and extended cut scheme](https://www.swodxa.org/wp-content/uploads/2018/12/Cut-Numbers.pdf#page=1) include G for 7 and D for 8. Do not expand every N in a callsign. |
| `T` after digits | A possible SKCC Tribune suffix. Inside a numeric field T may be zero. See the [club handbook](https://www.skccgroup.com/SKCC_Handbook_2025_English.pdf#page=6). |
| `ONE`, `SK`, `VA` | Section codes can mean Ontario East, Saskatchewan or Virginia. Joined SK and VA have exactly the same end-of-work pattern. A later report may also use SK for a deceased operator. |
| `QTH IS`, `Q65` | Same marks, different boundaries. A town name supports the first reading. A discussion of digital modes supports the second. |
| `BK`, `KN` | Some [operating guidance](https://www.arrl.org/files/file/DXCC/Eth-operating-EN-ARRL-CORR-JAN-2011.pdf#page=22) describes two spaced letters. [Equipment documentation](https://www.radiomanual.info/schemi/Vari/Preppcomm_MMX_user_2023.pdf#page=61) recognizes joined forms. Preserve both. |
| `<SN>`, `<DO>` | A Japanese code change can alter the meaning of subsequent signals. Japanese syllable labels and romanizations in the regional table are excluded from the International lookup. See the [A1 Club explanation](https://a1club.org/CW_J_e.htm). |
| `<HH>`, `II`, `WA` | An error, a repeat for clarity and a request for the word after an anchor are different operations. Retain earlier text and the scope of any later correction. |

### Interpreting frames and calls

In both pattern tables, braces enclose variable fields. The patterns are possible sequences, not full grammars. Repeated field names suggest a repeat but allow corrections. Static examples from a rulebook are not proof of what was heard.

- `TX` and `RX` denote sending and addressed calls. `PREFIX` is an additional operating prefix. `IBP` is a beacon call. Test both sides of a slash. Match a complete call candidate before applying a prefix hint.
- `RST` denotes readability 1–5, strength 1–9 and tone 1–9, sometimes with cuts or a qualifier. [ARRL reporting guidance](https://www.arrl.org/files/file/Public%2520Service/fsd220.pdf#page=1) describes C, K and X. `SERIAL`, `COUNT`, `POWER`, `AGE`, `VALUE`, `DATE` and `MEMBER` are different fields even when they share digits. Keep leading zeros, decimal markers and units.
- `CQZONE`, `ITUZONE`, `HQ`, `GRID6`, `CLASS`, `PRECEDENCE`, `STATE`, `PROVINCE` and `SECTION` depend on the event. A six-place Maidenhead candidate has two letters A–R, two digits and two letters A–X. This is a spelling check. It cannot establish a transmitter's position. `CHECK` can be a group count or a year, depending on the service.
- `YEAR` can follow HAM SINCE. `IOTA`, `PARK`, `SUMMIT` and `WWFF` identify sites in different programs. An `OTHER` prefix on a site field introduces another reference. `DISTRICT` and `DOK` are distinct event-specific geographic or club codes. In WAE QTC traffic, `SERIES` precedes a count. `TIME` is the earlier UTC contact time and `WORKED` is the earlier correspondent, who may differ from both current operators.
- `TEXT`, `NAME`, `PLACE`, `OLD`, `NEW`, `ANCHOR`, `LEFT` and `RIGHT` allow open text or reference spans. Do not limit an unknown field to familiar words.

[ITU allocations](https://www.itu.int/gladapp/Allocation/CallSigns) describe administrations. They do not establish a license, an award entity or a current location. Compare [Liechtenstein's HB0 explanation](https://www.llv.li/de/landesverwaltung/amt-fuer-kommunikation/funkfrequenzen/funkdienste/amateurfunk) with the broader HB entry for Switzerland. The [UK award conventions](https://rsgb.org/main/operating/amateur-radio-awards/worked-all-uk-crown-dependency-prefixes-awards/) supply narrower examples, with exceptions and changes over time. Do not treat missing prefixes as invalid.

Location fields use [USPS](https://pe.usps.com/text/pub28/28apb.htm), [Canada Post](https://www.canadapost-postescanada.ca/cpc/en/support/articles/addressing-guidelines/symbols-and-abbreviations.page), the [ARRL section page](https://www.arrl.org/section-abbreviations) and the [ARRL/RAC section sheet](https://www.arrl.org/files/file/Field-Day/Generic/ARRL-RAC%20Section%20List.pdf#page=1). A dash in a metadata column means the row makes no mapping there. For example, NT is a postal code for Northwest Territories and an earlier form for the territories section, now TER. Both uses are preserved. The table includes GH and former GTA. Rules for the actual event and year take precedence.

## Which words are common?

There is no frequency estimate here for a random amateur conversation. The [expanded check](COVERAGE.md#practice-prose) covers 86 practice files. The earlier samples below remain for comparison. Their 15 files are included in the larger check. Do not add the totals.

The [earlier analysis of selected receiver annotations](../../../../_ref/decoder-Morse_code/Astra-6.3/10-timing-audit.md#what-a-single-missing-boundary-can-reveal) found strong concentration in a few on-air groups. It also showed exactly how a whole-group rule can damage unfamiliar spelling. Those training annotations and their transcript counts were not imported into this lookup.

For an independent check on **ordinary prose in CW practice**, I used the published text links in [ARRL's 20 WPM archive](https://www.arrl.org/20-wpm-code-archive). Of the 17 entries shown for 2025, nine yielded intact matching text, seven were inaccessible through the research tool and the February 4 link returned a different speed. I checked the 22 links shown for 2024 separately after fixing the word list. Six yielded usable text with both boundary markers. These are availability samples. Repeated words in one file are not independent examples of operator behavior.

| Sample | Files | All alphanumeric tokens | Alphabetic tokens | Occurrences in words.tsv |
| --- | ---: | ---: | ---: | ---: |
| 2025, consulted while refining the words | 9 | 1,232 | 1,173 | 930 |
| 2024, checked afterwards | 6 | 836 | 806 | 637 |

For reproduction, use only the files linked in [practice-coverage.tsv](practice-coverage.tsv). Uppercase English text and collapse whitespace. Keep material after the equals sign closing the `TEXT IS FROM` header and before the equals sign introducing the end-of-text trailer. Count maximal runs matching `[A-Z0-9]+`. Alphabetic runs contain no digits. Do no stemming, joining or expansion. Compare each run exactly with the first column of the word table. The 2024 coverage is 637/806, about 79% of alphabetic occurrences. This is vocabulary coverage on practice prose. It is not a character recognition score. Reader extraction can differ on control characters, line breaks or subsequently replaced files.

[practice-counts.tsv](practice-counts.tsv) reports only numeric totals for the 77 already selected words that occur in at least three of the 15 usable files combined. A zero means no match in that small sample. The selection threshold uses both years. Only the alphabetic vocabulary coverage was checked on the 2024 subset after fixing the vocabulary. No source text, passage order, personal call log or source audio is included.

## Reuse and checks

**SPDX-License-Identifier: CC0-1.0**

The project's original selection, organization, explanations, patterns and index builder use the [repository CC0 dedication](../../../../LICENSE). The data are meant for reuse, including derivatives compiled into Data Pump. No runtime attribution mechanism, network access or Python runtime is needed for the data. This package adds no attribution or share-alike condition. Public identifiers and conventional expressions are used as factual references. No endorsement is implied. The links do not relicense the source publications, brands, recordings or third-party databases.

The [US Copyright Office](https://www.copyright.gov/help/faq/faq-protect.html) distinguishes facts and names from their expression. [17 USC §103](https://www.law.cornell.edu/uscode/text/17/103) addresses protection in a compilation. [EU Directive 96/9/EC, articles 3 and 7](https://eur-lex.europa.eu/legal-content/EN/ALL/?uri=celex%3A31996L0009) also makes database selection and extraction relevant. The references here were independently organized from factual sources, with original explanatory text. The [source and reuse notes](COVERAGE.md#reuse-boundaries) distinguish the FCC public-domain data and the factual projection from HearHam, which permits offline application use. No raw directory, third-party conversation corpus or third-party software is bundled. CC0 applies to rights the project can grant and supplies no worldwide title warranty.

The [offline builder](build_lookup.py) checks source row structure, symbol patterns, selected numerical constraints, the beacon cycle, the practice word references, alignment with the previous 400 examples and exact equality with the saved lookup. From this directory run

```sh
python3 -B build_lookup.py
```

The full saved index combines station discovery and language candidates. For narrower distributions, generate a subset directly. `curated` skips both large station inputs. `fcc` adds the FCC club list to the curated material and omits the HearHam projection. These selections also remove the corresponding tags from overlapping entries.

```sh
python3 -B build_lookup.py --emit --scope curated
python3 -B build_lookup.py --emit --scope fcc
```

To produce a candidate replacement after editing the tables, use `python3 -B build_lookup.py --emit` and capture standard output. Diagnostics go to standard error. Review the new data before replacing the saved table. A clean check confirms internal consistency. It does not verify the continuing existence of a station, the correctness of a transcript or the benefit of any scoring algorithm.

A useful software test would compare the same signal alternatives with correct, missing and deliberately misleading context. Count repairs and introduced errors separately, especially wrong calls, numbers and invented text in silence. Keep an unfamiliar candidate and an unknown result available even when a familiar match is close.

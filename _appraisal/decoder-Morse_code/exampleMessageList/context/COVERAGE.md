# What the Morse reference covers

**17 December 2026.** The first station sample missed N5OAK and many other calls. It contained 112 calls on 134 call/output pairs. Only **72** of those pairs matched the broader FM sample below. Encoding tests had checked spelling and alignment. They could not tell us which real stations were missing.

The revised [lookup](lookup.tsv) contains 23,153 distinct spellings. Its [source tables and encoding conventions](README.md) matter more than its size. Use only the evidence relevant to the reception. In particular, a club license, an FM directory listing and an operator's description of a controller identify three different things.

| Evidence | Calls | Distinct call/output pairs | What it establishes |
| --- | ---: | ---: | --- |
| [Individually sourced systems](README.md#station-evidence) | 136 | 199 | Station names, histories and selected documented behavior, including 16 complete ID examples |
| [FM candidates](fm-calls.tsv) | 8,439 | 13,038 | A candidate base call and reported output frequency, with a source status flag |
| Intersection | 79 | 94 | A call can match while the listed frequency differs |
| Union | **8,496** | **13,143** | Candidates after deduplication, including historical, offline and uncertain entries |
| [FCC amateur clubs](us-clubs.tsv) | 11,945 | Unknown | Active club records in one U.S. license snapshot. Only 1,822 calls also appear in the repeater union |

Join the two repeater collections on uppercase call and integer output Hz. Multiply the individually sourced MHz values by one million and round to the nearest Hz. There are 201 documentary rows for 199 pairs because GB3TD has two conditional signals and W3GA has two sources. A repeated call on another frequency is not a new spelling. The pair count also cannot measure physical installations, since sites can share both call and frequency.

## Oak Hill

[Oak Hill Amateur Radio Club](https://n5oak.org/repeaters) identifies four facilities. All four appear in [repeaters-texas.tsv](repeaters-texas.tsv). The call **N5OAK** encodes as `-. ..... --- .- -.-`. The first letter ends in a dot, so six successive dots occur before the O. A damaged gap can split that run in the wrong place. After a clean N, preserving all five dots in the numeral matters. Do not insert or remove dots just to find the call.

| Output MHz | Club description | Indication in the separate FM sample |
| ---: | --- | --- |
| 147.320 | The Oak, NXP campus, South Austin | Both 0 and 1 for the same call and output |
| 147.250 | Johnson City | 1 |
| 441.775 | University of Texas campus, Central Austin | 1 |
| 441.300 | North Austin DMR, marked offline by the club | Outside this FM selection |

The club describes the first three as linked through AllStar, with 114.8 Hz access. The 114.8 Hz value concerns access signaling. It says nothing about the pitch of a CW identifier. Neither the AllStar node number 51444 nor the EchoLink label N5OAK-R establishes a keyed suffix. The [club history](https://n5oak.org/) describes the earlier W5MOT repeater on 147.320, the 2015 transition and a courtesy tone. I found no published exact Morse sequence for these facilities in those sources. The call, nickname and club initials are useful candidates with different meanings. None was measured from an on-air recording here.

The FM input also contains one ostensibly operational South Austin record east of Greenwich and another record west of Greenwich. No coordinates were carried into the table. A receiver should be able to ignore bad metadata, keep the original character evidence and leave an identification uncertain. Linked speech can occur on several outputs without the same local ID or courtesy behavior.

### Regional checks

The Texas file adds 57 pairs representing 19 calls. The operator pages support the following accounting. These are bounded roster checks, not an estimate of statewide coverage.

| Roster | Pairs included | Selection |
| --- | ---: | --- |
| [Oak Hill](https://n5oak.org/repeaters) and [its predecessor](https://n5oak.org/) | 4 + 1 | All four facilities, plus the older W5MOT association |
| [Austin ARC](https://austinhams.org/repeaters/) | 9 | Nine advertised outputs, including three D-Star modules |
| [Dallas ARC](https://w5fc.org/repeaters/) | 6 | Analog, mixed and digital entries |
| [Stephen F. Austin RC](https://www.w5sfa.org/repeaters.htm) | 5 | Bellville and Columbus outputs |
| [Williamson County ARC](https://wcarc.com/index.html) | 5 | Five access frequencies associated with the N5TT system. Individual controller IDs remain unknown |
| [Northwest Amateur Radio Society](https://nars.w5nc.net/index.php/repeater-system/repeater-status) | 5 | Includes an offline analog service. The two DMR bullets contradict surrounding text about the calls and sites. The table records the bullets and flags the conflict |
| [Denton County ARA](https://dcara.net/repeaters/) | 20 | Twelve conventional or mixed, two DMR, six D-Star voice. Excludes packet, gateway and data-only access services |
| [Southwest Dallas County ARC](https://www.swdcarc.com/wp-content/uploads/2018/04/W5WB_Repeater_User-BEmods.pdf#page=1) | 2 | Historical operating guide specifies W5WB and W5AUY in Morse |

Only 16 of these 57 pairs also occur in the broader FM selection. Some of the difference follows directly from mode and historical scope. Elsewhere the [Nittany club](https://www.nittany-arc.net/pqppdf/76%20posting.pdf#page=1) describes W3GA/R in Morse when voice identification is interrupted. The [Sussex history](https://sussexrepeatergroup.co.uk/sussex-repeater-group-history/) documents DE GB3WS E during talk-through. The [Fox River guide](https://www.frrl.org/resources/2022_files/FRRL%20ECHOLINK%20Operator%20Guide.pdf#page=1) describes a delayed K, and the [Dural account](https://www.arnsw.org.au/forms/vk2wi_morsetext3.pdf#page=2) establishes identification behavior without fixing every keyed element. Those distinctions are retained in [repeaters-id.tsv](repeaters-id.tsv).

## The wider FM table

The [HearHam application export](https://hearham.com/repeaters) supplies a wider search population. Use [fm-calls.tsv](fm-calls.tsv) as a set of possible identities for a receiver. The source includes several networks, countries, record types and update histories. It is especially useful for North American calls and quite sparse for some other regions. The collection omits many installations, even in places where it has entries.

The [offline extraction](station_sources.py) examined all 24,938 rows in the [JSON snapshot](https://hearham.com/api/repeaters/v1). Each rejected input is counted at its first failed check.

| Outcome | Rows | Reason |
| --- | ---: | --- |
| Excluded | 7,237 | No explicit FM or NFM component in the mode field after splitting on slash or plus |
| Excluded | 3,155 | Missing or zero frequency split, including many possible simplex links |
| Excluded | 276 | Output and output-plus-offset did not fall in the same selected range |
| Excluded | 392 | Unusable base call under the deliberately limited spelling check |
| Excluded | 46 | Italian feed entries such as R0a and RU8a look like channel labels in the call field |
| Accepted before merging | **13,832** | Reduced to 13,038 distinct pairs under 8,439 spellings |

The numerical windows in MHz include the lower boundary and exclude the upper one. They are 28–30, 50–54, 69–71, 144–148, 220–225, 420–450, 902–928 and 1240–1300. The purpose is to catch gross scale and split errors. These are neither regional band plans nor a test of coordination. The call check trims and uppercases ASCII, removes one terminal /R or -R for the base candidate, then accepts one or two letters, digit-letter or letter-digit followed by one or two digits and one to four letters. It deliberately misses some unusual spellings. A /R may really have been transmitted. Keep that possibility in the signal interpretation.

For a row with several comma-separated `outputs_hz`, read one position of `source_flags` per frequency in ascending order. For N5OAK the flags are `1?1`. Source flag 1 alone occurred for 12,107 pairs, 0 alone for 809 and disagreement for 122. These are values in the source's operational field. Treat 0 as a reason to look for contrary or historical evidence and ? as a contradiction. Even 1 requires verification. The numeric precision of a field does not imply a frequency measurement. Some records appear rounded or truncated. Neither an offset nor the presence of FM proves a signal is an amateur repeater or that it sends Morse.

## U.S. license check

The [FCC ULS catalog](https://opendata.fcc.gov/Wireless/FCC-Universal-Licensing-System-ULS-/x28i-i4z4/about_data) supplies a second source independent of the directory's status flags. Its [weekly amateur license archive](https://data.fcc.gov/download/pub/uls/complete/l_amat.zip) was generated December 13, 2026. The [FCC file introduction](https://wireless.fcc.gov/uls/documentation/pa_intro24.pdf#page=1) and [applicant codes](https://wireless.fcc.gov/uls/releases/d992205c.pdf#page=6) describe the data and the amateur club type.

Among 1,703,911 EN records, the licensee and amateur club fields (L and B) yielded 30,817 license-key/call pairs. I matched these to 1,703,911 HD records by **both** ULS key and call. The club statuses were 11,945 A, 12,841 C, 5,990 E and 41 T. Keeping active A records in services HA and HV gave the 11,945 calls in [us-clubs.tsv](us-clubs.tsv). The second column is the ULS license identifier. No street addresses, trustee names or contact fields are included. A separate check reversed the join order and reproduced the complete set.

A call alone can join to the wrong license. The file has an older expired record for N5OAK and a distinct active club record, 3669695. W5MOT has an expired club record and a different active record outside the club selection. This is why historical W5MOT remains in the documentary table even though it is absent from the current club list.

As a further check, 5,552 of the FM calls begin with K, N, W or AA through AL. Of these, 5,117 matched an active amateur call of **any** applicant type in the same HD snapshot. The other 435 deserve caution. This test does not establish the user of a shared installation, whether a station is operating, or the validity of an old recording. The public club table is not a full list of individual amateur licenses.

## International call series

The earlier [prefix hints](call-prefixes.tsv) covered 435 of 952 range-to-allocation relationships in the [ITU GLAD table, Appendix 42](https://www.itu.int/gladapp/Allocation/CallSigns). That comparison expands a one-letter hint to its matching series. Differences in short country names do not count as missing. The new [call-series.tsv](call-series.tsv) groups all 952 relationships from 310 displayed allocation rows under 205 short labels, adding 517 relationships. There are 948 different two-character stems. Each token such as AB denotes ABA through ABZ. The four tokens written as ranges are literal inclusive bounds. The PJ range appears under three allocations. Keep all three.

Two stems are split by the third character. 3DA–3DM and 3DN–3DZ point to Eswatini and Fiji respectively, and SSA–SSM and SSN–SSZ to Egypt and Sudan. When an amateur numeral occupies a position which the table expresses as a letter, this comparison alone cannot resolve a split. The table cannot replace [more specific operating clues](call-qualifiers.tsv). Treat 4U and other organizational assignments separately from physical location. These series are never injected as standalone high-probability words.

## Words, procedures and exchanges

I used defined small reference sets to distinguish holes in specific activities from broad claims about conversational coverage.

| Check | Earlier result | Current result and scope |
| --- | --- | --- |
| [SKCC beginner shorthand](https://skccgroup.com/member_services/beginners_corner/) | 20/20 | All 20 forms from AGN through YL were already present |
| [CWops Fundamental v2.0](https://cwops.org/wp-content/uploads/2025/04/CW-Academy-Fundamental-Curriculum-v2.0.htm) | 28/28 words, 4/6 exact phrases | Two drills of 19 and 14 distinct words share five. The six QSO help-sheet phrases now all occur literally. The prior report pattern already allowed UR RST 5NN. HAM SINCE and its year field were missing |
| [ARRL QN net signals](https://www.arrl.org/files/file/Public%20Service/MPG404A.pdf) | 26/26 | QNA through QNZ were present as spellings. These are net procedures with role-specific meanings |
| [ARRL handling instructions](https://www.arrl.org/chapter-six-arrl-precedences-and-handling-instructions) | 0/7 | All seven basic HXA through HXG readings now appear. Distinguish combined letters, numerical parameters and special exercises |
| [NTS numbered messages, revision 20250108](https://nts2.arrl.org/wp-content/uploads/2025/01/ARL-Numbered-Texts.pdf) | No numbered set | All 87 assigned numbers among 1–99. Excluded reserved 42–45, 77, 81 and 94–99. The table contains brief topic cues, not delivery text |
| [ARRL/RAC sections](https://www.arrl.org/files/file/Field-Day/Generic/ARRL-RAC%20Section%20List.pdf#page=1) and [IBP](https://www.ncdxf.org/beacon/beaconschedule.html) | 85 section forms and 18 scheduled calls | The existing lists retain all rows from those reference editions. Actual operating dates and silent beacon slots still matter |

[Operator usage](operator-usage.tsv) adds 138 senses, including 117 spellings absent from the earlier combined lookup. An ARL number sent in words, a digit in a report and the same number used in a check have different meanings. A repeat request may mean the word after a particular anchor, a message section or the entire message. Preserve the original and repaired text separately. The [IARU's fourth edition announcement](https://www.iaru-r1.org/on-the-air/eop/) is newer than several historical operating references in the tables. Edition-specific claims remain tied to the sources in their rows.

[Activity patterns](activity-frames.tsv) add 30 rows for ten selected activities. The earlier tables already had generic serial and report patterns and several activity terms. They lacked explicit branches for the selected IOTA, Commonwealth, UK/EI DX CW, Worked All Germany, Worked All Europe QTC, Oceania DX, POTA, WWFF, SOTA and UKSMG exchanges. The links in the table identify which rules or illustrations were used, including historical editions. The [short UK/EI summary](https://www.rsgbcc.org/hf/rules/2026/ukeidxcw.shtml) gives one exchange, but [the organizer’s rule 6](https://www.ukeicc.com/dx-contest-rules.php) makes the report optional and limits the district suffix to UK/EI entrants. A logging fallback of zero does not show that anyone sent a zero. A WAE QTC can contain a different station's call and a previous contact time. POTA does not impose a single required exchange. A pattern alone should never fill in absent calls, serials or locations.

The five-language [regional table](regional.tsv) remains a small sample. It mixes operating vocabulary, award terminology and code-system clues. There is no comparable denominator for worldwide vernacular, slang, other alphabets or freely composed conversation. The [literature supplement](../../../../_ref/decoder-Morse_code/Astra-6.3/11-coverage-review.md) adds two controlled timing studies and a French practice service. Neither a larger vocabulary nor more repeated lessons resolves the shortage of representative hand-key timing and corrected on-air transcripts.

## Practice prose

I checked the dated 20 WPM practice items in [ARRL's archive](https://www.arrl.org/20-wpm-code-archive) for 2022–2026. This pass requested the date-based 20 WPM filenames directly. Of 87 dates with text entries, 86 yielded usable 20 WPM bodies. The February 4, 2025 file identified itself as 7½ WPM and lacked the expected ending. March 19, 2024 had intact speed and ending markers but lacked the publication credit line. I used the material between those markers. All 15 original sample files reproduced their previous totals. The additional files supersede the earlier access limitation for these dates.

| Year | Files | Alphanumeric tokens | Alphabetic occurrences | Original 2,480 | With 195 more | All lookup forms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 2022 | 19 | 2,702 | 2,563 | 1,997 | 2,046 | 2,127 |
| 2023 | 26 | 3,518 | 3,403 | 2,614 | 2,696 | 2,809 |
| 2024 | 22 | 3,115 | 2,995 | 2,344 | 2,388 | 2,444 |
| 2025 | 16 | 2,178 | 2,072 | 1,603 | 1,629 | 1,669 |
| 2026 | 3 | 425 | 416 | 331 | 336 | 342 |
| **Total** | **86** | **11,938** | **11,449** | **8,889** | **9,095** | **9,391** |

The [per-file evidence](practice-audit.tsv) includes SHA-256 of each original byte stream. To repeat, decode as Latin-1, uppercase and collapse whitespace. Take the span after the equals sign ending the TEXT IS FROM header and before the equals sign preceding END OF 20 WPM TEXT. For the identified March exception, start just after the equals sign following NOW 20 WPM. Count maximal ASCII alphanumeric runs. Keep occurrences containing letters only for the final three columns. Compare each whole token with the first column of [words](words.tsv), the union with [extensions](word-extensions.tsv), and the first column of the [full index](lookup.tsv). No stemming, phrase matching, punctuation restoration or case weighting is involved.

The resulting coverage is **77.6%, 79.4% and 82.0%**, respectively. Some missing words from 2023 informed the extensions. The original 2025 subset informed the older word list. The 2022 files were scored after fixing both word sets. The reader should not interpret any of these scores as estimates for natural QSOs. Practice prose, especially equipment reviews, is a different population. A matching abbreviation can also have the wrong meaning. These checks do not measure repair rate, false correction rate, signal quality or the effect of additional candidates on search cost.

## Reuse boundaries

The project's original work uses [CC0](../../../../LICENSE). The [FCC catalog](https://opendata.fcc.gov/Wireless/FCC-Universal-Licensing-System-ULS-/x28i-i4z4/about_data) marks its data public domain in the United States. [HearHam](https://hearham.com/repeaters) explicitly permits application use, including offline use. Its [terms](https://hearham.com/terms) do not provide a blanket CC0 dedication of a multi-source directory. The FM contribution consists of selected public call and frequency facts and consolidated operational flags. There are no source descriptions, contact details, coordinates, access tones, network configurations, original ordering or raw exports. No claim is made that this project can relicense any underlying database. The [Open Repeater terms](https://www.openrepeater.org/terms) include a commercial redistribution restriction and separate partner ownership, so I did not import its bulk data.

For a distribution that avoids relying on the HearHam application permission, use **`python3 -B build_lookup.py --emit --scope fcc`** from this directory and omit `fm-calls.tsv`. This makes a 16,585-form index, retaining the direct N5OAK evidence. The `curated` selection omits both large lists and has 4,674 forms. The full [lookup](lookup.tsv) includes both. All three require no external service when embedded. The project supplies no worldwide rights warranty. See the [general reuse notes](README.md#reuse-and-checks).

### Reproducing the station tables

The two input snapshots change at their original URLs. The [extraction tool](station_sources.py) uses Python 3.10 or later, reads supplied local files, prints counts and hashes to standard error and checks the saved tables by default.

```sh
python3 -B station_sources.py fcc /path/to/l_amat.zip
python3 -B station_sources.py fm /path/to/repeaters.json
python3 -B build_lookup.py
```

| Input | Bytes | SHA-256 |
| --- | ---: | --- |
| [FCC](https://data.fcc.gov/download/pub/uls/complete/l_amat.zip) | 193,398,420 | `6bcb1ff0b176b3cde47865389c0489654ee025df46a9297033d09ecadb3f6f18` |
| [HearHam](https://hearham.com/api/repeaters/v1) | 10,352,270 | `3ac365199c4f05142791a4ec3c125487113fe6036daf40e7788f4e0579e5084d` |

Append `--emit` to either extraction command for an updated candidate table on standard output. A different digest calls for a new comparison. Recheck the operator sources separately from the two large tables when updating them. The temporary downloads were removed once the reductions and independent checks agreed.

# 50 — Content and context modelling for Morse (CW) decoding: what is sent, how predictably, and how decoders can exploit it

Research notes (Opus 5.5, compiled 2026-12-17). Durable research material for a later
native C++ Morse decoder. Scope: content and behavioural structure of real Morse traffic
(mainly amateur radio) and context-modelling and decoding methods that use it. Timing
(notes 10–11), human cognition (20), channel (30), non-context decoder algorithms (40),
datasets (60) and usage statistics (70) are covered elsewhere and only cross-referenced.

Labels used for numbers: **[measured]** counted from data (by a cited source or by the
calculation named), **[derived]** arithmetic from cited values, **[theoretical]**
uniform/format bounds, **[modelled]** depends on a fitted model, **[anecdotal]** single
reports or examples without method. "Search excerpt" marks a claim taken from a search
engine's summary of a page that was **not opened**; treat it as lower confidence.
Source types are given in the source register at the end of the final section, with DOI
verification status. Nothing here has been implemented or tested in this repository;
better methods than those surveyed may exist.

Companion calculation (stdlib Python, reproducible with a re-downloaded list):
[`calculations/50-callsign-and-exchange-entropy.py`](../calculations/50-callsign-and-exchange-entropy.py)
with output [`calculations/50-callsign-and-exchange-entropy.out.txt`](../calculations/50-callsign-and-exchange-entropy.out.txt).
Input: Super Check Partial `MASTER.SCP`, release 2026.12.11, 359,841 bytes, SHA-256
`5ef70dc962fea94213593077daa110a265255d5d80515bff072071b485daa90e` (downloaded
2026-12-17 from https://www.supercheckpartial.com/MASTER.SCP; not stored in the repository
because it is a re-obtainable download).

## 1. Formats: how are CW contacts and other Morse transmissions structured?

### Takeaway
Most CW turns are framed by standardised or rule-mandated procedure (call signs in fixed
positions, `DE`, `K`/`KN`/`AR`/`SK`, contest exchanges fixed by sponsor rules, radiogram
preambles with a built-in word count), so a turn-level grammar with typed slots is
well-grounded; the genuinely unpredictable material is concentrated in slots (callsigns,
serial numbers, names, locations, free ragchew text). No corpus measuring how often real
QSOs follow the taught "rubber-stamp" order was found.

### Cited Findings
**Procedure standards and teaching templates**
- ITU-R M.1677-1 Part II (general transmission rules): a call consists of the called
  station's call sign (not more than twice), `DE`, the caller's own call, and the
  invitation-to-transmit signal `K` (`-.-`); the called station replies in the same order;
  a station unable to receive sends the *wait* signal and, if the wait exceeds ten minutes,
  the reason and duration; the double hyphen (`-...-`, amateur "BT") separates preamble,
  service indications, address, text and signature; every telegram ends with the cross
  signal (`.-.-.`, amateur "AR"); end of transmission is cross + `K`; end of work is
  `...-.-` (amateur "SK"). The calling procedure is to be sent at hand speed
  [standard] — [ITU-R M.1677-1 (10/2009)](https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I!!PDF-E.pdf).
- CWops CW Academy Beginner curriculum session scripts teach a consistent QSO order:
  call exchange with `DE`; `UR RST` (example 579); `NAME`; `HW?`; `QTH`; `WX`/`TEMP`;
  `RIG` (power, antenna); `AGE`; `HW?`; `TU`/`73`/`<SK>`; and ending a transmission with
  the other station's call and `K` [teaching material, not a corpus] —
  [CW Academy Beginner curriculum](https://cwops.org/wp-content/uploads/2025/02/Beginner-curriculum.htm).

**Contest exchanges (sponsor rules; numbers are rule facts, not measurements)**
- CQ WW DX (CW): RST + CQ zone of the transmitter location, example `599 05`; each station
  may be worked once per band; call-sign errors and not-in-log contacts are removed and
  penalised at twice the QSO point value; incorrectly received exchanges are removed
  without extra penalty (2026 rules) — [CQ WW rules](https://cqww.com/rules.htm).
- CQ WPX (CW): RS(T) + progressive serial starting `001` (multi-transmitter categories keep
  per-band sequences); a prefix is the letter/numeral combination forming the first part
  of the call; a portable designator becomes the prefix; calls or designators without a
  numeral get a zero inserted (e.g. `PA/N8BJQ` counts as `PA0`); `/M`, `/MM`, `/P` and
  licence-class identifiers do not count as prefixes; call errors and NIL penalised at
  twice the QSO value — [CQ WPX rules](https://www.cqwpx.com/rules.htm).
- ARRL International DX: W/VE stations send a signal report and state/province; DX
  stations send a signal report and power as a number or abbreviation —
  [ARRL DX contest page](https://www.arrl.org/arrl-dx).
- ARRL November Sweepstakes (2026 package): serial number from 1; precedence letter
  `Q` (QRP ≤5 W), `A` (≤100 W), `B` (high power), `U` (unlimited), `M` (multi-operator),
  `S` (school club); the sender's own call sign is a mandatory part of the exchange;
  check = last two digits of the year first licensed, constant through the contest;
  ARRL/RAC section abbreviation — [ARRL Sweepstakes](https://www.arrl.org/sweepstakes).
- ARRL Field Day: exchange is number of simultaneously active transmitters + class letter
  + ARRL/RAC section (e.g. "3A" style); minimum claim one transmitter (search excerpt;
  rules PDF not opened) — [ARRL Field Day rules](https://www.arrl.org/field-day-rules),
  [Field Day entry help](https://field-day.arrl.org/fdhelp.php).
- CWops CWT (weekly, 60 min, Wednesdays 1300 and 1900 UTC, Thursdays 0300 and 0700 UTC):
  members send first name + CWops member number; non-members send name + state, province
  or DX prefix; CW Academy students send `CWA` — [CWops tests](https://cwops.org/cwops-tests/).
- K1USN Slow Speed Test (Mondays 0000–0100 UTC, Fridays 2000–2100 UTC): name +
  state/province/DX country; 20 wpm upper limit, no lower limit —
  [K1USN SST](https://www.k1usn.com/sst.html).
- RAC Canada Day 2026: stations in Canada send RS(T) + province/territory; VE0 and
  stations outside Canada send RS(T) + serial number (search excerpt) —
  [RAC Canada Day rules 2026](https://www.rac.ca/mivahih/2026/06/RAC_CanadaDayContestRules_2026.pdf).
- State QSO party example (California QSO Party): CA stations send serial + 4-letter county
  abbreviation (58 counties); others send serial + state/province or `DX`; organisers'
  guides advise against cut numbers in serials and list repeat requests `CALL?`, `NR?`,
  `CTY?` and `AGN` (search excerpt) — [CQP rules](https://cqp.org/Rules.html),
  [CQP CA operators guide 2023](https://www.cqp.org/files/CA_operators_guide_to_CQP_2023.pdf).

**Award/club and activation formats**
- SKCC sprints: minimum exchange RST, QTH, name and SKCC number; Centurion, Tribune and
  Senator members append `C`, `T` or `S`; non-members send `NONE`; cut numbers discouraged
  on the first pass but allowed on a repeat; in practice QTH is often a state abbreviation
  and `OP` replaces `NAME` (search excerpts) —
  [SKCC Weekday Sprint](https://skccgroup.com/operating_activities/weekday_sprint),
  [LICW SKCC QSO protocol](https://longislandcwclub.org/wp-content/uploads/2025/11/SKCC-QSO-Protocol.pdf).
- POTA: from 20 March 2024 US references changed from `K-xxxx` to `US-xxxx` (ISO-style
  prefixes), usually keeping the number; ADIF `MY_SIG_INFO` holds program prefix + `-` +
  number; examples are zero-padded (`US-0008`), but no fixed digit count was confirmed
  (search excerpts) — [POTA docs: changes](https://docs.pota.app/docs/changes.html),
  [POTA ADIF reference](https://docs.pota.app/docs/activator_reference/ADIF_for_POTA_reference.html).
- SOTA: association prefix + `/` + two-character region + `-` + three-digit summit number
  (examples `G/LD-003`, `OE/VB-001`) (search excerpt) —
  [Wikipedia: Summits On The Air](https://en.wikipedia.org/wiki/Summits_On_The_Air),
  [OSM wiki SOTA key](https://wiki.openstreetmap.org/wiki/DE:Key:communication:amateur_radio:sota).

**DX/pileup behaviour**
- An experienced POTA/SOTA activator describes routine use of partial calls with `?`
  (e.g. sending only `R?` when only an R was heard) or `AGN?`, and `QRS`, in heavy
  pileups, noise, interference and fading, and sticking with one partial until that
  station completes [hobbyist, anecdotal] —
  [K4SWL, "CW Activating 101: Managing Partial Calls", 2023](https://onallbands.com/?p=6276).
- RBN operators report that stored contest messages like `CWT N4ZR` were mis-skimmed as
  `TN4ZR` (a word-final `T` run into the call) and fixed by inserting a half-space; CW
  Skimmer recognises keywords such as `TEST` to identify CQs and resist run-together busts
  [measured/anecdotal, method not documented] —
  [RBN, "Update – CQWW 2023"](https://reversebeacon.net/pages/Update+-+CQWW+2023+51).

**Nets and traffic**
- ARRL QN signals (defined in FSD-218, introduced 1939 on the Michigan QMN net) are for
  net operation only, not casual QSOs; check-in is `QNI` followed by a traffic list (`QTC`
  with destination and count) or `QRU`; a closing example is `QRU QNX QNF 73 SK`; the net
  control station calls the net at a fixed time (search excerpts) —
  [ARRL NTS standard net procedures](https://www.arrl.org/chapter-five-nts-standard-net-procedures),
  [Wikipedia: QN Signals](https://en.wikipedia.org/wiki/QN_Signals).
- ARRL radiogram: preamble = number, precedence (`R`, `W`, `P`, `EMERGENCY`; exercise
  traffic prefixed `TEST`), optional `HX` handling code, station of origin, check (count of
  word groups in the text), place of origin, optional time filed, month/day; then address,
  text (about 25 words, `X` for a full stop, `QUERY` for a question mark), signature;
  48 numbered "ARL" texts are sent spelled out (e.g. `ARL FORTY SIX`); `BT` separates parts
  and is not counted in the check — [Wikipedia: ARRL Radiogram](https://en.wikipedia.org/wiki/ARRL_Radiogram);
  preamble order also in [ARRL FSD-218](https://ARRL.org/files/file/Public%20Service/fsd218.pdf) (search excerpt).

**Regulatory identification (US example)**
- 47 CFR 97.119: identify at the end of each communication and at least every 10 minutes
  during it; an automatic device used only for CW identification must not exceed 20 wpm;
  indicators are separated from the call by the slant mark `/` (or a word for it);
  self-assigned indicators may precede and/or follow the call and must not conflict with
  FCC indicators or other countries' prefixes —
  [47 CFR 97.119 (Cornell LII)](https://www.law.cornell.edu/cfr/text/47/97.119).

### Inferences
- A QSO is well modelled as a sequence of turns, each a small finite-state grammar:
  `[CALLED_CALL{1,2}] DE CALLING_CALL{1,2} BODY END`, with `END ∈ {K, KN, BK, AR, AR K, SK}`
  and contest bodies fixed by the sponsor's rules. The grammar's structure is reliable; its
  slots are where information lives. (Derived from the standards and rules above.)
- In contests almost every exchange field is either a fixed token (`5NN`), a deterministic
  function of the station (zone, state/province, section, name, member number, power,
  check, precedence, county), or a per-station monotonic counter (serial). A decoder that
  tracks *which station is transmitting* and keeps per-station state can predict most
  exchange content after the callsign is known. This is a different and safer kind of
  context than a generic language model (see Section 7).
- Redundancy is built in at several levels: calls sent up to twice (ITU), exchange
  repeats on request (`AGN`, `NR?`), CQ loops, the radiogram check (a word count), and the
  Sweepstakes requirement to send one's own call again in the exchange. Repetition provides
  multiple acoustic observations of the same unpredictable item, which a decoder can
  combine.
- Ragchew text after the rubber-stamp opening is open-ended English (or another language);
  the taught order is evidence of convention, not of frequency.

### Gaps
- No corpus or study quantifying adherence to the rubber-stamp order, ragchew length or
  topic distribution on air.
- Split/"UP" conventions, DXpedition QSO patterns, and pileup statistics were not sourced
  in this pass.
- WWFF reference format, FISTS exchange, RAC Winter Contest, Field Day DX exchange and
  class meanings beyond class A, and the total number of ARRL/RAC sections were not
  verified (Field Day/RAC/CQP details are from search excerpts).
- ARRL Operating Manual and the full FSD-218 were not accessed.

## 2. Vocabulary: which tokens recur, and how do other languages and codes enter?

### Takeaway
The procedural vocabulary (Q-codes, prosigns, abbreviations, cut numbers, `5NN`) is small
and closed, so lexicon constraints are appropriate for it; but several tokens are
overloaded (cut digits are ordinary letters, prosigns are run-together letter pairs),
so correct tokenisation depends on field context, and a model trained on spaced or
standard text mis-handles them.

### Cited Findings
- ITU-R M.1677-1 defines procedural signals: understood `...-.`, error (eight dots),
  cross/addition `.-.-.`, invitation to transmit `-.-`, wait `.-...`, end of work
  `...-.-`, starting signal `-.-.-`, double hyphen `-...-`, plus punctuation including
  `?` (`..--..`, also a repeat request) and `/` (`-..-.`); spacing dot:dash 1:3,
  intra-letter 1, inter-letter 3, inter-word 7 dots [standard] —
  [ITU-R M.1677-1](https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I!!PDF-E.pdf).
- The Q-code and service-abbreviation source is Recommendation ITU-R M.1172-0 (10/1995),
  "Miscellaneous abbreviations and signals to be used for radiocommunications in the
  maritime mobile service", in force and incorporated by reference in the Radio
  Regulations (content not read in this pass) — [ITU-R M.1172](https://www.itu.int/rec/R-REC-M.1172/en).
- CW Academy Beginner curriculum appendices: about 100 common CW abbreviations (e.g. ANT,
  BK, CUL, DE, OP, RST, TU, UR, 73), about 137 "commonly used ham radio words" plus
  punctuation and 14 RST values (e.g. 599, 579), and about 113 top English words; sources
  of the lists not stated [teaching material] —
  [CW Academy Beginner curriculum](https://cwops.org/wp-content/uploads/2025/02/Beginner-curriculum.htm).
- SKCC's beginner page lists common abbreviations (AGN, ANT, BK, B4, CU, CONDX …) and
  notes that abbreviations are mostly made by dropping vowels (search excerpt) —
  [SKCC beginners' corner](https://skccgroup.com/member_services/beginners_corner/).
- Cut numbers: the Long Island CW Club table maps 1→A, 2→U, 3→V, 5→E, 7→G, 8→D, 9→N, 0→T,
  leaving 4 and 6 uncut (search excerpt) —
  [LICW Cut Numbers](https://longislandcwclub.org/wp-content/uploads/2025/11/Cut-Numbers.txt).
  Contest guides discourage cut numbers in serials because they confuse (CQP guide, search
  excerpt) and SKCC discourages them on the first pass —
  [CQP CA guide](https://www.cqp.org/files/CA_operators_guide_to_CQP_2023.pdf),
  [SKCC Weekday Sprint](https://skccgroup.com/operating_activities/weekday_sprint).
- An open-source neural CW decoder's live tests found `5NN` decoded as `5MN` or `ENN`,
  `MI0MO` as `MI4MO`, and run-on prosigns `UR`, `SK`, `KN`, `BK` split into separate
  letters because training text only showed them with normal letter gaps; a targeted
  fine-tune fixed these but slightly reduced `UR` recall and caused some callsign `D→B`
  errors [anecdotal/measured by the project, not peer-reviewed] —
  [morseformer CHANGELOG (v0.5.x entries)](https://github.com/sderhy/morseformer/blob/main/CHANGELOG.md).
- Japanese Wabun (kana) code is mixed with International Morse; prosign `DO` announces
  Wabun and `SN` announces the return to International code (search excerpt) —
  [Wikipedia: Wabun code](https://en.wikipedia.org/wiki/Wabun_code).
- Language mismatch matters: the same project reported that its English/ham-trained LM
  actively hurt French oratory (`L'APPUI` decoded as a garble) and recommended disabling
  the LM for non-English audio; accented `À` (`.--.-`) was confused with run-together
  `WA` at fast keying [anecdotal/measured by project] —
  [morseformer CHANGELOG](https://github.com/sderhy/morseformer/blob/main/CHANGELOG.md).

### Inferences
- [derived] The cut-number convention "keep one dash" (9 `----.`→N `-.`, 8 `---..`→D
  `-..`) would give B (`-...`) for 7 (`--...`), whereas the LICW table lists G (`--.`). The
  sources conflict or a variant exists; a decoder's numeric-slot alphabet should accept
  both B and G for 7 only with field context, and should treat O/T for 0 similarly.
- Cut numbers and `5NN` are decodable only with slot context (in a serial or RST slot, `T`
  means 0 and `N` means 9). This is a case where context is necessary rather than merely
  helpful, and a typed-slot grammar is the natural representation.
- The lexicon must contain both spaced and run-together forms of prosigns/idioms (`<SK>` vs
  `S K`, `<BT>` vs `B T`, `TU`, `UR`) and word-boundary-free variants (`DROMCHRIS`); the
  morseformer experience shows a model will not infer them from standard text.
- Multilingual operation needs language/code-set switching (e.g. `DO`…`SN` for Wabun) and
  per-language LMs; a single English LM is a liability on non-English traffic.

### Gaps
- No frequency-ranked statistics of Q-code or abbreviation usage in real amateur CW.
- Formal sources for `KN` and `BK` (amateur conventions, absent from ITU-R M.1677-1) were
  not retrieved.
- Cyrillic Morse, Russian/German/Spanish QSO conventions and national abbreviation sets
  were not researched beyond the above; ITU-R M.1172 text not read.

## 3. Frequency data and corpora: what word/abbreviation frequency evidence exists?

### Takeaway
I found no published, provenance-documented corpus or frequency study of real amateur CW
QSO text. Available "top N words" and "ham words" lists are curated teaching material with
undocumented sources; the only linguistics work found (Gibbon 1981, 1985) studies
international amateur radio talk qualitatively and could not be read in full. The
user's hypothesis that CW "often carries common words, abbreviations and phrases" is
plausible and consistent with procedure and teaching materials, but its *frequency* is
currently unquantified.

### Cited Findings
- Morse Code Ninja offers Top 100/200/300/500 word practice sets at several speeds and
  character spacings, plus QSO and call-sign sets; the page does not state the corpus or
  method behind the word lists [software/teaching documentation] —
  [Morse Code Ninja practice index](https://morsecode.ninja/practice/index.html).
- A blogger (AA4OO) points to a "Top 100 Ham Words" reference by W0XI and notes that
  machine-sent top-word practice does not prepare an operator for real QSOs with poor
  spacing and heavy abbreviation (search excerpt; list not accessed) —
  [amateurradio.com, posts tagged CW Morse](https://www.amateurradio.com/tag/cw-morse/).
- CW Academy appendices (see Section 2) give counts but not sources —
  [CW Academy Beginner curriculum](https://cwops.org/wp-content/uploads/2025/02/Beginner-curriculum.htm).
- Gibbon (1981) uses English-language international amateur radio talk (IART) as evidence
  for a theory of idiom use; Gibbon (1985) treats IART as a clear case of the channel
  restricting discourse and analyses sample texts (abstract/summary only; whether the data
  were phone or CW, and corpus size, unknown) —
  [Gibbon 1981, Language in Society](https://doi.org/10.1017/S004740450000840X),
  [Gibbon 1985, Discourse Processes](https://doi.org/10.1080/01638538509544624).
- The most developed open LM-Morse project trains its LMs on synthetic text mixes: an early
  100 % ham-radio mix (callsigns, Q-codes, QSO templates), later multilingual prose (English
  portion about 3 M characters from four Project Gutenberg books), and a character 3-gram
  "amateur idiom" LM trained on 100 k synthetic samples; its real-audio benchmark is 26
  hand-keyed ragchew clips (31 min) from two operators [measured by project; small] —
  [morseformer README](https://github.com/sderhy/morseformer),
  [CHANGELOG](https://github.com/sderhy/morseformer/blob/main/CHANGELOG.md).
- Related activity data (not text): on 2026-01-20 the RBN recorded 175,409 CW spots of
  6,035 distinct calls; 165,761 spots were typed `CQ`; the top 1 % of spotted calls held
  35.9 % of CW spots; median 3 spots per call [measured by the note-60 calculation, not
  re-verified here] — [`60-rbn_day_summary_20260120.out`](../calculations/60-rbn_day_summary_20260120.out),
  see also [note 60](60-data-sources-and-datasets.md).

### Inferences
- Any LM for real CW must currently be built from a project-collected, transcribed corpus
  (for example permissioned SDR/WebSDR recordings, club practice sessions) or from
  synthetic templates; synthetic templates encode the designer's assumptions and should
  not be used as evidence of real frequencies.
- A useful corpus would annotate slots (callsign, RST, serial, name, QTH, rig, WX, free
  text) so that per-slot statistics, not only word counts, can be learned and evaluated.
- RBN data show that *who* transmits is highly concentrated (a few very active calls),
  which supports activity-weighted callsign priors, but RBN does not record content.

### Gaps
- Sources/corpora behind Morse Code Ninja, LCWO and W0XI lists; K7QO materials (only a
  character-learning course was found); any "most common words in ham radio CW" study —
  none found.
- Conversation-analysis or sociolinguistic work specifically on *CW* (as opposed to
  phone) amateur talk — none found; Gibbon full texts not accessed (paywalled).
- Kristen Haring's history of ham culture and other ethnographies were not checked.

## 4. Callsigns: structure, priors, validation and busted-call behaviour

### Takeaway
Callsigns are the least predictable content in CW: a novel call costs about 25 bits
(about 4 bits per character) under a format-aware character model, versus about 1–2 bits
per letter for English under good models; a closed list (MASTER.SCP, 50,024 calls) gives
15.6 bits per call but 40 % of its calls have another listed call only one Morse element
away, so list checks cannot resolve many single-element errors. Real skimmer networks
therefore rely on repetition across decodes/receivers plus lists, and still bust about
1 % of spots; human contest logs bust about 1.5 % of calls.

### Cited Findings
**Formation rules**
- ITU call-sign formation table (RR 19.68, 19.68A, 19.69): amateur calls are a single-letter
  series `Y` (only B, F, G, I, K, M, N, R, W) or two-character series `XX`, then a digit,
  then a suffix of 1–4 characters ending in a letter; per series, 260, 6,760, 175,760 and
  4,569,760 combinations for suffix lengths 1–4; three-character prefixes (`XXX0A…`) only
  for half series (RR 19.68.1); experimental stations use digits 2–9 [standard] —
  [ITU, "Call sign formation possibilities"](https://www.itu.int/en/ITU-R/terrestrial/fmd/Documents/fxm-callsignformation.pdf).
- Secondary summary: prefix 1–3 characters, numeral, suffix 1–4, last character a letter,
  with exceptions (e.g. Mexican and Spanish calls ending in digits), longer special-event
  suffixes (e.g. EI75IRTS, GB75RD, VE9COAL, I20000X), New Zealand substituting a two-digit
  number, US 1×1 event calls (K4X); ITU issues no prefixes containing 0 or 1 (confusable
  with O/I); designators `/P` (portable), `/A`, `/R` (repeater), self-assigned `/QRP`; `/M`,
  `/AM`, `/MM` and `/B` are not authorised in some jurisdictions because they collide with
  national prefixes; CEPT visitors use host-prefix form (`F/G3…`), US/Canada visitors a
  trailing area (`VE7…/K7`) [encyclopedia] —
  [Wikipedia: Amateur radio call signs](https://en.wikipedia.org/wiki/Amateur_radio_call_signs).
- CQ WPX prefix rules and FCC indicator rules: see Section 1 —
  [CQ WPX rules](https://www.cqwpx.com/rules.htm), [47 CFR 97.119](https://www.law.cornell.edu/cfr/text/47/97.119).

**Lists and priors**
- MASTER.SCP release 2026.12.11 ("Generated by bb-scp"): 50,024 unique calls; length shares
  3: 0.54 %, 4: 22.0 %, 5: 35.9 %, 6: 41.0 %, ≥7: 0.55 %; mean 5.19 characters; only 10
  entries contain `/`; WPX-style suffix lengths 1: 15.6 %, 2: 31.2 %, 3: 53.0 %, 4: 0.2 %;
  3,919 distinct prefixes [measured, list-unweighted] —
  [calculation output](../calculations/50-callsign-and-exchange-entropy.out.txt).
- Club Log also distributes an SCP file of roughly 180 k calls built from DX logs (search
  excerpt; page returned 404 when fetched) —
  [Club Log SCP article](https://clublog.freshdesk.com/support/solutions/articles/54907-super-check-partial-files-scp-).

**Skimmer/RBN validation**
- CW Skimmer uses "a high sensitivity CW decoding algorithm based on the methods of
  Bayesian statistics", extracts callsigns from decoded text and exports them as cluster
  spots; its validation rules are not described on the product page [software
  documentation] — [CW Skimmer](https://www.dxatlas.com/CwSkimmer/). A 2012 blog
  describes it as filtering noise decodes at a higher level and revising earlier
  characters as data arrive [hobbyist] —
  [AG1LE, 31 Dec 2012](https://ag1le.blogspot.com/2012).
- For the separate SDC skimmer, the developer explains spot technical data as: number of
  times the call was decoded, which call database ("DTA directory") contained it, and when
  the spot decision was made [forum] —
  [SDC group thread, Apr 2026](https://groups.google.com/g/sdc-ut4lw/c/U-GFSwg_qpI);
  with verification disabled, any string obeying amateur call-formation rules is spotted,
  and non-standard special calls must be supplied by the user (search excerpt) —
  [SDC group thread](https://groups.google.com/g/sdc-ut4lw/c/eErYIPITeis).
- RBN reports about 99 % spot accuracy (method not stated); cluster filters `SKIMVALID`
  (a call is valid if two or more spots of it occur within ±0.2 kHz) and `SKIMBUSTED`
  (flags spots closely resembling an already-valid spot within ±0.1 kHz); a large
  multi-operator station spotted ~25,000 times/day had leading-`T` busts ~0.6 % of the
  time, rising to ~2 % for `CWT N4ZR`; busts between two valid calls (`N3AD`/`N3AM`)
  "likely never" fully solvable; CQ WW CW 2023: >250 nodes, 10,881,462 spots (~63 per
  second) [measured by RBN; definitions informal] —
  [RBN, "Update – CQWW 2023"](https://reversebeacon.net/pages/Update+-+CQWW+2023+51).
- One RBN node operator spots only calls in the SCP database and keeps a list of over 900
  commonly busted calls (search excerpt) [hobbyist] — [W3RGA](https://www.qsl.net/w3rga/);
  a forum post says some downstream filters either use a `master.dta` list or wait until
  more skimmers report the same call on the same frequency (search excerpt, secondhand) —
  [HamAlert forum](https://forum.hamalert.org/t/rbn-skimmer-calls/316).

**Human log accuracy (contest log checking)**
- CQ WW CW 2013: 5,505,384 QSOs; busted calls 73,087 (1.5 %); NIL 46,467 (1.0 %); busted
  exchanges 22,165 (0.5 %); 39,950 QSOs (0.7 %) with unique calls, of which 22,495
  (56.3 %) were judged busted; median log error rate 2.7 % [measured by sponsor's log
  checking] — [CQ WW CW 2013 log checking reports](https://cqww.com/blog/cq-ww-cw-2013-log-checking-reports/).
- CQ WW CW 2014 busted calls again ~1.5 % with 62.4 % of uniques busted; CQ WPX CW 2022
  contest-wide 1.6 % busted calls and 3.0 % busted exchanges (search excerpts) —
  [CQ WW log-checking blog](https://cqww.com/blog/category/log-checking/page/3),
  [CQ WPX 2022 sample report](https://cqwpx.com/publiclcr/2022cw/p44w.rpt).
- A contester's critique of call-history prefill: errors in source logs propagate,
  operators may legitimately send unusual (whimsical or tribute) names, special stations
  send non-standard data, SCP substitutions must be confirmed, and over-reliance risks
  log-checking penalties; serials can never be prefilled [hobbyist, anecdotal] —
  [VE3VN, "Call History", 17 Jan 2020](https://ve3vn.blogspot.com/2020/01/call-history.html).

**Entropy calculation (this note)**
- Closed list, uniform: log2(50,024) = 15.61 bits/call = 3.01 bits/character
  [derived/theoretical]; over the list, H(prefix) = 10.29 bits and H(suffix | prefix) =
  5.32 bits [measured, list-unweighted] —
  [calculation output](../calculations/50-callsign-and-exchange-entropy.out.txt).
- Open vocabulary: an interpolated Witten–Bell character n-gram trained on half (or 90 %)
  of the list and scored on the unseen remainder gives a best held-out cross-entropy of
  4.04–4.13 bits/symbol (orders 3–4, including an end symbol), i.e. 24.9–25.5 bits per
  unseen call; order-1 gives 4.90 bits/symbol [modelled; smoothing choice matters,
  Kneser–Ney might do somewhat better] — same output.
- ITU format space for one prefix series: 4,752,540 combinations = 22.18 bits, of which
  96 % have four-letter suffixes, whereas 0.2 % of listed calls do [theoretical vs
  measured] — same output.
- 64.0 % of listed calls have another listed call at a one-character substitution, and
  40.4 % have one where the two characters differ by a single Morse element (insert,
  delete or flip one dot/dash); 0.15 % of calls X also appear as `T`+X or `E`+X
  [measured] — same output.
- English reference: Shannon's N-gram table gives 4.76/4.03/3.32/3.1 bits per letter
  (F0–F3, 27-letter alphabet) and 2.14 bits per letter from word statistics; long-range
  prediction reduces English to the order of 1 bit per letter
  [cited/measured by Shannon] —
  [Shannon 1951](https://doi.org/10.1002/j.1538-7305.1951.tb01366.x).

### Inferences
- [derived] Per character, a *novel* callsign (≈4.0 bits/char modelled) is about as
  uncertain as English under a unigram letter model (4.03) and roughly 2–4× an English
  letter under word or long-range models (2.14 → ~1). Even a *known* call drawn uniformly
  from the SCP list (3.0 bits/char) is more uncertain per character than English text.
  This is a theoretical, model-dependent comparison: the SCP list is activity-unweighted
  and contest-biased, and token-weighted (on-air) callsign entropy would be lower for
  very active stations and unchanged for rare ones.
- [derived] Because 40 % of listed calls have a listed neighbour one Morse element away,
  "is it in SCP?" cannot by itself decide between the most likely single-element errors.
  The safe disambiguators are acoustic evidence and repeated observations (calls sent
  twice, CQ loops, multiple receivers), as RBN's two-spot rule illustrates.
- The usage-weighted structure (short suffixes, a few thousand prefixes, H(suffix|prefix)
  ≈ 5.3 bits over the list) is a much stronger prior than the uniform ITU format space;
  a callsign grammar should be weighted by usage but keep explicit probability for unseen
  calls, portable forms, special-event calls and non-standard exceptions.
- Unique calls cut both ways: more than half of contest uniques were busts (so a prior
  against unknown calls is useful), yet 43.7 % [derived from 56.3 %] were not judged
  busted, i.e. real rare stations that a hard closed-vocabulary constraint would destroy.
- Callsign context that *is* safe: the same call repeated within a QSO or CQ loop (cache
  model), the station's own previously decoded call, and the turn structure (`X DE Y`).
  Callsign context that is risky: generic LMs, SCP auto-completion, call-history prefill.

### Gaps
- CW Skimmer's actual validation logic (decode counts, database use, timing) is not
  publicly documented; VE7CC filtering documentation not found; RBN accuracy method not
  stated.
- An activity-weighted (token) callsign distribution and its entropy, and the rate at
  which new calls appear, need multi-day RBN or Club Log data (see notes 60/70).
- Appendix 42 / Article 19 prefix allocation table and national suffix rules were not
  read directly (the ITU RR Article 19 PDF link tried returned 404).

## 5. Fixed or near-fixed transmissions: which permit template or known-message detection?

### Takeaway
Several important CW sources send fully or almost fully known messages on known
schedules (NCDXF/IARU beacons, ARDF foxes, NDB idents, repeater IDs, many satellite
beacons). For these, the "hypothesis set" is tiny and known in advance, which is the
strongest possible content prior; variable telemetry fields inside beacon frames remain
open content.

### Cited Findings
- NCDXF/IARU International Beacon Project: 18 beacons (4U1UN … YV5B) on 14.100, 18.110,
  21.150, 24.930 and 28.200 MHz; each 10-second slot sends the callsign at 22 wpm and four
  1-second dashes at 100 W, 10 W, 1 W and 100 mW; each beacon steps to the next band after
  its slot; 3-minute cycle with 10-second staggering so no two beacons share a frequency
  [organisation documentation] — [NCDXF beacon](https://www.ncdxf.org/beacon/),
  [beacon locations](https://www.ncdxf.org/beacon/beaconlocations.html).
- RBN classifies beacon spots separately: on 2026-01-20, 6,170 `BEACON` and 3,635
  `NCDXF B` spots out of 176,476 rows [measured by note-60 calculation] —
  [`60-rbn_day_summary_20260120.out`](../calculations/60-rbn_day_summary_20260120.out).
- IARU Region 1 ARDF rules (Part B, valid from 1 Jan 2025): classic events use a finish
  beacon sending `MO` continuously on its own frequency and five transmitters sending
  `MOE`, `MOI`, `MOS`, `MOH`, `MO5` in successive minutes of a 5-minute cycle; 3.5 MHz
  A1A and 144 MHz A2A, keying 8–15 WPM; sprint events use a 1-minute cycle of 12-second
  slots with the same codes at 10 WPM (slow loop) and 15 WPM (fast loop), a spectator
  control sending `S` and a finish beacon `MO` [standard/rules] —
  [IARU R1 ARDF Rules Part B 2025](https://www.iaru-r1.org/wp-content/uploads/2025/01/ARDF-Rules_B_2025.pdf).
- NDB identification (ICAO Annex 10 Vol. I §3.4.5.1–3.4.5.2, from a secondary copy): two-
  or three-letter Morse group at about 7 wpm, sent at least every 30 s (about every minute
  when identification is by carrier on/off keying); a beacon-hunting handbook says real
  idents typically repeat at about 7 wpm (search excerpts; the paywalled standard was not
  read) — [HFUnderground forum copy](https://www.hfunderground.com/board/index.php/topic,37057.0.html),
  [Beacon Hunters Handbook](https://www.qsl.net/k/kb1uif/downloads/Documents/Misc%20Ham%20related%20Documents/Beacon%20Hunters%20Handbook.pdf).
- Repeater CW IDs (US): identification every 10 minutes and at the end of communication;
  automatic CW ID ≤20 wpm; `/R` is the repeater designator in some jurisdictions —
  [47 CFR 97.119](https://www.law.cornell.edu/cfr/text/47/97.119),
  [Wikipedia: call signs](https://en.wikipedia.org/wiki/Amateur_radio_call_signs).
- Satellite CW beacons: the CubeSatSim kit sends `HI HI DE` + callsign at start or mode
  change and 20 wpm CW telemetry; LightSail 2 transmitted a CW beacon; a CAS-6 beacon
  specification describes callsign + start marker + telemetry channels with a
  letter-substitution table for digits at 22 wpm and 5 s between frames; many beacons send
  hexadecimal telemetry (all search excerpts) —
  [CubeSatSim wiki](https://github.com/alanbjohnston/CubeSatSim/wiki/v1.3.2-9.-Final-Testing),
  [Planetary Society, LightSail 2](https://www.planetary.org/articles/20160609-lightsail-2-morse-code),
  [ARRL attachment (CAS-6)](https://www.arrl.org/attachments/view/News/100510).

### Inferences
- For fully known messages, detection can be done against the whole keyed waveform (a
  matched template over seconds of signal) rather than character by character, which
  should give a large processing-gain advantage; quantifying it belongs to the detection
  theory in notes 30/40. Schedules (NCDXF slot = f(UTC, band); ARDF minute = transmitter
  number) add time as context.
- Template detectors must be allowed to say "absent" and must report which template
  matched and how strongly; forcing every signal on 14.100 MHz into one of 18 beacon calls
  would hallucinate during interference or schedule changes.
- Semi-fixed formats (satellite telemetry frames, radiogram preambles) suit a grammar with
  fixed delimiters and typed variable fields (digits/hex), where the field alphabet, not a
  word LM, is the right constraint.

### Gaps
- VOR, ILS and DME identification rules were not verified (FAA AIM page refused access;
  ICAO Annex 10 is paywalled); maintenance/test idents not checked.
- Typical amateur propagation-beacon formats (e.g. `VVV DE call` loops), time-signal and
  marine CW, and embedded/microcontroller CW messages were not sourced.
- Current operational status of each NCDXF beacon not checked.

## 6. Methods: which context-modelling and decoding techniques transfer to Morse?

### Takeaway
The transferable toolkit is mature in speech and OCR: WFST composition of an
element/timing model with a Morse character lexicon, a word/token lexicon and a grammar;
n-gram or neural LMs integrated by beam search (shallow fusion) or lattice rescoring;
noisy-channel correction; confusion networks and posterior confidences. Morse-specific
evidence is thin: a 1962 dictionary-based "degarbler", and recent hobby projects, one of
which reports modest LM gains on prose, harm from mismatched LMs, and noise hallucination.
No peer-reviewed study of LM-assisted Morse decoding was found.

### Cited Findings
**Morse-specific history**
- McElwain & Evens (1962): an IBM 7090 program corrects garbled English text whose garbles
  imitate Morse transmission errors; it has a vocabulary and a table of Morse equivalents;
  about 70 % of garbles are corrected when 0–10 % of characters are garbled, with a marked
  apparent intelligibility gain [measured on simulated garbles; abstract only, full text
  not accessed] — [McElwain & Evens 1962](https://doi.org/10.1016/S0019-9958(62)90657-5)
  (abstract via [Semantic Scholar API](https://api.semanticscholar.org/graph/v1/paper/DOI:10.1016/S0019-9958(62)90657-5?fields=title,abstract)).
- Gold (1959) describes MAUDE, a special-purpose computer that decodes hand-sent Morse
  (summary only; whether it used language context was not checked) —
  [Gold 1959](https://doi.org/10.1109/TIT.1959.1057478).

**General decoding and LM-integration literature**
- WFSTs represent HMMs, context dependency, pronunciation lexicons and grammars as
  transducers composed and optimised into one recognition network —
  [Mohri, Pereira & Riley 2002](https://doi.org/10.1006/csla.2001.0184); OpenFst is the
  standard C++ library — [Allauzen et al. 2007](https://doi.org/10.1007/978-3-540-76336-9_3).
- CTC trains sequence models on unsegmented input — [Graves et al. 2006](https://doi.org/10.1145/1143844.1143891);
  Deep Speech combined a CTC acoustic model with an n-gram LM in beam search (not re-read
  this session) — [Hannun et al. 2014](https://doi.org/10.48550/arXiv.1412.5567); CTC
  decoding strategies including character LMs and WFSTs are compared in
  [Zenkel et al. 2017](https://doi.org/10.48550/arXiv.1708.04469).
- Shallow and deep fusion of a monolingual LM originate in NMT —
  [Gulcehre et al. 2015](https://doi.org/10.48550/arXiv.1503.03535); external LM integration
  into attention ASR is analysed in [Kannan et al. 2018](https://doi.org/10.1109/ICASSP.2018.8462682);
  a comparison across Switchboard and Google voice search/dictation found shallow fusion
  best for first-pass decoding, while cold fusion had lower oracle error on Google data —
  [Toshniwal et al. 2018](https://doi.org/10.1109/SLT.2018.8639038) (abstract).
- n-gram smoothing: [Kneser & Ney 1995](https://doi.org/10.1109/ICASSP.1995.479394),
  [Chen & Goodman 1999](https://doi.org/10.1006/csla.1999.0128); adaptive cache LMs that
  raise the probability of recently seen words — [Kuhn & De Mori 1990](https://doi.org/10.1109/34.56193).
- Noisy-channel and context-based correction: survey [Kukich 1992](https://doi.org/10.1145/146370.146380);
  real-word errors with a trigram LM [Mays, Damerau & Mercer 1991](https://doi.org/10.1016/0306-4573(91)90066-U);
  probability scoring [Church & Gale 1991](https://doi.org/10.1007/BF01889984);
  improved error model [Brill & Moore 2000](https://doi.org/10.3115/1075218.1075255);
  post-OCR survey [Nguyen et al. 2021/2022](https://doi.org/10.1145/3453476).
- Confidence and alternatives: survey [Jiang 2005](https://doi.org/10.1016/j.specom.2004.12.004);
  word posteriors from word graphs [Wessel et al. 2001](https://doi.org/10.1109/89.906002);
  confusion networks and consensus decoding [Mangu, Brill & Stolcke 2000](https://doi.org/10.1006/csla.2000.0152);
  calibration of modern neural networks [Guo et al. 2017](https://doi.org/10.48550/arXiv.1706.04599).
- Contextual biasing toward known phrase lists (relevant to rosters/callsign lists):
  [Pundak et al. 2018](https://doi.org/10.1109/SLT.2018.8639034),
  [Williams et al. 2018](https://doi.org/10.21437/Interspeech.2018-2416).

**Recent Morse projects**
- AG1LE (2019): a CNN-LSTM-CTC model trained on 5.2 h (5,000 files) of audio of random
  "words" of at most 5 characters reported 0.1 % CER and 99.5 % word accuracy on its own
  test material, degrading sharply below about −12 dB SNR (bandwidth not given in the
  summary); training text was random, i.e. no language context [measured by author] —
  [AG1LE blog, Feb 2019](https://ag1le.blogspot.com/2019/02/training-computer-to-listen-and-decode.html),
  [deepmorse-decoder](https://github.com/ag1le/deepmorse-decoder). A 2012 post only
  *proposed* learning typical ham words and phrases to separate signals from noise, with
  no experiment — [AG1LE 2012](https://ag1le.blogspot.com/2012).
- morseformer (Apache-2.0, v0.6.4, 2026; hobbyist, not peer-reviewed): Conformer encoder
  with CTC and RNN-T heads; offline character-LM shallow fusion at λ = 0.7 (streaming
  fusion regressed CER and is disabled); a first LM trained only on ham-radio text
  (callsigns/Q-codes/QSO templates) was null on synthetic data and hurt real prose; an LM
  retrained on the acoustic model's text mix (val. perplexity 5.63) cut CER by 11.4 %
  relative on 120 score-filtered chunks of real ebook2cw prose audio; internal-LM
  estimation ("ILME") fusion was catastrophic (+83 % CER at λ_LM = λ_ILM = 0.3); a
  dictionary word splitter with an amateur-idiom character 3-gram re-segments run-on text
  (example `DROMCHRIS` → `DR OM CHRIS`); real over-the-air bench (26 hand-keyed ragchew
  clips, 31 min, two operators): CER 17.75 %, WER 44.31 % with the prose preset; the
  README claims that as of April 2026 no open-source CW decoder had an integrated LM
  [measured by project, small benches] —
  [morseformer README](https://github.com/sderhy/morseformer),
  [CHANGELOG](https://github.com/sderhy/morseformer/blob/main/CHANGELOG.md).
- A NeMo Morse model card states training on synthetic Morse and does not mention an LM
  or beam search [software documentation] —
  [1-800-BAD-CODE/morsecode_en_quartznet_10x5](https://huggingface.co/1-800-BAD-CODE/morsecode_en_quartznet_10x5).
- Identified, not read: LSTM-CTC Morse audio recognition (Win & San 2023,
  [IEEE ICCA](https://doi.org/10.1109/ICCA51723.2023.10181830)) and low-SNR recognition
  (Wang, Zhao & Ma 2018, [MECAE 2018](https://doi.org/10.2991/mecae-18.2018.46)); whether
  either uses an LM is unknown.

### Inferences
- [derived design transfer, unvalidated] A Morse analogue of the speech cascade
  `H∘C∘L∘G`: (H) element/timing model emitting mark/space or element posteriors (notes
  10–11, 40) ∘ (C) Morse character lexicon (ITU M.1677-1 table, prosigns, accented and
  national characters, run-together forms) ∘ (L) token lexicon (words, abbreviations,
  Q-codes, `5NN`, cut-number aliases) ∘ (G) turn/QSO/contest grammar with typed slots. Each
  slot gets its own model: callsign = format transducer (ITU/national rules) weighted by
  an activity prior with explicit unseen-call mass; numeric slots = digit alphabet with
  cut-number aliases and per-station counters; RST = small set; name/QTH = class LMs; free
  text = word n-gram or neural LM with a character-level open-vocabulary fallback.
- Stream-state ("cache") context — the station's call heard earlier in the same QSO, a
  running station's last serial, a contest roster — is grounded in the same signal and is
  likely the most valuable and safest context; generic LMs are most useful for ragchew
  text and procedural phrases.
- LM weight and insertion penalty should be slot-dependent (high for procedural tokens,
  low or zero for callsign characters and numbers), and confidence gating should be
  applied to acoustic evidence before LM fusion (morseformer's ordering).
- Output should be a lattice or confusion network, not only a 1-best string, so that
  downstream logic (and the user) can see alternatives.
- These are transfers by analogy; the size of gains for Morse is not established in
  peer-reviewed work, and joint discriminative models, RNN-T internal-LM handling, or
  neural lattice rescoring may outperform the cascade.

### Gaps
- No peer-reviewed paper evaluating LMs, lexicons or WFSTs for Morse decoding was found;
  McElwain & Evens full text and Gold 1959 were not read; the NPS 1968 MAUDE thesis seen in
  a search excerpt (said to use "elementary properties of language") could not be
  downloaded.
- Nothing public describes CW Skimmer's language-level modelling.
- Kaggle "Morse Learning Machine" challenge materials were not checked.

## 7. Risks, calibration and evaluation: where context hurts and how to report and test it

### Takeaway
Context priors can produce confident, plausible but wrong output: LMs hallucinate text in
noise or silence, mismatched LMs degrade decoding, list/history priors replace rare true
calls with common ones, and some busts are between two valid calls. Mitigations are
well-known in ASR (posterior confidence, calibration, n-best/confusion networks, gating,
slot-specific weights), but evaluation must report callsign, number and free-text accuracy
separately and include rare-call, noise-only and mismatched-language strata.

### Cited Findings
- Neural ASR hallucination: about 1 % of Whisper transcriptions contained whole invented
  phrases, about 38 % of those harmful, more often for speakers with long non-vocal
  stretches (aphasia) [measured] — [Koenecke et al. 2024](https://doi.org/10.1145/3630106.3658996)
  (abstract via [arXiv 2402.08021](https://arxiv.org/abs/2402.08021)); hallucination
  survey — [Ji et al. 2023](https://doi.org/10.1145/3571730).
- morseformer: earlier models hallucinated text on noise-only input; on 150 noise-only
  samples, false characters per sample were 1.50 (baseline), 1.01 (LM fusion alone),
  0.17 (acoustic confidence threshold 0.6, with or without fusion); gating is applied to
  the acoustic head before the LM "so the LM cannot rescue" low-confidence noise; its
  anti-hallucination training caused an AWGN regression at low SNR [measured by project] —
  [morseformer CHANGELOG](https://github.com/sderhy/morseformer/blob/main/CHANGELOG.md).
- Mismatched LMs hurt: ham-template-only LM degraded real prose; English LM hurt French —
  same source.
- Prior-driven busts and their limits: RBN's leading-`T` busts and valid-call pairs like
  `N3AD`/`N3AM`; two-spot validation — [RBN CQWW 2023](https://reversebeacon.net/pages/Update+-+CQWW+2023+51);
  56.3 % of contest uniques were busts — [CQ WW 2013 LCR](https://cqww.com/blog/cq-ww-cw-2013-log-checking-reports/);
  call-history prefill can propagate errors and miss unusual names —
  [VE3VN 2020](https://ve3vn.blogspot.com/2020/01/call-history.html).
- Calibration and alternatives: modern neural networks tend to be miscalibrated and simple
  temperature scaling helps (not re-read) — [Guo et al. 2017](https://doi.org/10.48550/arXiv.1706.04599);
  word posterior probabilities as confidence — [Wessel et al. 2001](https://doi.org/10.1109/89.906002);
  confusion networks — [Mangu et al. 2000](https://doi.org/10.1006/csla.2000.0152);
  ASR confidence survey — [Jiang 2005](https://doi.org/10.1016/j.specom.2004.12.004).

### Inferences
- Failure modes to design against: (1) LM fills noise with common tokens (`E`, `T`, `5NN`,
  `TU`, `73`); (2) expected-exchange hallucination (a `599`/`5NN` or roster name output
  when something else was sent); (3) rare-call suppression (SCP/activity prior pulls a
  weak unique toward a common neighbour — 40 % of listed calls have a one-element
  neighbour); (4) serial-number "smoothing" toward previous+1 when a station's sequence
  jumped (multi-transmitter, band changes); (5) language/code-set mismatch.
- Reporting: keep an acoustic-only decode alongside the context decode; mark characters
  whose choice changed because of the prior; show n-best callsigns with posteriors; never
  auto-complete a callsign or exchange field from a list/history without acoustic support;
  expose "unknown/unreadable" (`?`) rather than forcing a token.
- Evaluation protocol (proposed, not validated): separate metrics for (a) callsign
  exact-match and false-call rate, (b) each exchange field type, (c) free-text CER/WER,
  (d) false characters per second on noise-only and silence, (e) calibration
  (reliability/ECE) of per-character and per-callsign confidence; strata for calls absent
  from SCP, calls one Morse element from very active calls, cut-number fields,
  non-English text and fixed-message templates; compare with and without each context
  source to measure both gains and induced errors.

### Gaps
- No Morse-specific study of calibration, confidence display or LM-induced error rates.
- Failure modes of contextual biasing for unlisted rare items were not checked in the
  biasing papers (titles/venues only).
- No public benchmark separating callsign from text accuracy was found (see note 60 for
  datasets).

## 8. Evaluation of the user's hypotheses: where context helps and where it cannot

### Takeaway
The hypotheses are strongly supported for procedure, contest exchanges and fixed messages
(their structure is mandated by standards and rules, and turn-level templates are
reliable), moderately supported for ragchew text (English-like, LM gains plausible but
measured only on small hobby benchmarks), and not supported — or harmful if applied
naively — for callsigns, serial numbers, names/QTH and signal reports, where the right
"context" is per-stream state and repetition rather than typical-content priors.
Quantitative evidence on real CW content frequencies is missing.

### Cited Findings
- Fixed procedure and exchange structure: [ITU-R M.1677-1](https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I!!PDF-E.pdf);
  [CQ WW](https://cqww.com/rules.htm), [CQ WPX](https://www.cqwpx.com/rules.htm),
  [ARRL SS](https://www.arrl.org/sweepstakes), [CWT](https://cwops.org/cwops-tests/).
- Fixed messages: [NCDXF](https://www.ncdxf.org/beacon/),
  [IARU R1 ARDF](https://www.iaru-r1.org/wp-content/uploads/2025/01/ARDF-Rules_B_2025.pdf).
- Callsign uncertainty and list ambiguity [measured/modelled] —
  [calculation output](../calculations/50-callsign-and-exchange-entropy.out.txt);
  human and skimmer bust rates — [CQ WW 2013 LCR](https://cqww.com/blog/cq-ww-cw-2013-log-checking-reports/),
  [RBN 2023](https://reversebeacon.net/pages/Update+-+CQWW+2023+51).
- LM benefits and harms on Morse (hobby evidence) —
  [morseformer CHANGELOG](https://github.com/sderhy/morseformer/blob/main/CHANGELOG.md).
- Uniform upper bounds per contest field [theoretical]: zone 5.32 bits (40 zones), serial
  6.64/9.97/12.29 bits (uniform to 100/1,000/5,000), SS precedence 2.58 bits, SS check
  6.64 bits, section ≈6.4 bits (assuming ~85 sections, unverified), CQP county 5.86 bits,
  Field Day class ≤6.91 bits, versus ~15.6 (known) to ~25 (novel) bits per callsign —
  [calculation output](../calculations/50-callsign-and-exchange-entropy.out.txt).

### Inferences
Ranking of content classes by usable context (derived from Sections 1–7; to be tested):

| Content class | Predictability | Safe context sources | Main risk |
|---|---|---|---|
| Procedural tokens (`CQ`, `DE`, `K`, `KN`, `BK`, `TU`, `73`, `<SK>`, `<BT>`, `?`, `AGN`, `QRZ`, `TEST`) | very high, closed set | lexicon, turn grammar | inserting them into noise |
| Fixed messages (beacons, ARDF, NDB, repeater IDs) | near-total | known templates + schedule | forced fit when absent |
| Contest fixed tokens (`5NN`, precedence letters, class) | very high | contest rules, slot typing | cut-number aliasing |
| Contest station-dependent fields (zone, state, section, name, member no., power) | high *given the call* | call→field mapping (CQ zones by entity), rosters | stale/whimsical data; wrong call → wrong field |
| Serial numbers | low stateless; high with per-station tracking | per-station counter, elapsed time | jumps, multi-transmitter sequences |
| RST in ragchews | probably skewed to a few values (unmeasured) | small-set prior | asserting `599` |
| Names, QTH, rig, WX | moderate (class lists) | class LMs, QSO cache (repeats) | substituting common names/places |
| Free ragchew text | English-like (~1–2 bits/letter for English) | word/char LM matched to language | language mismatch, plausible fabrication |
| Callsigns | lowest (≈3 bits/char known list, ≈4 bits/char novel) | format grammar, repetition, multiple receivers, in-QSO cache; soft activity prior | rare-call suppression, valid-neighbour busts |

- "Whole transmissions with typical human behaviour patterns" (CQ loops, call twice,
  exchange order, AGN/`?` repair, sign-off) are well-supported as *structural* priors and
  as sources of repeated observations; they should drive hypothesis selection at the turn
  level, not override character evidence inside unpredictable slots.
- Context cannot help (and should be weighted near zero) for: the characters of novel or
  rare callsigns, first-heard serial numbers, unconstrained numbers, and any content in
  an unexpected language or format; there, only acoustic evidence, repetition and
  calibrated uncertainty are defensible.

### Gaps
- A transcribed, slot-annotated corpus of real CW QSOs (ragchew, contest, POTA, nets) is
  needed to measure field predictabilities, RST distributions, formulaic fractions and LM
  gains; none was found.
- Token-weighted callsign statistics (RBN/Club Log) and their effect on priors; see notes
  60/70.
- Peer-reviewed measurement of any context-modelling gain for Morse.

#### Search log: searched for and not found, or identified but not accessed
- Not found: corpus-based word/abbreviation frequencies of real CW QSOs; Morse Code Ninja,
  LCWO and W0XI list provenance; linguistic/CA studies of CW (as opposed to phone) talk;
  peer-reviewed Morse+LM papers; CW Skimmer or VE7CC validation documentation; WWFF
  reference format; VOR/ILS ident rules; split/"UP" pileup documentation.
- Identified, not accessed: Gibbon 1981/1985 full texts (paywalled); McElwain & Evens 1962
  full text (Elsevier open archive PDF refused automated download); Gold 1959; NPS 1968
  MAUDE thesis (search excerpt only); ITU RR Article 19 text (link 404); ICAO Annex 10
  (paywalled); ARRL FSD-218 and Field Day rules PDFs; Club Log SCP page (404); CW Skimmer
  German help PDF (expired certificate); FAA AIM (403); Win & San 2023; Wang et al. 2018.
- Thin or contradictory: cut number for 7 (G in LICW table vs B by the one-dash rule);
  RBN "99 % accuracy" lacks a method; morseformer's "−9 % CER" note for the ham-only LM is
  described in the text as harmful, so the sign convention is ambiguous.

#### Source register (full entries, type, verification)
DOIs marked ✓ were resolved against Crossref (`api.crossref.org/works/<DOI>`) or, for arXiv
DataCite DOIs and one Atlantis Press DOI, against doi.org/DataCite on 2026-12-17.

Peer-reviewed journal and conference papers
- Allauzen, C., Riley, M., Schalkwyk, J., Skut, W., Mohri, M. "OpenFst: A General and
  Efficient Weighted Finite-State Transducer Library." Implementation and Application of
  Automata (CIAA), Lecture Notes in Computer Science, pp. 11–23, Springer (2007; volume
  number not returned by Crossref). DOI 10.1007/978-3-540-76336-9_3 ✓. Conference; not re-read.
- Brill, E., Moore, R. C. (2000). "An improved error model for noisy channel spelling
  correction." Proc. 38th Annual Meeting of the ACL, pp. 286–293. DOI 10.3115/1075218.1075255 ✓. Conference; not re-read.
- Chen, S. F., Goodman, J. (1999). "An empirical study of smoothing techniques for
  language modeling." Computer Speech & Language 13(4):359–393. DOI 10.1006/csla.1999.0128 ✓. Journal; not re-read.
- Church, K. W., Gale, W. A. (1991). "Probability scoring for spelling correction."
  Statistics and Computing 1(2):93–103. DOI 10.1007/BF01889984 ✓. Journal; not re-read.
- Gibbon, D. (1981). "Idiomaticity and functional variation: A case study of international
  amateur radio talk." Language in Society 10(1):21–42. DOI 10.1017/S004740450000840X ✓. Journal; abstract only.
- Gibbon, D. (1985). "Context and variation in two-way radio discourse." Discourse
  Processes 8(4):395–419. DOI 10.1080/01638538509544624 ✓. Journal; summary only.
- Gold, B. (1959). "Machine recognition of hand-sent Morse code." IRE (IEEE) Transactions
  on Information Theory 5(1):17–24. DOI 10.1109/TIT.1959.1057478 ✓. Journal; summary only.
- Graves, A., Fernández, S., Gomez, F., Schmidhuber, J. (2006). "Connectionist temporal
  classification." Proc. 23rd ICML, pp. 369–376. DOI 10.1145/1143844.1143891 ✓. Conference.
- Ji, Z., Lee, N., Frieske, R., Yu, T., Su, D., Xu, Y., et al. (2023). "Survey of
  Hallucination in Natural Language Generation." ACM Computing Surveys 55(12):1–38.
  DOI 10.1145/3571730 ✓. Journal; not read.
- Jiang, H. (2005). "Confidence measures for speech recognition: A survey." Speech
  Communication 45(4):455–470. DOI 10.1016/j.specom.2004.12.004 ✓. Journal; not read.
- Kannan, A., Wu, Y., Nguyen, P., Sainath, T. N., Chen, Z., Prabhavalkar, R. (2018). "An
  Analysis of Incorporating an External Language Model into a Sequence-to-Sequence Model."
  IEEE ICASSP 2018 (Crossref page field malformed: "1-5828"). DOI 10.1109/ICASSP.2018.8462682 ✓. Conference; not read.
- Kneser, R., Ney, H. (1995). "Improved backing-off for M-gram language modeling." IEEE
  ICASSP 1995, vol. 1, pp. 181–184. DOI 10.1109/ICASSP.1995.479394 ✓. Conference.
- Koenecke, A., Choi, A. S. G., Mei, K. X., Schellmann, H., Sloane, M. (2024). "Careless
  Whisper: Speech-to-Text Hallucination Harms." ACM FAccT 2024, pp. 1672–1681.
  DOI 10.1145/3630106.3658996 ✓. Conference; abstract read (arXiv 2402.08021).
- Kuhn, R., De Mori, R. (1990). "A cache-based natural language model for speech
  recognition." IEEE TPAMI 12(6):570–583. DOI 10.1109/34.56193 ✓. Journal.
- Kukich, K. (1992). "Techniques for automatically correcting words in text." ACM
  Computing Surveys 24(4):377–439. DOI 10.1145/146370.146380 ✓. Journal.
- Mangu, L., Brill, E., Stolcke, A. (2000). "Finding consensus in speech recognition: word
  error minimization and other applications of confusion networks." Computer Speech &
  Language 14(4):373–400. DOI 10.1006/csla.2000.0152 ✓. Journal.
- Mays, E., Damerau, F. J., Mercer, R. L. (1991). "Context based spelling correction."
  Information Processing & Management 27(5):517–522. DOI 10.1016/0306-4573(91)90066-U ✓. Journal.
- McElwain, C. K., Evens, M. B. (1962). "The degarbler—A program for correcting
  machine-read morse code." Information and Control 5(4):368–384.
  DOI 10.1016/S0019-9958(62)90657-5 ✓. Journal; abstract only.
- Mohri, M., Pereira, F., Riley, M. (2002). "Weighted finite-state transducers in speech
  recognition." Computer Speech & Language 16(1):69–88. DOI 10.1006/csla.2001.0184 ✓. Journal.
- Nguyen, T. T. H., Jatowt, A., Coustaty, M., Doucet, A. (2022; online 2021). "Survey of
  Post-OCR Processing Approaches." ACM Computing Surveys 54(6):1–37. DOI 10.1145/3453476 ✓. Journal; not read.
- Pundak, G., Sainath, T. N., Prabhavalkar, R., Kannan, A., Zhao, D. (2018). "Deep Context:
  End-to-end Contextual Speech Recognition." IEEE SLT 2018, pp. 418–425.
  DOI 10.1109/SLT.2018.8639034 ✓. Conference; not read.
- Shannon, C. E. (1951). "Prediction and Entropy of Printed English." Bell System Technical
  Journal 30(1):50–64. DOI 10.1002/j.1538-7305.1951.tb01366.x ✓. Journal; pp. 50 and 54 read.
- Toshniwal, S., Kannan, A., Chiu, C.-C., Wu, Y., Sainath, T. N., Livescu, K. (2018). "A
  Comparison of Techniques for Language Model Integration in Encoder-Decoder Speech
  Recognition." IEEE SLT 2018, pp. 369–375. DOI 10.1109/SLT.2018.8639038 ✓. Conference; abstract read.
- Wang, X., Zhao, Q., Ma, C., et al. (2018). "Automatic Morse Code Recognition under Low
  SNR." Proc. 2018 Int. Conf. on Mechanical, Electronic, Control and Automation Engineering
  (MECAE 2018), Atlantis Press. DOI 10.2991/mecae-18.2018.46 ✓ (doi.org handle; Crossref
  rate-limited). Conference; not read.
- Wessel, F., Schlüter, R., Macherey, K., Ney, H. (2001). "Confidence measures for large
  vocabulary continuous speech recognition." IEEE Trans. Speech and Audio Processing
  9(3):288–298. DOI 10.1109/89.906002 ✓. Journal; not re-read.
- Williams, I., Kannan, A., Aleksic, P., Rybach, D., Sainath, T. (2018). "Contextual Speech
  Recognition in End-to-end Neural Network Systems Using Beam Search." Interspeech 2018,
  pp. 2227–2231. DOI 10.21437/Interspeech.2018-2416 ✓. Conference; not read.
- Win, A., San, K. K. (2023). "Morse Code Audio Recognition using LSTM-CTC Model." 2023
  IEEE Conference on Computer Applications (ICCA), pp. 393–398.
  DOI 10.1109/ICCA51723.2023.10181830 ✓. Conference; not read.

Preprints (arXiv; DataCite DOIs verified)
- Gulcehre, C., Firat, O., Xu, K., Cho, K., Barrault, L., Lin, H.-C., Bougares, F.,
  Schwenk, H., Bengio, Y. (2015). "On Using Monolingual Corpora in Neural Machine
  Translation." arXiv:1503.03535. DOI 10.48550/arXiv.1503.03535 ✓. Not re-read.
- Guo, C., Pleiss, G., Sun, Y., Weinberger, K. Q. (2017). "On Calibration of Modern Neural
  Networks." arXiv:1706.04599 (ICML 2017). DOI 10.48550/arXiv.1706.04599 ✓. Not re-read.
- Hannun, A., Case, C., Casper, J., Catanzaro, B., Diamos, G., Elsen, E., Prenger, R.,
  Satheesh, S., Sengupta, S., et al. (2014). "Deep Speech: Scaling up end-to-end speech
  recognition." arXiv:1412.5567. DOI 10.48550/arXiv.1412.5567 ✓. Not re-read.
- Zenkel, T., Sanabria, R., Metze, F., Niehues, J., Sperber, M., Stüker, S., Waibel, A.
  (2017). "Comparison of Decoding Strategies for CTC Acoustic Models." arXiv:1708.04469
  (Interspeech 2017). DOI 10.48550/arXiv.1708.04469 ✓. Not read.

Standards and regulations
- ITU-R (2009). Recommendation ITU-R M.1677-1 (10/2009), "International Morse code."
  https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I!!PDF-E.pdf. Read.
- ITU-R (1995). Recommendation ITU-R M.1172-0 (10/1995), "Miscellaneous abbreviations and
  signals to be used for radiocommunications in the maritime mobile service."
  https://www.itu.int/rec/R-REC-M.1172/en. Metadata only.
- ITU Radiocommunication Bureau (2008). "Call sign formation possibilities (see Section
  III of Article 19)." https://www.itu.int/en/ITU-R/terrestrial/fmd/Documents/fxm-callsignformation.pdf. Read.
- US Code of Federal Regulations, 47 CFR § 97.119 "Station identification."
  https://www.law.cornell.edu/cfr/text/47/97.119. Read.
- IARU Region 1 ARDF Working Group (2024/2025). "Rules for Championships in Amateur Radio
  Direction Finding, Part B", valid from 1 Jan 2025.
  https://www.iaru-r1.org/wp-content/uploads/2025/01/ARDF-Rules_B_2025.pdf. Read.
- ICAO Annex 10, Vol. I, §3.4.5 (NDB identification) — not accessed; secondary forum copy
  via search excerpt only.

Contest, club and organisation rules/documentation
- CQ WW DX Contest rules (2026), https://cqww.com/rules.htm (read); CQ WPX Contest rules,
  https://www.cqwpx.com/rules.htm (read); ARRL Sweepstakes, https://www.arrl.org/sweepstakes
  (read); ARRL International DX Contest, https://www.arrl.org/arrl-dx (read); ARRL Field
  Day rules, https://www.arrl.org/field-day-rules (search excerpt); CWops Tests,
  https://cwops.org/cwops-tests/ (read); K1USN SST, https://www.k1usn.com/sst.html (read);
  RAC Canada Day Contest Rules 2026 (search excerpt); California QSO Party rules and 2023
  operators guide (search excerpt); SKCC Weekday Sprint and beginners' corner (search
  excerpts); LICW SKCC QSO protocol and cut-number table (search excerpts); POTA
  documentation (search excerpts); NCDXF beacon pages (read); CQ WW CW 2013 log checking
  report, K5ZD, 24 Apr 2014 (read); CQ WW 2014 and CQ WPX 2022 log checking material
  (search excerpts); CWops CW Academy Beginner curriculum (read); ARRL NTS chapter five,
  ARRL FSD-218 (search excerpts).

Software documentation and source code
- Afreet/VE3NEA, CW Skimmer product page, https://www.dxatlas.com/CwSkimmer/ (read).
- Reverse Beacon Network, "Update – CQWW 2023", https://reversebeacon.net/pages/Update+-+CQWW+2023+51 (read).
- sderhy, morseformer README and CHANGELOG (v0.6.4, 2026), https://github.com/sderhy/morseformer (read).
- 1-800-BAD-CODE, morsecode_en_quartznet_10x5 model card, Hugging Face (read).
- AG1LE (M. Niininen), deepmorse-decoder, https://github.com/ag1le/deepmorse-decoder (search result).
- Super Check Partial, MASTER.SCP release 2026.12.11 (downloaded and analysed; see header).
- Morse Code Ninja practice index, https://morsecode.ninja/practice/index.html (partially read).
- CubeSatSim wiki (search excerpt); Club Log SCP article (search excerpt; 404).

Hobbyist web, blogs and forums
- Witherspoon, T. (K4SWL) (2023-05-26). "CW Activating 101: Managing Partial Calls." On All
  Bands (DX Engineering blog), https://onallbands.com/?p=6276 (read).
- Schwartz, R. (VE3VN) (2020-01-17). "Call History." Pattern and Match blog,
  https://ve3vn.blogspot.com/2020/01/call-history.html (read).
- AG1LE blog posts, Dec 2012 and Feb 2019 (read/search).
- SDC skimmer Google Group threads, Apr 2026 (read / search excerpt); W3RGA homepage, HamAlert
  forum, amateurradio.com (AA4OO) posts (search excerpts).
- Planetary Society LightSail 2 article (2016) (search excerpt); HFUnderground forum copy of
  Annex 10 text; Beacon Hunters Handbook (search excerpts).

Encyclopedia
- Wikipedia: "Amateur radio call signs" (read), "ARRL Radiogram" (read), "Wabun code",
  "QN Signals", "Summits On The Air" (search excerpts).

Repository cross-references (sibling research in this directory)
- `calculations/60-rbn_day_summary.py` and `60-rbn_day_summary_20260120.out` (RBN day
  statistics; by note 60), `research_notes/60-data-sources-and-datasets.md`.
- `calculations/20-rothkopf_morse_confusions.*` (human Morse confusion pairs; by note 20)
  complements the single-element neighbour analysis here.

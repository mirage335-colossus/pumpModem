# Human reception and cognition of Morse code (CW): perception units, learning, errors, expert practice, psychoacoustic thresholds, human versus machine, and implications for a machine decoder

Research strand 20. Compiled 2026-12-17. Durable research material: do not prune; later work adds corrections and cross-references.

Reading conventions used throughout:

- Every finding carries a source classification: **[PR]** peer-reviewed journal or conference; **[TH]** thesis; **[TR]** technical report or government training manual; **[STD]** standard or regulation; **[TRADE]** trade magazine (QST, QEX, CQ, RadCom, Popular Electronics); **[BOOK]** book (expert practice unless stated); **[WEB]** hobbyist web, blog or forum; **[SW]** software documentation.
- Every number carries an evidence label: **measured**, **derived** (arithmetic on someone else's measurements), **theoretical** (a model calculation, with assumptions), **modelled** (someone else's model), or **anecdotal** (operator report, opinion or uncontrolled observation).
- "Accessed" means I read the primary text. "Abstract only" means I read the publisher or PubMed abstract. "Secondary" means the content comes from another author's summary. "Snippet" means only a search-engine summary was seen. Treat snippet and secondary items as leads to verify before relying on them.
- DOIs were checked against the Crossref REST API (`https://api.crossref.org/works/<DOI>`) on 2026-12-17. All DOIs in this note resolved. None were built from patterns. The verification log is at the end of the last section.
- Two small stdlib programs written for this note are in `_ref/decoder-Morse_code/Opus-5.5/calculations/`: `20-rothkopf_morse_confusions.py` (derived analysis of Rothkopf's 1957 confusion data) and `20-aural_cw_threshold_theory.py` (theoretical ear-model versus ideal-detector comparison). Their outputs are in the matching `.out.txt` files.
- Scope boundaries: sending timing (strand 10), instrument and motor mechanics (11), channel physics (30), decoder algorithms (40, mentioned here only in comparisons), QSO content statistics (50), datasets (60) and usage statistics (70) are covered elsewhere.
- Historical caution: Bryan and Harter studied **American (railroad) Morse received on a clicking sounder**. That code has internal spaces and a down-stroke/back-stroke cue. It is not International Morse heard as a tone. Their findings about perceptual units and learning probably transfer. Their findings about specific acoustic cues do not transfer directly.

---

## 1. Classic studies: what they establish about perceived units, learning and plateaus, and how operators handle irregular timing

### Takeaway
The oldest and most cited evidence (Bryan & Harter 1897/1899) shows that skilled receivers do not decode element by element. They build a hierarchy of letter, word and phrase habits, and they deliberately delay their decisions ("copy behind"). The quantitative base is thin, though: learning curves from three learners on a sounder, plus interviews. The famous "plateau" was explicitly challenged by Keller (1958). German (Koch 1936) and US WWII research converged on teaching characters as whole sound patterns at a speed high enough that counting dots and dashes becomes impossible. Koch's small receiving test (4 operators) is the most decoder-relevant result. Experienced operators' recognition collapsed when characters were sent too slowly (about 5–7 WPM character speed), and recovered when the gaps between letters were doubled. Recognition is therefore tuned to the rate of the character pattern, not to absolute element durations alone.

### Cited Findings

**Bryan & Harter (1897): occupational survey and first learning curves** (accessed in full, scan) — [Bryan & Harter 1897, Psychological Review 4(1):27–53, doi:10.1037/h0073806](https://doi.org/10.1037/h0073806); scan at [gwern.net](https://www.gwern.net/doc/psychology/spaced-repetition/1897-bryan.pdf). [PR]
- Method. Harter, himself a railroad telegrapher, cross-examined 37 operators (7 experts, 22 average, 8 marginal) over 11 months. He later put the main curve features to more than 200 operators, who reportedly agreed almost unanimously. The weekly measured curves come from **two learners**, aged 18 and 17, tested 40 and 36 times. The receiving test was adaptive: the observer tried a rate, slowed down if the learner failed and sped up if they succeeded, then counted the letters received in a two-minute period. (measured, n=2; survey/anecdotal for the rest)
- Ordinary train-wire rate was about 20–25 words per minute, using four-letter words. The highest known sending record was 49 WPM. With a typewriter, experts received faster than anyone could send. (anecdotal/observational)
- Cipher, meaning non-word letter combinations, was received more slowly and less accurately than language. Telegraph companies charged more for it. (anecdotal, institutional practice)
- Receiving improved more slowly and less evenly than sending. A long flat stretch appeared before the main-line rate, and another just above the rate needed for routine office work. Receiving eventually overtook sending. (measured n=2 plus survey)
- Schools and operators estimated that 60–75 % of beginners gave up on the plateau below the main-line rate. (anecdotal, inquiry)
- Experts reported copying 3–4 words behind the sounder, sometimes 10–20 words, which let them punctuate and follow the grammar. (anecdotal)
- Letters within words and words within connected text were *sent* faster and more precisely than random letters or words. (observational; this bears on sending, strand 10)
- Noise and distraction: experienced operators were little affected by busy, noisy offices. Many could read a sounder adjusted low while louder ones ran nearby. Operators fixed tin or brass to sounders to give each a distinct tone. One dispatcher lost this ability after two years at a single-instrument desk. (anecdotal: an early report of trained, practice-dependent selective listening)
- Expert operators could not read an unfamiliar instrument whose down-stroke and back-stroke sounded alike, hearing one as the other. Expert reception was therefore tied to the familiar acoustic cue. (anecdotal)
- Order of difficulty for American Morse learners: characters of plain dots or dashes first, then dot-and-space characters, then complex ones (J, X, Q). Counting 4–6 rapid dots was hard. As speed rose, gaps between letters stopped being consciously heard, and words, starting with short frequent ones, were heard as wholes. (anecdotal)

**Bryan & Harter (1899): the "hierarchy of habits"** (accessed in full, scan) — [Bryan & Harter 1899, Psychological Review 6(4):345–375, doi:10.1037/h0073117](https://doi.org/10.1037/h0073117); scan at [gwern.net](https://www.gwern.net/doc/psychology/spaced-repetition/1899-william.pdf). [PR]
- Experiment: **one learner** (J. Shaw), tested weekly from 24 Oct 1896 to 9 May 1897, about six weeks after starting. Three rates were measured: (a) letters not forming words, (b) words not forming sentences, (c) connected discourse. The connected-discourse curve rose steeply out of its plateau while the letter and word curves rose only slowly. The authors concluded that higher-order language habits were developing, and a jump from 18 to 25 WPM could not come from new knowledge of English. (measured, n=1)
- Operators described the same sequence of attention: beginners chase letters, then words; fair operators take in phrases; experts handle the code automatically and can attend to meaning or to other things. Press receivers transcribed abbreviated press code at 80–85 WPM on typewriters. (anecdotal)
- **Copying behind and anticipation**: operators said one should *not* predict the rest of a group of clicks from its beginning, because wrong guesses cause confusion. Beginners guess ahead and must unlearn it; experts learn to wait. Reported spans: beginners one letter, fair operators several words, experts prefer 6–10 or 12 words behind. (anecdotal, consistent across interviewees)
- The authors counted the code elements in ten groups of ten words from a press dispatch: 172–303 elements per group, mean 237.7. (measured count)
- With meaningful material an operator could hold 40–60 or more elemental groups in mind, but only 3–4 if the items were disconnected. Lists of figures were dreaded. One expert would wait for six figures grouped in threes but stay within 3–4 of isolated figures. (anecdotal)
- Even experts could be led by the opening of a very familiar phrase into anticipating the rest wrongly (footnote). This is a documented case of a strong prior overriding the signal. (anecdotal)

**Keller (1958), "The phantom plateau"** — [Keller 1958, Journal of the Experimental Analysis of Behavior 1(1):1–13, doi:10.1901/jeab.1958.1-1](https://doi.org/10.1901/jeab.1958.1-1). [PR] **Full text not accessed** (PMC and Wiley blocked automated access). The title and venue show it is an explicit critique of the Bryan–Harter plateau. Its specific arguments and data are not recorded here. A secondary blog summary was not used because it was unreliable.

**Gray & Lindstedt (2017)** reanalysed two classic individual-performance datasets with changepoint analysis. They treat plateaus and dips as periods of exploring new methods, followed by leaps — [Gray & Lindstedt, Cognitive Science 41(7):1838–1870 (online 2016), doi:10.1111/cogs.12412](https://doi.org/10.1111/cogs.12412). [PR] Abstract/summary only. I could not confirm whether Bryan & Harter is one of the two datasets.

**Keller's WWII "code-voice" method and associated studies** (Columbia University for the US armed services):
- Primary papers (all [PR], **not accessed**; Crossref metadata only): Keller 1943, *Studies in International Morse Code I. A new method of teaching code reception*, J. Appl. Psychol. 27(5):407–415, [doi:10.1037/h0055363](https://doi.org/10.1037/h0055363); Keller & Taubman 1943, *II. Errors made in code reception*, 27(6):504–509, [doi:10.1037/h0057661](https://doi.org/10.1037/h0057661); Keller & Schoenfeld 1944, *III. The efficiency of the code as related to errors made during learning*, 28(3):254–266, [doi:10.1037/h0056947](https://doi.org/10.1037/h0056947); Keller 1945, *4. A note on second-level training in code reception*, 29(2):161–163, [doi:10.1037/h0059489](https://doi.org/10.1037/h0059489); Keller, Christo & Schoenfeld 1946, *V. The effect of the "phonetic equivalent"*, 30(3):265–270, [doi:10.1037/h0062308](https://doi.org/10.1037/h0062308); Keller 1945/1946 OSRD report *The code-voice method of teaching international Morse code* (PsycEXTRA), [doi:10.1037/e436822004-001](https://doi.org/10.1037/e436822004-001) [TR]; Keller 1953, *Stimulus discrimination and Morse code learning*, Trans. N.Y. Acad. Sci. 15(6):195–203, [doi:10.1111/j.2164-0947.1953.tb00351.x](https://doi.org/10.1111/j.2164-0947.1953.tb00351.x).
- **US Army/Air Force manual TM 11-459 / TO 31-3-16, *International Morse Code (Instructions)*, 17 Sept 1957** (accessed, OCR text) — [archive.org](https://archive.org/stream/Tm11-4591957/Tm11-4591957_djvu.txt). [TR, government training manual]
  - Doctrine: teach the "phonic or sound" system. Students must think of each signal as one pattern of sound and resist counting dits and dahs. (institutional practice)
  - Code-voice is used only for initial character learning. Above 5 groups per minute characters are given without voice. The instructor announces the character name 3–4 s after the signal (never less than 3 s) and sends the next signal 1–2 s after the name. (procedure)
  - Hand copy up to 18 groups per minute, typewriter above. (procedure)
  - Cumulative progress curves come from records of **200 men** trained by code-voice at 4 hours of practice per day. Illustration: a student who has just passed 12 groups/min after 50 hours ranks at the 38th percentile; with the same hours 14 % had passed 15 and 67 % had passed 10 groups/min. (measured, institutional records; the figure itself was not legible in OCR)
  - Above 15 groups per minute, progress is no longer a simple function of practice hours. "Dotting errors" (miscounting dots), "copying too close" (insufficient copy-behind) and disruption at speed transitions complicate learning. Some men could not qualify at 25 groups/min even after 500 hours, which the manual attributes to a physiological factor. (institutional observation; the attribution is opinion)
- **US Army Research Institute replication**: Westerman & Ramsey, *Learning Morse Code Characters: A Replication of the Keller Method*, ARI Research Note 90-24 (DTIC ADA222438). Reported: 9 subjects; the method remains useful for initial character learning; seemingly small procedural changes had substantial effects on acquisition rate; characters were sent at a speed equivalent to 20 groups/min to discourage counting. [TR] **Snippet only** (DTIC blocked access) — [DTIC ADA222438](https://apps.dtic.mil/sti/pdfs/ADA222438.pdf). A later ARI note (Research Note 92-66, DTIC ADA257679) reviews Morse copy research, including a "voice-finger drill" — [DTIC ADA257679](https://apps.dtic.mil/sti/pdfs/ADA257679.pdf) (snippet only).
- **Canadian Army series** (Morsh & Stannard 1947–48, Canadian Journal of Psychology; titles verified, **not accessed**): I. Vimy Code Letter Test, 1(1):34–36, [doi:10.1037/h0084024](https://doi.org/10.1037/h0084024); II. Simplified method of determining code speed, 1(2):67–70, [doi:10.1037/h0084027](https://doi.org/10.1037/h0084027); III. Retention of training by Morse code operators, 1(3):141–144, [doi:10.1037/h0084035](https://doi.org/10.1037/h0084035); IV. "Codent" signal training selection test, 1(4):205–209, [doi:10.1037/h0084043](https://doi.org/10.1037/h0084043); V. Vimy adaptation of the code-voice method (with Graham), 2(1):42–44, [doi:10.1037/h0084049](https://doi.org/10.1037/h0084049); VI. Speed calculations, 2(2):62–70, [doi:10.1037/h0084072](https://doi.org/10.1037/h0084072). [PR]

**Taylor (1943) review** — Taylor, D. W., *Learning telegraphic code*, Psychological Bulletin 40(7):461–487, [doi:10.1037/h0054172](https://doi.org/10.1037/h0054172). [PR] **Not accessed.** Secondary snippets from a Long Island CW Club research document (URL now dead) say Taylor reported: a Signal Corps Code Aptitude Test given to 59 men was unreliable for selection; an "Initial Learning Test" (learning a few characters) best predicted eventual code achievement; and among auditory tests the Seashore tests correlated highest with achievement. Taylor also reviewed a two-tone experiment. (secondary; verify)

**Army Radio Code Aptitude Test** — Kessler & Maier, *An Evaluation of the Army Radio Code Aptitude Test*, 1973, [doi:10.21236/ADA079389](https://doi.org/10.21236/ADA079389). [TR] Not accessed. No other HumRRO Morse report was identified this session (see Gaps).

**Koch (1936)** — Koch, L., *Arbeitspsychologische Untersuchung der Tätigkeit bei der Aufnahme von Morsezeichen, zugleich ein neues Anlernverfahren für Funker*, Zeitschrift für angewandte Psychologie und Charakterkunde 50 (Feb 1936) 1–70. Also issued as a TH Braunschweig dissertation, J. A. Barth, Leipzig, 70 pp. [PR/TH; no DOI] **Original German text not accessed.** The Long Island CW Club copy (`longislandcwclub.org/wp-content/uploads/2022/11/KOCH-1936.pdf`) returned 404. The following is **secondary**, from Pierpont's chapter "The Koch Researches" — [Pierpont N0HFF, *The Art and Skill of Radio-Telegraphy*, 3rd ed., ch. 29](https://wiki.oarc.uk/_media/morse:the_art_and_skill_of_radio_telegraphy-3rd-edition.pdf) [BOOK, expert practice; secondary summary]:
- Subjects: **4 competent radiotelegraphers** (3 had learned by ear, 1 visually from a chart). (measured, n=4)
- Receiving test 1: machine-sent, perfectly timed German Morse at four speeds. At about 5 WPM they "hardly recognized a single character". At 7 WPM they got 40–60 %, at 10 WPM about 95 %, and at 12 WPM 100 %. (measured, n=4, secondary)
- Receiving test 2: with the spaces between letters doubled, almost all letters were recognized at **all** speeds. Koch's interpretation: experienced operators recognize a character by its overall acoustic shape (Gestalt), which only emerges above about 50 characters per minute. Longer gaps gave them time to "mentally speed up" a slow character. (measured, n=4; the interpretation is Koch's)
- The operator who learned visually sent better-proportioned slow characters but was a marginal receiver. (n=1, anecdotal)
- Teaching tests: two classes ran in parallel. The two-tone class (different pitches for dit and dah, merged by mid-course) reached in 24 sessions what the single-tone class needed 28 for (12 versus 14 hours). Group sizes are not given in Pierpont's summary. (measured, class-level, secondary)
- Learning blocks of characters separately and then combining them caused the earlier group to be forgotten. Koch therefore added one character at a time, with a 90 % accuracy criterion before each new character. About 3–4 new characters per lesson was optimal, and half-hour lessons worked best. (class observations, secondary)
- Characters confused as speed rises: dot-count pairs such as S/H and U/V; early mirror-image confusions such as B/V and D/U. German learners found X, Y, P and Q troublesome. (observational, secondary)

**Farnsworth timing**: Pierpont (ch. 31) documents that widening the spaces between letters while keeping the characters themselves fast predates W6TTB's 1959 Epsilon Records course (13 WPM characters, widely spaced). Earlier examples include Edison's 1902 "Audio Alphabets" tapes and 1917–18 Federal Board for Vocational Education bulletins (20 WPM characters with long pauses). Pierpont recommends 18–25 WPM character speed and asserts, without a citation, that psychology experiments confirm the principle — [Pierpont ch. 31](https://wiki.oarc.uk/_media/morse:the_art_and_skill_of_radio_telegraphy-3rd-edition.pdf). [BOOK; historical claims not independently checked] A QEX timing standard for Farnsworth spacing (J. Bloom, KE3Z, QEX April 1990) is known to me from prior knowledge. It was **not retrieved or verified** this session.

**Other learning studies:**
- Allan 1958: a "pattern recognition" (whole-pattern) method gave significantly better alphabet knowledge after equal training than an analytic method (pilot experiment). [PR] Abstract-level only (Semantic Scholar TLDR) — [Allan, British Journal of Psychology 49(1):59–64, doi:10.1111/j.2044-8295.1958.tb00639.x](https://doi.org/10.1111/j.2044-8295.1958.tb00639.x).
- Spragg 1943, *The relative difficulty of Morse code alphabet characters learned by the whole method* — [J. Exp. Psychol. 33(2):108–114, doi:10.1037/h0054213](https://doi.org/10.1037/h0054213). [PR] Not accessed (no character-difficulty data recorded here).
- Clawson, Healy, Ericsson & Bourne 2001: novices trained in parts of Morse reception skill. Starting with a *difficult* subset of characters or a difficult subtask was *worse* than starting easy. Easy initial training led learners to adopt an effective **unitization** strategy for representing codes. Reinstating the training procedure at a delayed test improved retention. (measured; [PR], abstract) — [J. Exp. Psychol. Applied 7(2):129–142, doi:10.1037/1076-898X.7.2.129](https://doi.org/10.1037/1076-898X.7.2.129); [PubMed 11477980](https://pubmed.ncbi.nlm.nih.gov/11477980/).
- Wade, Hamid, Holder & Henderson 2026: telemetry from a public self-directed Morse trainer for assistive-technology users. Data: 699,562 records, 34,641 anonymous users, five years. 51.6 % showed no progress. Users who progressed substantially reached full-alphabet recognition in a median **55.6 min** (0.47 characters/min); the authors warn this is not representative of all users. Visual cues improved accuracy (90.3 % vs 82.2 %; Cohen's d = 0.79) mainly early in learning, and sound cues helped more later. (measured, observational; [PR], abstract) — [Disabil. Rehabil. Assist. Technol., online 10 Aug 2026, 1–16, doi:10.1080/17483107.2026.2715256](https://doi.org/10.1080/17483107.2026.2715256). This concerns letter recognition, not radio-speed reception.
- Popular Electronics (July 1974), "Break the 10 WPM code barrier": claims that, "according to the Army", six in ten learners plateau around 10 WPM, and attributes this to fluency. [TRADE] Snippet; the Army source is unidentified — [rfcafe reprint](https://rfcafe.com/references/popular-electronics/break-10-wpm-code-barrier-popular-electronics-july-1974.htm).
- Mandai et al. 1989: in 8 male subjects, a Morse learning session before sleep increased REM sleep time and number of REM episodes; oculomotor activity correlated with retention. (measured; [PR], abstract) — [Physiol. Behav. 46(4):639–642, doi:10.1016/0031-9384(89)90344-2](https://doi.org/10.1016/0031-9384(89)90344-2).
- Book-length ethnography: Maslen, S., *Learning to Hear: The Auditory Bases of Excellence in Practicing Medicine, Climbing Mountains, Making Music, and Communicating in Morse Code* (Columbia University Press, 2025), ch. 4 "How Morse Code Operators Hear", pp. 138–186, [doi:10.7312/masl21788-006](https://doi.org/10.7312/masl21788-006). [BOOK, qualitative social science] **Identified, not accessed.**

**How operators handle irregular timing.** No controlled study was found in which listeners were given systematically distorted timing:
- Koch's slow-speed failure and the doubled-gap recovery (above) are the closest controlled observations.
- TM 11-459 lists "dotting errors" as a high-speed problem (above).
- Pierpont reports, as expert opinion: the ear judges silent gaps better than short sounds; spacing matters more than mark lengths; sending with dots that are too short is easier to read than sending where dots and dashes approach equal length; dashes stretched to 4 units can help beginners; badly timed code that looks wrong on paper is often readable by ear — [Pierpont ch. 14, "The Ear"](https://www.qsl.net/ng3p/haminfo/pierpont/c14.htm). [BOOK, anecdotal/expert opinion]
- Pierpont also says a skilled operator who copies 50 WPM from good sending may manage only about 10 WPM from poor spacing, rhythm or weighting — [Pierpont 3rd ed., section "Fading – Static – Interference – Poor Fists"](https://wiki.oarc.uk/_media/morse:the_art_and_skill_of_radio_telegraphy-3rd-edition.pdf). (anecdotal)

### Inferences
- The defensible core is qualitative and consistent across 1897–1957 sources and two countries:
  - skilled reception uses whole-character and whole-word units;
  - decisions are deliberately delayed;
  - disconnected material (figures, cipher, callsigns) cannot use the higher units and is much harder.
  The quantitative learning curves rest on very few subjects (Bryan & Harter n=1–2; Koch's receiving test n=4). The "plateau" as a universal stage is contested (Keller 1958) and should not be treated as established.
- Koch's result implies that operators' character templates are **normalized to a characteristic rate of the character pattern**. At very slow character speeds the Gestalt breaks into separate elements, and recognition depends on time to re-integrate. A machine decoder should therefore be explicitly rate-adaptive and should not assume that slower is always easier. Humans also show that *inter-character gap length* is a powerful segmentation cue.
- The repeated warning against "guessing ahead" (Bryan & Harter; TM 11-459 "copying too close"; Koch's "guessing what may come next") is direct evidence that experts prefer *delayed, context-informed commitment* over greedy symbol-by-symbol decisions.

### Gaps
- Not accessed: Keller 1958; Taylor 1943; Spragg 1943; all of Keller's 1943–46 series; Koch 1936 original; Morsh & Stannard series; Kessler & Maier 1973; ARI 90-24 and 92-66. Their content above is from titles, abstracts or secondary summaries.
- **Seibel**: I found no Morse-reception work by an author named Seibel. A Crossref bibliographic query returned nothing relevant, and the web-search budget ran out before a second attempt. The brief's reference could not be identified.
- **HumRRO**: no HumRRO Morse report was identified. Military aptitude and training work found was Signal Corps/ARI/Canadian Army, not HumRRO.
- No study was found that systematically varies dot/dash ratio, element jitter or gap distortion and measures human copy accuracy. This is the most important missing experiment for "sloppy fist" reception.
- The web-search budget for this session ran out (tool limit). Searches for Montnémery's thesis summary, Richards 1968 details, CW Academy/LICW head-copy pedagogy and timing-distortion perception experiments could not be run.

---

## 2. Confusion and similarity data: which characters are confused, and why

### Takeaway
Rothkopf's (1957) 36×36 same/different matrix (598 untrained listeners, clean machine timing) is the only large public Morse confusion dataset found. My derived reanalysis, together with Wish's (1967) and Shepard's (1963) scaling work, shows that perceived similarity is organized mainly by:
- overall length and number of elements;
- dot/dash composition, or sound-to-silence ratio;
- whether the code starts with a dot or a dash.

The most-confused pairs differ by a single dot↔dash substitution within the same length (9/0, D/K, B/X, C/Y, J/P, G/O, Q/Z), or by one inserted or deleted **dot** (B/6, H/5, V/4, Z/7). No confusion matrices for degraded, noisy or hand-sent ("sloppy") signals, or for trained operators at speed, were found.

### Cited Findings
- **Rothkopf 1957** — [J. Exp. Psychol. 53(2):94–101, doi:10.1037/h0041867](https://doi.org/10.1037/h0041867). [PR] Abstract/snippet and dataset documentation only. Method: same/different judgements on all 1296 ordered pairs of the 36 signals (26 letters, 10 digits) by **598 subjects without code training** (airmen, per a secondary summary). In paired-associate learning, substitution errors rose roughly linearly with a stimulus's average similarity to the rest of the list. (measured)
- Signal parameters, per the dataset documentation: dots 0.05 s, dashes 0.15 s, gaps within a character 0.05 s — [smacof `morse` documentation (CRAN mirror)](https://raw.githubusercontent.com/cran/smacof/master/man/morse.Rd); [Groenen & Borg MMDS data page](https://personal.eur.nl/groenen/mmds/datasets/chapter%2010/) [SW/dataset documentation]. A 0.05 s dot corresponds to **24 WPM** PARIS element timing (derived: 1.2/0.05). A secondary summary seen in search results (bohrium/scilit listings) says 20 WPM. This conflict is unresolved without the original.
- The Groenen/Borg data page supplies two external properties used to interpret MDS solutions of these data: **signal type** (all short, more short than long, equal, more long than short, all long) and **signal length** (total duration) — [MMDS data page](https://personal.eur.nl/groenen/mmds/datasets/chapter%2010/). [dataset documentation]
- **Shepard 1963** applied nonmetric MDS to previously published Morse confusion matrices — [Human Factors 5(1):33–48, doi:10.1177/001872086300500104](https://doi.org/10.1177/001872086300500104) (method: [Shepard 1962, Psychometrika 27(2):125–140, doi:10.1007/BF02289630](https://doi.org/10.1007/BF02289630)). [PR] Not accessed. A two-dimensional configuration is shown on a [VoteView teaching page](https://new.legacy.voteview.com/ideal_point_morse_code_two_dimensions.htm) [WEB], but its axis interpretation was not readable. The commonly cited reading of the two axes (number of components; dot/dash composition) matches the two external variables above, but I did not verify it from Shepard's text.
- **Wish 1967**: a model of perception for Morse-like signals, tested with "same" percentages in a same/different task. MDS revealed **three** dimensions, interpreted as *temporal length*, *sound-to-silence ratio* and *dash-first versus dot-first* — [Human Factors 9(6):529–539, doi:10.1177/001872086700900603](https://doi.org/10.1177/001872086700900603). [PR] Abstract only (Crossref). (measured)
- **Derived reanalysis of Rothkopf's asymmetric matrix** (smacof `morse2`, values = 1 − P("same")); program and full output in `calculations/20-rothkopf_morse_confusions.py` and `.out.txt`. (**derived**; naive listeners, clean signals)
  - Identical pairs were judged "same" only 89.4 % of the time on average (range 0.83 for P to 0.97 for E), so the scale includes response bias.
  - Mean symmetrized P("same") for different pairs is 0.176 (median 0.125).
  - Ten most-confused pairs: 9/0 0.795; D/K 0.770; B/6 0.770; B/X 0.740; C/Y 0.720; J/P 0.705; G/O 0.690; H/5 0.685; Q/Z 0.675; V/4 0.670.
  - Single dot↔dash substitution within the same length: mean P("same") 0.471 (n=44 pairs). One inserted or deleted **dot**: 0.334 (n=32). One inserted or deleted **dash**: 0.196 (n=32). All other pairs: 0.120.
  - By element-count difference 0/1/2/3/4: 0.301 / 0.200 / 0.082 / 0.051 / 0.042. Pearson r with |element-count difference| = −0.58; with |duration difference| (dot = 1, dash = 3, gap = 1 units) = −0.57; with Levenshtein distance = −0.56.
  - Most confusable signals overall (mean P("same") with the other 35): X, B, P, Q, L, Z, C, Y (four-element mixed codes, 0.22–0.25). Least: E, T, I, N, A, M (0.065–0.11).
  - Order effects exist: mean |asymmetry| 0.064, maximum 0.40 (J then 2: 0.66; 2 then J: 0.26).
- **Learners' and operators' confusions (qualitative):**
  - Koch, via Pierpont: dot-count confusions (S/H, U/V) grow with speed because dots get very short; dash-dominated pairs (W/J) suffer less; beginners briefly confuse mirror images (B/V, D/U) — [Pierpont ch. 29](https://wiki.oarc.uk/_media/morse:the_art_and_skill_of_radio_telegraphy-3rd-edition.pdf). (secondary/observational)
  - TM 11-459 names "dotting errors" as a characteristic problem above 15 groups/min — [TM 11-459 (1957)](https://archive.org/stream/Tm11-4591957/Tm11-4591957_djvu.txt). (institutional observation)
  - Bryan & Harter: counting groups of 4–6 rapid dots is hard for learners — [1897](https://doi.org/10.1037/h0073806). (anecdotal)
- Keller & Taubman 1943 (*Errors made in code reception*) and Keller & Schoenfeld 1944 (*efficiency of the code as related to errors made during learning*) are the obvious primary sources for trainee error tables. They were **not accessed** (DOIs in section 1).

### Inferences
- Even with no noise, clean timing and naive listeners, the perceptual neighbours of a character are its same-length single-substitution and one-dot-indel neighbours. A machine decoder's alternative hypotheses (soft output or N-best list) and its language-model repair should concentrate on exactly these neighbours, and on dot-count errors in long dot runs (H/5, S/H, B/6, V/4, 4/5) when speed is high or dots are clipped by noise.
- Insertion or deletion of a dot is more confusable than of a dash. This fits the psychoacoustic expectation (section 4) that short marks are the least detectable elements, and fits Koch's and TM 11-459's "dotting errors". In noise, missed dots should be the dominant element-level error for humans. A decoder should model dot erasure explicitly.
- Wish's "dash-first vs dot-first" dimension and Rothkopf's order asymmetries suggest that the *onset* of a character carries extra perceptual weight. Whether trained operators share this was not tested in the data found.
- These are same/different judgements by untrained listeners on clean timing. They should not be used as a channel model for trained operators copying noisy, hand-sent Morse.

### Gaps
- No confusion matrix found for: trained operators; speeds other than about 24 WPM element timing; additive noise; fading; hand-sent timing; or the full punctuation and prosign set.
- Shepard 1963, Wish 1967, Spragg 1943 and the Keller error papers were not read in full.
- The 20 versus 24 WPM conflict in the Rothkopf timing is unresolved.

---

## 3. Expert behaviour: head copy, copying behind, word recognition, anticipation, bad fists and interference — what is measured and what is anecdotal

### Takeaway
Expert practice is richly described but rarely measured. The measured items are:
- Bryan & Harter's element counts and single-learner curves;
- Koch's 4-operator speed/spacing test;
- Maier et al.'s 4 expert telegraphists, who read Morse as well as print;
- Guediche & Fiez's (2021) evidence that Morse comprehension (head copy) tracks Morse short-term item memory independently of perceptual fluency.

Copy-behind spans (1–2 words typical; 6–12 words for exceptional experts), reading through bad fists, QRM and fading, and anticipation from QSO format are documented mainly by operator testimony and expert books.

### Cited Findings
- **Copy-behind spans:**
  - Experts in the 1890s reported preferring 6–10 or 12 words behind; beginners one letter (Bryan & Harter 1899, section 1). (anecdotal)
  - Pierpont's expert advice: most high-speed operators need only 1–2 syllables or words of lag, and more becomes risky at speed. Ted McElroy reportedly copied 6+ words or whole sentences behind. Around 40 WPM copying is word by word. Copy-behind lets the operator fill gaps from static and correct sending errors from context. Numbers have no context and must be copied without delay — [Pierpont 3rd ed., "A Better Way — Copying Behind"](https://wiki.oarc.uk/_media/morse:the_art_and_skill_of_radio_telegraphy-3rd-edition.pdf). [BOOK, anecdotal/expert opinion]
  - A licence-test anecdote in Pierpont illustrates the cost of premature commitment: "of" → "off" → "office" → "official" → "officially". (anecdotal)
- **Head copy and comprehension:**
  - Guediche & Fiez 2021 compared Morse and speech immediate serial recall in Morse users. Some skilled users understand sentences as they listen; others must first transcribe. Morse short-term memory predicted Morse comprehension, and this was not explained by Morse perceptual fluency. Poorer serial recall for Morse than speech was mainly poorer **item** memory, interpreted as weaker lexical-semantic support. Individual differences in speech item memory also predicted Morse comprehension. The authors frame Morse as "reading for the ears". (measured; [PR], abstract; sample size not in abstract) — [J. Speech Lang. Hear. Res. 64(9):3465–3475, doi:10.1044/2021_JSLHR-21-00042](https://doi.org/10.1044/2021_JSLHR-21-00042).
  - Maier et al. 2004: **four expert radiotelegraphists** read single nouns in binaurally presented high-speed Morse and in print, with **equal performance** in both. fMRI showed predominantly left perisylvian language activation for Morse, overlapping print reading in left temporoparietal cortex. (measured, n=4; [PR], abstract) — [Neurosci. Lett. 364(3):185–188, doi:10.1016/j.neulet.2004.04.040](https://doi.org/10.1016/j.neulet.2004.04.040).
- **Word and phrase units:**
  - Bryan & Harter's connected-text versus word versus letter curves, and operators' introspection (section 1). (measured n=1 plus anecdotal)
  - Tan et al. 1997: experienced operators' advantage over trained novices **grew with task complexity** (single letters → random 3-letter strings → common words → sentences). Experienced operators received sentences at 18 WPM even through fingertip motion alone. (measured; see section 6)
  - Pierpont: by about 40 WPM operators copy word by word; Candler's teaching stressed hearing words as words. (anecdotal)
- **Reading through QRM, static, fading and bad fists** (all anecdotal or expert opinion unless noted):
  - Pierpont: an operator who copies solid at 25 WPM may drop to about 15 WPM in static or interference.
  - Pierpont: some hams copy at "noise to signal ratios of 10 dB or more", bandwidth unspecified.
  - Pierpont: the trained ear can follow a weak station under several strong ones, using pitch, tone quality, speed and sending style to separate them.
  - Pierpont: some operators close their eyes or listen in the dark to concentrate.
  - Pierpont: static crashes can resemble parts of characters; sending at 20–25 WPM can fit characters between crashes.
  - Pierpont: under fading, "copy what you hear and leave a space", then repair afterwards from context (key words, clause boundaries, the likely mis-sent letter).
  - Sources: [Pierpont 3rd ed., chs. 10–11 and 14](https://wiki.oarc.uk/_media/morse:the_art_and_skill_of_radio_telegraphy-3rd-edition.pdf); [Pierpont ch. 14 web version](https://www.qsl.net/ng3p/haminfo/pierpont/c14.htm). [BOOK]
- **Selective listening among many signals**: Bryan & Harter's operators read a quiet sounder among louder ones and lost the skill without practice (section 1). (anecdotal, 1897)
- **Expectation-driven errors**: Washburn 1995 distinguishes "expectation-driven masking" from frequency masking in intercept operators' multi-signal displays (abstract-level; see section 4). Bryan & Harter's familiar-phrase capture is the classic anecdotal example.
- **Anticipation from QSO format:** no empirical measurement found. Siwiak & Pontius remark, as opinion, that short DXpedition exchanges with very limited vocabulary "may be copied at much weaker" SNR than random five-character groups — [QST Dec 2013, "How much 'punch' can you get from different modes?"](https://qsl.net/k4fk/presentations/Mode-sensitivity-2013-Dec-QST-Siwiak-Pontius-1.pdf). [TRADE] (opinion)
- **Automaticity and attention**: an Associated Press receiver said his mind was mostly elsewhere (on a sick child) while taking press at speed (Bryan & Harter 1899). A train-order receiver flagged and corrected a mis-sent word without registering the message's urgent meaning (Bryan & Harter 1897). (anecdotal)

### Inferences
- The empirical record supports a model of expert reception with:
  - automatic whole-character and whole-word recognition;
  - a short-term buffer whose usable length depends on how meaningful the material is (tens of elements for language, a few for random symbols);
  - deliberate lag before commitment;
  - after-the-fact repair from context.
  All of these have direct machine analogues (section 7).
- The quantitative degradations quoted by experts (25 → 15 WPM in static; 50 → 10 WPM for a bad fist; copying at −10 dB) are uncontrolled. They show direction and rough scale only.

### Gaps
- No measured copy-behind span distribution, no eye-voice-span-style timing study, and no controlled bad-fist study were found.
- No empirical study of expert anticipation from QSO or contest formats was found; this is strand 50 territory for content statistics, but human use of it remains unmeasured.
- Guediche & Fiez's sample and speed details were not read (abstract only; PMC blocked automated access).

---

## 4. Psychoacoustics: ear bandwidth, detection and copy thresholds in noise, pitch, binaural effects, fading, impulsive noise and selective listening

### Takeaway
The ear's frequency resolution at typical CW pitches (ERB about 80–100 Hz at 500–700 Hz) and its critical-ratio bandwidth (about 2.5× narrower, about 30–40 Hz) explain the folklore that the ear is a "50 Hz filter". They also explain why a *steady* carrier can be heard about 18–19 dB below the noise in 2.5–3 kHz. Mere audibility is not copy, however.

Published "human CW threshold" figures span about 20 dB:
- audibility of a steady carrier: −17 to −19 dB in 2.5 kHz (theory, Pierpont);
- K1JT's −11 to −15 dB in 2.5 kHz (experience/simulation, snippet-level);
- a modelled 95 %-copy level of −4.8 dB in 2.5 kHz (Siwiak & Pontius);
- ITU-R's "aural reception" service figure of 31 dB-Hz (about −3 dB in 2.5 kHz) stable and 38 dB-Hz with fading.

These differ mainly in criterion, speed and bandwidth definition, not in the human. The only controlled laboratory series found (Montnémery et al., Lund, 1991–1995; n=5–10) shows:
- recognition falls with rising speed and falling SNR;
- lower pitch (500 Hz, sometimes 250 Hz) beats 1–2 kHz;
- the best listening level is about 70 dB SPL;
- antiphasic presentation of the signal against in-phase noise (NoSπ) gives the best recognition, at 500 Hz.

### Cited Findings

**Auditory bandwidth and detection theory**
- ERB(f) = 24.7·(4.37 f/kHz + 1) Hz — [Glasberg & Moore 1990, Hear. Res. 47(1–2):103–138, doi:10.1016/0378-5955(90)90170-T](https://doi.org/10.1016/0378-5955(90)90170-T). [PR] At 500/600/700/800/1000 Hz this gives 78.7/89.5/100.3/111.1/132.6 Hz (derived).
- Critical ratio definition: the ratio of a just-audible tone's power to the noise spectral density. Converted to a bandwidth it is about **2.5 times smaller** than direct critical-band estimates — [ASA/ANSI terminology database, entry 6.25](https://asastandards.org/terms/critical-ratio-for-masking-fletcher-critical-bandwidth/). [STD, terminology]
- The concept and the classic white-noise masking data come from Fletcher 1940 (*Auditory patterns*, [Rev. Mod. Phys. 12(1):47–65, doi:10.1103/RevModPhys.12.47](https://doi.org/10.1103/RevModPhys.12.47)) and Hawkins & Stevens 1950 (*The masking of pure tones and of speech by white noise*, [J. Acoust. Soc. Am. 22(1):6–13, doi:10.1121/1.1906581](https://doi.org/10.1121/1.1906581)). [PR] Neither was accessed in full; their tabulated critical-ratio values were **not** retrieved.
- Threshold rises for short tone pulses (temporal integration) — [Plomp & Bouman 1959, J. Acoust. Soc. Am. 31(6):749–758, doi:10.1121/1.1907781](https://doi.org/10.1121/1.1907781). [PR] Not accessed; the time constants are not recorded here.
- **Theoretical ear-model calculation** (`calculations/20-aural_cw_threshold_theory.py`). **theoretical**. Assumptions: critical ratio = ERB/2.5; ideal energy integration up to τ = 100–300 ms; PARIS timing; AWGN; single elements with no context.
  - Critical ratio is 15.0 dB re 1 Hz at 500 Hz, 15.5 dB at 600 Hz and 17.2 dB at 1000 Hz. A *steady* carrier is therefore audible down to about −18.4 dB SNR in 2500 Hz at 600 Hz (−19.0 dB at 500 Hz, −16.7 dB at 1000 Hz). The model gives lower pitch about a 2 dB advantage from 1000 to 500 Hz.
  - A single 20 WPM dot (60 ms) is audible at about −13 dB in 2500 Hz (τ = 200 ms; −16 to −11.5 dB over τ = 100–300 ms).
  - An ideal noncoherent matched-filter decision on that dot needs about −14.6 / −10.4 / −8.2 dB in 2500 Hz for element error rates of 10⁻¹ / 10⁻² / 10⁻³.
  - At "threshold", the ear model needs about 6 dB more element energy than an ideal noncoherent observer in a 79 % correct two-interval task, for any element shorter than τ. This is a model inefficiency, not a measured human efficiency.
- I found **no** retrievable source giving measured human efficiency relative to an ideal observer for a short tone of known frequency in noise. Search results gave visual-task efficiencies (30–50 %) only, which do not apply here.

**Laboratory measurements of Morse recognition in noise (Montnémery and colleagues, Dept. of Audiology, University Hospital Lund)** [PR, abstracts; one blog summary of figures]
- 1991: **10 normal-hearing men trained in detecting telegraphy**. Recognition fell with increasing speed and decreasing S/N, following relations known from short-tone audiometry. Speeds were reportedly 13, 25, 40, 63, 82 and 103 characters/min (blog). The required SNR at 90 % recognition was lowest at about 5 WPM (25 cpm), then 8 WPM; 2.6 WPM was an exception, being harder (blog reading of figures). (measured) — [Scand. Audiol. 20(1):33–39, doi:10.3109/01050399109070788](https://doi.org/10.3109/01050399109070788); [PubMed 1842267](https://pubmed.ncbi.nlm.nih.gov/1842267/); figure reading by S. Holm, LA3ZA, [blog 2013](https://la3za.blogspot.com/2013/10/studies-on-morse-code-recognition.html) [WEB].
- 1992: 10 normal-hearing subjects at 40 and 80 signs/min. Levels 25–85 dB SPL in 5 dB steps; tones at 2000, 1000, 800, 630, 500 and 250 Hz.
  - Recognition was best near **70 dB SPL** for most subjects.
  - All subjects improved as the tone was lowered to **500 Hz**, and some further at **250 Hz**.
  - Critical ratios were computed at each frequency; the values were not retrieved.
  - Holm's reading of the 80 signs/min figure: the gain flattens around 500 Hz, but the lowest SNRs tested (−13 and −14 dB, SNR definition not given in the blog) improved further at 250 Hz.
  - Holm also reads the figures as showing that slowing from 20 to 12 WPM gains about 2 dB, and that 500 and 630 Hz perform about equally above 75 % recognition.
  - (measured; the blog readings are derived) — [Scand. Audiol. 21(4):255–260, doi:10.3109/01050399209046009](https://doi.org/10.3109/01050399209046009); [PubMed 1488612](https://pubmed.ncbi.nlm.nih.gov/1488612/); [LA3ZA blog](https://la3za.blogspot.com/2013/10/studies-on-morse-code-recognition.html).
- 1995a (dichotic): 8 normal-hearing men; 250, 500, 1000 and 2000 Hz tones in noise under different interaural phase conditions.
  - Best recognition was at **500 Hz with the signal 180° out of phase between the ears and the noise in phase (NoSπ)**.
  - With signal and noise in one ear, adding the same noise to the other ear (no phase difference) improved recognition, most strongly at 500 Hz.
  - No left/right ear difference was found.
  - (measured) — [Scand. Audiol. 24(1):39–45, doi:10.3109/01050399509042208](https://doi.org/10.3109/01050399509042208); [PubMed 7761798](https://pubmed.ncbi.nlm.nih.gov/7761798/).
- 1995b (hearing-impaired): **5 telegraph operators with high-frequency hearing loss**.
  - In narrow-band masking (230 Hz, 1/3 octave at 1000 Hz) they did not differ from earlier normal-hearing subjects.
  - In broadband noise (100–2500 Hz) all improved as the tone was lowered from 2000 to 500 Hz.
  - At 40 signs/min they were significantly worse at low SNR (p < 0.05).
  - All improved when slowed down, and all improved with antiphasic signals, by the same amount as normal-hearing subjects.
  - (measured) — [Scand. Audiol. 24(2):107–115, doi:10.3109/01050399509047523](https://doi.org/10.3109/01050399509047523); [PubMed 7660054](https://pubmed.ncbi.nlm.nih.gov/7660054/).
- The underlying thesis was identified only through a blog comment: P. Montnémery, *Signal Detection in Noise, with special reference to telegraphy* (Lund). Not accessed; bibliographic details unverified.
- Classical binaural masking-level difference background: [Hirsh 1948, J. Acoust. Soc. Am. 20(4):536–544, doi:10.1121/1.1906407](https://doi.org/10.1121/1.1906407) (tones) and [Licklider 1948, J. Acoust. Soc. Am. 20(2):150–159, doi:10.1121/1.1906358](https://doi.org/10.1121/1.1906358) (speech). [PR] Not accessed.

**Navy and intercept-operator studies**
- Richards 1968, *The Code-Copying Capabilities of Radiomen Under Simulated Atmospheric Noise Conditions*, Naval Submarine Medical Center Report No. 523, Groton CT, 15 May 1968 (DTIC AD0672893). [TR] **Snippet/abstract-level only** (DTIC refused automated access). Navy radiomen copied code at various S/N ratios in white noise and four simulated atmospheric-noise conditions.
  - In white noise, copy was essentially undisturbed until a critical S/N, then deteriorated markedly.
  - Simulated atmospheric noise produced no appreciable deterioration at the S/N ratios tested.
  - The report cautions that equal S/N for white and atmospheric noise is not equivalent.
  - It suggests its data could support comparisons between automatic code-copying machines and human transcribers.
  - It cites a 1964 study by Smith: copy fell rapidly below about **6.4 dB** S/N (definition and bandwidth unknown).
  - (measured; numbers not retrieved) — [DTIC AD0672893](https://apps.dtic.mil/sti/pdfs/AD0672893.pdf).
- Washburn 1995, *Improving the Morse Intercept Operator's Audio Display*, MS thesis, Air Force Institute of Technology, AFIT/GE/ENG/95D-27 (DTIC ADA305780). [TH] Abstract/record only.
  - Best frequency **500 Hz** and best level **70 dB SPL**.
  - Distinguishes frequency masking from expectation-driven masking; amplifying high-pitched sources reduced frequency masking.
  - Proposes 3-D audio and interaural phase inversion for unmasking. The greatest unmasking of a tone occurred at the spatial position whose interaural time difference equals a 180° phase shift for that tone.
  - Criteria were accuracy and fatigue; fatigue was judged by subjects' choice of the easier option.
  - Number of subjects and quantitative accuracies not retrieved.
  - (measured) — [AFIT scholar record](https://scholar.afit.edu/etd/6206).

**Standard and trade figures, traced** (all re-expressed in `20-aural_cw_threshold_theory.out.txt`, section 5; conversions are derived)
- **ITU-R F.339-8 (02/2013)**, Table 1, A1A telegraphy 8 Bd, aural reception:
  - pre-detection bandwidth 3000 Hz, post-detection 1500 Hz;
  - audio SNR **−4 dB** with noise bandwidth equal to the post-detection bandwidth;
  - RF SNR **31 dB-Hz** (stable) and **38 dB-Hz** (fading, non-diversity), as PEP to noise density;
  - fading values are medians for log-normal short-term fading (7 dB median-to-decile), for **90 % of the time** protection, excluding an 11.5 dB day-to-day fluctuation allowance.
  - (standard; the criterion "aural reception" is not defined as a character error rate) — [ITU-R F.339-8 PDF](https://itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.339-8-201302-I!!PDF-E.pdf). [STD]
  - Derived: 31 dB-Hz is about −3.0 dB in 2500 Hz and 38 dB-Hz about +4.0 dB. 8 Bd corresponds to about 10 WPM if one baud is one dot unit (1.2/0.125 s; my conversion).
  - The values descend from older CCIR Recommendation 339; F.339-6 (1986) lists different RF values for the same row ([F.339-6](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.339-6-198607-S!!MSW-E.doc), not read).
- **Siwiak & Pontius (QST, Dec 2013)** *define* CW sensitivity as the level for 95 % correct decoding of the five-character group "PARIS". They take this as **9.2 dB SNR in 100 Hz**, from OOK theory, with 100 Hz chosen as the ear's ERB at a 700 Hz sidetone. (**modelled**, not measured on humans; about −4.8 dB in 2500 Hz, derived) They add that good operators may copy weaker signals, especially with limited-vocabulary exchanges — [PDF (corrected version, 11 Aug 2014)](https://qsl.net/k4fk/presentations/Mode-sensitivity-2013-Dec-QST-Siwiak-Pontius-1.pdf). [TRADE]
- **Pierpont**: many people's "ear-brain filter" can focus on 50–100 Hz. With a 50 Hz focus inside 3 kHz of receiver noise, a CW signal nearly 18 dB below the noise can be heard. He nevertheless recommends about 500 Hz receiver bandwidth, for easier tuning and to give the ear-brain filter room. (**derived** arithmetic, 10·log10(3000/50) = 17.8 dB, presented as fact; consistent with critical-ratio theory for *audibility of a steady tone*, not copy) — [Pierpont ch. 14](https://www.qsl.net/ng3p/haminfo/pierpont/c14.htm). [BOOK]
- **K1JT (J. Taylor)**, as summarized in search results; **snippet-level, primary PDFs unreachable**:
  - 2002 QST WSJT article: the weakest CW copyable by ear is about −11 dB relative to noise in 2500 Hz, and JT44 decodes 10 dB or more below that.
  - 2005 column: JT65 works 10–15 dB below the minimum for "ear and brain" CW.
  - SimJT user guide: at key-down S/N of −15 dB, CW is marginal for most people; external audio filters used by EME operators help.
  - (experience/simulation; criterion unstated; verify before use)
- **Forum anecdotes**:
  - A Top Band list post says very good operators can pull callsigns, with repeats, out of signals that FT8 would report below −20 dB — [topband list](https://mail-archive.com/topband@contesting.com/msg21479.html). (anecdotal; FT8's SNR is referenced to 2500 Hz, and its reports near threshold are themselves estimates)
  - A PSK31 discussion claims a good CW operator may detect a signal at 0 dB SNR — [Google Groups](https://groups.google.com/g/bpsk31/c/Uj6s9niDy30). (anecdotal; bandwidth undefined)

**Pitch preference**
- Measured: 500 Hz or lower is best (Montnémery 1992, 1995b; Washburn 1995).
- Expert practice: Pierpont says the usual range is 500–1000 Hz; about 500 Hz is best in interference; 300–400 Hz or a buzzier tone may help people with hearing loss; pure narrow tones can be tiring; richer tones are pleasanter but worse in QRM (anecdotal) — [Pierpont ch. 14](https://www.qsl.net/ng3p/haminfo/pierpont/c14.htm).
- Theoretical: the narrower ERB at lower frequency gives about 2 dB lower critical ratio at 500 Hz than at 1000 Hz (section above).

**Binaural tricks**
- Measured masking release for Morse: Montnémery 1995a/b (NoSπ best at 500 Hz) and Washburn 1995 (3-D/ITD).
- Trade design: Campbell (KK7B), "A Binaural I-Q Receiver", QST — ARRL archive file named [QS03-99-Campbell.pdf](https://www.arrl.org/files/file/History/History%20of%20QST%20Volume%201%20-%20Technology/QS03-99-Campbell.pdf) (issue inferred from the filename as March 1999; not read). It presents I and Q audio to the two ears so that signals take on a spatial character; the author likens it to wide-field binoculars versus a telescope (snippet). [TRADE] Also Hayward, Campbell & Larkin, *Experimental Methods in RF Design* (ARRL), section 9.5 on binaural receivers (snippet). No controlled copy-accuracy measurement for binaural I-Q receivers was found.
- Pierpont: headphones wired out of phase let the brain partly cancel noise (anecdotal) — [Pierpont 3rd ed.](https://wiki.oarc.uk/_media/morse:the_art_and_skill_of_radio_telegraphy-3rd-edition.pdf).

**Fading (QSB) and impulsive noise**
- The ITU-R F.339 fading allowance (+7 dB for log-normal short-term fading at 90 % protection) is the only quantitative fading figure for aural CW found. It is a planning allowance, not a measurement of human performance.
- Richards 1968 (above): simulated atmospheric (impulsive) noise was less harmful than white noise at the tested S/N. (measured; details not retrieved)
- Pierpont's advice: copy what is heard, leave gaps, repair from context; faster sending fits characters between crashes. (anecdotal)

**Selective listening among many signals ("cocktail party")**
- Bryan & Harter's 1897 sounder observations (section 1). (anecdotal)
- Pierpont: pitch, timbre, speed and sending style separate signals. (anecdotal)
- Washburn 1995: multiple simultaneous Morse sources, 3-D audio. (measured, abstract)
- Uther et al. 2006: Morse training increased involuntary attention-switching (P3a) to unexpected *frequency* changes (section 6). (measured, neurophysiological)

### Inferences
- **On the "X dB in Y bandwidth" claims:**
  - Audibility of a steady carrier about 17–19 dB below the noise in 2.5–3 kHz is psychoacoustically plausible (critical-ratio theory) and is probably the origin of the "50 Hz ear" and "18 dB below the noise" lore.
  - Reliable *copy* of 15–25 WPM text needs considerably more signal, because elements are short (temporal integration) and decisions must be accurate. My model puts 20 WPM dot audibility near −13 dB in 2.5 kHz. K1JT's "−11 to −15 dB, marginal" is consistent with that, and with a few dB of context benefit.
  - The ITU "aural reception" figure (about −3 dB in 2.5 kHz) is a conservative service-planning value.
  - Any single "human copies CW at X dB" claim should be quoted with its criterion (audibility, 90 % recognition, near-error-free traffic), speed, pitch and bandwidth reference. Most published claims lack one or more of these.
- **On machine versus ear at the element level:**
  - Theoretically, an ideal matched filter beats the ear model by several dB for single elements, because the ear's effective bandwidth (about 35–45 Hz CR-bandwidth, 80–110 Hz ERB at CW pitches) is wider than the matched-filter bandwidth for slow elements, and because the ear integrates imperfectly.
  - Humans recover part of this gap through context, delayed decisions and adaptation (sections 3 and 5).
  - A decoder that reaches matched-filter element performance *and* uses context should in principle surpass trained humans in stationary AWGN with a known pitch. That this has been demonstrated in a controlled comparison is **not** established (section 5).
- **On binaural presentation**: masking release (NoSπ) needs the signal and the noise to have *different* interaural phase relations. Inverting one earphone on mono receiver audio inverts both signal and receiver noise, giving NπSπ. That should provide no release against receiver noise, only against ambient room noise, which reaches both ears in phase. Pierpont's anecdote may reflect this, or listening effort. This is my theoretical inference and has not been tested. Binaural I-Q receivers give the two ears partly decorrelated noise and phase-shifted signals, so some release is plausible, but it is unmeasured for Morse copy.

### Gaps
- Not retrieved: tabulated critical ratios (Hawkins & Stevens), temporal-integration constants (Plomp & Bouman), and Montnémery's absolute SNR values, noise bandwidths and SNR definitions. The latter means their −13/−14 dB conditions cannot be converted to a 2500 Hz reference.
- No controlled study found of human copy under Rayleigh fading or of QSB rate effects, or of copy in realistic impulsive (QRN) noise with modern definitions; Richards 1968 is the only lead.
- No controlled study found of copying one CW signal among several (QRM) as a function of frequency separation and relative level, or of binaural I-Q receivers.
- K1JT's primary documents were not reachable (mirrors 404), so his figures are snippet-level.

---

## 5. Human versus machine: controlled comparisons and the conditions that favour each

### Takeaway
Controlled comparisons are few, old and limited to the decoders of their time:
- Montnémery et al. (1995): humans outperformed early-1990s electronic Morse decoders at low SNR and low-to-moderate speeds (below 100 signs/min, about 20 WPM).
- Hagger (1979): machine transcription reached only about 70 % of human-operator copy quality on hand-sent ("manual") Morse, against 95 % or better on machine-sent ("automatic") Morse. Irregular human timing was the decisive difficulty.
- A DTIC-held thesis (accession ADA030083; its 1970s date is inferred from the accession range, not read) concluded that no device could reliably replace the operator and recommended hybrid human-machine use.

No peer-reviewed comparison was found between skilled operators and modern Bayesian or neural decoders (e.g. CW Skimmer). Statements that Skimmer is "near but not quite" a good operator, or that neural decoders reach about −12 dB, are anecdotal or vendor claims.

### Cited Findings
- **Montnémery, Almqvist & Harris 1995**, *Performance of electronic Morse decoders in decoding telegraphy masked by noise*, [Scand. Audiol. 24(1):57–62, doi:10.3109/01050399509042211](https://doi.org/10.3109/01050399509042211). [PR] Conclusion (abstract-level/TLDR): compared with the lab's earlier human data, man outperforms electronic Morse decoders at low S/N and low-to-moderate telegraphy speeds (< 100 signs/min). Which decoders were tested, and what happened at higher speeds or SNR, was not retrieved. The decoders were commercial products of about 1994. (measured)
- **Hagger 1979**, *Some algorithms for the decoding of Morse code*, MPhil thesis, University of Surrey, 113 pp. A comparison program scored computer transcriptions against text produced by a human operator: about **70 % for manual Morse versus 95 % or better for automatic Morse**. Noise conditions were not stated in the abstract. (measured; machine relative to a human reference) [TH] — [Surrey Open Research record](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346). (Strand 10's calculation files show this thesis is also used for sending-timing ratios.)
- **Gold 1959**, MAUDE (Morse AUtomatic DEcoder), a transistorized special-purpose computer that decoded hand-sent Morse to teletype — [IRE Trans. Inf. Theory 5(1):17–24, doi:10.1109/TIT.1959.1057478](https://doi.org/10.1109/TIT.1959.1057478). [PR] Not accessed; no human-comparison numbers retrieved.
- **DTIC reports (snippet-level; DTIC refused automated access):**
  - ADA051001 (MAUDE-related): quotes the benchmark that a competent operator transcribes **25 WPM with under 5 % error**, and calls MAUDE the most sophisticated Morse decoder then known — [DTIC ADA051001](https://apps.dtic.mil/sti/pdfs/ADA051001.pdf). (benchmark claim; original source not identified)
  - ADA030083 (a thesis modifying a commercial decoder): weighs keeping fewer operators, replacing them, or machine-assisted operators. Concludes the hybrid is best, because humans must step in when automatic translation fails or is marginal, and states that no available device or algorithm can reliably replace the human operator in all aspects of transcription — [DTIC ADA030083](https://apps.dtic.mil/sti/pdfs/ADA030083.pdf). (assessment)
  - ADA046503 (hand-keyed Morse decoder study): contains tables of operator performance, decoder performance on simulated and real hand-keyed signals, and a comparison with MAUDE. Numbers not retrieved — [DTIC ADA046503](https://apps.dtic.mil/sti/pdfs/ADA046503.pdf).
  - Richards 1968 (section 4) proposes its noise data for machine–human comparisons.
- **NSA, *Mechanization in Support of COMINT, Phase II*** (declassified 2013): its table of contents lists operational evaluation of manual and automatic Morse, automatic Morse translating equipment and "Level of Performance" sections. Content not retrieved (403) — [NSA PDF](https://www.nsa.gov/news-features/declassified-documents/friedman-documents/assets/files/reports-research/FOLDER_181/41753169079241.pdf). [TR]
- **CW Skimmer / Reverse Beacon Network**: CW Skimmer uses a Bayesian-statistics decoder that decodes all CW signals in the passband at once. That is the main structural advantage over a human, who follows one signal. On the RBN page a user comments that Skimmer copies near the noise floor, though not quite as well as a good CW operator — [RBN Skimmer page](https://www.reversebeacon.net/genn.php?a=skimmer). [WEB/SW; anecdotal comparison]
- **A FlexRadio forum poster** reports finding no decoder that copies as well as their ear on anything short of a near-perfect signal — [FlexRadio community](https://community.flexradio.com/discussion/comment/17752421/). [WEB, anecdotal]
- **Neural-decoder claim**: an online neural Morse decoder's FAQ says it copies down to about −12 dB SNR (reference bandwidth not stated) — [morse-ml FAQ](https://morse-ml.netlify.app/faq). [SW, vendor claim, unverified]
- **Retail "wiki" pages** claiming decoder 2 % versus human 14 % error rates have no methodology and appear promotional. They were **rejected** as sources.
- **Human ceilings relevant to comparison** (measured or institutional): Bryan & Harter's press receivers at 80–85 WPM from abbreviated code (anecdotal); TM 11-459's spread of trainee speeds after equal practice; Koch's failure of experts on very slow characters (section 1).

### Inferences
- **Conditions where humans have demonstrably done better than past machines**: low SNR at about 20 WPM or slower (Montnémery 1995); irregular hand-sent timing (Hagger 1979; the DTIC assessments, snippet-level); messages with linguistic or format context that supports repair (Bryan & Harter; Pierpont).
- **Conditions where machines are structurally better**: many simultaneous signals (Skimmer decodes the whole passband); random groups, numbers and callsigns, where human short-term memory collapses to 3–4 items (Bryan & Harter); very high or very low character speeds (human templates are speed-tuned, per Koch); endurance and consistency, since humans tire and are affected by stress (Bryan & Harter on fear and excitement in beginners; Washburn's use of operator fatigue as a display-design criterion; Mackworth's 1946 heat study of W/T operators, [Br. J. Ind. Med. 3(3):143–158, PMC1035747](https://pubmed.ncbi.nlm.nih.gov/20991172/), not accessed).
- Because the published comparisons predate modern probabilistic and neural decoders, **the current human-versus-machine frontier is unknown**. It should be measured, not assumed. A fair test would fix SNR definition, bandwidth, pitch, speed, fist irregularity, fading and message type (language, callsigns, random groups), and would score humans with the same metric (e.g. character error rate after alignment).

### Gaps
- No access to the decoder identities or numerical results in Montnémery 1995, the DTIC studies, or the NSA evaluation.
- No contest-log or RBN study comparing skimmer spots with operators' logged copy under matched conditions was found.
- No peer-reviewed human-versus-neural-decoder study was found.

---

## 6. Neuroscience and cognition (and tactile/visual Morse in brief)

### Takeaway
Neuroimaging treats learned Morse as a non-lexical "reading by ear" route. After training, decoding engages left-lateralized language networks:
- inferior parietal / supramarginal cortex for sound-pattern-to-phoneme conversion;
- inferior frontal cortex for phonological assembly;
- angular gyrus for lexical-semantic access;
- left occipitotemporal / fusiform cortex.

Experts (n=4) read Morse as well as print, and their activation overlaps with print reading. Novice learning changes grey-matter density, white-matter microstructure, resting-state connectivity and lateralization of mismatch responses within days to months. These studies mostly use novices learning 12 letters at slow rates; none studies noise, sloppy timing or high-speed expert copy. Their engineering relevance is to the *architecture* (hierarchical, language-integrated) rather than to thresholds.

### Cited Findings
- **Schmidt-Wilcke et al. 2010**: longitudinal fMRI and voxel-based morphometry in **16 healthy volunteers** who learned to decipher Morse code, scanned before and after training on the same signals.
  - After training, task-related activity increased in bilateral inferior parietal and medial parietal cortex.
  - Grey-matter density changed in left occipitotemporal / inferior temporal cortex, overlapping only marginally with the functional changes (a structure–function dissociation).
  - Note: this is a *learning* study in novices, not a comparison of expert operators with non-operators.
  - (measured; [PR], abstract via search summaries) — [NeuroImage 51(3):1234–1241, doi:10.1016/j.neuroimage.2010.03.042](https://doi.org/10.1016/j.neuroimage.2010.03.042); [Regensburg ePub](https://epub.uni-regensburg.de/41210/).
- **Schlaffke et al. 2015**: 18 participants learned 12 Morse letters, presented in trains of three.
  - Perceptual analysis (judging stimulus length) and lexico-semantic analysis (word/nonword) shared left premotor, SMA and IPL activation.
  - After learning, lexico-semantic analysis added left inferior frontal and left occipitotemporal cortex.
  - (measured; [PR], abstract) — [Hum. Brain Mapp. 36(11):4512–4528, doi:10.1002/hbm.22939](https://doi.org/10.1002/hbm.22939).
- **Schlaffke et al. 2017a**: 35 participants, 10 days of training on 12 Morse letters.
  - Baseline language-network to anterior-salience-network connectivity predicted learning success.
  - Learning increased that connectivity, and disconnected the default-mode network from the salience network and the left fusiform gyrus.
  - (measured; [PR], abstract) — [NeuroImage 146:429–437, doi:10.1016/j.neuroimage.2016.08.065](https://doi.org/10.1016/j.neuroimage.2016.08.065).
- **Schlaffke et al. 2017b**: DTI showed that Morse learning altered microstructure of the left inferior longitudinal fasciculus. (measured; [PR], search summary) — [Front. Hum. Neurosci. 11:383, doi:10.3389/fnhum.2017.00383](https://doi.org/10.3389/fnhum.2017.00383).
- **Junker et al. 2020**: fMRI of decoding three-letter Morse words and nonwords with lexical decision.
  - Early sublexical processing: inferior parietal lobule (sound pattern to phoneme), pars opercularis (phonological output buffer), pars triangularis (top-down predictions).
  - Later lexico-semantic processing: angular gyrus and default-mode network.
  - (measured; [PR], abstract) — [Front. Syst. Neurosci. 14:522384, doi:10.3389/fnsys.2020.522384](https://doi.org/10.3389/fnsys.2020.522384).
- **Junker et al. 2021**: multisensory learning and perceptual/lexical processing of unisensory Morse (title only) — [Brain Res. 1755:147259, doi:10.1016/j.brainres.2020.147259](https://doi.org/10.1016/j.brainres.2020.147259).
- **Junker et al. 2023**: MEG during Morse decoding. Event-related beta decrease in left inferior frontal cortex (interpreted as working-memory encoding), alpha decrease in angular gyrus (long-term memory retrieval) and frontal-midline theta increase (cognitive control). (measured; [PR], abstract) — [Hum. Brain Mapp. 44(17):6185–6197, doi:10.1002/hbm.26505](https://doi.org/10.1002/hbm.26505).
- **Junker et al. 2024**: dynamic causal modelling suggests letters are converted to phonemes in left supramarginal gyrus, assembled in left inferior frontal cortex, and linked to semantics via left angular gyrus. (modelled from fMRI; [PR], abstract) — [Brain Struct. Funct. 229(3):561–575, doi:10.1007/s00429-023-02624-z](https://doi.org/10.1007/s00429-023-02624-z).
- **Maier et al. 2004**: four expert telegraphists; Morse and print reading performance equal; left perisylvian activation for Morse nouns, with temporoparietal overlap with print — [Neurosci. Lett. 364(3):185–188, doi:10.1016/j.neulet.2004.04.040](https://doi.org/10.1016/j.neulet.2004.04.040). (measured, n=4; [PR])
- **Kujala et al. 2003**: in MEG, adult learners' mismatch negativity to Morse-coded syllables initially lateralized opposite to the speech-dominant hemisphere. After **3 months** of training it moved to the speech-dominant hemisphere. (measured; [PR], abstract) — [NeuroReport 14(13):1683–1687, doi:10.1097/00001756-200309150-00005](https://doi.org/10.1097/00001756-200309150-00005).
- **Uther et al. 2006**: ERPs in 9 learners before, during and after training. P3a (involuntary attention switch) increased only for *frequency* deviants, while MMN to duration, frequency and SOA deviants did not change. Interpreted as heightened attention to unexpected pitch changes among anticipated signals. (measured; [PR], abstract) — [Brain Res. 1073–1074:417–424, doi:10.1016/j.brainres.2005.12.047](https://doi.org/10.1016/j.brainres.2005.12.047).
- **Wyler & Ray 1986**: a 54-year-old man with a left temporal-tip haematoma temporarily lost Morse communication while being only minimally aphasic. (case report; [PR]) — [Brain Lang. 27(2):195–198, doi:10.1016/0093-934X(86)90014-3](https://doi.org/10.1016/0093-934X(86)90014-3).
- **Ardila 1987**: proposes three separable components — linguistic, praxic (sending) and auditory discrimination. (case-based argument; [PR]) — [Brain Lang. 30(2):363–366, doi:10.1016/0093-934X(87)90109-X](https://doi.org/10.1016/0093-934X(87)90109-X).
- **Guediche & Fiez 2021** (section 3): Morse short-term item memory predicts comprehension — [doi:10.1044/2021_JSLHR-21-00042](https://doi.org/10.1044/2021_JSLHR-21-00042).
- **Tactile and visual Morse (brief):**
  - Tan et al. 1997: experienced and inexperienced operators received Morse through fingertip motion (about 10 mm displacements), vibrotactile 200 Hz and diotic auditory 200 Hz tones.
    - Equivalent word rate (percent correct × presentation rate) for audition was nearly **twice** vibrotactile, which was about **1.3×** motional.
    - Experienced operators' advantage grew with task complexity. They received sentences at 18 WPM by motion alone; novices could not after 75 h of training.
    - (measured; [PR], abstract) — [Percept. Psychophys. 59(7):1004–1017, doi:10.3758/BF03205516](https://doi.org/10.3758/BF03205516).
  - Heller 1985, embossed Morse versus Braille by touch — [Perception 14(5):563–570, doi:10.1068/p140563](https://doi.org/10.1068/p140563) (title only).
  - Walker & Reed 2018, locational tactile Morse — [IEEE Trans. Haptics 11(1):151–155, doi:10.1109/TOH.2017.2743713](https://doi.org/10.1109/TOH.2017.2743713) (title only).
  - Plaisier et al. 2026: after 45 min of vibrotactile training, retention one week later was 60–100 % across participants, and word recognition improved without word training — [PLOS One 21(12):e0364196, doi:10.1371/journal.pone.0364196](https://doi.org/10.1371/journal.pone.0364196). (measured; [PR], abstract)
  - Lindsley, *Experiments in training radar operators in visual code reception* (OSRD 1945) — [doi:10.1037/e408182004-001](https://doi.org/10.1037/e408182004-001) [TR] (title only).

### Inferences
- The brain treats learned Morse as an alternative orthography feeding the existing phonological and lexical system. This matches the behavioural hierarchy (letters → words → phrases) and the dependence of copy-behind on meaningfulness. For a machine, the analogue is a decoder that hands character hypotheses with uncertainty to a lexical/language layer, instead of committing characters independently.
- Uther et al.'s frequency-specific attention change hints that trained listeners become sensitive to pitch shifts, a cue for stream segregation and for noticing a new station. Its relation to copy in QRM is untested.

### Gaps
- No imaging or EEG study of expert operators copying at speed, in noise, or from irregular fists was found.
- No study directly testing grey-matter *differences* between long-term operators and controls was found. The prompt's description of Schmidt-Wilcke 2010 as an "operator" study appears inaccurate: it is a learning study in novices.

---

## 7. Implications for machine decoding: transferable human strategies, what humans do better or worse, and where claims are anecdotal

### Takeaway
The best-supported human strategies to emulate are:
1. **Delayed, lattice-style commitment** ("copy behind"; the explicit warnings against guessing ahead).
2. **Hierarchical units with language and lexicon context**, used for repair but not allowed to override strong evidence.
3. **Rate-relative, whole-pattern character models**, with inter-character gaps as a segmentation cue (Koch; Farnsworth practice).
4. **Explicit erasures for unheard material**, followed by context-based fill-in.
5. **Stream separation by pitch, speed and sender style.**
6. **Adaptation to the individual fist.**

Humans are demonstrably better than older machines at low SNR, at moderate speeds and with irregular hand timing. They are worse with random or numeric material, multiple simultaneous signals, very slow or unusual character rates, sustained effort and consistency. Most specific numbers about expert human performance in noise are anecdotal or theoretical. A modern decoder could plausibly exceed the ear at the element-detection level (theory), but this has not been demonstrated in a controlled comparison.

### Cited Findings (evidence behind each strategy; details in earlier sections)
- **Delay before commitment**: experts "learn to wait" and copy 1–12 words behind; beginners' guessing causes errors (Bryan & Harter 1899, [doi:10.1037/h0073117](https://doi.org/10.1037/h0073117)); "copying too close" impedes progress above 15 groups/min ([TM 11-459](https://archive.org/stream/Tm11-4591957/Tm11-4591957_djvu.txt)); the "officially" anecdote ([Pierpont](https://wiki.oarc.uk/_media/morse:the_art_and_skill_of_radio_telegraphy-3rd-edition.pdf)). (anecdotal and institutional; consistent)
- **Context helps, but priors can capture**:
  - meaningful text supports a buffer of 40–60+ elements, against 3–4 for disconnected items, and cipher is slower and more error-prone (Bryan & Harter 1897/1899);
  - familiar phrase openings can mislead experts (Bryan & Harter 1899);
  - numbers lack context and need immediate copy (Pierpont).
- **Whole-pattern, rate-relative recognition**:
  - experts fail on slow characters and recover with longer gaps (Koch via Pierpont, n=4);
  - teaching doctrine is sound patterns, no counting ([TM 11-459](https://archive.org/stream/Tm11-4591957/Tm11-4591957_djvu.txt); Allan 1958);
  - easy-first training fosters unitization (Clawson et al. 2001).
- **Perceptual dimensions and neighbours**: temporal length, sound-to-silence ratio and dash-first vs dot-first ([Wish 1967](https://doi.org/10.1177/001872086700900603)); confusions concentrate on single substitutions and dot insertions or deletions (derived Rothkopf analysis, section 2).
- **Pitch and binaural presentation help human listeners** (Montnémery 1992/1995; Washburn 1995). This is relevant to the *display* of a human-in-the-loop or monitoring receiver, not to a machine's internal processing.
- **Erasures and repair**: leave spaces for lost signal and repair afterwards from key words and boundaries (Pierpont). (expert practice)
- **Stream separation**: pitch, timbre, speed and sending style separate stations (Pierpont; Bryan & Harter's tin-on-sounder practice); Skimmer's whole-passband decoding is the machine counterpart ([RBN](https://www.reversebeacon.net/genn.php?a=skimmer)).
- **Fist adaptation**: humans tune to a familiar instrument or sender, and lose the skill without practice (Bryan & Harter 1897); bad fists can cut expert speed by a factor of about 5 (Pierpont, anecdotal). Hagger 1979's 70 % versus 95 % gap shows that early machines lacked this adaptation.
- **Element-level detection**: the ideal matched filter beats the ear model by about 6 dB at threshold for elements shorter than the ear's integration time (**theoretical**, `20-aural_cw_threshold_theory.out.txt`).

### Inferences — design implications, with confidence
1. **Fixed-lag or lattice decoding with an output delay of at least one word** (high confidence that humans benefit; the machine benefit is standard decoding theory). Keep multiple segmentations and character hypotheses alive until word or phrase evidence arrives. Expose a configurable latency, as human experts trade delay for accuracy.
2. **Language and lexicon priors with calibrated weight** (high confidence for plain-language traffic; low for callsigns, numbers and random groups). Model message types separately: QSO text, callsigns, RST and serial numbers, cipher. Let the acoustic likelihood override the prior when it is strong, to avoid human-like "familiar phrase capture". Prefer reporting uncertainty or erasure to hallucinated completions.
3. **Rate-normalized character models and explicit gap modelling** (medium-high confidence). Estimate the sender's unit time and ratios continuously. Model the dot/dash ratio and the intra-character, inter-character and word gaps as separate, sender-specific distributions. Do not assume that slow means easy. Koch's operators show that gap structure carries segmentation information.
4. **Targeted confusion handling** (medium confidence; based on naive-listener data). Give extra soft-decision attention to dot-count ambiguities (S/H/5, B/6, V/4, 4/5), single dot↔dash substitutions in same-length codes, and missed short dots in noise.
5. **Erasure-aware output and two-pass repair** (medium confidence). First pass: emit characters with confidences and erasures. Second pass: context-based repair, mirroring human re-reading.
6. **Per-signal stream tracking** (high confidence that machines can exceed humans here). Track pitch, timing and fist signatures per station, so overlapping stations and QRM can be separated in parallel, which humans cannot do.
7. **Front-end bandwidth**: a machine is not bound to the ear's ERB of about 80–110 Hz. It can use matched or adaptive filtering for the element duration (theoretical gain of several dB for slow speeds; see strands 30/40 for detection limits). The human preference for 500 Hz pitch and NoSπ presentation matters only for the audio monitor.
8. **Evaluation**: measure humans and the decoder on the same material and metric before claiming superiority (section 5).

**Where claims are anecdotal or unverified** (do not use as design constants without measurement):
- the "ear = 50 Hz filter, 18 dB below the noise" figure (an audibility arithmetic, not copy);
- copy at "10 dB below the noise" in unspecified bandwidth;
- 25 → 15 WPM in static and 50 → 10 WPM on bad fists;
- QSO-format anticipation gains;
- the universality of plateaus and the "10 WPM barrier";
- binaural-headphone noise cancellation;
- Skimmer-versus-operator comparisons;
- neural decoders at "−12 dB".

### Gaps
- Strategy-level human evidence is mostly qualitative. Its quantitative transfer to decoder parameters (optimal lag, prior weights, gap models) must come from machine experiments on representative data (strands 40 and 60).
- No study measured how much context (lexicon, QSO format) improves human copy in dB-equivalent terms. The machine-side equivalent is computable (strand 50), but the human benchmark is missing.
- Better methods than those suggested here probably exist (e.g. joint timing–language models, learned end-to-end models). This note identifies human-inspired priors and cues, not optimal algorithms.

### Consolidated bibliography and verification log
Classification codes as defined at the top. "DOI OK" means it resolved in the Crossref API on 2026-12-17. "No DOI" means none is known; none was invented. "Access" gives what was actually read.

**Peer-reviewed journal articles [PR]**
- Allan, M. D. (1958). A pattern recognition method of learning Morse code. *British Journal of Psychology* 49(1):59–64. doi:10.1111/j.2044-8295.1958.tb00639.x — DOI OK; TLDR only.
- Ardila, A. (1987). Aphasia for Morse code: A comment on Wyler and Ray (1986). *Brain and Language* 30(2):363–366. doi:10.1016/0093-934X(87)90109-X — DOI OK; abstract.
- Bryan, W. L., & Harter, N. (1897). Studies in the physiology and psychology of the telegraphic language. *Psychological Review* 4(1):27–53. doi:10.1037/h0073806 — DOI OK; full text (scan).
- Bryan, W. L., & Harter, N. (1899). Studies on the telegraphic language: The acquisition of a hierarchy of habits. *Psychological Review* 6(4):345–375. doi:10.1037/h0073117 — DOI OK; full text (scan). Reprinted in *Readings in General Psychology* (1950) 231–240, doi:10.1037/11352-034 (DOI OK).
- Clawson, D. M., Healy, A. F., Ericsson, K. A., & Bourne, L. E., Jr. (2001). Retention and transfer of Morse code reception skill by novices: Part-whole training. *J. Exp. Psychol.: Applied* 7(2):129–142. doi:10.1037/1076-898X.7.2.129 (also registered as 10.1037//1076-898x.7.2.129) — DOI OK; abstract.
- Fletcher, H. (1940). Auditory patterns. *Reviews of Modern Physics* 12(1):47–65. doi:10.1103/RevModPhys.12.47 — DOI OK; not accessed.
- Glasberg, B. R., & Moore, B. C. J. (1990). Derivation of auditory filter shapes from notched-noise data. *Hearing Research* 47(1–2):103–138. doi:10.1016/0378-5955(90)90170-T — DOI OK; formula only.
- Gold, B. (1959). Machine recognition of hand-sent Morse code. *IRE Trans. Information Theory* 5(1):17–24. doi:10.1109/TIT.1959.1057478 — DOI OK; TLDR only.
- Gray, W. D., & Lindstedt, J. K. (2017; online 2016). Plateaus, dips, and leaps: Where to look for inventions and discoveries during skilled performance. *Cognitive Science* 41(7):1838–1870. doi:10.1111/cogs.12412 — DOI OK; TLDR only.
- Guediche, S., & Fiez, J. A. (2021). Comprehension of Morse code predicted by item recall from short-term memory. *J. Speech, Language, and Hearing Research* 64(9):3465–3475. doi:10.1044/2021_JSLHR-21-00042 — DOI OK; abstract.
- Hawkins, J. E., & Stevens, S. S. (1950). The masking of pure tones and of speech by white noise. *J. Acoust. Soc. Am.* 22(1):6–13. doi:10.1121/1.1906581 — DOI OK; not accessed.
- Heller, M. A. (1985). Tactual perception of embossed Morse code and Braille: The alliance of vision and touch. *Perception* 14(5):563–570. doi:10.1068/p140563 — DOI OK; title only.
- Hirsh, I. J. (1948). The influence of interaural phase on interaural summation and inhibition. *J. Acoust. Soc. Am.* 20(4):536–544. doi:10.1121/1.1906407 — DOI OK; not accessed.
- Junker, F. B., Schlaffke, L., Bellebaum, C., Ghio, M., Brühl, S., Axmacher, N., & Schmidt-Wilcke, T. (2020). Transition from sublexical to lexico-semantic stimulus processing. *Front. Syst. Neurosci.* 14:522384. doi:10.3389/fnsys.2020.522384 — DOI OK; abstract.
- Junker, F. B., Schlaffke, L., Axmacher, N., & Schmidt-Wilcke, T. (2021). Impact of multisensory learning on perceptual and lexical processing of unisensory Morse code. *Brain Research* 1755:147259. doi:10.1016/j.brainres.2020.147259 — DOI OK; title only.
- Junker, F. B., Schmidt-Wilcke, T., Schnitzler, A., & Lange, J. (2023). Temporal dynamics of oscillatory activity during nonlexical language decoding: Evidence from Morse code and magnetoencephalography. *Human Brain Mapping* 44(17):6185–6197. doi:10.1002/hbm.26505 — DOI OK; abstract.
- Junker, F. B., Schlaffke, L., Lange, J., & Schmidt-Wilcke, T. (2024; online 2023). The angular gyrus serves as an interface between the non-lexical reading network and the semantic system. *Brain Structure and Function* 229(3):561–575. doi:10.1007/s00429-023-02624-z — DOI OK; abstract.
- Keller, F. S. (1943). Studies in International Morse Code. I. A new method of teaching code reception. *J. Appl. Psychol.* 27(5):407–415. doi:10.1037/h0055363 — DOI OK; not accessed.
- Keller, F. S., & Taubman, R. E. (1943). Studies in International Morse Code. 2. Errors made in code reception. *J. Appl. Psychol.* 27(6):504–509. doi:10.1037/h0057661 — DOI OK; not accessed.
- Keller, F. S., & Schoenfeld, W. N. (1944). Studies in International Morse Code. III. The efficiency of the code as related to errors made during learning. *J. Appl. Psychol.* 28(3):254–266. doi:10.1037/h0056947 — DOI OK; not accessed.
- Keller, F. S. (1945). Studies in International Morse Code. 4. A note on second-level training in code reception. *J. Appl. Psychol.* 29(2):161–163. doi:10.1037/h0059489 — DOI OK; not accessed.
- Keller, F. S., Christo, I. J., & Schoenfeld, W. N. (1946). Studies in International Morse Code: V. The effect of the "phonetic equivalent." *J. Appl. Psychol.* 30(3):265–270. doi:10.1037/h0062308 — DOI OK; not accessed.
- Keller, F. S. (1953). Stimulus discrimination and Morse code learning. *Trans. N.Y. Acad. Sci.* 15(6 Ser. II):195–203. doi:10.1111/j.2164-0947.1953.tb00351.x — DOI OK; not accessed.
- Keller, F. S. (1958). The phantom plateau. *J. Exp. Anal. Behav.* 1(1):1–13. doi:10.1901/jeab.1958.1-1 — DOI OK; not accessed.
- Kujala, A., Huotilainen, M., Uther, M., Shtyrov, Y., Monto, S., Ilmoniemi, R. J., & Näätänen, R. (2003). Plastic cortical changes induced by learning to communicate with non-speech sounds. *NeuroReport* 14(13):1683–1687. doi:10.1097/00001756-200309150-00005 — DOI OK; abstract.
- Licklider, J. C. R. (1948). The influence of interaural phase relations upon the masking of speech by white noise. *J. Acoust. Soc. Am.* 20(2):150–159. doi:10.1121/1.1906358 — DOI OK; not accessed.
- Mackworth, N. H. (1946). Effects of heat on wireless telegraphy operators hearing and recording Morse messages. *Br. J. Ind. Med.* 3(3):143–158. PMCID PMC1035747 — no DOI recorded; not accessed.
- Maier, J., Hartvig, N. V., Green, A. C., & Stødkilde-Jørgensen, H. (2004). Reading with the ears. *Neuroscience Letters* 364(3):185–188. doi:10.1016/j.neulet.2004.04.040 — DOI OK; abstract.
- Mandai, O., Guerrien, A., Sockeel, P., Dujardin, K., & Leconte, P. (1989). REM sleep modifications following a Morse code learning session in humans. *Physiology & Behavior* 46(4):639–642. doi:10.1016/0031-9384(89)90344-2 — DOI OK; abstract.
- Montnémery, P., Almqvist, B., & Harris, S. (1991). Recognition of telegraphy disturbed by noise at different S/N-ratios and different telegraphy speeds: A comparison to short-tone audiometry. *Scandinavian Audiology* 20(1):33–39. doi:10.3109/01050399109070788 — DOI OK; abstract plus blog figure reading.
- Montnémery, P., Almqvist, B., & Harris, S. (1992). Recognition of telegraphy signs at different listening levels and frequencies. *Scandinavian Audiology* 21(4):255–260. doi:10.3109/01050399209046009 — DOI OK; abstract plus blog figure reading.
- Montnémery, P., & Harris, S. (1995). Effect of dichotic presentation on the recognition of telegraphy signs. *Scandinavian Audiology* 24(1):39–45. doi:10.3109/01050399509042208 — DOI OK; abstract.
- Montnémery, P., Almqvist, B., & Harris, S. (1995). Performance of electronic Morse decoders in decoding telegraphy masked by noise. *Scandinavian Audiology* 24(1):57–62. doi:10.3109/01050399509042211 (Crossref also lists a duplicate record 10.3109/14992029509042211 under *International Journal of Audiology*) — DOI OK; TLDR only.
- Montnémery, P., & Harris, S. (1995). Recognition of telegraphy in hearing-impaired telegraph operators. *Scandinavian Audiology* 24(2):107–115. doi:10.3109/01050399509047523 — DOI OK; abstract.
- Morsh, J. E., & Stannard, A. F. B. (1947–1948). Studies in International Morse Code I–VI. *Canadian Journal of Psychology* 1(1):34–36; 1(2):67–70; 1(3):141–144; 1(4):205–209; 2(1):42–44 (with G. R. Graham); 2(2):62–70. doi:10.1037/h0084024, h0084027, h0084035, h0084043, h0084049, h0084072 — all DOI OK; not accessed.
- Plaisier, M. A., Nien, T.-Y., Noldus, B. Q. L. N., Rennspies, M., Zhang, R., & Kappers, A. M. L. (2026). Retention of the vibrotactile Morse code alphabet. *PLOS One* 21(12):e0364196. doi:10.1371/journal.pone.0364196 — DOI OK; abstract.
- Plomp, R., & Bouman, M. A. (1959). Relation between hearing threshold and duration for tone pulses. *J. Acoust. Soc. Am.* 31(6):749–758. doi:10.1121/1.1907781 — DOI OK; not accessed.
- Rothkopf, E. Z. (1957). A measure of stimulus similarity and errors in some paired-associate learning tasks. *J. Exp. Psychol.* 53(2):94–101. doi:10.1037/h0041867 — DOI OK; abstract snippet plus dataset.
- Schlaffke, L., Rüther, N. N., Heba, S., Haag, L. M., Schultz, T., Rosengarth, K., Tegenthoff, M., Bellebaum, C., & Schmidt-Wilcke, T. (2015). From perceptual to lexico-semantic analysis — cortical plasticity enabling new levels of processing. *Human Brain Mapping* 36(11):4512–4528. doi:10.1002/hbm.22939 — DOI OK; abstract.
- Schlaffke, L., Schweizer, L., Rüther, N. N., Luerding, R., Tegenthoff, M., Bellebaum, C., & Schmidt-Wilcke, T. (2017). Dynamic changes of resting state connectivity related to the acquisition of a lexico-semantic skill. *NeuroImage* 146:429–437. doi:10.1016/j.neuroimage.2016.08.065 — DOI OK; abstract.
- Schlaffke, L., Leemans, A., Schweizer, L. M., Ocklenburg, S., & Schmidt-Wilcke, T. (2017). Learning Morse code alters microstructural properties in the inferior longitudinal fasciculus: A DTI study. *Front. Hum. Neurosci.* 11:383. doi:10.3389/fnhum.2017.00383 — DOI OK; search summary.
- Schmidt-Wilcke, T., Rosengarth, K., Luerding, R., Bogdahn, U., & Greenlee, M. W. (2010). Distinct patterns of functional and structural neuroplasticity associated with learning Morse code. *NeuroImage* 51(3):1234–1241. doi:10.1016/j.neuroimage.2010.03.042 — DOI OK; abstract via search summaries.
- Shepard, R. N. (1962). The analysis of proximities: Multidimensional scaling with an unknown distance function. I. *Psychometrika* 27(2):125–140. doi:10.1007/BF02289630 — DOI OK; not accessed.
- Shepard, R. N. (1963). Analysis of proximities as a technique for the study of information processing in man. *Human Factors* 5(1):33–48. doi:10.1177/001872086300500104 — DOI OK; not accessed.
- Spragg, S. D. S. (1943). The relative difficulty of Morse code alphabet characters learned by the whole method. *J. Exp. Psychol.* 33(2):108–114. doi:10.1037/h0054213 — DOI OK; not accessed.
- Tan, H. Z., Durlach, N. I., Rabinowitz, W. M., Reed, C. M., & Santos, J. R. (1997). Reception of Morse code through motional, vibrotactile, and auditory stimulation. *Perception & Psychophysics* 59(7):1004–1017. doi:10.3758/BF03205516 — DOI OK; abstract.
- Taylor, D. W. (1943). Learning telegraphic code. *Psychological Bulletin* 40(7):461–487. doi:10.1037/h0054172 — DOI OK; not accessed (secondary snippets only).
- Uther, M., Kujala, A., Huotilainen, M., Shtyrov, Y., & Näätänen, R. (2006). Training in Morse code enhances involuntary attentional switching to acoustic frequency: Evidence from ERPs. *Brain Research* 1073–1074:417–424. doi:10.1016/j.brainres.2005.12.047 — DOI OK; abstract.
- Wade, W., Hamid, A., Holder, C., & Henderson, G. (2026). Morse code learning for assistive technology access: engagement, learning time, and cue associations in a large observational study. *Disability and Rehabilitation: Assistive Technology*, online 10 Aug 2026, 1–16. doi:10.1080/17483107.2026.2715256 — DOI OK; abstract.
- Walker, M., & Reed, K. B. (2018). Tactile Morse code using locational stimulus identification. *IEEE Trans. Haptics* 11(1):151–155. doi:10.1109/TOH.2017.2743713 — DOI OK; title only.
- Windle, C. (1955). Variations in sending Morse code. *J. Exp. Psychol.* 50(1):75–80. doi:10.1037/h0041159 — DOI OK; not accessed (sending; strand 10).
- Wish, M. (1967). A model for the perception of Morse code-like signals. *Human Factors* 9(6):529–539. doi:10.1177/001872086700900603 — DOI OK; abstract.
- Wyler, A. R., & Ray, M. W. (1986). Aphasia for Morse code. *Brain and Language* 27(2):195–198. doi:10.1016/0093-934X(86)90014-3 — DOI OK; abstract.

**Theses [TH]**
- Hagger, C. E. (1979). *Some algorithms for the decoding of Morse code.* MPhil thesis, University of Surrey, 113 pp. https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346 — no DOI; record and abstract.
- Koch, L. (1936). *Arbeitspsychologische Untersuchung der Tätigkeit bei der Aufnahme von Morsezeichen, zugleich ein neues Anlernverfahren für Funker.* Dissertation TH Braunschweig; also *Z. f. angewandte Psychologie und Charakterkunde* 50:1–70; J. A. Barth, Leipzig. No DOI; secondary only (Pierpont).
- Washburn, J. M. (1995). *Improving the Morse Intercept Operator's Audio Display.* MS thesis, Air Force Institute of Technology, AFIT/GE/ENG/95D-27; DTIC ADA305780. https://scholar.afit.edu/etd/6206 — no DOI; record and abstract.
- Montnémery, P. (c. 1995). *Signal Detection in Noise, with special reference to telegraphy.* Lund University (per blog comment). No DOI; unverified, not accessed.

**Technical reports and government manuals [TR]**
- Departments of the Army and the Air Force (1957). *TM 11-459 / TO 31-3-16, International Morse Code (Instructions)*, 17 Sept 1957. https://archive.org/stream/Tm11-4591957/Tm11-4591957_djvu.txt — accessed (OCR).
- Keller, F. S. (1945/1946). *The code-voice method of teaching international Morse code* (OSRD; Publ. Bd. No. 12157). PsycEXTRA doi:10.1037/e436822004-001 — DOI OK; not accessed.
- Kessler, J. J., & Maier, M. H. (1973). *An Evaluation of the Army Radio Code Aptitude Test.* DTIC ADA079389. doi:10.21236/ADA079389 — DOI OK; not accessed.
- Lindsley, D. B. (1945/1946). *Experiments in training radar operators in visual code reception* (OSRD; Publ. Bd. No. 18335). PsycEXTRA doi:10.1037/e408182004-001 — DOI OK; not accessed.
- Richards, A. M. (1968). *The Code-Copying Capabilities of Radiomen Under Simulated Atmospheric Noise Conditions.* Naval Submarine Medical Center Report No. 523, 15 May 1968. DTIC AD0672893 — snippet/abstract only.
- Westerman, D., & Ramsey, D. (1990). *Learning Morse Code Characters: A Replication of the Keller Method.* US Army Research Institute Research Note 90-24. DTIC ADA222438 — snippet only.
- US Army Research Institute Research Note 92-66 (review of Morse copy research). DTIC ADA257679 — snippet only; authors not retrieved.
- DTIC ADA051001 (MAUDE-related report), ADA030083 (thesis on automatic Morse translation, hybrid recommendation) and ADA046503 (hand-keyed Morse decoder study) — snippet only; titles and authors not retrieved.
- NSA (declassified 2013). *Mechanization in Support of COMINT, Phase II* — table of contents snippet only.

**Standards [STD]**
- ITU-R Recommendation F.339-8 (02/2013). *Bandwidths, signal-to-noise ratios and fading allowances in HF fixed and land mobile radiocommunication systems.* https://itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.339-8-201302-I!!PDF-E.pdf — accessed (Table 1 and notes).
- ASA/ANSI Acoustical Terminology database, entry 6.25 "critical ratio for masking". https://asastandards.org/terms/critical-ratio-for-masking-fletcher-critical-bandwidth/ — accessed.

**Books [BOOK]**
- Pierpont, W. G., N0HFF. *The Art and Skill of Radio-Telegraphy*, 3rd ed. (web/PDF editions; expert practice and historical compilation, not experiment). https://wiki.oarc.uk/_media/morse:the_art_and_skill_of_radio_telegraphy-3rd-edition.pdf and chapter pages at https://www.qsl.net/ng3p/haminfo/pierpont/ — accessed.
- Maslen, S. (2025). *Learning to Hear: The Auditory Bases of Excellence in Practicing Medicine, Climbing Mountains, Making Music, and Communicating in Morse Code.* Columbia University Press. Ch. 4 doi:10.7312/masl21788-006 — DOI OK; not accessed.

**Trade [TRADE]**
- Siwiak, K., KE4PT, & Pontius, B., N0ADL (Dec 2013). How much "punch" can you get from different modes? *QST* (corrected PDF dated 11 Aug 2014). https://qsl.net/k4fk/presentations/Mode-sensitivity-2013-Dec-QST-Siwiak-Pontius-1.pdf — accessed.
- Campbell, R., KK7B. A binaural I-Q receiver. *QST* (ARRL archive file QS03-99; issue inferred). https://www.arrl.org/files/file/History/History%20of%20QST%20Volume%201%20-%20Technology/QS03-99-Campbell.pdf — snippet only.
- Popular Electronics (July 1974). Break the 10 WPM code barrier. https://rfcafe.com/references/popular-electronics/break-10-wpm-code-barrier-popular-electronics-july-1974.htm — snippet only.
- Taylor, J., K1JT: WSJT article (*QST*, June 2002), JT65 column (2005) and SimJT user guide — snippet only; primary files unreachable.

**Web, forum and software [WEB/SW]**
- Holm, S., LA3ZA (2013). Studies on Morse code recognition (blog summary of the Montnémery papers). https://la3za.blogspot.com/2013/10/studies-on-morse-code-recognition.html — accessed.
- Reverse Beacon Network, CW Skimmer page. https://www.reversebeacon.net/genn.php?a=skimmer — snippet (user comment).
- Top Band mailing list post. https://mail-archive.com/topband@contesting.com/msg21479.html — snippet.
- FlexRadio community post. https://community.flexradio.com/discussion/comment/17752421/ — snippet.
- bpsk31 Google Group thread. https://groups.google.com/g/bpsk31/c/Uj6s9niDy30 — snippet.
- morse-ml decoder FAQ. https://morse-ml.netlify.app/faq — snippet; vendor claim.
- smacof R package, Morse confusion datasets `morse`/`morse2` (Rothkopf 1957) and documentation. https://raw.githubusercontent.com/cran/smacof/master/man/morse.Rd — accessed; data file used by the derived analysis.
- Groenen, P. J. F., & Borg, I. *Modern Multidimensional Scaling* dataset page, chapter 10 (Morse code confusions, stimulus properties). https://personal.eur.nl/groenen/mmds/datasets/chapter%2010/ — accessed.
- VoteView teaching page on Shepard's two-dimensional Morse configuration. https://new.legacy.voteview.com/ideal_point_morse_code_two_dimensions.htm — accessed (image only).

**Searched for and not found, or not accessible** (negative results):
- Seibel's Morse work: not found.
- HumRRO Morse reports: not found.
- Confusion matrices for noisy, faded or hand-sent signals, or for trained operators: not found.
- Controlled timing-distortion ("sloppy fist") reception experiments: not found.
- Human copy under Rayleigh fading or QSB: not found.
- QRM selection as a function of frequency separation: not found.
- Measured copy-behind spans: not found.
- QSO-format anticipation measurements: not found.
- RBN/Skimmer-versus-operator controlled study: not found.
- Peer-reviewed human-versus-neural-decoder comparison: not found.
- Imaging of expert operators in noise: not found.
- Measured human-versus-ideal efficiency for short tones: not retrieved.
- Blocked or dead sources: DTIC (403), PMC and Europe PMC (verification walls and a 500 error), Wiley PDFs (blocked), Long Island CW Club research PDFs (404 after relocation), and K1JT document mirrors (404).
- The session's web-search quota was exhausted before follow-up searches could be run, so the "not found" items above are limits of this search, not evidence that the literature is absent.

# Automatic Morse code recognition (machine CW decoding), 1950s to 2026: algorithms, reported performance and limitations

Research notes, topic 40 of the Morse-decoder research set. Compiled 2026-12-17 by
an automated research agent (Claude Opus 5.5) for later work on a native C++ CW
decoder. These notes are durable research material. They do not establish that
any method here is the best available, and better methods may exist.

**Conventions.**
- Every number carries a status label:
  - **[measured]**: an experiment on real or recorded signals.
  - **[simulated]**: the author's own synthetic signals and channel.
  - **[claimed]**: an assertion without a described method.
  - **[derived]**: my arithmetic on published numbers.
  - **[theoretical]**: a model calculation.
  - **[modelled]**: the author's analytic model.
- Each source carries a class tag:
  - **[J]** peer-reviewed journal.
  - **[C]** conference paper.
  - **[Th]** thesis or dissertation.
  - **[TR]** technical report.
  - **[TM]** trade magazine.
  - **[SW]** software documentation or source code.
  - **[B]** hobbyist blog or forum.
  - **[P]** preprint.
  - **[Comp]** competition or dataset page.
- "Accessed" means I read the full text or the relevant pages. "Abstract only" and "not accessed" are stated explicitly.
- SNR values are only comparable when the reference bandwidth and the power definition are known; many sources state neither. Conversions are in `../calculations/40-morse_decoding_theory.out.txt`, section 5.
- All DOIs below were checked against the doi.org handle API (`https://doi.org/api/handles/<DOI>`) on 2026-12-17 and resolved, unless marked otherwise. Most were obtained from Crossref or OpenAlex queries, never constructed by hand.
- Access limits. DTIC (apps.dtic.mil) returned HTTP 403 to every request, and CORE returned a Cloudflare challenge. The web-search budget ran out late in the work, so the searches planned for patents, CwGet, MRP40, MultiPSK and radio-built-in decoders were not run (see the final Gaps section).

## Early academic and government work (1950s to early 1980s)

### Takeaway
Machine transcription of hand-sent Morse started at MIT Lincoln Laboratory: Gold's MAUDE, built by 1958 and published in 1959. It was followed by work on computer transcription (Blair 1959) and dictionary or context error correction (McElwain & Evens 1962). From the late 1960s to 1977 a US Navy-funded line of work at the Naval Postgraduate School (NPS) produced the most rigorous early result.

That result is E. L. Bell's 1977 dissertation. It casts joint demodulation, element segmentation, speed tracking and decoding as Bayesian state estimation on a trellis of Kalman filters. It derives information-theoretic lower bounds and compares the decoder against MAUDE, Howe's quasi-Bayes decoder and human operators.

All the early evidence is small-sample: about 100 to 200 letters per condition, plus a few 50-second field recordings. The authors themselves describe hand-keyed Morse transcription as unsolved, apart from random-letter text under laboratory conditions.

### Cited Findings

**Gold / MAUDE (MIT Lincoln Laboratory)**
- Gold described MAUDE (Morse AUtomatic DEcoder) in *IRE Trans. Information Theory* 5(1):17-24, March 1959 [J]. It was a transistorised special-purpose digital computer that decoded hand-sent Morse and printed on a teletypewriter. Only the bibliographic record and secondary descriptions were accessed, not the full text. — [IEEE record via DOI 10.1109/tit.1959.1057478](https://doi.org/10.1109/tit.1959.1057478); [dblp IT-5 index](https://dblp1.uni-trier.de/db/journals/tit/tit5.html)
- Selfridge & Neisser (1960) attribute the MAUDE program to a Lincoln Laboratory group directed by Gold. Gold's National Academy biography dates the work to 1958. These come from search-result excerpts; the full texts were not read. — [Selfridge & Neisser, Sci. Am. 203(2):60-68, DOI 10.1038/scientificamerican0860-60](https://doi.org/10.1038/scientificamerican0860-60); [aitopics copy](https://aitopics.org/download/aiclassics:3D5C1897); [NAP biography of Bernard Gold](https://www.nap.edu/read/11912/chapter/25)
- MAUDE's algorithm was re-implemented by Howe (1976) and scored on simulated hand-keyed mark/space files at high SNR. Error rates were 20% (file S1: moderate jitter, σ/mean 0.2, 15 WPM), 12% (S2: abrupt speed changes among 10, 15 and 20 WPM, σ/mean 0.15) and 14% (S3: gradual speed change from 10 to 20 WPM). Bell (1977) reports these figures in Table XIX, citing Howe. Howe's quasi-Bayes decoder scored 8%, 5% and 6% on the same files, and Bell's tree decoder 11%, 4% and 5% [simulated]. — [Bell 1977, NPS Calhoun](https://hdl.handle.net/10945/26668)

**Blair (1959)**
- Charles R. Blair, "On Computer Transcription of Manual Morse," *Journal of the ACM* 6(3):429-442, 1959 [J]. A 1958 ACM national-meeting preprint has the same title. Not accessed. Althoff (1973) cites it as v.5 no.3 pp. 433-434, which conflicts with Crossref; the Crossref data is used here. — [DOI 10.1145/320986.320997](https://doi.org/10.1145/320986.320997); [preprint DOI 10.1145/610972.610974](https://doi.org/10.1145/610972.610974); [Althoff 1973 bibliography](https://calhoun.nps.edu/entities/publication/7329edfb-2e86-40e8-b033-182b5ec68f7b)

**McElwain & Evens (1962), the "degarbler"**
- Constance K. McElwain and Martha B. Evens, "The degarbler—A program for correcting machine-read Morse code," *Information and Control* 5(4):368-384, 1962 [J]. The full text was not accessed. The research brief describes its use of a dictionary, but I could not verify the algorithm or its results. — [DOI 10.1016/s0019-9958(62)90657-5](https://doi.org/10.1016/s0019-9958(62)90657-5)
- A related item: Findler, "Machine Learning from Noisy Information," *Nature* 204:103, 1964 [J]. A search excerpt says it cites Evens et al., MIT Lincoln Lab Report 54G-0022 (1960). Content not accessed. — [DOI 10.1038/204103a0](https://doi.org/10.1038/204103a0)

**NPS line of work (US Navy signals-intercept motivation)**
- **Powers (1968), MS thesis [Th].** A micrologic Morse-to-teletype converter design for continuous monitoring. Its stated input range is 300-3000 Hz audio at 10-100 WPM, but it was not fully implemented, so these are design targets [claimed]. — [Calhoun record](https://calhoun.nps.edu/entities/publication/f10f5c33-dcbe-418b-ad72-86b8b6a2f7e2)
- **Althoff (1973), MS thesis [Th].** An approximately US$100 IC decoder built from a tone decoder, mark and space duration counters, and dot/dash and space decision logic with automatic recalibration. Limitations he reported:
  - A limited speed-tracking range, with several characters lost after an abrupt speed change.
  - It cannot separate two signals in the tone-decoder passband.
  - It needs retuning if the transmitter drifts.
  - It is suggested mainly for routine or machine-sent traffic [measured, qualitative].
  — [Calhoun record](https://calhoun.nps.edu/entities/publication/7329edfb-2e86-40e8-b033-182b5ec68f7b)
- **Bell (1975), Engineer's thesis [Th].** The baseband keying is modelled as a modified random telegraph wave and processed in stages:
  1. A discrete Kalman filter, then a linear (fixed-interval) smoother.
  2. A Viterbi decoder over a first-order Markov model of the code symbols.
  3. A pre-detection Kalman filter.

  Decoding of the processed output was done by hand, with marks at or below 2T read as dots and spaces split at 2T and 4T. About 200 letters per condition. Test text was random letters and "AR" sequences from a Pickering KB-1 keyboard (perfect code), plus a sloppy-code set. — [Calhoun record](https://hdl.handle.net/10945/21000)
  - Kalman filtering cut letter error by at least 50% when the unprocessed error was about 60% or less. Smoothing gave about 30% more, a 65% total reduction [measured on synthetic-noise lab signals].
  - Viterbi decoding helped only when the input error rate was about 10% or less [measured].
  - With a 100 Hz bandpass, the pre-detection Kalman filter gave about 10% letter error at -14 dB SNR in 2 kHz [measured, small sample]. The author raised some table entries subjectively because of the small sample.
  - The Calhoun abstract metadata says 3 kHz where the thesis text says 2 kHz; the thesis text is used here.
  - The processor did better on sloppy code than on perfect code, because its statistics were designed for sloppy code [measured].
- **Pickering 230-D (commercial, 1970s), evaluated by Bell (1975), Appendix C.** It has a coherent-detection front end of about 180 Hz centred at 875 Hz. On perfect keyboard code with about 100 letters per cell, Table XVI reads:
  - 25 WPM through a 100 Hz filter: 4% letter error at -4.4 dB, 5% at -6.4 dB, 22% at -8.9 dB and 61% at -10.5 dB, all SNR in 2 kHz.
  - 30 WPM: 15% at -6.4 dB.
  - 35 WPM: 21% at -8.9 dB.

  Bell's summary is about 10% error at roughly -6 dB/2 kHz or better [measured; OCR-parsed table]. — [Bell 1975](https://hdl.handle.net/10945/21000)
- **Human operators in Bell (1975), Table II.** Two amateur operators copied random letters from the KB-1 keyboard in added noise.
  - At 25 WPM: 6% and 5% letter error at -13 dB in 2 kHz (+2 dB in the 62.5 Hz "signal bandwidth"); 2% and 1% at -10 dB; about 1% at -7 dB [measured; 2 subjects; OCR-parsed].
  - The 35 WPM sub-table is OCR-garbled, roughly 11-15% at -13 dB.
  - The operators found -13 dB difficult and fatiguing. Bell concludes that a good operator copies reasonably well down to -13 dB in 2 kHz.
  - In Table XV he projects that pre-detection filtering plus Kalman and Viterbi processing could approach a good operator [projected/claimed]. — [Bell 1975](https://hdl.handle.net/10945/21000)
- **Hickey (1976), MS thesis [Th].** Modified the Pickering 230-D with an improved speed tracker and a shift-register "digital delay". The delay lets element decisions use past, present and following elements, converting a per-element ("MICRO") algorithm into a combined per-character ("MICRO/MACRO") one.
  - At slow speed, the unmodified 230-D failed to decode twelve characters, mostly all-dash or dash-heavy, and needed several repetitions to start on others.
  - After the modifications, six characters still failed and the rest decoded immediately [measured on test tapes].
  - Hickey concludes that mark/space history alone is insufficient, and that most decoding algorithms leave much to be desired. — [Calhoun record](https://calhoun.nps.edu/entities/publication/00bb69ba-5b2b-4f2e-afe9-ecde5a17c230)
- **Bell (1977), PhD dissertation [Th]** (NPS, adviser S. Jauregui). Accessed via the Calhoun OCR text. — [Calhoun](https://hdl.handle.net/10945/26668)
  - **Model.** The hand-keyed Morse (HKM) signal is a memory-conditioned probabilistic mapping of a conditional Markov process. The hidden state holds keystate (mark/space), element type (dot, dash, element space, character space, word space, pause), speed state, and optionally the text letter. The observations are the envelope of a fading carrier in Gaussian noise.
  - **Estimator.** The exact Bayesian estimator is a denumerable but exponentially growing bank of Kalman filters on a trellis, so it is unrealisable. The suboptimal "tree decoder" keeps the most probable paths until their cumulative posterior reaches P (0.9 was used), with a decode delay of 200 samples (1 s). On average it saved about 8-16 paths [simulated].
  - **Model complexity.** For keyboard-sent (KAM) signals at 50 WPM and 7 dB SNR in 100 Hz, Table XV gives about 36% letter error with a first-order symbol Markov model, 30% with second-order and 16% with an independent-letter model. At 20 WPM and 4 dB the figures are 12%, 9% and 6% [simulated; OCR-parsed].
  - **Simulated hand-keying.** The source was a truncated-Gaussian duration model with element error probabilities of 0.00143, 0.0149 and 0.0403, i.e. GOOD, FAIR and POOR senders with 1%, 10% and 25% sending letter-error rates. Table XVI (OCR-parsed):

    | Sender | 9 dB (30 / 20 WPM) | 6 dB (30 / 20) | 4 dB (30 / 20) | 3 dB (20 WPM) |
    |---|---|---|---|---|
    | GOOD | 3% / 1% | 5% / 4% | 36% / 6% | 31% |
    | FAIR | 5% / 4% | 7% / 6% | 42% / 8% | 34% |
    | POOR | 12% / 11% | 13% / 13% | 46% / 14% | 38% |

    SNR is in 100 Hz. Each cell is roughly 200 letters, giving 90% confidence intervals of about ±4-6 points [simulated].
  - **Speed changes.** Abrupt speed changes every tenth letter added a few percent of errors (Table XVII) [simulated].
  - **Field tests.** Five keyboard-sent (KAM) cuts of about 50 s each scored 1%, 2%, 1%, 10% and 8% letter error at 16-20 dB SNR in 100 Hz. Four hand-keyed (HKM) cuts scored 4%, 3%, 15% and 8% at 16-20 dB [measured; tiny sample]. The bad cuts were blamed on:
    - Noise bursts accepted as faded marks.
    - A weaker Morse interferer decoded during the wanted signal's spaces under receiver AGC.
    - One leg of an FSK teletype signal.
  - **Cost and stability.** One minute of data took about 20 minutes on a PDP-10. The estimator ran for about 90 hours (about 21,000 characters) without divergence [measured].
  - **Author's conclusions.**
    - For random letters the tree decoder approaches a human operator.
    - A local-symbol decoder cannot correct demodulation errors.
    - Context (linguistic, format) is needed for non-random text.
    - The problem parallels automatic speech recognition, an analogy he draws explicitly and backs with citations to Jelinek, Bahl and Mercer.
- **Bell's (1977) human-operator references.** Watt et al. (1958) reported LF field-link copy of five-letter groups, and Bell cites a Lane (1975) Army report for speed adjustment factors. Bell notes that lab human performance was about 2-3 dB better than field-link performance at equal error rates [cited]. — [Watt et al., Proc. IRE 46(12):1914-1923, DOI 10.1109/jrproc.1958.286810](https://doi.org/10.1109/jrproc.1958.286810); [Bell 1977](https://hdl.handle.net/10945/26668)
- **Guenther (1973), AFIT MS thesis [Th]**, "Machine Recognition of Hand-Sent Morse Code Using the PDP-12 Computer" (GE/EE/73A-9, DTIC AD0786492). It analysed hand-sent data, compared several recognition algorithms and built a real-time PDP-12 program. A secondary DTIC report (ADA051001) credits it with improving performance by considering mark/space sequences, and with quasi-Bayes estimation of time-varying parameters. The full text was blocked (DTIC 403); these details come from search-result excerpts. — [DTIC AD0786492 (403)](https://apps.dtic.mil/sti/tr/pdf/AD0786492.pdf)
- **Hagger (1979), University of Surrey MPhil [Th]**, "Some algorithms for the decoding of morse code." It covers estimation of mark/space parameters, merging of short marks and spaces, step-change detection and discrimination of key type. Compared against a human operator's copy, transcription quality was about 70% for manual Morse and 95% or better for automatic Morse [measured, per abstract; full text not accessed]. — [Surrey Open Research](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)
- **Other early items identified, not accessed:**
  - Gonzales & Vogler, "Automatic Radio Telegraph Translator and Transcriber," *Ham Radio*, Nov. 1971, pp. 8-19 [TM].
  - Petit, R. C., an article cited (OCR-garbled) by Hickey as "Morse-a-Verter," *QST* v.55, January 1971, pp. 30-35 [TM; citation unverified].
  - Pickering Radio Co., technical manual for its 3- International Morse Decoders, 1973 [SW/manual].
  - Meisel et al., "Morse Laboratory Data Analysis Report," Technology Services Corp., 1976 [TR].
  - Howe, D., *Decision-Directed Modified Quasi-Bayes Estimation and Tracking of the Nonstationary Stochastic Parameters of a Communication Signal*, PhD dissertation, Catholic University of America, 1976 [Th].

  — [Hickey 1976 references](https://calhoun.nps.edu/entities/publication/00bb69ba-5b2b-4f2e-afe9-ecde5a17c230); [Bell 1977 references](https://hdl.handle.net/10945/26668)

### Inferences
- The early literature already shows the three structural difficulties that recur through 2026:
  - Local (per-element) decisions cannot recover from a single boundary error (Bell 1977; Hickey 1976).
  - Speed and operator variability must be tracked jointly with segmentation.
  - Real channels add impulsive noise, co-channel Morse and AGC effects, which simulations omitted.
- Bell's framework is a hybrid HMM / switching-Kalman model with beam pruning, decided with fixed delay. It is conceptually what later speech recognisers did with WFSTs and beam search.
- The original application was **signals intelligence** (operator manpower reduction). This explains the DTIC/NPS provenance and the emphasis on low SNR and random five-letter groups rather than amateur QSO text.
- [derived] Converting SNRs to a common 2 kHz reference, Bell's (1975) amateur operators at 25 WPM got 5-8% errors at -13 dB. The Pickering 230-D needed about -6 dB for about 5% (with a 100 Hz filter). The commercial decoder of the period was therefore about 6-7 dB worse than these two operators on perfect machine-keyed code. This is a cross-condition comparison with small samples.

### Gaps
- Not accessed:
  - Gold (1959) full text: MAUDE's decision rules and reported accuracy.
  - Blair (1959).
  - McElwain & Evens (1962): dictionary method and results.
  - Guenther (1973), DTIC 403.
  - Howe (1976): not found online.
  - Meisel (1976).
  - DTIC ADA051001 and ADA030083: both 403; their titles and authors remain unknown.
  - Callway (1981), McMaster MEng: library access denied; its topic is only inferred from search snippets, which mention a "Morse-A-Letter".
- Freedman: I found no Morse-recognition work by an author named Freedman in Crossref, OpenAlex or the web searches run. The name in the brief may be mistaken, or the work may be a classified or unindexed report.
- NSA or other classified work: none publicly found beyond the NPS/DTIC material.

## Bayesian and probabilistic decoders: Bell's descendants, CW Skimmer, HMM/Viterbi, Kalman/PLL, particle filters

### Takeaway
Bell's 1977 formulation is the only fully published joint Bayesian model of Morse I found that combines keystate, element, speed, (optionally) letter, fading and noise. Its public descendants are:
- **Mauri Niininen (AG1LE)'s fldigi experiments (2012-2014).** A port of Bell's approach plus SOM and matched-filter options. Documented only on his blog, mostly qualitatively, and not present in the fldigi GitHub mirror's source tree.
- **Alex Shovkoplyas (VE3NEA)'s CW Skimmer (and Morse Expert).** The developer states only that it is Bayesian and multichannel; no algorithm paper exists.

Later explicit HMM work, such as Wang et al. 2018 GMM-HMM/DNN-HMM, borrows speech-recognition toolkits and was evaluated only on synthetic data. I found no published particle-filter Morse decoder.

### Cited Findings
- **AG1LE's identity.** The fldigi `cw.cxx` header credits "Mauri Niininen, AG1LE" alongside Dave Freese, W1HKJ, and the 2014 multichannel `view_cw.cxx` is also credited to Niininen. — [fldigi GitHub mirror, cw.cxx](https://github.com/w1hkj/fldigi/blob/master/src/cw_rtty/cw.cxx); [view_cw.cxx](https://github.com/w1hkj/fldigi/blob/master/src/cw_rtty/view_cw.cxx) [SW]
- **AG1LE 2013 (Jan), "Towards Bayesian Morse decoder" [B].**
  - He records the advice of CW Skimmer's author to treat every stage in a Bayesian framework: compute probabilities instead of hard decisions and propagate them to later stages, up to word recognition.
  - He prototyped histogram-based P(dit|duration) and P(dah|duration) with a codebook match.
  - No quantitative results. Letter-frequency priors and a callsign/jargon word classifier were planned but not implemented.
  — [AG1LE blog 2013-01](https://ag1le.blogspot.com/2013/01/towards-bayesian-morse-decoder.html)
- **AG1LE 2013-2014, "New Morse Decoder" parts 1-6 [B].** The decoder is based on Bell's 1977 thesis.
  - Part 1: CER versus SNR from -10 to +20 dB in 2 kHz on 200 random five-character words. CER fell sharply above about 6 dB, with an unexplained base error of about 3% [simulated; values only in a figure].
  - Part 3 [measured, qualitative]:
    - The speed estimator was hypersensitive to audio level: a 0.06% amplitude change flipped it from failing to working.
    - The estimate swung between 13 and 48 WPM before settling near 38 WPM on a 40 WPM signal.
    - Alpha testers reported crashes.
  - Part 4: a Bayesian-versus-legacy comparison on a contest recording found errors in both, without error rates.
  - Parts 5-6 (2014): multichannel automatic detection of signals in the audio band, with qualitative results only.
  — [part 1](https://ag1le.blogspot.com/2013/09/new-morse-decoder-part-1.html); [part 3](https://ag1le.blogspot.com/2013/12/new-morse-decoder-part-3.html); [label index](https://ag1le.blogspot.com/search/label/Morse%20decoder)
- **Status in fldigi.** The w1hkj/fldigi GitHub mirror (last commit 2022-06-23, v4.1.23) has no Bayesian decoder source. CW receive is `cw.cxx` (legacy decoder plus a SOM option) and `view_cw.cxx` (multichannel viewer, up to 30 channels, same legacy logic). I did not inspect the authoritative SourceForge repository (4.2.x). — [GitHub tree API listing, fetched 2026-12-17](https://api.github.com/repos/w1hkj/fldigi/git/trees/master?recursive=1) [SW]
- **CW Skimmer (VE3NEA, Afreet Software).** The product page says it uses a high-sensitivity decoding algorithm built on Bayesian statistical methods and decodes all signals in the passband simultaneously. It claims up to 700 parallel signals on a 3 GHz Pentium 4 with a wideband receiver, and that callsigns are extracted from decoded text [claimed; no accuracy figures, no algorithm description]. — [dxatlas.com CW Skimmer](https://www.dxatlas.com/CwSkimmer/) [SW]
- **Reverse Beacon Network (RBN) use of Skimmer** [SW/documentation]:
  - Each decoder covers about 50 Hz and keeps a 256-character rolling text window.
  - A spot needs a keyword (CQ, TEST and similar) plus 2, 3 or 4 repetitions of the callsign, depending on whether its three-character pattern is common, listed or unlisted in a semi-annual pattern file.
  - Half-spaces around a callsign can merge characters into it, for example "CWT" producing false TK or TW prefixes.

  This is lexicon-style validation of decoded text, not a property of the demodulator. — [RBN "How to get spotted"](https://www.reversebeacon.net/pages/How+to+get+spotted+by+the+RBN+44)
- **Morse Expert (Android, VE3NEA).**
  - States that it uses the same algorithms as CW Skimmer; 12-45 WPM, 300-1100 Hz, automatic switching among passband signals [claimed].
  - In beta discussions the developer said full-text decoding needed changes from callsign extraction, and that the word segmentation, tuned for callsign extraction, was too aggressive for normal text. The beta discussion was seen via a search excerpt only.
  - Acoustic echo through the phone microphone can make decoding impossible [claimed].
  — [Morse Expert page](https://ve3nea.github.io/MorseExpert); [beta group](https://groups.google.com/g/morse-expert-for-android/c/nurpTtR88og)
- **Hamfist (Raspberry Pi Pico, Jon Dawson).** Per-bin adaptive noise floor with hysteresis; histogram peak-finding for dot/dash and gap Gaussians; beam search in log-probability with early pruning of invalid prefixes; dictionary and CW-abbreviation bonuses; a single-edit autocorrect pass; six parallel channels. No numbers are reported. The author says it compares favourably with other decoders but does not yet match a skilled human [claimed]. — [101 Things: Hamfist](https://101-things.readthedocs.io/en/latest/ham_fist.html) [B/SW]
- **Explicit HMM (speech toolkit style), Wang, Zhao, Ma & Xiong 2018 [C].**
  - Features were MFCC versus a "linear filter-bank cepstrum". Models were GMM-HMM (mono- and triphone) and DNN-HMM.
  - Data: 2,020 software-generated files, trained at 8 dB, tested on 80 files at 8 dB and 80 at -3 dB. SNR definition not given.
  - Word error rates [simulated]:

    | Model | 8 dB | -3 dB |
    |---|---|---|
    | Monophone GMM-HMM | 12% | 22% |
    | Triphone GMM-HMM | 3.4% | 26% |
    | DNN-HMM | 1.1% | 18% |

  - Labelling by dot/dash units gave over 100% WER from insertions, so units were changed to words.
  — [Wang et al. 2018, DOI 10.2991/mecae-18.2018.46](https://doi.org/10.2991/mecae-18.2018.46)
- **Kalman and PLL tracking.**
  - Bell (1975, 1977) used Kalman filtering on the envelope and in a switched-Kalman trellis. — [Bell 1975](https://hdl.handle.net/10945/21000)
  - The 1980s CWR-600 had a PLL input filter that rejected equal-amplitude interferers a few tens of Hz away, but fading of the wanted signal relative to the interferer tripped it [measured, qualitative, reviewer]. — [Ham Radio Today, Jan 1983, p. 8](https://worldradiohistory.com/UK/Ham-Radio-Today/80s/HRT-1983-01-Page-0008.pdf) [TM]
  - Li, Zhou, Liu & Li (2012), "Robust Tracking Time-Varying High-Frequency CW Telegraph Signal," *Applied Mechanics and Materials* 155-156:435-439 [C]. Identified only. — [DOI 10.4028/www.scientific.net/amm.155-156.435](https://doi.org/10.4028/www.scientific.net/amm.155-156.435)

### Inferences
- The public evidence base for Bayesian Morse decoding rests on Bell's 1977 simulations and a handful of field cuts. AG1LE's ports were never quantitatively evaluated in public. CW Skimmer's performance is known only through RBN-level callsign statistics (next sections), not character error rates.
- CW Skimmer is optimised for callsign extraction in contests. It has strong priors from repeated CQs, pattern files and keyer-sent timing. That differs from free-text copy of sloppy hand keying.
- The current fldigi decoder (mirror v4.1.23) is essentially a deterministic two-threshold envelope detector. It has hysteresis, a noise-spike rejector, a moving-average speed tracker on dot-dash pairs, and fixed 2-dot and 4-dot decision boundaries; see the software section.

### Gaps
- No description of CW Skimmer's model was found: state space, speed tracking, language model, or how it scores and segments.
- No particle-filter, sequential-Monte-Carlo or interacting-multiple-model Morse decoder was found. Only one targeted HMM search and the OpenAlex and arXiv queries were run, so absence is not proven.
- No public CER-versus-SNR measurements of CW Skimmer, Morse Expert or AG1LE's Bayesian decoder on hand-sent signals.

## Adaptive, fuzzy and neural decoders from assistive technology (Luo, Yang and colleagues)

### Takeaway
From 1996 to 2007, groups led by Ching-Hsing Luo (National Cheng Kung University) and Cheng-Hong Yang (National Kaohsiung University of Applied Sciences) published many algorithms for **single-switch Morse typing by people with motor disabilities**. The methods include LMS speed prediction, LMS plus character matching, adaptive variable-ratio thresholds, back-propagation and expert-gating networks, fuzzy rules, LVQ, SVMs and fuzzy SVMs.

The input is clean switch timing, with no RF noise, detection or co-channel signals. The problem is purely **highly unstable timing**, more extreme than most radio fists. Reported recognition rates are roughly 75-97% for impaired users, depending on user and method, against about 99% for skilled typists.

### Cited Findings
- **Shih & Luo 1997 [J].** An earlier LMS method required speed variation within 0.67-2× the current speed and fell to about 20% recognition for beginners or heavily disabled users. Combining LMS with character-by-character matching raised average recognition to 75% or more on simulated and real data [measured]. — [Int. J. Med. Inform. 44(3):193-202, DOI 10.1016/s1386-5056(97)00020-8](https://doi.org/10.1016/s1386-5056(97)00020-8)
- **Hsieh, Luo & Mao 2000 [J].** "Adaptive variable-ratio threshold prediction" (AVRTP). Two LMS predictors track the dot interval and the dot-dash difference, and a variable-ratio threshold separates dots and dashes and character spaces. It outperformed the earlier adaptive unstable-speed prediction and LMS-and-matching methods in simulation and a preliminary clinical evaluation [measured; numbers not in the abstract]. — [IEEE Trans. Rehabil. Eng. 8(3):405-413, DOI 10.1109/86.867882](https://doi.org/10.1109/86.867882)
- **Luo & Fuh 2001 [J].** A back-propagation network on an unstable time series gave 93.2% average recognition for a teenager with cerebral palsy and 97.2% for a 40-year-old amputee typing with a prosthesis, against 99.2% for a skilled expert [measured; small N]. — [J. Med. Eng. Technol. 25(3):118-123, DOI 10.1080/03091900110052441](https://doi.org/10.1080/03091900110052441)
- **Further variants (abstracts claim better rates than prior methods, mostly without numbers in the abstract):**
  - **Yang 1998:** variable-degree variable-step-size (VDVSS) LMS. Biomed. Mater. Eng. 8(5-6):343-352; PMID 10081597.
  - **Yang 2000:** LMS with space, tone, adaptive and character modules. — [Med. Eng. Phys. 22(1):59-66, DOI 10.1016/s1350-4533(00)00005-9](https://doi.org/10.1016/s1350-4533(00)00005-9)
  - **Yang, Luo, Jeang & Jon 2000.** — [Math. Comput. Simul. 54(1-3):23-32, DOI 10.1016/s0378-4754(00)00180-4](https://doi.org/10.1016/s0378-4754(00)00180-4)
  - **Yang, Yang, Chuang & Truong 2001:** LMS plus neural network. — [Proc. IMechE H 215(3):325-331, DOI 10.1243/0954411011535920](https://doi.org/10.1243/0954411011535920)
  - **Wu & Luo 2002:** two fuzzy algorithms on a single-chip microprocessor, motivated by the LMS computation cost and the neural network's pre-training requirement. — [J. Med. Eng. Technol. 26(5):202-207, DOI 10.1080/03091900210156904](https://doi.org/10.1080/03091900210156904)
  - **Fuh & Luo 2002:** expert-gating network. — [Biomed. Eng. Appl. Basis Commun., DOI 10.4015/s1016237202000036](https://doi.org/10.4015/s1016237202000036)
  - **Yang, Chin & Hsieh 2003/04:** SVM. — [APBME, DOI 10.1109/apbme.2003.1302663](https://doi.org/10.1109/apbme.2003.1302663)
  - **Yang, Jin & Chuang 2006:** fuzzy SVM plus VDVSS-LMS. — [Med. Eng. Phys. 28(9):925-931, DOI 10.1016/j.medengphy.2005.12.007](https://doi.org/10.1016/j.medengphy.2005.12.007)
  - **Yang 2006:** SVM. — [IEICE Trans. Fundamentals E89-A(7):1995, DOI 10.1093/ietfec/e89-a.7.1995](https://doi.org/10.1093/ietfec/e89-a.7.1995)
  - **Yang et al. 2007:** Mandarin Morse with fuzzy SVM. — [J. Inf. Sci. Eng. 23(5), DOI 10.6688/jise.2007.23.5.20](https://doi.org/10.6688/jise.2007.23.5.20)
  - **Luo & Fuh 2001:** online neural recognition. — [IEEE EMBS 2001, DOI 10.1109/iembs.2001.1019028](https://doi.org/10.1109/iembs.2001.1019028)
  - **Yang et al. 2005:** Mandarin Morse. — [BME Appl. Basis Commun., DOI 10.4015/s1016237205000408](https://doi.org/10.4015/s1016237205000408)
  - All sources via PubMed and OpenAlex abstracts. [J/C]
- **LVQ for Morse recognition.** C.-H. Yang, *IEICE Trans. Fundamentals*, 2001. Identified via OpenAlex, no DOI found. — [OpenAlex search listing](https://api.openalex.org/works?search=Morse%20code%20recognition)
- **Application study.** Yang, Chuang, Yang & Luo 2003: three disabled participants used a Morse-switch wireless environmental control system after two months' practice [measured; N=3]. — [IEEE TNSRE 11(4):463-469, DOI 10.1109/TNSRE.2003.819905](https://doi.org/10.1109/TNSRE.2003.819905)

### Inferences
- These methods target **within-operator non-stationarity**: drifting unit time and drifting dash/dot and gap ratios. Their core devices are worth considering for hand-keyed radio Morse, alongside or inside a probabilistic decoder:
  - Adaptive ratio thresholds tracked by LMS.
  - Character-level template matching.
  - Learned per-user classifiers.
- They were never tested with RF noise, fading or interference.
- Recognition rates are per character on clean timing with small numbers of users. They are not comparable to radio CER-versus-SNR figures.

### Gaps
- Full texts were not read, so per-method rates, subject numbers and timing-variability statistics are missing, except where an abstract states them.
- No study was found that applies these per-user adaptive methods to radio hand keying, or that compares them with Bell-type Bayesian decoders.

## Modern machine learning (about 1990 to 2026): MLP/SOM, CNN, LSTM/GRU, CTC, transformers, detection networks

### Takeaway
Neural Morse recognition started early: Hill 1992, and Fu, Lin & Pao 1993, whose SOM-based system scored about 96.4% with 6.5% rejection on **real amateur hand-keyed recordings**. It surged after 2017, mostly from Chinese military and university spectrum-monitoring groups and from amateur developers.

The dominant pipeline is a spectrogram or envelope image, then a CNN, then a BiLSTM/GRU, then CTC (CRNN). Detection of Morse in wideband waterfalls uses CNN classifiers, centreline regressors or YOLO variants.

Almost all training and much of the testing data are **synthetic**. SNR definitions are usually missing, test sets are small, and hand-sent evaluation is rare. No peer-reviewed transformer or Whisper-style Morse decoder with reported CER was found. The strongest real-signal neural results:
- Gao et al. (2022): 96.7% character accuracy on 447 segments from a telegraph-training terminal (preprint).
- DeepFist (2026): about 7% CER on 198 machine-sent ARRL practice clips (hobbyist).

### Cited Findings
- **Fu, Lin & Pao 1993 [C].** Neural (SOM-heavy) recognition of hand-keyed radio Morse, trained and tested on real amateur radio recordings and running in real time on a PC/486. Average performance about 96.4% with a 6.5% rejection rate [measured; abstract only]. — [Proc. SPIE 1965:334-345, DOI 10.1117/12.152533](https://doi.org/10.1117/12.152533)
- **Hill 1992 [C/book chapter].** "Temporally Processing Neural Networks for Morse Code Recognition." Abstract unavailable, content not accessed. — [Perspectives in Neural Computing, pp. 180-197, DOI 10.1007/978-1-4471-1833-6_11](https://doi.org/10.1007/978-1-4471-1833-6_11)
- **AG1LE 2012 [B]: fldigi SOM and matched filter.** One synthetic 20 WPM WinMorse file (904 characters) was passed through PathSim AWGN with 3 kHz filtered noise; the SNR definition is unstated. Results [simulated; single file, single run]:
  - About 1.0-1.4% CER at -10 dB with 35 Hz filters.
  - 15-19% at -13 dB.
  - 30-37% at -14 dB.
  - 47-51% at -15 dB.
  - 68-74% at -20 dB.
  - SOM beat legacy by about 4-5% relative.
  - Widening the FFT filter from 35 to 68 Hz raised CER to 21% at -10 dB.
  - At -20 dB the displayed speed drifted between 23 and 30 WPM on a steady 20 WPM signal.
  — [AG1LE 2013-01 CER vs SNR](https://ag1le.blogspot.com/2013/01/morse-decoder-snr-vs-cer-testing.html)
- **AG1LE 2019-2020 [B]: CNN-LSTM-CTC adapted from the SimpleHTR handwriting recogniser.**
  - **Feb 2019.** Input was a 128×32 envelope image from a 4 s clip, built by periodogram tone pick, mixing, a 25 Hz low-pass and decimation to 125 Hz. Training used 5,000 synthetic clips at 20/25/30 WPM and 20-40 dB SNR. Best validation CER was 0.1% with one word per sample, and 14.9% with two words per sample [simulated].
  - **Feb 2019 performance post.** SNR -22 to +30 dB, with signal power taken as the waveform variance and noise across the 8 kHz-sample band. The author reports good performance down to about -12 dB, then a sharp drop [simulated; values only in a figure].
  - **Apr 2020 real-time version.** 27.8 h of clips from ARRL practice text; validation CER 1.5% and word accuracy 97.2%. No space character, characters split at frame edges, numbers weak. Demonstrated only on a 30 WPM ARRL practice file played acoustically [simulated/qualitative].
  — [2019-02](https://ag1le.blogspot.com/2019/02/training-computer-to-listen-and-decode.html); [2019 index](https://ag1le.blogspot.com/2019); [2020-04](https://ag1le.blogspot.com/2020/04/new-real-time-deep-learning-morse.html); [code](https://github.com/ag1le/deepmorse-decoder)
- **Dey, Chugg & Beerel 2018 [C/P].** Synthetic, tunable-difficulty **one-dimensional symbol-classification** datasets (64-feature intensity vectors, 64 classes) for studying network complexity reduction. They are not audio and not sequence decoding. An IEEE DataPort competition (14 Jul to 14 Oct 2020) used 320k/64k/64k train/validation/test samples; no results were published on its page. — [ICCCNT 2018, DOI 10.1109/icccnt.2018.8494011](https://doi.org/10.1109/icccnt.2018.8494011); [arXiv 1807.04239](https://arxiv.org/abs/1807.04239); [IEEE DataPort competition, DOI 10.21227/mam3-kp03](https://doi.org/10.21227/mam3-kp03) [Comp]
- **DeepMorse (Yuan, Sun, Wei & Jia 2019, Beijing Univ. of Technology) [J].** Blind **detection** of Morse among other modulations in wideband spectrum: multi-signal sensing followed by a CNN classifier. Evaluated on four real-world datasets from a testbed of commercial long-distance radios, outperforming prior methods. It does not decode text [abstract only; numbers not accessed]. — [IEEE Access 7:80577-80587, DOI 10.1109/access.2019.2923084](https://doi.org/10.1109/access.2019.2923084)
- **Earlier work by the same group [C]:**
  - Wang, Sun & Jia 2016, clustering-based decoding. — [DOI 10.1007/978-3-319-50209-0_29](https://doi.org/10.1007/978-3-319-50209-0_29)
  - Wei, Jia & Sun 2017, ML-based detection. — [DOI 10.1007/978-3-319-63859-1_24](https://doi.org/10.1007/978-3-319-63859-1_24)
  - Identified only.
- **MorseNet (Li, Wang & You 2020, PLA Information Engineering University) [J].** A unified network that **detects and decodes** Morse in spectrograms. Shared convolutions feed a centreline-based box regressor and a CRNN recognition branch, trained jointly. Evaluated on four "simulated Morse + real background" datasets; the authors claim state of the art in detection and recognition and four long-standing problems mitigated [simulated + real background; abstract only]. — [IEEE Access 8:161005-161017, DOI 10.1109/access.2020.3020860](https://doi.org/10.1109/access.2020.3020860)
- **Related Chinese work by the same team:**
  - Li & Wang 2019, ICICAS, "Research on Automatic Decoding of Morse Code Based on Deep Learning" [C]. — [DOI 10.1109/icicas48597.2019.00107](https://doi.org/10.1109/icicas48597.2019.00107)
  - You, Li, Zhang & Wang 2020, *J. Electronics & Information Technology* 42(11):2643-2648, a CRNN decoder (Chinese journal; DOI not found; not accessed). Gao et al. cite it as reaching about 90% accuracy but degrading at low SNR.
- **Gao, Zhang, Su & Liu 2022 (Hebei Univ. of Technology / National Univ. of Defense Technology) [P].** Pipeline: energy-sorting detection with a random-forest classifier on 65 recorded audio pieces, a narrowband re-filter, a pseudo-colour spectrogram, then a CNN-CBAM-BiLSTM-CTC network ("CCBC").
  - **Synthetic data.** 10,560 spectrograms at 500-4000 Hz, **35-150 characters per minute**, at most 5 characters per sample, SNR -20 to +10 dB (definition not given).
  - **Real data.** 447 ten-second segments from a "professional telegraph training terminal", with unknown SNR, frequency offsets, code-length deviation and adjacent-channel interference. Whether they are hand-sent is not stated.
  - **Results** [simulated / measured on terminal audio]:

    | Network | Synthetic test, char. acc. | Synthetic test, sample acc. | Terminal test, char. acc. | Terminal test, sample acc. |
    |---|---|---|---|---|
    | CRNN baseline | 97.48% | 94.18% | 88.79% | 60.85% |
    | CCBC | 98.81% | 96.76% | 96.68% | 85.91% |

  - CCBC kept character accuracy above 80% below -16 dB on synthetic data. Decoding time was about 10 ms per synthetic sample and 57 ms per 10 s terminal segment on an RTX 3080.
  - Its reference list is a useful index of Chinese-language work (next item).
  — [Research Square, DOI 10.21203/rs.3.rs-1988996/v1](https://doi.org/10.21203/rs.3.rs-1988996/v1)
- **Chinese-language literature cited by Gao et al. 2022, with English titles as given there; most are CNKI-indexed and none was accessed:**
  - Yu & Zhang 1989, "A New Algorithm for Manual Morse Report Automatic Receiver…", *Electronic Warfare* 4:26-34.
  - J. Gao 1999 (meteorological sounding Morse) and 2006, "Automatic Recognition of Sounding Morse Code", *J. Electron. Meas. Instrum.* 20(4):5-9.
  - Yue, Zheng & Chen 1999, discrete Gabor spectrum detection, *J. Data Acquisition & Processing* 1:26-29.
  - R. Zhang, He & Li 2006, "Automatic Detection and Recognition of Morse Signal in Strong Noise Environment", *J. Harbin Eng. Univ.* 27(1):112-117.
  - Ma, Zhang & Wang 2007, *Ordnance Industry Automation*.
  - Han & Gan 2008, filtering Morse in noise, *Instrumentation Technology*.
  - G. Li et al. 2010, adaptive filtering of weak HF CW, *J. UESTC* 39(2):227-231.
  - Xiao & Gao 2017, wavelet multiplexed telegraph decoding, *Computer & Digital Engineering* 45(4):632-636.
  - Y. Wang et al. 2017, K-means decoding, *Radio Communications Technology* 42(6):102-106.
  - Sun et al. 2017, wideband fast detection and recognition, *Computer Engineering and Applications* 53(S2):92-96.
  - English-language papers in the same list: Zhou et al. 2010 (SVM automatic reception of HF CW telegraph, ICFCC) and Li, Lin & Zhou 2012 (impulsive-noise-robust CW recognition, FSKD). — [Gao et al. 2022 references](https://www.researchsquare.com/article/rs-1988996/latest.pdf); [Zhou et al. 2010, DOI 10.1109/icfcc.2010.5497606](https://doi.org/10.1109/icfcc.2010.5497606); [Li et al. 2012, DOI 10.1109/fskd.2012.6233844](https://doi.org/10.1109/fskd.2012.6233844)
  - A 2024 *Audio Engineering* (电声技术) article on two-level amplitude and duration thresholds with run-on-code error correction, and a 2023 *J. Terahertz Sci. Electron. Inf. Technol.* article (刘长远) on fast joint time-frequency recognition, were seen only as search-listing titles. — [napstic listing](https://search.napstic.cn/literature/periodical/010diansjs202405040); [researching.cn PDF link](https://www.researching.cn/ArticlePdf/m00078/2023/21/1/2023-01-0044.pdf)
- **YFDM (Wei, Li & Han 2023, PLA Rocket Force Univ. of Engineering) [J].** YOLOv5-derived **detection** of Morse in time-frequency images, with deformable convolution, a GSConv/VOV-GSCSP neck and CP-Cluster box filtering.
  - Data was entirely simulated: 2,072 training and 350 validation images; the authors state that no open manual-Morse dataset exists. Backgrounds were 5-12 MHz with 2 MHz bandwidth, FSK/PSK/AM, voice and music interferers, white noise at -5 to 0 dB, and simulated drift and code-rate fluctuation.
  - AP0.5:0.95 about 0.67-0.68, recall 0.995. No text decoding was evaluated [simulated].
  — [Sci. Rep. 13:20614, DOI 10.1038/s41598-023-48030-7](https://doi.org/10.1038/s41598-023-48030-7); [PMC full text](https://pmc.ncbi.nlm.nih.gov/articles/PMC10667528/)
- **Li, Wei & Han 2023 [C], YOLO-SVTR.** STFT, a lightweight YOLOv5s for detection and cropping, then an SVTR-LCNet text recogniser. Simulated short-wave band only; the abstract claims fast processing and high decoding accuracy without numbers [simulated; abstract only]. — [Proc. SPIE (SPCS 2023), DOI 10.1117/12.3012226](https://doi.org/10.1117/12.3012226)
- **Win & San 2023 [C].** MFCC features with LSTM and CTC on a dataset synthesised from text. No SNR conditions in the abstract [simulated; abstract only]. — [IEEE ICCA 2023, pp. 393-398, DOI 10.1109/icca51723.2023.10181830](https://doi.org/10.1109/icca51723.2023.10181830)
- **Scholl 2019 [P].** HF transmission-mode classification from IQ samples, 18 modes including CW-type modes, up to 98% accuracy on a synthetic HF-channel dataset. This is classification, not decoding. — [arXiv 1906.04459, DOI 10.48550/arxiv.1906.04459](https://doi.org/10.48550/arxiv.1906.04459)
- **Wang, Leng & Xu 2024/2025 [C/P].** Classification of Morse-code **images** under Gaussian, salt-and-pepper and uniform noise, with U-Net denoising followed by a CNN. This is image classification, not radio audio. — [arXiv 2410.19180](https://arxiv.org/abs/2410.19180); [LNEE, DOI 10.1007/978-981-96-2432-4_28](https://doi.org/10.1007/978-981-96-2432-4_28)
- **DeepCW (GitHub e04/web-deep-cw-decoder, MIT licence, 2026) [SW/B].** Neural decoder run in the browser through ONNX.
  - Self-benchmark in AWGN with SNR referenced to 2,500 Hz: 0% CER from 0 to -4 dB, nearly error-free at -6 dB, under 1.5% at -8 dB and under 8% at -10 dB over its whole tested speed range (speeds not listed) [simulated, self-reported].
  - A qualitative comparison with CW Skimmer, fldigi and ggmorse on three YouTube QSO clips is explicitly not a general ranking.
  — [README](https://github.com/e04/web-deep-cw-decoder)
- **DeepFist (GitHub n9bc, 2026) [SW/B].** CNN with temporal convolution and a CTC head at 3.2 kHz. Trained on on-the-fly synthetic CW with noise, QSB and QRM, mixed with real off-air clips at probability 0.4.
  - About 7% CER, space-normalised, on 198 real ARRL code-practice clips at 10-40 WPM, with per-speed CER of about 3-17% [measured on machine-sent practice audio; self-reported].
  - The author states that clean copy of arbitrary hand-sent fists is unsolved.
  — [README](https://github.com/n9bc/DeepFist)
- **Whisper-small fine-tuned on Morse (Hugging Face "michaellin/whisper-small-morse") [SW].** 100k synthetic samples with LLM-generated text and random tone, noise and WPM; about 48 h of training on an RTX 4070 Ti Super. **No CER or WER reported**, and real-world performance unverified per its card. — [model card](https://huggingface.co/michaellin/whisper-small-morse)
- **Morse Learning Machine v1 (Kaggle in-class, AG1LE, autumn 2014 to January 2015) [Comp].**
  - Data: 200 WAV files, each 20 random characters with no spaces, constant speed, identical leading and trailing pauses; many files at about -12 dB SNR (definition not given). Scored by Levenshtein distance. 11 teams and 13 participants.
  - The winner scored 0.0 on both the public and private leaderboards by **exploiting the generator's structure** (constant speed, fixed pauses) with simple statistical tests.
  - Second place (0.02 public, 0.12 private) used a Butterworth filter, FFT, PCA, K-means clustering of peaks and troughs, and a neural denoiser.
  - The organiser noted that unsupervised K-means beat participants' neural networks and SVMs. He planned a v2 with real recordings, propagation effects and SNR of -15 to -20 dB.
  — [AG1LE 2015-01 results](https://ag1le.blogspot.com/2015/01); [ARRL news](https://www.arrl.org/news/morse-learning-machine-challenge-catching-on-with-hams)

### Inferences
- The modern neural literature solves an easier problem than the one the user cares about: synthetic, mostly machine-timed Morse at fixed or randomised speeds. The usual reported metric is accuracy on short crops, often with detection boxes given. Joint long-form decoding of real hand-keyed QSOs is almost untested.
- Gao et al.'s 96.7% on terminal audio is the most realistic published figure but is preprint-only. Their table also shows that the CRNN baseline's sample accuracy fell from 94% on synthetic data to 61% on terminal audio, a large real-data gap.
- CTC models trained without a space symbol (AG1LE 2020) or on short crops cannot handle word segmentation or long context.
- [derived] DeepCW's under 8% CER at -10 dB in 2.5 kHz is about -9 dB in 2 kHz. That is not clearly better than the two amateur operators Bell tested in 1975 (1-2% at -10 dB in 2 kHz, 25 WPM). The conditions differ: text, speed, SNR measurement and sample size.

### Gaps
- Full texts of DeepMorse and MorseNet were not accessible (IEEE PDF blocked), so their numbers, including SNR definitions and hand-sent content, are missing.
- No peer-reviewed transformer, conformer or Whisper fine-tune with CER-versus-SNR was found, nor any joint denoise-and-decode network evaluated on real hand-sent audio.
- No study reports calibrated confidence or rejection for neural Morse decoders, except Fu et al. 1993's rejection rate.
- CNKI-only papers were not accessed; their claims are unknown.

## Amateur and commercial software and hardware decoders: documented algorithms and independent evaluations

### Takeaway
Most amateur and commercial decoders since the 1970s implement variants of one recipe:
1. Narrowband tone detection (PLL, Goertzel, FFT bin or matched filter).
2. An envelope threshold with hysteresis and AGC.
3. Speed estimation from dot/dash duration statistics.
4. Fixed-ratio dot/dash and gap thresholds (about 2 dots and about 4-5 dots).
5. Table lookup.

The source code is public for fldigi and ggmorse. Commercial products (CW Skimmer, MRP40, CwGet, MultiPSK, built-in transceiver decoders) are undocumented. I found **no controlled, independent, quantitative evaluation of amateur decoders on hand-sent Morse**; the evidence is reviews and anecdotes. These consistently report good copy of machine or keyer-sent code at good SNR, and failure on irregular hand or bug keying.

### Cited Findings
- **fldigi legacy CW decoder** (source: GitHub mirror v4.1.23; derived from gmfsk; W1HKJ with AG1LE contributions) [SW]:
  - Envelope from an FFT bandpass or optional matched filter.
  - Attack/decay averages of the signal, noise floor and AGC peak.
  - Hysteresis thresholds: upper = signal − 0.2·(signal − noise), lower = noise + 0.7·(signal − noise), normalised.
  - Rejection of marks shorter than a noise-spike threshold (a fraction of a dot).
  - Speed tracking: a 16-sample moving average of (dot + dash)/2, updated only when consecutive marks have a ratio between 2 and 4. A code comment credits the dot-dash-pair idea to Lawrence Glaister, VE7IT, and notes it is reliable for keyer-sent code but variable for straight keys.
  - Decisions: mark ≤ 2 dots is a dot. Gaps of 2-4 dots end a character; longer gaps are word spaces.
  - Optional **SOM** mode: the character's normalised mark-duration vector is matched by Euclidean distance against a fixed codebook table.
  - Speed limited to a user-set range around the nominal speed.
  — [cw.cxx](https://github.com/w1hkj/fldigi/blob/master/src/cw_rtty/cw.cxx)
- **fldigi multichannel viewer.** `view_cw.cxx` (2014 Niininen, 2017 Freese) runs up to 30 channels, each with the same pair-based tracking (filter length 16). — [view_cw.cxx](https://github.com/w1hkj/fldigi/blob/master/src/cw_rtty/view_cw.cxx)
- **ggmorse (Georgi Gerganov, MIT).**
  - STFT pitch detection over 0.2-1.2 kHz, then a running Goertzel filter at the detected pitch.
  - Exhaustive grid search over speed (5-55 WPM) × threshold level within an analysis window: a coarse pass, then a fine pass near the current estimate. The chosen combination minimises a cost on deviation of interval lengths from ideal unit ratios.
  - Dot/dash split at 2 units. No language model.
  — [README](https://github.com/ggerganov/ggmorse); [ggmorse.cpp](https://github.com/ggerganov/ggmorse/blob/master/src/ggmorse.cpp) [SW]
- **CW Skimmer and Morse Expert** (VE3NEA): see the Bayesian section. Only marketing-level descriptions are public.
- **1983 UK reviews (*Ham Radio Today*, trade magazine)** [measured, qualitative, single reviewer each]:
  - **CWR-600** (reviewed by G4JST; manufacturer not stated in the extract):
    - Decoded well-formed 12 WPM down to about S2 through a 2.4 kHz filter.
    - At about 30 WPM it needed S6-S8 and perfect formation.
    - Fading of the wanted signal relative to an interferer tripped it.
    - The reviewer judged most amateur hand-keyed CW an unreasonable aberration for the algorithm, and saw good correlation between what the machine and he could copy.
  - **AEA MBA-RC:**
    - Best on machine-sent code, then well-sent hand or electronic keying.
    - Very high error rate on Vibroplex-type semi-automatic (bug) keying, because of its long dashes.
    - It garbled a typical QSO phrase whose spacing was slightly off, where a human, helped by familiarity, copied it fully. The reviewer summarised it as "Human Brain 100% copy - Machine: Dismal failure!"
    - Reliable copy needed signals above about S6.
  — [HRT Jan 1983 p. 8](https://worldradiohistory.com/UK/Ham-Radio-Today/80s/HRT-1983-01-Page-0008.pdf); [HRT Apr 1983 p. 60](https://worldradiohistory.com/UK/Ham-Radio-Today/80s/HRT-1983-04-Page-0060.pdf) [TM]
- **Pickering 230-D** (1970s commercial): measured by Bell (1975) and modified by Hickey (1976); see the early-work section.
- **MFJ-461 pocket reader.** Manufacturer material only: "AutoTrak" speed lock. The manual advises tuning a clear, well-sent signal [claimed]. — [MFJ-461 manual](https://www.manuals.repeater-builder.com/MFJ/MFJ-461/MFJ-461.pdf)
- **QEX, Nov/Dec 2024 (No. 342).** M. R. Titchener, ZL4CDE, "Decoding Morse CW with a Variable-Length Self-Synchronizing Code". The table of contents describes decoding oversampled demodulated NRZ with a variable-length self-synchronising binary code. Not accessed [TM]. — [QEX TOC](https://arrl.org/files/file/QEX_Next_Issue/2024/11%20nov-dec%2024/11%20Nov%20QEX%20TOC.pdf)
- **Embedded Goertzel decoders.** These include the TAPR DCC 2011 dsPIC CW reader and a PIC16F84 reader adapting at about 6 to more than 36 WPM. They were seen as search listings only. — [TAPR DCC 2011 PDF](https://tapr.org/wp-content/uploads/DCC2011-CWforNUE-PSK-AD7JT-N2APB.pdf); [PIC16F84 reader](https://qsl.net/yo5ofh/pic/morse_decoder/mdecoder.htm)

### Inferences
- The fldigi and ggmorse decision rules are **fixed-ratio, per-element and hard-decision**. Under the i.i.d. proportional-jitter model in `40-morse_decoding_theory.out.txt` (section 4), a fixed 2-unit threshold gives about 11% character error at σ/mean = 0.2, against about 3% with the variance-optimal threshold of about 1.56 [theoretical]. Real fists add systematic biases, such as bug dashes and compressed gaps, which a per-operator learned model could absorb but these decoders do not.
- fldigi's tracker updates only on dot-dash or dash-dot pairs with a ratio between 2 and 4, and ggmorse assumes ideal ratios. Fists whose dash/dot ratio departs strongly from 3 are therefore both mis-tracked and mis-classified. This matches the 1983 bug-keying anecdote.

### Gaps
- Not researched or accessed: CwGet (DXSoft), MRP40, MultiPSK (F6CTE), CW Get-type commercial tools, HAL CWR-6850, Info-Tech, Kantronics and later AEA products, and the decoders built into Icom, Yaesu, Kenwood and Elecraft transceivers. Their algorithms are undocumented in what I saw, and only informal reviews surfaced (not cited). The web-search budget ran out before these searches.
- Patents (for example the Google Patents search "Morse code decoding") were not researched. Only one listing title was seen: US 4,255,749, "Apparatus for converting code signal to visual display" (not accessed).

## Evaluation evidence: controlled comparisons, RBN busted spots, challenges, benchmarks, and the user's claim

### Takeaway
There is **no common benchmark** for machine Morse decoding and no public large set of real hand-sent recordings with transcripts. Every paper builds its own synthetic data. The two competitions found were MLMv1 (Kaggle 2014-15) and an IEEE DataPort symbol-classification task (2020); both were unrealistic (exploitable synthetic structure, or non-audio vectors).

Controlled human-versus-machine comparisons exist only in Bell 1975/1977 (two operators, random letters) and in Fu et al. 1993's comparison to experts on clean switch timing. RBN statistics quantify callsign extraction in contests (about 1-2% probable busts per skimmer in 2011, per N6TV), not free-text copy.

On the user's claim that amateur decoders have not been very effective on sloppy Morse: the available evidence **supports it qualitatively and consistently from 1975 to 2026**. It has **never been quantified in a controlled modern test**.

### Cited Findings
- **RBN / CW Skimmer, N6TV, Dayton 2012 [B/presentation].**
  - For an individual skimmer, more than 99% of calls are copied correctly; proper spacing helps.
  - At 500 spots per hour that still gives about 5 busted spots per hour per skimmer, and monitoring more skimmers raises the total.
  - The "scoring" table for 2011 CQ WW CW gives probable busts of 0.85% (K3LR), 1.88% (W3LPL), 1.05% (KM3T) and 1.44% (N6TV) of gross spots.
  - The method for identifying probable busts is not described [measured/estimated; contest callsign extraction].
  - Total RBN spots were 3,268,434 for the 2011 CQ WW (18.9 per second) and 2,451,276 for the 2012 ARRL DX CW.
  — [N6TV Dayton 2012 PDF](https://www.kkn.net/~n6tv/N6TV_Dayton_2012_Using_the_RBN.pdf)
- **RBN mitigations.** Unique>n filters, keeping skimmers to one's own region, and pattern-file repetition rules for callsign validation [documentation]. — [N6TV](https://www.kkn.net/~n6tv/N6TV_Dayton_2012_Using_the_RBN.pdf); [RBN how-to](https://www.reversebeacon.net/pages/How+to+get+spotted+by+the+RBN+44)
- **N2WQ/rbn-spot-analytics (GitHub, 2026, MIT) [SW].** Infers "true" callsigns by cross-skimmer consensus (at least 4 skimmers and 70% agreement by default). It learns character substitution, insertion and deletion confusion models by mode and SNR. It publishes no results. — [repo](https://github.com/N2WQ/rbn-spot-analytics)
- **Bell 1975, the only controlled human-versus-machine laboratory comparison found.** Two amateur operators, the Pickering 230-D and Bell's processors, on the same random-letter keyboard signals in noise; see the early-work section [measured].
- **Bell 1977 against MAUDE and Howe, on common simulated hand-keyed files.** At high SNR: MAUDE 20%, 12% and 14% letter error; Howe's quasi-Bayes 8%, 5% and 6%; Bell's tree decoder 11%, 4% and 5% [simulated].
- **Hagger 1979.** About 70% transcription quality on real manual Morse against 95% or better on automatic Morse, scored against human copy [measured; abstract]. — [Surrey](https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346)
- **Statements that hand-keyed transcription was unsolved, and that commercial decoders suited only very good keying:**
  - Bell (1977) states that automatic transcription of hand-keyed Morse with an acceptable error rate, without knowing the sender's characteristics, had in general remained unsolved. He adds that commercial keyboard-Morse decoders lose considerable performance on hand-keyed signals except with very good keying [expert assessment]. — [Bell 1977](https://hdl.handle.net/10945/26668)
  - Hickey (1976) concludes that most decoding algorithms leave much to be desired [expert assessment]. — [Hickey 1976](https://calhoun.nps.edu/entities/publication/00bb69ba-5b2b-4f2e-afe9-ecde5a17c230)
- **1983 reviews:** bug keying gave a very high error rate, and slightly mis-spaced QSO text was garbled where a human copied it [measured, qualitative]. — [HRT Apr 1983](https://worldradiohistory.com/UK/Ham-Radio-Today/80s/HRT-1983-04-Page-0060.pdf)
- **2020-2026 hobbyist statements:**
  - Morse Expert's word segmentation was too aggressive for normal text.
  - Hamfist does not yet match a skilled human.
  - DeepFist calls hand-sent fists the open frontier.

  — [Morse Expert group](https://groups.google.com/g/morse-expert-for-android/c/nurpTtR88og); [Hamfist](https://101-things.readthedocs.io/en/latest/ham_fist.html); [DeepFist](https://github.com/n9bc/DeepFist)
- **Positive counter-evidence.** Fu et al. (1993) reported about 96.4% on real amateur hand-keyed recordings with 6.5% rejected. Rejected characters must be counted when comparing with full-copy metrics [measured; abstract]. — [DOI 10.1117/12.152533](https://doi.org/10.1117/12.152533)
- **Competitions:**
  - MLMv1 was won by exploiting generator structure, which the organiser acknowledged. — [AG1LE 2015-01](https://ag1le.blogspot.com/2015/01)
  - The IEEE DataPort 2020 task was synthetic 1-D symbol classification. — [DataPort](https://doi.org/10.21227/mam3-kp03)
  - YFDM states that no open manual-Morse dataset exists. — [PMC](https://pmc.ncbi.nlm.nih.gov/articles/PMC10667528/)
  - Wang et al. (2018) state that there is no universal database. — [Wang et al.](https://doi.org/10.2991/mecae-18.2018.46)

### Inferences
- **Verdict on the user's claim.** Supported, with qualifications:
  1. Decoders have long been adequate for keyer or machine-sent code at moderate SNR. Contest callsign extraction with heavy priors is about 98-99% correct per skimmer.
  2. On irregular hand keying (straight key, bug), every qualitative report from 1976 to 2026 describes large degradation relative to human copy. The causes are fixed-ratio thresholds, pair-based speed tracking and no use of context.
  3. The gap has not been measured with modern decoders on a shared real hand-sent corpus, so its size is unknown.
  4. Bell's simulations show that even a near-optimal decoder without language context retains about 11-14% letter error for POOR senders (25% sending error rate) at high SNR. Part of the "sloppy Morse" gap is therefore not demodulation but ambiguity that only context, as humans use it, can resolve.
- RBN busted-spot rates are not a CER for free text, and are biased toward clean keying. Spots need multiple callsign repetitions and pattern validation, and contesters mostly use computer-generated CW.
- A real benchmark would need four things. Mapping the brief's topic-60 dataset work against them remains open:
  - Real hand-sent recordings with ground truth.
  - Stratification by key type (straight, bug, paddle/keyer) and by SNR measured in a stated bandwidth.
  - Fading and QRM conditions.
  - Both random-group and QSO-language text.

### Gaps
- No modern controlled study comparing CW Skimmer, fldigi, MRP40, CwGet, ggmorse, neural decoders and human operators on the same hand-sent material.
- No published analysis of RBN busted-spot rates versus sender keying type or SNR. The 2013 CQ-Contest list thread on busted RBN spots returned 403. A 2015 analysis reporting about 2.1% errors concerned RTTY and was seen only as a search summary.
- Whether MLMv2 ever ran was not found.

## Theory: variable-length code with timing-defined boundaries, MAP joint estimation, relation to speech recognition, information rate, bounds

### Takeaway
Morse is a variable-length code. It is not prefix-free at the element level; E (·) is a prefix of A (·−). Character boundaries are carried only by gap durations, so a single gap misclassification changes the parse and errors propagate at character level.

Bell (1977) gives the only published information-theoretic treatment I found specific to decoder performance: Morse source entropies, a binary-symmetric idealisation of the hand-keyed channel, and lower bounds on letter-error rate as functions of Eb/N0 and keying quality (GOOD, FAIR, POOR). He also states the MAP joint-estimation problem whose hidden state is speed, keystate, element and text. Shannon (1948) computed the noiseless capacity of the telegraph-symbol constraint, about 0.539 bit per unit time.

My calculations (theoretical) show:
- Random letters use about 78% of that capacity.
- A gapless five-letter group has a median of about 18,000 valid parses, i.e. about 2.8 bits per character of boundary uncertainty.
- Fixed 2-unit thresholds alone produce about 11% character error at 20% proportional timing jitter.

### Cited Findings
- **Shannon 1948 [J].** He computed the capacity of a telegraph alphabet of dot, dash, letter space and word space, with no space following a space, as about 0.539 bits per unit time. Reproduced in my calculation: W0 = 1.452901, C = 0.5389 bit/unit [theoretical]. — [Shannon, BSTJ 27(3):379-423, DOI 10.1002/j.1538-7305.1948.tb01338.x](https://doi.org/10.1002/j.1538-7305.1948.tb01338.x); [calculation](../calculations/40-morse_decoding_theory.out.txt)
- **Bell 1977, Chapter III [modelled].** He estimated Morse-source entropies under symbol-pair, symbol-triplet, independent-letter and word models. He idealised the hand-keyed channel as a discrete binary symmetric channel and modelled keying quality by an equivalent crossover probability δ, defined from the average letter of 7 symbols or 12 channel bits:
  - GOOD: E_s = 1%, P_es = 0.00143, δ = 0.000837.
  - FAIR: E_s = 10%, P_es = 0.0149, δ = 0.00874.
  - POOR: E_s = 25%, P_es = 0.0403, δ = 0.0237.

  He used equivalent block-code sizes (M, N), for example (33, 6) for symbol triplets, (395, 12) exact and (1344, 14) bound for single letters, 139,264 for letter pairs and 22,020,096 for three-letter words. With these he derived lower bounds on letter error versus Eb/N0 for coherent and envelope detection.
  - In simulation, the idealised synchronous decoder came very close to the bound, and was clearly better than a dot-matched filter with a 2T duration threshold [simulated].
  - He showed how context reduces the bound.
  - He argued that average letter error alone is an insufficient metric for contextual text: the same 10% error rate is readable for plain English but not for high-information messages.
  — [Bell 1977](https://hdl.handle.net/10945/26668)
- **Speech-recognition precedents cited by Bell [J]:**
  - Jelinek, Bahl & Mercer 1975, linguistic statistical decoder for continuous speech, *IEEE Trans. IT-21(3)*.
  - Bahl & Jelinek 1975, channels with insertions, deletions and substitutions, *IT-21(4)*.
  - Neuhoff 1975, the Viterbi algorithm as an aid in text recognition. — [DOI 10.1109/tit.1975.1055355](https://doi.org/10.1109/tit.1975.1055355)
  - Modern counterpart: CTC (Graves et al. 2006), used by most CRNN Morse decoders. — [DOI 10.1145/1143844.1143891](https://doi.org/10.1145/1143844.1143891)
- **Information rate of random characters [theoretical; my calculation; assumptions in file].**
  - Uniform A-Z: 3.154 elements and 11.231 units per character including the 3-unit letter space; 4.70 bit/char gives 0.4185 bit/unit, 77.7% of Shannon's C.
  - Uniform A-Z plus 0-9: 12.833 units, 0.4029 bit/unit, 74.7%.
  - One unit is 1.2/WPM s (PARIS), for example 60 ms at 20 WPM.
  — [calculation](../calculations/40-morse_decoding_theory.out.txt)
- **Segmentation ambiguity [theoretical; Monte Carlo with 20,000 groups and a fixed seed].** Removing letter spaces from uniform random five-letter groups and counting the parses into valid A-Z codes gives a mean log2(#parses) of 13.97 bits per group (median about 18,000 parses), i.e. about 2.8 bits per character, compared with 4.70 bits per character for the source itself. For A-Z plus 0-9 the figure is 16.5 bits per group. This quantifies why letter-space detection carries most of the information that resolves the parse. — [calculation](../calculations/40-morse_decoding_theory.out.txt)
- **Fixed-threshold error under proportional Gaussian jitter [theoretical].** Model: i.i.d. durations with sd = r × nominal, known speed, no noise; character error = any mark, intra-character gap or trailing letter gap misclassified.

  | r (σ/mean) | Character error, threshold 2 units | Character error, optimal threshold |
  |---|---|---|
  | 0.10 | 0.11% | 0.00% (threshold about 1.52) |
  | 0.15 | 3.2% | 0.21% |
  | 0.20 | 11.3% | 2.95% (threshold about 1.56) |
  | 0.25 | 20.7% | 10.3% |
  | 0.30 | 29.2% | 20.4% |

  Bell describes Howe's S1 file (σ/mean 0.2) as about 10% sending error, consistent with the 11.3% at threshold 2. — [calculation](../calculations/40-morse_decoding_theory.out.txt); [Bell 1977](https://hdl.handle.net/10945/26668)
- **SNR bookkeeping [theoretical].**
  - Converting 2 kHz to 100 Hz adds 13.0 dB; 2.5 kHz to 100 Hz adds 14.0 dB; 3 kHz to 100 Hz adds 14.8 dB.
  - Dot energy over N0 at 20 WPM is SNR(2.5 kHz) + 21.8 dB.
  - Keying duty cycle is 44% for PARIS (including word space) and about 54% for random letters, a 2.7-3.6 dB ambiguity when papers do not say whether power is carrier-on or average.
  — [calculation](../calculations/40-morse_decoding_theory.out.txt)

### Inferences
- The decoding problem is formally a **joint segmentation-and-recognition problem with a slowly varying, operator-specific time warp**. That is the same structure as continuous speech recognition. The natural optimal formulation is Bell's MAP or fixed-lag estimation over (speed, keystate, element, character or word); a WFST or beam-search decoder with a duration model and a lexicon or LM is its modern equivalent.
- Local hard-decision decoders throw away the duration likelihoods that would let a lexicon or LM resolve ambiguous gaps.
- The jitter calculation shows two levers. Adaptive or optimal thresholds roughly quarter the error at r = 0.2, but above about r = 0.25 even optimal per-element thresholds leave more than 10% character error. Context becomes necessary, consistent with Bell's POOR-sender floor of about 11-14%.

### Gaps
- Not found:
  - Any published bound that includes realistic operator timing models (non-Gaussian, correlated, ratio-biased).
  - Any bound on joint speed-and-segmentation estimation.
  - Any analysis of decoding delay against error.
  - Any information-theoretic study of Morse with a modern language model.
- Bell's Table IV (hand-keyed channel capacity versus speed and SNR) and the bound figures were not transcribed, because of OCR quality.

## Gaps: untried or under-evaluated approaches, and search coverage

### Takeaway
The approaches that appear **untried or unevaluated in public** are:
- A joint timing, speed and lexicon/LM decoder (WFST or beam search) with calibrated confidence, evaluated on real hand-sent audio.
- Explicit **per-operator (fist) adaptation**: speaker-adaptation analogues such as MLLR or fMLLR for duration models, or learned per-operator dash/dot and gap ratio priors in a radio decoder.
- **Self-supervised or semi-supervised training** on large untranscribed off-air audio.
- **Large real hand-sent benchmarks** stratified by key type and SNR.
- Neural acoustic front ends combined with Bayesian duration and segmentation back ends (hybrid HMM/DNN with explicit duration).
- Multi-signal joint decoding of co-channel Morse.
- Particle-filter or IMM speed tracking.

Each existing piece has been tried in isolation: Bell's Bayesian model, the assistive LMS and SVM adaptation, CTC networks, and Hamfist's beam search with dictionary bonus. None has been combined and measured.

### Cited Findings
- **Isolated pieces exist:**
  - Bayesian joint state model: Bell 1977. — [Calhoun](https://hdl.handle.net/10945/26668)
  - Per-user adaptive timing, clean switch input only: Hsieh et al. 2000 (DOI 10.1109/86.867882) and Luo & Fuh 2001 (DOI 10.1080/03091900110052441).
  - Beam search with dictionary bonus, no published accuracy: Hamfist. — [Hamfist](https://101-things.readthedocs.io/en/latest/ham_fist.html)
  - Lexicon-style callsign validation: RBN. — [RBN](https://www.reversebeacon.net/pages/How+to+get+spotted+by+the+RBN+44)
  - CTC networks trained on synthetic data: Gao 2022; AG1LE 2019-2020; DeepFist; DeepCW.
  - A word-beam-search decoder present in code but not evaluated: AG1LE 2020. — [AG1LE 2020](https://ag1le.blogspot.com/2020/04/new-real-time-deep-learning-morse.html)
  - Learned decoder-confusion models from RBN consensus, without published results: N2WQ. — [N2WQ](https://github.com/N2WQ/rbn-spot-analytics)
- **Explicit open problems stated by authors:**
  - Bell (1977): linguistic and format models for non-random text, and real-time computational burden.
  - AG1LE (2020): matching training data to the real environment; data volume about 1000× smaller than speech corpora.
  - DeepFist (2026): arbitrary hand-sent fists.
  - MLMv1 organiser: realistic data with propagation effects.
  — [Bell 1977](https://hdl.handle.net/10945/26668); [AG1LE 2020](https://ag1le.blogspot.com/2020/04/new-real-time-deep-learning-morse.html); [DeepFist](https://github.com/n9bc/DeepFist); [AG1LE 2015-01](https://ag1le.blogspot.com/2015/01)

### Inferences
- A native C++ decoder aiming beyond the state of the art on sloppy Morse should treat its key components as **untested hypotheses**, not established results. Those components are a joint probabilistic segmentation and speed model, per-operator adaptation, a lexicon/LM, and calibrated confidence. It should also plan to build its own stratified real hand-sent evaluation set (topic 60), because none exists.
- Bell's numbers (POOR-sender floor about 11-14% at high SNR, random text) and the jitter model in section 4 of the calculation output can serve as sanity references for a context-free baseline.

### Gaps
**Searched for and not found:**
- Freedman's Morse work.
- Any particle-filter Morse decoder.
- Any peer-reviewed transformer or Whisper Morse decoder with metrics.
- A public real hand-sent benchmark.
- Modern controlled human-versus-machine comparisons.
- Quantitative tests of built-in transceiver decoders.
- CW Skimmer algorithm documentation.
- An MLMv2 outcome.

**Identified but not accessed:**
- Gold 1959; Blair 1959; McElwain & Evens 1962; Findler 1964.
- Guenther 1973 (DTIC 403); DTIC ADA051001 and ADA030083 (403).
- Howe 1976; Meisel 1976; Lane 1975; Callway 1981 (access denied).
- Petit 1971 *QST*; Gonzales & Vogler 1971 *Ham Radio*.
- DeepMorse and MorseNet full texts; You et al. 2020 (JEIT).
- The CNKI papers listed above; Titchener 2024 *QEX*.
- Hill 1992 (no abstract); Win & San 2023 full text.
- Yaesu, Elecraft and other built-in decoder reviews.

**Not researched because the web-search budget ran out:**
- Patents.
- MRP40, CwGet and MultiPSK documentation.
- HAL, Info-Tech and Kantronics product reviews.
- *QST* product reviews of decoders.
- Further RBN accuracy analyses.
- Particle-filter and IMM-specific searches.

**Thin or contradictory evidence:**
- SNR references vary (2 kHz, 2.5 kHz, 3 kHz, "full band"), so cross-study comparisons carry ±3 dB or more of uncertainty.
- Bell 1975's thesis text says 2 kHz but the Calhoun abstract says 3 kHz.
- Blair 1959's volume and pages differ between Althoff's citation and Crossref.
- YFDM gives FPS as 72.4 in the abstract and 71.76 in the text.
- AG1LE's 2019 training-SNR settings are internally inconsistent.

### Bibliography (all sections; class tag; access; DOI verification)
DOI status "verified" means it resolved via the doi.org handle API on 2026-12-17.

**Early academic and government work**
- Gold, B. (1959). Machine recognition of hand-sent Morse code. *IRE Trans. Information Theory* 5(1):17-24. [J; record only] DOI 10.1109/tit.1959.1057478 (verified).
- Blair, C. R. (1959). On computer transcription of manual Morse. *J. ACM* 6(3):429-442. [J; not accessed] DOI 10.1145/320986.320997 (verified). Preprint: ACM '58 national meeting, DOI 10.1145/610972.610974 (verified; resolves to the 610937.610974 record).
- McElwain, C. K. & Evens, M. B. (1962). The degarbler—a program for correcting machine-read Morse code. *Information and Control* 5(4):368-384. [J; not accessed] DOI 10.1016/s0019-9958(62)90657-5 (verified).
- Findler, N. V. (1964). Machine learning from noisy information. *Nature* 204:103. [J; not accessed] DOI 10.1038/204103a0 (verified).
- Selfridge, O. G. & Neisser, U. (1960). Pattern recognition by machine. *Scientific American* 203(2):60-68. [TM/popular science; excerpt] DOI 10.1038/scientificamerican0860-60 (verified).
- Watt, A. D., Coon, R. M., Maxwell, E. L. & Plush, R. W. (1958). Performance of some radio systems in the presence of thermal and atmospheric noise. *Proc. IRE* 46(12):1914-1923. [J; cited via Bell] DOI 10.1109/jrproc.1958.286810 (verified).
- Powers, B. L. (1968). *The Design of a Morse-To-Teletype Signal Converter Using Integrated Micrologic Circuitry*. MS thesis, Naval Postgraduate School. [Th; accessed via OCR] https://calhoun.nps.edu/entities/publication/f10f5c33-dcbe-418b-ad72-86b8b6a2f7e2 (no DOI).
- Althoff, W. E. (1973). *An automatic radiotelegraph translator and transcriber for manually sent morse*. MS thesis, NPS. [Th; accessed] https://calhoun.nps.edu/entities/publication/7329edfb-2e86-40e8-b033-182b5ec68f7b.
- Guenther, J. A. (1973). *Machine Recognition of Hand-Sent Morse Code Using the PDP-12 Computer*. MS thesis GE/EE/73A-9, Air Force Institute of Technology; DTIC AD0786492. [Th; not accessed (403)]
- Bell, E. L. (1975). *Processing of the manual morse signal using optimal linear filtering, smoothing and decoding*. Engineer's thesis, NPS. [Th; accessed] https://hdl.handle.net/10945/21000.
- Hickey, W. A. III (1976). *Quasi-real time translation of morse-coded signals using digital delay processing*. MS thesis, NPS. [Th; accessed] https://calhoun.nps.edu/entities/publication/00bb69ba-5b2b-4f2e-afe9-ecde5a17c230.
- Bell, E. L. (1977). *Optimal Bayesian estimation of the state of a probabilistically mapped memory-conditional Markov process with application to manual Morse decoding*. PhD dissertation, NPS (DTIC ADA046503). [Th; accessed] https://hdl.handle.net/10945/26668.
- Howe, D. (1976). *Decision-Directed Modified Quasi-Bayes Estimation and Tracking of the Nonstationary Stochastic Parameters of a Communication Signal*. PhD dissertation, Catholic University of America. [Th; not accessed; cited by Bell 1977]
- Hagger, C. E. (1979). *Some algorithms for the decoding of morse code*. MPhil thesis, University of Surrey. [Th; abstract] https://openresearch.surrey.ac.uk/esploro/outputs/doctoral/Some-algorithms-for-the-decoding-of/99515772402346.
- Callway, E. G. (1981). MEng thesis, McMaster University (title not confirmed). [Th; access denied] https://macsphere.mcmaster.ca/bitstream/11375/17675/1/Callway_E_G_1981Apr_MEng.pdf.
- Theory references: Shannon, C. E. (1948). A mathematical theory of communication. *Bell Syst. Tech. J.* 27(3):379-423 and 27(4):623-656. [J] DOIs 10.1002/j.1538-7305.1948.tb01338.x and 10.1002/j.1538-7305.1948.tb00917.x (verified). Neuhoff, D. L. (1975). *IEEE Trans. IT* 21(2):222-226. [J] DOI 10.1109/tit.1975.1055355 (verified). Graves, A. et al. (2006). Connectionist temporal classification. *ICML '06*:369-376. [C] DOI 10.1145/1143844.1143891 (verified).

**Assistive-technology decoders**
- Shih, C.-H. & Luo, C.-H. (1997). *Int. J. Med. Inform.* 44(3):193-202. [J] DOI 10.1016/s1386-5056(97)00020-8 (verified).
- Hsieh, M.-C., Luo, C.-H. & Mao, C.-W. (2000). *IEEE Trans. Rehabil. Eng.* 8(3):405-413. [J] DOI 10.1109/86.867882 (verified).
- Yang, C.-H. (2000). *Med. Eng. Phys.* 22(1):59-66. [J] DOI 10.1016/s1350-4533(00)00005-9 (verified).
- Yang, C.-H., Luo, C.-H., Jeang, Y.-L. & Jon, G.-J. (2000). *Math. Comput. Simul.* 54(1-3):23-32. [J] DOI 10.1016/s0378-4754(00)00180-4 (verified).
- Luo, C.-H. & Fuh, D.-T. (2001). *J. Med. Eng. Technol.* 25(3):118-123. [J] DOI 10.1080/03091900110052441 (verified).
- Yang, C.-H., Yang, C.-H., Chuang, L.-Y. & Truong, T.-K. (2001). *Proc. IMechE H* 215(3):325-331. [J] DOI 10.1243/0954411011535920 (verified).
- Luo, C.-H. & Fuh, D.-T. (2001). IEEE EMBS 23rd conf., pp. 684-686. [C] DOI 10.1109/iembs.2001.1019028 (verified).
- Wu, C.-M. & Luo, C.-H. (2002). *J. Med. Eng. Technol.* 26(5):202-207. [J] DOI 10.1080/03091900210156904 (verified).
- Fuh, D.-T. & Luo, C.-H. (2002). *Biomed. Eng. Appl. Basis Commun.* [J] DOI 10.4015/s1016237202000036 (verified).
- Yang, C.-H., Chin, L.-C. & Hsieh, S.-C. (2003/2004). IEEE EMBS APBME. [C] DOI 10.1109/apbme.2003.1302663 (verified).
- Yang, C.-H., Chuang, L.-Y., Yang, C.-H. & Luo, C.-H. (2003). *IEEE TNSRE* 11(4):463-469. [J] DOI 10.1109/TNSRE.2003.819905 (verified).
- Yang, C.-H., Chuang, L.-Y., Chen, S.-C. & Liang, C.-K. (2005). *Biomed. Eng. Appl. Basis Commun.* [J] DOI 10.4015/s1016237205000408 (verified).
- Yang, C.-H., Jin, L.-C. & Chuang, L.-Y. (2006). *Med. Eng. Phys.* 28(9):925-931. [J] DOI 10.1016/j.medengphy.2005.12.007 (verified).
- Yang, C.-H. (2006). *IEICE Trans. Fundamentals* E89-A(7):1995. [J] DOI 10.1093/ietfec/e89-a.7.1995 (verified).
- Yang, C.-H. et al. (2007). *J. Inf. Sci. Eng.* 23(5). [J] DOI 10.6688/jise.2007.23.5.20 (verified).
- Yang, C.-H. (2000). *J. Chinese Inst. Eng.* [J] DOI 10.1080/02533839.2000.9670595 (verified).
- Luo, C.-H. & Hsieh, M.-C. (1999). IEEE EMBS. [C] DOI 10.1109/iembs.1999.802743 (verified).

**Neural and machine-learning decoders**
- Hill, D. (1992). Temporally processing neural networks for Morse code recognition. *Perspectives in Neural Computing*, pp. 180-197. [C/chapter] DOI 10.1007/978-1-4471-1833-6_11 (verified).
- Fu, H.-C., Lin, Y.-T. & Pao, H.-T. (1993). Neural nets for radio Morse code recognizing. *Proc. SPIE* 1965:334-345. [C] DOI 10.1117/12.152533 (verified).
- Zhou, X.-N., Li, G.-J., Jiang, Y. & Zeng, L. (2010). ICFCC 2010, V3-335-338. [C] DOI 10.1109/icfcc.2010.5497606 (verified).
- Li, G., Lin, J. & Zhou, X. (2012). FSKD 2012, pp. 1929-1933. [C] DOI 10.1109/fskd.2012.6233844 (verified).
- Li, G. J., Zhou, X. N., Liu, N. Q. & Li, S. H. (2012). *Appl. Mech. Mater.* 155-156:435-439. [C] DOI 10.4028/www.scientific.net/amm.155-156.435 (verified).
- Wang, Y., Sun, Z. & Jia, K. (2016/2017). *Smart Innovation, Systems and Technologies*, pp. 235-242. [C] DOI 10.1007/978-3-319-50209-0_29 (verified).
- Wei, Z., Jia, K. & Sun, Z. (2017). SIST 82:185-191. [C] DOI 10.1007/978-3-319-63859-1_24 (verified).
- Dey, S., Chugg, K. M. & Beerel, P. A. (2018). Morse code datasets for machine learning. ICCCNT 2018. [C] DOI 10.1109/icccnt.2018.8494011 (verified); arXiv 1807.04239.
- Wang, X., Zhao, Q., Ma, C. & Xiong, J. (2018). Automatic Morse code recognition under low SNR. MECAE 2018, *Adv. Eng. Res.* 149:219-223 (Gao et al. cite pp. 234-239). [C; accessed] DOI 10.2991/mecae-18.2018.46 (verified).
- Yuan, Y., Sun, Z., Wei, Z. & Jia, K. (2019). DeepMorse. *IEEE Access* 7:80577-80587. [J; abstract] DOI 10.1109/access.2019.2923084 (verified).
- Li, W. & Wang, K. (2019). ICICAS 2019, pp. 488-491. [C; not accessed] DOI 10.1109/icicas48597.2019.00107 (verified).
- Scholl, S. (2019). arXiv 1906.04459. [P] DOI 10.48550/arxiv.1906.04459 (verified).
- Li, W., Wang, K. & You, L. (2020). MorseNet. *IEEE Access* 8:161005-161017. [J; abstract] DOI 10.1109/access.2020.3020860 (verified).
- You, L., Li, W., Zhang, W. & Wang, K. (2020). *J. Electronics & Information Technology* 42(11):2643-2648. [J; not accessed; DOI not found]
- Gao, Z.-B., Zhang, Y., Su, S. & Liu, J. (2022). Research Square preprint. [P; accessed] DOI 10.21203/rs.3.rs-1988996/v1 (verified).
- Wei, Z., Li, Z. & Han, S. (2023). YFDM. *Sci. Rep.* 13:20614. [J; accessed via PMC] DOI 10.1038/s41598-023-48030-7 (verified).
- Li, Z., Wei, Z. & Han, S. (2023). YOLO-SVTR. *Proc. SPIE* (SPCS 2023). [C; abstract] DOI 10.1117/12.3012226 (verified).
- Win, A. & San, K. K. (2023). IEEE ICCA 2023, pp. 393-398. [C; abstract] DOI 10.1109/icca51723.2023.10181830 (verified).
- Wang, X., Leng, X. & Xu, G. (2024/2025). arXiv 2410.19180; LNEE pp. 347-355. [P/C] DOIs 10.48550/arxiv.2410.19180 and 10.1007/978-981-96-2432-4_28 (verified).
- Wang, X. et al. (2020). Maritime optical Morse recognition. *Appl. Sci.* 10(4):1227. [J; out of radio scope; identified] DOI 10.3390/app10041227 (verified).

**Competitions and datasets**
- IEEE DataPort (2020). Morse Code Symbol Classification competition. [Comp] DOI 10.21227/mam3-kp03 (verified).
- Kaggle in-class "Morse Learning Machine v1" (2014-2015). [Comp; via organiser blog] https://ag1le.blogspot.com/2015/01.

**Software, blogs and trade magazines (no DOIs)**
- fldigi source (w1hkj GitHub mirror, v4.1.23).
- ggmorse.
- CW Skimmer and Morse Expert pages.
- RBN documentation.
- N6TV Dayton 2012 slides.
- N2WQ/rbn-spot-analytics.
- AG1LE blog posts (2012-2020).
- Hamfist (101 Things).
- e04/web-deep-cw-decoder.
- n9bc/DeepFist.
- Hugging Face whisper-small-morse.
- *Ham Radio Today* Jan and Apr 1983.
- *QEX* Nov/Dec 2024 TOC.
- MFJ-461 manual.
- All URLs as cited inline above.

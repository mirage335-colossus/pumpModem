# Morse code usage today, prevalence relative to other amateur modes, and checks of the project's background premises

Research strand 70 (usage and prevalence). Compiled 2026-12-17 by a research subagent for the Morse
decoder project. Durable research material: keep, correct and cross-reference; do not prune.

Scope: where and how Morse (CW) is used in 2026; how common it is relative to PSK31, FT8 and SSB
over 1998-2026; typical speeds and sending methods; a corrected spectral/power-efficiency
comparison; and verdicts on four user premises. Out of scope (other strands): timing
measurements (10), human cognition (20), channel physics (30), decoder algorithms and
evaluations (40), content/language models (50), datasets (60).

Labels used for every number: **measured** (counted from data by the source or by this note's
own scripts), **derived** (arithmetic on measured or published values), **theoretical** (model
calculation with stated assumptions), **anecdotal** (individual report or opinion).
Source classes: peer-reviewed; standard/regulation; statistics page/dataset; trade magazine;
hobbyist web/forum; search-result summary (a search engine summary that was not fetched and
read in full by this researcher; treat as lower confidence). All web sources accessed
2026-12-17 unless stated. Full bibliographic entries, classes and DOI checks are in the
source register (section 8).

Own calculation programs and outputs (stdlib Python, run with `python3 -I`):

- `/home/user/___quick/p/_cur/dataPump/pumpModem/_ref/decoder-Morse_code/Opus-5.5/calculations/70-clublog_mode_shares.py` and `.out.txt` (measured annual mode shares from Club Log's public `modes.csv`; input sha256 recorded in the output).
- `/home/user/___quick/p/_cur/dataPump/pumpModem/_ref/decoder-Morse_code/Opus-5.5/calculations/70-rbn_day_speed_distribution.py` and `.out.txt` (measured CW speed distributions from two Reverse Beacon Network daily archives; sha256 recorded).
- `/home/user/___quick/p/_cur/dataPump/pumpModem/_ref/decoder-Morse_code/Opus-5.5/calculations/70-mode_efficiency.py` and `.out.txt` (theoretical PARIS timing, simulated 99 % occupied bandwidth, derived spectral efficiency and Eb/N0).

The raw downloads (Club Log CSV, RBN zips, PDFs) were temporary and are not retained; the
outputs above carry the distilled numbers and provenance. Club Log's `modes.csv` is revised as
late logs arrive, so the exact snapshot is identified only by its sha256.

---

## 1. Do the user's four background premises hold?

### Takeaway
(a) Contradicted: in every mode-share dataset found (2006-2026), CW was far more common than
PSK31, both before FT8 (Club Log: CW roughly 3-9 times PSK depending on weighting) and now
(CW about 140 times PSK in 2025). (b) Contradicted as stated: CW at any speed carries about
0.1 bit/s/Hz (theoretical), which is the same order of magnitude as PSK31 but about 3-5 times
lower. On energy per bit the range runs from roughly equal to about 7-10 dB worse than PSK31,
depending on the CW copy threshold assumed. (c) Supported qualitatively but not quantified:
decoder documentation, RBN operating guidance and the assistive-technology literature all say
irregular timing defeats conventional decoders, but no user survey or measured hand-sent miss
rate was found. (d) Supported as a common practice but its prevalence is unquantified: US rules
provide for automatic CW identification of at most 20 WPM, and microcontroller-based repeater
controllers default to CW IDs at 18-20 WPM. No census of CW versus voice repeater IDs was found.

### Cited Findings
- **(a) PSK31 versus Morse, post-FT8 (measured).** In Club Log uploads by QSO date, calendar 2025 (all bands), CW was 17.27 % of 94.9 million QSOs and PSK 0.12 %. CW/PSK = 143. In the partial year 2026 (to 2026-12-08) the figures are CW 16.40 % and PSK 0.09 %. On Monday-Thursday only, which removes most weekend contests, the 2025 figures were CW 10.81 % and PSK 0.06 % — [Club Log modes.csv](https://clublog.org/modes.csv), via own script `70-clublog_mode_shares.py`.
- **(a) PSK31 versus Morse, pre-FT8 (measured).** Club Log, all days: CW was 40.8 % versus PSK 6.1 % in 2011, and 40.6 % versus 4.6 % in 2016 (CW/PSK 6.7-8.9 for 2011-2016). Mon-Thu only: CW 38.1 % versus PSK 11.4 % in 2011, and 37.1 % versus 7.3 % in 2016 (CW/PSK 3.3-5.1). The median of daily shares in 2011 was CW 37.8 % and PSK 10.6 % — [Club Log modes.csv](https://clublog.org/modes.csv) (own script).
- **(a) 2006-2010 (measured, read approximately from a chart).** G7VJR's 60-day moving-average chart of modes logged in Club Log, 2006-2021, shows CW between about 35 % and 52 % throughout 2006-2016. PSK starts near 4-6 % in 2006 and peaks around 12-14 % in 2009-2011, never approaching CW. Mode-specific contests were removed from some of these charts — [G7VJR 2021 activity report](https://g7vjr.org/2021/03/club-log-activity-report-2021-update/), [chart image](https://g7vjr.org/wp-content/uploads/2021/03/clublog-2006-2021.png).
- **(a) Other data (measured).** POTA QSOs: CW was 19 % in 2025 (about 2.96 million QSOs, derived from 19 % of 15.56 million). Digital modes (FT8, FT4 and others) were 21 % and phone 60 %. POTA publishes no PSK31 share — [POTACAT POTA statistics](https://potacat.com/pota-statistics/) (third-party compilation of the POTA database). RBN on 2026-11-17 archived 467,270 CW spots and 41 PSK31 spots. This mainly reflects skimmer configuration, not on-air prevalence — own script `70-rbn_day_speed_distribution.py` on [RBN archive](https://data.reversebeacon.net/rbn_history/20261117.zip).
- **(b) Spectral efficiency (theoretical).** Under the PARIS convention CW sends WPM/10 characters per second. At a first-order entropy of 4.1 bit/char that is 0.41 x WPM bit/s. The ITU necessary bandwidth is 5 x WPM/1.2 Hz, so efficiency is about 0.10 bit/s/Hz at every speed (0.102 at 25 WPM in 100 Hz). PSK31 sends 31.25/6.5 = 4.81 char/s, giving 19.7 bit/s, in 62.5 Hz (0.32 bit/s/Hz) or in the simulated 99 % OBW of 46 Hz (0.43). Its raw channel efficiency is 0.50 bit/s/Hz. FT8 gives 0.10-0.12 and RTTY about 0.10 — own `70-mode_efficiency.py`, with inputs from [ITU-R SM.1138-3](https://www.itu.int/dms_pubrec/itu-r/rec/sm/R-REC-SM.1138-3-201910-I!!PDF-E.pdf), [G3PLX PSK31 paper](https://det.bi.ehu.es/jtpjatae/pdf/p31g3plx.pdf) and [Franke, Somerville & Taylor 2020](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf).
- **(b) Energy efficiency (derived from published thresholds).** Eb/N0 required for the information bits: FT8 about 5.3 dB and PSK31 about 9-11 dB. Human-copied CW comes out at 9-19 dB on a peak (key-down) basis, depending on which published copy threshold (-12 to -18 dB in 2500 Hz) is assumed and at what speed. Siwiak & Pontius (QST Dec 2013, corrected 2014) model PSK31 as about 4.8 dB more sensitive than CW in the receiver, with 2.3 dB more average power at equal PEP, roughly +7 dB in total — [Siwiak & Pontius](https://www.k0nr.com/wordpress/wp-content/uploads/2025/03/Mode-sensitivity-2013-Dec-QST-Siwiak-Pontius-1.pdf), [PA3FWM tech note](http://www.pa3fwm.nl/technotes/tn09b.html), own `70-mode_efficiency.py`.
- **(c) Usage-side evidence on decoders and irregular sending (qualitative).** An amateur SDR Morse decoder manual (2002) says correct decoding of amateur-band CW proved difficult and attributes this mainly to bad keying habits. It reports that short inter-character gaps merge characters and that inconsistent word spacing fragments or fuses words — [5B4AZ lhpsdr Morse decoder manual](https://www.qsl.net/5/5b4az/pkg/hpsdr/lhpsdr/doc/morse/morse.html) (hobbyist web). RBN guidance asks for good CW, warns that errors cause mis-spots and half-spaces next to the callsign cause trouble, and requires the callsign to be repeated 2-4 times — [N4ZR, How to get spotted by the RBN](https://www.reversebeacon.net/pages/How+to+get+spotted+by+the+RBN+44). N6TV's 2018 Contest University slides advise sending at one consistent speed for skimmers — [N6TV slides](https://www.contestuniversity.com/wp-content/uploads/2018/05/4.-N6TV-CW-and-RTTY-Skimmers-and-the-Reverse-Beacon-Network.pdf). The assistive-technology literature states that conventional Morse recognition needs a stable typing rate, which is a major obstacle for disabled users — [Yang et al. 2000, abstract via RePEc](https://ideas.repec.org/a/eee/matcom/v54y2000i1p23-32.html) (peer-reviewed; abstract only).
- **(d) Automatic CW IDs (regulation and vendor defaults).** 47 CFR 97.119(a) requires identification at least every 10 minutes and at the end of a communication. Section 97.119(b)(1) allows CW identification and limits an automatic identification device to 20 WPM — [47 CFR 97.119 (LII)](https://www.law.cornell.edu/cfr/text/47/97.119). Controller defaults reported in manuals: RC-100 CW ID at 18 WPM with a 500 Hz tone; Yaesu DR-1 at 20 WPM; Arcom RC210 programmable 5-50 WPM and 0-3500 Hz. The NHRC-2 controller is a PIC16C84 whose firmware generates the CW. Open-source Arduino and Raspberry Pi controllers use 10-minute ID timers at about 20 WPM — search-result summary of [repeater-builder RC-100 manual](https://www.repeater-builder.com/mcc/pdfs/rc-100-man-v3_7.pdf), [NHRC-2 manual](https://www.repeater-builder.com/nhrc/manuals/obsolete/nhrc-2-manual-reva.pdf), [Arcom RC210 manual page](https://www.manualslib.com/manual/1277049/Arcom-Rc210.html?page=47), [Yaesu DR-1 manual page](https://www.manualslib.com/manual/790599/Yaesu-Dr-1.html?page=31), [rptr-ctrl-pi](https://github.com/kodetroll/rptr-ctrl-pi), [Arduino Repeater Controller 2](https://github.com/banding/Arduino-Repeater-Controller-2) (not individually fetched).

### Inferences
- Premise (a) may come from PSK31's prominence among sound-card *keyboard* modes. In Club Log's Mon-Thu data PSK exceeded RTTY on ordinary weekdays (2011: 11.4 % versus 5.1 %), whereas RTTY led overall because of RTTY contests. "PSK31 was the most common keyboard digital mode before FT8" is supported. "PSK31 was more common than Morse" is not.
- Club Log over-represents DXers, contesters and computer-logging operators. Even so, the pre-FT8 gap (CW 3-9 times PSK) is too large for a plausible selection bias to reverse. Casual PSK31 rag-chewers could be under-represented, but no dataset shows them outnumbering CW QSOs.
- For a decoder project the correct framing is this: CW is today the second most-logged amateur HF mode after FT8 in Club Log, roughly level with phone. It is a large minority in POTA (about 1 in 5 QSOs) and is dominant on the RBN. Its absolute logged volume has been flat through the FT8 era, while PSK31 has nearly vanished.
- Premise (b) is better stated as follows. CW's spectral efficiency is of the same order as PSK31, RTTY and FT8 (all about 0.1-0.5 bit/s/Hz) but about 3-5 times below PSK31. Its energy efficiency per bit is not better than PSK31 and is several dB worse than FT8.

### Gaps
- No pre-2006 mode-share data comparing PSK31 and CW were found, so 1998-2005 is unclear (see section 2).
- No user surveys, and no measured detection rates for hand-sent versus keyer-sent CW on the RBN or in any decoder, were found. Premise (c) therefore rests on qualitative statements. Decoder evaluations belong to strand 40.
- No census of repeater identification methods (CW versus synthesized voice versus digital) was found. Premise (d)'s word "often" is unquantified.

---

## 2. How common is CW relative to PSK31, FT8 and SSB over 1998-2026, and what biases affect the data?

### Takeaway
Club Log, the only long multi-mode series found, shows CW and phone each near 40 % of logged
QSOs from 2006 to 2016, with PSK31 peaking around 10-14 % in 2009-2011. FT8 (2017) displaced
phone, RTTY, PSK and JT modes in share. By 2025 FT8+FT4 made up about 63 % of the total, CW
17 %, phone 17 % and PSK 0.1 %, while CW's absolute logged QSOs stayed roughly flat at
16-20 million per year. Contests still draw about 8,300-8,400 CQ WW CW logs per year against
about 10,100-10,600 SSB logs. POTA is phone-heavy, with CW at 14-20 % of QSOs. Every source
carries a selection bias.

### Cited Findings
- **Club Log annual shares, all days (measured, own script; QSO-date basis; download of 2026-12-17).** Phone/CW/PSK/RTTY/FT8/FT4/Other, in %:
  - 2011: 40.2/40.8/6.1/10.7/0/0/2.2 (42.8 M QSOs)
  - 2013: 39.3/41.0/5.8/9.9/0/0/4.0
  - 2016: 36.6/40.6/4.6/9.2/0/0/8.9
  - 2017: 29.9/35.6/3.3/7.5/15.3/0/8.5
  - 2018: 21.2/27.6/1.5/5.0/43.7/0/1.0
  - 2020: 16.4/21.7/0.40/3.5/51.0/5.6/1.4 (91.0 M)
  - 2023: 16.0/17.2/0.14/2.5/54.8/8.4/1.0 (107.9 M)
  - 2025: 16.7/17.3/0.12/2.6/55.3/7.4/0.7 (94.9 M)

  Source: [Club Log modes.csv](https://clublog.org/modes.csv).
- **Club Log absolute CW QSOs (measured).** 17.5 M (2011), 19.7 M (2013), 18.4 M (2016), 17.0 M (2017 and 2018), 15.7 M (2019), 19.8 M (2020), 18.5 M (2023 and 2024), 16.4 M (2025). PSK fell from 2.60 M (2011) through 0.90 M (2018) to 0.11 M (2025). RTTY fell from 4.57 M to 2.50 M — [Club Log modes.csv](https://clublog.org/modes.csv) (own script).
- **Club Log Mon-Thu shares (measured; fewer contests).** 2011: phone 42.1 %, CW 38.1 %, PSK 11.4 %, RTTY 5.1 %. 2016: phone 35.6 %, CW 37.1 %, PSK 7.3 %, Other 16.0 % (JT65/JT9 era). 2025: FT8 68.3 %, FT4 8.7 %, phone 11.3 %, CW 10.8 %, PSK 0.06 %. On non-contest weekdays FT8 dominance is therefore stronger, and CW's share is larger at weekends (contests) — [Club Log modes.csv](https://clublog.org/modes.csv) (own script).
- **Club Log biases (stated by the operator).** Only computer-logged uploads are included, mostly from HF DXers. The most recent month is incomplete. About 22,000 users uploaded in 2018, against the author's guess of about 60,000 active amateurs. FT8 users are more likely to upload. Users with at least one QSO in 2018: FT8 14,200, CW 13,900, phone 18,000, out of about 22,000 in all. Typical QSOs per active callsign were 620 CW, 558 SSB and 372 data in 2015, and 500 CW, 300 SSB and 1,700 data in 2020 — [G7VJR 2019](https://g7vjr.org/2019/03/proportion-of-modes-used-on-the-air-2018-update/), [G7VJR 2021](https://g7vjr.org/2021/03/club-log-activity-report-2021-update/) (statistics blog).
- **Late-upload effect (derived).** In January 2018 Club Log reported 32 M QSOs for 2017, of which 4.8 M (15 %) were FT8. The 2026 CSV gives 47.8 M for 2017, of which 7.32 M (15.3 %) are FT8. Totals grew about 49 % through later uploads while shares held — [ARRL News 2018-01-22](https://www.arrl.org/news/mode-usage-evaluation-2017-was-the-year-when-digital-modes-changed-forever), [Club Log modes.csv](https://clublog.org/modes.csv).
- **Club Log weekly DX report, 8-15 Dec 2026 (search-result summary).** FT8 67.97 % (768,052 QSOs), CW 14.51 %, SSB 10.25 %, PSK 0.03 % — [Club Log DX report](https://clublog.org/dxreport.html) (not fetched; rolling one-week window).
- **LoTW (organizational statements).** ARRL reported over 2.3 M FT8 QSOs uploaded to LoTW in one month in spring 2018. Total QSOs were up 1.2 M on the year, SSB and CW were down about 10 %, and RTTY, PSK and other WSJT modes saw the real decrease (no figures given) — [ARRL News 2018-05-17](https://www.arrl.org/news/ft8-activity-bumping-up-at-some-expense-to-other-modes). No official LoTW mode-share table was found. One LoTW-list poster reported (anecdotal, search-result summary) that FT8 QSOs are confirmed 77 % of the time, against 14-50 % for CW across decades. This illustrates that computer modes are over-represented in online-confirmation data — [ARRL-LoTW group](https://groups.arrl.org/g/ARRL-LoTW/message/31437) (not fetched).
- **RBN (spotting network; sees CW and, by separate stream, FT8; never SSB).** During the RBN's FT8 beta, one US test node on two weekdays in May (year not stated on the page; probably 2018) produced 26,318-29,298 FT8 spots (86-87 %) against 4,294-4,370 CW spots (13-14 %) — [RBN FT8 announcement](https://www.reversebeacon.net/pages/FT8+Announcement+40). The archives omit FT8. On 2026-11-17 there were 468,615 spots from 273 skimmers: CW 99.7 %, RTTY 0.3 %, PSK31 41 spots, and 8,554 distinct CW callsigns spotted (measured, own script). On 2026-11-29 (CQ WW CW Sunday) there were 7.90 M spots from 300 skimmers and 41,270 distinct CW callsigns (measured) — [RBN archives](https://data.reversebeacon.net/rbn_history/). RBN CW spots in CQ WW CW weekends ran 5.74 M (2013) to 7.09 M (2015); ARRL DX CW ran 3.92-5.54 M (2014-2018) (measured by N6TV) — [N6TV 2018](https://www.contestuniversity.com/wp-content/uploads/2018/05/4.-N6TV-CW-and-RTTY-Skimmers-and-the-Reverse-Beacon-Network.pdf).
- **Contest logs (measured, organizer reports).** CQ WW in 1948: 559 CW logs against 158 phone logs — [CQ WW 2024 CW results](https://cqww.com/results/2024_cq_ww_dx_cw_results.pdf), [funkwelt.net](https://www.funkwelt.net/en/cq-ww-history-biggest-contest/). In 2014: SSB 8,280 logs; CW 7,524 by 13 Dec 2014 (provisional) — [CQ WW blog Dec 2014](https://cqww.com/blog/2014/12/). In 2024: CW 8,313 logs (5,409,004 QSOs) against SSB 10,098 (a record) — [CQ WW 2024 CW](https://cqww.com/results/2024_cq_ww_dx_cw_results.pdf), [CQ WW 2024 SSB](https://cqww.com/results/2024_cq_ww_dx_ssb_results.pdf). In 2025: SSB 10,576 (a record) and 19,005 in both modes, so CW was about 8,429 (derived) — [funkwelt.net](https://www.funkwelt.net/en/cq-ww-history-biggest-contest/) (hobbyist web). That author links rising log counts from 2009 to CW Skimmer/RBN (an opinion, not shown causally). ARRL DX Phone logs: 3,527 (2020), 3,737 (2021), 3,976 (2022), 4,844 (2023), 5,193 (2024, a record), 4,646 (2025) — [ARRL DX Phone 2025 QST results](https://contests.arrl.org/ContestResults/2025/DX-Phone-2025-FinalQSTResults.pdf), [2024 results](https://contests.arrl.org/ContestResults/2024/DX-Phone-2024-FinalQSTResults.pdf).
- **POTA mode shares of QSOs, phone/digital/CW (measured; third-party compilation of the public POTA database, data to 2026-12-02).**
  - 2018: 50/16/34
  - 2019: 67/13/20
  - 2020: 73/11/16
  - 2021: 71/13/16
  - 2022: 67/19/14
  - 2023: 64/20/15
  - 2024: 60/23/18
  - 2025: 60/21/19
  - 2026 (partial): 59/22/20

  Total QSOs: 0.49 M (2018), 3.09 M (2021), 15.56 M (2025) — [POTACAT](https://potacat.com/pota-statistics/).
- **NPOTA 2016 (anecdotal survey, search-result summary).** Of 58 activators, 91 % used SSB at some time, 45 % CW and 19 % a digital mode — [learnerassociates.net](https://learnerassociates.net/portableop/) (not fetched).
- **SOTA.** Only a VHF/UHF analysis was found: 88 % of QSOs above 50 MHz were FM, with CW and SSB lightly used — [K0NR, Looking at VHF/UHF SOTA Data](https://www.amateurradio.com/looking-at-vhf-uhf-sota-data/) (search-result summary).
- **DXpeditions (anecdotal; CWops president's reading of Club Log, a CW-advocacy newsletter).** A52A (2000): 82,000 QSOs, about 50/50 CW/SSB. 3B9C (2004): 153,000 QSOs, about 50/50. C82DX (2013): 58 % CW. FT4ZM (2014): about 50/50. Recent expeditions have mostly been one quarter to one third CW, about 5 % SSB and close to 70 % digital. One African DXpedition was 93 % digital. J51A made 256,000 QSOs, about one third digital and the rest split evenly between CW and SSB — [Solid Copy May 2026, p. 1-2](https://cwops.org/wp-content/uploads/2026/05/Solid-Copy_2026_May_FINAL.pdf). In 2018, 64 of 97 Club Log expedition logs used FT8, but FT8 was only 6.4 % of expedition QSOs that year (measured) — [G7VJR 2019](https://g7vjr.org/2019/03/proportion-of-modes-used-on-the-air-2018-update/).

### Inferences
- Bias directions: Club Log and LoTW over-weight computer-logging DXers and contesters (favouring FT8 and contest CW). RBN sees CW and FT8 but not SSB, and archives only CW/RTTY. POTA over-weights portable phone operators. Contest log counts measure participants, not QSOs. No single source estimates all-amateur on-air time by mode; triangulation is the best available.
- Across all sources CW ranks first or second among human-operated modes in contests and DX, and third (after phone and digital) in POTA. PSK31 is negligible everywhere since about 2019.
- The weekend excess of CW in Club Log (all-days 17 % against Mon-Thu 11 % in 2025) suggests that much current CW volume is contest and event operating. This is fast, highly formatted sending.

### Gaps
- 1998-2005: no quantitative mode-share data were found (Club Log's chart starts in 2006; no ARRL or other surveys were found). PSK31's adoption curve between its December 1998 introduction and 2006 is therefore unmeasured here.
- No official LoTW mode statistics were found, and no PSKReporter mode statistics were retrieved.
- The ARRL DX CW log-count series could not be extracted (the table is in an image in the CW results PDFs).
- No HF SOTA mode split was found. Club Log per-expedition charts were not accessed (dynamic pages).
- The search budget for this session was exhausted before PSKReporter, eQSL or further contest series could be checked.

---

## 3. History: PSK31's introduction and peak, FT8's arrival and effect, and licensing changes

### Takeaway
G3PLX introduced sound-card PSK31 in December 1998 as a live-QSO keyboard mode descended
explicitly from Morse's variable-length coding. In Club Log it peaked at roughly 10-14 % of
logged QSOs around 2009-2011, then declined through the JT65/JT9 years and collapsed after
FT8 (K9AN and K1JT, mid-2017). International Morse testing became optional on 5 July 2003
(WRC-03), and the US dropped its last Morse exam on 23 February 2007. Club Log shows no visible
fall in CW's share in 2006-2016, and its absolute CW volume has been flat for 15 years. That
is not proof that licensing changes had no effect, because no counterfactual exists.

### Cited Findings
- **PSK31 design (primary).** G3PLX describes PSK31 as a radio-teletype mode for live contacts. Varicode is presented as a logical extension of Morse code. Mean code length including the '00' gap is 6.5 bits/char, the symbol rate is 31.25 Bd (derived from an 8 kHz DSP clock), and it supports a typing speed of about 50 WPM. The demodulator filter can be 62.5 Hz wide at the -50 dB points, and transmitter distortion products at +/-45 Hz should sit about 36 dB below PEP — [Martinez (G3PLX), "PSK31: A new radio-teletype mode with a traditional philosophy"](https://det.bi.ehu.es/jtpjatae/pdf/p31g3plx.pdf) (trade-magazine article; copy hosted by a university page).
- **PSK31 date (secondary).** PSK31 was introduced to the wider community in the December 1998 RadCom — [NN7F, TAPR DCC 2013 "High Performance BPSK31"](https://files.tapr.org/meetings/DCC_2013/DCC2013-BPSK31-NN7F.pdf) (search-result summary), [ARRL PSK31 introduction](https://www.arrl.org/psk31-an-introduction-to-narrowband-digital) (search-result summary). QST covered it in April 1999 — [The "New" HF Digital Modes - PSK31, QST Apr 1999](http://www.arrl.org/files/file/Technology/tis/info/pdf/49950.pdf) (identified, not accessed).
- **PSK peak and decline (measured, approximate chart reading plus CSV).** PSK was about 4-6 % in 2006, about 12-14 % at its 2009-2011 peaks, about 5-6 % by 2015-2016, and under 1 % after 2019 — [G7VJR chart 2006-2021](https://g7vjr.org/wp-content/uploads/2021/03/clublog-2006-2021.png). CSV annual: 6.1 % (2011), 4.6 % (2015), 1.46 % (2018), 0.12 % (2025) — [Club Log modes.csv](https://clublog.org/modes.csv).
- **FT8 (primary and organizational).** FT8 was released in WSJT-X 1.8.0 release candidates in 2017 and developed by K9AN and K1JT. It is 8-tone FSK with 6.25 Hz spacing (about 50 Hz wide), a QSO takes about one minute, and it is about four times faster than JT65/JT9. By the end of 2017 it had overtaken CW and SSB in Club Log share — [ARRL News 2018-01-22](https://www.arrl.org/news/mode-usage-evaluation-2017-was-the-year-when-digital-modes-changed-forever), [G7VJR 2018](https://g7vjr.org/2018/01/proportion-of-modes-used-on-the-air-2017-update/). Protocol details: 77 information bits, a 14-bit CRC and a (174,91) LDPC code. The AWGN decode threshold (50 % probability, 2500 Hz reference) is -20.8 dB without a priori information and -22.7 dB with maximum AP. FT4 is -17.5 dB in AWGN — [Franke, Somerville & Taylor, QEX Jul/Aug 2020](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf) (technical trade journal).
- **FT8's effect (measured).** Between 2016 and 2018 Club Log shares changed as follows: phone 36.6 to 21.2 %, CW 40.6 to 27.6 %, PSK 4.6 to 1.5 %, RTTY 9.2 to 5.0 %, Other (JT65/JT9 and so on) 8.9 to 1.0 %. Absolute CW QSOs barely changed (18.4 M to 17.0 M). PSK fell 57 % (2.08 M to 0.90 M) — [Club Log modes.csv](https://clublog.org/modes.csv) (own script). G7VJR concluded from the 2018 data that FT8 had taken some activity from other modes in absolute terms — [G7VJR 2019](https://g7vjr.org/2019/03/proportion-of-modes-used-on-the-air-2018-update/).
- **WRC-03 (search-result summary of ITU documents).** WRC-03 ended on 4 July 2003. Revised RR 25.5, in force from the next day, lets each administration decide whether amateur applicants must demonstrate Morse — [ITU WRC-03 documents](https://www.itu.int/dms_pub/itu-r/oth/0a/06/R0A060000670001MSWE.docx). ITU-R M.1544-1 states that Morse ability is not a minimum qualification — [ITU-R M.1544-1](https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1544-1-201509-I!!PDF-E.pdf) (standard; search-result summary).
- **USA (regulation, fetched).** FCC 06-178 in WT Dockets 04-140 and 05-235 was adopted on 15 Dec 2006 and released on 19 Dec 2006. It was published at 72 FR (No. 15) on 24 Jan 2007 and took effect on 23 Feb 2007. It removed the 5 WPM telegraphy examination (Element 1) for General and Amateur Extra — [Federal Register E7-729](https://www.govinfo.gov/content/pkg/FR-2007-01-24/html/E7-729.htm).
- **UK (search-result summary).** The Morse requirement was reduced to 5 WPM in 2001, and compulsory Morse ended in July 2003 — [RSGB licensing history](https://rsgb.org/main/?p=19701).
- **CW after the licensing changes (measured, Club Log).** The CW share stayed at about 35-50 % (60-day average, approximate chart reading) from 2007 to 2016, and annual CW QSOs stayed at 17-20 M in 2011-2025 — [G7VJR chart](https://g7vjr.org/wp-content/uploads/2021/03/clublog-2006-2021.png), [Club Log modes.csv](https://clublog.org/modes.csv). In POTA the CW share rose every year from a 2022 low of about 14 % to about 20 % in 2026 — [POTACAT](https://potacat.com/pota-statistics/).

### Inferences
- The FT8 transition affected PSK31 and RTTY much more than CW. CW's resilience is consistent with its contest, DX and POTA roles and with continued training (section 7). This is an inference: Club Log volume also depends on its user growth.
- The available data cannot separate the effect of licensing changes on CW from population growth, solar cycle and logging-site adoption.

### Gaps
- No time series of CW activity per licensed amateur spanning 2003/2007 was found.
- The WRC-03 text and the RSGB history were not fetched (search summaries only).
- The ITU "Varicode adopted as ITU Recommendation" item was identified but not accessed — [ARRL News](https://www.arrl.org/news/amateur-created-varicode-adopted-as-itu-recommendation).

---

## 4. Spectral and power efficiency of CW, PSK31, FT8 and RTTY (corrected comparison)

### Takeaway
Theoretical: CW's information rate and necessary bandwidth both scale with speed, so its
spectral efficiency stays at about 0.1 bit/s/Hz (first-order English entropy) at every speed.
That is similar to RTTY and FT8 and 3-5 times below PSK31. Practical keying shaping (5-8 ms
raised-cosine edges) gives a 99 % occupied bandwidth of about 85-125 Hz at 20-30 WPM,
consistent with ITU-R's 100 Hz for 25 WPM. PSK31's simulated 99 % OBW is about 46 Hz. In
energy per information bit FT8 needs about 5 dB Eb/N0 and PSK31 about 9-11 dB. Ear-copied CW
needs about 9-19 dB on a peak basis, with very wide uncertainty from operator skill, speed and
the copy criterion.

### Cited Findings
- **ITU necessary bandwidth (standard).** For A1A Morse, Bn = B x K, where B is the telegraph speed in baud and K = 5 for fading circuits or 3 for non-fading. The worked example is 25 WPM: B = 20, K = 5, Bn = 100 Hz, designator 100HA1AAN. This is retained in the October 2019 edition — [ITU-R SM.1138-3](https://www.itu.int/dms_pubrec/itu-r/rec/sm/R-REC-SM.1138-3-201910-I!!PDF-E.pdf).
- **Occupied bandwidths and designators (trade magazine).** CW 100 Hz (100HA1A), PSK31 62.5 Hz (62H5G1B, noise bandwidth 31.25 Hz), RTTY 250 Hz (250HF1B), JT65 175 Hz. CW at 20-25 WPM occupies nearly 100 Hz. Average power at 100 W PEP: CW 44 W (PARIS duty), PSK31 75 W, RTTY 95 W, JT65 100 W. Receiver sensitivities from 30 ARRL-Lab-measured transceivers combined with modulation theory: CW -135.0 dBm (95 % copy of PARIS groups at 9.2 dB above MDS in a 100 Hz ear ERB), PSK31 -139.8 dBm (+4.8 dB), RTTY -127.3 dBm (-7.7 dB). The authors note that limited-vocabulary DXpedition exchanges are copied below their 9.2 dB criterion — [Siwiak & Pontius, QST Dec 2013 (PSK31 corrected 11 Aug 2014)](https://www.k0nr.com/wordpress/wp-content/uploads/2025/03/Mode-sensitivity-2013-Dec-QST-Siwiak-Pontius-1.pdf).
- **Published threshold SNRs, 2500 Hz reference.**
  - FT8: -20.8 dB AWGN without AP and -18.6 dB on a mid-latitude disturbed channel (simulated). It fails on high-latitude moderate fading without AP (-8.6 dB), where FT4 does better (-12.2 dB) — [Franke et al. 2020](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf).
  - PSK31 -10 dB, RTTY -5 dB. CW by ear in ZRO satellite tests -18 dB (10 WPM digit groups repeated three times, about 0.54 bit/s). CW by software (RSCW, 12 WPM) -12 dB. JT65 -24 dB — [PA3FWM 2015](http://www.pa3fwm.nl/technotes/tn09b.html) (hobbyist/trade, adapted from *Electron*).
  - K9LA's own bench test: perfect copy at -2 dB in 250 Hz (-12 dB in 2500 Hz) of a signal keyed with an on/off switch, at an unstated speed. Compared with FT8 at -19 dB and JT65 at -23 dB for 100 % decoding — [K9LA 2018](https://k9la.us/Mar18_Above-the-MUF_Propagation_and_JT65-FT8_Advantages_over_CW.pdf) (anecdotal measurement).
  - A compilation gives CW -15 dB, FT8 -20 dB, FT4 -18 dB, JT65 -24 dB and SSB +10 dB — [KX4Z 2021 slides](https://qsl.net/nf4rc/2021/JS8FT8Talk.pdf) (search-result summary).
  - K0NR chose -12 dB for CW, noting that the literature spans about 10 dB and that operator skill shifts results by 3-6 dB — [K0NR 2025](https://www.k0nr.com/wordpress/2025/03/weak-signal-performance/) (hobbyist web).
- **PARIS timing (theoretical, own script).** Unit length is 1200/WPM ms, the unit rate is WPM/1.2 per second and characters/s = WPM/10 (6 characters per PARIS word including the space). At 4.1 bit/char (first-order entropy; Shannon 1951 gives F1 of about 4.03-4.14 bit) the rate is 0.41 x WPM bit/s, for example 8.2 bit/s at 20 WPM and 10.25 bit/s at 25 WPM. With long-range English redundancy (about 1.3 bit/char) it is 0.13 x WPM — `70-mode_efficiency.py`; [Shannon 1951](https://doi.org/10.1002/j.1538-7305.1951.tb01366.x).
- **Simulated 99 % occupied bandwidth (theoretical, own script; random English-like text, 140 s per case, two text seeds).**

  | Speed | Hard keying (aliasing-limited, indicative) | 2 ms edges | 5 ms edges | 8 ms edges |
  |---|---|---|---|---|
  | 20 WPM | 184 Hz | 126-139 Hz | 91-93 Hz | 83 Hz |
  | 25 WPM | 229 Hz | 146-150 Hz | 105 Hz | 91-94 Hz |
  | 30 WPM | 275 Hz | 175 Hz | 125 Hz | 85-87 Hz |

  Edges are raised-cosine with the stated 0-100 % transition time. With 5-8 ms edges, 98.6-99.5 % of power lies within +/-50 Hz. The 99 % OBW of on-off keying is not strictly monotonic because the 0.5 % tails fall among spectral lobes. PSK31 with cosine-shaped reversals and Varicode-like random data: 46 Hz — `70-mode_efficiency.py`.
- **Derived efficiency table (own script; information rate during transmission).**

  | Mode and threshold source | Rate | Bandwidth | Efficiency | Eb/N0 peak | Eb/N0 average |
  |---|---|---|---|---|---|
  | CW 25 WPM, -15 dB | 10.25 bit/s | 100 Hz | 0.102 bit/s/Hz | 8.9 dB | 5.3 dB |
  | CW 25 WPM, -12 dB | 10.25 bit/s | 100 Hz | 0.102 bit/s/Hz | 11.9 dB | 8.3 dB |
  | CW 25 WPM, Siwiak & Pontius 95 % random-group criterion | 10.25 bit/s | 100 Hz | 0.102 bit/s/Hz | 19.1 dB | 15.5 dB |
  | CW ZRO (by ear, 10 WPM with repeats) | 0.54 bit/s | 42 Hz | 0.013 bit/s/Hz | 18.7 dB | 15.1 dB |
  | CW machine RSCW 12 WPM | 4.9 bit/s | 50 Hz | 0.098 bit/s/Hz | 15.1 dB | 11.5 dB |
  | PSK31, information rate | 19.7 bit/s | 62.5 Hz | 0.315 bit/s/Hz | 11.0 dB | — |
  | PSK31, raw channel bits | 31.25 bit/s | 62.5 Hz | 0.50 bit/s/Hz | 9.0 dB | — |
  | RTTY | 24.9 bit/s | 250 Hz | 0.099 bit/s/Hz | 15.0 dB | — |
  | FT8, 77 bits per 12.64 s transmission | 6.09 bit/s | 50 Hz | 0.122 bit/s/Hz | 5.3 dB | — |
  | FT8, per 15 s slot | 5.13 bit/s | 50 Hz | 0.103 bit/s/Hz | 6.1 dB | — |

  The Shannon minimum Eb/N0 at these efficiencies is -1.1 to -1.4 dB. Peak and average Eb/N0 differ only for CW, through its 44 % PARIS duty cycle. "Peak" is the basis that matters for a PEP-limited transmitter — `70-mode_efficiency.py`.

### Inferences
- All human-oriented amateur keyboard and aural modes sit 7-20 dB above the Shannon bound. FT8 is closest because of its coherent LDPC coding and long integration.
- "Comparable spectral efficiency to PSK31" overstates CW. PSK31 carries about 4.8 char/s in about 46-62 Hz, while 25 WPM CW carries 2.5 char/s in about 90-105 Hz. That is a 3-5 times advantage for PSK31 per hertz.
- CW's practical advantages lie outside the AWGN efficiency metric. Copy by ear needs no computer. Its simple, robust bandwidth adapts to the operator's speed. It degrades gracefully under fading, because partial copy and human context let operators recover. Its limited-vocabulary exchanges can be copied below the strict random-text thresholds. These points are qualitative here; channel effects belong to strand 30 and cognition to strand 20.
- Derived comparison relevant to decoding: a standard FT8 exchange (two calls plus a locator, about 16 characters) takes 12.64 s on air. The same text in CW at 25 WPM takes about 6.4 s, but needs roughly 6-16 dB more SNR in 2500 Hz (CW thresholds of -15 to about -5 dB against FT8's -20.8 dB).

### Gaps
- No peer-reviewed measurement of human aural CW copy thresholds as a function of speed was retrieved here (strand 20 covers cognition). The CW thresholds above come from trade magazines and hobbyist sources, are at unclear or slow speeds, and differ by about 6 dB.
- No measured on-air channel-spacing statistics for CW or PSK31 were found, so practical spectral packing could not be compared.
- No published machine-CW threshold for modern skimmer-class decoders was found here (strand 40).

---

## 5. Typical speeds and sending methods in each setting

### Takeaway
Measured RBN data put everyday CQ CW at a median of about 22-24 WPM per callsign (central half
19-28 WPM, about 10 % at 15-16 WPM or slower). Contest CW runs about 30 WPM (CQ WW and ARRL DX
averages 29.4-30.8 WPM, 2013-2018 and 2026). Automatic senders are slower and regular: RBN
beacon spots have a median of 18-19 WPM, NCDXF beacons send at 22 WPM, US automatic IDs are
capped at 20 WPM (controller defaults 18-20), and aviation idents run at about 7 WPM. No
measurement of the hand-keyed versus keyer/computer proportion was found. The SKCC's roughly
31,600 manual-key member numbers show that a substantial hand-keying population exists.

### Cited Findings
- **Ordinary weekday, RBN 2026-11-17 (measured, own script).** 422,394 CW non-beacon spots (95 % CQ). Per-spot: mean 23.7 WPM, median 23, p10 17, p90 31. Per-callsign median: median 22, p25 19, p75 26, p10 15, p90 30. Of 8,554 callsigns, 10.9 % had a median of 15 WPM or less, 2.8 % of 12 WPM or less, and 10.9 % of 30 WPM or more — [RBN archive 20261117](https://data.reversebeacon.net/rbn_history/20261117.zip).
- **CQ WW CW Sunday, RBN 2026-11-29 (measured, own script).** 7.87 M CW spots: mean 30.8 WPM, median 30, p10 26, p90 36. Per-callsign medians for 41,270 calls: median 30, p10 24, p90 36. Only 1.5 % had a median of 15 WPM or less; 50 % had 30 WPM or more, and 4.8 % had 40 WPM or more — [RBN archive 20261129](https://data.reversebeacon.net/rbn_history/20261129.zip).
- **Five sampled weeks, Dec 2025 to Nov 2026, excluding six major CW contests (measured by a third party).** 16,703,487 CW spots from 110,003 callsigns. Per-callsign median 24 WPM and per-spot median 25 WPM. Half of callsigns sent at 19.5-28 WPM; about 10 % at 16 WPM or slower and about 10 % at 32 WPM or faster; 0.8 % of spots were at 40 WPM or faster. Continental medians: NA 23, EU 25 — [Amateur Radio Daily, 2026-12-08](https://daily.hamweekly.com/2026/12/median-callsign-reverse-beacon-network-sends-cw-24-wpm/). Original study at translatorcodemorse.com (commercial site, not accessed). Dataset [doi:10.5281/zenodo.24540914](https://doi.org/10.5281/zenodo.24540914) (DataCite DOI; resolves via doi.org handle API; Crossref returns 404 as expected for a DataCite DOI).
- **Contest averages (measured by N6TV from RBN).** CQ WW CW mean spot speed: 30.6 WPM (2013), 30.8 (2014), 30.7 (2015), 30.8 (2016), 30.8 (2017). ARRL DX CW: 29.6 (2014), 30.1 (2015), 29.9 (2016), 29.6 (2017), 29.4 (2018) — [N6TV 2018](https://www.contestuniversity.com/wp-content/uploads/2018/05/4.-N6TV-CW-and-RTTY-Skimmers-and-the-Reverse-Beacon-Network.pdf).
- **CWops / CWT.** Membership requires sponsors' judgment that the applicant can send and receive 25 WPM; there is no code test — [CWops FAQ](https://cwops.org/?p=28). The CWT 1-hour mini-tests run every Wednesday at 1300Z and 1900Z and every Thursday at 0300Z and 0700Z — [Solid Copy May 2026](https://cwops.org/wp-content/uploads/2026/05/Solid-Copy_2026_May_FINAL.pdf).
- **Manual keys.** SKCC participation centres on manual keys (straight key, bug, cootie/sideswiper). The club was founded in January 2006 and issued member number 25,000 on 14 Oct 2021 — [ARRL News 2021-10-25](https://www.arrl.org/news/straight-key-century-club-achieves-membership-milestone). The SKCC homepage listed 31,588 members (cumulative numbers issued) on 12 Nov 2026 — [SKCC](https://www.skccgroup.com/) (search-result summary). An instructor's report of teenage students using paddles, not straight keys, is anecdotal — [Solid Copy May 2026](https://cwops.org/wp-content/uploads/2026/05/Solid-Copy_2026_May_FINAL.pdf).
- **Automatic sending.** NCDXF/IARU beacons send the callsign at 22 WPM, then four 1-second dashes at 100 W, 10 W, 1 W and 0.1 W, once per band every 3 minutes — [NCDXF beacon schedule](https://www.ncdxf.org/Beacon/BeaconSchedule.html) (search-result summary). RBN beacon spots on 2026-11-17 numbered 44,858 (23,916 NCDXF), with p10 11, median 18 and p90 22 WPM (measured, own script). US automatic ID devices are limited to 20 WPM or less — [47 CFR 97.119](https://www.law.cornell.edu/cfr/text/47/97.119). For aviation, a VOR ident is about 7 words/min, repeated at least twice per minute — [ICAO Doc 8071 Vol I](https://caa.gov.lv/lv/media/1029/download) (see section 6).
- **Skimmer behaviour (operational guidance).** Skimmers estimate speed from characters, not gaps. Spots therefore describe CQ sending speed, not conversational QSO speed, and one CQ is counted by many skimmers — [Amateur Radio Daily 2026](https://daily.hamweekly.com/2026/12/median-callsign-reverse-beacon-network-sends-cw-24-wpm/). Skimmer runs many decoders 50 Hz wide, each with a 256-character buffer. Callsigns are validated against a pattern file and need 2-4 repetitions — [N4ZR](https://www.reversebeacon.net/pages/How+to+get+spotted+by+the+RBN+44).

### Inferences
- A decoder for "typical" amateur CW must cover at least 12-40 WPM, centred on 20-30 WPM, and include contest bursts of 35-45 WPM. Slow hand-keyed and training CW (5-15 WPM) is a minority of RBN-visible traffic (about 3-11 % of callsigns). It is probably under-represented on the RBN, because CQ-only spotting and validation favour clean, repeated callsigns.
- The settings differ in typical sending method:
  - contests and DXpeditions: mostly computer- or memory-keyer-sent (inference from consistent 30 WPM and contest-logger keying; no measurement found)
  - CWT and CWops: paddle/keyer or keyboard at 25 WPM or more
  - SKCC events: manual keys by rule
  - repeaters, beacons, navaids and satellites: firmware-timed, with near-ideal timing at fixed speeds.

### Gaps
- No measurement or survey of the share of hand-keyed (straight key or bug) versus electronic keyer versus computer-keyed CW in any setting was found.
- No data were found on slow-speed nets (for example FISTS or traffic nets) or conversational (non-CQ) QSO speeds. The RBN sees CQs only.
- SKCC numbers are cumulative issues, not active members, and the active fraction is unknown.

---

## 6. Where is Morse used outside human-to-human amateur QSOs (automatic IDs, beacons, aviation, satellites, maritime, military, assistive technology)?

### Takeaway
Automatic Morse survives mainly as identification: amateur repeater and beacon IDs (regulated
in the US at 20 WPM or less), propagation beacons (NCDXF at 22 WPM), aviation navaid idents
(about 7 WPM keyed tones such as 1020 Hz) and small-satellite CW telemetry beacons (13 of 68
CubeSat transmitters in 2009-2012). Commercial maritime CW ended in 1999. Morse remains an
assistive input method (Gboard since 2018, and a peer-reviewed adaptive-recognition literature
for users with motor disabilities). Current military use could not be researched in this
session.

### Cited Findings
- **Amateur automatic ID (regulation).** US stations must identify every 10 minutes or less and at the end of a communication. CW ID is permitted, at 20 WPM or less when an automatic device sends it — [47 CFR 97.119](https://www.law.cornell.edu/cfr/text/47/97.119) (eCFR blocked; Cornell LII copy).
- **Repeater controllers (vendor and project defaults; search-result summaries).** RC-100: 18 WPM at 500 Hz. RC-1000: 500 Hz tone. Yaesu DR-1: 20 WPM. Arcom RC210: 5-50 WPM, 0-3500 Hz. NHRC-2: a PIC16C84 microcontroller whose software does the CW sending. A PIC example uses a tone of about 565 Hz. Raspberry Pi and Arduino controllers default to a 600 s ID timer and about 20 WPM (50 ms dot). EchoLink's sysop help recommends a CW ID interval of 10 minutes or less — [RC-100](https://www.repeater-builder.com/mcc/pdfs/rc-100-man-v3_7.pdf), [RC-1000 tables](https://www.repeater-builder.com/mcc/rc-1000-code-tables.doc), [Yaesu DR-1](https://www.manualslib.com/manual/790599/Yaesu-Dr-1.html?page=31), [Arcom RC210](https://www.manualslib.com/manual/1277049/Arcom-Rc210.html?page=47), [NHRC-2](https://www.repeater-builder.com/nhrc/manuals/obsolete/nhrc-2-manual-reva.pdf), [picbasic forum](https://www.picbasic.co.uk/forum/archive/index.php/t-16332.html), [rptr-ctrl-pi](https://github.com/kodetroll/rptr-ctrl-pi), [Arduino-Repeater-Controller-2](https://github.com/banding/Arduino-Repeater-Controller-2), [EchoLink setup help](https://www.echolink.org/sc/help/gensetup.htm).
- **UK (search-result summaries).** Ofcom licence terms require identification of repeaters above 5 W ERP; the method and speed were not retrieved — [Ofcom amateur terms](https://www.ofcom.org.uk/__data/assets/pdf_file/0027/62991/amateur-terms.pdf) (PDF fetch returned HTML). A 2006 commentary on the former BR68 licence mentions a 20 WPM CW ID for data transmissions — [OARC wiki](https://wiki.oarc.uk/_media/first_impressions_of_ofcom_amateur_licence_statement_2006-07-04.doc). The RSGB ETCC administers repeater, gateway and beacon NoVs on Ofcom's behalf — [Ofcom FOI](https://ofcom.org.uk/siteassets/resources/documents/about-ofcom/foi/2023/october/agreement-between-ofcom-and-rsgb-to-administer-notices-of-variation-to-radio-amateurs).
- **Beacons.** NCDXF/IARU format as in section 5 — [NCDXF](https://www.ncdxf.org/Beacon/BeaconSchedule.html) (search-result summary). Early QST descriptions used 9-second dashes — [NCDXF QST part 1](https://mail.ncdxf.org/beacon/QSTpart1.pdf) (search-result summary). Beacon spots were 9.6 % of all RBN spots on 2026-11-17 (measured, own script).
- **Aviation (standard/manual).**
  - VOR identification speed: 7 words/min, repeated at least twice per minute (Annex 10 ref. 3.3.6.5).
  - ILS localizer identification tone: 1020 Hz +/-50 Hz.
  - DME identification: dot 0.1-0.16 s, dash 0.3-0.48 s.
  - Marker beacons: outer marker 400 Hz at 2 dashes/s; middle marker 1300 Hz with alternating dots and dashes.

  Source: [ICAO Doc 8071 Vol I, 4th ed. 2000, Manual on Testing of Radio Navigation Aids](https://caa.gov.lv/lv/media/1029/download) (copy hosted by Latvia's CAA). ITU-R SM.1138-3's VOR example includes a 1020 Hz keyed tone for continual Morse identification — [ITU-R SM.1138-3](https://www.itu.int/dms_pubrec/itu-r/rec/sm/R-REC-SM.1138-3-201910-I!!PDF-E.pdf).
- **Satellites (conference presentation).** In 2009-2012, 49 CubeSats carried 68 transmitters in total; 13 used CW, 26 AX.25 and 18 proprietary protocols — [Klofas 2013](https://www.klofas.com/papers/Klofas_Comm_Survey_Presentation.pdf). The 2008 survey (Klofas, Anderson & Leveque) covers earlier CubeSats — [Klofas et al. 2008](https://klofas.com/papers/CommSurvey-Bryan_Klofas.pdf) (identified, not accessed).
- **Maritime (search-result summaries).** On 1 Feb 1999 (GMDSS), 500 kHz ceased to be part of the international distress network — [GM3ZDH page](https://www.qsl.net/g/gm3zdh/maritime/morse-ceased.htm). The last US commercial Morse transmission is generally dated 12 July 1999 (KFS/KPH); sources disagree on the station, and KPH's own commercial service ended in 1997. The "Night of Nights" commemoration is held annually — [ARRL News 2014](https://www.arrl.org/news/night-of-nights-2014-marks-15th-anniversary-of-last-us-commercial-morse-operation), [NPS](https://www.nps.gov/pore/planyourvisit/events_nightofnights.htm).
- **Assistive technology.** Gboard Morse input launched on Android in May 2018 and on iOS in July 2018. It was co-designed with Tania Finlayson, a developer with cerebral palsy who communicates in Morse — [Google blog](https://blog.google/products-and-platforms/products/search/making-morse-code-available-more-people-gboard/) (search-result summary), [Engadget 2018-05-08](https://www.engadget.com/2018/05/08/google-brings-morse-code-to-gboard/) (search-result summary). It is currently English (US) only, on Android 5.0+. It works with TalkBack, Switch Access and external dot/dash switches, with configurable character and word timeouts — [Google support](https://support.google.com/accessibility/android/answer/9011881?hl=en) (fetched).
- **Assistive technology, peer-reviewed research on adaptive recognition of unstable, user-generated Morse.** Yang et al. (2000), *Math. Comput. Simul.* 54:23-32 — [doi:10.1016/s0378-4754(00)00180-4](https://doi.org/10.1016/s0378-4754(00)00180-4). Hsieh, Luo & Mao (2000), *IEEE Trans. Rehabil. Eng.* 8:405-413 — [doi:10.1109/86.867882](https://doi.org/10.1109/86.867882). Wu & Luo (2002), *J. Med. Eng. Technol.* 26:202-207 — [doi:10.1080/03091900210156904](https://doi.org/10.1080/03091900210156904). All three DOIs were verified on Crossref. A 2025 preprint, "Blink-to-Code", maps eye blinks to Morse — [arXiv 2508.09344](https://arxiv.org/html/2508.09344v2) (preprint; search-result summary).

### Inferences
- For a decoder, automatic senders are a large, clean and fixed-speed target class: repeaters, beacons and navaids at 7-22 WPM with tone frequencies of 400-1300 Hz or user-set. Human HF CW is faster and more variable. Assistive Morse is irregular by design, and its literature is directly relevant to "sloppy Morse" decoding (strand 40 should review it).
- Premise (d) holds in the sense that firmware-generated CW IDs are a standard, regulated feature of repeater controllers. How "often" repeaters use CW rather than voice IDs remains unmeasured.

### Gaps
- Current military and intelligence use of Morse was not researched: the web-search budget was exhausted before this topic was reached. It should be treated as unknown here, not as absent.
- ISED (Canada, RBR-4) and ACMA (Australia) identification rules, Ofcom's current repeater ID method and speed, and ICAO Annex 10's NDB identification text were not retrieved (the search budget was exhausted, or the documents were not accessible).
- No count of CW beacons among current amateur satellites after 2012 was found.

---

## 7. How large and active is the CW community (clubs, training, demographics)?

### Takeaway
CW-specific clubs are large and growing in cumulative numbers. SKCC has about 31,600 member
numbers (2026), LICW reports 8,200 to nearly 10,000 members (2026), CWops has about 3,900-4,000
member numbers (2026, with a 25 WPM bar), and CW Academy has taught more than 7,000 students in
about 2,000 classes. Against about 734,000 US licensees these are small minorities. No age or
demographic statistics were found.

### Cited Findings
- **CWops.** Charter invitations were sent on 3 Jan 2010, with more than 650 members by the end of the charter period. The FAQ cites over 4,000 members (as read on 2026-12-17) — [CWops FAQ](https://cwops.org/?p=28). Member numbers are sequential: #3,800-3,841 were listed as new in November 2025 and #3,928-3,936 in May 2026 — [Solid Copy Nov 2025](https://cwops.org/wp-content/uploads/2025/11/Solid-Copy_2025_November_-FINAL.pdf), [Solid Copy May 2026](https://cwops.org/wp-content/uploads/2026/05/Solid-Copy_2026_May_FINAL.pdf).
- **CW Academy.** Hundreds of volunteer advisors have taught nearly 2,000 classes to more than 7,000 students worldwide. This is the club's own statement, made in connection with an RSGB honour in 2026 — [Solid Copy May 2026](https://cwops.org/wp-content/uploads/2026/05/Solid-Copy_2026_May_FINAL.pdf).
- **SKCC.** 25,000th member on 14 Oct 2021 — [ARRL News](https://www.arrl.org/news/straight-key-century-club-achieves-membership-milestone). 31,588 on 12 Nov 2026 and 31,068 on 14 May 2026 — [SKCC](https://www.skccgroup.com/) (search-result summary). That implies about 1,000 new numbers per year in 2026 (derived: 520 in six months).
- **LICW (Long Island CW Club).** Over 8,200 members from all 50 states and 73 countries (trifold, July 2026), and approaching 10,000 in 2026 (Spring 2026 newsletter) — [LICW trifold Jul 2026](https://longislandcwclub.org/wp-content/uploads/2026/07/LICW-TRIFOLD-July-2026.pdf), [LICW News Spring 2026](https://longislandcwclub.org/wp-content/uploads/2026/03/LICW-News_Spring_2026_v2.pdf) (search-result summaries).
- **FISTS.** "Over 7,000" numbers issued, from an undated, likely old page — [W9FFF FISTS info](https://www.qsl.net/w9fff/fistsinfo.html) (search-result summary; unreliable for current size).
- **Licensed population context.** 734,449 US licensees as of 6 May 2026, quoted in a newsletter editorial (secondary) — [Solid Copy May 2026](https://cwops.org/wp-content/uploads/2026/05/Solid-Copy_2026_May_FINAL.pdf).
- **Activity indicators (measured, own script).** 8,554 distinct callsigns were spotted calling CQ in CW on one ordinary Tuesday (2026-11-17) and 41,270 on CQ WW CW Sunday (2026-11-29). Five sampled weeks (2025-26) saw 110,003 distinct CW callsigns, with portable variants counted separately — [Amateur Radio Daily 2026](https://daily.hamweekly.com/2026/12/median-callsign-reverse-beacon-network-sends-cw-24-wpm/). In 2018, 13,900 Club Log users logged at least one CW QSO — [G7VJR 2019](https://g7vjr.org/2019/03/proportion-of-modes-used-on-the-air-2018-update/).

### Inferences
- Club counts overlap, are cumulative and are not active-member counts. Together with the 110,000 RBN-visible CW callsigns in five weeks, they indicate a CW-active population in the tens of thousands to around 100,000 worldwide. This is a rough inference from incomplete indicators.
- Continued CW Academy and LICW intake after the end of Morse testing indicates voluntary CW learning. That is a population a decoder may serve as a training or checking aid. Whether trainees want a decoder is not established.

### Gaps
- No age distribution or age trend for CW operators was found.
- No active-member counts were found (all figures are cumulative issues or self-reported totals).
- No current FISTS figure was found.

---

## 8. Which sources support these findings, how reliable are they, and what was searched but not found?

### Takeaway
The strongest evidence is measured data that this note re-analysed: Club Log's public
`modes.csv` and RBN daily archives. Primary protocol papers (FT8, PSK31), ITU, FCC and ICAO
documents follow. Contest organizers' reports and the POTA compilation are reliable for their
own scope. CW-threshold figures and community sizes rest on trade-magazine and hobbyist
sources with wide uncertainty. Several items rest on search-result summaries only and are
marked as such.

### Cited Findings

Source register (class; access date 2026-12-17 unless stated).

**Statistics pages and datasets**

1. Club Log (operated by Wells, M., G7VJR). *modes.csv*, daily QSO counts by mode, 2011-01-01 to 2026-12-08. <https://clublog.org/modes.csv>. Statistics dataset; snapshot sha256 be5c6ea4...0312 (full hash in `70-clublog_mode_shares.out.txt`).
2. Wells, M. (G7VJR). "Proportion of modes used on the air - 2017 update", G7VJR's Blog, 18 Jan 2018. <https://g7vjr.org/2018/01/proportion-of-modes-used-on-the-air-2017-update/>. Statistics blog.
3. Wells, M. (G7VJR). "Proportion of modes used on the air - 2018 update", 10 Mar 2019. <https://g7vjr.org/2019/03/proportion-of-modes-used-on-the-air-2018-update/>. Statistics blog.
4. Wells, M. (G7VJR). "Club Log activity report - 2021 update", 27 Mar 2021, including the chart "Modes logged in Club Log - 2006 to 2021". <https://g7vjr.org/2021/03/club-log-activity-report-2021-update/>. Statistics blog; chart read visually, approximate.
5. Reverse Beacon Network. Raw daily spot archives 20261117.zip and 20261129.zip. <https://data.reversebeacon.net/rbn_history/>. Statistics dataset; sha256 in `70-rbn_day_speed_distribution.out.txt`.
6. Reverse Beacon Network. "FT8 Announcement" (undated). <https://www.reversebeacon.net/pages/FT8+Announcement+40>. Statistics page / hobbyist web.
7. POTACAT. "POTA Statistics 2026" (activity data to 2026-12-02). <https://potacat.com/pota-statistics/>. Third-party statistics page compiled from the public POTA database.
8. Mir, A. "Median Callsign on the Reverse Beacon Network Sends CW at 24 WPM, Analysis of 16.7 Million Spots Finds", Amateur Radio Daily, 8 Dec 2026. <https://daily.hamweekly.com/2026/12/median-callsign-reverse-beacon-network-sends-cw-24-wpm/>. Hobbyist/commercial web. Dataset doi:10.5281/zenodo.24540914 (DataCite; verified via <https://doi.org/api/handles/10.5281/zenodo.24540914>, which resolves to Zenodo; Crossref 404 as expected).

**Contest results and organizational news**

9. CQ WW DX Contest. "Results of the 2024 CQ WW DX CW Contest" (Mar 2025) and "... SSB Contest" (Feb 2025). <https://cqww.com/results/2024_cq_ww_dx_cw_results.pdf>, <https://cqww.com/results/2024_cq_ww_dx_ssb_results.pdf>. Trade magazine / organizer report.
10. CQ WW blog, December 2014 posts. <https://cqww.com/blog/2014/12/>. Organizer blog.
11. Müller, C. (HB9HJI). "CQ WW: history, numbers and the 2026 rules", funkwelt.net, 20 Oct 2026. <https://www.funkwelt.net/en/cq-ww-history-biggest-contest/>. Hobbyist web.
12. ARRL. "2025 ARRL International DX Phone Contest Results", QST, Sept 2025. <https://contests.arrl.org/ContestResults/2025/DX-Phone-2025-FinalQSTResults.pdf>; and 2024 edition. Trade magazine.
13. ARRL News. "Mode Usage Evaluation: 2017 was 'the Year When Digital Modes Changed Forever'", 22 Jan 2018. <https://www.arrl.org/news/mode-usage-evaluation-2017-was-the-year-when-digital-modes-changed-forever>. Organizational news.
14. ARRL News. "FT8 Activity Bumping Up at Some Expense to Other Modes", 17 May 2018. <https://www.arrl.org/news/ft8-activity-bumping-up-at-some-expense-to-other-modes>. Organizational news.
15. ARRL News. "Straight Key Century Club Achieves Membership Milestone", 25 Oct 2021. <https://www.arrl.org/news/straight-key-century-club-achieves-membership-milestone>. Organizational news.
16. CWops. *Solid Copy*, Nov 2025 and May 2026 issues. <https://cwops.org/wp-content/uploads/2025/11/Solid-Copy_2025_November_-FINAL.pdf>, <https://cwops.org/wp-content/uploads/2026/05/Solid-Copy_2026_May_FINAL.pdf>. Club newsletter (advocacy; anecdotal for DXpedition shares).
17. CWops. FAQ. <https://cwops.org/?p=28>. Club web page.

**Protocol papers and modelling sources**

18. Martinez, P. (G3PLX). "PSK31: A new radio-teletype mode with a traditional philosophy". Copy at <https://det.bi.ehu.es/jtpjatae/pdf/p31g3plx.pdf>. Trade-magazine article (RSGB RadCom, Dec 1998-Jan 1999 per secondary sources; original issue not seen).
19. Franke, S. J. (K9AN), Somerville, B. (G4WJS) and Taylor, J. H. (K1JT). "The FT4 and FT8 Communication Protocols", QEX, July/August 2020, pp. 7-17. Copy at <https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf>. Technical trade journal; no DOI.
20. Siwiak, K. (KE4PT) and Pontius, B. (N0ADL). "How Much 'Punch' Can You Get from Different Modes?", QST, Dec 2013 (PSK31 corrected 11 Aug 2014). Copy at <https://www.k0nr.com/wordpress/wp-content/uploads/2025/03/Mode-sensitivity-2013-Dec-QST-Siwiak-Pontius-1.pdf>. Trade magazine.
21. de Boer, P.-T. (PA3FWM). "Signal/noise ratio of digital amateur modes", adapted from *Electron*, Feb 2015. <http://www.pa3fwm.nl/technotes/tn09b.html>. Hobbyist / trade magazine.
22. K9LA. "Above-the-MUF Propagation and JT65/FT8 Advantages Over CW", Mar 2018. <https://k9la.us/Mar18_Above-the-MUF_Propagation_and_JT65-FT8_Advantages_over_CW.pdf>. Hobbyist web (single-operator bench test).
23. K0NR. "Weak-Signal Performance of Common Modulation Formats", Above Average Terrain, 23 Mar 2025. <https://www.k0nr.com/wordpress/2025/03/weak-signal-performance/>. Hobbyist web (the author's name as returned by the fetch tool was unreliable, so only the callsign is given).
24. N6TV. "CW and RTTY Skimmers and the Reverse Beacon Network", Contest University, May 2018. <https://www.contestuniversity.com/wp-content/uploads/2018/05/4.-N6TV-CW-and-RTTY-Skimmers-and-the-Reverse-Beacon-Network.pdf>. Conference slides.
25. N4ZR. "How to get spotted by the RBN" (undated). <https://www.reversebeacon.net/pages/How+to+get+spotted+by+the+RBN+44>. Hobbyist web.
26. 5B4AZ (attributed by URL). lhpsdr "MORSE Decoder User Manual", dated 16 Aug 2002. <https://www.qsl.net/5/5b4az/pkg/hpsdr/lhpsdr/doc/morse/morse.html>. Hobbyist software documentation.

**Standards and regulations**

27. ITU-R. Recommendation SM.1138-3 (10/2019), "Determination of necessary bandwidths including examples for their calculation and associated examples for the designation of emissions". <https://www.itu.int/dms_pubrec/itu-r/rec/sm/R-REC-SM.1138-3-201910-I!!PDF-E.pdf>. Standard.
28. ITU-R. Recommendation M.1544-1 (09/2015). <https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1544-1-201509-I!!PDF-E.pdf>. Standard (search-result summary only).
29. FCC. Report and Order, FCC 06-178, WT Docket Nos. 04-140 and 05-235; Federal Register Vol. 72, No. 15, 24 Jan 2007, FR Doc. E7-729, effective 23 Feb 2007. <https://www.govinfo.gov/content/pkg/FR-2007-01-24/html/E7-729.htm>. Regulation.
30. 47 CFR 97.119, Station identification. <https://www.law.cornell.edu/cfr/text/47/97.119>. Regulation (LII copy; eCFR redirected to a block page).
31. ICAO. Doc 8071, *Manual on Testing of Radio Navigation Aids*, Vol. I, 4th ed., 2000. Copy at <https://caa.gov.lv/lv/media/1029/download>. Standard/manual.

**Assistive technology and the satellite survey**

32. Google. "Write in Morse code" (Gboard help). <https://support.google.com/accessibility/android/answer/9011881?hl=en>. Vendor documentation.
33. Yang, C.-H., Luo, C.-H., Jeang, Y.-L. and Jon, G.-J. (2000). "A novel approach to adaptive Morse code recognition for disabled persons". *Mathematics and Computers in Simulation* 54: 23-32. doi:10.1016/s0378-4754(00)00180-4. Peer-reviewed; DOI verified via Crossref API; full text not accessed.
34. Hsieh, M.-C., Luo, C.-H. and Mao, C.-W. (2000). "Unstable Morse code recognition with adaptive variable-ratio threshold prediction for physically disabled persons". *IEEE Transactions on Rehabilitation Engineering* 8: 405-413. doi:10.1109/86.867882. Peer-reviewed; DOI verified via Crossref; not accessed.
35. Wu, C.-M. and Luo, C.-H. (2002). "Morse code recognition system with fuzzy algorithm for disabled persons". *Journal of Medical Engineering & Technology* 26: 202-207. doi:10.1080/03091900210156904. Peer-reviewed; DOI verified via Crossref; not accessed.
36. Shannon, C. E. (1951). "Prediction and Entropy of Printed English". *Bell System Technical Journal* 30(1): 50-64. doi:10.1002/j.1538-7305.1951.tb01366.x. Peer-reviewed; DOI verified via Crossref; used only for the entropy assumption.
37. Klofas, B. "Survey of CubeSat Communication Systems: 2009-2012", 10th Annual CubeSat Developers' Workshop, San Luis Obispo, 26 Apr 2013 (slides). <https://www.klofas.com/papers/Klofas_Comm_Survey_Presentation.pdf>. Conference presentation.

**Remaining sources**

38. Search-result summaries only (not fetched; lower confidence): Club Log DX report; LoTW list post on confirmation rates; NPOTA survey; K0NR SOTA VHF data; WRC-03/ITU documents; RSGB licensing history; repeater-controller manuals and GitHub projects; EchoLink help; Ofcom and OARC documents; NCDXF schedule and QST reprints; maritime pages (ARRL 2014, NPS, GM3ZDH); Google blog and Engadget; LICW trifold and newsletter; SKCC homepage figure; FISTS page; KX4Z slides; NN7F TAPR paper; ARRL PSK31 introduction; Blink-to-Code preprint (arXiv 2508.09344, not peer-reviewed); RePEc abstract page of Yang et al. 2000.

DOI verification log: the five DOIs above were checked (four via <https://api.crossref.org/works/>, one DataCite DOI via <https://doi.org/api/handles/>). No DOI in this note was constructed from a pattern. QEX, QST, RadCom and the ICAO and ITU documents carry no DOIs.

### Inferences
- The measured Club Log and RBN analyses are reproducible from public URLs and the scripts listed at the top. The Club Log CSV changes as late logs arrive, so exact figures will drift slightly while shares should be stable.
- Claims built on search-result summaries are flagged throughout. If they become load-bearing for the decoder project, they should be confirmed by fetching the primary page.

### Gaps
- Searched for and not found:
  - 1998-2005 mode-share data
  - official LoTW mode statistics
  - ARRL or other member surveys of mode use
  - user surveys of decoder effectiveness on hand-sent CW
  - measured RBN detection rates for hand-sent versus keyer-sent CW
  - any measurement of the hand-keyed share in any setting
  - a census of repeater CW versus voice IDs
  - HF SOTA mode split
  - ARRL DX CW log-count series (present only as an image)
  - CW operator age data
  - current FISTS size.
- Not researched because the session's web-search budget was exhausted: current military and intelligence Morse use; ISED RBR-4 and ACMA identification rules; Ofcom's current repeater ID speed; ICAO Annex 10 NDB identification text; PSKReporter and eQSL mode statistics.
- Identified but not accessed:
  - ICAO Annex 10 Vol. I (purchase only, from the ICAO store)
  - QST April 1999 PSK31 article
  - the original RadCom PSK31 article
  - the ARRL news item on Varicode's adoption as an ITU Recommendation
  - Klofas, Anderson & Leveque 2008 CubeSat survey paper
  - translatorcodemorse.com original RBN speed study
  - full texts of the three assistive-Morse papers
  - CQ WW "logs received" history chart (image on funkwelt.net)
  - Club Log per-expedition charts.

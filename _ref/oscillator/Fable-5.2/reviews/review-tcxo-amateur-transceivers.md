# Measured frequency drift and rate of frequency change of ±0.5 ppm TCXO-referenced amateur transceivers and SDRs

Review date: 12 December 2026. Scope: evidence on how fast the carrier frequency of "IC-7100 class"
(nominal ±0.5 ppm TCXO) amateur transceivers and SDR receivers actually *changes* (slew, ppb/s, and
excursion over a window), separately from static ppm offset, and how ±0.5 ppm TCXOs respond to thermal
disturbance. The project allowances under test are 0.33 / 1.0 / 8.3 ppb/s pairwise (steady room /
indoor HVAC / rapid thermal change).

Conventions used throughout:

- Evidence class: **[P]** peer-reviewed, **[S]** standard/regulatory, **[M]** manufacturer datasheet,
  manual or application note, **[C]** community bench measurement with a stated reference,
  **[A]** anecdote/forum/by-ear report.
- Quantity type is named for every number: *offset bound*, *temperature coefficient* (ppb/°C),
  *rate* (ppb/s), *step/jump*, *deviation* (Allan-type or standard deviation), *excursion* (ppb over a
  window). A ppm tolerance or an Allan/standard deviation is never used as a slew rate.
- **[derived]** marks my arithmetic from a source's published numbers; **[read from figure]** marks
  values I read off a published plot. A secant over a window is only a **lower bound** on the peak
  instantaneous rate inside that window. All rates are for **one** radio unless "pairwise" is stated.
- Arithmetic is reproduced by two stdlib scripts saved with their outputs:
  `_appraisal/oscillator/Fable-5.2/literature-checks/tcxo_rig_rate_conversions.py` (+ `.out.txt`) and
  `_appraisal/oscillator/Fable-5.2/literature-checks/ic705_ab4oj_fig53_digitize.py` (+ `.out.txt`).
- Process limit: the session's shared web-search budget ran out part-way through. Everything cited
  below was opened; several planned source families could not be searched at all and are listed as
  gaps and in the "not accessed" list at the end. Direct quotations are deliberately avoided; numbers
  are reported with their context in paraphrase.

## Specification survey: stated stability, temperature range, warm-up condition and TCXO part

### Takeaway
Every Icom specification opened states the same static bound, ±0.5 ppm, over −10…+60 °C (IC-7300,
IC-9700, IC-705) or 0…+50 °C (IC-7100 at 430 MHz, IC-7610); none of the opened specifications states
a rate of change, a slope, or a behaviour under transmit duty. Specifications for the Yaesu, Kenwood,
Elecraft, Flex, SunSDR and SDRplay models could not be opened this session and are a gap.

### Cited Findings
- IC-7300: frequency stability less than ±0.5 ppm over −10 °C to +60 °C; no warm-up or test-carrier
  condition on the page; oscillator type not named. *Offset bound.* [M] —
  [Icom America IC-7300](https://www.icomamerica.com/lineup/products/IC-7300/)
- IC-9700: less than ±0.5 ppm over −10 °C to +60 °C. *Offset bound.* [M] —
  [Icom America IC-9700](https://www.icomamerica.com/lineup/products/IC-9700/); the service-manual
  specification page gives the same ±0.5 ppm (−10 to +60 °C) —
  [IC-9700 service manual p.4 (ManualsLib)](https://www.manualslib.com/manual/1580864/Icom-Ic-9700.html?page=4)
- IC-9700 reference architecture: the test report describes master oscillator X8601 as a
  **non-compensated, ambient-temperature VCXO at 49.152 MHz** that firmware disciplines to the
  10 MHz REF IN (not a phase lock), and attributes transmit drift to the fan moving warm PA air
  across the master-clock area. [C] —
  [AB4OJ/VA7OJ IC-9700 test report, Appendix 2](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf).
  Community pages variously call the same part a TCXO (search-result level only; not opened). The
  disagreement matters: the ±0.5 ppm figure for this model is evidently not the datasheet bound of
  a hermetic analog TCXO.
- IC-9700 firmware reference function: the V1.20 sheet documents that the REF Adjust screen's
  automatic adjustment is renamed "Sync to REF IN", which automatically adjusts the internal
  reference to match an external 10 MHz while synchronising and is not cancelled automatically (the
  QST review dates the sync feature to V1.10). [M] —
  [Icom IC-9700 V1.20 information sheet](https://www.qsl.net/ab4oj/icom/ic9700/IC-9700_ENG_info_V120_0.pdf).
  The QST review relays the manual's note that with sudden temperature changes the radio may take
  longer to synchronise. [M via C] —
  [QST January 2020 product review](https://www.arrl.org/files/file/ProductReviewsForDeb/2020/0120.pdf)
- IC-7100: ±0.5 ppm, 0 °C to +50 °C, at 430 MHz (operating range −10…+60 °C). *Offset bound.* [M] —
  [Icom America IC-7100](https://www.icomamerica.com/lineup/products/IC-7100USA/). The AB4OJ IC-7100
  report lists a ±0.5 ppm master oscillator as a standard feature and contains no drift test. [C] —
  [AB4OJ IC-7100 report](https://www.qsl.net/ab4oj/icom/ic7100/7100notes.pdf)
- IC-705: less than ±0.5 ppm over −10 °C to +60 °C. *Offset bound.* [M] —
  [Icom America IC-705](https://www.icomamerica.com/lineup/products/IC-705/). The RadCom (April 2021)
  review by G3SJX, as relayed by a blog, attributes the 0.5 ppm figure to the crystal oscillator and
  not to the built-in GPS. [A, second-hand] —
  [EI7GL blog, 29 March 2021](https://ei7gl.blogspot.com/search/label/G3SJX)
- IC-7610: less than ±0.5 ppm over 0 °C to +50 °C; master clock described as a low-phase-noise VCXO;
  10 MHz reference input provided. *Offset bound.* [M] —
  [Icom America IC-7610](https://www.icomamerica.com/lineup/products/IC-7610/)
- Kenwood TS-2000: described by an owner as having a 0.5 ppm TCXO; a unit more than ten years old
  measured about 1.9 ppm off against WWV 20 MHz and was trimmed to −0.110 ppm. *Offset (ageing),
  one unit.* [C] — [Klofas, TS-2000 calibration, 23 June 2021](https://klofas.com/blog/2021/TS-2000-calibration/)
- Elecraft KX3: Elecraft's own procedure note says the standard VFO temperature compensation is
  adequate for most modes but that narrow-band data modes benefit from an extended (custom)
  compensation table, especially on the higher bands; it also warns that long JT65-style
  transmissions should be run at reduced power (for 6 m, 1–2 W at 13–14 V, or 3 W at 10–11 V). [M] —
  [Elecraft KX3 Extended VFO Temperature Compensation Procedure, Rev. A9, 14 Nov 2012](https://ftp.elecraft.com/KX3/Mod%20Notes%20Alerts/KX3%20Custom%20VFO%20TC%20rev%20A9.pdf);
  [Elecraft KX3 application notes index](https://elecraft.com/pages/kx3-application-notes)
- Airspy HF+ Discovery: 0.5 ppm clock with 1 ppb adjustment capability; no temperature-stability
  condition stated. *Offset bound.* [M] — [Airspy HF+ Discovery](https://airspy.com/airspy-hf-discovery/)
- QRP Labs QDX: Si5351A synthesiser with a 25 MHz TCXO as standard; no ppm figure on the product
  page. [M] — [QRP Labs QDX](https://qrp-labs.com/qdx.html)
- RTL-SDR Blog V3: the user guide opened gives no TCXO specification; it notes the dongle runs about
  20–25 °C above ambient. [M] —
  [RTL-SDR Blog V3 user guide](https://www.rtl-sdr.com/rtl-sdr-blog-v-3-dongles-user-guide/)
- KiwiSDR (stock): a "cheap" 66.666 MHz crystal oscillator that the built-in GPS corrects every few
  seconds, not a continuous loop. [C] —
  [Klofas, Bodnar GPSDO on a KiwiSDR, 20 Aug 2022](https://klofas.com/blog/2022/adding-bodnar-gpsdo-to-kiwisdr/)
- TCXO parts of the same nominal class (not tied to any specific radio): Kyocera KT2520K offers
  ±0.5×10⁻⁶ over −30…+85 °C "for GNSS" with no slope or dynamic specification on the standard sheet
  [M] — [Kyocera KT2520K](https://mouser.com/datasheet/2/40/KYOCERA_kt2520_e-3181468.pdf); Rakon
  RST2520A (explicit slope limit) and IT3205CE (draft warning only) are ±0.5 ppm parts covered under
  TCXO dynamics below.

### Inferences
- A ±0.5 ppm specification is a band 1 ppm wide that the frequency may traverse; it constrains
  neither how fast nor how often. Two radios meeting it can differ by 1 ppm and move through that
  difference at any rate their thermal environment drives.
- Within the Icom line the same "±0.5 ppm" label covers at least two architectures (packaged TCXO
  versus firmware-steered VCXO), so dynamic behaviour cannot be inferred from the label.

### Gaps
- Not opened (search budget exhausted): specifications and TCXO part numbers for IC-7200, IC-7000,
  FT-991A, FT-891, FT-818/817 + TCXO-9, FT-710, FTDX10, TS-590 + SO-3, K3/K3S, Flex, SunSDR, RTL-SDR
  Blog V4, SDRplay RSP. The WiMo TCXO-9 page and Kenwood TS-590SG specification page returned
  HTTP 403. Values I recall for these (generally ±0.5 ppm with the TCXO option; KX3 ±1 ppm 0–50 °C)
  are **unverified this session** and must not be cited from this review.
- No source opened identifies the TCXO part number used in any of the listed radios. The IC-7100
  service manual is on file in the project and was not re-opened.
- The AB4OJ reports for IC-7300, IC-7610, IC-7100, FT-710, FT-991 and IC-R8600 were opened and contain
  no frequency-drift test (negative result) —
  [AB4OJ report index](https://www.qsl.net/ab4oj/test/reports.html).

## Measured behaviour: warm-up, transmit duty, fan cycling and room temperature, by radio

### Takeaway
Credible measurements on four Icom ±0.5 ppm models and one TCXO-based QRP transceiver show
single-radio thermal slews of
roughly 0.05–0.3 ppb/s during warm-up and light duty, and 0.5–1.6 ppb/s (15–60 s secants) under
key-down or fan transitions, with excursions of 27–200 ppb inside 5–12 minutes. Fully settled
receive-only behaviour is one to two orders of magnitude quieter (≤0.02 ppb/s). No measurement tied
to HVAC cycling, a vehicle, or sunlight was found.

### Cited Findings

**Icom IC-705 (one unit), continuous key-down — the closest analogue to a long modem transmission**
- Test: RTTY key-down for 7 minutes at 10 W on 432.1 MHz, spectrum analyzer (HP 8563E) clocked from
  a GPS-derived 10 MHz standard, waterfall capture, 7 Nov 2020; the radio's temperature indicator
  reached two orange bars. [C] —
  [AB4OJ/VA7OJ IC-705 test report, Test 31, Fig. 53](https://www.qsl.net/ab4oj/icom/ic705/705notes.pdf)
- [read from figure, digitised; see `ic705_ab4oj_fig53_digitize.out.txt`] The carrier first sagged
  about 3 Hz over ~60 s, then **rose about 41 Hz in ~115 s**, turned over near t ≈ 180 s at +40 Hz,
  and then **fell steadily to −48 Hz by the end of the capture, still falling**.
  - *Excursion:* 88 Hz peak-to-peak = **203 ppb (0.20 ppm) inside 5 minutes**; largest 60 s
    excursion 33 Hz = 76 ppb.
  - *Rate (secants):* steepest 30 s +0.68 Hz/s = **+1.57 ppb/s**; steepest 60 s +0.55 Hz/s =
    **+1.28 ppb/s**; steepest 120 s −0.42 Hz/s = **−0.97 ppb/s**; the final four minutes average
    −0.37 Hz/s = −0.85 ppb/s.
  - *Time-scale uncertainty:* the figure's time labels are ambiguous; the alternative reading
    (capture 486 s instead of 420 s) lowers every rate by 14 % (1.40 / 1.15 / 0.85 ppb/s). The
    excursion in ppb is unaffected.
  - *Curvature:* the rate swings from about +1.3 to about −0.9 ppb/s within roughly 60–90 s, i.e.
    |d²f/dt²| ≈ 0.025–0.037 ppb/s² [derived]. The response to a heat step is **not monotonic**.
- WSPR on 432 MHz (VK7HH, relayed second-hand): about 2 Hz of drift across one two-minute
  transmission, inside WSPR's ~4 Hz tolerance; power not stated. *Rate:* 2 Hz / 432 MHz = 4.6 ppb
  over 110.6 s = **0.042 ppb/s** [derived]. [A, second-hand] —
  [EI7GL blog, 29 March 2021](https://ei7gl.blogspot.com/search/label/G3SJX)
- An HF WSPR test reported "no drift" without numbers, band, power or reference; not usable as a
  bound. [A] — [OH8STN, 29 Oct 2020](https://oh8stn.org/blog/2020/10/29/icom-ic-705-frequency-drift/)
- The QST review (Feb 2021) gives no stability measurement; it only advises very short satellite
  transmissions to limit drifting. [C, no data] —
  [QST February 2021 product review](https://www.arrl.org/files/file/ProductReviewsForDeb/2021/0221.pdf)

**Icom IC-9700 (several independent units) — the reference-drift episode**
- AB4OJ, one unit, firmware V1.10, 7 June 2019, room ambient; duplex with 75 W RTTY transmit on
  432.1 MHz while receiving a test signal on 1241.1 MHz; audio tone counted at 0.1 Hz resolution;
  radio REF IN and counter both fed from a GPS-derived 10 MHz house standard (so the radio's
  firmware discipline was active). [C] —
  [AB4OJ IC-9700 report, Appendix 2](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf)
  - Run 1: error −0.3 Hz → −0.6 Hz during ~15 s of key-down; **jumped to +1.7 Hz when the fan
    started** (*step* 2.3 Hz = 1.85 ppb [derived]); with the fan running about 10 s it moved to
    +3 Hz then −5 Hz; 15 s after unkeying (fan off) +6 Hz, then +3 Hz; settled at +1 Hz about five
    minutes later.
  - Run 2 (Table 21, 15 s samples, in Hz): +2, +20, +30, +30, +9, +8, +2, −3, +1 at t = 0…120 s
    (the 105 s entry is printed "_3" and is read here as −3), fan on at the 15 s sample and off at
    about the 60 s sample. *Rates* [derived, 15 s secants at
    1241.1 MHz]: 0→15 s +18 Hz = 14.5 ppb → **+0.97 ppb/s** (1.2 Hz/s); 15→30 s +0.54 ppb/s;
    45→60 s −21 Hz = −16.9 ppb → **−1.13 ppb/s** (−1.4 Hz/s). *Excursion:* about 33 Hz = 27 ppb
    within 105 s. Curvature across the fan-off event ≈ 0.075 ppb/s² [derived].
  - Author's assessment: V1.10 greatly improved receive/standby stability; the remaining problem is
    the large change when transmitting at high power, significant for 23 cm digital modes and
    transverter (≥2.4 GHz) and EME use.
- AB4OJ, same report, Appendix 5: firmware V1.30, ambient 19.3 °C, one hour warm-up, receive only,
  counter 0.01 Hz, everything clocked from the GPS standard. Unsynchronised start error at
  144.1 MHz: +12.0 Hz (*offset* 83 ppb [derived]). With REF IN sync active the 10/20/30-minute
  readings stayed within +0.15 Hz at 144.1 MHz, ±0.2 Hz at 432.1 MHz and +0.3 Hz at 1260.1 MHz
  (≤1.0, ≤0.46, ≤0.24 ppb [derived]). This is a **disciplined** result, not free-running stability.
  [C] — [AB4OJ IC-9700 report, Appendix 5](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf)
- ARRL Lab (Allison, WB1GCM), one unit, firmware V1.11, **no external reference**, radio started at
  room temperature, simulated FT8 duty (15 s full-power transmit / 15 s receive) for 30 minutes,
  transmit frequency logged with a GPS-locked HP 5351B counter. [C] —
  [QST January 2020, Lab Notes and Figure A](https://www.arrl.org/files/file/ProductReviewsForDeb/2020/0120.pdf)
  - [read from figure] 1296 MHz: about 5, 11, 18, 21, 23, 29 Hz at 1…6 minutes, plateau 32–35 Hz
    from about 10 minutes. 432 MHz: about 7 Hz at 1 min, 12 Hz at 5 min, plateau 17 Hz. 144 MHz:
    about 2 Hz at 3 min, 4 Hz at 9 min, 5 Hz at 20 min.
  - *Excursion* [derived]: 27 ppb (1296), 39 ppb (432), 35 ppb (144) over 10–20 minutes.
  - *Rate* [derived, 60 s secants]: steepest minute at 1296 MHz 7 Hz/60 s = **0.09 ppb/s**
    (0.12 Hz/s); first minute at 432 MHz 7 Hz/60 s = **0.27 ppb/s** (0.12 Hz/s). Once on the
    plateau the minute-to-minute wander at 1296 MHz is 1–2 Hz ≈ 0.01–0.03 ppb/s.
  - Text: the largest drift *within* one 15 s transmission during the first 10 minutes was 2 Hz on
    23 cm (1.5 ppb, **0.10 ppb/s** [derived]); after warm-up 1 Hz or less (**≤0.05 ppb/s**). The fan
    ran regularly during the 2 m test and not during the 70 cm and 23 cm tests.
  - A contest operator using the same firmware indoors noticed no stability problems on FT8/MSK144
    including 1296 MHz; the review text records that at launch (April 2019) stability was
    inadequate for EME and some UHF terrestrial digital work and improved with firmware.
- PA2V (date not stated): the unmodified radio drifts markedly and does not truly lock to REF IN;
  for an injection-locking fix the lock range should exceed 100 Hz (2 m), 300 Hz (70 cm) and 800 Hz
  (23 cm) each way, stated as about twice the extreme excursion seen in continuous
  transmit/receive periods — implying extreme excursions of order 50 / 150 / 400 Hz, i.e.
  **≈0.31–0.35 ppm** [derived, indirect]. After injection locking from a GPSDO-referenced
  49.152 MHz PLL, stability within 0.1 Hz (band and method not stated). [C/A] —
  [PA2V, IC-9700 drift solution](https://www.ok2kkw.com/pa2v/ic9700_drift_solution.htm)
- AMSAT-BB, 15 Feb 2020: with an external 10 MHz reference the firmware corrects the master
  oscillator more often, which reduces the size of the drifts but does not remove them; injection
  of a GPS-locked 49.152 MHz signal does remove them; the drift matters for JT65-class modes, not
  FM/SSB. [A] —
  [amsat-bb, Feb 2020](https://mail.amsat.org/archives/pipermail/amsat-bb/2020-February/076291.html)
- Injection-board users relay the vendor claim of better than 1 Hz on all bands when locked; no
  before/after measurements are given. [A] —
  [VK3FS](https://3fs.net.au/leo-bodnar-icom-ic-9700-reference-injection-board/);
  [W8TN, 6 Sept 2025](https://w8tn.blogspot.com/2025/09/adding-leo-bodnar-gpsdo-to-ic-9700.html)

**Icom IC-7100**
- PA2S rubidium-referenced measurements are on file in the project (about 30 Hz at 430 MHz over the
  second five minutes of warm-up; fan-speed-related changes of several Hz). *Rate* [derived from
  the on-file summary]: 30 Hz / 430 MHz = 70 ppb over 300 s = **0.23 ppb/s** (0.10 Hz/s), a secant.
  The page could **not be re-opened** on 12 Dec 2026 (expired TLS certificate), so this row is not
  re-verified. [C, on file] — [PA2S, dx.nl/?p=1200](https://dx.nl/?p=1200)
- An IC-7300 WSPR user reports a friend's IC-7100 behaving similarly to the IC-7300 (a second
  consecutive transmission shows less drift); no numbers. [A] —
  [G0MJI, IC-7300 from a WSPRer's view](https://www.qsl.net/g0mji/IC-7300%20A%20Wsprers%20View.html)

**Icom IC-7300 (one unit)**
- WSPR decodes of the radio's two-minute transmissions report drift −1 on 14–50 MHz and −2 on
  70 MHz; the same at 0 % and 100 % drive; a second transmission immediately after the first shows
  0 drift. No warm-up time, reference or date. [A] —
  [G0MJI](https://www.qsl.net/g0mji/IC-7300%20A%20Wsprers%20View.html)
  - *Rate* [derived]: the WSPR drift field is an integer and its unit is ambiguous (a public WSPR
    database documents it only as −3…3 of unknown unit, possibly Hz —
    [wspr.live schema](https://wspr.live/)). Using the 70 MHz value: 2 Hz = 28.6 ppb, giving
    **0.26 ppb/s** if per transmission (110.6 s) or 0.48 ppb/s if per minute. The 14 MHz "−1" is
    quantisation-limited and is not used.

**Older Icom designs (IC-746 / IC-746PRO / IC-7400 / IC-910) — the worst reported class**
- PNWVHFS list, March–April 2008. W7IUV: IC-746 (stock) drifts as much as 100 Hz during a two-minute
  key-down on VHF (*rate* 694 ppb / 120 s = **5.8 ppb/s average** at 144 MHz [derived]); units
  **with the TCXO option always drift 20–30 Hz**, costing 2–3 dB of WSJT sensitivity; an IC-746 is
  recognisable by its drift in the first 15 s of a transmission. W7CE: stock crystal with added
  insulation, 60 W on 2 m after overnight warm-up, 20–30 Hz on the first key-down and 15–20 Hz on
  later ones, most of it in the first 15 s (**≈6.9–9.3 ppb/s** over 15 s [derived]); reference was
  a second receiver (FT-736R) and SpecJT. [A/C] —
  [pnwvhfs, 2008](https://groups.google.com/g/pnwvhfs/c/rvPW1-Hgn48)
- N6GN (2012): the Icom TCXO in the IC-746 and IC-910 shows a chirp during the first 10–20 s of
  transmit, attributed to **supply-voltage dependence of the TCXO** (cured by a fixed regulator),
  not to temperature. [A] —
  [2-meter-wspr, 7 Oct 2012](https://groups.google.com/g/2-meter-wspr/c/-hDK071K1iM)
  - Combining the two anecdotes [derived, low confidence]: 20–30 Hz at 144 MHz = 139–208 ppb within
    10–20 s = **≈7–21 ppb/s** for a TCXO-equipped radio at each receive→transmit transition.
- ON7EQ (IC-746PRO/IC-7400 with the QH-4 crystal heater, not a TCXO; 2 m EME; GPSDO-referenced
  counter): after 15 minutes of warm-up, less than 2–3 Hz of drift during a one-minute transmission,
  but about 10 Hz downward by the end of each one-minute receive period. *Rate* [derived, 144 MHz
  assumed from context]: 69 ppb / 60 s = **1.16 ppb/s**. The optional CR-338 reference is quoted at
  ±0.5 ppm (≈±70 Hz at 145 MHz). The author attributes drift to the fan running in transmit. [C] —
  [ON7EQ](https://www.qsl.net/on7eq/projects/ic746pro_ic7400_master_oscillator_sync.htm)

**Kenwood, Yaesu, Ten-Tec (settled and transmit behaviour)**
- TS-2000 (W7IUV, 2008): drift during transmit typically 1–2 Hz on VHF, i.e. 7–14 ppb per
  transmission at 144 MHz; window not stated (≈0.12–0.46 ppb/s if 30–60 s) [derived]. FT-847 and
  FT-897/857 rated very good, no numbers; FT-736R showed no measurable drift in the W7CE test. [A] —
  [pnwvhfs, 2008](https://groups.google.com/g/pnwvhfs/c/rvPW1-Hgn48)
- Yaesu FT-1000MP Mark-V Field with TCXO (KO4BB, 15 Nov 2006): in receive, a couple of hertz at
  14 MHz during the first half hour (from memory) and much less than 0.5 Hz between 30 and 60
  minutes; 0.82 Hz low at 14 MHz after warm-up on the 2.5-year-old factory setting (HP 5370A, 1 s
  gate, Thunderbolt GPSDO). *Rates* [derived]: first 30 min ≈143 ppb → ≈0.08 ppb/s average (lower
  bound on the early peak); 30–60 min <36 ppb → **<0.02 ppb/s**. Not tested after prolonged
  transmission. For contrast, a non-TCXO TS-440S drifted about 100 Hz at 14 MHz in its first 30
  minutes. [C/A] — [time-nuts, "FMT" thread](https://www.mail-archive.com/time-nuts@febo.com/msg04405.html)
- W1AW station radios (NJ1Q, same thread): between 3 h and 6 h after switch-on, a Ten-Tec Orion
  drifted 0.12 Hz on 40 m and an IC-756PROII 0.11 Hz on 80 m and 0.04 Hz on 160 m, by counter.
  *Rate* [derived, band-edge carriers assumed]: 17–31 ppb over 3 h ≈ **0.002–0.003 ppb/s**. [C/A] —
  [time-nuts, "FMT" thread](https://www.mail-archive.com/time-nuts@febo.com/msg04405.html)
- The febo.com HF-transceiver page (FT-817 with TCXO, IC-746PRO with TCXO, SDR-1000, TS-520S;
  TSC 5120A against a Wenzel 5 MHz reference; five-minute key-down after ≥1 h warm-up) presents its
  stability results only as plots; no numbers could be extracted from the page text. [C, plots not
  read] — [febo.com](https://febo.com/pages/hf_phase_noise/freq.html)

**Low-power digital transceiver and SDR receivers**
- QRP Labs QDX (25 MHz TCXO), G3ZIL bench, 10 MHz against a GPSDO: after two FST4W-300 transmit
  cycles the receive frequency was shifted by 0.75 Hz and relaxed toward the pre-transmit value
  with a time constant of about 230 s, leaving a 0.2 Hz shift. *Excursion* 75 ppb; *rate* [derived
  as amplitude/time-constant] (0.75−0.2) Hz / 230 s = 2.4 mHz/s = **0.24 ppb/s** initially. On
  receive the standard deviation of one-second frequency error was 0.008 Hz (0.8 ppb, a
  *deviation*). [C, in non-refereed proceedings] —
  [Griffiths et al., TAPR/ARRL DCC 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf)
- Same paper: a transceiver sending FST4W, even at 5 W, can heat enough that its (probably TCXO)
  master oscillator needs many minutes after the transmit cycle to settle well enough for the
  300 s and longer sequences. *Qualitative, but from the group with the best instrumentation.* —
  [Griffiths et al., DCC 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf)
- KiwiSDR with standard GPS aiding (an intermittent correction, neither frequency- nor phase-lock):
  one-second frequency error at 10 MHz has mean −0.037 Hz and standard deviation 0.046 Hz
  (4.6 ppb, *deviation*); median FST4W-120 spectral width 0.068 Hz for a GPSDO transmitter 38 km
  away. A GPSDO transmitter plus GPSDO KiwiSDR over a 21 km line-of-sight path gave an FST4W-300
  spectral-width mode of 0.00625 Hz (543 spots, 19–23 July 2022); a QDX receiving FST4W-300 from a
  GPSDO transmitter gave 0.0198 Hz. These are *spreads*, not rates. [C] —
  [Griffiths et al., DCC 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf)
- With modest-cost modern equipment the combined transmitter and receiver spectral spread can be
  under 30 mHz at 14 MHz (≈2 ppb, a *spread*, FST4W-derived). [C, non-refereed] —
  [Griffiths, HamSCI Workshop 2023](https://www.hamsci.org/node/697)
- RTL-SDR TCXO dongle (2014 review): after 30 minutes in a freezer and then operation under a warm
  lamp, offset about 0.5 ppm at start and end (a non-TCXO control moved 14 ppm). The readout
  resolution is about 0.5 ppm, so this bounds the *excursion* only at that level and says nothing
  useful about ppb/s. [C, coarse] — [rtl-sdr.com review](https://www.rtl-sdr.com/?p=4384)
- A non-TCXO dongle drifting from 36 to 40 ppm as it warms, and generic advice to allow 10–15 minutes
  of warm-up, are noted only as context; neither is a TCXO measurement. [A] —
  [SatNOGS forum, Sept 2020](https://community.libre.space/t/ppm-drift-for-new-satnogs-station/6751);
  [AB9IL, 2025](https://www.ab9il.net/software-defined-radio/2025-06-22_12-24-51.html)
- Hermes-Lite 2: one new board showed drift between FT8 cycles for several minutes after
  transmitting with 60–70 % fewer decodes and no correlation with the ~37 °C board temperature; the
  designer says the HL2 oscillator was changed to remove the HL1's drift and the fault had not been
  reported for years. No Hz values. [A, single faulty-unit report] —
  [hermes-lite group, 28 Mar 2021](https://groups.google.com/g/hermes-lite/c/vD_hmoyAa9A)

**Room temperature, day/night and frequency-measurement campaigns**
- N6GN (2012): it is not uncommon for a 2 m WSPR station to move as much as 50 Hz as the shack
  warms and cools between day and night (*excursion* 0.35 ppm; oscillator class not stated); the
  usable limit for WSPR is 3–4 Hz of end-to-end change within two minutes; short-term drift from
  chassis heating is the usual limiter; stations wrap the TCXO in foam. [A] —
  [2-meter-wspr, 7 Oct 2012](https://groups.google.com/g/2-meter-wspr/c/-hDK071K1iM)
- HamSCI Festival of Frequency Measurement (1 Oct 2019, WWV 5 MHz, fldigi, 45 recordings, mixed
  amateur radios): ionospheric excursions are typically under 1 Hz; two of 45 data sets were
  discarded for frequency drift and five more needed a constant-offset correction for an
  inaccurate timebase; presence of a GPSDO was the main factor separating consistent from
  inconsistent data; the paper states that a typical (uncompensated) crystal oscillator can drift
  by tens of hertz under temperature swings. No per-radio drift rates are given. [P] —
  [Collins, Montare, Frissell, Kazdan, IEEE GRSL (NIST-hosted copy)](https://www.nist.gov/document/citizenscienceieeegeoscience2021pdf),
  DOI [10.1109/LGRS.2021.3063361](https://doi.org/10.1109/LGRS.2021.3063361) (verified: printed in
  the paper and the handle resolves)
- The follow-on data paper relies on GPSDO-disciplined Grape receivers and gives no drift values for
  undisciplined stations; it recommends diurnal patterns as a check that trends are geophysical. [P] —
  [Collins et al., Earth Syst. Sci. Data 15, 1403–1418 (2023)](https://essd.copernicus.org/articles/15/1403/2023/essd-15-1403-2023.html),
  DOI [10.5194/essd-15-1403-2023](https://doi.org/10.5194/essd-15-1403-2023) (verified via Crossref)
- HamSCI list (10 June 2021): practitioners state that most receivers drift, and that a GPSDO used
  as an on-air marker lets fldigi reach sub-hertz accuracy even when the rig itself is not locked. [A] —
  [hamsci group](https://groups.google.com/g/hamsci/c/mfxIWMan72I)
- ARRL FMT (November 2022 notice): a one-minute key-down per band; stations within ±1 Hz on all
  transmissions are listed in the top class; nothing about participants' rig drift. [C, no drift
  data] — [ARRL FMT notice](https://fmt.arrl.org/docs/FMT-202211-Notice.pdf)

### Inferences
- For the project's use (one word sent as a continuous transmission of 10 s to hours) the relevant
  analogue is **key-down self-heating**, not the 20 %-duty WSPR pattern most community data comes
  from. The only continuous key-down curve found for a modern ±0.5 ppm radio (IC-705) shows 0.2 ppm
  of movement and >1 ppb/s within the first five minutes, with a sign reversal.
- Three regimes are distinguishable in the measurements: (a) settled, receive-only, ≥30–60 minutes
  after switch-on: ≤0.02 ppb/s; (b) warm-up and intermittent transmit: 0.05–0.3 ppb/s with
  20–75 ppb excursions; (c) key-down, fan transitions and T/R transitions in thermally poor
  designs: 0.5–1.6 ppb/s for tens of seconds, and 7–21 ppb/s "chirps" in the IC-746/IC-910 family.
- Frequency error scales with the radio's master reference, so fractional rates measured at
  432–1296 MHz transfer to HF/VLF as fractions: 1.57 ppb/s is 0.047 Hz/s at 30 MHz.

### Gaps
- No time series of a TCXO-referenced transceiver against room/HVAC temperature was found; the
  HVAC condition has no direct measurement.
- The pre-firmware IC-9700 fan-cycle "sawtooth" (amplitude and period in receive) was not located;
  the groups.io IC-9700 archive, VK4GHZ pages (HTTP 403), the GM4FVM post (HTTP 404) and the VK7MO
  report cited by PA2V were not accessed. The AMSAT-BB Symmetricom 5125A measurement of locked and
  unlocked IC-9700s is known only from a search-result summary (HTTP 403).
- No measurement for FT-991A, FT-891, FT-710, FTDX10, TS-590, K3/K3S, Flex or SunSDR was found; an
  FT-897D/TCXO-9 airflow report (10–20 Hz per 30 s after transmit, cured by foam around the TCXO)
  appeared only in a search summary and its page returned HTTP 404.
- QO-100, EME/microwave (DK7ZB, DG8SAQ, G4DDK, W1GHZ, DB6NT), K5CM/W8KSE FMT pages, Sherwood,
  RSGB RadCom originals and wsprdaemon technical notes were not searched (budget exhausted).

## KX3/KX2-class synthesiser with a temperature-compensation table, and other characteristic transmit drift

### Takeaway
The KX3 is the clearest contrasting case: its reference is not a packaged TCXO but an oscillator
corrected from a temperature look-up table, and reports show about 1 ppm of movement across the
25–52 °C range that transmit heating actually reaches, with 0.5 ppm of hysteresis, unless the
extended table is built. Older Icom designs show a different characteristic defect: a fast chirp at
every receive→transmit transition.

### Cited Findings
- Elecraft's procedure records the oscillator temperature every 0.1 °C to the nearest hertz at
  50 MHz while the radio warms from below 20 °C to 52–54 °C; self-warming alone takes the oscillator
  to 30–35 °C; the heating rate during calibration is about 1 °C every one to two minutes; the
  reference source should not drift more than ±2 Hz in 30 minutes; after the procedure the received
  pitch typically varies by no more than a few hertz over 25–50 °C. *Residual* [derived]: "a few Hz"
  at 50 MHz over 25 °C ≈ 60 ppb, ≈2–3 ppb/°C average. [M] —
  [Elecraft KX3 Extended VFO TC procedure](https://ftp.elecraft.com/KX3/Mod%20Notes%20Alerts/KX3%20Custom%20VFO%20TC%20rev%20A9.pdf)
- OZ7BQ (thread dated July 2018, FT8 on 6 m): about 50 Hz of drift as the oscillator temperature
  rises from 25 °C to 52 °C, most of it between 45 °C and 52 °C, and about 25 Hz of hysteresis on
  cooling from 52 °C to 38 °C (the standby temperature). *Temperature coefficient* [derived, 50 MHz
  assumed from context]: 1.0 ppm over 27 °C = 37 ppb/°C average, several times steeper above 45 °C;
  *hysteresis* 0.5 ppm. W3FPR's reply: the KX3 is stable enough for FT8 on 160–10 m but marginal
  on 6 m depending on power. [A] —
  [Elecraft list, 6 July 2018](https://www.mail-archive.com/elecraft@mailman.qth.net/msg221834.html)
- KE6BB (26 March 2014): the PA transistors heat the Si570 during transmit and the poorly
  heat-rejecting enclosure slows cooling, giving fast drift during transmit and slower drift in
  receive; the extended compensation is mainly about transmit stability. [A] —
  [Elecraft list](https://go.mail-archive.com/elecraft@mailman.qth.net/msg166435.html)
- K6AQ (15 Jan 2020): after a custom compensation run spanning about 14 °C to 52 °C, fldigi
  frequency analysis over about 15 minutes showed an average shift of 0.04 ppm at 10 MHz. *Offset
  over a window, one unit.* [C] —
  [Elecraft list](https://www.mail-archive.com/elecraft@mailman.qth.net/msg236920.html)
- G4FRE (13 Dec 2012): after the procedure (stopped at 43 °C) the 50 MHz reference note stayed near
  550 Hz all the way back down to 25 °C; before it, the radio had been judged not stable enough for
  digital modes even on 40 m. [A] —
  [G4FRE blog](https://g4fre.blogspot.com/2012/12/why-is-kx3-in-fridge-and-whats.html)
- Icom IC-746/IC-910 transmit chirp and IC-746PRO receive-period drift: see the previous section
  ([pnwvhfs](https://groups.google.com/g/pnwvhfs/c/rvPW1-Hgn48),
  [N6GN](https://groups.google.com/g/2-meter-wspr/c/-hDK071K1iM),
  [ON7EQ](https://www.qsl.net/on7eq/projects/ic746pro_ic7400_master_oscillator_sync.htm)).

### Inferences
- [derived] With the standard table, a KX3 heating at Elecraft's own calibration rate
  (0.5–1 °C/min) would slew at about 37 ppb/°C × 0.5–1 °C/60 s ≈ **0.3–0.6 ppb/s** on average and
  roughly 1–2 ppb/s in the steep 45–52 °C region. This is an estimate from a coefficient and a
  ramp, not a measured rate.
- "±1 ppm class" equipment can therefore sit entirely inside its tolerance while moving a full ppm
  in tens of minutes; and hysteresis of 0.5 ppm means the frequency after a transmission does not
  return along the path it left by.

### Gaps
- No KX3/KX2 frequency-versus-time trace during an actual long transmission was found; KX2 data
  were not found at all; the Elecraft ±1 ppm (0–50 °C) specification was not opened this session.

## TCXO dynamics: slopes, ramps, hysteresis, airflow, jumps, deviations

### Takeaway
Datasheets for ±0.5 ppm TCXOs bound the local slope at 0.1 ppm/°C (some grades 20–100 ppb/°C at a
1 °C/min ramp), specify static hysteresis as large as 0.6 ppm, and explicitly warn that drafts cause
short-term drift; one MEMS datasheet states a dynamic figure directly (±0.13 ppb/s typical for the
±0.5 ppm grade at 0.5 °C/min). Rate therefore follows from slope × temperature ramp at the crystal:
0.03–0.17 ppb/s at 0.1 °C/min, 0.33–1.7 ppb/s at 1 °C/min and 1.7–8.3 ppb/s at 5 °C/min for
20–100 ppb/°C parts.

### Cited Findings
- Rakon RST2520A (±0.5 ppm, −40…+85 °C, GNSS/communications): **frequency slope ±0.1 ppm/°C max**,
  assessed with at least one reading every 2 °C; **static temperature hysteresis 0.6 ppm** (at 25 °C
  before/after a reciprocal ramp over the operating range); ageing ±1 ppm/year; acceleration 2 ppb/g;
  footnote that parts should be shielded from drafts because air-current temperature changes cause
  short-term frequency drift. *Temperature coefficient (limit), hysteresis.* [M] —
  [Rakon RST2520A](https://www.rakon.com/hubfs/Files/Product%20datasheets/TCXO/TCXO%20RST2520A.pdf)
- Rakon IT3205CE 26 MHz (±0.5 ppm, −30…+85 °C, specification dated 2019): same draft warning; ±0.1 ppm
  supply sensitivity for ±5 %, ±0.2 ppm load sensitivity. [M] —
  [Rakon IT3205CE](https://www.rfmw.com/datasheets/rakon/IT3205CE%2026.000%20MHz%20%28T6237%29.pdf)
- Rakon RPT7050D (±0.2–0.5 ppm, −55…+105 °C): **slope ΔF/ΔT 20–100 ppb/°C measured at a 1 °C/minute
  ramp**; acceleration 0.2–0.5 ppb/g. *Temperature coefficient under a stated ramp.* [M] —
  [Rakon RPT7050D](https://www.rakon.com/hubfs/Files/Product%20datasheets/TCXO/TCXO%20RPT7050D.pdf)
- SiTime SiT5186 (MEMS, not quartz): for the ±0.5 ppm grade, slope ±15 ppb/°C typical and **dynamic
  frequency change during temperature ramp ±0.13 ppb/s typical**, both at a 0.5 °C/min ramp over
  −40…105 °C; ±0.21 ppb/s (±1 ppm grade) and ±0.50 ppb/s (±2.5 ppm grade). This is the only
  datasheet found that specifies a *rate* in ppb/s; it is a typical value at a slow ramp. [M] —
  [SiTime SiT5186 datasheet](https://www.sitime.com/datasheet/SiT5186)
- Typical qualification ramp rates are 0.5 or 1 °C/min, up to 5 °C/min for harsh deployments; a rain
  shower or a load change can move internal temperature by 10 °C; quartz TCXOs in the vendor's
  comparison degrade by ±200 to ±500 ppb through slope effects under transients. Vendor comparison
  favouring its own product. [M] —
  [SiTime, "Top 8 influencers of stability"](https://www.sitime.com/company/newsroom/blog/top-8-influencers-stability-precision-timing)
- Outside the rated range slope explodes: quartz TCXOs rated to +85 °C go from about 10 ppb/°C at
  85–95 °C to almost 3000 ppb/°C at 125 °C (5 industrial and 2 commercial devices). Relevant to a
  radio left in a hot vehicle only if the oscillator exceeds its rated range. [M] —
  [SiTime AN10063](https://www.sitime.com/support/resource-library/application-notes/an10063-tcxo-and-ocxo-stability-degradation)
- Airflow: in still air the vendor's MEMS and a quartz TCXO have similar Allan deviation at 1–100 s;
  under the light airflow of a small temperature chamber the quartz TCXO degrades by up to 38 times
  (already on file in the project as the SiTime vendor paper; re-opened). *Deviation ratio, not a
  rate.* [M] —
  [SiTime, MEMS Super-TCXO under environmental stress](https://www.sitime.com/sites/default/files/gated/Synch-System-Benefits-MEMS-Super-TCXO-under-Environmental-Stress.pdf)
- GNSS receiver practice: a trade article gives common limits for reference drift and jump as 40–500 ppb
  in the first seconds after power-up and **5 ppb per second thereafter**, and states that even
  minor thermal disturbance makes a TCXO drift and jump in the short term. *Design limit, not a
  measurement; no primary source given.* [A/M] —
  [Wong, EDN, 6 May 2013](https://www.edn.com/gnss-receiver-frequency-reference-for-successful-satellite-navigation/)
- u-blox: crystal and TCXO drift depends strongly on ambient temperature; quick temperature changes
  should be avoided because what matters to the receiver is Δf/Δt; modules should be kept away from
  fans and components with rapid temperature changes. Qualitative. [M] —
  [u-blox MAX TCXO-to-crystal migration guide](https://content.u-blox.com/sites/default/files/MAX-TCXO-to-Crystal-MigrationGuide_AppNote_UBX-20056846.pdf)
- Thermal-transient effect: in TCXOs it distorts the static frequency–temperature curve and shows up
  as apparent hysteresis, growing with the rate of temperature change. Qualitative tutorial
  statement (Vig). [P, classical tutorial; third-party hosted copy] —
  [Vig, dynamic f–T stability](https://pe2bz.philpem.me.uk/Detect-Sense/-%20Sound-Vibration/Info-903-Piezo-Quartz/Intro-01/vigdyntc.htm)
- Bare-TCXO bench notes (NZ0I, 24 Dec 2016; by ear on a receiver, via an Si5351 multiplied to VHF):
  a Fox FOX924B 25 MHz TCXO produced **frequency jumps of the order of 10 Hz at ~112 MHz and above**
  (*jump* ≈ 90 ppb [derived]) and was removed; an Abracon ASTX-H11 25 MHz TCXO moved less than 100 Hz
  at 144.42 MHz between roughly 5 °C and 50 °C applied by cold spray/soldering iron and settled in
  a few seconds (*excursion* <0.69 ppm; implied transient rate up to the order of 10² ppb/s
  [derived, upper bound, crude]). [A] —
  [receiver-development-platform group](https://groups.google.com/g/receiver-development-platform/c/igZDPQjMGv8)
- On file in the project and relied on here only for their coefficients: thermal-hysteresis
  compensation of a TCXO under thermal cycling, Sensors 20, 6812, DOI
  [10.3390/s20236812](https://doi.org/10.3390/s20236812) (verified via Crossref: Wang and Wu, 2020);
  chamber TCXO slope of about 3.5 ppb/°C, Sensors 22, 3135, DOI
  [10.3390/s22093135](https://doi.org/10.3390/s22093135) (verified via Crossref: Bui, Elango,
  Landry, 2022). [P]

### Inferences
- [derived] Rate = slope × ramp at the crystal (table in `tcxo_rig_rate_conversions.out.txt`):

  | slope | 0.02 °C/min | 0.1 °C/min | 0.5 °C/min | 1 °C/min | 2 °C/min | 5 °C/min |
  |---|---|---|---|---|---|---|
  | 3.5 ppb/°C (measured part, on file) | 0.001 | 0.006 | 0.029 | 0.058 | 0.12 | 0.29 |
  | 15 ppb/°C (SiT5186 typical) | 0.005 | 0.025 | 0.125 | 0.25 | 0.50 | 1.25 |
  | 20 ppb/°C (RPT7050D best grade) | 0.007 | 0.033 | 0.17 | 0.33 | 0.67 | 1.67 |
  | 100 ppb/°C (datasheet maximum) | 0.033 | 0.17 | 0.83 | 1.67 | 3.3 | **8.3** |

  (ppb/s, one oscillator). The project's 8.3 ppb/s figure coincides with a maximum-slope part under
  a 5 °C/min ramp at the crystal — a harsh-environment qualification rate.
- Measured radios are consistent with this picture if the reference sees 1–5 °C/min during key-down
  or fan transitions: the IC-705's 1.3–1.6 ppb/s needs, for example, 30–50 ppb/°C at 2–3 °C/min.
  The sign reversal in the IC-705 curve is the expected signature of compensation lag/thermal
  gradient (or of crossing a turning point of the residual curve); a static slope model cannot
  reproduce it.
- Static hysteresis of up to 0.6 ppm (datasheet) and the KX3's 0.5 ppm are of the same size as the
  whole tolerance band: after a heating episode the frequency can sit at a different offset for the
  same temperature.

### Gaps
- No peer-reviewed measurement of TCXO clock drift-rate (ppb/s) under thermal transients from the
  GNSS/cellular literature was opened: the planned searches (Curran, Lachapelle, Bhaskar, Petovello;
  smartphone GNSS clock studies; IFCS/EFTF papers; 3GPP NB-IoT drift assumptions) could not be run.
- No measured Allan deviation curve of a ±0.5 ppm quartz TCXO from 0.1 s to 1000 s in still air versus
  airflow was opened; the Microchip/Vectron airflow notes returned HTTP 403; time-nuts, leapsecond.com
  and EEVblog were not searched.
- No vendor chipset requirement table (slope and dynamic limits) from u-blox, Qualcomm, Broadcom or
  MediaTek was opened; two patents on micro-jumps and thermal lag were retrieved only as scanned
  images without a text layer and were not read.
- No datasheet for NDK, Epson, TXC, Murata, Abracon, Taitien or Connor-Winfield ±0.5 ppm parts was
  opened; residual frequency–temperature curves and steepest local slopes for specific parts are
  therefore represented only by the Rakon/SiTime limits above.

## Largest credibly measured rate of change in each condition; steps and jumps; summary table

### Takeaway
The largest thermal slew credibly measured on a modern ±0.5 ppm-class radio is about 1.6 ppb/s over
30 s (IC-705 key-down) and about 1.1 ppb/s over 15 s (IC-9700 fan transition); the largest reported
for any TCXO-equipped amateur radio is the 7–21 ppb/s T/R chirp of the IC-746/IC-910 family, which is
anecdotal and attributed to supply voltage rather than temperature. Steps exist independently of
slews: a 1.85 ppb fan-start jump on the IC-9700, firmware discipline corrections, and ~90 ppb jumps in
one low-cost TCXO.

### Cited Findings

Table: measured or derived rate of change by condition. "ppb/s" and "Hz/s" are secants over the
stated window for **one** radio; every secant is a lower bound on the peak rate inside its window.
M = measured value published by the source; R = read by me from the source's figure; D = derived
by me from published numbers (arithmetic in `tcxo_rig_rate_conversions.out.txt` and
`ic705_ab4oj_fig53_digitize.out.txt`).

| # | Condition | Device (units) | Carrier | Published observation | Window | Rate ppb/s (Hz/s at carrier) | Reference / gate | Class | M/R/D | Source |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 | Settled, receive, 30–60 min after switch-on | Yaesu FT-1000MP Mk-V Field + TCXO (1) | 14 MHz | much less than 0.5 Hz | 30 min | <0.02 (<0.0003) | HP 5370A + GPSDO for offset; drift partly from memory | C/A | D (upper bound) | [KO4BB 2006](https://www.mail-archive.com/time-nuts@febo.com/msg04405.html) |
| 2 | Settled, 3–6 h after switch-on | Ten-Tec Orion, Icom IC-756PROII (W1AW) | 40/80/160 m | 0.12 / 0.11 / 0.04 Hz | 3 h | 0.002–0.003 | counter | C/A | D | [NJ1Q in time-nuts](https://www.mail-archive.com/time-nuts@febo.com/msg04405.html) |
| 3 | Settled after warm-up, 50 % duty | Icom IC-9700 FW 1.11 (1) | 1296 MHz | ≤1 Hz within a 15 s transmission; plateau wander 1–2 Hz/min | 15 s; 60 s | ≤0.05 (≤0.07); 0.01–0.03 | GPS-locked HP 5351B | C | M; R | [ARRL Lab, QST Jan 2020](https://www.arrl.org/files/file/ProductReviewsForDeb/2020/0120.pdf) |
| 4 | Settled, receive, disciplined to REF IN | Icom IC-9700 FW 1.30 (1) | 144.1 MHz | +0.15 Hz | 30 min | 0.0006 (not free-running) | GPS standard, 0.01 Hz counter | C | D | [AB4OJ App. 5](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf) |
| 5 | HVAC / room cycling | — | — | **no measurement found** | — | 0.03–0.17 at 0.1 °C/min (20–100 ppb/°C); 0.006 for a 3.5 ppb/°C part | datasheet slope × assumed ramp | M | D (not measured) | [Rakon RPT7050D](https://www.rakon.com/hubfs/Files/Product%20datasheets/TCXO/TCXO%20RPT7050D.pdf), [RST2520A](https://www.rakon.com/hubfs/Files/Product%20datasheets/TCXO/TCXO%20RST2520A.pdf) |
| 6 | Day/night shack temperature | 2 m WSPR stations (unspecified) | 144 MHz | as much as 50 Hz (347 ppb) | ~12 h | 0.008 average (excursion evidence only) | WSPR spots | A | D | [N6GN 2012](https://groups.google.com/g/2-meter-wspr/c/-hDK071K1iM) |
| 7 | Warm-up, minutes 5–10 | Icom IC-7100 (1) | 430 MHz | about 30 Hz | 5 min | 0.23 (0.10) | rubidium | C (on file; not re-opened) | D | [PA2S](https://dx.nl/?p=1200) |
| 8 | Warm-up with 15 s/15 s FT8 duty, from cold | Icom IC-9700 FW 1.11 (1) | 432 MHz | 7 Hz in first minute; 17 Hz (39 ppb) total by 17 min | 60 s | 0.27 (0.12) | GPS-locked HP 5351B | C | R, D | [ARRL Lab](https://www.arrl.org/files/file/ProductReviewsForDeb/2020/0120.pdf) |
| 9 | same | same | 1296 MHz | 7 Hz in steepest minute; 35 Hz (27 ppb) by 12 min | 60 s | 0.09 (0.12) | same | C | R, D | [ARRL Lab](https://www.arrl.org/files/file/ProductReviewsForDeb/2020/0120.pdf) |
| 10 | Warm-up, receive, first 30 min | FT-1000MP Mk-V Field + TCXO (1) | 14 MHz | a couple of Hz | 30 min | ≈0.08 average | from memory | A | D | [KO4BB 2006](https://www.mail-archive.com/time-nuts@febo.com/msg04405.html) |
| 11 | **Continuous key-down 10 W** | Icom IC-705 (1) | 432.1 MHz | +41 Hz rise then −88 Hz fall; 203 ppb p-p in 5 min | 30 s / 60 s / 120 s | **1.57 / 1.28 / 0.97** (0.68 / 0.55 / 0.42); −14 % on alternative time scale | GPS-clocked HP 8563E waterfall | C | R, D | [AB4OJ IC-705 Fig. 53](https://www.qsl.net/ab4oj/icom/ic705/705notes.pdf) |
| 12 | **Key-down 75 W, fan on/off** | Icom IC-9700 FW 1.10, REF IN connected (1) | 1241.1 MHz (RX) | +18 Hz in 15 s (fan on); −21 Hz in 15 s (fan off) | 15 s | **+0.97 / −1.13** (1.2 / 1.4) | GPS standard, 0.1 Hz counter | C | D | [AB4OJ App. 2](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf) |
| 13 | Intermittent TX, early in session | Icom IC-9700 FW 1.11 (1) | 1296 MHz | max 2 Hz within a 15 s transmission | 15 s | 0.10 (0.13) | GPS-locked counter | C | M, D | [ARRL Lab](https://www.arrl.org/files/file/ProductReviewsForDeb/2020/0120.pdf) |
| 14 | WSPR, 2-min TX | Icom IC-705 (1) | 432 MHz | 2 Hz | 110.6 s | 0.042 (0.018) | WSPR decode | A | D | [EI7GL relaying VK7HH](https://ei7gl.blogspot.com/search/label/G3SJX) |
| 15 | WSPR, 2-min TX | Icom IC-7300 (1) | 70 MHz | drift −2 (integer; unit ambiguous) | 110.6 s or 60 s | 0.26 or 0.48 (0.018–0.033) | WSPR decode | A | D | [G0MJI](https://www.qsl.net/g0mji/IC-7300%20A%20Wsprers%20View.html) |
| 16 | Recovery after 2 × 300 s TX at ≤5 W | QRP Labs QDX, 25 MHz TCXO (1) | 10 MHz | 0.75 Hz shift, τ ≈ 230 s, 0.2 Hz residual | τ | 0.24 initial (0.0024) | GPSDO, fldigi | C | D | [Griffiths et al. 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf) |
| 17 | During TX | Kenwood TS-2000 (owner's units) | 144 MHz | 1–2 Hz per transmission | not stated (30–60 s assumed) | 0.12–0.46 | not stated | A | D | [W7IUV 2008](https://groups.google.com/g/pnwvhfs/c/rvPW1-Hgn48) |
| 18 | T/R cycling, 1 min periods | Icom IC-746PRO + QH-4 heater (not TCXO) (1) | 144 MHz (context) | about 10 Hz by end of each RX minute | 60 s | 1.16 (0.17) | GPSDO counter | C | D | [ON7EQ](https://www.qsl.net/on7eq/projects/ic746pro_ic7400_master_oscillator_sync.htm) |
| 19 | **T/R transition chirp** | Icom IC-746 with TCXO option; IC-910 (several) | 144 MHz | 20–30 Hz (139–208 ppb), within first 10–20 s | 10–20 s (from a second source) | **≈7–21** (1–3) | waterfall / WSJT | A | D, low confidence | [W7IUV](https://groups.google.com/g/pnwvhfs/c/rvPW1-Hgn48), [N6GN](https://groups.google.com/g/2-meter-wspr/c/-hDK071K1iM) |
| 20 | Key-down, non-TCXO baseline | Icom IC-746 stock (several) | 144 MHz | up to 100 Hz in 2 min; 15–20 Hz in first 15 s | 120 s; 15 s | 5.8; 6.9–9.3 | second receiver + SpecJT | A/C | D | [pnwvhfs 2008](https://groups.google.com/g/pnwvhfs/c/rvPW1-Hgn48) |
| 21 | Heating 25→52 °C (transmit heat), table-compensated synthesiser | Elecraft KX3 (1) | 50 MHz (context) | about 50 Hz (1 ppm); 25 Hz hysteresis | 27 °C | 0.3–0.6 at 0.5–1 °C/min (coefficient × assumed ramp) | not stated | A | D (not measured as a rate) | [OZ7BQ 2018](https://www.mail-archive.com/elecraft@mailman.qth.net/msg221834.html) |
| 22 | Vehicle / outdoor / sunlit | — | — | **no measurement found** | — | 0.33–1.7 at 1 °C/min; 1.7–8.3 at 5 °C/min (20–100 ppb/°C) | datasheet slope × qualification ramp | M | D (not measured) | [Rakon RPT7050D](https://www.rakon.com/hubfs/Files/Product%20datasheets/TCXO/TCXO%20RPT7050D.pdf), [SiTime ramp rates](https://www.sitime.com/company/newsroom/blog/top-8-influencers-stability-precision-timing) |
| 23 | Slow ramp 0.5 °C/min (datasheet) | SiTime SiT5186 ±0.5 ppm (MEMS) | — | ±0.13 ppb/s typical | ramp | 0.13 | datasheet | M | M | [SiT5186](https://www.sitime.com/datasheet/SiT5186) |
| 24 | GNSS design limit after power-up | generic TCXO | — | 5 ppb/s (40–500 ppb in first seconds) | — | 5 (limit, not a measurement) | none given | A/M | M | [EDN 2013](https://www.edn.com/gnss-receiver-frequency-reference-for-successful-satellite-navigation/) |
| 25 | Deliberate thermal shock, bare TCXO | Abracon ASTX-H11 25 MHz (1) | 144.42 MHz (multiplied) | <100 Hz, settles in a few seconds | ~3 s | <~230 (crude upper bound) | by ear | A | D | [NZ0I 2016](https://groups.google.com/g/receiver-development-platform/c/igZDPQjMGv8) |

Steps and jumps (not slews):
- Fan-start jump, IC-9700: +2.3 Hz at 1241.1 MHz = **1.85 ppb**, effectively instantaneous at the
  0.1 Hz counter's update rate. [C] — [AB4OJ App. 2](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf)
- Reference synchronisation: engaging IC-9700 "Sync to REF IN" removed a 12.0 Hz error at 144.1 MHz
  (**83 ppb**) in one operation; the firmware scheme is a periodic frequency correction, so smaller
  corrections recur in operation (size and interval not documented in anything opened). [C] —
  [AB4OJ App. 5](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf);
  [amsat-bb](https://mail.amsat.org/archives/pipermail/amsat-bb/2020-February/076291.html)
- KiwiSDR GPS aiding is likewise an intermittent correction; its one-second frequency error has a
  4.6 ppb standard deviation at 10 MHz. [C] —
  [Griffiths et al. 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf)
- A low-cost TCXO (Fox FOX924B) producing ≈10 Hz jumps at ≥112 MHz (**≈90 ppb**), by ear. [A] —
  [NZ0I 2016](https://groups.google.com/g/receiver-development-platform/c/igZDPQjMGv8)
- Fan-speed-related changes of several hertz at 430 MHz on the IC-7100 (≈2.3 ppb per hertz) are on
  file from PA2S; not re-verified. [C, on file] — [PA2S](https://dx.nl/?p=1200)
- Decoder allowances, for scale only (not measurements, and they include path Doppler): WSJT-X
  suggests a Q65-60A drift setting that accommodates up to 20 Hz/minute for 50/144 MHz EME and a
  Q65-15C setting for about 20 Hz/s at 10 GHz [M] —
  [WSJT-X 2.5.4 user guide](https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.5.4.html); FST4/FST4W
  require oscillator drift plus path Doppler to stay below the tone spacing over the whole sequence
  (0.56 Hz for 300 s, 0.18 Hz for 900 s, 0.089 Hz for 1800 s) [M] —
  [FST4/FST4W Quick-Start Guide](https://wsjt.sourceforge.io/FST4_Quick_Start.pdf). At 14 MHz the
  FST4W-1800 requirement is 6.4 ppb over 30 minutes ≈ 0.0035 ppb/s [derived].

### Inferences
- Second-derivative evidence matters for a receiver that hypothesises linear drift over a window:
  the two best traces show |d²f/dt²| of 0.03–0.08 ppb/s² at thermal events (IC-705 turnover;
  IC-9700 fan-off), so a constant-rate model is valid for at most a few tens of seconds around such
  events.
- Published secants at 15–60 s windows are the shortest available; nothing found resolves slews at
  1–5 s. The fan-start jump shows that sub-second structure exists.

### Gaps
- No ppb/s measurement at all exists in the opened material for HVAC cycling, sunlit/cloudy
  transitions, vehicle parking, shade, forced cooling airflow on a transceiver, or humidity. Rows 5
  and 22 are datasheet arithmetic, not evidence of what radios do.
- PLL-relock, reference-switching and DDS-truncation steps in specific radios were not documented in
  anything opened, apart from the IC-9700 synchronisation behaviour.

## How representative is the IC-7100, and how much worse are the worst units and models?

### Takeaway
On the limited comparable evidence the IC-7100 looks typical of the modern Icom ±0.5 ppm class in
warm-up (≈0.2 ppb/s over minutes, tens of ppb in excursion, fan-related changes of a few ppb to
~10 ppb). The worst modern cases are about 5–7 times faster (IC-705 key-down, IC-9700 fan
transitions) and the worst older TCXO-equipped designs are 30–90 times faster for 10–20 s.

### Cited Findings
- IC-7100 warm-up secant 0.23 ppb/s (minutes 5–10), on file, single unit —
  [PA2S](https://dx.nl/?p=1200); IC-9700 warm-up under FT8 duty 0.09–0.27 ppb/s (60 s secants) and
  27–39 ppb total — [ARRL Lab](https://www.arrl.org/files/file/ProductReviewsForDeb/2020/0120.pdf);
  IC-7300 0.26–0.48 ppb/s during a WSPR transmission at 70 MHz —
  [G0MJI](https://www.qsl.net/g0mji/IC-7300%20A%20Wsprers%20View.html); QDX 0.24 ppb/s initial
  recovery — [Griffiths et al. 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf).
- IC-705 key-down 1.3–1.6 ppb/s and 203 ppb in five minutes —
  [AB4OJ IC-705](https://www.qsl.net/ab4oj/icom/ic705/705notes.pdf); IC-9700 fan transitions
  ≈1 ppb/s — [AB4OJ IC-9700](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf); IC-9700 extreme
  excursions before fixes ≈0.31–0.35 ppm (indirect) —
  [PA2V](https://www.ok2kkw.com/pa2v/ic9700_drift_solution.htm).
- IC-746/IC-910 with TCXO: 139–208 ppb chirp at every transmission —
  [pnwvhfs](https://groups.google.com/g/pnwvhfs/c/rvPW1-Hgn48); KX3 on 6 m: 1 ppm over the
  transmit-heating range with 0.5 ppm hysteresis —
  [Elecraft list](https://www.mail-archive.com/elecraft@mailman.qth.net/msg221834.html).
- Best case of the class: TS-2000 1–2 Hz per VHF transmission (7–14 ppb) —
  [pnwvhfs](https://groups.google.com/g/pnwvhfs/c/rvPW1-Hgn48); settled HF receive ≤0.02 ppb/s —
  [KO4BB](https://www.mail-archive.com/time-nuts@febo.com/msg04405.html).

### Inferences
- Unit-to-unit and model-to-model spread at equal nominal tolerance spans about two orders of
  magnitude in slew (≈0.05 to ≈1.6 ppb/s for modern radios under transmit duty; up to ≈20 ppb/s for
  the older chirping designs), driven by thermal layout (PA and fan airflow relative to the
  reference), reference architecture and supply regulation rather than by the ppm rating.
- The IC-7100 evidence itself is one unit, one author, and was not re-verified here; calling it
  "representative" is a judgement from the similarity of its warm-up numbers to the IC-9700 and
  IC-7300 figures, not a demonstrated population result.

### Gaps
- No source measured more than one unit of the same model under the same protocol, so genuine
  unit-to-unit spread is unquantified.
- No IC-7100 key-down trace comparable to the IC-705 one was found.

## Recent work (2018–2026) and contradictions with older assumptions

### Takeaway
The older working assumption, that a TCXO-equipped radio is stable to a fraction of a hertz once
warm, survives only for settled receive at HF. Work since 2019 shows that modern direct-sampling
radios with the same ±0.5 ppm rating slew at ~1 ppb/s under transmit and fan events, and that
vendors now document airflow and ramp sensitivity explicitly.

### Cited Findings
- Classical position (2006): a TCXO-equipped HF transceiver drifts much less than 0.5 Hz at 14 MHz
  after its first half hour; station radios drift ≈0.1 Hz over three hours. [C/A] —
  [time-nuts "FMT" thread](https://www.mail-archive.com/time-nuts@febo.com/msg04405.html)
- 2019–2020: the IC-9700 at launch was inadequate for EME and some UHF narrow-band digital work
  until firmware discipline (V1.10/V1.11, 2019) and third-party injection locking (2020) — a
  ±0.5 ppm radio whose problem was rate and excursion, never tolerance. [C] —
  [AB4OJ](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf);
  [QST Jan 2020](https://www.arrl.org/files/file/ProductReviewsForDeb/2020/0120.pdf);
  [amsat-bb 2020](https://mail.amsat.org/archives/pipermail/amsat-bb/2020-February/076291.html)
- 2020: IC-705 key-down trace, 0.2 ppm in seven minutes with a sign reversal. [C] —
  [AB4OJ IC-705](https://www.qsl.net/ab4oj/icom/ic705/705notes.pdf). This directly contradicts the
  contemporaneous "no drift" blog claim based on HF WSPR —
  [OH8STN](https://oh8stn.org/blog/2020/10/29/icom-ic-705-frequency-drift/) — and a second-hand
  2 Hz/2 min WSPR report at 432 MHz —
  [EI7GL](https://ei7gl.blogspot.com/search/label/G3SJX). The three are reconcilable: duty and
  power differ by an order of magnitude and WSPR at HF cannot resolve 10⁻⁸.
- 2021–2023: HamSCI results show undisciplined amateur receivers are the limiting factor for
  sub-hertz ionospheric Doppler work and GPSDO-referenced stations are needed for consistent data.
  [P] — [Collins et al. 2021/2022, DOI 10.1109/LGRS.2021.3063361](https://doi.org/10.1109/LGRS.2021.3063361);
  [Collins et al. 2023, DOI 10.5194/essd-15-1403-2023](https://doi.org/10.5194/essd-15-1403-2023)
- 2022–2023: FST4W spectral-spread budgets quantify equipment contributions (GPSDO transmitter and
  GPSDO receiver together ≈6 mHz; GPS-aided KiwiSDR ≈68 mHz; TCXO QDX on receive ≈20 mHz, with a
  one-second frequency-error standard deviation of 8 mHz at 10 MHz) and record that TCXO
  transceivers need many minutes after transmitting before 300 s and longer integrations are
  viable. [C] — [Griffiths et al. 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf);
  [Griffiths 2023](https://www.hamsci.org/node/697)
- 2018–2021 component literature: datasheets now state slope under a defined ramp, a dynamic ppb/s
  figure (MEMS), and draft warnings for quartz TCXOs, replacing the single ppm-over-temperature
  number. [M] — [Rakon RPT7050D](https://www.rakon.com/hubfs/Files/Product%20datasheets/TCXO/TCXO%20RPT7050D.pdf);
  [Rakon IT3205CE (2019)](https://www.rfmw.com/datasheets/rakon/IT3205CE%2026.000%20MHz%20%28T6237%29.pdf);
  [SiT5186](https://www.sitime.com/datasheet/SiT5186)
- A 2025 blog asserts that feeding the IC-9700 REF IN from a GPS clock keeps it within 1 Hz on all
  bands with no injection board; it reports an expectation, not a measurement, and conflicts with
  the 2019–2020 finding that REF IN discipline reduces but does not remove transmit drift. [A] —
  [W8TN 2025](https://w8tn.blogspot.com/2025/09/adding-leo-bodnar-gpsdo-to-ic-9700.html) versus
  [AB4OJ App. 2](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf)

### Inferences
- The disagreement between "TCXO rigs are stable" (older, HF, receive, hertz-resolution methods) and
  "TCXO rigs slew at ~1 ppb/s" (newer, UHF, transmit, GPS-referenced instruments) is one of
  measurement resolution and operating condition, not of oscillator generation.

### Gaps
- Nothing dated 2024–2026 with new quantitative drift measurements was found beyond the 2025 blog;
  later firmware behaviour of the IC-9700/IC-905 family and any Icom/Yaesu designs with built-in GPS
  discipline were not researched.

## How well are the 0.33 / 1.0 / 8.3 ppb/s pairwise allowances supported?

### Takeaway
0.33 ppb/s is well supported, with roughly tenfold margin, only for two warmed-up radios in
receive-like thermal steady state; it is exceeded by a single radio during warm-up, intermittent
transmission or key-down. 1.0 ppb/s is plausible as an HVAC bound (by datasheet arithmetic only) but
is at or below what one transmitting radio does on its own for tens of seconds. 8.3 ppb/s exceeds
every thermal slew measured on a modern radio by a factor of about five and equals the datasheet
maximum slope under a 5 °C/min ramp, but has no direct measurement behind it for vehicles or outdoor
use and does not cover T/R chirps or steps.

### Cited Findings
- Settled evidence: <0.02 ppb/s (30–60 min after switch-on, HF receive), 0.002–0.003 ppb/s (3–6 h),
  ≤0.05 ppb/s within a 15 s transmission after warm-up (rows 1–3). Sources:
  [KO4BB/NJ1Q](https://www.mail-archive.com/time-nuts@febo.com/msg04405.html),
  [ARRL Lab](https://www.arrl.org/files/file/ProductReviewsForDeb/2020/0120.pdf).
- Warm-up and light-duty evidence: 0.04–0.5 ppb/s per radio with 5-minute excursions up to ≈70 ppb
  (rows 7–10, 13–17). Sources as tabulated.
- Key-down and fan evidence: 0.97–1.57 ppb/s per radio over 15–60 s; 203 ppb in five minutes
  (rows 11–12). Sources: [AB4OJ IC-705](https://www.qsl.net/ab4oj/icom/ic705/705notes.pdf),
  [AB4OJ IC-9700](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf).
- Older-design and architecture outliers: 1.16 ppb/s per receive minute (IC-746PRO with heater),
  ≈7–21 ppb/s T/R chirp (IC-746/IC-910 with TCXO), 1 ppm over the heating range (KX3) (rows 18–21).
- Datasheet envelope: 20–100 ppb/°C at 1 °C/min; ramps of 0.5–1 °C/min typical and 5 °C/min harsh;
  GNSS practice quotes a 5 ppb/s limit (rows 22–24).

### Inferences
- **0.33 ppb/s pairwise (0.1 ppm per five minutes), "steady room".** Supported for the condition it
  names if "steady" also means both radios have been on for at least ~30–60 minutes and neither
  has just changed its transmit duty: measured single-radio values are ≤0.02–0.05 ppb/s, so a pair
  is ≤~0.1 ppb/s. Not supported as a general moderate default: one radio in warm-up (0.23–0.27
  ppb/s) plus a second in the same state reaches or exceeds it, and the excursion form is exceeded
  by one key-down IC-705 alone (203 ppb in five minutes versus 100 ppb allowed for the pair).
- **1.0 ppb/s pairwise (0.3 ppm per five minutes), "indoor HVAC".** As an HVAC figure it is
  conservative by arithmetic: even a maximum-slope part needs ~0.6 °C/min at the crystal to reach
  1 ppb/s, far faster than room air cycling could drive the inside of a radio; but there is **no
  measurement** to confirm it. As a severe-condition default it is too low for transmitting pairs:
  a single radio reaches 1.0–1.6 ppb/s for 15–60 s at key-down or fan events, so a pair of such
  radios can reach ~2–3 ppb/s over tens of seconds. Its five-minute excursion (300 ppb) does cover
  one key-down radio (203 ppb) against a quiet partner, and two typical warm-ups (≈2 × 70 ppb).
- **8.3 ppb/s pairwise (0.5 ppm per minute), "rapid thermal change".** Above all measured modern
  thermal slews (maximum 1.57 ppb/s single radio; ≈3 ppb/s for a pessimistic pair), i.e. margin of
  about 2.5–5×. It coincides with one maximum-slope TCXO (100 ppb/°C) under a 5 °C/min ramp; two
  such oscillators ramping in opposite senses would give 16.7 ppb/s, so it is not a hard worst case
  even by datasheet. It is at the low edge of the anecdotal 7–21 ppb/s T/R chirp of TCXO-equipped
  IC-746/IC-910 radios, and it says nothing about steps (1.85 ppb fan jump; tens-of-ppb discipline
  corrections; ≈90 ppb jumps in one low-cost part), which a slew allowance cannot represent.
- Evidence-based default ranges suggested by this review (single radio; multiply by up to two for
  a pair, and treat every value as a secant-based lower bound on the instantaneous peak):
  moderate (settled, both ends warm, no duty change) ≤0.05 ppb/s with ≤20 ppb per five minutes;
  severe (warm-up, intermittent transmit, fan cycling) 0.3–0.5 ppb/s with 70–100 ppb per five
  minutes; very severe (continuous key-down from rest, fan transitions) 1–1.6 ppb/s for up to a
  minute, ≈200 ppb per five minutes, with rate reversals inside 60–90 s; worst case (harsh ramp on
  a maximum-slope part, or legacy T/R chirp) 8–20 ppb/s for 10–20 s. These are inferences from few
  units and should be labelled as such wherever reused.
- The allowances are stated as rates, but the measurements show that the **shape** matters as much:
  non-monotonic responses with |d²f/dt²| ≈ 0.03–0.08 ppb/s², hysteresis of 0.5–0.6 ppm, and
  discrete jumps. A long-integration receiver needs an excursion bound per window and a curvature
  or jump allowance in addition to a slew rate.

### Gaps
- Sources **not accessed** (paywalled, unreachable, or never searched because the shared web-search
  budget was exhausted), with what was expected from each:
  - PA2S, dx.nl/?p=1200 — TLS certificate expired on the review date; expected re-verification of
    the IC-7100 rubidium-referenced warm-up and fan data that the project already holds.
  - groups.io IC-9700 archive; VK4GHZ IC-9700 pages (HTTP 403); GM4FVM blog post (HTTP 404); VK7MO
    test report; AMSAT-BB hyperkitty thread with the Symmetricom 5125A measurements (HTTP 403);
    Leo Bodnar product notes — expected the pre-firmware fan-cycle sawtooth amplitude/period and
    locked versus unlocked Allan deviation.
  - VERON a08 page on TCXO-9 airflow in the FT-897D (HTTP 404); WiMo TCXO-9 page (HTTP 403); KV5R
    IC-7100 calibration page (TLS error); RadioReference IC-7300 and IC-9700 threads (HTTP 503) —
    expected Yaesu TCXO-9 drift after transmit and further anecdotal IC-7300/IC-7100/IC-9700 data.
  - Microchip/Vectron application notes on airflow and on dynamic-environment phase error
    (HTTP 403); DTIC ADA505223 (HTTP 403) — expected TCXO Allan deviation in still air, under a fan
    and under a cover, and classical TCXO thermal-transient analysis.
  - US patents 10,404,209 (thermal lag between sensor and crystal) and 10,802,156 (TCXO micro-jumps
    in GNSS) — retrieved only as scanned images without text; expected lag time constants,
    frequency-acceleration estimates and jump sizes. Figures attributed to them in search summaries
    are deliberately not used.
  - Never searched: GNSS/cellular peer-reviewed literature on oscillator dynamics (ION Navigation,
    GPS Solutions, IEEE TAES, ION GNSS+, IFCS/EFTF; 3GPP drift assumptions); time-nuts,
    leapsecond.com, febo.com oscillator pages and EEVblog TCXO traces; ARRL FMT result tables and
    K5CM/W8KSE pages; QEX articles; Sherwood Engineering; RSGB RadCom originals; QO-100/AMSAT-DL
    notes; EME and microwave operators' pages; wsprdaemon technical notes; HamSCI Grape hardware
    papers; manufacturer manuals for Yaesu, Kenwood, Elecraft, Flex, SunSDR, SDRplay; NDK, Epson,
    TXC, Murata, Abracon, Taitien and Connor-Winfield TCXO datasheets.
- DOI status: 10.5194/essd-15-1403-2023 verified (Crossref metadata matches); 10.3390/s20236812 and
  10.3390/s22093135 verified (Crossref metadata matches; both papers are on file, not re-read);
  10.1109/LGRS.2021.3063361 verified (printed in the opened paper; handle resolves to IEEE Xplore
  document 9377452; the Crossref metadata request returned HTTP 429). No other DOI is cited.
- What the evidence base does **not** establish: any population statistic (all rows are single
  units or anecdotes); any slew at time scales under 15 s; any behaviour in vehicles, sunlight,
  shade transitions, forced external airflow or humidity; the pairwise behaviour of two real radios
  measured against each other (every source measured one radio against a reference).

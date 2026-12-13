# Measured frequency-versus-time behaviour of real HF, CB, portable and weak-signal radios (gap-closing pass)

Review date: 12 December 2026. Scope: how fast the carrier or tuning frequency of real radios moves
(rate, ppb/s, at a stated carrier) and how far it moves over stated windows, under warm-up, transmit
keying, fan cycling, room-temperature cycling, sun and cloud, outdoor and vehicle use. The reader uses
it to judge the declared pairwise frequency-slew allowances (steady room / indoor HVAC / rapid thermal
change): cheap SSB crystal 2.7 / 13 / 27 ppb/s; ±0.5 ppm TCXO transceiver 0.33 / 1.0 / 8.3 ppb/s;
free-running crystal 3.3 / 13 / 67 ppb/s. This pass looks for measurements the earlier reviews in this
directory could not reach (`review-low-cost-ssb-radio-references.md`,
`review-tcxo-amateur-transceivers.md`); findings already on file there are referred to as "on file"
and are not re-derived.

Conventions used throughout:

- Evidence class: **[P]** peer-reviewed; **[P-conf]** conference paper; **[S]** standard or regulatory
  filing; **[M]** manufacturer manual, specification or application note; **[L]** laboratory-style
  review with a stated method; **[C]** community bench measurement with a stated reference or
  instrument; **[A]** anecdote or unmeasured claim. Where a source sits between two classes both are
  given and the weaker one governs.
- Quantity type is named for every number: *rate over a window*, *excursion over a window*, *tempco*,
  *step*, *static tolerance*, *deviation*. A tolerance or a deviation is never used as a rate.
- **[derived]** marks my arithmetic; every such value is reproduced by the standard-library script
  `_appraisal/oscillator/Fable-5.2/literature-checks/radio_frequency_time_trace_conversions.py`, whose
  saved output `radio_frequency_time_trace_conversions.out.txt` is cited below by its section labels
  (S0 to S10). **plot** marks a value I read off a published figure. **[assumed]** marks a window or
  carrier the source does not state. A rate obtained from an excursion over a window is a secant, so
  it is a **lower bound** on the peak rate inside that window. Rates are for **one** unit unless
  "pairwise" is written.
- Scale (S0) [derived]: 1 ppb/s is 0.027 Hz/s at 27 MHz, 2.4 Hz/s at 2400 MHz and 9.75 Hz/s at a
  9750 MHz LNB oscillator. The declared allowances are 0.073 / 0.353 / 0.734 Hz/s at 27.185 MHz
  (cheap SSB), 0.0047 / 0.0141 / 0.117 Hz/s at 14.097 MHz (TCXO rig) and 32 / 127 / 653 Hz/s at
  9750 MHz (free-running crystal).
- Text from sources is paraphrased; numbers and their context are kept.
- Search limits: web search worked in this pass (about 50 searches and about 95 page or file
  retrievals). Sites that refused automated retrieval (HTTP 402/403, bot checks, DNS failures) were
  not bypassed and are listed at the end with what was expected from them. Nothing was posted,
  registered or signed in to. Requests carried only generic technical search terms.
- Roughly 35 review documents and about 25 forum threads were opened and contained no
  frequency-versus-time measurement; they are recorded as negative results because the absence is
  itself a finding for this question.

## 1. Laboratory-style reviews and manufacturer stability specifications with time clauses

### Takeaway

Published laboratory-style reviews almost never measure drift. Of about 35 review documents opened
(ARRL QST product reviews, RadCom reviews, AB4OJ/VA7OJ test reports), only the AB4OJ IC-9700 report
(re-read here; the IC-705 report is on file) contains a frequency-versus-time table. Manufacturer
specifications with a time clause are therefore the only "official" bound on warm-up behaviour:
non-TCXO HF rigs are specified at ±4 to ±7 ppm during the first hour and ±1 ppm per hour afterwards
(0.28 ppb/s average [derived]); TCXO rigs are specified at ±0.5 ppm after 1 or 5 minutes, with no
limit on rate inside that first interval.

### Cited Findings

1. **[L] rate over 15 s windows; excursion; step. Icom IC-9700, 1 unit, firmware 1.10, 7 June 2019.**
   Receive error at 1241.1 MHz read on a 0.1 Hz counter (radio and counter both on a GPS-derived
   10 MHz house standard, so the residual is the radio's internal clock path) while keying 75 W RTTY
   on 432.1 MHz at room ambient. Table 21 gives the error at 0, 15, ..., 120 s as +2, +20, +30, +30,
   +9, +8, +2, −3, +1 Hz, with the fan starting near 15 s and stopping near 60 s; a first run showed
   −0.3 → −0.6 Hz, a jump to +1.7 Hz when the fan started, then +3 and −5 Hz. The report attributes
   the effect to fan-moved PA heat reaching master oscillator X8601, described as a non-compensated
   ambient-temperature 49.152 MHz VCXO. Table 22 (firmware 1.30, 19.3 °C, after 1 h warm-up) shows an
   unsynchronised offset of +12.0 Hz at 144.1 MHz and at most 0.3 Hz change over 30 minutes after
   reference sync on 144.1, 432.1 and 1260.1 MHz
   ([AB4OJ IC-9700 report](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf)).
   [derived, S4] +18 Hz in 15 s = +0.97 ppb/s; −21 Hz in 15 s = −1.13 ppb/s; peak excursion +28 Hz =
   22.6 ppb; fan-start step 2.3 Hz = 1.9 ppb; +12.0 Hz at 144.1 MHz = 83 ppb.
2. **[L, secondary table] excursion over the first hour. Four HF transceivers, one unit each
   presumed.** A 2002 QST article on frequency measurement tabulates "warm-up drift (1st hour)" as
   ±1 Hz (IC-781), ±4 Hz (TS-2000), ±2 Hz (FT-1000) and ±1 Hz (FT-1000MP Mark V); the carrier
   frequency and method are not stated in the table
   ([QST Oct 2002 FMT article](https://fmt.arrl.org/FMTOct2002QST.pdf)).
   [derived, S5, carrier assumed] at 10 MHz these are 100 to 400 ppb in the hour, 0.03 to 0.11 ppb/s.
3. **[M] static tolerance with time clause. Icom IC-706MKIIG and IC-7400 (non-TCXO standard
   reference).** Less than ±7 ppm from 1 minute to 60 minutes after power-on, then a rate of change
   below ±1 ppm per hour at +25 °C, and ±5 ppm over 0 to 50 °C
   ([IC-706MKIIG manual](https://www.manualslib.com/manual/75716/Icom-I706mktmg.html?page=69),
   [IC-7400 manual](https://www.manualslib.com/manual/605931/Icom-Ic-7400.html?page=112)).
   The IC-9100 is specified at less than ±0.5 ppm from 5 minutes after power-on over 0 to 50 °C
   ([IC-9100 manual](https://www.manualslib.com/manual/794555/Icom-Ic-9100.html?page=4)).
   [derived, S5] ±7 ppm crossed once in 59 minutes is 1.98 ppb/s one-sided (3.95 ppb/s edge to edge);
   ±1 ppm/h is 0.278 ppb/s.
4. **[M, third-party transcription of manufacturer specifications] static tolerance with time
   clause.** Yaesu FT-817: ±4 ppm up to 60 minutes after power-on, then ±1 ppm/hour at 25 °C, ±0.5 ppm
   with the optional TCXO-9 ([FT-817](https://www.rigpix.com/yaesu/ft817.htm)); FT-857D: ±4 ppm
   during the first 60 minutes, 1 ppm/hour thereafter, ±0.5 ppm option
   ([FT-857D](https://www.rigpix.com/yaesu/ft857d.htm)); FT-450D: ±1 ppm/hour at 25 °C after warm-up
   ([FT-450D](https://www.rigpix.com/yaesu/ft450d.htm)); FT-991A and FTDX10: ±0.5 ppm after 1 minute
   ([FT-991A](https://www.rigpix.com/yaesu/ft991a.htm),
   [FTDX10](https://www.rigpix.com/yaesu/ftdx10.htm)); FT-818 ±0.5 ppm at 25 °C and FT-891 ±0.5 ppm
   over −10 to +50 °C ([FT-818](https://www.rigpix.com/yaesu/ft818.htm),
   [FT-891](https://www.rigpix.com/yaesu/ft891.htm)); Icom IC-7100: ±0.5 ppm over 0 to 50 °C after
   5 minutes ([IC-7100](https://www.rigpix.com/icom/ic7100.htm)); IC-7300, IC-705 and IC-9700:
   ±0.5 ppm over −10 to +60 °C with no time clause
   ([IC-7300](https://www.rigpix.com/icom/ic7300.htm), [IC-705](https://www.rigpix.com/icom/ic705.htm),
   [IC-9700](https://www.rigpix.com/icom/ic9700.htm)); IC-718: ±350 Hz over 0 to 50 °C
   ([IC-718](https://www.rigpix.com/icom/ic718.htm)); Kenwood TS-590SG: ±5 ppm, ±0.5 ppm option
   ([TS-590SG](https://www.rigpix.com/kenwood/ts590sg.htm)); Elecraft KX2: ±1 ppm after 5 minutes at
   25 °C ([KX2](https://www.rigpix.com/elecraft/kx2.htm)); Xiegu G90: ±1 ppm after 60 minutes
   ([G90](https://www.rigpix.com/xiegu/xiegu_g90.htm)); Xiegu X6100: ±1.5 ppm at 25 °C within 10 to
   30 minutes after power-on, 1 ppm per hour thereafter
   ([X6100](https://www.rigpix.com/xiegu/x6100.htm)).
   [derived, S5] ±4 ppm in 60 minutes is 1.11 ppb/s one-sided; ±0.5 ppm reached within 5 minutes
   permits 1.67 ppb/s, and within 1 minute 8.3 ppb/s, without violating the specification.
5. **[M] excursion over 60 min. ADALM-Pluto SDR, 1 unit, plain crystal reference.** The maker's wiki
   gives a ±25 ppm initial tolerance and reports about 100 Hz of movement over 60 minutes at
   502.001 MHz after a 20-minute warm-up, without isolating which instrument moved
   ([Analog Devices Pluto wiki](https://wiki.analog.com/university/tools/pluto/users/phase_noise)).
   [derived, S1] 199 ppb in the hour, 0.055 ppb/s.
6. **[C] remark on specification meaning.** A 2023 club presentation notes that the IC-7300's ±0.5 ppm
   is ±7 Hz on 20 m and that the internal temperature differs from room temperature because the
   radio heats during transmission
   ([WB6CXC frequency-stability slides](http://wb6cxc.com/wp-content/uploads/2023/03/Freq-Stability.pdf)).
7. **Negative result, ARRL Lab.** QST product reviews opened for the QDX, QCX (two 2019 reviews) and
   QCX-mini, and the review sections of the March 2020, May 2023, August 2024, December 2025, April
   2026 and October 1997 issues, contain no drift or stability measurement
   ([QDX review](https://www.qrp-labs.com/images/qdx/QST_QDX_Review.pdf),
   [QCX-mini review](https://www.qrp-labs.com/images/qcxmini/arrl/arrl.pdf),
   [QCX review Aug 2019](https://qrp-labs.com/images/qcx/ARRLAug2019.pdf),
   [QST product review Dec 2025](https://www.arrl.org/files/file/ProductReviewsForDeb/2026/pr122025.pdf)).
8. **Negative result, RadCom (Peter Hart).** Reviews of the IC-7200 (2009), FTDX5000 (2010), Ten-Tec
   Orion (2004), Flex-3000 (2009) and IC-7851 (2015) give no measured drift
   ([IC-7200](http://www.radiomanual.eu/schemi/ICOM_HF/IC-7200_review_2009.pdf),
   [FTDX5000](http://www.radiomanual.eu/schemi/YAESU_HF/FTDX-5000D_review_2010.pdf),
   [Orion](http://radiomanual.info/schemi/Vari/Ten-Tec_Orion_565_review_2004.pdf),
   [Flex-3000](http://radiomanual.info/schemi/Vari/Flexradio_Flex-3000_review_2009.pdf),
   [IC-7851](https://static.dxengineering.com/global/images/technicalarticles/ico-ic-7851_it.pdf)).
9. **Negative result, AB4OJ/VA7OJ.** Seventeen further reports from the author's index (IC-9100,
   IC-7410, IC-7600, IC-7200, IC-7851, KiwiSDR, Airspy HF+, Hermes-Lite, FTDX101, FUNcube Dongle,
   SunSDR2 Pro, Flex-6700, FT-3000, Perseus, ID-5100, FDM-S2, ANAN-7000DLE) contain no drift test
   ([AB4OJ report index](https://www.qsl.net/ab4oj/test/reports.html)). No Sherwood Engineering
   drift figure was found by search.

### Inferences

- The lab-review literature cannot supply slew rates for the reference classes; the drift tests that
  exist (IC-705 on file, IC-9700 here) were added by one reviewer in response to user complaints about
  specific radios.
- A specification of the form "±X ppm after N minutes" is silent about the first N minutes. For
  ±0.5 ppm TCXO rigs the permitted average inside that interval (1.7 ppb/s over 5 minutes, 8.3 ppb/s
  over 1 minute [derived]) happens to coincide with the declared "rapid thermal change" allowance of
  8.3 ppb/s; this is a coincidence of arithmetic, not a measurement.
- For non-TCXO rigs the specified settled rate (±1 ppm/h = 0.28 ppb/s) is an order of magnitude
  inside the declared steady-room allowances for crystal classes (2.7 and 3.3 ppb/s), and the
  specified first-hour average (1.1 to 2.0 ppb/s one-sided) is also inside them; the first minute is
  excluded by the clause.
- The IC-9700 result belongs to the "±0.5 ppm transceiver" class by specification, but its mechanism
  is an uncompensated VCXO corrected by firmware, so it is not evidence about TCXO component
  behaviour.

### Gaps

- No ARRL Lab, RadCom or Sherwood drift table for any of the named current models (IC-7300, IC-7610,
  FT-891, FT-991A, FT-710, FTDX10, TS-590SG, K3/KX3, G90, X6100) was found.
- The carrier frequency and method behind the 2002 QST first-hour table are unknown.
- The specification lines in item 4 come from a third-party database, not from each maker's manual.

## 2. CB SSB transceivers: measured drift

### Takeaway

There is still no frequency-versus-time trace for any CB SSB transceiver, and no second regulatory
test table was reachable. What this pass adds is a consistent set of practitioner numbers: cold-to-warm
excursions of 100 to 400 Hz are regarded as normal (3.7 to 14.7 ppm at 27.185 MHz [derived]), the best
radios show 30 to 50 Hz, modified clarifiers reach 1 kHz, and a warmed radio in a vehicle moves about
50 to 100 Hz with daily cabin temperature. The only time-bounded warm-up figure (one export radio,
its own 100 Hz display) is −600 Hz in 15 to 20 minutes, an 18 to 25 ppb/s average [derived].

### Cited Findings

1. **[A] excursion, cold to warm; window not stated. Population of radios used by one experienced
   operator.** Most SSB CBs drift 300 to 400 Hz from cold to warm; 1 kHz is not uncommon with a
   clarifier modified for wider swing; alignment is advised after about 30 minutes of warm-up with
   the covers on and a further 30 minutes with them off; the complaint that opened the thread (about
   1 kHz high when cold, by an on-air report) was later traced by its poster to poor grounding, not
   temperature
   ([Copper Talk, Aug 2006](http://www.copperelectronics.com/discus4/messages/29/93025.html)).
   In the same thread a new Cobra 148 NW ST (1 unit) is reported up to 300 Hz off "hot and cold"
   while an older Uniden Grant showed none. [derived, S6] 300 / 400 / 1000 Hz = 11.0 / 14.7 / 36.8 ppm.
2. **[A] excursion. Same operator.** The smallest drift seen on any CB was about 30 Hz (a Uniden
   7.8 MHz-IF SSB chassis) and typical drift is about ten times that; a Grant XL with a 20 kHz slide
   modification in a vehicle (1 unit, another poster) shows about 100 Hz on a counter, up and down,
   under extreme cabin temperature swings and holds when the temperature is stable, while the same
   poster's radio with a 5 kHz slide in a basement room almost never moves the counter's last digit
   after warm-up
   ([Copper Talk, Oct 2006](http://www.copperelectronics.com/discus4/messages/34/94021.html)).
   [derived, S6] 30 Hz = 1.10 ppm; 100 Hz = 3.68 ppm.
3. **[A, with a stated reference] excursion, cold to warm. More than 50 radios, on-air comparison
   over about a month.** Reference: a warmed Kenwood TS-450 zero-beat to WWV and rechecked. Most
   radios drifted at least 100 Hz and some more than 300 Hz; Uniden boards were typically 150 Hz or
   less; the best (a Stalker XX) drifted 50 Hz from stone cold to warm. The same thread opens with a
   Cobra 2000 GTL with an unlocked clarifier whose own counter moves from 27.3725 to about 27.3750
   while warming, which a reply treats as 250 Hz
   ([Copper Talk, Feb 2005](http://www.copperelectronics.com/discus4/messages/34/77888.html)).
   [derived, S6] 50 / 100 / 150 / 300 Hz = 1.84 / 3.68 / 5.52 / 11.0 ppm; the Cobra 2000 figure is
   either 91 ppm (digits as written) or 9.1 ppm (as the reply reads it) and is not used further.
4. **[A] excursion over 15 to 20 min. Ranger RCI-6300F150, 1 unit, radio's own frequency display
   (100 Hz resolution).** The display reads 27.1653 MHz cold and 27.1647 MHz after 15 to 20 minutes
   ([WorldwideDX, Aug 2021](https://www.worldwidedx.com/threads/rci-6300f150-freq-counter.262412/)).
   [derived, S6] −600 Hz = −22.1 ppm; secant −24.5 ppb/s over 15 minutes or −18.4 ppb/s over
   20 minutes. The display's resolution makes this 600 ± 100 Hz, and the display counter shares the
   warming chassis.
5. **[A/C: measurement claimed with an uncertainty statement, instrument not named, notes lost]
   excursion over 24 h; tempco. Galaxy CB, 2 units, one year in a passenger vehicle.** A regular drift
   of 50 Hz over a 20 °F range in 24 hours; both units met published specifications in that use; the
   poster extrapolates linearly to about 360 Hz over 144 °F; units have been seen 1700 Hz off as
   delivered; the makers' specifications quoted are 0.005 % tolerance and 0.001 % stability
   ([WorldwideDX, Jul 2011](https://www.worldwidedx.com/threads/was-12oclock-now-1o-thirty.111777/page-2)).
   [derived, S6] 50 Hz = 1.84 ppm over 11.1 °C = 0.165 ppm/°C; as a 12-hour secant 0.043 ppb/s;
   1700 Hz = 62.5 ppm; 0.001 % = 272 Hz = 10 ppm.
6. **[A] qualitative, field.** An SS-158EDX drifts on SSB in a vehicle in winter unless the heater is
   running ([WorldwideDX](https://www.worldwidedx.com/threads/superstar-ss-158-edx.132059/)); Galaxy
   radios drift by hundreds of hertz with time and temperature and sudden temperature change in a
   vehicle is a known trigger
   ([WorldwideDX](https://www.worldwidedx.com/threads/galaxy-radio-drift.232820/page-2)).
7. **[A] instrument caveat.** Several technicians warn that what is taken for radio drift is often the
   aftermarket counter drifting
   ([WorldwideDX](https://www.worldwidedx.com/threads/magnum-s9-175.95989/page-4)); a tuning guide
   asks for 45 to 60 minutes of idle warm-up before aligning an SSB CB against an HF rig zero-beat to
   WWV ([Copper Talk tuning guide](http://www.copperelectronics.com/discus4/messages/7750/73644.html)).

### Inferences

- On the steepest soaked slope on file for a CB SSB radio (Uniden Bearcat 980SSB, about
  −0.68 ppm/°C), a 300 to 400 Hz cold-to-warm excursion corresponds to a 16 to 22 °C rise at the
  oscillator [derived, S10], which is a plausible internal warm-up. The two Galaxy units' field slope
  (0.165 ppm/°C) is 4.1 times smaller than that steepest slope [derived, S10]; the two numbers come
  from different methods (daily cabin cycle versus chamber soak) and different radios.
- If a 300 to 400 Hz warm-up is spread over 15 to 30 minutes [assumed] the average is 6 to 16 ppb/s
  [derived, S6]; warm-up curves are front-loaded, so the initial rate would be higher. Under an
  exponential with a 5 to 7.5 minute time constant [assumed] the RCI-6300F150 figure implies 49 to
  74 ppb/s at switch-on [derived, S6]. None of this is measured.
- Reaching 27 ppb/s needs the crystal to change temperature at 2.4 °C/min on the Bearcat slope, or
  9.8 °C/min on the Galaxy slope [derived, S10].
- A warmed CB radio in a room with a 1 °C air cycle of 5 to 10 minute half-period would move at
  0.3 to 2.3 ppb/s at most [derived, S10, assumed scenario], below the declared 13 ppb/s indoor-HVAC
  allowance by a factor of 6 or more.

### Gaps

- No frequency-versus-time trace, by any instrument, for a CB SSB transceiver warm-up, key-down or
  vehicle transient. Every number above is an excursion with an unstated or coarse window.
- No transmit key-down drift number at all (SSB CB radios cannot hold a carrier in SSB without a
  tone, and nobody reported a tone test).
- Regulatory frequency-stability tables other than the one on file remained unreachable (see the
  not-accessed list).
- TCXO-referenced export radios were not separated from crystal-mixing PLL chassis by any source.

## 3. Si4732/Si4735 receivers and other portable SSB receivers

### Takeaway

No time trace of SSB tuning drift was found for the ATS Mini, ATS-20/25, Tecsun, XHDATA, Belka or
Malahit receivers. For Si4732 radios the published measurements show that SSB frequency error is
dominated by static and retune-dependent synthesis error: about ±200 Hz across 1 kHz tuning steps
even with an external 32.768 kHz reference, and a change of about 340 Hz in the required correction
after tuning away and back. These are steps and offsets, not slew.

### Cited Findings

1. **[C] static error versus tuned frequency. Si4732 with an external 32.768 kHz reference clock; test
   signal from an Si5351A; 1 set-up (developer G8PTN).** With the test signal 1 kHz above the tuned
   frequency, the demodulated tone error varies with the programmed frequency, grows on higher bands
   to several hundred hertz, and is about ±200 Hz over a narrow span stepped in 1 kHz; the tuning
   method that avoids audio "chuffing" makes the configured frequency depend on the starting point.
   A second contributor (signal generator, 1 unit) found per-band corrections between about −400 and
   +250 Hz across 1 to 29 MHz, with USB and LSB needing different values; at 25.1 MHz the required
   correction changed from −220 to +120 after tuning away and back; he concludes the error falls
   somewhere within about 350 Hz at any frequency
   ([ats-mini pull request 197](https://github.com/esp32-si4732/ats-mini/pull/197)).
   [derived, S7] ±200 Hz at 28 MHz = ±7.1 ppm; the 340 Hz change at 25.1 MHz = 13.5 ppm (step).
2. **[C] step on touching the antenna; static calibration range. 2 ATS-Mini V1 and 1 ATS-20+.** The
   SSB tone shifts when the antenna is touched (attributed to detuning through the FM input); an
   external reference clock gave the same shift; the firmware's ±2000 Hz calibration range is not
   always enough on the higher HF bands; the error varies by several hundred hertz with the set
   frequency ([ats-mini discussion 73](https://github.com/esp32-si4732/ats-mini/discussions/73)).
   [derived, S7] ±2000 Hz at 30 MHz = ±66.7 ppm.
3. **[C] static offset. ATS-20+, 1 unit.** A 10000.00 kHz signal is received at 9999.77 to
   9999.78 kHz ([ats20_ats_ex issue 44](https://github.com/diqezit/ats20_ats_ex/issues/44)).
   [derived, S7] −22 to −23 ppm.
4. **[A] static, by ear. ATS-25, 1 unit.** The BFO setting needed moves by +25 / −50 Hz across the
   40 m band and by 25 to 50 Hz when the bandwidth is changed
   ([N9EWO ATS-25 review](https://www.qsl.net/n9ewo/ats25.html)); the same reviewer rates the Tecsun
   PL-330's stability as very good without numbers
   ([N9EWO PL-330 review](https://www.qsl.net/n9ewo/pl330.html)).

### Inferences

- For a slew allowance, an Si4732 receiver's behaviour after each retune looks like a step of up to
  about 13.5 ppm [derived] followed by whatever the 32.768 kHz reference does; a 13.5 ppm step is the
  cheap-SSB "rapid" allowance of 27 ppb/s sustained for about 500 s [derived, S9]. Whether the step
  can also occur without retuning (for example on an automatic recalibration) is not documented in
  the sources opened.
- The time drift of these receivers is set by the 32.768 kHz crystal or the module's clock source;
  no source measured it. A tuning-fork crystal's parabolic temperature characteristic is a property
  the earlier reviews cover; this pass adds no measurement.

### Gaps

- No frequency-versus-time trace for any Si4732/Si4735 receiver, the Tecsun PL-330/PL-368/PL-990,
  XHDATA D-808, Belka or Malahit, after several targeted searches.
- No measurement separating reference-crystal drift from synthesis granularity over time.
- No evidence on whether Si4732 SSB patch recalibration occurs spontaneously during reception.

## 4. VHF, microwave and satellite weak-signal equipment: LNBs, SDR exciters, transverters

### Takeaway

Ku-band PLL LNBs give the first quantitative outdoor data for a free-running 25 or 27 MHz crystal
(multiplied by 390 or 361.1 to 9750 MHz). Settled indoors, one unit moved 0.12 ppb/s; outdoors, units
wander about ±1 ppm over a day, 2.9 ppm between early morning and mid-afternoon on a clear day, with a
fitted coefficient of −0.14 ppm/°C and a 15-minute thermal time constant, which bounds sun-step rates
near 2.6 ppb/s (model). The fastest directly traced rate of this pass is an unmodified ADALM-Pluto at
2400 MHz: 27 Hz/s in the first 10 s after key-up (11.3 ppb/s), still above 10 Hz/s at 60 s
(4.3 ppb/s) and 1.7 Hz/s at 7 minutes (0.7 ppb/s), 950 ppb in total (plot, one unit).

### Cited Findings

Architecture: a common universal PLL LNB uses a 25 MHz crystal multiplied by 390 for the 9750 MHz
low-band oscillator and by 424 for the high band
([COTS LNB modification note](https://zenodo.org/records/8102235/files/COTS_LNB_MODIFICATION.pdf));
27 MHz units multiply by 361.11 [derived, S2].

1. **[C] rate over 5 min; static offset; warm-up time. Octagon OTLSO PLL LNB (27 MHz crystal), 1 unit,
   indoors, January 2016; instrument not stated.** Unusable for narrow-band work for the first
   20 minutes; after 40 to 45 minutes the oscillator settled to 1 Hz per 5 minutes at 27 MHz, stated
   by the author as 360 Hz per 5 minutes at 9750 MHz; the oscillator sat 36 kHz low
   ([ZS6BTE LNB test results](https://www.qsl.net/zs6bte/LNB%20Test%20Results.htm)).
   [derived, S2] 0.123 ppb/s; −3.69 ppm.
2. **[C, preprint, not peer-reviewed] excursion over a day; tempco; thermal time constant. One Ku
   universal LNB (9.75 GHz oscillator; PLL or DRO type not stated) on a 4.5 m dish outdoors, 144
   carrier-offset detections from Starlink downlink captures at 11.55 GHz on 28 and 29 October 2026,
   weather station at one-minute resolution.** On a clear day (insolation peaking at 783 W/m², air 17.2 to
   28.7 °C) the offset climbs from about −62 kHz in the early morning to about −34 kHz by 14:30 local
   time; on an overcast day (209 W/m² peak, air 18.5 to 21.3 °C) it stays between −63 and −53 kHz. A
   single thermal-node model gives a 15-minute time constant, a gain of 1.34 kHz/°C (−0.14 ppm/°C at
   the oscillator, range −0.13 to −0.15), and 0.021 °C of housing rise per W/m² (about 17 °C above
   air at 800 W/m²); regression on air temperature alone gives an apparent 0.27 ppm/°C; the offset
   leads air temperature by about 50 minutes and lags insolation by about 30 minutes; the offset also
   contains the receiver's reference, whose term is 5.4 times smaller for equal fractional error; the
   offset is known only modulo the 234.375 kHz subcarrier spacing, which does not affect changes
   ([Passmore, engrXiv, DOI 10.31224/8756](https://engrxiv.org/preprint/view/8756/version/11225)).
   [derived, S2] 28 kHz = 2.87 ppm; as a secant over an assumed 7 to 9 hours 0.09 to 0.11 ppb/s;
   [model] a step of 800 / 574 / 200 W/m² gives an initial 2.57 / 1.84 / 0.64 ppb/s (25 / 18 / 6 Hz/s
   at 9.75 GHz); the running scatter of 515 Hz is 53 ppb.
3. **[C/A] excursion over 25 h. Unmodified PLL LNB, 1 unit, outdoors, December 2018.** The LNB moved
   about ±10 kHz over 25 hours while a software beacon-lock held the corrected signal within 20 Hz; in
   the same thread an operator considers 100 Hz in 20 minutes acceptable for SSB and says JT9 needs
   better than 3 Hz per minute, and another notes that rain, wind, sunrise and sunset are the bad
   moments for his Star Com SR-3602
   ([AMSAT-DL forum, Octagon thread](https://forum.amsat-dl.org/index.php?thread/7-octagon-oslo-pll-lnb-with-external-reference/&pageNo=2)).
   [derived, S2] ±10 kHz = ±1.03 ppm at 9750 MHz; a single 20 kHz traverse in 12.5 h is at least
   0.046 ppb/s.
4. **[C] rate (one fit, window not stated). Inverto model 5928 PLL LNB (25 MHz crystal, 9750 MHz
   oscillator), 1 unit, small dish, GSAT-30 beacon near 11449.5 MHz, HackRF with OCXO, July 2026.**
   The geostationary beacon appeared to drift at −0.2960 Hz/s before correction and −0.00041 Hz/s
   after correcting with a leaked 25 MHz harmonic line (correlation −0.9999); the author's prose
   describes the oscillator as drifting by a few hertz per second, which his own fitted value does
   not support ([SARA list thread](https://groups.google.com/g/sara-list/c/aMRp-euk4k4)).
   [derived, S2] 0.296 Hz/s = 0.030 ppb/s; "a few Hz/s" would be 0.2 to 0.5 ppb/s.
5. **[A] qualitative outdoor behaviour, at least 8 further unmodified PLL LNBs.** Records of an
   unmodified Octagon over more than 30 hours in quiet weather and on a rainy, windy winter day were
   posted as images (not retrievable without login); another unmodified unit made QSOs impossible
   without software correction when sun and cloud alternated; a Star Com SR-3602 can suddenly move
   several kilohertz
   ([AMSAT-DL forum, drift captures thread](https://forum.amsat-dl.org/index.php?thread/60-captures-of-pll-lnb-drifts-over-time-with-without-mods/)).
   Four unmodified PLL LNBs needed retuning roughly every 10 seconds and showed short-term wobble
   ([AMSAT-DL forum, usable LNB thread](https://forum.amsat-dl.org/index.php?thread/3265-lnb-current-usable-ones-with-pll-for-nb-transponder/));
   drift is driven mainly by wind, rain and sunrise
   ([AMSAT-DL forum, software correction thread](https://forum.amsat-dl.org/index.php?thread/136-software-lnb-drift-correction/));
   a standard Octagon quad drifted several kilohertz during SSB contacts
   ([Wolters, Feb 2019](https://www.florian-wolters.de/posts/lnb-modification-for-eshail-2-slash-qo-100/));
   an Octagon OSLSO (25 MHz) drifted initially more than a DRO unit and stabilised after about half
   an hour ([GM8OTI indoor tests](https://www.gm8oti.uk/geostationary/lnb-tests-indoors/)); a
   store-bought PLL LNB was reasonably stable after 30 minutes
   ([OZ1BXM station page](http://www.oz1bxm.dk/sat/QO100-rig.html)); drift is much worse in daylight
   ([G4ELI station page](https://www.sdr-radio.com/g4elis-qo-100-station)); Octagon PLL LNBs suffer
   some temperature drift yet one ran unmodified on a public WebSDR
   ([BATC wiki](https://wiki.batc.org.uk/Es%27hail-2_LNBs_and_Antennaes)).
6. **[C] rate over a 3 to 4 min window, outdoors at night; attribution ambiguous. Bullseye TCXO LNB
   feeding a non-TCXO RTL-SDR, 1 system, 10368 MHz (618 MHz IF), August 2022.** The received beacon
   moved 2 to 3 kHz in 3 to 4 minutes, reversed and returned; the offset was 14 to 17 kHz; decoding
   began about 15 minutes after first sighting as the LNB warmed and its drift slowed; later, with the
   LNB's TCXO removed and the LNB locked to a GPS-disciplined 25.476923 MHz source, the drift was
   below 20 Hz in two hours into a different IF receiver (a 432 MHz transverter with its own TCXO)
   ([N1BUG 10 GHz page](http://www.n1bug.com/10ghz/)).
   [derived, S2] 8.3 to 16.7 Hz/s; 0.85 to 1.71 ppb/s if in the LNB's TCXO, or 13.5 to 27.0 ppb/s if
   in the dongle's free-running crystal. The author leaves the cause open between the LNB and the
   dongle and later says the dongle was likely contributing; the locked-LNB test changed both
   elements, so neither was isolated. The signal was a moonbounce beacon, so lunar Doppler change is
   superposed; Doppler is monotonic over such an interval and does not explain the reversals.
7. **[A] TCXO behaviour as an LNB reference, indoors. 2 TCXOs in one Octagon OTLSO fed from the
   shack, January to February 2019.** A 25 MHz Connor-Winfield D75F kept the 10706 MHz beacon within
   ±3 kHz but changed every second so that signals chirped; a TXC 25 MHz TCXO worked but moved
   ±5 kHz with room temperature; after decoupling, taping and enclosing the D75F in copper the total
   drift was about 500 Hz in 4 hours (RTL-SDR with a 1 ppm TCXO at 956 MHz); another builder found
   the same part hunting about a mean frequency unless kept at constant temperature
   ([AMSAT-DL forum, drift captures thread, pages 3 to 4](https://forum.amsat-dl.org/index.php?thread/60-captures-of-pll-lnb-drifts-over-time-with-without-mods/&pageNo=3)).
   [derived, S2] ±3 kHz = ±0.31 ppm; ±5 kHz = ±0.51 ppm; 500 Hz in 4 h = 51 ppb, 0.0036 ppb/s.
8. **[C] rate versus time after key-up (trace). ADALM-Pluto, unmodified reference, 1 unit, repeated
   several times with consistent results, 25 March 2019; transmit at 2.4 GHz, USB with a 700 Hz tone
   at full drive; measuring instrument not stated.** The transmit frequency falls from about
   2400.00346 MHz at key-up to about 2400.00118 MHz at 420 s (plot); the author's rate plot reads
   about −27, −18, −12, −10.3, −9.0, −6.3, −4.7 and −1.7 Hz/s at 10, 20, 30, 60, 90, 120, 180 and
   420 s (plot); the text says more than 10 Hz/s in the first 30 s and still 5 Hz/s after 3 minutes
   ([DD1US Pluto drift note](https://www.dd1us.de/Downloads/drift%20measurements%20Adalm-Pluto%20rev1.pdf)).
   The author later summarised it as about 25 Hz/s right after switching to transmit and about 10 Hz/s
   after a minute, and another operator noted about six times less on 70 cm
   ([AMSAT-DL forum](https://forum.amsat-dl.org/index.php?thread/3385-qo-100-setup-with-amsat-dl-parts-will-this-work/&pageNo=3)).
   [derived, S1] 11.25, 7.5, 5.0, 4.3, 3.75, 2.6, 1.9 and 0.7 ppb/s at those times; excursion 367 ppb
   in the first 60 s and 950 ppb in 420 s; the tail after 60 s fits a time constant near 200 s and
   the first 30 s are faster than that single exponential.
9. **[A] excursion after switch-on.** A stock Pluto with a stock LNB crystal drifted about 25 kHz
   after switch-on, and about 25 Hz after both received 0.2 ppm TCXOs
   ([DK7AC build note](https://www.dk7ac.de/QO-100/Baubeschreibung%20QO-100.pdf)).
   [derived, S2] 25 kHz at 9750 MHz = 2.56 ppm if all in the LNB.
10. **[C] rate, population of transponder users. QO-100 FT8 sub-band, reference Oscilloquartz 8663,
    January 2026.** The worst stations drift about 250 Hz in several minutes, about 0.5 Hz/s, which
    the author equates to a fractional figure near 2.5e-8
    ([PA1EJO](https://pa1ejo.wordpress.com/2026/01/10/qo100-ft4-ft8-frequency-stability/)).
    [derived, S2] 0.5 Hz/s is 0.048 ppb/s referred to the 10.49 GHz downlink or 0.21 ppb/s referred
    to a 2.4 GHz uplink chain; the source does not say which element moved.
11. **[A, mode requirement] and [A].** A modem author's requirement of short-term stability below
    0.5 Hz/s for transmit and receive is quoted, and a fully GPS-disciplined chain shows ±26 Hz over
    24 h from satellite Doppler
    ([AMSAT-DL forum, transponder stability](https://forum.amsat-dl.org/index.php?thread/3061-frequency-stability-of-the-qo-100-nb-transponder/));
    a 0.5 ppm TCXO RTL-SDR stick needs 15 to 30 minutes to settle and another stays within ±20 Hz
    after a few hours
    ([AMSAT-DL forum, RTL-SDR drift](https://forum.amsat-dl.org/index.php?thread/3251-rx-frequency-drift-with-gpsdo-rtl-sdr-vs-ocxo-rtl-sdr/)).
    [derived, S2] ±20 Hz at the 739.75 MHz IF = ±27 ppb.
12. **[C] excursion over a 15 min duty cycle. Down East Microwave 33 cm and 23 cm transverters,
    2 units, unmodified crystal oscillators; 30 s CW on, 30 s off.** About 300 Hz of drift by the end
    of the test; with the oscillator crystal ovened at 55, 66 and 70 °C the figure fell to 210, 100
    and under 30 Hz ([W6PQL oven page](http://www.w6pql.com/oven/load_table.htm)).
    [derived, S3] 0.26 ppb/s at 1296 MHz and 0.37 ppb/s at 902 MHz; 231 to 333 ppb.
13. **[C] excursion during oven heating; jitter. Microwave source crystals.** A 106.5 MHz crystal for
    a 60 °C oven moves about 800 Hz while heating from 15 °C (about 75 kHz at 10 GHz after
    multiplication by 96); new low-cost crystals showed jitter up to 300 Hz peak-to-peak at 24 GHz,
    falling to about 30 Hz after temperature cycling, against a set-up floor of 10 to 15 Hz
    ([G8ACE, UK Microwave Group](https://www.microwavers.org/files/backscatter/1_Frequency-Sources.pdf)).
    [derived, S3] 800 Hz = 7.5 ppm; 300 Hz at 24 GHz = 12.5 ppb.
14. **[C] rate within transmit and receive minutes. Icom IC-746PRO/IC-7400 (32 MHz crystal master
    oscillator, standard non-TCXO part) with a clip-on 40 °C crystal heater, 1 unit, 144 MHz JT65B at
    about 5 W, GPSDO-controlled counter.** After 15 minutes of warm-up the drift was under 2 to 3 Hz
    during a 1-minute transmission but about 10 Hz downward by the end of each 1-minute receive
    period; the cause given is the fan running only in transmit; connecting an unterminated reference
    coax shifted the oscillator by 400 to 500 Hz at 144 MHz
    ([ON7EQ](https://www.qsl.net/o/on7eq/projects/ic746pro_ic7400_master_oscillator_sync.htm)).
    [derived, S4] under 0.35 ppb/s in transmit; 1.16 ppb/s in the receive minute; 3.1 ppm loading
    shift (step).
15. **[A] VHF weak-signal practice.** WSPR needs less than 3 to 4 Hz of change within two minutes; a
    2 m station with a high-stability TCXO can still move as much as 50 Hz between day and night
    ([N6GN, 2 m WSPR group](https://groups.google.com/g/2-meter-wspr/c/-hDK071K1iM)).
    [derived, S3] 50 Hz at 144.49 MHz = 346 ppb; 4 Hz per 110.6 s at 2 m = 0.25 ppb/s.
16. **[C] short-term width, older LNBF type for contrast. Star Com SR-3602 universal LNBFs (a few
    selected units of 27 screened), January 2017.** The local-oscillator spectral width averaged over
    30 seconds is about 100 Hz, about half of it from temperature change within the 30 seconds; the
    oscillator is also sensitive to supply voltage; phase-locked LNBFs are stated to be more stable
    and newer Octagon and X-square units extremely stable
    ([Haystack VSRT memo 078](https://www.haystack.mit.edu/wp-content/uploads/2020/07/memo_VSRT_078.pdf)).
    [derived, S2, oscillator assumed at 9.75 GHz] 100 Hz = 10 ppb; 50 Hz in 30 s = 0.17 ppb/s.

### Inferences

- Settled, shaded and indoors, a free-running 25 to 27 MHz crystal in an LNB moves at 0.03 to
  0.12 ppb/s (two units), 30 to 100 times below the declared 3.3 ppb/s steady-room allowance.
- Outdoors the daily excursion is 1 to 3 ppm and the fitted thermal model limits sun-step rates to
  about 0.6 to 2.6 ppb/s; the 67 ppb/s allowance would need the crystal to change at 29 °C/min at
  −0.14 ppm/°C [derived, S10]. The operators' reports of retuning every 10 seconds are consistent
  with a few Hz/s at 10 GHz, i.e. a few tenths of a ppb/s, not with tens of ppb/s.
- The fastest rates come from self-heating next to a power stage (Pluto at key-up, and the dongle
  cold start on file), not from weather: 11 ppb/s over the first 10 s, decaying below 3.3 ppb/s only
  after about 100 s [derived from item 8].
- TCXOs are not automatically better at second-to-second scale: one widely used part produced
  audible chirp at ±0.3 ppm in LNB service until shielded and thermally lagged.

### Gaps

- The posted 25 to 30 hour LNB traces are images behind a login; only their captions were read.
- No trace exists for an unmodified LNB through a sun/cloud transition at second resolution; the
  2.6 ppb/s figure is a model consequence, not an observation.
- The Pluto note does not name the measuring receiver or its reference; one unit.
- No measured EME or 10 GHz transverter warm-up trace with a time axis was found; the transverter
  figures are end-of-test excursions.

## 5. Frequency Measuring Tests, HamSCI and WSPR/FST4W analyses for non-disciplined stations

### Takeaway

No published analysis of WSPR, FST4W or FT8 drift by transmitter type was found, and the HamSCI
Grape/PSWS papers do not quantify non-disciplined station drift because the design removes it with a
GPS-disciplined oscillator. The useful material is unit-level: a TCXO QDX drifts about 0.5 Hz during a
20 m WSPR transmission (0.32 ppb/s) and 1.25 Hz during a 30-minute FST4W-1800 transmission
(0.068 ppb/s); an IC-7300 reports −1 Hz WSPR drift on the first transmission on every band to 50 MHz
(at most 0.18 to 0.32 ppb/s on 6 m and 10 m) and zero on an immediately following one; a plain 27 MHz
crystal Si5351 transmitter may drift 4 Hz on 10 m per transmission (1.3 ppb/s) by its maker's account.

### Cited Findings

1. **[C] rate over one transmission; chamber tolerance; retrace. QRP Labs QDX (25 MHz TCXO), 1 unit;
   own time-interval counter (0.001 Hz resolution at 14 MHz, 50 samples/s) on an external 10 MHz
   reference (TCXO or GPS-disciplined).** Unmodified, the drift during one 110.6 s WSPR transmission
   on 20 m is about 0.5 Hz; during an FST4W-1800 transmission on 30 m about 1.25 Hz, which the author
   calls unusable for that mode since its tone spacing is 0.089 Hz; the dominant cause is heating by
   the output transistors; chamber-measured stability is ±0.07 ppm over +10 to +50 °C; cycling the
   temperature by 1 °C gives roughly 0.05 Hz; a power cycle shifts the frequency by about 0.225 Hz;
   thermal hysteresis is visible; software compensation from a GPS pulse was judged too slow for the
   drift, and added thermal mass was not good enough because the heat arrived through the circuit
   board
   ([WB6CXC slides](http://wb6cxc.com/wp-content/uploads/2023/03/Freq-Stability.pdf)).
   [derived, S4] 0.32 ppb/s (35 ppb per slot) and 0.068 ppb/s (123 ppb in 30 minutes); 0.05 Hz and
   0.225 Hz taken at 25 MHz are 2 ppb and 9 ppb. Plot readings [plot, coarse, S4]: about 4.3 Hz
   peak-to-peak over 6 to 60 °C (172 ppb if the unlabelled axis is hertz at 25 MHz, which reproduces
   the stated ±0.07 ppm inside 10 to 50 °C), a hysteresis opening up to about 1.5 Hz (60 ppb), and
   about 2.9 Hz in about an hour during chamber cycling (0.03 ppb/s). The same slide's statement that
   ±0.07 ppm is ±3.125 Hz on 20 m is inconsistent with its own ppm figure (±0.99 Hz) [derived].
2. **[C] step; rate between steps (plot). Two inexpensive 10 MHz TCXOs meeting the same
   specification, bench temperature ramp.** One ("Fox") shows abrupt frequency shifts from digital
   compensation as temperature slowly rises, which the author judges unsuitable for narrow-band use;
   the other ("ECS") varies smoothly
   ([WB6CXC slides](http://wb6cxc.com/wp-content/uploads/2023/03/Freq-Stability.pdf)).
   [plot, S4] steps of about 0.5 Hz with the largest near 1.4 Hz at 10 MHz (50 to 140 ppb), separated
   by ramps of about −1.4 Hz in 96 s (1.5 ppb/s); the temperature ramp rate is not legible.
3. **[C] rate per WSPR transmission (integer drift field). Icom IC-7300, 1 unit; IC-7100, 1 unit by
   report.** The first two-minute WSPR transmission shows −1 Hz drift on every band up to 50 MHz and
   −2 Hz on 4 m; a second transmission immediately afterwards shows zero; the result is the same at
   0 % and 100 % drive (so PA dissipation is not the cause [inference]); another operator's IC-7100
   shows the same pattern
   ([G0MJI IC-7300 WSPR notes](https://www.qsl.net/g0mji/IC-7300%20A%20Wsprers%20View.html)).
   [derived, S4] −1 Hz in 110.6 s is 0.64 ppb/s at 14.1 MHz, 0.32 at 28.1 MHz and 0.18 at 50.3 MHz;
   −2 Hz at 70.1 MHz is 0.26 ppb/s. The field is quantised to 1 Hz, so the higher bands bound the
   true fractional drift best (about 0.2 to 0.3 ppb/s) and the lower-band rows are upper bounds. The
   field is taken as hertz over the transmission, as the maker's note in item 4 describes the
   decoder; if it were hertz per minute the rates would be 1.84 times higher.
4. **[M] rate per transmission, maker's statement. QRP Labs Ultimate3S (Si5351A with a plain 27 MHz
   crystal).** With no remedial action the drift during a transmission may be 4 Hz on 10 m and the
   same fractional drift is about a quarter of a hertz on 160 m; drift scales with output frequency;
   the WSPR decoder handles up to 4 Hz of linear drift during the transmission, and receivers report
   the drift to the public database
   ([QRP Labs AN001](https://www.qrp-labs.com/images/appnotes/AN001_A4.pdf)).
   Keeping the synthesiser warm during key-up and adding thermal mass to the crystal yields 0 Hz
   drift reports on 10 m ([QRP Labs stability page](https://www.qrp-labs.com/synth/freqstab)).
   [derived, S4] 4 Hz in 110.6 s at 28.1 MHz = 1.29 ppb/s.
5. **[C] rate per 2 min from supply-voltage pulling (not thermal). Ovenised Si5351A synthesiser on
   30 m, Argo display with 0.01 Hz resolution.** 0.4 Hz of initial drift per two-minute keying cycle
   with thin supply leads fell to 0.05 Hz with thick leads and below resolution with separate
   regulators ([QRP Labs OCXO page](https://qrp-labs.com/ultimate3/u3info/ocxo-zl2ik.html)).
   [derived, S4] 0.33, 0.04 and under 0.008 ppb/s.
6. **[P-conf] deviation. KiwiSDR with standard GPS aiding; QDX in receive.** One-second frequency
   error at 10 MHz: mean −0.037 Hz with standard deviation 0.046 Hz for the KiwiSDR; standard
   deviation 0.008 Hz for the QDX receiver; the paper also notes a 5 W transceiver's oscillator can
   take many minutes to settle
   ([Griffiths et al., TAPR DCC 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf)).
   [derived, S4] 4.6 ppb and 0.8 ppb (deviations, not rates).
7. **[A/L] static accuracy of ordinary stations, FMT.** In the April 2020 ARRL Frequency Measuring
   Test 98 of 140 entrants were better than 1 ppm on average on 80 m and 40 m, and the ten best were
   between 0.005 and 0.009 ppm
   ([ARRL, FMT results 2020](https://www.arrl.org/news/frequency-measuring-test-results-posted)); in
   the November 2018 test an Elecraft KX3 with audio spectrum software and a K3 with tuning forks
   were within 1 Hz on both bands
   ([ARRL, FMT without sophisticated equipment](https://www.arrl.org/news/frequency-measuring-test-success-does-not-require-sophisticated-equipment)).
   [derived, S6b] 70 % of entrants; 1 Hz = 278 ppb at 3.599 MHz and 142 ppb at 7.064 MHz. These are
   accuracies after operator calibration, not drift.
8. **Negative results.** The Grape version 1 hardware paper states that frequency accuracy is set by
   the GPS-disciplined oscillator and contains no drift measurement of undisciplined stations
   ([Gibbons et al., HardwareX, DOI 10.1016/j.ohx.2022.e00289](https://par.nsf.gov/servlets/purl/10395580));
   the crowdsourced Doppler data paper likewise does not quantify undisciplined station drift
   ([Collins et al., ESSD, DOI 10.5194/essd-15-1403-2023](https://essd.copernicus.org/articles/15/1403/2023/));
   a Sensors paper on a low-cost satellite beacon receiver gives no LNB frequency-drift numbers
   ([Sensors, DOI 10.3390/s22031043](https://www.mdpi.com/1424-8220/22/3/1043/htm)). A 2023 workshop
   talk notes that the public WSPR database truncates frequency to 1 Hz and that the decoder
   compensates linear drift
   ([Robinett, HamSCI 2023](https://hamsci.org/sites/default/files/pages/hamsci_workshop_2023/talks/Robinett_Rob_QDX.pdf)).

### Inferences

- The QDX figures agree with the finding on file (0.75 Hz receive shift after transmitting with a
  230 s time constant): an exponential of that size starts at 0.23 ppb/s [derived, S10], against the
  0.32 ppb/s WSPR-slot secant here. The TCXO QDX is about 9 times slower than the revision 1
  (crystal) QDX on file at 3.0 ppb/s [derived, S10].
- A fixed fractional self-heating drift produces more hertz on higher bands, so an integer drift
  field becomes nonzero more often with frequency. This is a mechanism consistent with the census on
  file (nonzero-drift share rising with band); it is not a by-transmitter-type analysis.
- TCXO digital-compensation steps of 50 to 140 ppb are outside what a slew allowance describes: a
  100 ppb step equals the declared TCXO "rapid" allowance of 8.3 ppb/s sustained for 12 s
  [derived, S9].

### Gaps

- No published breakdown of WSPR, FST4W or FT8 drift or spectral spread by transmitter model.
- The IC-7300 and IC-7100 values are quantised to 1 Hz; no sub-hertz trace of their transmit-start
  transient was found.
- One unit each for the QDX slot figures and for the two bench TCXOs; the TCXO ramp rate is unknown.

## 6. Field operation: portable, mobile, outdoor, and digital-mode decode limits

### Takeaway

Field evidence remains qualitative for HF and CB radios: winter vehicle use, sudden cabin temperature
change and unheated start-up are named as triggers, with excursions of 50 to 100 Hz per daily cycle
for warmed CB radios (about 2 to 4 ppm). The quantitative outdoor data are the LNB results of
section 4. Decoder tolerances give the practical yardstick: FT8 tolerates about 3 Hz per 12.6 s
transmission, WSPR about 4 Hz per 110.6 s.

### Cited Findings

1. **[A, decoder author] tolerance.** FT8 loses little sensitivity for drifts up to about 3 Hz over a
   12.6 s transmission, and a developer restates the limit as under 12.5 Hz per minute
   ([wsjt-devel list, Apr 2018](https://sourceforge.net/p/wsjt/mailman/wsjt-devel/thread/007701d3cdbe$e07b1780$a1714680$@alloza.eu/));
   the WSPR decoder handles up to 4 Hz of linear drift per transmission
   ([QRP Labs AN001](https://www.qrp-labs.com/images/appnotes/AN001_A4.pdf)).
   [derived, S8] 3 Hz per 12.6 s = 0.238 Hz/s = 16.9 ppb/s at 14.074 MHz, 8.8 ppb/s at 27.185 MHz
   and 1.65 ppb/s at 144.174 MHz; 4 Hz per 110.6 s = 2.6 ppb/s at 14 MHz, 1.3 ppb/s at 27 to 28 MHz
   and 0.25 ppb/s at 144 MHz.
2. **[A] decode failure from post-transmit drift. Hermes-Lite 2, 1 unit.** 60 to 70 % fewer FT8
   decodes, with drift continuing for several minutes after transmission stops
   ([Hermes-Lite group, Mar 2021](https://groups.google.com/g/hermes-lite/c/vD_hmoyAa9A)).
3. **[A] vehicle and cold.** Items 2, 5 and 6 of section 2: about 100 Hz with extreme cabin swings
   (Grant XL), 50 Hz per 20 °F daily cycle (two Galaxy units), drift in winter until the heater runs
   (SS-158EDX), sudden temperature change in a vehicle (Galaxy)
   ([Copper Talk](http://www.copperelectronics.com/discus4/messages/34/94021.html),
   [WorldwideDX](https://www.worldwidedx.com/threads/was-12oclock-now-1o-thirty.111777/page-2),
   [WorldwideDX](https://www.worldwidedx.com/threads/superstar-ss-158-edx.132059/),
   [WorldwideDX](https://www.worldwidedx.com/threads/galaxy-radio-drift.232820/page-2)).
4. **[C/A] outdoor sun, cloud, wind and rain.** Items 2, 3, 5 and 6 of section 4: 2.9 ppm from early
   morning to mid-afternoon on a clear day against about 1 ppm on an overcast day; ±1 ppm over 25 h;
   operators name alternating sun and cloud, wind, rain and sunrise as the conditions that defeat an
   uncorrected LNB; one night-time portable set-up moved 2 to 3 kHz at 10 GHz in 3 to 4 minutes and
   reversed
   ([Passmore](https://engrxiv.org/preprint/view/8756/version/11225),
   [AMSAT-DL forum](https://forum.amsat-dl.org/index.php?thread/7-octagon-oslo-pll-lnb-with-external-reference/&pageNo=2),
   [N1BUG](http://www.n1bug.com/10ghz/)).
5. **[A] day and night at VHF.** Up to 50 Hz at 2 m for a station with a high-stability TCXO
   ([N6GN](https://groups.google.com/g/2-meter-wspr/c/-hDK071K1iM)). [derived, S3] 346 ppb.

### Inferences

- The declared cheap-SSB "rapid" allowance of 27 ppb/s is 9.3 Hz per FT8 transmission at 27.185 MHz
  [derived, S8], about three times the decoder's low-loss limit; the allowance is therefore wider
  than what common weak-signal modes survive, which is the intended sense of an allowance but means
  field decode reports cannot confirm it.
- Reports of WSPR drift fields of 0 to −2 Hz from TCXO rigs imply rates below 0.3 to 0.6 ppb/s in
  normal indoor use; the 2 m day/night figure implies about 0.35 ppm of diurnal excursion for a TCXO
  station, with no rate information.

### Gaps

- No portable-in-sunlight or cold-start trace for any HF transceiver, CB radio or portable receiver.
- No Hz-per-transmission statistics tied to a named radio in mobile use.
- The FT8 failure report gives no hertz figure.

## 7. Fastest credible measured rate, typical rate and unit count for each reference class

### Takeaway

Free-running crystal: fastest traced rate 11.3 ppb/s over the first 10 s after key-up (one unit,
plot), typical 0.03 to 0.4 ppb/s when settled or under a duty cycle, about nine units with numbers.
±0.5 ppm transceivers: fastest in this pass −1.13 ppb/s over 15 s (IC-9700 fan transition; 1.57 ppb/s
over 30 s for the IC-705 is on file), typical 0.07 to 0.3 ppb/s during transmit slots, four radios,
two bench TCXOs and two LNB-reference TCXOs with numbers. Cheap SSB/CB crystal: no credible rate exists; the largest claim is
an 18 to 25 ppb/s average over 15 to 20 minutes on one radio's own display, typical cold-to-warm
excursion 100 to 400 Hz, about seven named units plus two operators' populations, all anecdotal.

### Cited Findings

| Class | Fastest credible measured rate (window) | Typical measured | Units with numbers (this pass) | Evidence |
|---|---|---|---|---|
| Free-running crystal | 11.25 ppb/s (first 10 s after key-up, 2400 MHz, plot); 4.3 ppb/s at 30 to 60 s ([DD1US](https://www.dd1us.de/Downloads/drift%20measurements%20Adalm-Pluto%20rev1.pdf)). Ambiguous candidate: 13.5 to 27 ppb/s over 3 to 4 min if the dongle and not the LNB moved ([N1BUG](http://www.n1bug.com/10ghz/)) | settled 0.03 to 0.12 ppb/s ([ZS6BTE](https://www.qsl.net/zs6bte/LNB%20Test%20Results.htm), [SARA list](https://groups.google.com/g/sara-list/c/aMRp-euk4k4)); duty-cycle 0.26 to 1.2 ppb/s ([W6PQL](http://www.w6pql.com/oven/load_table.htm), [ON7EQ](https://www.qsl.net/o/on7eq/projects/ic746pro_ic7400_master_oscillator_sync.htm)); outdoor daily 1 to 3 ppm ([Passmore](https://engrxiv.org/preprint/view/8756/version/11225)) | 9: Pluto 1 (plus the maker's 1), LNB 4, transverter 2, IC-746PRO 1 | [C], one [M], one [C preprint] |
| ±0.5 ppm transceiver | −1.13 ppb/s (15 s, fan stop, 1241 MHz) ([AB4OJ](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf)); bench TCXO ramps about 1.5 ppb/s between 50 to 140 ppb steps (plot) ([WB6CXC](http://wb6cxc.com/wp-content/uploads/2023/03/Freq-Stability.pdf)) | 0.32 ppb/s per WSPR slot and 0.07 ppb/s per 30 min (QDX) ([WB6CXC](http://wb6cxc.com/wp-content/uploads/2023/03/Freq-Stability.pdf)); 0.2 to 0.3 ppb/s first-transmission (IC-7300) ([G0MJI](https://www.qsl.net/g0mji/IC-7300%20A%20Wsprers%20View.html)) | 8: IC-9700 1, IC-7300 1, IC-7100 1 (by report), QDX 1, bench TCXO 2, LNB-reference TCXO 2 | [L], [C], [A] |
| Cheap SSB/CB crystal | none credible; largest claim 18 to 25 ppb/s average over 15 to 20 min, own display ([WorldwideDX](https://www.worldwidedx.com/threads/rci-6300f150-freq-counter.262412/)) | cold-to-warm 100 to 400 Hz = 3.7 to 14.7 ppm, window unstated ([Copper Talk](http://www.copperelectronics.com/discus4/messages/34/77888.html), [Copper Talk](http://www.copperelectronics.com/discus4/messages/29/93025.html)); warmed, in vehicle 50 Hz per day ([WorldwideDX](https://www.worldwidedx.com/threads/was-12oclock-now-1o-thirty.111777/page-2)) | about 7 named units and two populations ("more than 50 radios"; "most SSB CBs I've used"); Si4732 receivers 6 units, static only ([ats-mini PR 197](https://github.com/esp32-si4732/ats-mini/pull/197)) | [A] |

### Inferences

- For the free-running class the fastest measured single-unit rate is 0.17 of the declared rapid
  allowance (67 ppb/s) and 0.87 of the indoor-HVAC allowance (13 ppb/s); two such units moving in
  opposite directions would be 0.34 and 1.73 [derived, S9]. Two units of the same design keyed
  together move the same way, so the single-unit figure is the more natural pairwise comparison when
  one end is settled.
- For the ±0.5 ppm class the fastest measured rate is 0.14 of the rapid allowance (8.3 ppb/s), 1.13
  of the indoor-HVAC allowance (1.0) and 3.4 times the steady-room allowance (0.33) [derived, S9];
  the QDX slot rate is 0.97 of the steady-room allowance for one unit.
- For the cheap SSB class the only time-bounded claim is 0.68 to 0.91 of the rapid allowance
  (27 ppb/s) as a 15 to 20 minute average for one unit [derived, S9]; its true peak is unknown.

### Gaps

- Unit counts are single digits in every class; none of the samples is random.
- "Credible" is relative: no rate in the cheap SSB class meets the [C] standard.

## Closing section

### (a) Every measured rate found in this pass

Severity: **moderate** = settled operation, steady room or slow daily change; **severe** = warm-up,
transmit keying, fan cycling, duty cycle, outdoor weather; **worst case** = the fastest window inside
a severe event, or an ambiguous or assumed-shape upper reading (marked). All ppb/s values are
[derived] for one unit; "plot" values were read off figures. Sources are the items cited above.

| # | Class | Equipment (units) | Condition | Severity | Window | Carrier | Measured | ppb/s | Evidence |
|---|---|---|---|---|---|---|---|---|---|
| 1 | Free-running crystal | ADALM-Pluto (1) | key-up self-heating, first 10 s | worst case | 10 s | 2400 MHz | −27 Hz/s (plot) | 11.25 | [C] [DD1US](https://www.dd1us.de/Downloads/drift%20measurements%20Adalm-Pluto%20rev1.pdf) |
| 2 | Free-running crystal | same | key-up, 10 to 30 s | severe | 10 s each | 2400 MHz | −18, −12 Hz/s (plot) | 7.5, 5.0 | [C] same |
| 3 | Free-running crystal | same | key-up, 30 to 120 s | severe | 30 s each | 2400 MHz | −10.3, −9.0, −6.3 Hz/s (plot) | 4.3, 3.75, 2.6 | [C] same |
| 4 | Free-running crystal | same | key-up, 3 to 7 min | severe | 30 s each | 2400 MHz | −4.7 to −1.7 Hz/s (plot) | 1.9 to 0.7 | [C] same |
| 5 | Free-running crystal | ADALM-Pluto (1) | after 20 min warm-up | moderate | 60 min | 502 MHz | about 100 Hz | 0.055 | [M] [ADI](https://wiki.analog.com/university/tools/pluto/users/phase_noise) |
| 6 | Free-running crystal | Octagon OTLSO LNB, 27 MHz (1) | indoors, settled after 40 to 45 min | moderate | 5 min | 9750 MHz | 360 Hz | 0.123 | [C] [ZS6BTE](https://www.qsl.net/zs6bte/LNB%20Test%20Results.htm) |
| 7 | Free-running crystal | Inverto 5928 LNB, 25 MHz (1) | outdoors, one capture | moderate | not stated | 9750 MHz | 0.296 Hz/s | 0.030 | [C] [SARA list](https://groups.google.com/g/sara-list/c/aMRp-euk4k4) |
| 8 | Free-running crystal | universal LNB on dish (1) | clear day, morning to 14:30 | severe | 7 to 9 h [assumed] | 9750 MHz | +28 kHz (2.87 ppm) | 0.09 to 0.11 | [C preprint] [Passmore](https://engrxiv.org/preprint/view/8756/version/11225) |
| 9 | Free-running crystal | same | sun step 200 to 800 W/m², fitted model | worst case (model) | initial slope, τ 15 min | 9750 MHz | 6 to 25 Hz/s (model) | 0.64 to 2.57 | [C preprint] same |
| 10 | Free-running crystal | unmodified PLL LNB (1) | outdoors, 25 h | severe | 12.5 h [assumed traverse] | 9750 MHz | ±10 kHz (±1.03 ppm) | ≥0.046 | [C/A] [AMSAT-DL](https://forum.amsat-dl.org/index.php?thread/7-octagon-oslo-pll-lnb-with-external-reference/&pageNo=2) |
| 11 | Free-running crystal or TCXO (ambiguous) | Bullseye TCXO LNB + non-TCXO RTL-SDR (1) | outdoors at night, warm-up | worst case (ambiguous) | 3 to 4 min | 10368 MHz, IF 618 MHz | 2 to 3 kHz, reversing | 0.85 to 1.7 if LNB; 13.5 to 27 if dongle | [C] [N1BUG](http://www.n1bug.com/10ghz/) |
| 12 | Free-running crystal | DEMI transverters (2) | 30 s on / 30 s off CW | severe | 15 min | 902, 1296 MHz | about 300 Hz | 0.37, 0.26 | [C] [W6PQL](http://www.w6pql.com/oven/load_table.htm) |
| 13 | Free-running crystal (heated) | IC-746PRO, 32 MHz crystal + 40 °C heater (1) | 1 min receive after 1 min transmit, fan cycling | severe | 60 s | 144 MHz | about 10 Hz | 1.16 | [C] [ON7EQ](https://www.qsl.net/o/on7eq/projects/ic746pro_ic7400_master_oscillator_sync.htm) |
| 14 | Free-running crystal (heated) | same | 1 min JT65B transmit | moderate | 60 s | 144 MHz | under 2 to 3 Hz | <0.35 | [C] same |
| 15 | Free-running crystal | Ultimate3S, Si5351A + 27 MHz crystal (maker's statement) | WSPR transmission, no mitigation | severe | 110.6 s | 28.1 MHz | "may be" 4 Hz | 1.29 | [M] [QRP Labs AN001](https://www.qrp-labs.com/images/appnotes/AN001_A4.pdf) |
| 16 | Non-phase-locked LNBF (contrast) | Star Com SR-3602 (a few) | short term between calibrations | moderate | 30 s | 9.75 GHz [assumed] | 50 Hz thermal share of a 100 Hz width | 0.17 | [C] [Haystack](https://www.haystack.mit.edu/wp-content/uploads/2020/07/memo_VSRT_078.pdf) |
| 17 | ±0.5 ppm transceiver (VCXO reference) | IC-9700 (1) | 75 W key-down, fan start | severe | 15 s | 1241.1 MHz | +18 Hz | 0.97 | [L] [AB4OJ](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf) |
| 18 | ±0.5 ppm transceiver (VCXO reference) | same | fan stop | worst case | 15 s | 1241.1 MHz | −21 Hz | −1.13 | [L] same |
| 19 | ±0.5 ppm transceiver | same, after reference sync | steady room, receive | moderate | 30 min | 144.1 MHz | +0.15 Hz | 0.0006 | [L] same |
| 20 | ±0.5 ppm TCXO | QDX (1) | WSPR transmission, PA self-heating | severe | 110.6 s | 14.1 MHz | about 0.5 Hz | 0.32 | [C] [WB6CXC](http://wb6cxc.com/wp-content/uploads/2023/03/Freq-Stability.pdf) |
| 21 | ±0.5 ppm TCXO | QDX (1) | FST4W-1800 transmission | severe | 1800 s | 10.14 MHz | about 1.25 Hz | 0.068 | [C] same |
| 22 | ±0.5 ppm TCXO | QDX TCXO on bench (1) | chamber cycling 6 to 60 °C | severe | about 1 h (plot) | 25 MHz [assumed] | about 2.9 Hz (plot) | 0.03 | [C] same |
| 23 | TCXO component | "Fox" 10 MHz TCXO (1) | slow bench temperature ramp | worst case | 96 s between steps (plot) | 10 MHz | −1.4 Hz, then 0.5 to 1.4 Hz steps (plot) | 1.5 (plus 50 to 140 ppb steps) | [C] same |
| 24 | ±0.5 ppm TCXO | IC-7300 (1), IC-7100 (1 by report) | first WSPR transmission | severe | 110.6 s | 14 to 70 MHz | −1 Hz (−2 Hz at 70 MHz), integer | 0.18 to 0.32 on 6 m and 10 m; ≤0.64 on 20 m | [C] [G0MJI](https://www.qsl.net/g0mji/IC-7300%20A%20Wsprers%20View.html) |
| 25 | TCXO (LNB reference) | D75F in Octagon OTLSO (1) | indoors, shielded and lagged | moderate | 4 h | 9750 MHz | about 500 Hz | 0.0036 | [A] [AMSAT-DL](https://forum.amsat-dl.org/index.php?thread/60-captures-of-pll-lnb-drifts-over-time-with-without-mods/&pageNo=4) |
| 26 | Mixed population | worst QO-100 FT8 users | on-air | severe | several min | 10.49 GHz or 2.4 GHz | 0.5 Hz/s, 250 Hz | 0.048 or 0.21 | [C] [PA1EJO](https://pa1ejo.wordpress.com/2026/01/10/qo100-ft4-ft8-frequency-stability/) |
| 27 | Ovenised synthesiser (supply pulling) | OCXO/Si5351A kit (1) | keying, thin supply leads | severe | 2 min | 10.14 MHz | 0.4 Hz | 0.33 | [C] [QRP Labs](https://qrp-labs.com/ultimate3/u3info/ocxo-zl2ik.html) |
| 28 | Cheap SSB/CB crystal | Ranger RCI-6300F150 (1) | cold start, own 100 Hz display | worst case (anecdote) | 15 to 20 min | 27.165 MHz | −600 Hz | 18.4 to 24.5 | [A] [WorldwideDX](https://www.worldwidedx.com/threads/rci-6300f150-freq-counter.262412/) |
| 29 | Cheap SSB/CB crystal | "most SSB CBs" (population) | cold to warm | severe | not stated; 15 to 30 min [assumed] | 27.185 MHz | 300 to 400 Hz | 6 to 16 [assumed window] | [A] [Copper Talk](http://www.copperelectronics.com/discus4/messages/29/93025.html) |
| 30 | Cheap SSB/CB crystal | more than 50 radios; best 1 | cold to warm | severe | not stated | 27 MHz | at least 100 Hz typical; over 300 Hz some; 50 Hz best | no rate | [A] [Copper Talk](http://www.copperelectronics.com/discus4/messages/34/77888.html) |
| 31 | Cheap SSB/CB crystal | Galaxy (2) | warmed, passenger vehicle, daily cycle | moderate | 24 h (12 h secant) | 27.205 MHz | 50 Hz per 20 °F | 0.043 | [A/C] [WorldwideDX](https://www.worldwidedx.com/threads/was-12oclock-now-1o-thirty.111777/page-2) |
| 32 | Cheap SSB/CB crystal | Grant XL, modified (1) | extreme vehicle cabin swings | severe | not stated | 27 MHz | about 100 Hz | no rate | [A] [Copper Talk](http://www.copperelectronics.com/discus4/messages/34/94021.html) |

Bounds that are specifications, not measurements (section 1): non-TCXO rigs ±4 to ±7 ppm in the first
hour (1.1 to 2.0 ppb/s one-sided average) then ±1 ppm/h (0.28 ppb/s); TCXO rigs ±0.5 ppm after 1 or
5 minutes. Decoder limits (section 6): FT8 0.238 Hz/s, WSPR 0.036 Hz/s.

### (b) What this pass confirms, refines or contradicts

Against the earlier findings on file:

1. **Confirms: no CB SSB or ATS frequency-versus-time trace exists in reachable sources.** Further
   searches and about 15 more threads did not change this.
2. **Confirms: IC-9700 about ±1 ppb/s over 15 s at fan on/off and an 83 ppb reference-sync offset.**
   Re-read from the report: +0.97 and −1.13 ppb/s; +12.0 Hz at 144.1 MHz = 83 ppb.
3. **Confirms: free-running crystals next to a heat source slew at roughly 10 ppb/s or more for the
   first tens of seconds.** The Pluto trace (11.25 ppb/s in the first 10 s) is 0.85 of the dongle
   cold-start figure on file (at least 13.3 ppb/s) [derived, S10].
4. **Confirms and explains: IC-7100 warm-up near 0.23 ppb/s.** An IC-7100 and an IC-7300 both report
   −1 Hz WSPR drift on a first transmission and zero on the next, i.e. roughly 0.2 to 0.3 ppb/s for
   one slot, attributed to the transmit transition and not to PA power.
5. **Refines: QDX.** The TCXO QDX drifts 0.32 ppb/s over a WSPR slot, about 9 times less than the
   revision 1 figure on file (3.0 ppb/s); the 0.75 Hz / 230 s receive recovery on file corresponds to
   an initial 0.23 ppb/s, consistent with it.
6. **Refines: CB tempco.** The Bearcat 980SSB steepest slope on file (about −0.68 ppm/°C) is joined
   by a field figure for two Galaxy units of 0.165 ppm/°C, 4.1 times smaller, from a different
   method. An outdoor LNB crystal gives −0.14 ppm/°C.
7. **Refines: the IC-746/IC-910 transmit-chirp anecdote on file (about 7 to 21 ppb/s).** The
   IC-746PRO/IC-7400 standard reference is a ±7 ppm crystal oscillator, not a TCXO, so that anecdote
   belongs with free-running crystals unless the optional unit was fitted; a GPSDO-counter
   measurement on one IC-746PRO with a crystal heater and continuous fan shows under 0.35 ppb/s in a
   transmit minute and 1.16 ppb/s in the following receive minute, 6 to 60 times lower than the
   anecdote for the mitigated unit. The two do not describe the same configuration.
8. **Adds: TCXO compensation steps.** One inexpensive TCXO steps by 50 to 140 ppb during a slow ramp
   (plot) and one common part chirps at ±0.3 ppm in LNB service; these are steps, which the earlier
   reviews' slew figures and the declared allowances do not represent.
9. **Adds a mechanism for the WSPR drift census on file** (nonzero share rising with band): fixed
   fractional self-heating drift scaled by carrier and quantised to 1 Hz. No by-transmitter-type
   analysis was found.

Against the declared allowances (pairwise; single-unit ratios from S9):

10. **Free-running crystal, rapid thermal change 67 ppb/s: not contradicted.** The fastest traced
    single-unit rate is 11.25 ppb/s (ratio 0.17; 0.34 for two opposed units); the ambiguous 27 ppb/s
    reading is 0.40. No measurement approaches 67 ppb/s. Weather-driven outdoor rates are far lower
    (model peak 2.6 ppb/s, ratio 0.04).
11. **Free-running crystal, steady room 3.3 ppb/s: contradicted for self-heating transmit starts,
    confirmed otherwise.** In a steady room the Pluto exceeds 3.3 ppb/s for roughly the first 100 s
    after every key-up (11.25 falling to 3.75 ppb/s at 60 to 90 s). Settled units are at 0.03 to
    0.12 ppb/s (ratio at most 0.04) and duty-cycled transverters at 0.26 to 0.37 ppb/s (ratio about
    0.1). The condition label "steady room" holds only if transmit-start self-heating is classed as a
    rapid thermal change.
12. **Free-running crystal, indoor HVAC 13 ppb/s: not contradicted; no direct measurement.** At
    −0.14 ppm/°C a 1 °C air cycle gives at most 0.2 to 0.5 ppb/s [assumed scenario, S10].
13. **±0.5 ppm transceiver, steady room 0.33 ppb/s: at the limit or exceeded during ordinary transmit
    duty in a steady room.** QDX 0.32 ppb/s per WSPR slot (ratio 0.97 for one unit, 1.94 for two
    opposed); IC-7300 0.2 to 0.3 ppb/s on a first transmission; IC-9700 0.97 to 1.13 ppb/s over 15 s
    (ratio 3.4); IC-705 on file 1.57 ppb/s over 30 s. Receive-only settled figures are far inside
    (0.0006 to 0.03 ppb/s).
14. **±0.5 ppm transceiver, indoor HVAC 1.0 ppb/s: exceeded by keying and fan transients, untested
    for HVAC itself.** IC-9700 ratio 1.13, IC-705 on file 1.57. The only room-cycle datum is 2 ppb
    per 1 °C cycle for the QDX TCXO, which gives under 0.01 ppb/s [assumed scenario, S10].
15. **±0.5 ppm transceiver, rapid 8.3 ppb/s: not contradicted by any measured slew** (largest ratio
    0.14 to 0.19); but TCXO steps of 50 to 140 ppb are equivalent to 8.3 ppb/s for 6 to 17 s and are
    not a slew.
16. **Cheap SSB crystal, rapid 27 ppb/s: unresolved, with one anecdotal indication against.** One
    radio's own display implies 18 to 25 ppb/s averaged over 15 to 20 minutes from cold (ratio 0.68
    to 0.91 for one unit); any front-loaded warm-up curve would exceed 27 ppb/s initially (49 to
    74 ppb/s under an assumed 5 to 7.5 minute exponential). The instrument is the radio's own 100 Hz
    display. The common 300 to 400 Hz cold-to-warm excursion gives 6 to 16 ppb/s over an assumed 15
    to 30 minutes. No measurement confirms that 27 ppb/s bounds a cold start.
17. **Cheap SSB crystal, steady room 2.7 ppb/s: consistent for a warmed radio, contradicted for a
    cold start in a steady room** (6 to 25 ppb/s averages as above). Warmed, the vehicle figure is
    0.04 ppb/s and the non-TCXO amateur specification is 0.28 ppb/s.
18. **Cheap SSB crystal, indoor HVAC 13 ppb/s: not contradicted; no direct measurement.** On the
    steepest slope on file a 1 °C air cycle gives at most 1.1 to 2.3 ppb/s [assumed scenario, S10].
19. **Si4732 receivers: outside the slew model.** Retune-dependent steps of up to about 13.5 ppm and
    ±7 ppm synthesis granularity dominate; a slew allowance of any of the declared sizes does not
    describe them.

Source-internal inconsistencies found: the QDX slide's ±0.07 ppm versus ±3.125 Hz on 20 m; the SARA
author's "a few Hz per second" versus his fitted 0.296 Hz/s; the Cobra 2000 thread's 2.5 kHz as
written versus 250 Hz as answered; the N1BUG attribution between LNB and dongle; the PA1EJO figure's
unstated reference frequency.

### (c) DOI verification

All six were queried on 12 December 2026 at the Crossref REST API and the doi.org handle API.

| DOI | Work | Crossref | doi.org handle | Opened in this pass | Use here |
|---|---|---|---|---|---|
| 10.31224/8756 | Passmore, "Satellites of Opportunity as Calibration Sources: Peak-Timing Pointing and Thermal-Node LO Drift", engrXiv preprint (posted 8 Nov 2026; manuscript dated 31 Oct 2026) | found, posted-content | resolves | yes, full text | LNB tempco, time constant, daily excursion (not peer-reviewed) |
| 10.3390/s22031043 | Pastoriza-Santos et al., "Low-Cost Ka-Band Satellite Receiver Data Preprocessing for Tropospheric Propagation Studies", Sensors 22(3), 2022 | found, journal-article | resolves | yes | negative: no LNB frequency-drift numbers |
| 10.5194/essd-15-1403-2023 | Collins et al., "Crowdsourced Doppler measurements of time standard stations demonstrating ionospheric variability", Earth System Science Data 15, 2023 | found, journal-article | resolves | yes (publisher page and open repository copy) | negative: no undisciplined-station drift |
| 10.1016/j.ohx.2022.e00289 | Gibbons et al., "Grape Version 1: First prototype of the low-cost personal space weather station receiver", HardwareX 11, 2022 | found, journal-article | resolves | yes (open repository copy) | negative: accuracy delegated to the GPSDO |
| 10.3390/s26051515 | Valdes Crespi et al., "Characterization of a Time Transfer Channel Between a Narrow-Band Transponder on a GEO Satellite and a Ground-Based Station", Sensors 26(5), 2026 | found, journal-article | resolves | no | lead only (QO-100 transponder channel); not used for any number |
| 10.1109/LGRS.2021.3063361 | Collins et al., "Citizen Scientists Conduct Distributed Doppler Measurement for Ionospheric Remote Sensing", IEEE GRSL 19, 2022 | found, journal-article | resolves | no | lead only; not used for any number |

### (d) Not accessed

- **fcc.report and fccid.io CB test reports** (HTTP 403), for example the reports filed under FCC IDs
  2AEOCPC209, 2AEOCPC204, 2AEOCUT569, AMWUT392 and C2R-TRE-SBMD. Expected: frequency-stability
  tables versus temperature and supply voltage for current CB SSB transceivers [S].
- **AMSAT-DL forum attachment images** (login required): the 25 to 30 hour unmodified-LNB drift
  traces in fair and in rainy, windy weather. Expected: plot readings of rate at minute resolution.
- **wsprnet.org forum thread on IC-7300 drift** (node 7967, HTTP 403). Expected: per-band WSPR drift
  reports from several owners.
- **QRZ forum thread on IC-7300 stability against a GPS reference** (HTTP 403). A search summary
  mentions +7 Hz at 70 MHz and +0.3 Hz at 10 MHz after adjustment; unverified.
- **transmission1.net thread on off-frequency CB radios** (HTTP 403) and **vintage-radio.net thread on
  the Amstrad CB 901** (bot check). Search summaries mention, without my having read the pages, a
  counter-measured cold-start drift of a few hertz to about 25 Hz after 15 minutes of transmitting, a
  1982 magazine test with 40 Hz transmit drift, and a Uniden 2830 about 400 Hz off from cold and
  settled after 15 minutes; the summaries disagree with each other and are leads only.
- **cbradiomagazine.com reviews** (DNS failure). Expected: reviewer remarks on SSB stability of
  current AnyTone and President radios.
- **tapatalk 11 m DX forum** (HTTP 403). Expected: export-radio drift reports.
- **groups.io topics** on wsprdaemon, BITX20 and QRP Labs (HTTP 402). Leads: a uBITX drifting about
  200 Hz upward in its first 10 to 12 minutes on 20 m FT8; Ultimate3S and ZachTek drift threads.
- **VERON page on the Yaesu TCXO-9** (HTTP 404). Lead: 10 to 20 Hz in 30 s after transmit.
- **NT7S note on Si5351 with a TCXO** (HTTP 500). Lead: compensation steps of about 3 Hz.
- **forum.batc.org.uk Bullseye LNB threads** (HTTP 503); **dl3hm.de and f1atb.fr LNB pages** (HTTP
  404; lead: a software compensation range of −140 to −180 kHz with temperature).
- **manualmachine.com Down East Microwave 432-28 design note** (HTTP 403). Expected: oscillator drift
  specification.
- **tf.boulder.nist.gov FMT-related papers** (DNS failure). Expected: method and typical participant
  error analysis.
- **rigpix FT-991 service manual PDF** (too large to retrieve) and **rigpix pages for the K3, KX3 and
  FT-710** (HTTP 404 or no stability line). Expected: time-clause specifications.
- **Practical Wireless review of the Xiegu X6100** and **N9EWO FT-450D/FT-991A review** (not opened).
- **Icom IC-751A/IC-725 specifications** ("±200 Hz from 1 to 60 minutes" seen only in a search
  summary; not verified).
- **Sensors 26(5):1515 and IEEE GRSL 19 (2022) full texts** (DOIs verified, not opened).

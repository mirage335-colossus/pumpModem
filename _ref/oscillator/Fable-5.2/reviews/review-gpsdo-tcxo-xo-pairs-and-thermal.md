# GPS-disciplined TCXO, VCTCXO and XO references: pairs, short gates and thermal disturbance

Evidence review, gap-closing pass. Compiled 2026-12-12. Research material: keep with its citations.

**Scope.** Locked frequency behaviour of low-cost GPS-disciplined references whose local
oscillator is a TCXO, VCTCXO or plain crystal oscillator; their behaviour under temperature
disturbance; comparisons between independent units. The purpose is to let a reader judge two
declared assumptions for a link whose two ends are each GPS-disciplined:

- pairwise frequency-offset envelope **±0.1 ppb (±1e-10)**;
- pairwise rate allowances, in ppb/s, for steady room / indoor HVAC / rapid thermal change:
  **XO 0.0067 / 0.1 / 0.4**, **TCXO 0.0033 / 0.05 / 0.2**, **OCXO 0.0017 / 0.01 / 0.05**.

This pass starts from the gaps of
[review-gpsdo-locked-behaviour.md](review-gpsdo-locked-behaviour.md) (the "earlier review"). That
review found no pair measurement of TCXO or XO units, no locked temperature test of such a unit, and
no pair measurement with separate antennas at separated sites. It is not repeated here. Findings it
already holds are cited only where this pass refines them.

## How to read this review

**Evidence classes.** [P] peer-reviewed journal; [P-conf] conference paper; [P-thesis] thesis;
[preprint]; [S] standard; [M] manufacturer document, including a designer's own source code;
[C] community bench measurement with a stated reference; [A] anecdote, forum remark or rule of thumb.

**Quantity types.** ADEV, ODEV (overlapping ADEV), MDEV, TDEV; τ-averaged sample statistic (standard
deviation, peak, exceedance fraction of the fractional frequency averaged over τ); offset; tempco;
rate; time error; step. An Allan-type deviation is neither a maximum excursion nor a slew rate and is
never used as one here. Where a rate is derived from one it is the RMS secant rate √2·σy(τ)/τ and is
labelled RMS at that resolution.

**Marks.** "plot" means a value read by eye from a published figure. **[derived]** means arithmetic
done in this review; every such value is reproduced by the script named under Calculations.

**Conditions.** Moderate: quiet room or laboratory bench, good sky view, locked for hours (the
declared "steady room"). Severe: ordinary indoor air movement or HVAC, an unshielded board, poor sky
view (the declared "indoor HVAC"). Worst case: rapid thermal change (fan, door, sun, handling, shield
removed), loss and recovery of lock, holdover exit (the declared "rapid thermal change").

**Units.** Fractional frequency is dimensionless; 1 ppb = 1e-9. Rates are in ppb/s.

**Pairs.** "Pair" means the difference of two independent disciplined units. Where only single-unit
data exist, a pair of like, independent units is estimated as √2 × the single-unit standard deviation
or ADEV and marked [derived]. Peaks are not scaled.

**Search limits.** Web search was available in this pass (33 queries), plus OpenAlex, Crossref and
the arXiv API. Only generic technical terms were sent. No login, paywall or block was bypassed.
Requests used a generic client name. Most statements were re-checked against the saved text of
their source before filing; items known only from a search-result summary are marked as such.

**Access notes.** Two public raw phase records were analysed (details under Calculations). Several
pages returned 403 or 404; they are listed in section (d).

## Calculations

All [derived] values are computed by
`_appraisal/oscillator/Fable-5.2/literature-checks/gpsdo_gap_closing_conversions.py`
(standard library only; run with `python3 -I`). Its output is saved beside it as
`gpsdo_gap_closing_conversions.out.txt`. Script section numbers are given in the text as "script 1.7"
and so on.

Two raw records were analysed with the same script (options `--tim` and `--pfa`). The records are not
stored in the repository; the script carries the resulting tables as recorded constants, and a re-run
with the files reproduces them exactly (checked on 2026-12-12, 37 rows identical).

| Record | Source | What was read | SHA-256 |
|---|---|---|---|
| LBE-1420 versus Mini, TimeLab `.tim`, 72 000 samples at 0.05 s | attachment `TimeLab.tim.zip` in the [EEVblog thread](https://www.eevblog.com/forum/metrology/compare-gpsdo-lbe-1420-vs-mini-vs-ocxo-10mhz/) | whole file | `02e1e4e949e25eb1363e9c773e45094cdfe7d950d8a168314b8bb6cd3f301bad` |
| N8UR 2023 GPSDO test, four TinyPFA phase logs at 0.1 s | `2023_gps_geotest_original_files.zip` at [febo.com/pages/2023_gpsdo_geotest](https://febo.com/pages/2023_gpsdo_geotest/) | first 12 000 000 compressed bytes of each `ttyACM*_0060_phase.dat` member (zip offsets 0, 236274414, 479361142, 722264326), inflated; common span 177 655.6 s = 49.35 h from MJD 60213.91738 | inflated text: ACM0 `1edd8d85…893ded3`, ACM1 `65829a3e…8feaaf57`, ACM2 `732eaa1e…83a9e92b`, ACM3 `322a9248…a92b27a9` (full values in the script) |

Definitions used for both records: standard deviation from non-overlapping τ-averages; peaks and the
fraction of windows with |y| > 1e-10 from every overlapping window; y measured from the reference,
not from the record mean; RMS rate = √2·OADEV(τ)/τ; maximum rate = largest
|x(t+2τ) − 2x(t+τ) + x(t)|/τ² in the record. The Bodnar log is recorded modulo one 10 MHz cycle;
119 wraps were removed. The four TinyPFA logs start within 0.1 s of each other and have exactly
0.1 s per row, so pair differences were formed row by row.

---

## 1. Measured frequency-versus-time behaviour of low-cost locked units at 1, 10 and 100 s

### Takeaway

A TCXO-class reference of the Leo Bodnar type is now characterised by sample statistics, not only
ADEV. One unit against a hydrogen maser for 49 h shows τ-averaged standard deviations of 5.2e-11,
2.2e-11 and 8.5e-12 at 1, 10 and 100 s, with peaks of ±2.5e-10, ±1.05e-10 and ±4.5e-11. It also
carries a standing offset near −1.1e-11 to −1.6e-11 that wanders by several parts in 1e12 from hour
to hour, because its phase is not locked. Slow-loop TCXO units (Jackson Labs) are quieter at 1 s but
have a hump of 1.3e-10 ADEV at 100 to 200 s. Counting-type references built on a plain crystal
(QRP Labs, RFzero, KiwiSDR) correct in quanta of 0.14 ppb to 185 ppb, once per second or less often,
and none has a published 1, 10 and 100 s record.

### Cited Findings

**Leo Bodnar Mini and LBE-1420 (TCXO with a synthesiser output)**

- [C] **Mini against a passive hydrogen maser, 49.35 h, common antenna, same room, TinyPFA at
  0.1 s.** The author describes an architecture unlike more traditional GPSDOs, a fairly wide loop
  bandwidth (about 9 seconds), and a frequency offset of about −1.55e-11 that the other three
  sources in his 42-day test do not have
  ([N8UR 2023 README](https://febo.com/pages/2023_gpsdo_geotest/README.txt),
  [METADATA](https://febo.com/pages/2023_gpsdo_geotest/METADATA.txt)).
  **[derived]** from the first 49.35 h of the posted raw data (script 2b). Quantity: τ-averaged
  sample statistics, offset, rate.

  | τ | n | mean | sd | peak + / − | windows beyond ±1e-10 | OADEV | RMS rate, ppb/s | max rate, ppb/s |
  |---|---|---|---|---|---|---|---|---|
  | 1 s | 177 655 | −1.14e-11 | 5.22e-11 | +2.27e-10 / −2.49e-10 | 6.1 % | 4.06e-11 | 0.057 | 0.29 |
  | 10 s | 17 765 | −1.14e-11 | 2.21e-11 | +1.01e-10 / −1.05e-10 | <0.01 % | 2.23e-11 | 0.0032 | 0.015 |
  | 100 s | 1 776 | −1.14e-11 | 8.5e-12 | +4.0e-11 / −4.5e-11 | 0 | 7.3e-12 | 1.0e-4 | 6.1e-4 |

  Hourly means range from −1.87e-11 to +3.6e-13 and six-hour means from −1.38e-11 to −8.9e-12; the
  phase walks 2.02 µs peak to peak in 49 h. The three other units in the same record keep their phase
  within 29 to 56 ns.
- [C] **LBE-1420 against a Mini, 1 h, TinyPFA at 0.05 s** (antenna arrangement not stated; the
  same-clock noise floor file gives a 1 s sd of 2.0e-13)
  ([EEVblog, 20 May 2024](https://www.eevblog.com/forum/metrology/compare-gpsdo-lbe-1420-vs-mini-vs-ocxo-10mhz/)).
  **[derived]** from the posted file (script 2a); the OADEV agrees with the poster's TimeLab plot to
  three digits. These are pair statistics and are tabulated in section 3.
- [C] **Mini against an independent rubidium GPS reference with a separate antenna**, counter
  readings over at least 24 h, room near 20 °C: mean 9.999 999 999 90 MHz, σ 636 µHz, maximum
  10.000 000 006 2 MHz, minimum 9.999 999 997 36 MHz, ADEV at 1 s 522.2 µHz
  ([Reeve 2023](https://www.reeve.com/Documents/Articles%20Papers/Reeve_GDOComp.pdf), Table 3).
  **[derived]** offset −1.0e-11, σ 6.4e-11, peaks +6.2e-10 / −2.6e-10, ADEV 5.2e-11 (script 1.1).
  The counter gate is not stated. The reference spent about 80 % of the test in rubidium holdover.
  The five other units measured on the same counter read means of 0 to −3e-12, so the Mini's
  −1.0e-11 is not an offset of the reference. The author does not rely on the counter's ADEV
  estimate. Quantity: sample statistic and ADEV.
- [C] **Original two-output Bodnar GPS clock (not the Mini) against a rubidium**, an overnight run
  of 1 s data: ODEV 1.00e-10 at 1 s rising to 2.44e-10 at 16 s and 2.36e-10 at 32 s, then 1.47e-10 at
  128 s and 2.5e-11 at 1024 s. The 1 s record (plot) fills about ±0.7e-9 to ±1.0e-9 with spikes of
  +2.3e-9 and −2.2e-9. The author estimates a loop time constant near 15 s and attributes the
  random-walk FM below it mainly to TCXO thermal sensitivity
  ([Riley 2016](https://www.leobodnar.com/files/Informal%20Evaluation%20of%20a%20Leo%20Bodnar%20GPS%20Frequency%20Reference.pdf)).
  This is the evaluation the earlier review held on file as "about 2 ppb at 1 s".
- [C] **Mini "versus UTC(NIST)"**, octave ADEV curve in a magazine figure (plot): 3.8e-10 at 1 s,
  5.0e-10 at 2 s, 5.5e-10 at 4 s, 4.7e-10 at 8 s, 2.5e-10 at 16 s, 1.25e-10 at 32 s, 7e-11 at
  64 s, 5.8e-11 at 128 s, 1.35e-11 at 1024 s. The measurement method is not described
  ([Lombardi 2023](https://tf.nist.gov/general/pdf/3205.pdf), Fig. 5).
- [M] The Mini page describes a TCXO, a digital PLL, long-term stability that approaches 1e-12, and
  holding of the best estimated frequency when GPS is lost. The LBE-1420 page claims accuracy better
  than 1e-11 with no averaging time
  ([Mini product page](https://www.leobodnar.com/shop/index.php?main_page=product_info&products_id=301),
  [LBE-1420 product page](https://www.leobodnar.com/shop/index.php?main_page=product_info&products_id=393)).
  GPS acquisition takes about 30 s after power-up (Mini page).

**QRP Labs (Si5351A synthesiser, reference counted against 1 pps)**

- [M] **ProgRock.** A spare Si5351A output feeds a timer that counts the 27 MHz reference crystal
  between 1 pps edges. Outputs are rewritten only when the measured reference has moved by more than
  a threshold, default 5 Hz referred to 27 MHz; a threshold of 0 rewrites every second
  ([ProgRock manual](https://www.qrp-labs.com/images/progrock/progrock.pdf)).
  **[derived]** count resolution 3.7e-8 per second; default threshold 1.85e-7, which is 1852 × the
  envelope (script 1.3). Quantity: step.
- [M] **ProgRock2** (25 MHz TCXO rated 0.25 ppm). A 9 999 999.5 Hz output is counted with the
  1 pps edge as gate. The adjustment unit is 1/3650 Hz at that frequency. Outside its phase-offset
  modes the outputs are adjusted slightly at every 1 s interval. The minimum step per interval is
  "Cal #1" (default 5 in the manual's screenshot); the manual suggests a smaller value for a
  well-enclosed unit and a larger one for sudden temperature change. The first step is 2000 units
  and shrinks, and the step grows again when rapid drift is seen. "Cal #2" (default 3) adds a
  further step whenever the cumulative count error exceeds 0.5 Hz, so that the long-term mean is
  exact
  ([ProgRock2 manual 1.00b](https://www.qrp-labs.com/images/progrock2/ProgRock2_1_00b.pdf)).
  **[derived]** unit 2.74e-11; minimum step 1.37e-10 per second; Cal #2 step 8.2e-11; initial step
  5.5e-8 per second (script 1.3). A continuous ±1-step alternation is therefore 2.7e-10 peak to
  peak, once per second.
- [M] **Ultimate3S** (27 MHz crystal, optional OCXO module). Calibration runs only between
  transmissions, for "Cal Time" seconds (default 10, maximum 250). Each second the stored reference
  value moves up or down by "Cal Step" × 0.1 Hz; the default step of 00 disables calibration
  ([U3S manual 3.12a](https://www.qrp-labs.com/images/ultimate3s/operation3.12a.pdf),
  [Huff-Puff note](http://www.qrp-labs.com/ultimate3/u3info/u3hp.html)).
  **[derived]** smallest step 3.7e-9 at 27 MHz (script 1.3). The transmission itself is undisciplined.
  [M] On a roof at 5 °C with wind, the stored calibration of the earlier DDS-based kit scattered by
  1.6 Hz (sd, scaled to 7 MHz) with a 20 Hz step and 0.1 Hz with a 1 Hz step (same note).
  **[derived]** 2.3e-7 and 1.4e-8.

**RFzero (27 MHz crystal, Si5351A, 1 pps counting)**

- [M] The crystal frequency is measured continuously by interrupt counting; the GPSDO program
  rewrites the output when the measured reference changes, at most once per second, and stores the
  reference after five minutes
  ([RFzero program flow](https://rfzero.net/documentation/software/program-structure-and-flow/),
  [GPSDO example](https://rfzero.net/examples/gpsdo/)).
  The specification table gives short-term stability below 105 mHz at 27 MHz with a bare crystal and
  below 13 mHz with a foam-covered crystal, equivalent to below 40 Hz and below 5 Hz at 10 GHz
  ([RFzero RF data](https://rfzero.net/documentation/rf/)).
  **[derived]** 3.9e-9 and 4.8e-10 (script 1.4). The table prints "PPM" beside these values; the
  arithmetic gives ppb. No averaging time is stated.

**u-blox timing and frequency modules**

- [M] **LEA-M8F** (30.72 MHz VCTCXO disciplined by the module): locked frequency accuracy ≤5 ppb,
  time pulse ≤20 ns, holdover ≤100 ppb in 24 h. Phase is corrected without steps, by small frequency
  corrections; the oscillator is corrected continuously for temperature
  ([LEA-M8F data sheet](https://content.u-blox.com/sites/default/files/documents/LEA-M8F_DataSheet_UBX-14001772.pdf)).
  The synchronisation manager runs once per second, works in a frequency-locked or a phase-locked
  mode depending on the type of reference source, and can drive an external oscillator through a
  12, 14 or 16-bit DAC value
  ([LEA-M8F integration guide](https://docs.ampnuts.ru/my_docs/U-BLOX/LEA-M8F/LEA-M8F-SysIntegrationGuide_AppNote_%28UBX-14001603%29.pdf)).
  Steering limits are in section 5.
- [C] **NEO-M8T raw 10 MHz time pulse** (no disciplined oscillator; the pulse is synthesised from
  the receiver's TCXO clock), same 49.35 h record as the Mini. **[derived]** (script 2b):

  | τ | sd | peak + / − | windows beyond ±1e-10 | OADEV | RMS rate, ppb/s | max rate, ppb/s |
  |---|---|---|---|---|---|---|
  | 1 s | 2.11e-10 | +1.96e-9 / −1.76e-9 | 63.8 % | 2.62e-10 | 0.37 | 2.8 |
  | 10 s | 6.1e-11 | +3.7e-10 / −3.8e-10 | 11.5 % | 5.8e-11 | 0.0082 | 0.053 |
  | 100 s | 1.55e-11 | +7.4e-11 / −9.8e-11 | 0 | 1.9e-11 | 2.7e-4 | 1.4e-3 |

  Mean +7.7e-14; phase bounded within 34 ns. The author notes a few large unexplained glitches
  elsewhere in the 42-day record.

**Jackson Labs TCXO modules (GPSTCXO, LTE-Lite)**

- [M] GPSTCXO preliminary specification: ADEV below 1e-10 at 1000 s and below 2e-11 at 10 000 s when
  locked at 25 °C with no motion or airflow; 1 PPS ±75 ns RMS; TCXO ±1.5e-7 over temperature without
  GPS; retrace ±2e-8
  ([GPSTCXO specification, 2011](https://www.febo.com/pipermail/time-nuts/attachments/20120414/52fc6f2a/attachment-0001.pdf)).
- [M] LTE-Lite class unit, shielded from airflow on a bench, loop time constant increased, measured
  by the manufacturer on a TimePod: ADEV 5.61e-11 at 1 s, 6.92e-11 at 10 s, 1.32e-10 at 100 s,
  1.30e-10 at 200 s, 6.5e-11 at 400 s, 2.98e-11 at 1000 s; time-interval record over 6.14 h with sd
  13.3 ns and range −38.1 to +45.5 ns. The reference is not named
  ([Jackson, time-nuts, 5 April 2014](https://febo.com/pipermail/time-nuts/2014-April/084094.html)
  and its attached plots).
  **[derived]** RMS rate 0.079, 0.0098 and 0.0019 ppb/s at 1, 10 and 100 s (script 1.6).
- [C] LTE-Lite against a caesium standard, 1 s averages over 1000 s, with air shield (plot): ADEV
  5.2e-11 at 0.1 s, 4.8e-11 at 1 s, 5.2e-11 at 10 s, 8e-11 at 100 s; the 1 s averages drift by about
  +1.0e-9 over the 1000 s ([Van Baak, LTE-Lite page](http://leapsecond.com/pages/LTE-Lite/)).
  The unshielded results are in section 2. The page has no text; lock state and loop setting are
  not stated.
- [A] The LTE-Lite steers its TCXO with an analog control voltage; its synthesised output is a
  separate path ([prc68 LTE-Lite page](https://prc68.com/I/LTE-LiteGPSDO.html)).

**DIY designs in the Walenius style**

- [A] Phase-locked loop with a 1 ns time-interval measurement, 16-bit DAC, time constant 4 to
  32 000 s. Suggested time constants: plain XO 5 to 30 s, good TCXO 30 to 100 s, OCXO 100 to 1000 s.
  Expected ADEV: XO 1e-8 to 1e-9, good TCXO 1e-10 to 1e-11. Cheap digitally compensated VCTCXOs can
  jump by about 50 ppb; a 1 ppb jump with a 100 s time constant can produce a time excursion up to
  100 ns, which is the design's lock-loss threshold
  ([Walenius notes, EEVblog thread, 2017](https://www.eevblog.com/forum/projects/lars-diy-gpsdo-with-arduino-and-1ns-resolution-tic/)).
  **[derived]** DAC resolution 0.10 ppb per LSB for a 6500 ppb range and 0.15 to 0.76 ppb per LSB
  for the 10 000 to 50 000 ppb range he gives for VCTCXOs (script 1.9).
- [C] Same notes, Fig. 8, DOT050 VCTCXO unit against a rubidium: ADEV at 200 s of 3.67e-11 to
  1.03e-10 across four loop settings; plot about 1.1e-10 to 1.2e-10 at 1 s and one hump near
  2.2e-10 at 50 to 60 s. This is the unit the earlier review lists; it is not a new unit.
- [A] A separate DIY design with a VCTCXO variant reports a 16-bit DAC step of about 0.2 ppb and an
  ADEV near 1e-10 without a stated averaging time or reference
  ([Sayer, Hackaday project](https://hackaday.io/project/6872-gps-disciplined-xcxo)).

**KiwiSDR GPS frequency correction (66.67 MHz ADC clock, plain XO)**

- [M] The clock is not steered. On each GPS solution the firmware computes the ADC clock frequency
  from tick counts between solutions, rejects values outside a 1 ppm window (a wider window for the
  first correction and after more than eight consecutive rejections), and folds the value into a
  modified moving average with a weight of 1/32. The averaged value retunes the software oscillators.
  Optional modes apply the change only in short windows every 2, 5, 15 or 30 minutes
  ([KiwiSDR `dev/clk.cpp`](https://github.com/jks-prv/Beagle_SDR_GPS/blob/master/dev/clk.cpp);
  [KiwiSDR documentation](http://kiwisdr.com/quickstart/index.html)).
  **[derived]** e-folding after 31.5 solutions; outlier window 66.7 Hz at 66.67 MHz (script 1.13).
- [C] Measured with standard GPS aiding (already in the earlier review): 1 s error at 10 MHz with
  mean −0.037 Hz and sd 0.046 Hz; and, new here, a median FST4W-120 spectral width of 0.068 Hz at
  14 MHz when receiving a GPSDO transmitter 38 km away
  ([Griffiths et al. 2022](https://files.tapr.org/meetings/DCC_2022/2022%20DCC1.pdf)).
  **[derived]** −3.7e-9, 4.6e-9 and 4.8e-9.
- [A] A slide gives 1/30 Hz at 25 MHz for a GPS-aided KiwiSDR and 1/1000 Hz for one driven by a
  Bodnar reference in an unheated shack, judged from the time to trace one I/Q circle on a sky-wave
  signal ([Robinett 2019](https://hamsci.org/sites/default/files/publications/2019_HamSCI/20190322_1440-Rob_Robinett_AI6VN.pdf)).
  **[derived]** 1.3e-9 and 4e-11 over about 30 s and 1000 s.

**Transceivers disciplined or injection-locked to an external reference**

- [C] Icom IC-9700: the master oscillator is an uncompensated 49.152 MHz VCXO that firmware adjusts
  to the 10 MHz input; it is not a phase lock. With firmware 1.30 in receive, readings over 30
  minutes stayed within 0.15 Hz at 144.1 MHz, 0.2 Hz at 432.1 MHz and 0.3 Hz at 1260.1 MHz. These
  figures are documented in
  [review-tcxo-amateur-transceivers.md](review-tcxo-amateur-transceivers.md) from the
  [AB4OJ report](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf), which was not re-opened here.
  **[derived]** 1.0e-9, 4.6e-10 and 2.4e-10 (script 1.14). The fan episodes are in section 2.
- [A] One operator injection-locked the same radio to a Bodnar Mini because drift had degraded
  decoding in 70 cm moon-bounce contacts. He reports no such problem once locked, and no
  degradation of transmit phase noise on a phase-noise test set
  ([amsat-bb, February 2020, a reply quoting the measurements](https://mail.amsat.org/archives/pipermail/amsat-bb/2020-February/076300.html)).
  No frequency record.

**Caution on reading 1 s "jumps"**

- [A] Apparent 5e-10 jumps every second on a Trimble Mini-T turned out to be leakage from another
  10 MHz source through a cable; after the fix the ADEV was about 3e-11 from 0.1 to 100 s with a
  100 s time constant
  ([Kaashoek, time-nuts, November 2023](https://lists.ettus.com/empathy/thread/CCUOSVADYL2DLT4SICNFTSXRFDAT2VLQ)).

### Inferences

- The Bodnar Mini behaves as a frequency-locked synthesiser, not a phase-locked oscillator: its
  mean offset is not zero, differs between records (−1.0e-11 Reeve, −1.14e-11 in 49 h and −1.55e-11
  in 42 d N8UR, +1.78e-11 for LBE-1420 minus Mini), and its hourly mean wanders by more than 1e-11.
  A pair made of one such unit and one phase-locked unit carries a bias of 0.11 to 0.19 of the
  envelope before any noise (script 3).
- Where a unit's ADEV hump sits is set by its loop: flat near 5e-11 below about 3 s for the Mini
  (loop about 9 s), a peak of 2.4e-10 at 16 to 32 s for the 2016 Bodnar clock (loop about 15 s), a
  peak of 1.3e-10 at 100 to 200 s for the Jackson Labs unit, about 2.2e-10 near 50 s for the DOT050
  unit. No single "TCXO GPSDO" curve exists; the 10 s and 100 s figures of two designs differ by up
  to tenfold in opposite directions.
- For the Mini the 1 s sample standard deviation (5.2e-11) is 1.29 × its OADEV at 1 s and the peaks
  are 4.8 standard deviations in 177 655 samples, so the 1 s scatter is close to Gaussian. The
  earlier review's reading of N8UR's plot band as ±2.5e-10 to ±2.8e-10 is confirmed as the actual
  extreme of 1 s averages.
- A counting discipliner with a 1 Hz gate cannot resolve better than its count quantum per
  measurement interval: 3.7e-8 for a 27 MHz count, 1e-7 for a 10 MHz count. The ProgRock2's
  half-hertz offset implies a count that alternates between two integers when the output is exact,
  from which a finer average can be formed; this is an inference, since the manual does not explain
  the choice. Its output still moves by at least 1.4e-10 every second.

### Gaps

- No frequency record at any gate for any QRP Labs product, the RFzero, or any other plain-crystal
  GPS-disciplined reference. Their behaviour is known only from firmware descriptions and
  specification lines.
- No independent record of an LBE-1420 against a quiet reference; only its difference from a Mini.
- BH3SAP units: only search-result summaries of forum posts (firmware-dependent behaviour, one owner
  reporting about ±1 mHz) were seen; the thread pages were not opened. SV1AFN and ZLPLL references
  were not searched specifically and nothing surfaced.
- The Lombardi curve for the Mini is seven to nine times above four other sources at 1 s
  (script 1.8) and its method is not described.
- IC-9700 firmware correction step size and update interval are not documented in anything opened.
- No Ettus-branded or Jackson Labs LC_XO TCXO-variant measurement was found (the vendor pages
  returned 404).

---

## 2. Locked TCXO and XO units under temperature disturbance

### Takeaway

Direct evidence now exists for a locked TCXO-class unit under thermal disturbance, and it is
unfavourable. Removing a simple air shield from a Jackson Labs LTE-Lite raised its 1 s ADEV about
ninefold to 4.5e-10 in still room air, produced 1 s excursions of ±2e-9 to ±3e-9, and at the moment
of removal moved the output by about +6.5e-9 within a few seconds followed by a drift of 1.2e-8
over the next 11 minutes. A counter-disciplined TCVCXO in a chamber replaying slow outdoor
temperatures was about four times worse than on the bench. A firmware-disciplined VCXO in a
transceiver moved at about 1 ppb/s when its fan switched. No fan, door, hand or sun test on a locked
Bodnar or QRP Labs unit was found.

### Cited Findings

- [C] **LTE-Lite TCXO GPSDO against an HP 5071A caesium, TimePod, 1 s averaging, four 1000 s
  records, with and without a paper air shield** (all values plot)
  ([Van Baak, LTE-Lite page](http://leapsecond.com/pages/LTE-Lite/); description in his
  [time-nuts post of 23 November 2014](https://lists.ettus.com/empathy/thread/ECX2ZTJZCS4EAYXHWAVNOJTL66N7WPZW?page=2),
  which says short-term performance is ten times worse without a shield even in still air).
  - Shielded throughout (record 3036): ADEV 4.8e-11 at 1 s, 5.2e-11 at 10 s, 8e-11 at 100 s; 1 s
    averages within about ±1.5e-10 of a trend of +1.0e-9 per 1000 s.
  - Unshielded throughout (record 3040): ADEV 1.0e-10 at 0.1 s, 4.5e-10 at 1 s, 5.0e-10 at 2 s,
    3.0e-10 at 10 s, 1.1e-10 at 50 s, 1.3e-10 at 100 s; 1 s averages between about −2.3e-9 and
    +2.9e-9 around a mean near −7e-10.
  - Shield removed at about 300 s (record 3037): flat before; then about +6.5e-9 within about 5 s,
    1 s scatter of about ±2e-9, and a fall from about +3e-9 at 330 s to −4e-9 at 500 s and −9e-9
    at 1000 s.
  - Shield replaced at about 310 s (record 3041): scatter collapses at once; the mean then climbs
    from +0.2e-9 to +2.0e-9 in 160 s and to +5.0e-9 at 1000 s, not yet settled.
  - **[derived]** (script 1.7) ADEV ratio unshielded to shielded 9.4 at 1 s, 5.8 at 10 s, 1.6 at
    100 s. Removal step at least 1.3 ppb/s at 5 s resolution. Drift after removal −0.041 ppb/s over
    the first 170 s and −0.018 ppb/s over 670 s. Recovery +0.011 ppb/s over 160 s and +0.007 ppb/s
    over 680 s. RMS rate unshielded 0.64 ppb/s at 1 s, 0.042 ppb/s at 10 s, 0.0018 ppb/s at 100 s.
  - A list member's reply in the same thread identifies the second plot as removal of the paper at
    300 s, the fourth as its addition at 300 s and the last as ADEV with and without it. He puts
    the shielded record at 1e-9 peak to peak over 1000 s and the unshielded one about five times
    worse, both with 1 s averaging
    ([thread, next page](https://lists.ettus.com/empathy/thread/ECX2ZTJZCS4EAYXHWAVNOJTL66N7WPZW?page=3)).
    That agrees with the plot readings above. The author's own key to the plots was not found.
  - The page does not state the lock state or loop time constant; the records show what the
    unit's 20 MHz output did.
  - [A] Another list member notes that production units carry the TCXO in a solid black package
    with a blob of RTV rubber on top, so they are probably better shielded against draughts than
    the board tested (same thread page).
- [M] The same manufacturer's 1.3e-10 worst-case ADEV figure is stated for a unit shielded from
  airflow with a lengthened time constant
  ([Jackson 2014](https://febo.com/pipermail/time-nuts/2014-April/084094.html)), and the GPSTCXO
  specification is conditioned on no airflow
  ([GPSTCXO specification](https://www.febo.com/pipermail/time-nuts/attachments/20120414/52fc6f2a/attachment-0001.pdf)).
- [A] On a GPSTCXO evaluation board the lock indicator occasionally went out when the ambient
  temperature changed, and lock took up to about 15 minutes outdoors in wind
  ([Baltic Lab 2012](https://baltic-lab.com/2012/10/review-jackson-labs-gpstcxo-eval-board/)).
- [A] The same manufacturer's engineer ranks changes of airflow as worse for ADEV than ambient
  changes in still air, names the receiver's own TCXO as one of the most airflow-sensitive parts of
  a GPSDO, and reports that lightly blowing on one timing receiver makes it lose lock
  ([Jackson, time-nuts, December 2012](https://www.mail-archive.com/time-nuts@febo.com/msg54290.html)).
- [A] TCXOs show hysteresis under temperature cycling of two to three times the data-sheet figure,
  and occasional non-monotonic jumps
  ([time-nuts thread, September 2020](https://lists.ettus.com/empathy/thread/JWOL6VZEYRPKPVH35LN2K76EF7JDBUOF)).
- [C] The 2016 Bodnar evaluation attributes the random-walk FM below its 15 s loop to TCXO thermal
  sensitivity in an ordinary room
  ([Riley 2016](https://www.leobodnar.com/files/Informal%20Evaluation%20of%20a%20Leo%20Bodnar%20GPS%20Frequency%20Reference.pdf)).
- [P] **TCVCXO with a counter-based frequency loop (resolution 1.52 ppb), bench and chamber.**
  Bench, disciplined every 34 s, 54 h: worst-region 3σ 1.15 ppb, RMS time error 204 ns per 1800 s.
  Bench, disciplined every 1837 s, 45 h: 3σ 1.53 ppb, RMS time error 1.68 µs, with the laboratory
  HVAC cycle visible. Chamber replaying Antarctic surface temperatures (largest change below
  0.07 °C in one minute), disciplined every 1837 s, 160 h: 3σ 5.98 ppb, RMS time error 5.03 µs;
  short-τ stability about three times worse, which the authors attribute to small rapid fluctuations
  of the chamber. Open loop the oscillator moved about 5 Hz at 20 MHz from −40 to +50 °C
  ([Boehmer and Bilén 2021](https://doi.org/10.3390/electronics10060716)).
  **[derived]** 1σ 3.8e-10, 5.1e-10 and 2.0e-9; mean offsets over 1800 s of 1.1e-10, 9.3e-10 and
  2.8e-9; tempco 2.8 ppb/°C mean and 4.2 ppb/°C from −20 to +10 °C (script 1.10).
- [P] A VC-TCXO measured at up to 3.5 ppb/°C in a chamber held within ±1.2 °C
  ([Bui et al. 2022](https://doi.org/10.3390/s22093135)). [M] A MEMS TCXO used in a commercial GNSS
  disciplined board is specified at ±1 ppb/°C slope and ±50 ppb over temperature
  ([SparkFun GNSSDO oscillator page](https://docs.sparkfun.com/SparkFun_GNSSDO/oscillator/)).
- [C] **Plain VCXO disciplined by firmware to an external 10 MHz (Icom IC-9700, firmware 1.10),
  PA fan switching during transmission**: a 2.3 Hz jump at 1241.1 MHz when the fan started; +18 Hz
  in 15 s with the fan on and −21 Hz in 15 s after it stopped; about 33 Hz total excursion in 105 s
  (figures from [review-tcxo-amateur-transceivers.md](review-tcxo-amateur-transceivers.md), source
  [AB4OJ report](https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf)).
  **[derived]** step 1.85e-9; rates +0.97 and −1.13 ppb/s at 15 s resolution; excursion 2.7e-8
  (script 1.14).
- [M] **Plain crystal, foam cover.** The RFzero table gives 3.9e-9 for a bare crystal and 4.8e-10
  with foam ([RFzero RF data](https://rfzero.net/documentation/rf/)); ratio 8. [A] QRP Labs
  builders report that a paper box or cotton-wool filling removes drift in a draughty room
  ([QRP Labs OCXO kit page](https://qrp-labs.com/ocxokit.html)). No numbers with a stated reference.
- [C] A free-running TCXO transceiver (QRP Labs QDX) shifted 0.75 Hz on receive after two long
  transmissions and returned with a time constant near 230 s, leaving 0.2 Hz
  ([Griffiths et al. 2022](https://files.tapr.org/meetings/DCC_2022/2022%20DCC1.pdf)). The band is
  not stated; this unit was not disciplined.
- [A] Illustrative arithmetic from a manufacturer's engineer: a fan that cools an oven oscillator's
  case by 25 °C gives 2.5e-9 at 1e-10 per °C and 2.5e-8 at 1 ppb per °C, with no change in ambient
  temperature
  ([Jackson, time-nuts, December 2012](https://lists.ettus.com/empathy/thread/4X5HVBYX6N5LWLCIABCFYBGFHBXHQX5B?page=2)).
  This is a worked example, not a measurement.

### Inferences

- In the LTE-Lite records the thermal noise of an unshielded TCXO sits mostly between 0.1 s and
  30 s. A loop slower than that cannot remove it, and a loop fast enough to remove it passes GPS
  noise instead. The Bodnar approach (loop about 9 s) trades one for the other and still shows
  ±2.5e-10 at 1 s in a quiet room.
- **[derived, model]** A free TCXO of 2.8 to 4.2 ppb/°C in a 0.5 °C/min ramp moves at 0.023 to
  0.035 ppb/s; in a 3 °C/min ramp at 0.14 to 0.21 ppb/s (script 1.15). The declared TCXO rates of
  0.05 and 0.2 ppb/s therefore match smooth ramps of those sizes. They do not cover gradient shock:
  the shield-removal record shows at least 1.3 ppb/s for a few seconds with no change of room
  temperature at all.
- A first-order frequency loop lags a ramp by rate × time constant. At 0.035 ppb/s a 10 s loop lags
  by 3.5e-10 and a 30 s loop by 1.05e-9 (script 1.15). This is a model statement; no measurement of
  a locked TCXO under a controlled ramp was found.
- The chamber result of Boehmer and Bilén is for a duty-cycled loop that corrects every half hour
  and resolves 1.5 ppb. It bounds what a very slow, coarse discipliner does in slow outdoor
  temperature change; it is not representative of a 1 Hz loop.

### Gaps

- No fan, door, hand-touch, sun or chamber test on a locked Bodnar Mini, LBE-14xx, QRP Labs unit or
  RFzero with a stated reference.
- No locked chamber step or ramp test of a TCXO-class GPSDO with a 1 Hz loop. The LTE-Lite records
  are 1000 s each, one unit, with the lock state unstated.
- No DIY temperature-compensation log for a TCXO or XO loop. Walenius reports compensation only for
  rubidium and says it worked poorly for OCXOs.
- The Microchip application note on airflow and time-domain stability, which reportedly ranks the
  TCXO as the oscillator type most affected by airflow, returned 403 and was not read.

---

## 3. Comparisons between independent units

### Takeaway

One direct pair of TCXO-class units is now quantified, and three more pairs can be formed from a
four-unit record on a common reference. Two Bodnar units differ by more than ±1e-10 in 24 % of 1 s
windows and 0.8 % of 10 s windows, and never in 100 s windows, over one hour. Their mean difference
is +1.8e-11. Separate-antenna evidence exists only at a few metres (one TCXO unit against a
rubidium reference) and on one rooftop (three MEMS-OCXO units). Separated-site evidence is indirect
and too coarse to test ±1e-10: the best is a spectral-width bound of about 4e-10 to 5e-10 over a
21 km line-of-sight path.

### Cited Findings

- [C] **LBE-1420 minus Mini, 1 h, 0.05 s samples** (source and file as in Calculations).
  **[derived]** (script 2a). Quantity: τ-averaged sample statistics of the pair difference.

  | τ | n | mean | sd | peak + / − | windows beyond ±1e-10 | OADEV | RMS rate, ppb/s | max rate, ppb/s |
  |---|---|---|---|---|---|---|---|---|
  | 0.05 s | 71 999 | +1.78e-11 | 1.22e-10 | +7.8e-10 / −6.7e-10 | 41.5 % | 6.3e-11 | 1.8 | 14 |
  | 1 s | 3 599 | +1.78e-11 | 8.3e-11 | +3.8e-10 / −2.8e-10 | 24.0 % | 6.2e-11 | 0.088 | 0.40 |
  | 5 s | 719 | +1.79e-11 | 4.8e-11 | +1.9e-10 / −1.6e-10 | 5.1 % | 4.9e-11 | 0.014 | 0.047 |
  | 10 s | 359 | +1.80e-11 | 3.3e-11 | +1.4e-10 / −9.2e-11 | 0.8 % | 3.4e-11 | 0.0049 | 0.018 |
  | 30 s | 119 | +1.82e-11 | 1.7e-11 | +7.0e-11 / −3.6e-11 | 0 | 1.7e-11 | 8.0e-4 | 2.7e-3 |
  | 100 s | 35 | +1.81e-11 | 1.1e-11 | +4.7e-11 / −1.0e-11 | 0 | 8.3e-12 | 1.2e-4 | 4.0e-4 |

  Phase 65.7 ns peak to peak over the hour. [A] Seven months later the same poster reported the two
  outputs sliding by half a 10 MHz cycle in about 50 minutes and moving at different moments
  relative to an OCXO (same thread); the earlier review derived 1.7e-11 from that remark.
- [C] **Four units on one maser, 49.35 h: pair differences** (source as in Calculations).
  **[derived]** (script 2b).

  | Pair | τ | sd | peak + / − | windows beyond ±1e-10 | RMS rate, ppb/s | max rate, ppb/s |
  |---|---|---|---|---|---|---|
  | Mini − NEO-M8T pulse (both TCXO-clocked) | 1 s | 2.17e-10 | +1.78e-9 / −1.91e-9 | 65 % | 0.38 | 2.8 |
  | | 10 s | 6.5e-11 | +3.7e-10 / −3.9e-10 | 14.0 % | 0.0087 | 0.054 |
  | | 100 s | 1.76e-11 | +9.9e-11 / −8.7e-11 | 0 | 2.9e-4 | 1.6e-3 |
  | Mini − BG7TBL (TCXO against a crude-loop OCXO) | 1 s | 9.6e-11 | +4.7e-10 / −5.0e-10 | 31.0 % | 0.088 | 0.62 |
  | | 10 s | 6.6e-11 | +3.3e-10 / −3.0e-10 | 13.1 % | 0.0056 | 0.030 |
  | | 100 s | 4.1e-11 | +2.2e-10 / −1.9e-10 | 2.8 % | 5.8e-4 | 2.6e-3 |
  | Mini − Thunderbolt (TCXO against an OCXO at 250 s) | 1 s | 5.3e-11 | +2.2e-10 / −2.6e-10 | 6.3 % | 0.058 | 0.29 |
  | | 10 s | 2.3e-11 | ±1.05e-10 | 0.01 % | 0.0032 | 0.016 |
  | | 100 s | 9.9e-12 | +4.0e-11 / −5.6e-11 | 0 | 1.2e-4 | 6.2e-4 |
  | BG7TBL − Thunderbolt (two OCXO units) | 1 s | 8.0e-11 | +3.9e-10 / −4.3e-10 | 22.6 % | 0.068 | 0.55 |
  | | 10 s | 6.2e-11 | +3.0e-10 / −3.6e-10 | 10.5 % | 0.0046 | 0.025 |
  | | 100 s | 3.9e-11 | +1.7e-10 / −2.2e-10 | 2.2 % | 5.7e-4 | 2.5e-3 |

  The three pairs that include the Mini have a mean of about −1.15e-11. The two remaining pairs
  (BG7TBL − NEO-M8T pulse and NEO-M8T pulse − Thunderbolt) are dominated by the pulse and are in
  the script output. All four units shared one antenna and one room, so satellite and atmospheric
  errors common to the receivers partly cancel.
- [C] **Two TCXO GPSDOs each against a rubidium, antennas close together, 80 minutes, τ = 20 s phase
  plots** (plot): Jackson Labs GPSTCXO about 47 ns peak to peak and Leo Bodnar about 67 ns; the
  author describes the two noise records as similar in level and mostly uncorrelated, and about
  twice that of an oven-oscillator GPSDO
  ([Riley 2016, Appendix II](https://www.leobodnar.com/files/Informal%20Evaluation%20of%20a%20Leo%20Bodnar%20GPS%20Frequency%20Reference.pdf)).
  **[derived]** steep segments of 30 to 46 ns in 60 to 200 s give mean offsets of 1.5e-10 to
  7.7e-10 over those intervals (script 1.2).
- [C] **Separate antennas, a few metres.** The units under test shared one patch antenna 2.5 m
  from the bench through a four-port multicoupler. The reference, a rubidium GPS primary reference
  that spent about 80 % of the test in holdover, used its own antenna beside a window. The author
  notes that the counter's reference and the unit under test therefore ran plesiochronously
  ([Reeve 2023](https://www.reeve.com/Documents/Articles%20Papers/Reeve_GDOComp.pdf)).
  **[derived]** (script 1.1) Bodnar Mini σ 6.4e-11, peaks +6.2e-10 / −2.6e-10; BG7TBL with a Trimble
  OCXO σ 2.9e-11, peaks +1.4e-10 / −1.2e-10; two TM4313 OCXO units σ 2.1e-10 and 1.9e-10, peaks up
  to +2.9e-9 / −2.2e-9; a "PLL-GNSSDO" OCXO unit σ 8.3e-11, peaks +4.7e-10 / −5.0e-10. Gate time
  not stated.
- [preprint] **Three units, three antennas on one rooftop, MEMS oven oscillator.** Five
  configurations of 200 000 s each. Single-unit-equivalent ADEV from the B−C difference divided by
  √2 (plot): about 5e-12 at 1 s, 4.5e-12 at 10 s, 1.6e-12 at 100 s; tabulated at 1000 s: ADEV
  3.5e-13 to 1.0e-12 and TDEV 115 to 447 ps
  ([Lau et al. 2026, SimpleClock](https://arxiv.org/abs/2611.16023)).
  **[derived]** pair ADEV 7.1e-12, 6.4e-12 and 2.3e-12 at 1, 10 and 100 s (script 1.12).
- [P-conf] **Two units of each of two OCXO models on a shared rooftop antenna, locked more than
  72 h.** Jackson Labs LC_XO pair: time-error standard deviation up to 28 ns with outliers, and a
  maximum time-interval error above 100 ns in 30 minutes. Furuno GF-8805 pair: up to 1 ns, and 10 ns
  (1 PPS) or 25 ns (10 MHz) in 30 minutes
  ([Beuster et al. 2024](https://arxiv.org/abs/2406.16037)).
  **[derived]** mean pair offsets over 30 minutes of at least 5.6e-11 and of 5.6e-12 to 1.4e-11
  (script 1.11).
- [C] **Separated sites, indirect: FST4W spectral width over 21 km line of sight at 14 MHz.**
  Transmitter and receiver each on a GPSDO of the same kind (the model is not named); 543 FST4W-300
  spots; histogram peak 0.00625 Hz against an audio baseband width of 0.0035 Hz; Gamma fit with
  shape 5.62 and scale 0.00132 Hz
  ([Griffiths et al. 2022](https://files.tapr.org/meetings/DCC_2022/2022%20DCC1.pdf), Fig. 6).
  **[derived]** (script 1.13) mode 4.3e-10, median 5.0e-10, 90th percentile 8.2e-10 of the carrier;
  the baseband width alone is 2.5e-10; the excess in quadrature is 3.7e-10 for the pair. Quantity:
  spectral width over a 300 s transmission, not a frequency offset.
- [C] **Separated sites, indirect: WWV ground wave at 14 km.** A receiver referenced to a Bodnar
  Mini measuring the 5 MHz carrier: ADEV about 4.2e-9 at 1 s and 6e-9 at 4 s (plot), averaging to
  about 1e-10 after a few hours; the article puts the reference at least ten times below the
  ground-wave curve at all averaging times
  ([Lombardi 2023](https://tf.nist.gov/general/pdf/3205.pdf)). This is limited by the radio
  measurement, not by the references.
- [C] The same kind of receiver showed a variation of about 0.090 mHz RMS at 25 MHz attributed to
  its GPSDO during a travelling ionospheric disturbance
  ([Griffiths, HamSCI list](https://groups.google.com/g/hamsci/c/Zp3scgwvaF0)).
  **[derived]** 3.6e-12. The attached analysis was not opened.
- [P-conf] **GNSS-side floor for separated receivers.** Two low-cost dual-frequency timing receivers
  on a common clock over a baseline under 15 m: common-view TDEV below 1 ns after less than a minute
  of averaging. Over 78 km and 5314 km the daily range is about 10 ns for dual-frequency and up to
  50 ns for single-frequency receivers
  ([Montare et al. 2024](https://tf.nist.gov/general/pdf/3280.pdf)).
  **[derived]** MDEV below 2.9e-11 at 60 s for white phase noise; 10 to 50 ns per day is 1.2e-13 to
  5.8e-13 (script 1.11).

### Inferences

- The measured pair standard deviation of the two Bodnar units at 1 s (8.3e-11) is 1.12 × the
  √2 estimate from one unit (7.4e-11) (script 3). The two units are independent at 1 s, as the
  forum poster also observed, so sharing satellites does not make a pair of fast-loop units track.
- For fast-loop TCXO units the pair lies inside ±1e-10 only from about 30 s of averaging upward in
  a quiet room. At 10 s the exceedance is small (0.8 %) but the peak is 1.4 × the envelope.
- A pair is as bad as its worse member. The Mini against the raw receiver pulse is no better than
  the pulse alone; the Mini against a crude-loop OCXO is outside the envelope in 2.8 % of 100 s
  windows because of the OCXO unit.
- Separation of the antennas by kilometres adds receiver-side errors of the order of 1e-11 at one
  minute and below 1e-12 at a day (Montare). That is small against the 1 to 100 s noise of any
  TCXO-class unit seen here. The oscillator and loop dominate the pair, not the distance. This is
  an inference from common-clock receiver data; no TCXO pair has been measured across sites.

### Gaps

- No pair of plain-crystal units of any kind.
- No pair of like TCXO units longer than one hour, and none with separate antennas.
- No pair at separated sites with a direct frequency or phase comparison (fibre, two-way link or
  common-view of the 10 MHz outputs). The FST4W bound cannot resolve below about 2.5e-10.
- The WSPR and FST4W group threads that reportedly give spectral spreads below 50 mHz on a 70 cm
  non-line-of-sight path were not opened.
- The EEVblog pair's antenna arrangement and room conditions are not stated.

---

## 4. Academic work 2018 to 2026 on low-cost GNSS-disciplined TCXO and MEMS oscillators

### Takeaway

The recent literature measures time error and holdover far more often than locked short-term
frequency. Only one paper gives locked frequency statistics for a TCXO-class unit with a
temperature test, and its loop is a coarse duty-cycled counter. The best-documented low-cost designs
that reach 1e-11 or better at 1 to 100 s use oven oscillators, including a MEMS oven part.

### Cited Findings

- [P] Counter-disciplined TCVCXO for sensor nodes, bench and chamber: figures in section 2
  ([Boehmer and Bilén 2021](https://doi.org/10.3390/electronics10060716)). Quantity: 3σ of frequency
  error, RMS time error per 1800 s.
- [P] VCTCXO in a sealed temperature-controlled enclosure, disciplined by a timing receiver for
  3600 s and then released: holdover error about 2.5 µs at 1200 s without compensation and below
  160 ns with a learned model; frequency-noise standard deviation reduced from 2.11e-9 to 2.45e-10;
  the authors note frequency jumps in the TCXO and cite 3922 ns per 1000 s for another uncompensated
  TCXO ([Wang et al. 2026](https://doi.org/10.1109/ACCESS.2026.3652184)).
  **[derived]** 2.1e-9 and 1.3e-10 mean over 1200 s; 3.9e-9 (script 1.11). Quantity: time error and
  a standard deviation whose averaging time is not given.
- [P] VC-TCXO with a dual-band receiver and an FPGA Kalman filter: tempco up to 3.5 ppb/°C; claimed
  1 PPS drift below 80 ns indoors and 356 ns outdoors after 24 h of holdover; in a corridor with
  weak signals the unit changed between lock and holdover 11 times in five minutes while the 1 PPS
  moved from 0.225 to 0.767 µs ([Bui et al. 2022](https://doi.org/10.3390/s22093135)).
  **[derived]** 1.8e-9 mean over those 300 s (script 1.11). The 24 h holdover claim implies a mean
  below 1e-12 for a TCXO and is not credible as a frequency statement; it appears to rest on how the
  pulse difference was defined.
- [P] Three-layer adaptive Kalman fusion with a TCXO: simulation only, with an assumed TCXO model
  ([Yuan et al. 2026](https://doi.org/10.3390/s26175397)). No hardware measurement.
- [preprint] MEMS oven oscillator with an added 1 W heater and a 55 g aluminium block, disciplined
  at 1 Hz by a multi-band receiver: results in section 3; a 10 s frequency loop with a 100 or
  300 s phase loop, or a 10 s phase loop alone; slew limits in section 5
  ([Lau et al. 2026](https://arxiv.org/abs/2611.16023)).
- [P-conf] Characterisation of lightweight OCXO units for airborne use, including vibration and a
  drone mock-up: one model shows outliers and slow settling after mechanical or electrical
  disturbance and needs at least 30 minutes after first fix; the other needs 15 minutes
  ([Beuster et al. 2024](https://arxiv.org/abs/2406.16037)).
- [P-conf] Road-mobile OCXO-based unit (already in the earlier review as a preprint; now published):
  [Engelhardt et al. 2026](https://doi.org/10.1109/eftf68546.2026.11791091). It cites a MEMS-based
  mobile design, [Punzet and Eibert 2024](https://doi.org/10.23919/ieeeconf64570.2024.10738990),
  which could not be opened.
- [P] The GPS Solutions paper whose content the earlier review could not identify is a study of
  disciplining a chip-scale atomic clock with precise point positioning
  ([Kunzi and Montenbruck 2023](https://doi.org/10.1007/s10291-023-01496-4)). It concerns no TCXO.

### Inferences

- Published TCXO work reports what is easy to measure with a counter: time error over minutes to
  hours. Converted to mean frequency these are 1e-10 to 4e-9 over 1000 to 1800 s, which says nothing
  about 1 to 100 s behaviour.
- The MEMS oven result (pair ADEV about 7e-12 at 1 s) shows the envelope is easy for a quiet oven
  oscillator with a slow loop. It gives no support for MEMS TCXO parts, for which no locked
  measurement was found.

### Gaps

- No peer-reviewed locked 1, 10 and 100 s frequency statistics for any TCXO or MEMS-TCXO GNSS
  disciplined oscillator.
- Punzet and Eibert 2024, Bauer et al. 2020 (vehicle measurements of low-cost units) and Wouters
  2021 (low-cost receiver time transfer) were not opened.

---

## 5. Loss of lock, re-lock, holdover transitions and steering limits

### Takeaway

The steering limit attributed to a GNSS timing module traces to a primary document as **30 ppb/s**,
not 3 ppb/s, with an additional deliberate frequency offset of up to 80 to 100 ppb while phase is
being corrected. Every documented transition of a TCXO or plain-crystal unit is larger than the
declared envelope by a factor of 6 to 1200: 0.6 ppb at once on losing the antenna, 42 ppb or a
phase step on regaining it, a 120 ppb jump on leaving holdover in one TCXO module, and a restart
step of 55 ppb per second in one counting design.

### Cited Findings

- [M] **u-blox frequency and time synchronisation manager** (message UBX-CFG-SMGR). The maximum
  frequency change rate during disciplining is a configurable field that must not exceed 30 ppb/s.
  The maximum phase correction rate in coherent time-pulse mode must not exceed 100 ns/s, and phase
  is corrected by an intentional frequency offset. Other fields set frequency tolerance, time
  tolerance, a slew limit for the corrective pulse mode and a minimum number of fixes
  ([u-blox 8 / M8 receiver description, UBX-13003221](https://cdn.sparkfun.com/assets/c/f/d/8/a/u-blox8-M8_ReceiverDescrProtSpec__UBX-13003221__Public.pdf)).
  The integration guide's configuration screenshot shows 30 ppb/s, 80 ns/s, a 250 ppb frequency
  tolerance, a 2000 ns time tolerance and 15 fixes, and says the filter needs about 10 s to rebuild
  its uncertainty after a source is re-enabled
  ([LEA-M8F integration guide](https://docs.ampnuts.ru/my_docs/U-BLOX/LEA-M8F/LEA-M8F-SysIntegrationGuide_AppNote_%28UBX-14001603%29.pdf)).
  **[derived]** 80 and 100 ns/s are offsets of 80 and 100 ppb; 30 ppb/s is 75, 150 and 600 × the
  declared rapid-thermal rates for XO, TCXO and OCXO (script 1.5). No document giving 3 ppb/s was
  found.
- [preprint] **A research design's limits** (MEMS oven oscillator): acquisition corrections limited
  to 0.05 ppb/s; tracking limited to 0.003 ppb/s within ±1 ppb of the acquired trim; frequency
  innovations bounded to 0.25 ppb and bias innovations to ±2 ns per second; on GNSS loss, or data
  older than 2.5 s, the trim is held; recovery runs a five-sample drift check, repeats acquisition
  if the residual exceeds 0.05 ppb, and ramps frequency authority over 60 s
  ([Lau et al. 2026](https://arxiv.org/abs/2611.16023), controller description and appendix).
- [C] **2016 Bodnar clock, antenna removed and replaced.** On removal the phase slewed at once at
  about −0.6 ns/s. Over the next 80 minutes it reached −2.55 µs (plot), with a final slope of about
  1.55 µs in 22 minutes. On reconnection it returned to about zero within one plot pixel, under a
  minute. The manufacturer's text calls entry to and exit from frequency hold "glitch-less"
  ([Riley 2016](https://www.leobodnar.com/files/Informal%20Evaluation%20of%20a%20Leo%20Bodnar%20GPS%20Frequency%20Reference.pdf)).
  **[derived]** −6.0e-10 at once; 1.2e-9 at the end; a return of 2.5 µs in 60 s would need a mean
  offset of at least 4.2e-8, otherwise it was a phase step (script 1.2).
- [A] **Connor-Winfield FTS125 TCXO module** (loop in programmable logic): a competitor's engineer
  measured a jump of 1.2e-7 on leaving a couple of minutes of holdover; another user found that
  after hours without an antenna several boards never returned to lock
  ([time-nuts, June 2012](https://febo.com/pipermail/time-nuts/2012-June/068217.html)).
- [P-conf] **Two OCXO models, 24 h GNSS outage.** Maximum 10 MHz time error: 0.2, 0.3, 2.9 and
  13.4 µs at 15 min, 30 min, 1 h and 3 h for one model; 0.1, 0.2, 0.2 and 1.1 µs for the other.
  After re-discipline both recover 1 PPS timing, but the 10 MHz output keeps the phase offset it
  accumulated ([Beuster et al. 2024](https://arxiv.org/abs/2406.16037), Table I).
  **[derived]** mean holdover offsets of 2.2e-10, 1.7e-10, 8.1e-10 and 1.2e-9, and 1.1e-10,
  1.1e-10, 5.6e-11 and 1.0e-10 (script 1.11).
- [P] VCTCXO holdover 2.5 µs in 1200 s without compensation
  ([Wang et al. 2026](https://doi.org/10.1109/ACCESS.2026.3652184)); repeated lock and holdover
  changes under weak signals ([Bui et al. 2022](https://doi.org/10.3390/s22093135)); both in
  section 4.
- [M] LEA-M8F holdover at most 100 ppb in 24 h
  ([data sheet](https://content.u-blox.com/sites/default/files/documents/LEA-M8F_DataSheet_UBX-14001772.pdf)).
  Jackson Labs GPSTCXO: under five minutes to 1e-8 after power-on and retrace ±2e-8
  ([specification](https://www.febo.com/pipermail/time-nuts/attachments/20120414/52fc6f2a/attachment-0001.pdf)).
- [M] **Counting designs after an interruption.** ProgRock2 starts with a step of 2000 units per
  second and enlarges its step again when it sees rapid drift
  ([manual](https://www.qrp-labs.com/images/progrock2/ProgRock2_1_00b.pdf)); **[derived]** 5.5e-8
  per second. The U3S pauses calibration when 1 pps is lost and resumes when it returns
  ([manual](https://www.qrp-labs.com/images/ultimate3s/operation3.12a.pdf)). The KiwiSDR ignores
  solutions outside a 1 ppm window and widens the window after eight rejections in a row
  ([`clk.cpp`](https://github.com/jks-prv/Beagle_SDR_GPS/blob/master/dev/clk.cpp)).
- [C] **GNSS anomalies.** Over 42 days four units on one antenna showed no phase jump that the
  author could match to geomagnetic events; the raw receiver pulse had a few unexplained glitches
  ([N8UR 2023 README](https://febo.com/pages/2023_gpsdo_geotest/README.txt);
  [HamSCI list](https://groups.google.com/g/hamsci/c/Zp3scgwvaF0)).
  [preprint] Under a sky blocked to about 45° elevation, receiver clock-bias differences between
  two units reached about 0.9 µs in one positioning mode, 90 ns in a second and 18 ns with a fixed
  position ([Lau et al. 2026](https://arxiv.org/abs/2611.16023), section 5.2).

### Inferences

- The declared rates describe a locked, undisturbed loop. Nothing found supports them across a lock
  transition. A design that needs them to hold must treat loss of lock, re-acquisition and the first
  minutes after power-on as outside the envelope, or detect and exclude them.
- A frequency-locked output that does not restore phase after holdover (the 10 MHz outputs in
  Beuster; the Bodnar Mini's unbounded phase) leaves no frequency penalty after recovery, while a
  phase-locked output must run off frequency to recover phase: 80 to 100 ppb for a u-blox module at
  its limits, or 0.003 ppb/s of slew in the research design.
- The 3 ppb/s figure may be a transcription of 30 ppb/s. The research design's 0.003 ppb/s is a
  different device and unit scale and is not its source.

### Gaps

- No measured frequency record of a low-cost TCXO or XO unit through jamming, a deliberate antenna
  fault, or a GNSS constellation anomaly.
- The Bodnar Mini's and LBE-1420's own holdover entry and exit have no independent measurement; the
  only record is for the 2016 model.
- A thesis on relative GPS timing under jamming could not be downloaded.
- No measurement of the LEA-M8F actually reaching its 30 ppb/s limit.

---

## 6. What the evidence supports for each oscillator class

### Takeaway

For TCXO-class units the ±1e-10 pairwise envelope is not met at 1 s under any condition, is marginal
at 10 s in a quiet room, and is met at 100 s only by fast-loop designs in a quiet room. For plain
crystal units no evidence supports it at any gate. For oven units it is met comfortably by tuned
long-loop units and violated at all three gates by crude-loop units. The declared rates are
exceeded at 1 s resolution by every unit measured, including a good oven unit, and are met by the
TCXO pair only at about 30 s resolution or longer. They are rates of drift, and need an averaging
time attached to mean anything.

### Cited Findings

All values below are drawn from sections 1 to 5; the sources are linked there and the arithmetic is
in script section 3. Unit counts are distinct physical units with locked data at that gate.

**TCXO and VCTCXO class**

- *Moderate, pairwise, measured* (1 pair of like units, 1 h; 3 cross pairs, 49 h):
  like pair sd 8.3e-11, 3.3e-11, 1.1e-11 at 1, 10, 100 s; peaks 3.8e-10, 1.4e-10, 4.7e-11; standing
  offset 1.1e-11 to 1.8e-11. RMS rate 0.088, 0.0049, 1.2e-4 ppb/s; maximum 0.40, 0.018, 4.0e-4 ppb/s.
- *Moderate, single unit* (Bodnar Mini: units at three sites, N8UR, Reeve and Lombardi, plus the
  forum poster's Mini and LBE-1420 as a pair only; LTE-Lite or GPSTCXO: 3 units; 2016 Bodnar clock:
  1; raw receiver pulse: 1; DOT050: 1, earlier review): sd or ADEV at 1 s from 4.1e-11 to 1.2e-10,
  with one outlier at 3.8e-10 and the raw pulse at 2.1e-10; at 10 s from 2.2e-11 to 2.1e-10; at
  100 s from 7.3e-12 to about 1.7e-10. Single-unit 1 s peaks from 2.5e-10 to 2.3e-9.
- *Severe, single unit* (1 unit, unshielded in still air): ADEV 4.5e-10, 3.0e-10, 1.3e-10; 1 s peaks
  2e-9 to 3e-9. **[derived]** pair ADEV 6.4e-10, 4.2e-10, 1.8e-10; pair RMS rate 0.90, 0.060,
  0.0026 ppb/s.
- *Worst case, single unit*: shield removal at least 6.5e-9 in about 5 s (1 unit); chamber with a
  half-hourly coarse loop 2.0e-9 at 1σ (1 unit); holdover exit jump 1.2e-7 (1 unit, anecdote);
  antenna loss 6e-10 at once (1 unit).

**Plain crystal class**

- *Moderate, single unit*: software-corrected receiver clock, 1 s sd 4.6e-9 with offset −3.7e-9
  (1 unit); specification lines 3.9e-9 bare and 4.8e-10 foam-covered (manufacturer, no gate);
  correction quanta 3.7e-9 (U3S) to 1.85e-7 (ProgRock default). Firmware-disciplined VCXO in receive:
  within 2.4e-10 to 1.0e-9 on readings over 30 minutes (1 unit). No 1, 10 and 100 s record.
- *Worst case, single unit*: fan transition step 1.85e-9, rate 1.0 to 1.1 ppb/s at 15 s resolution,
  excursion 2.7e-8 in 105 s (1 unit); rooftop in wind, calibration scatter 1.4e-8 to 2.3e-7.

**Oven class (new in this pass)**

- *Moderate*: tuned unit at 250 s (1 unit, 49 h) sd 7.3e-12, 6.9e-12, 5.0e-12; peaks 4.0e-11,
  3.5e-11, 2.2e-11; RMS rate 0.0022, 4.2e-4, 6.0e-5 ppb/s. Crude-loop unit (1 unit, 49 h) sd
  8.1e-11, 6.3e-11, 4.0e-11; peaks 4.3e-10, 3.6e-10, 2.3e-10; outside ±1e-10 in 23 %, 11 % and
  2.2 % of windows. MEMS oven units (3 units) pair ADEV 7.1e-12, 6.4e-12, 2.3e-12. Five further
  low-cost oven units against a rubidium reference: σ 2.9e-11 to 2.1e-10 and peaks 1.4e-10 to
  2.9e-9 at an unstated gate.
- No new locked thermal test of an oven unit in this pass.

### Inferences

- **Envelope, TCXO class.** Supported pairwise only for τ ≥ about 30 s, in a quiet room, for
  fast-loop synthesiser designs, and then with 10 to 20 % of it consumed by a standing offset. Not
  supported at 1 s (24 % of windows outside for the like pair). Not supported at any gate for an
  unshielded board in ordinary air, nor at 100 s for the slow-loop design (pair ADEV 1.9e-10).
- **Envelope, plain crystal class.** Not supported at any gate. The nearest figure is a
  manufacturer's 4.8e-10 for a foam-covered crystal. Counting designs correct in steps larger than
  the envelope.
- **Envelope, oven class.** Supported at all three gates for tuned loops of 250 s and longer, as
  the earlier review found, now with sample peaks (4e-11 at 1 s for a single unit). Not supported
  for crude-loop low-cost units.
- **Rates.** At 1 s resolution the measured RMS pair rate is 27 × the declared steady-room TCXO
  value and the maximum is 121 ×. At 10 s the ratios are 1.5 and 5.4; at 30 s, 0.24 and 0.81; at
  100 s, 0.04 and 0.12 (script 3). The tuned oven unit as a pair is 1.8 × the declared OCXO
  steady-room rate at 1 s RMS and 0.35 × at 10 s. The declared rates are therefore consistent with
  the data only as rates between averages of 30 s or longer.
- **Rates under disturbance.** For an unshielded TCXO the 10 s pair RMS rate (0.060 ppb/s) is 1.2 ×
  the declared HVAC value and the 1 s rate (0.90 ppb/s) is 4.5 × the rapid-thermal value. The
  shield-removal transient is at least 6.5 × the rapid-thermal value for a single unit. The drift
  after the transient (0.018 to 0.041 ppb/s) lies within the HVAC value. For the plain-crystal
  transceiver the fan transition is 2.4 to 2.8 × the declared XO rapid-thermal value for one unit.

### Gaps

- Unit counts are small everywhere: one like pair of TCXO units, one unshielded TCXO unit, one
  plain-crystal unit with a fan record, no plain-crystal GPS reference with a time record.
- No pairwise measurement under HVAC or rapid thermal change for any class. Every disturbed-condition
  pair figure here is a √2 estimate from one unit, which assumes the two ends are disturbed
  independently. Two ends disturbed in opposite directions would be up to twice the single-unit peak.
- No evidence on how the declared rates were meant to be resolved in time.

---

## Closing

### (a) Figures at 1, 10 and 100 s by class and condition

Envelope figures. "sd" is the τ-averaged standard deviation, or an ADEV where marked; "peak" is the
largest |y| in the record. P = measured pair; S = single unit; S×√2 = pair estimate [derived].
"plot" marks values read from figures.

| Class | Condition | Kind | Units | 1 s: sd; peak | 10 s: sd; peak | 100 s: sd; peak | Source |
|---|---|---|---|---|---|---|---|
| TCXO | Moderate | P | 2 (1 pair, 1 h) | 8.3e-11; 3.8e-10 | 3.3e-11; 1.4e-10 | 1.1e-11; 4.7e-11 | EEVblog data, script 2a |
| TCXO | Moderate | P | 2 (Mini, raw pulse; 49 h) | 2.2e-10; 1.9e-9 | 6.5e-11; 3.9e-10 | 1.8e-11; 9.9e-11 | N8UR data, script 2b |
| TCXO | Moderate | S | 1 (Mini, 49 h) | 5.2e-11; 2.5e-10 | 2.2e-11; 1.05e-10 | 8.5e-12; 4.5e-11 | N8UR data |
| TCXO | Moderate | S | 1 (Mini, ≥24 h, separate antenna) | 6.4e-11; 6.2e-10 (gate unstated) | n/a | n/a | Reeve 2023 |
| TCXO | Moderate | S | 1 (Mini) | ADEV 3.8e-10 (plot) | ADEV 4.7e-10 at 8 s (plot) | ADEV 5.8e-11 at 128 s (plot) | Lombardi 2023 |
| TCXO | Moderate | S | 1 (2016 Bodnar clock) | ODEV 1.0e-10; 2.3e-9 (plot) | ODEV 2.1e-10 at 8 s | ODEV 1.5e-10 at 128 s | Riley 2016 |
| TCXO | Moderate, shielded | S | 1 (LTE-Lite) | ADEV 5.6e-11 | ADEV 6.9e-11 | ADEV 1.3e-10 | Jackson 2014 |
| TCXO | Moderate, shielded | S×√2 | same | 7.9e-11 | 9.8e-11 | 1.9e-10 | script 1.6 |
| TCXO | Moderate | S | 1 (raw receiver pulse) | 2.1e-10; 2.0e-9 | 6.1e-11; 3.8e-10 | 1.6e-11; 9.8e-11 | N8UR data |
| TCXO | Severe (no air shield) | S | 1 (LTE-Lite) | ADEV 4.5e-10; 2.9e-9 (plot) | ADEV 3.0e-10 (plot) | ADEV 1.3e-10 (plot) | Van Baak |
| TCXO | Severe | S×√2 | same | 6.4e-10 | 4.2e-10 | 1.8e-10 | script 1.7 |
| TCXO | Worst (shield removed) | S | 1 | ≥6.5e-9 within about 5 s; 1.5e-8 p-p in 700 s (plot) | | | Van Baak |
| TCXO | Worst (chamber, half-hourly loop) | S | 1 | 1σ 2.0e-9, no gate | | mean 2.8e-9 over 1800 s | Boehmer and Bilén 2021 |
| XO | Moderate | S | 1 (KiwiSDR aiding) | 4.6e-9; offset −3.7e-9 | n/a | n/a | Griffiths et al. 2022 |
| XO | Moderate | S | spec only (RFzero) | 3.9e-9 bare; 4.8e-10 foam, no gate | | | RFzero |
| XO | Moderate | S | 1 (IC-9700, receive) | n/a | n/a | ≤2.4e-10 to 1.0e-9 on 30 min readings | AB4OJ via transceiver review |
| XO | Worst (fan) | S | 1 (IC-9700) | step 1.85e-9 | | 2.7e-8 in 105 s | same |
| OCXO | Moderate | S | 1 (Thunderbolt, 250 s loop; 49 h) | 7.3e-12; 4.0e-11 | 6.9e-12; 3.5e-11 | 5.0e-12; 2.2e-11 | N8UR data |
| OCXO | Moderate | S | 1 (BG7TBL; 49 h) | 8.1e-11; 4.3e-10 | 6.3e-11; 3.6e-10 | 4.0e-11; 2.3e-10 | N8UR data |
| OCXO | Moderate | P | 2 (BG7TBL, Thunderbolt) | 8.0e-11; 4.3e-10 | 6.2e-11; 3.6e-10 | 3.9e-11; 2.2e-10 | N8UR data |
| OCXO (MEMS) | Moderate | P (three antennas) | 3 | ADEV 7.1e-12 (plot) | ADEV 6.4e-12 (plot) | ADEV 2.3e-12 (plot) | Lau et al. 2026 |
| OCXO | Moderate | S | 5 (separate antenna) | σ 2.9e-11 to 2.1e-10; peaks 1.4e-10 to 2.9e-9 (gate unstated) | | | Reeve 2023 |

Rates in ppb/s at resolution τ, against the declared pairwise allowance for that class and
condition. RMS = √2·OADEV/τ (or √2·ADEV/τ where the source gives only ADEV); max = largest change
between adjacent τ-averages divided by τ.

| Class | Condition | Kind | 1 s: RMS; max | 10 s: RMS; max | 100 s: RMS; max | Declared | Ratio of RMS to declared at 1 / 10 / 100 s |
|---|---|---|---|---|---|---|---|
| TCXO | Moderate | P (like pair) | 0.088; 0.40 | 0.0049; 0.018 | 1.2e-4; 4.0e-4 | 0.0033 | 27 / 1.5 / 0.04 |
| TCXO | Moderate | S×√2 (Mini) | 0.081; n/a | 0.0045; n/a | 1.5e-4; n/a | 0.0033 | 25 / 1.4 / 0.04 |
| TCXO | Moderate | S×√2 (LTE-Lite, shielded, ADEV) | 0.112 | 0.0138 | 0.0026 | 0.0033 | 34 / 4.2 / 0.80 |
| TCXO | Severe | S×√2 (unshielded, ADEV, plot) | 0.90 | 0.060 | 0.0026 | 0.05 | 18 / 1.2 / 0.05 |
| TCXO | Worst | S (shield removal, plot) | ≥1.3 at 5 s resolution | | | 0.2 | ≥6.5 (single unit) |
| XO | Moderate | S×√2 (KiwiSDR, 1 s sd, independence assumed) | 9.2 | n/a | n/a | 0.0067 | 1370 |
| XO | Worst | S (IC-9700 fan) | | 1.0 to 1.1 at 15 s resolution | | 0.4 | 2.4 to 2.8 (single unit) |
| OCXO | Moderate | S×√2 (Thunderbolt 250 s) | 0.0031 | 5.9e-4 | 8.5e-5 | 0.0017 | 1.8 / 0.35 / 0.05 |
| OCXO | Moderate | P (BG7TBL − Thunderbolt) | 0.068; 0.55 | 0.0046; 0.025 | 5.7e-4; 2.5e-3 | 0.0017 | 40 / 2.7 / 0.34 |
| OCXO (MEMS) | Moderate | P (ADEV, plot) | 0.010 | 9.0e-4 | 3.2e-5 | 0.0017 | 5.9 / 0.53 / 0.02 |

Steps and limits, for reference.

| Item | Value | Class | Source |
|---|---|---|---|
| u-blox maximum frequency change rate | ≤30 ppb/s (example 30) | TCXO module | UBX-13003221; LEA-M8F integration guide |
| u-blox phase-correction offset | up to 80 to 100 ppb | TCXO module | same |
| ProgRock2 minimum step | 1.37e-10 every second | TCXO | manual; script 1.3 |
| ProgRock default update threshold | 1.85e-7 | XO | manual; script 1.3 |
| U3S smallest calibration step | 3.7e-9 per second, between transmissions only | XO | manual; script 1.3 |
| Walenius DAC resolution, VCTCXO | 0.10 to 0.76 ppb per LSB | TCXO | notes; script 1.9 |
| Research design slew limits | 0.003 ppb/s tracking; 0.05 ppb/s acquisition | MEMS OCXO | Lau et al. 2026 |
| Antenna loss, 2016 Bodnar clock | −6.0e-10 at once | TCXO | Riley 2016 |
| Holdover exit, FTS125 | 1.2e-7 jump | TCXO | time-nuts 2012 (anecdote) |

### (b) What this pass confirms, refines or contradicts

**Confirms (earlier findings)**

1. TCXO-class single units exceed 1e-10 at 1 s. Now with sample statistics: a Mini is outside
   ±1e-10 in 6.1 % of 1 s windows over 49 h, with peaks of 2.5e-10.
2. The ±2.5e-10 to ±2.8e-10 band read from N8UR's earlier plot is the true extreme of 1 s averages
   (+2.27e-10 / −2.49e-10 in an independent 49 h record of the same model).
3. A tuned oven unit holds well inside ±1e-10 at 1 to 100 s: Thunderbolt at 250 s, single-unit peaks
   4.0e-11, 3.5e-11 and 2.2e-11.
4. Low-cost crude-loop oven units are not safe: a BG7TBL reaches −2.3e-10 on 100 s averages and is
   outside ±1e-10 in 2.2 % of 100 s windows. This agrees in size with the earlier "up to about
   2e-10", but in this unit it is wander around a zero mean, not a standing offset.
5. The loop-noise picture: the Mini's loop is about 9 s (N8UR) and the 2016 model's about 15 s
   (Riley), which is why both show 1 s scatter set by GPS noise.

**Refines**

6. **Pair measurement of TCXO units: gap closed in part.** The forum thread the earlier review knew
   only for a phase remark carries a raw one-hour pair record. Like pair: 24 % of 1 s windows, 0.8 %
   of 10 s windows and no 100 s window outside ±1e-10.
7. **Earlier contradiction 2 (Bodnar at 1 s: about 2 ppb against 0.25 to 0.28 ppb).** The 2 ppb
   record is the 2016 two-output clock, a different product with a 15 s loop, measured in a room
   where the author saw thermal random walk. The 0.25 ppb records are the Mini. The difference is
   product and environment, not measurement error. It is resolved for the Mini and remains a
   warning for the older model.
8. **Standing offset of the Mini.** About −1.0e-11 to −1.6e-11 in four records from two
   laboratories (N8UR's earlier blog record, his 42-day record and its first 49 h, and Reeve),
   wandering by more than 1e-11 between hourly means; unbounded phase. The earlier 1.7e-11 derived
   from a forum remark is confirmed by data (+1.78e-11 for LBE-1420 minus Mini).
9. **Raw receiver pulse.** The earlier "ADEV 6e-10 to 1e-9 at 1 s" for synthesised outputs is two to
   four times above this record (OADEV 2.6e-10 at 1 s for a NEO-M8T pulse measured through a 0.1 s
   phase average). Peaks still reach 2e-9.
10. **Steering limit.** The primary figure is 30 ppb/s (maximum and worked example), with 80 to
    100 ppb of deliberate offset during phase correction. The earlier secondary 3 ppb/s is not
    supported.
11. **QRP Labs correction step and interval: gap closed** from the manuals (section 1). No
    measurement exists.
12. **Locked temperature test of a TCXO unit: gap closed in part** by the LTE-Lite shield records
    and the Boehmer and Bilén chamber run. Neither is a controlled step on a 1 Hz loop.
13. **Separate antennas: gap closed only at short range** (Reeve at a few metres; three units on one
    roof). Separated sites remain indirect.
14. The DOI the earlier review could not identify (10.1007/s10291-023-01496-4) concerns a chip-scale
    atomic clock and is irrelevant to TCXO units.

**Contradicts the declared envelope and rates**

15. **Envelope, TCXO pair at 1 s.** Not met: sd 0.83 × and peak 3.8 × the envelope; a quarter of
    windows outside.
16. **Envelope, TCXO pair at 10 s.** Marginal: peak 1.4 ×, 0.8 % of windows outside, in a quiet room.
17. **Envelope, TCXO at 100 s.** Met by the fast-loop pair in a quiet room (peak 0.47 ×, offset up
    to 0.18 ×). Not met by a pair of slow-loop units (pair ADEV 1.9e-10 [derived]) nor by an
    unshielded unit (pair ADEV 1.8e-10 [derived]).
18. **Envelope, plain crystal class.** No supporting evidence at any gate; documented correction
    quanta and the one measured unit are 5 to 1850 × the envelope.
19. **Envelope, oven class.** Holds for tuned units; fails for crude-loop low-cost units at all
    three gates.
20. **Rates, steady room.** Exceeded at 1 s resolution by every measured unit (TCXO pair 27 ×,
    tuned oven pair estimate 1.8 ×, crude oven pair 40 ×) and at 10 s by the TCXO pair (1.5 × RMS,
    5.4 × maximum). Met at 30 s and longer. The allowances are usable only with an averaging time
    of about 30 s or more attached.
21. **Rates, TCXO under disturbance.** Unshielded in still air: 1.2 × the HVAC allowance at 10 s and
    4.5 × the rapid-thermal allowance at 1 s (pair estimates). Shield removal: at least 6.5 × the
    rapid-thermal allowance for one unit.
22. **Rates, plain crystal under disturbance.** A fan transition gave 2.4 to 2.8 × the rapid-thermal
    allowance for one unit at 15 s resolution.
23. **Lock transitions.** Every documented loss, recovery or restart of a TCXO or plain-crystal
    unit exceeds the envelope by 6 to 1200 ×. The steering rate a u-blox module is permitted to
    use is 75 to 600 × the rapid-thermal allowances. Among oven units, one model stayed near
    1e-10 mean offset through three hours of holdover and another reached 1.2e-9.

**Contradictions between sources and negative results**

- **Bodnar Mini ADEV at 1 s.** 3.8e-10 (Lombardi, plot, method not described) against 4.1e-11
  (N8UR raw data), 4.5e-11 (N8UR plot), 5.1e-11 (manufacturer), 5.2e-11 (Reeve) and 4.4e-11 (pair
  divided by √2): a factor of 7 to 9. Unresolved; the other four sources agree with each other
  within 30 %.
- **Bodnar accuracy claim.** The manufacturer states accuracy better than 1e-11 for the LBE-1420 and
  long-term stability approaching 1e-12 for the Mini; Mini units in two laboratories show mean
  offsets of 1.0e-11 to 1.6e-11 over one to 42 days, and one hour-long LBE-1420 minus Mini
  difference is 1.8e-11.
- **Bodnar holdover transitions.** The manufacturer describes them as "glitch-less"; the 2016 unit
  returned at least 2.5 µs of phase in under a minute on reconnection.
- **Bodnar loop time constant.** About 9 s (N8UR, Mini) against about 15 s (Riley, 2016 model).
- **Jackson Labs TCXO short-term stability.** 5.6e-11 at 1 s (manufacturer, shielded) against
  4.5e-10 at 1 s (Van Baak, unshielded, still air). Both are consistent with the stated condition;
  the manufacturer's figure does not describe a bare board.
- **"OCXO" does not imply better locked behaviour.** Two TM4313 oven units have three times the σ
  and four to five times the peaks of the TCXO-based Mini on the same bench (Reeve), and a BG7TBL
  oven unit is three to five times worse than the Mini at 10 and 100 s (N8UR data).
- **TCXO holdover.** Below 80 ns after 24 h (Bui et al.) against 2.5 µs after 20 minutes (Wang et
  al.). The first is not credible as a frequency statement.
- **Print errors.** The RFzero table labels ppb values as "PPM". Reeve's Table 3 heads its range
  column "nHz" where the arithmetic gives mHz.
- **Measurement artefact.** Apparent 5e-10 jumps each second on a Mini-T were cable leakage; 1 s
  "jumps" in hobby records need a noise-floor check before they are attributed to a loop.
- **Negative results.** No geomagnetic effect on four units in 42 days (N8UR). No frequency
  statistics in the Grape network paper
  ([Collins et al. 2023](https://doi.org/10.5194/essd-15-1403-2023)). No phase-noise penalty from
  injection-locking a transceiver to a Mini. A Kalman-fusion TCXO paper has no hardware.

### (c) DOI verification

Checked on 2026-12-12 at `api.crossref.org/works/<doi>`; arXiv DOIs, which Crossref does not hold,
at `doi.org/api/handles/<doi>`. Author lists show at most the first four names Crossref returned.

| DOI | Work | Status |
|---|---|---|
| 10.3390/electronics10060716 | Boehmer, Bilén, Electronics 10(6), 716, 2021 | verified, title matches |
| 10.1109/ACCESS.2026.3652184 | Wang, Gui, Tang, Xu, IEEE Access, 2026 | verified, title matches |
| 10.3390/s22093135 | Bui, Elango, Landry, Sensors 22, 3135, 2022 | verified, title matches |
| 10.3390/s26175397 | Yuan, Gao, Li, Zhang, Sensors 26, 5397, 2026 | verified, title matches |
| 10.5194/essd-15-1403-2023 | Collins, Gibbons, Frissell, Montare et al., ESSD 15, 2023 | verified, title matches |
| 10.1007/s10291-023-01496-4 | Kunzi, Montenbruck, GPS Solutions, 2023 | verified; content now identified (chip-scale atomic clock) |
| 10.1109/eftf68546.2026.11791091 | Engelhardt, Andrich, Stanko, Ihlow, EFTF 2026 | verified, title matches |
| 10.1109/EFTF61992.2024.10722561 | Beuster, Andrich, Giehl, EFTF 2024 | verified, title matches |
| 10.1109/EFTF/IFCS57587.2023.10272190 | Novick, Clark, Matsakis, EFTF/IFCS 2023 | verified (cross-reference only) |
| 10.33012/2024.19586 | Montare, Novick, Sherman, ION PTTI 2024 | verified, title matches |
| 10.48550/arXiv.2611.16023 | Lau, Pollarolo, Mena-Parra, SimpleClock preprint | Crossref 404; handle resolves to arxiv.org/abs/2611.16023 |
| 10.48550/arXiv.2406.16037 | Beuster et al., preprint of the EFTF 2024 paper | Crossref 404; handle resolves to arxiv.org/abs/2406.16037 |
| 10.48550/arXiv.2604.24060 | Engelhardt et al., preprint of the EFTF 2026 paper | Crossref 404; handle resolves to arxiv.org/abs/2604.24060 |
| 10.1109/freq.1996.560284 | Penrod, IEEE IFCS 1996 | verified; paper not opened |
| 10.33012/2020.17307 | Matsakis, ION PTTI 2020 | verified; paper not opened |
| 10.23919/ieeeconf64570.2024.10738990 | Punzet, Eibert, Kleinheubach Conference 2024 | verified; paper not opened |
| 10.1109/radar.2011.5960705 | Sandenbergh, Inggs, Al-Ashwal, IEEE RadarCon 2011 | verified; paper not opened |
| 10.1109/radar.2017.7944470 | Sandenbergh, Inggs, IEEE RadarConf 2017 | verified; paper not opened |
| 10.1049/icp.2022.2356 | Beasley, Ritchie, IET Conference Proceedings | verified (earlier review cites the open copy) |
| 10.1109/eftf/ifcs52194.2021.9604230 | Wouters, EFTF/IFCS 2021 | verified; paper not opened |

Sources without a DOI are cited by URL: Reeve 2023, Riley 2016, Lombardi 2023 (QST), Griffiths et al.
2022 (DCC proceedings), all manufacturer documents, mailing-list posts and data sets.

### (d) Not accessed, and what was expected

| Item | Result | Expected content |
|---|---|---|
| N8UR 2023 data beyond the first 49.35 h of the first batch; second batch; December 2023 100 Hz files; TimeLab copies | not downloaded (0.3 to 0.9 GB each) | 42 days of the same four units; a 48 h Mini record at 100 samples/s |
| Griffiths' attached analysis of a GPSDO during a travelling ionospheric disturbance | attachment not opened | method behind the 0.090 mHz figure |
| WSPR and FST4W group threads (70 cm FST4W over about 5 miles; "who has a GPSDO"; a low-cost GPSDO experiment) | not opened | GPSDO-to-GPSDO spectral spread and frequency agreement on short paths |
| Penrod 1996, adaptive temperature compensation of GPS-disciplined quartz and rubidium oscillators | IEEE, not opened | locked temperature response and compensation gain for quartz units |
| Matsakis 2020, clock control with PID controllers | ION, not opened | loop response to frequency steps and ramps |
| Punzet and Eibert 2024, MEMS-based GPS-disciplined oscillator | IEEE, not opened | locked stability of a MEMS-oscillator design in motion |
| Sandenbergh, Inggs and Al-Ashwal 2011; Sandenbergh and Inggs 2017 | IEEE, not opened | carrier stability between radar nodes on separate GPSDOs |
| Bauer et al. 2020, low-cost GPSDOs in vehicle measurements | no open copy found | low-cost units under real driving |
| Wouters 2021, low-cost receiver for time transfer | not opened | receiver-pair timing noise |
| Measurement Science Review 2024, paper msr-2024-0006 (author given as Doršić in a search summary), zero-baseline comparison of low-cost timing modules | connection reset | receiver pulse stability of low-cost modules on one antenna |
| Microchip application note on airflow and time-domain stability | 403 | ADEV of TCXO, OCXO in still air, with a fan and under a cover |
| Jackson Labs LC_XO TCXO specification and manual; time-nuts LC_XO thread of September 2013 | 404 | TCXO-variant stability of the module sold with software radios |
| time-nuts posts of June 2012 (a further FTS125 message; the test-result attachment was also not opened) and September 2014 | 404 | the FTS125 holdover-exit plots; a DIY unit's measurements |
| Thesis on relative GPS timing under jamming | download returned a stub page | timing-receiver behaviour under interference |
| Walenius PDF on its original host | timeout; the same PDFs were read from the forum attachments | none lost |
| BH3SAP forum thread pages; SV1AFN; ZLPLL | not opened or not searched specifically | measured stability of those low-cost references |
| IC-9700 phase-noise plots linked from the amsat-bb post; VK3FS and W8TN pages | not opened (frequency behaviour is covered in the transceiver review) | none for frequency |
| QMX manual at the guessed address; a Bodnar NTP page | 404; 403 | GPS calibration description for the QMX |

Opened and found to hold nothing usable for these questions: a tutorial on GPSDO principles
(ZL1BPU), a general article on KiwiSDR drift (no measurements), a firmware manual for an oven-based
DIY unit, Reeve's note on using a Mini with a receiver (no stability data), a low-cost time
synchronisation report (network time only), an MDPI paper on timing with a reference clock (no TCXO
disciplining), and the Grape network data paper.

# Recent literature (2015 to 2026): thermal dynamics of crystal references and measured device carrier drift

Scope: a gap-closing pass over peer-reviewed papers, preprints, standards
reports, manufacturer documents and patents dated roughly 2015 to 2026. It asks
what recent work adds to, refines or contradicts in the classical picture of
oscillator frequency slew (rate of change of fractional frequency, ppb/s) and
excursion over a time window, for six reference-oscillator classes: free-running
crystal (PC or audio clock), cheap SSB/CB radio crystal, ±0.5 ppm TCXO
transceiver, and GPS-disciplined XO, TCXO and OCXO. It does not repeat the
eight earlier reviews in this directory; it cites them only where a new source
changes one of their numbers.

Review date: 12 December 2026. Reviewer: Fable-5.2 research agent.

How to read this file:

- Evidence classes: [P] peer-reviewed journal; [P-conf] conference paper;
  [preprint]; [S] standard or standards-body report or contribution; [M]
  manufacturer document; [M-pat] patent; [C] community measurement; [A]
  anecdote.
- Quantity types follow the class in the same brackets: rate; excursion (with
  its window); tempco; time constant; Allan-type deviation; step. An
  assumption or a requirement is labelled as such; it is not a measurement.
- "plot" marks a value read off a published figure by eye. Treat it as
  ±20 to 30 %.
- [derived] marks every conversion or calculation made here. The arithmetic is
  shown inline and reproduced by
  `_appraisal/oscillator/Fable-5.2/literature-checks/recent_literature_rate_conversions.py`
  (output beside it in `recent_literature_rate_conversions.out.txt`, run with
  `python3 -I`). Slope-times-ramp values assume the crystal follows the stated
  temperature with no lag and no dynamic term.
- An Allan-type deviation or a standard deviation is never used as a maximum
  slew. A mean rate over a window is a lower bound on the peak rate inside it.
- Rates are per device unless marked pairwise. The declared allowances under
  test are pairwise (steady room / indoor HVAC / rapid thermal change, ppb/s):
  free-running crystal 3.3 / 13 / 67; cheap SSB crystal 2.7 / 13 / 27; ±0.5 ppm
  TCXO transceiver 0.33 / 1.0 / 8.3; GPSDO XO 0.0067 / 0.1 / 0.4; GPSDO TCXO
  0.0033 / 0.05 / 0.2; GPSDO OCXO 0.0017 / 0.01 / 0.05. 1 ppb/s is 0.03 Hz/s
  at 30 MHz.
- Access is stated per source: "full text", "abstract only" or "not opened".
  No paywall, login or bot check was bypassed.
- Source statements are paraphrased. Parameter names and formulae are given as
  printed.
- Search limits: roughly 35 to 40 web searches, about 30 OpenAlex queries,
  Crossref and arXiv look-ups, and direct downloads from publisher,
  repository, 3GPP and patent sites. The Semantic Scholar API returned HTTP 429
  and was abandoned. Searching stopped when new queries on chipset tracking
  limits and on field statistics returned only vendor material already seen.
  Absence of a finding here is "not found in this pass", not "does not exist".

## 1. Thermal-transient coefficient, thermal time constant and warm-up dynamics since 2015

### Takeaway

No source dated 2015 or later was found that measures the dynamic (dT/dt)
frequency coefficient of a small fundamental-mode AT crystal (HC-49, SMD 3225,
2520 or 2016). That gap from the earlier round stays open. Recent work does
supply four things the earlier round lacked. First, a measured start-up
self-heating transient for canned 25 MHz XOs: an effective temperature rise of
0.4 °C, a frequency change of −150 to +500 ppb depending on the local slope,
and settling over 100 to 180 s. Second, measured static slopes, activity-dip
incidence and hysteresis for two 16-unit XO lots and thirteen GNSS-module
crystals. Third, a measured hysteresis distribution for ten TCXOs (0.53 to
0.92 ppm). Fourth, MEMS and ovenised-MEMS figures that bound what the
alternative technology does under a ramp (thermal time constants of
milliseconds; no visible change at 8 °C/min).

### Cited Findings

Canned XO lots (Haapala, Liscidini and Halonen 2020; full text read in the
publisher's open copy, figures 5, 6, 8 and 12 and Table I viewed):

- [P][tempco, plot] Thirty-two low-cost AT-cut 25 MHz XOs were characterised
  against a rubidium reference in 2.5 °C steps: units A0 to A15 from one
  manufacturer (±25 ppm over −40 to 85 °C; three from a different lot) and B0
  to B15 from another (±50 ppm). The running text says sixteen XOs from two
  manufacturers while the figures label sixteen per manufacturer. Figure 5(b)
  shows local slopes of about +1.0 to +1.15 ppm/°C at −40 °C, zero near 0 to
  10 °C, about −0.2 to −0.3 ppm/°C from roughly 25 to 40 °C, zero near 55 to
  65 °C, and +0.6 to +0.9 ppm/°C at 85 °C. — [Haapala et al. 2020](https://doi.org/10.1109/TCSI.2020.2973908)
- [P][excursion at start-up, window 0 to about 180 s; plot] After power-on the
  XO frequency settles at a rate set by self-heating. The settled change is
  described by Δf = ΔT × df/dT with a fitted ΔT of 0.4 °C. Figure 12(c) shows
  the start-up change running from about −150 ppb to about +500 ppb for local
  slopes of −0.4 to +1.2 ppm/°C. Figure 12(a) (XO A14) shows settling still
  visible at 100 to 180 s. For the steepest positive slope the residual
  against the settled value reads about −110 ppb at 10 s, −70 ppb at 20 s,
  −40 ppb at 40 s and −20 ppb at 80 s (the axis clips at −200 ppb, so the
  first seconds are off scale). Room-temperature curves start near +80 to
  +100 ppb and read about +40 ppb at 20 s and +20 ppb at 40 s. — [Haapala et al. 2020](https://doi.org/10.1109/TCSI.2020.2973908)
- [P][step, plot] Eight of the sixteen B units show an initial rise and then a
  sudden drop at low temperature; in figure 12(b) (XO B5 at −15, −25 and
  −35 °C) the drop arrives later as the temperature falls, up to almost three
  minutes after start-up. The authors also report that a running XO warms
  neighbouring XOs on the same board. — [Haapala et al. 2020](https://doi.org/10.1109/TCSI.2020.2973908)
- [P][step] Activity dips appear in XOs A12 and B0 (blunt, near 40 °C), B9
  (sharp, near 65 °C) and possibly B11 (very narrow, near 29 °C). The text
  gives the usual frequency pull of a dip as 2 to 20 ppm, citing Walls and
  Gagnepain, while Table I lists activity dips at about 3 ppm. A seventh-order
  polynomial model errs by −610 ppb at the A12 dip against 160 ppb (3σ)
  generally; a look-up table on 5 °C steps gives 24 ppb (3σ) generally and
  −61 ppb at the dip. — [Haapala et al. 2020](https://doi.org/10.1109/TCSI.2020.2973908)
- [P][excursion over 15 °C cycles lasting 40 h; plot] Thermal hysteresis under
  repeated 50 to 65 °C cycles: A units up to about 150 to 170 ppb on the first
  cycle and about 50 ppb of reverse hysteresis later; B units about ±25 ppb.
  Mean forward hysteresis was −23 ppb near 40 h. One reading was off by about
  40 ppb without explanation. Static-model error after a large temperature
  transient stayed below ±100 ppb. The authors call the hysteresis immediate
  and say removing it would need a dynamic model. — [Haapala et al. 2020](https://doi.org/10.1109/TCSI.2020.2973908)
- [P][step; secondary] Micro-jumps are described as typically of order 10 ppb
  with peaks as high as 300 ppb, citing a 1997 frequency-control symposium
  paper (Vittorini) that was not opened here. — [Haapala et al. 2020](https://doi.org/10.1109/TCSI.2020.2973908)
- [P][error budget] Table I lists approximate effects: XO self-heating
  500 ppb; sensor accuracy 500 ppb at 1 ppm/°C; sensor self-heating 100 ppb
  (the sensor warms by 80 m°C over two minutes); temperature gradients
  1 ppm/°C; thermal hysteresis 50 ppb; micro-jumps 10 ppb; ageing 1 ppm per
  year; offset 30 ppm. Ageing specifications quoted are ±5 ppm per year for an
  XO and ±1 ppm per year for a TCXO. — [Haapala et al. 2020](https://doi.org/10.1109/TCSI.2020.2973908)

Thirteen GNSS-module crystals:

- [M][tempco, plot] Figure 1 of a GNSS module migration guide plots clock
  drift against temperature for thirteen crystal-based modules: about −5 to
  +3 ppm at −40 °C, a peak of +11.5 to +17.5 ppm near −5 to 0 °C, a trough of
  −4 to +2 ppm near 60 to 70 °C and 0 to +10 ppm at 85 °C. [derived] The fall
  of 15 to 18 ppm between 0 and 60 °C is −0.25 to −0.30 ppm/°C on average
  (15/60, 18/60); the rise of 15 to 20 ppm between −40 and −10 °C is 0.50 to
  0.67 ppm/°C; the rise of 5 to 8 ppm between 70 and 85 °C is 0.33 to
  0.53 ppm/°C. The guide says all crystals qualified for these modules are
  tested for a smooth drift curve over −40 to +85 °C. — [u-blox UBX-20056846 R02](https://content.u-blox.com/sites/default/files/MAX-TCXO-to-Crystal-MigrationGuide_AppNote_UBX-20056846.pdf)

TCXO hysteresis and thermal lag:

- [P][excursion over a −40 to 80 °C cycle] Ten 10 MHz AT-cut TCXO samples
  showed maximum thermal hysteresis of 752, 638, 529, 916, 594, 677, 821, 703,
  533 and 729 ppb. A history-based compensation reduced this to 131 to
  170 ppb. The paper notes a thermal lag between sensor and crystal when the
  temperature changes too quickly; it does not state the ramp rate used.
  [derived] Mean 689 ppb, sample standard deviation 123 ppb, range 529 to
  916 ppb. — [Wang and Wu 2020](https://www.mdpi.com/1424-8220/20/23/6812) (full text)
- [P, abstract only] A two-direction (heating and cooling) f–T model of the
  quartz resonator was proposed to account for thermal hysteresis. No
  magnitude is given in the abstract. — [Deng et al. 2021](https://doi.org/10.1109/TUFFC.2020.3014887)
- [P-conf, abstract only] A dynamic non-linear (Hammerstein–Wiener) f–T model
  learned while a clock is synchronised was reported to reduce the temperature
  variation of standard quartz oscillators by an order of magnitude, including
  under steep temperature changes. No coefficients are in the abstract. — [Vozár and Kovácsházy 2021](https://doi.org/10.1109/ISPCS49990.2021.9615306)

MEMS and ovenised references:

- [P][time constant; tempco; ramp] An ovenised aluminium-nitride MEMS
  oscillator has a platform thermal time constant of about 13.6 ms and a
  thermal resistance of about 10 °C/mW. Its residual sensitivity is
  −1.2 ppb/°C over the commercial range and about 2.4 ppb/°C in magnitude over
  −40 to 85 °C. A ramp of 32 °C in 4 minutes (40 to 72 °C) produced no
  discernible frequency change. [derived] 32/4 = 8 °C/min (the authors
  describe it as more than 10 °C/min). The comparison table lists a
  commercial miniature OCXO with a 180 s warm-up, ±0.5 to 2 ppb/°C and a
  maximum thermal ramp rate of 1 °C/min. — [Wojciechowski and Olsson 2015](https://www.osti.gov/servlets/purl/1236202) (full text)
- [P-conf][requirement; tempco; excursion] A dual-resonator MEMS oscillator
  paper states the telecom requirement as ±0.1 ppm from −40 to 85 °C, held
  during temperature ramps of 1 °C/s and thermal transients, usually within a
  100 Hz bandwidth, plus an Allan deviation better than 1e-10 at 1 s. The
  uncompensated MEMS resonator varies by up to 1 ppm/K; compensated parts stay
  within ±100 ppb over the range; the hysteresis window is below 30 ppb in a
  1 °C/min ramp, attributed mainly to a temperature offset in the test
  set-up. The temperature sensor resolves 40 µK in a 130 Hz bandwidth. — [Roshan et al., ISSCC 2016](https://www.sitime.com/sites/default/files/gated/DualMEMS-Resonator-TDC.pdf) (full text)
- [M][time constant, vendor statement and simulation] A MEMS vendor's
  technology paper states that quartz TCXOs typically have a compensation
  bandwidth of 5 to 10 Hz, which it says is too slow for rapid temperature
  changes and leads to abrupt frequency jumps under airflow or thermal
  perturbation. Its own two-resonator die has the sensor 100 µm from the
  timing resonator, a sensing bandwidth of hundreds of hertz and 30 µK
  resolution; a finite-element simulation of one-sided convective heating
  gives a 52 mK offset between the two resonators that settles in under
  10 ms. [derived] A first-order loop of 5 to 10 Hz bandwidth has a time
  constant of 1/(2π·5) = 32 ms to 1/(2π·10) = 16 ms. — [SiTime technology paper, September 2018](https://www.sitime.com/sites/default/files/gated/TechPaper-DualMEMS-Temp-Sensing-2018.pdf)
- [M][excursion, window not stated] In a vendor-authored trade article a heat
  gun applied to a ±50 ppb carrier-grade quartz TCXO moved it by up to
  450 ppb, nine times its specification, while the vendor's MEMS part stayed
  well inside 100 ppb. Neither the temperature rate nor the time base is
  given in the text. — [Holbrook, Microwave Journal, 13 April 2017](https://www.microwavejournal.com/articles/28101-mems-oscillators-enable-resilient-outdoor-small-cells)
- [P, abstract only][Allan-type] A model of a single-oven 10 MHz OCXO that
  includes the transient thermal response of the resonator finds that
  flicker-FM behaviour and an Allan deviation of order 1e-13 at 100 s are kept
  only when ambient fluctuation is below 10 mK at 1 to 100 s. This is a
  stability condition, not a rate. — [Xu et al. 2023](https://doi.org/10.1109/TUFFC.2023.3285252)

Other statements:

- [M-pat][tempco, statement] A crystal-compensation patent describes a 32 MHz
  crystal as varying by less than about 5 ppm over 0 to +40 °C and by about
  0.5 ppm/°C outside that range. — [US 10,944,359 B2](https://patents.google.com/patent/US10944359B2/en)
- [M-pat][qualitative] A transmitter patent reports that the oscillator
  frequency was observed to respond to power-amplifier switching above 10 Hz
  and even above 1 kHz, and says the oscillator can be sensitive to
  temperature fluctuations shorter than a millisecond. No magnitude is given. — [US 9,197,254 B2](https://patents.google.com/patent/US9197254B2/en)
- [S][method limit] The March 2021 revision of the crystal-supplier
  contribution to IEC/IEEE 60802 was opened. It repeats the February revision
  already reviewed: f–T slopes measured at a 5 °C/min ramp, ramp rates above
  5 °C/min giving an erratic chamber profile, and no supplier specification of
  frequency change per unit time. It adds no new number. — [McCormick, IEEE 802.1 contribution, March 2021, v02](https://grouper.ieee.org/groups/802/1/files/public/docs2021/60802-McCormick-Osc-Stability-0321-v02.pdf)

### Inferences

- [derived] With ΔT = 0.4 °C, a canned XO at room temperature (slope −0.2 to
  −0.3 ppm/°C) settles by 0.4 × (−0.2 to −0.3) × 1000 = −80 to −120 ppb after
  power-on; at the cold end (slope +1.0 to +1.2 ppm/°C) by +400 to +480 ppb.
  This agrees with the +80 to +100 ppb starting residual of the
  room-temperature curves in figure 12(a).
- [derived, plot] Mean settling rates for the canned XO. Room temperature:
  (90 − 40)/20 = 2.5 ppb/s over the first 20 s, then (40 − 20)/20 = 1 ppb/s.
  Steepest slope: (480 − 110)/10 = 37 ppb/s from the first sample to 10 s (a
  lower bound on the peak), then (110 − 70)/10 = 4 ppb/s, (70 − 40)/20 =
  1.5 ppb/s and (40 − 20)/40 = 0.5 ppb/s.
- [derived, plot] The residuals do not follow one exponential. Apparent time
  constants are 10/ln(110/70) = 22 s between 10 and 20 s, 20/ln(70/40) = 36 s
  between 20 and 40 s and 40/ln(40/20) = 58 s between 40 and 80 s, after a
  first part that removes about three quarters of the change in under 10 s. A
  reasonable reading is a fast path of a few seconds (die and crystal blank
  inside a small package) and a slow path of tens of seconds (board and
  neighbours). This is the first plot-level evidence in these reviews for the
  thermal time scale of a small oscillator package. It sits beside the single
  patent figure of about 25 s recorded earlier, and agrees with it in order of
  magnitude for the slow part.
- The hysteresis figures (50 to 170 ppb over 15 °C for XOs; 0.53 to 0.92 ppm
  over 120 °C for TCXOs) are excursions between heating and cooling branches.
  Part of any such figure measured at a finite ramp is sensor-to-crystal lag,
  as two of the sources say themselves. None separates the two.
- [derived] The telecom ramp of 1 °C/s is 60 °C/min, twelve times the 5 °C/min
  that a crystal supplier's chamber could deliver cleanly. An uncompensated
  crystal with 0.2 to 1.0 ppm/°C would slew at 200 to 1000 ppb/s under it, and
  would cross a ±0.1 ppm band (200 ppb wide) in 0.2 s at 1000 ppb/s. That is
  the same order as the 1 ppm/s and 3 ppm/s limits of the 60802 work recorded
  earlier, which suggests those limits describe a ramp of that class and not
  indoor conditions.
- A 5 to 10 Hz compensation loop is fast compared with any thermal ramp in
  this file. The vendor statement, if right, means a quartz TCXO's dynamic
  error comes from the temperature difference between sensor and crystal, not
  from loop speed. That fits the hysteresis and lag statements above.

### Gaps

- No measurement of the dT/dt coefficient for small fundamental-mode AT
  crystals was found. The classical values (Walls 1991 on 5 MHz fifth-overtone
  units; the Ballato and Vig 1978 and Théobald 1979 papers, still not opened)
  remain the only sources.
- No paper gives frequency error against ramp rate for a canned XO or a quartz
  TCXO with the ramp stated. The heat-gun article gives an excursion without a
  time base.
- The first few seconds of XO start-up are off scale in the only figure found.
- The hysteresis ramp rate in the ten-TCXO study is not stated.
- Three abstracts (Deng et al.; Vozár and Kovácsházy; Xu et al.) point to
  dynamic models whose coefficients could not be read.

## 2. TCXO, DCXO and thermistor-crystal compensation in GNSS and cellular chipsets

### Takeaway

No chipset vendor document reached in this pass states a numeric drift-rate
limit (ppb/s) that a tracking loop tolerates. What the literature offers
instead is of three kinds. Design assumptions: 10 ppb/s idle and 25 ppb/s
while transmitting in the 3GPP cellular-IoT study, and a patent that assumes
1 °C/s on a 0.6 ppm/°C crystal, which is 600 ppb/s. Accuracy targets: ±0.1 ppm
for NB-IoT above 1 GHz and ±0.2 ppm below it. Compensation results: 27 ppb
(3σ) over temperature for a field-calibrated crystal at a slow 7 °C/h ramp,
with self-heating, sensor lag, hysteresis, activity dips and micro-jumps as
the residual error sources. Micro-jumps are put at 10 ppb typical with peaks
to 300 ppb, or 1 to 100 ppb, with a screening limit near 33 ppb.

### Cited Findings

- [P][requirement; rate of test ramp; accuracy] An NB-IoT modem must hold
  ±200 ppb below 1 GHz and ±100 ppb above it. A temperature-compensated PLL
  using an uncompensated XO, a discrete sensor and a look-up table reached
  27 ppb (3σ) over −40 to 85 °C for the B units, evaluated at a ramp of about
  7 °C/h. An emulated field calibration that replayed twelve days of outdoor
  weather at four times speed reached 50 ppb (3σ) as stated in the abstract;
  the body gives 93 ppb (3σ) for the A units, and the figure for the B units
  lost a digit in text extraction. The compensation refreshes every 0.6 s and
  the paper gives the resulting error as refresh time × slope × temperature
  rate. — [Haapala et al. 2020](https://doi.org/10.1109/TCSI.2020.2973908)
- [P][error sources] The same paper ranks what limits compensation: XO
  self-heating (about 500 ppb), sensor accuracy (about 500 ppb at 1 ppm/°C),
  temperature gradients (1 ppm/°C), sensor self-heating (about 100 ppb),
  hysteresis (about 50 ppb) and micro-jumps (about 10 ppb), with activity
  dips as a major residual over a limited temperature range. — [Haapala et al. 2020](https://doi.org/10.1109/TCSI.2020.2973908)
- [S][assumption, rate] The 3GPP cellular-IoT study models device frequency
  error as F_offset(t) = F_est_error + F_drift_inactive × T_inactive +
  F_drift_active × t, with 0.010 ppm/s while idle and 0.025 ppm/s during the
  uplink transmission. Details and tracing are in section 4. — [3GPP TR 45.820 V13.1.0, Annex C](https://www.3gpp.org/ftp/Specs/archive/45_series/45.820/45820-d10.zip)
- [M-pat][assumption, rate] A patent on splitting long NB-IoT uplink
  transmissions assumes the device temperature may change at up to 1 °C/s and
  that a crystal oscillator's error can be up to 0.6 ppm/°C. It concludes the
  error can reach 2 kHz within a 3.3 s message (1000 bits at 300 bit/s),
  against a typical requirement of ±0.1 ppm, and names power-amplifier
  self-heating during long transmissions as a cause. [derived] 0.6 × 1 × 1000
  = 600 ppb/s; × 3.3 s = 1.98 ppm; 2 kHz at 1.98 ppm implies a carrier near
  1.01 GHz. — [US 10,708,875 B2](https://patents.google.com/patent/US10708875B2/en)
- [M-pat][step] An avionics GNSS patent describes isolated
  temperature-induced frequency jumps in quartz oscillators as typically 1 to
  100 ppb, and says temperature-compensated oscillators are pre-screened and
  rejected above a limit such as 10 m/s, which it equates to 33 ppb. A
  companion patent on compensating micro-jump events was opened and gives no
  further magnitude. — [US 9,476,989 B2](https://patents.google.com/patent/US9476989B2/en); [US 8,248,300 B2](https://patents.google.com/patent/US8248300B2/en)
- [M][qualitative guidance] A GNSS module vendor says crystal and TCXO drift
  depends strongly on ambient temperature, that the receiver tracks up to a
  certain rate of frequency change, and that a quick temperature change at the
  crystal can in the worst case lose phase lock. It advises thermal isolation
  and distance from fans and components whose temperature changes quickly. It
  gives no numeric rate. It adds that a crystal-based receiver started at
  −35 °C warms its crystal by self-heating, which increases clock drift during
  acquisition and lengthens time to first fix. — [u-blox UBX-20056846 R02](https://content.u-blox.com/sites/default/files/MAX-TCXO-to-Crystal-MigrationGuide_AppNote_UBX-20056846.pdf)
- [P-conf][requirement] The telecom target quoted by a MEMS oscillator paper
  is ±0.1 ppm held during 1 °C/s ramps (see section 1). — [Roshan et al., ISSCC 2016](https://www.sitime.com/sites/default/files/gated/DualMEMS-Resonator-TDC.pdf)
- [P][Allan-type: standard deviation of the 1 s change in clock drift] In
  open-sky tests the receiver-clock drift noise was 0.38 m/s (Huawei P10),
  0.18 m/s (Samsung S8), 0.14 and 0.19 m/s (a mid-grade u-blox receiver with
  patch and geodetic antennas) and 0.03 m/s (a geodetic receiver, with a
  caveat in the paper). The slow part of the drift was removed with a
  fourth-order polynomial first. The paper names outside temperature,
  warm-up after start and changes in power consumption as causes of the slow
  part but does not quantify them. [derived] Divided by the speed of light:
  1.27, 0.60, 0.47, 0.63 and 0.10 ppb. These are noise deviations at 1 s, not
  slews. — [Lehtola et al. 2019](https://pmc.ncbi.nlm.nih.gov/articles/PMC6651479/) (full text)
- [P-conf][qualitative] A smartphone carrier-phase study names the low-quality
  TCXO behind a phone's GNSS chip, with its low-frequency phase noise, as a
  limit on cycle-slip-free tracking, and notes that coherent integration over
  20 to 40 ms is within the coherence time of some mass-market TCXOs. It
  gives no drift rate. — [Humphreys, Murrian, van Diggelen et al., IEEE/ION PLANS 2016](https://repositories.lib.utexas.edu/bitstream/2152/63206/2/inPhoneCdgnssIonPlans2016.pdf)
- [M-pat][no rate found] Seven further chipset patents were opened and
  searched for ppb, ppm, Hz/s and °C/s figures. None states a drift-rate limit
  or a measured rate: temperature-rate-of-change measurement of a clock ([US 11,520,369 B2](https://patents.google.com/patent/US11520369B2/en));
  correlator aiding for a digitally controlled crystal oscillator under
  temperature variation ([US 12,546,899 B2](https://patents.google.com/patent/US12546899B2/en));
  a TCXO replacement for GPS, which describes a conventional TCXO as about
  ±1 ppm ([US 9,252,780 B2](https://patents.google.com/patent/US9252780B2/en));
  a communication method ([US 12,035,341 B2](https://patents.google.com/patent/US12035341B2/en));
  timing error adjustment in mobile devices ([US 11,762,102 B2](https://patents.google.com/patent/US11762102B2/en));
  and two on background crystal-oscillator calibration ([US 11,800,464 B2](https://patents.google.com/patent/US11800464B2/en),
  [US 10,772,053 B2](https://patents.google.com/patent/US10772053B2/en)).

### Inferences

- [derived] At the 3GPP assumption of 25 ppb/s a ±0.1 ppm budget is used up in
  100/25 = 4 s and a ±0.2 ppm budget in 8 s; at 10 ppb/s in 10 s; at the
  patent's 600 ppb/s in 100/600 = 0.17 s. A compensation loop refreshed every
  0.6 s lags by 0.6 × 25 = 15 ppb at 25 ppb/s.
- The two design assumptions differ by 600/25 = 24 times. They are not in
  conflict: the 3GPP value describes expected drift during a transmission and
  the patent describes a worst case used to motivate a mitigation. Neither
  cites a measurement.
- The receiver-side statements are consistent with each other and with the
  earlier round: what breaks tracking is a fast change or a step, and vendors
  manage it by layout advice and screening, not by publishing a rate limit.

### Gaps

- No public numeric ppb/s limit for a GNSS or cellular tracking loop was
  found. Hardware integration manuals referenced by the migration guide were
  not opened.
- No measured drift of a thermistor-crystal (TSX) or DCXO reference during
  self-heating was found outside the NB-IoT prototype above.
- A 2023 paper on anomalous clock variations in Android GNSS measurements
  (Li, Geng and Chu, GPS Solutions) could not be opened; it may hold measured
  phone clock-drift jumps.
- The micro-jump figures remain secondary (a 1997 paper cited by a 2020 paper)
  or from patents.

## 3. Device-level carrier offset against temperature and time

### Takeaway

Recent device studies give excursions and time scales but almost never a rate.
The rates derived from them span three decades. LoRa modules warming up after
power-on drift by 0.2 to 0.7 ppm over 20 minutes, a mean of 0.2 to 0.6 ppb/s
and about 1.2 to 1.5 ppb/s in the first five minutes. A phone under heavy
processor load moves 2.8 to 2.9 ppm for a 10 °C rise, at least 3.1 ppb/s on
average over the test. A small 2.4 GHz microcontroller board moves 4.1 to
5.7 ppm in its first five minutes, a mean of 14 to 19 ppb/s. Apparent
temperature coefficients are 0.16 to 0.29 ppm/°C, inside the favourable
AT-cut range recorded earlier. Wi-Fi devices can show irregular offset jumps
of several ppm between captures. SDR oscillators show mean offsets from below
0.1 ppm to 12 ppm.

### Cited Findings

- [P-conf][excursion over a 15-minute test; tempco] BLE beacons from a Moto G6
  phone were received on a USRP N210 in 15-minute tests. Under a
  graphics-heavy game the offset moved linearly with temperature, reaching
  7 kHz at 10 °C above baseline on the phone's power-management sensor. An
  idle phone put in a pocket peaked at 2 kHz. The I/Q offset did not follow
  temperature. A field set covered 162 devices. A simulation in the paper
  finds the offset useless for identification after a 25 °C change. The BLE
  offset tolerance is quoted as 150 kHz. [derived] 7 kHz is 2.82 ppm at
  2.480 GHz and 2.91 ppm at 2.402 GHz, 0.28 to 0.29 ppm/°C over 10 °C; spread
  over the 900 s test it is at least 3.1 to 3.2 ppb/s (the rise time is not
  stated, so this is a lower bound); 2 kHz is 0.81 to 0.83 ppm. — [Givehchian et al., IEEE S&P 2022](https://wcsng.ucsd.edu/files/sp22_paper.pdf) (full text)
- [preprint][excursion over 5 minutes, plot; tempco, plot] Twelve ESP32-C3
  boards transmitting BLE were received on USRP B200 and B210 radios in
  20-minute runs. The chip's internal temperature rose from about 30 °C to
  56 °C within the first five minutes and then held. Figure 1(b) shows the
  offset of three devices moving from about −91 or −92 kHz at 30 °C to about
  −101 to −106 kHz near 55 °C, the same at different locations. [derived]
  10 to 14 kHz at 2.44 GHz is 4.1 to 5.7 ppm, or 0.16 to 0.23 ppm/°C against
  the chip sensor; over 300 s it is 33 to 47 Hz/s, 14 to 19 ppb/s on average;
  the chip temperature rose at 26/5 = 5.2 °C/min. — [Albousayri and Hamdaoui, arXiv:2607.25070](https://arxiv.org/abs/2607.25070) (full text)
- [preprint of a P-conf paper][excursion over 20 minutes, plot] Ten LoRa
  shields (five SX1272, five SX126x) at 868.1 MHz, SF7 and 125 kHz were cabled
  to a USRP N210 through a 40 dB attenuator and sent one packet per second for
  about an hour on each of four days. The offset of each device fell during
  the first 20 minutes and then stayed roughly constant, which the authors put
  down to self-heating. Figure 5 shows device offsets between about −4.3 and
  +5.1 kHz; the falls over the first 20 minutes read about 200 to 600 Hz, with
  about 300 to 400 Hz of the largest falls inside the first five minutes. Two
  devices shifted by hundreds of hertz between the first and fourth day.
  [derived] 200 to 600 Hz at 868.1 MHz is 0.23 to 0.69 ppm, a mean of 0.19 to
  0.58 ppb/s over 1200 s; 300 to 400 Hz in 300 s is 1.0 to 1.3 Hz/s, 1.2 to
  1.5 ppb/s; 100 to 900 Hz day to day would be 0.12 to 1.0 ppm. — [Shen et al., arXiv:2101.01668](https://arxiv.org/abs/2101.01668) (full text; the conference version is DOI 10.1109/INFOCOM42981.2021.9488793)
- [preprint][excursion, plot; no time base] Ten commercial Wi-Fi devices at
  5.825 GHz were recorded on a four-channel USRP X310 over a five-month span.
  Figure 8(a) plots the estimated offset against frame index: one device stays
  flat near −2e4 Hz; another shows irregular jumps of about 1e4 to 2e4 Hz
  across a span of roughly 2e4 to 4.5e4 Hz; a third rises by about 1.5e4 Hz.
  The authors attribute the changes mainly to temperature variation during
  operation together with intermittent capture. [derived] At 5.825 GHz,
  1e4 Hz is 1.7 ppm, 2e4 Hz is 3.4 ppm, 1.5e4 Hz is 2.6 ppm and the 2.5e4 Hz
  span is 4.3 ppm. No rate can be derived because the horizontal axis is a
  frame count across separate captures. — [Xie, Peng and Zhang, arXiv:2412.07269](https://arxiv.org/abs/2412.07269) (full text)
- [P-conf][qualitative] Smartphone Wi-Fi offset falls monotonically as
  temperature rises, with phone temperatures of 26 to 33 °C registered; the
  text gives no numeric offsets. — [Gu et al., TeRFF, IEEE SECON 2022](https://cs.seu.edu.cn/_upload/article/files/7c/f5/1549d1f4462490da346bdb6ff5f6/0e27e970-152e-47ab-92de-e0b5a958d59b.pdf) (full text)
- [P-conf][qualitative] Wi-Fi access-point offsets estimated from channel
  state information were consistent across four times of day (fifteen
  readings every six hours for two access points) and a phone's offset was
  followed over a month. The offset unit could not be recovered from the text,
  so no ppm value is taken. — [Hua et al., IEEE INFOCOM 2018](https://www.cs.ucr.edu/~zhiyunq/pub/infocom18_wireless_fingerprinting.pdf) (full text)
- [preprint][qualitative] A Bluetooth fingerprinting study reports offset
  changes with operating conditions but gives no magnitudes. — [Rušiņš et al., arXiv:2402.06250](https://arxiv.org/abs/2402.06250) (full text)
- [P][offset and its standard deviation; not a rate] Seven SDRs were compared
  with a laboratory signal generator at 1358 MHz using their internal
  oscillators. Mean offsets and standard deviations: ADALM-PLUTO 16 757 Hz and
  285.9 Hz; USRP B200mini-i 1437 and 5.5; USRP N210 with WBX 1010 and 179.9;
  NI USRP-2950R 928 and 13.9; bladeRF 2.0 micro xA4 −37.5 and 34.7; USRP N210
  with RFX1200 1180 and 78.6; NI USRP-2930 93 and 96.3. The record length is
  not stated, and the pairing of columns comes from text extraction. The
  paper groups all SDRs without an external reference into one class with a
  stability parameter of 7e-8 (95.06 Hz at 1358 MHz). [derived] Mean offsets
  are 12.3, 1.06, 0.74, 0.68, −0.03, 0.87 and 0.07 ppm; standard deviations
  are 211, 4.1, 132, 10, 26, 58 and 71 ppb; 95.06/1358e6 = 7.0e-8. — [Bednarz, Wojtuń, Kelner et al. 2024](https://www.mdpi.com/1424-8220/24/4/1053) (full text)
- [P][tempco; temperature rate outdoors] For a 32.768 kHz tuning-fork crystal
  (Epson FC-135) the datasheet parabolic coefficient is −0.04 ppm/°C² but the
  measured value is about −0.02 ppm/°C², and the curve does not exactly match
  a parabola. Runs covered a chamber change of 60 °C, 15 h indoors at stable
  temperature and 15 h outdoors in a light plastic case in direct sun (United
  Kingdom, 19 June 2017). Outdoors the node sat above 45 °C with rapid
  variations from minor clouds and wind, then fell by more than 8 °C in five
  minutes to below 40 °C when a larger cloud shaded it. No frequency slew is
  reported directly. [derived] More than 8/5 = 1.6 °C/min. — [Elsts et al. 2018](https://e-archivo.uc3m.es/bitstream/10016/27087/1/temperature_IEEETII_2018_ps.pdf) (full text, repository copy of DOI 10.1109/TII.2017.2778746)
- [C][tempco] A hobbyist test of an SX1262 module with a TCXO at 434.5 MHz
  and 7810 Hz bandwidth found the usable receive window (3800 Hz wide) centred
  300 Hz lower with the transmitter at room temperature than after hours in a
  freezer at −20 °C, quoted as 7.5 Hz/°C. The same page says earlier modules
  with plain crystals were hard to use below 62.5 kHz bandwidth because of
  temperature differences between the two ends. [derived] 300 Hz at 434.5 MHz
  is 0.69 ppm over 40 °C, 17 ppb/°C. — [StuartsProjects, 8 October 2019](https://stuartsprojects.github.io/2019/10/08/sx1262-improved-LoRa-device.html)
- [abstract only] Four further studies confirm the effect without numbers in
  their abstracts: a controlled-temperature study of LoRa offset variability
  ([Sadeq, Awan and Kara 2026](https://doi.org/10.1109/SIU71813.2026.11636612));
  a measurement of fingerprinting models trained at 25 °C failing at 17 and
  35 °C ([Nieves and Wyglinski 2026](https://doi.org/10.1109/TIM.2026.3657510));
  and two smartphone identification methods that adjust for temperature
  ([RF-TESI 2024](https://doi.org/10.1145/3636462); [TEA-RFFI 2024](https://doi.org/10.1016/j.comnet.2023.110115)).

### Inferences

- [derived] If a crystal with 0.2 to 1.0 ppm/°C followed the outdoor cloud
  event at 1.6 °C/min it would slew at 5.3 to 26.7 ppb/s (slope × 1.6 × 1000 /
  60). The tuning fork at 45 °C has a slope of 2 × B × 20 = −0.8 ppm/°C with
  the measured coefficient and −1.6 ppm/°C with the datasheet one, giving
  21 and 43 ppb/s. A TCXO with the 17 ppb/°C found in the community test
  would slew at 0.45 ppb/s.
- The apparent coefficients (0.28 to 0.29 ppm/°C for the phone; 0.16 to
  0.23 ppm/°C for the microcontroller board; −0.25 to −0.30 ppm/°C for the
  GNSS crystals between 0 and 60 °C; −0.2 to −0.3 ppm/°C for the XO lots
  between 25 and 40 °C) agree with each other. The phone and board values use
  a chip sensor, which runs hotter and faster than the crystal, so the true
  crystal coefficient is somewhat larger in magnitude.
- Every warm-up curve seen is fastest at the start. The means quoted over 5,
  15 and 20 minutes understate the first tens of seconds. The canned-XO data
  in section 1 give the scale of that first part: 2.5 ppb/s over 20 s at room
  temperature.
- The Wi-Fi jumps of several ppm are larger than any thermal figure in this
  file for a 10 to 25 °C change. Intermittent capture, channel or synthesiser
  re-tuning, and estimator error are as likely as temperature. They should not
  be read as crystal slew.

### Gaps

- No peer-reviewed time series of drift rate for RTL-SDR, HackRF, LimeSDR or
  PlutoSDR oscillators was found; the SDR paper gives offsets and deviations
  over an unstated record length.
- No study of smartphone GNSS clock drift under a stated thermal load was
  found.
- The LoRa temperature study most likely to hold a chamber-measured
  coefficient (Sadeq, Awan and Kara 2026) was reachable only as an abstract.
- A journal paper on narrowband fingerprinting with an offset-drift model, a
  2026 LoRaWAN thermal-stress paper, a repository paper on clock-parameter
  tracking under temperature variation and a thesis on fingerprinting were
  blocked (section 7d).

## 4. Drift rates assumed or measured in satellite-IoT, NB-IoT and LoRa work

### Takeaway

The widely repeated 22.5 Hz/s figure traces to 3GPP TR 45.820, Annex C,
Table C.1: a simulation assumption of 0.025 ppm/s during uplink transmission
at 900 MHz, with 0.010 ppm/s (9 Hz/s) while idle. The report cites no
measurement for either. The LoRa figures of Doroshkin et al. are a receiver's
tolerance to an externally applied frequency ramp, not oscillator drift, and
they exceed the chip maker's formula by 1.5 to 8.2 times. Orbit Doppler rate
(130 to 270 ppb/s for low orbits) is ten or more times the assumed oscillator
term. The only device-side numbers found for transmit self-heating are patent
figures of about 0.125 to 0.15 ppm in roughly one second.

### Cited Findings

- [S][assumption, rate] Annex C, Table C.1 (link-level simulation assumptions,
  900 MHz band) defines F_offset(t) = F_est_error + (F_drift_inactive ×
  T_inactive) + (F_drift_active × t). A note defines F_drift_inactive
  (0.010 ppm/s) as the drift rate between the end of the last downlink
  reception used for frequency estimation and the start of the uplink
  transmission, and F_drift_active (0.025 ppm/s) as the drift rate during the
  uplink transmission. The sign is random per uplink packet. The root-mean-
  square F_est_error is not to be set below 10 Hz, to leave margin for
  impairments such as TCXO precision. The device's initial frequency error is
  ±20 ppm and its transmit power 23 dBm. Candidate-technology sections restate
  the values as 22.5 Hz/s during transmission and 9 Hz/s otherwise; one
  evaluation table lists a residual frequency error of ±45 Hz and a drift of
  ±22.5 Hz/s at 900 MHz, giving F_offset(t) = ±45 ± 22.5 t; the narrowband-LTE
  candidate draws F_est_error from −50 to 50 Hz with the same 22.5 Hz/s.
  [derived] 0.025 × 900 = 22.5 Hz/s = 25 ppb/s; 0.010 × 900 = 9 Hz/s =
  10 ppb/s; 45 Hz at 900 MHz = 50 ppb; the offset reaches 67.5 Hz (75 ppb)
  after 1 s and 270 Hz (300 ppb) after 10 s. — [3GPP TR 45.820 V13.1.0 (2015-11)](https://www.3gpp.org/ftp/Specs/archive/45_series/45.820/45820-d10.zip) (full text)
- [S][rate; orbit, not oscillator] The later study on NB-IoT and eMTC over
  satellite tabulates the maximum Doppler shift variation for an earth-fixed
  device as 0.000 045 ppm/s for a geostationary satellite, 0.27 ppm/s at
  600 km, 0.13 ppm/s at 1200 km and 0.003 ppm/s for a further scenario, with
  maximum Doppler shifts of 0.93, 24, 21 and 7.5 ppm. A search of the report
  for drift, oscillator, crystal and TCXO found no device oscillator drift
  figure. [derived] 270 and 130 ppb/s; 270/25 = 10.8 times the cellular-IoT
  transmit assumption. — [3GPP TR 36.763 V17.0.0 (2021-06)](https://www.3gpp.org/ftp/Specs/archive/36_series/36.763/36763-h00.zip) (full text)
- [P][rate tolerated by a receiver; excursion] An SX1278 receiver at 434 MHz
  was fed by cable at about −100 dBm from a vector signal generator that
  applied static offsets and linear frequency ramps (coding rate 4/5). Three
  settings were used: SF7 at 125 kHz (255 bytes, 0.55 s), SF11 at 250 kHz
  (255 bytes, 2.5 s) and SF12 at 125 kHz (59 bytes, 2.7 s). Static Doppler
  tolerated was 71, 94.5 and 55 ppm. The largest rate of change at which more
  than 70 % of packets were received was about 150 ppm/s for SF7 with
  low-data-rate optimisation on, 2.1 ppm/s for SF7 with it off, 4.94 ppm/s
  for SF11 and 0.33 ppm/s for SF12. The paper puts the Doppler rate of a
  200 km orbit at about 1 ppm/s, says orbits above 550 km never exceed
  0.33 ppm/s, and quotes 25 ppm and 0.275 ppm/s as limits of a QPSK satellite
  link. [derived] 0.33 ppm/s = 330 ppb/s = 143 Hz/s at 434 MHz, 387 Hz over
  the 2.7 s packet; 4.94 ppm/s = 2144 Hz/s, 5360 Hz over 2.5 s; 150 ppm/s =
  65 100 Hz/s, 35.8 kHz over 0.55 s; 2.1 ppm/s = 911 Hz/s, 501 Hz over
  0.55 s. — [Doroshkin et al. 2019](https://doi.org/10.1109/ACCESS.2019.2919274) (full text, open access; Table 1 viewed)
- [preprint][design envelope] A direct-to-satellite LR-FHSS receiver was
  designed for a Doppler rate up to 400 Hz/s at 940 MHz, a sampling-frequency
  offset up to 80 ppm and a carrier offset up to five sixths of the 488 Hz
  symbol rate; it describes device oscillator precision as usually capped at
  10 ppm. [derived] 400 Hz/s at 940 MHz = 426 ppb/s; 407 Hz = 433 ppb. — [Jung et al., arXiv:2403.14154](https://arxiv.org/abs/2403.14154) (full text)
- [preprint][no device figure] Two further direct-to-satellite papers treat
  Doppler only and give no device oscillator drift. — [Jung et al., arXiv:2305.13779](https://arxiv.org/abs/2305.13779); [Farhat et al., arXiv:2506.20858](https://arxiv.org/abs/2506.20858)
- [M-pat][excursion over about one second, plot] A drift-compensation patent
  shows a 32 MHz clock moving to about −4 Hz within about one second of the
  power amplifier being enabled, states a LoRaWAN preference that drift in the
  first second stay below 40 Hz at 915 MHz, and shows a heater scheme holding
  the clock between about −1.3 and +1 Hz. [derived] 4/32e6 = 125 ppb in about
  1 s, a mean of about 125 ppb/s, 114 Hz at 915 MHz; 40 Hz at 915 MHz =
  43.7 ppb = 1.4 Hz at 32 MHz; −1.3 and +1 Hz = −41 and +31 ppb. — [US 11,239,796 B2](https://patents.google.com/patent/US11239796B2/en)
- [M-pat][excursion over about one second, statement] A second patent from the
  same company says LoRa-type transmissions of about one second at around
  22 dBm, separated by about a hundred seconds, heat the circuit enough for
  the frequency to drift by the order of 0.15 ppm during the transmission. It
  also says the gap between the initial and final frequencies in its example
  curve reaches the order of 1.5 ppm for a temperature change of a few
  degrees; the two statements differ by ten and are reported as printed.
  [derived] 0.15 ppm in about 1 s is about 150 ppb/s. — [US 10,944,359 B2](https://patents.google.com/patent/US10944359B2/en)
- [M-pat][assumption] The NB-IoT splitting patent's 600 ppb/s worst case is in
  section 2. — [US 10,708,875 B2](https://patents.google.com/patent/US10708875B2/en)
- [M][static tolerance only] The chip maker's crystal guidance for LoRa says a
  static offset of about ±25 % of the modulation bandwidth is tolerated at
  10 % packet error, and recommends low-acceleration-sensitivity crystals for
  mobile use because any short-term frequency change can corrupt detection.
  It gives no drift-rate limit and no thermal guidance. Its crystal
  specification table could not be paired reliably from the extracted text,
  so no tolerance value is taken from it. — [Semtech AN1200.14 rev 2, July 2017](https://mouser.com/pdfdocs/an120014-xo-guidance-lora-modulation.pdf) (full text)

### Inferences

- Tracing. The figure 22.5 Hz/s is primary in TR 45.820 Annex C. It is a
  simulation assumption. The report gives no origin for 0.025 ppm/s or
  0.010 ppm/s, so the trail ends there. The transmit value being 2.5 times the
  idle value, and the 23 dBm power class, make amplifier self-heating the
  likely reasoning; this is an inference, not something the report says.
- [derived] Against the chip maker's formula recorded earlier (maximum drift
  over the packet of BW/(3 × 2^SF), sixteen times that with low-data-rate
  optimisation), the measured tolerances are larger: SF12 at 125 kHz 387 Hz
  against 16 × 125 000/(3 × 4096) = 163 Hz (2.4 times); SF11 at 250 kHz
  5360 Hz against 651 Hz (8.2 times); SF7 with optimisation 35.8 kHz against
  5208 Hz (6.9 times); SF7 without it 501 Hz against 326 Hz (1.5 times).
- [derived] For a device talking to a low-orbit satellite the orbit term
  (130 to 426 ppb/s) is 5 to 17 times the assumed oscillator term (25 ppb/s),
  and about the same as or up to 3.4 times the patent self-heating figures
  (125 to 150 ppb/s).
- The two self-heating patents agree with each other (125 and about
  150 ppb/s over the first second) and sit above the 22 to 87 ppb/s read
  earlier from the chip maker's application note for a crystal beside a
  +15 dBm amplifier. Higher power (22 dBm against 15 dBm) is a sufficient
  explanation.

### Gaps

- No source gives a measured oscillator drift rate for an NB-IoT or
  satellite-IoT device during transmission. All transmit-time figures are
  assumptions, patent illustrations or one application note.
- The 3GPP contribution documents behind Table C.1 were not searched.
- The chip maker's note on reference clock selection (AN1200.59) returned only
  a page shell.

## 5. Statistical descriptions of temperature-driven wander in the field

### Takeaway

No distribution, quantile set or spectrum of temperature-driven frequency slew
in field conditions was found in the recent literature. Nothing found
describes an HVAC-cycle bump in the Allan deviation of a free-running crystal
or TCXO. The pieces that exist are a qualitative outdoor temperature record,
standard deviations of SDR and GNSS-receiver clocks over unstated or short
records, one stability condition for an OCXO, and one older Allan-deviation
bump attributed to air conditioning on a synthesiser that is not a crystal
reference.

### Cited Findings

- [P][temperature rate, outdoors] The fifteen-hour outdoor record of section 3
  shows two regimes on one sunny day: rapid small variations from minor
  clouds and wind on a plateau above 45 °C, and one fall of more than 8 °C in
  five minutes when a larger cloud passed. No histogram of rates is given. — [Elsts et al. 2018](https://e-archivo.uc3m.es/bitstream/10016/27087/1/temperature_IEEETII_2018_ps.pdf)
- [P][standard deviation] SDR internal oscillators at 1358 MHz show
  standard deviations of 4.1 to 211 ppb about their mean offsets (section 3);
  the authors assign 7e-8 (70 ppb) to the whole class of SDRs running without
  an external reference. — [Bednarz et al. 2024](https://www.mdpi.com/1424-8220/24/4/1053)
- [P][Allan-type] GNSS receiver clock-drift noise at 1 s is 0.6 to 1.3 ppb
  for two phones and 0.1 to 0.6 ppb for dedicated receivers (section 2). For
  the mid-grade receiver the fast drift component has an oscillating
  autocorrelation fitted by a·exp(−bτ)·cos(ωτ) with a = 10.0, b = 0.0025 and
  ω = 0.2070. — [Lehtola et al. 2019](https://pmc.ncbi.nlm.nih.gov/articles/PMC6651479/)
- [P, abstract only][Allan-type] The OCXO model of section 1 ties an Allan
  deviation of order 1e-13 at 100 s to ambient fluctuation below 10 mK at 1 to
  100 s. — [Xu et al. 2023](https://doi.org/10.1109/TUFFC.2023.3285252)
- [preprint, 2013; Allan-type] In a comparison of cryogenic-sapphire-based
  synthesisers, a hump in the Allan deviation of a 1 GHz output near
  τ = 2 × 10³ s is attributed to the laboratory air-conditioning cycle acting
  on a voltage-controlled oscillator in the synthesiser. This predates the
  window and is not a crystal reference; it is kept only as the one explicit
  air-conditioning signature found. — [Hartnett et al., arXiv:1302.0283](https://arxiv.org/abs/1302.0283)
- [M][Allan-type, not read numerically] The vendor trade article of section 1
  plots Allan deviation of a quartz TCXO and a MEMS oscillator under airflow
  for averaging times of 1 to 1000 s. The values exist only in a figure that
  was not read. — [Holbrook, Microwave Journal 2017](https://www.microwavejournal.com/articles/28101-mems-oscillators-enable-resilient-outdoor-small-cells)
- [P-conf][day-scale stability, qualitative] Access-point offsets were stable
  across the day and LoRa module offsets moved by hundreds of hertz between
  days (section 3). — [Hua et al. 2018](https://www.cs.ucr.edu/~zhiyunq/pub/infocom18_wireless_fingerprinting.pdf); [Shen et al., arXiv:2101.01668](https://arxiv.org/abs/2101.01668)

### Inferences

- The field evidence supports a two-regime description for an exposed device:
  long quiet stretches with small fluctuations and occasional short events of
  order 1 to 2 °C/min. A default allowance sized on the quiet regime will be
  exceeded during events; one sized on events will be loose most of the time.
  The literature does not say how often events occur.
- None of the deviations above can be turned into a maximum slew. They show
  only that 1 s noise on consumer GNSS clocks (about 1 ppb) is the same size
  as one second of slew at the lower declared free-running allowances.

### Gaps

- No measured distribution or quantiles of ppb/s for any oscillator class in
  home, office, vehicle or outdoor conditions.
- No Allan or Hadamard deviation of a free-running XO or TCXO recorded across
  HVAC cycles with the cycle identified.
- No recent data for GPS-disciplined XO, TCXO or OCXO wander under ambient
  temperature change were found in this pass.

## 6. Where recent work contradicts or qualifies older figures

### Takeaway

Seven disagreements or qualifications were found. Two are direct
contradictions between sources (LoRa tolerance to frequency ramps; the
tuning-fork parabolic coefficient). The others qualify earlier figures by
adding spread, conditions or a larger extreme (TCXO hysteresis, micro-jumps,
activity dips, transmit self-heating, short-window warm-up rates).

### Cited Findings

1. LoRa tolerance to a frequency ramp. Doroshkin et al. measured 0.33 ppm/s
   (330 ppb/s, 143 Hz/s at 434 MHz) for SF12 at 125 kHz over a 2.7 s packet
   and 4.94 ppm/s for SF11 at 250 kHz, both above the chip maker's formula by
   2.4 and 8.2 times [derived]. Hofmann et al., recorded in the earlier
   review, found only 2 Hz/s (2.4 ppb/s at 830 MHz) tolerable for the slowest
   setting against a datasheet-derived 4.5 Hz/s (5.4 ppb/s), and said the
   higher figures could not be confirmed. [derived] 330/2.4 = 137 times
   apart. The tests differ in chip, carrier, payload, low-data-rate
   optimisation and pass criterion (more than 70 % of packets received in the
   first), and the first applies an ideal linear ramp from a generator while
   the second reports residual drift of its test oscillators. — [Doroshkin et al. 2019](https://doi.org/10.1109/ACCESS.2019.2919274); [Hofmann et al., arXiv:2101.06016](https://arxiv.org/abs/2101.06016)
2. Tuning-fork parabolic coefficient. Datasheet −0.04 ppm/°C²; measured about
   −0.02 ppm/°C² on the same part, with a shape that is not exactly a
   parabola. The earlier round carried −0.034 ± 0.006 ppm/°C² from another
   study. [derived] At 45 °C the three values give slopes of −1.6, −0.8 and
   −1.36 ppm/°C. — [Elsts et al. 2018](https://e-archivo.uc3m.es/bitstream/10016/27087/1/temperature_IEEETII_2018_ps.pdf)
3. TCXO hysteresis. The earlier round carried "up to 0.6 ppm". Ten 10 MHz
   TCXOs measured 0.53 to 0.92 ppm, mean 0.69 ppm [derived]; seven of the ten
   exceed 0.6 ppm. Uncompensated XOs over a 15 °C cycle show only 50 to
   170 ppb, and a MEMS TCXO below 30 ppb at 1 °C/min. — [Wang and Wu 2020](https://www.mdpi.com/1424-8220/20/23/6812); [Haapala et al. 2020](https://doi.org/10.1109/TCSI.2020.2973908); [Roshan et al. 2016](https://www.sitime.com/sites/default/files/gated/DualMEMS-Resonator-TDC.pdf)
4. Micro-jumps. The earlier round carried about 20 ppb. Recent sources give
   10 ppb typical with peaks to 300 ppb (secondary), and 1 to 100 ppb with a
   screening limit of 33 ppb (patent). — [Haapala et al. 2020](https://doi.org/10.1109/TCSI.2020.2973908); [US 9,476,989 B2](https://patents.google.com/patent/US9476989B2/en)
5. Activity dips. The earlier round carried 0.5 to 2.6 ppm over 1 to 3 °C in a
   40-unit lot. The 32-unit study shows dips in three, possibly four, units
   ([derived] 9 to 13 %), lists them at about 3 ppm, quotes 2 to 20 ppm as the
   usual range from older literature, and records a 0.61 ppm model error at
   one dip. — [Haapala et al. 2020](https://doi.org/10.1109/TCSI.2020.2973908)
6. Transmit self-heating. The cellular-IoT assumption is 25 ppb/s. The
   earlier round read 22 to 87 ppb/s from an application note for a crystal
   beside a +15 dBm amplifier. Two patents give about 125 and 150 ppb/s over
   the first second at about 22 dBm, and a third assumes 600 ppb/s as a worst
   case. [derived] 125/25 = 5 times and 600/25 = 24 times the assumption. — [3GPP TR 45.820](https://www.3gpp.org/ftp/Specs/archive/45_series/45.820/45820-d10.zip); [US 11,239,796 B2](https://patents.google.com/patent/US11239796B2/en); [US 10,944,359 B2](https://patents.google.com/patent/US10944359B2/en); [US 10,708,875 B2](https://patents.google.com/patent/US10708875B2/en)
7. Short-window warm-up rates against long-window clock rates. The earlier
   round carried 0.007 to 0.14 ppb/s for PC and server clocks over 1 to 24 h.
   Device warm-up over minutes gives 0.19 to 0.58 ppb/s (LoRa modules, 20
   minutes), at least 3.1 ppb/s (phone under load, 15 minutes) and 14 to
   19 ppb/s (microcontroller board, 5 minutes), all [derived]. The figures do
   not conflict; they show that the window and the heat source set the rate. — [Shen et al., arXiv:2101.01668](https://arxiv.org/abs/2101.01668); [Givehchian et al. 2022](https://wcsng.ucsd.edu/files/sp22_paper.pdf); [Albousayri and Hamdaoui, arXiv:2607.25070](https://arxiv.org/abs/2607.25070)

### Inferences

- Item 1 is unresolved. For allowance purposes neither number is an
  oscillator property; both describe what one modem tolerates.
- Items 3 to 5 widen the tails of step-like behaviour. A TCXO's
  heating-against-cooling difference near 0.7 ppm and occasional steps of
  tens to hundreds of ppb are not slews, and an allowance expressed only in
  ppb/s does not cover them.
- Item 6 matters only where a crystal shares a small board with a power
  amplifier that keys on and off.
- The static slopes found here (−0.2 to −0.3 ppm/°C near room temperature,
  +0.5 to +1.15 ppm/°C at the cold end, +0.3 to +0.9 ppm/°C at the hot end)
  qualify the earlier single figure of about 0.7 ppm/°C on a commodity lot: a
  value that size belongs to the ends of the range or to a less favourable
  cut angle, not to room temperature on these lots.

### Gaps

- No replication exists that reconciles the two LoRa ramp-tolerance results.
- No recent source re-measures activity-dip incidence on current small SMD
  crystals in quantity.

## 7. Closing synthesis

### (a) Measured or specified rates by oscillator class and condition

Rates are per device in ppb/s. "Moderate", "severe" and "worst case" follow
the three allowance columns (steady room, indoor HVAC, rapid thermal change)
as closely as the evidence allows. Ratio A is the rate divided by the pairwise
allowance of that class and column, with the other end assumed steady; two
ends moving in opposite directions double it.

| Class | Condition | Rate (ppb/s) | Window and basis | Type | Evidence | Ratio A | Source |
|---|---|---|---|---|---|---|---|
| Free-running crystal or XO | Moderate: slow ambient ramp of 7 °C/h | 0.39 to 0.58 near room temperature; 1.9 to 2.2 at the cold end | measured slopes × ramp | rate [derived] | P | 0.18 of 3.3 | [Haapala et al. 2020](https://doi.org/10.1109/TCSI.2020.2973908) |
| Free-running crystal or XO | Moderate: module warm-up after power-on | 0.19 to 0.58 mean over 20 min; 1.2 to 1.5 in the first 5 min | 10 LoRa modules, plot | rate [derived] | preprint | 0.17 of 3.3; 0.12 of 13 | [Shen et al.](https://arxiv.org/abs/2101.01668) |
| Free-running crystal or XO | Moderate: XO power-on at room temperature | 2.5 mean over the first 20 s, then 1 | one 25 MHz XO, plot | rate [derived] | P | 0.19 of 13 | [Haapala et al. 2020](https://doi.org/10.1109/TCSI.2020.2973908) |
| Free-running crystal or XO | Severe: phone under heavy load | at least 3.1 to 3.2 mean over 15 min (2.8 to 2.9 ppm total) | one phone, sensor +10 °C | rate [derived], lower bound | P-conf | 0.05 of 67 | [Givehchian et al. 2022](https://wcsng.ucsd.edu/files/sp22_paper.pdf) |
| Free-running crystal or XO | Severe: small board self-heating at 5.2 °C/min (chip sensor) | 14 to 19 mean over 5 min | three boards, plot | rate [derived] | preprint | 0.29 of 67 | [Albousayri and Hamdaoui](https://arxiv.org/abs/2607.25070) |
| Free-running crystal or XO | Severe: outdoor cloud shading, more than 1.6 °C/min | 5.3 to 8 at 0.2 to 0.3 ppm/°C; 19 to 27 at 0.7 to 1.0 ppm/°C | measured temperature rate × slope | rate [derived] | P | 0.08 to 0.40 of 67 | [Elsts et al. 2018](https://e-archivo.uc3m.es/bitstream/10016/27087/1/temperature_IEEETII_2018_ps.pdf) |
| Free-running crystal or XO | Severe: cellular-IoT simulation model | 10 idle; 25 transmitting | assumption, no measurement cited | rate, assumption | S | 0.15 and 0.37 of 67 | [3GPP TR 45.820](https://www.3gpp.org/ftp/Specs/archive/45_series/45.820/45820-d10.zip) |
| Free-running crystal or XO | Worst case: XO power-on at the cold extreme | at least 37 mean over the first 10 s, then 4 | one 25 MHz XO, plot and fit | rate [derived], lower bound | P | 0.55 of 67 | [Haapala et al. 2020](https://doi.org/10.1109/TCSI.2020.2973908) |
| Free-running crystal or XO | Worst case: crystal beside a keyed power amplifier, about 22 dBm | about 125 and about 150 over the first second | patent figure and statement | rate [derived] | M-pat | 1.9 and 2.2 of 67 | [US 11,239,796 B2](https://patents.google.com/patent/US11239796B2/en); [US 10,944,359 B2](https://patents.google.com/patent/US10944359B2/en) |
| Free-running crystal or XO | Worst case: design assumption, 1 °C/s on 0.6 ppm/°C | 600 | assumption in a patent | rate [derived], assumption | M-pat | 9.0 of 67 | [US 10,708,875 B2](https://patents.google.com/patent/US10708875B2/en) |
| Cheap SSB/CB radio crystal | All conditions | no source specific to this class found in recent literature | physics rows above apply by slope | none | none | 0.30 to 0.99 of 27 for cloud shading at 0.3 to 1.0 ppm/°C [derived] | [Elsts et al. 2018](https://e-archivo.uc3m.es/bitstream/10016/27087/1/temperature_IEEETII_2018_ps.pdf) |
| ±0.5 ppm TCXO | Moderate: 7 °C/h on a 17 ppb/°C part | 0.033 | community tempco × ramp | rate [derived] | C | 0.10 of 0.33 | [StuartsProjects 2019](https://stuartsprojects.github.io/2019/10/08/sx1262-improved-LoRa-device.html) |
| ±0.5 ppm TCXO | Severe: 1 °C/min on 17 to 50 ppb/°C | 0.28 to 0.83 | tempco × ramp; 50 ppb/°C is illustrative | rate [derived] | C | 0.28 to 0.83 of 1.0 | [StuartsProjects 2019](https://stuartsprojects.github.io/2019/10/08/sx1262-improved-LoRa-device.html) |
| ±0.5 ppm TCXO | Worst case: heat gun on a ±50 ppb part | not stated; 450 ppb excursion | vendor article, no time base | excursion | M | not computable | [Holbrook 2017](https://www.microwavejournal.com/articles/28101-mems-oscillators-enable-resilient-outdoor-small-cells) |
| ±0.5 ppm TCXO | Any: heating against cooling branch | not a rate; 0.53 to 0.92 ppm | ten 10 MHz TCXOs, −40 to 80 °C | excursion | P | not applicable | [Wang and Wu 2020](https://www.mdpi.com/1424-8220/20/23/6812) |
| ±0.5 ppm TCXO | Any: micro-jump | not a rate; 10 ppb typical, 300 ppb peak; 1 to 100 ppb | secondary and patent | step | P (secondary), M-pat | not applicable | [Haapala et al. 2020](https://doi.org/10.1109/TCSI.2020.2973908); [US 9,476,989 B2](https://patents.google.com/patent/US9476989B2/en) |
| MEMS oven oscillator (context) | Worst case: 8 °C/min ramp | no discernible change; at most 0.16 to 0.32 from the static coefficient | measured ramp; rate from 1.2 to 2.4 ppb/°C | rate [derived], upper estimate | P | context only | [Wojciechowski and Olsson 2015](https://www.osti.gov/servlets/purl/1236202) |
| Free-running miniature OCXO (context for GPSDO OCXO) | Worst case: 1 °C/min, its stated ramp limit | 0.008 to 0.033 | ±0.5 to 2 ppb/°C × ramp, comparison-table values | rate [derived] | P (quoting a product) | 0.17 to 0.67 of 0.05 | [Wojciechowski and Olsson 2015](https://www.osti.gov/servlets/purl/1236202) |
| GPSDO with XO, TCXO or OCXO | All conditions | no recent measured rate found | none | none | none | none | section 5 gaps |

### (b) What this pass confirms, refines or contradicts

Against the earlier findings:

- Static AT-cut slopes of 0.05 to 0.35 ppm/°C on a favourable cut: confirmed
  near room temperature by three independent data sets (−0.2 to −0.3 ppm/°C on
  32 XOs; −0.25 to −0.30 ppm/°C on 13 GNSS crystals between 0 and 60 °C; 0.16
  to 0.29 ppm/°C apparent on phones and boards).
- About 0.7 ppm/°C measured on a commodity 20 MHz XO lot, and 1 to 2 ppm/°C
  permitted by tolerance: refined. On the lots seen here values of 0.5 to
  1.15 ppm/°C occur only at the ends of the −40 to 85 °C range.
- Tuning forks at −0.034 ppm/°C²: contradicted in part. One part measured
  about −0.02 against a −0.04 datasheet value.
- Ceramic resonators at about 10 ppm/°C: no new evidence.
- Dynamic coefficient (Walls 1991; Vig's printed value): no new evidence. No
  post-2015 measurement on small fundamental-mode crystals was found.
- No measured thermal time constant for a crystal package or oscillator
  module except one patent example of about 25 s: refined. A canned 25 MHz XO
  settles from self-heating over 100 to 180 s with apparent time constants of
  22 to 58 s after a fast first part of under 10 s [derived, plot]. MEMS
  structures are at 13.6 ms (measured) and under 10 ms (simulated).
- Activity dips of 0.5 to 2.6 ppm over 1 to 3 °C in a 40-unit lot: confirmed
  in kind, with an incidence of 9 to 13 % in 32 units and a quoted older range
  of 2 to 20 ppm.
- TCXO micro-jumps of about 20 ppb: refined to 10 ppb typical, 1 to 100 ppb
  usual, 300 ppb peak, 33 ppb screening limit.
- TCXO hysteresis up to 0.6 ppm: contradicted upward. Ten parts measured 0.53
  to 0.92 ppm.
- Transmit self-heating of 22 to 87 ppb/s in the first two seconds beside a
  +15 dBm amplifier, and network limits of about 22 to 35 ppb/s: refined
  upward to about 125 to 150 ppb/s in the first second at about 22 dBm (patent
  figures).
- The 60802 limits of 1 ppm/s and 3 ppm/s and one router crystal at 0.2 ppb/s
  in a laboratory: qualified. A telecom ramp requirement of 1 °C/s explains
  limits of that size; nothing measured in this pass comes within a factor of
  six of 1 ppm/s.
- PC and server clocks at 0.007 to 0.14 ppb/s over 1 to 24 h: confirmed as a
  long-window figure and qualified by warm-up rates of 0.2 to 19 ppb/s over 5
  to 20 minutes.
- The cellular-IoT drift figure quoted from memory in the earlier round:
  resolved. It is 0.025 ppm/s (22.5 Hz/s at 900 MHz) during transmission and
  0.010 ppm/s (9 Hz/s) idle, in TR 45.820 Annex C Table C.1, as an assumption.
- Doroshkin et al. 2019, Haapala et al. 2020 and Elsts et al. 2018, listed as
  not opened earlier: now read in full.

Against the declared pairwise allowances:

- Free-running crystal, steady room, 3.3 ppb/s: supported with margin. A
  7 °C/h ambient ramp gives 0.4 to 0.6 ppb/s and a module warming up gives 0.2
  to 0.6 ppb/s averaged over 20 minutes, each at most about a sixth of the
  allowance (ratio 0.18 and 0.17).
- Free-running crystal, indoor HVAC, 13 ppb/s: neither confirmed nor
  contradicted by measurement; no HVAC-driven slew was found. [derived] One
  end alone reaches it at 2.6 °C/min with 0.3 ppm/°C or 0.78 °C/min with
  1.0 ppm/°C. Power-on settling (2.5 ppb/s) and module warm-up (1.2 to
  1.5 ppb/s) use a tenth to a fifth of it.
- Free-running crystal, rapid thermal change, 67 ppb/s: supported for ambient
  and self-heating cases without a keyed amplifier (3 to 37 ppb/s; the
  cellular assumption of 25 ppb/s). Contradicted for a crystal beside a power
  amplifier in the first second of a transmission (about 125 to 150 ppb/s,
  patent figures) and exceeded ninefold by one worst-case design assumption
  (600 ppb/s). A cold power-on at both ends at once would also exceed it
  (2 × 37 = 74 ppb/s).
- Cheap SSB crystal, 2.7 / 13 / 27 ppb/s: no class-specific evidence. By
  physics, the rapid value is used up by one end at 1.6 °C/min if its slope
  is 1.0 ppm/°C (ratio 0.99) and is at 0.30 with 0.3 ppm/°C. Transmit
  self-heating in such radios was not found in recent literature.
- ±0.5 ppm TCXO, 0.33 / 1.0 / 8.3 ppb/s: not contradicted, but supported only
  by derived values from one community coefficient (0.03 ppb/s at 7 °C/h;
  0.28 ppb/s at 1 °C/min; 0.45 ppb/s at 1.6 °C/min). [derived] A coefficient
  of 50 ppb/°C would use 0.83 of the HVAC value at 1 °C/min. The heat-gun
  excursion of 450 ppb would have to develop over at least 450/8.3 = 54 s to
  stay inside the rapid value. Hysteresis of 0.5 to 0.9 ppm and steps of 10 to
  300 ppb fall outside what a slew allowance describes.
- GPSDO XO, TCXO and OCXO: no new evidence. The only related figure is a
  free-running miniature OCXO at 0.008 to 0.033 ppb/s under a 1 °C/min ramp
  [derived], which is 0.17 to 0.67 of the GPSDO OCXO rapid value before any
  loop action.

### (c) Identifier verification

Each DOI was checked at Crossref, and at the doi.org handle service when
Crossref did not have it. arXiv identifiers were checked at the arXiv API. All
checks were made on 12 December 2026 with a generic client name and no contact
address.

| Identifier | Work as returned by the registry | Status | How it was read |
|---|---|---|---|
| 10.1109/ACCESS.2019.2919274 | Doroshkin, Zadorozhny, Kus et al., "Experimental Study of LoRa Modulation Immunity to Doppler Effect in CubeSat Radio Communications", IEEE Access 7 (2019) 75721-75731 | Crossref: found | full text |
| 10.1109/TCSI.2020.2973908 | Haapala, Liscidini, Halonen, "Temperature Compensation of Crystal References in NB-IoT Modems", IEEE Trans. Circuits and Systems I 67 (2020) 2467-2480 | Crossref: found | full text |
| 10.1109/TII.2017.2778746 | Elsts, Fafoutis, Duquennoy et al., "Temperature-Resilient Time Synchronization for the Internet of Things", IEEE Trans. Industrial Informatics 14 (2018) 2241-2250 | Crossref: found | full text (repository copy) |
| 10.1109/SP46214.2022.9833758 | Givehchian, Bhaskar, Herrera et al., "Evaluating Physical-Layer BLE Location Tracking Attacks on Mobile Devices", IEEE S&P (2022) 1690-1704 | Crossref: found | full text (author copy) |
| 10.1109/SECON55815.2022.9918173 | Gu, Wu, Guo et al., "TeRFF: Temperature-aware Radio Frequency Fingerprinting for Smartphones", IEEE SECON (2022) 127-135 | Crossref: found | full text (author copy) |
| 10.1109/JMEMS.2015.2441045 | Wojciechowski, Olsson, "A Fully Integrated Oven Controlled Microelectromechanical Oscillator, Part II: Characterization and Measurement", J. Microelectromechanical Systems 24 (2015) 1795-1802 | Crossref: found | full text (OSTI copy) |
| 10.1109/TUFFC.2023.3285252 | Xu, Ye, Liao et al., "How Does Ambient Temperature Fluctuation Influence the Short-Term Frequency Stability of OCXO?", IEEE Trans. UFFC 70 (2023) 893-902 | Crossref: found | abstract only |
| 10.3390/s20236812 | Wang, Wu, "A Method to Increase the Frequency Stability of a TCXO by Compensating Thermal Hysteresis", Sensors 20 (2020) 6812 | Crossref: found | full text |
| 10.1109/TUFFC.2020.3014887 | Deng, Wang, Huang et al., "Modified Modeling Method of Quartz Crystal Resonator Frequency–Temperature Characteristic With Considering The ..." (title truncated in the check), IEEE Trans. UFFC 68 (2021) 890-898 | Crossref: found | abstract only |
| 10.3390/s24041053 | Bednarz, Wojtuń, Kelner et al., "Frequency Instability Impact of Low-Cost SDRs on Doppler-Based Localization Accuracy", Sensors 24 (2024) 1053 | Crossref: found | full text |
| 10.3390/s19133018 | Lehtola, Söderholm, Koivisto et al., "Exploring GNSS Crowdsourcing Feasibility: Combinations of Measurements for Modeling Smartphone and Higher End GNSS Receiver Performance", Sensors 19 (2019) 3018 | Crossref: found | full text (PMC copy) |
| 10.1145/3636462 | Gu, Wu, Song et al., "RF-TESI: Radio Frequency Fingerprint-based Smartphone Identification under Temperature Variation", ACM Trans. Sensor Networks 20 (2024) | Crossref: found | abstract only |
| 10.1016/j.comnet.2023.110115 | Gu, Wu, Zhou et al., "TEA-RFFI: Temperature adjusted radio frequency fingerprint-based smartphone identification", Computer Networks 238 (2024) 110115 | Crossref: found | abstract only |
| 10.1109/SIU71813.2026.11636612 | Sadeq, Ali Awan, Kara, "Temperature-Induced Carrier Frequency Offset Variability in LoRa Devices: An Experimental Study", 34th Signal Processing and Communications Applications Conference (2026) | Crossref: found | abstract only |
| 10.1109/TIM.2026.3657510 | Nieves, Wyglinski, "Measurements and Analysis of Ambient Temperature on RF Fingerprinting Machine Learning Models", IEEE Trans. Instrumentation and Measurement 75 (2026) | Crossref: found | abstract only |
| 10.1109/INFOCOM.2016.7524335 | Jin, Xing, Chen et al., "DualSync: Taming clock skew variation for synchronization in low-power wireless networks", IEEE INFOCOM (2016) | Crossref: found | abstract only; no number used |
| 10.1109/INFOCOM.2018.8485917 | Hua, Sun, Shen et al., "Accurate and Efficient Wireless Device Fingerprinting Using Channel State Information", IEEE INFOCOM (2018) 1700-1708 | Crossref: found | full text (author copy) |
| 10.1109/INFOCOM42981.2021.9488793 | Shen, Zhang, Marshall et al., "Radio Frequency Fingerprint Identification for LoRa Using Spectrogram and CNN", IEEE INFOCOM (2021) | Crossref: found | preprint arXiv:2101.01668 read in full |
| 10.1109/ISSCC.2016.7417976 | Roshan, Zaliasl, Joo et al., "Dual-MEMS-resonator temperature-to-digital converter with 40 µK resolution and FOM of 0.12 pJK²", IEEE ISSCC (2016) 200-201 | Crossref: found | full text (vendor-hosted copy) |
| 10.33012/2016.13145 | Reardon, Kumar, Carbin et al., "Lowering the Total Cost of Timing with the Increased Reliability of IC-Based OCXOs", PTTI (2016) 52-59 | Crossref: found | abstract only; no number used |
| 10.1109/ICCC71363.2026.11593396 | Kovácsházy, "Measurement System for SD-TCXO Performance Evaluation for Server Computers", 27th International Carpathian Control Conference (2026) 259-263 | Crossref: found | abstract only; no number used |
| 10.1109/ISPCS49990.2021.9615306 | Vozár, Kovácsházy, "Self-Learning of the Dynamic, Non-linear Model of Frequency-Temperature Characteristic of Oscillators for Improved Clock Synchronization" (registry spelling "Self-Learnning"), IEEE ISPCS (2021) | Crossref: found | abstract only |
| 10.1109/TIFS.2021.3088008 | Zhang, Woods, Sandell et al., "Radio Frequency Fingerprint Identification for Narrowband Systems, Modelling and Classification", IEEE Trans. Information Forensics and Security 16 (2021) 3974-3987 | Crossref: found | not opened (repository copy returned 403) |
| 10.1016/j.adhoc.2026.104413 | Aliyu, Johnson, "Complementary failure modes of SRAM-PUF and RF fingerprinting under compound thermal–distance stress in LoRaWAN ..." (title truncated in the check), Ad Hoc Networks 194, 104413 (volume dated 2027) | Crossref: found | not opened (publisher returned 403) |
| 10.1145/3131473.3131481 | Calvo-Palomino, Ricciato, Giustiniano et al., "LTESS-track", 11th Workshop on Wireless Network Testbeds (2017) 51-58 | Crossref: found | covered by an earlier review; not re-used |
| 10.1109/LES.2009.2028103 | Schmid, Charbiwala, Shea et al., "Temperature Compensated Time Synchronization", IEEE Embedded Systems Letters 1 (2009) 37-41 | Crossref: found | not opened (paywalled) |
| 10.1007/s10291-023-01440-6 | Li, Geng, Chu, "High-precision velocity determination using mass-market Android GNSS measurements in the case of anomalous clock variations", GPS Solutions 27 (2023) | Crossref: found | not opened |
| 10.1109/FREQ.1978.200236 | Ballato, Vig, "Static and Dynamic Frequency-Temperature Behavior of Singly and Doubly Rotated, Oven-Controlled Quartz Resonators", 32nd Annual Symposium on Frequency Control (1978) 180-188 | Crossref: found | not opened (as in the earlier round) |
| 10.1109/58.294096 | guessed for Kosykh and Ionov, IEEE Trans. UFFC 41(3) 370–374 (1994), cited by Haapala et al. | Crossref 404; handle 404: unverified | not used as evidence |
| (none found) | Vittorini, 1997 frequency-control symposium paper on micro-jumps, cited by Haapala et al. | two Crossref title searches found nothing: unverified | not used as evidence; the figure is cited to Haapala et al. as secondary |
| arXiv:2607.25070 | Albousayri, Hamdaoui, "Characterizing and Mitigating the Effects of Device Temperature on RF Fingerprinting Accuracy" (2026) | arXiv API: found | full text |
| arXiv:2101.01668 | Shen, Zhang, Marshall et al., "Radio Frequency Fingerprint Identification for LoRa Using Spectrogram and CNN" (2020) | arXiv API: found | full text |
| arXiv:2412.07269 | Xie, Peng, Zhang, "Towards Robust RF Fingerprint Identification Using Spectral Regrowth and Carrier Frequency Offset" (2024) | arXiv API: found | full text |
| arXiv:2402.06250 | Rušiņš, Nesenbergs, Tiščenko et al., "An experimental study: RF Fingerprinting of Bluetooth devices" (2024) | arXiv API: found | full text |
| arXiv:2403.14154 | Jung, Jeong, Kang et al., "LR-FHSS Transceiver for Direct-to-Satellite IoT Communications: Design, Implementation, and Verification" (2024) | arXiv API: found | full text |
| arXiv:2305.13779 | Jung, Jeong, Kang et al., "Transceiver Design and Performance Analysis for LR-FHSS-based Direct-to-Satellite IoT" (2023) | arXiv API: found | full text |
| arXiv:2506.20858 | Farhat, Pasolini, Paolini et al., "Doppler Estimation and Compensation Techniques in LoRa Direct-to-Satellite Communications" (2025) | arXiv API: found | full text |
| arXiv:1302.0283 | Hartnett, Parker, Ivanov et al., "Comparison of ultra-stable radio frequency signals synthesized from independent secondary microwave frequency standards" (2013) | arXiv API: found | full text |
| arXiv:2101.06016 | Hofmann, Storek, Knopp, "Impact of Phase Noise and Oscillator Stability on Ultra-Narrow-Band-IoT Waveforms for Satellite" (2021) | arXiv API: found | covered by an earlier review; cited for comparison |
| arXiv:2506.09807 | Zhang, Ardizzon, Piana et al., "Physical Layer-Based Device Fingerprinting for Wireless Security: From Theory to Practice" (2025) | arXiv API: found | opened; no drift-rate figure found; not used |

Sources without a DOI (3GPP reports, patents, manufacturer documents, the IEEE
802.1 contribution, the ION PLANS 2016 paper and the community page) are cited
by the URL that was read.

### (d) Not accessed, and what was expected

- Zhang et al. 2021, IEEE Transactions on Information Forensics and Security
  (DOI 10.1109/TIFS.2021.3088008): the repository copy returned HTTP 403.
  Expected: a model and measurements of offset drift for narrowband
  fingerprinting.
- Aliyu and Johnson, Ad Hoc Networks 194, 104413 (DOI
  10.1016/j.adhoc.2026.104413): publisher returned HTTP 403. Expected: LoRaWAN
  device offset under controlled thermal stress.
- "Clock parameter tracking under temperature variations for time
  synchronization in wireless sensor networks" (2025, a university repository
  item): the download returned HTTP 418. Expected: measured clock-skew
  behaviour of sensor nodes under temperature change.
- A university thesis titled "Radio Frequency Fingerprint Identification"
  found by search: the repository returned only a page shell. Expected:
  offset stability measurements.
- Schmid et al. 2009 (DOI 10.1109/LES.2009.2028103): paywalled. Expected:
  measured tuning-fork drift against temperature (pre-2015 baseline).
- Li, Geng and Chu 2023, GPS Solutions (DOI 10.1007/s10291-023-01440-6): no
  open copy or abstract found. Expected: sizes of anomalous clock variations
  and jumps in Android GNSS clocks.
- Abstract only: Xu et al. 2023; Deng et al. 2021; Vozár and Kovácsházy 2021;
  Kovácsházy 2026; Reardon et al. 2016; Sadeq, Awan and Kara 2026; Nieves and
  Wyglinski 2026; RF-TESI 2024; TEA-RFFI 2024; DualSync 2016. Expected from
  the first three: transient thermal coefficients and hysteresis magnitudes;
  from the LoRa and fingerprinting items: offset against temperature in
  numbers.
- Ballato and Vig 1978 and Théobald et al. 1979: still not opened. Expected:
  the classical dynamic coefficients.
- Kosykh and Ionov 1994 and Vittorini 1997, both cited by Haapala et al.: not
  located at Crossref; not used as evidence.
- Semtech AN1200.59 (reference clock selection): the distributor page returned
  only a shell. Expected: drift limits for LoRa reference clocks.
- A 2018 timing-workshop presentation on MEMS and quartz TCXOs under thermal
  transients: HTTP 404. Expected: plotted frequency against time during a
  ramp.
- The video linked from the vendor trade article (quartz TCXO under a heat
  gun) and its Allan-deviation figure: not viewed or read numerically.
- Hardware integration manuals referenced by the GNSS migration guide: not
  opened. Expected: any stated limit on frequency change per unit time.
- 3GPP contribution documents behind TR 45.820 Table C.1: not searched.
- Alternative copies of Haapala et al. and Elsts et al. at three university
  sites were blocked (HTTP 403, 404 or a bot check); both papers were read
  from other open copies.
- The Semantic Scholar API returned HTTP 429 and was not used.

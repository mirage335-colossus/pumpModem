# Measured frequency behaviour of locked GPS-disciplined oscillators, by local-oscillator class

Evidence review written 12 December 2026 for the oscillator-slew work. It tests
the project's declared assumptions against published measurements; it does not
defend them.

Declared assumptions under test (pairwise, both ends GPS-disciplined):

- offset envelope ±0.1 ppb (±1e-10; 3 mHz at 30 MHz) for all three classes;
- rate allowances, steady room / indoor HVAC / rapid thermal change:
  XO 0.0067 / 0.1 / 0.4 ppb/s, TCXO 0.0033 / 0.05 / 0.2 ppb/s,
  OCXO 0.0017 / 0.01 / 0.05 ppb/s.

## How to read this review

**Evidence classes.** [P] peer-reviewed journal; [P-conf] conference
proceedings; [P-thesis] examined doctoral thesis; [preprint]; [S] standard or
regulatory; [M] manufacturer datasheet, manual or plot; [C] community bench
measurement with a stated reference; [A] anecdote, forum post or unmeasured
claim.

**Quantity types.** Every number is tagged as one of: ADEV / ODEV / MDEV
(Allan-type deviation), `y(τ)` sample statistic (1σ, 2σ, peak of τ-averaged
fractional frequency), offset (long-term mean), tempco, rate (ppb/s), time
error, or step. An Allan-type deviation is neither a maximum excursion nor a
slew rate and is never used as one here. Conversions show their arithmetic and
are marked **[derived]**; the arithmetic is reproduced by a stdlib script (see
"Calculations").

**"plot"** means I read the value off a published figure (log axes, roughly
±20-30 %). **"text"** or **"table"** means the source states the number.

**Conditions.** *Moderate*: settled unit, static antenna, laboratory or
air-conditioned room. *Severe*: default short loop on an OCXO, within hours of
power-up, HVAC fault, open window, chamber ramps of about 0.3 °C/min.
*Worst case*: vehicle-mounted, ±20 °C shocks, GPS system anomaly, loss of lock.

**Units.** 1 ppb = 1e-9. 1e-10 = 0.1 ppb.

**Search limitation.** The session's shared web-search budget ran out part-way
through. From that point I fetched only primary URLs I already knew and used
Crossref solely to resolve DOIs printed in documents I had opened. Topics that
remain unsearched are listed under "Not accessed" and in each Gaps subsection.
A follow-up search pass is warranted for those.

**Access notes.** leapsecond.com pages were fetched over plain http (https
refused). Sandenbergh's thesis text was read through the repository's text
bitstream for the item linked. PDF figures were rendered to images and read
by eye.

**On file, not re-derived here.** Lombardi 2008 and 2016, the informal
Rb-referenced Bodnar evaluation (15 s loop, about 2 ppb excursions at 1 s),
NIST pub 936909 (= NIST 3226 below, which I did re-open), N8UR's BG7TBL versus
Bodnar comparison (re-opened for its plots), Bodnar phase-noise figures, and
Sensors 22, 3135. Where I rely on one I say whether I re-opened it.

## Calculations

Theoretical and derived values are reproduced by

- `/home/user/___quick/p/_cur/dataPump/pumpModem/_appraisal/oscillator/Fable-5.2/literature-checks/gpsdo_locked_loop_and_conversions.py`
- `/home/user/___quick/p/_cur/dataPump/pumpModem/_appraisal/oscillator/Fable-5.2/literature-checks/gpsdo_locked_loop_and_conversions.out.txt`

(run with `python3 -I`, standard library only). The loop model there is a
textbook type-2 proportional-integral loop. It is a theoretical calculation
with stated assumptions, not a measurement, and it omits GPS noise shaping,
DAC quantisation and the oscillator's own thermal lag.

---

## 1. Architecture: what dominates at each time scale, and how the loop responds to a temperature ramp or step

### Takeaway

A GPSDO's output is the free-running oscillator below the loop time constant
(TC), GPS timing noise above it, and a hump of extra instability near the TC
where the two meet. The loop's proportional path also injects GPS timing noise
directly into the output frequency, at about 2ζσx/TC per phase comparison, so
1 s frequency scatter scales inversely with TC. That single relation explains
most of the class differences: an OCXO can run TC = 100-1000 s and a rubidium
several thousand seconds, while a TCXO must run 3-15 s and therefore passes
tens of times more GPS noise at 1-10 s. A type-2 loop removes a steady
frequency ramp completely in frequency but leaves a transient of about
0.37-0.46·R/ωn at ramp onset and a standing time error R/ωn². Disturbances
slower than the TC are removed; those faster pass straight through.

### Cited Findings

- **Crossover by class.** [M] SRS gives the optimum loop TC for its three
  timebases as 8 s (TCXO), 250 s (OCXO) and 2000 s (Rb), and shortens the TC
  to as little as 3 s during acquisition
  ([SRS FS740 manual](https://www.thinksrs.com/downloads/pdfs/manuals/FS740m.pdf)).
  [A] Steinmetz gives the same ordering on time-nuts: seconds for a TCXO,
  hundreds of seconds for an OCXO, hours to tens of hours for a Rb
  ([time-nuts 2014](https://www.mail-archive.com/time-nuts@febo.com/msg67438.html)).
  [C] N8UR gives several hundred to two thousand seconds or more for OCXO
  designs ([N8UR 2020](https://hamsci.org/sites/default/files/publications/2020_TAPR_DCC/N8UR_GPS_Evaluation_August2020.pdf)).
  [P-thesis] Lewis calls 1000 s common for high-quality OCXOs, with a
  quick-lock mode starting at 75 s
  ([Lewis 2021](https://open.uct.ac.za/bitstreams/f85275af-e871-4a9e-aa68-5092aedf2672/download)).
  [P] Beasley et al. observed a Rb unit adapting its TC to 3-6e3 s with a
  ZED-F9T receiver and 7-11e3 s with a LEA-6T
  ([Beasley 2023](https://discovery.ucl.ac.uk/id/eprint/10178187/1/Peters_Global%20Navigation%20Satellite%20Systems%20disciplined%20oscillator%20synchronisation%20of%20multistatic%20radar_AOP.pdf)).
- **The hump moves with TC (measured).** [C] One Trimble Thunderbolt (unit
  N03) against a locked HP 58503B through a TSC 5120A in a very stable lab;
  MDEV, plot. Default TC 100 s, damping 1.2: 2e-12 @1 s, 5e-12 @10 s, about
  9e-12 @60-100 s, 3e-12 @1000 s. TC 10 s: 1.3e-11 @1 s, 5e-11 @10 s, peak
  6.5e-11 near 25 s, 3e-11 @100 s. TC 100 s with damping 0.3: peak 2.8e-11
  near 120 s. TC 1000 s: 1.7e-12 @1 s, 2e-12 @10 s, 2.5e-12 @100 s, 3e-12
  @1000 s ([TvB tbolt-tc](http://www.leapsecond.com/pages/tbolt-tc/)). Quantity:
  MDEV; reference is itself a GPSDO, so values near 1000 s include it.
- **1 s scatter scales as 1/TC (measured, pair).** [P] Two Thunderbolt E units
  on one antenna: 1σ of 1 s pair fractional frequency 6.064e-11 at TC 100 s
  and 7.14e-12 at TC 1000 s (36 h each)
  ([Beasley 2023](https://discovery.ucl.ac.uk/id/eprint/10178187/1/Peters_Global%20Navigation%20Satellite%20Systems%20disciplined%20oscillator%20synchronisation%20of%20multistatic%20radar_AOP.pdf)).
  **[derived]** ratio 8.5 for a tenfold TC change; the 2ζσx/TC model predicts
  10 and implies σx ≈ 2.1-2.5 ns per unit (script section 8).
- **Receiver timing noise sets the floor.** [C] u-blox PPS against an HP 5071A
  caesium with a TAPR multi-TICC (about 60 ps), about 6 days: ADEV @1 s about
  1e-8 for single-frequency modules and about 4e-9 for dual-frequency ones and
  the LEA-M8F; sawtooth 17 ns p-p (NEO-M8N), about 7 ns p-p (F9P, F9T)
  ([N8UR 2020](https://hamsci.org/sites/default/files/publications/2020_TAPR_DCC/N8UR_GPS_Evaluation_August2020.pdf)).
  [M] SRS shows raw GPS at about 3e-9 @1 s
  ([SRS FS740 manual](https://www.thinksrs.com/downloads/pdfs/manuals/FS740m.pdf)).
  [P] A ZED-F9T pair had 2.5 times smaller 1σ timing error than a LEA-6T pair
  (2σ 6.82 ns versus 17.36 ns; peak-to-peak 24.95 ns versus 58.07 ns)
  ([Beasley 2023](https://discovery.ucl.ac.uk/id/eprint/10178187/1/Peters_Global%20Navigation%20Satellite%20Systems%20disciplined%20oscillator%20synchronisation%20of%20multistatic%20radar_AOP.pdf)).
- **Peak is several times the worst ADEV.** [A] Walenius's rule of thumb:
  frequency accuracy at a given gate is about ten times the worst ADEV at all
  longer τ; he reports about that factor or slightly less for OCXO and Rb
  GPSDOs he optimised and up to 14 for a DOT050 VCTCXO unit (ADEV 7e-11 over
  1-100 s, maximum 1 s errors 1e-9)
  ([time-nuts 2016-09, msg 100263](https://www.febo.com/pipermail/time-nuts/2016-September/100263.html)).
  [A] Bob (kb8tq) cautions in the same thread that the factor depends on the
  noise process, on room temperature changes and on the loop's response, and
  that a transient reaches the voltage reference, DAC and crystal at different
  times ([msg 100264](https://www.febo.com/pipermail/time-nuts/2016-September/100264.html)),
  and that the effect appears on all GPSDOs, not only the Thunderbolt
  ([msg 100259](https://www.febo.com/pipermail/time-nuts/2016-September/100259.html)).
  **[derived]** ratios from data actually reported: 4.6 to 8.9 for seven
  OCXO/Rb pair datasets, 22.5 for one default-TC Thunderbolt E pair (script
  section 5).
- **Temperature and loop TC trade against each other.** [A] Walenius's worked
  example: TC 1000 s, 2 °C change over 1000 s and 5e-11/°C give 1e-10 that the
  loop does not remove
  ([time-nuts 2016-09, msg 100265](https://www.febo.com/pipermail/time-nuts/2016-September/100265.html)).
  [A] Palmer: in a room without air conditioning a long TC gives large PPS
  swings when a window is opened and temperature moves a few °C; the default
  100 s reduces them drastically
  ([time-nuts 2014](https://mail-archive.com/time-nuts@febo.com/msg67443.html)).
  [A] Van Baak: rate of temperature change, not magnitude, is what matters,
  and the middle time scales are where the trouble is
  ([time-nuts 2009](https://www.febo.com/pipermail/time-nuts/2009-March/036874.html)).
  [P-conf] NIST found that doubling proportional and integral gains halved a
  temperature-driven time excursion
  ([NIST 3230](https://tf.nist.gov/general/pdf/3230.pdf)), and that high gains
  produce oscillation ([NIST 3226](https://tf.nist.gov/general/pdf/3226.pdf)).
- **DAC resolution.** [C] HP Z3801A: 5.2e-13 per EFC unit; the 16-bit DAC LSB
  is 16 units, with the low bits dithered at about 100 Hz to 20-bit resolution
  ([TvB z3801a-efc](http://www.leapsecond.com/pages/z3801a-efc/)); **[derived]**
  LSB = 16 × 5.2e-13 = 8.3e-12. [P-thesis] UCT design: 20-bit DAC; the OCXO
  (OSA 8788) drifts 4e-10 over its 60 °C range and ±2e-10 for a ±5 % supply
  change; enclosure temperature must stay within 0.23 °C to remain inside one
  LSB ([Sandenbergh 2019](https://open.uct.ac.za/items/0fdd8b4f-ec5d-4ab8-8120-443b30894c8c)).
  [A] A hobby VCXO design with a 12-bit DAC has about 40 ppb per LSB
  ([KE0FF 2013](https://ke0ff.github.io/GPSDO_writeup.pdf)).
- **PLL versus FLL.** [C] N8UR suspects a frequency-locked loop in BG7TBL
  units that show a standing offset
  ([N8UR blog](https://blog.febo.com/?p=636)). [A] Walenius's Arduino design
  is explicitly a PLL with TC configurable from 4 to 32000 s and a 16-bit DAC
  ([EEVblog, Lars' GPSDO](https://www.eevblog.com/forum/projects/lars-diy-gpsdo-with-arduino-and-1ns-resolution-tic/)).
  [P] Lombardi 2008 (on file, partly re-read) describes one Rb unit steered so
  loosely that its phase moved 588 ns peak to peak
  ([Lombardi 2008](https://tf.nist.gov/general/pdf/2297.pdf)).

### Inferences

All **[derived]**, theoretical, from the type-2 loop model (script sections 1,
2, 7, 8). Output/disturbance transfer `s²/(s²+2ζωn·s+ωn²)`, TC taken as 1/ωn.

- *Ramp.* An oscillator ramp R = tempco × dT/dt produces a transient peak
  frequency error k·R/ωn with k = 0.368 (ζ = 1) or 0.456 (ζ = 0.707), zero
  steady-state frequency error and a standing time error R/ωn². Closed form
  and numerical integration agree to four digits.
- *Step.* A frequency step appears in full at the output at once; the loop
  then removes it, leaving a peak time error k·Δy/ωn.
- *Sinusoid.* A 25 min HVAC cycle passes about 95 % through a 1000 s loop,
  52 % through 250 s, 15 % through 100 s and 0.4 % through 15 s. A 10 s
  draught passes 99 % through a 15 s loop and 78 % through a 3 s loop.
- *Consequence for OCXO units.* With the 5e-10/°C single-oven tempco NIST
  measured, ±0.25 °C of room cycling leaves about 1.9e-11 at TC 100 s, 6.5e-11
  at 250 s and 1.2e-10 at 1000 s. With the 6.7e-12/°C of the OSA 8788
  specification the residual is below 2e-12 at any TC. Slow-loop values are
  upper-side because the oscillator's thermal mass is ignored. OCXO tempco
  therefore spans nearly two orders of magnitude between units and decides
  whether a long TC is safe.
- *Consequence for short-loop classes.* A fast loop suppresses HVAC wander
  well (a 5e-8/°C VCXO leaves 1.7e-11 at TC 8 s), so what limits TCXO and XO
  units at 1-100 s is injected GPS noise and DAC quantisation, not room
  temperature. Injected noise at ζ = 1 is 2σx/TC: with σx = 2.3 ns (dual-band)
  that is 3.1e-10 RMS at TC 15 s and 5.8e-10 at 8 s; with σx = 5.8 ns
  (single-band) 7.7e-10 and 1.5e-9. Designs that pre-filter do better.
- *TC needed for the declared envelope at 1 s.* Keeping a pair's 1 s peak
  (taken as 7σ) inside 1e-10 needs TC ≥ about 200 s for σx = 1 ns, 455 s for
  2.3 ns and 1150 s for 5.8 ns. No TCXO or XO can free-run that long inside
  1e-10, which is the structural reason those classes miss a 1 s or 10 s
  envelope and meet it only after long averaging.

### Gaps

- No source opened gives a measured closed-loop transfer function or a
  measured step response of a commercial GPSDO; NIST 3230 gives time-error
  traces only.
- Vendor definitions of "time constant" and "damping" are not documented in
  anything I could open (Trimble's manual returned 404). Beasley reports the
  Thunderbolt E default as TC 100 s, damping 1; Van Baak reports 100 s and 1.2
  for the older Thunderbolt.
- Matsakis's PTTI 2020 paper on PID control of clocks, Penrod's 1996 adaptive
  temperature compensation paper and Nicholls & Carleton 2004 were not
  accessed; they are the likely sources for measured or analytic loop
  responses.

---

## 2. NCO-synthesised receiver outputs (u-blox TIMEPULSE, Leo Bodnar, QRP Labs)

### Takeaway

A receiver's high-rate TIMEPULSE is a numerically synthesised output, not a
disciplined oscillator. Measured at 10 MHz it is about 6e-10 to 1e-9 at 1 s
and has a phase-noise floor 30-40 dB above a laboratory generator. The Leo
Bodnar units are a different architecture (TCXO plus a jitter-attenuating
synthesiser steered from the receiver) and measure about 5e-11 at 1 s,
falling roughly as 1/τ to about 1-2e-12 at 1000 s. I found no measurement at
all for the QRP Labs Si5351A-based products.

### Cited Findings

- **u-blox 10 MHz TIMEPULSE.** [C] NEO-M8N, NEO-M8T, NEO-M9N and ZED-F9T at a
  10 MHz timepulse rate against an HP 5065A rubidium with a TimePod 5330A, 2 h
  per run, 1 ms sampling. ADEV, plot: strong ringing below 1 s (about 1e-8
  near 0.1 s, 1e-7 to 1e-6 at 1-10 ms); 6e-10 to 1e-9 @1 s; about 4e-11 (F9T)
  to 2e-10 (M8N, M9N) @10 s; about 1e-11 (F9T) to 1e-10 @100 s; about 1e-12
  (F9T) to 1.5e-11 @1000 s, the last with few samples. Phase-noise floor about
  −105 dBc/Hz at 100 kHz offset, 30-40 dB above a laboratory generator; the
  author judges it probably unusable for RF
  ([N8UR 2020](https://hamsci.org/sites/default/files/publications/2020_TAPR_DCC/N8UR_GPS_Evaluation_August2020.pdf)).
  Lab bench, static antenna; the Rb reference limits values beyond about
  1000 s.
- **Sawtooth.** [C] Same paper, PPS quantity: NEO-M8N 17 ns p-p with about a
  10 s period; NEO-M9N 7 ns plus 14 ns steps about every 9 s; F9P and F9T
  about 7 ns p-p. Time error, measured
  ([N8UR 2020](https://hamsci.org/sites/default/files/publications/2020_TAPR_DCC/N8UR_GPS_Evaluation_August2020.pdf)).
- **Leo Bodnar Mini internals.** [A] A teardown identifies a u-blox M8030-KT
  receiver, a PIC18F24K50 controller, a Si5328C clock multiplier and a TCXO
  ([Klofas 2022](https://klofas.com/blog/2022/adding-bodnar-gpsdo-to-kiwisdr/)).
  No measurements in that post.
- **Leo Bodnar, manufacturer.** [M] One unit against an Efratom FRK-HLN
  rubidium with a Tico2 time-interval counter, 13 h 36 min: ADEV 5.13e-11 @1 s,
  2.03e-11 @10 s, 3.09e-12 @100 s, 8.69e-13 @1000 s, 7.81e-13 @10^4 s
  ([Leo Bodnar ADEV plot](http://www.leobodnar.com/files/LBE-GPS-clock-ADEV.png)).
  The counter's own floor drawn on that plot is about 3e-11 at 1 s falling as
  1/τ, so the 1-10 s values are within a factor of two of the instrument and
  the Rb specification line crosses the data near 1000 s. [M] The LBE-1420
  datasheet claims stability of 1e-12 at 1000 s and an accuracy of
  0.000001 ppm, with no averaging time attached to the accuracy
  ([LBE-1420 datasheet](https://leobodnar.com/files/datasheets/LBE-1420-Datasheet-v1.1.pdf)).
- **Leo Bodnar, independent.** [C] One Bodnar GPSDO against a passive hydrogen
  maser (about 5e-14) with a Microchip 53100A, 5 days, 1 s samples, common
  antenna. ADEV, plot: 4.5e-11 @1 s, 2.5e-11 @10 s, 6e-12 @100 s, 1.8e-12
  @1000 s. Frequency record, plot: mean offset −1.57e-11; 1 s samples fill a
  band of about +2.5e-10 to −2.8e-10 for the whole run
  ([N8UR blog](https://blog.febo.com/?p=636)). I read the lighter band as the
  per-pixel minimum and maximum of the 1 s samples; that is my interpretation
  of the plotting software, not a statement by the author.
- **QRP Labs.** [M] The ProgRock page states only that the Si5351A synthesiser
  can be frequency-disciplined from a receiver's 1 pps; no stability,
  correction step or loop data
  ([QRP Labs ProgRock](https://qrp-labs.com/progrock.html)). Negative result.
- **KiwiSDR GPS aiding.** [C] Standard GPS aiding gave 1 s frequency error at
  10 MHz with mean −0.037 Hz and σ 0.046 Hz; the authors describe it as
  intermittent correction, not frequency lock
  ([Griffiths et al. 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf)).
  **[derived]** mean −3.7e-9, σ 4.6e-9. Quantity: offset and 1σ of 1 s
  readings. [A] Klofas describes the same mechanism and replaced it with a
  Bodnar reference for FST4W reception
  ([Klofas 2022](https://klofas.com/blog/2022/adding-bodnar-gpsdo-to-kiwisdr/)).

### Inferences

- A 1/τ slope from 1 s outward (both Bodnar datasets) is the signature of
  bounded phase noise, not frequency wander: the large 1 s frequency scatter
  corresponds to nanosecond-level phase jitter and averages down quickly.
  **[derived]** For white phase noise the 1 s sample scatter is about 0.8 ×
  ADEV(1 s) ≈ 3.7e-11, so the ±2.5e-10 band is roughly 7σ, heavier-tailed than
  Gaussian.
- A raw TIMEPULSE as a sample clock or LO reference for HF is disqualified by
  phase noise before frequency stability is considered. For a VLF receiver's
  timing its bounded time error (nanoseconds to tens of nanoseconds) is
  harmless: 30 ns is 0.1° at 9 kHz (360 × 9000 Hz × 30e-9 s) **[derived]**.

### Gaps

- **Contradiction, unresolved.** The on-file Rb-referenced Bodnar evaluation
  (not re-opened) reports about 2 ppb excursions at 1 s; N8UR's maser record
  shows about ±0.25-0.28 ppb. Unit, firmware, reference and measurement
  bandwidth differ, and I cannot tell which is representative.
- No pairwise Bodnar-to-Bodnar measurement. The only trace is an [A] forum
  remark of a 180° relative phase shift at 10 MHz over about 50 minutes
  between an LBE-1420 and a Mini
  ([EEVblog](https://eevblog.com/forum/metrology/compare-gpsdo-lbe-1420-vs-mini-vs-ocxo-10mhz));
  **[derived]** 50 ns / 3000 s ≈ 1.7e-11 mean.
- No measurement of QRP Labs, SV1AFN, VE2ZAZ or Shera-type units, nor of
  RSPduo, HackRF or LimeSDR GPS-referenced clocks, was reached.
- Si5351A correction step size and the discipline update interval in QRP Labs
  firmware were not found.

---

## 3. Measured stability of specific units while locked

### Takeaway

Good OCXO units (Z3801A, Z3805A) sit near 1e-12 from 1 s to 1000 s. Ordinary
ones (Thunderbolt at factory settings, Fury, some BG7TBL) rise to about 1e-11
near 100 s. Poor ones reach 2-3e-11 at 100-1000 s or carry a standing offset
near 1e-10. TCXO units sit at 3e-11 to 1e-10 at 1 s and peak at 1-2e-10 near
their loop TC. Unit-to-unit spread inside one model is a factor of 2 to more
than 10.

### Cited Findings

Single units against a better reference; ADEV unless stated; static antenna,
laboratory.

- [C] **Thunderbolt, factory settings**, one unit, about 750,000 s against an
  active hydrogen maser (TSC 5110A). ADEV, plot: about 2.5e-12 @1 s, 7e-12
  @10 s, 1.05e-11 @60-100 s, 3e-12 @1000 s, 3.5e-13 @10^4 s. `y(τ)` sample
  statistics, text: frequency almost always inside ±1e-10 at every averaging
  time including 1 s and 10 s; 100 s averages almost always inside ±4e-11;
  1000 s averages usually inside ±5e-12; phase always within ±10 ns of the
  mean; a 24 h periodicity. Plot: 1 s data mostly ±4e-11 with spikes clipped
  at the ±1e-10 plot limit; 10 s averages mostly ±3e-11 with spikes to about
  ±9e-11 ([TvB tbolt-8d](http://www.leapsecond.com/pages/tbolt-8d/)).
- [C] **Four GPSDOs locked**, one unit each, plot: Thunderbolt 1.1e-12 @1 s,
  4.5e-12 @10 s, 6.5e-12 @40-100 s, 1.6e-12 @1000 s; Fury 1.2e-12, 4e-12,
  3.8e-12, 2.5e-12; simple Miller (G3RUH) design 5.5e-13, 2e-12, 3.5e-12,
  1.1e-12; Z3801A 8e-13, 3.8e-13, 7e-13, 1.2e-12. At 0.1 s: Z3801A 1.1e-11,
  the others about 3.3e-12
  ([TvB gpsdo](http://www.leapsecond.com/pages/gpsdo/)).
- [C] **Jackson Labs Fury** (M12+, SC-cut OCXO), one unit: ADEV just under
  2e-12 @1 s, about 1e-11 @100 s, 3e-13 @10^4 s. Time wander approaching 4 ns
  over 10 minutes; mid-term frequency wander just under 1e-10 over that span;
  1, 10 and 100 s averages well under ±1e-10 but well above ±1e-11; one phase
  spike possibly due to a brief change of lab airflow
  ([TvB fury](http://www.leapsecond.com/pages/fury/)).
- [C] **Z3801A oscillator spread.** Thirteen free-running Z3801A oscillators
  range from 3e-13 to 8e-12 at 100 s, a factor above 20. The HP 58503A
  specification is 5e-12 at 1 s and 10 s, 5e-11 at 100 s and 1000 s
  ([TvB z3801a-osc](http://www.leapsecond.com/pages/z3801a-osc/)).
- [P-conf] **Four commercial units against UTC(NIST)**, same antenna, two
  60-day runs, dual-mixer system about 1e-13 @1 s. ADEV, table: A (OCXO)
  1.21e-12 @1 s, 1.13e-12 @10 s, 3.13e-12 @100 s, 1.56e-12 @1 h; B (OCXO)
  3.61e-12, 6.57e-12, 1.40e-11, 4.62e-12; C (Rb) 5.92e-12, 1.69e-12, 8.52e-13,
  6.75e-12; D (Rb) 7.02e-12, 2.62e-12, 1.15e-12, 2.83e-13. Nearly all
  one-minute readings within ±50 ns of UTC(NIST)
  ([Lombardi, Novick, Zhang 2005](https://tf.nist.gov/general/pdf/2086.pdf)).
- [C] **BG7TBL, Bodnar, Z3805A against a passive maser**, Microchip 53100A,
  5 days, 1 s samples. ADEV: Z3805A 9.47e-13 @1 s, 6.54e-13 @10 s, 7.23e-13
  @100 s, 1.29e-12 @1000 s (table). BG7TBL unit "K1MU" 3.39e-12, 7.32e-12,
  1.06e-11, 4.98e-12, 1.28e-12 @10^4 s (table). BG7TBL units "W7WS" and
  "K7KMQ", plot: about 4-6e-12 @1 s, 9.5e-12 @10 s, 2e-11 @100 s, 2.9e-11 near
  700-1000 s, 1.3e-11 @10^4 s. Offsets: BG7TBL W7WS −9.53e-11 over the run;
  its end-of-run averages are −1.08e-10 (1 s) to −7.45e-11 (1000 s) and
  −8.94e-11 (10^4 s); per-pixel trace between about −2.3e-10 and +0.5e-10.
  Bodnar −1.57e-11. Z3805A +1.45e-14. A BG7TBL built 2020-01-10 showed about
  4e-13 ([N8UR blog](https://blog.febo.com/?p=636)).
- [A/C] **BG7TBL on forums.** An older unit showed about 2 mHz offset at
  10 MHz, checked against a Samsung GPSDO with a TinyPFA. A newer unit against
  an HP 58540A on the same antenna, 11-digit counter, 10 s gate, 24 h: readings
  ±0-4 mHz for several hours after start, later ±0-3 mHz, finally alternating
  between 10000000.000 and 9999999.999 Hz, low more often than high
  ([EEVblog BG7TBL](https://www.eevblog.com/forum/testgear/bg7tbl-gpsdo-master-reference/msg5323529/)).
  **[derived]** 2 mHz = 2e-10; the counter's 1 mHz resolution is 1e-10, so the
  settled result only bounds the offset at about 1e-10.
- [M] **SRS FS740 typical locked ADEV**, plot. TCXO: about 1e-10 @0.01 s, 3e-11
  @0.3-1 s, 1e-10 @20-30 s, 5e-11 @100 s, 5e-12 @1000 s. OCXO: about 2e-12
  @1 s, 1.5e-12 @3-10 s, 3e-12 @100 s, 4e-12 @500 s. Rb: about 1.5e-11 @2 s,
  1e-12 @100-1000 s. Temperature stability 20-30 °C: TCXO < 2e-6, OCXO < 1e-9,
  Rb < 1e-10 (free-running timebase specification)
  ([SRS FS740 manual](https://www.thinksrs.com/downloads/pdfs/manuals/FS740m.pdf)).
- [C] **u-blox LEA-M8F** (disciplined 30.72 MHz VCTCXO), one module against an
  HP 5071A with a TimePod 5330A, 12 h, 0.1 s samples. ADEV, plot: about 4e-11
  @0.1 s, 1e-10 @1 s, peak 2e-10 near 10-12 s, 7e-11 @30 s, 2.5e-11 @100 s,
  3e-12 @1000 s, 3e-13 @10^4 s. Frequency record: the output dithers about
  ±3e-10 over periods of 10-40 s, so at any instant it is about 0.3 ppb high
  or low; numerous spikes near 6e-10 (text), reaching about 8e-10 on the plot
  ([N8UR 2020](https://hamsci.org/sites/default/files/publications/2020_TAPR_DCC/N8UR_GPS_Evaluation_August2020.pdf)).
- [A] **DOT050 VCTCXO GPSDO** (Walenius, one unit): ADEV 7e-11 over 1-100 s,
  maximum frequency error 1e-9 at 1 s gate
  ([time-nuts 2016-09, msg 100263](https://www.febo.com/pipermail/time-nuts/2016-September/100263.html)).
- [M] **Ettus internal GPSDO**: 1e-11 ADEV stated for averaging beyond 24 h
  only; 1 pps RMS jitter below 50 ns; holdover below 11 µs in 3 h
  ([Ettus manual](https://files.ettus.com/manual/page_gpsdo.html)). Nothing
  for 1-1000 s.
- [A] **Unit spread.** Said (Jackson Labs): more than tenfold unit variation;
  Thunderbolts two to three times worse ADEV than the best Z380x; one model
  with jumping crystals
  ([time-nuts 2012](https://www.febo.com/pipermail/time-nuts/2012-September/070590.html)).
  [C] Two Z3801A units by N8UR differ twofold in peak-to-peak phase noise
  ([febo Z3801A stability](https://febo.com/time-freq/gps/z3801a/stability/index.html)).
  [P-conf] NIST: units from one manufacturer are not identical
  ([NIST 3226](https://tf.nist.gov/general/pdf/3226.pdf)).

### Inferences

- The Thunderbolt at factory settings is the best-documented "ordinary" OCXO
  unit. Its own author's summary puts single-unit 1 s and 10 s frequency at the
  ±1e-10 boundary, not comfortably inside it.
- **[derived]** RMS change between adjacent τ-averages is √2 × ADEV(τ) by
  definition; divided by τ it is an RMS rate at that resolution, not a peak
  slew. At 1 s resolution: Z3805A 1.3e-3 ppb/s, Thunderbolt 3.5e-3, BG7TBL
  7e-3, FS740 TCXO 0.042, Bodnar 0.064, Walenius VCTCXO 0.099, LEA-M8F 0.14.
  At 10 s resolution: Z3805A 9e-5, Thunderbolt 1e-3, Bodnar 3.5e-3, Walenius
  9.9e-3, LEA-M8F 0.028 (script section 4).

### Gaps

- Few data below 1 s: only the 0.1 s points above and the FS740 TCXO plot.
- No independent ADEV for the LBE-1420, for any QRP Labs product, or for any
  plain-XO GPSDO.
- Manufacturer documents for the Thunderbolt E, LEA-M8F and Jackson Labs
  units returned 404 and were not read.
- HamSCI material claims a Bodnar-referenced receiver approaches 1e-12, and a
  SARA 2021 paper claims better than 0.001 Hz (1e-10 at 10 MHz)
  ([Romanek 2021](https://hamsci.org/sites/default/files/publications/2021_SARA/SARA%202021%20Romanek%20Final%20Paper.pdf));
  neither is measured and they differ a hundredfold. The Grape 1 paper uses a
  Bodnar Mini and contains no GPSDO characterisation at all
  ([Gibbons et al. 2022](https://par.nsf.gov/servlets/purl/10395580)).

---

## 4. Temperature while locked, and warm-up

### Takeaway

For OCXO units in a laboratory, ordinary HVAC cycling of about 0.5 °C
peak-to-peak moves a factory-set Thunderbolt by about ±2e-11 and about ±5 ns.
An HVAC fault of 1.3 °C per hour moved it about 20 ns. A chamber ramp of
0.3 °C per minute moved one commercial OCXO clock 160 ns, a mean frequency
error near 5e-11 for most of an hour, while several other models showed
nothing visible. Thermally driven rates of change in all these cases are 1e-5
to 1e-4 ppb/s, far below the declared OCXO allowances. I found no locked
temperature test of any TCXO or XO GPSDO. Units need hours, not minutes, to
reach their settled behaviour.

### Cited Findings

- [C] **Thunderbolt during an air-conditioning fault and normal cycling.** One
  GPS-locked unit, phase against a laboratory caesium, external air sensor.
  Plot: air 22.2 → 24.0 °C over about 2.5 h, fastest about 1.3 °C/h; phase
  +1 → −11.5 ns then → +9 ns within about 40 minutes of the fastest rise;
  later cycling of 0.4-0.6 °C p-p with about a 25 min period accompanied by
  phase oscillation of 8-10 ns p-p; a second event (air +0.6 °C then −1.5 °C)
  moved phase +12 → −12 ns over about 1.5 h
  ([TvB tbolt-temp](http://www.leapsecond.com/pages/tbolt-temp/)).
  **[derived]** fault segments: −12.5 ns / 1800 s ≈ −7e-12, then +16.5 ns /
  900 s ≈ +1.8e-11 (whole recovery 20.5 ns / 2160 s ≈ 9.5e-12); change of
  about 2.5e-11 over about 1350 s ≈ 2e-5 ppb/s. Cycling: x = 4.5 ns·sin(ωt),
  ω = 2π/1500 s, so frequency amplitude Aω = 1.9e-11 and rate amplitude Aω² =
  7.9e-14/s = 7.9e-5 ppb/s (script section 3). The relation to temperature is
  not linear; the loop responds to rate of change.
- [P-conf] **Locked OCXO clock in a chamber against UTC(NIST).** 22.3 → 33.7 °C
  over 40 min, then to 6 °C over 80 min, then back over 40 min: time offset
  about −5 → −59 → +105 ns, turning points lagging about 15 min. Steps of 2 °C
  with 4 h dwells: brief shifts that return to the set point. A 29.7 → 22.3 °C
  transition: about a 110 ns step needing about 2 h to remove. Doubling the
  loop gains halved the excursion. Several models tested showed no noticeable
  variation; one model showed these large excursions
  ([NIST 3230](https://tf.nist.gov/general/pdf/3230.pdf)).
  **[derived]** mean frequency −54 ns / 2400 s = −2.3e-11 on the first ramp and
  164 ns / 3240 s = +5.1e-11 across the swing; change of about 7.4e-11 over
  about 1800 s ≈ 4e-5 ppb/s; 110 ns over 7200 s = 1.5e-11 mean during recovery.
  Peak instantaneous frequency is not reported.
- [P-conf] **Holdover tempco of the same family of units.** Plot of frequency
  against chamber temperature, 7-45 °C: DUT1 about +3 → −13 ns/s, DUT2 about
  +4 → −19.5 ns/s, a double-oven unit near zero. Changes of ±20 °C produced
  phase jumps in multiples of 100 ns (or 25 ns) plus residual jumps near
  20 ns. Shocks of 3 °C were steered out over several hours at factory gains
  ([NIST 3226](https://tf.nist.gov/general/pdf/3226.pdf)).
  **[derived]** tempco −4.2e-10/°C and −6.2e-10/°C. Tempco measured in
  holdover; step values are time steps while locked.
- [P] **Lombardi 2016** (on file, passage re-read): sudden or gradual indoor
  temperature changes can shift or step a disciplined clock's 1 pps by several
  nanoseconds, most of all with an uncompensated quartz oscillator, usually
  reversing when temperature returns; antenna cable is typically well under
  1 ps per °C per metre and an antenna of order 10 ps/°C; total delay variation of
  receiver, antenna and cable typically 2-5 ns
  ([Lombardi 2016](https://tf.nist.gov/general/pdf/2871.pdf)).
- [A] **Thunderbolt oscillator tempco is bimodal**: one group about a hundred
  times worse with reversed sign
  ([time-nuts 2012-12](https://www.febo.com/pipermail/time-nuts/2012-December/072827.html)).
  The Thunderbolt learns tempco for holdover only, and a later variant's DAC
  and reference have a substantial tempco of their own
  ([time-nuts 2019-12](https://febo.com/pipermail/time-nuts_lists.febo.com/2019-December/098552.html)).
- [A] **Good and bad days.** Thunderbolt phase 2-3 ns RMS on a good day and
  5-6 ns on a bad one with a 500 s filter
  ([time-nuts 2011](https://mail-archive.com/time-nuts@febo.com/msg41166.html)).
- [A] **Hobby VCXO unit, free-running behaviour.** HVAC cycled the oscillator
  about ±0.3 °C with about a 25 min period; frequency moved about 150 ppb over
  about 3 °C; thermal lag 30-60 s
  ([KE0FF 2013](https://ke0ff.github.io/GPSDO_writeup.pdf)). **[derived]**
  about 50 ppb/°C, ±15 ppb, peak rate 15 ppb × 2π/1500 s = 0.063 ppb/s
  unlocked.
- **Warm-up and settling.** [P-conf] Thunderbolt E at TC 1000 s needs about
  3.5 h to reach optimal lock; units were settled at least two days before
  measurement
  ([Beasley & Ritchie 2022](https://discovery.ucl.ac.uk/10160187/1/Multistatic%20Radar%20Synchronisation%20Using%20COTS%20GPS%20Disciplined%20Oscillators.pdf)).
  [P] Field nodes powered within an hour showed 33 ns time error and a
  frequency excursion peaking at 3.07e-11 at 640 s, more than three times the
  laboratory 2σ; the authors state that long-TC units can take several hours
  ([Beasley 2023](https://discovery.ucl.ac.uk/id/eprint/10178187/1/Peters_Global%20Navigation%20Satellite%20Systems%20disciplined%20oscillator%20synchronisation%20of%20multistatic%20radar_AOP.pdf)).
  [C] A Z3801A returning from long holdover corrects over minutes, overshoots,
  takes about half an hour to settle and shows visible frequency steps
  ([TvB z3801a-efc](http://www.leapsecond.com/pages/z3801a-efc/)). [A/C] A
  BG7TBL read ±0-4 mHz (up to 4e-10, 10 s gate) for hours after start
  ([EEVblog BG7TBL](https://www.eevblog.com/forum/testgear/bg7tbl-gpsdo-master-reference/msg5323529/)).
  [preprint] A vehicle test warmed units 14 h plus 2 h before measuring
  ([Engelhardt et al. 2026](https://arxiv.org/abs/2604.24060)). [C] Free-run
  drift of good OCXOs is 5e-11 to 1e-9 per day
  ([TvB tbolt-tc](http://www.leapsecond.com/pages/tbolt-tc/)).

### Inferences

- **[derived]** If the Thunderbolt in the HVAC record ran its default 100 s
  loop, the 1.9e-11 amplitude implies a free-running amplitude of 1.9e-11 /
  0.149 = 1.3e-10 for about ±0.25 °C of air, an effective 5e-10/°C, in line
  with the NIST single-oven figures. Assumption-heavy (loop setting not stated
  on that page; air, not crystal, temperature).
- **[derived]** The NIST chamber excursions are consistent with a loop of
  1/ωn ≈ 140-240 s if read as the type-2 standing error R/ωn². That reading
  predicts onset transients of 1.5-2.2e-10, several times the measured mean
  of 5e-11, so the unit's thermal lag evidently smooths the ramp; the model
  figure is an upper-side value, not an observation.
- Fast airflow disturbances (seconds to tens of seconds) pass through any loop
  slower than themselves. For OCXO units the oven and case attenuate them; for
  a TCXO with a 3-15 s loop a draught on the crystal can produce a transient
  of order tempco × dT/dt × TC. With an assumed 1e-7/°C local slope and
  1 °C/min that is 2e-9 to 9e-9; no measurement confirms or refutes it.

### Gaps

- **No locked temperature test of a TCXO or XO GPSDO was found.** The TCXO and
  XO thermal conclusions above are model-based.
- No measurement of direct sunlight, humidity, supply-voltage or
  antenna-cable temperature effects on a locked unit's frequency beyond the
  Lombardi 2016 delay figures.
- NIST does not identify the model that misbehaved nor report its 10 MHz
  frequency during the ramps.
- Nothing found on warm-up frequency trajectories of TCXO units while locked.

---

## 5. Steps and anomalies

### Takeaway

Locked units show four kinds of non-thermal discontinuity: continuous
two-level dither in coarse-DAC designs (0.6 ppb steps every 10-40 s in the
LEA-M8F), occasional isolated frequency spikes and nanosecond time
excursions, time steps in multiples of the receiver's clock period after
large temperature shocks, and system-level events that step time by
microseconds and can unlock a unit for hours to days.

### Cited Findings

- [C] **LEA-M8F two-level dither.** Plot of a 205 s window: frequency
  alternates between about +2.5e-10 and −3.5e-10 with near-vertical
  transitions, about eight full cycles; spikes to 6e-10 (text) and about 8e-10
  (plot); occasional PPS excursions of about 8 ns
  ([N8UR 2020](https://hamsci.org/sites/default/files/publications/2020_TAPR_DCC/N8UR_GPS_Evaluation_August2020.pdf)).
  **[derived]** step 6.0e-10 (0.60 ppb), dwell about 13 s; the transition
  time is not resolved, so the rate is at least 0.3 ppb/s if it takes 2 s and
  0.6 ppb/s if 1 s. At 30 MHz the two levels are 18 mHz apart and each dwell
  advances the carrier about 42° relative to the mean.
- [C] **Z3801A.** DAC LSB 8.3e-12 **[derived]**, dithered to about 5e-13;
  visible frequency steps during recovery from holdover
  ([TvB z3801a-efc](http://www.leapsecond.com/pages/z3801a-efc/)).
- [P-conf] **Outliers against UTC(NIST)** over 60-day runs: one Rb unit had
  three unexplained phase excursions above 140 ns; one OCXO unit had outliers
  near 150 ns and above 250 ns; another Rb unit an outlier above 200 ns and
  more than 1 µs p-p of 10 MHz phase variation. A self-survey altitude error
  of up to 23.2 m gave a −57.6 ns mean offset (a constant time offset with no
  frequency effect)
  ([Lombardi, Novick, Zhang 2005](https://tf.nist.gov/general/pdf/2086.pdf)).
- [P-conf] **Temperature shocks**: time jumps in multiples of 100 ns or 25 ns
  plus about 20 ns residual
  ([NIST 3226](https://tf.nist.gov/general/pdf/3226.pdf)).
- [P] **Default-TC Thunderbolt E pair**: maximum 1 s pair frequency 1.364e-9
  in 36 h against a 1σ of 6.064e-11, a ratio of 22.5 **[derived]**, so at
  least one isolated event far outside the noise distribution
  ([Beasley 2023](https://discovery.ucl.ac.uk/id/eprint/10178187/1/Peters_Global%20Navigation%20Satellite%20Systems%20disciplined%20oscillator%20synchronisation%20of%20multistatic%20radar_AOP.pdf)).
  The paper does not explain it.
- [P-conf; venue not printed on the pages I read] **January 2016 UTC-offset
  anomaly.** Erroneous UTC parameters from
  15 satellites put many GPS clocks about −13 µs in error. Of about 80
  monitored clocks with usable data, about 11 % came through with no 13 µs
  step. Some NIST common-view disciplined devices lost lock and a few needed
  nearly a day to relock; a few GPSDOs at Boulder lost lock, at least one
  taking several days
  ([Yao et al., NIST 2886](https://tf.nist.gov/general/pdf/2886.pdf)).
  Quantity: time step. The paper reports no frequency records; receivers that
  do not apply the UTC parameters were unaffected.
- [A] **Space weather.** A 42-day common-antenna run of a Bodnar Mini, a
  NEO-M8T 10 MHz output, a BG7TBL and a Thunderbolt (TC 250 s) against a
  passive maser showed no obvious phase jumps correlated with space weather;
  no stability numbers given. In the same thread, a travelling ionospheric
  disturbance correlated with about 0.090 mHz RMS variation of a 25 MHz ground
  wave through the receiver's GPSDO
  ([HamSCI list 2025](https://groups.google.com/g/hamsci/c/Zp3scgwvaF0));
  **[derived]** 3.6e-12.
- [preprint] **Vehicle motion.** Commercial Rb units in a car deviated up to
  280 ns and 2315 ns from each other and warned that their control range was
  exceeded ([Engelhardt et al. 2026](https://arxiv.org/abs/2604.24060)).

### Inferences

- A two-level dither is not a rate. Any rate allowance sized for thermal
  drift will be violated at every transition, yet the mean frequency over a
  few dwell periods is accurate. A receiver that tracks frequency should
  treat it as a bounded square-wave phase modulation: ±42° per dwell at
  30 MHz, negligible below 1 MHz **[derived]**.
- The 22.5σ Thunderbolt E event and the NIST outliers show that tails are not
  Gaussian; [P-thesis] Lewis's pair distributions also fail normality tests
  ([Lewis 2021](https://open.uct.ac.za/bitstreams/f85275af-e871-4a9e-aa68-5092aedf2672/download)).
  A "worst observed" figure grows with observation time.

### Gaps

- No frequency record across a satellite constellation change, a leap second
  or a week-number rollover was found.
- No measurement of jamming, antenna obstruction or multipath-change effects
  on locked frequency for static units.
- DAC step behaviour of BG7TBL, Bodnar and hobby designs is not documented in
  any source I opened.

---

## 6. Pairwise behaviour of two independent units

### Takeaway

Every pair measurement found is a best case: same room, usually the same
antenna, settled for days. Under those conditions tuned OCXO or Rb pairs hold
1 s pair frequency to 1σ of 4-17e-12 and peaks of 2-9e-11 over 8 to 119
hours, with time wander of 2-6 ns 1σ. Pairs at factory-default short loops
are roughly ten times worse and exceed ±1e-10 routinely at 1 s. No pair
measurement of TCXO or XO units, and none with separated sites and
independent antennas, was found. The one field-like result (FST4W between
identical GPSDOs over 21 km) sets only a loose upper bound.

### Cited Findings

- [P-conf] **UCL 2022.** Two Thunderbolt E (double-oven OCXO) and two
  Spectratime LNRCLOK-1500 (Rb), one antenna through a four-way splitter,
  co-located laboratory, at least two days settled; K+K FXE counter (1 ps at
  1 s) and an oscilloscope for 1 pps. Pair ODEV over 284 h, table: Rb pair
  1.03e-12 @1 s, 1.67e-12 @10 s, 1.91e-12 @100 s; Thunderbolt E at TC 100 s
  3.53e-11, 3.75e-11, 1.92e-11; at TC 1000 s 2.62e-12, 3.99e-12, 2.91e-12.
  Pair `y(1 s)` over 119 h: Rb pair 1σ 4.56e-12, maximum 4.08e-11; Thunderbolt
  E pair with tuned loops 1σ 7.15e-12, 2σ 1.43e-11, maximum 5.65e-11; Rb
  against Thunderbolt E 1σ 1.21e-11, 2σ 2.42e-11, maximum 8.99e-11. Six-day
  1 pps pair timing: Rb pair 1σ 5.72 ns, peak 19.60 ns; Thunderbolt E pair
  (TC 100 s) 1σ 2.12 ns, peak 9.88 ns; mixed pair 1σ 6.19 ns, peak 30.04 ns.
  A zero-baseline radar test drifted 7.4 ns in 900 s
  ([Beasley & Ritchie 2022](https://discovery.ucl.ac.uk/10160187/1/Multistatic%20Radar%20Synchronisation%20Using%20COTS%20GPS%20Disciplined%20Oscillators.pdf));
  **[derived]** 8.2e-12 mean.
- [P] **UCL 2023.** Same method, pairs of Thunderbolt E, LNRCLOK with LEA-6T
  and LNRCLOK with ZED-F9T. Pair `y(1 s)` over 36 h: Thunderbolt E TC 100 s 1σ
  6.064e-11, 2σ 1.211e-10, maximum 1.364e-9; TC 1000 s 1σ 7.14e-12, 2σ
  1.428e-11, maximum 4.20e-11; LNRCLOK-L6T 1σ 4.64e-12, maximum 2.47e-11;
  LNRCLOK-F9T 1σ 3.64e-12, 2σ 7.28e-12, maximum 1.74e-11. Six-day timing, 1σ /
  peak-to-peak: 2.12 / 17.80 ns, 2.19 / 16.50 ns, 4.42 / 23.70 ns, 3.06 /
  35.63 ns. After about 15 min of GNSS denial the mean pair frequency offset
  was 5.87e-11. The authors call the laboratory figures a likely best case and
  expect separate antennas, long baselines and different ambient temperatures
  to degrade them, and note that very little pair-to-pair work is published
  ([Beasley 2023](https://discovery.ucl.ac.uk/id/eprint/10178187/1/Peters_Global%20Navigation%20Satellite%20Systems%20disciplined%20oscillator%20synchronisation%20of%20multistatic%20radar_AOP.pdf)).
- [P-thesis] **UCT 2019.** Two custom low-cost units (M12+ receiver, OSA 8788
  single-oven OCXO, 20-bit DAC), deliberately co-located with enclosure
  temperatures within 1 °C, aged more than a month, zero baseline, in a poorly
  air-conditioned laboratory with up to 20 °C daily variation; 8 h of 1 s
  data. TC 150 s: time ±5.5 ns, short-term pair frequency ±2.6e-10. TC 1000 s:
  ±3 ns and ±1.3e-10. Long-term offsets a few e-13. MTIE about 10 ns (TC 150
  and 400 s) and below 6 ns (1000 s). MDEV at most 8e-12 at 150 s and 2e-12 at
  1000 s. The author attributes frequency noise an order of magnitude above
  expectation to noisy oscillator buffers, finds MDEV degrading quickly beyond
  TC 1000 s, and expects zero-baseline results to worsen with baseline
  ([Sandenbergh 2019](https://open.uct.ac.za/items/0fdd8b4f-ec5d-4ab8-8120-443b30894c8c)).
- [P-thesis] **UCT 2021.** The same pair at TC 1000 s through a dual-mixer
  system at 100 MHz (floor 1.4e-13 @1 s), 8 h: time peak-to-peak 9.64 ns, σ
  2.16 ns; `y(1 s)` peak-to-peak 1.49e-10, σ 1.67e-11, maximum magnitude
  7.71e-11; ODEV 1.9e-11 @1 s, 2e-12 @16 s, 2.6e-12 @140 s, 2.9e-12 @1000 s,
  4.8e-13 @8200 s; MTIE 0.077, 0.33, 2.0, 6.5 and 9.6 ns at 1, 16, 140, 1000
  and 8200 s. The author states the two units drift mostly independently
  ([Lewis 2021](https://open.uct.ac.za/bitstreams/f85275af-e871-4a9e-aa68-5092aedf2672/download)).
- [C] **Two Z3801A and two Thunderbolts**, one antenna, about 9 days: pair
  ADEV no worse than 4e-12; against an FTS-1050A the Thunderbolts stay below
  1e-11 out to 10^4 s. The author warns that pair results may be correlated
  ([febo GPSDO comparison](https://febo.com/pages/gpsdo_comparison/)).
- [preprint] **Vehicle.** Three SRS FS740 (Rb timebase, configured for mobile
  operation) and two purpose-built units (KVG OCXO, 0.2 ppb/g, ZED-F9T,
  16-bit DAC with dither) in one car through urban canyon, rural road,
  motorway and tight circles: FS740 units deviated up to 280 ns and 2315 ns;
  the purpose-built pair stayed within 22.6 ns
  ([Engelhardt et al. 2026](https://arxiv.org/abs/2604.24060)).
  **[derived]** from the time-error figure: +180 → −290 ns in about 21 min is
  3.7e-10 mean; at least 200 ns in about 2 min is at least 1.7e-9; 2315 ns in
  at most 12 min is at least 3.2e-9. Lower bounds read from a plot.
- [C] **FST4W-300 over 21 km** with identical (unnamed) GPSDOs at transmitter
  and KiwiSDR receiver, 14 MHz, line of sight, 543 spots over four days:
  spectral-width distribution peaks at 0.00625 Hz against a baseband floor of
  0.0035 Hz
  ([Griffiths et al. 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf)).
  **[derived]** 6.25 mHz / 14 MHz = 4.5e-10; excess over the floor
  √(6.25² − 3.5²) = 5.2 mHz = 3.7e-10. This is a spectral width over about
  300 s through two radios and a path; it is an upper bound on the pair's
  contribution, not an offset and not a GPSDO measurement.
- [A] **EbNaut budgets**, for scale: a 15° phase budget needs 0.194 ppb over a
  24,320 s message at 8822 Hz and 0.852 ppb over 352 s at 137.78 kHz; a
  receiver wandered when central heating came on
  ([DL4YHF](https://qsl.net/d/dl4yhf/speclab/EbNaut_Rcvr.htm)). No measured
  pair data.

### Inferences

- **Independence.** For two like, independent units the pair statistic is √2
  times the single-unit one. Common-antenna tests remove shared multipath and
  antenna-delay changes but keep the receivers' independent noise; shared
  ionospheric error cancels at short baselines and will not at long ones. All
  pair figures here should be read as lower bounds for separated sites.
- **Contradiction, unexplained.** The older Thunderbolt at TC 100 s measured
  singly by Van Baak (ADEV 2.5e-12 @1 s) is more than ten times quieter at
  1 s than the Thunderbolt E pair at TC 100 s (ODEV 3.53e-11; 1σ 6.06e-11).
  A √2 pair factor does not explain it. Different hardware generation,
  counter weighting or output buffer noise are possible; no source resolves
  it. The 2022 and 2023 UCL papers themselves agree with each other.
- **Phase, not frequency, is what a coherent receiver sees.** **[derived]**
  pair time wander of 2-6 ns 1σ is 22-65° at 30 MHz, 7-22° at 10 MHz and
  under 0.3° at 137 kHz; the 10-36 ns peak-to-peak values are 108-390° at
  30 MHz. A PLL-type pair has bounded time error, so its phase contribution
  does not grow with integration time; a pair with a standing frequency
  offset (FLL-type) accumulates phase without bound: 1e-10 is 108° per 100 s
  at 30 MHz and 49° per 10^4 s at 137 kHz.

### Gaps

- **No pair measurement of TCXO-class or XO-class GPSDOs.**
- **No pair measurement with separate antennas at separated sites** for any
  class, apart from the 50 m field trial above.
- Lewis & Inggs (IEEE TAES 2021) and the Sandenbergh & Inggs conference
  papers were not accessed; the theses were read instead.
- The UCL 2022 paper's venue and DOI were not recorded and are not asserted.

---

## 7. What each class credibly delivers, and whether a pairwise 1e-10 at 1-100 s is realistic

### Takeaway

A pairwise ±1e-10 envelope is realistic at 1-100 s only for OCXO or Rb units
with long, tuned loops, settled for hours, in a quiet room. It is marginal
for OCXO units at factory-default short loops, and it is not met at 1-10 s by
any TCXO or NCO-output device for which data exist. All classes meet it once
the frequency is averaged over about 1000 s, provided the unit is a true
phase-locked design; units with a standing offset near 1e-10 exist. The
declared thermal rate allowances are much larger than the thermally driven
rates observed for OCXO units and cannot be checked for TCXO or XO units
because no locked thermal data exist; at 1 s resolution the observed
noise-like rate of TCXO units is ten to forty times the declared steady-room
value.

### Cited Findings

Collected in the three final tables. Sources and conditions are those given
in sections 2 to 6.

### Inferences

Verdicts are in the final section "(c)". Three points frame them.

1. The declared rates cannot describe sustained ramps. **[derived]** A ramp
   at the declared steady-room rate would cross the ±1e-10 half-width in 15 s
   (XO), 30 s (TCXO) or 59 s (OCXO), and at the rapid-thermal rate in 0.25 s,
   0.5 s or 2 s (script section 6). The two declarations are compatible only
   if the rates describe bounded wander inside the envelope. That matches how
   PLL-type units behave, and the review treats the rates that way.
2. "Rate of change" has no single value for a noisy source: it scales with
   the resolution at which frequency is observed. Tables below give the
   resolution with every rate.
3. Whether the envelope matters depends on carrier frequency. At 30 MHz a
   1e-10 offset is 108° in 100 s. Below 150 kHz the same offset needs hours
   to matter, and bounded nanosecond time wander is invisible.

### Gaps

- The verdicts for TCXO and XO classes rest on three or four devices each,
  single units, laboratory conditions, with no pair and no thermal data.
- No source measures any class at the 10^4 s to multi-hour integration times
  of interest as a pair phase record other than the 6-day 1 pps timing
  statistics, which have nanosecond-level instrument limits.

---

## 8. Recent work (2018-2026) against the classical literature

### Takeaway

The classical literature (NIST 2005-2016, Van Baak and Ackermann 2007-2009)
characterises single units against national or maser references in
laboratories and establishes the 1e-12-class long-term picture. Work since
2019 adds what was missing: pair statistics including peaks (UCT 2019 and
2021, UCL 2022 and 2023), controlled environmental transients (NIST 2023),
dual-band receivers (2020 onward) and motion (2026). The two bodies agree on
magnitudes for settled OCXO and Rb units. The recent work qualifies the
classical picture in three ways: 1 s to 100 s peaks are five to more than
twenty times the 1σ values, default loop settings matter by a factor of ten,
and environment and motion can dominate.

### Cited Findings

- **Agreement.** Classical single-unit ADEV of 1e-12 to 1.4e-11 at 1-100 s
  ([Lombardi, Novick, Zhang 2005](https://tf.nist.gov/general/pdf/2086.pdf),
  [TvB gpsdo](http://www.leapsecond.com/pages/gpsdo/)) matches recent pair
  ODEV of 1e-12 to 4e-12 for tuned units
  ([Beasley & Ritchie 2022](https://discovery.ucl.ac.uk/10160187/1/Multistatic%20Radar%20Synchronisation%20Using%20COTS%20GPS%20Disciplined%20Oscillators.pdf),
  [Lewis 2021](https://open.uct.ac.za/bitstreams/f85275af-e871-4a9e-aa68-5092aedf2672/download)).
- **Dual-band receivers.** PPS ADEV @1 s improves from about 1e-8 to about
  4e-9 and sawtooth from 17 ns to 7 ns p-p
  ([N8UR 2020](https://hamsci.org/sites/default/files/publications/2020_TAPR_DCC/N8UR_GPS_Evaluation_August2020.pdf));
  a ZED-F9T pair's timing 1σ is 2.5 times smaller than a LEA-6T pair's and
  lets an adaptive Rb loop halve its TC
  ([Beasley 2023](https://discovery.ucl.ac.uk/id/eprint/10178187/1/Peters_Global%20Navigation%20Satellite%20Systems%20disciplined%20oscillator%20synchronisation%20of%20multistatic%20radar_AOP.pdf)).
  [C] Projection, not measurement: a 125 MHz VHF TCXO design would reach a
  worst ADEV near 1.5e-9 with a mediocre receiver (crossover about 25 s) and
  near 2e-10 with an F9T using quantisation-error correction (crossover under
  3 s) ([N8UR 2020](https://hamsci.org/sites/default/files/publications/2020_TAPR_DCC/N8UR_GPS_Evaluation_August2020.pdf)).
- **Environment.** Classical sources mention temperature qualitatively
  ([Lombardi 2016](https://tf.nist.gov/general/pdf/2871.pdf)); NIST's 2023
  papers quantify it and show strong model dependence
  ([NIST 3230](https://tf.nist.gov/general/pdf/3230.pdf),
  [NIST 3226](https://tf.nist.gov/general/pdf/3226.pdf)).
- **Motion.** New in 2026: commercial mobile-configured Rb units fail by
  hundreds to thousands of nanoseconds in a vehicle, and a purpose-built
  low-g-sensitivity OCXO design holds 22.6 ns
  ([Engelhardt et al. 2026](https://arxiv.org/abs/2604.24060)).
- **Amateur weak-signal practice.** FST4W work shows GPS-aided SDR clocks are
  inadequate for sub-10 mHz modes and that identical GPSDOs at both ends
  leave about 6 mHz spectral width at 14 MHz over 21 km
  ([Griffiths et al. 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf)).

### Inferences

- **Where classical and recent disagree.** (i) The classical shorthand that a
  GPSDO is "1e-12 or better" holds at a day and for good units near 1000 s;
  recent peak statistics show it is wrong by one to three orders of magnitude
  as a bound on 1-10 s frequency. Both are correct for their averaging time.
  (ii) Time-nuts practice of lengthening an OCXO loop to 500-1000 s is
  supported by Van Baak and by UCL for quiet rooms, and contradicted for
  changing temperature by Palmer, Walenius and NIST 2023, where shorter loops
  or higher gains reduced excursions. (iii) NIST 2023 finds several models
  immune and one badly affected, so "OCXO GPSDO" is not a homogeneous class.
- The cheapest route to a better TCXO-class unit since 2020 is a quieter
  receiver, since injected noise scales with σx/TC.

### Gaps

- Not reached before the search budget ran out: MEMS-oscillator GPSDOs
  (Punzet & Eibert 2024), Kalman or temperature-feed-forward disciplining
  papers 2018-2026, multi-constellation timing-receiver comparisons other
  than N8UR 2020, and a GPS Solutions 2023 article (10.1007/s10291-023-01496-4,
  DOI printed on a page I could not read; content unknown, DOI unverified).
- No [S]-class source (ITU-T G.811/G.8272 time-error masks, EURAMET guide)
  was opened, so no standard is cited.

---

## (a) Fractional frequency deviation at 1, 10, 100 and 1000 s, by class

Allan-type deviations of single units unless marked "pair". They are RMS
two-sample statistics, not excursion limits. "plot" = read from a figure.

### OCXO class (Rb rows for context)

| Grade | Unit, condition, source | 1 s | 10 s | 100 s | 1000 s |
|---|---|---|---|---|---|
| Typical-good | Z3805A vs maser, 5 d [C] [N8UR blog](https://blog.febo.com/?p=636) | 9.5e-13 | 6.5e-13 | 7.2e-13 | 1.3e-12 |
| Typical-good | Z3801A [C] [TvB gpsdo](http://www.leapsecond.com/pages/gpsdo/) plot | 8e-13 | 3.8e-13 | 7e-13 | 1.2e-12 |
| Typical-good | NIST unit A vs UTC(NIST) [P-conf] [NIST 2086](https://tf.nist.gov/general/pdf/2086.pdf) | 1.2e-12 | 1.1e-12 | 3.1e-12 | 1.6e-12 at 1 h |
| Typical-good | FS740 OCXO "typical" [M] [SRS](https://www.thinksrs.com/downloads/pdfs/manuals/FS740m.pdf) plot | 2e-12 | 1.5e-12 | 3e-12 | about 4e-12 at 500 s |
| Typical-good | Thunderbolt TC 1000 s, MDEV [C] [TvB tbolt-tc](http://www.leapsecond.com/pages/tbolt-tc/) plot | 1.7e-12 | 2e-12 | 2.5e-12 | 3e-12 |
| Typical | Thunderbolt factory TC 100 s vs maser, 8.7 d [C] [TvB tbolt-8d](http://www.leapsecond.com/pages/tbolt-8d/) plot | 2.5e-12 | 7e-12 | 1.05e-11 | 3e-12 |
| Typical | Fury [C] [TvB fury](http://www.leapsecond.com/pages/fury/) | just under 2e-12 | (4e-12) | about 1e-11 | (2.5e-12) |
| Typical | BG7TBL "K1MU" vs maser [C] [N8UR blog](https://blog.febo.com/?p=636) | 3.4e-12 | 7.3e-12 | 1.06e-11 | 5.0e-12 |
| Poor | NIST unit B [P-conf] [NIST 2086](https://tf.nist.gov/general/pdf/2086.pdf) | 3.6e-12 | 6.6e-12 | 1.4e-11 | 4.6e-12 at 1 h |
| Poor | BG7TBL "W7WS", "K7KMQ" vs maser [C] [N8UR blog](https://blog.febo.com/?p=636) plot; W7WS also has a −9.5e-11 offset | 4-6e-12 | 9.5e-12 | 2e-11 | 2.9e-11 |
| Poor | HP 58503A specification [M, as quoted by C] [TvB z3801a-osc](http://www.leapsecond.com/pages/z3801a-osc/) | 5e-12 | 5e-12 | 5e-11 | 5e-11 |
| Poor, pair | UCT pair TC 1000 s, ODEV [P-thesis] [Lewis 2021](https://open.uct.ac.za/bitstreams/f85275af-e871-4a9e-aa68-5092aedf2672/download) | 1.9e-11 | 2e-12 at 16 s | 2.6e-12 at 140 s | 2.9e-12 |
| Worst, pair | Thunderbolt E pair, factory TC 100 s, ODEV [P-conf] [Beasley & Ritchie 2022](https://discovery.ucl.ac.uk/10160187/1/Multistatic%20Radar%20Synchronisation%20Using%20COTS%20GPS%20Disciplined%20Oscillators.pdf) | 3.5e-11 | 3.75e-11 | 1.9e-11 | not given |
| Worst (mis-set) | Thunderbolt TC 10 s, MDEV [C] [TvB tbolt-tc](http://www.leapsecond.com/pages/tbolt-tc/) plot | 1.3e-11 | 5e-11 | 3e-11 | not read |
| Context, pair | Thunderbolt E pair TC 1000 s, ODEV [P-conf] same source | 2.6e-12 | 4.0e-12 | 2.9e-12 | not given |
| Context, pair | Rb pair (LNRCLOK), ODEV [P-conf] same source | 1.0e-12 | 1.7e-12 | 1.9e-12 | not given |
| Context | FS740 Rb "typical" [M] [SRS](https://www.thinksrs.com/downloads/pdfs/manuals/FS740m.pdf) plot | 1.5e-11 at 2 s | - | 1e-12 | 1e-12 |

Fury values in brackets are from the four-unit comparison plot, a different
run from the text values.

### TCXO class

| Grade | Unit, condition, source | 1 s | 10 s | 100 s | 1000 s |
|---|---|---|---|---|---|
| Typical | Leo Bodnar vs maser, 5 d [C] [N8UR blog](https://blog.febo.com/?p=636) plot | 4.5e-11 | 2.5e-11 | 6e-12 | 1.8e-12 |
| Typical | Leo Bodnar vs Rb, 13.6 h [M] [Bodnar plot](http://www.leobodnar.com/files/LBE-GPS-clock-ADEV.png); 1-10 s near instrument floor | 5.1e-11 | 2.0e-11 | 3.1e-12 | 8.7e-13 |
| Typical | FS740 TCXO "typical" [M] [SRS](https://www.thinksrs.com/downloads/pdfs/manuals/FS740m.pdf) plot | 3e-11 | rising; 1e-10 at 20-30 s | 5e-11 | 5e-12 |
| Poor | Walenius DOT050 VCTCXO [A] [msg 100263](https://www.febo.com/pipermail/time-nuts/2016-September/100263.html) | 7e-11 | 7e-11 | 7e-11 | not given |
| Worst | u-blox LEA-M8F vs Cs, 12 h [C] [N8UR 2020](https://hamsci.org/sites/default/files/publications/2020_TAPR_DCC/N8UR_GPS_Evaluation_August2020.pdf) plot | 1e-10 | 2e-10 | 2.5e-11 | 3e-12 |
| Projection only | 125 MHz VHF TCXO design, worst ADEV at crossover [C] same source | 2e-10 (F9T + correction) to 1.5e-9 (mediocre receiver), at 3-25 s | | | |

### XO and NCO-output class

| Grade | Unit, condition, source | 1 s | 10 s | 100 s | 1000 s |
|---|---|---|---|---|---|
| Best | ZED-F9T 10 MHz TIMEPULSE vs Rb, 2 h [C] [N8UR 2020](https://hamsci.org/sites/default/files/publications/2020_TAPR_DCC/N8UR_GPS_Evaluation_August2020.pdf) plot | 6e-10 to 1e-9 | 4e-11 | 1e-11 | 1e-12 (few samples) |
| Typical | NEO-M8N / M8T / M9N 10 MHz TIMEPULSE, same test, plot | 6e-10 to 1e-9 | 1.5-2e-10 | 7e-11 to 1e-10 | 6e-12 to 1.5e-11 |
| Reference | Raw 1 pps, single-band / dual-band [C] same source | 1e-8 / 4e-9 | falls as 1/τ | | |
| Worst | KiwiSDR GPS aiding, 1σ of 1 s readings (not an ADEV) [C] [Griffiths 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf) | 4.6e-9, mean −3.7e-9 | not given | not given | not given |
| No data | Plain-XO GPSDOs, QRP Labs Si5351A products | - | - | - | - |

### Sample statistics and peaks of τ-averaged frequency (not Allan deviations)

| Class | Unit, condition, source | τ | 1σ | Peak or bound | Span |
|---|---|---|---|---|---|
| OCXO single | Thunderbolt TC 100 s [C] [TvB tbolt-8d](http://www.leapsecond.com/pages/tbolt-8d/) | 1 s, 10 s | - | almost always within ±1e-10 | 8.7 d |
| OCXO single | same | 100 s | - | almost always within ±4e-11 | 8.7 d |
| OCXO single | same | 1000 s | - | usually within ±5e-12 | 8.7 d |
| OCXO single | BG7TBL W7WS [C] [N8UR blog](https://blog.febo.com/?p=636) plot | per-pixel average | - | −2.3e-10 to +0.5e-10, mean −9.5e-11 | 5 d |
| OCXO pair | Thunderbolt E TC 100 s [P] [Beasley 2023](https://discovery.ucl.ac.uk/id/eprint/10178187/1/Peters_Global%20Navigation%20Satellite%20Systems%20disciplined%20oscillator%20synchronisation%20of%20multistatic%20radar_AOP.pdf) | 1 s | 6.06e-11 | 1.36e-9 | 36 h |
| OCXO pair | Thunderbolt E TC 1000 s [P] same | 1 s | 7.14e-12 | 4.20e-11 | 36 h |
| OCXO pair | Thunderbolt E tuned [P-conf] [Beasley & Ritchie 2022](https://discovery.ucl.ac.uk/10160187/1/Multistatic%20Radar%20Synchronisation%20Using%20COTS%20GPS%20Disciplined%20Oscillators.pdf) | 1 s | 7.15e-12 | 5.65e-11 | 119 h |
| OCXO pair | UCT TC 1000 s [P-thesis] [Lewis 2021](https://open.uct.ac.za/bitstreams/f85275af-e871-4a9e-aa68-5092aedf2672/download) | 1 s | 1.67e-11 | 7.71e-11 | 8 h |
| OCXO pair | UCT TC 1000 s / 150 s [P-thesis] [Sandenbergh 2019](https://open.uct.ac.za/items/0fdd8b4f-ec5d-4ab8-8120-443b30894c8c) | 1 s | - | ±1.3e-10 / ±2.6e-10 | 8 h |
| OCXO vs Rb | Thunderbolt E vs LNRCLOK [P-conf] Beasley & Ritchie 2022 | 1 s | 1.21e-11 | 8.99e-11 | 119 h |
| Rb pair | LNRCLOK-L6T / -F9T [P] Beasley 2023 | 1 s | 4.64e-12 / 3.64e-12 | 2.47e-11 / 1.74e-11 | 36 h |
| TCXO single | Leo Bodnar [C] [N8UR blog](https://blog.febo.com/?p=636) plot | 1 s | - | about +2.5e-10 / −2.8e-10 | 5 d |
| TCXO single | Leo Bodnar, on-file evaluation (not re-opened) | 1 s | - | about 2e-9 | - |
| TCXO single | LEA-M8F [C] [N8UR 2020](https://hamsci.org/sites/default/files/publications/2020_TAPR_DCC/N8UR_GPS_Evaluation_August2020.pdf) | 0.1 s samples | - | continuous ±3e-10, spikes 6-8e-10 | 12 h |
| TCXO single | Walenius VCTCXO [A] [msg 100263](https://www.febo.com/pipermail/time-nuts/2016-September/100263.html) | 1 s | - | 1e-9 | - |

---

## (b) Rate of change and step sizes, by condition

"M" = stated or directly measured in the source. "D" = derived here, arithmetic
in the cited section and in the script. Rates are in ppb/s (1e-9 per second).

| # | Class | Condition | Quantity | Value | M/D | Source |
|---|---|---|---|---|---|---|
| 1 | OCXO (Thunderbolt) | Moderate: lab HVAC cycling 0.4-0.6 °C p-p, 25 min period | frequency amplitude; thermally driven rate amplitude | ±1.9e-11; 7.9e-5 ppb/s | D (plot sinusoid, Aω and Aω²) | [TvB tbolt-temp](http://www.leapsecond.com/pages/tbolt-temp/) |
| 2 | OCXO (Thunderbolt) | Severe: A/C fault, 1.3 °C/h | time excursion; mean frequency by segment; rate | 12.5 ns then 20.5 ns; −7e-12 then +0.9 to 1.8e-11; about 2e-5 ppb/s | M (time, plot) / D | same |
| 3 | OCXO clock, one commercial model | Severe: chamber 22.3→33.7→6 °C at about 0.3 °C/min | time excursion; mean frequency; rate | −59 to +105 ns; −2.3e-11 and +5.1e-11; about 4e-5 ppb/s | M / D | [NIST 3230](https://tf.nist.gov/general/pdf/3230.pdf) |
| 4 | OCXO clock, same | Severe: 7.4 °C transition | time step and recovery | about 110 ns, about 2 h to remove; mean 1.5e-11 | M / D | same |
| 5 | OCXO clocks, several other models | Same chamber tests | - | no noticeable variation | M | same |
| 6 | OCXO clocks | Worst: ±20 °C shocks | time steps | multiples of 100 ns or 25 ns, plus about 20 ns | M | [NIST 3226](https://tf.nist.gov/general/pdf/3226.pdf) |
| 7 | OCXO, single oven | Holdover tempco | tempco | −4.2e-10/°C, −6.2e-10/°C; double oven about 0 | D (plot slope) | same |
| 8 | OCXO (OSA 8788) | Specification | tempco; supply sensitivity | 4e-10 over 60 °C (6.7e-12/°C); ±2e-10 per ±5 % | M / D | [Sandenbergh 2019](https://open.uct.ac.za/items/0fdd8b4f-ec5d-4ab8-8120-443b30894c8c) |
| 9 | OCXO, 1000 s loop | Worked example, 2 °C in 1000 s at 5e-11/°C | uncorrected frequency change | 1e-10 (1e-4 ppb/s) | M as an example, not a measurement | [Walenius msg 100265](https://www.febo.com/pipermail/time-nuts/2016-September/100265.html) |
| 10 | OCXO (Z3801A) | Any | DAC step | 8.3e-12 per LSB, dithered to about 5e-13 | D from M | [TvB z3801a-efc](http://www.leapsecond.com/pages/z3801a-efc/) |
| 11 | OCXO, good (Z3805A) | Moderate | RMS adjacent-average rate at 1 s / 10 s resolution | 1.3e-3 / 9e-5 ppb/s | D (√2·ADEV/τ) | [N8UR blog](https://blog.febo.com/?p=636) |
| 12 | OCXO (Thunderbolt TC 100 s) | Moderate | same | 3.5e-3 / 1e-3 ppb/s | D | [TvB tbolt-8d](http://www.leapsecond.com/pages/tbolt-8d/) |
| 13 | OCXO pair (Thunderbolt E TC 100 s) | Moderate, factory settings | same, pair | 0.050 / 5.3e-3 ppb/s | D | [Beasley & Ritchie 2022](https://discovery.ucl.ac.uk/10160187/1/Multistatic%20Radar%20Synchronisation%20Using%20COTS%20GPS%20Disciplined%20Oscillators.pdf) |
| 14 | OCXO pair (Thunderbolt E TC 1000 s) | Moderate, tuned | same, pair | 3.7e-3 / 5.6e-4 ppb/s | D | same |
| 15 | OCXO pair (UCT TC 1000 s) | Moderate | same, pair | 0.027 at 1 s; 1.8e-4 at 16 s | D | [Lewis 2021](https://open.uct.ac.za/bitstreams/f85275af-e871-4a9e-aa68-5092aedf2672/download) |
| 16 | OCXO pair (Thunderbolt E TC 100 s) | Moderate | largest 1 s excursion | 1.36e-9 (22.5σ) | M | [Beasley 2023](https://discovery.ucl.ac.uk/id/eprint/10178187/1/Peters_Global%20Navigation%20Satellite%20Systems%20disciplined%20oscillator%20synchronisation%20of%20multistatic%20radar_AOP.pdf) |
| 17 | OCXO (BG7TBL, some units) | Moderate | standing offset | −9.5e-11; about 2e-10 on an older unit | M | [N8UR blog](https://blog.febo.com/?p=636); [EEVblog](https://www.eevblog.com/forum/testgear/bg7tbl-gpsdo-master-reference/msg5323529/) |
| 18 | OCXO (BG7TBL) | Severe: hours after power-up | 10 s counter readings | up to ±4e-10 (resolution 1e-10) | M | [EEVblog](https://www.eevblog.com/forum/testgear/bg7tbl-gpsdo-master-reference/msg5323529/) |
| 19 | OCXO / Rb field nodes | Severe: within an hour of power-up, 50 m apart | pair time error; frequency excursion | 33 ns; 3.07e-11 at 640 s | M | [Beasley 2023](https://discovery.ucl.ac.uk/id/eprint/10178187/1/Peters_Global%20Navigation%20Satellite%20Systems%20disciplined%20oscillator%20synchronisation%20of%20multistatic%20radar_AOP.pdf) |
| 20 | OCXO / Rb pair | Severe: about 15 min GNSS denial | mean pair offset | 5.87e-11 | M | same |
| 21 | Rb, commercial, in a vehicle | Worst: driving | pair time error; mean frequency | 280 ns and 2315 ns; at least 3.7e-10, 1.7e-9, 3.2e-9 | M / D (lower bounds, plot) | [Engelhardt et al. 2026](https://arxiv.org/abs/2604.24060) |
| 22 | OCXO, purpose-built, in a vehicle | Worst: driving | pair time error | at most 22.6 ns | M | same |
| 23 | TCXO (LEA-M8F) | Moderate | two-level dither step; dwell; spikes | 0.60 ppb; 10-40 s; 0.6-0.8 ppb | M (text) / D (plot) | [N8UR 2020](https://hamsci.org/sites/default/files/publications/2020_TAPR_DCC/N8UR_GPS_Evaluation_August2020.pdf) |
| 24 | TCXO (LEA-M8F) | Moderate | rate during a transition | at least 0.3-0.6 ppb/s for a 1-2 s transition (unresolved) | D | same |
| 25 | TCXO (LEA-M8F) | Moderate | RMS adjacent-average rate at 1 s / 10 s | 0.14 / 0.028 ppb/s | D | same |
| 26 | TCXO (Bodnar) | Moderate | same | 0.064 / 3.5e-3 ppb/s | D | [N8UR blog](https://blog.febo.com/?p=636) |
| 27 | TCXO (FS740 typical) | Moderate | same at 1 s; at 25 s | 0.042; 5.7e-3 ppb/s | D | [SRS](https://www.thinksrs.com/downloads/pdfs/manuals/FS740m.pdf) |
| 28 | TCXO (Walenius VCTCXO) | Moderate | same at 1 s / 10 s; largest 1 s error | 0.099 / 9.9e-3 ppb/s; 1 ppb | D / M | [msg 100263](https://www.febo.com/pipermail/time-nuts/2016-September/100263.html) |
| 29 | TCXO, any | Indoor HVAC or rapid thermal, locked | - | **no measurement found** | - | - |
| 30 | XO (hobby VCXO), unlocked behaviour | Moderate: HVAC ±0.3 °C, 25 min | tempco; swing; peak rate | about 50 ppb/°C; ±15 ppb; 0.063 ppb/s | M (approx.) / D | [KE0FF 2013](https://ke0ff.github.io/GPSDO_writeup.pdf) |
| 31 | XO (hobby VCXO) | Any | DAC step | about 40 ppb per LSB | M | same |
| 32 | NCO TIMEPULSE 10 MHz | Moderate | RMS adjacent-average rate at 1 s | about 0.8-1.4 ppb/s | D (√2 × 6e-10 to 1e-9) | [N8UR 2020](https://hamsci.org/sites/default/files/publications/2020_TAPR_DCC/N8UR_GPS_Evaluation_August2020.pdf) |
| 33 | GPS-aided SDR clock (KiwiSDR) | Moderate | 1σ of 1 s frequency; mean | 4.6 ppb; −3.7 ppb | D from M | [Griffiths et al. 2022](https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf) |
| 34 | XO / NCO, any | Thermal, locked | - | **no measurement found** | - | - |
| 35 | All (receivers applying UTC parameters) | Worst: January 2016 anomaly | time step; relock time | about −13 µs; up to several days | M | [NIST 2886](https://tf.nist.gov/general/pdf/2886.pdf) |
| 36 | Any, type-2 loop (theory) | Ramp R; step Δy | transient frequency peak; standing time error; step time error | 0.37-0.46·R/ωn; R/ωn²; 0.37·Δy/ωn (ζ = 1) | D, theoretical | script sections 1-2 |

Rows 11-15, 25-28 and 32 are RMS values at the stated resolution, exact by the
definition of the Allan variance. They are not maximum slews. Peaks are
typically 5 to 9 times larger and occasionally more than 20 times (row 16).

---

## (c) Are the ±1e-10 pairwise envelope and the declared rates supported?

### Envelope ±1e-10, pairwise

**OCXO class.**

- *Supported with margin* at averaging times of 100 s and longer, for
  phase-locked units settled for hours in a room without abrupt temperature
  change: pair ODEV 2-4e-12; single-unit 100 s averages almost always within
  ±4e-11 even at factory settings.
- *Supported at 1-10 s* for units with loops tuned to roughly 500-1000 s (or
  Rb units) in a quiet co-located laboratory: pair peaks 1.7e-11 to 9.0e-11
  over 36-119 h, a margin of 1.1 to 6.
- *Marginal to optimistic at 1-10 s* for factory-default short loops and for
  low-cost builds: a single Thunderbolt is described as almost always inside
  ±1e-10, which a pair will exceed; a Thunderbolt E pair at TC 100 s had 2σ of
  1.2e-10 and a peak of 1.36e-9; the UCT pair showed ±1.3e-10 (TC 1000 s) to
  ±2.6e-10 (TC 150 s) in one study and a 7.7e-11 peak in another.
- *Not supported* for units with a standing offset (some BG7TBL units, −9.5e-11
  to about 2e-10), within the first hours after power-up (up to 4e-10
  observed), or in a moving vehicle (3.7e-10 to more than 3e-9 for commercial
  Rb units).
- *Temperature.* Lab HVAC cycling costs about 2e-11 on a factory-set
  Thunderbolt; a 0.3 °C/min chamber ramp cost one model about 5e-11 mean and
  others nothing. A single-oven unit of 5e-10/°C on a 1000 s loop could reach
  about 1e-10 from ±0.25 °C cycling **[derived, upper-side]**. So the envelope
  survives ordinary indoor conditions for most OCXO units but not with margin
  for the long-loop, high-tempco combination.
- *Untested*: separated sites with independent antennas. Every source says or
  implies this is worse.

**TCXO class.**

- *Optimistic by a factor of about 3 to 20 at 1-10 s.* LEA-M8F: continuous
  ±3e-10 with 6-8e-10 spikes. Leo Bodnar: 1 s samples to ±2.5-2.8e-10 in one
  record and about 2e-9 in the on-file evaluation. Walenius's VCTCXO: 1e-9.
  These are single-unit figures; a pair is worse by about √2.
- *Borderline at 100 s.* ADEV at 100 s ranges 3e-12 to 7e-11; with the
  observed peak-to-σ ratios of 5 to 14 **[inference]** the better units stay
  inside 1e-10 and the poorer ones do not. No measured 100 s peak statistic
  exists for this class.
- *Supported at 1000 s and longer*: ADEV 1e-12 to 5e-12.
- Under changing temperature: unknown. No measurement.

**XO and NCO-output class.**

- *Not supported at 1-100 s.* Receiver TIMEPULSE outputs are 6e-10 to 1e-9 at
  1 s and 1e-11 to 1e-10 at 100 s (ADEV); GPS-aided SDR clocks scatter by
  4.6e-9 at 1 s with a mean offset of similar size; a 12-bit-DAC VCXO design
  has 40 ppb steps.
- *Plausible at 1000 s and longer* for timing-grade receivers (about 1e-12 for
  a ZED-F9T on few samples; 6e-12 to 1.5e-11 for older modules), where the
  output is simply GPS time averaged.
- Evidence is thin: one test of NCO outputs, no plain-XO GPSDO and no pair.

**For all classes** the envelope concerns frequency. For phase-locked units
the time error is bounded (2-6 ns 1σ, 10-36 ns peak-to-peak for OCXO and Rb
pairs), which is the quantity that limits coherent integration. That bound is
far inside the envelope's implied phase drift at long integration times and
is negligible below about 1 MHz.

### Declared rates

The rates can only mean bounded wander inside the envelope (section 7,
point 1). Read that way:

**OCXO, 0.0017 / 0.01 / 0.05 ppb/s.**

- As thermally driven slew they are *pessimistic* (conservative) by one to
  three orders of magnitude: derived rates are 2e-5 to 8e-5 ppb/s in lab HVAC
  cycling, an HVAC fault and a 0.3 °C/min chamber ramp, and 1e-4 ppb/s in
  Walenius's worked example.
- As noise-like rate at 1 s resolution the steady-room value is *about
  right* for good single units and a tuned pair (1.3e-3 to 3.7e-3 ppb/s RMS,
  0.8 to 2.2 times the declared value) and *optimistic by 15 to 30 times* for
  a noisy-buffer pair and a factory-default Thunderbolt E pair (0.027 to
  0.05 ppb/s RMS, which equals the declared rapid-thermal value in a quiet
  room). At 10 s resolution everything measured is at or below 5.3e-3 ppb/s
  RMS, and at 100 s below 3e-4.
- Not covered by any rate: time steps of 25-110 ns after large temperature
  changes, isolated spikes, and the first hours after power-up.

**TCXO, 0.0033 / 0.05 / 0.2 ppb/s.**

- *Steady-room value optimistic by 10 to 40 times at 1 s resolution*: RMS
  0.042 to 0.14 ppb/s in quiet laboratory conditions. At 10 s resolution it is
  about right for the better units (3.5e-3 ppb/s) and optimistic by about
  3 to 8 times for the poorer (9.9e-3 to 0.028 ppb/s).
- The LEA-M8F's 0.6 ppb steps every 10-40 s exceed even the rapid-thermal
  value during each transition, in a steady room.
- The HVAC and rapid-thermal values *cannot be checked*: no locked thermal
  measurement of a TCXO GPSDO was found. Theory suggests a 3-15 s loop
  removes HVAC cycling to below 1e-10 while passing draughts of a few seconds
  unattenuated.

**XO, 0.0067 / 0.1 / 0.4 ppb/s.**

- For NCO outputs the steady-room value is *optimistic by more than 100
  times* at 1 s resolution (about 1 ppb/s RMS).
- The 0.1 ppb/s HVAC value is of the same order as the one derived
  free-running hobby VCXO figure (0.063 ppb/s peak), which is an unlocked
  number and so an upper-side guide at best.
- Otherwise *unverifiable*: no locked thermal or pair data for this class.

### What would change these verdicts

- A pair measurement of two TCXO-class units (two Bodnar Minis would do) with
  1 s and 10 s peak statistics and a phase record.
- A locked TCXO or XO unit through a controlled temperature ramp and a
  draught test.
- Any pair measurement with separate antennas at separated sites.
- Whether a given low-cost unit is phase-locked or frequency-locked, since a
  standing offset near 1e-10 defeats long coherent integration at HF while a
  bounded time error does not.

---

## Contradictions and negative results

1. Thunderbolt at TC 100 s: single older unit ADEV 2.5e-12 @1 s (Van Baak)
   against a Thunderbolt E pair at 3.5e-11 ODEV and 6.1e-11 1σ (UCL).
   Unexplained.
2. Leo Bodnar 1 s excursions: about 2 ppb (on file) against about 0.25-0.28 ppb
   (N8UR maser record, my reading of the plot). Unresolved.
3. BG7TBL: standing offsets of 1-2e-10 in some units against about 4e-13 in a
   2020-built unit. Unit or firmware dependent.
4. NIST 2023: several models unaffected by chamber ramps, one model badly
   affected.
5. Longer loop is better (quiet room) against shorter loop or higher gain is
   better (changing temperature). A trade-off the sources resolve differently
   by environment.
6. Claims of "approaching 1e-12" and "better than 0.001 Hz" for the same
   Bodnar-referenced receiver; neither measured.
7. A forum reader quoted the Bodnar manufacturer plot as about 1.5e-11 at 1 s
   ([HamSCI list](https://groups.google.com/g/hamsci/c/mfxIWMan72I)); the plot
   itself reads 5.13e-11.
8. Negative: Grape 1 paper has no GPSDO characterisation; QRP Labs page has no
   stability data; the HamSCI 42-day run found no space-weather-correlated
   phase jumps; NIST 2886 has no frequency records.

## DOI verification

Each DOI below was read from the opened document and resolved on 12 December
2026 at both `api.crossref.org/works/<doi>` and `doi.org/api/handles/<doi>`;
title and authors matched.

| DOI | Work | Status |
|---|---|---|
| 10.1049/rsn2.12475 | Beasley, Peters, Horne, Ritchie, IET Radar Sonar & Navigation 18(1), 23-40 (online 2023) | verified |
| 10.33012/2023.18695 | Novick, Lombardi, Matsakis, Clark, ION PTTI 2023, 10-14 | verified |
| 10.1109/EFTF/IFCS57587.2023.10272190 | Novick, Clark, Matsakis, 2023 Joint EFTF/IFCS | verified |
| 10.1016/j.ohx.2022.e00289 | Gibbons, Collins, Kazdan, Frissell, HardwareX 11, e00289 (2022) | verified |
| 10.1080/19315775.2017.1316696 | Lombardi, NCSLI Measure 11(3-4), 30-44 (2016) | verified |
| 10.1007/s10291-023-01496-4 | GPS Solutions article, content not read | **unverified, not cited as evidence** |

No DOI is asserted for: Lombardi, Novick, Zhang 2005 (IEEE IFCS, pp. 677-684);
Beasley & Ritchie 2022; Yao et al. (NIST 2886); N8UR 2020; Griffiths et al.
2022; the two UCT theses; arXiv:2604.24060.

## Not accessed

| Item | Why | What I expected from it |
|---|---|---|
| Trimble Thunderbolt E datasheet and manual | 404 | definition of TC and damping, DAC resolution, specification |
| u-blox LEA-M8F datasheet | 404 | DAC step and loop description behind the two-level dither |
| Jackson Labs LC_XO and Fury manuals | 404 | TCXO-class GPSDO specifications, loop settings |
| Ettus knowledge-base GPSDO pages | 403 | 1-1000 s ADEV of the TCXO and OCXO options |
| GPS Solutions 10.1007/s10291-023-01496-4 | page unreadable | unknown |
| abelian.org EbNaut notes | unreachable | VLF coherent-integration clock requirements with measurements |
| Penrod 1996 (IEEE FCS), adaptive temperature compensation of GPSDOs | not searched | measured thermal transients and compensation gains |
| Nicholls & Carleton 2004, adaptive OCXO drift correction | not searched | holdover and thermal model |
| Matsakis, PTTI 2020, PID control of clocks | not searched | analytic and measured loop responses |
| Lewis & Inggs, IEEE TAES 57(3), 1413-1422 (2021); Sandenbergh & Inggs conference papers | paywalled, theses used | peer-reviewed versions of the UCT pair results |
| Punzet & Eibert 2024, MEMS-based GPSDO | not searched | recent non-quartz class |
| Lars Walenius's GPSDO measurement PDFs | not fetched | VCTCXO GPSDO frequency records behind his forum figures |
| EURAMET Technical Guide No. 3; ITU-T G.811 / G.8272 | not searched | [S]-class limits |
| QRP Labs, SV1AFN, VE2ZAZ, Shera measurements; RSPduo, HackRF, LimeSDR GPS clocks | not searched | hobbyist XO and TCXO data |
| GPS week-rollover and leap-second effect reports | not searched | step behaviour |
| Kalman or feed-forward disciplining papers 2018-2026; MEMS OCXO data | not searched | recent methods |
| leapsecond.com MG1613S and 58503-cns2 pages; time-nuts 2018-12 and 2016-10 posts; SparkFun GNSSDO page | downloaded, not read | further unit data |

Opened but only partly read: Lombardi 2008 and Lombardi 2016 (on file; the
passages cited above were re-read).

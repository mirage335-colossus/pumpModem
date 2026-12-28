# Unintended man-made emissions inside a narrow receiver passband

27 December 2026 · evidence review for the interference pass ·
research only: no modem code, interface or planner value is changed

Scope: what lighting supplies, inverters, chargers, power lines, wired data
links and digital equipment look like inside a 1 to 5 kHz passband, from below
9 kHz to UHF. The [brief](research-brief.md) sets the question and labels.
Arithmetic is in [the script](scripts/review-man-made-emissions.py) and
[its output](scripts/review-man-made-emissions.out.txt), cited as [calc n].

## 1. Findings

1. **"Steady carrier" describes only part of this interference.** Crystal-timed
   sources hold still. Most lighting and power supplies do not. One LED lamp
   type moved its switching frequency from 47 to 45 kHz while warming up for
   an hour [measured, one lamp shown, S3]. At 7 MHz a harmonic of that supply
   would drift about 90 Hz every second [derived, calc 1].
2. **Some lamps sweep so fast that their lines become pulses.** Three of four
   LED lamps in one laboratory varied their switching frequency in a pattern
   repeating every 10 ms [measured, S4]. One swept roughly 40 to 70 kHz within
   a few milliseconds [read from plot, S4]. A 3 kHz receiver would see each
   pass as a short pulse, 100 or 120 times a second or a small multiple of
   that [derived, calc 2]. A line notch would find nothing to remove.
3. **Supply noise is usually tied to the mains cycle.** More than 50 indoor
   recordings contained impulse trains at 12.6 to 217 kHz. They usually
   appeared only at fixed parts of each mains cycle [measured, S5, S6].
4. **Power-line gaps make bunches of nanosecond pulses, twice per cycle.**
   Their amplitude grew 10.2 dB from 3 to 10 kHz of bandwidth and 19.7 dB from
   3 to 30 kHz [measured, S9]. That is nearly the full pulse law, so clipping
   or blanking works best **before** narrow filtering [review inference].
5. **Some interference is many lines at once.** Each solar panel optimiser of
   one make emitted its own carrier near every multiple of 200 kHz. Dozens of
   carriers sat within about 500 Hz [operator report, S13]. A controlled study
   confirmed the 200 kHz pattern at 10 m [measured, S12].
6. **At 145 MHz the evidence is thinner.** Lines from a telecommunications
   switch at 137 MHz, a monitor at 147 MHz and satellites at 125 to 175 MHz
   are documented [S16, S20, S22]. No survey was found that counts such lines
   per kilohertz at 145 or 435 MHz.
7. **The JO-97 line is not a pure carrier.** Its average frequency was steady,
   with no significant slope over 80 s. But only 31 % of its power lay within
   3 Hz of the peak, against 96 % for a simulated pure tone processed the same
   way [derived from the field recording, calc 13 and 14]. It behaves like a
   band of noise some tens of hertz wide. Section 9 gives the limits.
8. **Average noise levels do not answer the question.** The ITU noise model
   describes the Gaussian part. Surveys choose clear channels and discard
   single lines, so a low figure does not mean a line-free passband [S1, S2].

## 2. Terms and shapes

ITU-R P.372-18 Part 6 divides man-made noise into three kinds [standard, S1]:
wideband noise close to Gaussian, impulsive noise, and "single-carrier noise".
The third name also covers noisy humps and groups of carriers. The
Recommendation expects it where one or a few sources are near, typically
indoors. Report SM.2155 excludes single carriers from its definition of
man-made noise because they usually come from one source [standard, S2].

The same report states why this matters. Many carriers from many sources soon
add up to something Gaussian. Many impulsive sources do not: the pulses stay
visible even with hundreds of contributors [standard, S2].

How a source appears depends on the receiver bandwidth B and the observation
time T [review inference]:

| Shape in the passband | Condition | Example |
|---|---|---|
| Line | Movement during T is smaller than 1/T | Clock harmonic, a few seconds |
| Sliding line | Movement during T exceeds 1/T, but crossing B takes longer than 1/B | Supply warming up |
| Pulse train | The line crosses B faster than about 1/B, or the source is a pulse | Swept lamp, power-line gap |
| Comb | The line is modulated periodically and T exceeds the period | 100 or 120 Hz sidebands |
| Noise-like | Many of the above overlap | VDSL, many distant supplies |

One device can change shape with frequency. Drift and sweep grow in proportion
to the harmonic number, so a lamp that is a line at 137 kHz can be a smear at
14 MHz.

## 3. Lighting, switching supplies and dimmers

### 3.1 Spacing and pulse structure

Two papers from the University of Málaga analysed more than 50 recordings from
university rooms, an apartment and a detached house, up to about 25 MHz
[measured, S5, S6]. These are voltages on the wiring, not radiated fields.

| Component | Repetition | Pulse length | Amplitude on the wiring | Where in the spectrum |
|---|---|---|---|---|
| Locked to the mains, type 1 | 50 or 100 Hz, under 10 per cycle | 2 to 300 µs | 5 mV to 1.5 V | Typically below 500 kHz, up to 3 MHz |
| Locked to the mains, type 2 | Trains up to 500 µs, uneven spacing | Under 1 µs | Under 50 mV | Up to 7 MHz |
| Switching supplies | 12.6, 15.6, 26.3, 48.9, 56.5, 59.1, 70, 90.1, 217.2 kHz | Typically under 1.5 µs, up to 10 µs | Typically under 4 mV, up to 40 mV | Centred 2 to 13 MHz |

- Quiet homes had one switching component or none. Laboratories had three or
  more at once.
- A common pattern was two trains per mains cycle, near the zero crossings or
  near the peaks. Some were present almost throughout but varied in strength.
- Line width was not resolved. The analysis resolution was 3 kHz.
- Some interference had equally spaced lines (up to 50 kHz apart) that were
  **not** multiples of a common frequency, usually above 4 MHz. A search that
  assumes harmonics of one fundamental would miss them.

Measurements at 3 to 200 kHz in Austin, Texas found the same behaviour
[measured, S7]. In an apartment, most noise bands repeated every 8.3 ms. An
office had several lines at 60 to 70 kHz with little mains modulation, plus an
impulsive component below 30 kHz repeating every 8.3 ms. An industrial outlet
showed a 360 Hz repetition, six times the mains frequency.

A German laboratory recording had a line at 16.16 kHz, about 1 kHz wide, with
a 100 Hz envelope [measured, S8]. That paper cites an average width of about
3 kHz for lines in the narrowband range and up to some tens of kilohertz
higher up [second-hand, via S8]. These widths include receiver resolution and
broadcast stations. They are not intrinsic widths of supply harmonics.

### 3.2 Movement within one mains cycle

Singh's dissertation (Clemson, 2017) shows spectrograms of the current of four
LED lamps [measured, S4]:

- Lamps A, C and D had a narrow component whose frequency changed in a pattern
  repeating every 10 ms. Lamp B held a constant line just above 20 kHz.
- For lamp A the pattern is U-shaped, from about 70 kHz down to about 40 kHz
  and back, around each voltage peak [read from plot].

At that rate the fundamental moves about 10 MHz per second. The second harmonic
crosses 3 kHz in about 150 µs, less than the filter's own 330 µs response. At
7 MHz the crossing takes about 2 µs [derived, calc 2]. The receiver output is
then a pulse whose shape is set by the filter.

### 3.3 Movement over minutes and hours

| Cause | Observation | Source |
|---|---|---|
| Warm-up | 47 to 45 kHz over 60 min, then steady; five lamps of one type tested, one shown in detail; the peak was wider than 2 kHz | [measured, S3] |
| Mains voltage | Dominant line moved between 35 and 40 kHz in a record of about 30 h; the author says it appeared strongly correlated with voltage | [measured, S4] |
| Warm-up, level | Emission settled only after 130 min for one supply and 190 min for another | [measured, S10] |
| Mains voltage, level | 0.5 to 2 dB per 20 V for one supply; a different pattern for another | [measured, S10] |
| Load | One controller moves its frequency between a few kilohertz and 100 kHz as load changes | [documentation, S25] |
| Component tolerance | Common UC3842 controller: 47 to 57 kHz at 25 °C, typically 5 % over temperature | [documentation, S24] |

Applying the measured warm-up shift to harmonics gives [derived, calc 1]:

| Receive frequency | Mean drift | Time to cross 3 kHz | Movement in a 1.28 s tone |
|---:|---:|---:|---:|
| 137.5 kHz | 1.7 Hz/s | 29 min | 2 Hz |
| 1.9 MHz | 23 Hz/s | 2 min | 30 Hz |
| 7.1 MHz | 88 Hz/s | 34 s | 112 Hz |
| 14.1 MHz | 174 Hz/s | 17 s | 223 Hz |
| 145 MHz | 1.8 kHz/s | 1.7 s | 2.3 kHz |

These are averages over one lamp's warm-up. Drift is faster at the start and
near zero after an hour. Whether that lamp has usable harmonics at 7 or
145 MHz was not measured.

### 3.4 Supplies that lock to the mains

Sandrolini and Mariscotti describe the emission of mains supplies as a line
spectrum spaced at 100 Hz, because switching restarts at each zero crossing
[measured, S10, S11]. When they changed the mains frequency by 10 mHz, the
100 Hz spaced components moved with it. Components from other sources did not
move. That is a direct test of origin.

So one switching harmonic can appear as a **comb with 100 or 120 Hz spacing**,
moving with the grid. In one case ten such lines within 1 kHz raised the
reading by 20 dB, as expected if they add in step [measured, S11].

### 3.5 Deliberate frequency spreading

- **Small supplies.** The TinySwitch-III controller runs at 132 kHz and sweeps
  8 kHz peak to peak, 1,000 times a second [documentation, S23]. Harmonic 54
  at 7.1 MHz is then spread over about 430 kHz. If the sweep were exactly
  periodic, it would form lines 1 kHz apart, each about 26 dB below the
  unspread line [derived, calc 3]. Two or three would fall in a 3 kHz passband.
- **Computer clocks.** One study gives the example of a 333 MHz memory clock
  swept across 1 MHz in 100 µs [documentation, S14]. For an assumed 0.5 % spread at 33 kHz, the
  lines at 145.9 MHz are 33 kHz apart and about 13 dB down. The chance that
  one falls inside a given 3 kHz is about 9 % [derived, calc 4].
- **The benefit is defined for test receivers.** Spreading lowers readings in
  9 or 120 kHz test bandwidths. It does not reduce total energy. A technical
  note reports 10 to 15 dB lower peaks in 9 kHz and 5 to 7 dB in 120 kHz for
  one converter [documentation, S26].

### 3.6 Level and reach

- **LED street lights, Romania.** At 10 m: 63.8 dBµV/m at 43.67 MHz, more than
  30 dB over the limit, and 35.2 dBµV/m at 172 MHz [measured, S15]. Detector:
  peak, which reads higher than the quasi-peak detector behind the limit. All
  three lamps tested in the laboratory exceeded the limit between 30 and
  300 MHz. All three passed below 30 MHz.
- **LED lamps near airports.** An ICAO information paper reportedly found
  about 50 dBµV/m typical and 60 dBµV/m maximum below 100 MHz, with emission
  up to 200 MHz [second-hand, search extract; the file refused access, N1].
- **Household wiring.** Dutch work found the strongest link between HF noise
  and the number of homes within 200 to 300 m. It supports many weak sources
  over one near source. See
  [the MF and HF review](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md).

Dimmers and older controls belong to type 1 in section 3.1. They switch once
per half cycle and give broadband pulses locked to the mains. No separate
measured spectrum of a dimmer or compact fluorescent lamp was opened, beyond
the 40 to 50 kHz switching range quoted for three lamps in S4.

## 4. Solar, chargers and motor drives

### 4.1 Solar installations

Kroner and colleagues made 570 spectra of 34 system combinations at one
building in Borlänge, Sweden: 150 kHz to 30 MHz, loop antenna, 10 m
[measured, S12].

- With an optimiser on each panel: 216 peaks above the highest background and
  20 above the limit line. A plain string inverter in the same layout: 22 and 6.
- Optimiser systems showed a repeating 200 kHz pattern, strongest at 3.2 to
  6.4 MHz and 12.6 to 21.2 MHz. No plain inverter did.
- Glass-glass panels increased emission between 6 and 15 MHz.
- The authors conclude that properly installed string inverters are unlikely
  to disturb radio.

An experienced operator recorded the fine structure [operator report, S13]:

- Each optimiser emits its own narrow carrier. The mean spacing was
  199.9901 kHz, 49.5 ppm below 200 kHz. Clusters therefore sit 356 Hz below
  the exact multiple at 7.2 MHz and 703 Hz below at 14.2 MHz [calc 5].
- On the lower bands, carriers lay within about 500 Hz of each other. They
  looked mostly unmodulated, with some low-rate data.
- With two nearby systems running, 7.2 MHz read −67 dBm on the carriers and
  −78 dBm between them, against −84 dBm or less with both off. The bandwidth
  was that of the operator's receiver.
- Between carriers was a noise-like floor, modulated at the mains rate. He
  attributes it to spread-spectrum switching.
- He heard clusters by ionospheric propagation, at frequencies with no nearby
  source. They disappeared at night.

ARRL lists inverter switching at 18 to 60 kHz and optimisers at 39 to 200 kHz,
with harmonics into low VHF [documentation, S21].

### 4.2 Vehicle charging and wireless power

Report ITU-R SM.2451 covers wireless vehicle charging at 19 to 21, 55 to 65
and 79 to 90 kHz, at 1 to 120 kW [standard, S17].

- Frequency stability is recorded as not standardised. Three modes are listed:
  fixed, a set of discrete frequencies, or **tuned during use** for efficiency.
- Harmonics were measured well into the medium-wave band. The 10th harmonic of
  85.68 kHz was 5.3 dBµA/m at 4.3 m in the case cited as worst.
- The amateur study asks for −45.5 dBµA/m at 300 kHz, falling 8 dB per decade
  to −61.5 dBµA/m at 30 MHz (10 m, 10 kHz bandwidth). It would relax this by
  about 20 dB if all chargers shared one tightly held frequency.
- The report says wideband noise from these systems had not been studied.

No measured line width or drift was found for vehicle chargers of either kind.

### 4.3 Variable-speed motors

One operator traced interference to a furnace blower and an air conditioner.
The blower gave bands about 18 kHz apart. The outdoor unit added bands about
35 kHz apart, only while running [operator report, S27]. Duty therefore
follows heating and cooling demand. No calibrated study was opened.

## 5. Wired data: VDSL and power-line communication

- **VDSL looks like noise with a step.** Ofcom measured a step of about 15 dB
  near 3.7 MHz on one amateur's own antenna. At the foot of a telegraph pole
  it measured about 20 dB between 4 and 5.1 MHz [measured, S18]. Within 3 kHz
  there is no line to notch and no impulse to blank [review inference].
- **It has hidden periodicity.** The RSGB report uses the repeated section
  between symbols, at about 4,000 symbols per second, to identify it
  [second-hand, search extract, N2]. Symbols of 250 µs are far shorter than a
  16 ms look, so a tone detector sees near-Gaussian noise [review inference].
- **The parties disagree on harm.** Ofcom found no evidence of harmful
  interference in 2017. A later joint exercise accepted that VDSL wiring can
  affect HF reception [second-hand, search extract, N2, N3].
- **Power-line communication is less well covered here.** G3 systems use
  bursts of multicarrier signal at 3 to 500 kHz that span many mains cycles
  [measured context, S7]. HomePlug-type systems use roughly 2 to 86 MHz with
  notches at amateur bands [from memory, unverified]. No measured burst
  length, duty or notch depth was opened. This is a real gap.

## 6. Power lines

### 6.1 Gap discharges

A gap forms between loose or corroded metal parts. It breaks down when the
voltage is high enough, several times around each voltage peak
[S9; also S19].

- **Timing.** 100 or 120 bursts per second. The two half cycles often differ.
  In one steady source at 3.8 MHz, about seven pulses were spread over roughly
  4 ms of each half cycle [read from plot, S9]. Others were erratic, started
  or stopped abruptly, or were active in one half cycle only.
- **Pulse length.** A laboratory spark lasted about 3 ns in its main part and
  had vanished after about 6 ns [second-hand, via S9]. The spectrum is flat
  across any receiver passband.
- **Bandwidth law.** Average of 20 measurements at three places
  [measured, S9; comparison calc 8]:

  | Bandwidth change | Measured | Pulse law, 20 log | Noise law, 10 log |
  |---|---:|---:|---:|
  | 3 to 10 kHz | 10.2 dB | 10.5 | 5.2 |
  | 3 to 30 kHz | 19.7 dB | 20.0 | 10.0 |
  | 3 to 100 kHz | 30.1 dB | 30.5 | 15.2 |
  | 3 to 300 kHz | 37.1 dB | 40.0 | 20.0 |

- **Frequency.** Energy continued to at least 235 MHz at one site. The study
  found that the old CCIR curve fitted at low HF but was too low above it. Its
  antennas were directional and aimed at active sources, so this is a
  conditional worst case.
- **UHF.** The uGMRT radio telescope in India reports power-line bursts 10 to
  20 dB above system noise, typically every 10 ms, significant in its bands 2
  to 4 [measured, S28]. Its filter typically removes 4 to 5 % of
  samples in band 2 and 0.5 to 1.5 % in band 4. Those shares include a little
  ordinary noise.
- **Distance.** ARRL suggests a source audible at 440 MHz is probably within
  about a quarter mile [documentation, S19].
- **137 MHz.** Noise 15 to 20 dB higher appeared beside a distribution pole.
  It did not appear near a high-voltage transmission line [measured, S16].

**Weather works in opposite directions.** Gap noise often weakens in rain or
humidity [documentation, S19]. Corona on high-voltage lines rises in bad
weather, by 10 to 30 dB in one summary [second-hand, search extract, N4].
Corona falls faster with frequency and mainly concerns LF and MF
[from memory, unverified].

### 6.2 What a burst does inside short transforms

Take the 4 ms burst per half cycle above as an example [derived, calc 6]:

| Look length | Ripple in burst energy, 50 Hz | Ripple, 60 Hz |
|---:|---:|---:|
| 16 ms | 3.0 dB | 0.4 dB |
| 20 ms | 0 dB | 1.5 dB |
| 32 ms | 0.7 dB | 0.4 dB |
| 50 ms | 0 dB | 0 dB |

So gap noise raises almost every 16 ms look by a similar amount. Discarding
whole looks gains little. The quiet gaps lie **within** the look.

Those gaps vanish after narrow filtering. Seven pulses per half cycle fill
about 23 to 28 % of the time in 3 kHz, but all of it in 500 Hz [calc 7].

## 7. Mains harmonics and the audio range

The [sub-9 kHz noise review](../../../highFidelity-triple_Robust_Modem/Fable-5.2/12-sub9khz-noise.md)
(section 7 there) already covers levels at remote sites, grid frequency
statistics, ripple-control tones and railways. The points needed here:

- **How high harmonics reach.** A polar research receiver needed notches on
  odd 50 Hz harmonics from about 950 to 4,050 Hz, updated every 5 s. Harmonics
  of 0.9 and 1.86 kHz were still plotted 2 km from a rural line.
- **How far they move.** Harmonic n moves n times as far as the grid. Standard
  deviation near 3 kHz is about 1.1 Hz in continental Europe and 0.9 Hz in the
  western United States. Small island grids move several times more.
- **Consequence for looks.** In a 16 or 32 ms look the comb stands still. A
  transform of only 0.2 to 0.3 s already resolves the movement near 3 kHz. One
  of 2 to 3 s does so near 300 Hz [derived, calc 12].
- **How many lines.** 2 kHz of audio holds 40 harmonics of 50 Hz or 33 of
  60 Hz. If only odd ones are strong, about half that [derived, calc 12].
- **They share one unknown.** Every true harmonic follows from one frequency.
  Ripple-control tones and converter products do not.
- **Two routes.** Hum may arrive by antenna or by audio wiring. In the second
  case it stays at fixed audio frequencies when the radio is retuned.

Between 2 and 150 kHz the main sources are the switching fundamentals of
section 3. The lamps in S4 had their strongest single components between about
10 and 45 kHz, up to 0.7 mA. Emission from several lamps partly circulates
between them, so it does not simply add on the supply wiring [measured, S4].

## 8. Digital equipment and UHF devices

### 8.1 Computers

Georgia Tech measured emissions close to a desktop, laptops and a phone
[measured, S14, S29]:

- **Voltage regulators:** 200 to 500 kHz and harmonics. The line has a
  Gaussian-like shape because simple oscillators set the frequency. One laptop
  regulator at 383 kHz moved 2.3 kHz with program activity. The movement
  doubled and tripled at its second and third harmonics.
- **Memory refresh:** multiples of 128 kHz on most machines, 132 kHz on one.
  Very stable, because a crystal times it. **Weaker** when memory is busy.
- **Memory clocks:** hundreds of megahertz, deliberately spread.

One computer therefore produces stable lines, wandering lines and spread
clocks at once. Their strength changes with software load, including the load
of the receiver program itself [review inference].

### 8.2 Near 145 MHz

- **137 MHz, Colorado, 32 kHz bandwidth.** A telecommunications switch put a
  continuous tone in the passband. Several business sites had constant
  narrowband components. Of two computers at 3 m, one was noisy and one nearly
  quiet [measured, S16].
- **147 MHz.** A computer monitor gave a signal every 240 kHz across the whole
  2 m band [operator report, S20].
- **Starlink, first generation.** Lines at 125, 135, 150 and 175 MHz, each
  within one 12.2 kHz channel, and a 50 kHz comb on 17 of 46 lower satellites.
  Levels reached about 500 Jy [measured, S22]. The authors link 125 and
  175 MHz to a 25 MHz oscillator. The newer v2-Mini satellites lacked those
  lines but emitted broadband noise up to 32 times stronger [measured, S30].
  - A small station would receive about 2 dB-Hz with an isotropic antenna and
    14 dB-Hz with 12 dBi, assuming 600 K [derived, calc 10]. This does not
    explain a 30 dB line. It could matter with a large array.
- **Occupied share.** LOFAR in the Netherlands flagged 3.2 % of 0.76 kHz by
  1 s cells at 115 to 163 MHz, and 1.8 % at 30 to 78 MHz [measured, S31]. This
  includes licensed transmitters. If cells were independent, about 12 % of
  3 kHz passbands would contain a flagged cell at VHF [derived, calc 9]. They
  are not independent, and LOFAR sites are quieter than homes.
- **Strength distribution.** LOFAR interference followed a power law with
  exponent about −1.5 [measured, S32]. There is no typical strength: rare,
  very strong lines are part of the same population.

### 8.3 Near 435 MHz

- Short-range devices share 433.05 to 434.79 MHz [second-hand, search extract].
  Occupancy data were found for 868 MHz only: mostly below 1 % in one Warsaw
  campaign, with 20 to 30 % for shopping areas in another source
  [second-hand, search extract, N5]. These must not be transferred to 433 MHz.
- At 402.5 MHz in Colorado, median noise was close to receiver noise, but
  business areas had pulses during working hours [measured, S33].
- No measured line density or stability at 435 MHz was found.

## 9. The JO-97 line, checked against these source types

The [field study](../../../satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/interference.md)
lists the strongest audio bin every 0.5 s and archives the audio. Three checks
were made on that record [derived, calc 11, 13 and 14].

- **The average is steady.** The fitted slope was 0.02 Hz/s for JO-97 and
  0.04 Hz/s for TO-108. Both are within the fit error of about 0.03 Hz/s. A
  supply drifting as in section 3.3 would have moved about 100 kHz in a minute.
- **Single readings scatter.** At an unchanged dial setting the peak moved
  with a standard deviation of 8.5 and 7.3 Hz. Neighbouring readings were
  unrelated. A pure tone 30 dB above the background would vary by under 1 Hz.
- **The line is wide.** In the archived second clip, 31 % of the line power
  was within 3 Hz of the peak, 54 % within 10 Hz and 75 % within 21 Hz. The
  simulated pure tone, with similar dial steps, gave 96, 96 and 97 %.

What this favours or weakens [review inference]:

| Candidate | Fit |
|---|---|
| Free-running supply harmonic | Weak: far too steady on average |
| Swept or spread clock | Weak: far too narrow |
| Clean crystal clock harmonic or receiver spur | Weak as a pure line, unless something broadened it |
| Crystal-based source with noise or data modulation | Possible |
| Distant carrier received by scatter, for example from aircraft | Possible |
| Steady line broadened inside the remote receiver | Possible; other signals in the same recording would show it |

Limits: one receiver, about 80 s per pass, a 4-bit audio codec and unknown
receiver oscillator noise. The control copied typical dial steps, not their
exact times. The two bright lines may not share a cause.

This matters for filtering. A line some tens of hertz wide changes phase and
strength within a few tens of milliseconds. Subtracting a fitted sine over a
second would remove little. A notch or weight tens of hertz wide can work, as
the replay showed.

## 10. Measured noise statistics and why they disagree

The [MF and HF review](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md)
(section 7 there) compares P.372 with German, Dutch, British, Norwegian,
Canadian, Japanese and American campaigns. It covers ENAMS, RSGB, Leferink and
Wagstaff and Merricks. Only the points about method and VHF are added here.

| Study | Bandwidth and statistic | Treatment of lines |
|---|---|---|
| Germany, SM.2155 | 100 Hz rms, lowest 20 % | Frequencies chosen to avoid them [S2] |
| Netherlands 2019 | 500 Hz, converted to 2.7 kHz assuming Gaussian noise | Narrowband interference classed separately |
| ENAMS | 300 Hz bins, 1 s rms | Floor from the minimum bin or 20 % point |
| NTIA 1998, 137 MHz | 32 kHz | Kept: constant tones appear in the amplitude statistics [S16] |
| NTIA 2011, VHF and UHF | 1.16 MHz | Channels chosen after a survey [S34] |

**VHF medians, dB above thermal noise.** NTIA 2011 used a 4 kHz filter for this
comparison, business hours, and only two sites per class [measured, S34]:

| Frequency | Residential measured | Model | Business measured | Model |
|---:|---:|---:|---:|---:|
| 112.5 MHz | 17.8 | 15.7 | 28.1 | 20.0 |
| 221.5 MHz | 8.9 | 7.5 | 15.5 | 11.8 |

At 137 MHz in 1996 and 1997, NTIA found 18.0, 6.0 and 6.3 dB for business,
residential and rural sites, against 17.6, 13.3 and 8.0 dB in the older model
[measured, S16]. So business noise was level with or above the model. The
residential results point in opposite directions in the two studies.

**Why results differ** [review inference]: choice of frequency, statistic,
antenna, distance to homes, and whether lines and impulses were removed. A
floor taken from the quietest 20 % of bins is blind to lines by design.

**Impulsive share.**

- NTIA found pulses wider than its filter by far the most common non-Gaussian
  type at 137 MHz. Events narrower than the filter were usually hours apart
  [measured, S16].
- Two examples in SM.2155 had bursts for 0.63 % and 10.49 % of the time. One
  source repeated every 20 ms [measured, S2].
- No study opened gives the share of time or channels containing lines, for
  homes, at the resolution of this modem.

## 11. Table of sources

Levels depend on distance, bandwidth and detector. "Not found" means this
review's searches did not find a measurement.

| Source | Line width | Drift | Periodicity | Duty | Level, with conditions |
|---|---|---|---|---|---|
| LED or small supply, free-running | Over 2 kHz near 45 kHz for one lamp; grows with harmonic number | −4 % in a 60 min warm-up; 35 to 40 kHz over about 30 h | Harmonics of 12 to 217 kHz; envelope 100 or 120 Hz | Often part of each half cycle; hours per day | Under 4 mV typical, 40 mV maximum on wiring |
| LED lamp swept within the cycle | No stable line; about 40 to 70 kHz sweep | Repeats each half cycle | 100 or 120 Hz | Milliseconds per half cycle | 63.8 dBµV/m at 43.67 MHz, 10 m, peak, one street-light system of unknown sweep type |
| Supply locked to the mains | Comb, 100 or 120 Hz spacing | Follows the grid | 100 or 120 Hz | Continuous | Not found as a field |
| Supply with built-in jitter | 6 % of the frequency | Follows the oscillator | 1 kHz sweep in one family | Continuous under load | About 26 dB lower per line at 7 MHz [derived] |
| Solar optimisers | Narrow; dozens within about 500 Hz | Crystal class; cluster mean −49.5 ppm | Every 199.99 kHz | Daylight | About −67 dBm at 7.2 MHz against −84 dBm or less, home antenna, two nearby systems |
| Solar string inverter | Not found | Not found | 18 to 60 kHz | Daylight | 22 peaks above background at 10 m, one layout |
| Wireless vehicle charging | Not found | May be tuned in use | 19 to 90 kHz | Hours | 5.3 dBµA/m, 10th harmonic, 4.3 m |
| Motor drive | Bands, width not given | Not found | About 18 and 35 kHz | Follows heating or cooling | Not calibrated |
| VDSL | Noise-like over megahertz | None | About 4 kHz symbol rate | Continuous | Step of 15 dB on a home antenna, 20 dB at a pole |
| Power-line gap | Broadband to VHF and UHF | None | 100 or 120 Hz, uneven bursts | About half the time as bursts in one example | 10 to 20 dB above system noise at uGMRT |
| Corona | Broadband, mainly LF and MF | None | Mains cycle | Continuous; worse in wet weather | +10 to 30 dB in bad weather [second-hand] |
| Mains harmonics | Set by grid movement | sd 1 Hz near 3 kHz | 50 or 60 Hz | Continuous | See the sub-9 kHz review |
| Computer regulator | Gaussian-like, kilohertz | 2.3 kHz with load at 383 kHz | 200 to 500 kHz | While on | Near-field only |
| Memory refresh and other crystal clocks | Narrow | Parts per million | 128 kHz; 25 MHz and others | While on; varies with activity | Near-field only |
| Spread clock | 0.5 % or so | Fixed pattern | Tens of kilohertz | While on | 9 to 18 dB lower per line, 50 to 435 MHz [derived] |
| 433 MHz devices | Not measured here | Not found | Irregular bursts | Not found at 433 MHz | Not found |

## 12. What the evidence favours or rules out

All of this section is [review inference]. It is not a filter design.

| Class | Members | What can separate it from a hopping tone |
|---|---|---|
| Steady lines | Crystal clocks, optimisers, receiver spurs | Staying put longer than one tone; often several at once |
| Wandering lines | Free-running supplies, regulators | Smooth movement; faster at higher harmonics |
| Mains-locked combs | Hum, mains-locked supplies | One shared frequency for all lines |
| Mains-rate pulses | Gaps, dimmers, swept lamps | Timing within the cycle, wide bandwidth |
| Stationary noise-like | VDSL, many distant supplies | Only spectral shape; no filter restores the lost margin |

1. **No single operation covers all classes.** Line rejection does nothing for
   pulses. Blanking does nothing for steady lines.
2. **Order matters.** Strong lines hide pulses from an amplitude threshold.
   Strong pulses ring in narrow notches. The sub-9 kHz literature reports both
   effects. Which goes first depends on which is stronger.
3. **Do pulse work in the widest bandwidth available.** From 3 to 30 kHz, gap
   pulses gained about 10 dB on Gaussian noise. Web receiver audio of a few
   kilohertz has already lost that.
4. **Expect several lines.** One or two fixed notches would not handle an
   optimiser cluster or a comb.
5. **Learning time has two limits.** It must exceed the wanted tone, and be
   shorter than the time the interferer takes to leave the bin. At 7 MHz a
   warming supply moves 112 Hz in 1.28 s. For long tones at HF there may be no
   setting that meets both.
6. **Long-hold profiles are exposed.** A crystal line and a tone held for many
   seconds look alike. So does a mains harmonic below 9 kHz. The search must
   not rely on persistence alone there.
7. **The mains phase is a usable clue.** It can be measured from the signal.
   Half-cycle timing separates two large classes from everything else.
8. **Filtering cannot certify quiet.** Several sources start, stop or fade
   with sun, load, weather or motor cycles. A change in interference can
   coincide with the end of a message.

Severity in a narrow passband:

| Severity | Situation |
|---|---|
| Moderate | One steady line, or Gaussian noise raised 5 to 15 dB |
| Adverse | Several drifting lines with 100 or 120 Hz modulation |
| Severe | An optimiser cluster filling 500 Hz, or a near gap source 10 to 20 dB above noise |
| Worst | Strong lines and strong pulses together, enough to move the receiver's gain control |

The last row combines effects documented separately. No source opened here
measured them together.

## 13. What this review does not establish

- The origin of the JO-97 or TO-108 lines, or that they share one.
- Line density or stability at 145 or 435 MHz in homes.
- Radiated level against distance for any class of supply.
- Actual harmonics of the lamps in S3 and S4 above 150 kHz. The drift table
  assumes harmonics follow the fundamental exactly.
- How common swept lamps are. Three of four is one laboratory's selection.
- Burst timing, duty or notch depth of power-line communication.
- That any filter improves decoding.

## 14. Searches not run

Sixteen web searches were made, one over the guideline. Not searched:

- power-line communication notches and duty at amateur bands (HomePlug, G3, PRIME)
- wired vehicle chargers and battery chargers, 2 to 150 kHz and above
- plasma and HDMI displays, Ethernet at 125 MHz multiples, USB at 435 MHz
- 433 MHz occupancy from regulators' own monitoring
- wind turbines, electric fences, railways and vehicle ignition
- aircraft scatter widths at 145 MHz, relevant to section 9

## 15. Sources

How each was read is stated. DOIs are given only where seen on the source.

- **S1.** ITU-R, Recommendation P.372-18, *Radio noise*, 2026. [itu.int](https://www.itu.int/rec/R-REC-P.372/en). Opened, Part 6.
- **S2.** ITU-R, Report SM.2155, *Man-made noise measurements in the HF range*, 2009. [PDF](https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-SM.2155-2009-PDF-E.pdf). Opened in part.
- **S3.** Espín-Delgado, Rönnberg, Bollen, "Uncertainties in the Quantification of Supraharmonic Emission: Variations over Time", ICREPQ/RE&PQJ 18, 2020. [Page](https://repqj.com/index.php/repqj/article/view/657). Opened.
- **S4.** Singh, *Characterizing Light Output Variations from Solid State Lighting Due to High Frequency Electromagnetic Interference*, PhD dissertation, Clemson University, 2017. [TigerPrints](https://tigerprints.clemson.edu/all_dissertations/1946). Opened in part, chapters 1 and 3.
- **S5.** Cortés, Díez, Cañete, López, "Analysis of the Periodic Impulsive Noise Asynchronous with the Mains in Indoor PLC Channels", IEEE ISPLC, 2009. [Author copy](https://www.plc.uma.es/articulos/Analysis_of_the_Periodic_Impulsive_Noise_Asynchronous_with_the_Mains_in_Indoor_PLC_Channels.pdf), read through the Internet Archive. Opened.
- **S6.** Cortés, Díez, Cañete, Sánchez-Martínez, "Analysis of the Indoor Broadband Power-Line Noise Scenario", IEEE Trans. EMC 52(4), 849, 2010. doi:10.1109/TEMC.2010.2052463. Opened (author copy).
- **S7.** Nieman, Lin, Nassar, Waheed, Evans, "Cyclic Spectral Analysis of Power Line Noise in the 3–200 kHz Band", ISPLC, 2013. [Draft](https://users.ece.utexas.edu/~bevans/papers/2013/PLCcyclic/cyclicPLCnoiseISPLC2013Draft.pdf). Opened.
- **S8.** Han, Stoica, Kaiser, Otterbach, Dostert, "Noise Characterization and Emulation for Low-Voltage Power Line Channels between 150 kHz and 10 MHz", KIT Scientific Working Papers 48, 2016. [PDF](https://publikationen.bibliothek.kit.edu/1000056745/3869734). Opened in part.
- **S9.** Hodge, *A Comparison Between Power Line Noise Level Field Measurements and Man-Made Radio Noise Prediction Curves in the High Frequency Radio Band*, thesis, Naval Postgraduate School, 1995. [Archive](https://archive.org/details/acomparisonbetwe109457457). Opened; poor scan, two figures read by eye.
- **S10.** Mariscotti, Sandrolini, Pasini, "Variability caused by Setup and Operating Conditions for Conducted EMI of Switched Mode Power Supplies over the 2–1000 kHz Interval", IEEE Trans. Instrum. Meas. 71, 2022. doi:10.1109/TIM.2022.3162291. Opened (accepted copy).
- **S11.** Sandrolini, Mariscotti, "Impact of Short-Time Fourier Transform Parameters on the Accuracy of EMI Spectra Estimates in the 2–150 kHz Supraharmonic Interval", manuscript dated 2021. [Copy](https://cris.unibo.it/retrieve/d5b784c2-4337-46ba-b406-adffaf1d84ea/EPSR-D-20-01146_R1_%20%28002%29.pdf). Opened in part.
- **S12.** Kroner, Lundgren, Augusto, Bollen, "Radiated Electromagnetic Emission from Photovoltaic Systems—Measurement Results: Inverters and Modules", Energies 17, 1893, 2024. doi:10.3390/en17081893. Opened.
- **S13.** KA7OEI's blog, articles on SolarEdge interference, including [September 2025](https://ka7oei.blogspot.com/2025/09). Opened.
- **S14.** Callan, Zajić, Prvulovic, "FASE: Finding Amplitude-modulated Side-channel Emanations", ISCA, 2015. [PDF](https://faculty.cc.gatech.edu/~milos/Papers/2015_ISCA_FASE.pdf). Opened in part.
- **S15.** Bejenaru, Lunca, David, "Characterization of the Electromagnetic Interferences due to a Public Lighting System", IMEKO TC4, 2017. [PDF](https://imeko.org/publications/tc4-2017/IMEKO-TC4-2017-043.pdf). Opened.
- **S16.** NTIA Report 98-355, *Man-Made Noise in the 136 to 138-MHz VHF Meteorological Satellite Band*, 1998. [Page](https://its.ntia.gov/publications/details?pub=2386). Opened in part.
- **S17.** ITU-R, Report SM.2451-0, *Assessment of impact of wireless power transmission for electric vehicle charging on radiocommunication services*, 2019. [PDF](https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-SM.2451-2019-PDF-E.pdf). Opened in part.
- **S18.** Ofcom, *Analysis of BT Openreach VDSL* (redacted), 2017. [Page](https://www.ofcom.org.uk/spectrum/interference/spectrum-assurance-analysis-of-bt-openreach-vdsl). Opened, archived copy.
- **S19.** ARRL, [Power Line Noise FAQ](https://www.arrl.org/power-line-noise-faq). Opened.
- **S20.** ARRL, [Computers](https://www.arrl.org/computers), sound samples with notes. Opened.
- **S21.** ARRL, [Solar](https://www.arrl.org/solar). Opened.
- **S22.** Di Vruno et al., "Unintended electromagnetic radiation from Starlink satellites detected with LOFAR between 110 and 188 MHz", A&A, 2023. [arXiv:2307.02316](https://arxiv.org/abs/2307.02316). Opened in part.
- **S23.** Power Integrations, *TNY274-280 TinySwitch-III Family* data sheet. [PDF](https://www.power.com/sites/default/files/documents/tinyswitch-iii_family_datasheet.pdf). Opened in part.
- **S24.** Texas Instruments, *UC3842* family data sheet, SLUS223H. [PDF](https://www.ti.com/lit/ds/symlink/uc3842.pdf). Opened in part.
- **S25.** Texas Instruments, *UCC28740* data sheet. [PDF](https://www.ti.com/lit/ds/symlink/ucc28740.pdf). Opened in part.
- **S26.** Texas Instruments, application note SNVA974 on spread spectrum. [PDF](https://ti.com/lit/pdf/snva974). Opened in part.
- **S27.** Hillson (KM4LHZ), *Resolving Furnace and A/C RFI Problems: Lessons Learned*, slides, 2017. [PDF](https://www.arrl.org/files/file/Technology/Solving%20Furnace%20and%20AC_RFI_KM4LHZ_v9.pdf). Opened in part.
- **S28.** Buch, Kale, Muley, Kudale, Ajithkumar, "Real-time RFI Filtering for uGMRT: Overview of the Released System and Relevance to the SKA", J. Astrophys. Astr., accepted 2022. [arXiv:2301.07402](https://arxiv.org/abs/2301.07402). Opened in part.
- **S29.** Prvulovic, Zajić, Callan, Wang, "A Method for Finding Frequency-modulated and Amplitude-modulated Electromagnetic Emanations in Computer Systems", IEEE Trans. EMC 59(1), 34–42, 2017. [PDF](https://faculty.cc.gatech.edu/~milos/Papers/2017_TEMC_FindModSideChan.pdf). Opened in part.
- **S30.** Bassa et al., "Bright unintended electromagnetic radiation from second-generation Starlink satellites", A&A, 2024. [arXiv:2409.11767](https://arxiv.org/abs/2409.11767). Abstract and extracts read.
- **S31.** Offringa et al., "The LOFAR radio environment", A&A, 2012 preprint. [arXiv:1210.0393](https://arxiv.org/abs/1210.0393). Opened in part.
- **S32.** Offringa et al., "The brightness and spatial distributions of terrestrial radio sources", 2013. [arXiv:1307.5580](https://arxiv.org/abs/1307.5580). Abstract and extracts read.
- **S33.** Achatz, Dalke, *Man-Made Noise Power Measurements at VHF and UHF Frequencies*, NTIA Report 02-390, 2001. [PDF](https://its.ntia.gov/publications/download/TR-02-390.pdf). Opened in part.
- **S34.** Wepman, Sanders, *Wideband Man-Made Radio Noise Measurements in the VHF and Low UHF Bands*, NTIA TR-11-478, 2011. [Page](https://its.ntia.gov/publications/details?pub=2553). Opened in part.

## 16. Sources named but not opened

- **N1.** ICAO information paper on LED lamps and VHF, 2018. The site refused the download.
- **N2.** RSGB, *VDSL Ofcom final report v2*, 2019. The archived copy was cut short and unreadable. Search extracts only.
- **N3.** Ofcom's page on the later VDSL work. Search extract only.
- **N4.** Corona summaries, including NRAO VLA Electronics Memo 211. Not retrieved.
- **N5.** LoRa and 868 MHz occupancy studies. Search extracts only.
- Zimmermann and Dostert, IEEE Trans. EMC 44(1), 249–258, 2002: origin of the usual noise classes. Cited in S5.
- Swiss regulator's study of nine solar sites. Named in a search extract.
- HB9AZO's report on optimisers. The link returned an error.
- Fockens' thesis (Twente, 2023). Already recorded as unavailable in the MF and HF review.

## 17. Contradictions and doubts

**Between sources**

- **Solar.** The Swedish study clears string inverters. ARRL lists them as a
  source up to low VHF. The study used recommended layouts.
- **LED lamps.** The Romanian lamps passed below 30 MHz and failed badly above
  it. Operators mostly complain about HF. Different lamps and different
  detectors may explain both.
- **"Asynchronous" supplies.** Older classes call supply pulses unrelated to
  the mains. The Málaga work shows that the trains keep fixed places in the
  cycle, though the pulses inside them do not.
- **P.372.** NTIA 2011 is above the model at VHF. NTIA 1998 is below it for
  homes. Site counts are small in both.
- **Spread clocks.** Compliance figures suggest a 10 to 15 dB benefit. For a
  narrow receiver the effect is either no line at all or a weaker one.

**With the brief**

- The brief calls the JO-97 line steady and narrow. Its mean is steady, but it
  is tens of hertz wide in the archived audio (section 9).
- It gives roughly 25 dB in a 64 ms transform. The field study gives about
  30 dB in 0.5 s windows. A pure tone should gain about 9 dB between the two,
  not 5. That agrees with a widened line, though the two medians were not
  computed alike.
- The request groups lighting supplies with birdies. The evidence splits them
  into drifting lines, combs, swept pulses and spread noise.
- The interference seen so far was off the expected tone spacing. That will not
  always hold. A 120 Hz comb lies within 5 Hz of the first pair of 62.5 Hz
  tone steps, and optimiser clusters fill many positions.

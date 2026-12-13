# Local slope, not tolerance, sets oscillator slew

12 December 2026. Built from two evidence reviews read in full ([review-quartz-thermal-physics][quartz], the main input, and the later gap-closing [review-recent-literature-thermal-dynamics-and-device-drift][recent]) and cross-referenced to the theoretical [thermal-slew model][model]; no new web research was done. Temperature rates in real environments are in [note 20][note20]. The planner's allowances are judged in [note 50][note50], not here.

A reference oscillator's frequency moves mainly because its temperature moves. For a steady ramp the rate is **the local frequency–temperature slope times the temperature rate at the resonator**: 1 ppm/°C at 1 °C/min is 16.7 ppb/s. The ppm tolerance on the label does not fix that slope. A common AT-cut crystal can carry anything from 0.05 to about 2 ppm/°C at room temperature and still meet ±50 ppm. Measured lots give **0.2–0.3 ppm/°C near room temperature** (32 canned oscillators, 13 GNSS-module crystals), about 0.7 ppm/°C on two units of another lot, and 0.3–1.15 ppm/°C at −40 and +85 °C (0.6–1.15 for the 32-oscillator lot alone). A 32 kHz tuning fork twenty degrees from its turnover has 0.8–1.6 ppm/°C, a ceramic resonator about 10 ppm/°C, a ±0.5 ppm quartz TCXO at most 0.1 ppm/°C by specification and a miniature OCXO 2 ppb/°C, so one 1 °C/min ramp gives 0.03 to 167 ppb/s [derived: 0.002 × 16.67; 10 × 16.67]. Four things fall outside that product. Ramp onsets add a transient: a dT/dt term measured only on large 5 MHz resonators, and in a TCXO the lag between sensor and crystal, about 25 s in the one example found. Activity dips are ppm-sized kinks a few degrees wide with slopes of a few ppm/°C. Self-heating moves a canned oscillator by −150 to +500 ppb in its first 100–180 s (measured) and a crystal beside a keyed power amplifier by 125–150 ppb in the first second (patent figures only). Steps and hysteresis, from 1 ppb to 0.9 ppm, have no rate at all. The two weakest inputs are the thermal time constant of a crystal package, with one plot-level measurement, and the dT/dt coefficient of a small crystal, with none.

## Findings in brief

1. **The rule.** Slew = local slope × temperature rate at the resonator: 1 ppm/°C × 1 °C/min = 16.7 ppb/s [review-derived]. It holds for a steady ramp that outlasts the part's thermal lags.
2. **A tolerance bounds the slope loosely** (theoretical): ±50 ppm over 0–50 °C allows 2.05 ppm/°C at 25 °C, ±20 ppm allows 0.63–0.85, and the best cut has 0.06–0.35.
3. **Measured AT slopes near room temperature:** 0.08–0.3 ppm/°C in four data sets, 0.6–0.8 in one (two units). At −40 and +85 °C: 0.3–1.15.
4. **Other resonators.** Tuning fork: 0–0.4 ppm/°C at 25 °C, 0.7–1.6 at 10 or 40 °C, 4.1–5.6 at −40 °C by datasheet; one part type measured at half its datasheet coefficient. Ceramic: about 10 ppm/°C. MEMS TCXO: 2–10 ppb/°C maximum for the ±0.1–0.25 ppm grades, ±15 ppb/°C for other grades, one vendor.
5. **The dT/dt term:** −1.0 to −1.3 × 10⁻⁵ s/K on 5 MHz fifth-overtone AT resonators (167 ppb of offset per °C/min), +1 to +3 × 10⁻⁷ on SC. Unmeasured for small crystals, tuning forks and MEMS.
6. **Thermal time constants.** One plot: a canned oscillator loses three quarters of its start-up change in under 10 s, then shows 22–58 s. One patent: 25 s from sensor to crystal. No still-air figure for any crystal package.
7. **Self-heating.** Start-up of one canned oscillator per curve, read from plots: a fitted rise of 0.4 °C, −150 to +500 ppb, and mean rates [review-derived] of 2.5 ppb/s over the first 20 s at room temperature and at least 37 ppb/s over the first 10 s at the cold extreme (a lower bound from a fitted start). Transmit: 22–87 ppb/s in the first 2 s beside a +15 dBm amplifier, a vendor's bench measurement read second-hand from graphs; not measured: 25 ppb/s (assumption), 125 and 150 (patents), 600 (assumption).
8. **Activity dips:** 0.5–2.6 ppm, 1–3 °C wide, a few ppm/°C; up to three per unit in one lot of 40, 9–13 % of units in a lot of 32 on a coarser grid. Crossing one at 1 °C/min gives 50 ppb/s for 1–3 minutes [review-derived].
9. **Steps.** Micro-jumps of 1–100 ppb, 300 ppb peaks second-hand; one TCXO stepping 2 ppb every 110 s. No occurrence statistics.
10. **Quartz TCXO.** At most 0.1 ppm/°C on one datasheet, in steps of at most 2 °C; hysteresis 0.53–0.92 ppm on ten parts; estimated lag transient 5–17 ppb/s at a 1 °C/min onset.
11. **MEMS and ovens.** One MEMS TCXO is specified at ±0.02 to ±0.08 ppb/s maximum at 0.5 °C/min, which equals its static slope times the ramp. A miniature OCXO is ≤ 2 ppb/°C; 1 m/s airflow moved one OCXO by about 1 ppb.
12. **Tests are quasi-static** (0.5 °C/min, or steps of at most 2 °C). No standard was opened; no limit on rate of change was found.
13. **The model (theoretical):** slope spans a factor of 15 across plausible AT crystals; a dip under the operating point multiplies by 3–6; TCXO lag by 3–4 at onset; the dT/dt term adds 6 % to a steep crystal and ×2.9–11 to a shallow one over 1 s (3 % and ×2.7–8.6 over 10 s).
14. **Slow or small:** ageing, relaxation after soldering (0.008–0.03 ppb/s), humidity, pressure, supply, load. Orientation: 1–2 ppb per g, at once.

## How to read the figures

- **Evidence classes**, as the reviews assign them. **[P]** peer-reviewed journal. **[P] conference** (first review) and **[P-conf]** (gap review): conference paper or working-group report. **[P-tut]** expert tutorial. **[preprint]**. **[S]** standard or standards-body document. **[M]** manufacturer document or vendor-authored article. **[M-pat]** patent: illustrative numbers, not independently verified. **[C]** community bench measurement. **[A]** anecdote or forum post.
- **Number types.** Offset bound (tolerance), slope (ppm/°C), rate (ppb/s), excursion over a window, step, Allan-type deviation. A tolerance or a deviation is never used as a slew.
- **Figure reads.** "Graph read" (first review) is ±20 %; "plot" (gap review) is ±20 to 30 %.
- **[review-derived]** is arithmetic done in a review and its script ([first review][qscript], [output][qout]; [gap review][rscript]). **[derived]** is arithmetic done here, shown in place.
- **Conversion.** ppb/s = slope (ppm/°C) × rate (°C/min) × 16.67. 1 ppb/s is 0.03 Hz/s at 30 MHz.
- Rates are magnitudes for **one** reference. A link has two, in different environments.
- **Terms.** *Slew* is the rate of change of fractional frequency (ppm, 10⁻⁶; ppb, 10⁻⁹). An *XO* is a plain crystal oscillator, a *TCXO* adds a temperature sensor and a correction, an *OCXO* keeps the crystal in an oven, a *GPSDO* steers any of them to GPS. *AT-cut* is the common inexpensive orientation of the quartz plate; *SC-cut* is the stress-compensated one used in good ovens. A crystal runs on its *fundamental* mode or an *overtone*. The *inflection* is the centre of the AT cubic curve; a *turnover* is a temperature of zero slope. *MEMS* resonators are micromachined.

## Static slope: a tolerance permits 2 ppm/°C, lots show 0.1–0.8

**The slope that matters is local, and a tolerance says little about it.** Measured room-temperature AT slopes cluster at 0.1–0.3 ppm/°C with one lot at 0.7, the ends of the industrial range reach 1 ppm/°C, and non-AT time bases are steeper by up to two decades.

**The AT-cut law.** An AT crystal follows a cubic about an inflection temperature Tinv "typically between 25 °C and 35 °C": df/f [ppm] = a1(T − Tinv) + a3(T − Tinv)³. The first review uses a3 = 1.05 × 10⁻⁴ ppm/°C³ and a1 = −0.084 ppm/°C per unit of cut-angle offset, reconstructed from a patent's worked examples; the coefficients printed there are a factor of 10 off, and the angle unit is unstated ([M-pat], [US 6,522,212][us6522212]). A tutorial's curves give ≈0.086 ppm/°C per minute of arc (graph read; [P-tut], [Vig][vig]). The turnover moves 2.6 °C per minute of arc at 50–100 °C (calculated; [P] conference, [Kahan and Euler][kahan]).

**What a tolerance permits** (theoretical, [review-derived]; Tinv = 27 °C; "±S ppm over a range" read as the largest departure from the 25 °C value):

| Rated range | Best possible cut: deviation; slope at 25 °C; slope at range ends (ppm/°C) | Steepest slope at 25 °C that still meets ±10 / ±20 / ±30 / ±50 ppm | Steepest slope anywhere in range, ±20 / ±50 ppm |
|---|---|---|---|
| 0 to 50 °C | ±0.6 ppm; 0.06; 0.11–0.17 | 0.45 / 0.85 / 1.25 / 2.05 | 0.95 / 2.15 |
| −10 to 60 °C | ±1.5 ppm; 0.11; 0.24–0.32 | 0.39 / 0.68 / 0.96 / 1.53 | 0.85 / 1.71 |
| −20 to 70 °C | ±3.1 ppm; 0.17; 0.41–0.52 | 0.39 / 0.63 / 0.85 / 1.29 | 0.90 / 1.56 |
| −40 to 85 °C | ±8.6 ppm; 0.35; 0.71–1.06 | 0.39 / 0.63 / 0.83 / 1.17 | 1.24 / 1.70 |

For the narrow range the bound is close to S/25 ppm/°C; for wide ranges the cubic's end slopes dominate. A Tinv of 25–30 °C and a3 ± 5 % move the −40 to 85 °C best case between ±6.9 and ±11.5 ppm. No source gives production cut-angle tolerances, so this is a permitted window, not a distribution. The oscillator circuit adds its own coefficient through load capacitance (review inference).

**What measured AT crystals show.**

| Sample and method | Slope (ppm/°C) | Range | Class, source |
|---|---|---|---|
| 2 units shown of a 40-unit lot of 20 MHz oscillators; every 0.1 °C; graph read | −0.6 to −0.8 | 10 to 60 °C | [P] conference, [Toudret et al.][toudret] |
| 1 crystal, 13.24 MHz; graph read | ≈ −0.15 | 0 to 55 °C | same |
| 20 crystals, one unnamed maker; graph read | ≈ −0.08 | 10 to 40 °C | [M], [Rakon][rakon-pert] |
| 32 canned 25 MHz oscillators, two makers, ±25 and ±50 ppm; 2.5 °C steps, rubidium reference; plot | +1.0 to +1.15; zero; −0.2 to −0.3; zero; +0.6 to +0.9 | At −40 °C; near 0–10 °C; 25 to 40 °C; near 55–65 °C; at 85 °C | [P], [Haapala et al. 2020][haapala] |
| 13 GNSS-module crystals, screened for a smooth curve; vendor plot | Means of 0.50 to 0.67; −0.25 to −0.30; 0.33 to 0.53 [review-derived] | −40 to −10 °C; 0 to 60 °C; 70 to 85 °C | [M], [u-blox][ublox] |
| 1 phone; 3 plotted of 12 microcontroller boards; carrier offset against a chip sensor | 0.28–0.29; 0.16–0.23, apparent [review-derived] | Self-heated by 10 °C; by 26 °C | [P-conf], [Givehchian et al.][givehchian]; [preprint], [Albousayri and Hamdaoui][albousayri] |
| Statements, no unit count | Near zero at ~20 °C and about 1 at the extremes (TCXO crystal); about 0.5 outside 0 to +40 °C (32 MHz crystal) | — | [P-tut], [Vig][vig]; [M-pat], [US 10,944,359][us10944359] |

A chip sensor runs hotter and faster than the crystal, so the device figures understate the crystal's coefficient. The 32-oscillator paper's start-up figure has a slope axis from −0.4 to +1.2 ppm/°C, wider than the −0.3 read from its slope figure. A classic note warns that "< 2.5 ppm over 0–50 °C" says nothing per degree: the whole variation could occur over a small part of the range ([M], [HP AN 200-2][hp200-2]).

**Other resonators.**

| Resonator | Slope or law | Class, source |
|---|---|---|
| 32.768 kHz tuning fork | Parabola about a turnover of 20 / 25 / 30 °C (min/typ/max): −0.040 min / −0.036 typ ppm/°C² (datasheet); −0.035 (tutorial). One part type with a datasheet −0.04 measured about −0.02, and "does not exactly match a parabola" | [M], [Abracon ABS07][abs07]; [P-tut], [Vig][vig]; [P], [Elsts et al. 2018][elsts] |
| Ceramic resonator | About 10 ppm/°C over −20 to +80 °C; ±0.1 to ±0.5 % over that range, by series | [M], [Murata basics][ceralock], [Murata manual][ceralock-man] |
| SC-cut (ovens) | Within ±1 ppm over ±25 °C about an inflection near 95 °C; linear coefficient "about an order of magnitude smaller" than AT | [P-tut], [Vig][vig]; [P] conference, [IEEE SCC27 WG3][scc27] |
| MEMS, uncompensated | Up to 1 ppm/K; one design < 60 ppm over 200 °C, a mean of 0.3 ppm/°C [derived: 60 ÷ 200] | [P-conf], [Roshan et al. 2016][roshan]; [M], [SiTime TN10028][tn10028] |
| MEMS TCXO (SiT5356), at 0.5 °C/min | ±0.1 ppm grade: ±0.9 typ / ±2 max ppb/°C (−20 to 85 °C), ±1 / ±3.5 (−40 to −20 °C), ±0.9 / ±3.3 (85 to 105 °C). ±0.2/±0.25 ppm grade: ±6.4 typ / ±10 max | [M], [SiT5356][sit5356] |

Tuning-fork local slope, 2k(T − T0) with k = 0.034–0.040 ppm/°C² and T0 = 20–30 °C [review-derived]: 0–0.4 ppm/°C at 25 °C; 0–0.8 at 20 or 30 °C; 0.7–1.6 at 10 or 40 °C; 1.4–2.4 at 0 or 50 °C; 2.7–4.0 at −20 or 70 °C; 4.1–5.6 at −40 °C; 3.7–5.2 at 85 °C. With the measured −0.02 ppm/°C² the slope at 45 °C is 0.8 ppm/°C, against 1.6 from the datasheet value [review-derived].

A clock labelled only "±200 ppm" may therefore be an AT crystal, a fork-derived clock (1–5 ppm/°C away from 25 °C), a ceramic resonator (10–100 times an AT crystal) or a MEMS oscillator (review inference).

## The dT/dt term is measured only on large resonators

**A frequency offset proportional to the rate of temperature change adds to the static curve of AT crystals. It is measured on precision 5 MHz resonators and on nothing resembling a cheap crystal.** It is an offset while the temperature moves, so it adds slew only when the ramp rate changes.

- **Measured.** Δν/ν₀ = 10⁻⁹ ΔT² − 10⁻⁵ dT/dt for 5 MHz fifth-overtone AT resonators and + 10⁻⁷ dT/dt for third-overtone SC (ΔT in K from turnover, dT/dt in K/s). The fits behind them are −1.3 × 10⁻⁵ s/°C (AT, ±4 °C sinusoidal cycling at 9.2 × 10⁻⁵ to 7.4 × 10⁻⁴ Hz) and +3 × 10⁻⁷ s/°C (SC, 9.1 × 10⁻⁴ to 1.8 × 10⁻³ Hz): one resonator of each type, data credited to a 1979 paper that was not opened. For ovens the paper turns these into rate limits of 10 nK/s (AT) and 330 nK/s (SC), for a target stability the review reconstructs as 10⁻¹³ ([P] conference, [Walls 1991][walls906]).
- **Tutorial.** ã ≈ −2 × 10⁻⁷ s/K² "for a typical AT-cut resonator", units as printed. Its plot shows an AT oven oscillator reaching turnover at ≈6 min, overshooting to ≈ −1 × 10⁻⁶ at ≈7 min and not back through −10⁻⁸ until ≈13 min; SC settles at ≈6 min with no overshoot (illustrative, graph read; [P-tut], [Vig][vig]).
- **Statements.** The SC coefficient is "approximately one hundred times smaller"; transients "lasting up to hours" may dominate non-SC oscillators ([P] conference, [IEEE SCC27 WG3][scc27]). A 1 °C gradient through an AT resonator shifts it by 36 ppm (patent background; [M-pat], [US 4,160,183][us4160183]). A handset patent writes frequency acceleration as curvature × (dT/dt)² + slope × d²T/dt²; its assumed 36 ppb/K² and 0.15 K/s give ≈0.8 ppb/s², and the second term dominates in thermal shocks ([M-pat], [US 8,693,969][us8693969]).
- **Units and size.** A coefficient in s/K is fractional frequency per unit rate: 10⁻⁵ s/K is 10 ppm per K/s, or 167 ppb per °C/min. The AT offset is 17 ppb at 0.1 °C/min, 83 at 0.5, 167 at 1, 833 at 5 and 1.67 ppm at 10 °C/min; the SC offset is 1.7–5 ppb at 1 °C/min and 17–50 ppb at 10 [review-derived].
- **Against the static term.** The static excursion catches up with the AT offset after ã/slope seconds, whatever the ramp: 200 s at 0.05 ppm/°C, 100 s at 0.1, 33 s at 0.3, 20 s at 0.5, 10 s at 1 ppm/°C [review-derived].
- **As a slew.** If the ramp rate changes over a resonator time constant τr, the transient slew is about offset/τr. For 1 °C/min: 33 ppb/s (τr = 5 s), 8.3 (20 s), 2.8 (60 s), against a static 1.7 ppb/s at 0.1 ppm/°C and 8.3 at 0.5 [review-derived]. The term reverses with the sign of dT/dt, so it adds slew at turning points, where the static slew passes through zero.
- **The unit confusion.** Walls writes s/K; the tutorial prints s/K². The first review reconciles them by multiplying the tutorial value by a 50–60 K warm-up excursion, giving 1.0–1.2 × 10⁻⁵ s/K. It says this reading is its own; the paper where the notation originates was not opened. Reading −2 × 10⁻⁷ as s/K understates the term fifty-fold [derived: 10⁻⁵ ÷ 2 × 10⁻⁷]. An earlier draft of the model did so and withdrew the value.
- **Not known.** Neither review found a coefficient for fundamental-mode AT crystals in HC-49 or SMD packages, for tuning forks or for MEMS, a sourced BT-cut value, or a measured overshoot of a plain XO after a temperature step. The first review expects a small strip crystal to have a smaller coefficient and a shorter time constant and treats 10⁻⁵ s/K as an upper-range value; nothing quantifies that. Three recent abstracts point to dynamic models whose coefficients could not be read ([Deng et al. 2021][deng]; [Vozár and Kovácsházy 2021][vozar]; [Xu et al. 2023][xu]).

## Thermal time constants: one measurement, tens of seconds

**The lag between ambient and resonator sets the peak rate after a step, and it is almost unmeasured.** The one plot-level figure is a canned oscillator settling from its own start-up heat. The rest are a patent example, a design goal and warm-up times.

| Object | Time constant or settling | Basis; class, source |
|---|---|---|
| Canned 25 MHz oscillator after power-on | About three quarters of the change gone in under 10 s; then apparent time constants of 22 s (10–20 s), 36 s (20–40 s) and 58 s (40–80 s); settling still visible at 100–180 s | One unit plotted, [review-derived]. The first seconds are off scale, so the fast part rests on a fitted start value. [P], [Haapala et al. 2020][haapala] |
| Crystal inside one TCXO design | About 25 s from the on-die sensor registering a change to the crystal's frequency responding | One patent figure. [M-pat], [US 10,404,209][us10404209] |
| Handset heat source to crystal | "Tens of seconds or longer" | Design goal. [M-pat], [US 8,693,969][us8693969] |
| MEMS structures | 13.6 ms for an ovenised aluminium-nitride platform (measured); a 52 mK offset between two resonators on one die settles in under 10 ms (vendor simulation) | [P], [Wojciechowski and Olsson 2015][wojciechowski]; [M], [SiTime technology paper 2018][sitime-dual] |
| Oven warm-up | ≈6 min (tutorial plot); 20 min to 5 × 10⁻⁹ (classic); 4 min to 1 × 10⁻⁸ (typical); 3 min to ±20 ppb (miniature); 180 s (a miniature part in a comparison table); under 1 min to ±1 ppb (MEMS oven, vendor claim) | [P-tut], [Vig][vig]; [M], [HP AN 200-2][hp200-2], [OX-502][ox502], [SiTime Epoch][epoch]; [P], [Wojciechowski and Olsson 2015][wojciechowski] |
| Oscillator inside a warming instrument | Parts in 10⁷ or more over as long as 3 hours; a TCXO alone reaches 1 × 10⁻⁶ in 0.03 min | [M], [HP AN 200-2][hp200-2]; [P-tut], [Vig][vig] |
| Laptop processor sensor to clock offset | Fitted lags of 45 s to 600 s depending on the fit (best single lag 240 s over three hours), including board lag | This project's one-laptop [run][hostpair]; not in the reviews |

A working group adds that precision sources have more than one thermal time constant, from minutes in quartz oscillators to days in some atomic standards ([P] conference, [IEEE SCC27 WG3][scc27]).

**Single-pole rules** (theoretical, [review-derived]). A step ΔTa peaks at ΔTa/τ at the resonator: a 10 K step gives 60, 20, 5, 1 and 0.33 °C/min for τ of 10, 30, 120, 600 and 1800 s. A ±1 K ambient cycle with a 15-minute period peaks at 0.42 °C/min unfiltered, 0.32 at τ = 120 s, 0.10 at 600 s and 0.03 at 1800 s. A ±5 K daily swing is 0.022 °C/min and passes any practical enclosure. Chain example: 0.5 ppm/°C, 10 K step, τ = 120 s gives 5 °C/min and 42 ppb/s at onset, decaying with τ, for 5 ppm in total.

**Unmeasured.** No still-air, on-board or airflow time constant was found for HC-49/U, HC-49/S, 3225 or 2016 crystals or for TCXO modules, and no response of a canned oscillator to an ambient step. No oven time constant or thermal gain was found for a specific commercial part. The first review's own expectation, labelled unsourced, is tens of seconds to a few minutes for a small can in still air and seconds to tens of seconds for a soldered part following board copper.

## Self-heating: measured at start-up, assumed at transmit

**Heat generated in or beside the oscillator bypasses every enclosure. It is measured for power-on of a canned oscillator and for whole devices warming up. For a keyed transmitter there is one vendor bench measurement, read second-hand from graphs, besides assumptions and patent figures.**

**Start-up of a canned 25 MHz oscillator** ([P], [Haapala et al. 2020][haapala]; 32 units characterised, single units plotted):

- The settled change follows Δf = ΔT × df/dT with a fitted ΔT of **0.4 °C**: from about −150 ppb to about +500 ppb for local slopes of −0.4 to +1.2 ppm/°C (plot). That is −80 to −120 ppb at room temperature and +400 to +480 ppb at the cold end [review-derived: 0.4 × slope].
- Residual against the settled value, one unit at its steepest slope: about −110 ppb at 10 s, −70 at 20 s, −40 at 40 s, −20 at 80 s; the axis clips at −200 ppb. Room-temperature curves start near +80 to +100 ppb and read +40 ppb at 20 s and +20 ppb at 40 s.
- Mean rates [review-derived, plot]. Room temperature: **2.5 ppb/s over the first 20 s**, then 1 ppb/s. Steepest slope: **at least 37 ppb/s from the fitted start to 10 s**, then 4 ppb/s (10–20 s), 1.5 (20–40 s) and 0.5 (40–80 s).
- Eight of one maker's sixteen units show an initial rise and then a sudden drop at low temperature, up to almost three minutes after start-up at −35 °C. No size is given.
- A running oscillator warms its neighbours on the same board. The paper's budget lists oscillator self-heating at 500 ppb, sensor self-heating at 100 ppb (the sensor warms by 80 m°C over two minutes) and temperature gradients at 1 ppm/°C.

**Whole devices warming their own crystal.** Excursions are measured; the rates are [review-derived] means that understate the first tens of seconds.

| Device and sample | Excursion and window | Mean rate (ppb/s) | Class, source |
|---|---|---|---|
| 10 LoRa modules at 868.1 MHz, one packet per second; plot | 200–600 Hz (0.23–0.69 ppm) over the first 20 min; 300–400 Hz of the largest falls in the first 5 min | 0.19–0.58 over 1200 s; 1.2–1.5 over the first 300 s | [preprint], [Shen et al.][shen] |
| 1 phone running a graphics-heavy game | 7 kHz at 2.4 GHz (2.8–2.9 ppm) at +10 °C on a power-management sensor; idle in a pocket, 2 kHz (0.81–0.83 ppm) | At least 3.1–3.2 over the 900 s test; rise time not stated | [P-conf], [Givehchian et al.][givehchian] |
| 3 plotted of 12 microcontroller boards, transmitting; plot | 10–14 kHz at 2.44 GHz (4.1–5.7 ppm) in the first 5 min, as the chip sensor rose from about 30 to 56 °C (5.2 °C/min) | 14–19 over 300 s | [preprint], [Albousayri and Hamdaoui][albousayri] |
| This project's one laptop, ordinary load swings | — | Largest 66 / 48 / 26 over 60 / 100 / 300 s windows; 139 over 30 s | This project's [run][hostpair]; not in the reviews |
| 1 TCXO transceiver (Icom IC-705), key-down | — | 1.6 over 30 s; 1.0 over 120 s | [Model README][model], from [review-tcxo-amateur-transceivers][tcxorev] |

A crystal-based GNSS receiver started at −35 °C also warms its own crystal, raising clock drift during acquisition (qualitative; [M], [u-blox][ublox]).

**A crystal beside a keyed power amplifier.**

| Figure | Window | Standing; class, source |
|---|---|---|
| 0.025 ppm/s (22.5 Hz/s at 900 MHz) during the uplink; 0.010 ppm/s (9 Hz/s) idle | Per packet, random sign; 23 dBm device | Simulation assumption; no measurement cited, no origin given. [S], [3GPP TR 45.820 Annex C][tr45820] |
| 22–87 ppb/s | First 2 s, beside a +15 dBm amplifier | Read from one chip maker's application note in [review-standards-and-system-drift-requirements][std]; reported here through the gap review and the model README |
| About −4 Hz on a 32 MHz clock within about 1 s of enabling the amplifier: 125 ppb, about 125 ppb/s [review-derived] | First second | Patent figure. The patent states a LoRaWAN preference of under 40 Hz at 915 MHz in the first second (43.7 ppb), which the unheated clock misses 2.9-fold [derived: 125 ÷ 43.7], and a heater scheme holding −41 to +31 ppb. [M-pat], [US 11,239,796][us11239796] |
| "Of the order of 0.15 ppm" during a transmission of about 1 s at about 22 dBm, repeated about every hundred seconds: about 150 ppb/s [review-derived] | About 1 s | Patent statement. The same text gives "the order of 1.5 ppm" for a few degrees; the two differ by ten. [M-pat], [US 10,944,359][us10944359] |
| 1 °C/s on a 0.6 ppm/°C crystal: 600 ppb/s, 2 kHz within a 3.3 s message [review-derived] | 3.3 s | Worst-case assumption used to motivate a mitigation. [M-pat], [US 10,708,875][us10708875] |
| ±0.1 ppm to be held during ramps of 1 °C/s | — | Telecom requirement quoted in a MEMS paper; a crystal at 0.2–1.0 ppm/°C would slew at 200–1000 ppb/s under it [review-derived]. [P-conf], [Roshan et al. 2016][roshan] |
| Oscillator observed to respond to amplifier switching above 10 Hz and above 1 kHz | Sub-millisecond | Qualitative, no magnitude. [M-pat], [US 9,197,254][us9197254] |

The assumptions span a factor of 24 [review-derived: 600 ÷ 25]. The two patents agree with each other and sit above the application-note figure; the gap review offers the higher power (22 dBm against 15 dBm) as a sufficient explanation. Supply sag on transmit is a second route, through supply pushing (below), and no source measures it. The model's transmit scenarios are theoretical and its README calls them its weakest inputs: 14.7 ppb/s over 1 s for a 0.7 ppm/K crystal under transmit duty, 62 ppb/s over 1 s beside an amplifier.

## Motions that are not smooth

**Dips, steps and hysteresis are what a slope-times-rate model misses. Their sizes are documented; how often they happen is not.**

### Activity dips

An activity dip is a narrow temperature range in which the wanted vibration couples to an unwanted one and kinks the frequency–temperature curve.

| Evidence | Size and width | Class, source |
|---|---|---|
| 40 oscillators at 20 MHz, every 0.1 °C from −30 to +80 °C | 0.5–2.6 ppm peak to peak between +10 and +80 °C, "two or three possible per oscillator", larger near 75 °C; slope changes "around few ppm/°C". Two units plotted: spikes of 0.9–1.5 ppm rising within 2–3 °C, largest swing 2.3 ppm (graph read) | [P] conference, [Toudret et al.][toudret] |
| One 13.24 MHz crystal on two boards | Smooth on one; on the other, two peaks of 3–4 ppm near 8–11 and 17–19 °C, 2–3 ppm/°C [review-derived]. Unchanged by remounting or by 1000 h at 105 °C | same |
| Vendor examples | Oscillator: ≈2.4 ppm across ≈3 °C near 45 °C. TCXOs: ≈4.5 ppm within ≈3 °C near −10 °C, a mean of 1.5 ppm/°C [derived: 4.5 ÷ 3], and ≈1 ppm near −20 °C. 20 crystals from a troubled GPS product: 2–3 ppm between 35 and 55 °C. "Some percentage" of units have dips even in the best designs; commoner in fundamental-mode and small crystals | [M], [Rakon][rakon-pert] |
| 32 oscillators at 25 MHz, every 2.5 °C | Dips in 3, possibly 4, units (9–13 % [review-derived]) near 29, 40 and 65 °C. Text: 2–20 ppm usual, citing older work; table: about 3 ppm. A seventh-order polynomial errs by −610 ppb at one dip against 160 ppb (3σ) elsewhere | [P], [Haapala et al. 2020][haapala] |
| One satellite clock | +0.37 ppm/°C from 14 to 19.2 °C, then −0.6 ppm/°C to 20.5 °C [review-derived, graph read] | [P] conference, [Walls 1991][walls906] |

Crossing a 3 ppm/°C dip at 1 °C/min gives 50 ppb/s for the 1–3 minutes of the crossing, with a net excursion of 0.5–2.6 ppm; at 0.1 °C/min it gives 5 ppb/s for 10–30 minutes [review-derived]. A dip is repeatable for a given unit on a given board, so a unit resting on one amplifies every small fluctuation, with up to 100 times worse short-term stability, and a unit away from it sees nothing. Dips can occur at any temperature and move with load capacitance ([P-tut], [Vig][vig]). A dip can raise the temperature coefficient by an order of magnitude and change its sign, and dips over millidegree ranges have been reported ([P] conference, [IEEE SCC27 WG3][scc27]). Screening every 15 °C cannot detect them. One MEMS datasheet lists "No activity dips or micro jumps" as a feature, with no data ([M], [SiT5356][sit5356]).

### Micro-jumps and compensation steps

A micro-jump is a sudden small frequency step with no obvious trigger. It has a size and no meaningful ppb/s value.

| Evidence | Size | Class, source |
|---|---|---|
| Tutorial charts; 3 units over 10 hours | One unit steps about −1.1 ppb and +1.0 ppb, two show none; another chart shows repeated steps on a 2 × 10⁻¹¹ scale (graph read) | [P-tut], [Vig][vig] |
| GNSS patent | "A few parts per billion" can break tracking; example ≈31 Hz at the carrier, ≈20 ppb at GPS L1 [review-derived] | [M-pat], [US 10,802,156][us10802156] |
| Avionics GNSS patents | Isolated temperature-induced jumps "typically" 1–100 ppb; parts rejected above a limit such as 10 m/s, equated to 33 ppb | [M-pat], [US 9,476,989][us9476989]; [US 8,248,300][us8248300] |
| NB-IoT compensation paper, secondary | Of order 10 ppb typical, peaks to 300 ppb, from a 1997 paper that neither review opened or could locate in a registry | [P], [Haapala et al. 2020][haapala] |
| One 10 MHz TCXO "well within spec" | Up about 20 mHz (2 ppb [review-derived]) within one second every ≈110 s and back ≈25 s later; two counters, two references, noise below 5 mHz; cause not established. A practitioner's opinion: cheap TCXOs steer with switched capacitors | [A], [time-nuts thread][tn-danielson], [reply][tn-kb8tq], [reply][tn-kinali] |

A sampled compensation loop adds its own step: refresh time × slope × temperature rate, 15 ppb for a 0.6 s refresh at 25 ppb/s [review-derived] ([P], [Haapala et al. 2020][haapala]). One MEMS vendor states a synthesiser resolution better than 0.1 ppb ([M], [SiTime TN10028][tn10028]). Wi-Fi carrier offsets that jump by 1.7–3.4 ppm between captures ([preprint], [Xie, Peng and Zhang][xie]) are, in the gap review's reading, as likely capture gaps, re-tuning or estimator error as temperature. They are not crystal slew.

### Hysteresis, retrace and relaxation

Thermal hysteresis is the difference between the heating and cooling branches of the frequency–temperature curve. Retrace is the offset after switching off and on again.

| Part and conditions | Figure | Class, source |
|---|---|---|
| AT TCXO crystals and SC crystals, −55 to +85 °C, generic | 10⁻⁷ to 10⁻⁶ and 10⁻⁹ to 10⁻⁸; plotted TCXO branches ≈0.2–0.3 ppm apart | [P-tut], [Vig][vig] |
| Uncompensated crystal during a sweep | A few ppm of "apparent" hysteresis on a 40 ppm curve, purely from thermometer and resonator being at different temperatures | [P-tut], [Vig][vig], [Vig 1999][vig-dual] |
| GPS TCXO, datasheet | 0.6 ppm maximum: the difference at +25 °C before and after a full cold–hot–cold cycle | [M], [Jauch JT21GLE][jauch] |
| 10 AT TCXOs at 10 MHz, −40 to 80 °C, ramp rate not stated | 529–916 ppb, mean 689, standard deviation 123 [review-derived]; 131–170 ppb after history-based compensation. The paper notes sensor-to-crystal lag when temperature changes too quickly | [P], [Wang and Wu 2020][wangwu] |
| 2 × 16 canned 25 MHz oscillators, 50 to 65 °C cycles over 40 h; plot | One maker up to 150–170 ppb on the first cycle and ≈50 ppb of reverse hysteresis later; the other ≈ ±25 ppb. Static-model error after a large transient below ±100 ppb. Called "immediate" | [P], [Haapala et al. 2020][haapala] |
| MEMS TCXO at 0.5 °C/min; a vendor-authored paper at 1 °C/min | ±15 typ / ±27 max ppb (−40 to 85 °C); ±10 / ±20 (−20 to 70 °C); retrace typically under ±10 ppb. Below 30 ppb in the paper | [M], [SiT5356][sit5356], [SiTime glossary][sitime-gloss]; [P-conf], [Roshan et al. 2016][roshan] |
| Oven oscillators | Retrace a few × 10⁻⁹ after 14 days off; typically of order 1 × 10⁻⁸. MEMS oven claims: under 1 ppb after 24 h off, hysteresis of order ±0.1 ppb | [P-tut], [Vig][vig]; [M], [HP AN 200-2][hp200-2], [SiTime Epoch][epoch] |
| After reflow soldering; ≈300 crystals in 13 batches, 125 and 25 TCXOs | HC-49/U 32.768 MHz crystals: +2.0 ± 0.35 ppm at 4 h and +1.4 ± 0.25 ppm at 24 h, relative to 40 days. 38.88 MHz TCXOs: 1.1 ± 0.22 ppm at 48 h, settling after ≈30 days. 19.44 MHz TCXOs: 7.9 ± 2.6 ppm at 1 h, 5.4 ± 1.7 ppm at 24 h. Logarithmic in time. AT ovens up to 100 ppb; SC none | [M] conference paper, [Neubig][neubig] |

Hysteresis shows as an offset that depends on recent thermal history, not as a slew. Part of any figure taken at a finite ramp is sensor-to-crystal lag; no source separates the two. Relaxation after soldering is slow: 0.03 ppb/s for 7.9 → 5.4 ppm over 23 h and 0.008 ppb/s for 2.0 → 1.4 ppm over 20 h [review-derived].

### Supply, load and drive

Pushing is frequency change with supply voltage, pulling is change with load, and pullability is ppm of frequency per pF of load capacitance.

- **Supply.** For a ±5 % change: GPS TCXO ±0.2 ppm (≤ 2.2 ppm/V at 1.8 V), MEMS TCXO ±0.5 typ / ±2.5 max ppb (≤ 15 ppb/V at 3.3 V), miniature oven ±10 ppb (≤ 61 ppb/V); per-volt values [review-derived] ([M], [Jauch][jauch], [SiT5356][sit5356], [OX-502][ox502]). For a 10 % line change: plain oscillator < 1 × 10⁻⁷, TCXO < 5 × 10⁻⁸, oven < 1 × 10⁻¹⁰ ([M], [HP AN 200-2][hp200-2]; its text prints 5 × 10⁻¹¹ for the TCXO against its own chart, taken as a misprint). Ceramic: about ±0.05 % over the working range ([M], [Murata manual][ceralock-man]).
- **Transmit sag.** At 2 ppm/V a 10 mV supply step is 20 ppb (review inference). That makes supply sag a credible fast mechanism in a radio that does not regulate its oscillator separately. It is not measured.
- **Load.** GPS TCXO ±0.2 ppm and MEMS TCXO ±0.05 typ / ±0.4 max ppb for ±10 %; miniature oven ±10 ppb for ±5 % (same datasheets). With a resonator Q of about 10⁶ and 40 dB of isolation, pulling is at most about 5 × 10⁻⁹ ([P] conference, [Walls 1991][walls906]).
- **Load capacitance.** In one worked example, ±5 % on two 7 pF capacitors moves a 45 ppm/pF crystal by about 7.8 ppm ([M], [ST AN2867][an2867]). Temperature, humidity, pressure and supply all act through this route; a 10⁻⁶ fractional change in load capacitance moves frequency by about 10⁻⁹ ([P] conference, [Walls 1991][walls906]).
- **Drive level.** About 10⁻⁹ per µW for fifth-overtone AT; one 5 MHz AT rises ≈70 × 10⁻⁹ between 100 and 700 µA of crystal current (graph read; same paper).

### Acceleration and orientation

- **Sensitivity.** 2 × 10⁻⁹ per g (5 MHz) and 1 × 10⁻⁹ per g (10 MHz) for example oscillators, with the best resonators in the low 10⁻¹⁰ per g range and a large unit spread ([P], [Filler 1988][filler], DOI 10.1109/58.20450). Typically of order 2 × 10⁻⁹ per g at most, linear to about 50 g ([P] conference, [Walls 1991][walls906]). One 10 MHz unit: 0.69, 1.86 and 1.89 × 10⁻⁹ per g about three axes ([P-tut], [Vig][vig]). A 180° rotation gives about 2 × 10⁻⁹ ([M], [HP AN 200-2][hp200-2]).
- **Effect.** Tilting or picking up a radio steps its frequency by about 1–2 ppb per g of change, at once (review inference). In one precision unit, six positions gave offsets between −2.5 and +2.7 × 10⁻¹⁰, each followed by a slow drift attributed to changed internal temperature gradients (graph read; [Walls 1991][walls906]). Vibration modulates frequency and averages out over an integration: phase noise, not slew (review inference). Shock gives a transient at the 10⁻⁸ scale and possibly a permanent offset ([P-tut], [Vig][vig]).

### Humidity, pressure and ageing

- **Humidity and pressure are slow at the resonator.** One unsealed high-performance oscillator moved by about 35 × 10⁻¹¹ over roughly two and a half days after relative humidity went from about 20 % to 100 % (graph read; [P] conference, [Walls 1991][walls906]): about 2 × 10⁻⁶ ppb/s [review-derived]. Controlling both improved one conventional oscillator's medium-term stability by up to a factor of 2 ([P] conference, [Walls 1988][walls1988]). In unsealed oscillators the temperature coefficient depends strongly on humidity, and condensation after temperature cycling causes drastic, long-lasting changes ([P] conference, [IEEE SCC27 WG3][scc27]).
- **For a cheap open oscillator the route is stray capacitance:** 0.01 pF at 10–45 ppm/pF is 0.1–0.45 ppm [review-derived]. No source measures how fast that happens. Condensation is the plausible fast case and is unquantified.
- **Ageing.** Plain oscillator < 3 × 10⁻⁷ per month, TCXO < 1 × 10⁻⁷ per month, oven < 5 × 10⁻¹⁰ per day ([M], [HP AN 200-2][hp200-2]); tuning fork ±3 ppm and GPS TCXO ±1 ppm in the first year ([M], [ABS07][abs07], [Jauch][jauch]); miniature oven ±5 ppb per day and MEMS TCXO ±0.5 typ / ±2 max ppb per day after 30 days ([M], [OX-502][ox502], [SiT5356][sit5356]); ±5 ppm per year quoted for an XO and ±1 ppm for a TCXO ([P], [Haapala et al. 2020][haapala]). The largest, ±5 ppm per year, is 1.6 × 10⁻⁴ ppb/s [derived: 5000 ppb ÷ 3.16 × 10⁷ s].

## Compensated and ovenised parts move at onsets and in steps

**A quartz TCXO's specified slope describes slow change. Its fastest motion comes from the temperature difference between its sensor and its crystal, and from steps and hysteresis. MEMS parts claim to avoid both, on one vendor's evidence. An oven oscillator is moved by airflow and warm-up more than by ambient slope.**

### Quartz TCXO

- **Residual slope.** An analog TCXO improves on the bare crystal about 20 times, an oven more than 1000 times. TCXO residual slopes have zeros and maxima anywhere, with maxima "on the order of 1 ppm/°C"; a typical TCXO holds 5 × 10⁻⁷ over −55 to +85 °C (generic; [P-tut], [Vig][vig]). One current GPS part rated ±0.5 ppm over −30 or −40 to +85 °C specifies **0.1 ppm/°C maximum "at max. temp step 2 °C"** ([M], [Jauch JT21GLE][jauch]). One community test of a TCXO radio module found 300 Hz at 434.5 MHz between room temperature and −20 °C: 0.69 ppm over 40 °C, a mean of 17 ppb/°C [review-derived] ([C], [StuartsProjects][stuarts]). Typical slopes and their unit spread were not found.
- **Local structure.** One vendor specifies "frequency perturbation" (ppm peak to peak) and "frequency slope" (ppm/°C), screens all production with a fine temperature sweep, and prints no limits ([M], [Rakon][rakon-pert]). Its TCXO examples are in the dip table.
- **Outside the rated range** compensation collapses: about 10 ppb/°C between +85 and +95 °C, rising to almost 3000 ppb/°C at +125 °C (5 industrial quartz TCXOs, ramp not stated; [M], [SiTime AN10063][an10063]).
- **Sensor-to-crystal lag.** A TCXO corrects on its sensor's temperature, so a ramp leaves an error until the crystal catches up, about 25 s in the one patent example ([M-pat], [US 10,404,209][us10404209]). While the sensor leads, the uncompensated crystal slope applies to the temperature difference. With 0.3–1 ppm/°C, 1 °C/min and 25 s the error is 0.13–0.42 ppm, building at **5–17 ppb/s for a few tens of seconds** at onset, constant while the ramp lasts and reversing when it stops [review-derived, upper-range estimate]. A sensor in the crystal's own small package should lag less; no source says by how much.
- **Loop speed is not the limit.** A competing vendor says quartz TCXOs "typically" compensate in a 5–10 Hz bandwidth, calls that too slow and blames it for abrupt jumps under airflow ([M], [SiTime technology paper 2018][sitime-dual]). That bandwidth is a time constant of 16–32 ms [review-derived], fast against any thermal ramp here, so the gap review places the dynamic error in the sensor–crystal temperature difference.
- **Fast heating, vendor comparisons.** A heat gun moved a ±50 ppb carrier-grade quartz TCXO by up to 450 ppb, with no temperature rate or time base given ([M], [Holbrook 2017][holbrook]). With a chamber fan on, an unnamed "50-ppb" quartz TCXO's Allan deviation (a statistic of frequency instability over an averaging time) degraded "up to 38 times", and hot air drove a timing slave using it past a 1.5 µs limit; unit counts are not given ([M], [SiTime TN10028][tn10028]). These are excursions and deviation ratios, not rates.

### MEMS TCXO

Every MEMS TCXO figure in the reviews comes from one vendor, SiTime, or from a paper by its authors.

- **Specified slew.** "Dynamic frequency change during temperature ramp": ±0.008 typ / ±0.02 max ppb/s (−20 to 85 °C), ±0.01 / ±0.03 (−40 to −20 °C), ±0.008 / ±0.028 (85 to 105 °C) for the ±0.1 ppm grade; ±0.05 typ / ±0.08 max for the ±0.2/±0.25 ppm grade; all at 0.5 °C/min ([M], [SiT5356][sit5356]). It is the only directly specified slew in either review, and it equals the static slope times the ramp: 2 ppb/°C × 0.5 °C/min = 0.017 ppb/s against ±0.02 [review-derived].
- **Basis of the claim.** Sensor and timing resonator sit 100 µm apart on one die, with a sensing bandwidth of hundreds of hertz ([M], [SiTime technology paper 2018][sitime-dual]). A vendor-authored paper reports ±100 ppb over −40 to 85 °C ([P-conf], [Roshan et al. 2016][roshan]). Beyond the rated range the vendor shows under 2 ppb/°C to +105 °C and 8 ppb/°C at +125 °C on 5 units ([M], [SiTime AN10063][an10063]).
- **The one non-vendor ramp test** is of a research ovenised aluminium-nitride oscillator, not a commercial TCXO: −1.2 ppb/°C over the commercial range, about 2.4 ppb/°C in magnitude over −40 to 85 °C, and no discernible change during 32 °C in 4 minutes, which is 8 °C/min [review-derived] though the authors write "more than 10 °C/min". From the static coefficient that is at most 0.16–0.32 ppb/s [review-derived] ([P], [Wojciechowski and Olsson 2015][wojciechowski]).

### OCXO

- **Thermal gain** is the ratio of outside to inside temperature change. Gains of 10⁵ have been reached with feed-forward and double ovens: 100 °C outside becomes 1 mK inside ([P-tut], [Vig][vig]). No gain was found for a specific commercial part.
- **Ambient slope.** A typical oven oscillator holds 1 × 10⁻⁹ over its range ([P-tut], [Vig][vig]). One miniature part: ±10 or ±20 ppb over −40 to +85 °C, slope ±2 ppb/°C ([M], [OX-502][ox502]). A commercial miniature part in a comparison table: ±0.5 to 2 ppb/°C with a maximum thermal ramp of 1 °C/min, hence 0.008–0.033 ppb/s at that limit [review-derived] ([P], [Wojciechowski and Olsson 2015][wojciechowski]). The model README adds, from [review-gpsdo-locked-behaviour][gpsdorev], 4.2–6.2 × 10⁻¹⁰/°C measured on single-oven disciplined units and a 6.7 × 10⁻¹²/°C specification for one high-grade model. Four quartz oven oscillators pushed 4–8 °C beyond their rating went from 3 to 30 ppb/°C ([M], [SiTime AN10063][an10063]).
- **Airflow.** One oven oscillator under airflow switched between 0 and 1 m/s every 10 minutes changed by about 1 ppb per half-cycle, equated to about 2 °C ([M], [Rakon airflow note][rakon-air]). Spread over 1–5 minutes that is 0.003–0.017 ppb/s [review-derived; the duration is assumed]. Oven oscillators are specified in still air; one vendor defines benign conditions as still air with ambient gradient under 30 °C/hour ([M], [Micro Crystal][microcrystal]).
- **Warm-up, overshoot and retrace:** tables above. An AT-cut oven oscillator overshoots by about 10⁻⁶ for several minutes after warm-up; an SC-cut one does not. The SC dT/dt term is at most 5 ppb at 1 °C/min at the resonator, and the oven reduces the resonator's ramp further.
- **Short-term condition.** A model of a single-oven 10 MHz unit keeps an Allan deviation of order 10⁻¹³ at 100 s only if ambient fluctuation stays below 10 mK at 1–100 s; a stability condition, not a rate ([P], abstract only, [Xu et al. 2023][xu]).
- **MEMS oven claims** (one vendor, no data shown for the quartz comparison): ±1 ppb over −40 to 95 °C "regardless of how fast the temperature changes", slope ±0.01 ppb/°C, and "several ppb or more" for traditional oven oscillators under 3 m/s switched airflow ([M], [SiTime Epoch][epoch]).

## Test definitions are quasi-static

**Datasheet slope and ramp figures are taken slowly enough that the part is in thermal equilibrium. They cannot be scaled to fast events without assuming the part has no lag.**

- **None of IEEE Std 1193, MIL-PRF-55310 or IEC 60679-1 was opened in full** (two are paywalled; mirrors of the third timed out). What follows is indirect.
- **IEEE working-group guidance (1992, material that fed IEEE 1193):** measure static and dynamic responses separately; reach steady state first, waiting twice the longest time constant; state the coefficient as a slope dy/dT not exceeded over a range; record whether air is circulating; sum worst cases arithmetically; declare activity dips and their temperatures ([P] conference, [IEEE SCC27 WG3][scc27]). A companion report on general method exists and was not read (DOI 10.1109/FREQ.1992.269955; [record][wg6]).
- **MIL-PRF-55310 as applied** to one lot: points every 15 °C from −30 to +80 °C, which cannot reveal dips ([P] conference, [Toudret et al.][toudret]). It separates retrace (an oven parameter) from thermal hysteresis (a TCXO parameter) and considers the time dependence of neither (a manufacturer's paraphrase; [M], [Neubig][neubig]).
- **IEC 60679-1 clause 5.2.3**, as quoted by a manufacturer: still air is simulated by a conducting draught shield 20 ± 5 mm from all surfaces ([M] quoting [S], [Rakon airflow note][rakon-air]).
- **De facto definitions.** Slope in temperature steps of at most 2 °C ([Jauch][jauch]). Slope, hysteresis and ppb/s all at 0.5 °C/min, hysteresis being ± half the up/down difference ([SiT5356][sit5356]). A crystal supplier measuring slopes at 5 °C/min, reporting an erratic chamber profile above that, and offering no specification of frequency change per unit time ([S], [McCormick, IEEE 802.1, March 2021][mccormick2]). A crystal-compensation study evaluated at about 7 °C/h ([P], [Haapala et al. 2020][haapala]).
- **Why scaling fails.** The MEMS "dynamic" figure is the static slope at a slow ramp; it tests no lag. A quartz TCXO's 0.1 ppm/°C is defined in 2 °C steps. At 5–10 °C/min the sensor lag, the dT/dt term and any dip all add, and none is in the specification. The telecom requirement of 1 °C/s is 60 °C/min, twelve times the fastest ramp a supplier's chamber delivered cleanly [review-derived].

No evidence was found that any of the three standards sets a pass/fail limit on frequency rate of change. Whether IEEE 1193 or MIL-PRF-55310 defines a thermal-transient test is unresolved.

## What the theoretical model adds

**The [thermal-slew model][model] is a calculation, not a measurement. It shows which assumption controls the answer.** It passes a temperature disturbance through a board lag and a resonator lag, applies a static law plus a dT/dt term, and reports the largest change over windows of 1 s to 1000 s. Largest ten-second rate per tier, one reference (theoretical):

| Reference | Moderate (ppb/s) | Severe (ppb/s) | Worst (ppb/s) |
|---|---:|---:|---:|
| AT crystal, favourable cut (0.1 ppm/K) | 0.09 | 3.7 | 9.6 |
| AT crystal, "commodity lot value" (0.7 ppm/K) | 0.79 | 26 | 67 |
| AT crystal near a ±50 ppm tolerance limit (1.5 ppm/K) | 1.7 | 57 | 144 |
| Commodity crystal resting on a 2.6 ppm activity dip | 3.0 | 74 | 212 |
| Tuning fork at 45 °C | 1.7 | 38 | 213 |
| Ceramic resonator | 12 | 377 | 962 |
| Quartz TCXO, 20 ppb/K, 5 s lag | 0.09 | 2.4 | 11 |
| Quartz TCXO, 50 ppb/K, 10 s lag | 0.18 | 5.0 | 24 |
| Quartz TCXO, 100 ppb/K, 25 s lag | 0.45 | 12 | 57 |
| Quartz TCXO at a steep spot, 1 ppm/K locally, 25 s lag | 1.2 | 39 | 156 |
| MEMS TCXO, 5 ppb/K | 0.006 | 0.2 | 0.75 |
| Miniature OCXO, 2 ppb/K | 0.002 | 0.07 | 0.15 |
| Single-oven OCXO, 0.5 ppb/K | 0.0005 | 0.013 | 0.023 |

The model's tiers are scenario groups from the environments review, not fixed temperature rates. Dividing the 0.7 ppm/K row by 0.7 × 16.67 gives about 0.07, 2.2 and 5.7 °C/min at the resonator, ignoring the cubic term [derived: 0.79, 26 and 67 ÷ 11.67].

- **Slope and temperature rate dominate.** Across plausible AT crystals the slew for one disturbance spans a factor of 15 (0.1 to 1.5 ppm/K).
- **Resonator lag matters only for fast events.** Changing it from 15 s to 180 s moves the room-cycling rate by a third and the fastest events by a factor of two to three. Board or enclosure lag matters far more for steps and not at all for ramps that outlast it. Both lags are assumptions.
- **The dT/dt term** raises the 0.7 ppm/K crystal's worst one-second rate by 6 % and the favourable-cut crystal's by a factor of 2.9 (60 s lag) to 11 (15 s lag), using the large-resonator coefficient; over 10 s the figures are 3 % and 2.7 to 8.6.
- **A dip under the operating point** multiplies the ten-second rate by about three to six in scenarios that stay near it. The operating point is placed on the dip's steepest flank, a deliberate worst case. Crossings away from the operating point are not modelled.
- **A quartz TCXO's fastest slew comes from sensor lag.** At onset the modelled error grows at three to four times the rate the static slope gives, and only in short windows: 2.7 ppb/s over 1 s, 1.4 over 30 s, 0.7 over 100 s for the 50 ppb/K part under a load step. The 100 ppb/K, 25 s row stands 3.2–5.9 times above the AT row with the same static slope [derived: 0.45 ÷ 0.09; 12 ÷ 3.7; 57 ÷ 9.6]. The crystal slope behind the lag (0.5 ppm/K) and the 5 and 10 s lags are assumptions.
- **Thermal slew is nearly constant from 1 s to about 100 s** and falls for windows longer than the event: 14.7 ppb/s over 1 s against 2.5 ppb/s over 1000 s for the 0.7 ppm/K crystal under transmit duty.
- **A disciplining loop's order decides what passes.** A phase-locked loop passes only changes of ramp rate; a frequency-locked loop leaves ramp rate × loop time.

**Limits the README states.** Every disturbance is smooth and idealised. Not modelled: hysteresis, compensation steps and micro-jumps, supply and drive effects, ageing, shock, noise, and for disciplined references the satellite timing noise that dominates measured locked units at 1–100 s. The transmit and beside-amplifier scenarios are its weakest inputs and drive its largest outputs. Its loose comparisons with the few measurements show the right scale, not calibration.

## Mechanisms by reference class

**Class labels do not track slew: the resonator type and where the heat comes from do.** Rates for each class are the matching rows of the table in the next section.

- **Free-running crystal, ±200 ppm (PC or audio clock).** The label does not say which resonator. For an AT crystal the static product dominates: 0.2–0.3 ppm/°C near room temperature on recent lots, up to about 2 ppm/°C permitted. A fork-derived or ceramic time base is 2 to 100 times steeper. The main heat source is the device itself: power-on (2.5 ppb/s over the first 20 s, one oscillator) and load changes (at least 3.1 ppb/s on one phone, 14–19 ppb/s on three boards, 25–50 ppb/s on this project's one laptop). Dips and micro-jumps apply in full.
- **Cheap SSB radio crystal (CB SSB, ATS Mini).** Neither review holds a source specific to this class, and neither says which resonator such radios use. Nothing in the resonator physics makes a ±20 ppm crystal slower than a ±200 ppm one: the theoretical window still allows 0.63–0.85 ppm/°C at 25 °C. What differs is the enclosure, which filters ambient cycles, and the transmit heat and supply sag generated inside it, which it does not filter and which are unmeasured. Small fundamental-mode crystals are the ones a vendor calls most prone to dips.
- **±0.5 ppm TCXO transceiver (IC-7100).** Neither review examines this radio's own TCXO; the figures are for parts of the same tolerance. Quasi-static slope is at most 0.1 ppm/°C on one datasheet and 17 ppb/°C mean on one module. The fastest motion is the sensor-lag transient at ramp onsets and reversals, then perturbations in unscreened parts (about 1 ppm/°C locally, review reading). Steps (2 ppb compensation steps, micro-jumps of 1–100 ppb) and hysteresis (0.53–0.92 ppm) are not slews.
- **GPS-disciplined XO, TCXO and OCXO.** The internal oscillator is disturbed exactly as its free-running class; the loop decides what remains, and that is not oscillator physics. A loop cannot suppress a disturbance faster than its own time constant, so a lag transient, a dip crossing or an airflow step lasting tens of seconds passes largely unattenuated through a loop of minutes (review inference). Modelled peak departures under settled room cycling (theoretical; in ppb, not rates): 0.011, 0.27 and 2.3 for a 0.7 ppm/K crystal in phase-locked loops of 2, 10 and 30 s, and 6.0 and 34 in frequency-locked loops of 10 and 60 s; 0.06 to 0.9 for a 50 ppb/K TCXO in 10 to 60 s loops; 0.07 for a single-oven OCXO in a 1000 s loop and 0.01 in a 100 s loop. For the OCXO itself, airflow and warm-up outweigh ambient slope. The gap review found no recent measured rate for any disciplined reference.

## Single-reference rates by mechanism

**The three columns use the first review's parameter bands for temperature rate at the resonator (at the case, for compensated and ovenised parts): 0.05–0.1, 0.3–0.5 and 2–5 °C/min.** They are parameters, not measured environments. [Note 20][note20] gives the rates each environment supports, which reach 9–30 °C/min, as assumptions, for a reference beside its own heat source. Slope rows scale in proportion to the rate. Values are ppb/s for one reference unless marked.

| Mechanism (slope or coefficient) | Moderate, 0.05–0.1 °C/min | Severe, 0.3–0.5 °C/min | Worst, 2–5 °C/min | Basis |
|---|---|---|---|---|
| **Static slope × rate** | | | | |
| AT, favourable cut (0.05–0.15 ppm/°C) | 0.04–0.25 | 0.25–1.3 | 1.7–13 | [review-derived] |
| AT, recent lots near room temperature (0.2–0.3) | 0.17–0.50 | 1.0–2.5 | 6.7–25 | [derived] |
| AT, "commodity" (0.3–0.8) | 0.25–1.3 | 1.5–6.7 | 10–67 | [review-derived] |
| AT at the ±20 ppm window edge at 25 °C (0.63–0.85, theoretical) | 0.5–1.4 | 3.2–7.1 | 21–71 | [derived] |
| AT at the ±50 ppm window edge or the range ends (1–2) | 0.8–3.3 | 5–17 | 33–167 | [review-derived] |
| Tuning fork, 10–40 °C (≤ 1.6) | ≤ 2.7 | ≤ 13 | ≤ 133 | [review-derived] |
| Ceramic resonator (≈ 10) | 8–17 | 50–83 | 330–830 | [review-derived] |
| Quartz TCXO, specified maximum (≤ 0.1) | ≤ 0.08–0.17 | ≤ 0.5–0.83 | ≤ 3.3–8.3 | [review-derived] |
| Quartz TCXO, one module's mean (17 ppb/°C) | 0.014–0.028 | 0.085–0.14 | 0.57–1.4 | [derived] |
| MEMS TCXO, specified maximum (2–10 ppb/°C, ±0.1–0.25 ppm grades) | 0.002–0.017 | 0.010–0.083 | 0.07–0.83 | [derived] |
| Miniature OCXO (≤ 2 ppb/°C) | ≤ 0.002–0.003 | ≤ 0.010–0.017 | ≤ 0.07–0.17 | [review-derived] |
| Single-oven OCXO (0.42–0.62 ppb/°C) | 0.0004–0.001 | 0.002–0.005 | 0.014–0.052 | [derived] |
| **Added while the rate changes or a feature is crossed** | | | | |
| AT dT/dt offset at 10⁻⁵ s/K, in ppb (large-resonator coefficient) | 8–17 ppb | 50–83 ppb | 330–830 ppb | [review-derived] |
| The same as a slew, if established over 5–60 s | 0.14–3.3 | 0.83–17 | 5.6–167 | [derived] |
| Activity-dip crossing at 3 ppm/°C; lasts 10–60 min, 2–10 min, 12–90 s | 2.5–5 | 15–25 | 100–250 | [derived] |
| Quartz TCXO sensor-lag transient (0.3–1 ppm/°C crystal), for about the lag time | 0.25–1.7 | 1.5–8.3 | 10–83 | [derived], upper-range |
| **Independent of ambient rate** | | | | |
| Canned oscillator start-up | 2.5 over the first 20 s at room temperature; ≥ 37 over the first 10 s at the cold extreme | | | Review-derived means from plots, one unit per curve; 37 is a lower bound from a fitted start |
| Device warm-up | 0.19–0.58 over 20 min; 1.2–1.5 over 5 min; ≥ 3.1 over 15 min; 14–19 over 5 min | | | Measured excursions, [review-derived] rates |
| Crystal beside a keyed amplifier | 22–87 in the first 2 s at +15 dBm (vendor bench measurement, graph reading); 25 (assumption); 125 and 150 (patents); 600 (assumption) | | | Only the 22–87 is a measurement, and it is second-hand |
| OCXO airflow transition | 0.003–0.017 | | | One unit; duration assumed |
| Relaxation after soldering; ageing; humidity | 0.008–0.03; ≤ 1.6 × 10⁻⁴; ≈ 2 × 10⁻⁶ | | | [review-derived]; [derived] |
| **Steps and offsets with no rate** | | | | |
| Micro-jumps; compensation steps; orientation; TCXO hysteresis | 1–100 ppb (300 ppb peak second-hand); 2 ppb (one anecdote; 50–140 ppb on one unit in the later trace review, see [note 31](31-tcxo-transceivers.md)); 1–2 ppb per g; 0.53–0.92 ppm | | | Tables above |

[derived] cells multiply the lower slope by the lower rate and the upper slope by the upper rate. Examples: 0.2 × 0.05 × 16.67 = 0.17 and 0.3 × 0.1 × 16.67 = 0.50; 0.63 × 2 × 16.67 = 21 and 0.85 × 5 × 16.67 = 71; 17 ppb/°C × 0.05 ÷ 60 = 0.014 and 17 × 5 ÷ 60 = 1.4; 2 × 0.05 ÷ 60 = 0.002 and 10 × 5 ÷ 60 = 0.83; 0.42 × 0.05 ÷ 60 = 0.0004 and 0.62 × 5 ÷ 60 = 0.052. The dT/dt slew divides the offset by the time constant: 8.3 ÷ 60 = 0.14 and 833 ÷ 5 = 167. The dip row is 3 × rate × 16.67, lasting 1–3 °C ÷ rate. The lag row is crystal slope × rate × 16.67, which is what the review's 5–17 ppb/s at 1 °C/min scales to.

## Where sources disagree

1. **Room-temperature slope of ordinary AT crystals.** The first review reads about 0.7 ppm/°C on two units of a 40-unit lot and infers that commodity units are cut toward the steep edge of the compliant window, so that 0.1 ppm/°C is "the favourable case, not the typical one". Its own other data are −0.15 (one crystal) and −0.08 ppm/°C (20 crystals). The gap review finds −0.2 to −0.3 on 32 oscillators and 13 crystals and says a value near 0.7 belongs to the ends of the range or a less favourable cut, "not to room temperature on these lots". The model keeps 0.7 as its "commodity lot value". Two units stand behind 0.7; no lot is a random sample.
2. **Tuning-fork coefficient.** Datasheets give −0.036 to −0.040 ppm/°C² and a tutorial −0.035. The gap review says the earlier round carried −0.034 ± 0.006 "from another study"; that figure is not in the first review, but it is in the free-running review, measured on 13 TelosB motes ([P], Castillo-Secilla et al. 2013, DOI 10.3390/s130810981, in [review-free-running-computer-audio-clocks](reviews/review-free-running-computer-audio-clocks.md)). One part type measured about −0.02 against a −0.04 datasheet value. At 45 °C the three give −1.6, −0.8 and −1.36 ppm/°C [review-derived]. The model uses −0.034.
3. **TCXO hysteresis.** The first review carries one datasheet maximum of 0.6 ppm, a tutorial range of 10⁻⁷ to 10⁻⁶, and "700 ppb reduced to 150 ppb" from a paper it did not re-read. The gap review read that paper: ten parts at 0.53–0.92 ppm, seven above 0.6 ppm, which it calls a contradiction upward. The two figures are defined differently: the datasheet's is a difference at +25 °C after a full cycle, the paper's the largest gap between branches over −40 to 80 °C at an unstated ramp. The tutorial range already covers the measurements. The model README still quotes "up to 0.6 ppm".
4. **Micro-jump size.** First review: about 1 ppb (tutorial chart), 2 ppb (one anecdote), about 20 ppb (a patent example), summarised as 10⁻¹¹ to 2 × 10⁻⁸. Gap review: 10 ppb typical with peaks to 300 ppb (secondary), and 1–100 ppb with a 33 ppb screening limit (patent). The 300 ppb figure rests on a 1997 paper neither review opened.
5. **Activity-dip size and prevalence.** Size: 0.5–2.6 ppm measured on 40 units, 3–4 ppm on one board and 2.4–4.5 ppm in vendor examples, against "2 to 20 ppm" quoted from older literature and "about 3 ppm" in the same paper's table. Prevalence: the first review treats dips as normal for commodity fundamental-mode oscillators, from "two or three possible per oscillator" in one lot stepped every 0.1 °C. The gap review finds them in 9–13 % of 32 units stepped every 2.5 °C. A 2.5 °C grid can miss a dip 1–3 °C wide, so the lower figure is a floor (this note's reading). A vendor says "some percentage"; a module maker screens for smooth curves.
6. **Transmit self-heating.** The first review has no figure beyond a patent's assumed 0.15 K/s of crystal temperature drift. The gap review assembles 25 ppb/s (assumption), 22–87 ppb/s (application note, +15 dBm, first 2 s), 125 and 150 ppb/s (patents, about 22 dBm, first second) and 600 ppb/s (assumption). One patent is inconsistent with itself by a factor of ten. Only the 22–87 ppb/s is a measurement, by the amplifier's maker and read from its graphs; none is a measured drift in an HF or CB transmitter.
7. **Form of the dT/dt coefficient.** Walls gives s/K: −10⁻⁵ in the equation and −1.3 × 10⁻⁵ from the fit for AT, +10⁻⁷ in the equation and +3 × 10⁻⁷ in the fit and tables for SC. The tutorial prints −2 × 10⁻⁷ s/K². The first review's reconciliation is its own reading. The working group's "approximately one hundred times smaller" for SC matches the equation values; the fitted values differ by 43 [derived: 1.3 × 10⁻⁵ ÷ 3 × 10⁻⁷]. The gap review found nothing newer.
8. **Thermal time constant of a small oscillator.** The first review and the model README both say no measured value was found. The gap review reads 22–58 s after a fast part of under 10 s from one start-up plot. That is heat generated inside the can, not an ambient step, and the fast part depends on a fitted start value. The model's 15, 60 and 180 s remain assumptions.
9. **Is a quartz TCXO slow?** A competing vendor blames a 5–10 Hz compensation loop. The gap review and the lag patent point instead to a sensor–crystal lag of tens of seconds.
10. **TCXO slope.** The tutorial's maximum "on the order of 1 ppm/°C" is ten times the 0.1 ppm/°C limit of a current ±0.5 ppm part inside its rated range, and the right order outside it (up to 3 ppm/°C at +125 °C). One module's mean of 17 ppb/°C is a sixth of the limit.
11. **OCXO airflow.** About 1 ppb per 1 m/s transition on one unit, against a competitor's "several ppb or more" at 3 m/s with no data shown.
12. **Tier labels.** The first review's bands are 0.05–0.1, 0.3–0.5 and 2–5 °C/min at the resonator. The model's tiers correspond to about 0.07, 2.2 and 5.7 °C/min [derived above], so its "severe" column sits in the review's "worst" band. The two tables cannot be compared column for column.
13. **Short windows against long ones.** PC and server clocks move at 0.007–0.14 ppb/s over 1–24 h (earlier round, via the gap review); device warm-up gives 0.2–19 ppb/s over 5–20 minutes. The gap review reads these as consistent: the window and the heat source set the rate.
14. **Inside single sources**, as the reviews note. Walls's paper uses 10⁻⁹ ΔT² near an oven turnover in its equations and 3 × 10⁻⁸ (AT) and 4 × 10⁻⁹ (SC) in its tables, and prints a gas-pressure sensitivity inconsistent with itself by about five orders of magnitude (not used). The handset patent's printed coefficients are a factor of 10 off its worked examples. The 32-oscillator paper says sixteen units in its text and labels sixteen per maker in its figures. The MEMS oven paper describes an 8 °C/min ramp as more than 10 °C/min.

## What was not found

- **The dT/dt coefficient** of a fundamental-mode AT crystal in an HC-49 or SMD package, of a tuning fork or of a MEMS resonator; the BT-cut value; a measured overshoot of a plain XO after a temperature step.
- **Thermal time constants** of HC-49/U, HC-49/S, 3225 or 2016 crystals, canned oscillators under an ambient step, or TCXO modules, in still air, on a board or under airflow; oven time constants and thermal gain of specific parts; the first seconds of XO start-up.
- **Frequency error against a stated ramp rate** for a canned XO or a quartz TCXO; any peer-reviewed quartz TCXO test faster than 1 °C/min or under switched airflow; an independent test of a commercial MEMS TCXO or oven under airflow or fast ramps.
- **Measured oscillator drift during transmission in an HF, CB, NB-IoT or satellite-IoT device** (the one bench measurement is a sub-GHz module beside a +15 dBm amplifier), and the effect of transmit supply sag.
- **Occurrence statistics** for micro-jumps by oscillator class; dip incidence on current small SMD crystals in quantity; a distribution of ppb/s in any field condition.
- **Typical residual slopes** of ±0.5 ppm quartz TCXOs and their unit spread; compensation step sizes in any datasheet; the ramp rate behind the ten-TCXO hysteresis figures.
- **Crystal data:** production cut-angle tolerances; BT-cut and IT-cut curves; the uncompensated silicon MEMS coefficient (commonly quoted near −30 ppm/°C, unconfirmed).
- **Humidity or condensation** acting on a low-cost oscillator circuit, with time scales.
- **Standards text:** IEEE 1193, MIL-PRF-55310, IEC 60679-1, IEC 60444.
- **Class-specific evidence** for cheap SSB radio crystals, and any recent measured rate for a GPS-disciplined XO, TCXO or OCXO.

## Limits of this note

- **Search limits in the reviews.** The first review states that the shared web-search quota ran out part-way through: everything after was fetched from URLs already known, its sweep of 2018–2026 peer-reviewed work is incomplete, and several classical papers could not be opened (DTIC returned HTTP 403). Its not-accessed list is under Gaps at the end of section 8 of [review-quartz-thermal-physics][quartz], with standards under Gaps in section 6 and recent work under Gaps in section 7. The gap review states its limits differently: roughly 35 to 40 web searches and about 30 OpenAlex queries, one literature API abandoned on HTTP 429, and searching stopped when new queries returned only vendor material. Its list is section 7(d), "Not accessed, and what was expected", of [review-recent-literature-thermal-dynamics-and-device-drift][recent], with access per identifier in the table of section 7(c).
- **This note opened no source.** It relies on the reviews' readings, including values read from figures. It checked the tolerance-window table against the first review's [script output][qout] and re-ran nothing.
- **One unit or one vendor stands behind many figures:** the 25 s lag (one patent figure), the start-up curves (single plotted units), 0.7 ppm/°C (two units), the fork's measured coefficient (one part type), 17 ppb/°C (one module), the 0.1 ppm/°C limit (one datasheet), the airflow step (one unit), the 2 ppb periodic step (one unit, an anecdote), every MEMS TCXO figure (one vendor) and the dT/dt coefficient (one resonator of each type).
- **The onset rows of the rate table are estimates.** They rest on a coefficient from large resonators and on one patent lag.
- **The temperature-rate bands are parameters.** Which band an environment falls in is the business of [note 20][note20].
- **The model is theoretical.** Its README was updated after this note was drafted to cite the gap review's time-constant and hysteresis findings; its parameters were not changed.
- **Figures from reviews outside this note's inputs** (22–87 ppb/s; the IC-705 key-down; single-oven and high-grade OCXO coefficients; −0.034 ± 0.006 ppm/°C²; PC clocks over hours) are quoted as the inputs report them. Their sources are in those reviews.
- **Left out on purpose:** the reviews' comparisons with the planner's allowances; receiver tolerance to frequency ramps; orbital Doppler; deviation statistics of SDR and GNSS clocks; magnetic and electric field sensitivities; offset-only figures such as initial tolerances.

## Sources

Links and DOIs are copied from the reviews.

**Peer-reviewed journal [P]**

- [Haapala, Liscidini and Halonen 2020][haapala], DOI 10.1109/TCSI.2020.2973908; [Wang and Wu 2020][wangwu], DOI 10.3390/s20236812; [Elsts et al. 2018][elsts], DOI 10.1109/TII.2017.2778746 (repository copy); [Wojciechowski and Olsson 2015][wojciechowski], DOI 10.1109/JMEMS.2015.2441045 (OSTI copy); [Filler 1988][filler], DOI 10.1109/58.20450 (HTML copy)
- Abstract only: [Deng et al. 2021][deng], DOI 10.1109/TUFFC.2020.3014887; [Xu et al. 2023][xu], DOI 10.1109/TUFFC.2023.3285252

**Conference papers and working-group reports [P] conference, [P-conf]**

- [Walls, "Environmental Sensitivities of Quartz Crystal Oscillators", 22nd PTTI][walls906]; [Walls, 2nd EFTF, 1988][walls1988]; [IEEE SCC27 Working Group 3, 1992][scc27]; [Toudret et al., "Activity Dips in Standard Oscillator"][toudret]; [Kahan and Euler 1983][kahan]
- [Roshan et al., ISSCC 2016][roshan], DOI 10.1109/ISSCC.2016.7417976 (vendor-hosted copy); [Givehchian et al., IEEE S&P 2022][givehchian], DOI 10.1109/SP46214.2022.9833758
- Abstract only: [Vozár and Kovácsházy 2021][vozar], DOI 10.1109/ISPCS49990.2021.9615306

**Tutorials [P-tut] and preprints**

- [Vig tutorial, Rev. 8.5.3.9, November 2008][vig]; [Vig, "Dual-mode Oscillators for Clocks and Sensors", 1999][vig-dual] (cited beside the tutorial; no separate class assigned)
- [Shen et al., arXiv:2101.01668][shen] (conference version DOI 10.1109/INFOCOM42981.2021.9488793); [Albousayri and Hamdaoui, arXiv:2607.25070][albousayri]; [Xie, Peng and Zhang, arXiv:2412.07269][xie]

**Standards and standards-body documents [S]**

- [3GPP TR 45.820 V13.1.0, Annex C][tr45820]; [McCormick, IEEE 802.1 contribution, March 2021, v02][mccormick2]

**Manufacturer documents [M]**

- [HP Application Note 200-2][hp200-2]; [Rakon, "Frequency Perturbation & Slope Definition"][rakon-pert]; [Rakon, "Airflow Considerations on Synchronisation Testing"][rakon-air]; [Neubig, reflow hysteresis paper][neubig]; [Micro Crystal OCXO application notes][microcrystal]; [ST AN2867 Rev 25][an2867]; [u-blox UBX-20056846 R02][ublox]
- Datasheets: [Abracon ABS07][abs07]; [Jauch JT21GLE][jauch]; [SiTime SiT5356][sit5356]; [Microchip/Vectron OX-502][ox502]; [Murata CERALOCK basics][ceralock]; [Murata CERALOCK manual][ceralock-man]
- SiTime: [TN10028][tn10028]; [AN10063][an10063]; [glossary][sitime-gloss]; [Epoch white paper][epoch]; [technology paper, September 2018][sitime-dual]; [Holbrook, Microwave Journal, 2017][holbrook]

**Patents [M-pat]**

- [US 6,522,212][us6522212]; [US 4,160,183][us4160183]; [US 8,693,969][us8693969]; [US 10,404,209][us10404209]; [US 10,802,156][us10802156]; [US 9,476,989][us9476989]; [US 8,248,300][us8248300]; [US 10,944,359][us10944359]; [US 9,197,254][us9197254]; [US 10,708,875][us10708875]; [US 11,239,796][us11239796]

**Community measurement [C] and anecdote [A]**

- [StuartsProjects, 8 October 2019][stuarts] ([C]); time-nuts thread, February 2022: [Danielson][tn-danielson], [Bob kb8tq][tn-kb8tq], [Kinali][tn-kinali] ([A])

**Named by the reviews, not read**

- Ballato and Vig 1978, DOI 10.1109/FREQ.1978.200236; Kusters 1976, DOI 10.1109/T-SU.1976.30872; Walls and Gagnepain 1992, DOI 10.1109/58.139120; Walls and Vig 1995, DOI 10.1109/58.393101; Vig and Meeker 1991, DOI 10.1109/FREQ.1991.145888; IEEE P1193 Working Group 6 report 1992, DOI 10.1109/FREQ.1992.269955 ([record][wg6]); Roshan et al. 2017, DOI 10.1109/JSSC.2016.2621035. The first review verified these at Crossref. It records one further DOI as wrong and unusable; it is not repeated here.

**Project documents**

- [review-quartz-thermal-physics][quartz]; [review-recent-literature-thermal-dynamics-and-device-drift][recent]; cited through them: [review-standards-and-system-drift-requirements][std], [review-tcxo-amateur-transceivers][tcxorev], [review-gpsdo-locked-behaviour][gpsdorev]
- [Thermal-slew model README][model] (theoretical); [host-clock-pair README][hostpair]; [`quartz_thermal_physics_slopes.py`][qscript] and [its output][qout]; [`recent_literature_rate_conversions.py`][rscript]
- Sibling notes: [20-environments-and-temperature-rates][note20]; [50-allowances-against-the-evidence][note50]

[quartz]: reviews/review-quartz-thermal-physics.md
[recent]: reviews/review-recent-literature-thermal-dynamics-and-device-drift.md
[std]: reviews/review-standards-and-system-drift-requirements.md
[tcxorev]: reviews/review-tcxo-amateur-transceivers.md
[gpsdorev]: reviews/review-gpsdo-locked-behaviour.md
[note20]: 20-environments-and-temperature-rates.md
[note50]: 50-allowances-against-the-evidence.md
[model]: ../../../_appraisal/oscillator/Fable-5.2/thermal-slew/README.md
[hostpair]: ../../../_appraisal/oscillator/Fable-5.2/host-clock-pair/README.md
[qscript]: ../../../_appraisal/oscillator/Fable-5.2/literature-checks/quartz_thermal_physics_slopes.py
[qout]: ../../../_appraisal/oscillator/Fable-5.2/literature-checks/quartz_thermal_physics_slopes.out.txt
[rscript]: ../../../_appraisal/oscillator/Fable-5.2/literature-checks/recent_literature_rate_conversions.py
[vig]: https://www.mikrocontroller.net/attachment/346608/vig_2008.pdf
[vig-dual]: https://zenodo.org/record/1282512/files/article.pdf
[us6522212]: https://patents.google.com/patent/US6522212B1/en
[kahan]: https://ntrs.nasa.gov/api/citations/19830027107/downloads/19830027107.pdf
[hp200-2]: https://www.hpmemoryproject.org/an/pdf/an_200-2.pdf
[toudret]: https://escies.org/download/webDocumentFile?id=60979
[rakon-pert]: https://escies.org/download/webDocumentFile?id=62207
[walls906]: https://tf.nist.gov/general/pdf/906.pdf
[walls1988]: https://tf.nist.gov/general/pdf/819.pdf
[scc27]: https://tf.nist.gov/general/pdf/975.pdf
[abs07]: https://abracon.com/Resonators/ABS07.pdf
[ceralock]: https://www.murata.com/en-us/products/timingdevice/ceralock/basic/summary
[ceralock-man]: https://www.tel.uva.es/personales/tri/osciladores_murata_todo.pdf
[tn10028]: https://www.sitime.com/sites/default/files/gated/Synch-System-Benefits-MEMS-Super-TCXO-under-Environmental-Stress.pdf
[sit5356]: https://www.sitime.com/datasheet/SiT5356
[an10063]: https://www.sitime.com/support/resource-library/application-notes/an10063-tcxo-and-ocxo-stability-degradation
[sitime-gloss]: https://www.sitime.com/support/resource-library/glossary-oscillator-terminology
[epoch]: https://www.sitime.com/sites/default/files/pdfs/System-Advantages-with-Epoch-Platform-MEMS-OCXOs.pdf
[sitime-dual]: https://www.sitime.com/sites/default/files/gated/TechPaper-DualMEMS-Temp-Sensing-2018.pdf
[holbrook]: https://www.microwavejournal.com/articles/28101-mems-oscillators-enable-resilient-outdoor-small-cells
[roshan]: https://www.sitime.com/sites/default/files/gated/DualMEMS-Resonator-TDC.pdf
[us4160183]: https://patents.google.com/patent/US4160183A/en
[us8693969]: https://patents.google.com/patent/US8693969B2/en
[us10404209]: https://patents.google.com/patent/US10404209B2/en
[us10802156]: https://patents.google.com/patent/US10802156B2/en
[us9476989]: https://patents.google.com/patent/US9476989B2/en
[us8248300]: https://patents.google.com/patent/US8248300B2/en
[us10944359]: https://patents.google.com/patent/US10944359B2/en
[us9197254]: https://patents.google.com/patent/US9197254B2/en
[us10708875]: https://patents.google.com/patent/US10708875B2/en
[us11239796]: https://patents.google.com/patent/US11239796B2/en
[ox502]: https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/317/OX-502_2-21-19.pdf
[rakon-air]: https://www.rakon.com/hubfs/Files/Technical%20Documents/Airflow%20on%20Synchronisation%20Testing%20v2.pdf
[microcrystal]: https://www.microcrystal.com/fileadmin/Media/Products/MHzOCXO/App.Manual/OCXO.pdf
[tn-danielson]: https://www.mail-archive.com/time-nuts@lists.febo.com/msg11638.html
[tn-kb8tq]: https://www.mail-archive.com/time-nuts@lists.febo.com/msg11641.html
[tn-kinali]: https://www.mail-archive.com/time-nuts@lists.febo.com/msg11645.html
[jauch]: https://www.jauch.com/downloadfile/671f8a8c6a4d4ebb067c0457b72173a2a/jt21gle_250205.pdf
[neubig]: https://www.qsl.net/dk1ag/reflow_e.pdf
[an2867]: https://www.st.com/resource/en/application_note/an2867-guidelines-for-oscillator-design-on-stm8afals-and-stm32-mcusmpus-stmicroelectronics.pdf
[filler]: https://pe2bz.philpem.me.uk/Detect-Sense/-%20Sound-Vibration/Info-903-Piezo-Quartz/Papers/P-01/filler_paper.html
[wg6]: https://api.crossref.org/works/10.1109/FREQ.1992.269955
[haapala]: https://doi.org/10.1109/TCSI.2020.2973908
[ublox]: https://content.u-blox.com/sites/default/files/MAX-TCXO-to-Crystal-MigrationGuide_AppNote_UBX-20056846.pdf
[wangwu]: https://www.mdpi.com/1424-8220/20/23/6812
[deng]: https://doi.org/10.1109/TUFFC.2020.3014887
[vozar]: https://doi.org/10.1109/ISPCS49990.2021.9615306
[xu]: https://doi.org/10.1109/TUFFC.2023.3285252
[wojciechowski]: https://www.osti.gov/servlets/purl/1236202
[mccormick2]: https://grouper.ieee.org/groups/802/1/files/public/docs2021/60802-McCormick-Osc-Stability-0321-v02.pdf
[tr45820]: https://www.3gpp.org/ftp/Specs/archive/45_series/45.820/45820-d10.zip
[givehchian]: https://wcsng.ucsd.edu/files/sp22_paper.pdf
[albousayri]: https://arxiv.org/abs/2607.25070
[shen]: https://arxiv.org/abs/2101.01668
[xie]: https://arxiv.org/abs/2412.07269
[elsts]: https://e-archivo.uc3m.es/bitstream/10016/27087/1/temperature_IEEETII_2018_ps.pdf
[stuarts]: https://stuartsprojects.github.io/2019/10/08/sx1262-improved-LoRa-device.html

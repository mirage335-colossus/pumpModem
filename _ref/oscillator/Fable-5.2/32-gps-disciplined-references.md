# Loop design decides what a locked GPS reference delivers

12 December 2026. Built from two evidence reviews of GPS-disciplined oscillators: [review-gpsdo-locked-behaviour][r1] ("the first review") and the later [review-gpsdo-tcxo-xo-pairs-and-thermal][r2] ("the gap-closing review"), which refines and in places contradicts it. Also used: the outputs of their arithmetic scripts ([first][out1], [gap-closing][out2]); sections 2, 3 and 8 of [review-standards-and-system-drift-requirements][std]; the oven-oscillator content of [review-recent-literature-thermal-dynamics-and-device-drift][recent]; and the theoretical [thermal-slew model][model]. No new web research was done.

Over 1 to 100 s, the frequency of a locked GPS-disciplined oscillator (GPSDO) is set by receiver timing noise passed through its control loop and by its correction steps. Thermally driven rates derived for oven units are 2e-5 to 8e-5 ppb/s, against noise-like rates of 0.001 to 0.07 ppb/s at one-second resolution. The planner's pairwise envelope of **±1e-10 (±0.1 ppb)** is met at 1 s only by oven (OCXO) units with loops of about 250 s or longer: one such unit peaked at **4.0e-11** over 49 hours, and co-located pairs peaked at 4.2e-11 to 9.0e-11 over 36 to 119 hours. An oven pair at its factory 100 s loop reached 1.36e-9, and one crude-loop oven unit was outside ±1e-10 in 23 % of one-second windows and 2.2 % of 100-second windows. The one measured pair of TCXO units was outside in **24 % of 1 s windows, 0.8 % of 10 s windows and no 100 s window**, over a single hour, with a standing offset of 1.8e-11 because these units lock frequency and not phase. A receiver-synthesised 10 MHz output was outside in 64 % of 1 s windows, and no plain-crystal GPS reference has a published frequency record. Removing a paper air shield from one TCXO unit moved it 6.5e-9 within about five seconds, and every documented loss or recovery of lock in a TCXO or crystal unit exceeds the envelope 6 to 1200 times. The declared rate limits are exceeded at one-second resolution by every unit measured, including a good oven unit; the gap-closing review finds them consistent with the data only as rates between averages of 30 s or longer. Every pair figure comes from units in one room, nearly always on one antenna. Whether the allowances should change is left to a separate note.

## Findings in brief

1. **Short-window behaviour is loop noise.** A locked output is its own oscillator below the loop time constant and GPS above it. The loop also passes GPS timing noise into frequency at about 2ζσx/TC per comparison (theoretical). Measured on one oven pair: one-second scatter fell from 6.06e-11 to 7.14e-12 when the time constant went from 100 s to 1000 s.
2. **Oven units with tuned loops, quiet room.** One Thunderbolt at 250 s: standard deviation 7.3e-12, 6.9e-12 and 5.0e-12 and peak 4.0e-11, 3.5e-11 and 2.2e-11 at 1, 10 and 100 s over 49 h. Co-located oven and rubidium pairs at 1 s: standard deviation 3.6e-12 to 1.7e-11, peak 1.7e-11 to 9.0e-11, over 8 to 119 h.
3. **Oven units with default or crude loops.** Thunderbolt E pair at 100 s: 2σ 1.21e-10, peak 1.364e-9 in 36 h. One BG7TBL: outside ±1e-10 in 22.9 %, 11.0 % and 2.2 % of 1, 10 and 100 s windows.
4. **TCXO units.** One Bodnar Mini over 49 h: standard deviation 5.2e-11, 2.2e-11, 8.5e-12; peak 2.5e-10, 1.05e-10, 4.5e-11. One like pair over one hour: 8.3e-11, 3.3e-11, 1.1e-11; peak 3.8e-10, 1.4e-10, 4.7e-11. A slow-loop TCXO design has an Allan-deviation hump of 1.3e-10 at 100 to 200 s.
5. **Receiver-synthesised and plain-crystal references.** One NEO-M8T 10 MHz pulse over 49 h: standard deviation 2.1e-10, 6.1e-11, 1.6e-11; peak 2.0e-9, 3.8e-10, 9.8e-11. Counting designs correct in quanta of 1.4e-10 to 1.85e-7. No plain-crystal unit has a 1, 10 and 100 s record.
6. **Rates depend on the averaging time.** RMS rate at 1 s resolution: 0.0013 to 0.0037 ppb/s for good oven units and tuned pairs, 0.03 to 0.07 for default or crude oven loops, 0.04 to 0.14 for TCXO units, 0.37 to 1.4 for receiver pulses. The like TCXO pair's maximum rate is 0.40, 0.018 and 4.0e-4 ppb/s at 1, 10 and 100 s.
7. **Standing offsets.** The Bodnar Mini sits at −1.0e-11 to −1.6e-11 in four records from two laboratories and its phase walked 2.02 µs in 49 h. One BG7TBL sat at −9.5e-11. Phase-locked units show parts in 1e13 or less.
8. **Temperature and oven units.** Room cycling of 0.4 to 0.6 °C moved one Thunderbolt by ±1.9e-11. A 0.3 °C/min chamber ramp moved one commercial model by 164 ns (mean 5.1e-11) and several other models not visibly.
9. **Temperature and TCXO or crystal units.** One TCXO unit without its air shield: Allan deviation 4.5e-10 at 1 s, 9.4 times the shielded value, with one-second excursions of −2.3e-9 to +2.9e-9. A firmware-disciplined crystal in a transceiver moved at about 1 ppb/s for 15 s when its fan switched.
10. **Loop order decides the response to a ramp.** A type-II phase-locked loop removes a steady ramp and passes its onset. A frequency-locked loop leaves ramp rate times loop time. In the theoretical model a 50 ppb/K TCXO under settled room cycling departs by 0.06 ppb in a 10 s phase-locked loop, 0.9 ppb in a 60 s one and 1.7 ppb in a 30 s frequency-locked loop.
11. **Steps and transitions.** Antenna loss 6.0e-10 at once; reconnection at least 42 ppb or a phase step; holdover exit 1.2e-7 (anecdote); restart step 55 ppb per second. One receiver's documentation permits steering at 30 ppb/s with 80 to 100 ppb of deliberate offset; another product is quoted at 3 ppb/s.
12. **"OCXO" on the label does not predict locked quality.** Two oven units have about three times the standard deviation and four to five times the peaks of a TCXO-based Mini on the same bench.
13. **Separated sites.** The only bound is a spectral width over a 21 km path: at most 3.7e-10 for the pair, with a floor of 2.5e-10. Separate antennas were used only a few metres apart and on one rooftop.
14. **Verdicts.** Both reviews find the envelope supported for tuned oven units and not supported at 1 s for TCXO or crystal units. Both find the declared rates meaningful only with an averaging time attached.
15. **The evidence is thin.** One like pair of TCXO units for one hour, one unshielded TCXO unit for 1000 s, one receiver pulse, no pair under thermal disturbance, no pair across sites.

## How to read the figures

- **Fractional frequency** is y = (f − f₀)/f₀, written as 1e-10. 1e-10 = 0.1 ppb = 3 mHz at 30 MHz = 1 mHz at 10 MHz. Rates are in ppb/s (1e-9 per second). A time error growing at 1 ns/s is an offset of 1 ppb.
- **GPSDO, locked, holdover.** A GPS-disciplined oscillator steers a local oscillator to GPS time. It is locked while it steers. In holdover it has lost GPS and runs on its last or learned correction.
- **Loop time constant (TC).** The time over which the loop averages GPS timing before it corrects. Below TC the output is the local oscillator; above it, GPS. Vendors' definitions of "time constant" and "damping" were not found (first review), so quoted values are nominal.
- **Phase-locked and frequency-locked.** A phase-locked loop steers the output's phase to GPS time, so time error stays bounded and the long-term mean offset is zero. A type-II loop integrates twice and so also follows a steady frequency ramp. A frequency-locked loop steers frequency only: phase may walk, a small mean offset can stand indefinitely, and a ramp leaves a standing error.
- **Allan deviation (ADEV).** The RMS difference between successive τ-averages of y, divided by √2. OADEV or ODEV is the overlapping estimate, MDEV the modified one, TDEV its time-error counterpart, MTIE the largest time-error change in any window of a given length. An Allan-type deviation is neither a peak nor a rate, and neither review uses it as one.
- **Sample statistics** are the standard deviation (sd), peak and fraction of windows outside ±1e-10 of y averaged over τ. For the two raw records the gap-closing review analysed: sd from non-overlapping τ-averages; peaks and fractions from every overlapping window; y measured from the reference, not from the record mean.
- **Rates.** RMS rate = √2·ADEV(τ)/τ, the RMS change between adjacent τ-averages divided by τ. Maximum rate = the largest change between adjacent τ-averages divided by τ. Both depend on τ.
- **Single and pair.** "Pair" is the difference of two independent units. Where one unit was measured, the reviews estimate a like pair as √2 × sd or ADEV (marked S×√2). Peaks are not scaled; the gap-closing review's rule is that a pair peak lies between the single peak and twice it. "Common antenna" marks units that shared an antenna and a room, which cancels part of the satellite and atmospheric error.
- **Evidence classes** as the two GPSDO reviews assign them: **[P]** peer-reviewed journal; **[P-conf]** conference paper; **[P-thesis]** thesis; **[preprint]**; **[S]** standard; **[M]** manufacturer document, including a designer's own source code; **[C]** community bench measurement with a stated reference; **[A]** anecdote, forum remark or rule of thumb. "plot" marks a value read by eye from a published figure, roughly ±20–30 %.
- **[review-derived]** is arithmetic done in a review and reproduced by its script. **[derived]** is arithmetic done here, shown in place. **Theoretical** marks model output; it is never a measurement.
- **Conditions.** Moderate: settled unit, quiet room, good sky view. Severe: ordinary indoor air movement or HVAC, unshielded board, hours after power-up. Worst case: rapid thermal change, vehicle, loss and recovery of lock. The two reviews file a default-loop or crude-loop unit in a quiet room differently, so tables here label the environment and give the loop in each row.
- **Classes.** This note's crystal class (XO) holds plain-crystal references and receiver-synthesised outputs. The gap-closing review tabulates the raw receiver pulse under TCXO, because the receiver's own clock is a TCXO.
- **Declared allowances**, pairwise with both ends disciplined: envelope ±1e-10 for all classes; rates for steady room / indoor HVAC / rapid thermal change of 0.0067 / 0.1 / 0.4 ppb/s (XO), 0.0033 / 0.05 / 0.2 (TCXO) and 0.0017 / 0.01 / 0.05 (OCXO). Each rate is 0.1 ppb divided by an interval: 15, 1 and 0.25 s (XO); 30, 2 and 0.5 s (TCXO); 60, 10 and 2 s (OCXO) [derived check: 0.1 ÷ 15 = 0.0067; 0.1 ÷ 30 = 0.0033; 0.1 ÷ 60 = 0.0017].

## Receiver timing noise through the loop sets the one-second scatter

One relation explains most class differences: one-second frequency scatter scales inversely with the loop time constant. An oven oscillator can coast for hundreds of seconds, so its loop can average GPS noise away. A TCXO or crystal cannot, so its loop must be short and passes that noise.

**Time constants in use.** A manufacturer gives the optimum as 8 s for a TCXO, 250 s for an OCXO and 2000 s for a rubidium timebase, and as little as 3 s during acquisition ([M], [SRS FS740 manual][srs]). Oven designs run several hundred to 2000 s or more ([C], [N8UR 2020][n20]); 1000 s is common for good ovens, with a quick-lock mode starting at 75 s ([P-thesis], [Lewis 2021][lewis]). One rubidium unit adapted its loop to 3000–6000 s with a dual-band receiver and 7000–11 000 s with an older one ([P], [Beasley 2023][b23]). Hobby guidance is 5–30 s for a plain crystal, 30–100 s for a good TCXO and 100–1000 s for an oven ([A], [Walenius notes][lars]; the same ordering in [A], [time-nuts 2014][steinmetz]). The Bodnar Mini's loop is about 9 s ([C], [N8UR 2023][n23readme]) and the 2016 Bodnar clock's about 15 s ([C], [Riley 2016][riley]).

**The instability hump moves with the time constant** (one unit, [C], plot, MDEV, against a second GPSDO in a very stable laboratory, [Van Baak, tbolt-tc][tbolt-tc]). One Thunderbolt at its default 100 s and damping 1.2: 2e-12 at 1 s, 5e-12 at 10 s, about 9e-12 at 60–100 s, 3e-12 at 1000 s. At 10 s: 1.3e-11, 5e-11, a peak of 6.5e-11 near 25 s, 3e-11 at 100 s. At 100 s with damping 0.3: a peak of 2.8e-11 near 120 s. At 1000 s: 1.7e-12, 2e-12, 2.5e-12, 3e-12.

**One-second scatter scales as 1/TC** (one pair, [P], [Beasley 2023][b23]). Two Thunderbolt E units on one antenna gave a one-second pair standard deviation of 6.064e-11 at 100 s and 7.14e-12 at 1000 s, 36 h each: a ratio of 8.5 for a tenfold change, against 10 predicted, implying a timing noise σx of 2.1–2.5 ns per unit [review-derived].

**Receiver timing noise is the input.** One-pulse-per-second outputs of u-blox receivers against a caesium standard over about six days: ADEV at 1 s about 1e-8 for single-frequency modules and about 4e-9 for dual-frequency ones. Their quantisation sawtooth is 17 ns peak to peak with about a 10 s period (NEO-M8N), 7 ns plus 14 ns steps about every 9 s (NEO-M9N) and about 7 ns (F9P, F9T) ([C], [N8UR 2020][n20]). A manufacturer shows raw GPS at about 3e-9 at 1 s ([M], [SRS][srs]). A ZED-F9T pair had 2.5 times smaller timing error than a LEA-6T pair: 2σ 6.82 against 17.36 ns, peak to peak 24.95 against 58.07 ns ([P], [Beasley 2023][b23]).

**The loop-noise approximation** (theoretical, [first review's script][out1], section 8). A type-II loop with damping ζ that compares phase once per second against white timing noise σx, with no pre-filter, injects about 2ζσx/TC of RMS frequency noise. σx follows from the pulse ADEV as ADEV(1 s)/√3: 5.8 ns single-band, 2.3 ns dual-band. The last column takes the pair peak as 7σ × √2.

| σx | TC 8 s | 15 s | 100 s | 250 s | 1000 s | TC that keeps the pair's 1 s peak inside 1e-10 |
|---|---|---|---|---|---|---|
| 1.0 ns | 2.5e-10 | 1.33e-10 | 2.0e-11 | 8.0e-12 | 2.0e-12 | ≥198 s |
| 2.3 ns | 5.75e-10 | 3.07e-10 | 4.6e-11 | 1.84e-11 | 4.6e-12 | ≥455 s |
| 5.8 ns | 1.45e-9 | 7.73e-10 | 1.16e-10 | 4.64e-11 | 1.16e-11 | ≥1148 s |

The first review's conclusion: no TCXO or crystal can free-run that long inside 1e-10, which is the structural reason those classes miss a 1 s or 10 s envelope and meet it only after long averaging. The approximation is an upper-side guide, as that review warns: designs that pre-filter do better. Two comparisons made here show by how much. With the Mini's 9 s loop and σx of 2.3 ns it gives 5.1e-10 [derived: 2 × 2.3e-9 ÷ 9], ten times the 5.2e-11 measured; the Mini is not a once-per-second type-II loop. For the 250 s Thunderbolt it gives 1.84e-11 RMS, against 7.3e-12 measured with a peak of 4.0e-11. Measured loops that kept the one-second pair peak inside 1e-10 ran at 1000 s (Thunderbolt E 4.2e-11; one low-cost pair 7.7e-11 in one study and ±1.3e-10 in another); loops at 100–150 s did not (1.36e-9; ±2.6e-10).

**Peaks are several times the standard deviation, and tails are not always Gaussian.** Reported peak over 1σ at 1 s is 4.6 to 8.9 for seven oven and rubidium pair datasets and 22.5 for the default-loop Thunderbolt E pair [review-derived]. A hobby rule puts the worst error at a gate at about ten times the worst ADEV at longer τ, and 14 times for one VCTCXO unit ([A], [Walenius 2016][w263]; cautions in the same thread, [A], [msg 100264][w264], [msg 100259][w259]). One low-cost pair's distributions fail normality tests ([P-thesis], [Lewis 2021][lewis]). The Mini is the exception: its peaks are 4.8 standard deviations in 177 655 samples, close to Gaussian (gap-closing review). A worst observed figure grows with observation time.

**Thermal slew is not what limits a shielded unit at these windows.** Every thermally driven rate derived for a locked oven unit is 2e-5 to 8e-5 ppb/s (next-but-one section), one to three orders below the noise-like rates at 1 s. A fast loop also suppresses slow room cycling: in the type-II model a 25-minute cycle passes 95 % through a 1000 s loop, 52 % through 250 s, 15 % through 100 s and 0.4 % through 15 s (theoretical, [script][out1], section 2). The exception is an unshielded TCXO, whose thermal noise sits mostly between 0.1 s and 30 s, where no loop can both remove it and reject GPS noise (gap-closing review, inference).

## What a locked unit does from 1 s to 1000 s

The best-characterised units are four that shared one antenna, one room and one hydrogen maser for 49 hours, plus one hour of two Bodnar units against each other. The gap-closing review computed sample statistics from the posted raw phase data; nothing comparable exists for any other unit.

**Table 1. Sample statistics of τ-averaged fractional frequency** [review-derived from raw data, [script output][out2], section 2]. Triples are for τ = 1 / 10 / 100 s. Rows 1–4 and 6–10: [C], TinyPFA at 0.1 s, passive hydrogen maser, common antenna, same room, first 49.35 h of a 42-day test ([N8UR 2023][n23], [README][n23readme], [METADATA][n23meta]). Row 5: [C], TinyPFA at 0.05 s, one hour, antenna arrangement not stated ([EEVblog thread][eevlbe]).

| # | Unit(s) and loop | Kind | Mean | sd | Largest peak | Windows outside ±1e-10 | RMS rate, ppb/s | Maximum rate, ppb/s |
|---|---|---|---|---|---|---|---|---|
| 1 | Thunderbolt, OCXO, 250 s | single | +9.4e-14 | 7.3e-12 / 6.9e-12 / 5.0e-12 | 4.0e-11 / 3.5e-11 / 2.2e-11 | 0 / 0 / 0 | 0.0022 / 4.2e-4 / 6.0e-5 | 0.026 / 0.0027 / 3.3e-4 |
| 2 | BG7TBL, OCXO, crude loop | single | +9.7e-14 | 8.1e-11 / 6.3e-11 / 4.0e-11 | 4.3e-10 / 3.6e-10 / 2.3e-10 | 22.9 % / 11.0 % / 2.2 % | 0.067 / 0.0046 / 5.8e-4 | 0.55 / 0.025 / 0.0025 |
| 3 | Bodnar Mini, TCXO, about 9 s | single | −1.14e-11 | 5.2e-11 / 2.2e-11 / 8.5e-12 | 2.5e-10 / 1.05e-10 / 4.5e-11 | 6.1 % / <0.01 % / 0 | 0.057 / 0.0032 / 1.0e-4 | 0.29 / 0.015 / 6.1e-4 |
| 4 | NEO-M8T raw 10 MHz time pulse | single | +7.7e-14 | 2.1e-10 / 6.1e-11 / 1.6e-11 | 2.0e-9 / 3.8e-10 / 9.8e-11 | 63.8 % / 11.5 % / 0 | 0.37 / 0.0082 / 2.7e-4 | 2.8 / 0.053 / 0.0014 |
| 5 | LBE-1420 − Mini, two TCXO units | like pair | +1.78e-11 | 8.3e-11 / 3.3e-11 / 1.1e-11 | 3.8e-10 / 1.4e-10 / 4.7e-11 | 24.0 % / 0.8 % / 0 | 0.088 / 0.0049 / 1.2e-4 | 0.40 / 0.018 / 4.0e-4 |
| 6 | Mini − Thunderbolt | cross pair | −1.15e-11 | 5.3e-11 / 2.3e-11 / 9.9e-12 | 2.6e-10 / 1.05e-10 / 5.6e-11 | 6.3 % / 0.01 % / 0 | 0.058 / 0.0032 / 1.2e-4 | 0.29 / 0.016 / 6.2e-4 |
| 7 | Mini − BG7TBL | cross pair | −1.15e-11 | 9.6e-11 / 6.6e-11 / 4.1e-11 | 5.0e-10 / 3.3e-10 / 2.2e-10 | 31.0 % / 13.1 % / 2.8 % | 0.088 / 0.0056 / 5.8e-4 | 0.62 / 0.030 / 0.0026 |
| 8 | BG7TBL − Thunderbolt, two OCXO units | pair | +3e-15 | 8.0e-11 / 6.2e-11 / 3.9e-11 | 4.3e-10 / 3.6e-10 / 2.2e-10 | 22.6 % / 10.5 % / 2.2 % | 0.068 / 0.0046 / 5.7e-4 | 0.55 / 0.025 / 0.0025 |
| 9 | Mini − NEO-M8T pulse | cross pair | −1.14e-11 | 2.2e-10 / 6.5e-11 / 1.8e-11 | 1.9e-9 / 3.9e-10 / 9.9e-11 | 65 % / 14.0 % / 0 | 0.38 / 0.0087 / 2.9e-4 | 2.8 / 0.054 / 0.0016 |
| 10 | NEO-M8T pulse − Thunderbolt (script output only) | cross pair | −2e-14 | 2.1e-10 / 6.2e-11 / 1.7e-11 | 2.0e-9 / 3.8e-10 / 1.03e-10 | 63.9 % / 11.9 % / <0.01 % | 0.37 / 0.0082 / 2.8e-4 | 2.8 / 0.053 / 0.0015 |

Row 5 at other gates: 0.05 s, sd 1.22e-10, peaks +7.8e-10 / −6.7e-10, 41.5 % outside, RMS 1.8 and maximum 14 ppb/s; 5 s, sd 4.8e-11, peaks +1.9e-10 / −1.6e-10, 5.1 %, 0.014 and 0.047 ppb/s; 30 s, sd 1.7e-11, peaks +7.0e-11 / −3.6e-11, none outside, 8.0e-4 and 0.0027 ppb/s. Its measured sd at 1 s is 1.12 times the √2 estimate from one Mini (7.4e-11), so the two units are independent at 1 s [review-derived].

**Table 2. Allan-type deviations of single units and pairs.** ADEV unless marked. RMS rates are [review-derived] as √2·ADEV/τ, for one unit unless the row is a pair. Laboratory, static antenna.

| Unit, loop, reference, record | 1 s | 10 s | 100 s | 1000 s | RMS rate at 1 / 10 / 100 s, ppb/s | Class, source |
|---|---|---|---|---|---|---|
| **Oven units** | | | | | | |
| Z3805A vs passive maser, 5 d | 9.47e-13 | 6.54e-13 | 7.23e-13 | 1.29e-12 | 0.0013 / 9.3e-5 / 1.0e-5 | [C] [N8UR blog][n22] |
| Z3801A (plot) | 8e-13 | 3.8e-13 | 7e-13 | 1.2e-12 | — | [C] [Van Baak, gpsdo][tvbgpsdo] |
| Unit A vs UTC(NIST), two 60-day runs | 1.21e-12 | 1.13e-12 | 3.13e-12 | 1.56e-12 at 1 h | — | [P-conf] [Lombardi 2005][l05] |
| Unit B, same test | 3.61e-12 | 6.57e-12 | 1.40e-11 | 4.62e-12 at 1 h | — | same |
| FS740 OCXO "typical" (plot) | 2e-12 | 1.5e-12 | 3e-12 | 4e-12 at 500 s | — | [M] [SRS][srs] |
| Thunderbolt, factory 100 s, vs active maser, about 750 000 s (plot) | 2.5e-12 | 7e-12 | 1.05e-11 | 3e-12 | 0.0035 / 0.0010 / 1.5e-4 | [C] [Van Baak, tbolt-8d][tbolt-8d] |
| Thunderbolt, 250 s, 49 h (OADEV) | 1.5e-12 | 3.0e-12 | 4.3e-12 | — | 0.0022 / 4.2e-4 / 6.0e-5 | [C] Table 1 |
| Thunderbolt; Fury; Miller design, one unit each (plot) | 1.1e-12; 1.2e-12; 5.5e-13 | 4.5e-12; 4e-12; 2e-12 | 6.5e-12; 3.8e-12; 3.5e-12 | 1.6e-12; 2.5e-12; 1.1e-12 | — | [C] [Van Baak, gpsdo][tvbgpsdo] |
| BG7TBL "K1MU" vs passive maser, 5 d | 3.39e-12 | 7.32e-12 | 1.06e-11 | 4.98e-12 | — | [C] [N8UR blog][n22] |
| BG7TBL "W7WS", "K7KMQ", same test (plot) | 4–6e-12 | 9.5e-12 | 2e-11 | 2.9e-11 | 0.0071 / 0.0013 / 2.8e-4 | same |
| BG7TBL, 49 h (OADEV) | 4.8e-11 | 3.3e-11 | 4.1e-11 | — | 0.067 / 0.0046 / 5.8e-4 | [C] Table 1 |
| HP 58503A specification | 5e-12 | 5e-12 | 5e-11 | 5e-11 | — | [M, as quoted by C] [Van Baak, z3801a-osc][z3801osc] |
| **Oven and rubidium pairs** (ODEV) | | | | | | |
| Thunderbolt E pair, 100 s, common antenna, 284 h | 3.53e-11 | 3.75e-11 | 1.92e-11 | — | 0.050 / 0.0053 / 2.7e-4 | [P-conf] [Beasley & Ritchie 2022][b22] |
| Thunderbolt E pair, 1000 s, same | 2.62e-12 | 3.99e-12 | 2.91e-12 | — | 0.0037 / 5.6e-4 / 4.1e-5 | same |
| Rubidium pair, same | 1.03e-12 | 1.67e-12 | 1.91e-12 | — | — | same |
| Low-cost oven pair, 1000 s, zero baseline, 8 h | 1.9e-11 | 2e-12 at 16 s | 2.6e-12 at 140 s | 2.9e-12 | 0.027; 1.8e-4 at 16 s; 2.6e-5 at 140 s | [P-thesis] [Lewis 2021][lewis] |
| MEMS oven oscillator, three units on three rooftop antennas, pair value (plot) | 7.1e-12 | 6.4e-12 | 2.3e-12 | 1.4e-12 | 0.010 / 9.0e-4 / 3.2e-5 | [preprint] [Lau 2026][lau] |
| **TCXO units** | | | | | | |
| Bodnar Mini vs maser, 49 h (OADEV) | 4.06e-11 | 2.23e-11 | 7.3e-12 | — | 0.057 / 0.0032 / 1.0e-4 | [C] Table 1 |
| Bodnar Mini vs passive maser, 5 d (plot) | 4.5e-11 | 2.5e-11 | 6e-12 | 1.8e-12 | 0.064 / 0.0035 / 8.5e-5 | [C] [N8UR blog][n22] |
| Bodnar, maker's plot, vs rubidium, 13 h 36 min; 1–10 s near the counter floor | 5.13e-11 | 2.03e-11 | 3.09e-12 | 8.69e-13 | — | [M] [Bodnar plot][bodadev] |
| Bodnar Mini "versus UTC(NIST)", method not described (plot) | 3.8e-10 | 4.7e-10 at 8 s | 5.8e-11 at 128 s | 1.35e-11 at 1024 s | 0.54 at 1 s | [C] [Lombardi 2023][l23] |
| 2016 Bodnar two-output clock vs rubidium, overnight (ODEV) | 1.00e-10 | 2.12e-10 at 8 s; 2.44e-10 at 16 s | 1.47e-10 at 128 s | 2.5e-11 at 1024 s | 0.14; 0.037 at 8 s; 0.0016 at 128 s | [C] [Riley 2016][riley] |
| LTE-Lite class, air-shielded, lengthened loop, maker's record | 5.61e-11 | 6.92e-11 | 1.32e-10 | 2.98e-11 | 0.079 / 0.0098 / 0.0019 | [M] [Jackson 2014][jl14] |
| LTE-Lite vs caesium, shielded, 1000 s (plot) | 4.8e-11 | 5.2e-11 | 8e-11 | — | 0.068 / 0.0074 / 0.0011 | [C] [Van Baak, LTE-Lite][ltelite] |
| FS740 TCXO "typical" (plot) | 3e-11 | rising; 1e-10 at 20–30 s | 5e-11 | 5e-12 | 0.042; 0.0057 at 25 s; 7.1e-4 | [M] [SRS][srs] |
| u-blox LEA-M8F vs caesium, 12 h (plot) | 1e-10 | 2e-10 | 2.5e-11 | 3e-12 | 0.14 / 0.028 / 3.5e-4 | [C] [N8UR 2020][n20] |
| DOT050 VCTCXO design, one unit | 7e-11 | 7e-11 | 7e-11 | — | 0.099 / 0.0099 / 9.9e-4 | [A] [Walenius 2016][w263] |
| **Receiver-synthesised outputs** | | | | | | |
| 10 MHz time pulses of four receivers (NEO-M8N, M8T, M9N, ZED-F9T) vs rubidium, 2 h each, 1 ms sampling (plot) | 6e-10 to 1e-9 | 4e-11 (F9T) to 2e-10 (M8N, M9N) | 1e-11 (F9T) to 1e-10 | 1e-12 (F9T) to 1.5e-11, few samples | 0.8–1.4 at 1 s | [C] [N8UR 2020][n20] |
| NEO-M8T pulse vs maser, 49 h (OADEV) | 2.62e-10 | 5.8e-11 | 1.9e-11 | — | 0.37 / 0.0082 / 2.7e-4 | [C] Table 1 |

Further points on Table 2. Thirteen free-running Z3801A oscillators span 3e-13 to 8e-12 at 100 s ([C], [Van Baak][z3801osc]). Two Z3801A and two Thunderbolts on one antenna for about nine days gave a pair ADEV no worse than 4e-12 ([C], [febo comparison][febocomp]). The DOT050 unit's own notes show about 1.1e-10 to 1.2e-10 at 1 s, a hump near 2.2e-10 at 50–60 s and 3.67e-11 to 1.03e-10 at 200 s across four loop settings ([C], plot, [Walenius notes][lars]). The LEA-M8F also reads about 4e-11 at 0.1 s, 7e-11 at 30 s and 3e-13 at 10⁴ s. A Jackson Labs TCXO specification promises below 1e-10 at 1000 s only with no motion or airflow ([M], [GPSTCXO specification][gpstcxo]). One manufacturer states 1e-11 only for averaging beyond 24 h ([M], [Ettus manual][ettus]).

**No single "TCXO GPSDO" curve exists.** The hump sits where the loop puts it: flat near 5e-11 below about 3 s for the Mini, 2.4e-10 at 16–32 s for the 2016 Bodnar clock, 1.3e-10 at 100–200 s for the Jackson Labs unit, about 2.2e-10 near 50 s for the DOT050 unit. The 10 s and 100 s figures of two designs differ by up to tenfold in opposite directions (gap-closing review).

**Other peak statistics** (not Allan deviations; one unit or pair each):

- Thunderbolt at factory settings, about 8.7 days against a maser: frequency "almost always" inside ±1e-10 at every averaging time including 1 s and 10 s; 100 s averages almost always inside ±4e-11; 1000 s averages usually inside ±5e-12. The plot shows 1 s data mostly within ±4e-11 with spikes clipped at the ±1e-10 plot limit, and 10 s averages mostly within ±3e-11 with spikes to about ±9e-11 ([C], [tbolt-8d][tbolt-8d]).
- Oven and rubidium pairs on a common antenna, one-second pair frequency: Thunderbolt E with tuned loops, 1σ 7.15e-12, 2σ 1.43e-11, maximum 5.65e-11; rubidium pair 4.56e-12 and 4.08e-11; rubidium against Thunderbolt E 1.21e-11, 2.42e-11 and 8.99e-11; all over 119 h ([P-conf], [Beasley & Ritchie 2022][b22]). Over 36 h: Thunderbolt E at 100 s, 1σ 6.064e-11, 2σ 1.211e-10, maximum 1.364e-9; at 1000 s, 7.14e-12, 1.428e-11 and 4.20e-11; two rubidium pairs 4.64e-12 and 2.47e-11, 3.64e-12 and 1.74e-11 ([P], [Beasley 2023][b23]).
- One low-cost oven pair at zero baseline, 8 h of 1 s data, in a laboratory with up to 20 °C daily variation: short-term pair frequency ±2.6e-10 at a 150 s loop and ±1.3e-10 at 1000 s ([P-thesis], [Sandenbergh 2019][sand]). The same pair later, at 1000 s: σ 1.67e-11, peak to peak 1.49e-10, largest magnitude 7.71e-11 ([P-thesis], [Lewis 2021][lewis]).
- Bodnar Mini with a separate antenna a few metres from the reference's, counter readings over at least 24 h, gate not stated: σ 6.4e-11, peaks +6.2e-10 / −2.6e-10 ([C], [Reeve 2023][reeve], [review-derived]).
- 2016 Bodnar clock, overnight: 1 s record fills about ±0.7e-9 to ±1.0e-9 with spikes of +2.3e-9 and −2.2e-9 (plot, [Riley 2016][riley]). LEA-M8F: dithers about ±3e-10 over 10–40 s, spikes near 6e-10 (text) and 8e-10 (plot) ([N8UR 2020][n20]). DOT050 unit: largest 1 s error 1e-9 ([A], [Walenius 2016][w263]).
- KiwiSDR with standard GPS aiding, 1 s readings at 10 MHz: mean −3.7e-9, σ 4.6e-9 [review-derived]; the authors call it intermittent correction, not lock ([C], [Griffiths 2022][grif1]).

**Standing offsets separate frequency-locked from phase-locked units.** The Mini's mean is −1.0e-11 (Reeve), −1.14e-11 (49 h), −1.55e-11 (42 days, as its author states) and −1.57e-11 (an earlier 5-day record). Hourly means range from −1.87e-11 to +3.6e-13 and six-hour means from −1.38e-11 to −8.9e-12. An LBE-1420 minus a Mini is +1.78e-11 over one hour. The gap-closing review concludes that the Mini behaves as a frequency-locked synthesiser, and that a pair of one such unit and one phase-locked unit carries a bias of 0.11 to 0.19 of the envelope before any noise. Among oven units one BG7TBL held −9.53e-11 over five days, with end-of-run averages from −1.08e-10 at 1 s to −7.45e-11 at 1000 s; an older one read about 2 mHz at 10 MHz (2e-10; [A/C], [EEVblog][eevbg]); a 2020-built one about 4e-13; the Z3805A +1.45e-14 ([C], [N8UR blog][n22]). The BG7TBL in Table 1 has no offset and wanders about zero, with hourly means from −5.7e-12 to +4.8e-12; the Thunderbolt's hourly means stay within ±2.4e-12. The low-cost phase-locked pair shows a few parts in 1e13 ([Sandenbergh 2019][sand]). The LEA-M8F data sheet claims only ≤5 ppb locked accuracy ([M], [data sheet][m8fds]).

**Time error is bounded for phase-locked units and unbounded for the Mini.**

| Unit or pair | Time error | Record | Class, source |
|---|---|---|---|
| Thunderbolt, factory settings | always within ±10 ns of the mean | 8.7 d | [C] [tbolt-8d][tbolt-8d] |
| Fury | wander approaching 4 ns over 10 min (6.7e-12 mean [review-derived]) | — | [C] [Van Baak, fury][fury] |
| Four commercial units vs UTC(NIST) | nearly all one-minute readings within ±50 ns | two 60-day runs | [P-conf] [Lombardi 2005][l05] |
| Pairs, common antenna: rubidium; Thunderbolt E at 100 s; mixed | 1σ 5.72, 2.12, 6.19 ns; peak 19.60, 9.88, 30.04 ns | 6 d | [P-conf] [Beasley & Ritchie 2022][b22] |
| Pairs: Thunderbolt E at 100 s; at 1000 s; two rubidium pairs | 1σ 2.12, 2.19, 4.42, 3.06 ns; peak to peak 17.80, 16.50, 23.70, 35.63 ns | 6 d | [P] [Beasley 2023][b23] |
| Low-cost oven pair | ±5.5 ns at 150 s, ±3 ns at 1000 s; later σ 2.16 ns, 9.64 ns peak to peak; MTIE 0.077, 0.33, 2.0, 6.5, 9.6 ns at 1, 16, 140, 1000, 8200 s | 8 h | [P-thesis] [Sandenbergh][sand], [Lewis][lewis] |
| Two OCXO models, two units each, shared rooftop antenna | one model: sd up to 28 ns, MTIE above 100 ns in 30 min (≥5.6e-11); other: up to 1 ns, 10–25 ns in 30 min (5.6e-12 to 1.4e-11) | locked >72 h | [P-conf] [Beuster 2024][beuster] |
| Thunderbolt, BG7TBL, NEO-M8T pulse | phase peak to peak 28.8, 55.6, 33.5 ns | 49 h | [C] Table 1 |
| Bodnar Mini | phase walks 2.02 µs peak to peak | 49 h | [C] Table 1 |
| LBE-1420 − Mini | 65.7 ns peak to peak | 1 h | [C] Table 1 |
| LTE-Lite class, shielded | sd 13.3 ns, range −38.1 to +45.5 ns | 6.14 h | [M] [Jackson 2014][jl14] |
| GPSTCXO and 2016 Bodnar clock, each vs rubidium, τ = 20 s | about 47 and 67 ns peak to peak, mostly uncorrelated; steep segments give 1.5e-10 to 7.7e-10 over 60–200 s | 80 min | [C] plot [Riley 2016][riley] |

The first review's reading: pair wander of 2–6 ns at 1σ is 22–65° of carrier phase at 30 MHz and under 0.3° at 137 kHz, and it does not grow with integration time; a standing 1e-10 is 108° per 100 s at 30 MHz and 49° per 10⁴ s at 137 kHz [review-derived].

## A loop's order decides what a temperature ramp leaves behind

Five loop arrangements appear in the reviews, and they treat a temperature ramp differently.

- **Phase-locked, type-II.** Most oven GPSDOs, and one hobby design with a time constant settable from 4 to 32 000 s ([A], [Walenius notes][lars]). It removes a steady ramp in frequency.
- **Frequency-locked.** Suspected in BG7TBL units that show a standing offset ([C], [N8UR blog][n22]). The Mini behaves this way: its internals are a u-blox receiver, a microcontroller, a jitter-attenuating clock multiplier and a TCXO ([A], [Klofas 2022][klofas]). The LEA-M8F's manager runs once per second in a frequency-locked or a phase-locked mode depending on the reference source ([M], [integration guide][m8fig]).
- **Counter-disciplined.** The firmware counts the oscillator between 1 pps edges and corrects in quanta: QRP Labs ProgRock, ProgRock2 and Ultimate3S, RFzero, and one published sensor-node design. A 1 s count resolves 3.7e-8 at 27 MHz and 1e-7 at 10 MHz [review-derived].
- **Receiver-synthesised or software-corrected.** A receiver's high-rate time pulse is synthesised numerically from its own clock. The KiwiSDR does not steer its clock at all; it folds each GPS solution into a running estimate and retunes its software oscillators ([M], [`clk.cpp`][kiwiclk]).
- **Firmware-disciplined crystal in a transceiver.** The Icom IC-9700 adjusts an uncompensated 49.152 MHz VCXO to an external 10 MHz; it is not a phase lock ([C], [AB4OJ report][ab4oj], as documented in [review-tcxo-amateur-transceivers][trx]).

**Theory** (theoretical; [first review's script][out1], sections 1, 2 and 7). For a type-II loop with natural frequency ωn = 1/TC, an oscillator ramp R = temperature coefficient × dT/dt gives a transient frequency error peaking at k·R/ωn, with k = 0.368 at ζ = 1 and 0.456 at ζ = 0.707, no steady frequency error, and a standing time error R/ωn². A frequency step appears in full at once and leaves a peak time error k·Δy/ωn. A first-order frequency loop lags a ramp by rate × time constant (gap-closing review). Worked cases:

- Oven of 5e-10/°C under ±0.25 °C room cycling with a 25-minute period: residual 1.9e-11 at a 100 s loop, 6.5e-11 at 250 s, 1.2e-10 at 1000 s. With 6.7e-12/°C the residual is below 2e-12 at any loop. Slow-loop values are upper-side because the oscillator's thermal mass is ignored.
- The same oven in a 1.3 °C/h ramp: onset peak 6.6e-12 (100 s) to 6.6e-11 (1000 s); in a 0.3 °C/min chamber ramp, 8.7e-11 to 8.7e-10, with a standing time error of 24 ns to 2.4 µs.
- A TCXO with an assumed local slope of 1e-7/°C: 1.4e-10 to 6.9e-10 for loops of 3 to 15 s at the peak slope of ±0.3 °C room cycling, and 1.8e-9 to 9.2e-9 at 1 °C/min. A measured 5e-8/°C hobby VCXO leaves 1.7e-11 under room cycling at an 8 s loop.
- A TCXO of 2.8 to 4.2 ppb/°C moves at 0.023–0.035 ppb/s in a 0.5 °C/min ramp and 0.14–0.21 ppb/s at 3 °C/min; at 0.035 ppb/s a first-order loop of 10 s lags by 3.5e-10 and one of 30 s by 1.05e-9 ([gap-closing script][out2], section 1.15). The slopes are measured: 2.8 ppb/°C mean and 4.2 ppb/°C from −20 to +10 °C ([P], [Boehmer and Bilén 2021][boehmer]), up to 3.5 ppb/°C ([P], [Bui 2022][bui]).

**The thermal-slew model** (theoretical; [README][model], [results][modelres]) runs the same two loop types behind assumed thermal lags. It contains only the thermal half of the trade: no GPS noise, quantisation, sawtooth or holdover. Figures are for one reference; the README takes the per-unit share of a ±0.1 ppb pair envelope as ±0.05 ppb if both ends add. Each cell gives peak departure in ppb, then the ten-second rate in ppb/s.

| Reference and loop (model id) | Settled room cycling, 1.3 °C, cased | Bare board, 3.7 °C cycling | Local air step of +10 °C, cased | Carried across a 30 °C step |
|---|---|---|---|---|
| Crystal 0.7 ppm/K, phase-locked 10 s (D2) | 0.27; 0.0052 | 3.15; 0.062 | 11.5; 0.58 | 108; 5.64 |
| Crystal, frequency-locked 10 s (D12) | 6.02; 0.027 | 43.1; 0.32 | 86.2; 1.27 | 669; 12.1 |
| Crystal, frequency-locked 60 s (D13) | 33.5; 0.15 | 237; 1.60 | 482; 3.86 | 3431; 34.6 |
| TCXO 50 ppb/K, phase-locked 10 s (D4) | 0.061; 0.0031 | 0.65; 0.038 | 7.86; 0.73 | 77.1; 7.07 |
| TCXO, phase-locked 60 s (D5) | 0.88; 0.010 | 8.05; 0.13 | 23.8; 1.85 | 225; 18.1 |
| TCXO, frequency-locked 30 s (D14) | 1.72; 0.014 | 14.5; 0.15 | 24.5; 1.86 | 231; 18.2 |
| TCXO, frequency-locked 300 s (D15) | 7.67; 0.051 | 52.5; 0.46 | 127; 2.18 | 730; 21.3 |
| Single-oven OCXO 0.5 ppb/K, phase-locked 100 s (D9) | 0.0095; 5e-5 | 0.067; 4.7e-4 | 0.11; 7.7e-4 | 0.74; 0.0065 |
| Same, phase-locked 1000 s (D10) | 0.069; 2.4e-4 | 0.31; 0.0015 | 1.31; 0.0027 | 5.90; 0.018 |
| Same, frequency-locked 300 s (D16) | 0.036; 2.0e-4 | 0.18; 0.0013 | 1.02; 0.0023 | 4.68; 0.016 |
| High-grade OCXO 0.01 ppb/K, phase-locked 1000 s (D11) | 0.001; 2.7e-6 | 0.004; 1.6e-5 | 0.021; 3.5e-5 | 0.087; 2.1e-4 |

The model's stated result: a phase-locked loop passes only changes of ramp rate, roughly loop time squared times the rate of change of slew, and a frequency-locked loop leaves ramp rate times loop time. For the commodity crystal under settled room cycling the peak departure is 0.011 ppb (phase-locked, 2 s), 0.27 (10 s), 2.3 (30 s), 6.0 (frequency-locked, 10 s) and 34 (60 s). Short loops reject temperature and admit satellite noise; long loops do the opposite. Its limits: smooth idealised disturbances; assumed thermal lags (the only measured time scale for an oscillator package is read from one published plot); a TCXO slope of 50 ppb/K, which is a datasheet-limit class and far above the 2.8–4.2 ppb/°C measured above; no TCXO hysteresis or micro-jumps; loop times mapped only approximately onto vendor settings. The README's one comparison with a disciplined unit is loose: the shield-removal record below (about 6.5 ppb within about 5 s) against a free-running 50 ppb/K TCXO in a 10 °C local step (2.7 ppb/s over 1 s, 2.2 over 10 s), the same order with no loop in the modelled case.

**Table 3. Every measurement of a locked unit under temperature change or airflow in the inputs.**

| Unit | Disturbance | What moved | Frequency and rate [review-derived] | Sample, class, source |
|---|---|---|---|---|
| Thunderbolt, loop setting not stated | A/C fault: air 22.2 → 24.0 °C over about 2.5 h, fastest about 1.3 °C/h | phase +1 → −11.5 ns, then → +9 ns within about 40 min | −7e-12, then +1.8e-11 on the steep part (9.5e-12 over the whole recovery); change of about 2.5e-11 in about 1350 s, about 2e-5 ppb/s | 1 unit vs caesium, plot; [C] [tbolt-temp][tbolt-temp] |
| Same | Room cycling 0.4–0.6 °C peak to peak, about 25 min period | phase 8–10 ns peak to peak | amplitude 1.9e-11; rate amplitude 7.9e-5 ppb/s | same |
| Same | Air +0.6 °C then −1.5 °C | phase +12 → −12 ns over about 1.5 h | mean −4.4e-12 | same |
| One commercial OCXO clock, model not named | Chamber 22.3 → 33.7 °C in 40 min, to 6 °C in 80 min, back in 40 min | time −5 → −59 → +105 ns, turning points lagging about 15 min | −2.3e-11 on the first ramp; +5.1e-11 across the swing; change of about 7.4e-11 in about 1800 s, about 4e-5 ppb/s. Peak frequency not reported | vs UTC(NIST); [P-conf] [NIST 3230][n3230] |
| Same | 29.7 → 22.3 °C transition; 2 °C steps with 4 h dwells | about 110 ns step, about 2 h to remove; brief shifts for the 2 °C steps | 1.5e-11 mean during recovery; doubling the loop gains halved the excursion | same |
| Several other models | Same chamber tests | no noticeable variation | — | same |
| Three commercial clocks (two OCXO, one double-oven) | ±20 °C steps between +5 and +45 °C; 3 °C shocks | phase jumps in multiples of 100 ns or 25 ns plus about 20 ns; 3 °C shocks steered out over several hours at factory gains | holdover slopes −4.2e-10/°C and −6.2e-10/°C; double-oven near zero | [P-conf] [NIST 3226][n3226] |
| Disciplined clocks in general | Sudden or gradual indoor temperature change | 1 pps shifts or steps by several ns, usually reversing | antenna cable well under 1 ps/°C/m, antenna of order 10 ps/°C, total delay variation typically 2–5 ns | [P] [Lombardi 2016][l16] |
| Fury | Brief change of laboratory airflow (possible cause) | one phase spike | — | 1 unit; [C] [fury][fury] |
| LTE-Lite TCXO unit, shielded throughout | Paper air shield in place | 1 s averages within about ±1.5e-10 of a trend of +1.0e-9 per 1000 s | ADEV 4.8e-11, 5.2e-11, 8e-11 at 1, 10, 100 s | 1 unit, 1000 s, vs caesium, lock state and loop not stated, plot; [C] [LTE-Lite][ltelite], [post][tvbpost] |
| Same, unshielded throughout | Still room air | 1 s averages −2.3e-9 to +2.9e-9 around −7e-10 | ADEV 1.0e-10 at 0.1 s, 4.5e-10 at 1 s, 5.0e-10 at 2 s, 3.0e-10 at 10 s, 1.1e-10 at 50 s, 1.3e-10 at 100 s; 9.4, 5.8 and 1.6 times the shielded values at 1, 10, 100 s; RMS rate 0.64, 0.042, 0.0018 ppb/s | same |
| Same, shield removed at about 300 s | Gradient shock, no change of room temperature | about +6.5e-9 within about 5 s; 1 s scatter about ±2e-9; +3e-9 at 330 s to −4e-9 at 500 s and −9e-9 at 1000 s | at least 1.3 ppb/s at 5 s resolution; then −0.041 ppb/s over 170 s and −0.018 over 670 s; about 1.5e-8 peak to peak | same |
| Same, shield replaced at about 310 s | — | scatter collapses at once; mean climbs +0.2e-9 → +2.0e-9 in 160 s → +5.0e-9 at 1000 s, not settled | +0.011 ppb/s over 160 s; +0.007 over 680 s | same |
| Counter-disciplined TCVCXO, resolution 1.52 ppb | Bench, corrected every 34 s, 54 h | worst-region 3σ 1.15 ppb; RMS time error 204 ns per 1800 s | 1σ 3.8e-10; mean 1.1e-10 over 1800 s | 1 unit; [P] [Boehmer and Bilén 2021][boehmer] |
| Same | Bench, corrected every 1837 s, 45 h, laboratory HVAC cycle visible | 3σ 1.53 ppb; 1.68 µs | 1σ 5.1e-10; mean 9.3e-10 | same |
| Same | Chamber replaying Antarctic surface temperatures (below 0.07 °C per minute), every 1837 s, 160 h | 3σ 5.98 ppb; 5.03 µs; short-τ stability about three times worse | 1σ 2.0e-9; mean 2.8e-9 | same |
| GPSTCXO evaluation board | Ambient change; wind outdoors | lock indicator occasionally out; up to about 15 min to lock | — | [A] [Baltic Lab 2012][baltic] |
| IC-9700 crystal, firmware-disciplined | Fan switching while transmitting | 2.3 Hz jump at 1241.1 MHz; +18 Hz in 15 s; −21 Hz in 15 s; 33 Hz in 105 s | step 1.85e-9; +0.97 and −1.13 ppb/s at 15 s resolution; excursion 2.7e-8 | 1 unit; [C] [AB4OJ][ab4oj] via [the transceiver review][trx] |
| Plain 27 MHz crystal, counter-disciplined | Bare against foam-covered | below 105 mHz against below 13 mHz at 27 MHz, no averaging time | 3.9e-9 and 4.8e-10; ratio 8 | specification; [M] [RFzero][rfzrf] |
| Earlier DDS kit, calibrated between transmissions | Roof at 5 °C in wind | stored calibration scatter 1.6 Hz (20 Hz step) and 0.1 Hz (1 Hz step), scaled to 7 MHz | 2.3e-7 and 1.4e-8 | [M] [Huff-Puff note][u3hp] |

Anecdote adds direction, not numbers. In a room without air conditioning a long loop gives large timing swings when a window opens, and the default 100 s reduces them drastically ([A], [time-nuts 2014][palmer]). A worked example: a 1000 s loop, 2 °C in 1000 s and 5e-11/°C leave 1e-10 uncorrected ([A], [Walenius 2016][w265]). Rate of temperature change, not magnitude, is what matters ([A], [Van Baak 2009][tvb09]). Thunderbolt oscillator temperature coefficients are bimodal, one group about a hundred times worse ([A], [time-nuts 2012][tn1212]). A manufacturer's engineer ranks changes of airflow above ambient changes in still air, names the receiver's own TCXO as among the most airflow-sensitive parts, and reports that lightly blowing on one timing receiver makes it lose lock ([A], [Jackson 2012][jl12]); production LTE-Lite units carry a blob of rubber on the TCXO and are probably better shielded than the board tested ([A], [thread][tvbreply]). TCXOs show hysteresis of two to three times the data-sheet figure under cycling ([A], [time-nuts 2020][tn20]). The 2016 Bodnar evaluation attributes the random-walk noise below its 15 s loop to TCXO thermal sensitivity in an ordinary room ([C], [Riley 2016][riley]). A receiver maker says a fast temperature change at the oscillator can cost phase lock, without a limit value ([M], [u-blox UBX-21003407][ubxmig]).

Three readings from the reviews. The first review's model-only estimate of a draught on a short-loop TCXO was 2e-9 to 9e-9; the LTE-Lite records later showed ±2e-9 to ±3e-9 in still air and 6.5e-9 on shield removal, the same order, though that unit's loop and local slope are unknown (comparison made here). The chamber result for the counter-disciplined unit bounds what a coarse loop that corrects every half hour does; it is not representative of a 1 Hz loop (gap-closing review). For oven units, the chamber excursions fit a loop of 140–240 s if read as the type-II standing error, which would predict onset transients of 1.5–2.2e-10; the measured mean of 5e-11 is several times lower, so the unit's own thermal lag smooths the ramp (first review, assumption-heavy).

**Context for the oven class from recent literature.** An ovenised MEMS oscillator with a residual sensitivity of −1.2 ppb/°C (about 2.4 ppb/°C over −40 to 85 °C) showed no discernible change in a ramp of 32 °C in 4 minutes; a commercial miniature OCXO in the same paper's comparison table is listed at ±0.5 to 2 ppb/°C with a maximum ramp of 1 °C/min, which free-running gives 0.008 to 0.033 ppb/s, 0.17 to 0.67 of the declared OCXO rapid value before any loop action ([P], [Wojciechowski and Olsson 2015][woj], [review-derived]). A model of a single-oven 10 MHz OCXO keeps an Allan deviation of order 1e-13 at 100 s only when ambient fluctuation is below 10 mK at 1 to 100 s ([P], abstract only, [Xu 2023][xu]). That review found no recent measured rate for any GPSDO class.

## Steps, warm-up and lock transitions are larger than the envelope

Nothing in the inputs supports the declared envelope or rates across a lock transition, and several units step by more than the envelope while locked. Sizes are in the closing [steps and transitions table](#steps-and-transitions); this section gives the reading.

**Correction steps.** A coarse correction is not a rate. The LEA-M8F alternates between about +2.5e-10 and −3.5e-10, a step of 6.0e-10 with a dwell of about 13 s, so any rate sized for thermal drift is violated at every transition while the mean over a few dwells stays accurate; at 30 MHz each dwell advances the carrier about 42° relative to the mean (first review, [review-derived]). The ProgRock2 moves by at least 1.37e-10 every second by design; the ProgRock's default update threshold is 1852 times the envelope; the Ultimate3S calibrates only between transmissions, so the transmission itself is undisciplined (gap-closing review, from the manuals; no measurement exists). Oven units resolve far finer: 8.3e-12 per DAC step for the Z3801A, dithered to about 5e-13.

**Apparent one-second jumps need a noise-floor check.** Jumps of 5e-10 each second on a Trimble Mini-T turned out to be leakage from another 10 MHz source; after the fix its ADEV was about 3e-11 from 0.1 to 100 s at a 100 s loop ([A], [time-nuts 2023][kaashoek]).

**Warm-up takes hours for long loops.** A Thunderbolt E at 1000 s needs about 3.5 h to reach optimal lock, and the laboratory units were settled at least two days ([P-conf], [Beasley & Ritchie 2022][b22]). Field nodes powered within the hour showed 33 ns of pair time error and a frequency excursion peaking at 3.07e-11 at 640 s, more than three times the laboratory 2σ ([P], [Beasley 2023][b23]). One BG7TBL read up to 4e-10 on a 10 s gate for hours after start ([A/C], [EEVblog][eevbg]). A vehicle test warmed its units 14 h plus 2 h ([Engelhardt 2026][eng]). No warm-up trajectory of a locked TCXO unit was found.

**Lock transitions.** In TCXO and crystal units every documented loss, recovery or restart exceeds the envelope by 6 to 1200 times (gap-closing review): 6.0e-10 at once on antenna loss, at least 4.2e-8 or a phase step on reconnection, 1.2e-7 on one holdover exit, 5.5e-8 per second on one restart. That maker calls entry to and exit from frequency hold "glitch-less"; the 2016 unit returned at least 2.5 µs of phase in under a minute. Among oven units, one model stayed near 1e-10 mean offset through three hours of holdover and another reached 1.2e-9 ([P-conf], [Beuster 2024][beuster]); a pair's mean offset was 5.87e-11 after about 15 minutes of GNSS denial ([P], [Beasley 2023][b23]). A frequency-locked output that does not restore phase leaves no frequency penalty after recovery; a phase-locked output must run off frequency to recover phase (gap-closing review, inference).

**Steering limits.** The primary u-blox document makes the maximum frequency change rate during disciplining a configurable field that must not exceed **30 ppb/s**, and the maximum phase correction rate 100 ns/s, with phase corrected by an intentional frequency offset; the integration guide's example shows 30 ppb/s, 80 ns/s, a 250 ppb frequency tolerance, a 2000 ns time tolerance and 15 fixes ([M], [UBX-13003221][ubx], [integration guide][m8fig]). That is 80 to 100 ppb of deliberate offset, and 75, 150 and 600 times the declared rapid-thermal rates for XO, TCXO and OCXO [review-derived]; it would cross ±0.1 ppb in 0.0033 s. No measurement shows a module reaching the limit. The earlier figure of **3 ppb/s** is a different product: the standards review quotes a board maker's restatement of the Septentrio mosaic-T manual, "no more than 3ppb per second", with a firmware ramp step of 0.5 ns/s for the OCXO variant and a note that the TCXO variant "can accelerate faster" ([C, restating a manufacturer manual], [SparkFun GNSSDO][sparkfun]; the manual itself was not opened). The declared rapid rates are below it by factors of 7.5, 15 and 60 [review-derived]. A research design limits itself to 0.05 ppb/s during acquisition and 0.003 ppb/s while tracking, within ±1 ppb of the acquired trim ([preprint], [Lau 2026][lau]). All three are ceilings on deliberate correction during pull-in and ramping, not rates seen in steady lock.

## "OCXO" on the label does not predict locked quality

Loop quality, not oscillator type, separates good units from bad ones in every comparison found.

- On one bench, with one counter and a rubidium GPS reference: two TM4313 oven units read σ 2.1e-10 and 1.9e-10 with peaks up to +2.9e-9 / −2.2e-9; a "PLL-GNSSDO" oven unit σ 8.3e-11 and peaks +4.7e-10 / −5.0e-10; a BG7TBL with a Trimble oven σ 2.9e-11 and +1.4e-10 / −1.2e-10; the TCXO-based Mini σ 6.4e-11 and +6.2e-10 / −2.6e-10 ([C], gate not stated, reference in holdover about 80 % of the test, [Reeve 2023][reeve], [review-derived]). The TM4313 units have 2.9 to 3.3 times the Mini's σ and 4.1 to 4.6 times its positive peak [derived: 1.87e-10 and 2.07e-10 ÷ 6.36e-11; 2.56e-9 and 2.88e-9 ÷ 6.2e-10].
- In Table 1 the BG7TBL's standard deviation is 1.6, 2.9 and 4.7 times the Mini's at 1, 10 and 100 s [derived: 8.1e-11 ÷ 5.2e-11; 6.3e-11 ÷ 2.2e-11; 4.0e-11 ÷ 8.5e-12], and it reaches −2.3e-10 on 100 s averages.
- A pair is as bad as its worse member: the Mini against that BG7TBL is outside ±1e-10 in 2.8 % of 100 s windows because of the oven unit (gap-closing review).
- Within the oven class, several models were immune to chamber ramps and one was badly affected ([NIST 3230][n3230]); units from one manufacturer are not identical ([NIST 3226][n3226]); a maker reports more than tenfold unit variation ([A], [Said 2012][said]).

## Separated sites are bounded only loosely, and vehicles break commercial units

**Separate antennas.** Two cases exist, both at short range. The Reeve bench above put the reference's antenna beside a window and the units' antenna 2.5 m from the bench. Three MEMS-oven units on three antennas on one rooftop gave the pair ADEV in Table 2, with TDEV of 115 to 447 ps at 1000 s, over five configurations of 200 000 s each ([preprint], [Lau 2026][lau]). The first review's only field result is the pair of nodes 50 m apart within an hour of power-up, given above.

**Separated sites.** No pair has been compared directly across sites. The indirect bounds:

- FST4W-300 over 21 km line of sight at 14 MHz, the same unnamed GPSDO model at both ends, 543 spots over four days: spectral width peaks at 0.00625 Hz against a baseband width of 0.0035 Hz. As a fraction of the carrier the fitted mode is 4.3e-10, the median 5.0e-10 and the 90th percentile 8.2e-10; the excess in quadrature is 3.7e-10 for the pair [review-derived]. It is a spectral width over 300 s through two radios and a path, an upper bound only, and it cannot resolve below about 2.5e-10 ([C], [Griffiths 2022][grif1], [proceedings copy][grif2]).
- A receiver on a Mini measuring a 5 MHz ground wave at 14 km: limited by the radio measurement, about 4.2e-9 at 1 s (plot, [Lombardi 2023][l23]). A variation of 0.090 mHz RMS at 25 MHz, 3.6e-12 [review-derived], was attributed to a receiver's GPSDO during a travelling ionospheric disturbance ([A] in the first review, [C] in the second; the attached analysis was not opened; [HamSCI list][hamsci25]). A slide judges a Bodnar-driven receiver in an unheated shack at 1/1000 Hz at 25 MHz, 4e-11 over about 1000 s ([A], [Robinett 2019][robinett]).
- Receiver-side floor: two dual-frequency timing receivers on a common clock, under 15 m apart, reach a common-view TDEV below 1 ns in under a minute; over 78 km and 5314 km the daily range is about 10 ns dual-frequency and up to 50 ns single-frequency ([P-conf], [Montare 2024][montare]). That is below 2.9e-11 at 60 s and 1.2e-13 to 5.8e-13 over a day [review-derived].

The gap-closing review infers that kilometres of antenna separation add of the order of 1e-11 at one minute, small against the 1 to 100 s noise of any TCXO-class unit, so the oscillator and loop dominate the pair and not the distance. The authors of the laboratory pair studies call their figures a likely best case ([Beasley 2023][b23]), and the first review reads every pair figure as a lower bound for separated sites.

**Vehicles and poor sky view.** Three commercial rubidium GPSDOs configured for mobile use, driven in one car through an urban canyon, a rural road, a motorway and tight circles, deviated from each other by up to 280 ns and 2315 ns and warned that their control range was exceeded; two purpose-built units with a low-g-sensitivity oven (0.2 ppb/g), a dual-band receiver and a dithered 16-bit DAC stayed within 22.6 ns ([preprint, since published as P-conf], [Engelhardt 2026][eng], [published][engpub]). The time-error plot gives lower bounds on mean offset of 3.7e-10 over about 21 minutes, 1.7e-9 over about 2 minutes and 3.2e-9 over at most 12 minutes [review-derived]. Lightweight oven units for airborne use show outliers and slow settling after mechanical or electrical disturbance in one model, which needs at least 30 minutes after first fix against 15 for the other ([P-conf], [Beuster 2024][beuster]). In a corridor with weak signals a VC-TCXO unit changed between lock and holdover 11 times in five minutes while its 1 pps moved 0.542 µs, a mean of 1.8e-9 ([P], [Bui 2022][bui]). Under a sky blocked to about 45° elevation, receiver clock-bias differences between two units reached about 0.9 µs in one positioning mode and 18 ns with a fixed position ([preprint], [Lau 2026][lau]). No low-cost TCXO or crystal unit has a vehicle record in the inputs.

## What the reviews conclude about the envelope and the declared rates

The two GPSDO reviews agree on direction and differ in evidence: the first had Allan deviations and a few single-unit peaks for TCXO units; the second has sample statistics and one like pair. The standards review judges from telecom masks alone and reaches a milder verdict.

**Table 4. The ±1e-10 pairwise envelope, by class and averaging time, as each review judges it.** R1 = first review; R2 = gap-closing review.

| Class and condition | 1 s | 10 s | 100 s | 1000 s and longer |
|---|---|---|---|---|
| OCXO, loop of 250–1000 s, settled, quiet room, co-located | R1: supported; pair peaks 1.7e-11 to 9.0e-11 over 36–119 h, margin 1.1 to 6. R2: supported; single-unit peak 4.0e-11 | R1: as at 1 s. R2: supported; 3.5e-11 | R1: supported with margin; pair ODEV 2–4e-12. R2: supported; 2.2e-11 | R1: supported |
| OCXO, factory-default short loop or low-cost build | R1: marginal to optimistic. A single Thunderbolt is "almost always" inside, which a pair will exceed; pair 2σ 1.2e-10, peak 1.36e-9; low-cost pair ±1.3e-10 to ±2.6e-10 | R1: as at 1 s | R1: supported; single-unit 100 s averages almost always within ±4e-11 | R1: supported |
| OCXO, crude loop or standing offset | R1: not supported (offsets −9.5e-11 to about 2e-10). R2: not supported; 23 % of windows outside | R2: not supported; 11 % | R2: not supported; 2.2 % | R1: not supported while the offset stands |
| OCXO, first hours after power-up; moving vehicle | R1: not supported (up to 4e-10; 3.7e-10 to more than 3e-9 for commercial rubidium units) | | | |
| OCXO, changing temperature | R1: survives ordinary indoor conditions for most units; not with margin for a long loop on a high-coefficient oven (theoretical 1e-10). R2: no new test | | | |
| TCXO, fast loop, quiet room | R1: optimistic by about 3 to 20 at 1–10 s (single units). R2: not met under any condition; pair sd 0.83 ×, peak 3.8 ×, 24 % outside | R2: marginal; peak 1.4 ×, 0.8 % outside | R1: borderline. R2: met; peak 0.47 ×, offset up to 0.18 ×; supported from about 30 s | R1: supported; ADEV 1e-12 to 5e-12 |
| TCXO, slow loop, shielded | — | — | R2: not met; pair ADEV 1.9e-10 [review-derived] | — |
| TCXO, unshielded board in ordinary air | R2: not supported; pair ADEV 6.4e-10 | R2: not supported; 4.2e-10 | R2: not supported; 1.8e-10 | R1: unknown |
| Receiver-synthesised output | R1: not supported; ADEV 6e-10 to 1e-9 | R1: not supported | R1: not supported; ADEV 1e-11 to 1e-10. Table 1: single peak 9.8e-11, pair with a tuned oven 1.03e-10 | R1: plausible for timing-grade receivers; ADEV 1e-12 to 1.5e-11 |
| Plain crystal, counting or software-corrected | R2: no supporting evidence at any gate; correction quanta and the one measured unit are 5 to 1850 × the envelope; nearest figure 4.8e-10 for a foam-covered crystal | | | |

Three qualifications from the reviews apply to every row. Separated sites are untested. The envelope concerns frequency; for phase-locked units the bounded time error is what limits coherent integration, and it is negligible below about 1 MHz (first review). Whether a low-cost unit is phase-locked or frequency-locked matters, because a standing offset near 1e-10 defeats long coherent integration at HF and a bounded time error does not.

**The declared rates need an averaging time to mean anything.** A sustained ramp at a declared steady-room rate would cross the envelope's ±0.1 ppb in 15 s (XO), 30 s (TCXO) or 59 s (OCXO), and at the rapid-thermal rate in 0.25, 0.5 or 2 s, so the rates can describe only bounded wander inside the envelope; and the rate of a noisy source has no single value, because it scales with the resolution at which frequency is observed (first review). The gap-closing review found no evidence of how the rates were meant to be resolved in time, and concludes they are consistent with the data only as rates between averages of 30 s or longer.

**Table 5. The declared rates, as each review judges them.** Ratios are measured or estimated rate ÷ declared pairwise rate.

| Class, declared steady / HVAC / rapid (ppb/s) | R1 | R2 |
|---|---|---|
| OCXO 0.0017 / 0.01 / 0.05 | As thermally driven slew: conservative by one to three orders of magnitude (2e-5 to 8e-5 derived; 1e-4 in a worked example). As noise at 1 s: steady value about right for good single units and a tuned pair (0.0013 to 0.0037 RMS, 0.8 to 2.2 ×); optimistic by 15 to 30 × for a noisy-buffer pair and a factory-default pair (0.027 to 0.05 RMS, the declared rapid value in a quiet room). At 10 s everything measured is at or below 0.0053 RMS; at 100 s below 3e-4. Not covered by any rate: time steps of 25–110 ns, isolated spikes, the first hours after power-up | Tuned unit as a pair estimate: 1.8 × at 1 s, 0.35 × at 10 s, 0.05 × at 100 s (RMS). Crude-loop pair: 40 ×, 2.7 ×, 0.34 × (maximum rate 322 ×, 15 ×, 1.5 ×); the crude-loop unit as a like-pair estimate: 56 ×, 3.8 ×, 0.49 ×. MEMS-oven pair: 5.9 ×, 0.53 ×, 0.02 × |
| TCXO 0.0033 / 0.05 / 0.2 | Steady value optimistic by 10 to 40 × at 1 s (single-unit RMS 0.042 to 0.14); at 10 s about right for the better units (0.0035) and optimistic by 3 to 8 × for the poorer (0.0099 to 0.028). The LEA-M8F's steps exceed the rapid value at each transition in a steady room. HVAC and rapid values could not be checked | Like pair, steady: RMS 27 ×, maximum 121 × at 1 s; 1.5 × and 5.4 × at 10 s; 0.24 × and 0.81 × at 30 s; 0.04 × and 0.12 × at 100 s. Slow-loop pair estimate: 34 ×, 4.2 ×, 0.80 ×. Unshielded pair estimate: 0.90 ppb/s at 1 s is 4.5 × the rapid value (18 × the HVAC value); 0.060 at 10 s is 1.2 × the HVAC value; 0.0026 at 100 s is 0.79 × the steady value (0.05 × the HVAC value). Shield removal: at least 6.5 × the rapid value for one unit; the drift after it (0.018 to 0.041) lies within the HVAC value. The declared 0.05 and 0.2 match smooth ramps of 0.5 and 3 °C/min on a 2.8–4.2 ppb/°C TCXO (theoretical) and do not cover gradient shock |
| XO 0.0067 / 0.1 / 0.4 | Steady value optimistic by more than 100 × at 1 s for synthesised outputs (about 1 ppb/s RMS). The HVAC value is of the same order as one free-running hobby VCXO (0.063 ppb/s peak, unlocked, an upper-side guide). Otherwise unverifiable | Software-corrected receiver clock as a pair estimate: 9.2 ppb/s, 1370 × (independent seconds assumed). Fan transition in a firmware-disciplined crystal: 2.4 to 2.8 × the rapid value for one unit at 15 s resolution |

For the receiver pulse the gap-closing review computes ratios against the TCXO values (pair with the Mini: 114 ×, 2.6 × and 0.09 × at 1, 10 and 100 s). Against the XO steady value the same pair is 56 ×, 1.3 × and 0.04 × [derived: 0.375, 0.0087 and 2.9e-4 ÷ 0.0067].

**The standards review's verdict** rests on masks, not on GPSDO measurements. A sustained drift D gives a time error of ½·D·τ², so a mask bounds D by 2·MTIE/τ². For a GNSS-locked primary reference time clock (PRTC-A, MTIE 0.275e-3·τ + 0.025 µs to 273 s, then 0.10 µs) that is 0.56 ppb/s over 10 s, 0.0105 over 100 s, 0.0027 over 273 s and 0.0002 over 1000 s; for PRTC-B, 0.027 over 54.5 s and 0.008 over 100 s ([S], [ITU-T G.8272][g8272]). The temperature allowance for a locked equipment clock, 0.5·τ ns, gives 0.1 ppb/s over 10 s and 0.01 over 100 s ([S], [ITU-T G.813][g813]) [all review-derived]. The same PRTC-A mask permits a mean offset of MTIE/τ: 2.8e-9 over 10 s, 5.3e-10 over 100 s and 1.0e-10 over 1000 s [derived: 27.75 ns ÷ 10 s; 52.5 ns ÷ 100 s; 100 ns ÷ 1000 s], so a telecom mask does not itself promise ±1e-10 below 1000 s. Holdover terms in these standards are ageing rates at constant temperature, 2.3e-6 to 5.8e-3 ppb/s, with temperature carried as a static offset of 0.3 to 2 ppm ([S], [G.812][g812], [G.813][g813], [G.8262][g8262]); they are a floor only. The review's verdict: the low ends of the declared ranges (0.0017 to 0.0067 ppb/s) are of the order of what a PRTC-A may show over 100 to 273 s, the high ends (0.05 to 0.4) are 5 to 150 times looser than those bounds and comparable to the 10 s bound; the ranges "look reasonable for steady lock", do not cover pull-in, re-lock or loop ramping, and are untested against a thermal step on a hobby-grade GPSDO.

## Closing tables

Peaks are the largest magnitude of τ-averaged y in the record; "ADEV" in a peak cell means no peak statistic exists. Rates are "RMS; maximum" in ppb/s at resolution τ, RMS alone where no maximum was computed. S×√2 rows are pair estimates from one unit [review-derived]; their peak ranges are one to two times the single peak [derived]. All measured pairs were in one room.

### OCXO class

| Condition, unit and loop | Kind | Peak, 1 s | Peak, 10 s | Peak, 100 s | Rate, 1 s | Rate, 10 s | Rate, 100 s | Basis |
|---|---|---|---|---|---|---|---|---|
| Moderate. Thunderbolt, 250 s | single | 4.0e-11 | 3.5e-11 | 2.2e-11 | 0.0022; 0.026 | 4.2e-4; 0.0027 | 6.0e-5; 3.3e-4 | 1 unit, 49 h vs maser; [C] raw data; Table 1 |
| Moderate. Same | S×√2 | 4.0e-11 to 8.0e-11 | 3.5e-11 to 7.0e-11 | 2.2e-11 to 4.4e-11 | 0.0031 | 5.9e-4 | 8.5e-5 | estimate |
| Moderate. Thunderbolt E, 1000 s or tuned | pair, common antenna | 4.2e-11 (36 h); 5.65e-11 (119 h) | ODEV 4.0e-12 | ODEV 2.9e-12 | 0.0037 | 5.6e-4 | 4.1e-5 | 1 pair; [P] [b23], [P-conf] [b22] |
| Moderate. Thunderbolt E against rubidium | pair, common antenna | 8.99e-11 (119 h) | — | — | — | — | — | [P-conf] [b22] |
| Moderate. Low-cost oven pair, 1000 s | pair, zero baseline | 7.71e-11; ±1.3e-10 in an earlier study (8 h each) | ODEV 2e-12 at 16 s | ODEV 2.6e-12 at 140 s | 0.027 | 1.8e-4 at 16 s | 2.6e-5 at 140 s | 1 pair; [P-thesis] [Lewis][lewis], [Sandenbergh][sand] |
| Moderate. MEMS oven, three units | pair, three rooftop antennas | ADEV 7.1e-12 | ADEV 6.4e-12 | ADEV 2.3e-12 | 0.010 | 9.0e-4 | 3.2e-5 | [preprint], plot; [Lau][lau] |
| Moderate. Thunderbolt, factory 100 s | single | "almost always" within ±1e-10 | "almost always" within ±1e-10; plot spikes to about 9e-11 | almost always within ±4e-11 | 0.0035 | 0.0010 | 1.5e-4 | 1 unit, 8.7 d; [C] [tbolt-8d][tbolt-8d] |
| Moderate. Thunderbolt E, factory 100 s | pair, common antenna | 1.364e-9 (36 h); 2σ 1.211e-10 | ODEV 3.75e-11 | ODEV 1.92e-11 | 0.050 | 0.0053 | 2.7e-4 | 1 pair; [P] [b23], [P-conf] [b22] |
| Moderate. Low-cost oven pair, 150 s | pair, zero baseline | ±2.6e-10 | — | — | — | — | — | 8 h; [P-thesis] [Sandenbergh][sand] |
| Moderate. BG7TBL, crude loop | single | 4.3e-10 | 3.6e-10 | 2.3e-10 | 0.067; 0.55 | 0.0046; 0.025 | 5.8e-4; 0.0025 | 1 unit, 49 h; Table 1 |
| Moderate. BG7TBL − Thunderbolt | pair, common antenna | 4.3e-10 | 3.6e-10 | 2.2e-10 | 0.068; 0.55 | 0.0046; 0.025 | 5.7e-4; 0.0025 | Table 1 |
| Moderate. Five low-cost oven units | single, separate antenna a few metres away | 1.4e-10 to 2.9e-9, gate not stated | | | | | | [C] [Reeve][reeve] |
| Severe. Thunderbolt under 0.4–0.6 °C room cycling | single | thermal part only: amplitude 1.9e-11 at a 25 min period | | | thermally driven: 7.9e-5 | | | Table 3 |
| Severe. One model in a 0.3 °C/min chamber ramp | single | mean 5.1e-11 over 54 min; peak not reported | | | thermally driven: about 4e-5 | | | Table 3 |
| Severe. BG7TBL, hours after start | single | — | up to 4e-10 (counter resolution 1e-10) | — | — | — | — | [A/C] [EEVblog][eevbg] |
| Severe. 5e-10/°C oven, 1000 s loop, ±0.25 °C cycling | single | about 1.2e-10 at the cycle period, upper-side | | | | | | theoretical |
| Worst. Commercial rubidium units in a car | pair | mean at least 3.7e-10 over 21 min, 1.7e-9 over 2 min, 3.2e-9 over at most 12 min | | | | | | lower bounds, plot; [Engelhardt][eng] |
| Worst. Purpose-built oven units, same car | pair | time error within 22.6 ns; frequency not given | | | | | | same |

### TCXO class

| Condition, unit and loop | Kind | Peak, 1 s | Peak, 10 s | Peak, 100 s | Rate, 1 s | Rate, 10 s | Rate, 100 s | Basis |
|---|---|---|---|---|---|---|---|---|
| Moderate. LBE-1420 − Mini, about 9 s | like pair, antenna not stated | 3.8e-10 | 1.4e-10 | 4.7e-11 | 0.088; 0.40 | 0.0049; 0.018 | 1.2e-4; 4.0e-4 | 1 pair, 1 h; [C] raw data; Table 1. Offset +1.78e-11 |
| Moderate. Mini | single | 2.5e-10 | 1.05e-10 | 4.5e-11 | 0.057; 0.29 | 0.0032; 0.015 | 1.0e-4; 6.1e-4 | 1 unit, 49 h; Table 1. Offset −1.14e-11 |
| Moderate. Same | S×√2 | 2.5e-10 to 5.0e-10 | 1.05e-10 to 2.1e-10 | 4.5e-11 to 9.0e-11 | 0.081 | 0.0045 | 1.5e-4 | estimate |
| Moderate. Mini − Thunderbolt (250 s) | cross pair, common antenna | 2.6e-10 | 1.05e-10 | 5.6e-11 | 0.058; 0.29 | 0.0032; 0.016 | 1.2e-4; 6.2e-4 | 49 h; Table 1 |
| Moderate. Mini, separate antenna | single | 6.2e-10, gate not stated | | | | | | [C] [Reeve][reeve] |
| Moderate. LTE-Lite class, shielded, lengthened loop | single | ADEV 5.6e-11 | ADEV 6.9e-11 | ADEV 1.3e-10 | 0.079 | 0.0098 | 0.0019 | 1 unit; [M] [Jackson 2014][jl14] |
| Moderate. Same | S×√2 | ADEV 7.9e-11 | ADEV 9.8e-11 | ADEV 1.9e-10 | 0.112 | 0.0138 | 0.0026 | estimate |
| Moderate. 2016 Bodnar clock, about 15 s, ordinary room | single | 2.3e-9 (plot) | ODEV 2.1e-10 at 8 s | ODEV 1.5e-10 at 128 s | 0.14 | 0.037 at 8 s | 0.0016 at 128 s | 1 unit, overnight; [C] [Riley][riley] |
| Moderate. LEA-M8F | single | continuous ±3e-10, spikes 6e-10 to 8e-10 (0.1 s samples) | ADEV 2e-10 | ADEV 2.5e-11 | 0.14; at least 0.3 to 0.6 at each dither transition | 0.028 | 3.5e-4 | 1 module, 12 h, plot; [C] [N8UR 2020][n20] |
| Moderate. DOT050 VCTCXO design | single | 1e-9 | ADEV 7e-11 | ADEV 7e-11 | 0.099 | 0.0099 | 9.9e-4 | 1 unit; [A] [Walenius][w263] |
| Severe. LTE-Lite, no air shield, still air | single | −2.3e-9 to +2.9e-9 | ADEV 3.0e-10 | ADEV 1.3e-10 | 0.64 | 0.042 | 0.0018 | 1 unit, 1000 s, plot; Table 3 |
| Severe. Same | S×√2 | ADEV 6.4e-10 | ADEV 4.2e-10 | ADEV 1.8e-10 | 0.90 | 0.060 | 0.0026 | estimate; assumes independent disturbance |
| Severe. Counter-disciplined TCVCXO, bench | single | 1σ 3.8e-10 to 5.1e-10, no gate | | | | | | [P] [Boehmer][boehmer] |
| Worst. LTE-Lite, shield removed | single | +6.5e-9 within about 5 s; about 1.5e-8 peak to peak in 700 s | | | at least 1.3 at 5 s resolution; then 0.041 over 170 s | | 0.018 over 670 s | 1 unit; Table 3 |
| Worst. Chamber, half-hourly coarse loop | single | 1σ 2.0e-9, no gate; mean 2.8e-9 over 1800 s | | | | | | [P] [Boehmer][boehmer] |
| Worst. Weak signals, repeated loss of lock | single | mean 1.8e-9 over 300 s | | | | | | [P] [Bui][bui] |

### Crystal and receiver-synthesised class

| Condition, unit | Kind | Peak, 1 s | Peak, 10 s | Peak, 100 s | Rate, 1 s | Rate, 10 s | Rate, 100 s | Basis |
|---|---|---|---|---|---|---|---|---|
| Moderate. NEO-M8T raw 10 MHz pulse | single | 2.0e-9 | 3.8e-10 | 9.8e-11 | 0.37; 2.8 | 0.0082; 0.053 | 2.7e-4; 0.0014 | 1 unit, 49 h; Table 1 |
| Moderate. Pulse − Thunderbolt (250 s) | cross pair, common antenna | 2.0e-9 | 3.8e-10 | 1.03e-10 | 0.37; 2.8 | 0.0082; 0.053 | 2.8e-4; 0.0015 | Table 1, script output only |
| Moderate. Pulse − Mini | cross pair, common antenna | 1.9e-9 | 3.9e-10 | 9.9e-11 | 0.38; 2.8 | 0.0087; 0.054 | 2.9e-4; 0.0016 | Table 1 |
| Moderate. Four receivers' 10 MHz pulses | single | ADEV 6e-10 to 1e-9 | ADEV 4e-11 to 2e-10 | ADEV 1e-11 to 1e-10 | 0.8 to 1.4 | — | — | 2 h each, plot; [C] [N8UR 2020][n20] |
| Moderate. KiwiSDR GPS aiding | single | sd 4.6e-9, mean −3.7e-9 | — | — | 6.5; 9.2 as a pair estimate | — | — | 1 unit; [C] [Griffiths][grif1] |
| Moderate. RFzero | specification | below 3.9e-9 bare, below 4.8e-10 foam-covered; no averaging time | | | | | | [M] [RFzero][rfzrf] |
| Moderate. IC-9700 on external 10 MHz, receive | single | within 1.0e-9, 4.6e-10 and 2.4e-10 at 144, 432 and 1260 MHz on readings over 30 min; gate not stated | | | — | — | — | 1 unit; [C] [AB4OJ][ab4oj] |
| Moderate. ProgRock2 | by design | steps of at least 1.37e-10 | | | at least 0.137 | | | [M], no measurement |
| Severe. Hobby VCXO, unlocked, ±0.3 °C room cycling | single, free-running | ±15 ppb over a 25 min cycle | | | 0.063 peak | | | [A] [KE0FF][ke0ff]; upper-side guide |
| Severe. Roof at 5 °C in wind | stored calibration | scatter 1.4e-8 to 2.3e-7 | | | | | | [M] [Huff-Puff note][u3hp] |
| Worst. IC-9700 fan transition | single | step 1.85e-9; 2.7e-8 in 105 s | | | 0.97 to 1.13 at 15 s resolution | | | 1 unit; Table 3 |

No row exists for a pair of plain-crystal units, or for any pair under HVAC or rapid thermal change.

### Steps and transitions

| Item | Size | Interval, duration or trigger | Unit and class | Evidence, source |
|---|---|---|---|---|
| **Correction steps and quantisation** | | | | |
| DAC step | 8.3e-12, dithered at about 100 Hz to 5.2e-13 [review-derived] | continuous | HP Z3801A, OCXO | [C] [z3801a-efc][z3801efc] |
| DAC step | 20-bit; enclosure must stay within 0.23 °C to remain inside one step | — | low-cost design, OCXO (4e-10 over 60 °C; ±2e-10 per ±5 % supply) | [P-thesis] [Sandenbergh][sand] |
| DAC step | 0.10 ppb for a 6500 ppb range; 0.15 to 0.76 ppb for VCTCXO ranges; about 0.2 ppb in a second design | — | 16-bit hobby designs | [A] [Walenius notes][lars], [Sayer][sayer]; [review-derived] |
| DAC step | about 40 ppb | — | hobby VCXO, 12-bit | [A] [KE0FF][ke0ff] |
| Two-level dither | +2.5e-10 / −3.5e-10, step 6.0e-10; spikes 6e-10 to 8e-10; 1 pps excursions of about 8 ns | dwell about 13 s (text: 10–40 s); transition not resolved | LEA-M8F, TCXO, one module | [C] plot [N8UR 2020][n20] |
| Minimum step | 1.37e-10 (5 units of 2.74e-11); extra 8.2e-11 when cumulative count error exceeds 0.5 Hz; a ±1-step alternation is 2.7e-10 peak to peak | every second | ProgRock2, 25 MHz TCXO | [M] [manual][progrock2]; [review-derived] |
| Update threshold | 1.85e-7 (5 Hz at 27 MHz, default); count resolution 3.7e-8 | when exceeded; threshold 0 rewrites every second | ProgRock, crystal | [M] [manual][progrock]; [review-derived] |
| Calibration step | 3.7e-9 (0.1 Hz at 27 MHz) | each second for 10 s (maximum 250) between transmissions; default step disables it | Ultimate3S, crystal | [M] [manual][u3s] |
| Output rewrite | on any change of the measured reference | at most once per second; stored after five minutes | RFzero, crystal | [M] [program flow][rfzflow], [example][rfzgpsdo] |
| Software estimate | each GPS solution moves it by 1/32 of the innovation; values outside 1 ppm (66.7 Hz at 66.67 MHz) rejected | e-folding after 31.5 solutions; optional windows every 2, 5, 15 or 30 min | KiwiSDR, crystal | [M] [`clk.cpp`][kiwiclk], [documentation][kiwidoc] |
| Counter resolution | 1.52 ppb | every 34 s or 1837 s | sensor-node TCVCXO | [P] [Boehmer][boehmer] |
| Innovation limits | frequency 0.25 ppb; bias ±2 ns | per 1 s update | MEMS-oven research design | [preprint] [Lau][lau] |
| Oscillator jumps | about 50 ppb; a 1 ppb jump at a 100 s loop gives up to 100 ns | — | cheap digitally compensated VCTCXOs | [A] [Walenius notes][lars] |
| **Steering limits** | | | | |
| Frequency change rate | at most 30 ppb/s (example 30) | while disciplining | u-blox M8 timing modules | [M] [UBX-13003221][ubx], [integration guide][m8fig] |
| Phase correction | at most 100 ns/s (example 80), a deliberate offset of 80 to 100 ppb | while correcting phase | same | same |
| Frequency change rate | "no more than 3ppb per second"; ramp step 0.5 ns/s (OCXO variant) | pull-in and ramps | Septentrio mosaic-T | [C, restating M] [SparkFun][sparkfun] |
| Slew limits | 0.05 ppb/s acquisition; 0.003 ppb/s tracking within ±1 ppb | — | MEMS-oven research design | [preprint] [Lau][lau] |
| **Warm-up and restart** | | | | |
| Time to optimal lock | about 3.5 h | 1000 s loop | Thunderbolt E, OCXO | [P-conf] [b22] |
| Pair after power-up | 33 ns; excursion peaking at 3.07e-11 at 640 s | within an hour, nodes 50 m apart | OCXO or rubidium field nodes | [P] [b23] |
| Readings after start | up to 4e-10 on a 10 s gate | several hours | BG7TBL, OCXO | [A/C] [EEVblog][eevbg] |
| After power-on | under five minutes to 1e-8; retrace ±2e-8 | — | GPSTCXO specification | [M] [specification][gpstcxo] |
| After first fix | at least 30 min (one model); 15 min (another) | — | lightweight OCXO units | [P-conf] [Beuster][beuster] |
| Restart step | 5.5e-8 per second (2000 units), shrinking; grows again on rapid drift | start, or rapid drift seen | ProgRock2 | [M] [manual][progrock2] |
| GPS acquisition | about 30 s | power-up | Bodnar Mini | [M] [product page][minipage] |
| **Antenna loss, holdover, reconnection** | | | | |
| Antenna removed | −6.0e-10 at once; −2.55 µs after about 80 min; final slope 1.2e-9 | — | 2016 Bodnar clock, TCXO, one unit | [C] plot [Riley][riley]; [review-derived] |
| Antenna replaced | at least 2.5 µs returned in under about 60 s: at least 4.2e-8 mean if slewed, otherwise a phase step | — | same | same |
| Holdover exit | jump of 1.2e-7; several boards never re-locked after hours without an antenna | after a couple of minutes of holdover | Connor-Winfield FTS125, TCXO | [A] [time-nuts 2012][fts125] |
| GNSS denial | mean pair offset 5.87e-11 | after about 15 min | OCXO or rubidium pair | [P] [b23] |
| Holdover, 10 MHz time error | 0.2, 0.3, 2.9, 13.4 µs (2.2e-10, 1.7e-10, 8.1e-10, 1.2e-9 mean); other model 0.1, 0.2, 0.2, 1.1 µs (1.1e-10, 1.1e-10, 5.6e-11, 1.0e-10). The 10 MHz output keeps the accumulated phase after re-lock | 15 min, 30 min, 1 h, 3 h of a 24 h outage | two OCXO models | [P-conf] [Beuster][beuster]; [review-derived] |
| Holdover | 2.5 µs in 1200 s (2.1e-9) uncompensated; below 160 ns (1.3e-10) with a learned model | after 3600 s of disciplining | VCTCXO | [P] [Wang 2026][wang] |
| Holdover specification | at most 100 ppb in 24 h (a mean of 1.16e-3 ppb/s [review-derived]); below 11 µs in 3 h (1.0e-9 mean [derived: 11 µs ÷ 10 800 s]) | — | LEA-M8F; Ettus module | [M] [data sheet][m8fds], [manual][ettus] |
| Return from long holdover | corrects over minutes, overshoots, about half an hour to settle, visible frequency steps | — | Z3801A, OCXO | [C] [z3801a-efc][z3801efc] |
| **Shocks and anomalies while locked** | | | | |
| Temperature shock | time jumps in multiples of 100 ns or 25 ns plus about 20 ns; a 110 ns step taking about 2 h to remove | ±20 °C; 7.4 °C | commercial OCXO clocks | [P-conf] [NIST 3226][n3226], [NIST 3230][n3230] |
| Isolated excursion | 1.364e-9 at 1 s, 22.5σ, unexplained | once in 36 h | Thunderbolt E pair, 100 s | [P] [b23] |
| Phase outliers | above 140 ns (three, one rubidium unit); near 150 ns and above 250 ns (one OCXO); above 200 ns and more than 1 µs peak to peak (another rubidium) | 60-day runs | four commercial units | [P-conf] [Lombardi 2005][l05] |
| System anomaly | about −13 µs time step; relock up to several days; about 11 % of about 80 clocks unaffected | January 2016 UTC-parameter error | many GPS clocks | [P-conf] [NIST 2886][n2886] |
| Geomagnetic events | no matching phase jump in four units; a few unexplained glitches in the raw pulse | 42 days | Table 1 units | [C] [N8UR 2023][n23readme] |

## Where sources disagree

Items 1 to 9 are the gap-closing review's own list; items 10 to 15 are the first review's; the rest were found while writing this note.

1. **Bodnar at 1 s: about 2 ppb against 0.25 ppb.** The first review held an evaluation on file as "about 2 ppb at 1 s" against ±0.25–0.28 ppb in a maser record, unresolved. The gap-closing review identifies the 2 ppb record as the 2016 two-output clock, a different product with a 15 s loop in a room where its author saw thermal random walk, and the 0.25 ppb records as the Mini. Resolved for the Mini; a warning for the older model.
2. **Bodnar Mini ADEV at 1 s.** 3.8e-10 (Lombardi 2023, plot, method not described) against 4.1e-11 (N8UR raw data), 4.5e-11 (N8UR plot), 5.1e-11 (maker), 5.2e-11 (Reeve) and 4.4e-11 (pair ÷ √2): a factor of 7 to 9. Unresolved.
3. **Steering limit.** The gap-closing review says the limit "traces to a primary document as 30 ppb/s, not 3 ppb/s", found no document giving 3 ppb/s, and suggests a transcription error. The standards review's 3 ppb/s is quoted from a different manufacturer's product (Septentrio mosaic-T, as restated by SparkFun), a page the gap-closing review itself cites for an oscillator specification. The two figures appear to describe two products. Not reconciled by the reviews.
4. **Raw receiver pulse at 1 s.** ADEV 6e-10 to 1e-9 (2020 test, four receivers, 1 ms sampling) against OADEV 2.6e-10 (2023 record, one NEO-M8T, through a 0.1 s phase average): two to four times apart. Peaks still reach 2e-9.
5. **TCXO holdover.** Below 80 ns after 24 h indoors (Bui) against 2.5 µs after 20 minutes (Wang). The first implies a mean below 1e-12 for a TCXO and is not credible as a frequency statement.
6. **Bodnar claims.** Accuracy "better than 1e-11" (LBE-1420) and stability approaching 1e-12 (Mini) ([M], [LBE-1420 page][lbe1420page], [Mini page][minipage]) against measured mean offsets of 1.0e-11 to 1.8e-11. "Glitch-less" hold transitions against 2.5 µs of phase returned in under a minute. Loop of about 9 s (Mini) against about 15 s (2016 model).
7. **Jackson Labs TCXO.** 5.6e-11 at 1 s (maker, shielded) against 4.5e-10 (unshielded, still air). Both fit their stated condition; the maker's figure does not describe a bare board.
8. **BG7TBL.** Standing offsets of 1–2e-10 in some units against 4e-13 in a 2020 unit (first review); in the 49 h record the excursions of about 2e-10 are wander about a zero mean, not an offset (gap-closing review).
9. **Print errors, artefacts and negatives.** The RFzero table labels ppb values "PPM"; Reeve's table heads a column "nHz" where the arithmetic gives mHz. The 5e-10 "jumps" on a Mini-T were cable leakage. No geomagnetic effect in 42 days; no frequency statistics in the Grape network papers ([Collins 2023][collins], [Gibbons 2022][gibbons]); no phase-noise penalty from injection-locking a transceiver to a Mini ([A], [amsat-bb][amsat]); one Kalman-fusion TCXO paper has no hardware ([Yuan 2026][yuan]). The DOI the first review could not identify concerns a chip-scale atomic clock ([Kunzi and Montenbruck 2023][kunzi]).
10. **Thunderbolt at 100 s.** One older unit, ADEV 2.5e-12 at 1 s, against a Thunderbolt E pair at 3.5e-11 ODEV and 6.1e-11 1σ. A √2 pair factor does not explain it. Unexplained.
11. **NIST chamber.** Several models unaffected, one badly affected; the model is not named.
12. **Loop length.** Longer is better in a quiet room (Van Baak, UCL); shorter or higher gain is better under changing temperature (Palmer, Walenius, NIST).
13. **Unmeasured claims** for a Bodnar-referenced receiver: "approaching 1e-12" and "better than 0.001 Hz" ([Romanek 2021][romanek]), a hundredfold apart.
14. **A forum reading** of the Bodnar maker's plot as 1.5e-11 at 1 s ([HamSCI list][hamsci22]); the plot reads 5.13e-11.
15. **Classical shorthand.** "1e-12 or better" holds at a day and for good units near 1000 s; as a bound on 1–10 s frequency it is wrong by one to three orders of magnitude.
16. **Bodnar phase.** The first review inferred from the 1/τ slope that the Bodnar's scatter is bounded phase noise and that its ±2.5e-10 band was about 7σ, heavier-tailed than Gaussian. The gap-closing review measures unbounded phase (2.02 µs in 49 h) and peaks of 4.8 standard deviations, close to Gaussian. The later reading rests on raw data.
17. **Standards review against the GPSDO reviews.** "Reasonable for steady lock" (from telecom masks) against "exceeded at 1 s resolution by every unit measured". The mask comparison is at 100–273 s, where the measured units also pass.
18. **Recent-literature review.** It found no recent data for GPS-disciplined wander under ambient temperature change; the gap-closing review found one (Boehmer and Bilén 2021, a counter-disciplined TCVCXO in a chamber).
19. **TCXO slope in the models.** 1e-7/°C assumed (first review), 50 ppb/K as the typical case (thermal-slew model), 2.8–4.2 ppb/°C measured on two parts (gap-closing review). The modelled TCXO thermal figures scale with this choice.
20. **BG7TBL short-term noise.** ADEV 3.4e-12 to 6e-12 at 1 s for three units in the 2022 five-day test against OADEV 4.8e-11 for the unit in the 2023 record (TinyPFA): tenfold. Neither review comments.
21. **DOT050 unit.** ADEV 7e-11 over 1–100 s in a forum post against 1.1–1.2e-10 at 1 s and a hump of 2.2e-10 in the same designer's notes.
22. **LEA-M8F.** The data sheet says phase is corrected "without steps" by small frequency corrections; the one measured module alternates between two levels 6.0e-10 apart. The first review's "coarse-DAC" attribution is its inference.
23. **Classification.** The first review calls a default-loop oven pair "severe" in its definitions, "moderate, factory settings" in one table and "worst" in another; the gap-closing review files crude-loop units under "moderate". The raw receiver pulse is XO-class in the first review and TCXO-class in the second. NIST 3226 is [P-conf] in the first review and [P] in the standards review. The HamSCI-list figure of 0.090 mHz is [A] in the first review and [C] in the second. The first review compares single-unit rates with pairwise allowances; the second uses pairs.
24. **Small differences.** The FST4W histogram peak is 4.5e-10 at 14 MHz (first review) and 4.4e-10 at 14.097 MHz (second); the two reviews cite the paper at different addresses. The first review's "optimistic by 3 to 20" for TCXO units leans on the 2 ppb figure now assigned to the older Bodnar product.

## What was not found

- **Pairs.** No pair of plain-crystal units. No like TCXO pair longer than one hour, and none with separate antennas. No pair at separated sites with a direct frequency or phase comparison. No pair of any class under HVAC or rapid thermal change. No measured 10 s or 100 s peak statistic for a tuned oven pair; only 1 s peaks and Allan-type deviations.
- **Records.** No frequency record at any gate for a QRP Labs product, an RFzero or any other plain-crystal GPS reference. No independent record of an LBE-1420 against a quiet reference. Few data below 1 s.
- **Temperature.** No controlled chamber step or ramp on a TCXO GPSDO with a 1 Hz loop; no fan, door, hand or sun test on a locked Bodnar, QRP Labs or RFzero unit. The frequency of the NIST chamber units during the ramps, and the model that misbehaved. Direct sun, humidity, supply voltage or cable temperature on a locked unit, beyond delay figures. A locked measurement of any MEMS TCXO. A warm-up trajectory of a locked TCXO unit.
- **Loops.** A measured closed-loop transfer function or step response of a commercial GPSDO. Vendor definitions of time constant and damping. The DAC or correction step of the BG7TBL, the Bodnar units and the IC-9700 firmware. A module actually reaching its 30 ppb/s limit.
- **Transitions.** A frequency record of a low-cost TCXO or crystal unit through jamming, a deliberate antenna fault or a constellation anomaly; across a leap second or week rollover; the Mini's or LBE-1420's own holdover entry and exit.
- **Standards and literature.** A locked-GPSDO rate under thermal disturbance in any standard; a chipset maker's numeric limit on reference drift rate; peer-reviewed 1, 10 and 100 s statistics for any TCXO GPSDO; any recent measured GPSDO rate (recent-literature review).
- **Intent.** Any evidence of the averaging time at which the declared rates were meant to apply.

## Limits of this note

- **The first-round review ran out of web-search allowance part-way.** From that point it fetched only primary addresses it already knew and used Crossref to resolve printed DOIs. What it did not reach is in the "Not accessed" table at the end of [that review][r1] and in each of its Gaps subsections. The gap-closing review had search available; its list is closing section (d) of [that review][r2]. The standards review hit the same limit; its list is under Gaps at the end of its section 8.
- **The pair statistics rest on one-hour and two-day records.** The only like TCXO pair is one hour, with the antenna arrangement not stated. Every cross pair is the first 49.35 h of a 42-day test. Oven pairs are 8 to 119 h (284 h for one ODEV set). A worst observed figure grows with observation time.
- **The raw data downloaded by the gap-closing review are not in the repository.** Its [script][py2] carries the resulting tables as recorded constants with SHA-256 hashes of the inputs; only the first 12 000 000 compressed bytes of each file of the 42-day test were analysed.
- This note opened no source. It relies on the reviews' readings, including values read from plots, and read the script outputs without re-running them.
- Every measured pair shared a room, and all but the Reeve bench and one rooftop shared an antenna. Disturbed-condition pair figures are √2 estimates from one unit, which assume independent disturbance; two ends disturbed in opposite directions would reach twice the single-unit peak.
- Unit counts are small throughout: one unshielded TCXO unit for 1000 s with lock state and loop not stated, one receiver pulse, one crystal unit with a fan record, one manufacturer behind each slow-loop TCXO figure.
- The [thermal-slew model][model] and both loop calculations are theoretical. They omit the GPS noise, quantisation and transitions that dominate measured units at 1 to 100 s.
- The note reports the reviews' verdicts and recommends no replacement values.

## Sources

Links and DOIs are copied from the reviews.

**Peer-reviewed [P]**

- [Beasley, Peters, Horne and Ritchie 2023, IET Radar, Sonar & Navigation 18(1)][b23], DOI 10.1049/rsn2.12475
- [Lombardi 2016, NCSLI Measure 11(3-4)][l16], DOI 10.1080/19315775.2017.1316696; [Lombardi 2008][l08] (cited by the first review for a loosely steered rubidium unit, 588 ns peak to peak)
- [Boehmer and Bilén 2021, Electronics 10(6), 716][boehmer]; [Bui, Elango and Landry 2022, Sensors 22, 3135][bui]; [Wang, Gui, Tang and Xu 2026, IEEE Access][wang]; [Yuan et al. 2026, Sensors 26, 5397][yuan] (simulation only)
- [Wojciechowski and Olsson 2015, J. Microelectromechanical Systems 24][woj], DOI 10.1109/JMEMS.2015.2441045; [Xu et al. 2023, IEEE Trans. UFFC 70][xu] (abstract only)
- No relevant content: [Kunzi and Montenbruck 2023][kunzi]; [Collins et al. 2023][collins]; [Gibbons et al. 2022][gibbons], DOI 10.1016/j.ohx.2022.e00289

**Conference papers [P-conf], theses [P-thesis] and preprints**

- [Lombardi, Novick and Zhang 2005, IEEE IFCS][l05] (no DOI asserted); [Beasley and Ritchie 2022][b22], DOI 10.1049/icp.2022.2356
- [NIST 3230][n3230] and [NIST 3226][n3226]. The first review's DOI table lists 10.33012/2023.18695 (Novick, Lombardi, Matsakis and Clark, ION PTTI 2023) and 10.1109/EFTF/IFCS57587.2023.10272190 (Novick, Clark and Matsakis, 2023 Joint EFTF/IFCS) without saying which file is which; the standards review ties the second to NIST 3226
- [Yao et al., NIST 2886][n2886] (venue not printed); [Montare, Novick and Sherman 2024, ION PTTI][montare], DOI 10.33012/2024.19586
- [Beuster, Andrich and Giehl 2024][beuster], DOI 10.1109/EFTF61992.2024.10722561; [Engelhardt et al. 2026, preprint][eng], [published][engpub]
- [Sandenbergh 2019][sand]; [Lewis 2021][lewis]; [Lau, Pollarolo and Mena-Parra 2026, preprint][lau]

**Standards [S]** (through the standards review)

- [ITU-T G.8272][g8272]; [G.813][g813]; [G.812][g812]; [G.8262][g8262]

**Manufacturer documents [M]**

- [SRS FS740 manual][srs]; [Ettus manual][ettus]; [Jackson 2014][jl14]; [GPSTCXO specification][gpstcxo]
- Leo Bodnar: [ADEV plot][bodadev]; [Mini page][minipage]; [LBE-1420 page][lbe1420page]
- u-blox: [LEA-M8F data sheet][m8fds]; [integration guide][m8fig]; [UBX-13003221][ubx]; [UBX-21003407][ubxmig]
- QRP Labs: [ProgRock manual][progrock]; [ProgRock2 manual][progrock2]; [Ultimate3S manual][u3s]; [Huff-Puff note][u3hp]
- RFzero: [RF data][rfzrf]; [program flow][rfzflow]; [GPSDO example][rfzgpsdo]. KiwiSDR: [`clk.cpp`][kiwiclk]; [documentation][kiwidoc]
- [SparkFun GNSSDO oscillator page][sparkfun] ([C, restating a manufacturer manual] in the standards review)

**Community measurements [C]**

- Van Baak: [tbolt-tc][tbolt-tc]; [tbolt-8d][tbolt-8d]; [tbolt-temp][tbolt-temp]; [gpsdo][tvbgpsdo]; [fury][fury]; [z3801a-efc][z3801efc]; [z3801a-osc][z3801osc]; [LTE-Lite][ltelite] with [his post][tvbpost] and [a reply][tvbreply]
- N8UR: [2020 receiver evaluation][n20]; [2022 blog][n22]; [2023 test data][n23], [README][n23readme], [METADATA][n23meta]; [GPSDO comparison][febocomp]
- [Reeve 2023][reeve]; [Riley 2016][riley]; [Lombardi 2023][l23]; Griffiths et al. 2022, [paper][grif1] and [proceedings copy][grif2]; [EEVblog LBE-1420 thread and data][eevlbe]; [AB4OJ IC-9700 report][ab4oj] (through [review-tcxo-amateur-transceivers][trx])

**Anecdote, forum and rule of thumb [A]**

- time-nuts: [2009][tvb09]; [2012 FTS125][fts125]; [2012 unit spread][said]; [2012 tempco][tn1212]; [2012 airflow][jl12]; [2014 time constants][steinmetz]; [2014 window][palmer]; [2016 msg 100259][w259], [100263][w263], [100264][w264], [100265][w265]; [2020 hysteresis][tn20]; [2023 leakage][kaashoek]
- [Walenius notes][lars]; [Sayer][sayer]; [KE0FF 2013][ke0ff]; [Klofas 2022][klofas]; [Baltic Lab 2012][baltic]; [EEVblog BG7TBL][eevbg] ([A/C]); [Robinett 2019][robinett]; [Romanek 2021][romanek]; [amsat-bb 2020][amsat]; HamSCI list [2022][hamsci22], [2025][hamsci25]

**Project documents**

- [review-gpsdo-locked-behaviour][r1]; [review-gpsdo-tcxo-xo-pairs-and-thermal][r2]; [review-standards-and-system-drift-requirements][std]; [review-recent-literature-thermal-dynamics-and-device-drift][recent]; [review-tcxo-amateur-transceivers][trx]
- Script outputs: [first review][out1]; [gap-closing review][out2] and its [script][py2]
- [Thermal-slew model README][model] and [results][modelres] (theoretical)

[r1]: reviews/review-gpsdo-locked-behaviour.md
[r2]: reviews/review-gpsdo-tcxo-xo-pairs-and-thermal.md
[std]: reviews/review-standards-and-system-drift-requirements.md
[recent]: reviews/review-recent-literature-thermal-dynamics-and-device-drift.md
[trx]: reviews/review-tcxo-amateur-transceivers.md
[model]: ../../../_appraisal/oscillator/Fable-5.2/thermal-slew/README.md
[modelres]: ../../../_appraisal/oscillator/Fable-5.2/thermal-slew/results/thermal_slew.md
[out1]: ../../../_appraisal/oscillator/Fable-5.2/literature-checks/gpsdo_locked_loop_and_conversions.out.txt
[out2]: ../../../_appraisal/oscillator/Fable-5.2/literature-checks/gpsdo_gap_closing_conversions.out.txt
[py2]: ../../../_appraisal/oscillator/Fable-5.2/literature-checks/gpsdo_gap_closing_conversions.py
[srs]: https://www.thinksrs.com/downloads/pdfs/manuals/FS740m.pdf
[steinmetz]: https://www.mail-archive.com/time-nuts@febo.com/msg67438.html
[palmer]: https://mail-archive.com/time-nuts@febo.com/msg67443.html
[tvb09]: https://www.febo.com/pipermail/time-nuts/2009-March/036874.html
[n20]: https://hamsci.org/sites/default/files/publications/2020_TAPR_DCC/N8UR_GPS_Evaluation_August2020.pdf
[n22]: https://blog.febo.com/?p=636
[n23]: https://febo.com/pages/2023_gpsdo_geotest/
[n23readme]: https://febo.com/pages/2023_gpsdo_geotest/README.txt
[n23meta]: https://febo.com/pages/2023_gpsdo_geotest/METADATA.txt
[febocomp]: https://febo.com/pages/gpsdo_comparison/
[lewis]: https://open.uct.ac.za/bitstreams/f85275af-e871-4a9e-aa68-5092aedf2672/download
[sand]: https://open.uct.ac.za/items/0fdd8b4f-ec5d-4ab8-8120-443b30894c8c
[b23]: https://discovery.ucl.ac.uk/id/eprint/10178187/1/Peters_Global%20Navigation%20Satellite%20Systems%20disciplined%20oscillator%20synchronisation%20of%20multistatic%20radar_AOP.pdf
[b22]: https://discovery.ucl.ac.uk/10160187/1/Multistatic%20Radar%20Synchronisation%20Using%20COTS%20GPS%20Disciplined%20Oscillators.pdf
[tbolt-tc]: http://www.leapsecond.com/pages/tbolt-tc/
[tbolt-8d]: http://www.leapsecond.com/pages/tbolt-8d/
[tbolt-temp]: http://www.leapsecond.com/pages/tbolt-temp/
[tvbgpsdo]: http://www.leapsecond.com/pages/gpsdo/
[fury]: http://www.leapsecond.com/pages/fury/
[z3801efc]: http://www.leapsecond.com/pages/z3801a-efc/
[z3801osc]: http://www.leapsecond.com/pages/z3801a-osc/
[ltelite]: http://leapsecond.com/pages/LTE-Lite/
[tvbpost]: https://lists.ettus.com/empathy/thread/ECX2ZTJZCS4EAYXHWAVNOJTL66N7WPZW?page=2
[tvbreply]: https://lists.ettus.com/empathy/thread/ECX2ZTJZCS4EAYXHWAVNOJTL66N7WPZW?page=3
[w259]: https://www.febo.com/pipermail/time-nuts/2016-September/100259.html
[w263]: https://www.febo.com/pipermail/time-nuts/2016-September/100263.html
[w264]: https://www.febo.com/pipermail/time-nuts/2016-September/100264.html
[w265]: https://www.febo.com/pipermail/time-nuts/2016-September/100265.html
[lars]: https://www.eevblog.com/forum/projects/lars-diy-gpsdo-with-arduino-and-1ns-resolution-tic/
[sayer]: https://hackaday.io/project/6872-gps-disciplined-xcxo
[ke0ff]: https://ke0ff.github.io/GPSDO_writeup.pdf
[klofas]: https://klofas.com/blog/2022/adding-bodnar-gpsdo-to-kiwisdr/
[n3230]: https://tf.nist.gov/general/pdf/3230.pdf
[n3226]: https://tf.nist.gov/general/pdf/3226.pdf
[n2886]: https://tf.nist.gov/general/pdf/2886.pdf
[l05]: https://tf.nist.gov/general/pdf/2086.pdf
[l08]: https://tf.nist.gov/general/pdf/2297.pdf
[l16]: https://tf.nist.gov/general/pdf/2871.pdf
[l23]: https://tf.nist.gov/general/pdf/3205.pdf
[montare]: https://tf.nist.gov/general/pdf/3280.pdf
[bodadev]: http://www.leobodnar.com/files/LBE-GPS-clock-ADEV.png
[minipage]: https://www.leobodnar.com/shop/index.php?main_page=product_info&products_id=301
[lbe1420page]: https://www.leobodnar.com/shop/index.php?main_page=product_info&products_id=393
[riley]: https://www.leobodnar.com/files/Informal%20Evaluation%20of%20a%20Leo%20Bodnar%20GPS%20Frequency%20Reference.pdf
[reeve]: https://www.reeve.com/Documents/Articles%20Papers/Reeve_GDOComp.pdf
[eevlbe]: https://www.eevblog.com/forum/metrology/compare-gpsdo-lbe-1420-vs-mini-vs-ocxo-10mhz/
[eevbg]: https://www.eevblog.com/forum/testgear/bg7tbl-gpsdo-master-reference/msg5323529/
[grif1]: https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf
[grif2]: https://files.tapr.org/meetings/DCC_2022/2022%20DCC1.pdf
[ettus]: https://files.ettus.com/manual/page_gpsdo.html
[jl14]: https://febo.com/pipermail/time-nuts/2014-April/084094.html
[jl12]: https://www.mail-archive.com/time-nuts@febo.com/msg54290.html
[gpstcxo]: https://www.febo.com/pipermail/time-nuts/attachments/20120414/52fc6f2a/attachment-0001.pdf
[baltic]: https://baltic-lab.com/2012/10/review-jackson-labs-gpstcxo-eval-board/
[said]: https://www.febo.com/pipermail/time-nuts/2012-September/070590.html
[tn1212]: https://www.febo.com/pipermail/time-nuts/2012-December/072827.html
[tn20]: https://lists.ettus.com/empathy/thread/JWOL6VZEYRPKPVH35LN2K76EF7JDBUOF
[kaashoek]: https://lists.ettus.com/empathy/thread/CCUOSVADYL2DLT4SICNFTSXRFDAT2VLQ
[fts125]: https://febo.com/pipermail/time-nuts/2012-June/068217.html
[m8fds]: https://content.u-blox.com/sites/default/files/documents/LEA-M8F_DataSheet_UBX-14001772.pdf
[m8fig]: https://docs.ampnuts.ru/my_docs/U-BLOX/LEA-M8F/LEA-M8F-SysIntegrationGuide_AppNote_%28UBX-14001603%29.pdf
[ubx]: https://cdn.sparkfun.com/assets/c/f/d/8/a/u-blox8-M8_ReceiverDescrProtSpec__UBX-13003221__Public.pdf
[ubxmig]: https://content.u-blox.com/sites/default/files/NEO-TCXO-to-Crystal-MigrationGuide_AppNote_UBX-21003407.pdf
[sparkfun]: https://docs.sparkfun.com/SparkFun_GNSSDO/oscillator/
[progrock]: https://www.qrp-labs.com/images/progrock/progrock.pdf
[progrock2]: https://www.qrp-labs.com/images/progrock2/ProgRock2_1_00b.pdf
[u3s]: https://www.qrp-labs.com/images/ultimate3s/operation3.12a.pdf
[u3hp]: http://www.qrp-labs.com/ultimate3/u3info/u3hp.html
[rfzrf]: https://rfzero.net/documentation/rf/
[rfzflow]: https://rfzero.net/documentation/software/program-structure-and-flow/
[rfzgpsdo]: https://rfzero.net/examples/gpsdo/
[kiwiclk]: https://github.com/jks-prv/Beagle_SDR_GPS/blob/master/dev/clk.cpp
[kiwidoc]: http://kiwisdr.com/quickstart/index.html
[ab4oj]: https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf
[amsat]: https://mail.amsat.org/archives/pipermail/amsat-bb/2020-February/076300.html
[robinett]: https://hamsci.org/sites/default/files/publications/2019_HamSCI/20190322_1440-Rob_Robinett_AI6VN.pdf
[romanek]: https://hamsci.org/sites/default/files/publications/2021_SARA/SARA%202021%20Romanek%20Final%20Paper.pdf
[hamsci22]: https://groups.google.com/g/hamsci/c/mfxIWMan72I
[hamsci25]: https://groups.google.com/g/hamsci/c/Zp3scgwvaF0
[boehmer]: https://doi.org/10.3390/electronics10060716
[bui]: https://doi.org/10.3390/s22093135
[wang]: https://doi.org/10.1109/ACCESS.2026.3652184
[yuan]: https://doi.org/10.3390/s26175397
[kunzi]: https://doi.org/10.1007/s10291-023-01496-4
[collins]: https://doi.org/10.5194/essd-15-1403-2023
[gibbons]: https://par.nsf.gov/servlets/purl/10395580
[woj]: https://www.osti.gov/servlets/purl/1236202
[xu]: https://doi.org/10.1109/TUFFC.2023.3285252
[lau]: https://arxiv.org/abs/2611.16023
[beuster]: https://arxiv.org/abs/2406.16037
[eng]: https://arxiv.org/abs/2604.24060
[engpub]: https://doi.org/10.1109/eftf68546.2026.11791091
[g8272]: https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8272-201811-S!!PDF-E&type=items
[g813]: https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.813-200303-I!!PDF-E&type=items
[g812]: https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.812-200406-S!!PDF-E&type=items
[g8262]: https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8262-202410-I!!PDF-E&type=items

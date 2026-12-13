# Thermal slew model (theoretical)

**Theoretical calculation. Nothing here is a measurement of a device.** The
program turns stated assumptions into the frequency trajectory they imply and
reports how fast, and how far, the frequency moves through windows of 1 s to
1000 s. Its use is to show which assumption controls the answer, to give the
evidence reviews a common scale, and to bound later measurements and simulator
results. It is not a prediction for any particular radio.

Written 12 December 2026. Sources for every parameter are the evidence reviews
in [`_ref/oscillator/Fable-5.2/reviews/`](../../../../_ref/oscillator/Fable-5.2/reviews/).

## Files

| File | Purpose |
| --- | --- |
| [`thermal_slew_model.py`](thermal_slew_model.py) | The model: frequency–temperature laws, temperature disturbances, thermal lags, two disciplining loops, window statistics |
| [`cases.py`](cases.py) | The scenarios and reference oscillators that are run, and the report writer |
| [`check_model.py`](check_model.py) | Thirteen checks of the integrators against closed-form results |
| [`results/thermal_slew.md`](results/thermal_slew.md) | Generated tables |
| [`results/thermal_slew_cases.csv`](results/thermal_slew_cases.csv) | Excursion over every window for all 738 cases; empty where the run is shorter than the window (the 11-minute beside-pa runs at 1000 s) |

Reproduce (standard library only; about ten seconds):

```bash
python3 -I check_model.py
```

```bash
python3 -I thermal_slew_model.py
```

## Model

| Stage | Equation | Notes |
| --- | --- | --- |
| Disturbance | `D(t)` | Air or interior temperature: step, ramp, exponential rise, triangle cycle, duty cycle |
| Board | `E' = (D − E)/τe` | Lag from the stated temperature to the board beside the resonator; omitted when the scenario states board temperature directly |
| Resonator | `X' = (E − X)/τx` | Lag of the resonator itself |
| Frequency | `y = F(X) + a·dX/dt` | `F` is the static law; `a` is a thermal-transient coefficient |
| Phase-locked loop | `Y_out = s²/(s² + 2ζωn·s + ωn²)·Y` | Critically damped (ζ = 1). Follows a steady frequency ramp with no frequency error and passes only changes of ramp rate |
| Frequency-locked loop | `Y_out = s/(s + 1/τ)·Y` | Leaves a standing error of ramp rate × τ |

Reported for every case: the excursion `E(w) = max |y(t+w) − y(t)|` for
`w` = 1, 10, 30, 100, 300 and 1000 s, the secant rate `E(w)/w`, and the peak
departure. The one-second rate is close to the instantaneous slew, which is
what a rate-only (Lipschitz) search bound has to cover. Fractional frequency is
in ppb; 1 ppb/s is 0.03 Hz/s at 30 MHz.

All figures are for **one** reference. The two ends of a link sit in different
environments and can move in opposite directions, so a pairwise bound is the
sum of two entries.

## Parameters and what supports them

"Measured" means a published measurement exists for that value, not that it
was measured on the equipment classes of interest. Review names are files in
the reviews directory.

| Parameter | Values run | Support | Kind |
| --- | --- | --- | --- |
| AT-cut curve | `a1·ΔT + 1.05e-4 ppm/K³·ΔT³` about 26.5 °C | Reduced cubic with inflection "typically between 25 and 35 °C"; about 0.085 ppm/K per minute of arc of cut angle (review-quartz-thermal-physics, section 1) | Published form; the inflection temperature is a choice |
| First-order coefficient `a1` | −0.1, −0.3, −0.7, −1.5 ppm/K | 0.05–0.35 ppm/K for a cut optimised for its range; about 0.7 ppm/K measured on two units of a commodity 20 MHz lot; about 2 ppm/K still meets ±50 ppm over 0–50 °C (same section). The later gap-closing review found three measured sets that agree on 0.2–0.3 ppm/K near room temperature (32 canned 25 MHz oscillators, 13 GNSS-receiver crystals, phones and small boards), with 0.5–1.15 ppm/K only toward the ends of −40 to 85 °C (review-recent-literature-thermal-dynamics-and-device-drift, sections 1–3). The −0.3 case is therefore the typical one near room temperature and the −0.7 case a steeper-than-typical one | Measured (lots), derived (limits) |
| Resonator lag `τx` | 15, 60, 180 s | **No measured value was found** for HC-49 or SMD crystals or canned oscillators in the first review (section 3). The gap-closing review reads one from a published plot: a canned 25 MHz oscillator settles from its own start-up heating over 100–180 s, with apparent time constants of 22–58 s after a fast first part of under 10 s (Haapala et al. 2020; one unit plotted). The values run here bracket that. This pass's own laptop run fits lags of 45 s to 600 s from the processor sensor to the clock offset, depending on the fit and on how much of the run is used; these include board lag and are not a crystal time constant ([host-clock-pair](../host-clock-pair/README.md)) | Assumed |
| Thermal-transient coefficient `a` | 0, −1e-6, −1e-5 s/K | −1.0 to −1.3e-5 s/K measured on 5 MHz fifth-overtone AT resonators (Walls 1991). Nothing measured for small fundamental-mode blanks, where it is probably smaller. The −1e-6 value is one tenth of the measured one, chosen only to show sensitivity | Measured (large resonators), assumed (small) |
| Activity dip | 1.0 and 2.6 ppm high, about 2 °C wide, with the operating point on its steepest flank | 0.5–2.6 ppm peak to peak, rising within 2–3 °C, up to three per unit, in a 40-unit commodity lot (Toudret et al.; same review, section 4). Placing the operating point on the flank is a deliberate worst case | Measured size, assumed placement |
| Tuning fork | −0.034 ppm/K² about 25 °C, operated at 25, 35, 45, 55 °C | Published range −0.034 to −0.040 ppm/K² with turnover 20–30 °C (same review, section 1). One part measured about −0.02 ppm/K² against a −0.04 datasheet value (gap-closing review, section 6), so the tuning-fork rows may be high by up to a factor of two for some parts | Datasheet |
| Ceramic resonator | −10 ppm/K | Generic manufacturer figure of about 1e-5/°C | Datasheet |
| Quartz TCXO residual slope | 20, 50, 100 ppb/K; 1 ppm/K "steep spot" | 0.1 ppm/°C maximum on a ±0.5 ppm GNSS part; a tutorial statement that residual slopes can reach the order of 1 ppm/°C locally (same review, section 5) | Datasheet limit; generic statement |
| TCXO sensor-to-crystal lag | 5, 10, 25 s, with an uncompensated crystal slope of 0.5 ppm/K | About 25 s in one patent's example; the 5 and 10 s values and the crystal slope are assumptions (same review, sections 3 and 5) | One patent example; assumed |
| MEMS TCXO | 5 ppb/K, no lag term | ±2 to ±10 ppb/°C in vendor specifications | Vendor |
| Miniature OCXO | 2 ppb/K | Datasheet limit of one part | Datasheet |
| Single-oven OCXO | 0.5 ppb/K | 4.2–6.2e-10/°C measured on single-oven disciplined units (review-gpsdo-locked-behaviour, section 4) | Measured |
| High-grade OCXO | 0.01 ppb/K | 6.7e-12/°C specification of one model (same section) | Datasheet |
| Loop times | Phase-locked 2–1000 s; frequency-locked 10–300 s | Factory default about 100 s and tuned values of 500–1000 s for OCXO units; seconds for receiver-synthesised outputs (same review, sections 1–3). Vendor definitions of "time constant" are not documented, so the mapping to this model's loop time is approximate | Published settings |

### Scenarios

The eighteen disturbances follow the by-scenario table at the end of
review-thermal-environments. That review marks which rows are measured at the
board, which are air measurements carried inward with an assumed lag, which are
specification limits, and which have no rate measurement at all. The rows the
scenarios lean on, and their standing there:

| Scenario | Review row | Standing in the review |
| --- | --- | --- |
| room-hvac | 1 | Air measured in 23 homes; one board-level measurement; lag assumed. The scenario's 20-minute period is shorter than the measured mean cycle of 24 minutes |
| room-hvac-bare | 1, and the 0.5 °C/min indoor specification envelope | Pairs the largest measured swing (3.7 °C) with a 15-minute period, which gives 0.49 °C/min in the air. That is above the largest measured thermostat-air slope (0.31 °C/min) and equals the specification envelope for stationary classes. It is an envelope case, not a measured one |
| setback | 2 | 2 °C/h is close to the ASHRAE 55 drift limit (2.2 °C/h). The two measured houses give lower bounds of 3–4 °C/h or more, so this scenario is mild; lag assumed |
| outdoor-shade | 11 | Hourly design tables |
| pc-load-mild, pc-load, power-up | 5 | Amplitudes measured, rates derived from assumed time constants |
| local-step, local-step-worst | 3 | Derived; **no measurement found** |
| tx-sustained, tx-duty | 7 | Derived from one example of a 25 °C internal rise; **no temperature-rate measurement found** |
| vehicle-sun, vehicle-dash | 8 | Four independent vehicle studies (air); the dashboard case uses older near-surface data as a proxy |
| vehicle-ac, vehicle-vent | 9 | Measured cabin pull-down; 5 °C/min is a specification class limit |
| sun-cloud | 13 | One on-board measurement of 2 °C/min; time constant from photovoltaic-module work |
| carried | 15 | Specification step sizes; rates derived |
| beside-pa | 6 | Patent design assumptions (0.15 K/s "typical"); **not measured** |

The two cycling scenarios discard their first three periods, so their figures
describe the settled cycle.

## Checks

`check_model.py` compares the integrators with closed forms: the phase-locked
loop's ramp response `R·t·exp(−ωn·t)` (peak `R/(e·ωn)`) at five loop times, its
step undershoot `−e⁻²`, attenuation of a slow sinusoid, the first-order thermal
lag, the AT-cut turning points, the frequency-locked loop's standing ramp error
`R·τ`, and the settled slope of a triangle wave through one lag,
`S·tanh(T/4τ)`. All thirteen pass.

## Results

Full tables are in [`results/thermal_slew.md`](results/thermal_slew.md). The
figures below are the largest ten-second rate in each tier, for one reference.

| Reference | Moderate (ppb/s) | Severe (ppb/s) | Worst (ppb/s) |
| --- | ---: | ---: | ---: |
| AT crystal, favourable cut (0.1 ppm/K) | 0.09 | 3.7 | 9.6 |
| AT crystal, typical near room temperature (0.3 ppm/K) | 0.32 | 11 | 29 |
| AT crystal, commodity lot value (0.7 ppm/K) | 0.79 | 26 | 67 |
| AT crystal near a ±50 ppm tolerance limit (1.5 ppm/K) | 1.7 | 57 | 144 |
| Commodity crystal resting on a 2.6 ppm activity dip | 3.0 | 74 | 212 |
| Tuning fork at 45 °C | 1.7 | 38 | 213 |
| Ceramic resonator | 12 | 377 | 962 |
| Quartz TCXO, 20 ppb/K, 5 s lag | 0.09 | 2.4 | 11 |
| Quartz TCXO, 50 ppb/K, 10 s lag | 0.18 | 5.0 | 24 |
| Quartz TCXO, 100 ppb/K, 25 s lag | 0.45 | 12 | 57 |
| Quartz TCXO at a steep spot of its residual curve (1 ppm/K locally), 25 s lag | 1.2 | 39 | 156 |
| MEMS TCXO, 5 ppb/K | 0.006 | 0.2 | 0.75 |
| Miniature OCXO, 2 ppb/K | 0.002 | 0.07 | 0.15 |
| Single-oven OCXO, 0.5 ppb/K | 0.0005 | 0.013 | 0.023 |

Moderate covers settled indoor cycling, slow setback, shade outdoors and mild
load changes. Severe covers a bare board under strong cycling, local air
steps, load steps, transmission, vehicles and outdoor sun. Worst covers fast
exposure, cold start and a reference beside a heat source.

For the settled room-cycling scenario alone (1.3 °C peak to peak in the air, a
cased instrument) the commodity crystal moves at 0.61 ppb/s and the 50 ppb/K
TCXO at 0.06 ppb/s; for a bare board under 3.7 °C cycling, 4.3 and 0.54 ppb/s.

### What the model shows

1. **Slope and temperature rate dominate, and neither is fixed by a tolerance
   class.** Across plausible AT crystals the slew for the same disturbance
   spans a factor of fifteen (0.1 to 1.5 ppm/K). A crystal that meets ±50 ppm
   over 0–50 °C may still carry 1.5–2 ppm/K at room temperature.
2. **The resonator's own lag matters only for fast events.** Changing it from
   15 s to 180 s moves the room-cycling rate by a third and the fastest events
   by a factor of two to three. The board or enclosure lag matters far more for
   steps (peak rate is step size divided by lag) and not at all for ramps that
   outlast it.
3. **The thermal-transient term does not raise the peak rate of a steep
   crystal, but can dominate a shallow one.** Its slew contribution peaks at
   ramp onset, where the static slew is still small. With the large-resonator
   coefficient the commodity crystal's worst one-second rate rises by 6 %,
   while the favourable-cut crystal's rises by a factor of 2.9 (60 s lag) to
   11 (15 s lag); over 10 s the figures are 3 % and 2.7 to 8.6. Whether small blanks have anything like that coefficient is not
   known.
4. **An activity dip under the operating point multiplies the rate by about
   three to six** (2.6 ppm dip, ten-second rate; 2.8 to 5.7 scenario by
   scenario) in every scenario that stays near it, and by nothing in
   scenarios that sweep quickly past it. The tier maxima in the results table
   differ by less (2.8 to 3.8) because they come from different scenarios.
5. **A clock labelled only by a ppm tolerance may not be an AT crystal.** A
   tuning fork twenty degrees above its turnover is as steep as the steepest AT
   crystal; a ceramic resonator is more than ten times steeper than anything
   else here.
6. **A quartz TCXO's fastest slew comes from sensor lag, not residual slope.**
   At ramp onset the modelled error grows at three to four times the rate
   the static slope would give, and it appears only in short windows: for the
   50 ppb/K part under a load step the rate is 2.7 ppb/s over 1 s, 1.4 over
   30 s and 0.7 over 100 s.
7. **Modelled thermal slew is nearly constant from 1 s to about 100 s** and
   falls for windows longer than the event. A single rate bound therefore
   over-covers long windows badly: under transmit duty the commodity crystal
   moves at 14.7 ppb/s over 1 s but only 2.5 ppb/s averaged over 1000 s.
   This constancy is a property of the model's single slow time constant for
   each event, and measured self-heating onsets do not share it (see the
   comparison table and the limits): real traces are front-loaded and fall by
   a factor of two to three within the first minute.
8. **A loop's order decides what it lets through.** A phase-locked loop passes
   only changes of ramp rate, roughly loop time squared times the rate of
   change of slew. A frequency-locked loop leaves ramp rate times loop time.
   For the commodity crystal under settled room cycling the peak departure is
   0.011 ppb (phase-locked, 2 s), 0.27 ppb (phase-locked, 10 s), 2.3 ppb
   (phase-locked, 30 s), 6.0 ppb (frequency-locked, 10 s) and 34 ppb
   (frequency-locked, 60 s).
9. **Thermal effects alone can break a ±0.1 ppb pairwise envelope.** Per unit
   that envelope is ±0.05 ppb if both ends add. Under settled room
   cycling the modelled thermal departure is 0.06 ppb (10 s phase-locked loop)
   to 0.9 ppb (60 s) for a 50 ppb/K TCXO (the two TCXOs measured inside
   disciplined units have 2.8–4.2 ppb/K, which would scale this down about
   twelve- to eighteen-fold), 0.07 ppb for a single-oven OCXO in a
   1000 s loop, and 0.01 ppb for the same OCXO in a 100 s loop. Short loops reject
   temperature and admit satellite timing noise; long loops do the opposite.
   This model contains only the thermal half of that trade.

### Against the few measurements that exist

These comparisons are loose. They show the model is on the right scale, not
that it is calibrated.

| Measurement (source review) | Measured | Nearest modelled case |
| --- | --- | --- |
| Icom IC-705 key-down, one radio (review-tcxo-amateur-transceivers) | 1.57 ppb/s over 30 s, 0.97 over 120 s | TCXOs at 20 / 50 / 100 ppb/K under transmit duty, over 30 s: 1.8 / 3.7 / 8.8, which is 1.1, 2.3 and 5.6 times the measurement; under sustained transmission 1.2 / 2.4 / 6.2. The steep-spot case (1 ppm/K locally) gives 26.6, about 17 times. The radio's TCXO slope is not known, and the model's 25 °C internal rise rests on one example, so only the shallowest case is near the one measured radio |
| Crystal beside a +15 dBm amplifier, first 2 s (review-standards-and-system-drift-requirements) | 22–87 ppb/s | Commodity crystal, beside-pa: 62 over 1 s; fast package 93 |
| Router crystal in a lab varying 3–4 °C (same review) | 0.2 ppb/s maximum | Favourable to middling crystal, room cycling: 0.07–0.25 |
| This laptop's clock pair under ordinary load swings ([host-clock-pair](../host-clock-pair/README.md)) | Largest 66 / 48 / 26 ppb/s over 60 / 100 / 300 s windows (99th percentiles 61 / 42 / 26); 139 over 30 s | Tuning fork at 45–55 °C, load step: 18–27; transmit-like heating: 38–54 |
| PC and server clocks over 1–24 h (review-free-running-computer-audio-clocks) | 0.007–0.14 ppb/s | Averages over hours; not comparable with a 10 s rate. The model's 1000 s excursions for room cycling give 0.01–0.24 ppb/s |
| SDR transceiver board after key-up, one unit, read from a plot (review-radio-frequency-time-traces) | Rate-plot readings: 11.3 ppb/s at 10 s, 5.0 at 30 s, 4.3 at 60 s, 1.9 at 3 min, 0.7 at 7 min | Typical crystal (0.3 ppm/K), sustained transmit: 6.0 from 1 s to 100 s, 5.4 over 300 s, 3.3 over 1000 s. The model is too low at first and too high later: its single 15-minute time constant has no fast component |
| Canned 25 MHz oscillator at power-on, one unit plotted (review-recent-literature-thermal-dynamics-and-device-drift) | 2.5 ppb/s over the first 20 s at room temperature, then about 1; at least 37 over the first 10 s at the cold extreme | Typical crystal, power-up: 7.4 from 1 s to 100 s. The same front-loading; the cold-extreme figure reflects the steeper slope there, which the model's room-temperature operating point does not represent |
| Three small microcontroller boards warming themselves at 5.2 °C/min at the chip sensor (same review) | 14–19 ppb/s averaged over 5 min | Power-up over 300 s: 6.2 (0.3 ppm/K) and 14.5 (0.7 ppm/K). The measured boards warm faster and further than the scenario's 11 °C with a 5-minute time constant |
| Disciplined TCXO module when its air shield was removed, one unit, lock state not stated (review-gpsdo-tcxo-xo-pairs-and-thermal) | About 6.5 ppb within about 5 s (at least 1.3 ppb/s), then 12 ppb over 11 min | Free-running 50 ppb/K TCXO, 10 °C local step: 2.7 over 1 s, 2.2 over 10 s. Same order, with no loop in the modelled case |

## Limits

- Every scenario is a smooth, idealised disturbance. Real temperature records
  have structure at all time scales, and none was used as an input.
- The lags `τe` and `τx` are assumptions. The only measured thermal time
  scale found for an oscillator package is read from one published plot
  (22–58 s after a fast first part of under 10 s).
- **Self-heating onsets are front-loaded in the measured traces and smooth in
  the model.** Each self-heating scenario uses one time constant of 5 to 15
  minutes. The two measured onsets found after the model was written (an SDR
  board at key-up and a canned oscillator at power-on) both start two to
  five times faster than their rate a minute later. For the first ten to
  thirty seconds of a transmission or a power-on the model's figures are
  therefore low, by about a factor of two for the SDR board, and its
  statement that the rate is constant from 1 s to 100 s does not hold for
  such events. A second, faster thermal path (heat reaching the crystal
  through the board from a nearby dissipating part) would be needed to
  represent it. That refinement was not made.
- Not modelled: TCXO hysteresis (up to 0.6 ppm in two datasheets, defined as
  the difference at 25 °C after a temperature cycle; 0.53–0.92 ppm measured
  on ten parts as the largest gap between heating and cooling branches over
  −40 to 80 °C), compensation steps and micro-jumps, activity-dip crossings at a distance from the
  operating point, drive-level and supply effects, ageing, mechanical shock,
  oscillator noise.
- Not modelled for disciplined references: satellite timing noise injected by
  the loop, correction quantisation, receiver sawtooth, holdover, loss of lock.
  Measured locked units are dominated by these at 1–100 s.
- The transmit and beside-amplifier scenarios rest on one example and on patent
  design assumptions. They are the weakest inputs and drive the largest
  outputs.
- The table columns are labelled moderate, severe and worst after the
  environments review. They are not the planner's `steady_room`,
  `indoor_hvac` and `rapid_thermal` classes; mapping one onto the other is a
  judgement made in the research notes, not here.
- The tier labels do not match the review's cell for cell. The `carried`
  (10 °C/min at the start) and `beside-pa` (9 °C/min) scenarios are labelled
  worst here, while the review files those rates under severe and reserves
  worst for 18–23 °C/min (carried, three-minute time constant) and 30 °C/min
  (a handset budget). No scenario runs at those rates. The outputs scale
  nearly in proportion to the temperature rate, so the worst column would be
  two to three times higher at the review's worst figures.
- Against the physics review's temperature bands (0.05–0.1, 0.3–0.5 and
  2–5 °C/min for moderate, severe and worst), the model's tiers work out to
  roughly 0.07, 2.2 and 5.7 °C/min at their fastest, so this model's severe
  column sits in that review's worst band. The two cannot be compared column
  for column.
- An earlier draft of this calculation used a thermal-transient coefficient of
  −2e-7 s/K, from reading a tutorial's −2e-7 s/K² as if it were in s/K. That
  value is withdrawn; the coefficient now comes from the measured figure above
  and a stated one-tenth assumption.

Better models are possible: measured temperature records as inputs, a
distributed thermal network in place of two lags, per-unit frequency–temperature
curves, and a statistical description of how often each scenario occurs. None
of those is attempted here.

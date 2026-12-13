# Temperature rates at the reference oscillator span three decades

12 December 2026. Built from three evidence reviews ([review-thermal-environments][env] in full; section 3 and the humidity, pressure and acceleration parts of section 4 of [review-quartz-thermal-physics][quartz]; the temperature-ramp content of [review-standards-and-system-drift-requirements][std]) and cross-referenced to the theoretical [thermal-slew model][model]; no new web research was done.

Temperature at a reference oscillator changes at **a few hundredths to a few tenths of a °C per minute in stationary indoor use**, at **0.3–2 °C/min for tens of minutes in vehicles and sunlit outdoor enclosures** with brief 2–5 °C/min events, and faster than **10 °C/min only where the reference is heated by its own transmitter or processor** or is carried in a thin case across a large temperature difference. The scenario table runs from 0.02 to 30 °C/min, a factor of 1500 [derived: 30 ÷ 0.02]. Support is thinnest where the rates are highest. Only two rates rest on a measurement beside an oscillator or on a board: 0.067 °C/min, the half-cycle mean of a 1 °C air-conditioning cycle logged in one PC, and 1.98 °C/min on one outdoor sensor node at first sun. Every other figure is an air measurement carried inward through an assumed thermal lag, a specification limit, or an amplitude divided by an assumed time constant. Enclosures attenuate cycles of a few minutes but pass any ramp that outlasts their time constant, so car heating, setback recovery and sun exposure reach the resonator almost at face value. Long integrations must also budget the excursion: about 1.3 °C peak to peak from HVAC cycling, 4–6 °C from a thermostat setback, 22–26 °C in a parked car within an hour. Frequency slew is roughly this temperature rate times the oscillator's temperature slope. Choosing default slew allowances from these rates is left to a later note.

## Findings in brief

1. **Three regimes** (review inference). Stationary indoor: ≤0.1 °C/min typical, ≤0.5 °C/min envelope. Vehicle and outdoor portable: 0.3–2 °C/min for tens of minutes, brief 2–5 °C/min events. Reference heated by its own transmitter or processor: set by layout; the review says it can exceed 10 °C/min, and the only support for that is a patent budget.
2. **HVAC cycling.** Thermostat air moves 1.29 °C peak to peak on average (0.44–3.72 °C) at 2.5 cycles/h, a half-cycle slope of 0.108 °C/min [review-derived]. In a case: 0.02–0.07 °C/min. Measured beside one PC oscillator: 0.067 °C/min.
3. **"1–3 °C per hour" is a net drift.** Slopes within a cycle are 2–19 °C/h [review-derived].
4. **Setback and recovery.** 4–6 °C over 0.5–2 h at a mean of at least 3–4 °C/h. About 3 % of apartments in one sample reached the default setback.
5. **Parked vehicle in sun.** Cabin air rises at 0.35–0.7 °C/min for 5–30 min, about 0.4 °C/min over 60 min, 22–26 °C in total. Overcast lowered the rise over the first five minutes from 2.7 to 1.7 °C (63 %), which the review reads as roughly halving the initial rate. Shade lowers the 60-minute temperature by 8–9 °C. Air-conditioning pull-down averages 1.2–5.1 °C/min over 4–25 min.
6. **Outdoors.** Hourly design tables give 2–4 °C/h in shade and 6–8 °C/h for sun-loaded air. The measured on-board peak is 1.98 °C/min at first sun.
7. **Self-heating has no measured temperature rate.** Handset patents assume 9 °C/min as typical and imply a 30 °C/min budget. Transmitting radios (1.3–2.5 °C/min) and loaded PCs (0.05–2 °C/min) are amplitudes divided by assumed time constants.
8. **Specification envelopes agree:** 0.33–0.5 °C/min for stationary classes (1.0 °C/min in two 2014 classes since dropped), 5 °C/min in vehicles, 10 °C/min in engine compartments. 0.5 °C/min is also a test convention. None is a measurement.
9. **Thermal filtering.** Measured time constants: 3–10 min for a bare small board or thin panel and an hour or more for a board in an insulated box, which took about 2 h to follow a 1 °C change and was not fully settled; about 19 min for a car cabin [review-derived from 30/ln 5]. No still-air or ambient-step value was found for a crystal package or a consumer enclosure; the only package figure is a self-heating settling read from one plot (apparent 22–58 s, one canned oscillator; see [note 10](10-mechanisms-how-frequency-moves.md)). A step ΔT peaks at ΔT/τ.
10. **Humidity and pressure are slow.** The one quantified effect is about 3 × 10⁻¹⁰ over about three days on a precision oscillator. Nothing was found for inexpensive oscillators. Condensation is unquantified.
11. **Weakest rows:** 3, 5, 6, 7, 10 and 15. **Best-supported severe rows:** 8 and 9.

## How to read the figures

- **Evidence classes**, as the reviews assigned them: **[P]** peer-reviewed; **[P†]** institutional or government report or conference paper with a stated method but no journal peer review; **[P-tut]** expert tutorial; **[S]** standard, regulatory text or standards-body contribution; **[M]** manufacturer document or patent; **[C]** community bench measurement with a stated method; **[A]** anecdote, forum or trade article.
- **Basis codes** for a rate: **M** measured at or next to the oscillator or on the board; **A** measured in air or an enclosure and carried inward with a lag model; **S** specification limit; **D** an amplitude divided by an assumed time constant, with no rate measurement behind it.
- **[review-derived]** is arithmetic done in a review (for the environments review, in [`thermal_env_derived.py`][script]). **[derived]** is arithmetic done here, shown in place.
- Rates are magnitudes in °C/min for one reference. 1 °C/min = 16.7 mK/s. At a slope of 1 ppm/°C, 1 °C/min = 16.7 ppb/s and 1 °C/h = 0.28 ppb/s [review-derived].
- Moderate, severe and worst case label conditions, not probabilities. The two ends of a link sit in different environments, so relative slew is the sum of two independent draws (review inference).

## Temperature rate at the oscillator by scenario

Rates in °C/min. The last column names the scenario of the **theoretical** [thermal-slew model][model] built on the row, with its input rate. Divisions in that column are [derived] from the scenario definitions in the model's [results file](../../../_appraisal/oscillator/Fable-5.2/thermal-slew/results/thermal_slew.md). The model turns stated assumptions into frequency trajectories and measures nothing.

| # | Scenario | Moderate | Severe | Worst case | Support (class, source) | Model scenario (theoretical) |
|---|---|---|---|---|---|---|
| 1 | Indoor room, cased equipment, HVAC on/off cycling; sign reverses every 7–30 min | 0.02–0.07. **A**: thermostat-air slope through a 10–30 min lag. **M** for 0.067 | 0.1–0.18. **A**, unfiltered: bare board or thin case, high cycle rate | 0.3. **A**: largest measured deadband, unfiltered | Air in 23 homes [P†] [FSEC][fsec]; one PC [C] [Martinec][martinec] | `room-hvac` (1.3 ÷ 10 = 0.13 in air); `room-hvac-bare` (3.7 ÷ 7.5 = 0.49 in air) |
| 2 | Indoor setback, recovery, demand-response drift; one direction for 0.5–2 h | 0.03–0.04 (≈2 °C/h). Source not itemised in the review; equals the ASHRAE 55 limit of 2.2 °C/h (**S**) | ≥0.07 (≥4 °C/h). **A**: lower bound on a mean rate | Not established by measurement; envelope 0.5 (**S**) | Two houses [P†] [CMHC][cmhc]; [S] [ASHRAE 55][ashrae55-wiki], [ETSI][etsi-3-2014] | `setback` (2 °C/h for 2 h) |
| 3 | Indoor local disturbance: vent airflow, space heater, sun patch, open window or door; step of 5–20 °C assumed | 0.5. **S**: 5-minute-average envelope | 1–2. **D**: 10–20 °C ÷ τ 10 min | 3–7. **D**: 10–20 °C ÷ τ 3 min | **No measurement found.** [S] [ETSI][etsi-3-2014] classes 3.1, 3.2, 3.4, 3.5 | `local-step` (10 ÷ 10 = 1.0); `local-step-worst` (20 ÷ 3 = 6.7) |
| 4 | Equipment room or data centre, inlet air | 0.08. **S**: tape limit 5 °C/h | 0.33. **S**: 5 °C in 15 min | 0.5. **S**: GR-63 30 °C/h; ETSI | Limits only, no lag applied. [S] [ASHRAE white paper][ashrae-storage] | none |
| 5 | PC, laptop, single-board computer: load, fan, power state, neighbouring heat | 0.05–0.15. **D**: 1.5–3 °C ÷ τ 20–30 min | 0.3–1. **D**: 3–5 °C ÷ τ 5–10 min | 1–2. **D**: power-up ≈11 °C (inferred from an 11 ppm shift) ÷ τ 5–10 min. Higher beside the regulator or CPU | Amplitudes measured, rates not. [P] [Murdoch][murdoch]; [C] [NTP FAQ][ntpfaq] | `pc-load-mild` (2 ÷ 25 = 0.08); `pc-load` (5 ÷ 5 = 1.0); `power-up` (11 ÷ 5 = 2.2) |
| 6 | Smartphone or handheld with a cellular power amplifier; self-heating beside the crystal | Not found | 9. Patent "typical" 0.15 K/s | 30. **D**: 0.5 °C/s implied by a 10 ppb/s, 20 ppb/°C budget | **Not measured.** [M, patent] [US 8,693,969][us8693969], [EP 2 672 291][ep2672291] | `beside-pa` (9 for 1 min) |
| 7 | Radio equipment: warm-up, transmit/receive, fan | Not established | 1.3–2.5. **D**: 25 °C rise ÷ assumed τ 10–20 min, start of sustained transmission | As row 6 if the reference sits by the amplifier or synthesiser | **No temperature-rate measurement found.** [M] [Tait][tait], one example | `tx-sustained` (25 ÷ 15 = 1.7); `tx-duty` (2 min in every 10) |
| 8 | Parked vehicle, cabin air out of direct sun; τ ≈ 19 min | 0.15–0.35. **A**: overcast, shade, later part of the hour | 0.4–0.7. **A**: clear sun, first 5–30 min; 0.43 sustained over 60 min | 1.4–3.8. **A**, proxy: older data with the sensor on a seat or near the roof, standing for an object in direct sun or on the dashboard | [P] [McLaren][mclaren], [Grundstein][grundstein], [Vanos][vanos] | `vehicle-sun` (0.5 for 45 min); `vehicle-dash` (2.5 for 10 min) |
| 9 | Vehicle air-conditioning pull-down, driving off after a hot soak, doors opened | ≈1. **A** | 2–4. **A** | 5. **S**: vehicle "gradual change" limit, device in vent airflow. 10 in an engine bay | [P†] [ORNL][ornl]; [S] [ETSI -1-5][etsi-5] | `vehicle-ac` (3 for 8 min); `vehicle-vent` (5 for 5 min) |
| 10 | Vehicle winter start with heater; trunk; under seat | Not found | Not found | 5. **S**: class limit | [S] [ETSI -1-5][etsi-5] only | none |
| 11 | Outdoors, shaded, diurnal only | 0.03–0.05 (2–3 °C/h). **S**: hourly tables | 0.07 (4 °C/h). **S** | See row 14 | [S] [MIL-STD-810H 501.7][mil501] | `outdoor-shade` (3 °C/h for 3 h) |
| 12 | Outdoors, small enclosure in steady sun | 0.10 (6 °C/h). **S**: hourly tables | 0.13 (8 °C/h). **S** | See row 13 | [S] [MIL-STD-810H 501.7][mil501] | none |
| 13 | Outdoors: sun, cloud and shade transitions, first sun | 0.5. **S**: 5-minute-average envelope | 1.0. **S**: heat-trap and sheltered classes, 2014 edition only | 2.0. **M**: on board, one node. ≈2.5. **D**: 25 K ÷ 10 min | [P] [TempLab][templab], [Barry][barry]; [S] [ETSI -1-3][etsi-3-2014], [-1-4][etsi-4] | `sun-cloud` (15 °C swing every 10 min, τ 10 min) |
| 14 | Outdoors, extreme weather front; rain on a hot enclosure | 1.2–1.4. **A**: air over 20–27 min | 2.7. **D**: 27 °C ÷ τ 10 min | 9. **D**: 27 °C ÷ τ 3 min | One record event [S, government record] [NWS][nws-chinook]. Rain **not measured** | none |
| 15 | Portable equipment carried between environments 20–70 °C apart | 2. **D**: 20 °C ÷ τ 10 min | 3–10. **D**: 30 °C ÷ τ 10 to 3 min. 5.5–7 for 55–70 °C ÷ τ 10 min | 18–23. **D**: 55–70 °C ÷ τ 3 min | Step sizes [S] [ETSI -1-7][etsi-7]; rates derived | `carried` (30 ÷ 3 = 10) |

- **Weakest rows.** Rows 3, 5, 6, 7, 10 and 15 rest on assumed time constants or patent assumptions. The review calls them the least defensible and the most in need of a bench measurement. The model README says its transmit and beside-amplifier scenarios are its weakest inputs and drive its largest outputs.
- **Best-supported severe rows.** Rows 8 and 9: four independent vehicle studies with stated sensors and sampling.
- Row 1 reverses every 7–30 min; row 2 runs one way for an hour or more. After a step (rows 3, 9, 14, 15) the rate decays as exp(−t/τ); the figure is the initial peak. Row 14 is a record event in every cell.
- The lower end of row 1's moderate cell is not itemised in the review. Both 0.108 × 0.197 = 0.021 (average slope, τ 30 min) and 0.037 × 0.54 = 0.020 (smallest deadband, τ 10 min) reproduce it [derived, with the review's lag factors].

### Measurements behind the table

| Source | Figure | Window | Where measured | Sample | Class |
|---|---|---|---|---|---|
| [FSEC-RR-24-91][fsec] | Deadband 0.8–6.7 °F (0.44–3.72 °C), average 2.33 °F (1.29 °C). Cycle rate at 50 % runtime: mean 2.5/h, range 0.15–4.07. Half-cycle slope 0.108 °C/min average, 0.037–0.31 across deadbands, 0.176 at 4.07 cycles/h [review-derived] | One cycle; half cycle 7.4–12 min | Air beside the wall thermostat, logged at each switch | 30 tests in 23 Central Florida homes, summer 1990, cooling | [P†] |
| [Martinec][martinec] | 1 °C peak to peak every 30 min, warming faster than cooling; half-cycle mean 0.067 °C/min [review-derived] | 15 min | Sensor "near the oscillator" inside a PC case | One computer, one air-conditioned room | [C] |
| [CMHC 05-100][cmhc] | Winter recoveries from 18 °C or 16 °C to 22 °C all took under 2 h, most under 1 h. Mean ≥4 °C/h for 18 → 22 °C in under 1 h and ≥3 °C/h for 16 → 22 °C in under 2 h [review-derived lower bounds]. Summer set-forward recovery up to 7 h | 0.5–2 h | House air; sampling interval not stated | Two twin houses, Ottawa, winter 2003 | [P†] |
| [Murdoch 2006][murdoch] | 1–1.5 °C (≈70 % CPU, 2 h on, 2 h off); 5 °C (CPUBurn); 3 °C from a neighbouring machine's load; 3 °C from an external heat source | Amplitude only | Sensor position not stated | Individual machines | [P] |
| [McLaren 2005][mclaren] | Mean 3.2 °F per 5 min (0.36 °C/min); 41 °F in 60 min (22.8 °C); first 20 min 6.25 °F per 5 min closed (0.69 °C/min), 5.5 °F with windows cracked (0.61); 80 % of the rise within 30 min | Read every 5 min for 60 min | Shaded sensor, rear passenger area, 15 in above the seat | One sedan, 16 cloud-free days, California | [P] |
| [Grundstein 2010][grundstein] | Clear days, average (maximum): 2.7 (3.6) °C in 5 min, 12.6 (15.6) in 30, 21.5 (25.8) in 60; as rates 0.54 (0.72), 0.42 (0.52), 0.36 (0.43) °C/min [review-derived]. Overcast: 1.7 °C in 5 min, 8.9 in 60. Older studies in its Table 1: 7 and 19 °C in 5 min (1.4 and 3.8 °C/min), sensor on a seat or near the roof | Logged every 5 min | Sensor 15 cm below the ceiling, out of direct sun | One sedan, Georgia; 14 clear and 2 overcast days. Older originals not opened | [P] |
| [Vanos 2018][vanos] | 0.30–0.42 °C/min in sun. After 60 min about 47 °C in sun and 38–40 °C under a canopy; dashboard 68.9 against 47.8 °C. Shade heating rates not reported | 1-minute logging, 60-minute cycles | Cabin air loggers, placement not specified | Three matched vehicle pairs, three days, Arizona | [P, recent] |
| [ORNL/TM-2016/275][ornl] | Pull-down means 1.2, 2.3, 3.9 and 5.1 °C/min [review-derived]; back seat from 128–134 °F to 85 °F in 8–12 min (2.1–3.2 °C/min) | 230–1500 s | Thermocouples at several cabin locations and the centre vent | Hot-soaked cars, Tennessee, July | [P†] |
| [TempLab][templab] | Up to 1.98 °C/min at first sun; packaged nodes reach 70 °C | Logging interval not stated | On-board sensor of a packaged node | One node of a 16-node outdoor deployment | [P] |
| [Barry 2020][barry] | Module time constant "of the order of 10 min"; steady-state model off by up to 25 K under patchy cloud; ≈2.5 K/min initial [review-derived: 25 ÷ 10] | 1-minute averages | Back of a photovoltaic module | Three systems, Germany | [P, recent] |
| [NWS Rapid City][nws-chinook] | 13.6 °C/min for 2 min; 1.19 °C/min for 27 min; 1.36 °C/min for 20 min [review-derived] | As stated | Outdoor air | One chinook event, two towns, 1943 | [S, government record] |

## Practical reading in three regimes

### Stationary indoor (rows 1–5)

Thermostat cycling is the common disturbance and the best-measured indoor row. The average air slope through a 10-minute lag is 0.058 °C/min [review-derived: 0.108 × 0.54], against 0.067 °C/min measured beside a PC oscillator. The two come from unrelated sites, and this is the only comparison of the lag model with a measurement in the inputs. Over 10 s to a few minutes the sawtooth looks like a steady slew of either sign. Over more than one cycle it averages out in frequency but not in phase (review inference). Comfort-chamber studies imposed ramps of 0.18–0.5 °C/min and drifts of 0.5–4 °C/h; those are protocols, not rooms ([P, conference review], [Newsham 2006][newsham]).

Local disturbances take indoor equipment out of this band, and none has a measured rate. Vent airflow, a space heater, a sun patch and an opened window or door rest on a specification envelope and assumed steps. Neighbouring electronics and cooling airflow have amplitude data only. A neighbouring machine's load changed a rack-mount PC by 3 °C ([Murdoch 2006][murdoch]). Airflow switched between 0 and 1 m/s every 10 minutes moved one ovenised oscillator by about 1 ppb per half-cycle, which the vendor equates to about 2 °C ([M], one unit, [Rakon][rakon-air]). Forced air also changes the time constants ([P] working-group report, [IEEE SCC27 WG3][scc27]).

### Vehicle and outdoor portable (rows 8–15)

These ramps outlast a small enclosure's time constant and apply to the resonator almost at face value (review inference). Parking location sets the size: 22–26 °C in an hour in clear sun, 8.9 °C on two overcast days, and 8–9 °C less cabin air under a canopy. Cracked windows and pre-cooling changed little; the cabin returned to ambient within 5 minutes of the air conditioning stopping ([McLaren 2005][mclaren]). Deliberate shade is the most effective field measure found. Outdoors it removes the 20–30 °C solar excess and the cloud-edge transients with it (review inference).

Switching on the air conditioning or opening the doors of a hot car is the fastest routine event found outside handset self-heating. The older 1.4–3.8 °C/min heating figures are poor measurements of cabin air. The review keeps them only as a proxy for an object in direct sun on a seat or dashboard.

### Reference heated by its own transmitter or processor (rows 5–7)

The enclosure sets only the slow background. The rate depends on how close the resonator sits to the heat source. The one figure above 10 °C/min is a budget implied by a patent. See [self-heating](#self-heating-that-bypasses-the-enclosure).

## Amplitude, duration and recurrence

| Event | How far | How long | How often | Class, source |
|---|---|---|---|---|
| HVAC cycle | 1.29 °C peak to peak average, 0.44–3.72 °C, air at the thermostat; 1 °C beside one PC oscillator | Half cycle 7–30 min, zero mean | Mean 2.5 cycles/h (0.15–4.07); earlier field studies 1–3/h. Rule of thumb 6/h for furnaces, 3/h for heat pumps ([M, patent] [US 4,901,918][us4901918]). One oversized furnace: 47 starts/day ([A] [ACHR News][achr]) | [P†] [FSEC][fsec]; [C] [Martinec][martinec] |
| Mean shift with cooling load | 2.1 °F per unit runtime fraction, 1.2 °C [derived: 2.1 × 5/9] | Hours | Daily | [P†] [FSEC][fsec] |
| Setback and recovery | 4–6 °C | Under 1 h to 2 h; summer set-forward up to 7 h | 1 of 31 and 1 of 32 apartments reached the 62 °F default | [P†] [CMHC][cmhc], [Fraunhofer CSE][fraunhofer] |
| Room over a heating-season day | Living-room standard deviation 4.7 °F, 2.6 °C [derived: 4.7 × 5/9]. A single-board computer's processor sensor spanned 11.3 °C with heating off overnight | Day | Daily | [P†] [NREL, 60 homes][nrel60] (rates not tabulated); [C] [NTPsec][ntpsec-heat] |
| Power-up | ≈11 °C, inferred from an ≈11 ppm shift at "about 1 ppm per °C"; no temperature measured. An oscillator inside a warming instrument moves by parts in 10⁷ or more for up to 3 h | Minutes to hours | Each cold start | [C] [NTP FAQ][ntpfaq]; [M] [HP AN 200-2][hp200-2] |
| Transmission | Internal air about 25 °C above ambient (+60 °C outside, "eg: +85 degC" inside). One fan threshold at 70 °C in a 25 °C room, 45 °C above ambient [derived: 70 − 25], sensor position unknown | Not reported | Each transmission | [M] [Tait][tait]; [A] [FlexRadio thread][flex] |
| Parked vehicle, clear sun | 22.8 and 21.5 °C mean (25.8 maximum) in 60 min. Cabin 43–62 °C by 1300. Design soak: cabin air above 82 °C, surfaces above 121 °C | About 1 h, τ ≈ 19 min | Each time parked | [P] [McLaren][mclaren], [Grundstein][grundstein]; [P†] [NREL][nrel-soak] |
| Parked vehicle, overcast or shade | 8.9 °C in 60 min overcast. Shade: 8–9 °C lower air, 21 °C lower dashboard at 60 min | 1 h | — | [P] [Grundstein][grundstein], [Vanos][vanos] |
| Air-conditioning pull-down | 20–32 °C | 4–25 min | Each drive-off after a hot soak | [P†] [ORNL][ornl] |
| Outdoor day | 13–17 °C ambient; 33–38 °C for solar-loaded air [derived: 63 − 30 and 71 − 33]. Packaged node to 70 °C; 45 °C to 0 °C within one winter day; up to 85 °C across a year | 24 h | Daily | [S] [MIL-STD-810H 501.7][mil501]; [P] [TempLab][templab], [Boano 2018][boano2018] |
| Sun and cloud | Up to 25 K from steady state | Minutes, τ ≈ 10 min | Not quantified | [P] [Barry 2020][barry] |
| Carried between environments | 20, 30, 55 or 70 °C | Step, then decay | Per transfer | [S] [ETSI -1-7][etsi-7] |

No input gives how often any scenario occurs beyond the cycle rates and the setback sample. The model README attempts no such description either.

## Thermal filtering by enclosures and packages

A lag attenuates cycles shorter than a few time constants and only delays a sustained ramp. The rules are [review-derived] for a single-pole lag τ between the surrounding air and the part.

- **Cycles.** For a 12-minute half-period (the average thermostat cycle), τ of 3 min passes 96 % of the slope and 52 % of the amplitude; 10 min passes 54 % and 10 %; 30 min passes 20 % and 1.3 %; 60 min passes 10 % and 0.3 %. For a 2.5-minute half-period (cloud edges, fan cycling), τ of 10 min passes 12 % of the slope.
- **Sustained ramps.** After a ramp has lasted D, the inside follows at 1 − exp(−D/τ) of the outside rate: for τ of 10 min, 78 % after 15 min and 95 % after 30 min. Only an hour-scale thermal mass helps: τ of 180 min passes 28 % after an hour.
- **Steps.** The peak inside rate is ΔT/τ: 1 °C/min for 10 °C at τ of 10 min, 10 °C/min for 30 °C at τ of 3 min. The quartz review's theoretical table extends this to short lags: a 10 K step gives 60, 20, 5, 1 and 0.33 °C/min for τ of 10, 30, 120, 600 and 1800 s.

| Object | Time constant or settling | Basis | Class, source |
|---|---|---|---|
| Bare sensor node cooling in room air | Effective τ of 3.9, 8.6 and about 10 min over successive segments [review-derived]; not single-exponential | Measured, one rig | [P] [TempLab][templab] |
| Motes in a heated chamber | 10–15 min to come within 0.5 °C of a new temperature | Measured | [P†, preprint] [HotBox][hotbox] |
| Photovoltaic module | Of the order of 10 min | Fitted, three systems | [P] [Barry 2020][barry] |
| Car cabin air | ≈19 min [review-derived: 30 ÷ ln 5] | From 80 % of the rise in 30 min | [P] [McLaren 2005][mclaren] |
| Single-board computer in a sealed, foam-insulated box | About 2 h to follow a 1 °C change of box air, and not settled then | Measured, one board | [C] [NTPsec][ntpsec-zero] |
| Crystal inside one compensated-oscillator design | About 25 s from the on-die sensor to the crystal's frequency | One patent example | [M, patent] [US 10,404,209][us10404209] |
| Handset heat source to crystal | "Tens of seconds or longer" | Design goal | [M, patent] [US 8,693,969][us8693969] |
| Oscillator warm-up | Miniature ovenised oscillator 3 min to ±20 ppb; classic oven oscillator 20 min to 5 × 10⁻⁹; oscillator inside a warming instrument up to 3 h | Datasheet and note | [M] [OX-502][ox502], [HP AN 200-2][hp200-2] |
| Laptop processor sensor to clock offset | Fitted lags of 45 s to 600 s depending on the fit (best single lag 240 s over three hours), including board lag | This project's own one-laptop [run](../../../_appraisal/oscillator/Fable-5.2/host-clock-pair/README.md); not in the reviews | — |

**What is not known.** No input gives a measured still-air time constant for an HC-49/U, HC-49/S, 3225 or 2016 crystal, a canned oscillator or a compensated-oscillator module. None gives a measured step response of a laptop, a transceiver case, a plastic project box or a crystal can on a board. The quartz review calls this its main quantitative gap. The time constants behind rows 3, 5, 7, 14 and 15 are therefore assumptions bracketed by the first five rows above. The quartz review's own expectation, labelled unsourced, is tens of seconds to a few minutes for a small can in still air and seconds to tens of seconds for a soldered part following board copper. The theoretical model runs resonator lags of 15, 60 and 180 s as assumptions.

The review's practical reading: a closed case turns HVAC cycling into a few hundredths of a °C per minute and does little against car heating, setback ramps or the unit's own duty cycle. Reported measures are an enclosure "sufficient to keep air currents away", insulation and a heat sink on the crystal ([M/C], no temperatures, [QRP Labs][qrp]), and a sealed foam box that held air to a standard deviation of 0.18 °C and frequency to 4.2 ppb ([C], one board, [NTPsec][ntpsec-more]).

## Self-heating that bypasses the enclosure

Heat generated next to the crystal is not filtered by the case. The inputs name the power amplifier and synthesiser chip of a small transmitter, the processor of a single-board computer, and a handset's power amplifier, power-management chip, display driver and charging current. The relevant time constant is tens of seconds to a few minutes (review inference).

| Evidence | Kind | Class, source |
|---|---|---|
| Crystal temperature drift of 0.15 K/s "using figures for a typical communications device", 9 K/min [review-derived] | Design assumption, not measured | [M, patent] [US 8,693,969][us8693969] |
| "Stipulated exemplary" 20 ppb/°C and at most 10 ppb/s, implying 0.5 °C/s, 30 °C/min [review-derived: 10 ÷ 20] | Budget | [M, patent] [EP 2 672 291][ep2672291] |
| Reference assumed not to drift faster than about 5 ppb/s; ±30 ppb/s as an extreme stimulus. No dT/dt given | Frequency assumptions | [M, patent] [US 7,012,563][us7012563] |
| Box air held to a standard deviation of 0.18 °C while the processor sensor showed 0.79 °C and spikes to 70.4 °C | Measured, one board; the crystal is on the other side of the board from the sensor | [C] [NTPsec][ntpsec-more] |
| Processor reaches thermal throttle in 65–177 s under full load; an earlier board reaches 60 °C in 19 s. No idle temperature, so no rate | Die and package, not crystal | [M] [Raspberry Pi][rpi] |
| 4 Hz at 28 MHz within a 110.5 s transmission: 1.29 ppb/s mean [review-derived] | Frequency only | [M/C] [QRP Labs AN001][qrp] |
| 3–4 Hz at 50 MHz over 47 s once the fan starts at 70 °C: 1.7 ppb/s mean [review-derived] | Frequency only, one user | [A] [FlexRadio thread][flex] |
| 14 ppm in 30 min while a frozen receiver dongle warms: 7.8 ppb/s mean [review-derived] | Frequency only, one unit | [C] [rtl-sdr.com][rtlsdr] |

The handset figures are two orders of magnitude above room effects, and handset designers specify frequency slew (5–30 ppb/s), not temperature rate. A transmit duty cycle of 15–120 s against internal time constants of several minutes gives a small sawtooth on a slow rise toward a duty-averaged temperature, and a thermostatic fan adds an opposite-sign step at each switch (review inferences; the fan evidence is one anecdote). A computer's system-clock crystal and audio-codec crystal sit in different places and respond differently ([Murdoch 2006][murdoch]), so their slews are not common-mode.

## Specification limits and test ramps as anchors

None of these is a measurement of an environment.

| Limit or test ramp | °C/min | Window and location | Class, source |
|---|---|---|---|
| ASHRAE 55: at most 1.1 °C within 15 min and 2.2 °C within 1 h | 0.073; 0.037 [review-derived] | Occupied-zone operative temperature; a peak-to-peak change over elapsed time, sampled every 5 min or less | [S, via secondary summary] [Wikipedia][ashrae55-wiki]; [S] [addenda][ashrae55-add] |
| ASHRAE TC 9.9 classes A1–A4: at most 5 °C in any 15 min and 20 °C in 1 h; tape 5 °C in 1 h | 0.33; 0.083 [review-derived] | Air inlet of IT equipment; "not a rate of change" | [S] [white paper][ashrae-storage]; [M] [Dell][dell] |
| Telcordia GR-63, 30 °C/h operating; GR-487 cabinet internal air at most 30 °C/h | 0.5 | Aisle air; cabinet air | [S, quoted by ASHRAE] [white paper][ashrae-storage]; [M, citing GR-487] [Nokia][nokia] |
| ETSI stationary classes, indoor and outdoor: 0.5 °C/min. The 2014 heat-trap and sheltered classes: 1.0 °C/min | 0.5; 1.0 | Air, averaged over 5 min. Indoor classes cover draughts, open windows, solar and heat radiation | [S] [V2.4.1][etsi-3-2014], [V3.1.1][etsi-3-2026], [-1-4][etsi-4] |
| ETSI ground vehicle "gradual change"; portable classes give transfer pairs and no rate | 5; 10 in engine compartments | Air to air | [S] [-1-5][etsi-5], [-1-7][etsi-7] |
| ITU-T G.8273: example excursion of 20 °C at 0.5 °C/min, "if these are the applicable environmental conditions" | 0.5 for 40 min [derived: 20 ÷ 0.5] | Informative example; the only ramp in any ITU-T text opened | [S, assumption] [G.8273][g8273] |
| Oscillator datasheets specify slope at a 0.5 °C/min ramp; a vendor scenario uses 0.5 °C/min for 12 min; another calls still air below 30 °C/h benign | 0.5 | Test convention | [M] [SiT5357][sit5357], [SiT5155][sit5155], [TN10028][tn10028], [Micro Crystal][microcrystal] |
| IEC/IEEE 60802 contributions: −40 to +85 °C at 25 °C/min with five-minute soaks; later a 125 s quarter-sinusoid, up to 1.57 °C/s. One crystal's slope measured at 5 °C/min with a thermistor in its package | 25; 94 [review-derived]; 5 | Simulation stress profiles; chamber | [S] [Woods][woods], [Garner][garner-dec2020], [McCall][mccall-jul], [McCormick][mccormick] |
| MIL-STD-810H: chamber ramp at most 3 °C/min "to prevent thermal shock"; "sudden" is more than 10 °C within one minute. IEC 60068-2-14 controlled rate "typically 1 K/min to 15 K/min" | 3; above 10; 1–15 | Chamber air | [S] [501.7][mil501], [503.7][mil503]; [M] [Intertek][intertek] |
| Accelerated screens | 20–45 and above | Chamber | [P†, university web page] [CALCE][calce] |
| GPS-disciplined clocks stepped by ±20 °C between +5 and +45 °C, each step held for hours | Steps | Chamber, three units; the authors judge 40 °C variations in short periods "very unlikely" in use | [P] [Novick 2023][novick] |

The environments review orders these: at or below 0.5 °C/min is the stationary design envelope; 0.5–3 °C/min is "gradual" and overlaps measured car and sun events; 3–10 °C/min is harsh but real for vehicles and direct transfers; above 10 °C/min is shock by definition; above about 15 °C/min is accelerated stress and no bound for receivers. The standards review adds that 0.5 °C/min is a test convention, "not a claim about real environments", and that no opened standard supplies a temperature measured at the crystal.

## Humidity, pressure and other non-thermal effects

**Rates in the environment.** Indoor humidity moves about 3 % RH per air-conditioning half cycle at the thermostat, and 7.3 % RH at the one site with a continuously running fan: 0.26 and 0.61 % RH/min [review-derived] ([P†], [FSEC][fsec]). Hot-climate design tables move by at most 7 and 11 % RH per hour [review-derived] ([S], [MIL-STD-810H 501.7][mil501]). The tape-equipment limit is 5 % RH per hour ([S], [ASHRAE white paper][ashrae-storage]). "Pressure falling rapidly" means a fall of 0.06 inHg/h or more, about 2.0 hPa/h [review-derived] ([S, government glossary], [NWS][nws-gloss]); ETSI portable classes call the pressure rate "negligible". ETSI excludes condensation only in classes 3.1, 3.6 and 3.10 and expects it in the other stationary classes and in all outdoor and portable classes; vehicle classes combine 95 % RH with rapid temperature change ([S], [ETSI V3.1.1][etsi-3-2026], [-1-5][etsi-5], [-1-7][etsi-7]). A calculated, unmeasured household figure: 1.4–1.8 pints of water raise an 800 sq ft apartment from 50 % to 70 % RH ([A], [Green Building Advisor][gba]).

**Effect on oscillators.**

- One high-performance oscillator moved by about 3 × 10⁻¹⁰ over about three days after humidity went from about 20 % to 100 % RH, and was still moving ([P], one unit, read from a figure, [Walls, NIST publication 906][walls906]). That is a mean of about 10⁻¹⁵ per second [review-derived]. The review warns against transferring it to an open oscillator on an ordinary board.
- Humidity and pressure "change the ratio between convection and conduction cooling" and so the internal temperature gradients, which makes part of their effect thermal. Humidity also changes capacitor and circuit-board dielectric properties ([P], [Walls][walls906]; [P-tut], [Vig tutorial][vig]).
- In unsealed oscillators the temperature coefficient depends strongly on humidity, condensation after temperature cycling causes drastic and long-lasting changes, and humidity time constants are very long. Sealed units show very small pressure effects ([P] working-group report, [IEEE SCC27 WG3][scc27]).
- Stabilising pressure and humidity improved one conventional oscillator's medium-term stability by up to a factor of 2 ([P], one unit of each type, [Walls 1988][walls1988]).
- For an inexpensive open oscillator the route is stray capacitance through a pullability of 10–45 ppm/pF: 0.01 pF gives 0.1–0.45 ppm [review-derived]. No input measures how fast that happens. A conformal coating is recommended in humid environments ([M], [ST AN2867][an2867]).
- Condensation coincides with the fastest temperature events: cold equipment brought into warm humid air, vehicle air conditioning, dawn outdoors. Its effect adds to the worst-case rows and is unquantified (review inference).

**Acceleration and orientation.** Typical sensitivity is 1–2 × 10⁻⁹ per g ([P], [Filler 1988][filler], DOI 10.1109/58.20450; [M], [HP AN 200-2][hp200-2]). Tilting or picking up a portable radio therefore shifts frequency by about 1–2 ppb per g of change at once. In one precision unit each orientation step was followed by a slow drift attributed to changed internal temperature gradients ([P], [Walls][walls906]). Vibration modulates frequency and averages out over an integration: phase noise, not slew (quartz review inference). Shock gives a transient at the 10⁻⁸ scale and can leave a permanent offset ([P-tut], [Vig tutorial][vig]).

## What recent work (2018–2026) changes

Recent sources sharpen time resolution and wording more than they add rates.

- **Shade is quantified.** Matched vehicles: 8–9 °C lower cabin air and about 21 °C lower dashboard at 60 minutes ([Vanos 2018][vanos]).
- **Steady-state outdoor models understate minute-scale change**, by up to 25 K at 1-minute resolution ([Barry 2020][barry]). A 2026 abstract adds that sensor type changes the apparent sub-minute response ([P, abstract only], [Jiang and Madsen 2026][jiang]).
- **The ETSI stationary table changed.** The May 2026 edition lists 0.5 °C/min for all its classes, drops the 1.0 °C/min classes, uses 700 W/m² solar radiation throughout and declares old and new classes "not comparable" ([ETSI V3.1.1][etsi-3-2026]).
- **The ASHRAE "20 °C/h" is a change within a window.** Vendors now print "not instantaneous rates" ([Dell][dell]).
- **Handset practice moved toward measurement.** A 2020-priority patent treats the instantaneous temperature rate and the thermistor-to-crystal gap as the quantity to measure, where 2004–2012 patents assumed drift budgets ([US 11,520,369][us11520369], no numbers).
- **Standards work settled on two test ramps:** 0.5 °C/min (ITU-T, 2018) and 25–94 °C/min (60802 contributions, 2020–2023). Neither is tied to a measured environment.

The review draws two rules. A bound from hourly tables or steady-state models needs multiplying by a factor of several before use at 10 s to 10 min. The highest historical vehicle figures do not describe cabin air.

## Where sources disagree

1. **"1–3 °C per hour" against measured cycling.** It agrees with ASHRAE 55 as a net drift (2.2 °C/h). As a slope it is contradicted by 2–19 °C/h half-cycle slopes [review-derived] and by 1 °C per 15 min beside a PC oscillator.
2. **Cycle rate.** Measured mean 2.5 cycles/h, against 3.125 in the SEER procedure and 6 in the furnace rule of thumb. The measurement is cooling-mode in a hot-humid climate; no heating-mode field data were found.
3. **Vehicle heating.** Early studies report 7 and 19 °C in 5 minutes. Shielded-sensor studies report, per 5 minutes, a mean of 1.8 °C (McLaren) and at most 3.6 °C (Grundstein), and 0.30–0.42 °C/min (Vanos). Grundstein et al. attribute the gap to sun on the sensor or the seat location. Hourly totals agree at 22–27 °C.
4. **ETSI envelope against a board measurement.** The outdoor 0.5 °C/min is a factor of four below the 1.98 °C/min measured on a node. The review reads it as moderate-to-severe for a small enclosure.
5. **Test ramps against use.** 0.5 °C/min equals the stationary envelope and lies below measured vehicle and sun events. 25–94 °C/min exceeds every use figure except the 30 °C/min handset budget.
6. **Handset patents.** One states 0.15 K/s as typical, another's budget implies 0.5 °C/s, and drift assumptions run 5, 10 and 30 ppb/s. None is a measurement.
7. **Time constants.** The environments review uses measured board and panel values of 3–10 min and takes 3 min as its fastest case. The quartz review expects tens of seconds for a bare crystal in moving air, two patents give 25 s and "tens of seconds", and the model README reports a 45–60 s fit on one laptop. These are not all the same lag. A step peaks at ΔT/τ, so the worst-case cells of rows 3, 14 and 15 are not upper bounds for a bare board in moving air: the quartz review's table gives 20 °C/min for a 10 K step at τ of 30 s. Row 5 assumes 5–30 min; if the 45–60 s lag governs, row 5 is low.
8. **Review tiers against model tiers.** The model's `room-hvac-bare` drives 0.49 °C/min in air [derived: 3.7 ÷ 7.5], above the review's row 1 worst case of 0.3: it pairs the largest deadband with a 15-minute period, where the review pairs it with the average cycle rate. The model labels `carried` (10 °C/min [derived: 30 ÷ 3]) and `beside-pa` (9 °C/min) "worst" where the review files the same figures under "severe", and runs no case at the review's 18–23 or 30 °C/min.
9. **One humidity figure, two readings.** The environments review reads Walls's Fig. 13 as about −3.3 × 10⁻¹⁰ over roughly three days, 1 s stability about 2 × 10⁻¹³, an ovenised laboratory oscillator. The quartz review reads about 35 × 10⁻¹¹ over roughly two and a half days, 3 × 10⁻¹³, an unsealed oscillator.
10. **Sign.** One machine's clock skew moved opposite to expectation under heating ([Murdoch 2006][murdoch]).
11. **Inconsistencies inside sources**, noted by the reviews. McLaren 2005 swaps the closed and cracked-window rates between abstract and results. Vanos 2018 gives 47.6 and 39.5 °C in the abstract, 46.7 and 38.3 °C in the results. The rtl-sdr.com test describes 30 minutes of operation and captions 15-minute recordings. The Walls paper prints a gas-pressure sensitivity inconsistent with itself by about five orders of magnitude; the quartz review does not use it.
12. **Unverified, seen only as search snippets.** That ASHRAE 55's cycle and ramp limits are overly conservative (Zhang and de Dear, DOI 10.1111/ina.12296, not accessed). That an ASHRAE erratum once set the tape limit at 2 °C/h, against 5 °C/h in the 2011 text.

13. **Smaller inconsistencies inside the environments review**, found while this note was written and left as the review has them.
    - Row 2's moderate cell (0.03–0.04 °C/min, about 2 °C/h) is marked as air-measured, but no opened measurement gives 2 °C/h: the two houses give lower bounds of 3–4 °C/h or more, and the nearest source is the ASHRAE 55 limit of 2.2 °C/h. The model's `setback` scenario inherits the figure.
    - Row 12's driver text says "solar-loaded air 30–41 °C range", but the MIL-STD-810H induced cycles it cites run 30–63 °C and 33–71 °C, ranges of 33 and 38 °C.
    - The review's takeaway puts every stationary class at 0.33–0.5 °C/min, yet its own ETSI table lists 1.0 °C/min for the 2014 classes 3.4 and 3.5, which also feed row 13's severe cell.
    - One inference says rates above 10 °C/min were not found in use measurements "apart from handset self-heating"; the review's own row 6 says the handset figures are patent assumptions, not measurements.
    - The power-up amplitude is "about 10 °C" in one takeaway and "≈11 °C" in the table. Either way it is inferred from an 11 ppm shift at a rule-of-thumb 1 ppm/°C, with no temperature measured.
    - Row 14 labels a 1943 record weather event "moderate". Vehicle hourly totals appear as 22–26 °C in one place and 22–27 °C in another. Row 7 uses only the 25 °C internal rise from one manufacturer; the fan threshold of another radio (70 °C in a 25 °C room) implies 45 °C at an unknown sensor. The author list of the HotBox preprint was not captured.
    - The model's `room-hvac` scenario uses a 20-minute period against the review's measured mean of 2.5 cycles per hour (24 minutes).

## What was not found

- **Temperature rate at a clock crystal** in a PC, a laptop (lap or desk), a smartphone or an amateur transceiver. The review calls this its largest hole.
- **Internal temperature against time** for an HF transceiver, handheld, CB radio or small receiver during warm-up, transmission or fan cycling.
- **Indoor local disturbances:** supply-air temperature or an object in a vent's airflow, space heaters, sun through a window, opened windows and doors. Also heating-mode cycling in the field, and the cooling rate of an unheated room at night.
- **Equipment rooms:** measured traces with rates, and cooling-failure transients.
- **Vehicles:** winter start with heater, door opening as a time series, trunk or under-seat locations, surface heating as a time series, heating rates in shade.
- **Outdoors:** sub-minute enclosure rates under sun and cloud beyond one peak figure; wind gusts, rain onset, thunderstorm outflow.
- **Time constants:** any still-air or ambient-step value for a crystal package, canned oscillator or consumer enclosure (one self-heating settling, apparent 22–58 s, was read from a plot of one unit); insulation retrofits beyond one hobby data point.
- **Humidity and pressure:** coefficients for ordinary crystal, compensated or MEMS oscillators; minute-sampled indoor humidity; the frequency effect of condensation; pressure change in vehicles.
- **Standards:** an ITU-T ramp other than the one example; a temperature measured at the crystal in use; a 2018–2026 peer-reviewed campaign of crystal drift under realistic indoor cycling.
- **Opened sources that gave no rate:** the [Meinberg note][meinberg] and [SiTime blog][sitime-blog]; [Zander and Murdoch 2008][zander] (a daily pattern, no °C); [satsignal.eu][satsignal] (no temperatures); Castillo-Secilla et al. 2013 (DOI 10.3390/s130810981; steps applied "quickly"); [Dadour et al. 2011][dadour] (abstract only: cabin more than 20 °C above ambient).
- **Occurrence statistics** for any scenario.

## Limits of this note

- **The web-search allowance ran out during the underlying review**, about two-thirds of the way through. After that only direct fetches of already-identified documents were possible. Smartphone internals, laptops, supply-air temperature, winter vehicle start, rain and wind, and recent building-science work are thinner than intended. Sources attempted but not reached, and sources identified but never attempted, are in the "Not accessed" list under Gaps at the end of the "Synthesis" section of [review-thermal-environments][env]. The other two reviews hit the same limit; their lists are at the end of their last sections.
- This note opened no source. It relies on the reviews' readings, including values read from figures, and it read the review's arithmetic from its [script output][scriptout] without re-running it.
- Paywalled standards (GR-63-CORE, GR-487, IEC 60721-3-x, ISO 16750-4, full ASHRAE 55) were not opened by the review. Their numbers come through third-party documents.
- Almost no source measures temperature at the resonator.
- Samples are narrow: cooling-mode homes in one hot-humid region in 1990, single sedans in US summers, one PC, one sensor node, one board in a box.
- The [thermal-slew model][model] is theoretical. Its tier labels follow the review, with the exceptions above, and its README states that they are not the planner's classes.

## Sources

Links and DOIs are copied from the reviews.

**Peer-reviewed [P]**

- [McLaren, Null and Quinn 2005, Pediatrics][mclaren], DOI 10.1542/peds.2004-2368
- [Grundstein, Dowd and Meentemeyer 2010, BAMS][grundstein], DOI 10.1175/2010BAMS2912.1
- [Vanos et al. 2018, Temperature][vanos], DOI 10.1080/23328940.2018.1468205
- [Dadour et al. 2011, Forensic Science International][dadour], DOI 10.1016/j.forsciint.2010.10.009 (abstract only)
- [Boano et al. 2014, TempLab][templab], DOI 10.1109/IPSN.2014.6846744
- [Boano, Cattani and Römer 2018][boano2018], DOI 10.5220/0006605600390050
- [Barry et al. 2020, Adv. Sci. Res.][barry], DOI 10.5194/asr-17-165-2020
- [Jiang and Madsen 2026][jiang] (abstract only)
- [Murdoch 2006, ACM CCS][murdoch], DOI 10.1145/1180405.1180410
- [Zander and Murdoch 2008][zander]
- [Newsham et al. 2006, ACEEE][newsham] (conference review)
- [Walls 1988, NIST publication 819][walls1988]; [Walls, NIST publication 906][walls906]
- [IEEE SCC27 WG3 1992][scc27] (working-group report)
- [Filler 1988, IEEE Trans. UFFC][filler], DOI 10.1109/58.20450 (HTML copy)
- [Novick, Clark and Matsakis 2023][novick], DOI 10.1109/EFTF/IFCS57587.2023.10272190

**Institutional reports, preprints and tutorials [P†], [P-tut]**

- [FSEC-RR-24-91][fsec]; [CMHC Research Highlight 05-100][cmhc]; [Fraunhofer CSE 2012][fraunhofer]; [NREL/TP-5500-58059][nrel60]; [ORNL/TM-2016/275][ornl]; [NREL/CP-540-26615][nrel-soak]
- [HotBox, arXiv 1412.2257][hotbox]; [CALCE][calce]; [Vig tutorial][vig]

**Standards, regulatory texts and standards-body contributions [S]**

- [ASHRAE 55, secondary summary][ashrae55-wiki]; [ASHRAE 55-2010 addenda][ashrae55-add]; [ASHRAE Storage White Paper 2015][ashrae-storage]
- ETSI EN 300 019: [-1-3 V2.4.1][etsi-3-2014]; [-1-3 V3.1.1][etsi-3-2026]; [-1-4][etsi-4]; [-1-5][etsi-5]; [-1-7][etsi-7]
- [MIL-STD-810H Method 501.7][mil501]; [Method 503.7][mil503]; [ITU-T G.8273 (03/2018)][g8273]
- IEEE 802.1 and 60802 contributions: [Woods 2020][woods]; [Garner, December 2020][garner-dec2020]; [McCormick 2021][mccormick]; [McCall, July 2023][mccall-jul]
- [NWS Rapid City][nws-chinook]; [NWS glossary][nws-gloss]

**Manufacturer documents and patents [M]**

- Patents: [US 4,901,918][us4901918]; [US 8,693,969][us8693969]; [US 7,012,563][us7012563]; [EP 2 672 291 A1][ep2672291]; [US 11,520,369][us11520369]; [US 10,404,209][us10404209]
- [Dell][dell]; [Nokia][nokia]; [Meinberg][meinberg]; [Raspberry Pi][rpi]; [Tait][tait]; [Intertek][intertek]; [QRP Labs AN001][qrp] ([M/C])
- Oscillator vendors: [SiTime blog][sitime-blog]; [SiT5357][sit5357]; [SiT5155][sit5155]; [SiTime TN10028][tn10028]; [Rakon][rakon-air]; [Micro Crystal][microcrystal]; [OX-502][ox502]; [HP AN 200-2][hp200-2]; [ST AN2867][an2867]

**Community measurements [C]**

- [Martinec][martinec]; [NTP FAQ][ntpfaq]; NTPsec ["Heat it Up"][ntpsec-heat], ["More Heat"][ntpsec-more], ["Finding zero TC"][ntpsec-zero]; [satsignal.eu][satsignal] ([C/A]); [rtl-sdr.com][rtlsdr]

**Anecdote and trade articles [A]**

- [ACHR News][achr]; [FlexRadio community thread][flex]; [Green Building Advisor][gba]

**Project documents**

- [review-thermal-environments][env]; [review-quartz-thermal-physics][quartz]; [review-standards-and-system-drift-requirements][std]
- [Thermal-slew model README][model] (theoretical); [`thermal_env_derived.py`][script] and [its output][scriptout]

[env]: reviews/review-thermal-environments.md
[quartz]: reviews/review-quartz-thermal-physics.md
[std]: reviews/review-standards-and-system-drift-requirements.md
[model]: ../../../_appraisal/oscillator/Fable-5.2/thermal-slew/README.md
[script]: ../../../_appraisal/oscillator/Fable-5.2/literature-checks/thermal_env_derived.py
[scriptout]: ../../../_appraisal/oscillator/Fable-5.2/literature-checks/thermal_env_derived.out
[ashrae55-wiki]: https://en.wikipedia.org/wiki/ASHRAE_55
[ashrae55-add]: https://www.ashrae.org/File%20Library/Technical%20Resources/Standards%20and%20Guidelines/Standards%20Addenda/55_2010_opq_Final_08012013.pdf
[fsec]: https://publications.energyresearch.ucf.edu/wp-content/uploads/2018/06/FSEC-RR-24-91.pdf
[us4901918]: https://patents.google.com/patent/US4901918A/en
[achr]: https://www.achrnews.com/articles/140344-optimizing-home-or-business-thermostat-settings
[martinec]: http://www.ijs.si/time/temp-compensation/
[cmhc]: https://assets.cmhc-schl.gc.ca/sf/project/archive/publications/rhse-penrse/63816.pdf
[fraunhofer]: https://www1.eere.energy.gov/buildings/publications/pdfs/building_america/field_eval_thermostats.pdf
[nrel60]: https://www1.eere.energy.gov/buildings/publications/pdfs/building_america/meas_space_temp_60homes.pdf
[newsham]: https://www.aceee.org/files/proceedings/2006/data/papers/SS06_Panel4_Paper22.pdf
[etsi-3-2014]: https://www.etsi.org/deliver/etsi_en/300001_300099/3000190103/02.04.01_60/en_3000190103v020401p.pdf
[etsi-3-2026]: https://www.etsi.org/deliver/etsi_en/300001_300099/3000190103/03.01.01_60/en_3000190103v030101p.pdf
[etsi-4]: https://www.etsi.org/deliver/etsi_en/300001_300099/3000190104/02.02.01_60/en_3000190104v020201p.pdf
[etsi-5]: https://www.etsi.org/deliver/etsi_en/300001_300099/3000190105/02.01.04_60/en_3000190105v020104p.pdf
[etsi-7]: https://www.etsi.org/deliver/etsi_en/300001_300099/3000190107/02.01.04_60/en_3000190107v020104p.pdf
[ashrae-storage]: https://www.ashrae.org/File%20Library/Technical%20Resources/Bookstore/ASHRAE_Storage_White_Paper_2015.pdf
[dell]: https://www.manualslib.com/manual/2230315/Dell-E665.html?page=26
[nokia]: https://documentation.nokia.com/html/365-372-400R7.2/1850TSS-5/7.2.2/webdocs-enus/365-372-400R7-2/qzx80.html
[murdoch]: https://www.cs.princeton.edu/courses/archive/fall15/cos518/papers/hotornot.pdf
[zander]: https://www.usenix.org/legacy/event/sec08/tech/full_papers/zander/zander_html/index.html
[ntpfaq]: https://www.ntp.org/ntpfaq/NTP-s-sw-clocks-quality/
[meinberg]: https://kb.meinbergglobal.com/kb/time_sync/frequency_offset_and_drift
[ntpsec-heat]: https://blog.ntpsec.org/2017/02/01/heat-it-up.html
[ntpsec-more]: https://blog.ntpsec.org/2017/03/21/More_Heat.html
[ntpsec-zero]: https://blog.ntpsec.org/2017/03/28/Finding_zero_TC.html
[rpi]: https://www.raspberrypi.com/news/thermal-testing-raspberry-pi-4/
[satsignal]: https://www.satsignal.eu/ntp/Raspberry-Pi-NTP.html
[us8693969]: https://patents.google.com/patent/US8693969B2/en
[us7012563]: https://patents.google.com/patent/US7012563B1/en
[ep2672291]: https://patents.google.com/patent/EP2672291A1/en
[us11520369]: https://patents.google.com/patent/US11520369B2/en
[sitime-blog]: https://www.sitime.com/company/newsroom/blog/why-industrial-gpsgnss-applications-require-precision-timing-oscillators
[qrp]: https://www.qrp-labs.com/images/appnotes/AN001_LT.pdf
[flex]: https://community.flexradio.com/discussion/comment/17045170
[tait]: https://www.taitcommunications.com/en/about-us/news/2016/03/10/radio-frequency-performance-parameters-frequency-stability
[rtlsdr]: https://www.rtl-sdr.com/review-usa-tcxo-modified-rtl-sdr-dongle/
[mclaren]: https://www.noheatstroke.org/s/Null_AAP.pdf
[grundstein]: https://www.kidsandcars.org/document_center/download/hot-cars/2010-quantify-heat-hazard-study.pdf
[vanos]: https://pmc.ncbi.nlm.nih.gov/articles/PMC6204985
[dadour]: https://eutils.ncbi.nlm.nih.gov/entrez/eutils/efetch.fcgi?db=pubmed&id=21067876&rettype=abstract&retmode=text
[ornl]: https://info.ornl.gov/sites/publications/files/Pub68201.pdf
[nrel-soak]: https://www.osti.gov/servlets/purl/9822
[mil501]: https://www.trentonsystems.com/hubfs/mil-std-810h_high_temp.pdf
[mil503]: https://www.trentonsystems.com/hubfs/mil-std-810h-temp-shock.pdf
[templab]: https://www.carloalbertoboano.com/documents/boano14templab.pdf
[boano2018]: https://www.scitepress.org/Papers/2018/66056/66056.pdf
[barry]: https://asr.copernicus.org/articles/17/165/2020/
[jiang]: https://sciforum.net/paper/30651
[nws-chinook]: https://www.weather.gov/unr/1943-01-22
[nws-gloss]: https://forecast.weather.gov/glossary.php?word=pressure%20falling%20rapidly
[hotbox]: https://ar5iv.arxiv.org/html/1412.2257
[walls1988]: https://tf.nist.gov/general/pdf/819.pdf
[walls906]: https://tf.nist.gov/general/pdf/906.pdf
[intertek]: https://www.intertek.com/automotive/standards/iec-60068-2-14
[calce]: https://calce.umd.edu/node/1317
[gba]: https://www.greenbuildingadvisor.com/blogs/dept/building-science/moisture-sources-relative-humidity-and-mold
[us10404209]: https://patents.google.com/patent/US10404209B2/en
[scc27]: https://tf.nist.gov/general/pdf/975.pdf
[hp200-2]: https://www.hpmemoryproject.org/an/pdf/an_200-2.pdf
[vig]: https://www.mikrocontroller.net/attachment/346608/vig_2008.pdf
[ox502]: https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/317/OX-502_2-21-19.pdf
[rakon-air]: https://www.rakon.com/hubfs/Files/Technical%20Documents/Airflow%20on%20Synchronisation%20Testing%20v2.pdf
[microcrystal]: https://www.microcrystal.com/fileadmin/Media/Products/MHzOCXO/App.Manual/OCXO.pdf
[tn10028]: https://www.sitime.com/sites/default/files/gated/Synch-System-Benefits-MEMS-Super-TCXO-under-Environmental-Stress.pdf
[an2867]: https://www.st.com/resource/en/application_note/an2867-guidelines-for-oscillator-design-on-stm8afals-and-stm32-mcusmpus-stmicroelectronics.pdf
[filler]: https://pe2bz.philpem.me.uk/Detect-Sense/-%20Sound-Vibration/Info-903-Piezo-Quartz/Papers/P-01/filler_paper.html
[g8273]: https://www.itu.int/rec/dologin_pub.asp?lang=e&id=T-REC-G.8273-201803-S!!PDF-E&type=items
[woods]: https://grouper.ieee.org/groups/802/1/files/public/docs2020/60802-woods-ClockModel-1220-v03.pdf
[garner-dec2020]: https://www.ieee802.org/1/files/public/docs2020/60802-garner-temp-freqoffset-freqdrift-plots-1220-v00.pdf
[mccormick]: https://www.ieee802.org/1/files/public/docs2021/60802-McCormick-Osc-Stability-0221-v01.pdf
[mccall-jul]: https://www.ieee802.org/1/files/public/docs2023/60802-McCall-Monte-Carlo-Sim-with-RR-NRR-Drift-Tracking-Comp-Results-Part-2-0723-v02.pdf
[sit5357]: https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/7159/SiT5357-datasheet.pdf
[sit5155]: https://www.sitime.com/products/ultrastable-mhz-super-tcxos/super-tcxos/sit5155
[novick]: https://tf.nist.gov/general/pdf/3226.pdf

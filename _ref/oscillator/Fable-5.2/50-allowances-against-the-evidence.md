# The planner's slew allowances against the evidence

12 December 2026 · Appraisal. No planner value was changed. The candidate
ranges below are starting points for measurement and discussion; none has been
tested in the modem, and most rest on few units.

This note takes each cell of the planner's slew table and sets it beside what
the evidence reviews found. The arithmetic is reproduced by
[`allowance_conversions.py`](../../../_appraisal/oscillator/Fable-5.2/literature-checks/allowance_conversions.py)
and its [output](../../../_appraisal/oscillator/Fable-5.2/literature-checks/allowance_conversions.out.txt).
The form the declaration could take is a separate question, covered in
[possible implementations](60-possible-implementations.md).

## Summary

1. **The three environment tiers are reasonable for what they name, for boxed
   equipment that is warm and not transmitting.** Crystals measured near room
   temperature have slopes of 0.1–0.3 ppm/°C (four data sets); 0.7 ppm/°C was
   measured on two units of one commodity lot, and up to 1.15 ppm/°C appears
   at the ends of the industrial temperature range. At 0.3 ppm/°C the free-running allowances
   correspond to both resonators changing temperature at 0.33, 1.3 and
   6.7 °C/min, and at 0.7 ppm/°C to 0.14, 0.57 and 2.9 °C/min. Stationary
   indoor equipment sees up to about 0.1 °C/min typically and 0.5 °C/min as an
   envelope, and vehicles and outdoor use see 0.3–2 °C/min. So the tiers line
   up with real environments, with margin for a typical crystal and little or
   none for a steep one.
2. **The room is not the main driver for a radio or a small device. Its own
   heat is.** Every class moves fastest when it starts to transmit, warms up,
   or its fan switches. Small boards warming themselves moved 14–19 ppb/s
   averaged over five minutes, and a crystal oscillator switched on cold at
   least 37 ppb/s over its first ten seconds. One ±0.5 ppm-class radio (an
   IC-705, reference oscillator not identified) keyed continuously moved
   1.3–1.6 ppb/s over 30–60 s and 203 ppb in five minutes, and one IC-9700
   (an uncompensated, firmware-steered VCXO) about ±1 ppb/s over 15 s at fan
   transitions, against a pairwise "indoor HVAC" allowance of 1.0 ppb/s. A modem that sends long words puts
   the transmitter in exactly that state. No tier names it.
3. **Tolerance does not predict slew.** The table scales rate with the
   declared offset. A ±20 ppm crystal can be as steep as a ±200 ppm one, so
   nothing supports a CB radio's "rapid" allowance (27 ppb/s) being smaller
   than a computer clock's (67 ppb/s). A clock known only by its tolerance may
   also be a tuning fork or a ceramic resonator: against a typical AT-cut
   slope of 0.3 ppm/°C, a tuning fork twenty degrees from turnover moves up
   to about 5 times faster and a ceramic resonator about 30 times faster in
   the same conditions (about 2 and 14 times against 0.7 ppm/°C).
4. **For GPS-disciplined references a thermal rate is the wrong description at
   short windows.** What limits a locked pair over 1–10 s is loop and receiver
   noise, steps and standing offsets. The ±0.1 ppb pairwise envelope is
   supported for long-loop OCXO and rubidium units in a quiet room and fails
   for crude-loop OCXO units. For the one TCXO-class pair with data, a
   quarter of one-second averages lie outside it, 0.8 % of ten-second
   averages, and none at 100 s; the declared steady rate is exceeded 27 times
   at one-second resolution and met from about 30 s. Receiver-synthesised
   outputs are further out still.
5. **Several cells cannot be checked at all.** Three rounds of searching found
   no frequency-against-time trace for any CB SSB radio or ATS-type receiver;
   the only time-bounded figure is one owner's report of 600 Hz in 15–20
   minutes from cold on the radio's own display. Nothing was found for any
   reference through a vehicle's sun and air-conditioning cycle at better
   than daily resolution, under sun and cloud at second resolution, in
   deliberate shade or under changing humidity. For a disciplined TCXO or XO
   under temperature change the evidence is one TCXO module whose air shield
   was removed (lock state not stated) and one coarsely counter-disciplined
   TCVCXO in a chamber, and no pair. Those cells rest on slope multiplied by
   an assumed temperature rate.
6. **Slew is not the only motion.** Steps of about 2 ppb (fan start; one
   anecdotal compensation step), 50–140 ppb (one TCXO's digital compensation),
   tens of ppb (reference synchronisation, micro-jumps) and
   0.5–2.6 ppm (activity-dip crossings) are documented and no rate limit
   represents them.

The largest uncertainty throughout is unit-to-unit spread. Almost every
measured figure comes from a single unit.

## How the comparison is made

The planner's values are **pairwise**: the motion of the transmitter's and
receiver's references relative to each other. Almost all evidence is for one
unit against a good reference. This note converts by adding the two ends, which
is the pessimistic combination and the right one when the ends are in different
places and can move in opposite senses. Two radios in one room share some of
the room's effect, so a co-located pair does better than the sum.

Rates are fractional, in ppb/s. At the carrier, 1 ppb/s is 0.014 Hz/s at
14 MHz, 0.027 Hz/s at 27 MHz and 0.43 Hz/s at 432 MHz. A reference that only
clocks the audio matters far less than one that sets the radio frequency: the
planner multiplies the baseband clock's rate by the audio frequency, and
67 ppb/s moves a 1.5 kHz tone by 0.0001 Hz/s. The free-running class matters
most where one crystal also sets an RF frequency, as in an SDR dongle.

Every measured rate is a secant: a change divided by the window it was seen
over. A secant is a lower bound on the fastest rate inside its window. The
window is given with each figure.

Three kinds of figure appear, and they are not equally strong:

| Label | Meaning |
| --- | --- |
| Measured | A frequency change and its duration were both observed on a real unit against a stated reference |
| Derived | A measured or specified slope multiplied by a temperature rate from the [environments note](20-environments-and-temperature-rates.md), or a measured change with an assumed duration |
| Modelled | From the [theoretical thermal model](../../../_appraisal/oscillator/Fable-5.2/thermal-slew/README.md), which adds lag, sensor mismatch and self-heating shapes to the derived figures. Not a measurement |

The planner's own registry holds 100 ppm for the free-running class
(`src/tuning_presets.cpp`), 40 ppm for CB SSB, 1 ppm for the IC-7100 and
0.0001 ppm for each disciplined class. The slew percentages apply to those
values.

## What each allowance assumes about temperature

Dividing an allowance by twice a slope gives the resonator temperature rate at
which two opposed units reach it [derived].

| Class and slope | Steady room | Indoor HVAC (Auto) | Rapid thermal |
| --- | ---: | ---: | ---: |
| Free-running, AT crystal 0.3 ppm/°C | 0.33 °C/min | 1.3 | 6.7 |
| Free-running, AT crystal 0.7 ppm/°C (a measured commodity lot) | 0.14 | 0.57 | 2.9 |
| Free-running, AT crystal 1.5 ppm/°C (steep but within a ±50 ppm part) | 0.07 | 0.27 | 1.3 |
| Free-running, tuning fork 20 °C from turnover (1.36 ppm/°C) | 0.07 | 0.29 | 1.5 |
| CB SSB, 0.68 ppm/°C (the one type-approval report found) | 0.12 | 0.59 | 1.2 |
| IC-7100, TCXO at 20 ppb/°C | 0.5 | 1.5 | 12.5 |
| IC-7100, TCXO at 50 ppb/°C | 0.2 | 0.6 | 5 |
| IC-7100, TCXO at 100 ppb/°C | 0.1 | 0.3 | 2.5 |

For comparison, the [environments note](20-environments-and-temperature-rates.md)
puts the rate at the oscillator at 0.02–0.07 °C/min for cased equipment under
HVAC cycling, up to 0.5 °C/min as the indoor envelope, 0.4–0.7 °C/min in a
parked car in sun, 1–5 °C/min under vehicle air conditioning, 0.5–2 °C/min at
sun and cloud transitions, and 1.3–2.5 °C/min or far more beside a
transmitter stage. The first two tiers therefore fit stationary indoor use at
slopes up to 0.7 ppm/°C. The third fits vehicles and outdoor use at those
slopes but not for a steep crystal, and it does not fit self-heating.

Which slope applies is itself uncertain. Near room temperature the measured
sets give 0.1–0.3 ppm/°C: 0.2–0.3 on 32 canned 25 MHz oscillators, on 13
GNSS-receiver crystals between 0 and 60 °C and as the apparent slope of a
phone and three small boards, and lower on the first review's other data. The
0.7 ppm/°C figure is from two units of one commodity lot. Steeper slopes do
occur in equipment near room temperature, though: the one CB radio with a
type-approval temperature table shows 0.61–0.68 ppm/°C between 0 and 30 °C,
and one PC 0.64 ppm/°C against its processor sensor, while two warmed CB
radios in a vehicle showed 0.165 ppm/°C.
An AT-cut crystal's slope also grows with distance from its inflection near
25–35 °C, so equipment that runs hot inside, or cold in a vehicle in winter,
sits on a steeper part of the curve than the same crystal on a bench
([mechanisms note](10-mechanisms-how-frequency-moves.md),
[recent-literature review](reviews/review-recent-literature-thermal-dynamics-and-device-drift.md)).

## Free-running crystal

Current pairwise allowances: 3.3, 13 and 67 ppb/s. Evidence:
[free-running clocks review](reviews/review-free-running-computer-audio-clocks.md),
[recent-literature review](reviews/review-recent-literature-thermal-dynamics-and-device-drift.md),
[radio-trace review](reviews/review-radio-frequency-time-traces.md),
[standards review](reviews/review-standards-and-system-drift-requirements.md),
[clock-pair run](../../../_appraisal/oscillator/Fable-5.2/host-clock-pair/README.md).
The class note is [free-running crystals and low-cost radios](30-free-running-crystals-and-low-cost-radios.md).

Measured and derived figures, one unit:

| Condition | Single-unit figure | Kind and window | As a pair |
| --- | ---: | --- | ---: |
| Settled, enclosed (servers, desktops, single-board computers; six sources) | 0.007–0.14 ppb/s | Measured and derived (two are sinusoids fitted to a stated amplitude), 1–24 h | ≤0.3 |
| Settled, small self-heated dongle in a warm room | 0.36 | Derived from a ±5 ppm daily cycle | 0.7 |
| Settled crystal-referenced satellite LNBs and an SDR board after warm-up | 0.03–0.12 | Measured, 5–60 min, three units | ≤0.25 |
| Outdoor LNB on a dish, clear day | 0.09–0.11 mean (2.87 ppm from morning to mid-afternoon); 0.6–2.6 for a sun step | Measured change over an assumed 7–9 h; fitted model for the step, not observed (preprint) | 0.2; 1.3–5 |
| Two transverters keyed 30 s on, 30 s off | 0.26–0.37 | Measured, 15 min | ≤0.7 |
| Slow ambient ramp of 7 °C/h on 32 canned oscillators | 0.39–0.58 near room temperature; 1.9–2.2 at the cold end | Derived: measured slopes × ramp | 0.8–1.2 |
| HVAC or forced air | ≤1.6; 0.83 | Derived from a bump of assumed duration; measured over 30 min under a fan | ≤3.2 |
| Load change, desktop or server | 0.44–1.8 | Derived, 30 min to 2 h | ≤3.6 |
| Phone under heavy graphics load, sensor +10 °C | ≥3.1 | Derived from a measured 2.8–2.9 ppm change, 15 min; a lower bound | ≥6 |
| Warm-up after power-on, 10 LoRa modules | 0.19–0.58; 1.2–1.5 in the first 5 min | Read from a plot, 20 min | 2.4–3 |
| Power-on, one 25 MHz canned oscillator at room temperature | 2.5, then about 1 | Read from a plot, first 20 s | 5 |
| Cold start, one SDR dongle | 13.3 | Measured, first 5 min | 27 |
| Key-up self-heating, one SDR transceiver board at 2.4 GHz | 11.3 at 10 s; 5.0 at 30 s; 4.3 at 60 s; 1.9 at 3 min; 0.7 at 7 min (950 ppb in 7 min) | Point readings off a rate plot; measuring instrument not stated | 22 at first |
| Self-heating, three small microcontroller boards (5.2 °C/min at the chip sensor) | 14–19 | Read from a plot, 5 min | 28–38 |
| Power-on, one 25 MHz canned oscillator at its cold extreme | ≥37, then about 4 | Read from a plot and fit, first 10 s; a lower bound | ≥74 |
| Outdoor cloud shading, more than 8 °C in 5 min measured | 5–8 at 0.2–0.3 ppm/°C; 19–27 at 0.7–1.0 ppm/°C | Derived: measured temperature rate × slope | 11–54 |
| Crystal beside a +15 dBm transmitter stage | 22–87 (11–33 with thermal isolation) | Measured, first 2 s, sub-GHz modules | — |
| Crystal beside a keyed power amplifier, about 22 dBm | about 125–150 | Patent figures, first second; illustrations, not a test report | — |
| Cellular-IoT study assumption | 10 idle; 25 transmitting | Standard-body simulation assumption, no measurement cited | — |

Modelled figures at 10 s, one unit, for crystal slopes of 0.3 / 0.7 / 1.5 ppm/°C:

| Scenario | 0.3 ppm/°C | 0.7 ppm/°C | 1.5 ppm/°C | Pair, across the three slopes |
| --- | ---: | ---: | ---: | ---: |
| Room HVAC cycling, crystal in a case | 0.25 | 0.6 | 1.3 | 0.5–2.6 |
| Bare board cycling at the 0.5 °C/min indoor envelope; faster than any measured thermostat cycle | 1.8 | 4.3 | 9.4 | 3.6–19 |
| A 10 °C local step, or a 5 °C load step with a 5 min time constant | 3.0–3.5 | 7.5–8.6 | 16–19 | 6–38 |
| Vehicle air conditioning, 3 °C/min | 11 | 26 | 57 | 23–113 |
| Fastest modelled cases: vent airflow at 5 °C/min, carried across 30 °C | 21–29 | 49–67 | 106–144 | 42–288 |

**Steady room, 3.3 ppb/s.** Supported with a margin of 5 to 20 for enclosed,
warmed-up AT-crystal equipment at windows of five minutes and longer. Below
five minutes no measurement resolves the rate, and the case rests on thermal
smoothness. Two steep crystals under ordinary room cycling come to 2.6 ppb/s
in the model, which leaves little margin, and two devices still warming up
come to 2.4–3 ppb/s in their first five minutes. It is exceeded for about
100 s after each key-up of the one SDR transceiver board traced (11.3 ppb/s
falling to 3.8), in a steady room.

It does not hold for a machine whose internal temperature is being driven by
its own load. On the one laptop measured in this pass, the real-time-clock
crystal and the system crystal moved apart during ordinary use at up to
66 ppb/s over 60 s windows, 48 over 100 s and 26 over 300 s (139 over 30 s),
with medians of 4–8 ppb/s from 60 to 300 s, while the processor sensor swung
between 36 and 86 °C over three hours. The largest excursion grew only from
8.5 ppm at 5–10 minutes to 13–14 ppm at one and two hours. The literature's figures for load changes are at most 1.8 ppb/s
for desktops and servers and at least 3.1 ppb/s for a phone. These do not
conflict once the parts are named: the real-time-clock crystal is a tuning
fork, whose slope at 45–55 °C is 1.4–2 ppm/°C by the datasheet coefficient,
and the desktop figures are for megahertz crystals. The measurement cannot
say which crystal moved, and it is one machine on one evening. It does show
that "steady room" describes the room and not the inside of a laptop.

**Indoor HVAC, 13 ppb/s.** Covers every HVAC or airflow measurement found by a
factor of 4 or more as a pair. Those are one laptop under a fan and two
transceivers with uncompensated references at fan transitions (measured),
and a server-room figure that is derived, all boxed; no measurement of HVAC-driven slew on a small
or exposed device was found in either literature round. A modelled bare board
cycling at the indoor envelope rate of 0.5 °C/min reaches 3.6 ppb/s as a pair
with typical crystals, 8.7 with 0.7 ppm/°C crystals and 19 with steep ones.
That rate is faster than any measured thermostat cycle (0.31 °C/min at most),
so the case is an envelope and not an observation. The value is exceeded by
one small board warming itself (14–19 ppb/s) and equalled by one dongle's
cold start, neither of which is an HVAC condition.

**Rapid thermal, 67 ppb/s.** Covers a pair of typical-slope crystals in every
modelled ambient scenario (up to 58 ppb/s), the measured cold start doubled
(27), two self-heating boards (28–38) and the cellular study's transmitting
assumption (25 for one end). It does not cover two oscillators switched on
cold at once (at least 74), a crystal beside a transmitter stage (87 measured
and about 125–150 in patent figures, for one unit), or the modelled vehicle-vent
and carried cases at 0.7 ppm/°C (98–135) and the worst-tier vehicle and
carried cases at 1.5 ppm/°C (104–288). It is the
right order for the tier and has no margin.

**Time bases that are not AT-cut crystals.** A ceramic resonator measured at
−8.7 ppm/°C on one board reaches 14.5 ppb/s at only 0.1 °C/min [derived],
above the HVAC allowance on its own. A 32.768 kHz tuning fork 20 °C from its
turnover reaches 23–27 ppb/s at 1 °C/min by the datasheet coefficient of
−0.034 to −0.04 ppm/°C²; one part measured about −0.02, which would halve
that. If the class is meant to include any clock with a ±200 ppm label, these
need their own entries.

## CB SSB and low-cost SSB receivers

Current pairwise allowances: 2.7, 13 and 27 ppb/s. Evidence:
[low-cost SSB review](reviews/review-low-cost-ssb-radio-references.md).

**No measurement of frequency against time exists, in anything found, for a CB
SSB radio or an ATS-type receiver.** Neither literature round found one.
Everything below is from analogues: other plain-crystal HF equipment, one CB
type-approval report's frequency-temperature table, and derived values. The
free-running figures above apply to this class by slope. The
[radio-trace review](reviews/review-radio-frequency-time-traces.md) adds
owners' reports, which are the only evidence about the radios themselves.

| Condition | Single-unit figure | Kind and window | As a pair |
| --- | ---: | --- | ---: |
| Settled portable receiver | 0.12 ppb/s | Derived secant, 7 h, one unit | 0.2 |
| Two warmed CB radios in a vehicle, daily cycle: 50 Hz per 20 °F (0.165 ppm/°C) | 0.04 | Owner's report, 12 h secant | 0.1 |
| Settled, CB slope at 0.1 °C/min | 1.1 | Derived | 2.2 |
| Furnace start, plain-crystal SDR: 0.3 ppm excursion | 1–5 | Measured change, assumed 300–60 s | 2–10 |
| HVAC, CB slope at 0.02–0.18 °C/min, the rate the environments note gives for cased and bare equipment | 0.2–2 | Derived | 0.5–4 |
| HVAC, CB slope at 0.2–0.5 °C/min at the crystal, as the SSB review assumed | 2.3–5.6 | Derived; faster than any measured thermostat cycle | 5–11 |
| Warm-up, plain-crystal HF sets | 2.4–5.7 | Derived secants, 12–50 min | 5–11 |
| 5 W transmit duty cycling, plain-crystal HF kit | 2.0; 1.3–4.4 for WSPR transmitters | Derived, 35 min; per 2 min frame | 3–9 |
| Cold start or thermal shock, plain-crystal dongle | 7.8–13.3 | Measured secants, 5–30 min | 16–27 |
| Cold start, one export CB radio: −600 Hz at 27 MHz | 18–25 mean; 49–74 at switch-on if the warm-up is exponential | Owner's report from the radio's own 100 Hz display, 15–20 min; the switch-on figure assumes a 5–7.5 min time constant and is not measured | 37–49 mean |
| Cold to warm, "most SSB CBs": 300–400 Hz; over 50 radios, at least 100 Hz typical, 50 Hz for the best | 6–16 | Owners' reports; duration not stated, 15–30 min assumed | 12–32 |
| Vehicle or outdoor, CB slope at 1–2.4 °C/min | 11–27 | Derived | 22–54 |
| Vehicle, tuning-fork reference 30 °C from turnover at 0.5–1 °C/min | 20–40 | Derived | 40–80 |
| Key-down beside a transmitter stage (sub-GHz modules) | 22–87 | Measured, first 2 s | — |

**Steady room, 2.7 ppb/s.** Reasonable only for two warmed-up radios at
constant duty. A single plain-crystal radio already measures 2–3 ppb/s
averaged over 12–35 minutes during warm-up or transmit cycling, and owners
report cold-to-warm drifts of 100–400 Hz at 27 MHz (3.7–14.7 ppm) as normal.

**Indoor HVAC, 13 ppb/s.** Covers room air with margin at the one measured CB
slope: HVAC cycling at the rates a cased or bare board sees gives 0.2–2 ppb/s
per radio. The SSB review, assuming 0.2–0.5 °C/min at the crystal, found a
margin of only 1.2 to 3 for an opposed pair. Either way there is no
measurement. The value equals the measured cold-start secant of one
plain-crystal dongle and the one owner's CB cold start is above it, so it does
not cover a radio still warming up.

**Rapid thermal, 27 ppb/s.** Plausible as a severe value and not supported as
a worst case. It is reached by one CB-slope radio at 2.4 °C/min, or by two at
1.2 °C/min each, which a parked car in sun followed by air conditioning
supplies. The one time-bounded owner's report averages 18–25 ppb/s over its
first 15–20 minutes for a single radio; any warm-up curve that is steeper at
the start exceeds 27 ppb/s initially, and two such radios exceed it on
average. The slope evidence is also wider than one report suggests: the
vehicle observation gives 0.165 ppm/°C against 0.68 ppm/°C from the
type-approval table, a spread of four. The physics gives no reason for it to be below the free-running
class's 67 ppb/s: a CB radio's crystal sits in the same box as a transmitter
of several watts, and many sets pull the crystal with a varactor for the
clarifier, which adds supply and control-voltage sensitivity.

**Static bound.** The one measured CB unit spans −12.5 to +19.6 ppm over −30
to +50 °C, inside ±20 ppm by only 0.4 ppm before ageing and unit-to-unit
spread, and one owner reports a reference crystal at +31 ppm. The SSB review
concludes that ±20 ppm per radio is not a safe bound across vehicle
temperatures; one measured unit and one anecdote are the evidence for that. A
tuning-fork-referenced receiver adds up to −36 ppm at 30 °C from turnover on
top of its tolerance, and the ATS Mini's calibration range of ±2000 Hz is
reported as not always enough on the higher HF bands.

**Si4732-type receivers move in steps more than in slews.** Reports give a
synthesis error of about ±200 Hz even with an external 32.768 kHz clock, and
a change of 340 Hz in the correction needed at 25.1 MHz after retuning
(13.5 ppm). A rate allowance does not describe either; a receiver that is
retuned mid-contact needs re-acquisition, not a wider slew.

## TCXO transceivers (IC-7100 class)

Current pairwise allowances: 0.33, 1.0 and 8.3 ppb/s. Evidence:
[TCXO transceiver review](reviews/review-tcxo-amateur-transceivers.md),
[WSPR census](../../../_appraisal/oscillator/Fable-5.2/wspr-drift/README.md).
The class note is [TCXO transceivers](31-tcxo-transceivers.md). This is the
best-measured radio class, and still each figure is one unit. Not every radio
sold at ±0.5 ppm has a TCXO: the IC-9700's reference is an uncompensated
VCXO corrected by firmware, so its fan and key-down figures describe that
arrangement and not a TCXO component
([radio-trace review](reviews/review-radio-frequency-time-traces.md)).

| Condition | Single-radio figure | Kind and window | As a pair |
| --- | ---: | --- | ---: |
| Settled, receive, 30 min to 6 h after switch-on | 0.002–0.02 ppb/s | Measured, 30 min to 3 h | ≤0.04 |
| Settled, within a 15 s transmission after warm-up | ≤0.05 | Measured, 15 s | ≤0.1 |
| Room HVAC, 20–100 ppb/°C at 0.1 °C/min | 0.03–0.17 | Derived; **no measurement found** | 0.07–0.33 |
| Warm-up (IC-7100, minutes 5–10; IC-9700 first minute) | 0.23–0.27 | Measured, 60 s to 5 min | 0.5 |
| Intermittent transmit, early in a session | 0.04–0.5 | Measured and derived, 15–110 s | ≤1.0 |
| First WSPR transmission of a session, IC-7300 and (by report) IC-7100: −1 Hz on 14–50 MHz, none on the next | 0.14–0.48 or more | Decoder's integer drift over 110.6 s. The decoder truncates toward zero, so a reported 1 means a fitted change of about 0.75 Hz or more, and the figures are lower bounds | ≥0.3–1 |
| Small TCXO transceiver, per WSPR slot; per 30 min slow-mode transmission | 0.32; 0.068 | Measured with a time-interval counter, 110.6 s; 1800 s | 0.6; 0.14 |
| After 5 W transmit, small TCXO transceiver | 0.24 initial, time constant 230 s | Derived from a fitted decay | 0.5 |
| Continuous key-down, 10 W (IC-705) | 1.57 / 1.28 / 0.97 | Read from a trace; 30 / 60 / 120 s | 2–3 |
| Fan switching at 75 W key-down (IC-9700; VCXO reference) | 0.97–1.13 | Measured, 15 s | 2–2.3 |
| One low-cost 10 MHz TCXO on a slow bench ramp | about 1.5 between compensation steps of 50–140 ppb | Read from a plot; temperature rate not legible | 3, plus steps |
| Vehicle or outdoor, 20–100 ppb/°C at 1 °C/min | 0.33–1.7 | Derived; **no measurement found** | 0.7–3.3 |
| The same at 5 °C/min | 1.7–8.3 | Derived | 3.3–17 |
| Modelled TCXO with sensor lag, severe tier | 2.4–12 at 20–100 ppb/K residual slope; 39 at a 1 ppm/K steep spot | Modelled, 10 s. Above every measured radio: at 30 s the transmit cases are 1.1 to 5.6 times the IC-705 trace, so the model's internal heating or slopes are probably pessimistic for modern radios | 5–24; 78 |
| Modelled TCXO with sensor lag, worst tier | 11–57; 156 at the steep spot | Modelled, 10 s | 23–114; 312 |
| Transmit–receive chirp, older sets (IC-746, IC-910) | 7–21 | Anecdotal, 10–20 s; attributed to supply, not heat. The first review describes units with the TCXO option; the radio-trace review notes the standard reference of that family is a ±7 ppm crystal, which would place the figure with free-running crystals | — |

**Steady room, 0.33 ppb/s.** Supported with about threefold margin when both
radios have been on for 30–60 minutes and neither has just changed its
transmit duty. Not supported as a general default: two radios in warm-up
reach about 0.5 ppb/s, and the five-minute excursion the allowance implies
(100 ppb for the pair) is exceeded by one keyed IC-705 alone (203 ppb).

**Indoor HVAC, 1.0 ppb/s.** Conservative for room air acting on a warm radio,
by arithmetic only. Too low when either end is transmitting from rest: one
IC-705 reaches 1.3–1.6 ppb/s over 30–60 s of key-down, and one IC-9700 about
±1 ppb/s over 15 s at fan transitions.

Specification clauses do not help here. TCXO radios are specified at ±0.5 ppm
after one or five minutes, with no limit on the rate before that or on the
rate within the band afterwards. Sets without a TCXO are specified at ±4 to
±7 ppm in the first hour and ±1 ppm per hour (0.28 ppb/s) after it.

**Rapid thermal, 8.3 ppb/s.** About 5 times the largest thermal slew measured
on a modern radio and 2.5 times a pessimistic pair. It equals one
maximum-slope part (100 ppb/°C) under a 5 °C/min ramp, so two such parts
exceed it by datasheet. The model, which adds the lag between a TCXO's sensor
and its crystal, puts fast events higher still. Nothing measured in a vehicle
or outdoors tests it.

A pair of ±0.5 ppm parts cannot sustain 8.3 ppb/s for longer than about four
minutes without one of them leaving its tolerance band [derived: 2 ppm ÷
8.3 ppb/s = 240 s]. That bounds the long-window excursion but not the rate
over seconds.

**Excursions that are not rates.** Ten 10 MHz TCXOs measured over −40 to 80 °C
differed by 0.53–0.92 ppm between their heating and cooling branches (mean
0.69), more than the "up to 0.6 ppm" of two datasheets. A vendor's heat-gun
demonstration moved a ±50 ppb TCXO by 450 ppb, with no time base given; it
would have to develop over at least 54 s to stay inside 8.3 ppb/s [derived:
450 ÷ 8.3]. One community-measured TCXO coefficient of 17 ppb/°C gives
0.03 ppb/s at 7 °C/h and 0.28 ppb/s at 1 °C/min [derived].

**The population view.** In four weeks of public WSPR reports, the
transmitter-side drift over a 110.6 s transmission was at least 0.48 ppb/s in
9.3 % of 14 MHz transmissions and at least 2.4 ppb/s in 0.68 %. On 3.5 MHz,
0.55 % reached 4.4 ppb/s and 0.22 % reached 9.5 ppb/s. The receiver-side
figure was below 0.48 ppb/s in 98.8 % of 14 MHz receive intervals. That
population mixes disciplined beacons, TCXO transceivers and plain-crystal
kits, is censored above the decoder's search limit and is self-selected, so
no row belongs to this class. It does show that a station's own transmission
moves its frequency five to twenty-five times more often than reception does,
and that a minority of station-weeks (about one in twenty on 14 MHz, a
station counted once per census week) show drift on nearly every
transmission.

## GPS-disciplined references

Current declaration for all three classes: ±0.1 ppb pairwise offset, with
rates of 0.0067 / 0.1 / 0.4 ppb/s (XO), 0.0033 / 0.05 / 0.2 (TCXO) and
0.0017 / 0.01 / 0.05 (OCXO). Evidence:
[GPSDO review](reviews/review-gpsdo-locked-behaviour.md), the gap-closing
[pairs and thermal review](reviews/review-gpsdo-tcxo-xo-pairs-and-thermal.md),
and the class note [GPS-disciplined references](32-gps-disciplined-references.md).

Each rate moves the frequency by the whole declared 0.1 ppb offset in 0.25 to
60 s, so the rates can only mean wander inside the envelope. What a locked unit does
depends on the averaging time far more than on the room, so the evidence is
set out by averaging time. Figures are fractional frequency in ppb, averaged
over the stated time; "outside" is the share of such averages beyond
±0.1 ppb.

| Unit or pair, record | 1 s: sd / peak / outside | 10 s | 100 s |
| --- | --- | --- | --- |
| TCXO-class pair, two different small units, 1 h; antenna arrangement not stated | 0.083 / +0.38, −0.28 / 24 % | 0.033 / +0.14 / 0.8 % | 0.011 / 0.047 / none |
| One small TCXO unit against a hydrogen maser, 49 h | 0.052 / 0.25 / 6.1 % | 0.022 / 0.105 | 0.0085 / 0.045 |
| Timing receiver's raw synthesised 10 MHz output, same record | 0.21 / ±2 / 64 % | — | — |
| OCXO unit with a 250 s loop, same record | peak 0.040 / none | peak 0.035 | peak 0.022 |
| Low-cost OCXO unit with a crude loop, same record | peak 0.43 / 23 % | peak 0.36 / 11 % | peak 0.23 / 2.2 % |
| OCXO or rubidium pairs with 500–1000 s loops, quiet co-located lab, 36–119 h | pair peaks 0.017–0.09 | — | pair deviation 0.002–0.004 |
| Factory-default OCXO pair at a 100 s loop | 2σ 0.12; peak 1.36 | — | — |

The same records as rates of change between consecutive averages, against
the declared steady-room rate:

| Pair | 1 s | 10 s | About 30 s |
| --- | --- | --- | --- |
| TCXO-class pair: RMS and largest rate | 0.088 and 0.40 ppb/s, 27 and 121 times the declared 0.0033 | 0.0049 and 0.018, 1.5 and 5 times | 0.24 and 0.81 of it |
| OCXO pair estimated from the 250 s-loop unit | 1.8 times the declared 0.0017 | — | — |
| Good OCXO single units and one tuned pair (first review) | 0.0013–0.0037 RMS, 0.8–2.2 times | ≤0.0053 RMS | — |
| A noisy-buffer OCXO pair and a factory-default-loop pair (first review) | 0.027–0.05 RMS, 15–30 times | — | — |
| Receiver-synthesised outputs (first review) | about 1 RMS, more than 100 times the declared 0.0067 | — | — |

Reading by class:

- **OCXO.** The ±0.1 ppb pairwise envelope holds at 1–10 s for units with
  loops of a few hundred seconds or longer in a quiet room, and with margin
  from 100 s. It fails for crude-loop and factory-default units: an oven on
  the label does not predict locked quality, and the low-cost OCXO unit in
  the 49 h record was worse than the TCXO-based one beside it. As thermal
  slew the declared rates are pessimistic by one to three orders of
  magnitude (derived rates under HVAC cycling and a 0.3 °C/min chamber ramp
  are 0.00002–0.00008 ppb/s); as one-second noise the steady value is about
  right for good units and too small for the rest.
- **TCXO.** The envelope is not met at 1 s (a quarter of one-second averages
  of the pair lie outside it), is marginal at 10 s (peak 1.4 times), and is
  met at 100 s by this fast-loop pair, with 11–19 % of it used up by one
  unit's standing offset of 0.011–0.018 ppb. Slower-loop and unshielded TCXO
  designs are worse at 100 s: derived pair deviations of 0.18–0.19 ppb. The
  declared steady rate is met only from about 30 s of averaging.
- **XO or synthesised output.** No evidence supports the envelope at any
  averaging time below about 1000 s. Raw receiver outputs scatter by
  0.2–1 ppb at 1 s, a GPS-aided SDR clock by 4.6 ppb, and hobby synthesiser
  kits correct in quanta of 0.14 ppb per second up to 185 ppb.

Further points:

- **The rates need an averaging time to mean anything.** The same pair is 27
  times over the declared rate at 1 s and inside it at 30 s. A locked pair's
  short-window motion is noise, and noise has no single rate.
- **Temperature while locked.** For OCXO units, laboratory HVAC cycling of
  0.5 °C moved one unit by about ±0.019 ppb and a 0.3 °C/min ramp moved one
  model by about 0.05 ppb and others not at all. For a TCXO the evidence
  is one small module read from plots, with its lock state not stated, and
  one counter-disciplined unit in a chamber (below). The module: without its paper air shield in still air its one-second deviation
  was 0.45 ppb (nine times the shielded value) with excursions of ±2–3 ppb;
  removing the shield moved the output about 6.5 ppb within about 5 s, which
  is at least 1.3 ppb/s and 6.5 times the declared "rapid" rate, followed by
  about 12 ppb over 11 minutes. A counter-disciplined TCVCXO showed 0.38 ppb
  (one sigma) on the bench and 2.0 ppb in a chamber. The thermal model gives
  0.06–0.9 ppb from thermal events alone for a 10–60 s loop, but it assumes a
  50 ppb/°C TCXO; the two TCXOs measured inside disciplined units have
  2.8–4.2 ppb/°C, which would scale that down about twelve- to eighteen-fold
  [derived: 50 ÷ 4.2 and 50 ÷ 2.8].
- **Loop type decides whether a ramp matters.** A phase-locked loop follows a
  steady temperature ramp with no frequency error and passes only changes of
  ramp rate. A frequency-locked loop holds a standing error equal to the ramp
  rate times its time constant. Which kind a low-cost unit uses is usually
  not stated; the small TCXO unit in the 49 h record has unbounded phase
  (2.02 µs peak to peak), which is the signature of a frequency lock.
- **A receiver may steer faster than any of these rates.** One receiver
  family's own documentation allows up to 30 ppb/s of deliberate frequency
  steering and 80–100 ppb of deliberate offset during a phase correction. An
  earlier secondary figure of 3 ppb/s for another receiver has no primary
  source behind it in what was found.
- **Standing offsets** of 0.01–0.02 ppb in a good small unit and 0.1–0.2 ppb
  in some low-cost units, readings up to 0.4 ppb off in the first hours, and
  0.37 to more than 3 ppb for commercial rubidium units in a moving vehicle.
- **Lock transitions are outside the envelope by 6 to 1200 times**: antenna
  loss moved one unit by 0.6 ppb at once, reconnection re-phased by at least
  2.5 µs within a minute, one holdover exit jumped by 120 ppb (anecdote), and
  one kit's restart slews at 55 ppb per second.
- **Separated sites are still untested directly.** The best indirect bound is
  the spectral width of a slow-mode signal over 21 km between two disciplined
  stations: a fitted mode of 0.43 ppb and median 0.50 ppb of the carrier,
  of which 0.25 ppb is the signal's own baseband width, leaving about
  0.37 ppb for the pair in quadrature. It is a width over a 300 s
  transmission, which includes the path, not a frequency offset.
  Common-clock receiver data suggest distance itself adds only about
  0.01 ppb at one minute. Two fast-loop units on shared satellites did not
  track each other: the measured pair scatter was 1.12 times what two
  independent units would give.
- At averaging times of 100 s and above the picture reverses: OCXO pairs are
  at 0.002–0.004 ppb and even receiver-synthesised outputs reach
  0.001–0.015 ppb at 1000 s. A long word averages the short-term noise, so
  what matters for it is the envelope at the word's own time scale, and for a
  phase-locked pair the bounded time error (2–6 ns one sigma) more than the
  frequency.

## The conditions named in the request

Each row gives the temperature rate at the oscillator from the
[environments note](20-environments-and-temperature-rates.md) as moderate /
severe / worst, and the single-unit frequency rate that follows for a crystal
at 0.7 ppm/°C and a mid-range TCXO from the static slope alone [derived]. A
crystal at the 0.2–0.3 ppm/°C typical near room temperature moves at 0.3–0.4
of the crystal column.
Multiply by up to two for a pair. A TCXO's sensor lag can add a factor of
three to four over a few seconds at the start of a fast event (modelled).

| Condition | °C/min at the oscillator | Crystal, 0.7 ppm/°C, ppb/s | TCXO, 50 ppb/°C, ppb/s | Frequency measurement found |
| --- | --- | --- | --- | --- |
| Local HVAC cycling, cased equipment | 0.02–0.07 / 0.1–0.18 / 0.3 | 0.2–0.8 / 1.2–2.1 / 3.5 | 0.02–0.06 / 0.08–0.15 / 0.25 | Server-room PCs ≤1.6 ppb/s (assumed duration); a 0.3 ppm excursion at furnace start; disciplined OCXO ±0.019 ppb |
| Thermostat setback and recovery | 0.03–0.04 / ≥0.07 / 0.5 envelope | 0.35–0.47 / 0.8 / 5.8 | 0.03 / 0.06 / 0.4 | About 0.04–0.14 ppb/s on servers and single-board computers over hours |
| Neighbouring electronics heating; own processor load | 0.05–0.15 / 0.3–1 / 1–2 (5.2 measured at a chip sensor on small boards) | 0.6–1.8 / 3.5–12 / 12–23 | 0.04–0.13 / 0.25–0.8 / 0.8–1.7 | PCs 0.44–1.8 ppb/s; a phone ≥3.1; small boards 14–19; this pass's laptop pair tens of ppb/s (probably its tuning-fork crystal) |
| Cooling airflow from neighbouring equipment, a vent, a fan | 0.5 / 1–2 / 3–7; **temperature rate not measured** | 5.8 / 12–23 / 35–82 | 0.4 / 0.8–1.7 / 2.5–5.8 | Laptop audio clock under a fan 0.83 ppb/s over 30 min; IC-9700 fan transitions ±1 ppb/s over 15 s plus a 1.85 ppb step |
| Cloudy to sunlit and back; moving into or out of shade | 0.5 / 1.0 / 2.0 (1.98 measured on a board; more than 1.6 measured under cloud shading in a second deployment) | 5.8 / 12 / 23 | 0.4 / 0.8 / 1.7 | None of frequency |
| Staying in deliberate shade outdoors | 0.03–0.05 / 0.07 / — | 0.35–0.6 / 0.8 | 0.03–0.04 / 0.06 | None |
| Small enclosure in steady sun | 0.10 / 0.13 / — | 1.2 / 1.5 | 0.08 / 0.11 | None |
| Automotive parking location: cabin, sun or shade | 0.15–0.35 / 0.4–0.7 / 1.4–3.8 | 1.8–4.1 / 4.7–8.2 / 16–44 | 0.13–0.3 / 0.33–0.6 / 1.2–3.2 | None for any clock or radio |
| Vehicle air conditioning, driving off after a hot soak | ≈1 / 2–4 / 5 | 12 / 23–47 / 58 | 0.8 / 1.7–3.3 / 4.2 | None |
| Carried between environments | 2 / 3–10 / 18–23 | 23 / 35–117 / 210–270 | 1.7 / 2.5–8.3 / 15–19 | Dongle from a freezer 7.8 ppb/s over 30 min |
| Own transmitter | — / 1.3–2.5 / 9–30; **temperature rate not measured in a radio** | — / 15–29 / 105–350 | — / 1.1–2.1 / 7.5–25 | TCXO radios 1.0–1.6 ppb/s; plain-crystal HF kits 2–4.4; sub-GHz modules 22–87 in the first 2 s; about 125–150 in the first second in two patents' figures |
| Humidity | Changes of a few % RH per cycle indoors | No coefficient found for ordinary oscillators | — | One high-performance oscillator: about 0.33–0.35 ppb over two and a half to three days after a 20 % to 100 % RH step (two readings of one published figure) |

Humidity deserves a plain statement. The only quantified effect found is small
and slow, and it is for one high-performance laboratory oscillator (the two
reviews that read the figure disagree on whether the unit was sealed). Nothing was found
for an open crystal oscillator on an ordinary circuit board, where moisture
changes stray capacitance. Condensation coincides with the fastest
temperature events (cold equipment into warm air, vehicle air conditioning),
and no source quantified its effect on frequency. Humidity is therefore
unresolved, with no evidence that it competes with temperature over a word's
duration.

Rows built on an assumed time constant (local disturbance, load, carried,
own transmitter) are the least defensible and the most in need of a bench
measurement.

## Candidate ranges, cell by cell

Pairwise, ppb/s, for windows from seconds to about 100 s. "Range" is what the
evidence above would put in the cell, from the best-supported figure to the
figure that covers the plausible adverse cases. Confidence is about the
evidence, and says nothing about what a receiver can afford.

| Class | Environment | Current | Evidence-led range | Reading | Confidence |
| --- | --- | ---: | ---: | --- | --- |
| Free-running AT crystal | Steady room | 3.3 | 0.3–3 | Holds for enclosed, warm equipment; no margin for two steep crystals or two devices still warming; not for a laptop under changing load | Medium for desktops and servers at ≥5 min windows; low at short windows and for other devices |
| | Indoor HVAC | 13 | 3–9 for typical to 0.7 ppm/°C crystals; to 20–40 with steep crystals or a local step | Covers every HVAC measurement; a self-heating small board passes it alone | Low to medium |
| | Rapid thermal | 67 | 25–75 measured and typical-slope modelled; to 140 at 0.7 ppm/°C; to 290 steep; 90–150 for one end beside a transmitter stage | Covers typical crystals in ambient events; no margin beyond that | Low |
| Tuning-fork or ceramic time base | Any | as above | Up to about 5 times (tuning fork) and about 30 times (ceramic) the figure for a 0.3 ppm/°C AT crystal | Not represented | Low for rates; high that the slope is steeper |
| CB SSB, low-cost SSB receiver | Steady room | 2.7 | 0.1–2 warm and receiving; 4–12 during warm-up or transmit cycling | Holds only for warm sets at constant duty | Low: no trace of any such radio |
| | Indoor HVAC | 13 | 0.5–4 from room air at the measured CB slope; 5–11 at the SSB review's faster assumed crystal ramp | Covers room air; does not cover warm-up; no measurement | Low |
| | Rapid thermal | 27 | 25–80; 37–49 for two cold starts by the one owner's report; higher for seconds after key-down | Probably low; no reason to be below the free-running value | Low |
| TCXO transceiver | Steady room | 0.33 | ≤0.1 both warm; 0.4–0.6 during warm-up or the first transmission of a session | Holds for warm radios at constant duty | Medium |
| | Indoor HVAC | 1.0 | 0.1–0.35 from room air; 2–3 when an end keys from rest | Fine for the room, low for transmit | Medium for the transmit figure; low for the room figure (not measured) |
| | Rapid thermal | 8.3 | 3–17 by datasheet slope; 5–24 modelled severe; above 100 modelled worst | Covers every modern measurement; not shown safe in a vehicle | Low |
| GPSDO OCXO | ±0.1 ppb envelope | — | ±0.1 for loops of a few hundred seconds or more in a quiet room; ±0.3–0.5 with spikes above 1 for default-loop and crude-loop units | Depends on loop setting more than on the room or the label | Medium for co-located pairs; none for separated sites |
| GPSDO TCXO | ±0.1 ppb envelope | — | ±0.4 at 1 s, ±0.15 at 10 s, ±0.05 at 100 s for one quiet fast-loop pair; ±2–3 at 1 s for one unshielded unit; ±0.2 at 100 s for slower-loop designs (derived) | Too tight below about 30–100 s; untested under ordinary draughts | Low to medium: one pair for one hour, one unit for two days |
| GPSDO XO or synthesised output | ±0.1 ppb envelope | — | ±1–5 at 1 s; inside ±0.1 only at about 1000 s for timing-grade receivers | Too tight at short windows | Low: no pair and no plain-XO unit measured |

Three cautions on reading the table.

- **A range is not a recommendation to adopt its upper end.** A wider
  allowance costs search and sensitivity, and the right trade depends on the
  receiver. The [implementations note](60-possible-implementations.md) lists
  ways to avoid paying the worst case all the time, such as declaring each
  end's state, a separate step allowance, and a default that covers a stated
  fraction of conditions with a wider fallback.
- **The upper ends are not worst cases.** Chamber ramps reach 128–620 ppb/s on
  AT crystals, and a ceramic resonator carried between environments would
  reach more. The model's fastest scenarios run at 9–10 °C/min, while the
  environments review's worst figures are 18–23 °C/min for thin equipment
  carried across a large temperature difference and 30 °C/min for a handset
  budget; at those rates the modelled figures would be two to three times
  higher. The table stops at conditions a station could plausibly meet.
- **Most of the ranges come from one or two units, a slope and an assumed
  temperature rate.** A single bench session per class, following the
  [measurement protocol](../../../_appraisal/oscillator/Fable-5.2/measurement-protocol.md),
  would move several cells more than anything in the literature does.

## Steps

No rate allowance represents a step. Those documented:

| Size | Where | Evidence |
| ---: | --- | --- |
| 1.85 ppb | Fan start, IC-9700 | Measured, one unit |
| 2–140 ppb | Digital compensation updates in TCXOs, three single units (the 2 ppb from one forum anecdote, cause not established; 50–140 ppb from one unit's plot) | Forum anecdote and single-unit reports; no datasheet specification found |
| 0.6 ppb every 10–40 s | One disciplined TCXO module while locked | Measured, one unit |
| 10 ppb typical, 1–100 ppb usual, 300 ppb peak | Micro-jumps in crystals and TCXOs; one patent states a 33 ppb screening limit | Secondary citation and patents; rates of occurrence poorly known |
| 40 ppb | A 12-bit-DAC disciplined VCXO design | Design arithmetic |
| 0.14 ppb per second up to 185 ppb | Correction quanta in two hobby GPS-corrected synthesiser kits | Manufacturer manuals; not measured |
| 0.6 ppb; 55 ppb per second; 120 ppb | Disciplined units at antenna loss, at restart and at one holdover exit | Measured, manual, anecdote |
| 83 ppb | Engaging reference synchronisation on an IC-9700, in one operation | Measured, one unit |
| about 90 ppb | Jumps in one low-cost TCXO, by ear | Anecdotal |
| 50–140 ppb | Compensation steps in one low-cost 10 MHz TCXO on a slow ramp | Community measurement, read from a plot |
| ±0.3 ppm | Chirps of one TCXO used as a satellite-LNB reference | Anecdotal |
| about 200 Hz at HF; 13.5 ppm | Synthesis error, and change after retuning, in Si4732-type receivers | Owners' reports |
| 0.1 ppm; 4.8 ppm | Output-load switching on a crystal-clocked and a ceramic-clocked microcontroller | Community measurement |
| 0.5–2.6 ppm over 1–3 °C | Activity-dip crossing in an uncompensated crystal: most units of one 40-unit lot; about 3 ppm in 3 or 4 of 32 units of another | Peer-reviewed for size and incidence; modelled as about 3–6 times the smooth rate with the operating point on the dip's flank; a crossing at 1 °C/min gives about 50 ppb/s by the physics review's arithmetic |
| 0.5–0.9 ppm | TCXO heating branch against cooling branch (hysteresis), ten units over −40 to 80 °C | Peer-reviewed; an offset between excursions, not an instantaneous step |

Sources for each are in the [mechanisms note](10-mechanisms-how-frequency-moves.md)
and the class notes.

## Window length

The planner applies one rate to any interval. Two things follow from the
evidence.

- **From 1 s to about 100 s a rate driven by ambient temperature is nearly
  constant**, so a single rate is a fair bound on the excursion there. As a
  bound on departure from a straight line it is not: for a 10 s word the
  single rate overstates the modelled departure 16 to 139 times for crystal
  trajectories and 3 to 5 times for TCXO trajectories. In the model a
  transmit duty cycle gives 14.7 ppb/s at 1 s and still 2.5 ppb/s averaged
  over 1000 s for a 0.7 ppm/°C crystal.
- **Self-heating onsets are front-loaded.** The two measured onsets found are
  fastest in their first seconds: an SDR board after key-up read 11.3 ppb/s
  at 10 s, 5.0 at 30 s, 4.3 at 60 s and 1.9 at three minutes (point readings
  off a rate plot), and a canned oscillator at power-on 2.5 ppb/s over its
  first 20 s and about 1 afterwards at room temperature, and at least 37 then
  1.5 and 0.5 at its cold extreme. The model uses one slow time constant for such events and
  understates their first ten to thirty seconds by about a factor of two. A
  single rate chosen from minute-scale averages will be too low for the first
  seconds of each transmission.
- **Beyond a few hundred seconds the single rate overstates the excursion.**
  Room cycling reverses every 7–30 minutes and a compensated part cannot leave
  its tolerance band. For a 1000 s word the model's true departure from a
  straight line is 1.6 to 15 times smaller than the single-rate charge in the
  three cases calculated (room cycling and transmit duty on a commodity
  crystal, transmit duty on a TCXO;
  [chord-bound calculation](../../../_appraisal/oscillator/Fable-5.2/excursion-mask/README.md)).
  Every review reports the same pattern in measured data: about 0.1 ppb/s
  over hours, 2–6 over tens of minutes, 13 or more over five minutes, and
  tens over two seconds.

For disciplined references the dependence runs the other way and more
steeply, because the short-window motion is noise.

## Static offset bounds

The request concerns slew, but three of the offset bounds the slew
percentages hang from are themselves doubtful.

- **Free-running clocks.** Crystal-referenced system and RF clocks fall within
  about ±100 ppm in every referenced measurement found; the largest is
  +105 ppm, on one hobby microcontroller board. Audio sample clocks do not: in
  the one GPS-referenced survey, as the free-running review tabulates it,
  3 of 21 audio paths (14 %) lie at +274 to +417 ppm, which look like
  synthesis-ratio errors, and ceramic-resonator boards lie at −761 to about
  −4000 ppm.
- **CB SSB.** One unit spans −12.5 to +19.6 ppm over temperature, and one
  owner reports +31 ppm, as above.
- **Disciplined references.** Standing offsets of 0.1–0.2 ppb in some units
  equal or exceed the whole ±0.1 ppb pairwise declaration.

## What would change these conclusions

In order of how much each would settle:

1. Frequency against time for two CB SSB radios and an ATS-type receiver
   through cold start, SSB-duty transmission and a slow temperature ramp.
   This class has no direct data at all.
2. A TCXO transceiver keyed for the modem's own word lengths, at its usual
   power, with the fan state logged. The existing traces are 5 minutes at
   10 W and 15 s segments at 75 W.
3. Any reference in a vehicle through sun, shade and air conditioning.
4. Two TCXO-class disciplined references against each other with 1 s and
   10 s peak statistics, and one through a draught and a temperature ramp.
5. The modem's own carrier estimate logged over a cabled pair of stations,
   which measures the pairwise quantity directly.

## Limits

- Pairwise figures are sums of single-unit figures. No measured distribution
  of pairwise slew exists for any class.
- The model's tiers are scenarios chosen from the environments review. They
  are not the planner's environments, and assigning a scenario to a planner
  tier is a judgement made in this note.
- The first-round reviews ran out of web-search allowance before the end; the
  second round searched again but not exhaustively. Several
  expected sources could not be opened. Each review lists what was not
  reached. A source not found is not evidence of absence.
- The comparison says what the evidence supports. It does not say what the
  receiver can afford, and no receiver experiment was run.

# Measuring frequency slew: a protocol for the six reference classes

12 December 2026 · test documentation · nothing in this file has been run except where it says so

The [research notes](../../../_ref/oscillator/Fable-5.2/README.md) show that published evidence fixes
the slew of the modem's reference classes only loosely, and for several classes and conditions not at
all. This file says how to measure it on real equipment so that a default can rest on the equipment
people use. It is written for someone with the radio or computer in question and, at most, a
GPS-disciplined reference. It is a proposal: a better procedure may exist, and the first runs will
show which parts are impractical.

## 1. What to measure

The planner needs to know how far the *relative* carrier and sample-clock frequency of a transmitter
and a receiver can move within a stated time. Record fractional frequency `y(t)` as often as the
method allows and report, for each run:

- **Excursion** `E(τ) = max over t of |y(t + τ) − y(t)|` for τ = 1, 3, 10, 30, 100, 300, 1000 and
  3000 s, as far as the run length and resolution allow.
- **Rate** `R(τ) = E(τ) / τ`. The value at the shortest resolved τ estimates the rate limit the
  planner uses today. A rate from a secant over minutes is only a lower bound on the rate over
  seconds, so always state τ.
- **Distribution**, where the run is long enough: the median and the 90th and 99th percentiles of
  `|y(t + τ) − y(t)|` at each τ beside the maximum. A default may be set to cover a stated fraction
  of the time, and only a distribution allows that.
- **Rate of change of rate**, where the method resolves it: the largest
  `|y(t + τ) − 2·y(t) + y(t − τ)| / τ²` at τ = 10 and 30 s. Thermal drift is smooth, and a receiver
  that tests straight-line hypotheses is affected by how fast the rate changes, not by the rate
  itself ([chord-bound calculation](excursion-mask/README.md)). The only published figures found
  are 0.03–0.08 ppb/s² read from two transceiver traces and about
  0.25–0.4 ppb/s² derived from one SDR board's first thirty seconds after
  key-up.
- **Noise floor** of the method at each τ, measured with the device replaced by a second reference
  or estimated from the fit residuals. An excursion below about three times the floor is unresolved
  and is reported as "below x".
- **Steps.** Any change faster than the method's resolution (a relock, a correction step, a
  micro-jump) is listed separately with its size and is not converted to a rate.
- **Conditions**: unit, serial or age, supply, time since power-on, what was done to it and when,
  and a temperature as close to the reference oscillator as can be had without disturbing it.

`E(τ)` across τ is worth more than any single rate. A fast, small wobble and a slow, large warm-up
give the same one-second rate bound very different meanings for a word of 10 s and a word of an
hour, and only the curve shows which one a device has.

An Allan deviation may be reported as well. It does not replace `E(τ)`: it is an average over the
run and says nothing about the largest change.

## 2. Ways to measure, cheapest first

| # | Set-up | Measures | Resolution to expect | Status in this pass |
| --- | --- | --- | --- | --- |
| A | [Clock pair in one PC](host-clock-pair/README.md): RTC seconds against the unsteered system counter | Two free-running crystals against each other | 0.1 ppm in 60 s; 2 ppb/s over 60 s | Run on one laptop |
| B | GPS receiver's pulse-per-second fed to a sound-card input; time each pulse in samples | Audio sample clock against GPS | About a microsecond per pulse, so 0.01 ppm in 100 s | Not run; the method is the long-standing one used by Spectrum Lab users |
| C | Receiver tuned to a carrier from a GPS-disciplined source on the bench (signal generator, or a small disciplined beacon into an attenuator); track the audio tone's phase | Receiver's whole frequency chain plus its sample clock | Limited by the source: 1 ppb or better at 1 s for a good source | Not run |
| D | Transmitter into a dummy load and attenuator; record with a GPS-disciplined SDR; track carrier phase | Transmitter's chain, including the key-down transient | As C | Not run |
| E | Two complete stations joined by a cable and attenuators; the receiver's own carrier estimate against time | The pairwise quantity the planner bounds, directly | Set by signal-to-noise ratio and the modem's estimator | Not run; needs a logging mode in the modem |
| F | Two disciplined references into a mixer or a two-channel recorder; relative phase | A pair of GPS-disciplined references | 1e-11 at 1 s is achievable with a phase method | Not run |
| G | [Public WSPR spots](wspr-drift/README.md) | The amateur population, two-minute linear drift, censored | A reported 1 means at least 0.24–1.9 ppb/s on 3.5–28 MHz (decoder truncation) | Run on four weeks of 2026 |

Off-air standard-frequency signals are tempting for C. Over a sky-wave path the ionosphere moves the
received carrier by tenths of a hertz or more, which at 10 MHz is tens of ppb, so they cannot
separate a receiver's own slow drift from the path's. Use them only by ground wave or not at all.

Set-up E deserves emphasis. It needs no reference, uses the user's actual pair of stations, and
yields the number the planner asks for. It cannot say which station moved and it is blind to what
the two share, which for a pair of similar radios in one room may be much of the room's effect. So
separate the stations thermally as they would be in use.

## 3. Disturbances to apply

Each is one of the situations the project named. Apply one at a time, starting from a settled state,
and continue for at least three of the device's apparent time constants.

Three points from the oscillator-testing literature apply
([physics review, section 6](../../../_ref/oscillator/Fable-5.2/reviews/review-quartz-thermal-physics.md)).
A precision source has more than one thermal time constant, so wait at least twice the longest one
before calling a state settled. Record whether air is moving, because a fan changes both the time
constants and the apparent response. And the ramp used for datasheet figures, 0.5 °C/min or steps
of 2 °C with settling, is quasi-static: it measures slope and hysteresis and says nothing about
faster changes, so the fast disturbances below cannot be replaced by scaling a datasheet number.

| Disturbance | How | Record |
| --- | --- | --- |
| Cold start | Power on after at least four hours off at room temperature | From the first second for 90 minutes |
| Settled room | Leave alone, doors closed | Four hours or more, including at least a few heating or cooling cycles of the building |
| HVAC | Place in the path of a supply vent, then out of it | Air temperature at the device every 10 s |
| Neighbouring equipment | Put next to or on top of a PC or power supply; change that equipment's load | The neighbour's exhaust temperature |
| Cooling airflow | Desk fan at a fixed distance, ten minutes on and ten off, three cycles | Fan times |
| Sun and cloud | Window sill or outdoor box on a day of broken cloud; then shade it deliberately | Enclosure temperature, sky notes or irradiance |
| Vehicle | Parked in sun, then in shade; engine and air conditioning started after a hot soak; winter cold start | Cabin and device temperature |
| Transmit duty | The modem's own patterns: one long word; WSPR-like two minutes in ten; 15 s on, 15 s off; ten minutes continuous | Power level, fan state |
| Supply | Battery to charger and back; engine start; a deliberate one-volt change | Supply voltage |
| Humidity | Record relative humidity throughout; a deliberate change only if a safe way exists (a room dehumidifier cycling) | Relative humidity |
| Handling | Pick up, tilt and set down a portable device | Times |

## 4. How many units and runs

Unit-to-unit spread is the largest unknown in the published evidence. A default that rests on one
unit is a guess about the others.

- Predeclare the classes, units, disturbances, run lengths and the statistic before measuring.
- Start with the cheap screen on every unit to hand: cold start and settled room, one run each.
- Add the costly disturbances only for the classes and units where the screen shows the allowance is
  in doubt.
- Three units of a class give a first idea of spread; fewer must be reported as such. Repeat a
  disturbance at least once on one unit to see run-to-run scatter.
- Stop when the largest observed `R` at the shortest resolved τ, over all units and repeats, has
  not grown in the last three runs, or when it has passed the allowance being tested. Either way
  report all runs, including the ones that showed nothing.

## 5. Reporting

One table per unit and disturbance: `E(τ)` and `R(τ)` at each τ with the noise floor beside it,
steps listed separately, the temperature change and its rate, and a one-line description of the
unit. One summary per class: the largest `R(τ)` at each τ over all units and the unit that set it.
State what was not tested.

Keep raw phase or timing records with their provenance beside the scripts that reduce them, as
measurement data.

## 6. Reading the result against the planner's allowance

The planner's present number for a class and environment is a rate limit that the relative carrier
may not exceed over any interval, however short. A measurement supports it if `R(τ)` at the shortest
resolved τ, summed over the two stations that would be paired, stays below it with a margin that
reflects how few units were measured. A measurement contradicts it if a single credible run exceeds
it. A measurement that cannot resolve rates near the allowance says nothing either way, and should
be reported as such.

Because the two stations' movements can have opposite signs, add the two stations' rates when they
are independent. Do not add them when both follow the same reference.

## 7. What this protocol does not cover

- Start-up, loss of lock and holdover of disciplined references, which need their own state-by-state
  measurement.
- Propagation: common Doppler and Doppler spread are separate allowances in the planner.
- Phase noise at offsets above about 1 Hz, which the planner treats as phase diffusion.
- Ageing over weeks, which moves the offset and not the rate that matters within a word.

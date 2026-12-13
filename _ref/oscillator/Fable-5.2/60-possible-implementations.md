# Possible implementations for oscillator slew defaults

12 December 2026 · Options only. Nothing in this note is implemented, simulated
in a receiver or tested on hardware. Each option is a direction the evidence
points to, with what it would need and how it could fail. Better designs than
any listed here may exist, and some that are not listed are named at the end.

The evidence is in the other notes of this pass, indexed in the
[README](README.md). Candidate numbers are in
[allowances against the evidence](50-allowances-against-the-evidence.md); this
note is about the form the declaration could take.

## What the planner does now

The Matrix Modem link planner holds one table
([`src/matrix/link_plan.cpp`](../../../src/matrix/link_plan.cpp), `reference_slew`;
described in [the Matrix Modem guide](../../../docs/matrix-modem.md#carrier-slew-without-a-prescribed-shape)).
Each cell is a percentage of the reference's declared pairwise offset and an
interval, and the planner divides one by the other to get a single rate.

| Reference | Declared pairwise offset | Steady room | Indoor HVAC (Auto) | Rapid thermal change |
| --- | ---: | ---: | ---: | ---: |
| Free-running crystal | 100 ppm | 1 % / 5 min = 3.3 ppb/s | 4 % / 5 min = 13 ppb/s | 20 % / 5 min = 67 ppb/s |
| CB SSB / ATS Mini V4 | 40 ppm | 2 % / 5 min = 2.7 ppb/s | 10 % / 5 min = 13 ppb/s | 20 % / 5 min = 27 ppb/s |
| IC-7100 | 1 ppm | 10 % / 5 min = 0.33 ppb/s | 30 % / 5 min = 1.0 ppb/s | 50 % / 1 min = 8.3 ppb/s |
| GPSDO XO, locked | 0.0001 ppm | 100 % / 15 s = 0.0067 ppb/s | 100 % / 1 s = 0.1 ppb/s | 100 % / 0.25 s = 0.4 ppb/s |
| GPSDO TCXO, locked | 0.0001 ppm | 100 % / 30 s = 0.0033 ppb/s | 100 % / 2 s = 0.05 ppb/s | 100 % / 0.5 s = 0.2 ppb/s |
| GPSDO OCXO, locked | 0.0001 ppm | 100 % / 60 s = 0.0017 ppb/s | 100 % / 10 s = 0.01 ppb/s | 100 % / 2 s = 0.05 ppb/s |

The rate `S` is then used as a limit on how fast the carrier may move, with no
shape prescribed. For a word of duration `T`, an ordinary waveform is charged
up to `S·T/2` around its mid-point, and the guarded receiver is charged a
departure of up to `2·S·T·u·(1−u)` from the chord between a word's end-point
hypotheses. A measured override in Hz/s replaces the table.

That representation carries six assumptions. The evidence bears on each.

| Assumption in the current form | What the evidence says | Where |
| --- | --- | --- |
| Rate scales with the declared tolerance | A tolerance barely limits local slope. A "±20 ppm" crystal can be as steep as a "±200 ppm" one, and a clock labelled only by tolerance may be a tuning fork or ceramic resonator, which are steeper than any AT crystal | [Mechanisms](10-mechanisms-how-frequency-moves.md) |
| One rate serves every window length | Measured rates grow as the window shrinks, from about 0.1 ppb/s over hours to tens of ppb/s over two seconds. Drift driven by ambient temperature holds its rate from 1 s to about 100 s and then flattens; the two measured self-heating onsets are about 2.5 times faster in their first 10–20 s than later (25 times or more for one oscillator at its cold extreme); noise-like wander of disciplined references rises steeply at short windows | [Statistics, standards and search practice](40-statistics-standards-and-search-practice.md) |
| The room is the condition that matters | For radios the operating state matters more: warm-up, and above all the station's own transmitter or processor heating its reference | [Environments](20-environments-and-temperature-rates.md), [TCXO transceivers](31-tcxo-transceivers.md) |
| Both ends are alike | The two ends sit in different environments and add. One end may be transmitting and self-heating while the other only receives | [Environments](20-environments-and-temperature-rates.md) |
| Motion is continuous | Steps exist in every class: compensation steps and micro-jumps in TCXOs, correction steps in disciplined references, reference-synchronisation steps in at least one transceiver | [Mechanisms](10-mechanisms-how-frequency-moves.md), [GPS-disciplined references](32-gps-disciplined-references.md) |
| A locked GPSDO pair stays inside ±0.1 ppb | Supported at 1–10 s only for long-loop OCXO or rubidium units in a quiet room. The one TCXO-class pair with data is outside it in 24 % of one-second averages, 0.8 % of ten-second averages and none at 100 s. No receiver-synthesised output with data meets it below about 1000 s | [GPS-disciplined references](32-gps-disciplined-references.md) |

## Options

The options are ordered from the smallest change to the largest. They are not
exclusive, and none changes the transmitted format: all act in the planner, the
receiver's search, or the station's set-up.

### 1. State each default directly as a rate, with its basis

**Idea.** Keep the table's shape (class by environment, one rate per cell) but
store each cell as a rate in ppb/s with a recorded basis, instead of a
percentage of the tolerance and an interval.

**Why.** The percentage form implies a physical link between tolerance and
rate that the physics does not support. It also makes a change to the declared
offset silently change the slew. A direct rate can be compared with a
measurement without conversion.

**Needs.** Values, which the [allowances note](50-allowances-against-the-evidence.md)
proposes with a confidence level for each cell.

**Could go wrong.** It fixes the bookkeeping only. A single rate per cell still
over-covers long words and can under-cover the first seconds of a thermal
event.

### 2. Declare each end separately and add

**Idea.** Let each station declare its own reference and conditions, and form
the pairwise figure as the sum of the two ends' rates (and of their step
allowances), instead of one pairwise declaration shared by both stations.

**Why.** Real links are asymmetric: a disciplined base station and a portable
radio, a transmitting end that is heating and a receiving end that is not.
The pairwise form forces the worse end's class on both or hides it.

**Needs.** A convention for how one station learns the other's declaration.
The present rule, that both stations use the same declarations, already
requires agreement out of band.

**Could go wrong.** Summing two worst cases is conservative when the two ends
move in the same direction (two stations warming up together). Adding in
quadrature would be less conservative but is only justified for independent
noise-like wander, not for thermal ramps of unknown sign.

### 3. Split classes where the evidence differs by an order of magnitude

**Idea.** Divide two of the present classes:

- "Free-running crystal" by resonator type: an AT-cut megahertz crystal, a
  clock derived from a 32.768 kHz tuning fork, a ceramic resonator, a MEMS
  oscillator.
- "GPSDO" by how it is disciplined: a receiver-synthesised or short-loop
  output, against a long-loop phase-locked oven oscillator. The oscillator
  named on the label is the weaker guide: a low-cost oven unit with a crude
  loop measured worse than a small TCXO-based unit beside it.

**Why.** Within each present class the supported rates differ by one to three
orders of magnitude, so one row cannot be both safe and useful. The
[thermal model](../../../_appraisal/oscillator/Fable-5.2/thermal-slew/README.md)
gives a ceramic resonator more than ten times the slew of any crystal for the
same disturbance; the GPSDO review finds receiver-synthesised outputs two to
three orders of magnitude noisier at 1 s than a long-loop OCXO.

**Needs.** A user can usually tell a GPSDO's type. Most users cannot tell what
resonator clocks their sound card, so the default for an unidentified clock
would have to be the pessimistic one, or be measured (option 9).

**Could go wrong.** More rows mean more ways to pick the wrong one.

### 4. Add operating state: warm-up and transmit duty

**Idea.** Add inputs for time since switch-on and for transmit duty, applied
per end. A transmitting station's reference gets a self-heating term for a
stated time after each key-down; a receiving station's does not.

**Why.** The fastest measured thermal rates in every radio class with
measurements (none exist for CB SSB) come from the radio heating itself: the first seconds to minutes of transmission, fan
switching, and warm-up from cold. Room conditions set the floor, not the peak.
Published key-down curves decay roughly exponentially with time constants of
tens of seconds to minutes.

**Needs.** Per-class self-heating figures. They exist for a handful of radios
only (one IC-705, one IC-9700, the QDX, low-power modules) and for no CB SSB
transceiver.

**Could go wrong.** Transmit heating depends on power level, duty and layout,
and one unit of one model is thin support for a class figure. A default that
assumes a station has warmed up will be wrong for the first contact of a
session.

A stronger form would give the receiver a family of expected shapes for a
key-down transient (an exponential approach with a range of amplitudes and time
constants) to try first. That conflicts with the planner's deliberate choice
not to prescribe a shape, so it could only order the hypotheses, never exclude
any.

### 5. Physically parameterised presets

**Idea.** Derive each rate from two declared quantities per end: the
reference's local temperature slope (ppm/°C) and the temperature rate at the
resonator (°C/min), plus the self-heating term of option 4. The class supplies
the slope range and the environment supplies the temperature rate.

**Why.** That is how the phenomenon works, and the two halves have separate
evidence: slopes from datasheets and measured lots, temperature rates from
building, vehicle and outdoor studies. It makes each default auditable, and a
user who knows either quantity for their own station can enter it.

**Needs.** The temperature rate *at the crystal*. No published measurement of
it was found for any PC, laptop, phone or transceiver; every figure is an air
or board measurement carried inward through an assumed lag.

**Could go wrong.** The product hides the three effects a slope cannot
represent: sensor-lag transients in TCXOs, activity dips, and steps. It also
invites false precision, since both factors are ranges a decade wide.

### 6. Replace the single rate by an excursion mask

**Idea.** Declare, for each class and condition, the largest frequency change
over a window as a function of the window length, `E(τ)`, in place of the
single constant `S`. A simple form has three parts: a step allowance, a rate
for short windows, and a ceiling for long ones.

**Why.** It is the description the evidence is naturally expressed in, and the
one synchronisation standards already use for time error. It lets the
short-window figure be as high as self-heating and noise require without
charging long words for a rate that cannot be sustained.

The planner's chord bound generalises exactly. For a word of duration `T`, the
departure from the chord at fraction `u` is at most
`(1−u)·E(u·T) + u·E((1−u)·T)`, which reduces to the present `2·S·T·u·(1−u)`
when `E(τ) = S·τ`. The derivation and a numerical check are in the
[chord-bound calculation](../../../_appraisal/oscillator/Fable-5.2/excursion-mask/README.md)
(theoretical). On eight trajectories from the theoretical thermal model the
mask bound is 1.2 to 12 times smaller than the single-rate bound for 1000 s
words. For words of 100 s or less it is no smaller, except for the modelled
TCXO, whose sensor-lag transient is brief (a factor of two at 100 s).

**Needs.** Mask values per class, which means measurements reported as
excursion against window, not as one drift figure. The
[measurement protocol](../../../_appraisal/oscillator/Fable-5.2/measurement-protocol.md)
is written to produce them. The planner would need the mask wherever it now
uses `S`.

**Could go wrong.** The benefit is for long words and bounded excursions. On a
sustained ramp, as in a vehicle, a mask is no better than a rate. A mask with
several parameters per cell is harder to declare and to explain than one
number.

**A related refinement: a curvature limit.** Thermal drift is smooth, because
the temperature that drives it has a time constant of tens of seconds or more.
A chord already removes any constant rate, so what is left inside a short word
is curvature. On the theoretical thermal trajectories the true departure from
the chord for a 10 s word is 16 to 139 times below the single-rate bound
for the crystal trajectories and 3 to 5 times for the two TCXO trajectories, and a limit on the rate of change of rate captures that.
It is fragile: one step, a compensation update or receiver noise breaks it. The
only measured figures found are 0.03–0.08 ppb/s² at thermal events, read from
two transceiver traces by the TCXO review, and about 0.25–0.4 ppb/s² in the
first thirty seconds after key-up of one SDR board, whose rate read 11.3, 7.5 and 5.0 ppb/s at 10, 20 and 30 s
on a rate plot [derived from the radio-trace review's readings]. No class has statistics. It is
recorded here as something to measure, and at most as a way to order
hypotheses. Using it to exclude hypotheses would create exactly the kind of
abrupt failure the project prefers to avoid.

### 7. A separate step allowance

**Idea.** Carry frequency steps as their own declared quantity per class: a
size, and an expected spacing. Do not fold them into the rate.

**Why.** A step has no rate. Folding a 10–20 ppb micro-jump into a per-second
rate either understates it (it happens in milliseconds) or inflates the rate
for all the time between jumps. The search fields surveyed in the statistics
review handle jumps separately from drift for this reason.

**Needs.** Step sizes and rates of occurrence. Sizes are documented for a few
mechanisms: about 0.6 ppb correction steps in one disciplined TCXO module,
digital compensation steps of 2 ppb (one anecdote) to 50–140 ppb (one unit's plot), micro-jumps in GNSS-grade TCXOs of
10 ppb typically and 1–100 ppb usually with 300 ppb quoted as a peak, an
83 ppb reference-synchronisation step in one transceiver. How often they
occur is mostly undocumented.

**Could go wrong.** How a receiver should treat a step (widen the search,
re-acquire, or erase the affected word) is a receiver design question this
research does not answer.

### 8. Quantile defaults with a stated outage, and a wider fallback

**Idea.** Choose each default to cover a stated fraction of stations and time,
say so, and give the receiver a wider tier to fall back to when the default
fails.

**Why.** No hard bound exists for noise-like wander, and none of the fields
surveyed sets one all-environment limit. The WSPR census shows why a single
figure is awkward: on 14 MHz about 59 % of transmitting station-weeks never report drift of
0.48 ppb/s or more, while about 5 % report it on nine spots in ten. A default set for the worst
twentieth charges everyone else; a default set for the median fails that
twentieth every time.

**Needs.** Distributions, not ranges. The
[WSPR census](../../../_appraisal/oscillator/Fable-5.2/wspr-drift/README.md)
gives one for transmitters over 110 s windows, censored at the decoder's search
limit. Nothing comparable exists for shorter windows or for receivers alone.

**Could go wrong.** A fallback tier costs processing, and automatic mode's
first duty is the receiver's computational ceiling. How extra hypotheses are
evaluated is outside this note; the project's standing direction is to place
them inside the decode, not to repeat the decode around them. A stated outage
is only honest if the distribution behind it is representative, and the census
population is self-selected.

### 9. Measure instead of assume

**Idea.** Three forms, in increasing reach:

- A station tool that measures the local reference against a better one (GPS
  time, a standard-frequency carrier, network time for a computer clock) over a
  session and reports its excursion mask, to be entered as the existing
  override or as a per-station declaration.
- A logging mode in which the modem records the pairwise carrier trajectory it
  actually tracked on successful decodes, so that a link accumulates its own
  measured mask.
- Temperature-aided prediction, where a station that can read a temperature
  near its reference uses it to anticipate drift.

**Why.** Unit-to-unit spread within a class is larger than the difference
between adjacent classes, so a measured station is worth more than a refined
class default. The disagreement found in this pass makes the point: the
literature puts PC clocks under HVAC at no more than about 1.6 ppb/s, while
this laptop's clock pair moved at up to 26–66 ppb/s over 60–300 s windows (139 over 30 s) under ordinary load changes
([clock-pair run](../../../_appraisal/oscillator/Fable-5.2/host-clock-pair/README.md)).

**Needs.** A reference the station can trust more than its own, and enough
resolution: the clock-pair method resolves about 2 ppb/s over 60 s windows
and could not say which of its two crystals moved. Link-learned trajectories
exist only where decoding already succeeds, so they cannot show what was
missed.

**Could go wrong.** A measurement on a quiet evening understates a hot
afternoon. A learned mask must only ever widen the default without review,
never narrow it.

### 10. Describe disciplined references by noise and envelope

**Idea.** For locked GPS-disciplined classes, replace the thermal-style rate
with what the measurements actually characterise: a frequency-deviation figure
at stated averaging times, a pairwise envelope that depends on the class, and
a step allowance; and treat warm-up, holdover and re-lock as separate states.

**Why.** At 1–100 s a locked unit's frequency error is dominated by satellite
timing noise passed by its loop, by correction quantisation and by receiver
effects, not by temperature. The declared rates for these classes can only
describe bounded wander inside the envelope: a sustained ramp at the
steady-room rate would cross the envelope's half-width in 15–60 s. The one
TCXO-class pair with data exceeds its declared steady rate 27 times at
one-second resolution and is inside it from about 30 s, so a rate without an
averaging time says little. One receiver family's documentation allows up to
30 ppb/s of deliberate steering while pulling in or re-locking, which is 75
to 18,000 times the declared rates [derived: 30 ÷ 0.4 and 30 ÷ 0.0017]. (A
figure of 3 ppb/s for another receiver, used in an earlier draft of this
note, rests on a secondary source only.)

**Needs.** More pair measurements of TCXO- and XO-based units. One exists: two
different small TCXO-class units for one hour, antenna arrangement not
stated. No pair of plain-crystal or receiver-synthesised units was found, and
no pair at separate sites. The other pair figures in hand are from co-located
OCXO or rubidium units, mostly on a shared antenna.

**Could go wrong.** A noise description assumes stationarity, which a unit
with a marginal antenna or a default short loop in a draught does not have.

### 11. Thermally driven simulation beside the worst-case test

**Idea.** In test suites, drive the simulated oscillators with temperature
scenarios through class frequency–temperature laws, as the theoretical thermal
model does, alongside the existing worst-case rate-limited trajectories.

**Why.** A rate-limited adversary shows that the receiver survives the declared
bound. It does not show how the receiver performs on the smooth, mostly
one-directional drift that real stations produce, which is where typical
sensitivity and processing cost are decided.

**Needs.** The same parameter tables as option 5, and agreement with the
channel-model contract for simulated paths.

**Could go wrong.** A simulation built from this pass's theoretical model
inherits its assumed thermal lags. It would describe the model, not the
world, until measured trajectories replace the scenarios.

## How the options relate

| Option | Changes | Depends on new measurements? | Main risk |
| --- | --- | --- | --- |
| 1 Direct rates | Table contents | No | Cosmetic if done alone |
| 2 Per-end declaration | Planner inputs | No | Over-conservative sums |
| 3 Split classes | Table rows | Partly | Wrong row chosen |
| 4 Operating state | Planner inputs | Yes, per class | Thin per-model data |
| 5 Physical presets | Planner inputs | Yes, temperature at the crystal | False precision |
| 6 Excursion mask | Planner bound and table | Yes, masks per class | Complexity; no gain on sustained ramps |
| 7 Step allowance | Planner and receiver | Yes, step statistics | Receiver handling undefined |
| 8 Quantile and fallback | Defaults and receiver search | Yes, distributions | Processing cost; unrepresentative data |
| 9 Measurement | Station tooling, logging | It is the measurement | Unrepresentative sessions |
| 10 Noise and envelope for GPSDO | GPSDO rows | Yes, pair data | Non-stationary units |
| 11 Thermal simulation | Test suites | No, but improves with them | Model mistaken for reality |

Options 1 to 3 can be done from the evidence in hand. Options 4 to 8 and 10
each need measurements that do not exist yet for the classes of interest, and
option 9 is the way to get them.

## What this note does not establish

- No option has been simulated in a receiver. The effect of any of them on
  sensitivity, processing cost or the computational ceiling is unknown.
- The chord-bound calculation is exact mathematics on theoretical
  trajectories. It shows what a declaration would permit a receiver to
  assume, not what a receiver would gain.
- The options were derived from literature and from two small data checks
  made in this pass. They were not reviewed against the receiver's present
  internals beyond the planner's documented bounds, and some may be awkward or
  redundant there.

Directions not explored here, any of which may be better:

- Tracking the carrier instead of bounding it: a state-space or hidden-Markov
  path search over frequency, as used for wandering tones in continuous
  gravitational-wave searches, with the oscillator model supplying transition
  probabilities in place of a hard limit.
- Using the modem's own known symbols or its Helper signal to estimate drift
  before the data search, so that the declared allowance only has to cover the
  residual.
- Two-way exchange of measured drift between stations, so that each end's
  contribution is known instead of declared.
- A wander description in the frequency domain (a spectrum or structure
  function) from which masks for any word length could be derived.

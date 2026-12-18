# Theoretical calculations for the satellite Doppler pass

17 December 2026 · theoretical, not measurements · standard-library Python,
run as `python3 -I <program> > <program>.out.txt`

These programs give reference values for the notes in the
[parent directory](../README.md). Each prints its assumptions at the top of its
output. None uses the elements of a real satellite: the orbit classes are
round-number examples, and the "-like" names say only which satellite's orbit
an example resembles. None includes the atmosphere, a transponder's oscillator,
a radio, or noise.

They are research material under the repository's
[theoretical-calculation rule](../../../../docs/development.md#theoretical-calculations):
keep them when an implementation later reproduces their tables, and replace one
only with a corrected or extended calculation that carries its values forward.

| Program | Question | Output |
| --- | --- | --- |
| [`doppler_pass_kinematics.py`](doppler_pass_kinematics.py) | How large are the Doppler shift, its rate and the rate's own rate of change over a pass, by orbit height and pass elevation? What does a word of a given length see with no compensation, and what is left after a prediction whose timing is wrong? How far does the predicted curve move for 1 km and 1 s errors? | [`.out.txt`](doppler_pass_kinematics.out.txt) |
| [`tone_loss_under_residual_doppler.py`](tone_loss_under_residual_doppler.py) | How much of one tone's energy does a rectangular detector lose to a static frequency error, to a drift across the tone, and to a correction applied in steps? | [`.out.txt`](tone_loss_under_residual_doppler.out.txt) |
| [`shared_visibility.py`](shared_visibility.py) | How often, and for how long, do two stations a given distance apart see the same satellite at once, and how long is the wait between such windows? | [`.out.txt`](shared_visibility.out.txt) |
| [`residual_budget_by_situation.py`](residual_budget_by_situation.py) | With both stations correcting their own hop from a prediction, what offset and drift are left at the receiver in situations from moderate to worst, term by term? How large may the timing error be before a word of each tone length moves half a tone spacing? | [`.out.txt`](residual_budget_by_situation.out.txt) |

The link budget is not here. It depends on documented and assumed transponder
figures and is computed with its sources in
[`review-link-budget-and-operating-rules-linkbudget.py`](../reviews/scripts/review-link-budget-and-operating-rules-linkbudget.py),
beside the [review](../reviews/review-link-budget-and-operating-rules.md) that
explains each input. The other reviews' scripts in
[`../reviews/scripts/`](../reviews/scripts/) check formulas from the literature
against independent simulations; where they overlap these programs they use
different code and slightly different assumptions, so agreement between them
is a check and small differences are expected.

## Assumptions common to the kinematics

- Two-body Keplerian motion. No drag, no J2 in `doppler_pass_kinematics.py`;
  secular J2 drift only in `shared_visibility.py`, where it sets which passes
  occur.
- Spherical Earth of radius 6371.0 km rotating at the sidereal rate; observer
  at sea level with a clear horizon.
- First-order Doppler, shift = −f · (range rate) / c. The second-order term is
  of order v²/2c² ≈ 3 × 10⁻¹⁰ (about 0.1 Hz at 435 MHz) and is not included.
- No light-time correction. Range and range rate are taken at one instant; the
  one-way delay of 1.4 to 15 ms would move the curve by that much in time,
  which at the largest rate below is about 0.3 Hz at 435 MHz.
- No ionospheric or tropospheric contribution to the Doppler.

## Headline values

All for an observer at 40° N, one-way. Each figure is the larger of two
results: the largest found in a seven-day ensemble of passes, and a
constructed pass exactly overhead (Table 2b), at perigee for the elliptical
examples. A week's ensemble need not contain the worst geometry. They scale in
proportion to carrier frequency.

| Orbit example | Largest range rate | Shift at 145.9 MHz | Shift at 435.1 MHz | Largest rate at 145.9 MHz | Largest rate at 435.1 MHz | Largest second derivative at 435.1 MHz |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 400 km circular, 51.6° | 6.94 km/s (23.1 ppm) | ±3.38 kHz | ±10.07 kHz | 62 Hz/s | 185 Hz/s | 2.85 Hz/s² |
| 500 km circular, 97.4° | 7.14 km/s (23.8 ppm) | ±3.47 kHz | ±10.36 kHz | 53 Hz/s | 159 Hz/s | 2.03 Hz/s² |
| 600 km circular, 97.8° | 6.99 km/s (23.3 ppm) | ±3.40 kHz | ±10.14 kHz | 43 Hz/s | 129 Hz/s | 1.35 Hz/s² |
| 800 km circular, 98.6° | 6.71 km/s (22.4 ppm) | ±3.27 kHz | ±9.74 kHz | 31 Hz/s | 92 Hz/s | 0.70 Hz/s² |
| 800 × 1320 km (FO-29-like), at perigee | 6.83 km/s (22.8 ppm) | ±3.32 kHz | ±9.91 kHz | 32 Hz/s | 95 Hz/s | 0.75 Hz/s² |
| 1175 × 1510 km (RS-44-like), at perigee | 6.16 km/s (20.6 ppm) | ±3.00 kHz | ±8.94 kHz | 19 Hz/s | 56 Hz/s | 0.28 Hz/s² |
| 1450 km circular (AO-7-like) | 5.93 km/s (19.8 ppm) | ±2.89 kHz | ±8.60 kHz | 14 Hz/s | 43 Hz/s | 0.17 Hz/s² |
| 5800 km circular (MEO) | 2.87 km/s (9.6 ppm) | ±1.40 kHz | ±4.16 kHz | 1.3 Hz/s | 3.9 Hz/s | 0.003 Hz/s² |
| 300 × 2000 km, at perigee | 7.59 km/s (25.3 ppm) | ±3.70 kHz | ±11.02 kHz | 98 Hz/s | 293 Hz/s | 6.5 Hz/s² |
| 250 × 6000 km, at perigee | 8.34 km/s (27.8 ppm) | ±4.06 kHz | ±12.10 kHz | 141 Hz/s | 421 Hz/s | 12.3 Hz/s² |

Inclination matters through the Earth's rotation. The 400 km example is a
prograde 51.6° orbit, for which the ground moves partly with the satellite;
the closed form with rotation ignored gives 138.5 m/s², which is 201 Hz/s at
435.1 MHz, against the 185 Hz/s computed here, and a retrograde orbit at that
height would exceed the closed form slightly, as the 500–800 km
sun-synchronous examples do by about 2 %.

The last two rows are low-perigee elliptical orbits of the self-disposing kind
that the project's future-work notes imagine for simple transponder satellites.
No amateur linear transponder flies in such an orbit today. They show how far
the dynamics grow when a fast perigee passes close overhead: 1.8 and 2.6 times
the rate, and 3.2 and 6.1 times the second derivative, of a 500 km circular orbit.
Away from perigee the same orbits are far gentler; the seven-day ensembles for
these examples at 40° N, which never caught perigee overhead there, peaked at 164 and
130 Hz/s at 435 MHz.

The shift is largest near the horizon and nearly the same for every pass that
rises well above it. The rate and its derivative are largest at closest
approach and depend strongly on how high the pass is: a pass peaking at 10–20°
has roughly 40 % of the overhead rate and under 20 % of the overhead second
derivative (Table 1 of the output).

**Through a linear transponder with both stations at one place**, the two hops
combine. For an inverting transponder the received shift is that of a carrier
at the difference of the two bands (289.2 MHz for a 145.9/435.1 MHz pair): the
uplink shift partly cancels the downlink shift. For a non-inverting transponder
it is the sum (581 MHz for that pair; 175.4 MHz for a 145.9 MHz uplink and
29.45 MHz downlink). With the stations apart, each hop has its own range rate
and the two do not cancel in general.

**Time scale and delay.** The whole signal is compressed or stretched by the
same fraction as its carrier: up to ±24 ppm one way and ±48 ppm through a
transponder. One-way delay runs from 1.4 ms (400 km overhead) to 15 ms
(1500 km at the horizon), and 19–35 ms for the 5800 km example.

**With no compensation**, a 5.12 s word at 435 MHz on a 500 km overhead pass
moves 814 Hz, and departs from the best straight line by 4.3 Hz; a 12.8 s word
moves 2.03 kHz and departs from a line by 27 Hz and from a parabola by 1.8 Hz.
On the RS-44-like orbit the same 12.8 s word moves 678 Hz and departs from a
line by 3.4 Hz (Table 3; an earlier edition of this summary gave 503 Hz and
2.0 Hz, from a lower pass of that orbit, and is corrected here). On the 250 × 6000 km example at perigee it moves
5.27 kHz and departs from a line by 163 Hz and from a parabola by 24 Hz.

**After a prediction whose timing is wrong by δt**, the residual is close to a
constant offset of (rate × δt) inside one word, plus a drift of (second
derivative × δt):

| Timing error | Residual offset, 500 km overhead, 435 MHz | Residual drift | Residual offset, RS-44-like, 435 MHz (the ensemble's 87° pass of 53 Hz/s; the constructed overhead pass at perigee, 56 Hz/s, is 5 % more) | Residual drift |
| ---: | ---: | ---: | ---: | ---: |
| 0.02 s | 3.2 Hz | 0.04 Hz/s | 1.1 Hz | 0.005 Hz/s |
| 0.1 s | 15.9 Hz | 0.20 Hz/s | 5.3 Hz | 0.025 Hz/s |
| 0.3 s | 47.7 Hz | 0.61 Hz/s | 15.9 Hz | 0.076 Hz/s |
| 1 s | 159 Hz | 2.0 Hz/s | 53 Hz | 0.25 Hz/s |
| 3 s | 477 Hz | 6.1 Hz/s | 159 Hz | 0.76 Hz/s |
| 10 s | 1586 Hz | 20 Hz/s | 529 Hz | 2.5 Hz/s |

An earlier edition of this table gave the RS-44-like column for a lower pass of
39 Hz/s (39 Hz and 0.15 Hz/s per second of timing error); the figures above
are those of the output file.

On the 250 × 6000 km example at perigee a 0.1 s error leaves 42 Hz and
1.2 Hz/s, and a 1 s error 420 Hz and 12 Hz/s.

A timing error has the same effect whether it comes from the satellite being
early or late along its track, from the computer clock, or from unaccounted
delay in the audio and radio-control path.

**Unit errors** (Table 4, 435 MHz, overhead pass): a 1 s timing error moves the
curve by up to 159 Hz at 500 km and 43–56 Hz at 1200–1450 km; a 1 km error in
station position along the track by 22 Hz and 7–9 Hz; a 1 km error in orbit
height by 10 Hz and 4–5 Hz. Low passes are two to four times less sensitive.

**One tone's energy** ([tone-loss output](tone_loss_under_residual_doppler.out.txt)).
A drift that sweeps β = r·T² bins during a tone of length T costs 0.06 dB at
β = 0.5, 0.24 dB at β = 1, 0.97 dB at β = 2 and 4.0 dB at β = 4. At the
uncompensated 160 Hz/s, a 16 ms tone loses nothing measurable, a 64 ms tone
0.1 dB and a 160 ms tone 4.2 dB. At a residual 2 Hz/s (about a 1 s timing error
on the worst pass), tones up to 0.32 s lose under 0.01 dB and a 1.28 s tone
2.7 dB. A static error of a quarter of a bin costs 0.9 dB and half a bin
3.9 dB.

A correction applied as frequency steps instead of a smooth sweep costs little
if the synthesiser keeps phase across each step and the steps are small against
the tone's bin: at 160 Hz/s with a step every 0.1 s (16 Hz steps) a 160 ms tone
loses 0.5 dB, and with a step every 0.25 s (40 Hz) it loses 15 dB. If the phase
is random after every step, a detector that sums coherently across the tone
loses several decibels at every step interval shorter than the tone. Whether a
given radio keeps phase across a step is not something this calculation can
say.

**Shared visibility** ([output](shared_visibility.out.txt)). With a 10° mask
at both stations and a base station at 40° N: two stations at one site share
3.3 windows/day (18 min/day) on a 500 km sun-synchronous example and 5.1–5.3
windows/day (67–71 min/day) on the 1200–1450 km examples. At 1000 km east–west
separation these fall to 2.2 windows/day (11 min/day) and 4.2–4.6 windows/day
(53–56 min/day). At 3000 km the 500 km example gives almost nothing
(0.2 min/day) and the high examples 2.5–2.8 windows/day of about 10 minutes.
The longest wait between windows is 10–13 hours in most rows, because the
passes of one satellite come in one or two groups per day; a single satellite
therefore cannot give a prompt paging service at all hours.

**Residual budget by situation** ([output](residual_budget_by_situation.out.txt)).
This program adds the timing terms above to the errors that no orbit model
contains: each radio's reference, the satellite's translation oscillator, and
their drifts. Its inputs are the weak part. Each is taken from an evidence
review where a figure exists and is otherwise an assumption, and the output
names which is which. With both stations correcting their own hop through an
inverting 145.9/435.1 MHz transponder:

| Situation (key in the output) | Offset, linear sum | of which constant over the pass | of which following the rate curve | Drift, linear sum |
| --- | ---: | ---: | ---: | ---: |
| RS-44-like, 30° pass, elements under a day old, station and satellite calibrated (M1) | 80 Hz | 66 Hz | 13 Hz | 1.3 Hz/s |
| RS-44-like, overhead, same (M2) | 90 Hz | 66 Hz | 23 Hz | 1.4 Hz/s |
| RS-44-like, overhead, nothing calibrated, translation ±2 kHz assumed (M3) | 2.3 kHz | 2.3 kHz | 23 Hz | 1.4 Hz/s |
| RS-44-like, overhead, elements a week old (M4) | 160 Hz | 66 Hz | 93 Hz | 1.7 Hz/s |
| 500 km, overhead, elements under a day old, calibrated (M7) | 181 Hz | 66 Hz | 114 Hz | 3.8 Hz/s |
| 500 km, overhead, elements three days old (S3) | 603 Hz | 66 Hz | 536 Hz | 9.2 Hz/s |
| 500 km, overhead, elements a week old, severe (S4) | 2.1 kHz | 66 Hz | 2.1 kHz | 29 Hz/s |
| 500 km, overhead, six-character locators and clocks 1 s off (S5) | 788 Hz | 316 Hz | 471 Hz | 8.4 Hz/s |
| 500 km, overhead, passband displaced 15 kHz and not calibrated (S2) | 15.4 kHz | 15.3 kHz | 114 Hz | 3.8 Hz/s |
| 400 km decaying, overhead, elements a day old, severe (W2) | 4.0 kHz | 66 Hz | 3.9 kHz | 62 Hz/s |
| Hypothetical 250 × 6000 km at perigee, timing error 1 s (H1) | 517 Hz | 66 Hz | 450 Hz | 14 Hz/s |

Every "moderate" row takes the upper end of the prediction review's moderate
planning range for its timing error (0.35 s above 700 km and 0.65 s at 450 to
600 km for elements under a day old). An earlier edition of this program used
the middle of the range, 0.25 s, for the RS-44-like and AO-7-like rows only,
which gave 77, 85 and 2,309 Hz for M1 to M3 with 10 and 18 Hz following the
rate curve; an independent reader found the inconsistency and the rows were
re-run. Row S4 was also described there as "two days into a major storm";
the prediction review's storm arithmetic gives about 5 s after two storm days
and about 12 s after three, so the row now says three.

Three things stand out. On the RS-44-like and AO-7-like rows with fresh
elements (M1 to M3, M5) the largest drift term is the two radios' own
reference drift, 1.16 Hz/s at half the application's planning figure for each
radio, not the orbit. At 500 km the assumed 1.2 Hz/s of translation drift is
as large, and on the overhead pass (M7) the orbit term, 1.3 Hz/s, is the
largest of the three. The constant part is decided by
calibration, not by the orbit: it is 66 Hz when the translation oscillator and
both references have been measured and kilohertz when they have not. And the
part that follows the rate curve is decided by element age and orbit height.

Table B of the same output gives the timing error at which the residual drift
moves a 32-tone word by half a tone spacing. Movement in tone spacings is
32 × drift × T², so it falls with the square of the tone length T. On a
500 km overhead pass at 435.1 MHz that timing error is 0.30 s for 160 ms
tones, 1.9 s for 64 ms, 7.5 s for 32 ms and 30 s for 16 ms; on the
RS-44-like example it is 2.2 s, 14 s, 55 s and 222 s.

## Limits

- The ensembles are samples of geometry, not forecasts, and one observer
  longitude. Largest values are the largest found, not proven maxima; the
  closed-form check v²R/((R+h)h) for the overhead range acceleration agrees
  within the Earth-rotation term.
- A real orbit's drag, a real satellite's schedule and eclipses, the antenna
  pattern, terrain and the link budget are all absent from the visibility
  figures.
- The residual budget's linear sum adds magnitudes that no single geometry
  reaches together, and its root-sum-square mixes specification limits with
  typical values; neither is a probability statement. Setting a total beside
  a search range the application declares is arithmetic, not a test.
- The tone-loss figures are signal loss only. They are not detection
  thresholds and say nothing about leakage between tones beyond the one
  adjacent-bin column.

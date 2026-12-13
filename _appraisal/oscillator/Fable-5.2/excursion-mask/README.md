# Chord departure under three kinds of drift declaration (theoretical)

**Theoretical calculation. Nothing here is a measurement, and nothing here is
implemented in the modem.** It supports the
[possible-implementations note](../../../../_ref/oscillator/Fable-5.2/60-possible-implementations.md)
by working out what three ways of declaring oscillator drift would each allow a
receiver to assume.

Written 12 December 2026.

## The question

A receiver that searches over straight-line frequency hypotheses across a word
of duration `T` needs to know how far the true carrier can depart from the
straight line (the chord) joining its frequencies at the two ends of the word.
The answer depends on what is declared about the carrier.

| Declaration | Statement | Departure from the chord at fraction `u` | Largest |
| --- | --- | --- | --- |
| Single rate limit `S` | `\|f(t+τ) − f(t)\| ≤ S·τ` | `2·S·T·u·(1−u)` | `S·T/2` |
| Excursion mask `E(τ)` | `\|f(t+τ) − f(t)\| ≤ E(τ)` | `(1−u)·E(u·T) + u·E((1−u)·T)` | no closed form |
| Curvature limit `C` | `\|f″(t)\| ≤ C` | `C·T²·u·(1−u)/2` | `C·T²/8` |

The mask result follows in one line. With `t = u·T`,

```
f(t) − chord(t) = (1−u)·[f(t) − f(0)] − u·[f(T) − f(t)]
```

and each bracket is bounded by the mask. Setting `E(τ) = S·τ` recovers the
single-rate result, so the mask is a strict generalisation of what the planner
uses now. A mask with a step allowance, `E(τ) = J + S·τ`, adds up to `J` at
mid-word, which is what one jump of size `J` inside the word costs.

The curvature result is the standard error bound for linear interpolation. The
chord removes any constant rate, so only changes of rate remain.

For a constant-frequency trial placed at the word's mid-point frequency, the
corresponding mask result is `|f(t) − f(T/2)| ≤ E(T/2)`.

## What the program does

[`chord_bound.py`](chord_bound.py) (standard library only, a few seconds):

```bash
python3 -I chord_bound.py
```

1. It checks the three inequalities numerically. Every trajectory satisfies its
   own empirical mask and its own largest second difference by definition, so
   the true departure must never exceed the bounds built from them. Twelve
   trajectories are tested (four synthetic, including white noise and a
   sinusoid with steps, and eight from the
   [theoretical thermal model](../thermal-slew/README.md)) at six word lengths
   from 4 s to 1000 s. No violation occurs. The mid-point bound is met with
   equality, as it must be.
2. On the eight modelled thermal trajectories it compares the true largest
   chord departure with the three bounds.

Results are in [`results/chord_bound.md`](results/chord_bound.md).

## What it shows

All figures are for trajectories of the theoretical thermal model, which are
smooth by construction. The mask and curvature used are each trajectory's own,
which is the best case for those declarations; a declared value would be looser.

| Trajectory | Word (s) | True departure (ppb) | Single rate `S·T/2` | Mask | Curvature `C·T²/8` |
| --- | ---: | ---: | ---: | ---: | ---: |
| Commodity crystal, settled room cycling | 10 | 0.033 | 3.03 | 3.03 | 0.033 |
| | 100 | 3.33 | 30.3 | 30.0 | 3.34 |
| | 1000 | 190 | 303 | 197 | 334 |
| Commodity crystal, transmitting 2 min in 10 | 10 | 3.58 | 73.2 | 73.1 | 3.84 |
| | 100 | 207 | 732 | 694 | 384 |
| | 1000 | 1281 | 7322 | 2031 | 38404 |
| 50 ppb/K TCXO, transmitting 2 min in 10 | 10 | 9.68 | 28.8 | 26.9 | 41.6 |
| | 100 | 63.7 | 288 | 140 | 4156 |
| | 1000 | 186 | 2878 | 249 | 415596 |

1. **For short words on smooth thermal drift, a rate limit overstates the
   departure greatly at 10 s: by 16 to 139 times for the five free-running
   crystal trajectories and 32 times for the frequency-locked crystal, but
   only 3 to 5 times for the two TCXO trajectories (free-running and
   phase-locked).** The carrier cannot reverse
   direction inside a ten-second word when the temperature driving it has a
   time constant of a minute or more. A curvature limit captures this; a rate
   limit and a mask do not.
2. **For long words a mask is the tight description.** Once the word is longer
   than the thermal event, the departure stops growing with `T`. The mask bound
   follows it; the single-rate bound keeps growing in proportion to `T`, and
   the curvature bound in proportion to `T²`.
3. **A mask does not help on a sustained ramp.** For the vehicle and carried
   scenarios the rate holds for most of the word, and the mask bound is within
   a factor of two of the single-rate bound at every length. A curvature limit
   still helps there for short words (0.95 ppb against 132 ppb at 10 s for the
   vehicle air-conditioning case), because a steady ramp has no curvature.
4. **A curvature limit is fragile.** The modelled TCXO, whose error comes from
   sensor lag, has a curvature ten times that of the crystal under the same
   disturbance, and its curvature bound is already worse than the rate bound
   at 10 s. The model switches its heat source on instantly, which exaggerates
   this, but the direction is real: anything that changes the rate abruptly
   costs a curvature limit dearly, and a single step makes it unbounded. Real
   references add noise, compensation steps and micro-jumps that this model
   does not contain.

## Limits

- The trajectories are theoretical and smooth. Measured carrier trajectories
  would be needed before any curvature figure could be proposed. Almost none
  exist in the literature searched: published measurements are averages over
  seconds to minutes, not sampled trajectories. The one exception is a pair of
  transceiver traces from which the
  [TCXO review](../../../../_ref/oscillator/Fable-5.2/reviews/review-tcxo-amateur-transceivers.md)
  reads a rate of change of rate of 0.03–0.08 ppb/s² at thermal events (an
  IC-705 at its key-down turnover and an IC-9700 at fan switch-off). The
  later
  [radio-trace review](../../../../_ref/oscillator/Fable-5.2/reviews/review-radio-frequency-time-traces.md)
  reads an SDR board's rate after key-up as 11.3, 7.5 and 5.0 ppb/s at 10, 20
  and 30 s on a rate plot, which is about 0.25–0.4 ppb/s² [derived].
  For scale, the model's commodity crystal has 0.003 ppb/s² under room
  cycling and 0.31 ppb/s² under transmit duty.
- "Best case" columns use each trajectory's own mask and curvature. A declared
  mask must cover every unit and condition in a class, and would be looser.
- The calculation concerns the departure from a chord only. It says nothing
  about how the modem's receiver turns that departure into search width,
  processing cost or sensitivity, and it makes no claim about what the
  receiver could achieve with either refinement.
- A combined declaration (a mask, plus a curvature limit for the smooth part,
  plus a step allowance) is the natural next form. Other descriptions may
  serve better, for example a spectral or state-space model of the wander
  tracked by the receiver; none is evaluated here.

# Can integrated energy alone predict completion?

**No.** At the same 13 dB of word-averaged headroom, one synthetic
AO-73 word completed with only 24 of 96 tone intervals present and
failed with 12 stronger intervals. At 6 dB the receiver needed more
surviving intervals in this comparison. Several successes contained
complete blackouts. Neither the total received energy nor the weakest
instant alone determined the result.

| Signal present in | Arrangement, zero-based | 6 dB mean | 13 dB mean |
|---|---|---|---|
| 96 intervals | All | Complete | Complete |
| 48 | 24 through 71 | Complete | Complete |
| 48 | Every second, starting at 0 | Complete | Complete |
| 24 | 36 through 59 | No DATA | Complete |
| 24 | Every fourth, starting at 0 | No DATA | Complete |
| 12 | 42 through 53 | No DATA | No DATA |
| 12 | Every eighth, starting at 0 | No DATA | No DATA |

The noise-only control produced no DATA. Every success returned the exact
word and address, then scored five physical quiet slots through COMPLETE.
No case had an input gap. Contiguous and periodic masks of the same size
gave the same decision in this small set. This does not establish that
the arrangement never matters. In the [recorded AO-73 fade study](../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/fade-study/README.md)
the decisions sometimes differed, but that study replaced the background
as well as the signal and did not hold the remaining signal energy fixed.

## What the concentration model predicts

The native [WordEnergy calculation](../../../src/gui/matrix/satellite_energy.hpp)
correctly separates the 48 and 24 interval cases at 6 dB. **It rejects
both 24 interval cases that completed at 13 dB.** It cannot separate those
from the 12 interval failures at any input power on this profile.

| Retained intervals | Raw effective placements | Modeled margin at 6 dB | Modeled margin at 13 dB |
|---|---|---|---|
| 96 | 95.988 | 8.547 dB | 15.547 dB |
| 48 | 47.994–48.000 | 7.165–7.166 dB | 14.165–14.166 dB |
| 24 | 23.994–24.000 | Rejected | Rejected |
| 12 | 11.994–12.000 | Rejected | Rejected |

Two different thresholds enter this comparison.

* The original input levels above use the public Auto quote of
  26.728121 dB-Hz. Its [one-second gap allowance](../../../src/matrix/link_plan.cpp)
  includes two edge intervals and rounds surviving time down to 62 of
  96 placements. The planner evaluates the **weakest 62** and normalizes
  over those survivors. The CSV reports this count in `auto_survivors`.
* The synthetic masks specify **all** the outages. No additional
  one-second gap occurs. Keep the same waveform, use the plan's
  uninterrupted requirement of 24.181154 dB-Hz and set the extra modeled
  outage fraction to zero for this comparison. This explains the extra
  2.547 dB in the flat row. Charging the Auto gap again would test a
  different impairment.

For each placement, integrate the signal before noise, including ramps,
and divide by its duration for linear C/N₀, called `P`. The raw effective
count is `sum(P)² / sum(P²)`. The [link planner](../../../src/matrix/link_plan.cpp)
reports `mfsk_minimum_tones = 30.720079` for this calendar. If **at most
30 intervals contain any signal**, no redistribution below the observed
powers can clear that floor. The model assigns zero usable power and
leaves the dB fields blank. Otherwise the planner may cap the brightest
placements when evaluating the concentration penalty. A low raw effective
count alone therefore does not imply rejection.

The reported `usable_margin_db` is the modeled usable level less the
uninterrupted requirement. The two CSV flags compare that margin with
zero and with the requested reserve. Neither flag is a receiver decision.

## Does adding power always help?

**One brighter interval prevented DATA in a controlled case.** Keep the
flat waveform unchanged except at zero-based interval 48. Increase signal
power there for exactly 32 ms. The noise and timing remain identical.
Total energy now changes. The two 6 dB runs have the same usable level
in the model because both bright intervals reach its pricing ceiling.

| Flat reference | Additional power at interval 48 | Mean C/N₀ (dB-Hz) | Raw effective placements | Modeled margin | Native receiver |
|---|---|---|---|---|---|
| 6 dB | None | 32.728 | 95.988 | 8.547 dB | Complete |
| 6 dB | +10 dB | 33.118 | 56.458 | 8.596 dB | Complete |
| 6 dB | +20 dB | 35.809 | 3.761 | 8.596 dB | No DATA |
| 13 dB | +20 dB | 42.809 | 3.761 | 15.596 dB | Complete |

The receiver processed all 239,530 samples in each case with zero
reported input gaps. There was no signal blackout in the brighter runs.
The [native detector](../../../src/matrix/coded_mfsk.hpp) normalizes
individual looks and checks the measured distribution of unusually
bright rows. The planner chooses a ceiling analytically. Its usable level
cannot decrease when a placement becomes brighter. The receiver need
not behave that way. These results do not isolate which receiver stage
caused the miss or show that a real pass would experience such a step.

As a separate gap check, mute intervals 31 through 64 on the 6 dB flat
reference and leave the gain on every other interval unchanged. The
receiver completed with the remaining 62 intervals. This 1.088 s mute
realizes the rounded placement loss used by Auto. The explicit-mask
margin was 5.995737 dB, the same to printed precision as the separate
worst-gap forecast on the original unmasked word. Both prices include
the edge ramps. The `auto_gap_margin_db` column only quotes an additional
gap on inputs with no explicit blackouts. It gives the same 5.995737 dB
on both brighter 6 dB cases because the brightest placement drops out.
These values are slightly below a strict 6 dB scheduling reserve.

The model missed in both directions on this fixture. Its concentration
rule is insensitive to a permutation of the placement powers. It cannot
express an acquisition advantage from a particular codeword, timing,
placement order or noise realization. This test supplies placement powers
directly, bypassing orbital sampling, interpolation and launch uncertainty.

## Matched inputs

The [C++ probe](fades.cpp) regenerates the single public amateur FEC0
word `ab3pi` (1004) with the native transmitter. It uses the Highland
field calendar at 435.142 MHz, UTC Unix 1798452609.024, address 585433792,
three copies, maximum interleave depth five and 96 successive 32 ms
placements. Its single-word duration is 3.072 s. This is synthetic complex
baseband at the receiver input, not audio from the pass.

* At 8 ksample/s, the same 239,530 complex Gaussian noise samples surround
  and underlie every trial. Expected complex noise power is one. DATA
  starts at sample 39,552. The generator is `std::mt19937` seeded with
  39444 and `std::normal_distribution<float>` from GCC 14.2 libstdc++.
* For the equal-energy masks, scale the native IQ, including ramps, so that the sum of its
  squared magnitudes is `3.072 × 10^((26.728121 + reserve)/10)`.
  The 26.728121 dB-Hz reference is the public plan's C/N₀ minus its quoted
  margin. Average in linear power over all DATA, including zeros. The
  normalized sums are 5,757.49 and 28,855.82 for the two columns. Each
  signal sum matches its target within one part per million. The CSV
  reports the common extra power relative to the flat case in `boost_db`
  and the separate one-interval step in `extra_db_at_48`.
* Start a fresh native Matrix receiver on this public calendar for each
  mask. Use the field replay's two CPU workers, satellite carrier tracking
  and exact capture UTC. Supply all samples, including the noisy tail.
  No timestamp, carrier, sample rate or noise realization changes between
  masks. Only the gain on the underlying signal changes.

Hard gating and abrupt power changes are synthetic stress conditions at
the receiver input. They say nothing about how much drive to use.
The test has one word, one noise realization, one known calendar and no
added Doppler, clock error, multipath or interfering traffic. It cannot
estimate a field reliability, set a reserve, or predict an individual
pass. A temporal admission rule would need to demonstrate acquisition,
payload recovery and closure under representative fades and tuning errors.

The [offline reproducer](reproduce.py) writes `fades.csv` using the
native test libraries on Linux. The concentration comparison adds
the linked word-energy model and four extra controls to the original
`c2eec21b` experiment. All 15 original rows matched the previously
reported input settings, signal energies and receiver decisions.

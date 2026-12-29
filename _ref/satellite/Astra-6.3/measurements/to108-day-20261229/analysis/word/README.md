# Daylight TO-108 Matrix tone search

This is an exploratory offline search of the 56.32 s Matrix word scheduled
for 17:35:57.440 UTC on 29 December 2026. It uses the actual new-pass
recordings, the 1,760-tone reference, and the field station log. See the
[field report](../../README.md) for execution and receiver setup. No returned
word has been confirmed by this search.

## Reproduction

Use the [daylight calculation guide](../../../../calculations/to108-day-20261229/README.md)
to restore the original inputs, run the native search, or recompute the pool
from the compressed score tables. The search covers 1,760, 128, 64 and 32
tones in both senses at 15.625 Hz intervals across ±10.25 kHz per channel.
It tests ±1 s lag in 8 ms steps.

Unset `TO108_TX_LEAD` to use the fixed nominal audio model. Setting it to
`.09` uses each actual transmitter dial command as if its RF change
preceded the log acknowledgment by 90 ms. The corrected model also uses
each receiver's actual tuning log and the analysis allowance for receiver
tuning. These delays are assumptions. The command overwrites output names,
so use a new output prefix when repeating a run. `pool-word.py` reads the saved
tables and reproduces [pool-results.txt](pool-results.txt).

The nominal search used the full frequency grid at DATA, 205 s before
DATA and 205 s after DATA. The control sample starts are 17:32:32.440 and
17:39:22.440 UTC. The corrected three-site analysis used the same start
times, logged tuning records, and both frequency senses. The nine additional
channel checks cover DATA and +205 s. FW-low, FW-high, FW-bottom and NM-beacon also have −205 s controls.
The remaining five channels started too late for that comparison. Their best offsets were selected from a broad scan, so scores
are not calibrated probabilities and the counts below are not false-alarm
rates.

## Early rankings using partial packet histories

For each frequency sense the pool selects the highest mean of the three
site scores over 1,307 overlapping ±47 Hz neighborhoods. Each site row
contains its strongest score and lag within that selected neighborhood.
This search covers correlated alternatives. Compare the matched off-time
controls and lag agreement before assigning a source.

| Model and sense | Selected offset | FW score / offset / lag | NM score / offset / lag | NTX score / offset / lag | Mean and lag span | −205 control count / maximum | +205 control count / maximum |
|---|---:|---|---|---|---|---|---|
| Nominal, inverted | −4,625 Hz | 4.4846 / −4,578.125 / +0.536 s | 4.5426 / −4,593.750 / −0.808 s | 3.7962 / −4,593.750 / +0.560 s | 4.2745 / 1.368 s | 0 / 4.0856 | 0 / 3.8839 |
| Nominal, non-inverted | +9,437.5 Hz | 4.2008 / +9,484.375 / +0.048 s | 3.9660 / +9,390.625 / +0.616 s | 3.6119 / +9,468.750 / −0.400 s | 3.9262 / 1.016 s | 10 / 3.9867 | 5 / 4.0116 |
| Dial corrected, inverted | −8,343.75 Hz | 3.4533 / −8,343.750 / +0.616 s | 5.1705 / −8,296.875 / +0.792 s | 3.3657 / −8,359.375 / −0.432 s | 3.9965 / 1.224 s | 8 / 4.2747 | 0 / 3.9525 |
| Dial corrected, non-inverted | −9,328.125 Hz | 4.3646 / −9,359.375 / −0.512 s | 3.8618 / −9,281.250 / −0.880 s | 3.9134 / −9,375.000 / +0.544 s | 4.0466 / 1.424 s | 3 / 4.0625 | 2 / 4.0511 |

Offsets in the table are relative to the expected 145.925 MHz downlink.
Score is a normalized 32-symbol tone contrast accumulated over 1,760
placements. At the selected nominal inverted peak, NM’s best lag differs by
about 1.34 s from both other sites. The corrected inverted peak has a 1.224 s
lag spread. Eight earlier neighborhoods in the −205 s control equal or
exceed its mean. The non-inverted peaks also lack consistent support.

## Retest with the completed captures

The start estimate uses the first percentile of packet arrival minus audio
duration, less a receiver allowance. At the end of the recording the
corrected search's estimated origins advanced by 0.5 ms at FW, 7.0 ms at NM
and 0.5 ms at NTX compared with the first run. This changes the phase of the
8 ms lag grid. It can change which weak peak wins after a large search.

The [complete-file pool](closed/pool-results.txt) gives the following
results. Each control value is the best mean across all its neighborhoods.

| Model | Offset in Hz | Mean | Site lag span, seconds | Earlier max | Later max |
|---|---:|---:|---:|---:|---:|
| Nominal, inverted | −3078.125 | 3.9833 | 0.392 | 4.1945 | 3.9625 |
| Nominal, non-inverted | +4046.875 | 3.9257 | 1.128 | 4.0046 | 3.8720 |
| Dial corrected, inverted | +7312.5 | 3.9829 | 0.896 | 4.1158 | 4.1030 |
| Dial corrected, non-inverted | +4000 | 4.0458 | 0.848 | 4.0823 | 3.9333 |

The early and final inverting selections were projected separately using
each site's offset rounded to the nearest hertz. The native receiver
applied the negative of the selected time lag as an epoch adjustment.
The [115 s candidate checks](../) yielded no decisions. Three nominal
400 s checks on the complete recordings also yielded none. The score
ranking is sensitive to the time estimate and no shift has been adopted.

## Extra receiver channels

The shifted-channel captures were analyzed with their center offset from
the wide channel. All are separate recordings. FW channels share one
receiver, so they do not add an independent site. In each cell below,
the first pair is the best full-word DATA frequency offset and score.
The second pair is the best full-word +205 s control offset and score.
Lag values and both senses remain in the per-channel TSV files.

| Receiver channel | Center offset | DATA inverted | +205 inverted |
|---|---:|---:|---:|
| FW-low | −20,500 Hz | −24,734 / 4.4548 | −13,297 / 4.4565 |
| FW-high | +20,500 Hz | +19,500 / 4.4765 | +18,688 / 4.3681 |
| FW-bottom | −33,500 Hz | −23,344 / 4.9127 | −35,828 / 4.7872 |
| NM-beacon | −25,000 Hz | −33,156 / 4.7384 | −18,844 / 4.3907 |
| NTX-a | −69,500 Hz | −61,109 / 4.4355 | −65,203 / 4.5357 |
| NTX-b | −49,500 Hz | −39,922 / 4.2629 | −52,812 / 4.4339 |
| NTX-c | +40,500 Hz | +45,078 / 4.4504 | +39,281 / 4.7245 |
| NTX-d | +61,500 Hz | +62,781 / 4.4981 | +68,578 / 4.4421 |
| FW-e | +79,500 Hz | +78,203 / 4.4944 | +81,375 / 4.9584 |

Offsets are Hz relative to 145.925 MHz. These broadband searches show
different strongest frequencies across channels and no channel-independent
candidate. A highest single-channel score around 4–5 is common in a wide
search. The entries do not identify a relay. Each site may have persistent
lines and channel-specific interference.

The archived score tables hold the raw full grids and partial-tone rankings
for both senses:

- `actual/<channel>/corrected-{inverting,other}.tsv.gz` contains each DATA
  channel search.
- `actual/<channel>/nominal-{inverting,other}.tsv.gz` contains nominal DATA
  searches for the three wide sites.
- `precontrol/<channel>/*` contains the −205 s control for FW-wide,
  NM-wide, NTX-wide, FW-low, FW-high, FW-bottom and NM-beacon.
- `postcontrol/<channel>/*` contains the +205 s control for all channels.

A short 32- or 64-tone match has many more opportunities to occur by chance
than a whole-word match. Fragment rankings need timing and frequency
agreement across independent receivers and off-time controls before they
are used to change a transponder frequency. A sunny pass has no demonstrated
advantage in this experiment. The separate orbit prediction says the
spacecraft was illuminated, but this test did not isolate sunlight from
geometry, orientation, link conditions or transponder availability.

# SO-50 airtime and the 3 dB operating reserve

The shortest new public SO-50 train longer than the intact **20.480 s**
field word is **24.576 s of DATA**. It occupies **26.576 s of keyed time**
with the automatic two-second timer tone. The 25 s launch allowance
already contains that tone, the return to RX, radio configuration and
UTC alignment. A one-word reservation therefore requires **49.576 s**
plus the pass guards. Physical quiet consumes receiver time only.

## Evidence for the choice

The [December 29 Arkansas return](../SO-50/20270102-replay/README.md)
carried 640 holds at 32 ms. Its measured whole-word excess SNR was
5.90 dB in 112.5 Hz. The ordinary application recovered the word with
0.59 dB less measured contrast in a tracked projection. The native replay
missed after 1.95 dB of loss. Earlier clipped recordings missed despite
stronger contrast over part of the tone grid. The
[retrospective word forecast](../20270101-matrix-admission/fm.md#usable-energy-over-the-recorded-word)
gave −0.16 dB at the successful Arkansas opening. A constant correction
from that one observation would confound the spacecraft, installed
antennas, propagation, IF filtering, interference and acquisition.

The [seven-satellite comparison](../20270102-reception-margins/README.md)
also shows differences between sites and within a pass, a missed ISS FM
replay, much stronger SO-131 results, and differences between SONATE-2
packet regeneration and analog relays. These observations support
retaining the measured impairments and the existing per-link model.
They do not identify an offset to add to uplink power, downlink loss
or antenna gain. The selected **3 dB** is an operating reserve in both
Matrix satellite and Satellite Tunnel. It leaves the physical inputs
and decoder thresholds intact. **4 dB** is the SO-50 sizing goal for a
majority of all 31 local passes. A user who requires 4 dB on each
accepted pass can select that reserve.

## Matched forecasts

[All 279 rows](week.csv) come from the [native planner](week.cpp).
Use the [January 1 OMM](../RS-44/20270101-0125/pass/2027-01-01-01_15-OMM.kvn),
seven days starting 05:00 UTC, 5° local horizon and complete passes
only. The transmitter is at 30.5129° N, 97.8187° W, 286 m, with a
five-mile location radius for overlap checks. Both legs use the installed
Auto vertical model, nominal 0 dBi, Typical noise, no indoor loss and
a one-second gap. SO-50 uses 50 W Auto, 250 mW reference EIRP, the
independent uplink capture check and 25 s of setup allowance. Forecast
the broadcast first, then check the fixed reservation at 34.81° N,
92.21° W, 166 m near Sherwood, Arkansas. A blank start means no eligible
reservation. A blank Arkansas margin on an offer means a veto. Every
offer passed the live path recheck before that separate test.

| Selection | Words | DATA seconds | Offered / 31 | ≥4 dB / 31 | Half footprint / 31 | Kept at Sherwood / 31 |
|---|---:|---:|---:|---:|---:|---:|
| Field waveform only | 1 | 20.480 | 21 | 11 | 0 | 7 |
| Brief waveform only | 1 | 12.288 | 21 | 21 | 21 | 17 |
| Two-opening waveform only | 1 | 24.576 | 21 | 21 | 21 | 19 |
| Deep waveform only | 1 | 147.456 | 19 | 19 | 19 | 17 |
| Public Auto | 1 | 24.576 | 21 | 21 | 21 | 19 |
| Public Auto | 2 | 24.576 | 21 | 21 | 21 | 17 |
| Public Auto | 5 | 25.600 × 2, 61.440 × 19 | 21 | 19 | 19 | 14 |
| Public Auto, explicit 4 dB | 1 | 24.576 | 21 | 21 | 21 | 19 |
| Public Auto, 100% | 1 | 24.576 | 31 | 31 | 31 | 28 |

All rows use 3 dB and **Auto (Avoid Fragile)** except as marked. The
first four are controlled comparisons with a fixed public word floor,
independent of the automatic menu. These are new placements on the
same local passes. The field row does not reconstruct the December
transmission time. The 100% row disables the overlap veto. Its 21
common starts are identical, and the ten additional passes all meet
the RF criteria. Both selections use the same nominal FM power.
The counts do not measure relay availability, contention, field
reliability or interception by an arbitrary receiver.

As a separate check on the relay gap control, repeat the one-word Auto
case with `settings.gap_seconds` set to 1, 5, 10 and 20 respectively.
The four banks used 0.7541, 0.9697, 0.8687 and 0.0674 of the receiver
budget. They offered 21, 21, 21 and 19 passes. Every offer met the
DATA minimum and passed live preflight. A word must cover at least
twice the assumed gap, so 20 s removes all but the 147.456 s option.

The first one-word Auto opening is 15:45:24.480 UTC on January 1.
The half-footprint reference has **8.0166 dB** usable margin, leaving
5.0166 dB above the requested reserve. Sherwood has **12.4324 dB**.
Two 12.288 s words in the same total duration have 4.9970 dB at the
reference. The interleaver combines energy within each word. Additional
payload words cannot supply energy to a weaker neighbor.

## Airtime, sensitivity and processing

| Public word | Copies × holds × ms | Grid | Required total dB-Hz before reserve | Estimated receiver work |
|---|---|---:|---:|---:|
| 24.576 s | 12 × 32 × 64 | 500 Hz | 26.656 | 0.112255 |
| 5.120 s | 5 × 32 × 32 | 500 Hz | 35.283 | 0.561621 |
| 147.456 s | 72 × 32 × 64 | 1 kHz | 26.349 | 0.067358 |
| 12.288 s | 6 × 32 × 64 | 500 Hz | 29.675 | 0.012838 |

The short one-opening option alone clears 4 dB in this sample, but is
shorter than the live test. Two openings increase the field test's
nominal airtime by 4.096 s, double the brief word's copies and add two
Sherwood offers. The deep option gains only about 0.31 dB in the model
over two openings, costs six times as much DATA time and loses two
offers. Automatic selection keeps the broadest qualifying coverage
first. A long message or stricter reserve can still occupy more time.
Inspect the actual reservation before using a shared FM channel.

The change in required level includes grid width, scored looks,
surviving placements, clock and acquisition allowances, the outage
model and FM sideband loss. Airtime alone cannot predict this gain.
Only the 64 ms and shorter holds keep the SO-50 WideIF tracker available
across the entire bank. The new estimated work totals **0.7541** of
a budget of one. Keeping the 20.480 s dense calendar in parallel would
raise that to about **1.109**. Both live endpoints should update.
The [archival test](../../../tests/test_so50_replay.cpp) reconstructs
the four original public profiles. Saved pass replay uses the recorded
public metadata. There is no additional historical search during live RX.

## Reproduction

From the repository root after building the native test targets with
the Linux Ninja development profile, run the following commands.

```sh
d=_ref/satellites/20270102-so50-airtime
python3 "$d/reproduce.py" > local-evidence/so50-week.csv
cmp "$d/week.csv" local-evidence/so50-week.csv
./build.sh test matrix_so50_standard_if
./build.sh test satellite_so50_sparse
r=_ref/satellites/SO-50/20261229-1807/recordings
build/dev/test_so50_replay "$r/so50-AR-2026-12-29T18-09-21-454Z-a1" "$r/AR.orbit.tsv" full
```

The [IF regression](../../../tests/test_matrix_audio.cpp) returned word
1004 at its UTC address on the new four-profile bank at 30.66 dB-Hz
total RF, −3187.5 Hz displacement, 200 ms dial holds, −23.5 Hz/s slope
and a one-second RF erasure halfway through DATA. It scored 16.2178
against 8.9289 and completed after five quiet slots. The same noise
without the signal produced zero receipts. These scores are dimensionless.
The [full Arkansas input](../SO-50/20261229-1807/recordings/) took
457.748 s of recorded time. The historical four-profile native replay
returned 1004 at 878207044, followed by five quiet observations and
completion with zero input gaps. That recording tests the old waveform.
The new waveform has synthetic receiver evidence only. See the
[validation record](../../../docs/validation.md#so-50-automatic-sensitivity)
for the historical calendar comparison and full test scope.

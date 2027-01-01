# RS-44 with the Auto station loss estimate

**The 1 January 2027 UTC Loveland word average comes within 1.01 dB of
the observation. Highland is still 14.49 dB weaker than predicted.**
This is a retrospective calculation on the same pass that motivated the
change. The station assumptions have no independent calibration at either
web receiver.

## What changed

The [original comparison](README.md) used flat 0 dBi gains. The
[Auto estimate](../../../../include/datapump/satellite/station_loss.hpp)
uses a 0 dBi broadside vertical at each selected ground station. It adds
3 dB of installation uncertainty plus the vertical's projected power
loss, limited to 12 dB for the projection alone. In dB the total added
to each Auto leg at elevation *e* is

```text
3 − 10 log₁₀(max(10^(−12/10), cos²(e)))
```

The angular dependence follows the ideal
[short-dipole power pattern](https://tentzeris.ece.gatech.edu/antennas.pdf#page=19)
with the angle measured from the vertical equal to 90° minus elevation.
The allowance and cap are engineering choices. The cap avoids predicting an
infinite loss overhead and can miss deeper nulls. Free-space attenuation,
the separate 3 dB polarization term, low-elevation allowance, relay
parameters, noise and commanded drive stay unchanged. The
[native budget](../../../../src/gui/matrix/satellite_link.cpp) reduces the
signal driving the linear transponder on the uplink and the signal reaching
the ground receiver on the downlink. The requested reserve stays separate.

At the 01:35:58 Texas peak, the 50 W request is the same in both cases.
The uplink loss rises from 141.81 to 156.81 dB at 76.51°. Estimated
carrier EIRP falls from 656 to 21 mW. Loveland's downlink loss rises
from 153.86 to 159.32 dB at 41.13°, and Highland's from 160.55 to
163.76 dB at 12.54°. The radio meters and recordings cannot independently
establish any of those radiated powers or individual losses.

## Same transmitted word and same noise weights

The [archived recording](../20270101-0125/pass/RECORDING.md#reading-the-snr-traces)
spans DATA from 01:31:48.096 through 01:39:59.616. The table gives
pooled C/N₀ in dB-Hz using the [original 20 Hz apertures](README.md#reproduction-and-data).
TX and RX select the modeled antenna independently. The two sites share
the same Texas uplink at each epoch but have different noise weights.

| Site and interval | Flat | TX Auto only | RX Auto only | Both Auto | Observed |
|---|---:|---:|---:|---:|---:|
| Loveland, full word | 42.01 | 33.36 | 34.64 | 24.85 | 23.84 |
| Highland, full word | 34.79 | 25.99 | 31.53 | 22.70 | 8.22 |
| Loveland, peak minute | 43.42 | 28.56 | 37.89 | 23.03 | 26.07 |
| Highland, peak minute | 36.71 | 21.85 | 33.50 | 18.64 | 11.52 |

The 48 Hz full-word check gives errors of +0.62 dB and +14.42 dB with
both legs on Auto. Restricting the 20 Hz comparison to the 440 seconds
when both receivers clear 5° gives +0.66 dB and +14.29 dB. The overlapping
windows do not represent independent trials.

The improved word averages mask important failures. Around the Texas
peak Auto underestimates Loveland by 3.04 dB. Applying the predicted
NY/LV power ratio to Loveland's measured fades [as before](README.md#where-could-the-missing-signal-have-gone)
increases Highland's unexplained shortfall from 9.56 to 17.45 dB.
The assumed vertical incurs a larger penalty in Colorado, where the
satellite was higher. Real antenna patterns, receiver noise, obstructions
and interference remain unknown. This comparison cannot justify a fixed
spacecraft gain adjustment or the same correction at every site.

## Check the original reservation

Hold the booked opening at 01:31:46.048 and include the 15 s launch
allowance. The required 13.651 dB-Hz plus 13 dB reserve means the
minimum must reach 26.651 dB-Hz. These are fixed-window checks at 103
epochs, distinct from the averages above and from a new broadcast search.

| Ground receiver | Flat minimum, dB-Hz | Both Auto minimum, dB-Hz | Auto spare after reserve, dB |
|---|---:|---:|---:|
| Cedar Park return | 36.85 | 15.89 | −10.76 |
| Loveland | 31.68 | 21.65 | −5.00 |
| Highland | Below 5° | Below 5° | Ineligible |

All three fail this reservation under the Auto assumptions. A conservative
reservation can fail while a particular [recording still decodes](../20270101-0125/pass/RECORDING.md#wide-if-receiver-specific-trim).
No on-air performance or success probability follows from the admission test.

## Reproduce

Use a current Linux Ninja development build with `test_satellite_link`
built. From the repository root run the following with Python 3. The
[probe](link.cpp) calls the native planner. [compare.py](compare.py)
checks the leg losses independently and pools the existing power exports.
It does no audio processing. Omit `--auto` to retain the original flat
reference. The two `cmp` commands check that reference byte for byte.

```sh
study=_ref/satellites/RS-44/20270101-link-budget
out=local-evidence/rs44-installed-check
mkdir -p "$out"
for mode in flat tx rx both; do
    python3 "$study/compare.py" build/dev "$out/$mode-track.csv" --auto "$mode" \
        >"$out/$mode-summary.csv" 2>"$out/$mode-stats.txt" || exit 1
done
cmp "$study/track.csv" "$out/flat-track.csv"
cmp "$study/comparison.csv" "$out/flat-summary.csv"
cat "$out/both-stats.txt"
```

The temporary outputs support the matched comparison and can be removed
after verification. The original track, pooled data and recordings remain
the source evidence.

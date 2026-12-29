# AO-73 received SNR and the two radio paths

**Cedar Park, Texas · 28 December 2026 UTC.** The last 35 W Matrix return at
Alamogordo was **13.20 dB weaker** than the first. The extra slant distance
alone predicts a 13.07 dB drop. Ideal upright antennas should have recovered
8.94 dB of that loss as the satellite moved away from the verticals' nulls.
The recording shows almost none of that recovery. The resulting **9.07 dB
shortfall** is relative to the first burst and the assumed antenna patterns.
It cannot be assigned to trees, the spacecraft or either radio path alone.

[Original recordings and logs](../README.md#original-recordings) ·
[All measurement and prediction rows](comparison.csv) ·
[Earlier pass](prior-method.md) · [Proposed high-elevation experiment](high-pass-protocol.md)

[Listen to the five Alamogordo bursts](Alamogordo.wav) in the order
35, 17.5, 8.75, 4.9 and 35 W. Each ten-second segment includes one
second of background before DATA. The fourth segment is the unconfirmed
attempt. The [listening copy](data-method.md#listening-copy) uses one
gain for all five segments.

![Matrix SNR measured and predicted at each fixed-drive burst, with separate Matrix and Morse residuals](measured-vs-ideal.png)

## What the recordings establish

The transmitter used a fixed −8 dB USB playback gain for the five openings
shown. Powers are nominal IC-7100 settings. The table gives SNR in dB
in a moving 100 Hz band. Each prediction starts from the first 35 W
measurement of that signal. Negative residuals mean less SNR than predicted.

| DATA start UTC | W | DATA observed | DATA ideal | Difference | Morse observed | Morse ideal | Difference |
|---|---:|---:|---:|---:|---:|---:|---:|
| 22:22:15.552 | 35 | 15.14 | 15.14 | reference | 15.03 | 15.03 | reference |
| 22:22:55.488 | 17.5 | 12.66 | 13.98 | −1.32 | 12.28 | 13.48 | −1.20 |
| 22:23:47.712 | 8.75 | 4.87 | 9.62 | −4.75 | 7.38 | 8.97 | −1.59 |
| 22:24:39.936 | 4.9 | — | 4.41 | — | — | 3.72 | — |
| 22:25:13.728 | 35 | 1.94 | 11.01 | −9.07 | −0.23 | 10.32 | −10.55 |

- Native replay after offline alignment completed `ab3pi` at 35, 17.5
  and 8.75 W. The last 35 W had identifiable structure in both signals
  and failed native DATA acceptance. The weak 4.9 W trial had no confirmed
  return. A miss supplies neither zero SNR nor a measured upper limit.
  Two earlier rising-side attempts used −12 dB playback, including a 2.1 W
  trial with zero raw Po. They remain in the [event log](../analysis/analysis-transmit-events.csv)
  and the full-pass plot. They have no comparable SNR anchor.
- At 8.75 W the [same recording](../analysis/margin-evening-8p75W-replay.csv)
  completed in two of three replays with 1 dB added receive background
  and one of three with 3 dB. This is evidence of one successful opening.
  Reliability at a few watts and a safe Auto margin remain unknown.
  The final deficit cannot serve as a universal power allowance.
- The [Matrix estimate](data-method.md) follows all 96 scheduled FSK tone
  positions. The [Morse estimate](cw-sensitivity.md) uses the median of 58
  keyed windows in the following identifier. The signals occur seconds
  apart and the estimators aggregate power differently. Their disagreement
  at 8.75 W cautions against treating Morse as a DATA threshold. Neither
  SNR is the native decoder's dimensionless word score.

The [fixed prediction for the 4.9 W miss](data-miss.md) interpolates its
frequency and timing from neighboring identified returns. The recorded
band was only 1.20 dB above the flanks **including noise**, just 0.44 dB
above the largest of four nearby blank controls. That small excess is
insufficient to assign a DATA SNR or confirm a return.

## How much depends on the antenna model?

![Elevation, all seven attempted bursts and the predicted path at a constant 35 W](full-pass.png)

The [one-second calculation](full-pass-model.csv) covers the geometric
overlap from 22:16:49 through 22:27:40 UTC. The lower panel is a hypothetical
35 W transmission. Only the dots come from observed returns, scaled by
`10 log10(35 / nominal W)`. The upper panel marks all seven actual trials.
The first full-power DATA started about 41 seconds after the 84.24° peak.
There is no measured crossing of the overhead null and no rising-side
full-power comparison.

| Between first and last 35 W bursts | Matrix DATA | Morse |
|---|---:|---:|
| Change in measured SNR | −13.20 dB | −15.26 dB |
| Change predicted from the two ranges | −13.07 dB | −13.18 dB |
| Ideal TX pattern recovery | +6.92 dB | +6.38 dB |
| Ideal RX pattern recovery | +2.03 dB | +2.08 dB |
| Measured minus prediction, ranges alone | −0.13 dB | −2.09 dB |
| With ideal TX and flat RX | −7.04 dB | −8.46 dB |
| With two short vertical dipoles | −7.09 dB | −8.62 dB |
| With two half-wave verticals | −9.07 dB | −10.55 dB |

The earlier [13.02 dB distance calculation](../analysis/analysis-methods.md)
uses the DATA **opening**. Here the satellite is evaluated at each signal's
representative time. The differences include rounding in the tables.
For DATA the ideal 5° TX tilt cases put the last return between 9.89 and
12.27 dB SNR, compared with 1.94 dB measured. At 22:21:35 UTC the same model
spans about −15.9 to +6.8 dB, so the unknown tilt heading matters particularly
near culmination. The bounds are sensitivity to one modeled variable.
They have no statistical coverage and omit the irregular ground plane.

Changing the DATA reference bands from ±250 to ±500 Hz moves the last
relative residual to −8.27 dB. Moving the last burst's analysis windows
4 ms later changes its SNR from 1.94 to −0.02 dB. Recomputing the Morse
sample origins from complete packet files moves the last residual to
−11.39 dB. These checks retain the main late deficit under the ideal
vertical model. They leave the much smaller early discrepancies uncertain.

## Can the power steps reveal limiting?

![Changes in SNR corrected for geometry against nominal transmitter power and estimated satellite input](power-response.png)

The left plot removes both path terms from the observed change. The right
removes only the downlink term and compares that result to the predicted
change at the satellite input. The 17.5 W and late 35 W Matrix bursts are
only **0.55 dB apart** in estimated satellite input, yet the corrected
responses differ by **8.30 dB**. A single response curve would hide this
disagreement. Each session has its own reference at the origin. The two
17.5 W observations in the left plot nearly coincide.

These bursts do **not** establish a compression knee or rule one out.
Power, elevation, azimuth and time changed together. The first 35 W burst
could itself have experienced gain reduction. A low FT4 activity rating
does not measure total passband occupancy, nor the response to one uplink.
The [published RF-board design](https://rsgb.org/main/files/2020/01/201020_FUNcube-1_RadCom_November-2013.pdf#page=3)
describes over 40 dB of automatic gain control and roughly two seconds of
decay. A flatter response could come from that control, transmitter ALC,
receiver processing, changing polarization or a changing noise floor.
It would take more evidence to identify PA saturation specifically.

The [four decoded telemetry frames](../analysis/telemetry-methods.md)
give aggregate PA and command receiver information. They cannot calibrate
the satellite input or the share of downlink power used by this signal.
The missing measurement is a rapid change of known RF power with nearly
unchanged geometry, followed by the return to a known reference.
The [proposed cycle](high-pass-protocol.md) pairs tone ramps with complete
Matrix trials and preserves both transient and settled measurements.

## What the other pass adds

The [10 UTC test](../../ao73-matrix-20261228/README.md) supplied two 35 W
openings. At Highland, NY, the [DATA estimates](data-method.md) fell from
8.18 to 7.00 dB, and the [Morse estimates](prior-method.md) from 8.13 to
6.13 dB. With separate first-burst references, the second opening was
0.59 dB below the ideal DATA prediction and 1.33 dB below the ideal Morse
prediction. With a flat NY receive pattern the corresponding differences
are +0.51 and −0.26 dB. The SDR reconnected between recordings. Unknown
antenna response, gain and noise changes make the comparison exploratory.
Pooling those readings with Texas or New Mexico would introduce another
unknown offset without providing any further power step.

Alamogordo heard the second morning identifier at just **6.93° receiver
elevation** while Cedar Park was at **19.36°**. Its Morse estimate was
10.76 dB and the native receiver missed DATA. This is useful evidence of
a low-angle return on the **receive** side. The morning 12 ksample/s and
evening 48 ksample/s SDR sessions have different bandwidths and no common
calibration. Fort Worth supplied one additional 7.37 dB evening Morse
measurement on the first 35 W burst.

A low-angle return alone cannot identify diffraction. The station's
estimated 5–10° tree line is azimuth dependent. A gap, terrain clearance,
reflection or a diffracted path could all enable reception. A test of that
hypothesis needs path profiles at the actual bearings and repeated
observations at comparable geometry. See [ITU-R P.526 on diffraction](https://www.itu.int/rec/R-REC-P.526/en)
and [P.833 on vegetation](https://www.itu.int/rec/R-REC-P.833/en).
No empirical foliage penalty or terrain gain has been added to the model.

## Calculation and assumptions

Use the [native SGP4 tracks](../orbits/predicted-tracks.csv) at each site,
interpolating the evening one-second positions including azimuth wrap.
The [morning geometry](prior-method.md) uses its own orbital snapshot.
Evaluate DATA at the 3.072 s word midpoint and CW at the mean keyed window
center, 5.024874 s from DATA start. Receiver timing corrections locate
audio samples only. The small travel time is neglected. Slant range and
local elevation already reflect the shape of the Earth. Adding another
curvature loss to an unobstructed path would double count geometry.

1. Compute the [free-space loss](https://www.itu.int/rec/R-REC-P.525/en)
   of each leg as `L = 20 log10(4π d f / c)` using metres, hertz and
   299792458 m/s. The uplink is 435.142 MHz and the downlink 145.958 MHz.
2. Use the [thin half-wave dipole pattern](https://courses.grainger.illinois.edu/ece477/fa2026/notes/Lect7-after.pdf#page=40)
   on each ground leg. Its relative gain is
   `G = 20 log10(|cos(π u / 2)| / sqrt(1 − u²))` in dB. For an upright
   antenna `u = sin(elevation)`. For tilt t toward azimuth h use
   `u = sin(el) cos(t) + cos(el) sin(t) cos(az − h)`.
   Sweep TX tilt headings at 1° spacing, applying the **same heading to
   the reference and each comparison**. The envelope can combine extrema
   from different headings. The short-dipole alternative uses
   `G = 10 log10(1 − u²)` on both legs.
3. Take differences from the first matched 35 W observation in the same
   pass, site, audio drive and signal type. Set `p = 10 log10(W / 35)`.
   The modeled uplink change is `U = p + ΔGtx − ΔLup`, the downlink
   change `D = ΔGrx − ΔLdown`, and the predicted SNR `S₀ + U + D`.
   The residual is `S − S₀ − U − D`. The power-response plots show
   `(p, S − S₀ − U − D + p)` and `(U, S − S₀ − D)`. Only the intercept
   is anchored. The linear slope is assumed, never fitted.

This reference assumes constant transponder gain, constant spacecraft
antenna gains and polarization coupling, and a fixed receiver-dominated
noise floor. Forwarded uplink noise can also vary. AO-73 uses [separate
dipoles](https://funcube.org.uk/space-segment/antennas/). Their orientation
during these measurements is unknown. [KD5OH](http://www.kd5oh.net/sdr.html)
describes a multiband vertical, but the precise 2 m routing and pattern
during this pass are unmeasured. The ideal patterns are sensitivity cases
for both ground stations. Real vehicle ground planes, receiver gain,
interference and effective radiated power are uncalibrated. Even a fixed
loss at the reference disappears under this normalization.

## Reproduction

Verify the [evening](../SHA256SUMS) and [morning](../../ao73-matrix-20261228/SHA256SUMS)
manifests with `sha256sum -c SHA256SUMS` from each archive root. For the
recording measurements see [DATA](data-method.md), [the 4.9 W check](data-miss.md),
[evening Morse](cw-sensitivity.md) and [morning Morse](prior-method.md).
From this directory run `python3 -B compare.py` with Python 3.10+ and
Matplotlib installed. [The calculation](compare.py) rebuilds the two CSV
tables and [the plot script](figures.py) redraws the three figures.
Rendering can vary with fonts and Matplotlib version.

The [event table](comparison.csv) keeps unconfirmed measurements empty.
Singleton receivers have no prediction. Alternate SNR and residual columns
use ±500 Hz DATA flanks or closed-file timing for evening Morse, each
re-anchored to its own corresponding first value. All angles, ranges and
link deltas are recorded with extra digits for reproducibility. The
original station meters, orbit files, recording clocks, analysis choices
and reference captures determine the accuracy.

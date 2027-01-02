# Multi-site and rise/set diagnostics

This note analyzes the AO-73 pass at several web receivers to check whether
the short received-signal depression near the Cedar Park zenith crossing was
common across sites, and whether a simple satellite-range difference accounts
for it. This within-pass comparison lacks calibrated EIRP and ground
antenna measurements.

## Inputs and reproducibility

Run `python3 analyze.py` from any directory. It reads the archived, held-out
fine-series samples in `../../strength/fine/*-drift-series.csv`, the archived
20/48 Hz bin summaries in `../../strength/fine/bins.csv`, and the independent
station orbit predictions in `../../orbit/stations/`. It writes
`window-summary.tsv` and `rise-set-matches.tsv` beside this note. The orbit
sample epoch is the `DATA_START_UNIX` value in the script. Geometry is linearly
interpolated between adjacent one-second prediction samples.

Only series rows marked `valid=1` contribute. For each selected set of windows,
the script converts each stored `signal_plus_noise` and noise dBFS value back
to linear power, sums those values, then calculates the signed excess/noise
ratio `q = (sum(C) - sum(N)) / sum(N)`. Here `C` is signal-plus-noise and `N`
is the estimated noise in the same bandwidth. Thus a weak positive signal
estimate remains positive even when it is below the estimated noise floor.
`q` is not decoder SNR or margin. No missing/invalid windows are replaced by
zero. Output lists valid windows and visits. The 20 Hz and 48 Hz columns are
calculated independently from their corresponding archived power fields.

The center is the 148.48 s bin, closest to the predicted TX elevation peak
(148.728 s). The immediate shoulders are symmetric 10.24 s away, at 138.24 s
and 158.72 s. A second pair at 128.00 s and 168.96 s is supplied as a more
distant comparison. Each `q` is pooled in linear power within one receiver.
Station values are never pooled together because receivers have unequal and
uncalibrated gain, noise, filters, and recording conditions. The descriptive
center-vs-near-shoulder change in dB is `10 log10(q_center/q_shoulder)` when
both q values are positive.

The range-only expected shoulder change assumes constant satellite EIRP,
constant receiver response and noise, and inverse-square free-space loss.
At the two shoulder midpoints compute `d = (r_center / r_shoulder)^2`.
The predicted center advantage is `−10 log10(mean(d))`. The two-leg
column uses the mean of the products `d_up × d_down` for a linear relay
at fixed gain and ground power. Both compare center to the average of the
two shoulder powers. These geometric controls omit
receiver antenna elevation response, polarization, local interference, AGC,
or satellite/ground antenna directionality.

Rise/set matches pair archived bins by closest transmitter elevation from 15°
through 70° (within 0.55°), requiring at least six visits on each side. TX
azimuth and elevation come from the Cedar Park (`CP`) orbit file. RX elevation
and range come separately from each receiver's own orbit file. The displayed
`free_space_loss_set_minus_rise_db` is `20 log10(r_set/r_rise)`, so a positive
value means the setting observation has more free-space loss. The corrected
proxy is the observed dB change in q plus that range-loss difference. It is
descriptive only and is emitted only when both q estimates are positive.
Alamogordo's three source sessions are kept as separate provenance labels and
are not treated as one continuous recording.

## Results

At the center, signed excess/noise estimates remain positive but are below one
at all three main receivers. Relative to the immediate symmetric shoulders,
the center q is lower at each receiver.

| Receiver | 20 Hz center q | 20 Hz center / shoulder | 48 Hz center q | 48 Hz center / shoulder |
| --- | ---: | ---: | ---: | ---: |
| Fort Worth | 0.237 | −7.48 dB | 0.217 | −6.34 dB |
| Loveland | 0.705 | −2.24 dB | 0.340 | −3.34 dB |
| Blumenort | 0.444 | −3.90 dB | 0.286 | −3.24 dB |

At fixed spacecraft EIRP, predicted downlink changes are +0.016 dB at
Fort Worth, −0.009 dB at Loveland and −0.012 dB at Blumenort. Including
the changing uplink distance gives +0.100, +0.075 and +0.072 dB. The observed
common dip is therefore not explained by changing satellite range. Agreement
of the direction across independent sites supports a real short-lived common
received-signal change, but not its cause. The three sites differ substantially
in absolute elevation, geometry, gain, and noise, and q is not an absolute
received-power scale.

Each core site supplies 16 visits across its two nearer shoulder bins. At the more
distant shoulder, Blumenort's fit-agreement fraction is only 0.38. It is less
useful for causal inference. Fort Worth center fit agreement is 0.50, so its
very low center estimate deserves extra caution. The main three-site
observation is the synchronized direction of change. Its depth is uncertain.

The matched rise/set table has substantial local-geometry confounding. For
example, the first Fort Worth pair is at TX elevation 24.407° rising and
24.072° setting, with CP TX azimuths 16.327° and 187.408°. Fort Worth's own RX
elevation changes from 33.890° to 17.470° and range from 897.66 km to
1359.97 km, producing +3.6083 dB expected range loss on setting. Adding that
range term to the q change does not remove receiver antenna-pattern and
terrain effects. In 48 Hz, 9 of 11 Fort Worth pairs were stronger on
setting after this correction, with a median setting advantage of 2.50 dB.
Loveland also had 8 of 11 positive pairs with a median of 2.07 dB.
This is suggestive of a rise deficit. It is sensitive to the geometric
correction. At Fort Worth only four uncorrected pairs favored setting.
After allowing for the [planner’s elevation-dependent antenna
response](../planner/README.md), five Fort Worth pairs favor setting.
That sensitivity precludes assigning a loss to the rotated installation.
Loveland's receive elevation reaches only about 4° in
some pairs, making its asymmetry especially sensitive to the remote vertical's
low-elevation pattern and horizon. NM measurements come from interrupted,
separate sessions. They are partial evidence. Blumenort has numerical matches,
but its matched receive elevation is only about 6°–17° on the rise and
approximately −4.5°–1.6° on the set. The latter is near or below its geometric
horizon, so its matched q comparisons are not credible evidence about pass
directionality. Several q ratios are unresolved because signed q is nonpositive.

The operator's post-pass recollection that the 2 m vertical may have been
between the 70 cm antenna and the satellite on the rising leg, with a less
favorable ground-plane orientation than usual, is a plausible uncontrolled
local obstruction hypothesis. The antenna's physical orientation and bearing
were not recorded, and the receiver sites' propagation paths are not
equivalent. The rise/set comparison therefore cannot attribute an asymmetry to
that obstruction or to antenna mismatch. The common near-zenith dip across
sites is also compatible with a common uplink/spacecraft change. The data do
not isolate that mechanism from receiver-side changes.

## Evidence limits

These summaries are based on one pass and short, overlapping waveform visits.
The visits are not independent statistical trials. There are no calibrated
receiver gains or simultaneous local noise-floor truth measurements. A common
change in q is evidence of a common received-signal variation after the
recorded processing. It cannot establish that satellite power changed. The
range-only control excludes only the small inverse-square distance change at
the zenith shoulders. Rise/set differences cannot estimate a TX pattern
without known antenna orientation and comparable receiver response. Preserve
these limits when using the result to revise link budgets.

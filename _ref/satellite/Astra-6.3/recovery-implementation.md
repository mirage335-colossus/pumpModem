# Passive recovery in the native satellite receiver

**Later update.** See [automatic beacon visits and the held-out fifth pass](spacing-grids-and-corrections.md#conditional-learning-from-one-radio). Ordinary automatic listening can now visit eligible direct references. The solver also tests the current fit before replacing or retiring it. An area requires two later validation groups, while Exact site requires one. The original description below records the earlier schedule and acceptance rule.

The implementation in [recovery.cpp](../../../src/satellite/recovery.cpp)
provides a bounded search schedule and a conservative, station-specific
frequency forecast correction. It does not solve the general orbit determination
problem or produce a new TLE. The broader methods and contrary results in
[passive orbit estimation](passive-orbit-estimation.md) and
[passive replay](passive-replay.md) remain important. In particular, the measured
VHF replay found a fitted TLE alone less predictive than the original on its
later observations. Its accompanying frequency correction mattered.

## Listening schedule

The radio is narrowband and only one window is observed at a time. Each
40-second UTC slot selects the center of a 2,400 Hz usable RF window. For USB,
the suppressed-carrier dial is 1,500 Hz below the center, for 300–2,700 Hz audio. Adjacent tile
centers are at most 1,800 Hz apart for ordinary catalog bands, leaving overlap.
The nominal downlink passband is extended by 30 parts per million on each
side for unmodeled Doppler. A separately located beacon receives its own
similarly expanded interval. A visit to the nominal beacon is included.
Overlapping intervals are merged. The tile order rotates on successive
sweeps to reduce permanent alignment with periodic FT transmissions.

The schedule is deterministic from UTC and the catalog mode. The caller should
use the actual applied dial and listen only after the rig has settled, retaining
gaps and retune times. A visit shorter than two 15-second FT8 slots, or one
crossing a slot boundary, can miss a burst. Even a full dwell does not ensure
an emission or a decode. A rapidly moving carrier can cross the usable filter
during a burst. A full sweep can exceed a LEO pass, and multiple modes compete
for the one radio. Longer listening, follow-up of a promising track, and
different offsets or dwell lengths may improve coverage. The schedule offers
no proof that an unobserved satellite is absent. The ±30 ppm bound is an
engineering search assumption for ordinary Earth satellites, not a guarantee
for all orbits, frequency converters or unknown uplinks.

The separate beacon sweep uses the same 40-second slots and overlapping
windows, covering the nominal beacon ±30 ppm plus 500 Hz on either side.
It includes a nominal-frequency visit and rotates its tile order. The caller
can alternate it with a general passband sweep. The 500 Hz guard is a search
allowance, not a measured oscillator specification.

The receiver should record actual time and RF for each positive observation.
Power excess is a candidate, and a decoded FT4 or FT8 message establishes the
modulation only. Another satellite, terrestrial interference or a different
uplink can occupy the same window. Only associate a measurement with a direct
beacon when independent evidence supports its identity and frequency. Unknown
relayed SSB and FT messages must not be supplied as direct beacon observations.
See [single-radio recovery](single-radio-recovery.md) and
[FT4 search](ft4-search.md) for ambiguity and the limitations of missing hits.

## Forecast correction

For a fixed site and known direct beacon frequency `F`, the first-order
predicted received frequency is F(1 − range_rate/c). Positive range rate
means recession. The fit evaluates a time displacement
`shift + rate × (UTC − reference_UTC)`. To keep the observer's inertial
direction at the actual UTC, the station longitude is rotated by the
approximate mean sidereal rate before the shifted propagation. The reported
subpoint is rotated back. The range-rate calculation includes the derivative
of the time displacement by differencing range at ±0.5 seconds when rate is
nonzero. This approximation omits a detailed light-time and clock model.

Measurements must span at least 15 seconds with at least three separated
samples per pass. The code retains at most six pass groups and 16 samples per
group. It searches phase over one nominal period on each of the first two
training passes, keeps several distinct seeds, and tests bounded phase unwraps
with absolute time-warp rate at most 0.003. A constant frequency bias is
estimated on training data, bounded to ±1,000 Hz. Candidate fits require a
visible geometry and are refined against at least three training passes. The
last pass is held out. The current training RMS gate is 12 Hz and the holdout
gate 15 Hz. Several close alternatives can reject a result. The solver
also estimates a separate constant frequency bias for the original orbit
using the same training observations. Where this baseline has admissible
geometry and bias, the candidate's RMS on the later pass must be strictly
lower. Neither trajectory nor bias is adjusted on that pass. An inadmissible
original orbit, for example one predicting a site below the horizon at an
observation, cannot supply a numerical baseline. Passing the absolute gates
in that case gives no quantitative estimate of an improvement ratio.
The thresholds
are engineering choices for this prototype and have no measured probability
of false association. Observations from a new site, element epoch or beacon
reset the fit. One recovery instance has one owner. The panel snapshots the orbit and samples, then runs at most one fit on a
background worker. A context change invalidates its pending result. The
synchronous test entry point uses the same solver. The reference epoch is
translated to the last validation sample, keeping the same trajectory. The
panel limits use of the resulting adjustment to seven days from that epoch.
The input TLE stays intact. If there is too little new data to launch a
job, the current correction stays in use until expiry. A completed fit
that fails validation withdraws it and reports the reversion. Saving then
keeps the evidence and original elements without the rejected trajectory.
An older saved snapshot remains unchanged. Check UTC and reacquire after
clock changes. A good result on one later pass is an acceptance test, not
independent evidence of reliability across future passes. Overlapping
updates can reuse that pass and create selection bias.

This fit can fail when the orbit plane, eccentricity or drag changed, or when
phase and clock drift are confounded. A 1 ppm radio reference error at 435 MHz
is about 435 Hz. A constant nuisance bias cannot account for changing thermal
drift or a misdated retune. A slow GEO Doppler curve can be too weak to identify
phase or rate. The finite seed search and coarse phase approximation can miss
the correct alternative. A numerical minimum and a small held-out residual do
not certify uniqueness, correct satellite identity or an accurate uplink.
An independent site and longer, diverse arcs can challenge a local fit.

The [native tests](../../../tests/test_satellite_recovery.cpp) exercise
synthetic RS-44 geometry with a displaced phase, rate and fixed bias, a
separate beacon frequency, invalid inputs, and unrelated moving tones. The
same model generates and fits the synthetic observations. No live IC-7100
capture, independent orbit truth, or cross-site transfer is qualified by
these checks. The correction is useful for a local forecast only within the
tested assumptions.

Retained observations can be saved as UTC and absolute RF Hz using
`Recovery::samples()` and restored in any order with `Recovery::seed()`.
Restoring alone does not fit. A new, later live observation can trigger
validation. The retained sample list is chronological and limited to 96
measurements. Save the orbit identity and full elements, station, nominal
beacon, calibration and observation provenance alongside the samples.
Discard or revalidate them when those inputs change. The stored frequencies
alone do not establish the association or carry a new TLE.

## Recent evidence and its limits

Park, Kim and Seo's [November 2026 preprint](https://arxiv.org/abs/2611.02377)
shows how timing assumptions affect association in passive power scans.
For three hours of Starlink and OneWeb monitoring, 19 of 69 segments had
a slope-compatible candidate at zero shift, versus 56 at their selected
19-second effective offset. These are candidate counts. A match does not
prove a unique identification or a physical receiver clock offset. The
authors also compare trajectory shape. They start with candidate TLEs and
wideband SDR monitoring. The [single-station study by Deng et al.](https://www.mdpi.com/2072-4292/16/5/912)
uses a different route with stable pilots, a constrained initial orbit and
multiple passes. The [evidence review](passive-evidence.md) explains why
its comparison to TLE positions is not an independent orbit truth test.

For a single narrow SSB channel, retain the measured UTC and tune history
before trying any timing alignment. A possible extension is to score
candidate slopes and curvature on separated segments, fitting a common
clock shift across several objects before attributing timing to any one
orbit. Compare against stationary interferers, drift-only tracks, nearby
relays and sender-compensated FT bursts. Require later independent data
after choosing these hypotheses. A broad scan's reported positioning
accuracy cannot calibrate this receiver's false association rate.

[Henault and Guimond, 2025](https://doi.org/10.1016/j.asr.2024.12.073)
report an experimentally validated SCISAT orbit estimate using Doppler and
interferometry from two collocated antennas. Their reported order of 100 m
and 0.1 m/s in less than 15 minutes is evidence for the combined measurements
and their surveyed antenna system. It does not establish that one omnidirectional
radio observing an amateur transponder can achieve the same result. Their
frequency model includes an unknown oscillator offset.

[Lei and colleagues, 2026](https://doi.org/10.3390/s26185932)
describe TLE-initialized, adaptively weighted multi-station Doppler estimation
and discuss weak state directions and clock drift. Their real Iridium NEXT
experiment reports improved user positioning with the estimated states.
That result depends on multiple stations and their signal model. An elevation
weight alone cannot identify an unknown uplink or reject an unrelated
co-channel tone. Consider calibrated independent sites and uncertainty-aware
weighting if the station-specific correction proves inadequate.

[The network study in GPS Solutions](https://doi.org/10.1007/s10291-025-01963-0)
also relies on geometric and temporal diversity across a regional network.
Its simulation results are not single-radio performance estimates. These
studies support testing the effect of measurement geometry and nuisance clocks
before releasing more orbital parameters.

## What would be needed for a new TLE

Retain original TLE lines, their epoch, site, radio and sample-clock calibration,
raw time-tagged observations, uncertainty, association evidence, and untouched
later passes. A future estimator could initialize an SGP4 mean-anomaly and
mean-motion correction from the phase fit, then reinitialize SGP4 for each
trial and fit the actual observations. The time warp above also shifts
precession and cannot simply be copied into the mean anomaly field. Check
alternative revolution counts and fit frequency and timing nuisance terms.
Use multiple arc directions before releasing plane or eccentricity parameters.
Drag requires a sufficiently long informative arc. The printed derivatives
are not independent SGP4 steering terms.

Evaluate the original orbit, frequency bias alone and candidate elements on
the same later passes. Inspect condition numbers and uncertainty under wider
priors, signal misassociation and station calibration changes. Export only
after repropagating the rounded fixed-width lines with valid checksums and
recording the estimate's source and epoch. A new epoch requires a proper
inverse SGP4 mean-element fit. Never describe an empirical site correction
as catalog-quality elements. See the [worked fits](passive-replay.md),
[TLE field conventions](tle-and-omm.md), and
[Vallado and Crawford's SGP4 orbit determination paper](https://www.agi.com/getmedia/39407050-3825-45bc-b794-23e09397a8ad/SGP4-Orbit-Determination.pdf?ext=.pdf).

# What a passive receiver can predict after a pass

21 December 2026 UTC · Cedar Park, Texas · 8 kHz beacon and 12 kHz FT4 audio

**A direct beacon helped tune a later pass.** Freezing a correction from
one LASARsat recording cut the RMS discrepancy on the next recording from
305.20 Hz to 3.00 Hz at the public city preset. Four saved peaks reproduced
4.70 Hz after restart. An RS-44 caller provided a useful relative frequency
track. A JO-97 caller showed how easily an apparently valid decode can
mislead a tracker. There is still no demonstration here of an improved
physical orbit from real measurements.

This study separates three decisions.

| Observation | Defensible use in Data Pump | Independent check still needed |
|---|---|---|
| Narrow moving peak near a known beacon | Center the same receive window briefly | A later trajectory, plus identity evidence such as a complete CW ID |
| Decoded FT burst with trustworthy slope | Test a local listening delay against other callers and passes | Performance on later passes and on callers outside training |
| Many absolute beacon RF observations | Test a bounded timing displacement and rate about one set of elements | Held-out passes, comparisons to competing fits, sensitivity to station error |

None measures AB3PI's radiated power, a relay's gain or a universal clock
correction. The [power study](ft4-received-levels.md) and [relay scenarios](relay-envelope.md)
address different unknowns. Prior [orbit recovery](passive-orbit-estimation.md)
and [slope-only research](relay-slope-tracking.md) remain useful for the
geometry and baseline algorithm.

## Why a good center can coexist with a bad orbit

For a beacon, a first-order residual in Hz is approximately

    measured RF − predicted RF
        = spacecraft frequency error − receiver frequency error
          − (carrier / c) × range-rate error + measurement error.

UTC error, the propagation model, receiver position and the timestamp
assigned to a stepped dial all affect the range rate being compared.
Over a short arc a small phase error looks almost like a constant RF
offset. The slope and its change through closest approach give additional
information. Repeated geometry can reproduce an error. A second pass helps
test operational usefulness but cannot uniquely allocate the offset.

* [Deng et al., Remote Sensing 16, 912 (2024)](https://www.mdpi.com/2072-4292/16/5/912)
  describe an actual single-station orbit-determination framework using
  initial search, association of multiple arcs and dynamical estimation.
  This is evidence for the value of a series of attributed measurements.
  Two short clips and a carrier residual have far less information.
* [Estévez's linear-satellite experiment](https://destevez.net/2017/10/wsjt-x-and-linear-satellites-part-ii/)
  tests a delay approximation with earlier elements. It motivates trying
  an along-track shift before changing several elements. The sender's
  uplink can still contain independent errors and the best delay for one
  geometry can be poor on another.
* [Park, Kim and Seo, November 2026 preprint](https://arxiv.org/abs/2611.02377)
  test time alignment, slope and segment shape on unlabeled UK wideband
  observations. Their result cautions against attributing clock error to
  the orbit. Their constellation, measurement bandwidth and positioning
  objective differ substantially from one amateur USB receiver.
* The [2026 relative clock analysis](https://www.mdpi.com/2226-4310/13/10/944)
  explicitly treats the conditions under which two receivers observing
  common emissions can distinguish time, frequency and phase. Its
  two-channel observables are unavailable here. Even a stable LASARsat
  residual cannot establish the 70 cm radio error in parts per million
  to apply at 2 m. A simultaneous calibrated reference or several
  independent characterized transmitters would change the evidence.

## A frozen LASARsat forecast

The [field record](lasarsat-live-reception.md) documents a 436.925 MHz
nominal beacon, a field correction near +290 Hz and a later strong bin
near +288 Hz. The later excerpt also supports `DE OK0LSR` under a
conditional matched-tone replay. That result supplies identification
evidence independent of our choice of frequency score, but uses the
same received audio. In particular, the Morse threshold sweep is not a
blind recognition trial.

The [native experiment](calculations/beacon-holdout.cpp) uses
[the recorded dial history](calculations/lasarsat-dials.hpp) and the
[earlier](measurements/261221_042424.wav) and [later](measurements/261221_060243.wav)
25 s excerpts starting at 04:24:24.001 and 06:02:23.000 UTC, about
98 minutes apart. It uses the public Cedar Park preset at zero height.
This allows reproduction without publishing the station location.
Repeating with the operator's more precise coordinates at the same assumed
height gave +289.27 Hz and 287.83 → 3.38 Hz RMS. Site choice alone
changes the inferred frequency offset by about 16 Hz.

1. Feed 100 ms blocks to the production power detector with a predicted
   slope. Exclude dial steps and the following 200 ms. Convert to absolute
   RF using the logged dial. Keep the strongest peak within ±500 Hz of
   predicted RF in each elapsed second. Command time is an approximation
   to when the IC-7100 actually settled.
2. Freeze the original extraction as a common score set of 18 earlier
   and 14 later peaks. Also repeat extraction for each candidate orbit
   and slope. Estimate a center from the **earlier** peaks alone with
   [BeaconTrack](../../../include/datapump/satellite/beacon_track.hpp).
   The later data never select or refine this estimate.
3. Score each frozen estimate on the same 14 later RF samples. Report
   whether the candidate's own search could see matching later peaks,
   and whether a hypothetical USB window centered at 1550 Hz would
   contain them between 300 and 2700 Hz above the dial. Actual receive
   audio was already filtered. These calculations cannot recover missing
   RF samples or reproduce a different receiver AGC history.
4. For real TLEs also thin the earlier moving peaks through the production
   recovery buffer and re-run the restart checks. The experiment uses a
   synthetic matching receiver tag. The [snapshot tests](../../../tests/test_satellite_storage.cpp)
   separately exercise on-disk validation.

| Parent age at first clip | Later reference peaks in predicted USB, above horizon | Raw later RMS | Acquired earlier center | Later RMS after centering | Restart RMS |
|---|---:|---:|---:|---:|---:|
| 0.66 d | 14/14 | 305.20 Hz | +305.45 Hz | 3.00 Hz | 4.70 Hz |
| 2.01 d | 14/14 | 332.39 Hz | +334.65 Hz | 3.70 Hz | 3.22 Hz |
| 4.95 d | 0/14 | 1,224.40 Hz | None | — | — |
| 10.13 d | 0/14 | 3,382.28 Hz | None | — | — |
| 12.12 d | 0/14 | 4,538.86 Hz | None | — | — |
| 20.95 d | 0/14 | 10,430.02 Hz | None | — | — |
| 24.93 d | 0/14 | 11,075.19 Hz | None | — | — |

See [all rows](calculations/beacon-holdout.csv). The two-day case
originally retained four sparse points but failed the restart trajectory
check. The original restored offset and RMS fields were both unavailable.
The [later sparse check](#rechecking-sparse-receive-history) restored
+331.00 Hz and gave 3.22 Hz on the same later reference peaks. These
were the only two fields to change in the 11 rows. At
4.95 days the earlier gate still found three candidate peaks, while
**none** of the reference peaks would have been in the intended passband.
The two oldest solutions also place both excerpts below the horizon.
A narrow listener can fail before fitting even starts.

The artificial −2 s perturbation illustrates selection effects. Reusing
the reference peaks for training yielded 5.79 Hz later RMS. Re-extracting
the peaks under that perturbation yielded 27.09 Hz. The +2 and ±10 s cases
produced no accepted early center using their own gates. All clips were
selected for existing evidence. Peaks within a clip are correlated and
the criterion for the original extraction favors that prediction. Treat
these as conditional examples of cross-pass tuning, not a success rate.

### Direct-beacon implementation

The [live panel](../../../src/gui/matrix/satellite_panel.cpp) and
[synthetic survey](../../../src/satellite/simulation.cpp) compare absolute
received RF with the geometric prediction **before** local centering.
The tracker tests fixed RF as a rival explanation, limits votes to one
per epoch and requires resolved intermediate levels. A narrow arc needs
at least three temporally separated peaks, 32 Hz of predicted and
observed excursion and agreement within 12 Hz. A fourth consistent vote
allows the median center within ±500 Hz. A newly confirmed arc can supply
its earliest measured point within the preceding 10 s to the sparse orbit
history. No samples are invented by extrapolating back to the start.

After a gap of at least 30 minutes the first new qualifying arc checks the
frozen center before replacing it. A disagreement over 24 Hz while a
center is current clears it and quarantines competing candidates for 90 s.
A center expires 24 h after its last supporting measurement. Search bands
can qualify a falling arc for orbit work without teaching the local dial
a wide offset. The simulator holds the receive center across a dwell,
includes it exactly once when reconstructing RF and leaves the generated
trajectory independent of the estimated correction.

#### Later check with every detected peak, 21 December 2026

There is a consequential difference between the strongest-per-second
experiment above and streaming USB reception. The latter supplies **all**
qualified detector peaks. In the first LASARsat recording the receiver
initially learned about +306.5 Hz. Multiple weaker lines also moved with
the predicted Doppler. In the 200 ms replay one such group caused the
old consistency test to discard the center about 11 seconds into the
recording. The receiver could still read `OK0LSR`. Recovering text alone
would have missed this failure.

The [native replay test](../../../tests/test_satellite_cw.cpp) now splits
at logged tuning changes, interpolates the virtual dial, and uses the
[same midpoint association](../../../src/satellite/dial_history.hpp) as
the live listener. It sends every detected power peak inside the ±500 Hz
gate to the [motion test](../../../include/datapump/satellite/beacon_track.hpp).
No identifier, peak selection from the other pass, or known offset is
given to this estimator. The public Cedar Park preset, recorded commands
and original elements are common to both callback sizes.

| UTC excerpt | 200 ms callback | 250 ms callback | CW result in both |
|---|---:|---:|---|
| 04:24:24 | +306.70 Hz | +306.70 Hz | OK0LSR |
| 06:02:23 | +304.20 Hz | +304.20 Hz | OK0LSR |

These are **separate estimates** from the two existing excerpts. The
small difference tests repeatability of the tuning neighborhood. The
chronological experiment above remains the test of an earlier frozen
center applied to later measurements. The estimates at the public preset
need not equal the +290 Hz used at the actual station. This regression
was developed on these recordings. Independent recordings would be
needed to estimate performance on unseen stations, signals or radios.

The moving hypothesis retains peaks within 3 dB of the strongest
eligible peak seen so far in each UTC second. An arc with fewer
independent votes than the existing track cannot displace it within
the 90 s history. This addresses a second failure where using the
strongest peak alone still let a late group shift the first recording's
250 ms result to +327.10 Hz. Comparable competing tracks can still
invalidate a center. This is a streaming heuristic. A vote already
acted on cannot be withdrawn retrospectively. A weaker real carrier can
lose to interference, and closely spaced spectral components need not
represent independent transmitters. The comparison leaves the detector
threshold, FT4/FT8 processing and wide-search acquisition unchanged.

There is a second ambiguity. A stationary audio tone added *after* the
tuner rides the commanded dial when converted back to RF. Following the
predicted frequency continuously can make that tone look like a beacon.
Live controlled reception of a direct beacon can hold the physical dial
for three UTC seconds, following the cadence of the
[later field pass](lasarsat-live-reception.md#held-out-pass-0602-utc).
The midpoint frequency is used when endpoint excursions plus site
allowance fit the 200 Hz guard. Software continues to follow Doppler.
The simulator currently represents continuous compensation and does
not reproduce physical CI-V settling delays.

The live test compares every nearby peak against a fixed-audio rival,
including weaker peaks between dial steps. It needs three observations
at least 0.9 s apart within 12 Hz of the current audio peak, while
predicted **physical** audio spans at least 32 Hz. Such a peak does not
train the receiver. With insufficient relative motion the original RF
comparison remains in effect. A perfectly tracked local tone can still
be indistinguishable from a spacecraft. This check needs the actual
physical dial at the measurement epoch. Sparse stored RF and simulated
virtual audio alone cannot supply it.

The literature supports checking the trajectory and controlling outliers.
[Vierinen et al.](https://agupubs.onlinelibrary.wiley.com/doi/full/10.1002/2014RS005434)
combine predicted Doppler with an outlier-screened spectral track for a
dual-channel beacon receiver. A
[2026 Iridium and Orbcomm study](https://www.mdpi.com/1424-8220/26/24/7833)
uses robust fitting for receiver positioning and explicitly retains
ambiguity between receiver, spacecraft and ephemeris errors at Doppler
crossings. These different instruments and estimation problems do not
establish our numerical thresholds. In particular the LASARsat offset
is unsuitable as an absolute calibration for another satellite's uplink.

#### Rechecking sparse receive history

The two callback sizes exposed another failure in the original receiver.
Replaying the early clip through the streaming detector and four-second
measurement thinning produced the following results. Measurements have
been rounded here. The calculations use the original unrounded Hz.

| Callback | Saved residuals at the public site, Hz | Original restart | Revised restart |
|---|---|---:|---:|
| 200 ms | 306.400, 298.676, 316.298, 306.787 | +306.59 Hz | +306.59 Hz |
| 250 ms | 306.399, 298.682, 304.431, 311.183 | No center | +305.42 Hz |

The earlier comparison required three points to be within 12 Hz of
the final point. In the second row one difference was 12.5 Hz. All
four observations lie within 7 Hz of their common median. After normal
chronological replay, a receiver still lacking a center can recheck the
last 90 seconds of eligible saved measurements. It requires at least
four independent epochs, resolved intermediate motion and the original
32 Hz excursions in both predicted and measured RF. Every retained
point in that arc must be within 12 Hz of the median and within 500 Hz
of its own geometric prediction. A stationary rival, dispute or existing
lock precludes this fallback. The last observation sets the expiration
clock. No synthetic measurement enters orbit fitting.

In the separate strongest-per-second calculation above the two-day
parent gave +326.23, +324.39, +335.77 and +338.40 Hz. A common center
now survives despite a 14 Hz span. Such a short arc could also contain
real drift. Its independent later score is useful for this geometry
alone. The later recording by itself gave only three thinned live peaks
for each callback size. Neither set restores a center. The
[streaming regression](../../../tests/test_satellite_cw.cpp) checks both
outcomes, independent of the [historical-element calculation](calculations/beacon-holdout.cpp).

[Receiver history](../../../include/datapump/satellite/beacon_history.hpp)
replays recent, matching, above-horizon, unexpired observations at the
same nominal site and radius up to five miles. The snapshot binds the
TLE and site. New `OBSRX` rows also require a radius and a nonzero
fingerprint of the USB serial. The fingerprint is a local match hint,
neither authentication nor anonymization. A different known receiver,
a conflicting track, a changed orbit fit and stale evidence invalidate
reuse. The same serial after external recalibration is a remaining
ambiguity. Legacy untagged `OBS` data can support the original orbit
estimator only. Neither path writes new mean elements.

The independent `RECEIVER` snapshot field now retains a known receiver
fingerprint for the learned data after validation retires peak eligibility.
Older tagged peaks can supply a missing fingerprint. Conflicting tags
invalidate the snapshot. Entirely untagged history has unknown provenance.
**Reset learning** covers same-device recalibration. Save a new snapshot
to preserve a reset. This retains the source elements. A clock rollback
requires rechecking the UTC order of observations and fits as well.

The direct comparison applies to the eligible AO-7, FO-29 and RS-44
beacon modes as well as LASARsat. It excludes the ground-fed QO-100
reference, modulated telemetry and FM speech. The approximately +290 Hz
net offset with slow illustrative variation is injected only into
LASARsat audio in the non-reference spacecraft scenarios. No other
spacecraft inherits this measured scale.

## Compensated and fixed ground uplinks

The [RS-44 report](rs44-live-reception.md) gives measured minus
predicted slopes of −0.09, +0.23 and −0.21 Hz/s. Their unweighted
RMS is 0.187 Hz/s. The reported spacecraft-frame estimates span just
2 Hz over 30 s. This is a good **relative** reference. None of the
three frequencies is an assigned beacon frequency. Their variation
does not determine the absolute spacecraft frequency error.

The [JO-97 report](jo97-live-reception.md) records a very different
sequence from KJ5PKU. Approximate post-decode fits span 420 Hz in the
satellite frame, with late slopes near −34 Hz/s versus downlink
predictions around −22 Hz/s. The native track-quality gate did not accept
these slopes. In the [trajectory test](../../../tests/test_satellite_recovery.cpp)
we deliberately grant both sequences the same 0.15 Hz/s formal
uncertainty to challenge the **next** gate. For RS-44 the test uses the
reported midpoints and rounded dial plus audio values. For JO-97 it
projects approximate reconstructed frequencies back to received RF at
the public preset. This is a counterexample derived from field data,
not a second raw-audio analysis. The RS-44 sequence passes the relative
test, the JO-97 sequence fails and neither can authorize a fit by itself.
There is no equivalently supported FT8 field measurement here.

### Receiver algorithm and limitations

For an inverting relay use s = −1, otherwise s = +1. Write positive
range rate for recession, and D = −f v/c on each leg. For an unknown
caller intercept b, predicted received frequencies have the form

    compensated    b + Ddown(t)
    fixed ground   b + Ddown(t) + s Dup(t).

Subtract the first burst **of the same caller, protocol and pass**.
This eliminates b if the carrier is unchanged. Compare both differences
and measured slopes. Count the virtual dial motion exactly once. A
change in ground tuning, a drifting frequency translator or an unrelated
signal at the same audio frequency can otherwise look like orbital error.
The sign belongs inside the uplink term, including on Mode A.

The [native tracker](../../../src/satellite/relay_tracking.cpp) uses
the [original slope gates](relay-slope-tracking.md) and these additional checks.

* Reconstruct midpoint RF only from a controlled listening dial or the
  simulation receiver. A supplied four-character locator is unverified.
  Test its center and four corners, with the same point for an entire
  sequence. Use a consistent grid across directed and CQ messages from
  the same group. Conflicting cells are ambiguous. The five samples
  do not cover the continuum of possible positions.
* Evaluate the phase interval ±12 s in 0.25 s increments using propagation
  every 3 s. Use linear interpolation for frequency, quadratic for the
  downlink slope and linear for the competing combined slope. One phase
  must explain the group. Slope tolerance is the larger of 0.4 Hz/s and
  three reported slope uncertainties. Relative RF tolerance is
  3 Hz + 0.05 Hz/s times elapsed seconds. These are engineering gates,
  without a measured probability of false acceptance.
* A group explained only by a fixed uplink, by both models or by neither
  cannot train the fit. A singleton or a sequence without a reported
  grid may supply screened slope evidence but remains pending. Relative
  motion can veto a proposed phase. It does not contribute a second
  independent vote for a repeated caller. The receiver restricts history
  to four bursts per caller, 32 per pass, eight closed passes and one
  open pass per mode. Different decoder banks can arrive up to 16 s
  out of order within an open pass. The recorded spacing of 15.003 s
  illustrates the problem with an exact slot-length cutoff.
* An eligible pass needs two callers. At least three training passes,
  three training callers, evidence on both sides of the slope curve,
  two subsequent validation passes with improvement on each and an
  unseen supporting caller remain necessary. A common transmitter
  control error can still fool multiple tests. A later poor validation
  can retire a fit. Confirmation does not extend the original 24 h life.
* `RELAYRF` preserves the measured RF alongside the original burst
  data. Legacy `RELAY` rows remain slope-only. Loading recomputes
  geometry, hypotheses and validation. A relay fit is local to automatic
  listening. Direct-beacon fits take precedence. No relay fit updates
  orbital elements, the map, transmit frequency or pass scheduling.

### Retrospective FT4 audio

The [FT4 experiment](calculations/ft-epoch-replay.cpp) uses the
[retained RS-44 burst](measurements/261221_044800.wav) and the
[earlier JO-97 AI4LL burst](measurements/261221_032322.wav). Only one
WAV per relay was retained. Every parent prediction supplies a new
Doppler rate to the original audio. Separately, estimate how changing
the dial would translate the lowest tone, the 62.5 Hz FT4 span and a
conservative 3.75 s of drift on either side. This filter test cannot
measure the energy that would have entered another receiver.

| Relay and element age | Predicted rate, Hz/s | Old dial minus original, Hz | Predicted elevation | Original recording decodes with this slope | Nominal USB fits |
|---|---:|---:|---:|---|---|
| RS-44, 0.35 d | −15.018 | 0 | 6.23° | Yes, track | Yes |
| RS-44, 32.95 d | −15.024 | +17.25 | 6.25° | Yes, track | Yes |
| JO-97, 0.72 d | −10.741 | 0 | 9.43° | Yes, no track | Yes |
| JO-97, 35.18 d | −1.321 | −1,023.82 | −5.15° | Yes, no track | No |

The [full table](calculations/ft-epoch-replay.csv) includes intermediate
dates and zero supplied slopes. Without a predicted rate the RS-44
recording did not decode, while the JO-97 recording still did. On the
oldest JO-97 prediction the counterfactual USB envelope is 3,100–3,243 Hz
and a visibility scheduler would also have skipped it. A successful
decode of preselected audio cannot establish autonomous reacquisition.

## Repeating the same visits with different stations

The [caller experiment](calculations/caller-validation.cpp) uses the
original 14 selected JO-97 visits, five minutes each, the frozen test TLE,
the public preset, 5 mile uncertainty, 0 dBi, Typical noise, Reference
spacecraft conditions, mixed power and Standard aging. It renders the
audio, runs the receiver and carries its relay history into the next
visit. Only the scoring harness sees the simulated truth. The station is
displaced inside the disk. Each score samples the entire visit at 1 Hz,
using only a correction available **before** the visit, respecting expiry.

| Uplink tuning policy | Complete visible bursts | Complete in USB | FT4 decodes | Visits starting with a correction |
|---|---:|---:|---:|---:|
| Mixed compensation | 202 | 198 | 151 | 2 |
| Fully compensated | 202 | 202 | 160 | 3 |
| Fixed ground frequency | 202 | 9 | 0 | 0 |
| Retune every 30 s | 202 | 144 | 24 | 0 |

See the [56 individual rows](calculations/caller-validation.csv).
In both mixed and compensated runs a frozen +8.75 s displacement reduced
the last two visits' geometric RMS from 165.374 to 6.459 Hz and 276.022
to 24.574 Hz. In the compensated run an earlier +7.75 s fit reduced
226.893 to 34.346 Hz. Even a useful geometric correction can be rejected
as fresh traffic fails validation. A group can look fixed within one
30 s step. No fixed-frequency calls were decoded in this particular
geometry, so it tests selectivity before the classifier. Separate
controlled tests supply decodable fixed uplinks.

Mixed callers apply fractions 0.999, 0.998 and 0.94 of the first-order
uplink correction. Fully compensated callers invert the modeled one-way
Doppler factor. Stepped callers hold a frequency selected at the previous
30 s boundary and carry an illustrative ±2 Hz slow variation. These
examples exercise mechanisms across linear relays that have FT traffic.
They do not assign measured population fractions, add contemporary
digital activity where none was modeled or claim a waveform is allowed
on a given satellite. The [traffic tests](../../../tests/test_satellite_traffic.cpp)
also check FT8 and the handling of passband edges. The [survey tests](../../../tests/test_satellite_simulation.cpp)
exercise weak and stronger beacon arcs with the same motion checks as
live listening. Weak acquisition can fail even when a carrier is present.

## How much aging to simulate

One simple default, bounded near 12 s, failed to exercise the larger
misses. No aging, Standard aging, Early pass and Late pass are separate
choices. The two signed stress cases use period P in seconds, element
age a in days and the magnitude of the line 1 mean-motion derivative
field h in revolutions per day squared.

    v = 0.35 s/day for P < 6000 s, otherwise 0.10 s/day
    q = 0.60 × P × min(|h|, 0.001)
    phase = ±0.2 P × tanh((v |a| + q a²) / (0.2 P))

The sign advances or delays the physical satellite. The analytic rate
of this displacement is included in relative velocity. The convention
at the epoch is zero rate. Orbits with periods above 7200 s, including
QO-100, receive no such perturbation. [CelesTrak's definition](https://celestrak.org/columns/v04n03/)
identifies field 1.9 as **half** the first derivative. The half already
belongs in the quadratic expression. SGP4 ignores that field in normal
propagation. Its use here supplies only a scale for synthetic error.
It has no standing as a covariance or a measured fraction of drag.

The coefficient was deliberately selected **after** comparing the
archived elements. At the midpoint of the later LASARsat clip the
24.93-day parent puts the satellite below the horizon. An initial 0.25
factor shifted the early case by 314 s and only about −793 Hz. The
reference-minus-parent Doppler difference was −11,442 Hz. At 0.60 the
shift is 661 s, the satellite is above the horizon and the difference
is about −14,417 Hz. This stress case can reproduce a missed window
of that scale. It overshoots many less severe examples. Do not infer a
worst possible error or independent predictive skill from this selection.

| Parent, evaluation point | Newer prediction minus parent | Standard | Early | Late |
|---|---:|---:|---:|---:|
| RS-44 32.95 d, FT4 midpoint | −17 Hz | −48 Hz | −56 Hz | +56 Hz |
| JO-97 35.18 d, FT4 midpoint | +1,024 Hz | −10 Hz | +275 Hz | +6,409 Hz |
| LASARsat 4.95 d at first clip, later midpoint | +916 Hz | −101 Hz | −2,245 Hz | +2,761 Hz |
| LASARsat 24.93 d at first clip, later midpoint | −11,442 Hz | +3 Hz | −14,417 Hz | −1,549 Hz |

The [shared calculation](calculations/age-stress.hpp) compares geometric
Doppler at the same UTC and site. These signs reverse the old-minus-new
dial column above. No oscillator offset enters this table. The endpoints
can have the same sign because the Doppler curve turns. They are not
interval bounds. A phase perturbation also misses cross-track, altitude,
drag-history and maneuver errors. Real examples are preferable to this
construction when appropriate archived elements are available.

The [Matrix channel](../../../src/gui/matrix/satellite_transfer.cpp)
uses both physical legs, with the correct uplink sign through inversion.
The common midpoint is charged once. The stress cases also integrate the
changing residual along the transmitted train alongside relay frequency
variation. Forecasts still use the parent and eligible learned correction.
Selecting a stress case does not increase the live radio drive, receiver
search allowance, assigned satellite gain or measured link reliability.

## Provenance and reproducibility

The calculators contain the exact element strings. Their checksums and
identifiers are checked before use. Earlier sets are dated public page
snapshots, including search-index copies, rather than a uniform archived
series. Dynamic pages may have advanced since collection. These are
alternative predictions from a small selected sample, with no independent
precision ephemeris. The current-element reference pairs are pinned in
the original reception studies.

* LASARsat, indexed 26353 and directly read 26343 from
  [SatNOGS VEYT](https://db.satnogs.org/satellite/VEYT-6615-0918-4459-6631/),
  directly read 26350 and indexed 26345 from
  [SatNOGS LLUY](https://db.satnogs.org/satellite/LLUY-1732-6975-8970-4189/),
  26334 from [Satcat](https://www.satcat.com/sats/62391) and 26330 from
  [N2YO](https://mail.n2yo.com/satellite/?s=62391).
* RS-44, [SatNOGS 26350](https://db.satnogs.org/satellite/44909/),
  [Satcat 26337](https://www.satcat.com/sats/44909) and
  [SatNOGS 26322](https://db.satnogs.org/satellite/UFYD-5782-6372-2920-6054/).
* JO-97, [SatNOGS 26351](https://db.satnogs.org/satellite/43803/),
  [WatchSat 26352](https://www.watchsat.live/sat/43803) and
  [Satcat 26319](https://www.satcat.com/sats/43803).

Build the native satellite tests using the [build guide](../../../docs/building.md).
The three C++ files above include the exact compilation and run commands
for the Linux Release tree under `build/dev`. Use the same linked
libraries as the application. The traffic experiment additionally links
`tests/satellite_fixture_elements.cpp` to freeze its simulated dates.
Compare standard output with the corresponding CSV. The Morse control
uses the [original native replay procedure](lasarsat-live-reception.md)
with the shared pinned commands. No acquisition, network or radio
service is required to repeat these experiments.

A stronger field result would need more independently identified passes
than the clips retained here. Hold entire future passes aside, including
misses. Preserve UTC and dial-readback uncertainty, compare a constant
frequency bias, the original trajectory, the accepted correction and
newer elements. Report visibility, in-band time, identities, error versus
time and wrong associations separately. Changing both the search gate
and the samples being scored can make a deteriorating prediction look
better. Until there are such observations the evidence supports local
receive tuning and tests of failure modes.

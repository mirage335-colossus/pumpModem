# Same-call transmitters and uncatalogued downlinks

**24 December 2026 · Native receiver experiments · Simulation only**

The [multi-pass extension](unknown-orbit-discovery.md) supersedes the
original limits on forecasting and probing described here. The short-track
experiments below remain separate tests of the association stage.

A callsign can describe an operator with several transmitters. Even a complete,
correctly decoded CQ and grid may be identical at all sites. A receiver also
cannot distinguish two identical signals that arrive with the same time,
frequency, phase history and modulation. The useful goal is to preserve
distinct hypotheses when the observations support a distinction, and to
avoid turning an unresolved identity into a position or a satellite name.

## What the literature supports

* The [FT4 and FT8 protocol paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf)
  specifies two different synchronization and tone layouts. In a standard
  message the first two callsign fields and the grid/report have different
  roles. A shared CQ prefix is particularly uninformative. FT4 carries 87
  DATA symbols, FT8 carries 58, and both encode 174 coded bits. The common
  code length does not make a partial observation interchangeable between
  modes. A valid check does not authenticate the transmitting station.
* [Hwang et al. on track and identity management](https://www.mit.edu/~hamsa/pubs/HwangBalakrishnanRoyTomlinJGCD2007.pdf)
  separate kinematic association from identity under uncertainty. Their
  setting is aircraft tracking. Here the data are radio-frequency
  observations at one receiver. There is no measured angle or independent
  range, and the bounded alternatives below are engineering choices.
* [Single-station LEO orbit determination](https://www.mdpi.com/2072-4292/16/5/912)
  illustrates Doppler acquisition and refinement under prior orbital
  design assumptions. A two-leg amateur relay can have an unknown uplink,
  rapidly changing frequency conversion and unrelated users in the same
  passband. The paper's performance does not establish comparable accuracy
  here. The [RS-44](rs44-live-reception.md) and [JO-97](jo97-live-reception.md)
  observations give contrasting examples of stable and moving apparent
  frequencies after removing predicted downlink Doppler.

A useful first-order model is

    f_observed ≈ f_down + b − f_down × v_down/c
                 + s × (u − f_up × v_up/c).

Here range rates are positive for recession, s is +1 for a non-inverting
relay and −1 for an inverting relay, u includes the caller's tuning and
uplink correction, and b collects relay and receiver offsets. Different
uplink sites change v_up. A fully compensated uplink can hide those
differences. Two stations can also have opposite apparent slopes on the
same satellite. Fitting one constant bias to arbitrary switches between
them can corrupt the inferred orbit.

## Three separate decisions

1. **Can the content be decoded?** The native [fragment receiver](../../../src/legacy/ft4_recovery.cpp)
   fits signed slopes, retains up to 128 history entries per mode and
   tests up to eight compatible parents. It checks target, relative slot
   phase, distinctive overlapping DATA and tone disagreement. A join
   spans at most 12 bursts and 180 s. Missing symbols are erasures.
   LDPC, CRC and re-encoding against observed tones are required. A raw
   burst stays available even after a join. Close rival words supplying
   different missing bits cause the completion to be withheld. A complete
   decode supersedes a join only for one close match at both ends of
   the waveform (6 Hz FT4, 2 Hz FT8). Its own measurements are retained.
   Ambiguous matches, including trajectories crossing only at the
   midpoint, stay separate.
2. **Do the endpoints describe plausible RF motion?** Rank frequency
   innovation and drift agreement ahead of prior message completeness.
   Over a separation T the predicted frequency change is approximately
   T times the average of the two endpoint slopes. Across gaps above
   60 s, require both slopes and the inter-burst change to have matching
   signs and at least 0.8 Hz/s magnitude. Bound the discrepancy of each
   slope from the secant by 1.5 Hz/s plus half its magnitude, and the
   integrated discrepancy by min(150 Hz, T × 1 Hz/s). A checked word
   across an incompatible retune can remain visible as **content only**.
   It cannot steer reception or train an orbit. These gates trade missed
   high-curvature signals against false joins. They imply no probability
   of common origin.
3. **Does the prediction survive later evidence?** The [blind fit](../../../src/gui/recovery/cold_track.cpp)
   keeps up to eight simultaneous alternatives per mode and 384 numeric
   measurements per passage. It extracts up to four disjoint motion
   sequences in crowded passes. In addition to the longest sequences it
   can try histories ordered by RF near a common time within each pass.
   A frozen fit is checked using a separate decoder on subsequent
   forecast visits. A checked solution can survive one contradictory arc
   without a refresh. A replay of the same arc cannot retire or promote
   it. A second independent contradiction suspends steering. Each model
   keeps one dormant alternative for up to 28 days from the original
   verification. At least three fresh readings over at least 14.5 s
   on a previously verified band must fall within 175 Hz of that orbit
   to wake it. This restores an unverified candidate, with the same
   expiry. The awakening arc cannot verify its own forecast. A later
   independent pass must do that. The bounds prevent combinatorial growth and
   can miss a valid path, especially if many sites repeatedly change
   order or cross closely. There is no general solution to site identity
   from one fading channel.

Catalog-independent [discovery](../../../src/gui/recovery/discovery.cpp)
takes a different approach. It follows up to 24 local paths, archives up
to 12 recent checked tracks and keeps at least half the visits for the
blind sweep. It does not pass an anonymous track into an orbital fit or
make up an uplink. Each checked path requires at least two independent
checked bursts spanning 30 Hz of motion and a further independently
supported burst within the earlier forecast, with error at most 80 Hz.
Measured intra-burst slopes must corroborate the motion. Steering expires
after at most 90 s. The short path number can change across a gap.
The count of tracks is never a count of satellites.

## Native tests and failure cases

| Test | Input and observation |
|---|---|
| [FT4 and FT8 fragments](../../../tests/test_legacy_ft4_recovery.cpp) | Complementary partial data at −12 and −2.5 Hz/s respectively, including a moving copy 0.38 times the stationary copy's amplitude (about −8.4 dB). Both modes recovered the repeated CQ. A 30 kHz retune could recover text only. A full prior 40 Hz away in the 15 s gate did not displace the correct weaker prefix. Both modes also recovered a 90 s pair. |
| [Several transmitting sites](../../../tests/test_gui_recovery_multisite.cpp) | A private SGP4 trajectory with the AO-7 B frequency plan, Cedar Park reception, a compensated local uplink, an uncompensated Memphis uplink, and a stationary duplicate. All share CQ K1ABC EM10. Numeric observations, not audio. Training on days 0, 3, 7 and 11 supported a day-15 check in each mode. A separate test alternates the stronger of two similarly moving frequencies separated by 1,650 Hz. |
| [Rejection and recovery](../../../tests/test_gui_recovery_initial.cpp) | A wrong first holdout retires an unverified fit. A later 900 Hz offset and its duplicate neither refresh nor destroy a checked fit. A correct later arc restores confidence. Two separated errors suspend steering. A blind return revives the same propagator. Only a further forecast arc verifies it. A separate branch checks expiry. |
| [Local cadence](../../../tests/test_gui_recovery_recurrence.cpp) | Interrupted TO-108 audio with repeated synthetic geometry. Four independent arcs forecast a fifth. This checks local receiver scheduling only. |
| [Unknown downlink](../../../tests/test_gui_recovery_discovery.cpp) | No input orbit, target list, catalog frequency pair or callsign hint. A 10 kHz search centered at 145.825 MHz with a hidden inclined orbit, two uplink sites and a direct duplicate. Both modes decoded through the native PCM receiver and obtained later RF checks. The test also rejects a direct stationary signal, reused fragment support, incompatible joins and a transmitter stepping 24 Hz every 7.5 s with only 0.01 Hz/s measured in-burst drift. |

The [unknown-source generator](../../../src/gui/recovery/discovery_sim.cpp)
sets the first uplink to compensated and gives the other a residual
proportional to 0.65 times its range rate. It adds geometric propagation
delay, a changing carrier and sample scale, a finite audio window and
Gaussian noise. It deliberately repeats traffic frequently at fixed audio
amplitude. This is a controlled separation test, not a receive-sensitivity,
link-budget or traffic-density measurement. The receiver sees PCM, start
time, dial and the operator's search interval. In the default 80-visit
example the first version logged 51 decode records and three short
tracks with later checks. Preserving close full-frame rivals changed
that to 61 records and four short tracks with later checks, including
both modes. A record may describe the same transmission as a competing
decoder solution. These are not counts of unique transmissions, sites
or contacts. Tracks can split during the one physical pass.
A quiet spacecraft, non-FT traffic, unknown frequency outside the
window, insufficient SNR, a high-curvature chirp or the wrong sideband
can defeat the search. There is no measured false-alarm rate.

The 60 s restriction initially lost every forecast-dial join in one
42-day periodic-gaps trial. The stricter signed-motion option for longer
gaps restored a checked prediction after 4.86 days of silence. The
[solar stress study](ao7-dormant-recovery.md) describes the distinct
experiments including their synthetic outages.

Build the named native test targets with the project development profile.
Run the focused cases with
`ctest --test-dir build/dev -R '^(legacy_ft4_recovery|gui_recovery_(multisite|initial|recurrence|discovery|solar.*))$' --output-on-failure`.
See the [operator guide](../../../docs/satellite-recovery.md#search-without-a-catalog-entry)
for the live USB route. These experiments used no physical radio, network
in Data Pump, over-air probes or external reception reports.

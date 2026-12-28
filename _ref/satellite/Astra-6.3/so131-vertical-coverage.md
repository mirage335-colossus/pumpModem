# SO-131 with two ground verticals

28 December 2026. This is an engineering sensitivity study for Satellite
Matrix. It does not establish an operating schedule, a measured lower
elevation limit, or compatibility of the repeater with the Matrix waveform.
See the [measurements and commands](../../../docs/validation.md#so-131-omnidirectional-page-coverage)
and [simulation guide](../../../docs/channel-models.md#matrix-satellite-fm-and-limiting-relays).

## Evidence and limits

* The [IARU filing](https://iaru.amsat-uk.org/formal_detail.php?serialnum=1086)
  identifies UNNE-1B as HADES-E2, a 1.5P PocketQube. The
  [mission page](https://www.nebrija.com/unne1b/en/index.html) describes
  ground activation and intended availability. The
  [operator's transmission overview, v1.04](https://www.amsat-ea.org/app/download/14192756/AMSAT%2BEA%2B-%2BTransmissions%2Boverview%2Bfor%2BUNNE-1B.pdf)
  gives the frequencies, packet layouts and schedules. The
  [orbit fixture](../../../src/satellite/elements.cpp) uses the high-precision
  GP record for 101101, epoch 2026-12-26 18:46:36.463872 UTC.
  The companion TLE uses the Alpha-5 identifier A1101.
* The [university's radio guide](https://www.nebrija.com/unne1b/en/radio.html)
  describes an omnidirectional dipole or monopole. Its 100 mW link example
  identifies **UReSat-1**. The 2.1 dBi example concerns a ground antenna.
  Neither is a flight measurement of UNNE-1B. The 250 mW and −124 dBm
  figures for [SO-50](so50-vertical-coverage.md) do not transfer. No
  public calibration of SO-131 transmitter power, antenna alignment or
  efficiency, polarization, tumble, receiver squelch threshold, or
  discriminator response was found. Power telemetry includes solar panel
  readings. These cannot stand in for direction-dependent EIRP.
* [AMSAT's FM list](https://www.amsat.org/live-fm-satellites/) describes
  interruptions by 200 bit/s telemetry. The December ANS-340 report in
  [AMSAT's bulletin archive](https://www.amsat.org/2026/) gives reports
  of approximately one interruption per minute. Reception and packet
  reports establish successful contacts with other waveforms. They lack
  a denominator of comparable passes and calibrated vertical stations.
* The [packet guidance](https://www.amsat.org/live-digipeater-satellites/)
  describes analog retransmission. Mode 1 opens on input level without
  a tone, receives at 145.925 MHz and transmits at 436.888 MHz. Mode 0
  is disabled and Mode 2 regenerates clocked data. No Matrix service
  is assumed in either. Wednesday digital restrictions are a reason to
  verify the current day's permitted modes. They give no automatic
  permission or availability, and the satellite remains individually
  opt-in.

## Two competing Mode 1 hypotheses

A wide enough frequency path could preserve the direct RF FSK phase
through limiting. This is the existing experimental USB-D choice. A
non-regenerative FM repeater could also reject slowly changing frequency
offsets in a voice path. In the latter control the limiter's instantaneous
phase increments pass through a one-pole high-pass at 300 Hz before
reintegration. This preserves state across keyed tone changes. The cutoff
is illustrative. The comparison holds uplink noise, output watts, page,
orientation, opening, carrier residual and receiver noise seed fixed.
The negative result means even excellent received energy cannot establish
waveform support. Characterizing the response to held frequencies on an
authorized pass would distinguish these cases. Do not infer transparency
from successful FM voice or audio packet reception.

**Field follow-up, 28 December UTC.** The [Cedar Park chirp study](measurements/cedar-park-matrix-20261228/SO-131-chirps.md)
found strong agreement across commanded and received frequency jumps
alongside substantial drift within held tones. A roughly 0.5 s relaxation
fit suggests a third response worth testing between the transparent and
300 Hz voice-path cases. The standard receiver missed the word. The
coverage estimates below remain conditional on the modeled response.

## Assumptions and calculation

Use the [shared vertical field calculation](../../../include/datapump/satellite/vertical.hpp)
and [field derivation and sources](so50-vertical-coverage.md#field-model-and-limits).
A uniform random initial antenna direction, roll and spin axis define one
rigid body. For each leg use the actual station, slant range, azimuth,
elevation, frequency and approximate Faraday rotation through a thin
350 km shell. For spacecraft axis **a** and ray **r**, directional EIRP
in watts before receive polarization and antenna losses is

    P_PA × 1.5 × 10^(-L/10) × (1 − (a · r)²).

The full signed field projection already includes the transverse pattern
and both polarization directions. Never apply that directional loss twice.
The existing 3 dB lumped polarization allowance is removed once per leg.
Peak broadside EIRP is 75.2 mW for 100 mW conducted and 3 dB loss, or
11.9 mW for 25 mW conducted and 5 dB loss. Neither is a measured PA
setting. A fixed spin axis and speed span both weak and fast-changing
paths. They cannot predict nutation or the spacecraft's actual attitude.

Sample the two legs at intervals no greater than 125 ms for a short page.
An uplink below the assumed 53 dB-Hz capture level gives no wanted signal.
Above capture the direct limiter preserves the sign of the uplink field
and adds input-dependent phase noise. The downlink antenna can independently
reverse the sign again. Extra uplink power cannot raise the output.
Account separately for signed downlink fields,
a 3 dB implementation allowance, atmospheric loss, the existing low-angle
excess loss, and typical system noise. A perfectly upright short vertical
has a zenith null. A vehicle roof, reflections, obstructions and antenna
tilt can change this substantially. Ground gain means net broadside gain.

The operator describes renewal at the minute boundary. A 2 s interruption
with UTC alignment is a hypothesis. The simulation keeps that separate
from the following telemetry opportunities, offset by 15 s to let the
two effects be observed independently.

* Operation schedules ephemerides every 180 s. At 200 bit/s the published
  656 bits occupy 3.28 s. To reflect the more frequent reported collisions,
  Variable adds a POWER-sized 49-byte interruption of 1.96 s in the two
  intervening minutes.
* Debug can use 30 s slots with variable packets and occupied-slot deferral.
  Stressed uses a 448-bit time-series equivalent of 2.24 s per 30 s. These
  cases model collisions, without treating the assumed slot phase or
  packet mix as an actual onboard schedule. Other callers independently
  remove the wanted signal in synthetic ten-second slots. Neither the
  duty factors nor the rates of capture on those slots were measured.

The study presumes a powered, enabled relay, a clear physical horizon and
correct Doppler tracking apart from the stated residual. Telemetry and
other callers are erasures of the desired waveform. Simultaneous unwanted
co-channel energy, front-end overload, terrain profiles, stale elements,
receiver local interference and service denied for an entire pass can
make reception worse. These omissions matter most near a reported edge.

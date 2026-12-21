# RS-44 and QO-100 spacecraft condition

20 December 2026. This evidence review accompanies the
[transponder budget](transponder-budget.md), [thermal noise model](thermal-model.md)
and [operational catalog](operational-ssb-satellites.md). It separates reported
behavior from possible simulation scenarios. The cited material does not supply
current telemetry or calibrated gain curves for both payloads. No probability
of failure or uniform annual deterioration can be inferred from it.

## RS-44

The [AMSAT RS-44 entry](https://www.amsat.org/two-way-satellites/rs-44/) was
updated 27 April 2025. It describes a 60 kHz linear relay, a CW beacon near
435.605 MHz and the unusually high orbit. The satellite reportedly remained
attached to the Briz-KM upper stage, preventing deployment of its
gravity-gradient boom. The arrays and antennas face outward. The account
expects strong signals with short, deep fades as the assembly rotates. The
reported configuration makes a steady, nadir-pointing antenna pattern
particularly questionable. The page does not provide a measured spin period,
polarization pattern, battery state, solar power or amplifier transfer curve.

The [2023 Radio Amateurs of Canada account](https://www.rac.ca/mivahih/2023/10/November2023TCA-medium.pdf#page=26)
gives 5 W downlink output and describes deep periodic fades during even
overhead passes. The author reports little benefit from increased uplink power
during the fades, and apparently stronger returns in less busy portions of
the passband. The observations suggest antenna or polarization variation
and possibly frequency-dependent gain control. The latter remains an
interpretation of on-air behavior, with no measured onboard architecture.
Five watts is a shared rating, not the output of every user. The account
includes successful lower-power uplinks, which depend on the station antenna
and geometry. It cannot calibrate the 0 dBi Matrix path.

### Simulation implications

* Retain continuous nominal service as one scenario. The available evidence
  supports rotational fading, but supplies no defensible universal period,
  depth, waveform, or deterministic calendar. A reproducible bounded fade can
  be tested at several periods and depths. Polarization and directional gain
  can vary separately on the uplink and downlink. A common spacecraft
  orientation may affect both, with different signs and frequencies.
* Do not infer eclipse shutdown or monotonic power loss from elapsed years.
  Array illumination may vary strongly in this geometry. The sources do not
  establish battery capacity, charge regulation, minimum bus voltage or
  power-limited relay duty. A depleted battery and a healthy buffered supply
  are distinct hypothetical cases. Keep their assumptions explicit.
* Model the common amplifier load in linear power and include relayed noise.
  A limit based on one carrier alone cannot capture other users. A separate
  frequency-selective stress case is useful given the operator observation.
  Neither the load threshold nor an AGC time constant is measured here.
* A deep fade can be caused by the uplink, downlink or both. More ground
  power may fail to improve a downlink null and can cause interference once
  the geometry changes. Keep the existing conservative uplink policy.
  No independent frequency drift measurement was found in these reports.
  Assign any oscillator excursion a scenario label and test it against
  independent orbit error.

The [AMSAT linear listing](https://www.amsat.org/live-linear-satellites/)
was updated 31 October 2026. It lists RS-44 with its normal uplink,
downlink and CW beacon and gives no recent battery or temperature data.
The listing also gives the QO-100 nominal passband and orbital longitude.
These are dated descriptions. The [operator traffic study](traffic-power.md)
is useful for checking recent observations. A missing report can reflect geographic coverage or
receiver settings. A beacon alone does not prove the linear relay is
available on every frequency.

## QO-100 narrowband

The amateur transponders are hosted on the geostationary Es'hail-2 spacecraft.
The [AMSAT-DL operating guidance](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/)
specifies the narrowband passband, 2.7 kHz maximum occupied bandwidth, full
duplex monitoring and limits referenced to beacon levels. Use the applicable
frequency segment and receive both beacon and own return. The nominal
frequency pair in the compiled catalog is a beacon reference and needs a
valid offset for a user channel. The host is distinct from the two amateur
transponders and their power-management details. No spacecraft battery
capacity or current state of charge is supplied by this guidance.

The [operator's band plan announcement](https://amsat-dl.org/en/new-qo-100-band-plan/)
identifies Bochum as the ground source of the CW and PSK beacons. The
10,489.500 MHz lower reference in the catalog therefore experiences an
uplink and the NB translator. Use [the observatory's published site](https://network.satnogs.org/stations/1662/)
at 51.428° N, 7.194° E as an approximation to the transmitting antenna.
At a nominal 2,400 MHz uplink, 1 m/s of recession from the ground source
reduces the received frequency by about 8 Hz before downlink Doppler.
That is comparable with the thermal disturbances below. It would be
misleading to learn an orbital correction from a one-leg fit to this tone.
The simulation uses a fixed frequency reference and a fixed illustrative
uplink level. Actual ground precompensation and gain changes are unknown.

In its [2019 settings announcement](https://amsat-dl.org/anpassung-der-betriebseinstellungen-des-nb-transponders-von-qo-100/),
AMSAT-DL described reducing transponder gain by a further 6 dB and increasing
beacon uplink power by 5 dB. The change reduced the forwarded noise and had
little effect on weak-station S/N in the described equipped receiver case.
[Independent monitoring](https://destevez.net/2019/03/changes-to-the-qo-100-nb-transponder-settings/)
estimated the gain change at about 5 dB. This discrepancy is an example of
measurement and operating-point uncertainty. It does not establish a
constant annual loss or imply that all users lost 6 dB of S/N.

The [2020 oscillator study by pabr](https://www.pabr.org/radio/qo100lo/qo100lo.en.pdf)
compared a GPS-referenced ground beacon after subtracting predicted orbital
Doppler. It described residual excursions of roughly 10 Hz and possible
heater-associated rises near 5 Hz over 15–20 minutes. The interpretation of
the regulator is tentative. A September 2020 eclipse trace showed a
frequency response during continued transmission. Geostationary eclipse
seasons can last up to approximately 72 minutes per day near equinox,
depending on geometry. The quoted times and amplitudes describe that study,
not a guaranteed current waveform. Ground reference errors and ephemeris
errors still matter. This is an observational engineering study.

In a [2023 QO-100 wideband measurement](https://destevez.net/2023/04/measuring-the-qo-100-wb-transponder-power-budget/),
Estévez found beacon variations up to about 2 dB as other stations appeared.
In the measured compressed region, a 5 dB input variation gave about 1.5 dB
of output variation. The analysis assumes a stable beacon uplink and
receiver G/T, and also discusses slower variations of uncertain origin.
This was the wideband payload. Its measured curve cannot be assigned to
the narrowband transponder. It provides a useful counterexample to constant
gain under changing aggregate load.

The [2026 satellite link budget study](https://doi.org/10.3390/s26051515)
uses assumed conversion and antenna gains in its QO-100 example. A derived
carrier EIRP is a scenario reference and needs independent confirmation before
it can constrain a present-day saturation model. See the
[reference-plane discussion](transponder-budget.md).

### Simulation implications

* Treat GEO solar illumination and Earth shadow geometrically. A buffered
  geostationary host may continue operating through eclipse. The observed
  2020 signal is evidence against automatic shutdown at every eclipse.
  A hypothetical exhausted-battery case can test recovery without claiming
  that the real host behaves that way.
* Couple a bounded thermal state to sunlight and dissipation. Use a small
  slowly varying frequency residual, with optional heater-like disturbances,
  as a scenario informed by the historical observations. Residual frequency
  belongs to the translator and should remain distinct from orbital Doppler
  and from receiver oscillator error. Test the sign appropriate to the
  non-inverting QO-100 plan.
* Aggregate wanted signals, other stations and forwarded noise before a
  shared compression model. The 2019 operator change and the wideband
  measurement support testing variable gain. The actual narrowband knee,
  intermodulation products and recovery time remain unknown. Applying the
  wideband measurement as a narrowband calibration would overstate the evidence.
* The nominal QO-100 transponder has a broad Earth footprint and directional
  microwave antennas. A single isotropic terrestrial gain does not model
  dish patterns, converter losses, rain or a station at the coverage edge.
  Keep uplink and downlink noise, gain and interference separate.
  The source study and current operator rules do not establish reliable
  omnidirectional service.

## Comparing scenarios

For either payload, estimate the wanted output from its actual input and a
small-signal gain, then apply a shared power constraint to the combined
signal and noise. If the available amplifier power is reduced, all signals
can lose gain together. The effect on end-to-end C/N₀ depends on which
receiver contributes the dominant noise. Avoid charging the same power
reduction again as propagation loss. A linear envelope model can describe
compression qualitatively while missing adjacent-channel distortion and
speech peak-to-average behavior.

Compare nominal, reduced-power and stressed scenarios at the same station,
time, geometry and traffic. Record the power, gain, frequency error and
relay availability separately. Repeat with the same physical timeline at
different simulation speeds. Use complete Matrix reception and closure as
outcomes, and measure how often a frequency error is incorrectly assigned
to the orbit. Scenario weights are unknown. Keep live forecasts conditional
and require actual operator monitoring. Passive signals alone generally
cannot separate changed uplink drive, antenna fading and transponder gain.

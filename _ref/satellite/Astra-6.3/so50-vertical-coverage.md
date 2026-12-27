# SO-50 and ground verticals

27 December 2026. Engineering simulation for the 500 Hz Matrix FM-D page.
See [replay results](../../../docs/validation.md#so-50-omnidirectional-page-coverage)
and the [sampled FM path](../../../docs/channel-models.md#matrix-satellite-fm-and-limiting-relays).

## What is established

[AMSAT's spacecraft description](https://www.amsat.org/two-way-satellites/so-50-satellite-information/)
specifies a top-corner VHF quarter-wave receive antenna and a bottom-corner
UHF quarter-wave transmit antenna tilted 45 degrees inward. It lists a
−124 dBm receiver, a 15 kHz IF, gated audio and a **250 mW transmitter**.
That last number is conducted power. Neither EIRP in a given direction nor
current output after years in orbit is specified. The nominal frequencies
are 145.850 and 436.795 MHz. The 67 Hz access tone and a ten-minute timer
are distinct. The [FM operating list](https://www.amsat.org/live-fm-satellites/)
confirms the timer. Its warning about 200 bit/s telemetry applies to
SO-131. No measured distribution of SO-50 channel occupancy was available.

The [AMSAT introductory article](https://www.amsat.org/wordpress/wp-content/uploads/2023/06/For_Beginners_Compilation.pdf#page=22)
strongly recommends gain on receive. Its experience concerns ordinary FM.
Here the proposed receiver searches one sideband for a long keyed
waveform. The existing [local receive survey](ic7100-field-log.md#so-50-05060520-utc)
was inconclusive despite a high pass. It provides no measured threshold.

[AMSAT's discussion of spin and aspect](https://amsat.org/wordpress/xtra/Orbital-Mechanics.pdf#page=44)
and [a study of spinning, magnetically aligned LEO spacecraft](https://doi.org/10.1002/eng2.12402)
support modeling polarization and antenna pattern jointly. Neither
establishes SO-50's body motion. The [SO-50 operator discussion](https://mail.amsat.org/archives/pipermail/amsat-bb/2016-June/058878.html)
also points out that aspect changes even for a stationary body. A fade
alone cannot establish a rotation period.

## Field model and limits

The [implementation](../../../include/datapump/satellite/so50.hpp) draws a
uniform receive axis, roll and independent spin axis. It rotates both
whips together using the same angular displacement. The VHF and UHF
fields are therefore related even for a pair of stations that see
different azimuths and elevations. The two stations retain independent
terrain angles, slant ranges and broadside gains.

For local vertical **z**, unit sight line **r** and unit spacecraft whip
**a**, the received field without ionospheric rotation is proportional to

    sqrt(1.5 × 10^(-1/10)) × [z · a − (z · r)(a · r)].

This is a transverse projection with a short-dipole approximation
([MIT, lecture 18](https://www.ocw.mit.edu/courses/6-013-electromagnetics-and-applications-spring-2009/MIT6_013S09_lec18.pdf#page=6)).
The directivity 1.5 and assumed 1 dB loss apply at the spacecraft. At the
ground, 0 dBi means net broadside gain after feed loss. Retain the field
sign on the downlink. A null can reverse carrier phase. The projection
already includes both patterns and linear polarization alignment. Remove
the ordinary 3 dB polarization allowance on each modeled leg, retaining
the existing low-angle loss, atmospheric term and system noise. A station
at 90° has a ground pattern null independent of spacecraft attitude.
Real mounts, finite ground planes, vehicle bodies and reflections can
soften, move or deepen nulls. These equations give no terrain horizon.

The [propagation review](../Fable-5.2/reviews/review-propagation-fading-scintillation.md)
motivates a second comparison using [ITU-R P.531-16, equation 4](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.531-16-202509-I%21%21PDF-E.pdf#page=7).
Use the signed magnetic component parallel to each outward ray, an aligned
dipole with a 30 µT equatorial surface field and a 350 km thin shell.
Map 5 or 20 vertical TECU **below the spacecraft** to the slant column
using the shell incidence angle. Rotate the transmitting field by
2.36 × 10⁻¹⁴ times the magnetic component in tesla times the electron
column per square metre divided by squared GHz. The angle is in radians.
Rotation on 145.850 MHz can be about nine times that on 436.795 MHz for
the same ray. This is a sensitivity study. It omits scintillation, plasma
irregularities, local magnetic anomalies and actual electron maps.

The instantaneous RF gate uses the more demanding of the published
sensitivity and the model's 53 dB-Hz capture assumption. The RF simulator
retains its approximate two-section IF, discriminator, audio filters,
remodulator, downlink SSB projection and independent receiver noise.
Actual IF shape, deviation, access and squelch dynamics are unverified.
Changing the transmitter power affects only downlink energy after capture.
Busy-channel and imposed outage cases remove the wanted field. They cannot
predict the interference caused by the replacement signal. Timer expiry
holds the wanted output off until the end of the simulated train.

Keep this fixture as a comparison when measured attitude, true antenna
patterns, receive-calibrated IQ or transmitter output measurements become
available. Only a known active relay and simultaneous uplink and downlink
observations could separate these mechanisms reliably in the field.

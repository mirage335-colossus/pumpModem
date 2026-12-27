# Low-orbit receive targets outside the linear SSB inventory

Research snapshot checked 20 December 2026. The dates below distinguish operator status from frequency plans. A pass can be silent even while the hardware is available. These are receive-only comparison targets for observing a low-orbit downlink. They do not provide a transparent SSB passband for Matrix Modem.

The receive-only scope applies to Matrix. For manually keyed repeater
operation in Legacy see [Legacy FM voice uplink power](#legacy-fm-voice-uplink-power).

**27 December 2026 update.** The original survey below covers receive-only
targets. [Matrix FM](../../../docs/matrix-satellite.md#matrix-fm-repeater-experiment)
now includes an explicit, opt-in remodulation experiment. See also the
[SO-50 vertical-antenna study](so50-vertical-coverage.md).

## International Space Station

The [ARISS status page](https://www.ariss.org/current-status-of-iss-stations.html), dated 18 December 2026, lists the Columbus module's NA1SS radio in voice repeater mode, 145.990 MHz FM uplink with 67 Hz CTCSS and 437.800 MHz FM downlink. The page forecasts a power interruption for an EVA from 22 December 18:30 UTC to 24 December 10:50 UTC. Times can change. The Zvezda module's RS0ISS radio is described as under troubleshooting and testing, with APRS active at 437.825 MHz. Its listed interruption is 22 December 18:35 to 24 December 10:55 UTC. Consult the status page for the actual configuration before a pass. [AMSAT's FM list](https://www.amsat.org/live-fm-satellites/) updated 17 December independently lists the 145.990/437.800 voice pairing and points to ARISS for status.

The [ARISS contact guide](https://www.ariss.org/contact-the-iss.html) also lists 145.800 MHz for crew voice and SSTV downlink, regional voice uplinks, and 437.550 MHz for a described SSTV system. Radio, mode and event availability vary. SSTV, APRS and astronaut voice are distinct services. The 145.800 and 437.550 MHz values are not alternative centers for the Columbus voice repeater. The [linear-satellite list](https://www.amsat.org/live-linear-satellites/) has no ISS linear transponder. The ARISS equipment descriptions identify FM voice and packet operations. A successful ISS voice reception establishes the downlink and receive chain for that event, with no evidence of a transparent multi-frequency SSB relay.

## Saudi-OSCAR 50

**Correction, 27 December 2026.** In the original survey below, the remarks
about 200 bit/s telemetry and narrow versus wide FM were taken from the
next row of the [AMSAT table](https://www.amsat.org/live-fm-satellites/).
Those observations concern **SO-131**. Only the frequencies, access tone
and timer in the SO-50 row apply here.

[AMSAT's SO-50 information](https://www.amsat.org/two-way-satellites/so-50-satellite-information/) specifies 145.850 MHz FM uplink with 67.0 Hz CTCSS and 436.795 MHz FM downlink. Its on-demand timer is described as lasting ten minutes after arming with a two-second 74.4 Hz CTCSS carrier. This is a channelized voice repeater. The timer and other users affect whether anything is audible. The [AMSAT FM list](https://www.amsat.org/live-fm-satellites/) updated 17 December gives the same nominal frequencies and warns that 200 bit/s telemetry may interrupt voice. It mentions indications of narrow FM operation and reports wide FM can work. Verify the observed modulation and receiver bandwidth locally. The list establishes the published operating description, with current use needing a dated report or actual reception.

The older [AMSAT beginner primer](https://www.amsat.org/wordpress/wp-content/uploads/2023/06/For_Beginners_Compilation.pdf#page=19) includes inconsistent SO-50 frequencies in its text and table. Use the dedicated page and current FM list for the nominal plan. A downlink near the listed frequency can also differ because of Doppler and receiver error. The published center is an initial tuning reference.

## What a receiver can infer

For a one-way signal the first-order geometric shift is minus the downlink frequency times the range rate divided by the speed of light. A conservative scale using a 7.7 km/s line-of-sight speed is approximately 11.2 kHz at 437.8 MHz and 3.7 kHz at 145.8 MHz. Actual radial velocity, Earth rotation, orbit and geometry determine the shift. The largest slope may occur near closest approach while the offset passes through zero. These estimates are not measured ISS pass values. A time-tagged recording and predicted trajectory can test the sign, scale, sample timing and continuity of the receiving chain.

Use an FM demodulator and appropriate capture bandwidth for an FM repeater. Carrier displacement within the filter mainly produces a discriminator offset; excessive displacement truncates the signal and can cause noisy audio or loss of capture. An SSB demodulator will generally produce distorted FM audio. Its narrow filter can discard modulation sidebands, so applying a digital frequency correction to recorded SSB audio cannot restore all lost information. An SSB spectral ridge in FM is not a Matrix tone trajectory. Center-frequency tracking alone cannot establish receiver sensitivity or absence of interference. Uplink detuning can prevent a repeater from relaying a signal even when its downlink is well tracked.

The [IC-7100 study](ic-7100.md) covers separate RF and audio clocks and filter limits. The radio can be used to study passive reception, subject to its actual configuration and local rules. Capture the nominal mode, bandwidth, UTC sample timing, tuning changes, signal quality and any gaps. Silence can result from a quiet repeater, timer expiry, unavailability or poor reception. An FM downlink offers a useful timing and tracking comparison. It cannot validate the linear transponder's frequency translation, its invertibility, modem sensitivity or end-to-end delivery.

## How the offline survey approximates these signals

The two FM entries are separate receive-only targets. Selecting one uses
the radio's USB-D survey filter. The predicted center is brought into the
audio passband. An unmodulated interval can give a strong beat note and
speech can spread energy across several bins. Neither establishes an FM
voice decode. The ordinary repeater's full audio would require a suitable
FM receive path. The application never interprets an FM power hit as
an FT decode, a measured orbit correction or an available linear relay.

The simulation uses two speech-like intervals of 24 s and 16 s in 180 s,
offset by spacecraft, with smooth edges. These are illustrative occupancy
examples. They are not observations of either repeater's duty or
availability. The synthetic FM is generated at 32 kHz, filtered before
decimation to 8 kHz and passed through the narrow survey response.
Direct generation at 8 kHz could fold an out-of-band signal into the
listening channel as an apparent confirmation. The traffic test includes
an offset control for that failure. Ground noise, antenna gain, range and
elevation affect the example level. The amplitude coefficient has no
measured conversion to flux, S-meter units or probability of detection.

## Nearby linear alternatives

The [AMSAT linear list](https://www.amsat.org/live-linear-satellites/) gives JO-97 and AO-73 as UHF-to-VHF inverting SSB/CW services. JO-97 is listed at 435.100–435.120 MHz uplink and 145.875–145.855 MHz downlink. Its telemetry is inoperative. AO-73 is listed at 435.130–435.150 MHz uplink and 145.970–145.950 MHz downlink with transponder operation in eclipse and 145.935 MHz telemetry. [The FUNcube team’s December 2023 update](https://amsat-uk.org/2023/12/13/ao-73-back-in-transponder-mode/) describes the restart and temperature-dependent uplink drift. These LEO spacecraft can provide a closer comparison to linear reception when active, with different frequencies and orbital conditions. Check current transponder reports for the pass.

The [December 2026 AMSAT bulletin](https://www.amsat.org/2026/12/) describes HADES-L (SO-132) as an experimental 29.472 MHz USB uplink to 436.665 MHz FM downlink service, four minutes in twelve, with no general opening announced. Two of sixteen reports through 5 December indicated the transponder was heard. It is a cross-mode example with a narrow FM output. It cannot preserve a linear SSB output spectrum. Its operation and availability require separate verification.

## Legacy FM voice uplink power

**23 December 2026.** The [SO-50 description](https://www.amsat.org/two-way-satellites/so-50-satellite-information/)
gives a VHF receiver sensitivity of −124 dBm and a 15 kHz IF bandwidth.
The spacecraft conditions and gates the recovered audio before feeding
a 250 mW UHF transmitter. Increasing ground drive may help the receiver
capture the intended signal, but it does not buy a larger share of a
linear amplifier. It can suppress another caller. Neither the receiver
figure nor the architecture establishes immunity to overload, a safe
continuous duty cycle or a guaranteed usable return. The
[ARISS contact guide](https://www.ariss.org/contact-the-iss.html)
lists 145.990 MHz and 67 Hz for the cross-band repeater. Its description
of a 25–100 W ground station for contacting the ISS does not establish a
required repeater uplink power.

[AMSAT's operating guidance](https://www.amsat.org/fm-satellites-good-operating-practices-for-beginning-and-experienced-operators/)
describes successful operation with a 5 W handheld and directional antenna.
The comparison depends on gain and pointing. A 5 W radio with 10 dBi of
net gain toward the spacecraft gives 50 W **EIRP**. To get 50 W **ERP**
from the same radio requires 10 dBd of net gain. Neither gain follows from
the word “directional.” Listen for the repeater first, wait for a clear
channel and use the minimum power needed, as also required in the US by
[47 CFR §97.313(a)](https://www.law.cornell.edu/cfr/text/47/97.313).

### Range model and limits

The [Legacy planner](../../../src/gui/legacy/satellite_panel.cpp) replaces
the former fixed 1 W Auto request with a range model for these two
repeaters. The 700 km reference and 25–50 W EIRP range are design choices
for a station with modest gain. No local measurement establishes either as
necessary or sufficient. At a fixed frequency, the inverse-square factor
follows [ITU-R P.525](https://www.itu.int/rec/R-REC-P.525/en). For predicted
slant range `r` in km and shared net antenna gain `G` in dBi, the targets
before applying the radio limit, user ceiling and RF steps are

```text
target_EIRP_W = clamp(25 × (r / 700)², 25, 50)
radio_W       = target_EIRP_W × 10^(−G/10)
```

**Theoretical examples.** At 145.850 MHz, free-space loss in dB is
`20 log10(4π r × 145850000 / 299792.458)` with distance in km.
For an isotropic receiving antenna and no other losses, input power in
dBm is `10 log10(1000 × EIRP_W) − loss_dB`.

| Slant range | EIRP | Ideal spacecraft input |
|---|---:|---:|
| 700 km, former setting at 0 dBi | 1 W | −102.6 dBm |
| 700 km | 25 W | −88.6 dBm |
| 840 km | 36 W | −88.6 dBm |
| 1,000 km | 50 W | −88.7 dBm |
| 2,500 km | 50 W | −96.7 dBm |

Even 1 W can exceed the cited sensitivity in this idealized calculation.
Extra power offers margin for imperfect paths. The model cannot measure
polarization loss, antenna nulls, obstruction, competing signals or local
noise. Its 3 dB rise compensates increasing range only from 700 km to
about 990 km. It cannot restore a weak downlink or resolve a busy channel.

Both uplinks use the 144 MHz band. [Icom lists](https://www.icomjapan.com/lineup/products/129/)
2–50 W there and 2–35 W on 430 MHz for FM. The
[RF percentage conversion](../../../include/datapump/satellite/uplink.hpp)
is a nominal control model. The first positive step on 2 m corresponds to
0.5 W in that model, below the published range. An explicit smaller
selection declares measured station output at 1% with external losses.
At very high gain even the first step can exceed 50 W EIRP. Check the
warning and verify actual output independently. The
[operating guide](../../../docs/legacy-modem.md#live-satellite-operation)
covers lower ceilings and physical PTT. Legacy updates drive during
reception, holds it during detected microphone PTT and never keys the
repeater or increases power in response to received traffic.

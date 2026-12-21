# QO-100 narrowband with Matrix FSK

## What the evidence supports

QO-100 is a non-inverting frequency translator over the Eastern Hemisphere.
In the [bundled orbit](../../../src/satellite/elements.cpp) at the QO-100
element epoch, the native propagator gave 26.3° elevation in London,
27.1° in Amsterdam and −35.5° at the Cedar Park test station. The last
station cannot use this path by waiting for a high pass. A map showing
the potential footprint is still useful there for a configured station.
QO-100 is deliberately outside the default **LEO only** work list.
Its operating conditions call for an attended contact on a chosen target.
**GEO only** opens with no relay enabled, whatever the station can tune.

The [AMSAT-DL operating plan](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/)
is the frequency reference for operation. The **Auto** uplink offset uses a −150 kHz displacement
from the 2400.250 MHz uplink center. This places the carrier at 2400.100 MHz
up and 10489.600 MHz down. The surrounding digital segment allows up to
2.7 kHz. The adjacent 2400.040–2400.080 MHz segment allows only 500 Hz.
There are also protected beacons, voice-only areas and a mixed-mode
segment. The software warns on a custom placement outside the two wider
candidate regions, allowing 1,350 Hz either side. This cannot measure
spectral regrowth, identify other occupants or certify an emission.

The [current operator guidance](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/)
requires full-duplex monitoring of one's own downlink throughout TX.
Keep the return below beacon level and reduce drive immediately upon a
LEILA indication. A single split IC-7100 needs a separate receive path.
A power declaration, the modeled drive ceiling and software PTT cannot
verify the return level or supply that monitoring.

The operator restricts automatic and unmanned stations to specially
approved humanitarian disaster communications. Both AMSAT-DL acting for
the operator and the responsible national authorities must consent in
advance. The plan also restricts gateways and relaying. See
[operating boundaries](operating-boundaries.md). The software makes no
determination of authorization.

The [panel](../../../src/gui/matrix/satellite_panel.cpp) and
[planner](../../../src/gui/matrix/satellite_transfer.cpp) implement a
conservative workflow for ordinary contacts. Choose one GEO target and
initiate a current transmission under supervision. Alignment to the next
Matrix waveform opening and assisted tuning remain available. A failed
attempt cannot fall through to another relay, later culmination or
future visibility window. This is a design choice given the large,
nearly fixed footprint and supervision requirement. The operator's text
does not specify Data Pump's UI or forbid clock alignment. A continuous
forecast window describes visibility over a finite interval. Only the
catalog orbit class determines which workflow applies.

### Ground and spacecraft equipment

[Characterization of a Time Transfer Channel Between a Narrow-Band Transponder
on a GEO Satellite and a Ground-Based Station, Sensors 26 (2026), 1515](https://doi.org/10.3390/s26051515)
used a frequency-referenced experiment. Table 2 and the apparatus description
give a 38.25 dBm transmitter, 0.9 dB cable loss, 10.2 dBi horn and a
reflector receive gain near 37.2 dBi. The resulting example uplink EIRP
is 47.55 dBm, or about 57 W. Several satellite terms are assumptions.
See the [transponder calculation](transponder-budget.md) for the adopted
gain from input to beam EIRP and the [health study](health-rs44-qo100.md)
for contrary evidence about gain settings and changes with time.
The paper's older 250 kHz description does not supersede the operator's
expanded plan.

[AMSAT-UK's equipment example](https://amsat-uk.org/satellites/geo/eshail-2/)
uses 5 W and 22.5 dBi, about 890 W EIRP before further losses. This is a
different station example, neither a minimum requirement nor a justification
for increasing automatic drive. The model retains its existing nominal
target of −123.45 dBm at the satellite input and 100 W EIRP ceiling. Neither
bounds the actual returned signal without checking the downlink.

The example in the interface declares **+12 dB from exciter PEP to EIRP**
and **35 dBi receive gain**. An illustrative 22 dBi transmit dish with
10 dB net conversion and feeder loss yields the first figure. A 0.75 m
aperture at 10.49 GHz with 55% efficiency yields about 35.7 dBi before
additional losses, using \(10 \log_{10}[\eta(\pi D/\lambda)^2]\).
These are explicit scenario choices. The [link model](../../../src/gui/matrix/satellite_link.cpp)
uses the two gains independently. The general antenna gain continues to
apply to the other satellites. For a fixed radio power the receive gain
cannot change satellite input, and a higher TX gain can reduce allowed
exciter power. On standard dials automatic power control applies the
uplink cap and rounds down
at the **exciter IF**. If no whole percentage fits, the planner does not
round up. Manual dials assume actual operator-set exciter watts. Include
all gain stages between that power measurement and uplink EIRP. A saturated
converter, frequency-dependent gain, dish mispointing and LNB noise can
invalidate these estimates. Predicting rain loss and beam-edge response
would require additional measurements.

### Frequency reference and timing

Applying the IC-7100 pairwise 1 ppm preset to the entire 2.4001 GHz
translation gave approximately ±2,401 Hz total allowance and 9.6 Hz/s
automatic slew. The search exceeded the Matrix rolling work budget even
with a large antenna gain. Geostationary orbital motion alone does not
explain that declaration. At the bundled epoch the two European radial
rates were about 0.52 m/s. First-order shifts are about 4 Hz uplink and
18 Hz downlink before correction. They have the same sense for a
non-inverting translator when both radial rates have the same sign.

[Estévez's frequency measurements](https://destevez.net/2019/11/more-frequency-measurements-of-the-qo-100-nb-transponder/)
and [measurement limitations](https://destevez.net/2019/11/can-my-station-measure-the-qo-100-nb-transponder-lo-stability/)
show how Doppler, the comparison standard and oscillator noise interact.
A referenced receiver can resolve small changes. An unreferenced LNB
can dominate the entire residual. A GPS-referenced ground beacon also
traverses a separate uplink and the payload. Removing its apparent
displacement without accounting for that path could transfer an error to
the wanted signal.

A single IF-radio declaration would describe only one conversion chain.
The current implementation instead uses the established Matrix
[externally tuned residual and measured slew inputs](../../../include/datapump/matrix/link_plan.hpp).
The RF carrier remains the actual uplink center frequency of the message.
The receiver uses a combined residual bound for the whole capture and
a separate slew bound for continuous motion. No receiver work ceiling,
waveform threshold or LEO oscillator allowance was relaxed. The
**±100 Hz with 0.5 Hz/s** and **±250 Hz with 1.5 Hz/s** presets are
testable equipment envelopes, not measured population statistics.
The map and simulator may use the tighter preset as a labeled example.
An unverified live chain cannot obtain that assumption from an LO value.
A selectable bound is useful only after checking the full path across
the expected operating time, including worst credible temperature changes.
A single instantaneous zero-beat check does not constrain slew.

The [AMSAT-DL downconverter documentation](https://wiki.amsat-dl.org/doku.php?id=en%3Adownconverter%3Amixer)
illustrates a second conversion to the 2 m band. A low-side 9.75 GHz LNB
alone maps the default carrier to 739.6 MHz. With an effective RX LO of
10.345 GHz and TX LO of 2.256 GHz, USB IF carriers are 144.600 and
144.100 MHz. The dials additionally subtract the local audio center,
with downlink and uplink Doppler applied independently. These are examples
for non-inverting hardware. Data Pump does not automatically discipline
an LNB, measure its LO or configure an external monitor.

### Station frequency ranges

The [IC-7100 US specifications](https://icomamerica.com/uploads/support/catalog/download/IC-7100_USA.pdf#page=4)
and [Icom's specifications](https://www.icomjapan.com/lineup/products/131/?open=4)
distinguish general receive coverage from the narrower amateur transmit
bands. The [service manual, section 1](https://xlx508.hb9gfx.ch/downloads/Icom/IC-7100/icom_ic-7100_sm.pdf#page=4)
lists high limits to the individual hertz where the brochure rounds
to kilohertz. For example 170 MHz is within published US receive
coverage and outside the stock transmit bands. These are useful station
planning data. Regional versions, occupied bandwidth, actual performance
and permission to transmit need separate verification.

The broadest configuration in
[Icom America's 2013 frequency table, p. 1](https://www.472khz.org/media/IC_7100mod.pdf#page=1)
covers 0.1–199.999999 MHz and 400–470 MHz. Other configurations cover
fewer frequencies and the manufacturer does not warrant performance
after modification. An earlier implementation used those intervals
as limits. This excluded other equipment, even when it could tune a
requested IF. The scheduler now uses only the catalog RF pair to
select modes. **Amateur HF/VHF/UHF** uses the US amateur profile,
**HF/VHF/UHF** includes general coverage below 1 GHz and **Incl.
microwave** adds higher frequencies. With converters, QO-100 still
requires the microwave selection. Data Pump makes no radio modifications.

The [planner](../../../src/gui/matrix/satellite_link.cpp) applies the
passband offset and Doppler at RF before subtracting low-side LOs.
It adds 1550 Hz to obtain an inverted LSB transmit dial and subtracts
1550 Hz on USB. Neither this dial nor the shifted signal is checked
against a stock band table. A zero LO means direct RF. For USB control,
the [encoding check](../../../include/datapump/satellite/uplink.hpp)
requires a positive dial that rounds to at most ten decimal digits.
A 739.6 MHz IF can be requested even though it exceeds the published
stock coverage. A direct 10.4896 GHz downlink needs another command
format or a converter. Only successful radio readback confirms tuning.
Passive listening requires just the receive side.

For the same 2400.100 MHz target, a 2.230 GHz LO gives a 170.1 MHz
exciter. The old extended-dial path left the RF POWER control untouched
and could discard an entire pass at a band crossing. Both 144.1 and
170.1 MHz exciters now use the [same automatic drive policy](ic7100-power.md#extended-dials).
A compatible [serial radio](../../../src/satellite/rig.cpp) must confirm
the requested power setting before transmission. **Manual dials** leaves
tuning and power to independent equipment. With USB control a [2 mW declaration](ic7100-power.md#station-output-at-the-minimum-setting)
requests 1% on either IF and retains 2 mW in the budget. No measured watts or spectral purity follow from
a successful CI-V exchange. The GUI retains converter settings and
selection with each map snapshot.

The [transfer simulation](../../../src/gui/matrix/satellite_transfer.cpp)
uses the two perturbed slant ranges at the midpoint of the train to set
the GEO arrival delay. With ranges near 38,948 and 38,874 km, their sum
divided by 299,792.458 km/s gives about 0.260 s. The scheduled transmit
opening remains on the UTC waveform calendar. This is a constant
light-time approximation over the train. It excludes converter, audio
driver and buffering delay. The existing receiver arrival search already
covers this example.

## Native verification and limits

For the bundled epoch, 51.51° N 0.13° W to 52.37° N 4.89° E, typical
noise, nominal relay, **Incl. microwave**, Auto 40 W ceiling, 13 dB reserve, the two example
LOs above and the dish model,
the native reference check selected 3 W at a 2 m exciter, about 47.5 W
uplink EIRP. It returned 29.79 dB-Hz combined and 179 dB equivalent
Matrix loss. A reference sweep gave the following conditional predictions.

| Whole-path declaration | Nominal radius | One 10-bit word with one quiet slot |
|---|---:|---:|
| Unverified | No qualified outline | No plan |
| ±100 Hz, 0.5 Hz/s | 8,485 km | 49.15 s |
| ±250 Hz, 1.5 Hz/s | 6,697 km | 196.61 s |

The global ring uses equal-edge geometry and may have interior gaps where
no power step fits. See [map calculation](matrix-coverage.md). A different
orbit epoch, pass length or health state can change the rate. Two quiet
slots increased the narrower raw-word train to 73.73 s. A native CPU
replay with seed 21 recovered word 341 and scored completion. The
[controller test](../../../tests/test_satellite_panel.cpp) also sends
`Hi` using the normal simulated transfer flow. It checks both received
words, closure, restoration of the ordinary Console and zero device
requests. [Link checks](../../../tests/test_satellite_link.cpp) isolate
RF gain, power steps, residual declarations and LEO behavior.
[Transfer checks](../../../tests/test_satellite_transfer.cpp) exercise
both station locations and timing. They check that a current GEO window
with a later peak still uses the next UTC opening, that a future window
cannot be reserved, and that these results agree in conditional live and
simulation forecasts. The power calculation retains the conservative
drive limit over the remaining window.

A successful simulated decode demonstrates wiring and one possible operating
point. It cannot establish availability, delivery probability or the minimum
power of a real station. More useful field evidence would pair a measured
microwave output and known antenna pattern with a simultaneous recording of
the station's own return, nearby beacons and the distant station's signal.
A future beacon-referenced residual estimator could then be compared against
held-out passes or days before trusting narrower declarations.

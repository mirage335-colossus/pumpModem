# Automatic uplink power and mean transponder demand

The [Auto TX elevation evaluation](auto-tx-elevation.md) compares this
demand-based approach with direct PEP by elevation and fixed maximum
power. The proposed schedule remains an offline study.

**AO-73 field evidence, 28 December 2026 UTC.** The
[power sweep and Auto TX assessment](measurements/ao73-power-sweep-20261228/README.md#implications-for-auto-tx-power)
compare nominal radio settings, actual meter readings, aligned Matrix
replays and [measured versus predicted SNR](measurements/ao73-power-sweep-20261228/comparison/README.md).
One 8.75 W full-envelope burst completed. These manual trials leave the
spacecraft demand fraction, reliable minimum and required reserve uncalibrated.

**Later implementation.** See [one-way link margin](one-way-link-margin.md)
for the expanded two-radio search, current duration examples and the
conditional preflight targets above 20%. Earlier comparisons below retain
their original assumptions.

**22 December 2026 UTC · theoretical calculation and operating assumptions**

**Scheduling update.** The [message-window comparison](contact-planning.md#message-duration-drive-and-remote-reception)
explains when one fixed setting can serve a short LEO transmission
without reserving power for a later part of the pass. The instantaneous
targets and limits below still apply.

**Auto aims for one signal to demand 20% of the nominal sustained RF
output of the selected linear LEO transponder, averaged over active
transmission.** This operator-selected objective supersedes the
[earlier input targets and blanket 10 W LEO EIRP limit](transponder-budget.md#how-automatic-drive-is-chosen).
It describes the power the carrier would request from a linear amplifier
before shared compression. The relay may deliver less. A different gain
can make the actual request much higher. Neither an equipment rating
nor successful reception establishes that this load is harmless.

There are **two independent percentages**. One sets a goal at the
spacecraft. The other shapes Matrix audio relative to the ground radio's
full-drive signal. Raising the RF command to compensate for reduced audio
can recover the first goal. In that case it also consumes the reduction in
mean satellite load. No waveform can keep the same mean power and lower
the peak below that mean.

## From gain to a ground RF command

Use the [catalog frequencies](../../../src/satellite/catalog.cpp),
[transponder profiles](../../../include/datapump/satellite/transponder.hpp)
and [ground drive calculation](../../../include/datapump/satellite/uplink.hpp).
Let \(S\) be shared RF watts at the transmitter terminals, \(K\) the
small-signal conversion gain between payload terminals in dB, \(G_s\)
the spacecraft receive antenna gain in dBi and \(G_g\) the ground
antenna gain net of line loss in dBi. Use \(d\) in km and uplink
frequency \(\nu\) in Hz. An ideal linear path with a 3 dB polarization
allowance gives

\[
\begin{aligned}
L &=20\log_{10}(4\pi d\nu/299792.458)+3,\\
P_{\rm in,target}\ [\mathrm{dBm}] &=30+10\log_{10}(0.20 S)-K,\\
E_{20}\ [\mathrm W] &= 0.20 S\,10^{(L-G_s-K)/10},\\
P_{\rm set,ideal}\ [\mathrm W] &= E_{20}\,10^{-G_g/10}/f .
\end{aligned}
\]

Here \(E_{20}\) is required **mean ground EIRP**. The active-word
power fraction \(f\) is the mean square of the relative audio
amplitude. The last line assumes an RF stage that scales linearly with
audio power below its limit. Apply the operator limit, hardware scale,
any mode-specific bound, minimum and discrete RF step. With the resulting
setting \(P\), predicted uncompressed mean demand as a fraction of
the shared rating is

\[
  D = 0.20\,P f\,10^{G_g/10}/E_{20}.
\]

Do not clip this diagnostic at unity. A value above one means the model
requests more than the entire design rating. Satellite transmit antenna
gain cancels when both wanted and shared powers use the same downlink
direction. Applying that gain to just one side gives the wrong share.
The [two-leg budget](../../../include/datapump/satellite/noise.hpp)
separately includes low-elevation loss, receiver noise on each leg,
amplified passband noise, other users, spacecraft state and common
compression. Neither the receiver's noise floor nor a simulated outage
is a command to increase uplink power.

## Calculated examples for the seven LEO modes

These are representative **slant ranges**, chosen independently for
each mode. They are reproducible comparisons at one instant, with 0 dBi
net station gain, nominal conversion gain, no manual power limit and
no competing traffic. They are neither predictions of which mode is
on nor instructions to transmit. The two right columns show **nominal
radio setting in watts → estimated mean percentage of shared output**.
They compare a full envelope with a fixed 20% Matrix envelope over
the whole transmission. Rounding uses unrounded inputs. The AO-73
row includes its separate peak bound.

| Relay | Range km | Shared W | Wanted W | Required mean EIRP W | Full drive | 20% envelope |
|---|---:|---:|---:|---:|---:|---:|
| RS-44 | 1,350 | 5 | 1 | 68.39 | 50 → 14.62% | 50 → 2.92% |
| JO-97 | 600 | 0.5 | 0.10 | 60.16 | 35 → 11.64% | 35 → 2.33% |
| AO-7 A | 1,450 | 1.3 | 0.26 | 4.75 | 4.5 → 18.95% | 23.5 → 19.79% |
| AO-7 B | 1,450 | 1.6 | 0.32 | 1.08 | 1.05 → 19.40% | 5.25 → 19.40% |
| AO-73 | 630 | 0.3 | 0.06 | 66.34 | 24.85 → 7.49% | 35 → 2.11% |
| FO-29 | 1,000 | 1 | 0.20 | 37.52 | 37.5 → 19.99% | 50 → 5.33% |
| TO-108 | 600 | 0.1 | 0.02 | 60.21 | 35 → 11.63% | 35 → 2.33% |

The high powers in the fifth column are **model inversions**. Five
slopes still inherit the [provisional 1% comparison](relay-gain.md)
at −106 or −109 dBm. Changing the desired output from 1% to 20% with
that slope fixed requires 13.01 dB more input. This explains the large
numbers without establishing a physical need for them. At fixed geometry
and drive, 10 dB more actual conversion gain multiplies requested power
by ten until saturation matters. Directional and vertical antennas also
have elevation-dependent patterns. Zero dBi in the calculation does
not establish a vertical antenna's gain toward the satellite.

For example, at the [Cedar Park RS-44 pass](rs44-legacy-field.md)'s
closest range of about 2,135 km, \(E_{20}\) is 171.04 W. At 50 W
and full drive the nominal estimate is 5.85%. At +13 dB of unmodeled
gain the same command would demand about 117% before compression.
Conversely, a 20% envelope at that same 50 W requests only 1.17% at
nominal gain. [Bester's RS-44 FT4 contacts, slide 20](https://www.bester.com/ag7nr/AG7NR%20-%20Experimenting%20with%20Digital%20Mode%20FT4%20via%20Satellite%2020211020.pdf#page=20)
at 2.4 W using indoor tilted eggbeaters illustrate why the power needed
to communicate can be much lower than the power to meet a chosen share.
The [received FT4 levels](ft4-received-levels.md) constrain combined
paths without revealing the distant transmitter EIRP.

## What the limits mean

* **Radio control.** [Icom's specifications](https://www.icomjapan.com/lineup/products/131/?open=2)
  give 50 W on 144 MHz and 35 W on 430/440 MHz for SSB. On the nominal
  [integer-percentage scale](ic7100-power.md), 1.75 W lies between
  3% and 4% on VHF. A 0 dBi Auto minimum rounds up to 4% or 2 W
  there and to exactly 5% or 1.75 W on UHF. AO-7 B uses 1% or 0.35 W.
  These minima refer to the RF setting before courtesy. Positive net
  antenna gain scales the floor down in inverse proportion to linear
  gain. Ordinary drive and ceilings round down. Numeric station limits
  through 4 W override the Auto floor. An explicit output below one
  step declares the station's effective output at 1%, for example
  after external attenuation. Neither that declaration nor readback
  measures RF power.
* **AO-7.** [AMSAT's historical link points](https://www.amsat.org/two-way-satellites/ao-7/)
  give independent checks on \(E_{20}\). At 3,218.688 km, A takes
  \(90\times0.26/1=23.4\) W and B takes
  \(50\times0.32/3=5.333\) W. Scale each by the square of the
  range ratio. For B, [King et al., 2024, p. 11](https://www.amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf#page=11)
  distinguish 1.6 W average from 8 W peak envelope power. Their
  [later observations, pp. 34–35](https://www.amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf#page=35)
  suggest higher gain, less solar power, distortion on combined peaks
  and bus-voltage modulation without battery buffering. Their estimate
  that roughly 10 W EIRP should suffice for B is useful evidence about
  operating practice. It establishes no universal overload threshold.
* **AO-73.** The [FUNcube team](https://funcube.org.uk/working-documents/latest-two-line-elements/)
  recommends at most 5 W into 7 dBi. Data Pump translates that example
  to an estimated 25.06 W peak EIRP limit using the declared antenna gain
  and maximum envelope power. This engineering interpretation assumes
  known gain and a linear radio. It is not a measurement of the payload's
  compression point.
* **FO-29 and TO-108.** [AMSAT's FO-29 notice](https://www.amsat.org/ans-081-amsat-news-service-bulletins/)
  specifies SSB and CW only. The numerical comparison supplies no
  authorization for data. [Intermittent TO-108 service](courtesy-operators.md)
  can interrupt a whole transmission independently of strength.
* **QO-100.** There is no verified sustained total RF rating in the
  model. Taking 20% of an illustrative 80-carrier beam would demand 16
  reference carriers. The [GEO station calculation](qo100-matrix.md)
  retains its separate −123.45 dBm input target and 100 W EIRP ceiling.
  Follow [AMSAT-DL's operating plan](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/)
  including full-duplex monitoring, beacon comparison and immediate
  reduction on a LEILA warning.

## Courtesy, surges and shared operation

The [Matrix envelope](../../../src/matrix/power_envelope.hpp) uses the
scheduled phase to mirror a smooth power variation over a word. Its
mean is \(f\). For reduced drive its settled maximum is \(1.02f\),
down from about \(1.07155f\) in the [earlier implementation](courtesy-operators.md).
With 20% mean demand achieved exactly, this corresponds to **20.4%
peak demand** from envelope shaping alone. Ordinary constant amplitude
at that same mean would have 20% peak demand. These figures exclude
waveform crest factor, filter transients, other carriers, compression
and power-supply dynamics. The 50 ms smooth change between settled
levels bounds the software's abruptness during an Auto change. It
does not establish the spacecraft's electrical response.

A settled 20% audio power fraction calls for five times the radio
setting if there is enough headroom. The [pass planner](../../../src/gui/matrix/satellite_transfer.cpp)
holds one RF setting and checks the remaining pass, including closest
approach. If the envelope could return to full within a transmission,
the higher command cannot be justified by assuming continuous reduction.
Otherwise a change from 20% to full at unchanged RF could multiply demand
by five. A mixed interval can therefore fall short of the goal. Overlapping
vulnerable satellites trigger a single courtesy level. Their actual
input levels still differ with range, frequency and antenna pattern.
Legacy voice, CW and FT operations do not use the Matrix word envelope.

The [hardware scenarios](spacecraft-health.md) retain shared loading
and power loss. Five independent requests at 20% each already consume
the nominal output before noise. Equal average powers do not preclude
large peaks when carriers add in phase. A half-powered spacecraft would
see a single nominal 20% demand consume 40% of available output before
other signals. There is no measurement here of battery discharge,
switching surges or permanent damage probability.

## What would improve the estimate?

In the [terrestrial drive comparison](rs44-legacy-field.md#the-terrestrial-drive-check)
the nominal 8 W radio setting and 0.78 digital peak were unchanged.
Changing the paired playback mixer from −23 to −12 dB moved indicated
Po from 0 to 50/255 with ALC unchanged at 13/255. That finding motivates
checking USB drive before inferring poor propagation. It does not
calibrate the radio's low steps. The preceding eight satellite playback
attempts yielded no confirmed independent report.

On the [next RS-44 pass](rs44-auto-field.md), the paired USB audio
path gave positive raw Po readings even at a 4 W request. Three later
30 W settings produced 95–101/255 with ALC at 11/255. These stronger
commands came after the independently reported FT4 interval. They
provide a check on drive and meter response without identifying the
satellite input sensitivity or its shared power consumption.

Measure conducted RF on a suitable load at several control settings
and waveform levels, recording both mean and peak output. An independent
receiver with known gain and time-tagged levels over more than one
pass can then help separate the uplink slope from downlink loss.
Include weak returns, misses and competing activity. A reliable measured
transfer curve, or a lower monitored return target that supports the
required service, would be stronger evidence than this open-loop rule.

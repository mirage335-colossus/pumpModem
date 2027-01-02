# Cedar Park RF output and antenna-loss bounds · 2 January 2027 UTC

## What this run measured

The running GUI's [retained Last TX pane](../../station/receipt/detail-12.png)
reported, over the whole transmission, 162 successful raw readings each for
PO, ALC, SWR and Vd.

| Quantity | Retained statistic | What the evidence supports |
|---|---:|---|
| PO | maximum 194/255 | Highest raw meter code seen |
| ALC | maximum 53/255 | Highest raw ALC meter code seen |
| SWR | maximum 113/255 | Highest raw SWR meter code seen |
| Vd | minimum 143/255 | Lowest raw supply meter code seen |

The radio summary retained only extrema. The TX log was not
enabled and the 162 individual samples are not preserved. The collector gave
meter polling a shared budget of at most 100 ms, after tuning/control work.
Each successful response is read as a three-digit BCD number from 0 through
255. The application retains only maximum PO, ALC, and SWR and minimum Vd.
The [native meter code](../../../../../../src/satellite/rig.cpp) and
[aggregation code](../../../../../../src/satellite/monitor.cpp) make the
scale and selection explicit.

The Icom manual calls Po **relative RF output power**, and displays it on a
separate 0–100% meter. It has a different SWR scale, shown from 1 through 1.5,
2, 3 and infinity. Consequently, **113/255 is not an SWR ratio of 1.13:1**.
The recorded raw codes do not convert to delivered watts, antenna-feed
reflection, accepted antenna power or radiation in the satellite's direction.
The manufacturer also says a coaxial length or installation condition can
make its indicated SWR differ from the actual antenna SWR
([IC-7100 manual, pp. 3-22 and 6-13](https://www.icomamerica.com/api/download.php?fl=JTJGdXBsb2FkcyUyRnN1cHBvcnQlMkZtYW51YWwlMkZJQy03MTAwX0VOR19GTV81LnBkZg%3D%3D&post_id=2288#page=122)).

The [Last TX pane](../../station/receipt/detail-5.png) records the nominal
Auto opening plan as 20.3 W, USB MOD 44/255, and both playback channels at
120/128 (−8 dB). The transmitter's RF POWER reading was unavailable. The
figure 20.3 W is the nominal opening setting. Delivered RF output was unmeasured. The window shows that CI-V PTT was verified and the
software played the complete 286.72 s message. It does not establish the
radio's accepted power or radiated power. Icom lists the 430 MHz band output
range as 2–35 W at 13.8 V under SSB/CW/RTTY/FM/DV specifications, and the
GUI's 20.3 W nominal falls inside that range. The specification gives no
calibration for this individual set or installed antenna
([IC-7100 specifications](https://www.icomamerica.com/uploads/support/catalog/download/IC-7100_USA.pdf#page=4)).

The 27 December comparison recorded raw SWR up to 50 in its complete first
glide trial and up to 62 in the incomplete reverse-order trial at 446.150 MHz.
Its 14 W terrestrial 432.562 MHz check included one SWR code of 112, and PO
was 95 at that same sample. The current maximum code 113 is therefore above
the former 446 MHz Matrix samples but similar to that single 432 MHz reading.
A change in match is plausible. No matched 435.142 MHz baseline exists here. Power, waveform, antenna pose, frequency, meter acquisition
and sample timing differ. PO code 194 versus the former 446 MHz trial peaks
does not calibrate or refute a small lost fraction.

## What an SWR scenario can calculate

For an ideal resistance mismatch on a lossless 50-ohm line, with a matched
source, the reflected-power fraction is

\[
|\Gamma|^2=\left(\frac{S-1}{S+1}\right)^2
\]

and the load-accepted fraction is \(1-|\Gamma|^2\). The corresponding
accepted-power reduction is \(-10\log_{10}(1-|\Gamma|^2)\) dB. The small
table is reproducible with [calculate.py](calculate.py).

| Hypothetical SWR at load | Reflected fraction | Ideal mismatch loss |
|---:|---:|---:|
| 1.2:1 | 0.83% | 0.036 dB |
| 1.5:1 | 4.0% | 0.177 dB |
| 2:1 | 11.1% | 0.512 dB |
| 3:1 | 25.0% | 1.249 dB |
| 5:1 | 44.4% | 2.553 dB |
| 10:1 | 66.9% | 4.807 dB |

This is a conditional line/load calculation. It excludes extra feedline
dissipation, transmitter power foldback or changes in output at the given
load. It applies only when the *actual SWR ratio at the specified plane* is
known. The archived 113/255 maximum supplies none of that input, so these
rows do not estimate this test's SWR or loss. They do show why the operator's
suggestion that a small loss could matter is plausible if the receiver
operates close to threshold.

The Auto plan displayed 20.3 W. The FUNcube team requests at most 5 W into a
7 dBi antenna. Ignoring losses, 5 W with 7 dBi gain is about 25.1 W EIRP.
The nominal 20.3 W plan would need about 0.915 dBi *net directional gain*
(after feedline and other losses) to reach that reference. This arithmetic
does not establish actual EIRP, gain, or compliance. The reference and its calculation are recorded in [the on-air station report](../../station/README.md)
and the [FUNcube PA-board guidance](https://funcube.org.uk/space-segment/pa-board/).

| Additional reduction relative to a hypothetical 20.3 W actual output | Power remaining | Reduction from 20.3 W | EIRP if the hypothetical 0.915 dBi net gain were held fixed |
|---:|---:|---:|---:|
| 0.25 dB | 19.16 W | 5.6% | 23.7 W |
| 0.50 dB | 18.09 W | 10.9% | 22.3 W |
| 1.00 dB | 16.13 W | 20.6% | 19.9 W |
| 3.00 dB | 10.17 W | 49.9% | 12.6 W |

Those are hypothetical power changes. Antenna radiation resistance,
conductor loss, feedline length and type, connector state, pattern and
orientation can change independently. The equation above describes
reflection loss alone. Antenna efficiency and off-axis gain remain unknown.

## Changed antenna orientation

**Operator recollection after the 2 January pass**

“It is a dual band antenna, usually the 70cm vertical is closer towards the
satellite and a more favorable groundplane orientation, in this case a 2m
vertical antenna was between the satellite and the 70cm antenna I think as the
satellite was rising.” The operator separately noted that the antenna was
rotated differently from usual and the SWR may have been higher. The relative
geometry and spacing were not measured. These are operator recollections, not
calibrated SWR or pattern evidence.

The presence of an intervening 2 m antenna does not prove geometric blockage.
The element can couple to or scatter the 435 MHz field. Its
electrical size, feedline and nearby metal, separation, and pose could alter
impedance and the directional pattern. If “rotated” means turning an ideal
vertical omnidirectional whip about its own vertical axis, that would not
change its ideal free-space azimuth pattern. Real installation geometry,
tilt, nearby conductive surfaces, feedline common mode, mutual coupling and
terrain can matter. The available record cannot distinguish these effects.

The [31 December AO-73 station record](../../../20261231-1107/README.md) reports
the same radio and a 70 cm vertical, but explicitly has no calibrated
antenna gain, SWR or RF power. It preserves operator-observed Po indications,
not a measured comparison at 435 MHz. On 27 December, terrestrial 446.150 MHz
tests with the same radio and 70 cm antenna measured raw Po/ALC/SWR and audio
drive in short sequential trials. The study explicitly says those readings
do not establish watts, a calibrated SWR or satellite link reception.
Different carrier, waveform, drive, sampling phase, and setup mean these
records cannot reconstruct the AO-73 antenna change or quantify its loss
([bench record](../../../../../satellite/Astra-6.3/measurements/ic7100-drive-20261227/README.md)).

The same-station [JO-97 pass earlier on 2 January UTC](../../../../JO-97/20270102-0340/station/README.md)
also summarized 155 raw readings per meter at a nominal 20.30 W opening setting.
The PO, ALC and SWR maxima were 173, 64 and 81 out of 255. The Vd minimum
was 114/255. Its SWR code is lower than this AO-73 pass's 113/255, but these are
uncalibrated extrema from different passes and changing radio/antenna geometry.
They cannot be converted into a loss difference. The JO-97 record likewise
reports the 70 cm vertical and no external amplifier, but does not record the
antenna orientation needed to match this AO-73 observation.

## What would distinguish pattern from mismatch?

A change from 1.5:1 to 2:1 at constant incident power would reduce
load acceptance by about **0.33 dB**. A change from 1.5:1 to 3:1 would
cost about **1.07 dB**. Only part of that change need reach the
receiver if the relay is limiting. Conversely, a gain change in one
direction can occur with almost no change in the radio's SWR reading.
The [directional comparison](../sites/README.md) and [spacecraft record](../spacecraft/README.md)
address other parts of this chain.

A controlled comparison would need the two element positions, vehicle,
feed line and ground plane documented for both orientations. A calibrated
return-loss measurement at the same frequency and reference plane would
test mismatch. Forward and reflected power and supply voltage would check
for foldback. A separately measured radiation pattern or a repeated
fixed-geometry field-strength comparison would test directional change.
The retained maxima cannot reconstruct either measurement.

## Reproduce

Run the following from the repository root.

`python3 _ref/satellites/AO-73/20270102-1043/margins/station/calculate.py`

Its outputs contain hypothetical values only. It reads no station file and
does not infer an SWR or loss from raw meter codes.

## What would a loss confined to the rise cost?

The [exposure calculation](exposure.py) uses the same visit subsets and
linear powers as the [held-out measurement](../../strength/README.md).
It retains every signed contribution, including negative local excess.
For each window with received power C including noise and local background N,
let f be the share of the full sum of C − N in the specified portion.
If removing a directional loss would raise just that portion's received
signal by D dB at unchanged background, the full-word change is
`10 log10(1 + f × (10^(D/10) − 1))` dB. This assumes a linear relay path
with no change in AGC or interference. It estimates a change in the pooled
signal proxy. It does not simulate decoding or identify the original loss.

Fort Worth's pre-peak observations held **56.2%** of the 48 Hz excess.
Restoring 1 dB for the whole rise would add **0.59 dB** to the word proxy.
Restoring it only in the first minute would add **0.23 dB**. Recovering the
hypothetical 0.335 dB mismatch difference on the rise would add **0.19 dB**.
Loveland's corresponding figures were 0.59, 0.22 and 0.19 dB. These estimates
include receiver geometry. The fact that over half the energy was on the
rise doesn't by itself test for a directional loss.

Run `python3 exposure.py` in this directory and compare the output with
[the retained scenarios](exposure.tsv). The rising interval uses Cedar
Park's predicted peak. The peak bin spans 143.36 through 153.6 seconds
after DATA began. Each window is classified by its midpoint. Overlapping
windows are correlated. These ratios describe the recorded pass, not
future transmission probabilities.

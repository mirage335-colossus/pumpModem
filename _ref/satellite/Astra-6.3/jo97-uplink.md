# JO-97 uplink tracking after the Cedar Park tests

**22 December 2026 UTC · Legacy Satellite · FT4 and FT8**

A reconstruction of the 04:18 FT4 call exposed a way to lose a message
despite adequate signal strength. During that five-second burst the
predicted 435 MHz correction changed by about **848 Hz**. Both Data Pump
and WSJT-X decoded the simulated return when the transmitted audio
followed that motion continuously. Both missed it with 250 ms dial
updates. At 15:45 both decoders succeeded either way. No independent
recording establishes what JO-97 actually retransmitted from AB3PI.

## What the field evidence supports

| Slot UTC | Local evidence | Remaining ambiguity |
|---|---|---|
| [04:18:00](measurements/jo97-to108-20261222/calls.csv) | `CQ AB3PI EM10`, 1480 Hz cursor, manual Offset 0, 7 W setting. Predicted culmination at 04:17:59, 69.9°. | The [high pass](jo97-to108-field.md) had 26 local plays at 3.85–21 W and no incoming FT decode. No independent RF trace establishes the step cadence, power delivered or a listener. |
| [15:45:00](measurements/dec22-second-pass/transmit.csv) | `WV8T AB3PI EM10`, 1552 Hz cursor, 35 W setting, Po 147/255, ALC 64/255, 9.47°, 1613.4 km. | The [lower pass](second-pass.md) produced nine distinct incoming messages, three local plays at 3.85 W and one at 35 W. A cancelled request did not key. No [matching public report](measurements/dec22-second-pass/pskreporter.md) or addressed reply confirmed delivery. |

The [received slots](measurements/dec22-second-pass/received.csv) show
WV8T calling on odd periods. The three directed answers were on even
periods, consistent with alternating operation. The last copied CQ was
at 15:44:37.5 near 1615 Hz, 63 Hz above the first one. The final answer
used the earlier cursor. That difference could matter on a crowded
channel. It does not establish a common 63 Hz translation error or
that the other operator was still listening. The [retained local
audio](measurements/dec22-second-pass/jo97/README.md) contains another
station's transmission. Incoming signals alone cannot measure the return
of the local transmitter.

The later 35 W request already corresponds to the [IC-7100's nominal
UHF maximum](https://www.icomjapan.com/lineup/products/131/?open=1).
A setting, raw Po and ALC are three different quantities. None measures
EIRP at the satellite. Under the [nominal uplink model](automatic-demand.md)
with 0 dBi station gain, the logged 15:45 estimate is 1.61% of 500 mW
shared output, or 8.05 mW requested before limiting. That is about
10.9 dB below 20% demand. With a further illustrative 2.81 dB path loss
the estimate falls to 4.21 mW. The modeled spacecraft input is −109.74
dBm, with uplink C/N₀ of 60.69 dB Hz. The actual antenna pattern,
spacecraft noise and gain, polarization, other callers, downlink loss
and receiving station are uncertain. A good downlink to Cedar Park can
coexist with poor reception elsewhere. Increasing a percentage in the
planner cannot raise a radio already at full scale. Setup now identifies
this limit and the nominal shortfall. No reply or spot drives power.

## The correction

[AMSAT](https://www.amsat.org/two-way-satellites/jo-97/) and the
[ARRL launch bulletin](https://www.arrl.org/w1awbulletinssatelliteissue?code=ARLS010&issue=2018-12-11)
describe the inverting 435.100–435.120 to 145.875–145.855 MHz passband.
The nominal sum is 580.975 MHz. The
[operator example](https://klop.solutions/ft4-via-satellite-using-mac-software/)
uses the 145.857/435.118 MHz reference pair. A
[field account of rapid JO-97 Doppler](https://ericaslab.dev/post/ft4_on_sats/)
also describes difficulty around culmination even with frequent CAT
updates. Operator reports describe individual stations. Neither a
present-day translator offset nor an optimal update period follows.

With positive range rate for recession, use q(t) = 1 − v(t)/c and
spacecraft tone-zero uplink U. The station must emit U/q(t). With LSB
dial D the required audio frequency is D − U/q(t). USB reverses that
sign. For the 15:45 example the receive reference was 145.855800 MHz,
including −1200 Hz search offset. Adding 1552 Hz and subtracting from
the nominal sum gives **435.117648 MHz**. The wanted return is
**145.857352 MHz**. The launch frequency changes throughout the burst.

At 169 Hz/s, even ideal 250 ms retunes change frequency by about 42 Hz,
just over two FT4 tone spacings. Aligning each step at its midpoint
centers the error but retains its excursion. A preliminary centered
sawtooth test used the native FT4 baseband, 1287.3 Hz, 250 ms holds,
white noise σ = 0.1, seed 912 and amplitudes 0.025, 0.05, 0.1 and 0.25.
The native browser decoded all four at 0 and 45 Hz/s and none at
169 Hz/s. This motivated the time-varying orbit test below. These
deterministic examples do not estimate a probability of success.

The [Legacy panel](../../../src/gui/legacy/satellite_panel.cpp) now
starts at the reserved first audio sample, 452 ms into FT4 or 500 ms
into FT8. It samples the corrected prediction every 40 ms, including
the end of the 5.04 or 12.64 s waveform. One integer-Hz split places
the whole occupied audio sweep inside a conservative 400–2600 Hz window.
The [native modulator](../../../src/legacy/ftx.cpp) integrates the
interpolated frequency in the same phase accumulator as the Gaussian
symbol pulses. It retains message encoding, ramp, gain, symbol timing
and spacing per the [FT4 and FT8 protocol paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf).
The rig verifies the split before keying, holds both dials during simplex
playback and resumes tracking after release. Pass, USB, clock and PTT
checks remain active. Setup distinguishes a fixed dial from the existing
stepped fallback when the sweep is too wide or the correction expires.
In particular, some near-zenith FT8 paths exceed the window. There is
no simultaneous audio sweep and stepped correction.

**JO-97 FT TX trim (Hz)** was the original control for adding a separate,
operator-entered offset to U.
Zero is the default. A measured return consistently 250 Hz high calls
for +250 Hz more uplink on this inverting relay. This preserves the
selected receive window and shifts the return down. A separate receiver
should record the actual tone after downlink correction across several
slots before treating a constant difference as repeatable. Check
receiver calibration and time first. A varying residual calls for a
timing or trajectory investigation. Setup retains the intended first
tones at the relay for comparison. They are predictions. The trim has
no effect on the stored orbit, receive scans, other spacecraft, voice,
Morse, Matrix or Console. Only an explicit operator send keys the radio.

**Implementation update.** The [per-mode calibration](frequency-acquisition.md)
now uses **Setup → Trim for → JO-97 U/v → TX trim Hz**. The sign and
independent RX behavior above still apply. This setting now follows
the selected relay across Legacy linear modes, including voice and Morse.
Matrix Satellite has its own RX and TX settings.

## Reproduce the synthetic return

The [native test](../../../tests/test_satellite_legacy.cpp) freezes the
two historical element pairs (epochs 26354.41881063 and 26355.91370681)
and uses the Cedar Park geometry from the field records. It takes real
8 kHz samples from the production transmitter, reconstructs analytic
audio, applies LSB, inversion and two Doppler factors with range rates
interpolated on a separate 50 ms grid, then ideally tracks the downlink
to 1500 Hz. The same geometry at both ends is a controlled test. It
approximates the very small Doppler scaling of tone deviations, omits
light time, and adds no unknown oscillator bias, clipping, fading,
interference or transponder distortion. The sample multiplier is 0.04,
white-noise σ = 0.1, seed 1907. Each case uses the same noise. This is
a frequency-tracking comparison at one test level.

| Synthetic condition | 04:18 native / WSJT-X | 15:45 native / WSJT-X |
|---|---|---|
| 250 ms holds | missed / missed | decoded / 1505 Hz |
| 500 ms holds | missed / missed | decoded / 1512 Hz |
| Continuous | decoded / 1501 Hz | decoded / 1501 Hz |
| Continuous with 100 ms extra output delay | decoded / 1517 Hz | decoded / 1504 Hz |

Holds start at the first audio sample with perfect knowledge at each
update. The extra delay shifts the actual emission and geometry while
keeping the original prediction. Neither delay nor hold pattern was
measured on the station. All successful decodes matched the original
text. WSJT-X indicated −11 or −12 dB for these synthetic signals. The
high-pass LSB dial was 435.118626 MHz with tone zero falling from
1882.24 to 1034.59 Hz. The low-pass dial was 435.120625 MHz with audio
1575.95 to 1339.09 Hz. The dial can lie outside the nominal translating
band because the LSB signal lies below it and Doppler applies. The
sub-0.01 Hz geometric checks compare against the same elements at 101
times per accepted trajectory. They bound interpolation in this test,
not field accuracy. FT8 has waveform and geometry checks here. The
two-decoder comparison covers FT4 only.

Run from the repository root with the development test built. For
independent comparison supply a local WSJT-X `jt9` on PATH. The tested
binary matches the [earlier benchmark](jo97-to108-field.md), SHA-256
`b4e0ea1c2a5781c9ec455904d55078081f2733676bfebd73a5eead613c85d2ac`.
The command creates disposable files in a fresh temporary directory.
The application needs no external decoder, network or reporting service.

```sh
work=$(mktemp -d)
build/dev/test_satellite_legacy --jo97-wav "$work"
jt9=$(command -v jt9)
for wav in "$work"/*/*.wav
do
    printf '%s\n' "$wav"
    dir=$(mktemp -d "$work/slot-XXXXXX")
    (cd "$dir" && OMP_NUM_THREADS=1 "$jt9" -5 -p 7 -w 0 -m 1 -d 3 -a . -t . -L 250 -H 3000 "$wav")
done
```

The most discriminating remaining observation is a time-stamped
independent 145 MHz recording of a known AB3PI burst, with dial history,
local RF measurement, receiver site and receiver frequency reference.
Look for a displaced copy as well as a centered one. A clean displaced
return could support a trim. A smeared return or an absent one needs
different evidence. The existing recordings cannot validate delivery.

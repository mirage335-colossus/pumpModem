# What the Cedar Park backgrounds tell us about the Matrix receiver

**22 December 2026, terrestrial reception only.** A strong signal in a
few tone positions can dominate a sum over an otherwise weak Matrix word.
On a fixed dial we can estimate which positions stay unusually loud
before testing a word. That information was useful even on a channel
where the FT8 decoder never reported a message.

Use the [FT8 survey](hf-ft8-replay.md) for the over-the-air results.
Use the [paired Matrix replays](hf-matrix-replay.md) for weak wanted
signals at controlled levels. These answer different questions. The
IC-7100 received actual stations. Only the offline experiment supplies
the missing ground truth about how many Matrix messages were sent.

## Station and timing

A native local capture harness linked the production IC-7100, audio,
offline and Legacy libraries. It established the Linux offline boundary
before opening devices, matched the A serial port and built-in USB Audio
CODEC to one physical hub, and used the receive-only Console USB-D
profile with no transmit dial or power request. The rig code reads back
the dial, data mode, filter and audio settings. The test checked the
receive state and VOX, waited 500 ms after tuning, requested exclusive
USB capture at a minimum 48 kHz hardware rate, then recorded the
application's 8 kHz mono stream. Each dial had its own stream and sample
clock. Start times refer to sample zero as dated by the audio provider.
No gaps were joined and no timestamps were inferred from decode times.

The host reported its system clock synchronized both before and during
the run. No clock step, time server, internet lookup, external receiver,
network rig service or transmit command was used by the acquisition
program. The USB access list was already sufficient. A separate attempt
to install the optional per-user udev rule using noninteractive sudo
was blocked by the host's no-new-privileges setting. This did not affect
the current connection.

After the first sweep the USB link failed during the first 40 m repeat.
Audio recovery returned an I/O error and the CI-V restore timed out.
That attempt supplied no data. Both interfaces reappeared with working
access. A new receive session obtained 48 uninterrupted seconds on
each dial, starting at 09:06:15.659 UTC on 40 m and 09:07:05.604 UTC
on 80 m. Neither the clock nor samples were extrapolated across the
break. The original radio settings could no longer be guaranteed.
The final session verified the requested quiet VFO setting at
440.000 MHz FM with 254.1 Hz tone squelch, verified RX and released
the radio.

The Legacy list contains 25 terrestrial FT8 dial frequencies. The two
outside [Icom's specified receiver ranges](https://www.icomjapan.com/lineup/products/129/?open=1)
are 222.174 and 1296.174 MHz. No converter was available. These are
unobserved cases. The other 23 include alternate, expedition and regional
dials. The station has vertical antennas for 10 m, 2 m and 70 cm. There
was no antenna gain measurement on the lower bands. A short silent sample
can reflect timing, activity, antenna mismatch, interference or path
conditions. It cannot establish a closed band.

## Spectral concentration

The [control calculation](calculations/hf-background-check.cpp) applies
a periodic Hann window to disjoint 1,024-sample frames. It sums power
over time at each of the 320 positive-frequency FFT bins centered in
300–2,800 Hz. Each bin spans 7.8125 Hz. The peak is an audio frequency.
The four strongest bins are selected **after** integrating the full
record. They need not be adjacent or represent four independent stations.
The last column compares peak power with the lower median of all 320
integrated bin powers.

| USB dial, MHz | Seconds | Strongest audio bin, Hz | Power in four bins | Peak above median |
|---|---:|---:|---:|---:|
| 3.573 | 48 | 1492 | 30.3% | 21.2 dB |
| 3.573 repeat | 48 | 1953 | 25.3% | 19.0 dB |
| 7.074 | 48 | 766 | 19.1% | 17.7 dB |
| 7.074 repeat | 48 | 1742 | 14.8% | 17.1 dB |
| 10.131 | 32 | 336 | 3.4% | 5.2 dB |
| 10.136 | 32 | 1555 | 11.6% | 10.6 dB |
| 14.074 | 32 | 773 | 4.5% | 7.9 dB |
| 144.174 | 32 | 2141 | 2.9% | 4.5 dB |
| 432.174 | 32 | 1039 | 45.7% | 25.6 dB |

On 432.174 MHz the source of the narrow energy is unidentified. It is
useful as a measured interference case regardless of whether it originated
in the station or arrived over the air. The activity on 40 and 80 m also
varied with time. A peak in this table is neither a verified FT8 carrier
nor the SNR of a station. The receiver uses shorter, sliding observations
at its own physical tone positions. It never receives this table.

## Independent clean-channel check

A change that helps on a crowded band could discard useful energy on a
quiet one. Before inspecting these results we fixed 64 noise realizations
per grid, two nonzero voltage scales and one noise-only control. Each row
uses the same random samples, message and start offset in both software
versions. Scale is a multiplier on the native waveform. Complex white
noise has standard deviation one in each component at 8 kHz. These are
not FT8 SNR values. Ordinal, arrival, data, and random seeds vary with
the index. Each test uses two copies, a known ordinal, 64 ms per tone,
a 0.5 s arrival search and 1.25 Hz common offset. Success requires the
right payload, ordinal and physical completion at the next ordinal.

| Tone positions | Voltage scale | Original | Revised |
|---:|---:|---:|---:|
| 32 | 0.090 | 54/64 | 54/64 |
| 32 | 0.115 | 64/64 | 64/64 |
| 64 | 0.090 | 41/64 | 41/64 |
| 64 | 0.115 | 64/64 | 64/64 |

The two builds agreed case by case. There were no unexpected receipts
in 128 noise-only starts per version. This panel is too small to measure
a rare false-alarm probability or prove universal sensitivity parity.
The [native regression](../../../tests/test_matrix_simulation.cpp)
also places three steady neighbors at −500.75, 186.5 and 752 Hz relative
to the Matrix center. Each neighbor has eight times the voltage of the
wanted tone. The earlier receiver missed both grids. The revised receiver
recovered both and completed on physical quiet with the neighbors still
present. The check repeats after a gap and with uneven input blocks and
a factor of 10,000 change in receive gain.

## Limits and literature

The [FT4 and FT8 protocol study](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf)
shows how coherence and fading affect the value of longer integrations.
The FT decoder uses public synchronization and code structure. The Matrix
test uses its own existing tone schedules, original transmitter and
unchanged decision thresholds. The transferable measurement is the
history of energy at physical frequencies. There is no FT preamble,
FT mode switch or new information in Matrix transmissions.

[Nonideal adaptive gain control in MFSK](https://doi.org/10.1109/26.655408)
examines the price of imperfect interference estimates in a different,
fast-hopping receiver. It motivates a check against clean data and caution
about transferring an estimate across frequencies. It does not establish
the time constant or weights used here. The fixed-dial estimator can lag
a moving signal or suppress energy shortly after an interferer leaves.
The [alternative FFT filter](hf-matrix-replay.md) remains worth comparing
where those effects dominate. It also needs extra transforms, buffering
and a streaming alignment design.

The [NTIA channel simulator study](https://its.ntia.gov/publications/details?pub=3106)
distinguishes path delay, mean shift and spectral spread. A smooth
frequency drift of a decoded signal cannot identify a delay distribution.
[NOAA's Kp series](https://services.swpc.noaa.gov/products/noaa-planetary-k-index.json)
returned earlier planetary values of 0.33 and 1.00 at 00:00 and 03:00 UTC
on 22 December. The retrieved series did not reach the capture interval.
Even a current planetary index would not measure an individual path.
These recordings demonstrate reception on specific dials and weak-signal
performance at the audio output. They provide no calibrated RF input,
noise figure, absolute path loss or local ionospheric sounding.

## Reproduction

Use the native development build on a little-endian host. Run the same
calculation linked once with the original Matrix library from 54b48799
and once with the revised library. The compiler and standard library
matter for the Gaussian distribution. The checks here used GCC 14.2 and
the Ryzen 5 PRO 5650U CPU. No GPU qualification is implied.

```sh
cd build/dev
libs=$(ninja -t commands test_matrix_audio | tail -1 | sed -E 's/^.* -o test_matrix_audio +//;s/ +&&.*$//')
c++ -std=c++20 -O2 -I../../include -I../../src \
  ../../_ref/satellite/Astra-6.3/calculations/hf-background-check.cpp \
  -o /tmp/hf-background-check $libs
cd ../..
/tmp/hf-background-check
/tmp/hf-background-check _ref/satellite/Astra-6.3/measurements/hf-ft8-20261222/*.f32
```

The [retained inputs](measurements/hf-ft8-20261222/) support rechecking
how the two crowded HF dials changed between acquisitions and reproducing
the different-dial gains on 10.131 and 432.174 MHz. Calibration summaries alone cannot
recreate their interference or timing. The other dials have tabulated
measurements only. No recordings are incorporated in the application.

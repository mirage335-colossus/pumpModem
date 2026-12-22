# RS-44 heard from two independent receiver sites

**22 December 2026, UTC.** A public receiver in Highland, New York
captured AB3PI's FT4 transmission between N2YZH's report and acknowledgment.
This establishes a working return path during this pass. The later FT8
attempt had no comparable confirmation in New Mexico. Differences in
geometry, sites, time and tuning preclude a mode sensitivity comparison.

## Three consecutive FT4 slots

The [W2NDG receiver](http://w2ndg.mynetgear.com:8073/) in Highland
(FN21xr, advertised altitude 200 m) supplied these three excerpts from
one uninterrupted recording at a fixed 435.614390 MHz USB dial. The WAVs
already include downlink Doppler correction. The table gives the
[WSJT-X](https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.7.0.html)
decoder's lowest tone relative to 435.610330 MHz and its SNR estimate in
the [2,500 Hz convention](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf).

| UTC slot and audio | Decoded text | Hz | Highland SNR |
|---|---|---:|---:|
| [13:59:52.5](measurements/rs44-20261222-am/highland/261222_135952.wav) | `AB3PI N2YZH +07` | 502 | −6 dB |
| [14:00:00](measurements/rs44-20261222-am/highland/261222_140000.wav) | `N2YZH AB3PI R-11` | 296 | −14 dB |
| [14:00:07.5](measurements/rs44-20261222-am/highland/261222_140007.wav) | `AB3PI N2YZH RR73` | 503 | −6 dB |

The **+07** was N2YZH's report for AB3PI. **−14 dB** was measured by
the decoder on the Highland audio of the return transmission. The
**−11** was part of AB3PI's message. These are three different quantities.
Data Pump's [native receiver](../../../src/legacy/ftx.cpp) independently
decoded all three texts from the continuous corrected stream, along with
four decodes involving WV8T and NF3R. Running two decoders on one stream
checks message interpretation, without adding a second RF path.

From the repository root, replay the three 12 kHz mono, signed 16-bit
PCM files with [Debian's WSJT-X 2.7.0](https://packages.debian.org/trixie/wsjtx)
in a fresh working directory. FT4 filenames omit the fractional second.

```sh
input=$PWD/_ref/satellite/Astra-6.3/measurements/rs44-20261222-am/highland
work=$(mktemp -d)
cp "$input"/*.wav "$work/"
(cd "$work" && OMP_NUM_THREADS=1 jt9 -5 -p 7 -w 0 -m 1 -d 3 -a . -t . -L 250 -H 3000 *.wav)
```

## Frequency and timing checks

The [RS-44 plan](https://www.amsat.org/two-way-satellites/rs-44/) is
inverting. At a calculated 145.991310 MHz uplink first tone, the nominal
output is 435.613690 MHz. Highland placed it near 435.610626 MHz.
At 14:00:07.5 the same NF3R and WV8T transmissions appeared at
435.611012 and 435.611470 MHz in Cedar Park, respectively, versus
435.610591 and 435.611048 MHz in Highland. The two differences agree
within 1 Hz at the displayed resolution. Applying their mean to the
Highland return gives **about 435.611048 MHz at Cedar Park**, 748 Hz
above the local tracked dial. This is an inference for a station that
was transmitting during that slot. A common station offset can include
receiver error, timing and propagation corrections. The larger departure
from the catalog translation can also include the spacecraft and uplink.
Neither difference should be written into the orbit.

These receive-only checks used the [OpenWebRX+](https://fms.komkon.org/OWRX/)
public listening interface outside Data Pump. W2NDG warns that changing
bands can affect others. The band was selected when the receiver showed
only the test listener. Recording was enabled by the receiver. Capture
ended when another listener changed band. The [KD5OH station guidance](http://www.kd5oh.net:8000/devices-static/sdr.html)
similarly calls for checking occupancy. Its two Alamogordo, New Mexico,
windows used sole-listener checks. No reception reports were submitted.

For each site the station's published position and the
[22 December elements](compiled-catalog.md) for 44909 (epoch 26356.02820410) drove the native
[orbit calculation](../../../src/satellite/orbit.cpp). At 12 kHz, form
analytic USB audio with a 65-tap windowed Hilbert filter. For receding
range rate `v`, mix by the integral of
`dial − reference + 435612000 × v / c` Hz, updating the rate every 5 ms.
Use a continuous phase and the correct remote site. Convert to 8 kHz
for native replay. The retained WAVs use a normalized 48-tap Hann-windowed
sinc to align the 12 kHz output to slot boundaries. The first Highland
audio block arrived at 13:59:51.859. Subtracting about 55 ms of audio and
an estimated 550 ms latency gave 13:59:51.254 as the first sample. The
three texts survived latency assumptions from 80 to 620 ms. These are
trials on the same recording. Near-zero reported DT on the aligned files
does not independently validate absolute RF timing.

## A negative FT8 check

[KD5OH](http://www.kd5oh.net:8073/) first used 435.604246 MHz USB,
starting about 14:03:21.848. At a corrected reference of 435.610000 MHz,
both decoders found WV8T at 1,946 Hz and NF3R at 1,485 Hz. Data Pump also
found N2YZH near 1,727 Hz. These three frequencies were roughly 0.9 kHz
higher than the corresponding Highland estimates several minutes earlier.
The callers might have retuned. This is a conditional frequency prior.

A separate 44.43 s capture at 435.603352 MHz USB covered the 14:05:00
FT8 call, with estimated first sample 14:04:42.673 and RS-44 only about
3° above the receiver's horizon. Both New Mexico starts assumed a 55 ms
first block and 180 ms latency. The second window yielded **no decode**
in raw audio or after orbital correction with references of 435.609650,
435.610500 and 435.611500 MHz, including intensive search. An independent
`jt9 -8 -d 3` replay with residual rates from −1.5 to +1.5 Hz/s in
0.5 Hz/s steps also found none.

The [retained New Mexico recording](measurements/rs44-20261222-am/kd5oh-140500.f32)
uses the 435.610500 MHz corrected reference. Its 355,418 mono samples
are headerless little-endian IEEE float32 at 8 kHz, starting at estimated
Unix time 1797948282.673. Use the [native replay](rs44-morning-pass.md#replaying-the-retained-evidence)
with `--f32` on that file alone. Do not remove orbital Doppler a second time.
SHA-256 is `f0c04ec352bc24401ae61a346adcf874cfac2486c1cfc8ef122df4e961c2fb12`.

A separate native test used the known `CQ AB3PI EM10` tone sequence.
The 145.990540 MHz planned uplink, Highland observation and inter-site
estimate suggested about 1,790 Hz above 435.610500 MHz. Before scoring,
the search was set to ±125 Hz on a 1.953125 Hz grid, ±0.64 s around
14:05:00.5 in 40 ms steps and ±2 Hz/s in 0.5 Hz/s steps about mid-frame.
For each of 79 symbols, taper the outer 64 samples at each end of a
1,280-sample window and zero-pad to 4,096. Divide the expected tone's
power by the mean of the eight possible tones, then average over symbols.
Maximize identically for each control. These scores are dimensionless.

| Test | Maximum or rank |
|---|---:|
| Target, 1,730.47 Hz, −40 ms, −1 Hz/s | 1.472 |
| Target among 32 alternative CQ calls with the same grid and sync | 5th of 33 |
| Target among 12 adjacent, equally searched frequency windows | 4th of 13 |
| Same search 15 s earlier and 13 s later, both complete windows | 1.478 and 1.424 |
| Strong synthetic positive added to the earlier audio | 5.597, 1st of 33 |

The alternatives used calls AB3AA through AB3BF. The injected native
waveform (0.06 peak on a unit PCM scale) at 1,787 Hz, +120 ms and +0.5 Hz/s was
recovered within a frequency bin and the correct time and drift cells.
Controls share audio, synchronization symbols and overlapping hypotheses.
Their ranks are diagnostic, without an independent-trials probability
interpretation. The strongest real candidate was ordinary among the
controls. The available data establish neither FT8 delivery nor a minimum
uplink power. Conversely, [OscarWatch](https://oscarwatch.org/spots)
showed no reports in 13 live snapshots from 13:53:31 to 14:03:32, despite
the verified FT4 exchange. A missing spot alone is inconclusive.

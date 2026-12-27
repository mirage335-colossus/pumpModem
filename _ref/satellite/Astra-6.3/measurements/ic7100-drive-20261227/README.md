# IC-7100 transmit-drive and phase-transition measurements

**Supervised Cedar Park station measurements, 27 December 2026 UTC.** These
short terrestrial tests recorded the IC-7100 after a BNC change. They were
not satellite transmissions. The recordings and logs preserve raw observations
for follow-up waveform and drive work. They do not prove RF watts, output
linearity, radiated energy, out-of-band emissions, a calibrated SWR, or link
reception.

## Recorded evidence

- [`controlled.csv`](controlled.csv) contains sequential CI-V meter samples
  during the UHF checks at 432.562 MHz and the four Matrix waveform trials at
  a fixed 446.151531 MHz LSB-D dial.
- [`phases.csv`](phases.csv) summarizes the selected, interior portions of
  those trials. It omits the first 150 ms and last 40 ms consistently, including
  the continuous baseline. The raw samples remain in `controlled.csv`.
- [`FM-summary.csv`](FM-summary.csv) and [`manual-FM.csv`](manual-FM.csv)
  preserve brief 35 W ceiling FM readings across 425.85–446.7 MHz. The two
  425.85 MHz observations are repeated checks. The frequency list is not a
  calibrated sweep, and its samples cannot establish an antenna match.
- [`offline.txt`](offline.txt) records synthetic waveform calculations for
  this Matrix profile. Its hypothetical audio filter and 64 ms correlation
  loss proxy are not measurements of the radio filter or RF output.

The 446.150 MHz runs used RF 255/255 and USB MOD 44. Native Matrix FSK used
32 tone positions, 62.5 Hz spacing, 15.625 symbols/s and 64 ms symbol time.
The standard edge transition was 1.5 ms. Additional 6 and 12 ms phase-glide
trials retained the interior amplitude. Excerpts were ramped at their ends.
The 6 ms comparison ran in reverse order with 1.29 dB more digital audio
drive, so compare its results only within that trial. Full and half-level
sample amplitudes were used in the drive comparison. The radio's raw Po and
ALC readings varied during the tests. These samples do not establish the
instantaneous RF envelope or watts.

The measurement notes report that mixer playback was restored to 105/128 on
both channels after testing. The same notes report Auto Repeater was turned
off at the operator's request. The saved data are for retrospective analysis,
not commands to set current station controls.

## Findings and limits

The meter samples justify further investigation of frequency-dependent UHF
output and the interaction between waveform changes and ALC. The available
Po/SWR fields are sparse and the radio may smooth readings internally. A
steady tone and short FSK segments are not a calibrated power reference.
Results from different frequencies are not a controlled A/B comparison.

For the first 446.150 MHz glide trial, the recorded Po median rose from 183
for the native transition to 192.5 at 6 ms and 195 at 12 ms. Median ALC fell
from 38 to 23 and 15. The reverse-order trial used 1.29 dB more audio drive:
Po medians were 185 for native, 197 at 6 ms and 202 at 12 ms, while median
ALC readings were 50, 39 and 35. This is consistent with the hypothesis that
longer phase glides reduce ALC excursions on this waveform. Order, extra
drive, meter sampling and the radio's internal dynamics limit the comparison.
The data do not show how many additional RF watts reached a remote receiver.

The separate fixed-frequency drive sweep records native-sample-amplitude
settings of 0.700, 0.805, 0.910 and 0.805. Their Po medians were 166, 176,
180 and 174, with median ALC 11, 20, 31 and 19. The last step is not a
monotonic power curve. It supports calibrating the USB audio-drive operating
point from measurements instead of inferring output from the requested RF
setting alone.

The synthetic calculations predict lower modeled out-of-band audio energy for
longer phase transitions and a small increase in rectangular-tone correlation
loss. They do not establish better received message performance. The measured
trials are short and were not received by an independent receiver. Hardware
filter response and absolute RF power are unresolved here.

Earlier related TO-108 RF recordings and replay results are retained in the
[TO-108 field study](../to108-matrix-20261227/README.md). Its failed reception
does not set a universal operating threshold.

## File integrity

SHA-256 hashes preserve the copied evidence contents:

```text
d981ff499cc2899eae13eb7cab70efc498fdc738edcbe1732f5a4216fdc4c52f  FM-summary.csv
e1aa4803fa8c3eac94132c7fffc28faedf106054ee399f6af4e1a276b44e6e23  controlled.csv
ff802018f1a139c61e9fe390bb5528df9d7fba2250034719418edc73edcf0a6b  manual-FM.csv
4fecaa300506d7a62e53c14fa709aadc3f387bd44c51d32cbb650e96aa5fa5de  phases.csv
ae242c2bd81b45509583d7d0854fa35db0f656d2d41dec4492c8cc9d4d517d6a  offline.txt
```

The source note supplied with the files also references the [IC-7100 meter
command table](https://www.manualowl.com/m/Icom/IC-7100/Manual/366347?page=361)
and [IC-7100 specifications](https://icomamerica.com/uploads/support/catalog/download/IC-7100_USA.pdf#page=4).
The reproduction notes point to earlier manual FM logs under `/tmp`; those
external files are not part of this preserved record.

## Same-day stepped-drive follow-up

The two run files retain **every** raw reading, including startup, the
boundaries and the early end of the second run. The IC-7100 used the
same 70 cm antenna, no
external amplifier, 255/255 RF setting (nominal 35 W UHF ceiling), USB MOD
44 and the paired 48 kHz codec. A 12-second receive check at each center
showed zero high windows out of 119 in the occupied interval. Both tests
began with a three-second ITA2 “TEST DE AB3PI” identification. They used
LSB-D, one fixed dial and separate, tapered three-second blocks.
Identification was separate from Matrix DATA.

The original waveform came from the pre-change native library at
`366989ee`. Both arms used the first three seconds of Public Amateur
`ab3pi`, FEC channel 0, words 505/972/1006/767, UTC opening
1798348763.136, 16 copies, 32 positions at 62.5 Hz spacing and 64 ms
per symbol. The 1775 Hz audio center moved by −244 Hz to 1531 Hz.
At the same −8 dB mixer setting, the nominal sample amplitude was 0.7.
For the −12 dB equivalent blocks, this was multiplied by 10^(−4/20).
This keeps the analog controls steady across all four blocks. Comparisons
at equal levels isolate the effect of changing the glide within the limits
of sequential sampling, possible thermal changes and ALC memory.

[438.75625 MHz center](energy-near.csv), 438.757781 MHz dial. PTT confirmed
at 07:15:16.520 UTC on 27 December 2026 for 18.087 seconds. The final
block was another ID. Times in the CSV are relative to the audio-open
callback. Phase k starts at exactly 3k seconds in the audio buffer.
For summaries require the Po/ALC query to start at least 150 ms into a
block and finish by 2.960 seconds. The rotating third query follows
Po/ALC. Blank columns indicate no reading. Values below are raw/255.

| Phase | Pulse | Equivalent drive | Pairs | Median Po | Median ALC | Max SWR | Min Vd |
|---:|---|---:|---:|---:|---:|---:|---:|
| 1 | Original | −12 dB | 45 | 155 | 22 | 40 | 85 |
| 2 | Original | −8 dB | 45 | 172 | 55 | 50 | 82 |
| 3 | Adaptive | −8 dB | 45 | 187 | 46 | 50 | 81 |
| 4 | Adaptive | −12 dB | 44 | 158 | 14 | 40 | 84 |

The strongest observed benefit was at the higher drive. There was no
increase in the sampled maximum SWR at either matched level. The samples
are too slow to resolve individual transients and cover a single frequency
on the high side of the reported mismatch. They cannot establish behavior
at 435 MHz itself or over the entire band.

[446.150 MHz control](energy-reference.csv), 446.151531 MHz dial. PTT
confirmed at 07:16:07.688 UTC. The planned reverse order stopped after
6.112 seconds, during the transition from the first adaptive −12 dB
equivalent block to higher drive. The operator turned the vehicle key
to charge the laptop. The temporary measurement utility stopped when
the raw Vd indication reached 79, below its test threshold of 80.
The operator confirmed the radio did not shut down. Data Pump uses
Vd and SWR for display only. The 44 interior pairs
from phase 1 gave median Po 145.5, median ALC 10 and peak raw SWR zero.
This run gives no matched comparison. Both sessions ended in receive.
Readback confirmed 438.900 MHz FM, split off, PTT off and the original
105/128 (−23 dB) on both PCM channels. The [manufacturer's rated
supply range](https://www.icomjapan.com/lineup/products/129/) is
specified in volts. These raw samples do not establish a cutoff voltage.

```text
75768c704dc10536bb4b268a66d3b79609ca02e1b6c23de81fe07bf9e1181e09  energy-near.csv
9b6e8953cd237521c72b66caa322ff97b833ddfd5bd59c4853db51379acb4c83  energy-reference.csv
```

## Filter and detector tradeoff

For the same three-second blocks, form the 144,000-point complex FFT
after a 5 ms raised-cosine taper at each end. Keep positive frequencies
only, double their amplitude, and apply the same hypothetical analytic
filter as the earlier study. Its lower and upper edges sum to 3000 Hz.
The amplitude tapers from zero to one over 100 Hz centered on each edge
using a half-cosine. The inverse FFT gives the analytic envelope. On
tones 1 through 44 (zero-based), correlate each 3072-sample tone against
its own nominal audio frequency. Average the squared magnitudes of the
normalized correlations. Compare that power with 0.7 squared, then with
the largest instantaneous filtered envelope power over the same samples.

| Filter edges | Pulse | Power outside edges before filtering | Tone power vs nominal | Tone power vs filtered peak |
|---|---|---:|---:|---:|
| 100–2900 Hz | Original | −51.20 dBc | −0.004 dB | −0.300 dB |
| 100–2900 Hz | Adaptive | −67.70 dBc | −0.100 dB | −0.147 dB |
| 300–2700 Hz | Original | −43.33 dBc | −0.004 dB | −0.948 dB |
| 300–2700 Hz | Adaptive | −53.10 dBc | −0.100 dB | −0.303 dB |
| 500–2500 Hz | Original | −30.27 dBc | −0.045 dB | −3.612 dB |
| 500–2500 Hz | Adaptive | −32.59 dBc | −0.136 dB | −2.041 dB |

At equal input amplitude the adaptive choice costs about 0.096 dB at
the nominal tones for the 300–2700 Hz filter. At a common peak limit
the same calculation favors it by 0.645 dB. This explains why a cleaner
transmit envelope can be useful even as a perfectly linear link loses
a little projection energy. No measured IC-7100 transfer function,
calibrated RF spectrum or independent received-message gain is implied.
For background on the frequency pulse and its phase integral see
[Sundberg, Continuous Phase Modulation](https://www2.ensc.sfu.ca/people/faculty/cavers/ENSC805/readings/24commsmag04-sundberg.pdf).
The [paired receiver trials](../../../../../docs/validation.md#matrix-transmit-energy)
test longer complete messages with and without a modeled peak limit.

# TO-108 Matrix FSK from Cedar Park, 27 December 2026 UTC

**Neither receiver recovered a word of `ab3pi`.** This is one failed
operating point at the IC-7100's maximum UHF setting, with two receiving
sites. Both recordings covered the whole transmission and the subsequent
quiet interval. No independent observation established that TO-108 was
relaying during DATA. A minimum usable elevation, required transmit power
or receiver sensitivity cannot be inferred from this attempt alone.

## Transmission and power indication

The [station log](TO108-tuning.log) records the only keyed attempt, on
26 December at 23:19 CST in Texas. The GUI had found no suitable plan.
A separate supervised experiment used Data Pump's native transmitter,
radio control and USB audio. The 229.376 s proposal missed its launch
window. The shorter train below fit the remaining common visibility.

| Event | UTC on 27 December |
|---|---|
| CI-V PTT confirmed | 05:19:21.479 |
| First Matrix PCM | 05:19:23.136 |
| Matrix audio drained, Morse `AB3PI` followed | 05:21:34.235 |
| Receive confirmed, radio and mixer restored afterward | 05:21:37.852 |

The nominal pair was 435.275 MHz LSB-D up and 145.930 MHz USB down.
The transmitter corrected the uplink for Doppler. Public Amateur, FEC 0
encoded lower-case `ab3pi` as 505, 972, 1006 and 767. All four ten-bit
words were interleaved together across 131.072 s. The 15.625 Bd profile
used 62.5 Hz spacing and 16 copies, for 2,048 placements of 64 ms.
The experiment reduced the 57.344 s profile's 28 copies to 16, giving
32.768 s per word and about 2.43 dB less total energy at equal mean power.
The automatic receiver's maximum depth of seven in the logs is a search
limit. The actual message occupied four lanes.

**The operator saw the Po meter fluctuate rapidly and substantially.**
Based on prior experience with this antenna, the operator expected steady,
low SWR. No contemporaneous SWR trace or calibrated wattmeter reading was
recorded. The RF command was 255/255 ([nominal 35 W on UHF](https://www.icomjapan.com/lineup/products/131/?open=4)),
USB MOD 44/255 and USB playback 116/128 (−12 dB). The station sampled
meters 117 times but logged running maxima about every 15 s. The last
snapshot during DATA showed Po 137 and ALC 113. The final peaks including
the Morse ID were 148 and 113 on the raw 0–255 scales. Those values hide
dips and cannot give mean output, duration of dropouts or their cause.

An offline [audio render](../../../../../src/matrix/modem.cpp) used the
same UTC opening, public words, continuous phase correction of −244 Hz
from 1,775 Hz, amplitude 0.7 and unity playback gain. Across 6,291,456
mono frames at 48 kHz, the range of mean-square levels in consecutive
full windows was 0.188 dB at 64 ms, 0.113 dB at 100 ms and 0.011 dB
at 1 s. This rules out large programmed audio power swings on those
timescales in the reconstruction. The actual USB and RF envelopes were
not recorded. To distinguish tone-dependent drive from retuning effects,
compare synchronized forward power, ALC, SWR, tone frequency and CI-V
updates with fixed-dial and tracked playback into a suitable test load.

## Recordings

| Site | Original audio | Packet arrivals | Dial commands | Prediction | Listening excerpt |
|---|---|---|---|---|---|
| [Fort Worth, Texas](https://sdr2.hamencounters.com/) | [PCM](FW-TO108-01.s16) | [TSV](FW-TO108-01.tsv) | [TSV](FW-TO108-01-dial.tsv) | [Orbit](FW.orbit) | [WAV](FW-TO108-listen.wav) |
| [KD5OH, Alamogordo, New Mexico](http://www.kd5oh.net:8073/) | [ADPCM](NM-TO108-01.adpcm) | [TSV](NM-TO108-01.tsv) | [TSV](NM-TO108-01-dial.tsv) | [Orbit](NM.orbit) | [WAV](NM-TO108-listen.wav) |

Separate OpenWebRX clients recorded demodulated audio with recording
enabled. Data Pump made no network connections. Packet arrivals span
05:13:54–05:28:20 UTC in Texas and 05:13:49–05:28:20 in New Mexico.
Before 05:16 UTC the targets were 145.890 MHz in Texas and 145.910 MHz
in New Mexico. Neither early check confirmed a satellite carrier. Both
clients then tracked the Matrix downlink with a 2,400 Hz dial offset,
16 Hz retune threshold and requested 90–4,800 Hz USB passband.
The 148 s listening excerpts start at approximately 05:19:18 UTC, with
the predicted signal centered at 2 kHz. Neither the originals nor the
excerpts contain injected signals.

Keep both original streams and their independent time bases to test
acquisition, interference rejection and false positives on a failed
pass. The excerpts omit much of the quiet interval required for message
completion. Run `sha256sum -c SHA256SUMS` here to verify the [inventory](SHA256SUMS).

## Model and field evidence

The [published frequency plan](https://www.amsat.org/live-linear-satellites/)
describes approximately two seconds on and five off. This duty cycle
would reduce time-averaged received energy by 5.44 dB. Its presence,
period and phase on this pass remain unknown.

The [two-leg budget](../../../../../include/datapump/satellite/noise.hpp)
assumed 35 W, 0 dBi ground antennas, typical noise, [illustrative path
losses](../../../../../include/datapump/satellite/path_loss.hpp) and
[109 dB relay gain](../../../../../include/datapump/satellite/transponder.hpp).
From first DATA to 131 s later, modeled Cedar Park elevation fell from
18.1° to 11.4°. Uplink free-space loss rose from 148.8 to 150.7 dB,
or 152.8 to 156.0 dB with the model allowances. The inferred on-state
carrier EIRP fell from 1.47 to 0.70 mW. Site vegetation, actual radiated
power, spacecraft gain and receiver antenna patterns were unmeasured.

| Destination | Modeled downlink loss, start → end | Mean combined C/N₀ while on | Mean with 2/7 duty | Synthetic completions | Field words |
|---|---:|---:|---:|---:|---:|
| Alamogordo | 137.6 → 140.0 dB | 30.25 dB-Hz | 24.81 dB-Hz | 3/3 | 0/4 |
| Fort Worth | 143.8 → 145.7 dB | 24.02 dB-Hz | 18.58 dB-Hz | 0/3 | 0/4 |

Means use one-second predictions averaged in linear power. The separate
native simulations used ten-second midpoint gains, flat propagation,
zero timing and frequency error, a one-second opening search and relay
phases 0, 2.5 and 5.75 s (seeds 44881, 44891, 44904). These small
controlled trials cannot estimate field reliability. Retain relay outages
and additional losses in forecasts. The failed link does not isolate
either propagation leg.

## Replay and controls

The [Texas](FW-field-replay.txt) and [New Mexico](NM-field-replay.txt)
replays found zero DATA words with and without experimental filtering.
An earlier 356 s filtered replay also tried center shifts of ±810 and
±1,580 Hz. A separate known-message search over approximately ±2 kHz
gave scores comparable to unrelated messages. The best Morse candidates
disagreed in time by 0.62 s and scored comparably to other intervals.
Neither test confirmed a return.

**Injected controls only.** At the same nominal 25 dB-Hz on-state
test level, the [Texas](FW-injected-controls.txt) and
[New Mexico](NM-injected-controls.txt) recordings gave the following
results for signals added in memory after Doppler and timing correction.
Success required the four correct words, five quiet observations and
completed text. The different trials reuse the same two noise records.

| Frequency, delay and interruption phase | Unfiltered | Filtered |
|---|---:|---:|
| +281.25 Hz, +96 ms, phases 0.63, 2.50 and 5.75 s | 0/6 | 6/6 |
| −187.5 Hz, +0.1 Hz/s drift, +163 ms, phases 1.41 and 4.35 s | 0/4 | 1/4 |

Only [New Mexico](NM-injected-drift.txt) at phase 1.41 s completed the
second test. [Texas](FW-injected-drift.txt) yielded no words. Removing
the imposed drift left the same outcome. The [station log](TO108-tuning.log)
summarizes both sets. The assumed noise density was total normalized capture power divided
by 3,780 Hz, including interference. The results support further testing
of spectrum conditioning. They cannot calibrate RF sensitivity or turn
this pass into a successful reception.

## Reconstructing the receiver inputs

The log refers to temporary complex working files. The packet and dial
tables retain the replay inputs instead of duplicating those files.
The native code used the 1a227cc9 working revision. The following details
also distinguish sample time from packet arrival time.

1. Packet TSV columns are Unix arrival milliseconds, cumulative bytes
   and dial Hz. Dial TSV columns are Unix command milliseconds, dial Hz
   and cumulative bytes. Orbit columns are Unix second, predicted
   145.910 MHz beacon Hz, predicted Matrix Hz, elevation degrees and
   receding range rate in km/s. The station log includes the TLE.
2. Decode 12 kHz mono, signed little-endian 16-bit PCM for Texas or
   OpenWebRX ADPCM for New Mexico. Use the [Highland decoder's nibble
   order and predictor handling](../../calculations/highland-ft4-audio.cpp)
   with this recording's actual byte count. Each full ADPCM block contains
   an eight-byte SYNC header and 1,001 low-nibble-first data bytes. Accept
   a partial final block.
3. To match the 432 s replay made during capture, use the first 12,122
   Texas and 12,029 New Mexico packet rows to estimate timing. Subtract
   cumulative decoded duration from each arrival. Texas used the sorted
   value at zero-based index `floor(count/100)` minus 100 ms, giving
   Unix 1798348433.7348335. New Mexico accumulated about 1.6 s of relative
   timing drift during DATA. Group its offsets in four-second bins of
   decoded time, take the upper median minus 235 ms at each bin center,
   interpolate linearly with constant endpoints, then interpolate the
   audio onto a uniform 12 kHz grid. These are latency estimates.
4. Begin at the sample nearest Unix 1798348758. Use dial command time
   plus 115 ms and linearly interpolate predicted Matrix frequency.
   Integrate dial minus prediction into continuous complex phase starting
   64 input samples before the excerpt. Mix, low-pass at 1,925 Hz with
   a 96-tap Blackman-windowed sinc, resample to complex 8 kHz and normalize
   the full excerpt to unit RMS. The listening WAVs translate the first
   148 s up 2 kHz and scale the real part to a peak of 28,500 counts.
5. Use the [native receiver](../../../../../src/matrix/receiver.cpp)
   with UTC addressing, the profile above, a nine-second acquisition
   window, ±435.54 Hz search per center, satellite carrier tracking and
   five quiet slots. For the controls, gate the normalized waveform
   with `(elapsed + phase) mod 7 < 2`. The station log records the
   experimental spectral filter. No artificial silence was appended.

Rebuilding from the archived audio, packet times, dial tables and orbits
matched all 3,456,000 complex samples at each site. For comparison, the
SHA-256 digests of the temporary 432 s little-endian float32 I,Q streams
before filtering or injection were

| Site | SHA-256 |
|---|---|
| Fort Worth | `8be64c0793a9987a5f72ee0dd564fa73a7b1722811ff21ef56bb53bae43bce58` |
| Alamogordo | `4a80f99f285c67b9f6b9fbc89427cb6f32d83ac0734ccedeea5bbb8d4719e7ab` |

# RS-44 Matrix FSK from Cedar Park, 26 December 2026 UTC

**All four words of `ab3pi` were recovered from New Mexico.** Its public
receiver changed bands before the last two quiet observations. The
[two-site replay](two-sites.txt) used New York audio only during the
quiet interval. The native receiver then reported `COMPLETE` and the
text decoder rendered `ab3pi`. This was an offline recovery. No single
site provided both the four words and the entire quiet interval.

**A missed beginning produced convincing but incorrect text.** The
[New York replay](NY-native.txt) recovered only words 2–4. Those three
words rendered as `bdpi` after normal completion. The [late-start
control](late-start.txt) reproduced the same error using the New Mexico
DATA. Quiet observations tell the receiver when to stop. They cannot
establish that it heard the beginning. This is a field example of the
[text truncation risk](../../../../../docs/matrix-modem.md). The replay
tested the native receiver and text codec, without the GUI.

## Recordings

Each row links the complete original 12 kHz OpenWebRX ADPCM stream, its
timing records and a Doppler-tracked 8 kHz mono listening excerpt. Times
in the WAV column are UTC starts. Verify the [inventory](SHA256SUMS)
with `sha256sum -c SHA256SUMS` from this directory.

| Receiver and window | Raw audio | Packet times | Dial commands | Listening WAV |
|---|---|---|---|---|
| [KD5OH, Alamogordo, New Mexico](http://www.kd5oh.net:8073/) | [Matrix](NM-MATRIX-01.adpcm) | [TSV](NM-MATRIX-01.tsv) | [TSV](NM-MATRIX-01-dial.tsv) | [13:35:56 · 458 s](KD5OH-20261226-133556Z.wav) |
| [W2NDG, Highland, New York](http://w2ndg.mynetgear.com:8073/) | [Matrix](NY-MATRIX-01.adpcm) | [TSV](NY-MATRIX-01.tsv) | [TSV](NY-MATRIX-01-dial.tsv) | [13:35:56 · 458 s](W2NDG-20261226-133556Z.wav) |
| W2NDG, same receiver with dial raised 1,625 Hz | [Later Matrix window](NY-CENTER-01.adpcm) | [TSV](NY-CENTER-01.tsv) | [TSV](NY-CENTER-01-dial.tsv) | [13:39:53 · 221 s](W2NDG-offset-20261226-133953Z.wav) |
| [Wellsburg, West Virginia](https://laurelnhardy.ddns.net:8073/) | [Matrix](WV-RS-01.adpcm) | [TSV](WV-RS-01.tsv) | [TSV](WV-RS-01-dial.tsv) | [13:34:10 · 564 s](WV-20261226-133410Z.wav) |
| Wellsburg, same receiver on 435.605 MHz nominal | [Beacon](WV-BEA-01.adpcm) | [TSV](WV-BEA-01.tsv) | [TSV](WV-BEA-01-dial.tsv) | [13:33:22 · 612 s](WV-beacon-20261226-133322Z.wav) |

The two extra audio channels share their sites' antennas and receivers.
Independent public SDR clients recorded the USB audio with recording
enabled. Data Pump made no network connections for this experiment.
These files preserve demodulated audio. They contain no injected signal,
added silence, original RF IQ or calibrated RF power scale.

## Station and waveform

The operator sent lower-case `ab3pi` from Cedar Park, Texas, using Matrix
Satellite, Public Amateur, FEC channel 0 and the default RS-44 channel.
The nominal uplink was 145.981 MHz LSB and downlink 435.624 MHz USB.
The plan opened at 07:35:03 CST. The best public waveform address
corresponds to **13:35:07.264 UTC** (07:35:07.264 CST). Network latency
limits the accuracy of observed arrival times.

* The train comprised four independently coded ten-bit words of 122.88 s
  each. DATA lasted 491.52 s and ended at approximately 13:43:18.784 UTC.
* The modem used 0.78125 Bd and 31.25 Hz tone spacing. Each word had
  96 placements of 1.28 s, with three copies within the word and 40 short
  looks per placement. Interleaving depth was one word.
* Five further 122.88 s quiet observations were required through about
  13:53:33.184 UTC. These added no transmitter airtime. The receipt
  timestamps in the logs refer to slot starts, including the final slot.

The IC-7100 indicated TX, the operator saw the Po meter near halfway,
and the application reported verified CI-V PTT and completed playback.
The USB PCM control was 116/128 (−12 dB) during TX and returned to
105/128 (−23 dB) afterward, consistent with the [paired codec
policy](../../../../../src/gui/matrix/ic7100_mixer.hpp). The 11 dB change
was in audio drive. The scheduled 50 W was a radio target. The reported
14.3 dB minimum margin, including a 13 dB reserve, assumed a nearby peer.
No wattmeter reading, raw ALC peak or exact USB MOD setting was supplied.
The later local FT4 decode `N4ZWQ WB2TQE -12` was unrelated traffic.

## What each site recovered

| Word | Nominal UTC start | [New Mexico](NM-wide.txt) | [New York](NY-wide.txt) | [West Virginia](WV-wide.txt) |
|---|---|---|---|---|
| 1 | 13:35:07.264 | 505 from 57 complete placements | Inconclusive | Inconclusive |
| 2 | 13:37:10.144 | 972 | 972 | Inconclusive |
| 3 | 13:39:13.024 | 1006 | 1006 | Inconclusive |
| 4 | 13:41:15.904 | 767 | 767 | Inconclusive |

New Mexico and New York joined during the first word. West Virginia
covered the beginning but had no convincing payload match. A strong
[beacon-window line](beacon-window.txt) moved roughly +50 Hz/s relative
to the predicted spacecraft frequency near 13:43 UTC, consistent with
the SDR's fixed 435.600 MHz center. It did not identify the beacon.

The initial timing and carrier hypothesis used the announced message.
A separate search scored all 1,024 possible values independently for
each word across ten consecutive 2.048 s UTC openings from 13:35:03.168
through 13:35:21.600. Neither that ranking nor the native replay took
the expected text or payload values as input. Both reused the recorded
data, so this was not a prospective blind test.

New Mexico's winning scores were 18.82, 42.14, 38.07 and 19.28. No
runner-up exceeded 6.84 at that opening. No alternative opening scored
above 7.48. These are relative diagnostics, without dB or probability
units. The diagnostic four-word reconstruction bypasses the quiet test.
The native receiver results below preserve it.

The [finer New Mexico search](NM-fine.txt) found residuals near +398,
+406, +410 and +402 Hz on the four words. [New York](NY-fine.txt) gave
+1,621, +1,609 and +1,586 Hz for words 2–4. These corrections are in
addition to the −2,600 Hz baseline. The roughly 1.2 kHz difference
between sites receiving the same words argues against putting the
entire residual into a common orbit or spacecraft correction.

## Receiver comparison

| Offline test | Result |
|---|---|
| Nominal ±291.16 Hz search on the predicted center | No DATA in [NM](NM-stock.txt), [NY](NY-stock.txt) or [WV](WV-stock.txt) |
| [NM interference attenuation alone](NM-filter-wide-0.txt) | No DATA |
| [NM center shifted +406.25 Hz](NM-comparison.txt), with either the original or ±15 Hz residual radius | Words 2 and 3 |
| [NM shift and attenuation at the original radius](NM-filter-wide-406.25.txt) | Words 2–4 |
| [NM shift, attenuation, ±15 Hz radius and missing lead-in represented](NM-native.txt) | All four words, then three complete quiet observations |
| [NY main channel](NY-native.txt), +1,615 Hz total, ±24 Hz radius | Words 2–4, then normal completion with incorrect text |
| [NY additional channel](NYlate.txt), +1,607 Hz total, ±24 Hz radius | Words 3 and 4 |

These checks isolated a single waveform. They did not exercise every
GUI acquisition path. The [native receiver](../../../../../src/matrix/receiver.cpp)
chose cutoffs for each search geometry. No cutoff was manually lowered.
The earlier [24 December pass](../rs44-matrix-20261224/README.md) had
different geometry, text case, coding and duration. The comparison does
not isolate any one change as the reason for recovery.

## Replay details

The [orbital elements](elements.txt) and tables for [Texas](CP.orbit),
[New Mexico](NM.orbit), [New York](NY.orbit) and [West Virginia](WV.orbit)
retain the actual predictions used. Columns give Unix second, predicted
beacon Hz, predicted Matrix center Hz, elevation degrees and receding
range rate in km/s. Both predicted frequencies use
`nominal × (1 − range_rate / 299792.458) − 2600` Hz. The USB dial tracked
2,400 Hz below the prediction with 90–4,800 Hz requested audio and a
20 Hz retune threshold. NY-CENTER added 1,625 Hz at capture.

1. Each headerless packet TSV gives Unix arrival milliseconds, cumulative
   ADPCM bytes and last requested dial Hz. Each dial TSV gives Unix command
   milliseconds, dial Hz and cumulative bytes at the command. Decode
   12 kHz audio as in the [Highland reader](../../calculations/highland-ft4-audio.cpp),
   allowing the actual length of each file. A full block contains eight
   SYNC header bytes followed by 1,001 low-nibble-first audio bytes.
   The final block can be short.
2. Estimate origin as the first percentile of packet arrival time less
   cumulative decoded duration, minus 170 ms. Allow 115 ms between a
   dial command and its effect. Linearly interpolate RF predictions.
   Mix at the instantaneous difference between dial and predicted RF,
   maintaining phase. Low-pass at 1,925 Hz with a 96-tap Blackman-windowed
   sinc, resample to complex 8 kHz and normalize each excerpt to unit RMS.
   The listening WAVs apply an additional +406.25 Hz in NM, +1,625 Hz in
   NY and zero in WV to the predicted RF, translate the result up 2,000 Hz,
   and scale its real part by 4,400 for signed 16-bit PCM. Some excerpts
   used the packet history available during capture. Recomputing origin
   on the final stream can move the estimate by a few samples.
3. For the wide ranking, use 32 ms non-overlapping looks with a 512-point
   FFT and offsets from −1,875 to +1,875 Hz in 15.625 Hz steps. Normalize
   each spectrum to mean bin power, cap at seven, center and scale each
   bin over 2.56 s blocks with a 0.2 standard deviation floor, clip to
   ±3 and center again. Score complete placements on the public tone
   schedule, dividing the sum by the square root of the number of looks.
   Require at least 40 observed placements. Frequencies outside the
   recorded span carry no evidence. The fine check uses 128 ms looks,
   2,048-point FFTs, 5.12 s blocks and ±187.5 Hz around the recentered
   stream. The diagnostic text check required a best score of at least
   10 and a lead of at least three for each of four words.
4. For the native replay, start both streams at Unix 1798292156
   (13:35:56 UTC). Use the [satellite receive plan](../../../../../src/gui/matrix/satellite_link.cpp)
   for the 145.981 MHz channel with 122.88 s words, UTC addressing,
   Public Amateur, FEC 0, satellite carrier tracking and five quiet slots.
   The field build's Matrix static library SHA-256 was
   `a4a7cd62657713e9a75eb6a39590723a916e65fba131e952314b5d54cc899acf`.
5. For NM, represent 52 s of unavailable lead-in with zero samples **in
   memory only**. This puts 3.264 s before the expected opening and
   leaves 48.736 s of the first word unobserved. Apply local interference
   attenuation using a sine window of 512 samples and 256-sample hops.
   Sum each bin's power across the current and up to 25 neighboring frames
   on each side. Let M be the median over bins −112 through +111. Multiply
   each complex bin by `min(1, sqrt(1.5 M / bin_power))` and overlap-add
   with the same window. Shift down 406.25 Hz and search ±15 Hz.
   For NY alone, convert with +1,625 Hz, apply −10 Hz of additional
   correction and search ±24 Hz without attenuation or a lead-in.
6. NM changed band at 13:50:32 UTC. For the combined test keep its first
   814 s from 13:35:56 and switch at 13:49:30 to NY at the same UTC time.
   Add +1,208.75 Hz to the NY conversion before the common +406.25 Hz
   correction. Apply the NM replay procedure to the combined stream.
   This switch follows all DATA and three quiet observations. The
   [late-start control](late-start.txt) omits only the 52 s lead-in.
   No replay adds silence at the end.

Predicted geometric set was about 13:48:08 in New Mexico and 13:52:54 in
New York. The last quiet interval ended near 13:53:33.184. Receiver
completion on recorded audio cannot rule out traffic beyond the local
horizon. These recordings support studying acquisition, interference
and truncation. They do not establish a universal power setting, an
indoor link margin or dependable delivery on another pass.

# AO-73 Matrix FSK power sweep · 28 December 2026 UTC

Alamogordo KD5OH completed native `ab3pi` replays at nominal IC-7100 settings of **35 W, 17.5 W and 8.75 W** after offline frequency and time alignment. The 8.75 W burst completed at 25.12° Cedar Park elevation. Both 4.9 W trials lacked a verified return. At 2.1 W the radio keyed and played the waveform, with a zero raw forward-power indication and no verified return. The late 35 W burst produced matched Morse and Matrix structure at 11.95° elevation without a native DATA acceptance or completed message.

[Full-pass graph](analysis/analysis-pass-response.png) · [Vector graph](analysis/analysis-pass-response.svg) · [One-second series](analysis/analysis-pass-series.csv) · [Quarter-second measurements](analysis/analysis-quarter-second-reception.csv) · [Per-receiver probe results](analysis/analysis-probe-results.csv)

The [measured and predicted SNR comparison](comparison/README.md) follows the
actual Matrix tones and the Morse identifiers separately. It includes the
[high-pass geometry](comparison/full-pass.png), the [power response](comparison/power-response.png)
and two earlier 35 W Highland, NY returns. Between the two evening 35 W bursts
the Matrix SNR fell 13.20 dB. That was 9.07 dB more than predicted with ideal
verticals and 0.13 dB more than predicted from slant ranges alone.

| DATA UTC | Nominal RF | USB PCM | Cedar Park elevation | Alamogordo evidence |
|---|---:|---:|---:|---|
| 22:19:02.016 | 2.1 W | −12 dB | 20.94° | [No verified return](analysis/margin-live-1798496342.016-NM--3975.native.log) |
| 22:20:28.032 | 4.9 W | −12 dB | 45.87° | [No verified return](analysis/margin-live-1798496428.032-NM--3366.native.log) |
| 22:22:15.552 | 35 W | −8 dB | 59.56° | [Complete `ab3pi`](analysis/margin-live-1798496535.552-NM-1622.native.log) |
| 22:22:55.488 | 17.5 W | −8 dB | 40.08° | [Complete `ab3pi`](analysis/margin-live-1798496575.488-NM-1559.native.log) |
| 22:23:47.712 | 8.75 W | −8 dB | 25.12° | [Complete `ab3pi`](analysis/margin-live-1798496627.712-NM-1481.native.log) |
| 22:24:39.936 | 4.9 W | −8 dB | 16.15° | [No verified return](analysis/margin-live-1798496679.936-NM-1424.native.log) |
| 22:25:13.728 | 35 W | −8 dB | 11.95° | [Matched Morse and Matrix structure, native miss](analysis/margin-live-1798496713.728-NM-1396.native.log) |

Fort Worth Ham Encounters independently identified the first 35 W Morse and Matrix pattern, with no complete native decode established. At the last 35 W opening, Alamogordo ranked word 1004 first in the matched diagnostic at +1396 Hz residual and +192 ms capture adjustment. The [event table](analysis/analysis-transmit-events.csv) covers the seven completed playback events. The [22:24:21.504 candidate](station/tx-222420-4p9W.log) arrived inside the helper's ten-second preparation window and was unkeyed.

## Implications for Auto TX power

Start with the [Auto TX power evaluation](../../auto-tx-elevation.md)
for the proposed settings, what the observations can establish and
which assumptions to revisit for a different antenna or satellite.

The [direct PEP study](cap-study/README.md) evaluates a proposed replacement
for Auto. Elevation alone sets 35 / 25 / 20 / 25 / 35 W on the original
waveform with no further reduction. It compares four relays at 20°,
the modeled pass and the six measured DATA returns. The [fixed-power
comparison](cap-study/fixed.md) examines the worst parts of the links
at 35 W UHF and 50 W VHF. The [shared transponder study](cap-study/sharing.md)
estimates how much and how long an existing SSB caller could be attenuated
with an unexpected antenna lobe or a more sensitive relay. The [partial-loss trials](fade-study/README.md)
test which two recorded words still completed when selected tone intervals
were replaced by background. Both are offline studies.

**Use these trials to check the model before choosing a floor or a reserve.**
The [Auto demand calculation](../../automatic-demand.md) predicts a share
of transponder output. These measurements test whether a particular
receiver could recover a word. They give no calibrated conversion from
the requested share to received SNR. The seven trials used **manual RF
settings and the full Matrix envelope**. Automatic power selection and
automatic courtesy were both off. A given RF setting with reduced mean
audio power is a different experiment.

| Decision | What the recordings support |
|---|---|
| Minimum power | 8.75 W was the lowest nominal setting with a complete aligned replay. The two 4.9 W trials changed either drive or geometry. They cannot bracket a minimum with the 8.75 W result. |
| Reserve for fading | The [paired noise tests](analysis/noise-replay.md) use one 35 W morning return in New York and one 8.75 W evening return in New Mexico. Even a 1 dB background increase caused one of three 8.75 W replays to fail. These trials cannot establish a reliable reserve in dB or a reception probability. |
| Elevation correction | The [two-leg comparison](comparison/README.md) gives a 9.07 dB late DATA shortfall under the ideal vertical model, but only 0.13 dB using slant ranges alone. Neither is a universal correction. No full-power observation covered the rising side or the zenith null. |
| Relay headroom | The [power-response plot](comparison/power-response.png) and [telemetry](analysis/telemetry-methods.md) give no isolated spacecraft input or output power for this signal. The last 35 W return was identifiable yet failed the native decoder. Neither more drive nor a low FT4 activity estimate guarantees successful delivery. |

For a repeat, [preprogram the stepped callsigns and tone descents](comparison/high-pass-protocol.md)
before rise. Measure actual forward RF separately during DATA and the tone,
record receiver gain and noise, and repeat power levels close together on
both sides of culmination. A new Auto setting needs repeatable **complete
messages** with reserve under the intended waveform and receiver conditions.

### What the transmitter meters sampled

The [per-sample meter log](analysis/analysis-rig-meters.csv) shows why an
overall Po peak can misrepresent the Matrix word. The rows below list
every raw Po sample classified as DATA, in time order, and the maximum
classified as ID. Samples between those phases are excluded. Values are
uncalibrated radio units. Meter lag, keying and sparse reads limit the
comparison. At 8.75 W, for example, the reported peak of 77 came during
the identifier. The highest DATA reading was 42.

| Opening UTC | Nominal W | PCM dB | DATA Po readings | ID peak Po |
|---|---:|---:|---|---:|
| 22:19:02.016 | 2.1 | −12 | 0, 0, 0, 0 | 0 |
| 22:20:28.032 | 4.9 | −12 | 17, 0, 21 | 49 |
| 22:22:15.552 | 35 | −8 | 206, 163, 189 | 213 |
| 22:22:55.488 | 17.5 | −8 | 118, 82, 75 | 134 |
| 22:23:47.712 | 8.75 | −8 | 42, 26, 18 | 77 |
| 22:24:39.936 | 4.9 | −8 | 0, 11, 41, 4 | 51 |
| 22:25:13.728 | 35 | −8 | 187, 201, 194, 169 | 208 |

The [station helper hashes](station/build-provenance.txt) identify four
versions with the same audio construction. The native waveform used
amplitude 1.0 and the actual public UTC schedule for word 1004. At 48 kHz,
147,456 mono samples were rounded to signed 16-bit PCM after multiplying by
32,500. After 9,600 silent samples, the AB3PI identifier used a 1,531.25 Hz
sine with peak coefficient 31,000, 180-sample linear edges and 3,200 samples
per dot. A dash lasted three dots. Each element had one dot of space and
each letter two extra dots, followed at the end by 2,400 silent samples.
The two peak coefficients differ by about 0.41 dB. This describes the
digital drive before the mixer, radio filtering and ALC. There was no
calibrated recording of transmitted RF.

## Interpreting the sweep

The 4.9 W same-drive miss occurred after the 8.75 W success. Nominal power fell 2.52 dB while modeled free-space loss increased 2.32 dB on the uplink and 1.88 dB on the Alamogordo downlink. The later 35 W reference establishes late relay activity under still weaker geometry. Its fitted Alamogordo 100 Hz Morse SNR was −0.23 dB, compared with 15.03 dB for the first 35 W, as the modeled two-leg loss increased 13.02 dB. These measurements link the outcomes to the specific pass and receiver. Antenna pattern, foliage, polarization, modem and transponder response, receiver processing and noise can also affect the result. [Morse echoes](analysis/analysis-morse-echoes.csv) · [Raw meter samples](analysis/analysis-rig-meters.csv) · [Measurement methods](analysis/analysis-methods.md)

At fixed replay alignment, the successful 8.75 W recording completed in two of three replays with 1 dB modeled additional receive background and in one of three at 3 dB. The perturbations use one field recording and its quiet reference. A fixed-power threshold, a robust margin for Auto and reliable few-watt operation remain undetermined. The measurements give nominal RF settings and relative receiver levels. Separate satellite input and retransmitted output powers require calibration. [Replay inputs and controls](replay.md) · [Noise perturbations](analysis/margin-evening-8p75W-replay.csv)

## Station and orbital provenance

- The supervised radio was an IC-7100 with separate vertical antennas, no external amplifier and approximate Cedar Park location 30.5052° N, 97.8203° W, 240 m. The user confirmed at most −1.5 dBi net antenna gain toward the pass. A nominal 35 W would imply at most about 24.8 W EIRP under that estimate. The [FUNcube operating guide](https://funcube.org.uk/overview/) publishes a maximum uplink power of 5 W into 7 dBi, equivalent to about 25 W EIRP. The [radio logs](station/) give raw CI-V forward power, ALC, SWR and supply readings, UTC playback receipts and restoration outcomes.
- The Doppler-tracked uplink was nominally 435.142 MHz, LSB-D, with USB-D receive preflight and an inverting downlink nominally at 145.958 MHz. Each transmitted public FEC0 `ab3pi` opening sent one word 1004 over 3.072 seconds, followed by a Morse AB3PI identifier. The native profile used 31.25 baud, 62.5 Hz spacing, three copies and a 1531.25 Hz audio center at 48 ksample/s. The radio's FM display during beacon monitoring corresponds to its receive-only wide IF. The transmit state was LSB-D.
- Orbital predictions used the [AMSAT GP download](https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn), with NORAD 39444 source epoch 27 December 2026 22:23:51.253440 UTC. Native SGP4 put the geometric Cedar Park pass at 22:15:36–22:27:40 UTC, peaking 84.24° at 22:21:35 UTC. Predicted elevation exceeded the approximate 10° obstruction level from 22:17:41 to 22:25:32 UTC. The pass was geometrically sunlit. [Exact GP file](orbits/AMSAT-GP.kvn) · [TLE](orbits/ao73-amsat-26361_93323210.tle) · [Predicted tracks](orbits/predicted-tracks.csv) · [Pass boundaries](orbits/predicted-pass-boundaries.csv)
- The prepass station clock reported NTP synchronization and −15.175 ms offset. All plotted and recorded times here are UTC. The distinct remote recording offsets compensate sample timing for replay. [Clock status](station/clock-check.txt) · [Build and tool provenance](station/build-provenance.txt)
- The local wide IF received four valid 145.935 MHz flight telemetry frames reporting eclipse mode and estimated forward PA power of 40.0–44.4 mW, consistent with the forced eclipse low-power beacon configuration. The command-branch RSSI and aggregate PA measurements do not isolate Matrix uplink or transponder output. [Telemetry frames](analysis/telemetry-frames.csv) · [Frame decoding](analysis/telemetry-methods.md)

## Original recordings

[Capture inventory with byte counts and checksums](captures/capture-inventory.tsv) · [Capture coverage](analysis/analysis-receiver-coverage.csv) · [Archive checksums](SHA256SUMS)

[Listen to the five fixed-drive Alamogordo excerpts](comparison/Alamogordo.wav)
in chronological order. The [processing notes](comparison/data-method.md#listening-copy)
explain the filtering and inserted gaps. The originals below retain the full wideband audio.

- [Fort Worth wide USB](captures/FW-wide-1.s16.zst) and [Alamogordo wide USB](captures/NM-wide-1.adpcm) preserve both primary 48 ksample/s OpenWebRX streams from before rise through the pass. The commanded nominal dial was 145.948 MHz and the USB filter was 90–23,000 Hz. The files are demodulated audio. The receiver levels are in recorder or digital units and may include AGC. Packet and meter tables give local packet receipt time and commanded tuning. [SDR setup](captures/SDR-method.md)
- [Cedar Park early](captures/CP-beacon.s16.zst), [near-peak](captures/CP-beacon-post.s16.zst) and [late](captures/CP-beacon-end.s16.zst) are 48 ksample/s 16-bit mono 12 kHz IF recordings. The associated timestamps and dials identify receive segments and discontinuities. The IC-7100 was half-duplex. Reception gaps include deliberate changes from local IF observation to TX readiness. [Verified radio release](station/receive-release.txt)
- [Fort Worth dedicated beacon USB](captures/FW-beacon-peak-1.s16.zst) is the independently recorded beacon context. The [Fort Worth center-band baseline](captures/FW-center-1.s16.zst) preserves the earlier 107.429 seconds of pre-pass background at 12 ksample/s. Its different passband and rate must be accounted for when comparing noise.

The retained field inputs allow the positive and negative replays, offset searches and receiver-response timing to be checked after the temporary work directories are retired. Keep the ignored original captures through independent replay acceptance of the archived inputs. After acceptance the identical ignored copies and unused experimental binaries can be removed. Compare the [earlier Cedar Park to Highland pass](../ao73-matrix-20261228/README.md), which needed a different frequency and time alignment and had one complete ordinary replay at the full setting.

## Candidate repeat measurement

For the next high pass, the [requested rise-to-set experiment](comparison/high-pass-protocol.md)
uses repeated fixed-rate callsigns with straight-tone power descents through
one third, one ninth and one twenty-seventh of full power. No such continuous
ramps were captured on 28 December. The schedule below is a separate,
earlier exercise for a lower pass.

The [offline repeat plan](station/probe-plan-20261229.txt) fits 24.576 seconds between openings with five physical quiet slots and nearby repeated 17.5 W references around the 8.75, 7 and 4.9 W probes. It uses the same −8 dB drive at each setting. The predicted 29 December window above 10° is 11:31:44–11:38:14 UTC. The [operating procedure](station/probe-procedure.md) uses the existing native rig session for unkeyed power changes. Actual CI-V and playback timing at the proposed cadence still needs observation.

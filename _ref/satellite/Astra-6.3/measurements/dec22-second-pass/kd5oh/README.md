# RS-44 at KD5OH, 22 December 2026 UTC

The [Alamogordo receiver](http://www.kd5oh.net:8073/) captured four stations
addressing AB3PI. KJ5PKU sent a **−04 report** for AB3PI. The −18 dB
estimate below describes reception of KJ5PKU in New Mexico. The two
numbers concern different paths. An addressed grid alone does not
establish a completed contact. The [two outgoing examples](#outgoing-signal-check)
have evidence from a targeted waveform search. Neither produced a direct
CRC-verified decode of AB3PI at this site.

| UTC slot, already Doppler-corrected audio | WSJT-X text | Lowest tone (Hz) | DT (s) | SNR (dB) | Search |
|---|---|---:|---:|---:|---|
| [15:46:07.5](261222_154607.wav) | `AB3PI KJ5PKU DM61` | 2836 | +0.6 | −16 | Wide |
| [15:47:52.5](261222_154752.wav) | `AB3PI KJ5PKU -04` | 2806 | +0.6 | −18 | Focused |
| [15:48:22.5](261222_154822.wav) | `AB3PI WM6Y DM13` | 2413 | −0.1 | −14 | Wide |
| [15:50:52.5](261222_155052.wav) | `AB3PI WM6Y R-01` | 2408 | −0.1 | −5 | Wide |
| [15:51:37.5](261222_155137.wav) | `AB3PI WM6Y 73` | 2403 | −0.1 | −7 | Wide |
| [15:53:30](261222_155330.wav) | `AB3PI KK7MNC CN87` | 1955 | −0.1 | −8 | Wide |
| [15:53:30](261222_155330.wav) | `AB3PI N2YZH -09` | 2238 | −0.1 | −18 | Wide |
| [15:54:15](261222_155415.wav) | `AB3PI KK7MNC R-01` | 1929 | −0.1 | −16 | Wide |
| [15:54:45](261222_155445.wav) | `AB3PI KK7MNC 73` | 1916 | −0.1 | −15 | Wide |

## Replay

Copy the files into an empty writable directory, change to it and use
[Debian WSJT-X 2.7.0](https://packages.debian.org/trixie/wsjtx). The wide
run missed KJ5PKU's −04 report. The second command centers on the earlier
KJ5PKU carrier. Both read only audio, without a supplied message or callsign.
Repeated searches of one recording count as one receiving site.
SNR estimates vary with the search band and interference. For example,
the 15:50:52.5 WM6Y report measured −12 dB in a narrower replay and
−5 dB in the wide replay below.

```sh
export OMP_NUM_THREADS=1
jt9 -5 -p 7 -w 0 -m 1 -d 3 -a . -t . -L 250 -H 3900 *.wav
jt9 -5 -p 7 -w 0 -m 1 -d 3 -a . -t . -f 2835 -F 50 -L 2615 -H 3045 261222_154752.wav
jt9 -5 -p 7 -w 0 -m 1 -d 3 -a . -t . -f 2410 -F 50 -L 2175 -H 2640 261222_155052.wav
```

## Acquisition and correction

A separate receive-only OpenWebRX+ client used the RTL-SDR 434–436 MHz
profile. The [site guidance](http://www.kd5oh.net:8000/devices-static/sdr.html)
requires checking for other listeners before changing bands. The client
count was one and the server enabled audio recording. This was external
field work. Data Pump stayed offline. No reception reports were submitted
by this receiver client.

The first 333 bytes of 12 kHz ADPCM audio arrived at 15:44:38.833 UTC.
Capture stopped at 15:55:21.278.
Subtracting their duration and an estimated 230 ms of latency placed the
first sample near 15:44:38.548. The 7.5 s mono PCM16 WAVs each start at
the nearest sample to the slot boundary. The filename truncates the half
second. DT includes uncertain buffering and transmitter timing.

The USB passband was 120–4100 Hz. These are the receiver's dial settings
during the FT4 bursts. A command near a slot boundary may briefly affect
the beginning of the recording. Offline processing assumed each commanded
dial took effect after 120 ms.

| Slot UTC | Dial (Hz) | Slot UTC | Dial (Hz) |
|---|---:|---|---:|
| 15:46:07.5 | 435617667 | 15:51:37.5 | 435608689 |
| 15:47:52.5 | 435616624 | 15:52:52.5 | 435605308 |
| 15:48:22.5 | 435616117 | 15:53:30 | 435603860 |
| 15:50:52.5 | 435610972 | 15:54:15 | 435602831 |
| 15:51:00 | 435610220 | 15:54:45 | 435602327 |

A 65-tap Hann-windowed Hilbert
transform formed analytic audio. Phase-continuous mixing used the
following frequency, refreshed every 5 ms with the receiver's advertised
32.74884° N, 105.9776° W and 1234 m. The [orbit calculation](../../../../../../src/satellite/orbit.cpp)
uses positive range rate for recession.

```text
shift_Hz = dial_Hz − 435609500 + 435611050 × range_rate_km_s / 299792.458
1 44909U 19096E   26356.02820410  .00000036  00000-0  91409-4 0  9996
2 44909  82.5202 214.8806 0218396  65.2777 297.0885 12.79750962326377
```

The tones are relative to 435.609500 MHz. Cross-site comparisons also
need a receiver frequency offset. Absolute RF power, receiver calibration
and the spacecraft's share of output power cannot be recovered from
these demodulated clips alone.

## Outgoing signal check

Two AB3PI transmissions used the same FT4 message, `N2YZH AB3PI EM10`,
and the same 1960 Hz cursor. The ground power values are radio **targets**.
Geometry changed between the two slots. The table gives predicted
RS-44 slant ranges at slot +2.972 s using a representative Cedar Park
site (30.50° N, 97.80° W, 270 m) and KD5OH's published site.

| Slot | Target | Uplink / downlink km | Search center Hz | Peak Hz | Score | Strongest offset control | Rank among 33 messages |
|---|---:|---:|---:|---:|---:|---:|---:|
| [15:51:00](261222_155100.wav) | 10 W | 1740 / 1265 | 3197 | 3196.78 | 105.3 | 17.7 | 1 |
| [15:52:52.5](261222_155252.wav) | 4 W | 1893 / 1405 | 3189 | 3188.96 | 22.9 | 17.9 | 2 |

This retrospective check used known text and timing after inspecting a
wider search. For the weaker sample an alternative call, AB3AT, scored
24.0. Common synchronization and message symbols contribute to the
scores. The weaker recording cannot identify the sender independently.
These dimensionless maxima do not measure transmitter power, transponder
gain, a minimum successful setting or the relative success rate of the two
settings. Fading and attitude can change substantially over 112.5 s.

To reproduce the calculation on the corrected WAVs, use the
[native FT4 baseband](../../../../../../src/legacy/ftx.cpp) at 8 kHz,
lowest tone at zero. Linearly interpolate the 12 kHz clips at times
`j / 8000` from the start of each file. This simple interpolation is for
the targeted diagnostic only. For delays of −14 through +14 ms in 2 ms
steps, begin the waveform at slot +456 ms plus delay. Multiply the
received audio by the conjugate reference. Skip the first four symbols
and take four successive 24-symbol blocks of 9216 samples each.

1. Zero-pad each rectangular block to 16384 and take the complex FFT.
   Divide power at bin `k` by the mean over bins `k−199` through `k+200`.
2. Sum these ratios over the four blocks. At block `i` (0 through 3) add
   the nearest integer to `(i−1.5) × 1.152 × slope × 16384/8000` to
   the center bin. Use slopes −0.999 through +0.999 Hz/s in 0.333 Hz/s
   steps. Maximize over slopes, delays and bins in the half-open range
   from center −5 Hz through, but excluding, center +5 Hz.
3. Repeat at offsets of ±20, ±40, …, ±400 Hz with the same message.
   Separately, at the original center substitute AB3AA through AB3BF
   for AB3PI, leaving the other fields unchanged. Ranks compare maxima
   under the same search. They have no independent-trial interpretation.

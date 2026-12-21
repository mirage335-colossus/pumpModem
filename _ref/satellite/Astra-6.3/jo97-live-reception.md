# A real FT4 reception during a predicted JO-97 pass

**Cedar Park, Texas · 21 December 2026 UTC · receive only.** The native Data Pump detector and WSJT-X recovered the same standard FT4 message, `CQ AI4LL EM97`, from one recording. The event occurred at about **03:23:26 UTC**, or 9:23:26 p.m. Central on 20 December. Its frequency, drift and the predicted visibility at both ends make **JO-97 a credible explanation**. The CQ carries no spacecraft identifier. There is one observation and no independent receiving station, confirmed transmitter log or simultaneous spacecraft telemetry. No contact was attempted.

## What was measured

A fixed vertical 2 m antenna fed one IC-7100. Its built-in USB sound card supplied real mono 48 kHz signed 16-bit PCM to a local ALSA recorder. A native test driver used Data Pump's [SGP4 orbit](../../../include/datapump/satellite/orbit.hpp) and [direct USB CI-V radio control](../../../src/satellite/rig.cpp). It requested receive tuning only. No RF was sent. The original dial and mode were restored after this pass. This experiment used ordinary upper sideband. A separate check immediately afterward read back USB-D and USB with filter 1 set to 3 kHz on this unit. Successful reception in ordinary USB establishes nothing about its transmit audio routing.

The recording began at approximately 03:14:31.466 UTC and ran 735 seconds, spanning the predicted geometric pass from about 03:16:41 through 03:25:57. The recorder launch time anchors the samples. The input buffering, oscillator, path delay and station clock were not independently calibrated. The audio had no clipped samples at the test threshold of 32,760 counts and its RMS was −37.0 dB relative to a full-scale sample. This level includes background noise and changes of tuning. It is not an RF power or sensitivity measurement.

The search used 30-second dwells at nominal spacecraft-frame centers of 145 MHz plus 858, 865, 858, 872, 861, 869, 858, 855.9, 863, 867 and 873.9 kHz, cyclically indexed by the integer Unix time divided by 30 and rounded down, modulo 11. Each 15-second interval used its midpoint range rate, a 1,500 Hz target audio offset and a dial rounded to the nearest hertz. The driver checked the dial roughly every five seconds. For this event it held **145,852,297 Hz** through the complete slot, with confirmed readings at 03:23:15.141, 03:23:20.126 and 03:23:25.190. The next tuning change was logged at 03:23:30.215. The center for this dwell was 145.855900 MHz.

The full recording was examined offline with the [native satellite detector](../../../src/gui/satellite_detector.cpp) from revision `279cc3a5261de362448342d91bd09c6dd1d0791b`. Samples were delivered in contiguous half-second blocks. The two runs below used the same input. The standard-message callback was also inspected in a diagnostic build to verify the text. The public detection object carries the reported grid center.

| Full recording | FT4 events | FT8 events | Power events | FT4 midpoint UTC | Lowest audio tone |
|---|---:|---:|---:|---|---:|
| No supplied slope | 1 | 0 | 649 | 03:23:26.331 | 2,117.188 Hz |
| Predicted downlink slope | 1 | 0 | 654 | 03:23:26.334 | 2,116.029 Hz |

This retrospective detector run spanned retunes without the normal live reset. The isolated fixed-dial replay below recovers the event from a fresh detector. It also shows why reporting three decimal places for reproducibility does not imply millihertz accuracy. The uncorrected recording did not produce an accepted native frequency track for this event. Many power events occurred outside predicted visibility. Counting them as relayed transmissions would give a misleading estimate of activity. A single radio listened to only a fraction of the 20 kHz passband at any instant.

## Does the signal fit JO-97?

The [AMSAT frequency plan](https://www.amsat.org/two-way-satellites/jo-97/) identifies this as an inverting 435.100–435.120 MHz uplink and 145.855–145.875 MHz downlink. The [linear satellite status list](https://www.amsat.org/live-linear-satellites/) reports failed telemetry. A missing 145.840 MHz beacon would give little information about the availability of the transponder. The [AMSAT element file](https://www.amsat.org/tle/current/nasabare.txt) retrieved at 03:05:53 UTC contained the following pair. These lines are retained because the public file changes.

```text
1 43803U 18099AX  26354.41881063  .00007959  00000-0  20451-3 0  9991
2 43803  97.3908  58.4078 0004220 336.2762  23.8289 15.39557772442222
```

At 03:23:26.331 UTC the receiver saw a predicted elevation of about 9.4°, azimuth 33°, slant range 1,613 km and receding range rate about +4.41 km/s. For a reproducible nearby calculation, use the [Cedar Park city preset](../../../include/datapump/satellite/places.hpp) and assume 250 m altitude. That gives 9.41°, +4.401 km/s and −10.73 Hz/s, close to the actual site's predicted −10.71 Hz/s. For the slope, difference range rates at ±0.25 s and multiply by −145,856,500 Hz divided by light speed in the same distance units.

- Adding the USB audio frequency to the recorded dial gives about **145,854,414 Hz at the receiver**. This is below the lower nominal edge. With positive range rate for recession, divide by `1 − range_rate / 299792.458` for rates in km/s. The resulting lowest tone is about **145,856,560 Hz in the spacecraft frame**, inside the passband. The city preset gives 145,856,556 Hz. Absolute tuning, RIT if present, translator offset and timing remain uncertainties.
- EM97 spans 37–38° N and 82–80° W. The predicted elevation at its center, assuming 500 m altitude, was 27.1°. Its four corners at sea level gave 23.5° to 31.5°. A common geometric path was possible. A reported grid can be stale, inaccurate or intentionally different from the transmitting site.
- A station holding the uplink approximately fixed at the spacecraft would leave the receiver with about −10.7 Hz/s of downlink drift. At the EM97 center a **fixed ground transmitter frequency** instead predicts an additional **+54 Hz/s** after inversion near 435.11 MHz, for roughly +43 Hz/s total. That simple fixed-ground model fits poorly. Sender corrections, translator drift and other paths remain unknown. [An operator's account](https://ericaslab.dev/post/ft4_on_sats/) describes tracking FT4 on linear satellites and difficulties on faster passes. It supplies operating context only.

The spacecraft-frame result is about 1.44 kHz below a 145.858 MHz listening center. With a nominal 1,500 Hz audio offset the lowest tone would then be near 60 Hz, easily outside usable SSB audio. This observation supports covering the lower edge during a search. It cannot establish a universal calling channel or justify centering all simulated traffic on this sample.

## Independent decoder and drift checks

An initial WSJT-X `jt9` search on 97 ordinary FT4 slots and 48 FT8 slots gave no decodes. The unmodified FT4 slot also failed a narrower search around 2,116 Hz. With a timing shift and linear frequency correction, **WSJT-X 2.7.0** (Debian `2.7.0+repack-1`, amd64) returned `CQ AI4LL EM97` at **2,118 Hz**, reported SNR **−4 dB** and DT **0.0 s** for a 0.85 s advance and −10 Hz/s input drift hypothesis. These are decoder outputs on transformed audio. The timing correction does not measure propagation delay, and the SNR does not measure antenna gain or spacecraft output. The [FT4 protocol paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf) and [waveform notes](ft4-signals.md) describe the time and frequency conventions.

| Search on the same slot | Decoded | No decode |
|---|---|---|
| Each advance of 0.4, 0.6, 0.8, 0.85, 1.0 and 1.2 s | −10 Hz/s | 0 or +10 Hz/s |
| Advance fixed at 0.85 s | −14, −12, −11, −10, −9, −8, −6 Hz/s | −20, −16, −4, 0, +4 Hz/s |

These correlated trials used a candidate selected by the native detector. They verify the waveform with separate software, without supplying an independent RF observation or a blind false-alarm estimate. A decision-directed check used the 105 tone indices from `ft4code 'CQ AI4LL EM97'`. For each symbol it summed the Hann-windowed spectral power in the central 24 ms evaluated at the expected tone plus a linear drift. The search used 2,090–2,140 Hz in 0.25 Hz steps at frame center and −25 to +5 Hz/s in 0.1 Hz/s steps, interpolating powers on a 1 Hz grid. At a start 1.315 s into the slot the best sampled pair was about 2,115.5 Hz and −9.4 Hz/s. Nearby starts from 1.307 to 1.321 s gave about −10.8 to −9.0 Hz/s. Timing, fades and pulse shaping affect this estimate. The range is a sensitivity check, not a confidence interval.

To reproduce the corrected WSJT-X case, start with the original PCM samples `x` below and use the following real-to-analytic conversion. Index samples from zero, treating missing inputs as zero. For each output index `n`, take `k = n + round(12000 × advance)`. Output zero outside the source. For other indices compute

```text
q[k] = sum over odd m from −63 to 63 of
       x[k−m] × 2/(πm) × (0.5 + 0.5 cos(πm/64))
φ    = −π × drift × (k/12000 − 3.75)²
y[n] = round(x[k] cos(φ) − q[k] sin(φ))
```

Clamp to signed 16-bit samples and keep the same WAV header. Use `advance = 0.85` seconds and `drift = −10` Hz/s. Put the result under the same basename in a separate empty working directory, preserving the original. Run the following command there and inspect `decoded.txt`. Repeat with the original recording in a fresh directory for the control.

```sh
OMP_NUM_THREADS=1 jt9 -5 -p 7 -w 0 -m 1 -f 2116 -F 80 -a "$PWD" -t "$PWD" 261221_032322.wav
```

## Replaying the observation in Data Pump

The retained [7.5-second recording](measurements/261221_032322.wav) is the single public CQ slot starting at approximately **03:23:22.500 UTC**. The filename truncates the half second. Its 90,000 mono signed little-endian samples at 12 kHz come from the full 48 kHz stream converted at ratio 0.25 with libsamplerate's medium-quality sinc converter, then cut at the nearest output sample to the nominal slot start and rounded back to 16-bit PCM. No drift correction, time shift or gain adjustment was applied to this file. The original longer capture is unnecessary for replay and is excluded from the collection.

| Artifact | SHA-256 |
|---|---|
| Retained WAV, 180,044 bytes | `66a38e920a3e1773b285473a1b839b6176bcbf81ff3a1492a669b199c1948048` |
| Original 735 s WAV, provenance only | `9e1ceea549799e2d3065479fe0faff2f05b91decc1fd6408895d4461a42867f5` |
| WSJT-X `jt9` used for comparison | `1f316b2ba2c8ba5350628ab8389f4fa5bbddb84406f6a410c20ae0c64d602e0c` |

With the native development libraries built, save this small driver as `/tmp/jo-slot.cpp`. It accepts only the specified fixture layout on a little-endian host. Its output is the estimated midpoint in Unix seconds, lowest audio tone in Hz and grid center in decimal degrees.

```cpp
#include "datapump/satellite/detector.hpp"
#include <cstdio>
#include <fstream>
using namespace datapump::satellite;
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    std::ifstream in(argv[1], std::ios::binary);
    in.seekg(44);  // Only for the exact hashed PCM file above on little-endian hosts.
    Detector d;
    int count = 0;
    for (int block = 0; block < 15; ++block) {
        std::int16_t pcm[6000];
        if (!in.read(reinterpret_cast<char*>(pcm), sizeof(pcm))) return 2;
        float x[6000];
        for (int k = 0; k < 6000; ++k) x[k] = pcm[k] / 32768.f;
        for (auto e : d.push(x, 12000, 1797823402.5 + block * 0.5, 0)) {
            if (e.kind != Detection::ft4 || !e.qth) continue;
            std::printf("%.3f %.3f %.1f %.1f\n", e.utc, e.audio_hz,
                        e.qth->latitude_deg, e.qth->longitude_deg);
            ++count;
        }
    }
    return count == 1 ? 0 : 1;
}
```

From the repository root on the tested Linux build, run

```sh
g++ -std=c++20 -O2 -Iinclude /tmp/jo-slot.cpp -Lbuild/dev \
    -ldatapump_satellite -ldatapump_legacy -ldatapump_legacy_ftx -o /tmp/jo-slot
/tmp/jo-slot _ref/satellite/Astra-6.3/measurements/261221_032322.wav
```

The unpadded slot yielded `1797823406.332 2117.188 37.5 -81.0`. Changing the final `push` argument from zero to −10.713 Hz/s yielded `1797823406.320 2112.383 37.5 -81.0`. Neither isolated run accepted a fitted track. Prepending 0.5 s of silence and moving the start time back accordingly changed track acceptance in the −10.713 Hz/s case. Decoder window placement matters for frequency estimation even when the decoded message is stable.

For [offline prediction recovery](recovery-implementation.md), retain a reception like this as evidence of a compatible pass. Require independent observations over multiple geometries, consistent receiver calibration and improvement on withheld later passes before promoting a correction. This event cannot measure FT4 occupancy, blockage probability, Matrix delivery reliability, transmit-path configuration or a new orbital element set.

## Second pass on 21 December, 04:49:47–04:58:50 UTC

The same receiving station captured 542.744 s of 48 kHz mono PCM from
the IC-7100 using stepped Doppler tuning. A native replay with predicted
drift recovered four FT4 calls, all `CQ KJ5PKU DM61`. It accepted no
fitted track for these events. The native flat replay and ordinary
WSJT-X searches of 71 FT4 and 35 FT8 slots yielded no decode.

An independent WSJT-X replay used a 100–3800 Hz search and a linear
frequency correction on each audio slot. The first two calls were
recovered at the predicted rate. The second pair required additional
hypotheses. Each raw wide search was negative. Times here are **slot
starts**, separate from arrival or the midpoint of the decoded symbols.

| UTC | USB dial Hz | Predicted Hz/s | Rate yielding a WSJT-X decode, Hz/s | Reported audio Hz |
|---|---:|---:|---:|---:|
| 04:52:15 | 145857476 | −15.118 | −15.118 | 2612 |
| 04:52:30 | 145857226 | −17.077 | −17.077 | 2558 |
| 04:54:00 | 145855279 | −22.908 | −35 | 2369 |
| 04:54:15 | 145854947 | −21.904 | −35 | 2212 |

The last also decoded at −30 Hz/s. A separate search on the known
symbols estimated approximately −14, −16, −34 and −34 Hz/s. Reconstructing
the satellite-frame tones from the fitted midpoints gave approximately
145.85830, 145.85824, 145.85803 and 145.85788 MHz. They fall in the
passband, but span about 420 Hz over two minutes. Uplink tracking,
oscillators, translation and errors in association or timing remain
possible explanations. A post-decode search using the same samples is
not independent orbit evidence. Multiple drift trials also change the
false-alarm opportunity. No correction was promoted. These are four
receptions of **one** reported grid. Only the earlier replay sample is
archived for JO-97.

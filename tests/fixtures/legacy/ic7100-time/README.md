# IC-7100 time-signal recordings

These are the four complete long captures from the [Cedar Park, Texas,
receive-only survey](../../../../docs/legacy-time-survey.md#longer-recordings).
Each file contains **48,000 samples/s, mono, signed 16-bit little-endian PCM**
from the IC-7100 USB CODEC. There is no header. The samples are byte-for-byte
copies of the original raw captures, with no filtering, resampling, trimming
or gain adjustment. The four recordings total 812 seconds.

The filename gives the UTC label derived from the original filename's Unix
seconds and the nominal RF frequency. It does not establish the precise time
of sample zero. Each USB-D dial was 1,000 Hz below nominal RF. The numeric
prefix of each original name is the survey ID.

| File | Original name | Dial (Hz) | Duration | Native replay evidence |
| --- | --- | ---: | ---: | --- |
| [60 kHz](20261223T234829Z-60kHz.s16le) | `28_1798069709.raw` | 59,000 | 188 s | Steady 1 kHz beat without usable pulse contrast or a dated fix |
| [5 MHz](20261223T235443Z-5000kHz.s16le) | `4_1798070083.raw` | 4,999,000 | 224 s | An inconsistent hour precedes a WWV-format fix at 2026-12-23 23:57:59 UTC |
| [2.5 MHz](20261223T235828Z-2500kHz.s16le) | `2_1798070308.raw` | 2,499,000 | 210 s | Crosses midnight and yields 2026-12-24 00:00:59 UTC |
| [10 MHz](20261224T000159Z-10000kHz.s16le) | `6_1798070519.raw` | 9,999,000 | 190 s | Repeatable second boundaries without a dated fix |

## Offline replay

From the repository root, verify the [checksums](SHA256SUMS) and run
the [native regression](../../../test_legacy_time_recordings.cpp) with a
[dev build](../../../../docs/building.md#testing-stages).

```sh
(cd tests/fixtures/legacy/ic7100-time && sha256sum -c SHA256SUMS)
cmake --preset dev
cmake --build build/dev --target test_legacy_time_recordings
ctest --test-dir build/dev --output-on-failure -R '^legacy_time_recordings$'
```

The test scales each signed sample by 1/32768 and uses the native 8 kHz
resampler. It checks the dated fixes and both cases without a date. It also
checks the 2.5 MHz modulation spacing from second 159 up to second 169.
This favorable interval was identified after capture. Its earlier estimate
of −5.669 ppm is a repeatability check on this recording, with a test
range of −10 to −2 ppm. It provides no independent calibration of a
different receiver or even this radio at another time.

The audio alone cannot distinguish WWV from WWVH or identify the source
of the 60 kHz beat. All replay results are historical. The test opens no
radio or audio device and never sets the system clock.

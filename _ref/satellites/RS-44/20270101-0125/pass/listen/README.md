# Doppler tracked listening WAV converter

`rs44_audio.cpp` converts one fixed-dial OpenWebRX `.adpcm` capture into a convenient mono PCM16 WAV at 48 kHz. The OWRX samples are decoded with `tests/matrix_field_capture.hpp::read_adpcm` and are already 48 kHz. The receiver dial is checked against 435622000 Hz on every packet row.

For each sample, the tool linearly interpolates column 3 of the matching site `.orbit` table. It uses the positive USB audio offset `orbit_center - dial`, then shifts that offset continuously to 1650 Hz while maintaining one continuous oscillator phase across all FFT blocks. It applies a fourth-order Butterworth high-pass at 300 Hz and low-pass at 3100 Hz. Default gain is 1.0 with no normalization. The optional `--residual-hz R` is added to the predicted received RF center before tuning. A positive value means the measured signal center was above the orbit prediction, so the conversion shifts it down by that amount. Set it only when a site residual has been measured independently. Zero means orbit-only tracking.

The output is accompanied by `.wav.txt` with the assumed packet lag, derived UTC first-sample time, p01/p99 packet clock spread, largest packet-arrival interval and count over 0.5 s, sample duration, gain, input/output peaks and endpoint clipping counts. Arrival-time gaps do not prove RF sample loss. The default origin uses the p01 early packet estimate minus 170 ms, matching the existing live feeder's packet-delay assumption. This is not an RF timestamp. A different measured packet delay can be supplied with `--packet-lag-ms`.

Build to temporary storage and run each site against its own orbit table.

```sh
c++ -std=c++20 -O2 local-evidence/rs44-20270101/listen/rs44_audio.cpp \
  -l:libfftw3f.so.3 -o /tmp/rs44_audio
/tmp/rs44_audio local-evidence/rs44-20270101/WV-RS44-4.adpcm \
  local-evidence/rs44-20270101/WV-RS44-4.tsv \
  local-evidence/rs44-20270101/WV.orbit \
  local-evidence/rs44-20270101/listen/WV-RS44-4.wav \
  --residual-hz 0 --packet-lag-ms 170 --gain 1
```

Use `NY-RS44-2.adpcm` with its `.tsv` and `NY.orbit`, or `NM2-RS44-1.adpcm` with its `.tsv` and `NM.orbit`. Another segment/reconnect should be converted separately because packet cursors restart. Keep the original recording and map unchanged. Remove generated WAVs and reports when listening/replay is complete.

A short test used the first 11,099 bytes of `WV-RS44-4.adpcm` and the full packet map and WV orbit table. It produced a valid 48 kHz mono PCM16 WAV with 22,022 samples (0.459 s), no output clipping, input peak 28,138, and output peak 16,835 at gain 1. The packet-clock p01/p99 spread was 106.8 ms under the 170 ms lag assumption. This verifies parsing, orbit interpolation, conversion and WAV output for that short prefix. It does not demonstrate successful Matrix message decoding.

## This pass

Run `bash listen/clips.sh` from the parent directory after recording. The native converter accepts `--begin-utc` and `--end-utc` in Unix seconds, clips to actual samples available and never pads a missing interval. The six listening files use gain 0.5. The first three run from 01:31:44 UTC through 01:40:06 UTC, so the first tone is about four seconds into each file.

* Colorado and New York use the independently fitted receiver residuals −320 Hz and +1512 Hz.
* West Virginia uses zero additional correction. Its tones were unconfirmed.
* New Mexico C-2, C-3 and C-4 are separate exploratory clips centered using the unconfirmed +2290 Hz hypothesis. They contain gaps between files. No received-power claim follows from these clips.
* A first conversion attempt ended when C-5 had fewer than 100 packet rows. The final driver skips C-5 and D-1 because they have too few arrival records for the converter. Both originals remain available in the capture directory.

The transmitter did not feed these files. Fixed passband, independent automatic gain and filtering make the clips useful for listening. All numerical SNR measurements use the original wideband captures.

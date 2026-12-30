# Building a local virtual-radio starter library

[`virtual_starter`](../tools/virtual_starter.cpp) is a native offline import
tool for exact 48 kHz mono signed-16 recordings. It creates or appends the
indexed, CSV-first `datapump.dpvtr` library beside its executable. It has no
output-path option and never removes an existing archive. Keep the resulting
`.dpvtr` file outside Git history.

Build the CMake target into its dedicated local staging directory.

```sh
cmake --build build/dev --target virtual_starter
```

The import command records the actual RF frequency. The low and high fields
describe the catalog entry, so a capture made at 7.0755 MHz can be indexed
under the 7.074 MHz FT8 preset without changing its RF placement.

```text
virtual_starter --import-s16 INPUT FREQ_HZ LOW_HZ HIGH_HZ \
  UTC_SAMPLE_ZERO IF_HZ LOW_OFFSET_HZ HIGH_OFFSET_HZ
```

`INPUT` is a trusted raw `.s16le` file with no header or a complete FLAC file.
Raw samples are read as little-endian signed 16-bit integers. FLAC input must
already be mono, signed-16 and 48 kHz. Its MD5, frame and end-of-stream checks
are verified by the shared in-process decoder. No resampling, gain adjustment
or lossy conversion is applied. Raw files are bounded to 512 MiB. FLAC files
are bounded to 32 MiB and 300 seconds. Captures of both formats are limited to
300 seconds.

`FREQ_HZ`, `LOW_HZ` and `HIGH_HZ` form the human-readable CSV row. Equal low
and high values identify a preset. `FREQ_HZ` can lie outside that preset row
when it is the measured capture dial. `IF_HZ` is the capture's measured audio
reference. Offsets describe captured RF coverage relative to that measured
frequency. The archive keeps these capture values directly so replay can
place the samples at their original RF positions. For real 48 kHz IF centered
on 12 kHz, the sampled range is 0–24 kHz, before narrower recorded-passband
bounds.

The archive noise reference uses the tenth percentile of 250 ms window RMS
measurements, following the supervised recorder's conservative background
estimate. A window can contain signals, so this value remains an approximation.

## Local HF captures

Two 41-second Cedar Park 40 m and 30 m captures from 29 December are exact
48 kHz mono signed-16 FLAC USB-IF streams. Their recorded dials differ by
1,500 Hz from the ordinary FT8 preset. The capture manifests and replay notes
give observed spectrum bounds of −8,500 to +8,400 Hz relative to each measured
dial.

```sh
build/dev/virtual-tests/starter/virtual_starter --import-s16 \
  _ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/if7075500_1798537003214.flac \
  7075500 7074000 7074000 1798537003.214 12000 -8500 8400
build/dev/virtual-tests/starter/virtual_starter --import-s16 \
  _ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/if10137500_1798536961615.flac \
  10137500 10136000 10136000 1798536961.615 12000 -8500 8400
```

The measured capture dial remains in `FREQ_HZ`; the CSV row remains the
ordinary preset. The sample data is unmodified.

## Narrow time-signal captures

The 2.5, 5 and 10 MHz fixture files are direct IC-7100 USB CODEC PCM at
48 kHz, mono, signed-16 little-endian. Their documented capture dial was
1 kHz below nominal station frequency. Their filename time labels are
approximate sample-zero times, not ADC timestamps. The clips retain the
narrow observed audio bounds of +1 kHz reference, −1 kHz to +2.3 kHz.

```sh
build/dev/virtual-tests/starter/virtual_starter --import-s16 \
  tests/fixtures/legacy/ic7100-time/20261223T235443Z-5000kHz.s16le \
  5000000 5000000 5000000 1798070083 1000 -1000 2300
build/dev/virtual-tests/starter/virtual_starter --import-s16 \
  tests/fixtures/legacy/ic7100-time/20261223T235828Z-2500kHz.s16le \
  2500000 2500000 2500000 1798070308 1000 -1000 2300
build/dev/virtual-tests/starter/virtual_starter --import-s16 \
  tests/fixtures/legacy/ic7100-time/20261224T000159Z-10000kHz.s16le \
  10000000 10000000 10000000 1798070519 1000 -1000 2300
```

The fixture research says the 2.5, 5 and 10 MHz captures yielded useful
WWV-format observations. The samples cannot distinguish WWV from WWVH. The
60 kHz file does not establish a WWVB reception.

## Satellite material and limits

Use two five-second **background** samples from the
[AO-7 field tests](../_ref/satellite/Astra-6.3/measurements/ao7-matrix-20261228/README.md).
The [recording manifest](../_ref/satellite/Astra-6.3/measurements/ao7-matrix-20261228/station/recordings.tsv)
gives the fixed pre-transmission USB-D receive dials. These are ordinary
demodulated AF samples, with zero AF at the dial. Keep the conservative
300–2,700 Hz passband. The fractional 1,531.25 Hz transmit waveform setting
is unrelated to this receive reference. Times are approximate setup times.

```sh
d=_ref/satellite/Astra-6.3/measurements/ao7-matrix-20261228/station
build/dev/virtual-tests/starter/virtual_starter --import-s16 \
  "$d/B-1798463032-before.pcm" 145966068 145900000 146000000 1798463019.364145 0 300 2700
build/dev/virtual-tests/starter/virtual_starter --import-s16 \
  "$d/A-1798463091-before.pcm" 29435884 29400000 29510000 1798463078.243850 0 300 2700
```

These samples illustrate conditions on the two downlink bands. Neither
establishes reception of a particular spacecraft signal. The longer IF
captures change dial and should not be labeled as fixed-frequency clips.
Use generated callers for FT4 practice where matching recordings are absent.

After checking the CSV with `sed '/^$/q' build/dev/virtual-tests/starter/datapump.dpvtr`,
install the file beside the GUI. Preserve any existing operator library.

```sh
mv -n build/dev/virtual-tests/starter/datapump.dpvtr build/dev/datapump.dpvtr
```

## Provenance and distribution

The HF samples contain real historical received FT8 traffic. The manifests
record frequency, capture time, format, sample count and hashes. Their UTC
values include capture/system latency and remain approximate. Historical
recordings do not respond to a later operator.

The presence of research recordings or regression fixtures in this checkout
does not establish permission to redistribute them. These commands prepare a
local engineering library. Obtain confirmation for manual-release rights
before distributing the recordings. The captures represent a small number of
sites and antenna setups. They do not provide calibrated quiet-site and
urban-noise baselines. Keep source, rights status, PCM hashes, RF reference,
capture timing uncertainty, gaps and site limitations in release notes. Keep
recorded activity, measured noise and generated practice clearly identified.

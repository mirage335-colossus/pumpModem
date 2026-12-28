# Measurements

27 December 2026 · Opus 5.6 · new measurements on archived recordings and with
the native CPU receiver. No modem source was changed and no radio was used

| File | What it is |
|---|---|
| [line_census.cpp](line_census.cpp), [run_census.sh](run_census.sh), [output](line_census.out.tsv) | Strongest lines in 25 recordings, in the audio frame and at fixed radio frequency |
| [line_profile.cpp](line_profile.cpp), [run_profiles.sh](run_profiles.sh), [output](line_profile.out.txt) | Shape, strength and phase memory of four lines |
| [background_shape.cpp](background_shape.cpp), [output](background_shape.out.tsv) | How far each background is from Gaussian noise |
| [decoder_threshold.cpp](decoder_threshold.cpp), [build_harness.sh](build_harness.sh), [output](decoder_threshold.out.tsv) | Least signal the native receiver needs, by background and conditioning |
| [live JO-97 replay](live_jo97.out.txt) | The received JO-97 message through the same harness, with controls |
| [capture_io.hpp](capture_io.hpp) | Shared readers for the recordings |

The recordings are in
[Astra-6.3/measurements](../../../satellite/Astra-6.3/measurements/). They are not
copied here.

## Running the receiver harness

It needs an existing `build/dev`. It reads that directory and writes only to the
directory you name.

```bash
mkdir -p /tmp/harness && sh _ref/interference_distortion-matrixModem/Opus-5.6/measurements/build_harness.sh /tmp/harness
```

```bash
/tmp/harness/decoder_threshold NM 16 4
```

Arguments are the background, trials and threads. Backgrounds: `white`, `NM`,
`FW`, `WV`, `level`, `shape`, `pulses`. A fourth argument `candidates` selects
the one-window case and the two gates written here. `live` and `live-checks`
replay the received JO-97 message.

## Method of the threshold test

1. Correct the recording for Doppler with the archived orbit and dial record, and
   reduce it to 8 kHz.
2. Set its median noise density to one. All C/N0 values refer to that median.
3. Add one ten-bit word with random payload and an offset within ±150 Hz, at evenly
   spaced places in the recording. Its start is 0.3 s into a search shortened to
   0.6 s.
4. Apply the filter, then the unmodified receiver with its own cutoffs.
5. Find the least C/N0 that decodes, by bisection in 0.75 dB steps.

The record filters are re-created from their descriptions. The RS-44 and TO-108
ones follow them closely. The JO-97 one is an approximation: it has no synthesis
window or per-frame normalisation, and its band edge has a different taper.

The live replay uses the field study's centring (−1,711 and +43 Hz) and epoch, and
the seven-profile cutoff allowance. Its cutoffs then equal the logged ones.

Each condition uses the same words and noise stretches where the trial count is
the same. Sixteen trials were used for the first set, twelve for the rest.

## Limits

- The filters taken from the field records were developed on some of these
  recordings, so their results are not independent.
- The word is added after the remote radio. Gain control, overload and codec
  effects on it are not represented.
- No fading, and no drift on the added word.
- Bisection assumes that a stronger signal also decodes. That was not checked.
- The source tree was commit `5d4f09ea`; the libraries were those already in
  `build/dev`. The program that made the live recording's original replays was a
  different binary.

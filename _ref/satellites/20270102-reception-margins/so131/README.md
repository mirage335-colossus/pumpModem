# SO-131 measured loss and a failed reception

The [January 2 Arkansas recording](../../SO-131/20270102-0404/README.md)
decoded and physically closed after **13.617 dB** of measured SNR loss
in the frozen 62.5 Hz apertures. **17.375 dB** of loss gave no DATA.
These two observations bound the transition seen at the tested points
on this recording and one shared noise realization. There is no
assumption of monotonicity or estimate of a success probability.

| Full Auto trial | Added RMS | Loss, dB | SNR, dB | Last 32 SNR, dB | DATA score / cutoff | Physical result |
| --- | ---: | ---: | ---: | ---: | --- | --- |
| [Original](../../SO-131/20270102-0404/results/AR-raw.log) | 0 | 0 | 14.285 | 3.812 | 13.145 / 9.083 | Complete |
| [n56](results/n56.log) | 0.56 | 5.993 | 8.291 | 0.143 | 12.837 / 9.083 | Complete |
| [n97](results/n97.log) | 0.97 | 9.934 | 4.350 | −3.115 | 12.058 / 9.083 | Complete |
| [n155](results/n155.log) | 1.55 | 13.617 | 0.668 | −6.313 | 11.532 / 9.083 | Complete |
| [n250](results/n250.log) | 2.50 | 17.375 | −3.090 | −9.579 | No DATA | Miss |

All new tests used the native receiver with both public Auto calendars,
20.48 and 6.144 seconds, two workers and no mixer, date or additional
harness noise. The earlier 2.933 dB stress diagnostic used a single
calendar. Here each success required exactly one DATA on calendar 0,
ordinal 878351049, payload 1004, matching the [station
record](../../SO-131/20270102-0404/station/README.md). Four quiet receipts
preceded the fifth quiet slot with physical closure at ordinal 878351099.
There were zero gaps, missing prefixes or suffixes, pass-end substitutions,
partial or pending episodes. The receiver delivered 1,479,940 IQ samples
per trial. This was a native saved-pass and GUI message-history check.
No new desktop or RF session was run.

The [output-only branch reporter](../../SO-131/20270102-0404/branch/README.md)
recorded jumps and tracks both false on every successful DATA receipt.
At 13.617 dB the scout first reported no support at its −500 Hz prior,
then support at −1465.82 and −1281.25 Hz. At 17.375 dB the only reported
scout offset was the unsupported prior. The detector maximum across
the excerpt was 5.910 against 9.083, with no receipt. The expected-word
assertion failed after a full native SUMMARY and returned 1. Scout
support is an acquisition diagnostic. The original transmission and its
positive reception are established separately. This comparison cannot
isolate the cause of the miss or infer an uplink or downlink path loss.

## Measured perturbation

The [source analysis](../../SO-131/20270102-0404/analysis/README.md) found
a primary alignment disagreement. The paired measurement uses its
previously frozen −125 ms historical timing and −1312.5 Hz first-96
frequency estimate solely to measure power. Neither value steers replay.
Each [paired](results/n155.paired) check uses the identical 384 Hann
windows, 96 in the final 32 positions, and four adjacent noise apertures.
It compares the pooled clean and stressed excess-to-background power
ratios. The [table](summary.tsv) also gives the separate 187.5 Hz
results. Each paired file retains ±12.5 Hz sensitivity checks.
The 62.5 Hz result describes the measured apertures. Changes in
background, filtering, AGC or fading can yield other margins.

The archived native generator draws the same MT19937 seed 44909 sequence
for each of 8,879,999 frames, beginning at source frame 4,890,284.
It applies (source + sigma × draw) / 32 throughout the recording,
including quiet slots. For sigma above 1 the private [build
wrapper](loud.sh) changes only the permitted input range to at most 4
and requires exactly 1/32 gain. All peak magnitudes are below 0.424.
The unchanged paired checker reconstructs every original ADPCM sample
and every perturbed float, verifies identical metadata, checks baseline
bin powers and rejects clipping. No fitted or simulated satellite
channel entered the receiver. Applying white noise to recorded output
cannot reproduce fading or losses before the recorder.

## Reproduction

Run from repository root with matching development libraries, a C++20
compiler and FFTW single precision. The [script](reproduce.sh) uses
private copies of the retained native utilities, validates the source
and binary identities, regenerates the default archive input, and
runs the four points sequentially in their actual order. Supply
`SO131_RAW` to reuse an existing 185-second AR-raw fixture. Its three
digests must match the archived clean trial. The [checker](summarize.py)
verifies the observed successes, physical closure and recorded miss.

```bash
set -euo pipefail
archive=_ref/satellites/20270102-reception-margins/so131
scratch=$(mktemp -d local-evidence/so131-sensitivity.XXXXXXXX)
cp "$archive"/*.{sh,py,sha256,tsv} "$scratch/"
bash "$scratch/reproduce.sh"
(cd "$scratch" && sha256sum -c products.sha256)
```

The [input](inputs.sha256) and [product](products.sha256) hashes
bind this native run. A separate scratch rebuild reproduced the
executables, the 1.55 RMS fixture and its complete paired report
byte-for-byte. Explicit expectation failures, all measurement outputs
and the recorded web source must remain available. Generated trial PCM,
private binaries and scratch build trees are reproducible.

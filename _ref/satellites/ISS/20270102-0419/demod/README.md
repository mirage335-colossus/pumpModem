# Three offline alternatives for the ISS FM return

## Scope

These tests use all 4,319,999 frames in the original early Ntx-raw
fixture. That 90 s prefix was already defined before the alternatives
were tried. It came from North Texas receiver session `Ntx2-ISS-1`,
site Ntx, with original dial 437,788,000 Hz. The requested interval
is [1798864300, 1798864390) UTC and the exclusive packet cutoff is
1798864400. The first source frame is 7,677,165. The later 195 s fixture
has a different packet-clock estimate and starts 49 source frames
earlier. Results on the two inputs are separate trials.

The [offline projection](project.cpp) receives a mode, an input
saved-pass directory and an empty destination path. It has no message,
opening time or candidate-dependent parameters. All modes preserve
frame count, public calendars, UTC, uncertainty, qualified pass end
and end marker. They apply no fitted timing or carrier correction, no
squelch and no time selection. Two-calendar manifests were checked
against the production planner and saved-pass reader. To bound work,
the [scoring script](pilot.sh) runs only the scheduled 20.48 s public
calendar through the existing two-worker native replay harness. The
expected ordinal and one-word payload enter the harness solely to
check a receipt after acquisition. These are offline diagnostic tests.
There was no front-end substitution in the operating GUI.

## Alternate inputs

The compact FM profile has a 1,650 Hz Matrix audio center, translated
by −750 Hz to a 900 Hz transmitted center. The raw map gives the
predicted carrier plus 900 Hz. Subtracting 900 Hz gives the center
for a continuous quadratic-phase mixer with the original Doppler slope.

* **FM** uses complex baseband with a symmetric 129-tap Blackman
  low-pass at 4 kHz. This approximates the model's 2.5 kHz peak
  deviation plus the upper end of the compact voice band. The output
  is the argument of each sample times its predecessor's conjugate,
  divided by 2π. At low carrier-to-noise ratio phase slips are likely.
* **Lower sideband** leaves the original PCM byte-for-byte intact.
  The predicted IF reference moves down 1,800 Hz to carrier minus
  900 Hz. Setting the saved `if_lsb` flag requests the native
  conjugation before its ordinary IF scout. The existing search
  interval, slope and prior are unchanged.
* **Quadrature** uses the imaginary part of the same lag product,
  retaining instantaneous signal power weighting. A narrower 1,800 Hz
  low-pass emphasizes the first sidebands at the cost of excluding
  some FM products. Neither receiver estimates the reported residual
  carrier error. This trial changes filtering and discrimination together.

Both discriminators isolate voice with centered 385-tap Blackman
filters around 900 Hz and a 620 Hz half-width. The positive-frequency
component is shifted up 750 Hz and saved as real mono audio at
1,650 Hz. The new tuning has zero offset and slope with IF mode off.
The centered FIRs use implicit zeros beyond the record, introduce no
added tail and would need buffering on a live stream. The lag product
spans two samples. Phase and time use double precision while filter
samples, mixer outputs and lag products use float. Source-side loss
outside the web receiver's USB band remains present.

## Reproduce

Use the [replay recipe](../replay/README.md) and the
[harness recipe](../harness/harness.md) to rebuild the tools in a
scratch study directory. Set `ISS_STUDY` to that directory and
`ISS_GEOMETRY` to the preserved geometry folder. Supply the matching
archived .adpcm and adjacent .tsv under `central`. From repository root
with a fresh output directory run the following commands.

```bash
set -euo pipefail
d="$ISS_STUDY/demod"
export ISS_WORK="$ISS_STUDY/early"
bash "$ISS_STUDY/replay/prepare.sh" Ntx "$ISS_STUDY/central/Ntx2-ISS-1.adpcm" \
     1798864300 1798864390 1798864400 raw
nice -n 17 bash "$d/build.sh"
for mode in fm lower cross; do
    status=0
    bash "$d/pilot.sh" "$mode" || status=$?
    grep '^SUMMARY' "$d/$mode.log"
    echo "$mode exit=$status"
done
```

Use a copy containing the scripts and source without old logs or
output directories. The [input](inputs.sha256) and
[build](products.sha256) hashes identify the local run. Rebuilding
with a different toolchain can change executable hashes. Each log
records the source and output file digests. A failed expectation after
a native SUMMARY is a missed reception. A setup failure cannot stand
in for this result. Derived PCM and executables are reproducible and
can be discarded once this comparison is verified.

## Results

| Complete early fixture | Detector maximum | DATA | Gaps |
| --- | ---: | ---: | ---: |
| Original upper sideband, same early input | 6.404 | 0 | 0 |
| [FM](fm.log) | 5.138 | 0 | 0 |
| [Lower sideband](lower.log) | 5.884 | 0 | 0 |
| [Quadrature](cross.log) | 5.192 | 0 | 0 |

Every result fell below the unchanged 9.015 cutoff. The maxima span
the entire excerpt. They cannot identify a particular tone sequence
or measure link SNR. The three alternative pilots each returned a
normal SUMMARY and exit 1 for failure to recover the expected word.
Each consumed 719,784 IQ samples and scored through 719,683. No
alternative qualified for a full dual-calendar GUI follow-up. These
three misses do not establish why a weak late return was insufficient.

The initial predicted carrier is about 20.446 kHz in the web USB
recording. The +4 kHz FM shoulder therefore extends past the 23 kHz
recorded passband and briefly beyond Nyquist. Both shoulders of the
4 kHz model fit the source during the scheduled reservation. Front-end
roll-off, absolute packet latency and loss before recording remain
unmeasured.

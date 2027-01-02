# Replaying the AO-73 sensitivity checks

Run from the matching Data Pump repository root. Work in a writable private copy of the study’s trials directory with a fresh output directory. Rebuild the native [capture harness](harness/harness.md) from the same application libraries. Use the archived web recordings, matching packet maps, site geometry, public session and per-site slices to recreate the source fixtures. The paired noise check also requires the independent signal analysis. The native scorer does not read that analysis.

```sh
r=_ref/satellites/AO-73/20270102-1043
t=local-evidence/ao73-20270102/reproduced/trials
f=local-evidence/ao73-20270102/reproduced/fixture
s="$r/strength"
w="$t"
mkdir -p "$t"/{receipts,results,work,harness} "$f/tools"
sha256sum -c "$r/trials/inputs.sha256"
cp "$r/trials/"{*.sh,*.patch,read_trials.py} "$t/"
cp "$r/trials/harness/"{*.sh,*.patch} "$t/harness/"
cp "$r/fixture/tools/"{*.cpp,*.hpp,*.sh,builder.patch,session.txt} "$f/tools/"
cp "$r/fixture/slices.tsv" "$f/"
export AO73_SCORE_WORK="$w" AO73_WORK="$f/live" TMPDIR="$w/work"
bash "$f/tools/restore.sh" "$r/web" "$f/web"
bash "$f/tools/build.sh"
bash "$f/tools/check_plan.sh" | cmp - "$f/tools/session.txt"
bash "$f/tools/geometry.sh" "$r/orbit" FW DAL MB LV
bash "$t/harness/build.sh"
bash "$f/tools/prepare.sh" FW "$f/web/texas/AO73FW-1.s16" 1798887015 1798887571 1798887576 raw > "$t/receipts/FW-raw.log"
raw="$f/live/trials/FW-raw"
bash "$t/score.sh" FW-raw "$raw" word 878362836 1004
bash "$t/score.sh" FW-raw-UTC60 "$raw" none 878362836 1004 60
```

The control shifts UTC, tuning expiry and pass boundary together. Run the same command with `AO73_ALL=1` and a distinct trial label to exercise every public calendar. Each result records the capture, manifest and packet map digests, flags, diagnostic information and process exit. A nonzero exit for an expected word is a failed check. Inspect its log. It may represent a genuine miss or a setup error. For a logged summary, check the DATA ordinal, payload, score against its own cutoff and GUI completion fields separately. The early clip ends during the remaining pass, so EOF must never be interpreted as a complete reception.

## Additional noise

The common source is one received mono 48 kHz fixture. Given a valid known-waveform diagnostic prefix, run the archived paired measurement on the raw file, then add a seeded Gaussian stream before any receiver conversion. Each sample in the new file is `(original + noise) × 0.125` for common headroom. An out-of-range sample, mismatched metadata, inconsistent independent window powers or a failed sample-by-sample reconstruction causes rejection. Repeated levels share the same seed, hence are correlated. The receive session still has zero artificial clock and frequency corrections.

```sh
bash "$t/noise_trial.sh" "$raw" "$s/FW-drift" 0.1
bash "$t/score.sh" FW-raw-n0.1 "$w/noise/FW-raw-n0.1" word 878362836 1004
```

The 0.1 in that example is a design target, in dB. The native JO-97 paired estimator supplies the amplitude of 48 kHz white noise giving the observed mean flank power in a 20 Hz bandwidth. Multiplying by the square root of `10^(target/10) − 1` sets the injected RMS. This is only an initial estimate. Use the actual change in pooled aperture SNR measured on both input files at 20 and 48 Hz. A second diagnostic is the increase in pooled flank power after reversing the common gain. Nonpositive signed excess leaves the SNR undefined.

The full raw design points are 0.1, 0.25 and 1 dB. The early raw points are 1 and 3 dB. For the 1 dB early −2 kHz comparison, first recreate the early projected fixture. Use the same command with the projected folder in place of the first raw folder, followed after the level by the matching early raw folder and `-2000`. Each call creates a new folder. Isolate early and final trials in separate output directories.

The matching gain control uses exactly zero additive RMS. Its wrapper only relaxes the native generator’s positive RMS check to allow zero in scratch. The paired verifier independently reconstructs all output samples and reports the undefined noise correlation as `nan`. Both power changes must be zero.

```sh
bash "$t/gain_control.sh" "$raw" "$s/FW-drift"
bash "$t/score.sh" FW-raw-gain "$w/noise/FW-raw-gain" word 878362836 1004
```

The standard JO-97 reader requires a qualified constant holdout. For an AO-73 series ending in `-drift`, the supplemental [reader](paired-drift.sh) uses the independently generated opposite-parity trajectory on every eligible visit, without filtering on measured power. Each window must be assigned the fit from the other parity. The 12,000-frame Hann aperture, interpolated power bin sums, flanks, matching source frame checks, 0.001 dB consistency check and deterministic noise reconstruction are shared with the archived JO-97 experiment. No late-time holdout is claimed for the full-duration cross-fit. The flanks can include interference and filter effects. Neither these SNRs nor detector scores calibrate the RF path.

## Tracking IF

The replay builder applies a time-varying radio dial and the previously measured receiver response to the original web audio. Its source reference is the predicted downlink plus AO-73’s public acquisition placement. A trial shift is an *additional* displacement of the original recorded signal relative to that plan. The receiver receives the normal, uncorrected predicted plan. In the scoring command the mixer argument always stays at zero. This is a conditional IF projection, with the original receiver noise, filtering and missing bandwidth already present. It does not test physical 145 MHz reception by the transmitting radio. An isolated success cannot establish a continuous frequency range.


Reproduce an offset fixture with the same slicing, predicted Doppler and public center. Replace the final `raw` argument in the fixture command by the additional shift in Hz, for instance `5000`. Use the resulting `FW-5000` folder with the same scorer. Negative shifts produce names such as `FW--2000`. Receiver metadata and the added displacement are independent. For other sites, use the [fixture table](../fixture/slices.tsv) and the matching file under [web](../web/). The retrospective paired check for any projected fixture is

```sh
AO73_IF_WORK="$t/work" bash "$t/paired-drift.sh" "$f/live/trials/FW-5000" "$raw" "$s/FW-drift" 5000
```

For the measured nominal response and matched flat control, keep the fixture builder’s default web and geometry directories from above. The active filter is the only changed input to the projection. The original web receiver’s filtering and processing remain on both sides.

```sh
bash "$f/tools/run.sh" FW 0
bash "$f/tools/flat.sh"
bash "$t/score.sh" FW-0 "$f/live/trials/FW-0" word 878362836 1004
bash "$t/score.sh" FW-flat "$f/live/trials/FW-flat" word 878362836 1004
```

The prepass control uses UTC seconds 1798886920 to 1798886950, exclusive packet cutoff 1798886960. The early capture uses 1798887015 to 1798887380, cutoff 1798887386. Build each in a fresh workspace with the Fort Worth source. Both use the identical unmodified nominal prediction and no synthesized silence. The `none` expectation applies to the prepass and clock-displaced controls. The main run uses `word 878362836 1004` as post-reception checks only, even on candidate signals that fail.

The early and final cuts differ by 120 frames at the first source sample. The 2.5 ms change comes from using the same first-percentile timing estimator over different packet prefixes. These pairs are not a controlled experiment in extending the tail alone.

For a read-only check on the archived logs, run from the repository root

```sh
python3 "$r/trials/read_trials.py" "$r/trials" | cmp - "$r/trials/trials.tsv"
```

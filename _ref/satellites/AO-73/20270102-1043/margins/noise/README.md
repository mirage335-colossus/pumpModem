# Extra noise tolerated on the Fort Worth web recording

**The original GUI recovered the word with a measured 0.254 dB penalty in
one selected trial.** This extends the [earlier single-seed experiment](../../trials/README.md).
There is no reproducible reserve of several dB in this recording. Of the
six fresh noise sequences, only three yielded a complete word at a target
loss of 0.25 dB. The other three missed, including one with a measured loss
of just 0.202 dB. There is no hard threshold at either number.

## Results

| Target loss | Measured 20 Hz range | Median 48 Hz loss, fine track | Exact complete | Descriptive 95% interval |
|---:|---:|---:|---:|---:|
| 0.10 dB | 0.070–0.119 dB | 0.100 dB | 4/6 | 30–90% |
| 0.25 dB | 0.202–0.281 dB | 0.253 dB | 3/6 | 19–81% |
| 1.00 dB | 0.901–1.064 dB | 1.020 dB | 0/6 | 0–39% |
| 3.00 dB | 2.814–3.128 dB | 3.065 dB | 0/6 | 0–39% |

The [full table](cases.tsv) links each case name to its [native log](results/)
and [paired measurements](measurements/). The [summary](summary.tsv) gives
two-sided Wilson score intervals per target. Each row reuses the same six
sequences at a different amplitude. All use the same underlying pass, fading,
AGC, filters, loss of samples, clock and background. The intervals describe
repeated added noise conditional on this recording. They cannot measure
reliability across passes or identify the probability of a future contact.
The original seed 44909 was kept separate. There were 17 misses, seven exact
completions and no wrong or partial DATA admissions in the new noisy series.

### Normal desktop check

The [selection rule](plan.md) chose seed 45001 at the highest target with
any success. Its [measured penalties](measurements/s45001d0p25.log) were
0.2542 and 0.2538 dB on the original 20 and 48 Hz tracks, or 0.2804 and
0.2738 dB on the fine tracks. The desktop used the transmitting executable
verified against [its saved hash](desktop/inputs.sha256). It opened the
[original five public calendars](desktop/opened.png) on a private desktop,
with no radio or network access. It displayed [ab3pi](desktop/final.png),
[bits 1111101100 at 878362836](desktop/info.png) and
[completion at the predicted local boundary](desktop/reason.png). Address
878362976 was the next opening. No further full 10-bit interval fit.
This is a deliberately selected transfer check. Count it once within the
original results, never as a seventh trial or a blind estimate of Auto success.
The explicit misses in the [previous desktop series](../../desktop/README.md)
at measured penalties 0.112 and 0.269 dB are still relevant.

## What changed in the test

* [Before scoring](plan.md) the procedure specified the seed family,
  acceptance criterion, stopping rule and desktop selection. Plan SHA-256
  `8c0f32728c1c0fa4eb2291999ce9f6cb29bad07527aea0e45473508683490a07`.
* Restored the full 26,687,999-sample input. The [raw control](results/raw.log)
  reproduced the score 9.52757167816 against cutoff 8.90846252441 and the
  exact complete word. [Scaling alone by 1/8](../../trials/results/FW-raw-gain.log)
  had already reproduced the same score. The [one-minute clock error](../../trials/results/FW-raw-UTC60.log)
  had yielded no DATA.
* [Parameterize the seed](seed-tools.sh) in the existing native C++ generator
  and independent sample checker. For each seed, add white Gaussian noise of
  RMS `0.281128016276 × sqrt(10^(target_dB/10) − 1)` and scale the sum by
  1/8. The constant is the [original 20 Hz noise-density calibration](measurements/baseline.log).
  The paired probe regenerated all samples exactly, found no clipping and
  remeasured both widths at two tracking rates without re-fitting the noise.
  Replay metadata stayed byte-identical. The log header `noise=0` means no
  second injection by the harness. The file itself contains the added noise.
* The [native replay harness](../../trials/harness/harness.md) uses the
  saved-pass loader, native Matrix receiver and message history. All 24 cases
  used the public 80-look, 7-copy, 286.72 s calendar with two CPU workers each
  on a Ryzen 5 PRO 5650U. At most three cases ran together. The receiver saw
  nominal timing and the usual Doppler prior. Expected bits and opening were
  checked on output only. The offline fitted tones never went into acquisition.
  Completion required an intact word and the no-room pass-end receipt.
* A supported scout is a carrier search observation. At 1 dB three trials
  had such an observation and none delivered DATA. At 3 dB all six lacked
  one. Even when the first supported scout was at sample 1,149,400 and
  −3187.5 Hz, seeds 45003 and 45006 at 0.1 dB had opposite outcomes.
  The [selected trial](results/s45001d0p25.log) scored 10.150, higher than
  the raw control despite added noise. The scores are decision statistics,
  with no conversion of score differences into dB. Acquisition and subsequent
  decisions can change discretely. These logs cannot isolate the cause of
  each miss.

## Reproduce

Run from repository root. To validate the retained logs alone, choose a
new scratch output directory and compare both tables.

```sh
set -e
r=_ref/satellites/AO-73/20270102-1043
t=$r/margins/noise
w=local-evidence/ao73-margin/replay
python3 -B "$t/report.py" "$t" "$w/check"
cmp "$w/check/cases.tsv" "$t/cases.tsv"
cmp "$w/check/summary.tsv" "$t/summary.tsv"
```

For fresh scoring, use the [original fixture prerequisites](../../fixture/README.md),
the native test libraries in `build/dev`, Bash, C++20, Ninja, FFTW3f and
about 3 GB free in the scratch area. The recorded compiler was GCC 14.2.0
with libstdc++ on x86-64 Linux. Gaussian conversion can differ between
standard libraries, so compare input digests before comparing results.

```sh
bash "$t/prepare.sh" "$w"
bash "$t/seed-tools.sh" "$w"
bash "$t/run.sh" "$w"
selected=$(python3 -B "$t/report.py" "$w" "$w/summary")
cmp "$w/summary/cases.tsv" "$t/cases.tsv"
cmp "$w/summary/summary.tsv" "$t/summary.tsv"
test "$selected" = s45001d0p25
sha256sum -c "$t/desktop/inputs.sha256"
```

The last check and the following optional desktop step require the exact
locally retained [station binary](../../station/owner.txt). Its build included
uncommitted changes. Another build is a separate comparison. Follow the
[desktop procedure](../../desktop/README.md) on a free private display.
The launcher stays open while the GUI is running.

```sh
mkdir -p "$w/../desktop"
cp "$r/desktop/replay.sh" "$w/../desktop/"
AO73_REPLAY_DISPLAY=:4461 bash "$w/../desktop/replay.sh" \
  "$PWD/$w/noise/$selected/capture.tsv" "$selected"
```

The retained input paths are relative to the repository root. The empty
desktop log reflects no console output. UTC receipts are observation times,
not receiver performance measurements. After checking the results, discard
the scratch PCM, generated tools and private desktop. Preserve the original
recording, controls, seed plan, case logs, reproducible scripts and receipts.

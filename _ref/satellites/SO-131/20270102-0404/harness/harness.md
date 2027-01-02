# SO-131 / UNNE-1B replay checks

The [patch](test_matrix_capture_replay_so131.patch) adapts
`tests/test_matrix_capture_replay.cpp` in a private directory. It links
the existing production libraries. The GUI’s `saved_public_pass()` reads
the public recording and reconstructs the ordinary UTC receiver geometry,
including SO-131 jump recovery. The native `matrix::listen()` runs with the
public Amateur key. Its receipts and gap transitions feed the GUI’s
`MessageHistory`. Physical audio entry points throw on attempted use.

## Reproduction

Keep the [build script](build.sh), [check script](check.sh) and patch in
a writable private directory. Run from the repository root with matching
source and `build/dev` libraries. Change `h` to the location of that
directory if needed. The build writes the generated source, temporary
compiler files and executable there.

```sh
h=local-evidence/so131-20270102/harness
nice -n 19 bash "$h/build.sh"
bash "$h/check.sh" "$fixture" 0 0 0 word "$ordinal" "$payload"
SO131_ALL=1 bash "$h/check.sh" "$fixture" 0 0 0 word "$ordinal" "$payload"
SO131_ALL=1 bash "$h/check.sh" "$fixture" 0 60 0 none "$ordinal" "$payload"
```

`fixture` must contain `capture.f32le`, `capture.tsv` and `session.txt`.
Obtain `ordinal` and `payload` independently from the confirmed station
record. Following the fixture, supply first-mixer displacement in Hz,
capture UTC displacement in seconds, added Gaussian RMS in mono input
units, expected result, ordinal and ten-bit value. The controls default
to the unmodified recording when all three numbers are zero. A UTC
shift moves capture time, tuning expiry and predicted pass boundary
together. Added noise uses the paired MT19937 seed 44909 from prior
studies. A mixer offset alone does not reproduce analog filter loss.
Check the original SDR passband, alias limits and model projection for
each RF displacement.

The default diagnostic isolates the scheduled 20.48 s narrow direct-FSK
profile with 10 looks, 4 copies and blind limit 2. The carrier is
145925000 Hz, with 145923350 Hz RF shift and 1650 Hz audio. The production
Auto bank includes the 6.144 s calendar with 2 looks, 6 copies and blind
limit 5. Both use FEC 0. Set `SO131_ALL=1` to retain every recorded
calendar in the GUI order. The older `JO97_ALL=1` also works. Both modes
use two CPU workers, default workspace and enabled detector and tone
histories. The isolated diagnostic does less work than Auto. A desktop
run is needed to check actual GUI presentation and its chosen backend.

## Interpretation

- The result checker compares only emitted DATA receipts with the
  expected ordinal, value and threshold. No expected values enter
  acquisition. `word` requires one exact DATA decision. `none` requires
  zero DATA. Check the diagnostic text to distinguish setup failures.
- Receipt codes are 0 DATA, 1 quiet, 2 uncertain, 3 closed. The summary
  reports closure receipts under `complete` and separately counts their
  `pass_end` and `no_room` flags. `gui_complete` counts GUI-accepted
  closures, including the `gui_pass_end_complete` subset. GUI completion
  codes are 0 none, 1 received, 2 incomplete, 3 possible partial at pass
  end and 4 complete at pass end. `gui_partial` counts incomplete or
  possibly partial closures. `gui_pending` identifies a valid episode
  still awaiting completion.
- `interrupted` records whether there was an interrupted search. The
  final such search reports its candidate count, score, cutoff, missing
  suffix and admission. `interrupted_data` counts DATA receipts with a
  missing suffix. No synthetic audio or quiet tail is added at EOF.
  A scout lock or a detector score alone cannot establish delivery or
  calibrated SNR.

## Pre-pass smoke

The 10 s AR segment starting at Unix UTC 1798862805 passed the single
calendar and Auto checks on the original projection, and Auto on the
12 kHz tracked projection. Every run returned zero DATA, zero input
gaps and zero closures. The scout remained unsupported at the −500 Hz
prior. The early original projection centered the expected return at
22.09 kHz. At that time, a +3 kHz offset would exceed the 24 kHz
Nyquist limit. These tests establish plumbing and the absence of
spurious EOF completion, without measuring live sensitivity or frequency
tolerance.

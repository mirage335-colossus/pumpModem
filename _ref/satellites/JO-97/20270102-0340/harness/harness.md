# JO-97 recorded-pass checks

The [patch](test_matrix_capture_replay_jo97.patch) adapts
`tests/test_matrix_capture_replay.cpp` in a private directory. The GUI's
`saved_public_pass()` reads and validates the recorded public manifest, PCM and
capture metadata. The normal native `matrix::listen()` consumes the capture
using the public Amateur key. Each native receipt and input-gap transition
goes to the GUI's `MessageHistory`. The test audio stubs reject access to a
physical radio. There is no GUI interaction, transmission or CAT activity.

## Rebuild

From the repository root, put the patch, [build script](build.sh) and
[check script](check.sh) together in a writable private directory. Use the
matching source tree, existing `build/dev` static libraries, third-party
headers and library cache. The build script applies the patch to a new copy
and links the test without writing to shared build outputs. Set `h` below to
that directory. Keep the executable and generated C++ file in temporary
storage.

```sh
h=local-evidence/jo97-20270102/harness
bash "$h/build.sh"
"$h/test_matrix_capture_replay_jo97"
```

The no-argument command runs the original transport, clock loss,
interruption, invalid-input and held-carrier checks. For the live study,
set `fixture` to a directory containing `session.txt`, `capture.tsv` and
`capture.f32le`. Supply the independent expected UTC ordinal and ten-bit
value in `ordinal` and `payload`.

```sh
bash "$h/check.sh" "$fixture" 0 0 0 word "$ordinal" "$payload"
JO97_ALL=1 bash "$h/check.sh" "$fixture" 0 0 0 word "$ordinal" "$payload"
bash "$h/check.sh" "$fixture" 0 60 0 none "$ordinal" "$payload"
```

The default trial isolates the publicly scheduled 80-look, 245.76 s
calendar. This diagnostic reduces the amount of search work and cannot
on its own establish success with Auto. `JO97_ALL=1` preserves every
recorded calendar in manifest order. The production JO-97 planner returned
80, 40, 20, 10, 2 and 1 looks, with blind limits 7, 8, 7, 7, 6 and 5.
The earlier provisional RS-44 calendar set was discarded when the production
planner comparison exposed the difference. Both modes use two CPU workers,
the default workspace policy, and enabled detector and tone histories.
The separate desktop test is needed for claims about the graphical interface,
its selected processing backend and end-to-end presentation.

## Read the evidence

- Arguments after the fixture are additive first-mixer shift in Hz, UTC
  displacement in seconds, additive Gaussian RMS in unscaled mono sample
  units, expected result, expected ordinal and expected payload. Zeroes
  preserve the original recording. The mixer control changes the tuning
  offset in software. It does not reproduce analog filter loss. Use a
  separately projected fixture for a modeled RF displacement and leave the
  mixer at zero. UTC displacement moves the input clock, segment expiry and
  predicted pass boundary together. Added noise uses the same
  `std::mt19937(44909)` stream as the prior paired controls, before any
  WideIF conversion. No missing audio or quiet tail is synthesized.
- Expected values are checked against already emitted receipts. They never
  enter the search, tuning, clock, calendar or receiver profile. `word`
  requires exactly one DATA decision with matching address, payload and
  score at or above threshold. `none` rejects any DATA. A nonzero exit
  may also identify a setup error, so retain the diagnostic text.
- Native receipt codes are 0 DATA, 1 quiet, 2 uncertain and 3 closed.
  `complete` counts native closures. `pass_end` and `no_room` retain the
  physical boundary flags. `gui_complete` counts the GUI's accepted
  closures, including `gui_pass_end_complete`. `gui_partial` counts
  incomplete or pass-ended possible partial closures. `gui_pending`
  records whether a valid episode still awaits closure. GUI completion
  codes are 0 none, 1 received, 2 incomplete, 3 possible partial at pass
  end and 4 complete at pass end. An interrupted DATA suffix can invalidate
  the pending episode without a closure. Check `interrupted_data` too.
- `interrupted` indicates that the native receiver reported an interrupted
  search at least once. The final such diagnostic shows the candidates,
  calendar, missing samples, score, threshold and admission status.
  A rejected candidate establishes neither a DATA word nor delivery.
  The scout's offset and support are separate from DATA admission.
  A score is a detector statistic. It is not calibrated RF power or dB SNR.

## Pre-pass checks

On the 30 s FW projection beginning at Unix UTC 1798861360, the corrected
six-calendar replay and the isolated 80-look replay both returned zero
input gaps, zero DATA, zero closure receipts and zero GUI completions.
The all-calendar run reported a rejected interrupted candidate on calendar
5, score 4.99548 against 9.58379. This checks the input plumbing and the
absence of an EOF-induced completion. It cannot establish sensitivity or
delivery. Independent results for the actual transmission must come from
the pass recordings.

# ISS FM native replay checks

The [patch](test_matrix_capture_replay_iss.patch) adapts the repository's
`tests/test_matrix_capture_replay.cpp` in a private directory. The diagnostic
links existing native libraries. The GUI's `saved_public_pass()` reads the
public recording and reconstructs UTC search geometry. Before receiving,
the diagnostic checks the compact FM calendars against
`pass_receive_plans()` for ISS FM, NORAD 25544, 145.990 MHz up and
437.800 MHz down. Both use FEC 0 and blind limit 5.

| Calendar | Duration | Copies | Looks | Selected by |
| --- | ---: | ---: | ---: | --- |
| 0 | 20.48 s | 20 | 2 | Scheduled profile and Auto |
| 1 | 5.12 s | 5 | 1 | Auto |

The profile RF shift is 145,988,350 Hz with a 1,650 Hz audio center.
The compact FM exciter shifts the transmitted tones by −750 Hz.
The upper sideband on the downlink is centered 900 Hz above the Doppler
corrected FM carrier. The IF scout in `src/matrix/audio.cpp` uses general
tracking for ISS. The diagnostic keeps the original steering interval
and Doppler slope from every tuning record.

## Reproduction

Run from the repository root. Set `h` to a writable copy of this directory
containing [build.sh](build.sh), [check.sh](check.sh) and the patch. The
build writes only private generated source, compiler scratch and an
executable in that directory. Use the matching `build/dev` libraries.
[Input hashes](inputs.sha256) record the base source and principal
libraries. [Product hashes](products.sha256) record the scripts, patch,
generated source and locally linked executable. A replacement toolchain
or build can change the executable digest.

```sh
h=local-evidence/iss-20270102/harness
sha256sum -c "$h/inputs.sha256"
nice -n 19 bash "$h/build.sh"
(cd "$h" && sha256sum -c products.sha256)
bash "$h/check.sh" "$fixture" 0 0 0 word "$ordinal" 1004
ISS_ALL=1 bash "$h/check.sh" "$fixture" 0 0 0 word "$ordinal" 1004
ISS_ALL=1 bash "$h/check.sh" "$fixture" 0 60 0 none "$ordinal" 1004
```

Supply the fixture directory containing `session.txt`, `capture.f32le` and
`capture.tsv`. Determine the transmitted UTC ordinal independently from
station evidence. The ten-bit value 1004 represents `ab3pi`. The three
numbers before `word` or `none` are mixer displacement in Hz, UTC
displacement in seconds and added Gaussian RMS in mono input units.
A UTC displacement moves capture times, tuning expiration and pass
boundary together. The paired MT19937 seed is 44909. Mixer displacement
alone omits any change in analog filter response. To test RF error
through the modeled tracking radio, generate a separate shifted
projection and leave the diagnostic mixer displacement at zero.
Check the actual SDR filter and Nyquist limits for each experiment.

## Reading a result

The native `matrix::listen()` consumes a recorded stream under the
public Amateur key. The fixed two-worker CPU run retains detector and
tone histories and uses the default workspace calculation. Physical
audio access fails closed. `ISS_ALL=1` preserves both calendars in GUI
order. This exercises the native receiver and GUI message history.
Desktop event handling and hardware acquisition need separate evidence.

- `word` checks for exactly one DATA receipt with the expected address,
  payload and score at or above its cutoff. `none` requires zero DATA.
  Expected values never steer acquisition. A setup error also exits
  nonzero, so inspect the diagnostic and the presence of `SUMMARY`.
- The diagnostic forwards input gaps and receipts to the GUI's
  `MessageHistory`. Receipt codes 0, 1, 2 and 3 mean DATA, quiet,
  uncertain and closed. `complete` counts closure receipts. `pass_end`
  and `no_room` count their respective flags.
- A DATA match alone leaves GUI completion unproven. For delivery of
  `ab3pi`, check calendar 0, `gui_complete=1`, `gui_ab3pi=1`, no pending
  or partial episode, and any gaps or interruptions. The text check
  compares the exported selected row after completion. GUI codes 0
  through 4 mean none, received, incomplete, possibly partial at pass
  end and complete at pass end. `gui_pass_end_complete` counts the last
  case. No artificial quiet tail is appended.
- `interrupted` records whether a cut-short search occurred. The final
  such search reports candidates, score, cutoff, missing suffix and
  admission. `interrupted_data` counts DATA with a missing suffix.
  Scout support and detector scores do not measure calibrated SNR.

## Prepass controls

The Ntx excerpt from Unix UTC 1798863790 through 1798863800 used
packets arriving before 1798863810. The source was
`central/Ntx-ISS-1.adpcm` with its adjacent packet table. Rebuild both
variants with the converter's `prepare.sh` using the same source and
geometry. Set `ISS_WORK` to a fresh writable location. The original
[fixture hashes](smoke-fixture.sha256) use local working paths.

```sh
i=local-evidence/iss-20270102
export ISS_WORK="$i/replay/check"
for variant in raw 0
do
    bash "$i/replay/prepare.sh" Ntx "$i/central/Ntx-ISS-1.adpcm" \
        1798863790 1798863800 1798863810 "$variant"
done
sha256sum -c "$h/smoke-fixture.sha256"
bash "$h/check.sh" "$ISS_WORK/trials/Ntx-raw" 0 0 0 none 0 0
ISS_ALL=1 bash "$h/check.sh" "$ISS_WORK/trials/Ntx-raw" 0 0 0 none 0 0
ISS_ALL=1 bash "$h/check.sh" "$ISS_WORK/trials/Ntx-0" 0 0 0 none 0 0
```

The [scheduled profile](smoke-2048.log), [Auto](smoke-auto.log) and
[Auto with the modeled tracked IF](smoke-tracked-auto.log) each returned
zero DATA, zero gaps, zero closures and 79,784 IQ samples. All scouts
remained unsupported at the 0 Hz prior. The raw predicted center ran
from 22,627 to 22,643 Hz, too close to the SDR's upper edge to qualify
the entire ±2,500 Hz search. The modeled center stayed within 0.5 Hz of
12 kHz. These ten-second controls verify input handling and rejection of
an empty episode. They cannot establish sensitivity, frequency-error
tolerance or reception of a full 20.48-second transmission.

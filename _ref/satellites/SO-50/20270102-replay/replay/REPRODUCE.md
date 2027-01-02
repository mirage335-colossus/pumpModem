# Reconstruct the six original SO-50 saved passes

Use the repository root. The source and historical field archive baseline is
`5eda9886`. The January study files were added subsequently. Retain a copy of
this `replay` directory if using a separate checkout of that baseline. The
working tree had concurrent edits, including `src/gui/matrix/controller.cpp`.
[Source identities](sources.sha256) pin the conversion inputs.
[Environment identities](environment.sha256) document the working controller,
linked GUI, satellite and Matrix archives and FFTW on the study host. These
binary identities are evidence for this run, not portable build requirements.
The [receipts](receipts/) record the actual planner and saved-pass checks.

Use the normal Linux development GUI build with its matching static libraries
in `build/dev`, GCC with C++20 (here Debian 14.2.0-19), the local Vulkan
dependency cache and single-precision FFTW 3. Run in a new working directory
under `local-evidence` so the archive stays unchanged.

```bash
set -euo pipefail
A=_ref/satellites/SO-50/20270102-replay/replay
S=$(mktemp -d "$PWD/local-evidence/so50-reconstruct.XXXXXXXX")
D="$S/replay"
cp -R "$A" "$D"
(cd "$D" && sha256sum -c tools.sha256)
sha256sum -c "$D/sources.sha256"
bash "$D/build.sh"
bash "$D/check_plan.sh" | cmp - "$D/session.txt"
export TRIALS="$S/trials"
for name in AR-1807A-raw AR-1807A-0 AR-1807B-raw AR-1629A-raw AR-1629B-raw NY-1629B-raw; do
    bash "$D/prepare.sh" "$name"
done
bash "$D/verify.sh"
```

Each preparation checks the entire source pass's original `recordings/SHA256SUMS`,
then uses only the site's OpenWebRX ADPCM stream, same-stem packet TSV and
site orbit TSV as data inputs. Existing outputs are rejected. The GUI reader
rejects paths containing `..`. An initial validation stopped at that path check.
The wrapper now canonicalizes the parent directory. A fresh conversion reproduced
all three first-case files byte for byte. [Verification](verification.log)
checks all 18 files against [their hashes](fixtures.sha256) and compares every
raw float to the full native ADPCM decode at its source index divided by
32768. All 32,208,000 raw sample comparisons passed, counting overlapping
frames each time. Rebuilding FFTW or changing CPU dispatch can alter the last
bits of the modeled IF. Keep any hash mismatch visible.

## Which observations are represented

All dates are 29 December 2026 UTC. AR is NG5P in Arkansas, NY is W2NDG in
New York. The first sample is the nearest recorded frame to 24 seconds
before the listed public opening. The first three transmissions each carried
one 20.48 s word. The fourth opening was cancelled during partial activation.

| Original pass and opening | Public ordinal | Original dial below prediction | Cases | Clip duration |
|---|---:|---:|---|---:|
| [16:29 A](../../20261229-1629/README.md) 16:33:45.472 | 878204114 | ~2.5 kHz | AR raw | 152 s |
| [16:29 B](../../20261229-1629/README.md) 16:36:35.456 | 878204197 | ~2.5 kHz | AR raw, NY raw | 152 s |
| [18:07 A](../../20261229-1807/README.md) 18:13:46.112 | 878207044 | ~5 kHz | AR raw and tracked `0` | 152 s |
| [18:07 B](../../20261229-1807/README.md) 18:16:15.616 | 878207117 | ~5 kHz | AR raw negative | 63 s |

The two 18:07 A projections use identical source indices. B has a separate
DATA window with 2.496 s of overlap between its lead and A's tail. No B
DATA was keyed. The two 16:29 Arkansas windows are separate. Historical
guided fits put only 8 and 11 of 16 positions in their respective filters.
NY showed a B sequence match without a full historical decode. NY A lacked
a convincing match at 16:29, and its 18:07 recorder started after A.
The local transmitting station could not simultaneously capture the return.

## Public receiver settings and signal mapping

[The build script](build.sh) reuses the unmodified archive readers and
analytic transform from `tests/test_so50_replay.cpp`, stopping before the
audio test doubles. [The exporter](emit.cpp) produces only the GUI's
`capture.f32le` and `capture.tsv`. [The planner check](check_plan.cpp)
uses the production catalog, channel selector and `pass_receive_plans`,
exports [the manifest](session.txt) and compares each reconstructed
`saved_public_pass` profile against its live Auto plan. SO-50 is NORAD
27607, 145.850 MHz up, 436.795 MHz down. The 1650 Hz audio center gives a
145848350 Hz RF shift. All four public FM compact calendars compete with
FEC 0, in order 20.48, 5.12, 147.456 and 12.288 s, blind limits 5, 5, 1, 1.
There is no payload, fitted offset, lag, ordinal, pass-end shortcut or
sample-clock trim in the receiver metadata. The known opening chooses only
the clip, so these tests do not represent continuous pass acquisition.

* The source clock is percentile index floor(N/100) of packet arrival UTC
  minus elapsed decoded frames at 48000 Hz. Each 1009-byte ADPCM block has
  eight header bytes followed by two samples per payload byte. The 0.2 s
  ingress uncertainty matches the native SO-50 test setting. It is an
  estimate. Packet commands do not timestamp the hardware's exact tuning.
* Interpolate the site's original `rx_Hz` predictions. Add 900 Hz for the FM
  upper sideband and apply the public −1000 Hz search shift. The center is
  thus 100 Hz below the predicted carrier. The search is ±6500 Hz about
  that center with +1000 Hz prior and 500 Hz tone half-span. Raw audio is
  unchanged. Subtract the latest packet's commanded USB dial and update
  metadata every 50 ms and on each commanded dial change. In both projections
  `applied_audio_center_hz = 12000 + offset_hz`. Add 100 Hz to that value for
  the predicted carrier in the recorded audio coordinate system.
* The modeled `0` case uses the same analytic positive-spectrum translation
  as the native SO-50 test. Hold the rounded production radio dial for
  200 ms. Integrate the phase of 12000 Hz plus web dial minus held dial
  continuously and take the real part. There is zero added frequency error.
  The search center runs from 11292.15 to 11299.99 Hz. The projection
  preserves the recorded impairment and assumes flat gain. It cannot restore
  filtered tones or qualify a physical IC-7100, filter response, retuning
  transients or station oscillator. The raw and tracked trials are paired
  views of one RF observation.

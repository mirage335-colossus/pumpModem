# What the GUI could receive at Alamogordo

The receiving site was the public KD5OH RTL-2 at Alamogordo. The source
was its [wide USB recording](../web/nm/SONATEdeck-rtl2-01.adpcm), with
[packet arrivals and commanded dial](../web/nm/SONATEdeck-rtl2-01.tsv).
The site already followed Doppler. No second frequency sweep was applied.

The original GUI verified FM-demodulated audio but missed the nominal IF.
The [follow-up study](../receiver/README.md)
uses these same samples to separate tuning, carrier phase, sideband
selection and page ranking. It includes independent Fort Worth reception.
The [later desktop replays](#later-desktop-replays-of-wide-if) verified both
sites directly from recorded IF after the scheduled receiver changed.
The original results below predate those changes. They remain relevant
to narrow or poorly centered inputs and to the unmeasured IC-7100 path.

## Normal application

A separate, unmodified Linux FLTK `build/dev/datapump-gui` ran under Xvfb
with a private home, without physical radio devices or network access.
The binary SHA-256 was
`4d7d2b0f7f47ec068f7b7676a9ba4f1f13fa877dd666188731da47b326c51d71`.
See [build provenance](../../../../../docs/validation.md#sonate-2-rapid-fields-and-reply-forecasts).
Satellite Tunnel used Auto, channel 0 and AMATEUR zeros with a blank draft.
**Source → Simulation → Replay pass…** opened a recording. No simulated
signal was generated. Each replay constructed a fresh receiver. Only
`capture.tsv` and adjacent `capture.f32le` supplied data. There was no
outgoing message, erasure list, site merge, gateway data or stored decision
in the inputs. The [replay implementation](../../../../../src/gui/tunnel/pass_replay.cpp)
defers inbox delivery until it validates the whole index and sample file.

| Input to Auto | Sensitive / Balanced / Rapid strong | Message |
| --- | --- | --- |
| [Original nominal IF, pre-pass clock](gui-if-result.png) | 12 / 1 / 0 | None |
| [Original nominal IF, full-window clock](gui-if-full.png) | 14 / 1 / 0 | None |
| [FM-D, pre-pass clock, signed 16-bit precision](gui-prepass-fm.png) | 28 / 0 / 97 | `ab3pi`, one verified Rapid |
| [FM-D, full-window clock](gui-fm-result.png) | 26 / 0 / 98 | `ab3pi`, one verified Rapid |

**Correction after the IF study.** The first version of the table
transcribed the pre-pass Rapid count as eight. The original screenshot
shows zero. A fresh [native Auto replay of the hashed pre-pass IF pair](auto-prepass-if.txt)
also reports 12 / 1 / 0, no gaps and no delivery. The original recordings
and screenshots are unchanged.

Both [the beginning of the IF result](gui-if-start.png) and the final
counts are retained because the status scrolls. It reports zero index
gaps and nominal IF only. That build projected the 12 kHz IF to USB
inside the GUI. This file lacked the residual Doppler corrections and
alternate views that a tracked IC-7100 may record. The FM-D test
represents a receiver delivering demodulated audio. The FM discriminator
was external to Data Pump. The GUI itself did the scheduled low-rate FSK
detection, ranking, error correction, integrity check and message display.
The [previous result was cleared](gui-cleared.png) before the full-window
FM run. The native Auto replay function independently reproduced the
[FM-D](auto-fm.txt), [pre-pass FM-D](auto-prepass-fm.txt) and
[full-window IF](auto-if.txt) counts. The two paths are different operating
choices. This pass demonstrates successful decoding with suitable FM audio. It cannot prove the RF result for other
hardware, a different antenna, the default tracked IF scan, or a live
OpenWebRX connection.

## During reception

The [1× FM-D check](manual-fm-1x.log) exercised the application's compiled
[Manual monitor session](../../../../../src/gui/tunnel/session.cpp) and
[radio capture queue](../../../../../src/gui/tunnel/radio.cpp) rather than
the file replay command. A temporary native test driver supplied recorded
PCM at the sound-card callback and a replay UTC in the test process.
The system clock was unchanged. No physical audio or serial device was
opened. The test used full-window FM timing, Auto, Manual, SONATE-2, channel
0, 48 kHz mono, 960 samples every 20 ms, with the signed 16-bit scaling below.
It stopped when the last block reached the monitor. It did not issue an EOF
finish or borrow a prior pass.

At 266.56 s of PCM, 267.009 s of elapsed time, a received-message callback
delivered decimal bytes 97, 98, 51, 112, 105. The message timestamp was
11:05:10 UTC, separate from the delivery time. The [separate floating-point trace](NM-stream.txt)
shows the 11:09:38 UTC key (1798801778), 52 strong positions plus ranked
candidates, with neither previous-pass continuation nor a fitted retry.
The continuous FM test ended with 92 strong positions. All 18,432,000 samples
arrived in 384.066 s, with no clipping. Peak submitted minus consumed samples
including the incoming block was 59,520 (1.24 s). The original floating-point
FM replay had 92 strong positions before pass-end refinement and 98 afterward.
The message had already verified during the stream.

The [repeat with the retained driver](monitor-repeat.log) independently
reproduced the same delivery at 266.56 s of audio (266.661 s elapsed).
All 18,432,000 samples reached the monitor in 384.052 s with zero clipping.
The peak submitted minus consumed count was 20,160 samples (0.42 s).

The separate [paced IF check](manual-if-1x.log) failed. It reached 291 s with
zero strong Rapid positions before exceeding the four-second queue while
other replays were running. This observation under concurrent load does
not measure isolated receiver capacity. The complete nominal IF file replay
above ran to the end and also failed to verify.

## Reproduce the inputs

Use a scratch folder outside the archive. From the repository root, compile
the [existing C++ projector](../../20261231-1048/replay/project.cpp) and
run the following commands. The original cursor file has no header.
The projector skips its first line, so the pre-pass subset supplies a header.

```sh
base=_ref/satellites/SONATE-2
nm="$base/20270101-1105/web/nm/SONATEdeck-rtl2-01"
scratch=$(mktemp -d)
c++ -O2 -std=c++20 -I. "$base/20261231-1048/replay/project.cpp" -o "$scratch/project"
awk 'BEGIN {print "arrival_ms bytes hz"} $1>=1798801484000 && $1<1798801514000' "$nm.tsv" > "$scratch/pre.tsv"
"$scratch/project" "$nm.adpcm" "$scratch/pre.tsv" if 1798801514 1798801898 "$scratch/pre.f32" "$scratch/pre.map" 0
"$scratch/project" "$nm.adpcm" "$nm.tsv" if 1798801514 1798801898 "$scratch/full.f32" "$scratch/full.map" 0
```

The [pre-pass fit](prepass-fm.map.tsv) used only the 693 arrivals during
the 30 s before opening. It used a nominal 48 kHz sample count and the
10th percentile of arrival UTC minus cumulative samples divided by 48000.
This gave 1798801092.819916487. Its 12 kHz discriminator output hash was
`00e3a8060dc1f09a44c7981e68d73b65c56824b0a47ce7b2791125a84a635c71`.
The [full-window fit](NM.map.tsv) gave 1798801092.835583448. Neither fit
subtracts an estimated network latency. That does not imply zero physical
latency. The fit choice was explored after the pass. [Callback timing](cursor-timing.tsv)
reports origins relative to 1798801092 in 30 s bins. Callback jitter does
not give the RF sample time or prove a sample discontinuity.

* For **FM-D**, repeat each 12 kHz float four times for the GUI's 48 kHz
  input as in the [native adapter](../../20261231-1048/replay/replay.cpp).
  The primary input preserves the floats. For the pre-pass file and the
  1× sound-card check, use `clamp(round(x * 8192), -32768, 32767) / 32768`
  before supplying float PCM. This is fixed gain with signed 16-bit rounding.
  The display-only FM dial is 145825000. The first UTC is 1798801514.
* For **pre-pass IF**, use the [native ADPCM unpacker](../../../../../tests/matrix_field_capture.hpp)
  without FM conversion. Use signed int16 divided by 32768 and the
  [sample bounds](prepass-if.txt) 20,216,645 inclusive to 38,648,644 exclusive.
  The original sample times are the fitted origin plus sample index divided
  by 48000. The display-only dial is zero for manual IF.
* For both, store contiguous little-endian float32 audio in `capture.f32le`.
  The tab-separated `capture.tsv` header is
  `seq utc dial_hz mode discontinuity sample_offset samples`. Use zero-based
  960-sample blocks, a short final block if needed, original UTC at the start
  of each block (17 significant digits), mode `FM-D` or `IF` and discontinuity
  1 only on the first block. [Input hashes](inputs.sha256) identify each pair.
  Generated conversions stay out of the archive.
* For the second IF check, map the full-window origin to original sample
  indices [20,215,892, 38,647,892). Use 384 one-second rows with sequence
  starting at 1, nominal IF dial 145815200 Hz and the extended index with
  seven trailing dashes for unavailable corrections and alternate views.
  No retune was invented from the web client's control messages. This
  changes the block size as well as the timing. The two IF counts cannot
  isolate the influence of either parameter.

The [test driver](../../../../../tools/sonate_recording_monitor.cpp)
packages both input modes and can replay the Manual monitor at 1×.
It is an offline diagnostic for this fixture on Linux x86-64 with a
GNU-compatible linker and the existing Ninja `build/dev` test tree.
Use the same checkout and the profile built by `./build.sh test tunnel`.
Run this from the repository root in the same shell as the projector
commands. The link uses the existing GUI libraries and discovers the
capture symbol from the radio object. The wrapped clock is process-local.

```sh
python3 - "$scratch/monitor" <<'PY'
import pathlib, shlex, subprocess, sys
root = pathlib.Path.cwd()
build = root / 'build/dev'
obj = 'CMakeFiles/datapump_gui_application.dir/src/gui/tunnel/radio.cpp.o'
symbols = subprocess.check_output(['nm', '-u', obj], cwd=build, text=True)
capture, = [s.split()[-1] for s in symbols.splitlines() if 'audio7captureE' in s]
clock = '_ZNSt6chrono3_V212system_clock3nowEv'
assert clock in symbols
test = 'test_tunnel_sonate_schedule'
command = subprocess.check_output(['ninja', '-t', 'commands', test], cwd=build, text=True)
args = shlex.split(command.splitlines()[-1])
args = [a for a in args[2:args.index('&&', 3)] if not a.startswith('-Wl,--dependency-file=')]
i = args.index(f'CMakeFiles/{test}.dir/tests/{test}.cpp.o')
args[i:i+1] = ['-std=c++20', '-I../../include', '-I../../src', '-DCAPTURE_SYMBOL="'+capture+'"',
               str(root/'tools/sonate_recording_monitor.cpp')]
args[args.index('-o')+1] = str(pathlib.Path(sys.argv[1]).resolve())
args += ['-Wl,--wrap='+capture, '-Wl,--wrap='+clock]
subprocess.run(args, cwd=build, check=True)
PY
"$scratch/monitor" prepare fm "$scratch/full.f32" "$scratch/Alamogordo"
"$scratch/monitor" prepare pre-fm "$scratch/pre.f32" "$scratch/prepass-FM"
"$scratch/monitor" prepare if "$nm.adpcm" "$scratch/Alamogordo-IF"
"$scratch/monitor" prepare pre-if "$nm.adpcm" "$scratch/prepass-IF"
(cd "$scratch" && sha256sum --check -) < "$base/20270101-1105/replay/inputs.sha256"
timeout 410 "$scratch/monitor" fm "$scratch/Alamogordo/capture.f32le"
```

To repeat the paced IF comparison, use
`timeout 410 "$scratch/monitor" pre-if "$scratch/prepass-IF/capture.f32le"`.
A zero exit indicates completion of the sample stream. Look for the
`DELIVERY` callback separately. The original paced runs used an earlier
test driver with the same capture and clock substitution, before the
packaging steps were consolidated. Keep the generated audio only while
using it for GUI replay or checking the original evidence.

## Cross-checks and combining

[All projections](projections.tsv) used the same 384 s window. Map filenames
use NM for Alamogordo, FW for Fort Worth, NTX for Muenster and UT for Hyde
Park. Reassemble the [Fort Worth parts](../web/README.md#integrity) first.
At the previous 180 ms latency assumption Alamogordo fell to two strong
positions. [That combined trial](all-180ms.txt) failed. The [timestamp
perturbations](timing-tests.tsv) shift the same NM FM signal by a fixed
amount, positive for later timestamps. The nominal fit and both ±50 ms
shifts verified. A −100 ms shift did not. No per-field alignment came from
a known message. The [negative controls](controls.txt) moved the sampled
time 1.10 s later relative to the public calendar at NM and FW. Neither
produced a single strong Rapid position or verified page.

The per-site `*-candidates.tsv` tables contain native weak-or-better
decisions from scheduled and 34 ms / 12 ms fit attempts after background
vetoes. Each includes the calendar key, the zero-based protected position,
the pilot and the native metrics. The `*-stream.txt` masks are strong flags,
not ground truth. The last line gives the pass summary. Feed one site's
observations at a time to the production [Evidence::add](../../../../../src/tunnel/sonate_receiver.cpp)
in NM, FW, NTX, UT order. Strong beats weak, then greater merit wins.
Decode only Rapid with the empty AMATEUR keys, channel 0, first strong-only
and separately ranked. The [position audit](position-check.txt) uses those
four input indices from zero, with index 4 the merged result. The
[coordinate table](positions.tsv) uses a dash for no strong observation.
Only the last comparison uses the verified re-encoded page. Counting
all attempts instead of the selected winners would be misleading. Six
of the 177 strong [Alamogordo candidates](NM-candidates.tsv) were wrong,
at positions 12–13 on key 1798801670 and 56–59 on key 1798801734.
The better choices won without consulting the reference. All 118 strong
Fort Worth attempts matched. Repeat fits are dependent measurements.
The normal GUI processes one recording at a time. Cross-site merging was
a separate offline check.

## Later desktop replays of Wide IF

**Alamogordo and Fort Worth each verified the original message from
their own Wide IF samples.** These are later runs of FLTK `datapump-gui`
on an isolated display. Each linked screenshot records the end of a
separate **Replay pass** with Auto, channel 0 and AMATEUR zeros. Each
shows one verified Rapid page, unsigned `ab3pi` at 11:05:10 UTC. Read
the **Pass replay complete** line and **Received messages** row together.
The wall clock, moving Doppler display and Balanced TX draft preview
belong to the running application. They do not describe the recorded
pass, the injected offset or the verified profile.

| GUI evidence | Input to the native fixture | Gaps | Strong Rapid positions |
|---|---|---:|---:|
| [Alamogordo, full](gui-if-nm-original.png) | `fixed nm raw full 0 -inf 7501` | 0 | 118 |
| [Fort Worth, full](gui-if-fw-original.png) | `fixed fw raw full 0 -inf 7501` | 0 | 104 |
| [Alamogordo, static shift](gui-if-nm-fixed-shift.png) | `fixed nm shift station 4422 9 8473` | 63 | 56 |
| [Alamogordo, motion on a fixed dial](gui-if-nm-fixed-motion.png) | `fixed nm orbit station 5500 -inf 8473` | 63 | 60 |
| [Alamogordo, tracked, +4 kHz](gui-if-nm-tracked-plus4.png) | `tracked nm 4000 9 8473` | 63 | 56 |
| [Alamogordo, tracked, −4 kHz](gui-if-nm-tracked-minus4.png) | `tracked nm -4000 9 8473` | 63 | 97 |

The first four screenshots come from the work recorded in
[`1700e7a7b0a4`](../../../../../docs/validation.md#fixed-wide-if-on-the-round-rock-pass).
The final two come from the downlink tracking changes recorded in
[`928dc146c852`](../../../../../docs/validation.md#doppler-tracked-wide-if-on-the-round-rock-pass).
These revisions identify the source changes. The screenshots were
captured during development, before the respective commits. The earlier
executable hash under [Normal application](#normal-application) does
not apply to these runs.

### Which samples reached the GUI

* The [native reader](../../../../../tests/tunnel_sonate_recording_input.hpp)
  decodes the first [NM ADPCM segment](../web/nm/SONATEdeck-rtl2-01.adpcm)
  or joins the three [FW signed PCM parts](../web/README.md). It uses
  the 48 kHz source origins in [NM.map.tsv](NM.map.tsv) and
  [FW.map.tsv](FW.map.tsv), including the FW 180 ms arrival adjustment
  already in that origin. It takes 18,432,000 samples starting at the
  nearest sample to UTC 1798801514. The earlier 12 kHz **sample rate**
  of the external FM projections is distinct from the **IF center**
  of 12 kHz in this 48 kHz audio.
* Both web radios had tracked Doppler. The two `raw full` rows keep
  that receiver motion as recorded, with no synthetic shift, extra
  filter or station cuts. The word `fixed` in those commands selects the
  fixture interface. It does not mean the web receiver held one dial.
* For the four impaired rows, the [native transform](../../../../../tests/tunnel_fixed_if_input.hpp)
  shifts the entire signal, including interference. The static trial
  adds one constant offset. The motion trial restores predicted web
  dial motion and leaves it in band or lets it clip. The tracked trials
  restore that motion, then mix against the simulated receive dial for
  each reply. They retain the original site's residual error. The
  fixture applies the modeled IF filter before adding any test noise
  and cutting the [Round Rock listening windows](../../../../../tests/tunnel_recorded_windows.hpp).
  It uses no local FM-D audio. A value of 9 means added Gaussian noise
  power 9 dB above the original full recording's mean power. `-inf`
  means no added noise. The last number is the seed.
* Only the exported `capture.tsv` and `capture.f32le` go to the GUI.
  The seven columns describe sequence, UTC, dial, mode, discontinuity,
  sample offset and length. They contain no estimated carrier, expected
  text, prior positions or gateway decisions. The two results with 56
  strong positions used different inputs. Equal counts alone cannot
  distinguish them.

Use the [tracked](../../../../../docs/building.md#reproduce-the-doppler-tracked-wide-if-pass)
and [fixed](../../../../../docs/building.md#reproduce-the-fixed-wide-if-pass)
recipes to regenerate the pairs in scratch space. The [archive manifest](../SHA256SUMS)
covers the screenshots and original sources. The screenshots preserve
the user-visible inbox, UTC and verification result for each comparison.
The derived audio pairs are regenerable. Neither the simulated filter
nor a verified page establishes the analog passband of the local radio.

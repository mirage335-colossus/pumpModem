# AO-73 automatic tracking replay • Fort Worth, 31 December 2026

## What entered the GUI

The source is the [original Fort Worth PCM](../../remote/AO73FW-01.s16), with its [packet map](../../remote/AO73FW-01.tsv). This run does not read the earlier demodulated I/Q, decoded bits, text, recovered address, or fitted signal offset. It uses the [station's 11:07 UTC elements](../station-gui/README.md) and the Fort Worth receiver position of 32.821796° N, 97.319701° W, 200 m, with a five-mile radius. No learned receiver or transponder corrections were imported.

The normal `build/dev/datapump-gui` ran on a private X display. The user-facing controls selected Matrix Modem and its Satellite pane. The GUI used Track Matrix, public 270 s Pass use, Public Amateur, FEC 0, and its normal automatic IC-7100 tuning path. Its ordinary host clock was isolated at twice elapsed speed starting at 11:11:05 UTC. The host's actual clock and station windows were untouched.

The [adapter](rig.cpp) connects the project's test radio to a new pseudo-terminal. The [launcher](run.sh) exposes only that terminal on a private device tree, with a test USB identity and a file-backed ALSA capture device. It drops network access. The fixture denies keying. The GUI controls the receive dial via normal CI-V queries and writes. The [dial history](dial.tsv) is timestamped in real host time. In the CI-V transcript, RX and TX describe **serial bytes to and from the adapter**, never an RF emission.

The [native feeder](feed.cpp) treats the recorded USB signal as the positive-frequency band above the WebSDR's fixed 145.947 MHz dial. It forms analytic samples using overlapping 65,536-point FFTs, discards 1,024 samples per edge and translates them to an IF centered at 12 kHz at the dial selected by the GUI. The oscillator is phase-continuous. Each 50 ms block uses the latest acknowledged test-radio dial sampled near its midpoint. The gain is 0.5 for headroom. This models dial translation, without reproducing every IC-7100 hardware impairment. The GUI handles the actual wide IF search, orbital tuning, DATA search and message presentation.

The [input epoch estimate](../replay/README.md) is 11:10:01.291584 UTC. Streaming starts at sample 5,458,004, estimated 11:11:55.000 UTC. The final partial 27 ms is omitted. The FIFO stays open after the last full 2,400-sample block. No zero padding, repeated signal, synthetic silence, forced end marker or expected message enters the receiver. The automatic screenshots and byte comparisons use audio lengths, independent of decoded output. The [earlier manual replay](../desktop-replay/README.md) used another path.

## Reproduction and retention

The [trial history](trials.log) records startup, survey, overflow and
interruption failures. [One 270 s run](word.png) showed the expected
word on the 2× private clock. Its [common prefix](stream-check.log) matched
through 45,907,200 bytes. Device release preceded the 480 s snapshot.
No end-of-pass text is established for this run. The [intact repeat](../full-gui/README.md)
and [cut repeat](../cut-gui/README.md) both missed. The separate [Auto
run](../automatic/check.png) ended early after a pane change. It never
established what would happen at the horizon.

The [archive instructions](../../REPRODUCE.md) describe the simulated devices
and historical launch conditions. The adapter used `bash rig-build.sh`
and the feeder used `g++ -Wall -O2 -std=c++20 feed.cpp -l:libfftw3f.so.3 -o feed`.
The environment used an isolated Xvfb display, bubblewrap, libasound, XTest,
ImageMagick and the private time library. Keep real serial ports and RF
devices outside the test. Check a fixed-length prefix against the ALSA
echo for each separate run.

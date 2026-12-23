# RS-44 FT4 reception from Highland and Cedar Park

**23 December 2026, 14:21–14:31 UTC (08:21–08:31 Central).** The
[W2NDG receiver in Highland, New York](http://w2ndg.mynetgear.com:8073/)
recorded an active downlink consistent with RS-44. In a continuous replay,
Data Pump's Intensive receiver matched 91 of 91 WSJT-X FT4 messages, up
from 89. The same recording informed the changes. This is a regression
result on one pass, not a sensitivity specification or an independent
forecast of future contacts.

**No AB3PI FT4 went on air during this pass.** The field test never
got past the check for exclusive use of the radio and audio devices.
After taking control, the operator used Morse and reported that the
later FT4 attempt did not key the transmitter. No Matrix FSK was sent.
There was no local FT4 signal for the SDR to confirm and no basis to
count a failed RF link, increase Auto power or infer a relay gain.
The [previous day's independently received AB3PI transmission](rs44-remote-check.md)
is separate evidence.

## Receiver comparison

The [slot table](measurements/rs44-highland-20261223.csv) covers all
77 consecutive 7.5 s slots beginning at 14:21:15 and ending with the
14:30:45 slot. A blank message row means neither decoder reported a
message. Other blank cells mean no match for that column. Match by UTC
slot and exact message with whitespace normalized. Repeated calls in
different slots count separately. WSJT-X decoded 91 messages from seven
apparent senders in 60 slots, with 36 single, 17 double and seven triple
decodes. The range was −19 to +3 dB in the
[2,500 Hz convention](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf).
The 9 messages at or below −14 dB form a descriptive subgroup.

| Native replay | Matched WSJT-X | Matched at or below −14 dB | Extra |
| --- | ---: | ---: | ---: |
| Ordinary with fine search, before and after | 86/91 | 4/9 | 1 |
| Intensive before | 89/91 | 7/9 | 1 |
| Intensive after | 91/91 | 9/9 | 1 |

All four runs also found `CQ KT8O EN71` at 14:26:30 near 2,343 Hz.
WSJT-X found the same text 15 s later. The earlier burst remains
unconfirmed. The new search lost no prior matches. All matched first
tones agreed within 6.2 Hz. No FT8 message appeared in the native replay.
Two decoders of one recording share a signal path. They can both miss
a burst or agree on an erroneous result. A CRC cannot authenticate a sender.

| New full-stream match | WSJT-X | Native first tone | Relevant observation |
| --- | ---: | ---: | --- |
| 14:29:07.5 · `WB0WQS NF3R RR73` | −16 dB | 1,420.57 Hz | The previous transmission 15 s earlier carried `+15` instead. |
| 14:30:37.5 · `CQ KD2YIB FN22` | −19 dB | 1,289.06 Hz | A repeated call remained near the same frequency. |

The 32 WSJT-X decodes of `CQ KD2YIB FN22` spanned 1,280–1,289 Hz
over 525 s. This supports trying a nearby carrier again after downlink
correction. An unknown ground uplink correction, oscillator offsets and
transponder conversion all enter those frequencies. They cannot establish
an absolute TLE correction. A repeat-time trial does not update the orbit.

## What changed in the receiver

The [native FT browser](../../../src/legacy/ftx.cpp) used to refine
only the ten leading stationary sync peaks in Intensive. In a replay
starting at 14:27:37.5, recoverable 14:30:22.5 and 14:30:37.5 proposals
ranked 53rd and 171st of 240 on their first eligible windows. Both failed
coarse decoding. Explicitly fitting the original samples recovered both.
Sorting failed proposals by unsatisfied parity checks alone would have
required many more retries. Two bounded additions now follow the original
[trajectory search](intensive-ft-search.md).

1. For newly complete FT4 candidates below the leading group, sum the
   strongest of four tone levels minus the mean of up to four adjacent
   bins on either side, across the 87 data symbols. Use the original
   log-magnitude waterfall and exclude synchronization and ramp symbols.
   Up to six extra candidates receive fine timing, frequency and waveform
   fits. The contrast ranks candidates. It is neither calibrated SNR nor
   evidence that a message was sent.
2. On the original audio, try up to four previously heard carrier and
   timing pairs per hop at 15 or 30 s separation. Each trial must fit
   completely in the recording. The decoder uses no old text, guessed
   callsign or copied payload bits. A fresh parity, CRC and message check
   still applies. The receiver discards history on reset. A 30 s Matrix
   bank only has room for the 15 s case. Retuning, drift and gaps can
   prevent a repeat from helping.

Both additions are FT4 Intensive only. They keep the original stationary,
moving and subtraction attempts. A four-candidate contrast trial helped
short replays but added no matches to the full pass. The final combination
recovered both missing messages. One CPU run of both browser modes on
577.5 s of audio took about 63 s before and 66 s after, including
resampling. The runs were neither isolated nor replicated. They do not
qualify a hardware throughput ceiling.

Cold starts remain harder. Padding each isolated corrected slot with
0, 24, 48, 72, 96, 120, 144, 168, 3,648, 3,744, 6,144 or 6,240
zero samples at 8 kHz and adding a 10,000-sample tail changed the Intensive
result from 7 to 12 detections for 14:30:22.5 and from 0 to 6 for
14:30:37.5. These are correlated alignments of two recordings. At some
alignments the weak signal still falls outside the sync shortlist.
Separately, the three [22 December Highland clips](rs44-remote-check.md)
gave identical seven-message outputs before and after in each mode.

## Recording and reproduction

The external SDR used its 434–436 MHz receiver, USB from +120 to
+4,100 Hz, and 12 kHz ADPCM audio. The [orbital update](compiled-catalog.md)
supplied NORAD 44909 with epoch 26357.04453255. Use SGP4 at the advertised
Highland site (41.74309° N, 74.02873° W, 200 m). Near each slot boundary
the field tool requested a 435,609,300 Hz reference plus the downlink
Doppler of 435,612,000 Hz about 3 s into the slot. A 65-tap Hilbert mixer
removed residual downlink motion using the recorded dial and linearly
interpolated one-second predictions. The estimated 55 ms tuning latency
and 120 ms audio transport allowance were assumptions. Packet timing
put the audio approximately at 14:21:13.64–14:30:53.51 UTC. This timing
cannot validate absolute transmitter clocks.

WSJT-X 3.0.2 `jt9` used `-5 -p 7 -w 0 -m 1 -d 3 -L 180 -H 3950`
on corrected UTC slots. Native comparison used the same corrected slots
resampled to 8 kHz, concatenated once in order without gaps or rephasing.
The baseline was the FT receiver at `06e24394`. Both versions used CPU
search, one ordinary browser with live refinement, and a separate
Intensive browser. Decode timestamps were assigned to the nearest slot
after subtracting 0.452 s. Segmented replays give different results.

The [four regression clips](../../../tests/fixtures/legacy/ft-fixtures.md#highland-satellite-reception)
preserve the weak calls and the changed exchange. Run `./build.sh test legacy`
for the [browser tests](../../../tests/test_legacy_ftx.cpp). Build
`test_satellite_detector` and run `ctest --test-dir build/dev -R '^satellite_detector$' --output-on-failure`
for the [Matrix detector tests](../../../tests/test_satellite_detector.cpp).
The latter use already corrected audio with zero residual slope and
exercise the analytic filter and replay. An inserted silent slot tests
whether old text is incorrectly reused. It is a test substitution.
A separate seeded test follows a valid frame with noise and a steady
tone 4 Hz from the carrier. It checks that both repeat times are tried
exactly once and that neither yields another message.

### Reproducing the continuous comparison

The [original SDR audio](measurements/rs44-highland-20261223/remote.adpcm)
is necessary to reproduce the stream alignment, earlier callers and
interference that the four isolated clips cannot preserve. Retain it as
the measurement behind the 91-message comparison and the unresolved
start-time dependence. Its 3,507,008 bytes have SHA-256
`60f18e5f7323204c06c6c0935d0f1e9aeb42997841dca7db2899233b04a89326`.
The headerless [dial commands](measurements/rs44-highland-20261223/dial.tsv)
and [Doppler series](measurements/rs44-highland-20261223/doppler.tsv)
are Unix seconds followed by Hz. The
[capture converter](calculations/highland-ft4-audio.cpp) reproduces the
field tool's treatment of the first ADPCM nibble and its retained step
across block boundaries. The recording already underwent lossy compression.
All 77 regenerated WAVs matched the field conversion byte for byte.

On a Linux Ninja development build with `test_gui_legacy` built, run from
the repository root. The [browser comparison](calculations/rs44-ft4-wav.cpp)
uses the same native libraries as the application. Compare output by
slot and message with the CSV. To check the earlier receiver, link
the same comparison program against the earlier libraries.

```sh
(
  set -e
  cd build/dev
  study=../../_ref/satellite/Astra-6.3
  work=$(mktemp -d)
  c++ -std=c++20 -O2 -ffp-contract=off "$study/calculations/highland-ft4-audio.cpp" -o "$work/highland-audio"
  "$work/highland-audio" "$study/measurements/rs44-highland-20261223" "$work/slots"
  libs=$(ninja -t commands test_gui_legacy | tail -1 | sed -E 's/^.* -o test_gui_legacy +//;s/ +&&.*$//')
  c++ -std=c++20 -O2 -I../../include "$study/calculations/rs44-ft4-wav.cpp" -o "$work/clips" $libs
  "$work/clips" --continuous "$work"/slots/*.wav
  printf 'Temporary replay directory %s\n' "$work"
)
```

For the external decoder use the slot directory as the working
directory, with `OMP_NUM_THREADS=1 jt9 -5 -p 7 -w 0 -m 1 -d 3 -a . -t . -L 180 -H 3950 *.wav`.
Remove the temporary directory after comparison. The recording, tools
and tables are research inputs outside the application build.

## What was heard in Texas

The Cedar Park geometry used 30.503322° N, 97.801092° W and an assumed
265 m elevation. The actual mobile site, obstructions and antenna pattern
were uncertain. The IC-7100 in USB-D used its own USB audio. At 14:30:18.814
and 14:30:22.858 the RX commands were 435,600,901 and 435,600,891 Hz.
Control was released around 14:30:26.8. The end of the 14:30:22.5 waveform
may be missing. Near its midpoint Highland saw 17.5° elevation and about
2,571 km range. Cedar Park was at 1.5°. Neither native replay nor
WSJT-X recovered a Texas FT4 message. Keep the
[paired Texas slot](measurements/rs44-highland-20261223/cedar/261223_143022.wav)
for independent checks of this inconclusive comparison. It contains
7.5 seconds of corrected 12 kHz mono audio from the radio's 48 kHz
USB stream. The assumed time origin was the capture command time.
Only this slot was retained from the local recording.

As a diagnostic only, compare the known `CQ KD2YIB FN22` waveform with
eight alternate messages. Search the first 80 interior symbols in two
halves with eight coherent five-symbol blocks per half, summing their
energies. Normalize each half by its mean across trial starts from
0.100 to 0.796 s in 6 ms steps and frequencies within ±320 Hz on an
8,000/4,096 Hz grid. The expected first tone is 989 Hz against the
Texas reference of 435,609,600 Hz and 1,289 Hz against the Highland
reference of 435,609,300 Hz. Highland's halves independently peaked
at 0.418 s and 1,289.06 Hz, with normalized scores of 16.94 and 11.12.
Texas gave inconsistent peaks. Its best joint score of 5.10 lies
within the alternate-message range of 4.80–5.66. This targeted test
provides no convincing local copy. The scores are not SNR estimates.
Shared sync symbols, uncertain local capture latency and possible
retuning limit the comparison. The controls were CQs from KD2YIB
with grids FN23 and FN11, NF3R FN20, KB2M FM29, TEST W1AW FN31,
KT8O EN71, K1ABC FN42 and WB2TQE EL96.

A separate AO-7 Mode B receive check around 14:31:35–14:32:02 UTC
showed no stable CW identification. Neither observation establishes
satellite inactivity, ionospheric conditions or a receiver sensitivity
limit. All web access and SDR capture were external to Data Pump.

## Operating consequence

Check sole ownership of both CI-V and the radio's USB audio before
the pass. An observing copy can use **Screensaver**. A busy-device
stop and a missed slot supply no RF power evidence. A power experiment
needs a keyed, correctly timed waveform, a measurement or bound on
actual uplink power, and a coincident independent downlink observation.
Keep uplink input and receiver noise, relay gain and shared output,
and downlink propagation and receiver noise separate. See the
[two-leg budget](transponder-budget.md). A downlink from another
sender cannot by itself select AB3PI's drive. The receiver changes
create no automatic reply, feedback into transmission or alternate
Matrix waveform.

The [later RS-44 Matrix launch checks](rs44-matrix-launch.md) used a
different pass and a receiver in New Mexico. Their preparation timeouts
are separate from this Highland FT4 comparison.

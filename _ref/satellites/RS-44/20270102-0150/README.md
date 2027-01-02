# RS-44 live Matrix FSK, 2 January 2027 UTC

**The scheduled message reached two remote receivers.** The operator armed `ab3pi` in the normal Data Pump GUI in Cedar Park, Texas. The IC-7100 played one 491.520 s word beginning **01:55:24.288 UTC** (7:55:24.288 pm CST on January 1). The native receiver decoded the same payload and UTC address from separate Colorado and Arkansas radio recordings. The very same desktop executable recovered the text from the Colorado recording through **Replay pass**, with an empty draft and no fitted corrections.

| Evidence | What it establishes |
|---|---|
| [Measurement plan](plan.md) and [station record](station/README.md) | Operator settings, timing, changing RF shift, ALSA counters, Auto drive and meter readings |
| [Last TX before closing](station/closeout/README.md) and [54 RF shift readings](station/rf-shift.tsv) | Remaining schedule, final receiver status, meter summaries and displayed frequencies against the fresh orbit |
| [Web radios](web/README.md) and [packet inventory](web/packets.tsv) | Original ADPCM and timing maps, including failed and interrupted observations |
| [Geometry](geometry/README.md) and [predictions](predictions/44909-OMM.kvn) | Site-specific Doppler, visibility, guard times and orbit freshness |
| [Desktop evidence](desktop/README.md) | The normal GUI displays [the raw result](desktop/LV-raw-gui.png), [the negative edge](desktop/LV--2640-gui.png) and [the shifted, noisy result](desktop/LV-3000-n260q-gui.png) |
| [Replay matrix](replay/README.md) and [native trial table](replay/native-trials.tsv) | Exact decisions, displaced signals, noise levels, failures and reproduction commands |
| [Relative power by second](analysis/README.md) | Cross-checked tone fits, linear-power averages, valid and missing observations, late checks and wrong-tone controls |
| [Web receiver margins](analysis/README.md#web-receiver-margins) | Whole-word estimates above the 6 dB reserve and the smaller observed tolerance to added noise at Loveland |

## Clock, orbit and transmission

The [armed plan](station/armed.png) was already in force. A new [CelesTrak GP](https://celestrak.org/NORAD/documentation/gp-data-formats.php) lookup for 44909 and a separate [Amateur group response](predictions/amateur-OMM.kvn) returned the same record, epoch 2027-01-01 13:58:34.695264 UTC. The previous cached RS-44 epoch was 2026-12-31 13:35:04.507296 UTC. At Cedar Park both gave 01:50:43–02:09:05 above 5°, peaking at 47.1° at 01:59:35. The [preflight comparison](predictions/clock-observations-20270102T0144Z.txt) found less than 0.02 s difference in those events. During the reservation the maximum predicted receive-center change was 0.266 Hz at Cedar Park and 0.376 Hz over all six site models.

The fresh orbit was used to check the reservation and generate receiver geometry and replay metadata. The in-memory orbit of the armed GUI was unverified. Replacing it could disturb the booking, so the [station cache update](predictions/publication.txt) followed the pass at 02:11 UTC. The host [time service](station/preflight-timesync.txt) reported +4.467 ms before TX. The two lower-delay independent NTP paths agreed within about 5 ms of the host. One longer path gave −69 ms.

The window opened at 01:55:22.240. The GUI [committed the next opening](station/post-021124.png), 2.048 s later at public address **878347131**. The [ALSA trigger](station/playback-check.txt) maps to 01:55:24.288392 UTC. Playback ended at approximately 02:03:35.808. Both the GUI and the ALSA conversion use the host clock. The decoded words at two sites provide the independent RF evidence. Auto power used a 6 dB reserve, with 30 W nominal at opening. Neither the uncalibrated meter nor the web audio determines delivered watts. No extra transmission was requested or made.

## Reception and limits

Loveland and NG5P each yielded DATA **1004**, the public word for `ab3pi`, at the committed address. Their full-word excess SNR estimates in 20 Hz were **+10.57 and +12.07 dB**. With alignment frozen, the held-back late sections gave **+8.06 and +11.11 dB**. The matched tone diagnostic uses the expected pattern after the fact. The decoder runs independently of it. New York and West Virginia produced no DATA. Do not treat the broken New Mexico series as a continuous observation.

![Received tone SNR and pass elevation throughout the transmitted word](analysis/snr.svg)

At the qualified local receive boundaries, less than one more full 10-bit interval remained. The GUI showed **Pass ended · message complete**. The successful replays include the public receiver's completion decision. The IC-7100 was simplex and supplied no simultaneous local downlink recording.

The recorded residuals were approximately −352 Hz in Colorado and −992 Hz in Arkansas. Those include site and spacecraft effects. The tracked IF experiment added known displacements to the actual web audio before applying the measured filter. It held receiver tuning metadata constant across displacements. Both near-edge cases, approximately −3 and +3 kHz **total**, decoded in the native tests. An added −3 kHz on top of the existing negative residual missed at about −3.35 kHz total. The normal GUI recovered the negative edge and the +3 kHz **added** case with Gaussian noise at 0.26 RMS before a common gain of 0.25. For the latter, [measured SNR](analysis/README.md#sensitivity-of-the-desktop-replay) dropped from +10.66 to +6.83 dB in 20 Hz, about −14.14 dB normalized to 2.5 kHz under a flat-noise assumption. This tests the measured-response model and the decoder. There was no simultaneous IC-7100 UHF IF capture.

These observations support using the integrated energy across the interleaved word and allowing for local frequency error. A few deep fades, the strongest instant or an isolated site cannot set a universal link margin. Web receiver gains and noise, polarization, trees, spacecraft gain and both propagation paths remain mixed. This one pass cannot calibrate either leg independently or establish a detection probability.

## Live warning and regression check

A [transmitting screenshot](station/015815.png) retained a radio-release warning. Its original cause was unrecorded. An old warning could take priority over a verified new transmission. The [display correction](../../../../src/gui/matrix/satellite_panel.cpp) puts current monitor errors or verified status first and labels retained history **Previous handoff**. It changes no PTT, drive or tuning logic. The [live integration test](../../../../tests/test_satellite_live.cpp) injects prior history, checks the keyed Auto status with the in-memory IC-7100 and verifies the warning remains visible before and after. The complete private test executable passed after correcting a read-only compiler-cache issue and a test diagnostic type mismatch. Its SHA-256 was `88d55fe91db710784551013134bf8efca13cd697ba4e82fabe88e19a5192ff47`. This regression ran separately. The on-air and desktop replay executable predated the correction.

## Lessons for another pass

1. **Save the prediction epoch before arming.** A current publication checked against the working schedule can bound the timing and frequency differences. It cannot identify the exact in-memory elements an earlier reservation used. Keep the actual committed opening and UTC address with the station record.
2. **Collect multiple sites through their local pass ends.** The New York horizon cut through DATA. West Virginia remained in view through DATA but missed. A missing segment or failed fit is not a zero-power measurement. Preserve the audio and packet cursor maps together.
3. **Use the energy in the interleaved word.** Both confirmed returns weakened late in the word. Preserve the full linear-power sums and disjoint checks alongside the graph. A fade can still erase useful observations. See the [five-satellite margin study](../../20270101-matrix-admission/README.md) for how the 6 dB reserve was chosen and the [previous RS-44 budget](../20270101-link-budget/AUTO.md) for site-to-site discrepancies.
4. **Separate display, RF evidence and delivery.** A changing dial and full playback establish what the application did. Independent recordings establish what arrived. Enable TX logging before arming for a meter timeline. Save the mixer restoration while it is visible and scroll through Last TX before closing.
5. **Apply frequency tests to the existing residual.** Compare the total displacement against both search edges and retain failed cases. Use identical prediction metadata for those trials. The normal GUI completed three replays without an entered payload or measured offset.

## Archive integrity

The [repository reconstruction check](replay/README.md#what-the-repository-reproduces) identifies the external input files within this repository, the byte comparisons and the limits of reproducing the historical executable. The [desktop record](desktop/README.md#receiver-and-isolation) includes its build identity and the [three GUI outcomes](desktop/status.tsv).

Run `sha256sum -c SHA256SUMS` in this directory. The originals are retained because the decoder, clock and sensitivity experiments require precisely the same modulation, interference, timing, gaps and receiver processing. Derived metric tables support direct audit of the figure. Float projections and scratch builds can be discarded after regeneration checks. The private, hash-locked GUI in ignored local evidence serves as the reference for reproducing the desktop comparison after the shared development executable changed. Retire that copy after the updated GUI has reproduced the reference cases and the comparison is recorded. No credentials, private key material or station control are needed for offline replay.

# AO-73 native recording replay, 31 December 2026

The Fort Worth recording yielded a blind native DATA decision and the production text `ab3pi`. The full result is in `fw-full-pass.log`. The [normal GUI replay](../desktop-replay/README.md) is a separate check.

The replay links the existing compiled Matrix, satellite and GUI libraries at source revision `f2b5be0037a3d2f866e3fed3aad013b8593203f0`. `library-hashes.txt` records the Matrix and GUI library hashes. The wrapper selects the public 286.72 s calendar corresponding to the GUI's armed waveform. Its payload and UTC ordinal searches receive no expected word or expected address. The public Amateur key and FEC channel 0 match the station settings.

The native planner returns 80 looks, seven copies, maximum interleave depth three and 8 kHz IQ for that calendar. The recording front end uses the production `SatelliteIf` acquisition and native `Resampler` conversion through 48 kHz, 4 kHz and 8 kHz. `ReceiveBank` uses the compiled production receiver with two CPU workers and a 1,100 MiB workspace allowance. This replay uses one calendar. The GUI's Auto bank also searches the other public durations.

The original source is `../../remote/AO73FW-01.s16`. It is 48 kHz mono PCM16 from a fixed 145.947 MHz USB WebSDR dial. The front end removes the 145.958 MHz nominal downlink's Doppler using `../FW39444.orbit.tsv`, generated from the fresh shared 11:07 UTC orbital file. It begins with the normal +1 kHz eclipse prior. The full run first logged +2417.1875 Hz at 11:13:27.416 UTC, then +2510.9375 Hz and +2745.3125 Hz. No measured-center override was used for the successful runs.

The first-percentile packet timing estimate subtracts an assumed 100 ms network/radio lag. This assumption is covered by a declared ±350 ms receive timestamp uncertainty. The full FW packet-clock p99–p01 range is 140 ms. The maximum packet arrival gap is 562 ms. These are receive-chain timing estimates, independent of the synchronized station clock.

The final FW run returns payload 1004, ordinal 878279066, score 10.534723 and cutoff 8.908463. The fitted onset is 97,304 samples after 11:11:55 UTC, which is 11:12:07.163 UTC. There are no input gaps. The earlier prefix returns the same word and address with score 10.429118 because its packet timing quantile differs slightly.

`matrix_receive_pass_end`, the production GUI closure helper, returns 11:19:52.780067 UTC for the fresh AO-73 orbit, Fort Worth at 32.821796° N, 97.319701° W, 200 m, and a five-mile position radius. The wrapper calls `finish_satellite_pass` after real recorded input extends beyond that boundary. It then calls the production `decode_message` and returns `ab3pi` from DATA word 1004. This completion uses the predicted physical pass boundary. It does not claim five scored quiet slots.

The full IQ file `FW.iq` contains 3,901,816 interleaved complex float32 samples at 8 kHz, with first sample UTC 1798715515.000000 and end UTC 1798716002.727000. `full-fw-sha256.txt` records its hash. The earlier 2,506,312-sample prefix was superseded by the full projection. Its log and hash remain.

The NTX recording used the same standard native path with the site's orbit and an assumed 170 ms receive lag. It yielded no DATA or completion over 504.936 s, with no receiver input gaps. Its IF acquisition stayed at the +1 kHz prior. This result does not establish the absence of RF and does not qualify alternative receive settings. Its negative outcome and timing are retained in `ntx-full-pass.log`.

The [archive instructions](../../REPRODUCE.md) show how to regenerate both
projections in a disposable directory, verify their original hashes and run
the decoder. The full source audio, packet times and original pass elements
are archived. The transient IQ files are reproducible from them.

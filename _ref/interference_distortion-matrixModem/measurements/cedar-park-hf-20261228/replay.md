# Replaying the Cedar Park HF observations

Use the recorded receiver input for decoding. Keep transmit references
out of the acquisition path. For a quick regression, start with B-MD,
C-MD, D-MD and the two IF windows in the [native replay](analysis/native-replay.tsv).
All sample indices are zero-based. Times are UTC on 2026-12-28.

## Original samples and timing

From this directory check the files with `sha256sum -c SHA256SUMS`.
The [manifest](recordings.tsv) also gives the hashes of the original
signed 16-bit mono PCM, before FLAC encoding. Encoding preserved every
sample, including leading, trailing and off-message audio. To compare a
decoded capture with its source hash, use big endian for SDR audio and
little endian for local audio and playback. For example, with the FLAC CLI

```sh
flac -dsc --force-raw-format --endian=big --sign=signed air/B-MD.flac | sha256sum
flac -dsc --force-raw-format --endian=little --sign=signed if/110451.127-7075500.flac | sha256sum
```

- **air/** holds independent USB receiver captures. MD is W3HFU,
  Westminster, Maryland. OR is W7PUA-2 in Oregon. PA is the Pennsylvania
  receiver, CA is KFS, VA is Virginia, LA is Lafayette and OH is Ohio.
  Receivers used a requested 100–3500 Hz USB passband, AGC on, squelch off
  and uncompressed audio. FLAC headers use the nearest integer Hz.
  **Use the fractional sample_Hz from the manifest for DSP.** Do not
  resample once to match the header and a second time in the modem.
- **timing/** records [radio events](timing/runs.tsv), [exact slices](timing/windows.tsv)
  and [periodic SDR packet observations](timing/levels.tsv). Estimate the
  first sample's Unix time by subtracting the first received block's
  sample duration from its host receive timestamp. This includes unmeasured
  receiver, network and playback latency. It is only an acquisition hint.
  Start the 30 m slice 1.70 s before estimated playback, or 1.65 s for A.
  The tables give the resulting integer offsets, inclusive start and
  exclusive end at start + sample_count. Gaps and overflow flags cover
  the entire stream. No sequence gaps were observed. Flags occurred in
  E-CA and F-OR. RSSI samples are intermittent, not a continuous trace.
- **local/** contains 48 ksample/s USB-D band surveys and channel checks.
  Timestamped names give host capture request time and dial Hz. A dash in
  the manifest marks checks without a measured sample epoch. Associate
  them with the corresponding run and [meter trace](meters/).
- **if/** contains 48 ksample/s real USB IF output, including the six
  three-second band checks, the 5 MHz sweep and the 42-second 40 m recording.
  A positive RF offset raises the audio frequency from nominal 12 kHz.
- **tx/** contains the four distinct 48 ksample/s playback buffers,
  including the post-DATA 350 ms gap and separate Morse identification.
  C and D used identical samples, as did E and F. The injection reference
  `injection-A.f32le` is the pre-quantization 48 ksample/s mono float32
  DATA word alone, 393,216 samples, without the identifier. This is the
  reference for the synthetic mixtures only. Never play out a fixture as
  part of receiver validation.

## Native Matrix replay

The [receiver interface](../../../../include/datapump/matrix/receiver.hpp)
and [profile](../../../../include/datapump/matrix/modem.hpp) were exercised
with Public Amateur, default FEC channel, ordinal 0, one coded MFSK word,
10 bits, a 1550 Hz audio reference and `mfsk_blind_limit=1`. The expected
result after quiet completion is word 1004, lowercase `ab3pi`. The receiver
gets the schedule, profile and search interval. It gets no expected
payload or known tone sequence. These are fixed profiles, independent of
the path-loss planner. All use 15.625 symbols/s.

| Run | Waveform | Copies | MFSK looks | fm_compact | Window |
|---|---|---:|---:|---|---:|
| A | mid_15_62 | 4 | 4 | false | 22 s |
| B | mid_15_31 | 8 | 2 | true | 39 s |
| C, D | mid_15_31 | 4 | 10 | true | 90 s |
| E, F | mid_15_31 | 8 | 10 | true | 170 s |

The compact 31.25 Hz alphabet places the RF center near 10.132500 MHz.
The outer radio modulation was SSB throughout. Do not use the carrier
center in place of the 1550 Hz reference when translating the recorded
USB audio.

1. Decode each signed PCM sample as `sample / 32768`. For the specified
   slice of N real samples at rate R, compute an unnormalized real DFT X.
   Convert to M = 8000 × window seconds complex samples. For each signed
   output bin k, let f = 8000 k / M in Hz. Keep only |f| < 1450. Read
   X at the nearest integer to (center + f) N / R, using ties to even.
   Put `(2/N) × X × clamp((1450 − |f|)/100, 0, 1)` in bin k modulo M.
   All other bins are zero. Take the unnormalized complex inverse DFT.
   Use double precision for this reference conversion, then complex float
   for the receiver. This specifies the original offline front end.
2. Use the native CPU receiver with two workers, one ordinal, one
   physical quiet slot, ±15 Hz carrier radius, no detector retention
   and 800-sample pushes. For `search`, leave spread at the build default,
   set `configured_start=false` and use a 32,000-sample acquisition window.
   Run each recording with interference suppression off and on. Never
   count file exhaustion, an isolated score or a lone data indication
   as a completed call.
3. For the [additional timing search](analysis/timing-search.tsv) use
   `configured_start=true`, spread off, suppression on and start at
   (1700 + delta_ms) × 8 samples **within the converted slice**. Submit
   84 s for C/D or 166 s for E/F. The 129 offsets cover −1024 through
   +1024 ms by 16 ms. C/D used MD, OR and PA. E/F also used CA.
   A [separate Oregon diagnostic](analysis/oregon-fine.tsv) checked
   +132 through +180 ms by 1 ms after examining correlations.
   These were additional offline hypotheses. They were not independent
   attempts or standard live operating features.
4. The [recheck](analysis/native-replay.tsv) covered all 25 air recordings
   in both suppression settings, the three configured C/D Maryland offsets
   and 64 interference trials. The code at
   `b49041c84630cc10de7476c6de4424e31db250a4` was checked out during the
   recheck. [Library and source hashes](analysis/replay-builds.tsv)
   distinguish local builds during ongoing development. The 11:44:26
   snapshot is contextual. The precise original E grid build was not
   independently fingerprinted. A build artifact hash alone cannot
   establish a clean source tree.
5. In the tables, guard 1 enables suppression. Decision triples record
   enum value / detector score / cumulative sample position. The enum
   values are 0 data, 1 quiet, 2 uncertain and 3 complete. Scores are
   detector-specific statistics. A dash indicates no result recorded.
   The abbreviated historical grid rows only give the word for completed
   calls. The recheck counts input gaps, maximum persistent lines and
   conditioned samples per receiver. Compare decisions first, since
   floating point and future algorithms can change individual scores.

## Real interference and weak-word checks

- **IF0 and IF19.** Convert 22 s beginning at 0 and 19 s of the long
  [40 m IF](if/110451.127-7075500.flac), centered at 12050 Hz. These
  windows overlap by 3 s. Pad the float DATA reference with zeros to
  9 s, convert it at 1550 Hz and keep the first 65,536 IQ samples.
  Insert at sample 8000. For each dB setting D, multiply the word by
  `10^(D/20) × RMS(background under word) / RMS(word)` before addition.
  `none` uses the untouched background. Cast the mixture to complex
  float and use profile A. This injects after capture, without simulated
  fading, clock drift or any AGC response to the injected word. The
  denominator includes real transmissions, not just thermal noise.
- **[B-MD noise margin](analysis/margin.tsv).** Use the standard B-MD
  slice and three 39 s background controls from B-MD at 0 s, and C-MD
  at 73 and 114 s. Translate each from the corresponding source sample
  offset and match its RMS to B-MD. For loss D let a = 10^(−D/20).
  Test `a × B + sqrt(1 − a²) × control`. These controls come from
  separate off-message intervals on the same receiver.
- **[B-MD plus crowded traffic](analysis/crowded-mixture.tsv).** Convert
  the full 42 s IF at 12050 Hz. Extract four 39 s sections starting
  at 0, 1, 2 and 3 s. Normalize each and the B-MD slice separately to
  unit RMS. Use `0.02 × (B + 10^(D/20) × interference)`. The `only`
  control excludes B. At −15 dB all four raw trials succeeded, two with
  filtering. At −12 dB neither route succeeded. Reused sections are
  highly correlated. This test has a different denominator from IF0/19.
- **FT8 cross-check.** The local IF dial was 7.075500 MHz. Translate
  from 10,500 Hz audio for the 7.074000 MHz FT8 dial. Use the complete
  15 s intervals beginning 11:05:00 and 11:05:15 UTC. Keep 100–4000 Hz
  positive audio, reconstruct a real stream and decode at 12 ksample/s
  with WSJT-X or 8 ksample/s with Legacy intensive FT processing.
  [Legacy output](analysis/ft8-native.txt) and [WSJT-X rows](analysis/ft8-jt9.txt)
  have different time origins. Received text can contain stations'
  reports to one another. Use the local SNR column for local reception.
- **IF characterization.** The [carrier table](analysis/if-sweep.tsv)
  maps each 5 MHz observation to its source and expected IF.
  The [noise table](analysis/if-noise.tsv) used each three-second file
  from sample 12000 to 132000, 2400-sample Hann windows, median FFT
  powers across time and five adjacent bins, and per-file normalization
  to the median of the 10.1–13.9 kHz bins. Fading and the unknown source
  spectrum limit the comparison.

## Known-waveform diagnostics

These diagnostics use the exact sent audio. Keep them separate from the
receiver results, especially for unknown messages.

- [Coherent peaks](analysis/coherent-peaks.tsv) report the best delay
  per tested frequency, ranked by peak correlation relative to its RMS
  across delays. The 8 ksample/s streams were averaged in groups of
  four to 2 ksample/s. The DATA and Morse portions were searched
  separately. For B, the strongest Maryland peaks were 16.733 s apart,
  matching the expected 16.734 s. In C they were 41.3115 s apart,
  matching the expected 41.310 s. Maximizing over many trials produces
  peaks even without a signal.
- [Split checks](analysis/split-correlation.tsv) sum correlation power
  across alternating sets of 640 ms blocks, 64 blocks for C/D and 128
  for E/F. Search −1.5 through +1.5 Hz by 0.75 Hz and 7200 relative
  delays beginning at −1.8 s by 0.5 ms. At each set's peak, rank the
  same delay in the opposite set at that frequency. Nearby samples are
  correlated. The ranks are not independent probabilities.
- [Template estimates](analysis/template-snr.tsv) use the recorded
  waveform, including 512, 2048 and 8192 sample coherent sums for DATA.
  Recenter at the candidate shift, divide squared correlation magnitude
  by reference energy per block and average. Compare against circular
  shifts of the reference from 500 to length − 500 by 791 samples.
  Estimate SNR as `10 log10((ratio − 1) × 8000 / (block_samples × 2500))`
  when the ratio exceeds one. For Morse, use displaced receive intervals.
  Values at or below the control mean have no interpretable SNR.
  The dispersion of these correlated controls is descriptive. A peak
  selected on the same data has selection bias. Treat D-MD and Oregon
  values as diagnostics without a confirmed message.

# Offline AO-7 replay

Start with the [field record](README.md). Run `sha256sum -c SHA256SUMS`
in this directory. No radio, internet access, new orbital elements or
private key is required. All times are UTC on 28 December 2026 unless
indicated. Unix timestamps use seconds except for fields marked ms.

## Acquisition and provenance

The station used the native libraries in `build/dev` on a Ryzen 5 PRO
5650U, with the receiver set to CPU and two workers. The last Git commit
before the pass was `680cb998273c9a0d2ae136fecf7fae0a09aa013f`. Development
was in progress. This is a source reference, not a claim of a clean build
of that revision. The original field binaries were used for these checks.
The preserved inputs and decision traces are the comparison points.

The [streams](streams.tsv) are real mono USB audio from public OpenWebRX
receivers with recording enabled. Each file is a separate connection.
Names identify the sites used to predict Doppler. The site names and
coordinates below describe the tracking assumptions, with no claim of
surveyed antenna positions. For exact mixing use the [saved tracks](orbits/).

| Site | Receiver | Approx. °N / °W / m | Stream stems | Nominal dial below predicted carrier |
|---|---|---|---|---|
| QC | Québec · yhsecurity.com | 46.450 / 71.033 / 100 | QC-01, QCw-01 | 2,700 / 5,300 Hz |
| WV | West Virginia · laurelnhardy.ddns.net | 40.278 / 80.541 / 400 | WV-01, WVw-01 | 2,700 / 10,500 Hz |
| NY | Highland, New York · w2ndg.mynetgear.com | 41.743 / 74.029 / 200 | NY-01 | 2,700 Hz |
| FW | Fort Worth, Texas · sdr2.hamencounters.com | 32.822 / 97.320 / 13 | FW-01, FWw-01 | 2,700 / 10,500 Hz |
| NM | New Mexico · www.kd5oh.net | 32.749 / 105.978 / 1,234 | NM-01, NM2-01, NMw-01 | 2,700 / 200 / 2,200 Hz |
| Ntx | North Texas · openweb.kwolf.us | 33.652 / 97.377 / 309 | NtxLow-01, Ntxw-01 | 5,650 / 18,800 Hz |

The requested passbands and output rates appear in the inventory. They
do not establish receiver flatness, calibration, antenna pattern or
uninterrupted service. NM-01 ended before local acquisition of the
satellite. NM2-01 listened above nominal and NtxLow-01 below it.
Do not stitch these into a single phase-coherent band. For example, the
three B8 passbands together span roughly −18.7 to +18.8 kHz relative to
nominal. No individual station recorded all of it.

* `captures/<stream>.tsv` has no header. Each row is packet arrival Unix ms
  at the station computer, cumulative audio bytes and current requested
  dial Hz. `<stream>-dial.tsv` lists command Unix ms, dial Hz and cumulative
  bytes. Commands can occur during gaps. The packet time includes transport
  and buffering. Never treat it as a directly measured RF epoch.
* `orbits/<site>.orbit` gives Unix seconds, predicted A and B downlink Hz
  and elevation in degrees. CP denotes Cedar Park. The [OMM](orbits/2026-12-28-12_55-OMM.kvn)
  and [TLE](orbits/2026-12-28-12_55-TLE.tle) are the AO-7 records from the
  [external AMSAT update](../../../../../update-satellite-predictions.sh)
  at 12:55 UTC. The OMM supplied the SGP4 trajectory.
  The ratio q = 1 − range_rate_km_s / 299792.458 multiplies the nominal
  downlink at each site. At CP the uplink center was divided by q. A used
  the center minus the audio reference for the USB dial and B used the
  center plus the reference for LSB. The rig polled meters less often
  than it updated tuning. The logged TX dials are a subset of requests.
* [Station recordings](station/recordings.tsv) are mono signed 16-bit
  little-endian PCM at 48 kHz. The nine IF files use the IC-7100
  [receive-only IF profile](../../../../../src/satellite/rig.cpp), nominal
  12 kHz IF. Their dial files contain Unix seconds at the tuning request,
  RF dial Hz and predicted elevation. Check IF orientation and residual
  frequency against actual features before assigning an RF frequency.
  The first tune precedes capture. This setup did not timestamp the ADC
  samples. Inspect [endings](station/if-endings.txt) before using lateB.
* The other twelve files are five-second USB-D **pre-key** observations.
  Names contain the planned opening in whole Unix seconds, except the
  direct equipment check. Their listed setup times precede audio. The
  [run table](runs.tsv) distinguishes checks, aborted openings and actual
  transmissions. Local receive files are not duplex recordings of our TX.
  The [half-second RMS values](analysis/station-checks.txt) are raw counts
  in nonoverlapping 24,000-sample blocks. The live check skipped the first
  0.6 s, then used 100 ms RMS and 10 Hz spectral bins. The rejected A3,
  B4, B5 and B6 each exceeded a 4:1 maximum/minimum RMS ratio. This ratio
  by itself does not identify traffic, interference or gain adjustment.

## Reconstructing SDR input

Use [native.tsv](analysis/native.tsv) for the actual receiver windows,
[search.tsv](analysis/search.tsv) for the wider diagnostic and
[failed-channel-control.tsv](analysis/failed-channel-control.tsv) for
A3. The same station may have different prefixes in these tables. A few
milliseconds matter when comparing a timing search.

1. Take the first `bytes` audio bytes and independently the first `packets`
   timeline rows. They reconstruct the portion available when each search
   started, inferred from recorded decoded lengths and time estimates.
   When WV A4 at zero offset was being read, a further timing row became
   available. Its search uses 2,736,654 bytes and 2,600 rows. Use the
   retained `t0_unix_s` if reconstructing from the full file. Do not
   recompute the prefix epoch from the final file.
2. FW is raw signed little-endian 16-bit PCM. For ADPCM follow the
   [existing field reader](../../../../../tests/matrix_rs44_replay.cpp).
   Every 1,009-byte block begins with SYNC, index at byte 4 and signed
   little-endian predictor at bytes 6–7. Decode up to 1,001 bytes low
   nibble first. Reload the predictor and index but retain the previous
   step across blocks, initially zero. Count PCM samples as bytes / 2.
   For ADPCM byte count b use
   `2 × (1001 × floor(b/1009) + max(0, b mod 1009 − 8))`.
3. For each packet subtract its cumulative sample count divided by the
   stream rate R from its arrival seconds. Sort these estimates, take
   zero-based index floor(rows/100), then subtract 0.100 s for FW or
   0.170 s otherwise. This gives the estimated first sample time t0.
   Latency assumptions serve replay only. Use the most recent dial
   request whose command time plus 0.115 s has passed, or the first
   command before that. Interpolate the corresponding A or B track
   linearly at each sample.
4. Start at `lo = round((cut_unix_s − t0) × R)`. The native requests were
   44 s for short and 201 s for long profiles. Diagnostic requests used
   16 s for A4 and A3, 17 s for B8 and the native lengths for other runs.
   Limit count to the remaining original samples minus 128. For source
   indices lo−64 through lo+count+63 use phase zero initially, multiply
   sample/16384 by exp(i × phase), then add
   `2π × (dial − interpolated_downlink − center_hz) / R` to phase.
   Preserve phase across dial changes.
5. Produce complex samples at 8 kHz with the 96-tap two-phase FIR in
   the linked reader, adjusted to R. For output j, use input position
   `lo + j × R / 8000`. Take its floor plus k from −47 to 48. For
   u = k minus the fractional position, a = 2π × 1925 × u / R, the weight is
   `(3850/R) × sinc(a) × (0.42 + 0.50 cos(πu/48) + 0.08 cos(2πu/48))`,
   with sinc(a) = sin(a)/a and sinc(0) = 1. Only 12 kHz needs the half
   sample phase. Keep floor(count × 8000/R) outputs and normalize the
   entire excerpt to unit complex RMS. The [ID table](analysis/id.tsv)
   includes SHA-256 of each original diagnostic input as interleaved
   little-endian float32 real and imaginary values. Floating-point
   contraction and math library differences can change these hashes.
   All 53 inputs reproduced byte for byte on the field host.
6. Use the [pass receive plans](../../../../../src/gui/matrix/satellite_link.cpp)
   for NORAD 7530, selecting A or B explicitly. Set fill_pass true, the
   nominal uplink carrier and the word duration listed for the run. Use
   Public Amateur, FEC channel 0, satellite carrier tracking on, five quiet
   slots, keep_detector and track_helper off, default ClockSync. Set
   [receiver](../../../../../include/datapump/matrix/receiver.hpp) capture
   UTC to `cut_unix_s`. Push contiguous blocks of up to 16,000 samples.
   Do not insert zeros for missing field audio. All 55 native checks
   reproduced zero DATA and zero completions. The [two extra NM trials](analysis/alternate-centers.txt)
   used B8, +12,791 Hz, 44 s from 1798463942 and capture UTC shifted
   by −0.48333 or +0.48333 s after mixing.

## Positive controls for receiver development

The seven files in [reference](reference/) are **reconstructed stimuli**,
not microphone, RF monitor or satellite recordings. The original field
renderer recreated the logged parameters for each UTC opening after the
pass. The original playback buffer was not recorded independently. Retain
these exact known waveforms so future receiver tests can inject the same
phase transitions and keyed schedules even if the modem changes.

Each file is real mono signed 16-bit little-endian PCM at 48 kHz. For
an FSK-only injection take the first 245,760 samples for 5.12 s or
1,474,560 samples for 30.72 s. Exclude the trailing silence and Morse ID
from FSK power normalization. For calibrated noise comparisons measure
power in the same bandwidth and at the same point in both signal paths.
Do not infer a ground-station link budget from the digital counts.

The native [word context](../../../../../src/matrix/tone_observation.hpp)
used word 1004, the public opening ordinal and the selected profile.
[AudioWaveform](../../../../../include/datapump/matrix/modem.hpp) used
unit amplitude, the profile tone range centered at 1,500 Hz, scale 32,500
and 100 ms half-cosine edges on the entire data interval. The audio
reference was 1,515.625 Hz on A and 1,531.25 Hz on B. After 200 ms of
silence the station sent AB3PI at 3,200 samples per dot, three dots per
dash, one-dot element gaps and three-dot character gaps. Total post-DATA
length including trailing silence was 191,200 samples.

To reproduce the [clean control traces](analysis/reference.txt), mix at
minus the listed audio reference. At input index 6j sum the mixed
samples within ±40 indices, weighted by `0.5 + 0.5 cos(πk/41)` for
relative index k, clipped at file boundaries. Divide by 675,000. Put
the result four seconds into a **synthetic** zero buffer 201 s long at
8 kHz. Set the capture epoch to scheduled start minus exactly four seconds.
All seven controls produced 1004 and completed as `ab3pi`. The synthetic
tail tests control completion only.

## Candidate searches

The diagnostic compared each of 1,024 words at the known public opening.
It did not know which one would win. The operator knew the test text.
Scores are relative search statistics. Neither scores nor ranks are dB,
a calibrated false alarm probability or a substitute for a receiver decision.

| FSK seconds | Window / hop / FFT samples at 8 kHz | Center steps around each row | Time steps about nearest hop |
|---|---|---|---|
| 5.12 | 256 / 128 / 512 | −113…113 × 15.625 Hz | −32…32 × 16 ms |
| 30.72 | 512 / 256 / 1,024 | −224…224 × 7.8125 Hz | −14…14 × 32 ms |

Apply a `0.7 − 0.3 cos(2πi/window)` taper. For each frame take log(1 +
power/median) capped at 5 over bins ±118 or ±241 respectively. Within
each 96-frame block, center each bin and divide by its standard deviation
with variance floor 0.12, clipping to [−2.8, 4]. For stride = tone samples
/ hop, sum stride−1 frames per tone and divide by √(stride−1). Center
the position levels across tones available in the alphabet for each
interval, using zero for out-of-band levels. Sum the scheduled levels for
each word and divide by the square root of the sum of position variances.
Keep the best time and frequency per word. Residuals in the tables already
include the row center. [Drift trials](analysis/drift.tsv) for the long
profiles instead tested 1004 and 15 comparison words with 256/128/1,024
samples, slopes −32…32 Hz/s at 1 Hz/s and ±384 ms in 48 ms steps. They
summed normalized frames on the sloping track, dividing by √(contributing
frames) with more than 42% support. A large maximum can result from
searching more hypotheses.

## An impossible ID

Use the [NMw packet log](captures/NMw-01.tsv) with the B8 diagnostic at
+12,900 Hz. The expected Morse pattern after DATA plus 0.2 s had peak
correlation 0.667285 at +12,790.6 Hz and −0.483333 s. The diagnostic
compared the keyed dot pattern, omitting the final gap, with log power
in 400-sample tapered windows at 8 kHz, zero padded to a 1,024-point FFT,
bins ±196. It searched ±50 steps of 1/60 s, sampling one window per
dot at its midpoint. The [441 off-time comparisons](analysis/id-controls.tsv)
used the same search at nine centers in NMw, none scoring higher.
These trials overlap in frequency and time and the candidate was chosen
after many searches.

The first candidate sample was already at the station computer in packet
row **5702**, cumulative byte 6,050,426, at **13:19:11.437 UTC**.
[B8 playback](station/B8.txt) began no earlier than 13:19:06.220942.
Adding DATA and the gap puts the earliest possible ID at 13:19:11.540942,
about **104 ms later**. The packet arrived too early even before allowing
for audio buffering or propagation. This check compares two events on the
same host clock. It requires no claim about the remote receiver's UTC.

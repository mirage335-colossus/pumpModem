# Fast acoustic OFDM

The acoustic capacity waveform uses the native OFDM backend in
`src/fast/acoustic_ofdm.cpp` and shares the Fast source, line coding, LDPC and
outer-RS codec. Each coding cycle has fixed local geometry. Its
profile identity has an additional `/ofdm/v3` domain and binds the constellation,
code rate, interleave depth, 48,000 Hz processing rate, FFT size, cyclic-prefix
length, pilot stride, and lower/upper occupied-band parameters. Both peers must match these
settings. Single-carrier symbol rate, carrier, RRC rolloff, pilot spacing, and
marker spacing do not control this waveform. Training, tracking and
verification use legal points from the selected DATA constellation, with
quadrants drawn from a fixed public AES reference. The short marker uses 128
held-out verification bins. The unique marker uses the configured full
verification bank after acquisition. The final refresh position carries a
distinct legal-symbol terminator, followed by scored physical absence.

The current waveform repeats the first training block and copies the end of
each OFDM block into its cyclic prefix. These copies and the fixed public
reference symbols are part of the measured waveform. A requirement for
fresh ciphertext at every waveform position would require a new acquisition
and equalization design, with separate room and completion measurements.

The original nominal acoustic geometry is 16-QAM, LDPC 3/4, depth eight,
N32768/P4096, pilot stride sixteen, 500–18,000 Hz and amplitude 0.40.
The measured-room bulk default uses 4-QAM at depth four, stereo playback
and 70% TX volume. The original geometry's
11,947 active tones contain 747
pilots and 11,200 data tones. The prior wire format measured 38.80 kbit/s of
public source capacity with twelve data blocks and a refresh per steady cycle.
The present line coding changes cycle airtime. The previous 64-QAM preset
completed a 5 MB transfer, but later stationary-device tests reproduced an
interval-decoding failure. The [routing diagnosis](fast-acoustic-routing-diagnosis.md)
records that evidence and the more conservative default. Explicit 64-QAM and
stereo output remain available. Both peers must select the same QAM setting.
The waveform's startup and final silence remain significant for small files.

## Measured-room and strong-signal Auto

The room bulk profile estimates 16.75 kbit/s of steady encoded payload.
Its 85.33 ms prefix protects the useful FFT window from stationary echo.
For the **Room echo 0Hz 20ms** declaration, the receiver backs up half a
prefix from the strongest training arrival. If the path-delay span is `D`,
the FFT start is valid from `latest arrival − prefix` through `earliest
arrival`. Centering leaves at least `prefix / 2 − D` on each side, regardless
of which path is strongest. The admitted 40 ms after margin leaves 2.67 ms
for timing and filter support. This bound describes window placement.
Spectral nulls and changing paths still affect decoding.
[Room validation](validation.md#fast-acoustic-room-presets).

Outside the measured-room choice, **Speakers/microphone** Auto uses rate-8/9
LDPC at a declared 20 dB or higher in the 17.5 kHz reference band within the
nominal crystal envelope.
It keeps the 16-QAM constellation, FFT, prefix, pilots and interleave depth.
The margin-adjusted envelope is 100 ppm relative audio clock and 0.5°/√s
common phase diffusion, with zero separate RF offset or diffusion and zero
declared delay, Doppler or selective AM. Use matching presets at both ends.

Matched native transmit/receive trials used a 512 KiB pseudorandom XZ attachment
with private cryptographic verification at 48 kHz. Both rates recovered the
exact filename and contents after the terminal block and at least six seconds
of scored quiet at 23 dB flat and at 20 dB in two stationary echo channels.
The 20 dB cases used +100 ppm with an 8 ms +0.25 echo and −100 ppm with a
12.5 ms −0.30 echo and a three-second 0.65-to-1 gain ramp. A separate matched
run added seeded 0.5°/√s Wiener phase to the latter case and both rates passed.
Rate 8/9 also recovered the exact attachment in that channel using AMATEUR
zeros with Ed25519 authentication.
Airtime fell from 166.664 to 155.144 seconds, increasing delivered goodput from
25.17 to 27.03 kbit/s (+7.4%) on that attachment. At 17 dB the late-echo
case completed physically with eight uncorrectable LDPC frames at rate 8/9
and withheld the attachment. Rate 3/4 recovered it. Auto selects the higher
rate beginning at the measured 20 dB setting. These are seeded synthetic channels and room
motion, hardware clipping, and loss probabilities remain unqualified.

The current per-block tracking fits common gain, phase and timing. A moving
reflection changes the per-tone channel response too. At the default FFT
size and pilot spacing, the uniform pilot comb repeats a delay adjustment
after about 42.7 ms, compared with an 85.3 ms cyclic prefix. The current
receiver resolves a much smaller common timing search using its prior channel
estimate. A broader path tracker needs its own ambiguity and verification
checks. Super-nested pilot placement has shown delay-estimation gains for
sparse underwater channels, and shallow-water experiments have separately examined
differential OFDM with Doppler-aware resampling. Their channel model and
receiver differ from the Fast implementation. Declared diffuse channels
continue to use supported single-carrier profiles.
[Wan et al., sparse path estimation](https://mel2.xmu.edu.cn/member/upload_paper/202409161945280617.pdf) ·
[Shimomura et al., differential OFDM experiments](https://ken.ieice.org/ken/paper/20250624gckC/eng/).

## Fixed frequency and time geometry

An illustrative geometry is an 8,192-point real OFDM transform with 4,096 prefix
samples and a requested 500–18,000 Hz band. Positive-frequency bins run from
`ceil(low * N / 48000)` through `floor(high * N / 48000)`, inclusive. Their
negative-frequency conjugates produce real PCM. DC, Nyquist, and unallocated
bins are zero. This geometry has 2,987 active positive-frequency bins, with
centres from 503.90625 to 18,000 Hz. A complete physical block lasts 256 ms.

With requested pilot stride eight, every eighth active bin is a known pilot
from the configured QAM alphabet at this geometry. The effective stride is locally derived as
`max(2, min(requested_stride, floor(active_bins / 258)))`; smaller valid
bands use a denser comb to retain enough verification coordinates. Alternate
pilots serve independent purposes: 187 fit tracking parameters and 187 are
eligible for verification. The receiver selects 128 verification tones using
previously trained channel/noise quality. The 2,613 remaining bins carry
unit-average-energy Cartesian Gray QAM in increasing frequency order.

One fixed coding cycle contains `cycle_intervals(profile) * 2048` coded bits.
Those bits are packed continuously across data bins and OFDM blocks. The last
block discards only the mapper capacity beyond the locally fixed cycle size;
received lengths never select framing or completion. Unused bins carry known
pseudorandom points from the configured QAM alphabet. Unused bits of a partial
label are pseudorandom. Filling
them with identical corners was experimentally found to create clipping peaks.
There are no additional source intervals for this mapper fill. The source
callback may end only at a complete coding-cycle boundary.

PCM uses one fixed scale for all blocks: nominal RMS is `amplitude / 4.5` for
unit-energy symbols. This resembles the crest ratio of the channel sounder;
`amplitude` is not a guaranteed maximum sample magnitude. There is no per-block
normalization or hard clipping. Actual generated/captured peak measurements
remain part of live validation.

## Training, tracking, and likelihoods

The fixed startup contains 16 complete known blocks. The first two repeat one
training waveform to seed relative DAC/ADC sample-clock estimation. The next
13 use independently selected QPSK phases across all active bins. Training-only
phase, gain, and delay fits align those observations to the last fitting block
before per-bin channel and residual-variance estimation. Each aligned observation
is weighted by its squared relative gain, the inverse-variance weight under
stationary additive input noise. This avoids amplifying weak startup noise and
then giving it the same influence as a clearer block. With `w = |gain|²`, the
predictive variance estimate is `weighted_residual / 12 * (1 + 1 / sum(w))`.
The reference and all weights use fitting blocks 2–14 only.
Because gains are estimated and real noise can change with gain, this is an
approximate noise model; independent data-pilot residuals remain an additional
likelihood floor.
Independent phases expose residual inter-block
echo and signal-dependent error that identical training can conceal. The final
block verifies acquisition on 128 tones selected using the earlier channel/noise
estimate. Its other tones fit only common gain, phase and timing; all 128 marker
tones remain excluded from those fits and from channel fitting. This accommodates
startup gain settling without letting a marker fit itself. The previous receiver
checked the final block without that common correction and rejected noiseless
startup gain ramps above roughly 6 dB in a reproduced case.

The initial candidate comes from FFT correlation against the first training
waveform. Correlation proposes a candidate; it does not itself admit a stream.
The transform window starts up to one millisecond before the strongest
correlation peak, preserving almost all of the prefix for the measured causal
room response. The allowance clamps to available PCM when capture starts within
the first cyclic prefix; a complete first training body is still required.
This precursor allowance is a measured-path design choice, not a claim that
every room has the same delay distribution. Start reception before transmission:
later coding cycles do not repeat the acquisition preamble.

Every data block fits common gain, phase, and phase-versus-frequency timing
correction from its tracking pilots. The timing search now covers ±24 samples
(±0.5 ms at 48 kHz), using a 0.15-sample grid before subgrid refinement; the
previous ±6-sample search could lose a continuing signal after a timing change.
The independent verification pilots then score presence against the existing
channel estimate. Acquisition still permits at most 16 disagreements among
256 signs. Once acquired, maintenance at the established block ordinal permits
at most 32, retaining the same residual-energy guard. This maintenance check
does not search for another boundary or fit its verification tones. Only an
admitted observation may update timing or the channel estimate. The clock loop
updates the sample grid, using 32-tap windowed-sinc interpolation. Full sampled
tests recover exact 16-QAM bits at ±100 ppm relative clock error.

One full-band known channel-refresh block precedes each coding cycle after the
first. Its presence is checked against the **previous** channel estimate before
its known symbols update all frequency bins. The gain-aligned prior estimate
receives weight 0.75 and the new measurement weight 0.25: replacing the averaged
estimate with one noisy block degraded held-out live recordings. It carries no
source bits. This
prevents a channel fit from making its own verification word pass. Refresh is
needed because the measured speaker/microphone frequency response changed
enough over tens of seconds to defeat a one-time estimate.

Reduced-SNR Auto presets now cap interleave depth to keep the refresh interval
near the nominal 13-block, 9.984-second interval where one LDPC frame permits it.
Auto 6, 3 and 0 dB use depths four, two and one respectively, giving refresh
intervals of 9.984, 9.984 and 10.752 seconds. Still narrower depth-one presets
can take longer. The nominal Auto 13 dB setting remains unchanged, and manual
depth eight remains available. These depth changes alter local coding geometry;
restart both peers with the updated application and reselect matching Auto
settings. The [OFDM recovery diagnosis](fast-acoustic-ofdm-recovery.md) records
the reproduced failures, verification and throughput costs.

The soft demapper uses separable Gray-PAM max-log distances. A deeply faded bin
has low confidence through its frequency-dependent channel/noise normalization.
Residual noise is estimated in received-bin units from nearby independent
tracking pilots, then divided by channel power; the original global normalized
floor produced overconfident errors in deep fades. Training variance supplies
a lower bound. These are frequency-dependent likelihood estimates;
the plotted unweighted constellation EVM can be dominated by a few deep nulls
and must not be presented as hardware SNR or Shannon capacity.
The GUI samples across each new OFDM observation batch; retaining only the
last 512 ascending-frequency bins previously biased the plot toward the top
of the occupied band. Retained observations are labeled **Last RX** after
two seconds of further PCM without new points.

## Exact duration and bounded reception

Let `C` be the number of complete coding cycles, `B` the number of data blocks
per cycle, `N` the FFT size, and `P` the prefix size. For nonempty input the exact
generated sample count is:

```
(16 + C*B + C - 1) * (N + P)
```

For an empty interval source it is zero. The steady coded-bit rate includes
cycle rounding and refresh: `cycle_bits * 48000 / ((B+1)*(N+P))`. Increasing FFT
size does not necessarily improve this rate: whole-cycle mapper rounding and
refresh overhead can outweigh the lower prefix fraction. The exact modem
estimator is authoritative; single-carrier baud arithmetic does not apply.

The receiver ingests bounded chunks even when a caller supplies a whole file.
It retains only bounded acquisition history, one fixed coding-cycle buffer,
and unresolved intervals covering the finite absence window. Every complete
2,048-bit interval is delivered as soon as its fixed coordinates are available.
After a missing block, timed unknown intervals are queued and delivered only
if a later independently admitted block returns. Pending terminal absence is
discarded rather than emitted as fictitious coding cycles.

Only complete scored physical blocks contribute to absence. The receiver waits
for the entire `N+P` duration, and requires consecutive failed durations of at
least six seconds. EOF, cancellation, successful LDPC correction, the final
source flag, and a verified digest never manufacture physical completion.
Transmitters append enough silence for those complete blocks, including the
allowed sample-clock range and FFT-window offset. `end_silence_samples()` is
shared by live playback, WAV output, and the estimator; the old fixed 6.25-second
tail was insufficient at some valid large-block geometries. Production acoustic
capture has a fixed four-second queue for parallel LDPC cycle decoding. An
overrun explicitly fails the transfer rather than deleting sample time.

`tests/test_fast_acoustic.cpp` covers delayed echoes, sample-clock mismatch,
exact coded recovery, mapper peak control, false training candidates, noise,
startup gain settling, capture offsets within the first prefix, bounded
large-input handling, and EOF/physical-end behavior. The
[reception diagnosis](fast-acoustic-reception-diagnosis.md) records the
before/after regressions and real-device checks.

## Integrity scope

The provisional acquisition signature is 256 held-out QPSK signs with at most
16 errors, plus a residual-energy guard. Established-cadence maintenance uses
the same number of signs and guard with at most 32 errors. Under a conditional
independent-fair-sign model, these are respectively approximately `2^-172.84`
and `2^-120.36` per check; neither is an unconditional receiver-wide claim.
The earlier acquisition aggregate calculation does not apply to maintenance.
The conditional model, search accounting, limitations of a receiver-wide
false-lock claim, and the unchanged separate 256-bit protection of accepted
coding cycles are specified in
[the integrity analysis](fast-capacity-integrity.md). Correlation or LDPC
success alone is not an accepted byte-boundary guarantee.

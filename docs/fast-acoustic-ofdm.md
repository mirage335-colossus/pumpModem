# Fast acoustic OFDM

Fast uses continuous OFDM blocks with one legal point from the selected QAM
constellation on every active subcarrier. The transmitter emits each transform
once. The receiver uses overlap equalization on adjacent received blocks to
handle linear convolution. Receive equalizer memory changes local processing
support and leaves the transmitted block length and peer identity fixed.

## Frequency and time geometry

The native backend in `src/fast/acoustic_ofdm.cpp` shares Fast's source
protection, line coding, LDPC and outer Reed–Solomon codec. The profile binds the
48 kHz nominal sample rate, FFT size, occupied band, pilot geometry,
constellation, coding and training duration. Both peers use matching local
waveform settings. Positive-frequency bins run from
`ceil(low * N / 48000)` to `floor(high * N / 48000)`. Their negative-frequency
conjugates produce real audio. DC, Nyquist and bins outside the band are zero.
An active tile always lasts `N / 48000` seconds.

A locally selected pilot comb uses effective stride
`max(2, min(requested_stride, floor(active_bins / 258)))`. Alternate pilots
fit the common gain and timing or independently verify them. A short marker
uses 128 held-out tones. The Unique setting uses the configured full bank.
The transmitter masks DATA labels after coding. Unused mapper and label
positions carry fresh addressed fill. Training, timing, refresh and
termination use the full configured QAM alphabet.

The independently generated opening lasts at least the minimum training
duration, rounded to whole tiles. A bounded clock search or an explicit
local file epoch identifies its reference sequence. The next tile carries
the fixed masked physical nonce, spread across DATA bins. That nonce derives
the subsequent DATA and reference context before the first source label.
[Fast waveform and encryption](fast-mode.md#nonrepeating-waveform-and-outer-encryption).

The transmitted PCM uses one scale with nominal RMS `amplitude / 4.5` for
unit-mean constellation energy. Transient peaks can exceed that RMS, and TX
headroom depends on the audio device. [Acoustic routing measurements](fast-acoustic-routing-diagnosis.md).

## Receiver overlap and tracking

Correlation proposes an opening arrival. Distinct opening tiles fit relative
sample-clock drift. A later tile is held out for verification. The proposed
arrival may be a strong reflection, so the fit allows precursors within the
local receive support. It estimates linear convolution on three known
adjacent tiles. A nearly flat path can use a one-tap fit when that model
explains the measured waveform. Other paths use a bounded dense frequency-
domain least-squares fit. The configured sample-clock and spread envelope
remains an admission bound.

The receiver forms a regularized inverse from the fitted response and
retains the center of each overlapped receive window. The spectrum reflects
the combined channel and receive filter. Calibrated per-tone noise and the
residuals of nearby timing observations limit soft confidence in deep
spectral nulls. No additional transmitted equalization segments are needed.
After acquisition, sufficiently reliable ciphertext decisions can update the
linear response. The receiver estimates from two verified DATA tiles and
checks the improvement on a disjoint third tile before accepting an update.
A failed fit leaves the last accepted response in place.

The measured-room Auto profiles use 4-QAM and a nominal 4,096-sample receive
memory. At 48 kHz, the short profile uses 4,096-sample blocks and 11.71875 Hz
spacing. The bulk profile uses 32,768-sample blocks and 1.46484 Hz spacing.
A declared Doppler width after margin must be smaller than the spacing, and
the existing QAM geometry screen additionally requires at least five symbols/s
per hertz of effective Doppler width. The delay-spread screen evaluates symbol
duration and receive equalizer support separately. Current OFDM qualification
admits stationary propagation only. The bulk
**Room echo 0Hz 20ms** declaration admits 40 ms of stationary differential
delay after margin under the configured oscillator bounds. This is a declared
limit for the selected geometry. It does not describe a recovery guarantee in
moving or changing rooms. Earlier 85.33 ms copied guards, rates and room
success counts describe the preceding waveform. [Room baseline and experiments](validation.md#fast-acoustic-room-presets).

Published work on sliding-window equalization and independent overlap
support motivates the receive technique and its holdouts. Static path
estimation does not by itself establish performance under moving reflections.
Underwater sparse pilot and Doppler-resampling studies use different channels
and waveforms. [Overlap equalization](https://kazunorihayashi.github.io/paper/jssc2008.pdf),
[Wan et al., sparse path estimation](https://mel2.xmu.edu.cn/member/upload_paper/202409161945280617.pdf),
[Shimomura et al., differential OFDM experiments](https://ken.ieice.org/ken/paper/20250624gckC/eng/).

Parallel FSK groups have a separate 31.25 Hz tone grid determined by the
existing 32 ms FSK symbols. Their possible packing and power tradeoffs are
recorded in the [parallel FSK appraisal](../_ref/algorithms-fastModem/fast-diffuse-fsk-policy.md#parallel-copies-of-the-fast-tone-alphabets).

## Duration and physical completion

For `C` complete coding cycles and `B` DATA tiles per cycle, the emitted
length is `(training_tiles + 1 + C*(B+1))*N` samples. The single tile after
training carries the nonce. Between cycles the extra tile carries a refresh.
After the last cycle it carries the terminal. With
no source interval, the emitted length is zero. The source airtime estimator
also charges the physical quiet observation tail and the actual encoded
source geometry. A 2,048-bit interval enters the codec at its fixed local
positions. Erasures become committed only with independently verified
continuation or termination. Holding them does not grow PCM retention with
unscored silence.

The receiver verifies the terminal on held-out tones at the scheduled
position. It then scores at least six consecutive seconds of raw received
quiet after allowing for delayed energy. Quiet is scored before echo
equalization. EOF, a source flag, FEC success and authentication cannot
manufacture physical completion. The existing complete-source integrity
checks apply after the physical evidence. Conditional ideal-channel marker
calculations do not establish a receiver-wide false-alarm probability.
[Integrity analysis](fast-capacity-integrity.md),
[previous acoustic reception diagnosis](fast-acoustic-reception-diagnosis.md),
[previous OFDM recovery tests](fast-acoustic-ofdm-recovery.md).

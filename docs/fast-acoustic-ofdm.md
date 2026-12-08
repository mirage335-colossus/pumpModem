# Fast acoustic and cable OFDM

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
conjugates produce real audio. The mapper sets DC, Nyquist and bins outside
the band to zero. An active tile always lasts `N / 48000` seconds.

### Uniform loading for Short Auto

Stationary Speakers / mic · short Auto at 22 dB and above uses the same
4-QAM constellation, tone power, symbol rate and common codec across its
500 Hz–18 kHz nominal band. Each DATA carrier carries coded bits from the same
interleaved RS/LDPC stream. The common symbol rate follows the OFDM
geometry and its declared-spread limits.

The fixed Short mapping distributes two observations of every coded label
across DATA carriers and tiles. In the default 8,192-point geometry, each
pair uses different tiles and tones separated by at least 8.73 kHz. The
transmitter masks each occurrence independently at its physical address.
Unfilled positions use fresh addressed fill. The receiver adds the
per-tone soft evidence before the existing LDPC and RS decoding. A lost
observation contributes zero evidence. The common modulation and coded
stream apply across the band, with one physical schedule in the waveform
identity. [Frequency-diversity combining](https://doi.org/10.1587/transcom.E94.B.194).

This design follows the fixed, low-cost permutation structure used by
OFDM standards. IEEE 802.11a permutes coded bits across subcarriers and QAM
bit positions. Optimized BICM interleavers can further affect performance
in selective channels, so a deterministic permutation is not a guarantee
against arbitrary spectral erasure.
[IEEE 802.11a interleaver](https://pdos.csail.mit.edu/archive/decouto/papers/802.11a.pdf#page=25),
[BICM-OFDM interleaver optimization](https://doi.org/10.1109/WCNC.2014.6952165).

Measured playback response depends on the device. A study of a particular
laptop measured useful output well above 8 kHz, with declining response
through the upper audio band. That supports using the available spectrum
without assuming that every speaker and room has the same response.
It does not establish a minimum level for arbitrary speaker/microphone
systems. [Wöstmann et al., 2022](https://doi.org/10.3758/s13428-022-01859-8).
The preceding room measurement found substantially lower energy above 4 kHz
on its specific route. Both observations motivate per-tone channel and
noise estimation at the receiver.

The ordinary 2,048–32,768-sample geometries use a pilot comb with effective stride
`max(2, min(requested_stride, floor(active_bins / 258)))`. Alternate pilots
fit the common gain and timing or independently verify them. A short marker
uses 128 held-out tones.
The transmitter masks DATA labels after coding. Unused mapper and label
positions carry fresh addressed fill. Training, timing, refresh and
termination use the full configured QAM alphabet.

The independently generated opening lasts at least the minimum training
duration, rounded to whole tiles. A bounded clock search or an explicit
local file epoch identifies its reference sequence. The ordinary larger FFT
geometries carry the fixed masked physical nonce in one tile. The long-delay
geometry uses six tiles for nonce diversity. The 768-sample geometry
spreads it over three tiles inside each acquisition bank. The nonce derives
the subsequent DATA and reference context before the first source label.
[Fast waveform and encryption](fast-mode.md#nonrepeating-waveform-and-outer-encryption).

Eligible stationary acoustic 4-QAM and cable QAM profiles use the RS(80,20)
physical nonce in one tile. The 640 coded bits consume 320 labels at 4-QAM
or 54 labels at 4096-QAM. Those labels are distributed across the DATA-tone
bank with up to eight observations, depending on the available bins. The
full-band Bulk acoustic and cable OFDM geometries each have eight. Each
observation is masked at its own physical
nonce-domain address. At least half the DATA bins remain as known fill for
independent alignment verification. The receiver combines the soft evidence
before decoding. Interleaved profiles use pilot residuals to weight nonce
decisions by frequency. The longer code occupies tones previously used as
fresh fill.
The bounded erasure search ranks bytes by reliability and checks the
nonce credential on each candidate. The 60-byte parity budget permits up
to 60 erased bytes or 30 unknown byte errors. Mixed cases obey
`2 × unknown errors + erasures ≤ 60`. The search reuses the routine used for
parallel FSK. Eligible profiles with insufficient tones for the longer code
use RS(60,20). The waveform identity binds the selected width and, for the
diverse format, the observation count and schedule version. Both endpoints
must use matching updated builds.
[Generalized minimum-distance decoding](https://ocw.mit.edu/courses/6-451-principles-of-digital-communication-ii-spring-2005/98d941477ffc7844265386221faea802_chap6.pdf#page=16).

The transmitted PCM uses one scale with nominal RMS `amplitude / 4.5` for
unit-mean constellation energy. One symmetric, 193-tap Blackman-windowed sinc
pulse shapes the addressed stream from the first opening tile through the
terminal. The filter uses 100 Hz guards outside the lowest and highest active
tones. The same pulse applies to the real and analytic output, including tile
joins, with zero extension at the ends of the finite burst. Transient peaks can
exceed the nominal RMS and audio headroom depends on the device. [Acoustic routing measurements](fast-acoustic-routing-diagnosis.md),
[OFDM pulse-shaping analysis](https://doi.org/10.1186/s13638-024-02370-8).

## Receiver overlap and tracking

For the larger FFT geometries, correlation proposes an opening arrival. Distinct opening tiles fit relative
sample-clock drift. A later tile is held out for verification. The proposed
arrival may be a strong reflection, so the fit allows precursors within the
local receive support. It estimates linear convolution on three known
adjacent tiles. A nearly flat path compares a one-tap fit with the known
transmit pulse. When the pulse fits better, the inverse is regularized at its
stopband nulls before the overlap window is truncated. Other paths use the
bounded frequency-domain least-squares fit. The configured sample-clock and
spread envelope remains an admission bound.

The receiver forms a regularized inverse from the fitted response and
retains the center of each overlapped receive window. The spectrum reflects
the combined channel and receive filter. Calibrated per-tone noise and the
residuals of nearby timing observations limit soft confidence in deep
spectral nulls. Stationary acoustic 4-QAM DATA uses nearby held verification
tone residuals in place of a single full-band training-residual floor. Their
variance factors assume independent complex-Gaussian residuals; correlated
interference, marker selection and non-Gaussian noise do not have a universal
95% guarantee. A narrow interferer between held tones, particularly one
starting after the opening, can remain underrepresented. Nonce and other
constellation decisions retain their existing variance policy. No additional
transmitted equalization segments are needed.
After acquisition, sufficiently reliable ciphertext decisions can update the
linear response. The receiver estimates from two verified DATA tiles and
checks the improvement on a disjoint third tile before accepting an update.
A failed fit leaves the last accepted response in place.

For declared motion, short blocks let the receiver estimate a fresh complex
response from the existing addressed tracking tones on each block. Separate
tones verify that response before the nonce, DATA, or terminal is accepted.
The clock servo compares verified spectra when their relative response stays
coherent. In the absence of verified tracking, raw in-band activity can keep
the consecutive loss-of-lock timer from advancing. The transmitted block and
keystream addressing follow the same rules described above.

## Timing selected by declared spread

The measured-room Auto profiles use 4-QAM and a nominal 4,096-sample receive
memory and a nominal 500 Hz–18 kHz band. At 48 kHz with no declared spread,
the short profile uses 8,192-sample blocks and 5.859375 Hz spacing. The bulk
profile uses 32,768-sample blocks and 1.46484 Hz spacing. The 768-sample moving
geometry also spans 500 Hz–18 kHz for both acoustic profiles.
[Acoustic passband qualification](validation.md#fast-acoustic-18-khz-band).
A declared Doppler width after margin must be smaller than the spacing, and
the existing QAM geometry screen additionally requires at least five symbols/s
per hertz of effective Doppler width. Symbol duration must also be at least
twice the effective delay. The delay-spread screen checks receiver support
separately. The table gives delay and Doppler limits after the selected spread
margin. The oscillator and sampled-band checks also apply.

| Acoustic profile | Delay | Doppler width | FFT samples | Tone spacing | Receive memory |
| --- | ---: | ---: | ---: | ---: | ---: |
| Short, stationary | 2 ms | 0 Hz | 2,048 | 23.44 Hz | 256 |
| Short, stationary | 4 ms | 0 Hz | 2,048 | 23.44 Hz | 512 |
| Short or bulk, stationary | 12 ms | 0 Hz | 8,192 | 5.86 Hz | 2,048 |
| Bulk, stationary | 40 ms | 0 Hz | 32,768 | 1.46 Hz | 4,096 |
| Short or bulk, moving | 2 ms | 0.5 Hz | 4,096 | 11.72 Hz | 256 |
| Short or bulk, moving | 2 ms | 1 Hz | 2,048 | 23.44 Hz | 256 |
| Short, moving, dense pilots | 3 ms | 1.5 Hz | 4,096 | 11.72 Hz | 512 |
| Short or bulk, HF Moderate | 7.5 ms | 12 Hz | 768 | 62.5 Hz | 360 |
| Short or Bulk, dense long-delay pilots | 42 ms | 0.60 Hz | 8,192 | 5.86 Hz | 4,096 |

Moving Short at 3 ms and 1.5 Hz uses the stride-2 pilot comb and interleaves eight LDPC
codewords. Auto checks the two preceding moving configurations first. This
denser pilot grid tracks a longer delayed path and deeper interleaving
spreads the remaining errors over more codewords.

The 768-sample mode uses a full channel-estimation tile for every two DATA
tiles. It jointly equalizes adjacent blocks and checks separate timing tones
on each DATA tile. Its preamble has independently addressed acquisition banks
and a protected nonce spanning three tiles. The opening fit starts with up
to four moving paths. If it fills that budget and fails independent
verification, it retries the same bounded observation with up to eight
paths, then up to sixteen with a lower path-discovery threshold. A separate
stationary fit covers stable room reflections. All fits reserve the same
opening symbols and the same thresholds for independent verification.
Dense fits use earlier training tiles to give clock calibration a longer
baseline across the same transmitted preamble.
[HF Moderate validation](validation.md#fast-hf-moderate-on-speakers-and-microphone).

The table lists supported OFDM geometries. With the Tested reference and
OFDM Auto, both acoustic profiles use dense long-delay OFDM for HF Typical
and parallel FSK for EME Focused, HF Moderate and Aurora Best. At HF Common,
Short uses parallel FSK and Bulk uses compact tracked 125-baud 4-QAM.
The 768-sample QAM receiver fits up to 7.5 ms of path spread and the
measured room energy spans 20 ms. The 768-sample choice remains available
explicitly for compatible declarations.
[Room and model outcomes](validation.md#fast-short-acoustic-hf-typical-and-hf-moderate-retest).

Auto considers the earlier geometries from 20 dB Expected SNR for Short and
25 dB for Bulk in the original 17.5 kHz acoustic reference band. The
768-sample geometry starts at 22 dB for Short and 25 dB for Bulk. The ordinary
spread schedules use at least 40 seconds before DATA. The compact Short
long-delay geometry below meets a three-second pre-DATA floor. Both peers
select the timing and memory geometry before transmission.
The acoustic GUI includes **Acoustic worst 0.5Hz 35ms** for the dense
long-delay geometry. The CLI can still specify stationary delay in
milliseconds. The earlier Room Echo tests record their original settings.
[Bulk room verification](validation.md#bulk-acoustic-suite-and-long-payloads).

Published work on sliding-window equalization and independent overlap
support motivates the receive technique and its holdouts. Static path
estimation does not by itself establish performance under moving reflections.
Underwater sparse pilot and Doppler-resampling studies use different channels
and waveforms. [Overlap equalization](https://kazunorihayashi.github.io/paper/jssc2008.pdf),
[Wan et al., sparse path estimation](https://mel2.xmu.edu.cn/member/upload_paper/202409161945280617.pdf),
[Shimomura et al., differential OFDM experiments](https://ken.ieice.org/ken/paper/20250624gckC/eng/),
[Zou et al., comb-pilot mobile acoustic channel estimation](https://doi.org/10.3389/frcmn.2024.1465902).
Finite pilot windows can cause aliasing even at similar delay–Doppler
products. The separate delay and Doppler limits therefore both matter. The
other moving FFT geometries above 768 samples fit a diagonal frequency
response to each block. The
768-sample receiver uses adjacent time-domain tiles to model intersymbol and
intercarrier interference. At HF Moderate, the 1.20× checks cover 7.2 ms and
12 Hz, including independent four-ray fading and signed clock offsets near
120 ppm. A Short case with eight independently fading equal-power rays
passed at 7.19 ms, 12 Hz and a modeled 20 dB with 22 dB configured. That
measures the noise reserve in this fixture. Auto uses the selected Expected
SNR directly.
[Gong et al., finite-window channel estimation](https://arxiv.org/abs/2408.09381),
[Ma et al., delay–Doppler-aided OFDM](https://arxiv.org/abs/2508.04253v2).

### Short stationary OFDM with band-loss reserve

The Generous selector fits the stationary pilot comb and occupied band to
the per-tone error budget. With `N` active bins and pilot stride `s`, the
receiver has `floor((N + s − 1) / (2s))` held verification tones. A single
contiguous missing band of `L` rounded-up bins can take at most
`ceil(L / (2s))` of them. The selector preserves at least 128 held tones
and charges the complete band loss against the capacity and code-rate
screens. It evaluates the held tones at their own SNR. Their transmit
power is independent of the bins that the receiver loses.

When it needs a different comb, it compares feasible pilot strides and
keeps the fewest DATA tiles per coding cycle. At equal rate it uses the
narrowest band, starting at the existing lower edge. This increases
energy per active bin on the measured acoustic path. For Short at 10 dB
Generous with no declared spread, that calculation can retain at least
131 held tones with 1,317 active bins and stride three, including the
40% localized loss. The receiver still verifies the independently masked
nonce and decodes the same code stream. Interference distributed over
the verification comb can erode more evidence than a single band loss.
Finite-grid pilot studies also find boundary effects under correlated
fading. The held-tone count is a geometry check, and receiver holdouts
exercise the ability to decode at those finite boundaries.
[Yu, Gong and Lai, finite-block pilot design (2026)](https://arxiv.org/abs/2605.02213).

### Acoustic worst long-delay geometry

**Acoustic worst 0.5Hz 35ms** selects the long-delay OFDM geometry on both
speaker/microphone profiles with OFDM Auto at their 22 dB Short and 25 dB
Bulk Tested references in 17.5 kHz. The Short 10 dB Generous choice uses
the 0.5–11 kHz nominal band to put more energy into each active tone.
Tested, Baseline, and 20 dB Short use 500 Hz–18 kHz. All use prefix-free
4-QAM with uniform tone energy and block rate.
The fixed 8,192-sample transform at 48 kHz gives 170.667 ms tiles and
5.859375 Hz tone spacing. At the 1.20× spread margin, the effective delay
`D = 42 ms` and width `B = 0.60 Hz` require `3 ≤ R ≤ 11.905` symbols/s per
tone under `5B ≤ R ≤ 1/(2D)`. The selected rate is 5.859375 symbols/s per
tone, with spacing 9.77 times the effective Doppler width.

The fast Short long-delay waveform sends 12 training tiles and six keyed
nonce tiles before DATA, for 3.072 seconds of initialization. Its coarse
timing scan can nominate an independent pair at tiles 0, 2 or 6 of the
training sequence. The last tiles verify the fitted channel on held tones.
The nonce tiles have their own held timing references and continue to
exercise the servo before DATA. Bulk uses its longer settling policy for
sustained transfers.

The short schedule is available from 35 ms of declared, search-margined delay
within the existing long-delay aperture. Milder spread presets keep their
qualified waveforms. The compact cycle uses the existing 48-label Arbitrary line-code layout.
It fits two 1,944-bit LDPC frames into two 2,048-bit physical intervals and
keeps four independently masked observations of each coded label. The
17.5 kHz waveform uses 12 DATA tiles per cycle. A Short Generous profile
can use the compact schedule when at least two of its four frequency
observations survive the rounded loss and the remaining marker, code and
energy checks pass. The 10 dB choice retains 1,075 of 1,792 active tones
after its modeled 40% loss and uses 19 DATA tiles per cycle. The Bulk
selector retains its extended settling and coding schedule. Both endpoints
using the compact 10 dB selection need its updated waveform schedule.
[Short latency validation](validation.md#fast-acoustic-worst-short-message-latency).

At the Tested reference, Short Auto gives the larger aperture priority for
slow, delayed paths within its Doppler bound. For example,
Sub9 Worst has a 5 ms declaration and 0.05 Hz Doppler width. Its previous
moving geometry fitted up to 7.5 ms, leaving little allowance for the
room beyond the spread declaration. The longer geometry spans the room
and declared delayed paths while remaining inside the rate bounds. If
the full band misses the Generous power budget, Short tries the narrower
band with the same receiver, rate bounds, and surviving-marker checks.

For a rectangular tile, Doppler alone spreads at most
`π²(B / Δf)² / 12` of mean power out of a tone when `B` is twice the
centered RMS Doppler width. This follows by averaging the loss of the
matched tone response over the Doppler spectrum and bounding
`1 − cos(x) ≤ x²/2`. At the margined Acoustic Worst width, the bound is
0.86%. At the Sub9 Worst width it is 0.0086%. The delay aperture and
equalizer handle separate interference from adjacent tiles. A deep fade
can still erase particular observations. [Robertson and Kaiser, Doppler
interference model](https://elib.dlr.de/22625/1/ETT.pdf).

The rolling coarse scan uses `min(0.012, 24/K)` as the squared-correlation
floor for acoustic long-delay 4-QAM with `K` active bins. This gives about
0.00804 in the full band and retains 0.012 in the narrower acoustic band.
Conditioned on a fixed captured window, the `2K` independent keyed
quadratures give a one-lag wrong-reference tail bounded by `2 exp(-K r²)`
in the reference model at squared correlation `r²`. An adjacent,
independently addressed tile corroborates the lag. Held opening symbols
and the protected nonce still verify lock. The floor improves acquisition
when energy is distributed among many weak paths, without extending the
lookup interval or adding FFTs. The one-lag bound is a nomination design
criterion, separate from complete-receiver false-lock qualification.

The receiver fits the channel on even-numbered bins, spaced 11.71875 Hz.
This comb gives an 85.333 ms unaliased delay aperture. The receiver starts
near the strongest opening arrival, then uses the middle of the significant
delay energy measured on two known preamble tiles before the last three
opening checks. It bounds the shift by
21.333 ms and requires the shifted aperture to retain the estimated energy.
The 4,096-sample receive memory covers about 42.667 ms on either side of the
selected center. The per-tile overlap inverse reduces interference between
adjacent tiles and within each tile. The receiver predicts the resulting
channel by multiplying the fitted channel response by the truncated inverse.
This preserves the tap regularization when computing symbol confidence.
Alternating odd bins carry timing observations or DATA. The receiver uses
separate timing tones for noise calibration and sign verification, with
clock fitting restricted to the tracking bank. Every
coded DATA label is observed on four equally spaced carriers with times
staggered across the coding cycle. All four carry the same modulation and
code under independent masks. The receiver combines their soft evidence
and uses separate timing observations to limit confidence in weak or
distorted bands.

Long-delay acoustic opening tiles can verify any of their known tones
outside the tracking and noise banks. The receiver ranks those witnesses
using its channel prediction, as it does for the terminal. DATA still
uses its dedicated held timing tones. For DATA equalization, both acoustic
profiles can also use the preceding raw pilot estimate from an adjacent
tile that passed held timing verification. The existing delay fit aligns
it within four samples, and the receiver uses it only above a squared
pilot coherence of 0.10. The current estimate supplies 60% of the blended
response. The oscillator servo uses the raw current estimate. The inverse
uses a 17-sample local delay-domain power average as a lower estimate of
tap power while retaining stronger individual taps. This window spans
0.35 ms at 48 kHz. The DATA prior applies only when the raw fit's
RMS residual on the separate noise bank reaches 10% of its predicted
RMS signal on that bank. Low-residual fits keep the ordinary
single-tile inverse.
Both acoustic long-delay profiles bound the overlap inverse before
truncation using the larger of the measured noise term and 0.001
times the fitted peak channel power. This limits ringing from
near-nulls on clean paths. Symbol confidence uses the measured noise
and the resulting inverse weights.
No earlier observation contributes after a tile gap. The nonce, frame
refresh and terminal retain their own current-tile fits. At the expected
terminal coordinate the receiver can also use the raw-tile fit when it
passes the stricter 16-of-256 sign limit and its held residual power is
under a quarter of the predicted signal. This allows clean paths to
verify the addressed terminal without noise amplification by the inverse.
[Dense-path validation](validation.md#dense-path-receiver-follow-up).

If a single strong opening tile is unavailable, two independent held tiles
can corroborate the same candidate. The acoustic equalizer also combines
sign counts from two or three individually qualified held tiles at that
origin. Each tile must pass its residual test and its weak sign limit. The
combined fair-sign bound budgets the three possible pairs and one triple
against the existing two-tile bound. Nonce verification still evaluates
the six addressed nonce tiles. These checks use held marker tones outside
the tracking and noise fits.
[Short low-SNR validation](validation.md#acoustic-worst-at-10-db-generous).
Pilot-grid sampling and prefix-free interference analysis motivate this
geometry. Finite-band observation, Gaussian Doppler tails, and individual
path strengths still affect reception.
[Hoeher, Kaiser and Robertson, two-dimensional pilot sampling](https://www2.spsc.tugraz.at/people/franklyn/ICASSP97/pdf/scan/ic971845.pdf),
[Cruz-Roldán et al., intersymbol and intercarrier interference](https://arxiv.org/abs/2012.04527).

The receiver searches a second pair of adjacent opening tiles in the same
rolling FFT window when the first pair does not correlate. With the second
pair it estimates timing and delay center from those tiles, then verifies
independent later tiles before trying the nonce. This gives a brief early
fade another chance within the existing preamble. The first two pairs use the
same timing and marker thresholds.

On Bulk's 16-tile long-delay training schedule, a third pair begins at
an offset of eight tiles. The receiver checks it once per input tile using
the same adjacent-pair test, leaving at least three later held tiles for
channel verification. The additional pair covers an early fade through
both original pairs within the existing preamble.

Stationary Bulk OFDM also checks the second independently masked pair if
the first pair is unavailable. Its fallback scans each input offset once
by using every other half-tile step. Both scans reuse the input transform.
After either pair, the receiver estimates clock drift from the remaining
training tiles and keeps the last tile independent for verification before
decoding the nonce. After the nonce tile passes its timing gate, the receiver
uses bounded generalized minimum-distance decoding of the selected RS nonce
word and checks its credential before accepting it.

Stationary Bulk and applicable Short 4-QAM can also correct a sample-origin
step at the last held opening tile or at the nonce tile. They use the same
bounded offset fit as
the frame marker, with a range of up to 4,096 FFT samples in either direction.
Each fit uses the current tile and reserves separate tones for verification.
For a nonce retry, only the addressed timing and fill tones participate in
alignment. The original timing checks and nonce checksum authorize the
new origin before DATA starts at the fitted clock rate. This lets the
receiver distinguish delays that produce the same phase on its regular
timing comb. The preamble and on-air format keep their existing schedules.
[Mostofi and Cox, sensitivity of OFDM channel estimation to timing](https://web.ece.ucsb.edu/~ymostofi/papers/ToWC-05-900_final.pdf).

The stationary interleaved 8,192-point 4-QAM receiver also checks for
sample-origin changes during DATA. When a correction verifies, it re-reads
the current tile only when the entire shifted aperture is captured and
independent timing symbols confirm it. Otherwise it leaves that tile as
erasures. This path adds 1,024 samples of DATA read-ahead and retention at
48 kHz. It applies to both acoustic profiles using this waveform.

The fixed preamble carries the RS(80,20) physical nonce on six independently
masked tiles. The mapping rotates by one sixth of the DATA-tone bank per
tile, so each coded label is observed across the band over about 0.85 seconds.
That separation reduces the correlation of the first and last observations
to about 0.41 for a 0.50 Hz Gaussian Doppler width (`B = 2σ`). Each tile's
own timing observations gate its soft evidence. The
receiver combines the evidence before nonce decoding and switches to the
nonce-derived DATA context after the final tile. The profile identity binds
the new schedule, so both stations need the current long-delay waveform.
[Long-delay validation and limits](validation.md#fast-acoustic-worst-spread).

On the established long-delay schedule, a tile with up to 64 sign errors
out of 256 and residual energy below predicted signal energy can still
contribute soft bits. Clock updates and physical lock confirmation use
the 32-error gate. The receiver requires at least one tile that passes
that gate during nonce decoding, and verifies the nonce checksum. Each
long-delay observation is capped at an LLR magnitude of eight before
combining to limit the effect of overconfident errors from residual
interference. A failed separate bootstrap gets one LDPC retry using its
fixed, locally known zero fill. After physical completion, the Short
long-delay receiver can also retry one rejected final AMATEUR XZ area
when every preceding area verified. It ranks the canonical pad positions
using the soft observations and the XZ stream's four-byte alignment, then
tries the best four at most. Each decode retains the existing Reed–Solomon,
area checksum, canonical padding, and XZ checks. A signed transfer still
requires the selected signing credential. The retry uses the configured
coding dimensions, and transport EOF cannot trigger it.
[Repeated payload failure checks](validation.md#fast-acoustic-worst-weak-payload-observations).

Parallel FSK groups have a separate 31.25 Hz tone grid determined by the
existing 32 ms FSK symbols. Their possible packing and power tradeoffs are
recorded in the [parallel FSK appraisal](../_ref/algorithms-fastModem/fast-diffuse-fsk-policy.md#parallel-copies-of-the-fast-tone-alphabets).

## Bulk burst protection

Clean Bulk Auto uses sixteen interleaved half-rate LDPC frames per coding cycle.
A 32,768-sample tile at 48 kHz occupies 682.67 ms. A contiguous three-second
gap can touch six DATA tiles, including the two partially covered edges.
Charging all six at 22,400 wire bits each uses 11.33% of the wire
positions. The same calculation gives 22.63% at depth eight and 45.26%
at depth four. Acoustic frequency loss consumes part of the coding
reserve even when the clock stays aligned. Clean Bulk Tested now uses two
independently masked DATA observations, permuted across frequency and time,
in the same common code stream. The 16-frame cycle has 106 DATA tiles and a
refresh tile, about 73.05 seconds. The GUI estimates 7.07 kbit/s steady
payload at half rate; a 50 MB source estimate is about 7.05 kbit/s. The
observations' shortest temporal separation is about 25.9 seconds, so a single
three-second gap cannot cover both at the same coded position. These bounds
do not guarantee correction of frequency loss, changing channels or multiple
interruptions.
[Finite LDPC burst erasures](https://arxiv.org/abs/0810.1197) ·
[Burst and random erasures in streaming codes](https://arxiv.org/abs/2405.06621).

Bulk acoustic playback has a 19,200-sample native PCM reserve, equivalent
to 400 ms at the preset rate of 48 kHz. The same reserve serves OFDM,
compact single-carrier QAM, and FSK. The source task fills fixed blocks
before the device needs them. This keeps a coding-cycle refill off the
playback callback and preserves the sample order and waveform throughout
the reserve. Playback reports a source stall if the reserve runs out.
Full-frame acoustic OFDM capture also has a bounded decoder-burst reserve:
at depth 16 it retains up to nine seconds of incoming PCM. Overflow is still
reported as incomplete reception. This absorbs a finite stall; it does not
establish that the complete receiver can sustain an incoming stream.

The stationary Bulk receiver can update its echo model from a verified
refresh tile when current DATA decisions are too uncertain to train the
equalizer. It fits the earlier supported samples of that tile and adopts
the update only when the held samples have at least 10% lower prediction
error. A missed refresh makes no change to the echo model. The update uses
the current predicted tile position and the existing ciphertext symbols.

At a scheduled refresh or terminal, the stationary 32,768-point Bulk
receiver can also correct a shifted sample origin at any interleaver
depth. It fits the current addressed
tile on bins outside the held verification set, then verifies the
proposed offset on held bins spanning different pilot-comb residues.
The search is bounded to the existing receiver aperture. It updates
the origin without changing the fitted clock rate, coding positions or
waveform epoch. A sample-time jump early in a coding cycle can still
leave more missing evidence than the code can repair before the next
refresh.

The dense long-delay and narrower stationary waveforms use their existing
independently masked observations to carry evidence across the gap. Bulk's
single-observation 32-pair FSK and compact single-carrier 4-QAM use four
interleaved frames. Compact QAM can restore a missed on-calendar marker
using two adjacent verified pilots. Their forward receivers preserve the
nonce, clock and original coding positions across the interruption.

The narrow dense OFDM waveforms inherited from Short increase Bulk's
interleaver depth from two to eight in the current presets. The calculation
uses the shortest separation of the four DATA observations, rounded down
to whole tiles. It requires that separation to cover three seconds, one
tile of boundary overlap and the receiver's echo aperture. At 48 kHz the
bound is `3 s + 170.67 ms + 85.33 ms = 3.256 s` and the selected separation
is at least 20 tiles, or 3.413 s. The acoustic
FFT, carrier allocation and expected-signal margins are the same as in
Short. Longer cycles reduce refresh and coding overhead per source byte.

Two adjacent addressed timing observations can maintain physical lock
when each has enough held-out evidence for soft decoding. The receiver
credits the current tile only. The stronger individual-tile checks still
govern timing and channel updates and verify a terminal. Timing and channel
estimation are coupled in OFDM, particularly when sample-origin errors
induce phase slopes across the subcarriers. The cited timing analysis
assumes a cyclic prefix. [Mostofi and Cox](https://web.ece.ucsb.edu/~ymostofi/papers/ToWC-05-900_final.pdf).

In stationary 32,768-point Bulk 4-QAM, the DATA timing servo can also
correct a sudden shift of the input sample origin on the current tile.
The regular tracking comb measures delay modulo the FFT length divided by
its bin spacing. A separate timing comb verifies the current tile. Two sets
of strong received tones off those combs must agree on the best fit to legal
4-QAM points and distinguish it from the next candidate. The allowed range
ends below 4,096 samples on each side. Two origins 8,192 samples apart
would rotate every point by legal quarter turns and could be indistinguishable
on this tile. The receiver erases the affected tile and advances from the
corrected origin at the existing clock rate. Every timing trial uses the
current DATA tile.
[Pu et al., blind constellation identifiability](https://arxiv.org/html/2604.26200#S5.SS1.SSS3).

Stationary cable OFDM keeps a regularly spaced fitting comb and staggers the
independent verification tones. The stagger breaks timing aliases of the
fitting comb at the same DATA-bin count. The cable servo verifies a
proposed DATA origin against both halves of the addressed verification word.
A candidate must be unique, and shifted samples must be in the current
buffer. The cable receiver also applies bounded alignment and independent
verification to its opening and nonce. It accepts new decoding evidence after
the fit verifies. The new verification layout and nonce schedule change
the cable OFDM waveform identity. [Cable waveform checks](validation.md#fast-audio-cable-62-db-reference).

For an `N`-sample transform, shifting the origin by `N/P` samples rotates
each bin by `2πk/P`, up to the sign convention. A fitting comb with spacing
`P` sees one common rotation, indistinguishable from the fitted channel
phase. In the full cable band `N = 32768` and `P = 32`, so the former alias
was 1,024 samples. Staggered verification across residues exposes that
rotation. This argument concerns the known tones used by the receiver.
Whole-waveform ambiguity also depends on which symbols are observable and
on the assumed Doppler model. [Wu et al., OFDM ambiguity analysis (2026 preprint)](https://arxiv.org/abs/2609.16691).

The cable overlap inverse limits gain around deep channel nulls while keeping
the measured noise estimate for soft decisions and completion. When the final
opening tile alone falls short of strict verification, a fixed earlier opening
tile can corroborate it. The two tiles use separate addressed verification
symbols outside the clock fit. They verify one proposed timing geometry before
the receiver checks the physical nonce.

Compact 125-baud QAM can use independent known preamble words when a
localized fade damages part of the opening marker. The prior words are
read at the already fitted timing from the bounded preamble buffer, with
forward pilot and nonce verification required before exposing acquisition.
Both acoustic profiles check up to twelve 16-symbol words, about 1.54 seconds
of input, and require two strong independent words when using this additional
evidence. Both use the same marker and nonce thresholds.
Whole-packet maximum-likelihood synchronization can improve short BPSK
and OOK acquisition in Gaussian noise. Its estimator needs observations
through the end of the packet. Fast opens the stream during its preamble
and then uses its scheduled servo. [Pfletschinger, 2026](https://link.springer.com/article/10.1186/s13638-026-02629-2).

For the 125 Hz FSK family, an energy rise proposes a live opening with
one second of timing uncertainty on either side. The bounded search fits
only preamble ordinal zero and still requires the independent addressed
preamble and nonce checks. The wider aperture can accommodate a transient
just before a real opening or a delayed energy rise on a fading path.
If the bank or single-pair receiver rejects an opening, it advances to the first
untested start. This preserves arrivals that occurred while the receiver
waited for the end of the preceding candidate's fit. The ambient update
uses unaddressed power measurements ending before the new start.
The parallel FSK transmitter starts with protected constellation symbols;
it no longer inserts the former 250 ms zero-valued lead. The receiver
requires five observed 32 ms windows ending at least one 64 ms cell before
its fitted opening as a noise reference. When capture starts too late to supply
those observations, it does not declare acquisition. Its downward-only tail reference
uses a finite-window bound for stationary complex-Gaussian FFT noise; other
noise processes and physically lockable signals from different constellation
families are not generally qualified by that model.
The energy gate proposes timing and the addressed symbols verify it, as
in other two-stage preamble detectors. Fast's aperture follows its own live
buffer and timing requirements. [Chacko et al.](https://arxiv.org/html/1611.05787).

For Bulk's Short-derived 32-pair FSK waveform with one DATA observation, the
protected nonce has two observations. The second is one 16-cell group later
and rotates the coded-bit mapping by 15 physical pairs, or 5.156 kHz along
the bank grid before wrapping. Each cell and pair uses its own mask. The
receiver combines the soft observations within a five-second buffer before
checking the fixed RS(60,20) nonce. A contiguous loss of up to seven pairs
cannot erase both observations of one nonce byte. An arbitrary set of seven
pairs can erase both on at most six logical pairs, or twelve bytes. This
erasure bound concerns missing pairs and leaves 28 Reed–Solomon parity units
to correct other erasures and errors. The change adds 1.024 seconds before
DATA and leaves the DATA, tracking and terminal cadence unchanged. Both
stations need the updated waveform identity for this bank.

The one-observation acoustic bank estimates DATA score confidence from the
middle twelve known timing cells, separate from the cells used to fit the
DATA tone-pair corrections. A bounded logistic-loss fit can reduce excessive
confidence produced by tone interference. It preserves the received label
signs and requires no feedback from decoded DATA. The same tone timing,
ciphertext addresses and LDPC code apply across all groups.
[Szczecinski, mismatched decoder metrics](https://arxiv.org/abs/1111.7265).

The interruption fixture removes received signal by muting a bounded span
before propagation, while source sample time, oscillator, delayed paths
and ambient noise keep advancing. An audio-driver discontinuity with an
unknown number of missing samples is a separate timebase event. Receiver
completion still uses the verified terminal or the existing physical
loss-of-lock rule, and source delivery still requires complete decoding
and the configured integrity check.

## Duration and physical completion

For `C` complete coding cycles and `B` DATA tiles per cycle, the larger FFT
geometries emit `(training_tiles + nonce_tiles + C*(B+1))*N` samples. The
long-delay geometry uses six nonce tiles, and the ordinary larger FFT
geometries use one. The extra tile between cycles carries a refresh,
or the terminal after the last cycle. The 768-sample geometry emits
`(preamble_tiles + C*cycle_tiles + terminal_tiles)*768` samples. Its preamble
includes the nonce banks, its coding cycles include the fitting tiles, and
its terminal consists of three banks. With no source interval, the emitted
length is zero. The source airtime estimator includes the actual encoded
source geometry and transmitted trailing silence. The fast Short long-delay
waveform reserves three tiles of silent drain after the terminal. The 512 ms
reserve covers the receiver's 213 ms overlap lookahead, the delayed path,
and audio-block alignment. A 2,048-bit interval enters
the codec at its fixed local positions. Verified continuation commits the
erasures it spans. A verified terminal can establish the last positions;
timeout alone cannot establish trailing erasures. The receiver retains bounded
work buffers while observing loss of lock.

The receiver verifies the terminal on held-out tones at the scheduled
position and passes the source to integrity and authentication checks as soon
as those tones have been observed. If the terminal is missed, the shared Fast
receiver policy uses 45 consecutive seconds without evidence of lock or a
90-second window spent mostly without confirmed lock. These timers use observed
audio. EOF, a source flag, FEC success and authentication cannot manufacture
physical completion. Conditional ideal-channel marker calculations do not
establish a receiver-wide false-alarm probability.
[Fast completion policy](fast-mode.md#integrity-physical-completion-and-bounded-storage),
[Integrity analysis](fast-capacity-integrity.md),
[previous acoustic reception diagnosis](fast-acoustic-reception-diagnosis.md),
[previous OFDM recovery tests](fast-acoustic-ofdm-recovery.md).

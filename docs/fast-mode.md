# Fast text and file transfer

Fast Modem is a native streaming modem with one current capacity format. A
profile selects its configured QAM, OFDM or FSK waveform and fixed coding
geometry. Earlier format and channel results retain their historical scope and
do not qualify current operation. The [Fast design bounds](../_appraisal/fastModem-bounds.md)
govern supported symbol rates, pre-data training, acquisition and signal
admission.

## Current bounded operating policy

For spread admission, `D` is the declared maximum differential-delay support
and `B` is the declared diffuse Doppler width, defined as `2σ` for the Gaussian
reference convention in ITU-R F.1487. Both declarations are enlarged by the
configured margin before rate checks. QAM requires symbol duration
`T ≥ 2D` and rate `R ≥ 5B`. OFDM also requires carrier spacing greater than
`B`. If those QAM conditions cannot both hold, the profile must use FSK or be
rejected. IC-7100 SSB can use tracked single-carrier QAM for narrow diffuse
declarations, with half-rate 16,200-bit LDPC and dense timing references. At
20–25 dB over 2.4 kHz, the resolver selects 250-symbol/s 4-QAM for HF Typical
and 175-symbol/s 4-QAM for HF Common. From 26 dB in standalone SNR tests, it selects
16-QAM at 250 symbols/s for Typical and 125 symbols/s for Common. Common
QPSK verifies its first marker with held predictions of adjacent-symbol
interference when a scalar-gain fit is insufficient. Both constellations
completed several-minute coded holdouts with the declared crystal and
diffuse channel model. [Tracked SSB validation](validation.md#fast-ssb-higher-snr-and-tracked-16-qam).
Both speaker/microphone profiles share the 250-symbol/s tracker at a 4 kHz
carrier for bounded 0.5 Hz / 1 ms spread. Their C/N₀ floors are the same
as for tracked SSB, equivalent to about 11.37 dB for QPSK and 17.37 dB
for 16-QAM in 17.5 kHz. The GUI uses 22 dB for Short and 25 dB for Bulk.
[Tracked acoustic validation](validation.md#fast-tracked-acoustic-qam-with-mild-spread).
The receiver also checks normalized delay and Doppler, the fixed carrier and
the pulse, the relative clock and the RF offset. Acoustic Auto first checks
the stationary and moving OFDM geometries for the declared spread and Expected
SNR. It then checks tracked single-carrier QAM, four-tone FSK, and two-tone FSK.
It rejects the request if no candidate passes geometry, compatibility, work
and signal-level checks. [Adaptive OFDM geometries](fast-acoustic-ofdm.md#timing-selected-by-declared-spread).

At HF Moderate, acoustic Auto uses 4-QAM OFDM with 62.5 Hz carrier spacing
and 16 ms symbols. The receiver estimates local path gains from separately
addressed frames and jointly equalizes adjacent blocks. It tracks a fixed
coding schedule and verifies held terminal symbols.
Fast preserves the 40-second pre-DATA transmission at this spread.
[Acoustic HF Moderate validation](validation.md#fast-hf-moderate-on-speakers-and-microphone).

The single-group FSK catalog has `4-31.25spacing_31.25rate-FSK` and
`2-62.5spacing_31.25rate-FSK`, with 31.25 and 62.5 Hz tone spacing,
respectively. FSK requires `R ≤ 31.25`, symbol duration greater than `D`,
and tone spacing greater than `B`, after margin. SSB, FM and either
speaker/microphone profile with nonzero Doppler use short noncoherent tone
measurements. Four-tone operation is bounded to 2 ms differential delay and
1 Hz diffuse Doppler. Binary operation extends to 6 ms and 10 Hz for radio and
7 ms and 30 Hz for moving acoustics. A Gaussian covariance detector extends
the same binary waveform to 11 ms and 55 Hz on acoustic Short. The wider
acoustic fits use a 100 ppm relative audio-clock limit. These bounds include
the configured margin. Wired and stationary
acoustic FSK use the stationary causal-response fit. All geometries must
pass their oscillator and receiver checks.
[Moving-acoustic FSK validation](validation.md#fast-fsk-with-bounded-acoustic-path-motion) ·
[Acoustic spread trend checks](validation.md#fast-acoustic-spread-trend-checks).

The acoustic 125 Hz binary constellation sends one tone per group in each
64 ms cell. The single-group `2-125spacing_15.625rate-FSK` waveform uses a
4 kHz center, streams its nonce one symbol at a time and sends a 128-symbol
marker before each 256-symbol DATA group. The CLI mode
`2-125spacing_15.625rate-32bank-FSK` configures 32 independent tone choices
per cell and one receiver clock for the full bank. The bank's v2 nonce spans
sixteen cells (1.024 seconds). Each Reed–Solomon byte stays on one tone pair
for eight cells, with up to two bytes per pair. Seven missing pairs therefore
consume at most 14 of the nonce word's 40 parity bytes. Every eighth pair
uses its second byte position for independently addressed ciphertext fill.
The FSK waveform starts with its addressed opening symbols and has no silent
transmitter lead. Live loopback captures 400 ms of actual input before starting
playback. The receiver requires five observed 32 ms reference windows ending
one full 64 ms cell before the earliest opening fit; a capture starting too
late to supply them cannot acquire that opening. The legacy lead value remains
in the profile's keystream identity, so removing the lead does not change its
active symbol addresses. Older transmitters can still supply their own lead.
Each differential DATA pair uses two successive cells of the same tone pair.
Losing that tone pair therefore erases the associated positions without
spreading the erasure through differential decoding to a neighboring pair.
Short can make a second nonce observation with the nominal and inner
adjacent bins of each tone. It uses this observation when the normal nonce
decode misses and the declared Doppler and delay fit the tighter window.
The check reserves 20% on the declared spread, allows for worst-case clock
shift, and tests at most five phase positions within 4 ms. Two independent
addressed folds must confirm each position. If confirmed phases decode to
different valid nonces, the receiver retries acquisition. A verified nonce
selects the keystream context for DATA and terminal detection.
[HF Moderate capture comparison](validation.md#short-parallel-fsk-nonce-recovery).

For a Short bank with at most 2 ms of declared delay and 7.2 Hz of
Doppler after the selected margin, the DATA detector can sum two Hann
observations 16 ms apart. Other Short banks that pass the narrower nonce
detector's spread screen can use closer observations. Their spacing fits
the delayed paths within the 64 ms cell and preserves the same lower
bound on correlation between observations. The detector considers five
phases within 4 ms of the current marker's timing. Middle cells calibrate the tone
pairs, the first held fold selects a phase, and the final held fold
verifies it. The ordinary observation handles a failed phase check. The
coarse timing servo and terminal detector use the original marker timing.
[EME Focused and Aurora Best DATA checks](validation.md#short-parallel-fsk-nonce-recovery).

Short Generous can also select the v3 parallel schedule with eight
observations per coded label. It uses the same tone pairs, 64 ms cells
and fixed interval codec. A stride of 15 pairs rotates each observation
of a logical lane through different frequencies. Every observation uses
its own absolute cell and pair keystream address. The receiver removes
each mask and sums soft values into one protected nonce or DATA position.
The 48-cell markers allow two disjoint 18-cell checks and 12 intervening
calibration cells. The opening can fit within a two-second phase window
around a detected onset and uses 22 later held cells before nonce
recovery. These checks operate on the current preamble and fixed DATA
cadences. The v2 and v3 schedules have distinct waveform identities.
[Short diversity validation](validation.md#complete-short-suite-and-generous-holdouts).

These schedules use the fixed native interval codec. A verified terminal
ends reception immediately. After a missed marker, the receiver continues
observing its fixed cadence and
scores physical activity against background measured at startup. A verified
continuing cadence restores tracking. Plausible activity can also come from
a different-nonce transmission or a steady legal tone. The same 45- and
90-second observation policies apply to both geometries.
[Parallel bank validation](validation.md#aurora-worst-parallel-fsk-with-missing-tone-groups).

The preceding OFF-aperture receiver’s paired finite-Gram analysis required
wanted energy `R ≥ 0.75` with `R − C ≥ 0.375` for four tones or `R/C ≥ 3`
for two. `C` is the strongest individual competitor, including delay, clock,
converter and ramp effects. That calculation admitted wider geometries. In
practice the receiver also needed independent quiet and timing reserve. At
100 ppm the 20 dB HF Worst trials had DATA erasures, RS failure and no scored
quiet. Lower-rate weak-signal references use different detectors and channel
bounds. [ITU-R F.1487](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf),
[FT4 protocol](https://wsjt.sourceforge.io/FT4_Protocol.pdf),
[Franke, Somerville and Taylor, QEX (2020)](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf).

Both Speakers / mic profiles use the nominal 4 kHz FSK carrier. Wired FSK
uses its configured carrier, normally 9.3 kHz. SSB and FM use 1.5 kHz by
default. All profiles keep analytic amplitude constant through active training,
pilots and DATA.
Both FSK modes keep the 31.25-baud clock. Four-tone spacing is 31.25 Hz,
and binary spacing is 62.5 Hz. Settling, the opening and closing words,
practice, pilots, DATA and the terminal all share the same symbol clock.
The settling sequence, opening, and training use fresh addressed tones,
including across the transition into ordinary timing and DATA. The opening
uses 48 legal tones. Training uses twelve 44-symbol groups. Each group
contains 28 timing tones and 16 subsequent tones. After training, fixed
groups transmit the physical nonce before any source label. The first
source starts at 64.448 seconds in 4-FSK and 85.568 seconds in 2-FSK. All
timing, nonce, and ordinary DATA symbols use the same 32 ms dwell.

Ordinary FSK groups use successive independently addressed 28-symbol
pilots and sixteen DATA symbols. The receiver fits the causal response on
stationary channels and tracks short independent tone apertures with
changing paths. The 192-symbol terminal has independent addressed tones.
The receiver ends reception as soon as the entire terminal verification
succeeds. Old sustained tone runs were part of the preceding format.
[Acoustic FSK recovery research](../_ref/algorithms-fastModem/fast-fsk-off-timing-bound.md#positive-servo-with-whole-symbol-causal-data-evidence).

The active training minimum is three seconds for the short Speakers/mic
profile, twenty for other clean profiles, and forty for a profile with
declared adverse conditions or FSK. The nominal opening phase is followed by
the fixed nonce field. No received length chooses timing, allocation or
completion. Lost interior positions remain erasures when reception resumes.
An independently verified terminal ends reception and starts final source
validation.

### Nonrepeating waveform and outer encryption

Every active waveform coordinate uses the configured DATA alphabet at its
configured symbol rate. OFDM uses legal QAM points on the active grid and
continuous adjacent transform blocks. Its echo filter uses receiver overlap.
There is no copied prefix and no dedicated transmitted echo guard. Naturally
equal ciphertext labels may occur by chance.

A local profile/key and coarse UTC slot identify the acquisition references.
The receiver starts at the inferred UTC second and checks one second on either
side during the opening. The live receiver ties candidate time to ingress
sample positions so queued processing does not move the window. The capture
anchor tracks the earliest callback arrivals in adjacent 32-second sample
windows to keep an idle receiver aligned despite device-clock drift. Independent
opening references verify the selected timing. After acquisition, the servo
uses current scheduled timing and framing markers. An interruption retains
the current nonce and ordinal, with missed positions charged as erasures.
The opening relies on disciplined
nonoverlapping same-key live starts. Separate samplers or restarts in the same
UTC second can reproduce this non-DATA reference, so it is not replay
protection. Local simulations pass a matched epoch. Fast WAV files may carry a
fixed-width acquisition hint explicitly supplied by the transmit file writer.
The hint never chooses waveform geometry or credits quiet.

The transmitter generates a new 128-bit physical nonce before the first DATA
symbol. Moving 768-sample acoustic OFDM and interleaved OFDM geometries with
enough DATA positions use an 80-byte Reed–Solomon word with 60 parity bytes.
Other waveforms use a 60-byte word with 40 parity bytes. Both mask and map it
at the configured rate and constellation. The
receiver checks its fixed error-detection field
and uses the recovered nonce to derive new AES key material. In FSK the closing
timing word used to decode the nonce still uses the opening context and precedes
the first source label. Later timing, frame, terminal, fill and all DATA
positions use domain-separated addresses under the new context. The per-transfer nonce also protects source-bearing bootstrap
labels in compact profiles. The inner capacity mask binds its own transfer salt
independently. Private source confidentiality and complete-source authentication
remain separate. AMATEUR modes use publicly reversible material at both layers.
[NIST CTR review](https://doi.org/10.6028/NIST.IR.8459).

### Private opening key and tape cryptoshredding

Each private transmission also carries a fresh 128-bit cryptoshredding key in
its first fixed capacity cycle. The physical preamble and the independently
protected waveform nonce come first. The opening cycle then carries the transfer
salt, the cryptoshredding key, and a keyfile-authenticated opening credential.
The existing keyfile-based waveform encryption covers the opening labels. The
opening cycle carries its own FEC and interleaving. Protected Audio Cable
profiles also include the opening in the first cross-cycle parity group.
The key is an additional input to the inner Serpent/AES CBC key derivation for
that transmission. The keyfile continues to supply the independent Serpent and
AES roots. The opening credential binds the transmitted key to the keyfile and
transfer context. Public and AMATEUR modes do not use this private key field.
The 128-bit field occupies the same fixed opening cycle as a 112-bit field, so
using 128 bits does not add coded airtime.

This opening creates a cryptographic erasure point for recorded private Fast
transmissions. A practical workflow can record a radio receiver's audio onto a
pocket cassette recorder, carry the tape to the computer that needs the file,
and erase or destroy the recording after decoding. A digital recorder or another
audio recording device can serve the same transport role. Once every recoverable
copy of the opening is erased, decrypting the remaining recorded ciphertext
with the keyfile requires guessing the 128-bit key. With single-cycle
protection, erasure must include the complete opening cycle and every copy.
`fast-info --estimate-bytes 0` with the same private profile and waveform
settings estimates a conservative range for that opening, including an empty
authenticated source cycle, terminal and drain.

When the profile uses cross-cycle protection, erase the complete first configured
group or the entire recording. Later parity rows in the first group can
reconstruct the opening key. The conservative waveform range includes the
preamble, the waveform nonce and `(burst_data_cycles + burst_parity_cycles) ×
cycle_intervals` scheduled DATA intervals. An empty-transfer estimate can use
a shortened first group and therefore applies only to the single-cycle opening
workflow above. In both cases, start at the beginning of the recorded burst and
allow for recorder lead-in and analog tails. The waveform range identifies the
samples that carry recoverable key information. Effective erasure still depends
on the recording medium and the sanitization method. [Protected group format](fast-capacity-codec.md#audio-cable-cross-cycle-erasure-protection).

For a delayed recording, retain the transmission's exact waveform epoch with
the recording. Fast-generated WAV files carry it in their `dpfe` chunk. The
Fast Console's **Tape time (UTC)** field displays the transmitter epoch as
`YYYY-MM-DD N`, with `N` in decimal seconds after UTC midnight. Write that
value on the cassette label. Enter it on the receiving computer and wait for
Fast to start listening before playing the tape into the selected audio input.
Use the same profile, sample rate and private keyfile settings. With Mark tape
off, clearing the editable epoch restores automatic live search. The epoch
stays local in the default waveform. For
digitized WAV files, `fast-rx --epoch N` accepts the exact unsigned waveform
epoch in seconds when the recording has no `dpfe` chunk. An approximate
recording time does not identify the original acquisition slot.

**Mark tape** is unchecked by default and requires Developer mode in Console.
Enable it when recording and on the
receiver during playback to acquire marked recordings with the Tape time
field blank. A separate prefix carries the public UTC seconds, its check
value, and Reed–Solomon parity. The prefix uses the selected constellation,
symbol rate, and carrier geometry. QAM marks carry the timestamp code as
quarter-turn differences from fresh constellation points. FSK marks use the
configured tones. Some geometries send extra observations of the timestamp
code to tolerate fades and delay spread.

Differential QAM observations remove a phase common to a symbol pair. A change
in the channel between the two observations still rotates or attenuates the
decision. The receiver scores the current region and combines independent
timestamp observations before checking the fixed word. [Blind OFDM timing
and waveform assumptions](https://www.mins.ee.ethz.ch/pubs/files/synch.pdf)

The prefix adds airtime. The ordinary keyed opening, nonce, markers, and
DATA follow in their existing format. Each uses its ordinary waveform
address and the epoch for that transmission. Recordings from different UTC
seconds therefore use different keyed acquisition sequences.

The receiver checks a mark before using it to acquire the recorded stream.
The public UTC value is an untrusted hint. Source authentication and physical
completion still govern when content is accepted. The GUI shows the recovered
time without pinning the next acquisition to it, so the monitor can rearm
during the ordinary tail between recorded bursts. A manually entered UTC time
can still acquire an unmarked recording directly. With Mark tape enabled,
the receiver also checks for a mark with the entered time. It can keep
listening for a later mark while it waits for the corresponding keyed
opening. Publishing a source still requires the ordinary receive checks.

Cryptoshredding depends on removing every recoverable opening copy. It does not
erase other recordings, recovered plaintext, a retained key, or copies created
by a recorder or computer. Tape remanence and the erasure performance of a
particular cassette, recorder, or digital medium have not been qualified here.
Fast does not claim that pocket cassette media reliably erase recorded data.
NIST media-sanitization guidance treats effectiveness as dependent on the
medium and method, so this protocol-level erasure point does not certify a
physical tape-erasure process. [NIST SP 800-88 Rev. 2](https://csrc.nist.gov/pubs/sp/800/88/r2/final).
Received files remain subject to the normal authentication, content, quota, and
save rules. Attachments are treated as inert data and are not executed by Fast.

FEC, interleaving, Arbitrary line coding and differential encoding precede the
final physical mask. The **Auto** and **Arbitrary** choices use the same line
code. **None** is disabled. At reception, signed label evidence is unmasked
before line decoding. Zero evidence remains zero. Regenerated coding-cycle
feedback needs the same physical mapping before use as a waveform prediction.
On-air DATA can contain any label. Receivers verify the addressed marker on the
acquired schedule and use independent lock-loss evidence when it is missing.
False-lock and reception probabilities also require a receiver and channel model.
[Fast design bounds](../_appraisal/fastModem-bounds.md#binary-constellation-differential-encoding).

Fast retired 8b/10b, EFM and EFMPlus. Results for those codes come from earlier
revisions. [Historical line-code checks](validation.md#fast-line-coding-and-authenticated-source),
[IBM 8b/10b paper](https://research.ibm.com/publications/transmission-code-for-high-speed-fibre-optic-data-networks),
[ECMA-267 EFMPlus specification](https://www.ecma-international.org/wp-content/uploads/ECMA-267_3rd_edition_april_2001.pdf).

The former OFF-aperture FSK receiver used observation-driven interval
contraction, a common OFF core and separate delay/clock allowances for DATA
and quiet. Its replay and wider-clock findings identify how much support is
needed as clock or interference uncertainty rises.
[OFF-aperture echo replay](validation.md#fast-acoustic-fsk-echo-recovery),
[wider-clock validation](validation.md#separate-fsk-apertures-for-larger-clock-error).

The old FSK sustained terminal and independent-quiet experiments provide
comparison evidence for the current complete receiver. Their model limits and
old group geometry do not transfer to the distinct current terminal.
[Native terminal checks](validation.md#fast-constellation-fsk-termination),
[historical signed terminal research](../_ref/algorithms-fastModem/fast-fsk-off-timing-bound.md#longer-pure-terminal-observations-and-the-28-tone-public-word),
[detection under noise uncertainty](https://people.eecs.berkeley.edu/~sahai/Papers/tandra_sahai_revised_submission.jstsp.final.pdf).

Single-carrier QAM starts with distinct in-band opening symbols, then uses
fresh position-addressed timing and framing references. Its equalizer uses
the measured response rather than a periodic waveform segment. Acoustic OFDM
uses its dense overlapping receiver filter and a continuous stream.
[Fast acoustic OFDM](fast-acoustic-ofdm.md).

Expected SNR is stated over the original channel reference bandwidth, before
any waveform narrowing. The current FSK numeric engineering floor is 40.5
dB-Hz, equivalent to +6.698 dB in the 2.4 kHz SSB/FM reference bands and
−1.930 dB in the 17.5 kHz short-acoustic reference band. A standalone
short-acoustic input at 0 dB can pass the floor for either single-group FSK
mode. A −6 dB input falls below the floor. For a flat AWGN reference band of width
`W` and net information rate `r`, the ideal Gaussian-input Shannon bound requires
`SNR ≥ 2^(r/W) − 1`. This optimistic information bound can reject an impossible
fixed-rate setting, but cannot establish practical QAM lock, finite-message
success or success under fading. It is distinct from the conservative marker
and FSK engineering floors used by automatic configuration; neither is a
measured sensitivity threshold. Known simulated C/N0 can be checked against
those bounds. The GUI uses the SNR from the selected automatic **Expected**
profile for admission. Developer edits with **Tested** selected retain its SNR
as an admission bound. Choosing **Manual** in **Expected** clears the numeric
assumption. Actual live C/N0 requires a measurement.
Finite-blocklength AWGN bounds likewise depend on message length and target
error probability, and do not remove the need to test the actual receiver.
[Polyanskiy, Poor and Verdú (2010)](https://www.math.chalmers.se/~hegarty/finite_block.pdf).

The research cautions against treating a favorable sparse-path simulation or
modulation choice as a universal solution. ITU-R F.1487 defines representative
statistical HF conditions, not every possible channel. Ji and Wu's 2026 study
concerns time-of-arrival estimation, and Xia's 2025 review concerns a
deterministic path-dependent Doppler model; neither supplies a Fast decoding
threshold. Their different scopes and complexity tradeoffs are retained in the
[Fast diffuse-channel research](../_ref/algorithms-fastModem/fast-diffuse-fsk-policy.md).
[Ji and Wu (2026)](https://doi.org/10.3390/s26051640),
[Xia (2025)](https://doi.org/10.1016/j.jiixd.2025.02.002).

The named 48 kHz SSB holdouts use 20 dB in 2.4 kHz and nominal 100 ppm
crystal error. With zero separate RF offset, tracked QPSK recovered the
authenticated source and scored physical quiet in 29 of 29 trials on each
of HF Typical and HF Common. The current 31.25 Hz four-tone radio format
also passed 29 of 29 HF Common trials at modeled 7.074 MHz. The 62.5 Hz
two-tone radio format passed 29 of 29 Aurora Best trials at that frequency.
Earlier wide-spaced FSK trials remain a separate validation record.
Each measured stratum has a one-sided 95% exact lower bound of 90.19%. The
29/29 figures are simulated strata, not certification. Separately, scoped
physical proof covers tracked QPSK at 125/250 symbols/s under the 20 dB SSB
reference setting. Practical sensitivity beyond that scope, broader connected-
radio performance and sustained device throughput remain unqualified. The
paired finite-Gram check admits two-tone HF Worst, but the shared service gate
rejects it on timing reserve; full native 20 dB trials also failed DATA and
physical completion as described above.
[Tracked QPSK validation](validation.md#fast-tracked-ssb-qpsk-and-radio-cable-admission--30-november-2026),
[current radio FSK validation](validation.md#fast-3125-hz-four-tone-fsk-and-receive-timing--30-november-2026).

The preserved research currently includes finite-window FSK geometry and
selected component and simulated service cases. Those do not establish
complete-message reliability for every admitted profile, broad diffuse
sensitivity, physical-device behavior, lock-loss reacquisition or
complete-receiver capacity. These limits remain attached to the original
results in [validation](validation.md).

Ordinary launches open Screensaver. Choose **Fast Modem** to open its Console.
Fast starts with Speakers / mic · short and listens continuously.
An explicit simulation launch opens Matrix. Developer mode
reveals **Sim / live** and **Modem details**. Turning it off from either tab
returns to Console.
The **OFDM** control in Modem details offers **Auto** and **Force Disable**.
Auto permits the qualified OFDM presets. Force Disable limits
selection to admitted single-carrier waveforms where available. Modem details shows
the active waveform family and also offers manual symbol rate, constellation
and coding controls.
Channel profile and **Expected** sit below the diagnostic plots. Expected
offers **Manual**, **Auto: Tested** and the calculated **Generous** choices.
The Tested reference is 65 dB over 17.45 kHz for Audio cable, 62 dB over
2.4 kHz for IC-7100 SSB and FM, and 25 dB and
22 dB over 17.5 kHz for Speakers / microphone and Speakers / mic · short,
respectively. Each channel has its own default Expected choice. The app
remembers channel-specific settings. [Expected profiles](fast-snr-presets.md).
The [shared transceiver row](gui-contract.md#shared-transceiver-controls)
sets the audio path, RF shift and oscillator assumptions. Explicit choices
there supersede the Fast profile defaults across profile changes. Console
keeps profile-specific spread, selective AM and search margins. Audio cable
offers only **None 0 Hz 0 ms** for Doppler / delay. This also bounds Manual
operation and suite enumeration. IC-7100 SSB shows all Fast spread choices,
including **Acoustic worst 0.5Hz 35ms**. The Expected menu disables a choice
where the selected spread and margins leave no admitted waveform.

In ordinary **Live audio**, enter a Message or select **Attach file…** to choose
an attachment. The same button becomes **Use text** while the file is selected,
restoring the retained message draft. Sending pauses listening and resumes it
afterward, including after
cancelling transmission. Cancel applies to transmission; listening needs no
separate control. Fast offers private keyfile encryption, AMATEUR zeros, and
AMATEUR authentication. Private encryption and signatures require matching
locally selected credentials at both peers. AMATEUR zeros is the default and
uses public zero-valued material to randomize transmitted source symbols. It
provides no confidentiality or authentication. The default policy requires
authentication for file transfer and saving and limits public clipboard text to
128 original decoded bytes. Shellcode mode permits public attachments and
longer clipboard text on Audio cable and the full Speakers / microphone profile.
Enable it at both ends before a public file transfer. Save uses the profile
recorded at reception and checks that Shellcode is still on when the operator
chooses the destination. Existing destinations are never overwritten.

Text is limited to 32,768 source bytes, including UTF-8 bytes. The GUI accepts
valid UTF-8 without NUL; files preserve arbitrary binary data. Text and files use
XZ compression. File sources begin with the bounded application prefix
`#ATTACHMENT### filename.ext #ATTACHMENT### ` before compression; text sources
have no added prefix. Only a complete [bounded prefix](fast-xz.md#attachment-source-prefix)
at byte zero identifies an attachment. Unsafe [received names](security.md#received-attachment-names)
become `received.bin` and the file still requires permission to save. The
prefix is interpreted after decompression and physical completion, and is
excluded from saved file bytes. XZ metadata, including decoded block
sizes, is interpreted only after physical completion; it never chooses modem
framing, allocation or completion. UTF-8, newlines and file bytes keep their exact
values after compression and bounded post-completion decompression.
The GUI Signals browser shows received signals only. Receiver status and
the labelled preview occupy separate cells. Received line breaks become
spaces in the preview and suite log. A single click copies a completed text
message with its permitted line breaks. **Paste as message** restores the
filtered text to the composer. Files in
memory lists completed attachments and locally retained generated files, with
their direction and filenames. Text messages appear in Signals.
Pending rows remain unavailable for copy/save. QR brightness offers Normal, Dim,
Dark and Off. The CLI reports counts and integrity.
Switching Text/File retains both drafts. Fast security modes keep private
cipher material and AMATEUR credentials
separate. A selected security mode must be used at both ends.

Use **Transmit noise** on the Fast Console to test the selected waveform and
security settings without selecting a message or file. The action is available
in **Live audio** and **Live loopback test**. Press **Stop noise** or **Cancel**
to end the filler. The Stop noise label starts at `0bit` and updates about
every half-second. It estimates encoded source bits from playback progress,
using the exact count at completed block boundaries. A leading zero, as in
`0128bit`, stays visible until the first source block completes. The count
uses decimal bit, kbit, mbit and gbit units. The transmitter sends the remaining
frame data, any authentication trailer, the normal terminator and the audio
drain. During that step **Force Stop Noise** can abort playback. Ordinary
Live audio can continue until you stop it. A loopback test has its usual
1,200-second ceiling and compares the entire received payload with the
generated source.

Transmit noise sends the generated bytes as an ordinary `message.bin`
attachment. **AMATEUR zeros** can transmit it without a keyfile or Shellcode
mode. **Files in memory** offers the sender's generated copy after successful
transmission, within the local file and history quotas. The receiver offers a
copy after verified reception with matching authentication. For keyless noise,
select **Audio cable** or **Speakers / microphone** and enable Shellcode mode on
the receiver before starting the transmission. Keep it on through Save. The
default **Speakers / mic · short** profile requires authentication for
attachments. **Signals** shows the receive outcome. An attachment the receiver
refuses or that exceeds its quota produces an incomplete receive result. Choose
different paths to save both copies from a loopback test.

### Receive time

With **Developer mode** enabled, select a Fast authentication key and check
**Receive time** on the Console. The checkbox arms one clock correction in
Live audio or Live loopback test. Use matching settings at the sender and
leave the manual **Tape time (UTC)** field blank. **Transmit noise** lets you
keep the waveform on long enough for the receiver to verify at least five
continuous seconds of servo lock. Stop the noise normally to end the transfer.

For keyless clock recovery, select **AMATEUR zeros** at both ends and enable
**Shellcode mode** at the receiver before checking **Receive time**. A
checksum-verified public transfer can provide unauthenticated time after
physical completion. On **Speakers / mic · short**, **Transmit noise** can
qualify for Receive time while the receiver refuses the unauthenticated
`message.bin` attachment. File admission follows the selected profile and
receive quota. Turning Shellcode mode off disarms public clock recovery.

The committed UTC reference must match the epoch and nonce recovered from the
primary waveform. **Mark tape** supplies a coarse search hint when enabled.
The receiver takes its fine timing from the waveform and dated capture samples.
It rejects a correction when the available audio timing cannot support the
0.75-second limit. The correction is applied after audio closes. The checkbox
clears and the Console reports whether the time was authenticated upon success.
Uncheck it or use **Cancel** to disarm.

Unmarked reception tries the local UTC second at the detected opening and the
two adjacent seconds. Use the public mark at both ends when the local clock
is too far off for that acquisition window.

A timed sender needs a provider that can schedule playback against its UTC
clock. Fast can date its 48 kHz waveform when the native audio device runs
at 44.1 kHz, subject to the profile's audio bandwidth requirements. Ordinary
fallback playback can still send ordinary content.
Only a sender with a dated playback schedule commits a time reference.
Fast schedules the main waveform at millisecond resolution, allowing for
the duration of an optional tape mark. After the Linux start-time preflight
on silence, the normal scheduling lead is 0.75 seconds. Timed Windows output
retains two seconds. AMATEUR authentication of files and long text reserves
at least five seconds for signing after the start time has been chosen.
Opening the device, preflight and preparing the source can add time.
Clock accuracy also depends on the absolute delay of the live audio or radio
link. A one-way authenticated waveform carries no proof that it was delivered
without delay. Use this mode with a trusted live link. An old recording can
retain valid cryptographic authentication.

On Linux, the Console uses `sudo -n` to run the running Data Pump binary's
built-in clock command. It checks permission when you arm the operation and
clears the checkbox with an error if the check fails. Data Pump can remove
group and other write permissions from its executable when you own it.
On Windows, run Data Pump as administrator to set the clock. Checking
**Receive time** automatically enables **Exclusive** on the receiver and
selects **System default**. Exclusive stays selected after Receive time
disarms. For a dated Windows transmission or clock-setting loopback, use
**Exclusive** with **System default** for both directions.
Set the intended system-default input and output in Windows Sound settings.
Fast schedules the waveform origin against the WASAPI playback clock and
dates the captured first frame using the WASAPI capture clock. Exclusive
devices can negotiate 44.1 or 48 kHz where the Fast profile permits that rate.
A Windows shared-audio route can carry ordinary Fast traffic.
[WASAPI playback clock](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclock-getposition) ·
[WASAPI capture timestamps](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudiocaptureclient-getbuffer).

The clock-setting test exercises the receiving computer's actual setter
against the current clock trajectory and verifies readback within 50 ms.
Run it from the repository in an administrator PowerShell on Windows.

```powershell
py -3 tools\test_fast_receive_time_clock.py --binary .\build\Release\datapump-gui.exe
```

Fast key selection, text/file drafts and history remain independent of
other modems. Switching from Matrix Satellite to Fast releases Matrix
tracking and cancels its reservation. Fast cannot follow the Matrix
scheduler. With **Satellite Tuning → FORCE: Legacy Modem**, Fast can
use Legacy's satellite tuning and paired USB audio. The tuning bar
stays above the tabs. Verify a linear data split before sending. For a fixed radio
dial, choose **Auto**, set **RF shift (Hz)** and **Radio mode**, then
choose **IC-7100 USB**. In either case check tuning and operate PTT
yourself. A missing radio holds the audio route unavailable. A new
audio operation must wait for the previous owner to release the device.

An active Fast transmission or duplex loopback test continues when switching
to another modem. Receive-only Fast listening stops and releases its audio path.
Starting Fast allows up to two seconds for asynchronous device release, then
reports if audio remains unavailable. Automatic listening retries after a short
delay. A blocked transmission can be retried when the device is idle.

### Fast satellite reception

Select the satellite and a digital operation in Legacy Satellite. Choose
**Fast Modem**, **Satellite Tuning → FORCE: Legacy Modem**, **IC-7100 USB**,
and the **IC-7100 SSB · 2.4 kHz** Fast profile. In the transceiver row,
**Satellite RX** follows the shared **Fixed RX** preference. **Auto** uses
ordinary SSB-demodulated audio and **Force WideIF** uses the 12 kHz IF.
Use live audio and leave **Mark tape** off for WideIF. Fixed-frequency Fast input and
explicit Legacy voice operation continue to use ordinary audio in either
setting. WideIF does not add a Fast pass scheduler, automatic keying or
satellite loopback. Use a matching Fast waveform at both ends.

For live playback through a Legacy linear satellite data split, operate
PTT yourself. With Legacy **TX power → Auto**, the paired Linux IC-7100
can temporarily raise weak stereo playback to −8 dB at USB MOD 44/255
or −12 dB at 1–43. Your TX volume still applies. Above 100% the mixer
stays unchanged. Check actual RF output separately. See the
[shared drive checks](matrix-satellite.md#transmitting-under-direct-control).

The tuner retains the [full satellite scale](legacy-frequencies.md).
Click or type a downlink offset. Start a drag or a 100 Hz wheel step
in the top third for downlink, the bottom third for uplink, or the
middle third for both together with their existing separation. With
the halves apart, a middle press puts the downlink at the cursor.
Double-click to reset the tuning offset.
**RX only** extends listening beyond the paired band without assigning an
uplink. In ordinary SSB audio, Fast searches around the selected dial using its normal
acquisition. With WideIF active, the outlined upper strip shows the wider
range of carrier centers Fast is checking. Point there and move away for
**Fast IF search** and the downlink limits. The strip appears only during
active WideIF acquisition.
The FT highlight without an active FT receiver is a preset preview.

WideIF requires a paired input providing 48 ksample/s with response through 19.5 kHz.
The receiver uses the acknowledged physical dial and the predicted
Doppler trajectory at capture time. It removes the movement once, retaining
the [satellite-specific uncertainty](../include/datapump/satellite/if_acquisition.hpp)
up to ±6 kHz. Keyed QAM training is searched in overlapping filtered bands.
FSK compares the expected sequence of opening tones, and OFDM correlates
the addressed tile pairs. The selected channel is projected back to ordinary
48 ksample/s audio and the retained opening is replayed into the native
Fast receiver. A proposal alone cannot release content. The Legacy monitor
receives only the nominal 8 ksample/s audio channel. A retune that breaks
capture continuity or a radio reconnection invalidates the old stream.
The receiver must acquire again before it can complete a transfer.

### Fast message protection

Fast offers private-key confidentiality and separate AMATEUR authentication.
AMATEUR zeros uses public zero-valued material. AMATEUR authentication uses
a separately trusted signing bundle to authenticate the complete source. Text and
files use [streaming XZ source compression](fast-xz.md). QAM, OFDM and FSK
use the same addressed keystream scheme for acquisition, tracking and
completion. AMATEUR peers can reproduce these references using public
material. Private peers derive the references from their shared key and
the acquired clock slot and nonce. The occupied spectrum and transmission
duration remain observable.
[Fast waveform and encryption](#nonrepeating-waveform-and-outer-encryption).

## Fast simulation

The developer-only **Sim / live** page offers **Live audio**, **Simulation**, and
**Live loopback test**. Live audio is the default and uses the selected audio
device for ordinary transmission and reception with clean application PCM.
Receiver declarations still determine the local search bounds and automatic
profile in Live mode; they do not inject synthetic effects into the audio.
Simulation sends the Console message or file through the native Fast sampled
channel and receiver entirely in software, without opening hardware audio.
Its results are labeled separately from live audio.
Normal Fast tests cover functionality across supported configurations, using
explicit fixtures where appropriate. Dedicated performance studies of
Doppler/delay spread, selective AM, modulation versus spread, or high-fidelity
channel qualification require an explicit user request. See
[Fast testing scope](building.md#fast-modem).

The shared row declares baseband and shift oscillators and the RF shift
coordinate. Console declares Doppler and delay spread, selective AM and
receiver search margin.
The initial **Speakers / microphone** and **Speakers / mic · short** declarations
select **None 0Hz 0ms** for Doppler/delay and **None** for selective AM. Acoustic equalization,
synchronization and other receiver concessions remain enabled. **IC-7100 SSB**
starts at **HF common 1Hz 2ms** with selective AM set to **None**. The independent
Doppler/delay dropdown orders **HF typical 0.5Hz 1ms**, **HF common 1Hz 2ms**,
then **HF moderate 10Hz 6ms**. It declares the expected diffuse spread and
receiver bounds. Software Simulation uses a corresponding simplified channel
model and bounds. These are named conditions, not complete channel
distributions or guarantees. The QEX paper also reports a
0.66 no-AP decoder plateau at its 10 Hz / 3 ms point; this is not a Fast
receiver sensitivity claim, and that point is no longer a Fast preset. FT8 is
a protocol and waveform, not an atmospheric condition. Selective AM remains a
separate control with its existing **None**, slow, fast and Each percentage
choices. Each profile retains its
own declaration draft. See the [channel-model guide](channel-models.md) and
[diffuse-FSK policy](../_ref/algorithms-fastModem/fast-diffuse-fsk-policy.md).

Slow 0.1Hz and Fast 1Hz are separate selective-AM diagnostics. They use the
native three-band finite delayed filter with sinusoidal coefficients, centered
on the active occupied-band center and spaced by
`max(occupied_bandwidth_hz/3, 10Hz)`. Their phases are independently seeded,
and Each enables both diagnostics. The effect runs before oscillator and noise
processing, with its delayed tail drained. Manual Simulation and explicit
loopback tests inject the effect. Ordinary spread waveforms use 40 seconds
of settling. The compact Short long-delay waveform uses its three-second
pre-DATA schedule. The control remains independent of the Doppler/delay
declaration.
A nonzero Live audio declaration is currently unsupported and blocks a new
transfer. Diagnostic success leaves practical selective-AM service unqualified.

Every nonzero declared or injected Doppler/delay spread is treated as diffuse.
For configuration, D means maximum differential-delay support and B means
twice RMS diffuse Doppler width. These two values do not determine a universal
maximum symbol rate: actual detector windows, frequency response, oscillator
search, timing uncertainty, delay guard and channel passband must be included.
A sparse or two-path simulation success cannot grant admission. The supported
FSK catalog contains `4-31.25spacing_31.25rate-FSK` and
`2-62.5spacing_31.25rate-FSK`. Both use 31.25 symbols/s, so each symbol lasts
32 ms. FSK uses the settling, opening, training and protected nonce described
above. Transmitted tones have constant analytic power and continuous phase
across adjacent tones. The 0.4 ms ramp applies to the signal edges. Admission
checks diffuse delay, Doppler and oscillator conditions against the receiver.
[Current FSK qualification](validation.md#fast-constellation-fsk-termination).

### Historical FSK timing and admission

The earlier partial-Gram calculation
selected 4-62.5spacing_6.25rate-FSK with J=2 and rank 10. The later shared-
reference Auto check selected 16-62.5spacing_6.25rate-FSK at 20 dB, 10 Hz /
3 ms, RF 0 and 30 MHz, with J=1/rank 6. An intermediate `2^19` work-cap
calculation then proposed 4-wide at the RF 30 MHz, 48 kHz point. The final
`2^17` cap rejects that tuple before PCM. The 16-wide result is an earlier pure
reference-waveform calculation; neither intermediate selection is a current
RF30 admission or reception result. The earlier 20.5 dB rejection belongs to a converted-48-kHz/rank-one reference route and is
historical. The old Auto used a named raw-`wireFs` reference and separately
checked the input geometry.
The four-OFF calendar used four OFF symbols, eight sync symbols and up
to sixteen DATA symbols per group. At 31.25 symbols/s, its fixed intervals are
1,792 symbols (57.344 s) for four tones and 3,584 symbols (114.688 s) for two
tones. The 18-symbol public preamble adds
0.576 seconds after the 40-second lowest-tone settling interval. These are
calculated schedule durations, not measured service or airtime qualification.
Former cadence, anchor, and alarm
timing measurements used the 6.25-symbol/s geometry and do not establish timing
behavior at the new rate. Earlier schedule work addressed true EOF-noise changes
that could not rebuild K=8 references before the 32-second anchor aged out on
the former four-second cadence. Alarm dimensions N=3220 normally and N=5004
for M=64 belong to those former geometry checks. These are historical alarm
figures. Physical completion required six seconds of scored quiet. The old
tail reserved one quarantine group, two
OFF-reference rebuild groups, four two-group units for minimum quiet, and six
more two-group units for interrupted scoring. With 28 symbols per group at
31.25 symbols/s this gives
`(3 + 2*(4+6))*28/31.25 = 20.608 s` before clock and support guards. The
earlier four-unit budget was 9.856 seconds; an intermediate six-unit estimate
was 13.44 seconds. Both predate the ten-unit reserve. These are
calculated budgets, not measured completion times. Two historical default-
point simulated diffuse trials passed exact text and quiet, but RF 30 MHz had a
76.944-second receiver burst, so they do not qualify live service. Those trials
used a prior 16-wide geometry; they do not qualify either mode in the current
catalog or its complete service. The current FSK identity binds
nominal wire sample rate and a 44.1 kHz minimum native hardware rate. Native
capture keeps its actual sample rate separate from immutable wireFs; it is not
silently converted to the nominal rate. For the former constellation, raw
44.1/48/96 kHz references supported the tested 20 ms/J=1 geometry and the
converted 48 kHz check supported 5 ms/J=2. This is geometry evidence, not a physical hardware
input guarantee. FSK WAV input must declare the exact nominal wire rate;
mismatch is rejected rather than silently reassigned. QAM WAV
behavior is unchanged. Saved channel declarations, including the new SSB
default, restore through the existing per-profile draft path. The FSK numeric
engineering floor is 40.5 dB-Hz, equivalent to +6.698 dB in the 2.4 kHz
SSB/FM reference bands and −1.930 dB in the 17.5 kHz short-acoustic reference
band. Standalone SNR input of 0 dB in the short-acoustic band is above this
floor. Input of −6 dB falls below it, and known FSK requests at that level
reject before source access. Admission converts Expected SNR using its
reference bandwidth and checks known simulated or configured C/N0 before
source access. The GUI applies the selected channel's SNR to both Auto and
manual waveforms. Actual live C/N0 requires a measurement.

Only the two catalog modes above are available as physical/configuration
choices; the operational work gate can still reject a supported geometry.
For tone count `M`, selected bins/tone `b`, admitted fine-pair count
`Fmax` and `Tmax`, the earlier permissive trial used
`ceil(M*b*Fmax*Tmax*actualFs/48000) <= 2^19`; its live-service failure showed
that value was too loose. The frozen shared cap is `2^17` weighted 48 kHz
reference units. Exact runtime work is checked before batch execution and no
hypothesis is truncated; Auto/common preflight checks before plans or PCM. A
per-process neighborhood allowance is debited once from the shared acquisition
allowance; failed candidates cannot reset it.
Let `F` be the admitted common-CFO half-width and
`df = Fs/bit_ceil(2*full_count)`; then `Fmax=1` for `F=0`, otherwise
`Fmax=2*floor(4F)+1 + 2*(ceil(2F/df)+1)`. `Tmax` is 147 only when
`Fs % 4000 == 0`, and 323 otherwise, to handle half-sample ties conservatively.
At the 48 kHz RF30 default, a former Auto evaluation proposed 4-wide but the
tuple exceeded the frozen cap and was rejected before PCM. Broad-CFO 44.1/96
kHz routes were unsupported by this work bound; None-spread 44.1/48/96 kHz
routes remained valid. These are historical engineering limits, not universal
CPU proofs. The former 7.074 MHz, 20 dB four-wide Auto case had prospective
work 121,716 under the reviewed cap and passed one modeled two-interval service
smoke. These outcomes do not qualify the two current catalog modes. See
validation for the original fixture and limits. See the [validation record](validation.md#fast-channel-defaults-and-receiver-consolidation--29-november-2026)
and [compatibility research](../_ref/algorithms-fastModem/fast-fsk-compatibility.md).
The known-C/N0 admission screen applies to FSK. See the short acoustic
reference for the standalone −6 dB coherent profile and the wireless
clipboard latency goal. [Short acoustic transfers](fast-acoustic-short.md).

The former coherent quiet search checked geometry before receiver
construction against a 1,024-cell/depth-24 family budget and a 500,000,000
counted-preparation quota. For `Q` unique nonzero half-symbol positions, `T`
nonzero symbol/tap terms and geometry block bound `B`, the checked reservation
is `B*(712*Q + 432*T + 3134)` across newly prepared raw and filtered curves;
frozen-filter reuse costs zero preparation operations. Exhaustion of the
1,024-cell/depth-24 search unit interrupted quiet and committed one fixed
erasure. It kept the causal guard and clock-expanded anchor without
refreshing it. The separate 500,000,000 preparation quota ended the attempt
without scoring physical absence. Strong points refreshed timing, and moderate
points could veto quiet. The search kept the most recent 10 seconds plus one
symbol of input. Its exhaustion repair passed the Session, telemetry, preset,
prefix and GUI fixtures of that revision while an acoustic case still failed.
The current receiver uses bounded forward observations for lock-loss completion.
[Current completion policy](#integrity-physical-completion-and-bounded-storage).

Historical tests passed all seven former modes through clean plain/typed
fixed-interval roundtrips under the four-OFF schedule, including incomplete EOF and completion only after observed
quiet. The three clean timing controls report errors 0, 17 and 1 samples under
the independent 31-sample bound. Public/keyed three-byte source-codec cases
pass, as do the seed-461 stationary-noise, interior white/colored episode and
terminal-noise-rise controls; weak episode bits include errors/erasures and do
not qualify coded transfer. Four −10 dB wide-spaced source-codec trials pass
at zero prefix with origin held at zero. In a separate fresh 16-wide noisy case
with expected origin 137, the receiver initially chose origin 480 (343-sample
error); candidates near 137/120 were outside the local 480–1440 window. The
matched union-window repair now passes that same input at origin 120 (17-sample
error). Clean origin zero remains zero, and a separate noisy 7679-sample
prefix case passes at one sample. The previous failure is retained in evidence;
these matched cases do not establish timing across clock drift or the full
admitted CFO range. The exact sources, executable provenance and original
failure are retained in the [native FSK compatibility record](../_ref/algorithms-fastModem/fast-fsk-compatibility.md).
Two historical bounded 20 dB/10 Hz/3 ms Gaussian channel-probe trials recovered
exact text and physical quiet at RF 0 and 30 MHz, but the RF 30 MHz receiver had a
76.944-second initial processing burst against a live FIFO of about one second.
These trials do not qualify real-time or general diffuse reception. No hardware
sensitivity, dropout-recovery or complete-receiver capacity is established. The
adjacent-knot timing correction passes its isolated
337-assertion component check, and canonical-curve matched-quiet/actual-CFO
probes pass 21,834/21,836 checks; neither qualifies the full receiver. A bounded
rotation timing-projector recipe has only partial pure-check coverage, while RX
commonword integration remains pending. The GUI `--loopback` application check
covers Signals/Files, monitoring, tab changes and cancellation, but not the
original `continuous_console` live scenario. The separate `gui_loopback` regression passes in 40.5 s; this does not qualify
physical hardware behavior. The earlier canonical-curve `continuous_console`
attempt failed after acquiring 1.80632 seconds of a 9.1-second relisten; capture
overran at 7.09573 seconds after all 439,289 samples were delivered, with no
completed text. That is historical failure evidence, superseded for current GUI
functional status by the latest full `gui_fast_live` pass described below. The
old implementation's 29.5-second overrun is a separate, uncontrolled failure
and not a matched capacity comparison. The latest GUI isolation unit passed
with the then-current 10 Hz / 3 ms SSB preset and restoration of the saved
1 Hz / 2 ms draft. This historical GUI check predates removal of that preset.
The mathematical
derivation and receipts are in the
[native FSK compatibility record](../_ref/algorithms-fastModem/fast-fsk-compatibility.md).
Earlier sparse-path and high-rate spread results remain historical research only.

The latest full default `test_gui_fast_live` run passes in 127.09 s under
observer `5694db82`. It includes `continuous_console`, audio reconfiguration,
deselect, completion between polls, incomplete history and
wire/acoustic/acoustic-short live scenarios. The earlier canonical-curve
failure and old 29.5-second overrun remain historical failures from other
runtime contexts, not current functional failures or matched capacity
comparisons. The receipt is `local-evidence/fast-final-observer-functional-check.txt`.
The separate `gui_loopback` check passes in 40.5 s and key generation in 8.87 s.
These checks do not qualify physical hardware. Exact earlier suite receipt and
binary/archive identity remain in `local-evidence/fast-gui-live-small-ambiguity.txt` and
`local-evidence/fast-gui-live-small-ambiguity-hashes.txt`. Matched pure
plateau work fell 65,536 / 0.93175 CPU s to 7 / 0.001448 s over the same
`[0,7]` hull; the strong-fringe case's wider hull after the count fell 15 to 5
remains unscored. Prospective 10/20 ms FSK physical geometries passed admission
at RF 0/30 MHz only in the raw-reference pure checks: raw 44.1/48/96 kHz
routes support 20 ms/J=1, while converted 48 kHz supports only 5 ms/J=2. The
shared-reference mode-selection route is not matched to the older ordered SNR
rejection, and neither establishes a full public admit or diffuse FSK PCM
preflight. The channel-probe trials establish only those two simulated PCM
outcomes, with no real-time, broader diffuse or capacity qualification.

An explicit timing-word weight-ownership contract now passes 479 assertions;
the earlier 474-assertion algebra result remains historical, with inventory
10 point comparisons, 28 continuous comparisons and 76 dense Gram solves.
Additional bounded checks also pass the 700 rejection / 110 metadata / 40 throwing-source API contract, audio energy
windows and minimum-rate/platform checks. A zero-spread four-wide acoustic-short
clean interval also passes source completion with 2,048 bits. These are
component and clean-channel results. The earlier 20.5 dB screen rejection
belongs to a converted-48-kHz/rank-one alternative route, not the current raw-
wireFs public default; preserve it as historical route evidence. A
weak-continuation component check exceeds its 190.8304 width bound
(191.1798956 at observation 387,353) under oracle hints; its same-cell
joint-threshold diagnostic is below threshold, but the width failure remains.
The default-point trials establish only their two simulated channel outcomes,
not live service or broader diffuse reception; they used the earlier 16-wide
geometry. An intermediate preflight proposed 4-wide FSK at RF 30 MHz/48 kHz,
but the final frozen cap rejects that tuple before PCM. Its bounded trial
failed the one-second push budget. A former 7.074 MHz, 20 dB simulated service
point passed one bounded case under its earlier geometry; it does not qualify
current-mode service. Fast remains a cheap synchronous modem;
historical search and extremely weak-signal operation are outside its current
scope. Follow-up is limited to that bounded service smoke, with no expanded
campaign.
The integrated clean case 6 interval now passes both APIs with 24 workers and
23 helpers at 354,723,055 bytes workspace; the 3.41049-second single run is not
a speedup claim. Two separate zero-spread −10 dB public-codec intervals pass
for four-wide seed 503 and 16-wide seed 509. Origin-point budgets still do not
qualify interval containment; bounded zero-epoch publications pass only for
those two cases, and variable-clock handling remains open.

The native `ReceiverInputModel` and Session input default to **unknown**. There
is no operating ideal-ON input path; public non-unknown input-model opt-ins are
rejected.
Historical ideal-ON experiments remain conditional research evidence and are
not used to score ordinary WAV, live audio or Session input.
The unknown-input −10 dB four-wide case acquired but retained a 3,840-tick
timing hull against a 961-tick radius, emitted no DATA and did not complete. A
clean unknown-input control for the former 256-tone catalog mode completed.
Ideal-ON results are
conditional and do not replace the unknown-input failure. This weak unknown-
input point is unsupported and outside the intended cheap synchronous scope,
and is not a promised weak-signal campaign. The FSK numeric engineering floor
is 40.5 dB-Hz; known numeric Expected SNR below its equivalent original-band
value rejects before source access, while unknown live SNR is not invented.
This is a configuration bound, not measured sensitivity. The experimental
ideal-ON operating path has been removed and public
non-unknown input-model opt-ins reject; historical ideal-ON results remain
conditional research evidence. Native 44.1/48/96 kHz Session cases, GUI checks
and mock-provider transport checks pass; broader resampler/presentation and
physical-device qualification remain unestablished. The OFF-support table now
passes 169 assertions across 21 rows with zero obstructions; that algebra
result does not make the algorithm's information-discard property a physical-
impossibility claim.

The explicit FSK cable-cancel ordering failure is repaired: focused forced
cancellation and the original Session regression pass. Native Session status
controls pass 117 assertions for pending EOF/partial-consume cases. These do
not establish physical cable behavior.

For clean declarations, Auto resolves a deterministic local waveform from
Expected SNR. With diffuse declarations, Auto selects from modes admitted by
their applicable receiver bounds. Moving acoustic FSK uses the active tone
receiver's own bounds. Manual
settings and saved drafts use the same preflight before transmission or
simulation; both peers need matching waveform settings. This configuration
decision does not establish successful reception.

When Fast is selected in **Live loopback test** mode, ordinary reception stays
active while idle. Starting a bounded test closes that receive session before
opening the duplex test; after completion or cancellation, receive-only
monitoring resumes. Only one session owns the audio device at a time. Switching
tabs does not stop capture. Switching to another modem stops idle Fast
monitoring for the shared audio handoff, while an active bounded test can finish.

**Run loopback test** sends the selected nonempty Console text or file through
the selected profile, device, output routing and encryption. Encrypted tests
require the selected key. The explicitly started test injects the declared
oscillator, spread and selective-AM effects into the waveform before physical
playback and capture. Idle receive-only monitoring in Live loopback mode remains
clean, like ordinary Live. The complete source is prepared and its encoded
airtime checked before audio opens.
The test uses the selected TX volume. Loopback preflights the exact compressed
source asynchronously and cancellably before opening audio. All formats use a
1,200-second hard cap. The audio budget is derived from the prepared source,
capture preroll, clock correction, channel and filter tails, and completion
grace. Its wall budget includes source preparation. Capture must start within
**5 seconds**. A source/profile combination exceeding the audio budget is
rejected, never truncated or replaced with a fixture. After playback, capture
can remain open for up to **92 seconds** within the test budget to observe
the lock-loss deadline. Without acquisition, capture drains for **2 seconds**.
Playback continues with silence while the receiver finishes, avoiding an audio
server drain wait. Progress separates audio samples queued for playback from
samples captured at the receiver; the playback count includes silence and does
not confirm speaker output. If the shared audio service is still busy,
handoff waits at most **2 seconds**; cancellation remains available and is
acknowledged after owned audio work closes. Capture starts before playback once
the handoff succeeds. Console text and attachment drafts remain intact after
sending.
Test status, counters and captured receiver plots are labeled **LOOPBACK TEST**.
A result enters Signals or Files after a verified terminal or an observed
lock-loss timeout, decoding, integrity and exact source comparison. These rows
retain **LOOPBACK TEST** provenance and use the ordinary restricted text
presentation, copy, paste and explicit attachment-save actions. A failed,
cancelled, timed-out or mismatched test does not publish a completed result.
AMATEUR zeros loopback checks corruption and exact source equality. Private
and AMATEUR keyfile modes also require whole-source authentication. The last
test outcome stays visible while idle monitoring resumes, alongside the status
of the current audio capture. Cancel stops the bounded test without manufacturing
a completed reception; loopback-mode monitoring then resumes if Fast remains
selected.

### Exclusive input gain

Audio cable starts with **Exclusive** on supported systems. In **Audio
device**, **System default** opens both directions exclusively. Input and
output defaults resolve independently. On Linux you can also select a
dedicated ALSA hardware device for both directions. Fast retains an already
selected hardware route when enabling Exclusive. Turning Exclusive off
restores the previous shared selection.

If another application holds the output, stop that playback or choose
**Shared TX · Exclusive RX**. This option uses the system defaults and keeps
exclusive capture with automatic hardware gain where available. Switching
only output sharing leaves ongoing reception alone. **TX volume** still
sets the modem's output level. Shared playback can apply mixer volume,
resampling and other applications' sounds. Prefer a dedicated exclusive
route for maximum cable dynamic range. Fast never retries an exclusive
transmission through a shared output automatically.

Linux opens the raw ALSA endpoint reported by local PulseAudio or PipeWire's
PulseAudio interface. Fast can wait up to six seconds for the sound server
to release an idle endpoint. After repeated busy responses on output, Fast
can report contention sooner if the server confirms an active playback
stream on that same device. Explicit raw ALSA defaults take precedence. With
the ordinary ALSA default and an absent raw endpoint, Fast can use a sole
hardware endpoint in that direction. Virtual and ambiguous routes, custom
ALSA PCM graphs without a raw default, and persistently busy endpoints report
why Exclusive could not open.

Windows uses the default input and output in the Console device role, with
event-driven WASAPI exclusive streams. The endpoint chooses a supported
hardware rate and PCM format. If the device is busy, exclusive access is
disabled in Windows, or the required audio format is unavailable, Fast reports
the opening failure. [Windows default routing](https://learn.microsoft.com/en-us/windows/win32/coreaudio/getting-the-default-device-endpoint-for-stream-routing) ·
[WASAPI exclusive streams](https://learn.microsoft.com/en-us/windows/win32/coreaudio/exclusive-mode-streams).

During **Live audio** reception and **Live loopback**, **Exclusive** enables
automatic input gain when the opened input exposes a calibrated hardware
volume control. The input readout shows the current gain in dB. On Windows
the control must report hardware volume support for exclusive capture.
Shared capture and devices without supported hardware gain use their existing
input settings. [Windows endpoint volume](https://learn.microsoft.com/en-us/windows/win32/coreaudio/endpoint-volume-controls).

The receiver measures signal energy, peaks and clipping before resampling.
Mixer percentages describe the device's control position. The controller
uses calibrated dB and PCM headroom. On a supported Exclusive capture,
it first measures the incoming PCM. It raises both channels toward the
hardware maximum while keeping the projected peak within 60% of full scale.
This leaves room for mixer rounding and gives weak signals
high ordinary input sensitivity while the receiver searches. The separate
Linux microphone boost follows the weak-input and overload rules below.
Providers without a calibrated maximum can still move a heavily attenuated
input toward nominal unity.

The controller can back down toward a 26 dB allowance above the local
ordinary gain at unity after observing a stable idle floor. This includes
very quiet broadband input with some spectral coloration when six of the
last eight observations support the same level. Radio profiles use this
calibrated relative allowance with the existing very-low-level and
spectral checks. After lowering idle gain,
the receiver requires two successive structured observations more than 6 dB
above the measured idle upper level to start raising gain again. An ADC
noise floor after the gain stage can stay constant as gain falls, so this
check uses the measured PCM level. Newly settled idle observations refresh
that level even when the mixer stays on the same step. The controller also
compares clearly noise-like idle PCM against approximate targets of −54 dBFS
for cable and −34 dBFS for speakers and microphone, based on representative
quiet measurements. These wideband RMS targets are estimates from specific
devices and rooms. Weak-signal gain recovery also checks sample variation
above the low-frequency bias region before raising a separate input boost.
The waterfall displays the samples at the applied hardware gain. Clipping
and measured symbol-error comparisons govern gain when a signal arrives.

Before lock, a weak, sustained signal can also raise gain. Structure in
the PCM, energy above the observed ambient level and a settled response
to a known gain change help distinguish weak input from converter noise.
Gain increases leave headroom and pause while the receiver fits the
opening. If clipping protection has already run before lock, several quiet
observations followed by sustained new input can rearm startup gain. Once
acquired, a dropout does not restart the startup gain sweep.

Clipping still takes priority. On Linux, when System default resolves to a
supported external or internal ALSA microphone path, sustained clipping
first reduces the identified hardware microphone boost. This can prevent
clipping ahead of the ordinary Capture Volume control. The displayed gain
combines both calibrated stages. Repeated extreme samples near the expected
attenuated full-scale level can also expose clipping before Capture Volume,
even when its attenuation keeps PCM below full scale. With confirmed weak
input before opening fit, a mapped ALSA microphone boost can rise one step
when Capture Volume has reached its maximum and the measured peak predicts
at least 5 dB of remaining PCM headroom. Normal level adjustments and
quality trials use Capture Volume. Once coherent
QAM or APSK tracking yields fresh error measurements on verified signal,
the receiver can try one adjacent hardware step. It bounds the step to
0.75 dB, or 0.40 dB for dense cable waveforms whose amplitude tracking
range is narrower. If the device has a coarser control, it holds that
gain during the trial. The receiver waits for settling and compares fresh
EVM observations whose supporting PCM has comparable RMS after compensating
for the gain change. It measures freshness from receiver publication, which
follows waveform-specific filter lookahead. Settling and RMS use the original
PCM coordinates. Long-delay OFDM measures the error on a fixed set of
independently checked timing tones before inverse equalization. It divides
the sum of squared residuals by the sum of predicted signal energy, so a
deeply faded carrier cannot dominate by division through its own response.
The observation carries its full interpolation aperture, including any
receiver-side SSB translation filter. The constellation plot separately
shows error in the equalized payload symbols.
The negotiated capture buffer, any PCM waiting for delivery,
and the resampling filter set the minimum time between a gain write and
comparable PCM. Providers with unknown buffering still permit startup and
clipping control. ADC peaks determine clipping and headroom. The
receiver reverses a trial when error rises, signal support is lost, or the
improvement is too small.
FSK uses the startup level and clipping controls.

Dense cable reception can also refine gain during the existing preamble.
The receiver checks an independently addressed training window about four
seconds into the signal and uses fresh, held-out symbol error to compare
one adjacent hardware step of up to 0.75 dB. The controller reserves time
to settle and, if needed, reverse the step before the final opening fit.
It keeps an adjustment only when all three settled measurements improve
by more than the comparison margin. A late or missed training window can
leave gain fixed during the opening. The local check uses the existing
keyed symbols and preamble duration. The Generous reserve remains 1.4×
for non-short channels and 1.2× for Short, rounded to whole symbols or
blocks. This keeps the time available for gain settling elsewhere in the
audio or radio path.

The gain readout and loopback report name the reason for reversing a trial
and confirm that the previous input gain was restored when the device
reports it again. A missing or mismatched device readback gets its own
status. A trial with no clear symbol-error improvement means the adjacent
step did not reduce the measured error by the required margin. Symbol
error includes residual inter-symbol interference, noise and distortion.
The loopback result separately checks physical completion and exact
recovery of the selected source.

The test suite log includes the Signals gain readout for every Exclusive
loopback case. Its closing report lists missing or lost hardware control,
failed restorations and clipping the controller could not reduce. Each
entry identifies the channel, spread and Expected setting.
It also lists inconclusive gain trials separately. Each entry says whether
the transfer was received, failed, or was cancelled. A cancelled suite
keeps the findings from cases it already ran. A confirmed rollback after
an adjacent setting produced no clear improvement appears in the case
log as a normal gain decision.

Each automatic gain adjustment sets both hardware input channels to the same
attainable level, including when the modem uses Left mono. A mono input with
one hardware volume control uses that control. The capture session restores
each channel's original setting on closure when it still owns the change.
An external mixer edit on either channel takes precedence. Gain control runs
outside PCM delivery and decoding. Loopback reports the first and last
observed gain and the number of adjustments. When the listener resumes
after a loopback, it measures the current input again under a new gain lease.
The fixed-gain loopback SNR estimate requires stable input controls,
including when startup aligns a split stereo pair.

WASAPI uses the hardware dB range of the opened System default capture
endpoint. If rounding would exceed the weak-signal headroom limit, Fast
selects a lower safe step. When coarse rounding would leave an overloaded
input unchanged, Fast tries the next lower hardware step. Fine error
trials still use their stricter step limits. If a write succeeds and its
readback temporarily fails, cleanup restores the original levels when the
full endpoint readback matches the attempted write. This includes a
master write that preserves balance and a channel write that updates the
reported master. Immediate readback also checks the entire endpoint state
before another write, so an unexpected mixer edit takes precedence.
The dense DATA limit admits a nominal 0.40 dB hardware step even when
rounded dB readings differ by slightly more. [WASAPI hardware steps](https://learn.microsoft.com/en-us/windows/win32/api/endpointvolume/nf-endpointvolume-iaudioendpointvolume-getvolumerange).

[Live loopback validation](validation.md#fast-exclusive-live-loopback-gain) ·
[Paired gain validation](validation.md#fast-exclusive-paired-microphone-gain) ·
[Audio cable overload validation](validation.md#fast-exclusive-cable-upstream-overload) ·
[Weak-start gain validation](validation.md#fast-exclusive-weak-start-and-fine-gain) ·
[Fixed-gain symbol-error comparison](validation.md#fast-exclusive-fixed-gain-symbol-error) ·
[Preamble fine gain validation](validation.md#fast-exclusive-preamble-fine-gain) ·
[High-start capture validation](validation.md#fast-exclusive-high-start-capture).

Transmit power, path loss, and receiver noise density (or Off) remain Simulation
link-budget controls. They are separate from the Console receiver declarations.
Shift frequency is an RF coordinate used for oscillator bounds and test
injection; it never changes the Fast audio carrier or passband. The declarations
and injection have different jobs:

- Transmit power, path loss and receiver noise apply only in software
  Simulation. Signal samples use normalized PCM units: transmit power and path
  loss determine the equivalent received level relative to separately added
  receiver noise. They do not turn down playback at the DAC. Simulation noise
  is added at the modeled receiver input, so common receive gain does not change
  the modeled link ratio.
- In Live loopback mode, transmit power, path loss and noise are disabled and
  retained. They do not change physical transmit audio or captured receiver
  input. An explicitly started loopback test copies the selected oscillator,
  spread and selective-AM effects into the test waveform before playback; the
  copied search margin is fixed at one and is not an injected impairment. Plots
  continue to show actual captured audio.
- Live loopback uses the selected TX volume, like ordinary transmission.
  Exclusive loopback can temporarily adjust the hardware input gain.

Simulation preserves modeled delayed tails and propagates the continuous-symbol
FSK terminal. Receive observations and modeled playback duration use the
local scenario clock.
Changing a channel profile or declaration revalidates the receiver envelope and
deterministic Auto profile. Unsupported receiver bounds disable new listening
and transmit actions while keeping declarations editable. Separately invalid
test-channel or link-budget settings disable Simulation and explicit loopback;
they do not insert effects into ordinary Live PCM. Diagnostics report the
required frequency range, available sampled band, and oscillator/channel
allowances.
It reuses the native spread and selective-AM kernels. A loopback pass requires
a verified terminal or observed lock-loss deadline, integrity verification,
and exact reception of the selected text bytes or file bytes and filename. An audio/time limit, capture gap or
early receiver end is incomplete. A cable test exercises that local audio path
with synthetic propagation effects; it does not establish RF propagation or
transceiver qualification. See the [current measured outcomes and limits](fast-radio-capacity.md#propagation-and-differential-carrier-qualification).

The opt-in native FLTK checks require the selected physical audio path and an
available display. The `--fast-live-loopback acoustic-short-auto 100` scenario
uses the actual button with speakers and microphone, checks exact received
text from Signals, and checks monitoring after each of two consecutive tests.
The `--fast-bulk-tape-time-loopback` scenario exercises the single Console
button for Speakers / microphone at Tested 25 dB, with both crystal presets,
zero shift, no declared spread, Left mono and 100% gain. It checks exact text
and preserves the populated Tape time field. Loopback uses a shared fresh
epoch for playback and reception. Tape time controls ordinary Live replay.
The `--fast-live-loopback acoustic-short-worst 100` scenario runs one such
test with the 35 ms and 0.50 Hz synthetic spread applied before the speakers.
The `acoustic-short` scenario exercises authenticated text and attachments
at the same 22 dB Expected SNR. The `wire-clean` scenario exercises a physical
cable at its Tested setting. `--fast-wire-live 65 100 350 2097152` exercises
the Console loopback with a 2 MiB authenticated attachment at 100% transmit
volume. `--fast-wire-live-suite` exercises the available Expected choices
with the default cable device and spread None. The suite uses the physical
path's available SNR. The `--fast-live-acoustic-peer` check uses the Short default
in ordinary Live mode. The unattended `gui_fast_loopback` regression uses
simulated audio devices with the production modem.

The bounded native probe runs the ordered editable manual cases, including
encryption, exact attachment comparison and scored physical completion:

```sh
./build.sh configure
cmake --build build/dev --target fast_channel_probe --parallel 4
python3 tools/fast_manual_cases.py --list
python3 tools/fast_manual_cases.py --output local-evidence/fast-channel/manual-simulation.json
# Physical cable only; select the actual connected playback/capture route:
python3 tools/fast_manual_cases.py --live --device default --tx-gain 1.0 \
  --output local-evidence/fast-channel/manual-live.json
```

The probe's deterministic encryption keys and source are test fixtures, never
operating keys. `--case-index N` selects rows after validating the entire list;
duplicates remain separate. Shortened or changed coding settings require
explicit `--profile-override` and are recorded separately from the defaults.
An audio/wall limit, missing acquisition or failed authentication is not a pass.
See the [current measured outcomes and limits](fast-radio-capacity.md#propagation-and-differential-carrier-qualification).

## Live signal plots

The Fast interface shows waveform, waterfall and constellation plots while
receiving, transmitting or testing. Each plot identifies TX or RX. The waveform
uses the latest 1,024 actual PCM samples with a fixed ±1 scale; its caption gives
the visible time span and RMS audio level in dBFS, with the sample rate on wider
plots. **CLIPPING** indicates recent samples reaching full scale. While waiting
for synchronization, the tracking readout also shows input RMS and peak levels.
The waterfall uses a 512-point Hann-window
FFT of recent audio, with frequency increasing left to right, newest rows at the
top, and amplitude in dBFS. These are audio measurements, not RF power or SNR.
During ordinary Live reception and Live loopback mode, the waveform and
waterfall follow captured PCM independently of receiver acquisition and decoding,
including before and after a bounded test. Constellation age follows the sample
time of its receiver observations; **Last** means new audio is arriving while
the displayed points are older. During ordinary Live reception, the readout is
the current input level in dBFS, not SNR. During and after an eligible loopback
test, it can show the last loopback signal-SNR estimate, with its reference-band
width and capture age. That estimate compares received payload energy near
decoded receiver progress with a valid microphone-noise baseline recorded
before playback; quiet post-test input does not produce a low or negative SNR.
These displays are measurements, not a guarantee of successful reception.
Loopback plots show the captured input, including the physical audio path, rather
than the generated playback waveform. Input I/Q and equalized constellation
points remain receiver observations and can lag while receiver work is pending.

Before the receiver has an OFDM preamble candidate, the constellation panel
can show **RX input I/Q**, labeled **Unsynchronized**. These are up to 512 actual
matched-filter observations on a free-running display clock, with the current
automatic amplitude scale shown in the caption. Noise and unrecognized signals
also produce points; this view does not indicate symbol lock or successful
reception. It helps distinguish a blank capture from audio that has not acquired.
When the OFDM receiver can equalize a preamble candidate, the panel shows
those received points as **Preamble candidate constellation** with **no lock yet**
while independent marker verification is pending. Candidate points can appear
even when that verification fails.

The 125 Hz binary FSK receiver displays **FSK preamble tone evidence**
from its opening fit and held cells. The horizontal position records
normalized high-versus-low tone contrast. DATA later appears as discrete
tone decisions.

Once payload symbols arrive, the panel switches to **RX equalized constellation**:
up to 512 actual equalized I/Q values before symbol slicing. TX points are the
transmitted mapper values. Training and pilots are excluded from these payload
plots. No ideal constellation or hard decisions are substituted for RX samples.

For two-instance speaker/microphone checks, select **Speakers / microphone** at
both ends, leave **Live audio** selected and verify **Live RX** before transmitting.
Use matching constellation, coding and encryption settings. An elevated waterfall with an **Unsynchronized**
input cloud means audio is being captured but Fast has not acquired it. Check
the selected input, audio levels and matching settings; the waterfall alone
cannot establish that the channel preserves the waveform well enough to decode.

Display snapshots publish at most ten times a second, and the waterfall retains
at most 96 rows. A new transfer resets the plots; stopping retains the last
capture, labelled **Retained**. **Stalled** marks an active session with no new
captured PCM for more than two seconds, even if decoder diagnostics keep changing. Switching modem interfaces preserves
an active transfer and its plots. Plotting uses independent bounded storage;
samples, display failures and GUI timing never feed modem decisions or physical
completion. Both native backends render the same immutable plot snapshots.

Fast uses an 836-logical-pixel default window height and a 756-logical-pixel
minimum. Console, Simulation and Modem details share the compact layout at
smaller heights. Profile, audio and action controls remain accessible across tabs.

## Channel profiles

The raw API/CLI profiles below include the fixed SSB standard and the high-SNR
cable, FM and acoustic reference points. The GUI resolves automatic **Expected**
choices to waveforms that pass current signal and geometry admission. The CLI
applies the same checks when passed `--expected-snr`. Expected SNR is an assumption, not a
measurement. See [SNR presets](fast-snr-presets.md).

Audio cable **Auto: Tested 70 dB SNR 17.45 kHz bw** selects 24-bit APSK
single carrier with rate-6/7 LDPC and sixteen 64,800-bit frames per coding
cycle. It occupies 350–17,800 Hz and estimates 308.23 kbit/s for a 50 MB
encrypted payload. **Baseline Generous** uses the same SNR reference with
4 dB of extra ambient noise, a 54 dB signal-to-residual-error ratio for the
dense single carrier and zero frequency-response loss. The numbered
Generous choices share these noise and residual budgets. Choices from
0 dB downward add 1% frequency-response loss and may select another waveform.
[Cable Expected profiles](fast-snr-presets.md#audio-cable).

The raw single-carrier cable reference uses **4,194,304-QAM,
LDPC 8/9, four LDPC frames per coding cycle, approximately 0.3% outer RS,
and one full marker every 16 intervals**. It sends 17,647.0588 symbols/s with
2% root-raised-cosine rolloff, occupying an ideal 18 kHz band from 300 to
18,300 Hz around a 9,300 Hz carrier. The default sample rate is 48 kHz and
output amplitude is 0.30. The historical trial below used both headphone
outputs; current routing defaults to left mono.

On 20 September 2026, the earlier four-pilot version of this clean-cable
operating point completed an exact live **50,000,000-byte
transfer in 1,290.664 seconds (21m 30.664s)**, including device startup and an
eight-second real silence tail. The signal occupied 1,281.087 seconds; all
6,980 LDPC frames converged and the complete source SHA-256 matched. The output
sample peak was 0.8922 with no digital clipping, no capture overrun, and a
maximum capture backlog of 0.304 seconds, below that cable profile's one-second FIFO.
**One successful whole-file trial does not establish an 80% success rate.**
Earlier 1,048,576-QAM / LDPC 9/10 development trials also transferred 5 MB
exactly; one used 139.043 seconds of signal with all 696 LDPC frames converged.
Those earlier 5 MB trials used a shorter preamble. Current single-carrier
estimates include at least the applicable active-training duration and
sixteen-symbol pilot words; the historical timings do not qualify this revised
geometry. The
[capacity cable study](fast-capacity-live-study.md) records wire revisions,
measured trials, failures and limits.

| Profile | Format | Symbols/s | Carrier | Ideal shaped support | Default constellation | Gross mapper rate |
| --- | --- | ---: | ---: | --- | --- | ---: |
| `wire` | Capacity | 17,647.0588 | 9,300 Hz | 300–18,300 Hz | 4,194,304-QAM | 388.24 kbit/s |
| `ssb` | Capacity | 2,181.8182 | 1,500 Hz | 300–2,700 Hz | QPSK | 4.36 kbit/s |
| `fm` | Capacity | 2,181.8182 | 1,500 Hz | 300–2,700 Hz | 64-QAM | 13.09 kbit/s |
| `acoustic` | Capacity OFDM | 1.302 blocks/s | Multicarrier | 501–18,000 Hz | 16-QAM | 52.10 kbit/s coded |

The acoustic raw API/CLI reference uses a 32,768-point FFT, receiver equalizer memory,
pilot stride 16, LDPC 3/4, depth 8, nominal waveform amplitude 0.40, and
single-channel output (the historical measurement used the right channel). Its steady source rate is 38.80 kbit/s; the table's OFDM coded
rate refers to the historical prefix-bearing geometry. Use `fast-info` for the current rate.
A real 5,000,000-byte transfer with the earlier 64-QAM/stereo preset completed
exactly in 746.47 seconds, but later tests reproduced 64-QAM decoding failures
on a stationary path. See the [routing diagnosis](fast-acoustic-routing-diagnosis.md)
for the default change and the [acoustic live study](fast-acoustic-live-study.md)
for earlier measurements and their limits. Select `--qam 64 --stereo` explicitly
to reproduce the earlier preset; matching QAM is required at both peers.
The GUI channel selector offers **Audio cable**, **IC-7100 SSB ·
2.4 kHz**, **IC-7100 FM · voice band**, **Speakers / microphone**, and
**Speakers / mic · short**. The separate [short acoustic profile](fast-acoustic-short.md)
uses smaller fixed coding blocks. Its single-carrier and OFDM profiles transmit
at least three seconds of active keystream training before data. Total airtime also
includes coding, source cycles, a terminal and the configured drain. Use the actual-source airtime
estimate because profile geometry and source cycles affect duration. Earlier
fade-capped,
two-cycle estimates are preserved as historical results in the
[short-profile guide](fast-acoustic-short.md).

The radio profile rates, coding settings and historical marker measurements
below describe earlier capacity revisions. Current radio operation follows
the same active-training bounds as other clean profiles and the one current
capacity format; these earlier profile details do not define a second format
or qualify present reception. The [radio study](fast-radio-capacity.md)
retains the original settings and measurement limits.

### Current fixed SSB dispatch

Each fixed SSB waveform dispatches directly to its configured receiver.
Shared preflight rejects unsupported requests before reading source data.
Acquisition uses addressed preamble observations. After acquisition,
tracking works forward at the configured timing positions and keeps
confirmed gaps as erasures when reception resumes.
Protected single-carrier QAM reuses the cable's cross-cycle coding to
recover missing DATA rows within each configured group. The recovery budget
starts once the preamble and waveform nonce have established the DATA schedule.
[SSB Expected profiles](fast-snr-presets.md#ic-7100-ssb) ·
[Cross-cycle erasure protection](fast-capacity-codec.md#audio-cable-cross-cycle-erasure-protection).

### Historical receiver routing (superseded)

The routing claims in this subsection record earlier implementations only.
The current fixed-waveform dispatch governs receiver selection, search and
recovery.

Every capacity single-carrier profile transmits the same length of public
training and sixteen-symbol pilot words, while baud, constellation, coding,
marker geometry and pilot spacing remain matching local settings. The canonical
receiver facade can use the **resilient-ssb** model directly for the exact
48 kHz standard geometry above and the explicit 48 kHz,
4,096-QAM, 64,800-bit LDPC 8/9, depth-1 variant with the same carrier, baud,
rolloff and marker/pilot cadence.

Other representable capacity single-carrier profiles admit competing local
delay/Doppler-model and coherent startup fits when they use **48 kHz audio,
800–2,500 symbols/s, QPSK or 16-QAM, rolloff at least 0.10, and at most 64 data
symbols between pilot words**, with room for the translated band and acquisition
offset allowance. Startup reports **single-carrier-acquisition**; acquisition
evidence selects one continuing receiver. The model reports **resilient-ssb**
for SSB or **delay-doppler-sc** otherwise. The coherent path retains independent
public-marker or fresh-pilot evidence before continuing alone.

Wideband, extremely slow, high-order and other settings outside that bounded
model domain use the trained, pilot-supervised coherent receiver, reported as
**standard-ssb** or **standard-fast**. OFDM retains its separate receiver.
Receiver selection does not negotiate, alter the transmitted waveform, or
require a return channel. Shared training is not a claim that every profile
supports the manual HF propagation conditions; neither this dispatch policy
nor the explicit high-order variant qualifies all manual settings.

For the wide **wire** profile, bounded receiver-local recovery can run after
ordinary acquisition fails. A 64-symbol public short carrier-frequency-offset
(CFO) unwrap resolves the long-fit ±5.6 Hz ambiguity. A candidate fits 21
feedforward and 24 feedback taps from the public preamble, then continues only
when independent 128-marker sign prediction and measured feedforward
presence/quiet checks pass. Feedback energy cannot prove its own signal presence.
This is a local receiver choice, with no waveform or profile adaptation and no
transmitter negotiation.

An actual-button physical cable run at **Auto 25 dB** used the wire profile's
256-QAM, LDPC 7/9, depth 4, 17,647.0588 baud, and nominal 300–18,300 Hz band.
With HF Best (0.5 ms / 0.1 Hz), crystal baseband and IC-7100 shift at 30 MHz, it
received exact public `fox` at 100% selected TX volume in about 10.58 seconds
overall. The result used the receiver-only fallback above; it did not alter the
waveform or supply channel truth to the receiver. The streaming path passed chunk-boundary
and single-erasure regressions, and rejected twelve preamble-only
repetitions. These checks bound self-acquisition and guard behavior for this
case, not communication reliability.

The corresponding **Auto 36 dB**, 4096-QAM HF Best case still failed all four
bootstrap LDPC frames after lock. A bounded diagnostic localized this failure to
error propagation through feedback decisions; correct-symbol feedback recovered
the frame only as a diagnostic control, not as a usable receiver method. Keep
this higher-order case unqualified. A dense SSB inverse at wire's 0.02 rolloff
needs about ±320 symbols of support, exceeding the 384-row bound, and was
rejected. See [current Fast validation](validation.md#fast-live-channel-and-cable-receiver-follow-up--12-november-2026)
for the evidence and its limits.

**Expected** supplies the automatic SNR assumption in the channel's reference
bandwidth. **Tested** uses the channel's established reference.
**Baseline Generous** adds the built-in margins, and the other Generous
choices use the same calculation with more conservative inputs. The resolver
applies a Gaussian capacity screen and the applicable sync or FSK service
floor. Both ends need matching settings. Every supported profile uses
addressed training and recurring timing references.
[Noise model, synchronization limits and test scope](fast-snr-presets.md).

Developer edits to rate, constellation, LDPC or depth select a manual waveform.
With **Tested** selected, its SNR remains an admission bound. Choose **Manual**
in **Expected** to clear that numeric assumption. The rate menu shows actual
symbols/s.
For OFDM, it shows the rate **per tone** and the block duration. Rate **Auto** with a
manual constellation restores timing for that constellation and coding.
Switching channel profiles or reselecting **Tested** restores that channel's
automatic waveform. The app remembers audio and receiver declarations for each
channel.
Controls are frozen during active transfers.

Capacity mode offers square Gray-labelled QAM orders from 4 through 4,194,304
in powers of four, with LDPC rates 1/2, 2/3, 3/4, 7/9, 8/9 and 9/10. This includes
4096-QAM and 16384-QAM for links needing more margin. The GUI offers depths
1, 4, 8 and 16; the CLI accepts every depth from 1 through 16. A depth is the
number of LDPC frames in one locally fixed cycle. Marker spacing and pilot
spacing are additional matching CLI settings. There is no over-air negotiation,
automatic transmitted-format fallback, or adaptive bit loading.

The Audio cable profile also has equiprobable single-carrier APSK waveforms.
The configured Expected choice sets the density and LDPC rate with the same
addressed outer keystream as dense QAM. Both peers select the matching waveform.
See [Audio cable configuration](fast-snr-presets.md#audio-cable).

### Retired Classic settings

Former Classic APSK presets and measurements are historical. They do not
represent current profile defaults or accepted operation.

Dense QAM requires low residual distortion, accurate timing and a linear audio
path. Decode performance also depends on the signal's error during reception.
The [physical SNR study](cable-snr-live-study.md) measured about 79 dB on one
input and 81.5 dB with both inputs averaged, under its stated tone conditions.
Subsequent Left mono OFDM and single-carrier modem captures measured 62.2–62.3 dB
relative to pre-playback noise over 300 Hz to 18.3 kHz. These measurements compare
quiet and active PCM powers. Receiver EVM observes decision-directed error.
[Cable transfer validation](validation.md#fast-audio-cable-62-db-reference).

Avoid software and ADC clipping. The tested cable used zero microphone boost;
actual gain settings depend on the connected hardware. Output defaults to left
mono for every profile. `--mono` selects left-only output, `--right-mono` selects
right-only output, and `--stereo` selects both. Routing and playback
level are local choices and need not match between peers.

The CLI accepts 44.1–192 kHz sample rates. General audio negotiation and the
bounded native resampler can bridge device and modem processing rates. Public
FSK v2 binds immutable nominal `wireFs` into peer identity and requires at
least 44.1 kHz native hardware on both transmit and receive. FSK native capture
preserves the device's actual rate as `actualFs`; it is not converted to
`wireFs` by rewriting the capture format. Conversion/filter effects are
accounted for separately in the input geometry. FSK WAV transmit input must
declare the exact configured `wireFs` and rejects mismatch. This FSK rule does
not change QAM WAV behavior. The nominal 18.3 kHz upper edge fits
the converter's 18.522 kHz conservative passband for 44.1/48 kHz conversion,
but the very dense
cable default is not qualified across arbitrary independent clocks or sound
cards. Device passband validation does not replace measurement.

The radio presets reserve 300 Hz at each edge of a nominal 3 kHz audio path.
Their 2.4 kHz shaped width leaves room below the 2.8 kHz HF data bandwidth
guideline requested for this design. The FCC order applies to specified HF
bands; it is not a blanket VHF bandwidth rule.
[FCC 23-93](https://docs.fcc.gov/public/attachments/FCC-23-93A1.pdf).
The IC-7100's filters, transmit bandwidth, FM data path and selected input affect
the actual response. These presets do not configure the radio or certify its
emitted spectrum. Consult the [Icom full manual](https://www.icomjapan.com/support/manual/2288/).
Part 97 generally prohibits encryption intended to obscure meaning, subject to
its exceptions; enabling encryption is not permission for an amateur-band
transmission. [47 CFR 97.113](https://www.govinfo.gov/content/pkg/CFR-2025-title47-vol5/pdf/CFR-2025-title47-vol5-sec97-113.pdf).

## Airtime, payload rate and theoretical capacity

The GUI and `fast-info --estimate-bytes N` calculate airtime from fixed local
geometry, including bootstrap, complete source cycles, QAM label fill, markers,
pilots, the pulse tail and physical-end silence. The usual 6.25-second silence
is extended when slow symbols or OFDM blocks require longer complete
observations. Capacity source data is
packed as eight-bit bytes; there is no ninth validity bit per byte. Active TX
percentage counts generated samples and stays below 100% until playback drains.
Device queues can make audible playback lag the producer. A file changed after
inspection can invalidate its estimate.

Use `fast-info --profile wire --estimate-bytes N` for the selected build's
cable estimate. The sixteen-symbol pilot words change recurring airtime from
the earlier four-pilot format; earlier cable estimates are not current-format
throughput measurements. The 7,275.599-second public and 7,882.072-second
encrypted 50 MB estimates belong to a retired Classic preset and are retained
only as historical comparison values; they do not describe current capacity
profiles or a physical capacity limit.

Shannon-Hartley capacity is `C = B log2(1 + S/N)`. For an ideal 18 kHz Gaussian
noise channel this gives approximately 239.18 kbit/s at 40 dB and 358.77 kbit/s
at 60 dB. These examples assume the stated **in-band signal/noise power ratio**.
They are not guarantees derived from a full-scale single-tone hardware test.
`fast-info` reports these 40/60 dB examples alongside the older assumed-30 dB
example. With capacity profiles it also reports the selected expected SNR,
its original reference bandwidth, assumed selected-band SNR, and whether manual
options changed the preset. Use, for example,
`pump fast-info --profile acoustic --expected-snr -10 --estimate-bytes 100000`.
Uniform QAM, finite coding, training, tracking error, nonlinearities,
and burst disturbances all affect achievable throughput.

The [coding study](fast-coding-study.md) records the earlier design analysis.
LDPC, sparse outer RS, compact source bytes and sparse full markers are now
implemented. The [codec specification](fast-capacity-codec.md) gives exact
ratios and overhead, and the [live capacity study](fast-capacity-live-study.md)
separates measured results from projections.

Speaker/microphone capacity mode uses a separate
[OFDM waveform](fast-acoustic-ofdm.md) with receiver-only overlap, frequency-specific
noise estimates, fresh training, and bounded channel tracking.
The [acoustic study](fast-acoustic-live-study.md) records real speaker/microphone
measurements, failed and successful candidates, and the gap between conditional
channel capacity and delivered file throughput. Cable settings do not describe
the acoustic channel.

## Fixed intervals, without received lengths

Every physical interval still contains exactly **2,048 inner-coded bits**.
There are no modem packet lengths, payload counts, addresses or negotiated
profiles. Allocation and boundaries follow matching local settings. Attachment
filenames belong to the post-completion source interpretation, never modem
framing. Source completion flags never choose a modem boundary.

Single-carrier profiles transmit at least three, twenty or forty seconds of
active fresh training as selected by the operating bounds, then use a fixed
recent training suffix for bounded fitting. They use **sixteen-symbol addressed timing words**. The cable reference's
full 64-symbol frame marker precedes interval zero and every 16th interval
thereafter by default. Its length is preserved; the frequency of insertion is
reduced. Sixteen addressed pilot symbols follow every group of up to 256 data symbols.
At the default 22-bit QAM order, each interval has 94 data symbols and one
sixteen-symbol pilot group; the last mapper symbol has 20 fixed fill bits outside
the 2,048-bit codec span. An interval therefore uses 110 symbols without a
marker or 174 with one. The 2% RRC pulse has a 640-symbol finite span to reduce
filter truncation error in dense QAM.

The earlier SSB marker and compact acoustic marker geometries are historical
profile details. Current single-carrier transmitters send independently addressed
in-band training and receivers fit its bounded recent suffix. OFDM
uses independent known training blocks and its own bounded fit; see
[short acoustic transfers](fast-acoustic-short.md).

Square QAM uses independent Gray-labelled amplitude axes and unit mean symbol
energy. Demapping computes bit likelihoods from nearest alternative axis levels,
without scanning millions of constellation points. These implementation
details and historical equalizer/backend measurements do not qualify diffuse
QAM; current spread admission is governed by the operating bounds above. The
LDPC matrices described in the historical SSB results are from DVB-S2; this
application is not a DVB wire protocol.

## Capacity coding and source bytes

The cable reference cycle combines four 64,800-bit LDPC 8/9 frames. Their
information areas total 28,800 bytes. A shortened GF(65536) RS word uses **88 parity bytes
and 28,712 systematic bytes**, so parity/data is **0.30649%**. It can correct up
to 22 unknown 16-bit symbol errors. This outer code repairs sparse LDPC residuals;
it cannot recover a wholly lost LDPC frame.

Public mode has a 28,680-byte source area and a SHA-256 corruption check.
Private mode has a 28,672-byte area encrypted with the Serpent/AES cascade,
with an IV and truncated ciphertext check outside it. The complete encoded
source carries a 32-byte confidential HMAC or a bounded AMATEUR authentication
trailer when authentication is selected. Each source area contains the following fields.

- A one-byte continuation (`0`) or final (`1`) flag.
- Ordinary eight-bit source bytes.
- In the final cycle only, a mandatory `0x80` delimiter followed by zero fill.

Only the last cycle may be final. The delimiter preserves arbitrary binary
content, including trailing zeros and source bytes equal to `0x80`. A source
exactly filling a continuation cycle requires a separate empty final cycle.
Loss of a whole final cycle therefore cannot validate a shorter prefix. Flags
and padding are interpreted only after physical completion.

The LDPC code-bit permutation and balanced rotation between frames distribute
both bursts and unequal QAM bit reliability. Every depth-sized column contains
one bit from each frame, and all frames receive nearly equal exposure to every
QAM bit plane. The capacity keystream covers the entire cycle after line
coding and differential encoding. The PHY separately masks emitted labels
under its own nonce and addresses. Bootstrap credentials remain attached to
the local codec geometry. Use the current airtime estimator for the number of
physical intervals.

LDPC decoding has a bounded iteration limit, followed by RS correction and
mandatory integrity verification. Diagnostics report frame count, nonconverged
frames, iterations and changed systematic hard decisions. Changed decisions are
not confirmed corrections until integrity succeeds. Exact geometry, algorithms,
independent vectors and memory limits are in the
[capacity codec specification](fast-capacity-codec.md).

## Historical Classic format and reference regressions

Classic APSK, convolutional coding and its separate codec wire format are
retired. Their prior measurements and failure cases remain in the historical
[Fast studies](indexes/fast.md) and research files. They are not current Fast
profiles or supported CLI options.

## Integrity, physical completion and bounded storage

The capacity format uses fresh 32-byte transfer salts and a fixed bootstrap cycle,
protected by the selected FEC. A bootstrap has no length or profile fields.
AMATEUR zeros applies a public AES/Serpent stream derived from the zero-valued
roots and fresh transfer salt to the complete source. A separate capacity
AES-256-CTR stream masks the line-coded and differentially encoded bits.
The physical mapper applies the addressed mask to entire constellation labels.
The public material gives reproducible whitening.
Public SHA-256 checks detect accidental corruption. Private mode encrypts fixed
source areas with Serpent-256-CBC followed by AES-256-CBC. Each area has a fresh
16-byte outer IV, a separately derived inner IV, and a truncated SHA-256 check
over the ciphertext and its local context. A single encrypted HMAC-SHA256
authenticates the complete private source after physical completion. Missing,
reordered or mixed-transfer areas fail the bounded source checks or the final
MAC.

AMATEUR authentication uses a 32-byte HMAC-SHA256 for text of at most 128
original bytes. Larger messages and all attachments carry a 200-byte
SQIsign-I signature. The sender then considers SQIsign-V, Falcon-1024, and
ML-DSA-44 in that order. Each addition must keep the combined active waveform
within 110% of the same unsigned transfer, including preamble, coding,
padding and terminal. The silent playback drain contributes no signature
allowance. RSA-4096 is considered last,
after all four post-quantum signatures fit. A mandatory SQIsign-I signature
is sent even when its overhead exceeds that budget. Falcon reserves its
upstream maximum encoded width so the estimate and framing agree.

The authentication footer describes the original source and every included
algorithm. It is covered by the complete-source transcript and travels in the
masked, error-corrected source stream. The receiver uses its local credential to
verify every included signature after physical completion and before XZ
decompression. The verification-only `.pub` file can receive public-key
signed transfers. A MAC-only transfer requires the shared private signing
credential. Authenticated files are eligible for saving under the existing
receive rules. [Export policy](security.md#cryptography-and-format-limits).

For public distribution of signed programs, carry the original signed artifact
and verify its publisher signature separately after saving it. Fast's public
checksum is not a publisher signature. Received attachments remain inert data;
the application does not execute them.

Private capacity uses separate `DataPump/fast/capacity/v4/private/...` domains
for its CBC and bootstrap credential. The ciphertext check and complete-source
MAC retain separate `capacity/v3` domains. Every private transfer begins with
one fixed bootstrap cycle carrying its transfer salt and fresh cryptoshredding
key. Current SSB binds
profile context `datapump/fast/v7`. Other single-carrier QAM binds
`datapump/fast/v8`, including the short source-bootstrap geometry. OFDM binds
`datapump/fast/v9` with the `/ofdm/v4` subdomain. FSK binds
`datapump/fast/fsk/v7`. All append the current constellation-framing identity.
Both peers use Arbitrary line coding and need matching differential encoding
and marker geometry. Public checksum domains remain
separate. The cipher layers derive their keys from
separate Serpent and AES roots. The bootstrap credential and complete-source
MAC each XOR the HMAC-SHA256 outputs under independently derived lane keys
and use different input domains. Capacity context
also binds marker and pilot spacing. Actual device sample rate and local output
level are excluded because they do not choose peer wire geometry. The
FSK profile binds its nominal processing rate and public 44.1 kHz floor.
Public/encrypted
mode remains a matching local choice; a failed key or tag never triggers a
public fallback. The encrypted cascade requires upgraded peers on both ends;
earlier encrypted Fast suites are not automatically selected.

Integrity-checked source areas accumulate in bounded RAM without interpretation.
The native receiver ends reception immediately at a verified terminal.
Source validation then checks decoding, integrity and the selected authentication
before a complete result appears in the signal browser or becomes eligible for Save.
Missing cycles, invalid fill, integrity failures and exhausted storage leave an
incomplete result.

Noise probes use consecutive Serpent-256 counter blocks from a fresh temporary
key. The filler enters the ordinary XZ source format with the configured Fast
cipher, area checks and signature policy. The receiver sees the same source
domains and completion rules as it does for an ordinary text or file transfer.

After acquired reception loses lock, Fast continues observing its fixed
physical schedule. **45 consecutive seconds** without evidence of lockable
activity end the reception. Plausible physical activity breaks this run
regardless of whether its address can be read. A **rolling 90-second**
window makes the fallback due when more than half the observed time is
unconfirmed. A confirmed physical lock defers completion until the next
unconfirmed aperture. Brief locks still count toward the window.
A mostly locked 45-second span clears prior losses. Fast measures both
limits on actual received samples.
EOF, transport gaps, processing backlog, cancellation and quotas provide
no elapsed observation. A decoder flag, digest or size cannot select the end.

WAV and simulation can include an observation reserve after the active
terminal. It gives the matched filter access to remaining pulse support.
For a missing terminal, the source of samples controls whether enough
real observations are available. The 45- and 90-second settings are
operating policy. The [held-out confidence experiments](validation.md#fast-held-out-lock-confidence)
and [missing-terminal research](validation.md#fast-missing-terminal-fallback-qualification)
record the measurement limits of a general statistical confidence claim.

The compact 125- and 15.625-baud and dense single-carrier cable QAM receivers
also check the radial eye from forward matched-filter samples. Amplitude
fluctuates less near the symbol center than between symbols. Uniform dense
square QAM approaches a normalized fourth moment of 1.4 at the centers.
An ideal sinc mixture at the midpoint gives approximately 1.8, while
circular Gaussian noise gives 2 at every phase. The receiver selects the
lowest normalized fourth moment among four phases in one group of recent
samples, then checks the same phase in a separate group. It also requires
opposite-phase contrast and low adjacent squared-phase correlation to
distinguish a modulated signal from Gaussian noise and persistent tones.
This supplements physical-presence evidence without opening a new
acquisition search or accepting framing.
Joint second- and fourth-order timing research analyzes asymptotic estimates
on linear modulation. This bounded receiver decision and its timeout need
their own tests. [Wang, Serpedin and Ciblat, section IV](https://perso.telecom-paristech.fr/ciblat/docs_recherche/articles/ieee_tcom2.pdf#page=4) ·
[Cable presence checks](validation.md#cable-specific-noise-residual-and-bandwidth-allowances).

For the slowest cable waveform, the receiver estimates phase slope from
adjacent despread parts of the opening marker, then checks the proposed timing
against the separate preamble. A shared audio clock produces the fractional
sampling offset and carrier offset in this stationary, zero-shift geometry.
At 1,800 Hz, 100 ppm moves the carrier by 0.18 Hz. The 32-symbol lag at
15.625 symbols/s resolves offsets up to 0.244 Hz in either direction. The
receiver uses the measured offset to initialize the symbol clock and then
checks its servo against addressed pilots in the raw matched-filter
samples. The capture reserve accounts for the time needed to renew a full
eye observation. It leaves the physical lock-loss policy in control of when
the receiver ends.

For 125 Hz FSK, the receiver can lower its activity thresholds after lock loss
using batches of 64 disjoint observed 32 ms windows; it never raises them from
the tail. This lets a quieter tail reduce a reference contaminated before or
during the opening. The finite-window adjustment accounts for the bins and
updates over a 90-second horizon under stationary complex-Gaussian FFT-noise
assumptions. The tone-hold test uses tone contrast and transitions without
requiring a signal to exceed the initial noise mean. These are operating
assumptions and tested controls, not a universal 95% absence guarantee for
arbitrary colored, nonstationary or structured interference. The physical-lock
controls cover the same 125 Hz FSK geometry with a different key. One
stationary white-noise control also places a single FSK pair on a bank's tone
pair. They do not qualify other constellations or tone placements; such a signal
may remain unconfirmed by the 90-second policy.

An uncorrectable source cycle leaves a hole at its fixed position; the decoder
continues FEC and integrity checks on later cycles. Locally counted cycle and
group ordinals advance through the hole, preserving whitening and independent
group verification. The GUI reports missing data while its verified-group count can continue
to increase. This does not reconstruct the missing bytes or enable saving an
incomplete file. Failed bootstrap context, invalid numeric input, quota and
internal errors still stop source decoding. See the
[continuation regression record](fast-cycle-continuation.md).

Failed marker groups retain their timed positions as erasures. Trailing absent
intervals are held as a bounded count and delivered only if a later marker
resumes the stream, avoiding fictitious source data during end silence.
A capture overrun with unknown missing time fails the transfer. Capture runs
separately from DSP/FEC with a bounded queue: eight seconds for profiles
admitted to the delay/Doppler model, including active startup training,
four seconds for acoustic OFDM, and one second for other single-carrier
profiles. Full-size wire LDPC adds half a second per locally selected frame:
three seconds at depth four, bounded at nine seconds for depth sixteen. This
absorbs the observed approximately two-second four-frame decode burst on a
damaged cable signal. The GUI and cable probe share this
queue policy. Decoding near its iteration limit requires measured scheduling
headroom; a larger queue does not establish sustained real-time capacity.
There is no automatic retransmission, arbitrary mid-file join or recovery
across unknown time gaps.

Receive source-area storage is capped at 256 MiB and compacts in place after
physical completion. Missing areas consume their full fixed logical space in
that quota, preventing corrupt streams from creating unlimited positions or
integrity attempts. A separately bounded validity map uses one byte per area.
Capacity requires the encoded XZ bytes plus one flag per cycle
and final-cycle fill.
PCM, FEC, diagnostics and shared code tables have separately bounded storage;
the source quota is not a process RSS limit. Source reads and waveform generation
use bounded chunks. Production TX first prepares its XZ source in bounded RAM
so compression cannot stall playback; post-end RX decompression uses a separate
source-output quota and 64 MiB codec memory cap. See [Fast XZ](fast-xz.md).
Text retains its separate 32,768-byte local limit.

Reception creates no temporary receive files, disk caches or autosaves. Only
explicit Save, requested CLI destinations and keyfile creation write output.
Operating-system swap, hibernation, crash dumps and graphics caches are outside
that application-level guarantee. There is no persistent replay database: a
previous complete authenticated transfer can be replayed. The local WAV reader
bounds RIFF chunks without using their lengths as modem framing; WAV output is
S16 PCM with an explicit classic-RIFF 4 GiB limit.

## CLI examples

```sh
./build/pump keygen --output keys.bin --key-names Fast
./build/pump fast-info --profile wire --estimate-bytes 50000000
./build/pump fast-info --profile acoustic --expected-snr 25 \
  --delay-ms 1 --doppler-hz 0.5 --spread-margin 2

# The wire profile selects the dense QAM/LDPC capacity default.
# Short public text uses AMATEUR zeros by default.
./build/pump fast-tx --profile wire --text 'Hello from Fast mode' --output text.wav
./build/pump fast-rx --profile wire --input text.wav --json

# Private encryption protects and authenticates file and text transfers.
./build/pump fast-tx --profile wire \
  --keyfile keys.bin --key-name Fast --input source.bin --output transfer.wav
./build/pump fast-rx --profile wire \
  --keyfile keys.bin --key-name Fast --input transfer.wav --save received.bin --json

# Decode digitized radio or tape audio without a Fast-written dpfe epoch chunk.
# N is the exact unsigned waveform epoch reported for the transmission.
./build/pump fast-rx --profile wire --keyfile keys.bin --key-name Fast \
  --input tape-recording.wav --epoch N --save received.bin

./build/pump fast-listen --profile wire --keyfile keys.bin --device default \
  --save received.bin
./build/pump fast-tx --profile wire --keyfile keys.bin --device default \
  --input source.bin

# Select another capacity constellation for a supported clean configuration.
./build/pump fast-info --profile wire --qam 4096 --code-rate 7/9
./build/pump fast-info --profile wire --qam 16384 --code-rate 8/9
```

`fast-tx` takes exactly one of `--text TEXT` and `--input FILE`. An empty text
argument is accepted. Without `--keyfile`, Fast selects public AMATEUR zeros.
`--keyfile` selects private confidentiality; `--amateur-keyfile` signs a
transmission or verifies with a locally trusted AMATEUR key. Files require one
of those credentials. `--amateur-zeros` explicitly selects the default public
zero-key stream. `--no-encryption` remains an alias for that option.
`--encrypt` requires `--keyfile`. Private and AMATEUR credentials cannot be
combined, and invalid keys never cause a public fallback.

`pump fast-keygen --output sender.key --amateur-authentication` creates the
AMATEUR signing bundle and `sender.key.pub`. Omit `--amateur-authentication`
to generate a confidential Fast keyring with its own verification companion.
The `.pub` can authenticate AMATEUR files and public-key signed messages
through `--amateur-keyfile sender.key.pub`. Short AMATEUR MAC-only messages
require the private signing bundle.

`fast-listen` handles one reception. Ctrl+C or `--seconds N` cancels without
manufacturing completion. `--qam`, `--code-rate`, `--rs`, `--interleave`, `--sample-rate`, `--quota-mb`,
`--mono` and `--stereo` select local settings. `--rs 0.3%` is fixed, and the
CLI accepts `--marker-spacing 1..16`, `--pilot-spacing 16..1024`, and LDPC rates
3/4, 7/9, 8/9 and 9/10. Current-format named keyfiles and optional pad-backed
keyfiles remain available;
older keyfile versions are rejected.
`fast-info` reports local geometry and selected protection without loading a key.
`--delay-ms`, `--doppler-hz`, and `--spread-margin` set the declared spread on
both transmit and receive commands. Use the same profile, spread and Expected
SNR on both ends to select the same geometry. `fast-info --json` includes the
declaration and resolved geometry.
Completed receive output contains metadata only; JSON distinguishes
`encrypted`, `authenticated`, and `checksum_groups`. The former `text_preview`
and `preview_truncated` fields and preview API have been removed. Live transmit
progress goes to stderr; JSON includes `estimated_seconds` and `transmit_fraction`.
Receive exit code 2
means incomplete; unsuccessful saves report an error. No radio PTT/CAT control
is implemented.

## SNR regression evidence

Former Classic APSK/convolutional sweeps are historical component evidence.
They do not qualify the current capacity format, current synchronization
screens or complete-message reception.

## Code and compatibility boundary

Fast codec, DSP, session, WAV and CLI code live in `include/datapump/fast` and
`src/fast`; the shared Fast GUI controller and screen live in `src/gui/fast`.
`datapump_fast` reuses only generic crypto/keyfile, Reed–Solomon and audio
services. A build and CTest dependency guard rejects imports of regular modem,
pattern, tuning, simulation or recovery code and regular dependencies on Fast.

The regular runtime change is explicit idle audio suspension/resumption for
exclusive hardware ownership. Regular pending symbols are never completed or
cancelled to start Fast. The shared GUI owns the mode switch and independently
polls both controllers, routes native service replies to their original owner
and rejects stale hidden-mode callbacks. Both native adapters use the shared
screen contract. The [regular development contract](development.md) remains
mandatory and is tested alongside the new Fast suites.

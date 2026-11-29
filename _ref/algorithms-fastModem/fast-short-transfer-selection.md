# Short Fast transfer selection: retained FEC evidence

**Native software finding, 29 November 2026.** These are bounded deterministic
waveform checks, not physical-room qualification or packet error probabilities.
The receiver and coding are the production C++ implementation. The experiment
started from revision `5b18e000a359911e5a40a777cd8ffccdb35be145` with the current
short-message selection changes; its declared SNR is in the original 17,500 Hz
acoustic reference band.

Removing the earlier bulk-throughput preference while enforcing a ten-second
automatic airtime floor initially selected this 3 dB short-acoustic candidate:

| Setting | Value |
| --- | --- |
| Waveform | Acoustic OFDM, 48,000 samples/s |
| FFT / prefix | 8,192 / 512 samples |
| Occupied bandwidth | 8,765.625 Hz |
| Modulation / coding | QPSK, 1,296-bit QC-LDPC rate 3/4, depth 11 |
| Fixed physical coding cycle | Seven 2,048-bit intervals |
| Startup | Seven public OFDM blocks, including independent final verification |
| Assumed selected-band SNR | 6.00255 dB |
| Short text estimate | 10.1619 seconds, including scored-absence tail |

The native `test_fast_acoustic_short public_attachment` case sends a fixed
incompressible 2,560-byte attachment with a 5 ms, amplitude-0.30 echo, zero clock
offset and reference-band AWGN seed 7103. It acquired and reached physical
completion but failed one LDPC frame and outer RS. The source remained withheld.
It emitted 28 fixed intervals over 12.7005 seconds; the receiver observed 2,217
incorrect hard signs before correction, with no neutral soft bits. The reported
status was `Uncorrectable capacity Reed-Solomon cycle`. This is an actual
complete-source failure, rather than the separate obsolete 12-second bulk
airtime assertion that had initially prevented the case from running.

Six other cases in that seven-case group passed, including the keyed attachment
under its own fixed noise realization and +100 ppm clock offset. They do not
erase the public-case failure or establish population reliability. The fixture
source seed is `0x61327368`; its filename, XZ envelope, whitening and integrity
context are supplied by the maintained test implementation.

The previously exercised 16,200-bit DVB-LDPC rate-3/4, depth-one OFDM family fits
the same small-message goal at about 10.3432 seconds. Choosing that established
family when it satisfies the ten-second floor and 10.5-second small-message
target avoids changing FEC family for the marginal startup saving. The default
−6 dB single-carrier case remains a different geometry: the revised first-source
1,944-bit format is needed there to avoid a separate empty bootstrap cycle.

After restoring that established-family preference, the same public attachment
fixture passed with exact source bytes and physical completion: 24 intervals,
11.7939 seconds, 2,043 incorrect pre-correction hard signs, 1,475 reported
changed bits and zero failed LDPC frames. This comparison changes the selected
coding family/depth and its block schedule, so it does not isolate a particular
LDPC matrix or likelihood calculation as the cause. It establishes an available
complete-profile solution to the observed failure within the latency policy.

The selected 1,296-bit/depth-eleven OFDM candidate was removed from automatic
selection where the established family meets the latency target. Its failure
does not show that all short QC-LDPC OFDM is unsuitable. Reconsider that option
when a concrete latency/bandwidth need exists and stronger coding, noise
likelihoods or an independently qualified selection rule resolves this fixed
case and representative holdouts. A few easier or different-seed passes alone
are insufficient evidence for restoring this candidate.

Provenance: [native short-acoustic fixture](../../tests/test_fast_acoustic_short.cpp),
[canonical preset selector](../../src/fast/preset.cpp), and the retained
[coding and margin guide](../../docs/fast-acoustic-margin-targets.md).

## Current selected-profile checks

After the established-family correction, `test_fast_acoustic_short` passed all
seven 3 dB cases, including public/keyed text and attachments, EOF/truncated
training and noise-only rejection. Its tiny text estimate was 10.3432 seconds;
the 2,560-byte cases completed in 11.7939 seconds. These fixtures cover their
declared reference-band AWGN, 5 ms amplitude-0.30 echo and selected ±100 ppm
clock cases; they do not establish a success probability.

`test_fast_acoustic_short_weak` passed all twelve −6 dB cases using the current
clean short preset. This is QPSK, 1,944-bit QC-LDPC rate 2/3 at depth one,
approximately 920.146 baud, a 2,048-symbol startup and sixteen pilots per 32
data symbols. The actual text `fox` compressed to 56 bytes and completed in
one physical interval, in both public and keyed cases, at 10.4222 seconds
including the physical-absence tail. Those two cases include the amplitude-0.30
5 ms echo and +100/−100 ppm clock offsets respectively, with reference-band
AWGN seeds 7608 and 7609. They recovered exact source bytes with zero failed
LDPC frames. The separate raw-codec test covers the conservative full 60-byte
encoded allocation, including keyed first-cycle feedback and completion gates.
The 60-byte keyed estimate is also 10.4222 seconds: both 56- and 60-byte encoded
sources fit one fixed cycle. That is an airtime/format statement, not evidence
that every source-dependent FEC codeword or channel will decode. Reserving the
32-byte v5 header in every cycle reduces the rate-2/3 keyed plaintext width
from 96 to 64 bytes and can increase larger-file airtime.

The twelve-case group also retains its original UTF-8 text, public/keyed
attachments, longer text/attachment, incomplete-input, independently corrupted
marker and noise-only controls. Signal-acquisition peak DSP workspace in the
reported cases ranged from 30,962,608 to 32,176,432 bytes, within the canonical
64 MiB modeled-acquisition ceiling. The 20-second noise-only control retained
its stronger 8 MiB ceiling and measured 3,435,144 bytes. The old 8 MiB bound on
signal cases had covered the removed coherent-only callback route; its initial
failure after canonical dispatch exposed that coverage mismatch. Receiver
workspace is distinct from the source decoder's explicit receive quota.

These receipts preceded the later recurring-marker quiet changes. A subsequent
canonical strong-prefix/weak-continuation/resumption regression exposed
premature completion in the acquired 1,000-baud acoustic echo route. Its failure
is preserved in the [quiet investigation](fast-marker-null-screen.md), and
complete-receiver quiet/CPU qualification remains pending. The older bounded
passes do not resolve that regression.

These are sampled-channel functional and bounded-workspace checks. They do not
qualify physical speakers/microphones, Gaussian HF fading, full real-time
capacity or the complete automatic menu.

## Distinguishing missing absence evidence from a short tail

The broader menu check subsequently exposed a different −3 dB case. Its clean
short profile uses 1,000-baud QPSK, 1,944-bit rate-2/3 QC-LDPC at depth one and
sixteen pilots per 32 data symbols. With the same amplitude-0.30, 5 ms echo and
+100 ppm clock fixture, both public text and a keyed attachment decoded all
frames but lacked physical completion after the configured 6.25-second tail.
The public text used two intervals and an 11.817-second estimate; the keyed
2,560-byte attachment used 43 intervals and an 82.665-second estimate.

A bounded native diagnostic reused the maintained public-text fixture, source
preparation and channel/noise helpers at seed 7101, with the same production
receiver. It supplied the normal real white-noise tail, then four additional
seconds of independently generated samples from the continuing noise stream.
The result was:

| Observed tail | Backend | Longest scored quiet | Absent units | No-detection units | Unscored units |
| --- | --- | ---: | ---: | ---: | ---: |
| 6.25 s | `delay-doppler-sc` | 0 s | 0 | 12 | 0 |
| 10.25 s | `delay-doppler-sc` | 0 s | 0 | 20 | 0 |

The low-power ceiling was unset at both points. Physical completion remained
false and the decoder correctly withheld the source. This observation rules
out a mere six-second-unit rounding or propagation-tail shortage for this
fixture: adding more real observations still produced no absence certificate.
It does not establish the behavior of every acoustic channel. The operating
repair must supply independent absence evidence to this general modeled
single-carrier branch; extending the default transmit tail does not resolve
the observed mechanism and would damage the ten-second convenience goal.

The diagnostic linked the completed pre-extended-marker native library with
SHA-256 `8fa2938ea898cfb58ef97ef45bee0da9bce2fad175299d15012a33088720c092`.
The corresponding stock acoustic test executable had SHA-256
`71aac8ff45aa9f72a2c9c1a57a8d9f04764e48c809a7d22cfa4e86e726c263b1`.
Only the unchanged `SsbQuietProgress` fields were inspected; receiver-model
progress had a newer header layout and was excluded. The temporary wrapper
and executable were removed after resolving the tail-quantization question;
the maintained `--snr=-3 public_text` and `keyed_attachment` cases retain the
normal-tail regression checks.
Those quiet-progress fields matched the linked library at diagnostic time.
The subsequent joint-marker implementation adds quiet-progress counters, so
current headers must not be used to inspect this older library's layout.

### Native joint-marker continuation diagnostic (2026-11-29)

After the recurring-marker certificate was added, the exact maintained
`public_text --snr=-3` acoustic fixture was repeated through the canonical
`Receiver`, with current-layout private diagnostic counters. This is the
previously failing 1000-baud QPSK/1944, pilots32, 0.3/5ms echo, +100ppm,
seed7101 case; no geometry, signal, noise or 6.25-second tail was changed.
All two payload intervals still decoded with zero failed frames, while physical
completion remained false and protected source stayed withheld.

The actual selected model was local FIR; eligible/tested were true, taps11,
first delay0, declared delay0, observed span238.724 input ticks, and the support
exceeded-declaration flag was false. Joint marker tests/nulls/unobservable were
3/3/0, last T0.0937779, retained fraction0.220602. Quiet diagnostics were
longest0.192s, absent3, no_detection12, unscored0, with no low-power ceiling.
This falsifies acquisition-frequency/support eligibility as the cause in this
particular acoustic fixture: the marker route is active and accepts noise, but
its subsequent units do not yet extend the quiet run to six seconds. It does
not generalize to the separately failing SSB configuration.

Native archive SHA-256
`96f04cd544bab377699afb4eaa63bae1a6bc3c419ebada77a84901a5981575c9`;
temporary wrapper executable
`f2de1794609b397d2f42e76ab389c223132da39d10e16984a4ca53f15cb84ce4`.
The wrapper included the maintained test fixture rather than copying modem
DSP. Its diagnostic role is complete after preserving these findings; remove
the temporary wrapper and binary. No production tail extension is justified.

### Later continuation correction

The geometry-normalized marker criterion subsequently passed the fixed
seed-431 canonical continuation controls at 920 and 1,000 baud, including the
echo case that failed the earlier raw cutoff. The receiver retained damaged
cycle positions, handled strong resumption, and completed only after actual
trailing quiet in those controls. This corrects the specific regression status
reported above; it does not retroactively qualify the earlier source/workspace
receipts or establish general quiet safety, acoustic sensitivity, or complete
real-time service. The original failure and criterion changes remain in the
[quiet investigation](fast-marker-null-screen.md).

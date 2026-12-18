# Legacy signed transport error correction

Signed chat and signed public-key exchange use a bounded printable `DPF1`
envelope around the canonical `DPL1` authentication message. The receiver
corrects the envelope and then verifies the original SQIsign signature.
Correction and CRC checks never confer authenticated status.

The native implementation reuses the shared shortened GF(256)
Reed–Solomon codec. Each word has at most 255 bytes and 48 parity bytes.
Mixed errors and erasures obey `2*errors + erasures <= 48` within each word.
The canonical hex fields are packed into bytes before coding and armored
once with a six-bit printable alphabet. This avoids protecting a second
hexadecimal expansion. Independent groups contain up to 24 coded bytes,
their position and shortened word size, and a CRC16. A missing, malformed
or conflicting group becomes byte erasures. Dots resynchronize later groups
after a character insertion or deletion. Two lost full groups fit the parity
budget. A deleted dot can consume those two groups.

The word header repeats bounded message coordinates and a CRC32 of the
compacted message. The decoder rejects inconsistent words, incomplete
messages and checksum failures. Limits are fixed at 8,500 compacted bytes,
43 words, 1,024 received groups and 32,768 wire characters. Received values
never expand DSP geometry or select physical message completion. The line
begins `DPF1.` and has no embedded newline or separate final marker. It
must arrive through the bounded text framing. The signed audio session sends
three leading and three trailing line feeds. The receiver tries correction at
the first delimiter and retains up to two isolated CR or LF errors for retries.
Consecutive delimiters resynchronize the parser. An audio gap, loss of the
literal prefix or all closing delimiters, or consecutive interior line breaks
can still prevent delivery. The waveform measurements below exclude the
session's framing line feeds.
The initial literal prefix and the outer line delimiter are outside the
Reed–Solomon code. Losing either can prevent frame delivery even when the
remaining byte damage would fit the parity budget.

The 48-byte parity choice trades some airtime for two recoverable lost
24-byte groups. With 32 parity bytes, only one such group would fit. Larger
groups reduce armor overhead while making a single corrupted group consume
more parity. A 64-byte parity word with 32-byte groups carries less useful
data per word. These are finite framing tradeoffs, with the final choice
checked against actual waveform airtime below.

The existing [coding and interleaving review](../_ref/algorithms-matrixModem/Fable-5.2/reviews/review-coding-interleaving.md)
warns that fade duration alone does not establish independent diversity and
that repetitions need a channel-specific cost comparison. Those Matrix
calculations concern a different waveform and do not establish Legacy gains.
[FLDigi's mode guidance](https://www.w1hkj.org/modes/psk.htm) describes limited
burst performance for non-interleaved QPSK FEC and the speed cost of PSKR.
This motivates testing actual character losses instead of assuming that
adding parity always improves a link.

[Haeupler, Shahrasbi and Vitercik](https://arxiv.org/abs/1707.04233) establish
general methods for converting synchronization errors into ordinary symbol
corruptions. The small position-labelled groups here use a simpler bounded
construction and carry no claim to those asymptotic guarantees. Recent
[Con, Guo, Li and Zhang, ICALP 2025](https://drops.dagstuhl.de/storage/00lipics/lipics-vol334-icalp2025/html/LIPIcs.ICALP.2025.60/LIPIcs.ICALP.2025.60.html)
show stronger insertion/deletion possibilities for particular random
Reed–Solomon constructions. Their existence and alphabet results do not make
the deployed GF(256) error/erasure decoder correct arbitrary insertions.
The [Reed–Solomon tutorial hosted by CMU](https://www.cs.cmu.edu/~guyb/realworld/reedsolomon/reed_solomon_codes.html)
also notes possible miscorrection beyond the code's capacity. The final
SQIsign check remains mandatory after every recovery.

## Bounded comparison declared before measurement

The first comparison uses the production native BPSK125 and Olivia-4/2k
transmitter and receiver at a 1500 Hz carrier and normal squelch. It compares
one real SQIsign chat envelope with the identical envelope through DPF1.
The message is `CQ N0CALL signed radio check`. No receiver parameter is
selected from the transmitted content. Both cases use the same 137-sample
capture offset, three seconds of tail audio, and paired noise seeds 173 and
409. The covered noise levels are +20, 0 and −5 dB in the existing
400–3400 Hz regression noise convention. The budget is 24 waveform trials.
Stop after that fixed matrix, recording exact canonical recovery, signature
verification, emitted airtime and CPU elapsed time. There is no probability,
sensitivity or transmit-power pass threshold from this small sample.

A separate deterministic character test covers two failed groups, inserted
and deleted characters and dots, duplicates, reordered groups, and rejection
when three full groups are lost in one word. These tests exercise framing
correction directly. They do not establish the probability of such events
on a radio channel.

Temporary measurement binaries and receipts are under `/tmp` for this
implementation decision. Remove them after integration and retain this
concise result record. No captures, private keys or seeds are retained.

The initial 24 trials completed before extending the experiment. They showed
a conditional recovery gain for BPSK125 at 0 dB, and a 13–17 percent airtime
increase against hexadecimal DPL1. That comparison combines the effect of
binary packing with the cost of coding. To separate them, a second fixed
matrix includes an uncoded, measurement-only `DPU1` control with identical
binary packing and six-bit armoring. It uses the same public signed fixture
for all transport variants. Repeat the same two modes, three SNR levels and
two seeds for 36 trials, then repeat those 36 with a private 32-parity
experimental source variant. The experimental variant is not an operating
protocol. Stop after these 72 additional trials and retain both gains and
failures. This explicitly tests whether framing and parity preserve enough
reliability to justify their latency relative to compact uncoded bytes.

## Measured results on 18 December 2026

The 24-trial first matrix took 3.28 seconds of process wall time. Against
hexadecimal DPL1, DPF1 added 13.2 percent BPSK125 airtime and 17.2 percent
Olivia airtime. At 0 dB BPSK125, hexadecimal DPL1 verified in 0/2 trials and
DPF1 in 1/2. Both verified 2/2 at +20 dB and 0/2 at −5 dB. Olivia verified
2/2 at +20 and 0 dB and 0/2 at −5 dB for both transports.

The following second matrix uses one identical public signed fixture across
all three transports and the private 32-parity comparison. The fixture's
SHA256 is `b1a19298fda8ea87797ce8271d922d5e2bf6491067c0766356ccbcfd47876588`.
`DPU1` is a measurement control. It has no deployed receive handler.

| Native mode and transport | Characters | Emitted seconds | Verified at +20 / 0 / −5 dB |
| --- | ---: | ---: | --- |
| BPSK125, hexadecimal DPL1 | 562 | 45.176 | 2/2, 0/2, 0/2 |
| BPSK125, compact uncoded control | 377 | 29.792 | 2/2, 1/2, 0/2 |
| BPSK125, experimental 32 parity | 613 | 46.448 | 2/2, 1/2, 0/2 |
| BPSK125, selected 48 parity | 664 | 50.616 | 2/2, 2/2, 0/2 |
| Olivia-4/2k, hexadecimal DPL1 | 562 | 38.018 | 2/2, 2/2, 0/2 |
| Olivia-4/2k, compact uncoded control | 377 | 26.242 | 2/2, 2/2, 0/2 |
| Olivia-4/2k, experimental 32 parity | 613 | 41.346 | 2/2, 2/2, 0/2 |
| Olivia-4/2k, selected 48 parity | 664 | 44.546 | 2/2, 2/2, 0/2 |

The 48-parity result supports retaining the extra correction for signed
traffic. It recovered both selected 0 dB BPSK125 samples, while compact
uncoded bytes and the 32-parity variant recovered one. It adds 12.0 percent
BPSK airtime over hexadecimal DPL1 and 69.9 percent over compact uncoded
bytes. Olivia adds 17.2 and 69.8 percent respectively. Thus binary packing
reduces the price of FEC, while FEC itself has a substantial latency cost.
These two-seed observations establish neither a general coding gain nor a
transmit-power reduction. Olivia already performs intrinsic coding and
showed no additional Gaussian-noise recovery in this small matrix. Retain
that negative finding. Longer signed texts and burst/fading paths can have
different outcomes and remain unqualified.

All decoding used the production C++ PSK and Olivia implementations and the
actual SQIsign primitive. Each successful result matched every canonical
byte and verified the original signature. Generation seeds were erased
before the waveform matrix. The host was an AMD Ryzen 5 PRO 5650U with
12 visible logical CPUs. GCC 14.2.0 used `-std=c++20 -O2`, with no GPU.
The second matrices took 11.46 and 14.05 seconds under concurrent builds.
Those wall times are execution receipts and provide no isolated throughput
or real-time capacity qualification.

Reproduce the bounded comparison using the `test_legacy_fec --measure`
entry point. An optional path records or reuses a public fixture so variants
use the identical signature. The ordinary test covers maximum-sized text,
public-key envelopes, two group erasures, character and delimiter insertion
or deletion, group duplication/reordering, stale data correction and
uncorrectable rejection. It also recovers a real signed key announcement,
preserves explicit trust approval and verifies corrected signed text through
the actual Keyring. The optimized build and a separate AddressSanitizer plus
UndefinedBehaviorSanitizer build passed. The host cannot run LeakSanitizer
under its ptrace environment, so leak detection is explicitly unavailable.

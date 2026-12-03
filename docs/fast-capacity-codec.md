# Fast capacity codec and wire-profile revisions

## Current source protection and marker rules

**Arbitrary** is Fast Modem's line code. **Auto** selects the same code, and
**None** is disabled. The line code operates on FEC output after interleaving
and fixed interval padding. The capacity and physical masks follow line coding
and differential encoding. Every complete DATA block starts with a label, its
exact duplicate, and a reflected label. This bounds unchanged-symbol runs and
reserves a repeat within the DATA calendar before masking. The mapper uses
blocks of at most 16 labels for ordinary QAM and OFDM, or at most 48 for FSK and
the short bootstrap with frequent pilots. It resolves the constraint in the
configured label alphabet. Differential encoding uses adjacent pairs with
bounded state, adapting all label bits for FSK and only the two Gray sign bits
for QAM. A common bit inversion in both unmasked observations cancels in the
relative decision. For 2-FSK, a swap of the two tones complements both labels
in the pair. The receive metrics remain soft at this stage.
[JPL on phase ambiguity and differential encoding in coherent PSK](https://descanso.jpl.nasa.gov/monograph/series3/chapter2.pdf#page=6).

Fast keeps differential encoding enabled as a safeguard for unambiguous
constellation lock during acquisition and reacquisition. Addressed training
and marker checks establish timing and verify the absolute constellation
orientation.

Earlier Fast revisions supported three additional codes before the same
final-symbol constraint. The 8b/10b encoder started each interval at negative
disparity. EFM used the ECMA-130 byte mapping and merging bits. EFMPlus used
only the ECMA-267 main state table and a fixed lookahead word per interval.
Each implementation used Fast framing. Tone-run bounds after FSK grouping
require verification in the tone alphabet. Reproduce captures made with the
retired codes using their matching historical revision.
[Widmer and Franaszek, 8b/10b](https://research.ibm.com/publications/transmission-code-for-high-speed-fibre-optic-data-networks),
[ECMA-130 EFM](https://ecma-international.org/publications-and-standards/standards/ecma-130/),
[ECMA-267 EFMPlus](https://www.ecma-international.org/wp-content/uploads/ECMA-267_3rd_edition_april_2001.pdf).

The public **AMATEUR zeros** stream is reversible randomization with public
material. It adds no secrecy. AMATEUR authentication appends one 64-byte
Ed25519 signature over a domain-separated digest of the complete original
encoded source and its fixed local context. Private Fast appends a 32-byte
complete-source HMAC-SHA256 within its encrypted stream. Verification occurs after scored
physical completion and before decompression or attachment processing. A
trusted receiver key is selected locally. The default policy limits public
clipboard output to 128 original bytes and requires authentication for saving.
The native audio Shellcode exception is defined in the
[security boundaries](security.md#cryptography-and-format-limits).

The cable/acoustic-default capacity format replaces Fast v1's convolutional code, frequent
integrity groups, and nine-bit source cells. It uses compact bytes, one protected
source flag per fixed coding cycle, shortened GF(65536) Reed–Solomon, and standard
64,800-bit DVB-S2/S2X LDPC frames. Classic Fast transport and codec
implementations are retired. Existing captures remain historical evidence and
require their matching historical revision for reproduction. This document specifies coding geometry;
actual modem throughput and physical-link reliability require separate tests.
Current public area checks use the `capacity/v2` domain. The private CBC and
bootstrap credential use separate `capacity/v4` domains. The private ciphertext
area check and complete-source MAC retain their separate `capacity/v3` domains.
Each peer must use
the same fixed profile and marker settings. Historical profile contexts are
kept here to identify prior captures and do not provide compatibility
fallbacks.

Production text and file APIs place an [XZ stream](fast-xz.md) in these
source slots and decode it only after physical completion. The public formats
in the current 1,944-bit short single-carrier family use the first-source
revision below. Private mode uses the separate opening. Historical vectors
document their original source context only.

All dimensions come from matching local settings. No transmitted length, source
flag, checksum, or decoded content changes physical framing, allocation, or
completion. The only completion event remains six seconds of scored physical
absence. EOF and cancellation do not complete a file.

SSB capacity uses profile context `datapump/fast/v7`, binding its selected
64- or 256-symbol marker at every physical interval and its sixteen-symbol
fine pilot words. Its marker cadence is explicitly one;
incompatible manual cadences are rejected. The acquisition fit retains its
independent first-64-symbol verification aperture, while the remaining
addressed marker supports continuing channel refresh and separately held-out
observations. This changes the SSB wire format and requires matching peer
settings. It adds no received header or format negotiation. Other profiles use
their selected frame marker settings.

## 64,800-bit cycle geometry

The capacity `interleave_depth` is the number of LDPC frames per coding cycle,
from 1 through 16; the cable default is four. In this bulk family every LDPC frame has 64,800 coded
bits. Supported information widths are 32,400 bits (1/2), 43,200 (2/3), 48,600 (3/4), 50,400
(7/9), 57,600 (8/9), and 58,320 (9/10). The 7/9 matrix is DVB-S2X; the other
five are DVB-S2. The same fixed-cycle codec is usable by cable or explicitly
selected acoustic capacity modulation; the local channel is integrity-bound.

A cycle concatenates the information areas of all its LDPC frames. Its outer RS
word uses the largest even byte count that fits. An odd number of 3/4 frames
therefore has one additional fixed zero alignment byte, protected by LDPC and
checked after decoding. The other supported rates need no such byte.

Two consecutive bytes are one big-endian GF(65536) symbol. The primitive
polynomial is `x^16 + x^12 + x^3 + x + 1` (`0x1100b`), and the generator roots
start at alpha^0. Let `N` be the available RS symbols. The parity count is
`P = 2 ceil(3N / 2006)`, the smallest even count with parity/data at least 0.3%.
Rounding is necessary because each parity symbol is two bytes. The source area
is the systematic prefix of this shortened RS word.

For four LDPC frames:

| LDPC rate | LDPC information bytes | RS parity bytes | RS data bytes | Parity/data | Public source slots | Encrypted source slots |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1/2 | 16,200 | 52 | 16,148 | 0.3220% | 16,115 | 16,111 |
| 2/3 | 21,600 | 68 | 21,532 | 0.3158% | 21,499 | 21,487 |
| 3/4 | 24,300 | 76 | 24,224 | 0.3137% | 24,191 | 24,191 |
| 7/9 | 25,200 | 76 | 25,124 | 0.3025% | 25,091 | 25,087 |
| 8/9 | 28,800 | 88 | 28,712 | 0.3065% | 28,679 | 28,671 |
| 9/10 | 29,160 | 88 | 29,072 | 0.3027% | 29,039 | 29,039 |

“Source slots” exclude the one-byte flag. A final cycle uses one additional
source slot for its mandatory padding delimiter. Private mode emits one
standalone bootstrap cycle, then
`floor((source_bytes + 32) / source_slots) + 1` source cycles. Public-zero
mode emits a standalone bootstrap then
`floor(source_bytes / source_slots) + 1` source cycles. AMATEUR authentication
adds its 64-byte signature to the source-cycle count. An empty source still
gets an empty final source cycle, and a full source-slot boundary needs one
additional empty final source cycle. This makes loss of the final cycle
detectable. Public first-source short profiles carry source in their first
cycle and omit the separate public bootstrap.

Four frames produce 259,200 coded bits. The default cable 22-bit alphabet and
line code admit 1,782 logical bits per 2,048-bit modem interval. They require
146 intervals with 972 fixed logical padding bits per cycle. These padding
bits pass through AES-CTR with the rest of the cycle. Physical markers and
timing words have their own configured schedule.

## Source and integrity for separate-bootstrap families

Every private profile begins with one standalone bootstrap coding cycle after
the physical preamble, training and waveform nonce. Its RS data area contains a
fresh 32-byte transfer salt, a fresh 16-byte cryptoshredding key, a keyfile-
authenticated bootstrap credential, and fixed zero fill. The credential binds
the local profile, source encoding, salt and cryptoshredding key. It is 32 bytes
when the configured systematic area permits. For systematic width `S`, its
width is `min(32, S - 48)` bytes, with a 28-byte minimum at the 76-byte
systematic geometry. The key's bytes
are an additional input to the private CBC derivation only. Both original
independent keyfile lanes remain inputs to the Serpent and AES derivations.
Bootstrap redundancy is contained in this one fixed coding cycle. No source
cycle repeats the key. A failed bootstrap is fatal and cannot be restarted by a
later cycle.

Public and AMATEUR transmission layouts retain their existing bootstrap or
first-source forms. The private bootstrap carries no source bytes. There is no
received bootstrap length.

Public source cycles contain zero-key-stream-encrypted source bytes followed
by a 32-byte SHA-256 digest. The public deterministic AES stream is derived
from the transfer salt and local context. Its bytes are public and reversible,
so this randomizes the transmitted source but provides no confidentiality. The
digest binds the v2 domain, complete local wire profile, transfer salt, cycle
ordinal, and every byte of the source area. It checks channel corruption and
continuity, not authenticity against an attacker.

Private source cycles contain a random 16-byte outer IV, fixed ciphertext
produced by Serpent-256-CBC followed by AES-256-CBC, and a 16-byte truncated
SHA-256 ciphertext check binding the profile, salt, ordinal, IV and ciphertext.
Remaining bytes and alignment fill are canonical zero. The plaintext width is
the largest multiple of 16 that fits after accounting for the IV and check. The Serpent IV is
derived separately from the outer IV. The whole-source MAC covers the original
encoded source and is encrypted with it. Both peers must select the same
local security mode and waveform.

For systematic area width `S`, private encrypted source width is
`floor((S - 32) / 16) * 16` bytes. One byte is used for the source continuation
or final flag, and the remaining source positions carry data or the final
padding delimiter. For example, the short single-carrier 1,944-bit 2/3-rate,
depth-one profile has a 158-byte systematic area, a 112-byte encrypted source
area and 111 source positions per cycle. This layout frees the old short-format
salt header and reserved bootstrap credential from every private source cycle.
The 1,944-bit half-rate FSK profile has a 116-byte systematic area, an 80-byte
encrypted source area and 79 source positions per cycle. The first cycle is now
the separate bootstrap described above.

AMATEUR authentication appends one 64-byte Ed25519 signature to the complete
source stream. The signed value is a domain-separated digest of the encoded
source and binds the profile, transfer salt, source encoding and original byte
count. The receiver verifies after physical completion and before XZ
decompression or attachment inspection. A receiver trusts its locally selected
verification key. The received stream cannot supply its own trust key.

The first plaintext byte is a flag:

- `0`: continuation. Every remaining byte is literal source data.
- `1`: final. Literal source data is followed by `0x80`, then zero fill to the
  fixed plaintext width.

Only the last source cycle may have flag 1. Earlier cycles must have flag 0. The
receiver checks flags and interprets final padding only after physical absence.
It strips the final nonzero padding delimiter, preserving arbitrary source bytes,
including trailing zeros and bytes equal to `0x80`. The delimiter is unambiguous
because the integrity-protected final area ends with exactly that delimiter and
canonical zero fill. No source length is transmitted. Invalid flags, absent
padding, an early final flag, or a missing final cycle fail closed.

### First-source short single carrier public layout

The public-zero and AMATEUR-authenticated **acoustic-short, capacity,
single-carrier, 1,944-bit QC-LDPC** format carries its first source area beside
the transfer salt. This applies to its supported rates and depths, including the
dense-pilot waveform. It excludes OFDM, the 648/1,296-bit families and compact
convolutional coding. Its profile context is
`datapump/fast/v5/source-bootstrap/v1`, followed by the existing locally fixed
waveform parameters. Private mode uses the separate bootstrap and source-area
layout above.

Every fixed coding cycle reserves a 32-byte header. The first header is a fresh
32-byte salt; later headers must be zero. The remaining fixed body contains a
public source area and SHA-256. Private mode uses the independent bootstrap and
source-cycle layout above.

The public area check uses `DataPump/fast/short-source/v1/public/group` and appends
`/source/raw/v1` or `/source/xz/v1`, the complete local profile, salt, an
eight-byte big-endian source ordinal starting at zero, and the complete source
area. Local source and physical-cycle ordinals both start at zero. The first
checked cycle can supply ordinary cycle-zero receiver feedback. Source
authentication waits for the complete source and observed quiet.

At rate 2/3 and depth one, 162 information bytes leave 158 systematic bytes
after outer RS parity. Reserving the header leaves a 126-byte public body with
94 plaintext bytes, or 93 source positions. A final area consumes another
position for its `0x80` delimiter. A 60-byte encoded source fits one public-zero
cycle. Private mode starts with the separate bootstrap and has a 112-byte
encrypted source area, or 111 source positions, as described above.

The extra private opening cycle and source-area width are fixed format costs,
not measured receiver sensitivity or throughput results.

The decoder charges and allocates the first source slot before FEC and integrity
work, just as for later slots. A failed first salt/tag/alignment/FEC check stops
decoding after that single bootstrap attempt. Later corruption retains its
charged fixed hole and ordinal while subsequent cycles can still verify. The
first source flag, delimiter and compressed bytes remain opaque until the same
physical completion event as every other format.

The codec's integrity and withholding rules do not prove that a DSP absence
event is correct. An earlier raw-marker cutoff declared completion during
weaker continuing audio. The revised geometry-normalized criterion has passed
that fixed acoustic continuation regression and its matched one-path control;
this is bounded DSP evidence, separate from the codec's integrity bound.
General quiet-safety and complete-receiver CPU qualification remain pending;
see the [scoped investigation](../_ref/algorithms-fastModem/fast-marker-null-screen.md).


## Interleaving and spectral whitening

Each LDPC frame uses the frozen code-bit permutation defined in `ldpc.cpp`.
Frames then interleave in columns with a balanced rotation:

```text
wire[column * depth + (frame + rotation[column]) % depth]
    = permuted_frame[frame][column]
```

The fixed local depth and constellation select the rotation schedule. Start
per-frame/per-QAM-bit-plane counters at zero. For each configured frame column
(64,800 in the bulk family),
inspect candidate rotations in order `(column + offset) % depth`, with offsets
zero through `depth - 1`. A candidate's cost is the sum of existing counters for
the frame/plane pairs it would assign. Choose the first minimum, then increment
those assigned counters. The plane for wire position `i` is
`(i % 2048) % bits_per_symbol`: QAM labels restart at every fixed interval.

This greedy schedule minimizes the increase in squared plane imbalance at each
column. For the 64,800-bit family, exhaustive checks of all 176 supported depth/order pairs (depth 1–16,
even label widths 2–22) give at most five bits of spread among frames on any
plane, and at most 0.1127% deviation from equal shares. Every D-bit column still
contains exactly one bit from each frame. A contiguous burst of L bits therefore
puts at most `ceil(L / D) + 1` bits into any frame, including partial edge columns.
Schedules are immutable and cached after initialization before audio starts.

This replaces the unrotated mapping used by early development captures. That
mapping fixed depth-four frames to different groups of five label positions in
20-bit QAM, exposing only two frames to the weakest axis LSBs. A permutation
within a single frame could not remove that inter-frame reliability imbalance.
Earlier undeployed v2 captures require their matching old implementation; current
captures use this balanced wire revision.

After FEC interleaving and fixed interval padding, the cycle passes through
line coding and differential encoding, then AES-256-CTR. Cycle zero uses an
internal public bootstrap domain. Its on-air constellation labels also carry
the PHY's independent nonce-derived mask. The bootstrap or short source-area
tag binds the configured profile and security mode. Later codec cycles derive
a distinct AES key from the configured root, profile, mode and fresh bootstrap
salt. The counter uses the physical cycle ordinal in its high 64 bits and the
AES block index in its low 64 bits. The receiver reverses the codec mask on
the physical soft positions before line decoding and FEC. This layer
adds no transmitted fields. Private mode protects source bytes with the
AES/Serpent CBC cascade. The public modes randomize the source bytes and any
signature with their separate, public salt-derived AES/Serpent stream. The
historical SplitMix64 masks describe earlier captures.
[NIST SP 800-38A, counter mode](https://csrc.nist.gov/pubs/sp/800/38/a/final).

## Recovery limits and resource bounds

LDPC uses at most 50 sum-product iterations per frame by default, with early exit
when all checks pass. A nonconverged frame still provides its hard information
bytes to the outer RS decoder: sometimes only a few errors remain. RS recovery
must satisfy `2 * unknown_symbol_errors + known_symbol_erasures <= P`.

At four frames, 7/9 can correct at most 19 unknown 16-bit symbol errors, and 8/9
or 9/10 can correct at most 22. **The 0.3% RS layer cannot repair a wholly lost
LDPC frame.** It cleans up sparse residual errors; LDPC and interleaving must do
the main recovery. The transport presently sends hard LDPC output to RS without
claiming posterior-based erasure locations. Its standalone RS implementation is
also tested for mixed known erasures and unknown errors. Every corrected cycle
must pass its area corruption check before its opaque source area is retained.

Diagnostics count LDPC frames, nonconverged frames, total iterations, and changes
to non-erased systematic hard decisions. These changes are not proof of correct
recovery until integrity succeeds. RS changed bytes are recorded separately.
A single unrecoverable cycle prevents whole-file completion, but does not stop
the decoder from verifying and retaining later cycles after a valid bootstrap.
The failed cycle occupies an explicit invalid source-area slot; later good
areas retain their original positions. Physical cycle numbering advances even
when correction or integrity fails, so later AES counter and area check
ordinals remain correct. This requires the modem to preserve fixed timed
positions; it does not recover an unknown cycle index or reacquire a lost
bootstrap.

This continuation behavior changes no transmitted bits. There is no selective
retransmission protocol or parity spanning different coding cycles. Later good
areas do not repair the missing bytes, and any hole prevents a complete file
from being offered. Bootstrap corruption remains fatal because later areas
cannot be checked without a verified transfer context. Local quota exhaustion,
nonfinite soft evidence, resource failures and internal processing errors also
stop decoding; these are not treated as recoverable channel corruption.

`DecodeSnapshot.failed` records an incomplete or invalid transfer. It can remain
true while subsequent coding cycles are processed. `decoding_stopped` records a
fatal stop. `coding_cycles` counts complete fixed cycles presented for decoding,
including the bootstrap and a cycle rejected immediately by the local quota;
`failed_cycles` counts cycles rejected for FEC, alignment-fill or group-integrity
corruption. It does not count quota/internal failures or post-end source-syntax
rejections. These states do not substitute for observed physical absence.

The receiver retains at most its configured source-area quota, capped at
256 MiB, entirely in RAM. Before decoding a source cycle, it checks the complete
locally fixed area width against the remaining quota and allocates that slot.
Rejected areas remain zero-filled holes with explicit validity metadata; their
full width still consumes the quota. Thus a stream of bad cycles cannot obtain
unbounded decoding or integrity attempts by avoiding successful retention.
For the 64,800-bit LDPC family, the smallest supported area is 3,984 bytes, so
the 256 MiB quota admits at most 67,378 source positions plus one bootstrap
integrity check. Compact QC-LDPC profiles have smaller fixed areas; across
current capacity formats the minimum is 16 bytes, giving at most `2^24`
source positions plus one separate bootstrap check where that format uses one.
The revised first-source family charges its bootstrap-bearing area as a source
position and has no extra bootstrap check. Its minimum area is 32 bytes, so
at most `2^23` checks fit. The next source cycle stops before decoding or
checking its digest. See the
[conditional integrity bound](fast-capacity-integrity.md) for the arithmetic
and probability-model limits.

`spool_bytes` counts allocated fixed source positions, including holes and final
padding; `verified_bytes` sums only integrity-checked opaque source-area widths.
Both include source flags and fill and differ from the eventual file's
`source_bytes`. A separate validity byte per source area and bounded vector
capacity track the holes. Source areas remain opaque until physical completion.
For a clean reception, the receiver validates source syntax before compacting
them in place into the completed file, without a duplicate source buffer.
An incomplete reception retains the good opaque areas and their fixed holes;
it does not expose them as a complete or silently shortened file. This storage
belongs to the decoder's lifetime; the live session releases the decoder when
reception ends, retaining progress counts without a partial-file handle.

Each source-reader request is at most 16 KiB. Coding scratch depends on at most
16 local frames, not source size or received metadata. At maximum depth, retained
LLRs use about 4 MiB, while one LDPC decode owns under 3 MiB of additional scratch.
Acoustic OFDM decodes up to four frames concurrently, limited by the configured
depth and reported hardware concurrency. Thus its LDPC scratch remains below
12 MiB, in addition to per-worker LLR buffers and bounded frame outputs. The
caller acts as one worker and joins the others before processing outer RS.
Frame outputs, diagnostics and exceptions are aggregated in input order;
parallel scheduling changes no codeword or acceptance rule. Single-carrier
cable decoding retains the sequential path and one decoder's scratch lifetime.
Graphs, field tables, and interleave schedules are immutable shared data. Each
used frame/depth/constellation tuple retains one frame-length byte schedule.
The finite five-frame-family, 16-depth, 11-order cache is bounded below 15 MiB;
normal use initializes only selected tuples before audio. Decode work is synchronous
and bounded by local frame count and iteration limit; real-time scheduling and
capture FIFO headroom must be verified at high symbol rates and noisy thresholds.

## Verification

The [first-source contract test](../tests/test_fast_source_bootstrap_contract.cpp)
checks the public short family at rates 1/2, 2/3 and 3/4, depths one and two.
It covers empty/exact-boundary sources, independent public byte layout and
SHA-256 input, first-cycle-zero validated feedback, physical-end withholding,
source-encoding/profile rejection, quota admission before the first LDPC
decode, fatal first corruption, later charged holes and integrity-bound
ordinals with valid destination FEC/whitening. Private opening and source
cycle behavior is checked with the general Fast codec suite.

`test_fast_codec` retains its independent v1 wire vectors and tests the new
format with all six rates, public and keyed sources, empty sources, exact cycle
boundaries, arbitrary bytes and trailing zeros, maximum 16-frame geometry,
1 MiB streamed sources, memory quotas, and physical-end gating. It also covers
malformed authenticated/checksummed padding, corrupted digests, wrong keys,
missing/reordered/spliced cycles, and an erased complete 2,048-bit interval.
Continuation regressions cover one and consecutive integrity-damaged cycles,
later exact retained areas, and classic groups after an integrity failure
within the same cycle in both public and keyed modes. Additional cases cover
a fully erased cycle, quota exhaustion by holes, fatal bootstrap/nonfinite
failures, and the absence of a complete result despite continued successful
decoding.
Acoustic channel tests cover rates 1/2, 2/3 and 3/4 at depths one and four in both
integrity modes: independent continuation/final byte layout, mandatory final
cycles, deferred padding interpretation, incomplete-file integrity failure, and
rejection under an otherwise identical cable channel identity. These tests
exercise the codec without sound devices or a modulation receiver.
Additional OFDM context tests bind waveform selection, FFT size, occupied band
and acquisition geometry into bootstrap integrity. Receive equalizer memory
is a local setting. Dormant OFDM fields leave single-carrier identity unchanged.

Independent vectors cover GF(65536) parity, source flag/byte/padding layout, and
whitening. Three complete rotation schedules have independent Python SHA-256
fingerprints; all supported schedules have exhaustive bit-plane balance and
burst-spread checks. RS tests verify the complete 65,535-element primitive-field period,
nineteen unknown symbol errors at the four-frame 7/9 geometry, 88 errors at the
maximum sixteen-frame 9/10 geometry, mixed errors and erasures, invalid dimensions
and erasures, and an over-budget failure.
A 100 KB all-zero source checks balanced whitened bits. These are coding tests;
they do not establish QAM acquisition quality, live cable performance, or a
50 MB whole-file success probability.

```sh
cmake --build build --target test_fast_codec --parallel 2
./build/test_fast_codec
```

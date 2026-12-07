# Fast capacity codec and wire-profile revisions

## Current source protection and marker rules

**Arbitrary** is Fast Modem's line code. **Auto** selects the same code, and
**None** is disabled. The line code operates on FEC output after interleaving
and fixed interval padding. The capacity and physical masks follow line coding
and differential encoding. Every complete DATA block starts with a label, its
exact duplicate, and a reflected label. This bounds unchanged-symbol runs and
reserves a repeat within the DATA calendar before masking. The mapper uses
blocks of at most 16 labels for ordinary QAM and OFDM, or at most 48 for FSK,
extended cable blocks, and the short bootstrap with frequent pilots. Dense
single-carrier cable uses one block per interval, with 170 complete labels
at 4096-QAM and 128 at 65,536-QAM. Differential encoding uses adjacent pairs with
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
material. It adds no secrecy. AMATEUR authentication appends a bounded
authentication trailer over the complete encoded source and its fixed local
context. Private Fast appends a 32-byte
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

Matching local settings fix physical framing and allocation. A verified terminal
or the receiver's scored [lock-loss timeout](fast-mode.md#integrity-physical-completion-and-bounded-storage)
establishes physical completion before the codec can publish a file.

SSB capacity uses profile context `datapump/fast/v7`, binding its fixed
64-symbol frame marker at every physical interval and its sixteen-symbol
fine pilot words. Both peers use the same configured cadence and waveform.
Tracking and verification use separate observations of the addressed marker.

## 64,800-bit cycle geometry

The capacity `interleave_depth` is the number of LDPC frames per coding cycle,
from 1 through 16. This bulk family uses a 64,800-bit LDPC mother frame.
Supported information widths are 32,400 bits (1/2), 43,200 (2/3), 48,600 (3/4),
50,400 (7/9), 54,000 (5/6 and 6/7), 57,600 (8/9), and 58,320 (9/10).
Rate 7/9 uses a DVB-S2X matrix. The other matrices are DVB-S2. Rates 5/6 and
6/7 both use table B.9 for single-carrier Audio cable. Rate 6/7 omits one in
every six accumulator parity positions, with a four-position initial offset.
Each affected check retains an observed parity neighbor. The receiver restores
those 1,800 positions with zero-confidence soft metrics. Both ends derive the
same 63,000 transmitted positions from the local profile, and the outer
keystream covers every transmitted label as usual.
[Rate-compatible LDPC puncturing](https://doi.org/10.1109/TIT.2004.836667).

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

The four-frame, single-cycle layout has these capacities.

| LDPC rate | LDPC information bytes | RS parity bytes | RS data bytes | Parity/data | Public source slots | Encrypted source slots |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1/2 | 16,200 | 52 | 16,148 | 0.3220% | 16,115 | 16,111 |
| 2/3 | 21,600 | 68 | 21,532 | 0.3158% | 21,499 | 21,487 |
| 3/4 | 24,300 | 76 | 24,224 | 0.3137% | 24,191 | 24,191 |
| 7/9 | 25,200 | 76 | 25,124 | 0.3025% | 25,091 | 25,087 |
| 5/6 | 27,000 | 84 | 26,916 | 0.3121% | 26,883 | 26,879 |
| 6/7 | 27,000 | 84 | 26,916 | 0.3121% | 26,883 | 26,879 |
| 8/9 | 28,800 | 88 | 28,712 | 0.3065% | 28,679 | 28,671 |
| 9/10 | 29,160 | 88 | 29,072 | 0.3027% | 29,039 | 29,039 |

“Source slots” exclude the one-byte flag. A final cycle uses one additional
source slot for its mandatory padding delimiter. Private mode emits one
standalone bootstrap cycle, then
`floor((source_bytes + 32) / source_slots) + 1` source cycles. Public-zero
mode emits a standalone bootstrap then
`floor(source_bytes / source_slots) + 1` source cycles. AMATEUR authentication
adds its authentication trailer to the source-cycle count. An empty source still
gets an empty final source cycle, and a full source-slot boundary needs one
additional empty final source cycle. This makes loss of the final cycle
detectable. Public first-source short profiles carry source in their first
cycle and omit the separate public bootstrap.

The [cross-cycle layout](#audio-cable-cross-cycle-erasure-protection) reserves a
further 32 bytes in each cycle and adds the scheduled repair cycles to these
source-cycle totals.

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
The bootstrap uses its fixed inner coding cycle. Cable profiles with
[cross-cycle protection](#audio-cable-cross-cycle-erasure-protection) also cover
that cycle with the first group's parity. Bootstrap verification must succeed
before the decoder can process later groups.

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

AMATEUR authentication appends 32 bytes of MAC for text through 128 original
bytes or at least 200 bytes of SQIsign-I signature for larger messages and all
attachments. The 12-byte footer records the original byte count, attachment
flag, algorithm set, format version, and a reserved byte. Trailer alignment is
four bytes. The authenticated transcript covers the complete encoded source
digest, profile, transfer salt, source encoding, and public-bundle identity,
including the footer. Verification follows physical completion and precedes
XZ decompression or attachment inspection. A receiver uses the locally
selected trusted key. [Signature selection](fast-mode.md#integrity-physical-completion-and-bounded-storage).

The first plaintext byte is a flag:

- `0`: continuation. Every remaining byte is literal source data.
- `1`: final. Literal source data is followed by `0x80`, then zero fill to the
  fixed plaintext width.

Only the last source cycle may have flag 1. Earlier cycles must have flag 0. The
receiver checks flags and interprets final padding after physical completion.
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
authentication waits for the complete source and physical completion.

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
line coding and differential encoding, then AES-256-CTR. The opening cycle
uses an internal public bootstrap domain. For cross-cycle protection that
domain covers the first group. All on-air constellation labels also carry the
PHY's independent nonce-derived mask. The bootstrap or short source-area tag
binds the configured profile and security mode. Subsequent cycles derive a
distinct AES key from the configured root, profile, mode and fresh bootstrap
salt. The counter uses the physical cycle ordinal in its high 64 bits and the
AES block index in its low 64 bits. The receiver reverses the codec mask on
the physical soft positions before line decoding and FEC. This layer
adds no transmitted fields. Private mode protects source bytes with the
AES/Serpent CBC cascade. The public modes randomize the source bytes and any
signature with their separate, public salt-derived AES/Serpent stream. The
historical SplitMix64 masks describe earlier captures.
[NIST SP 800-38A, counter mode](https://csrc.nist.gov/pubs/sp/800/38/a/final).

## Audio Cable cross-cycle erasure protection

High-rate automatic cable profiles and supported single-carrier SSB QAM
profiles use this systematic packet erasure code across ordinary capacity
cycles. A full group sends a locally configured number of
source cycles, followed by its repair cycles. Each repair cycle contains a
Cauchy-matrix combination of the group's source areas over GF(2¹⁶). The inner
cycle still uses the usual shortened RS code and interleaved LDPC frames. With
`P` repair cycles, losing up to `P` cycles in the group leaves enough independent
rows to reconstruct its missing source areas. Burst losses and isolated bad
cycles spend the same budget. [Systematic packet erasure coding, RFC 5510](https://www.rfc-editor.org/rfc/rfc5510.html#section-8.2.1).

Each protected cycle reserves 32 systematic bytes for a SHA-256 digest binding
its contents, physical cycle ordinal and source or repair role. The receiver
uses those checks to classify unusable cycles as erasures and collects surviving
rows at their original positions. Repaired source areas still pass their usual
checks. A shortened last group normally carries the configured repair suffix.
At physical finish, consistent verified repair roles identify the locally
bounded shortened layout. If every repair role is absent, only the already
verified data prefix is eligible. Source flags, final padding and the whole-source
MAC or signature remain the publication checks for authenticated sources.

High-rate cable can configure up to 255 source cycles per group. This
amortizes the interruption reserve and lets about 25 MB of encoded data
fit in a single group. When a transfer finishes in its first group and the
transmitter counts at most 25,000,000 encoded source bytes before signatures
or private authentication, it sends one repair row before the terminal
if there are at least 32 source rows. Smaller transfers send the terminal
after DATA. Larger
transfers send the configured repair suffix, including for the first and
last groups. The receiver still follows the fixed local row schedule and
processes a shortened group only after verified physical completion. Source
compression can bring a larger original file within the encoded threshold.
The wider Cauchy matrix uses additional data points outside the original
repair coordinates, and its separate profile identity binds the new schedule.

The codec covers every row of the first group with its bootstrap mask so the
receiver can repair the bootstrap before learning the salt. Later groups use the
salt-derived transfer mask. Every systematic and repair cycle passes through
the same line code, differential encoding, capacity mask and independent PHY
mask at its own physical ordinal. Repair sends parity in fresh addressed
constellation labels. The profile binds the local group dimensions and packet
coding version, so both peers use the matching waveform.

The standard format bounds an active group to at most 32 source cycles. Both
formats allow up to four repair cycles. A full group can release its verified
source areas as soon as its last cycle is available. In the wide cable format,
first-group verified-byte progress can wait until that group completes or the
physical terminal, while signal tracking and LDPC diagnostics continue. The
terminal or scored timeout still governs file delivery.
Protected reception assumes that preamble acquisition established a timed DATA
calendar. An interruption that prevents acquisition or removes the receiver's
sample-count reference falls outside the packet erasure model.
[Automatic cable budget](fast-snr-presets.md#audio-cable) ·
[Automatic SSB budget](fast-snr-presets.md#ic-7100-ssb).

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
to non-erased systematic hard decisions. RS changed bytes and cross-cycle repairs
are recorded separately. Each code's output must pass the applicable integrity
checks. An unrecoverable source cycle prevents whole-file completion. After a
valid bootstrap, the decoder can still verify and retain later cycles.
The failed cycle occupies an explicit invalid source-area slot; later good
areas retain their original positions. Physical cycle numbering advances even
when correction or integrity fails, so later AES counter and area check
ordinals remain correct. This requires the modem to preserve fixed timed
positions; it does not recover an unknown cycle index or reacquire a lost
bootstrap.

Continuation preserves the original positions for integrity checks and local
diagnostics. For Audio Cable cross-cycle protection, the scheduled parity can
fill holes within its own group. Any remaining hole prevents a complete file
from being offered. An unrecoverable bootstrap stops decoding because later
areas need its verified context. Local quota exhaustion, nonfinite soft evidence,
resource failures and internal processing errors also stop decoding.

`DecodeSnapshot.failed` records an incomplete or invalid transfer. It can remain
true while subsequent coding cycles are processed. `decoding_stopped` records a
fatal stop. `coding_cycles` counts systematic cycles presented for source
processing, including the bootstrap and a cycle rejected immediately by the
local quota. Protected parity cycles contribute to the LDPC diagnostics.
`repaired_burst_cycles` counts reconstructed systematic cycles and
`failed_cycles` counts source cycles lost to FEC or integrity failures after
the configured repairs. Quota, internal and post-end syntax failures have their
own diagnostics. Completion still comes from the physical receiver.

The receiver retains at most its configured source-area quota, capped at
256 MiB, entirely in RAM. Before accepting a source area it checks the locally
fixed width against the remaining quota and allocates that slot. The per-cycle
layout does this before FEC. The cross-cycle layout can first decode and stage
one group of fixed-size rows in bounded scratch while its parity arrives.
Rejected areas remain zero-filled holes with explicit validity metadata; their
full width still consumes the quota. Thus a stream of bad cycles cannot obtain
unbounded decoding or integrity attempts by avoiding successful retention.
The 64,800-bit LDPC family's limit follows from the locally configured source
width returned by `source_bytes_per_group`. Protected cycles reserve the
extra digest before calculating that width. Compact QC-LDPC profiles have
smaller fixed areas. Across
current capacity formats the minimum is 16 bytes, giving at most `2^24`
source positions plus one separate bootstrap check where that format uses one.
The revised first-source family charges its bootstrap-bearing area as a source
position and has no extra bootstrap check. Its minimum area is 32 bytes, so
at most `2^23` checks fit. When the quota is exhausted the decoder stops source
processing. See the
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
Acoustic OFDM and cross-cycle protected cable decode up to four frames
concurrently, limited by the configured depth and reported hardware concurrency.
Their LDPC scratch remains below 12 MiB, plus per-worker LLR buffers and bounded
frame outputs. The
caller acts as one worker and joins the others before processing outer RS.
Frame outputs, diagnostics and exceptions are aggregated in input order;
parallel scheduling preserves the codewords and acceptance checks. Single-carrier
cable without cross-cycle protection uses one decoder's scratch lifetime.
The sender accumulates each repair row as its data rows are emitted. The
protected receiver stages at most one group's verified rows, with at most
four residual and four solution rows during repair. A wide cable group
stages at most 259 rows, below 29 MiB at maximum coding depth and rate. Timed
positions count toward the available local source-area quota with a bounded
allowance for the opening and repair rows.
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
The focused `test_fast_codec --wire-burst-repair` case checks recovery of the
erased bootstrap and source rows, shortened final groups, and an unobserved
repair suffix. It also checks withholding at transport EOF and when too few
verified rows remain. Wide cable coverage also checks repair beyond the first
32 data points, the exact 25 MB-estimator boundary, physical completion
without a short first group's repair suffix, a lost final DATA row, and the
receive quota before group retention.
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

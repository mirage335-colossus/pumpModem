# Fast capacity synchronization and accepted byte alignment

The capacity format separates **provisional waveform synchronization** from
**integrity-confirmed coding alignment** and **completed source bytes**. The
probability model below applies to accidental acceptance of an incorrect byte
alignment or corrupted source area. It is not a bound on the DSP's raw marker
candidate event, and it is not an authentication claim for public mode.

Current AMATEUR authentication and private Fast add a whole-source check after
the DSP's scored physical-completion event. The receiver verifies a 64-byte
Ed25519 signature or a 32-byte HMAC-SHA256 over the complete encoded source and
local transfer context before decompression, attachment inspection, or file exposure. The
source digest does not select DSP geometry or completion. Public zero-key
randomization and per-cycle checksums provide neither confidentiality nor
sender authentication. The default policy requires private authentication or a
valid signature to save files. Local unsigned text reception remains bounded to
32,768 bytes, with 128 original bytes allowed on the clipboard by default.
The audio Shellcode exception retains source quotas and actual scored quiet.
[Export policy](security.md#cryptography-and-format-limits).

## Three different decisions

1. The selected DSP proposes waveform timing using locally fixed training.
   Single-carrier acquisition uses locally fixed public training and independent
   marker verification; the marker length and gate depend on the configured
   waveform and receiver model. Acoustic OFDM uses a locally fixed training
   count, normally 16 and 6–16 for automatic short profiles: two repeated blocks seed the sample
   clock, `training_blocks - 3` independently phased full-band blocks fit the channel and noise,
   and a separately seeded final block verifies the fitted channel. Its 128
   verification tones supply 256 sign bits, allowing at most 16 disagreements
   plus an energy residual check. The final block's other tones fit common
   gain, phase and timing; its verification tones remain excluded from those
   fits, and their selection uses only earlier training. Subsequent OFDM blocks
   separate tracking pilots from verification pilots; tracking fits do not use
   the verification tones. At the already established block ordinal, maintenance
   permits at most 32 of 256 sign disagreements, with the same residual-energy
   guard. This does not admit a new acquisition or search another boundary.
   The ±24-sample maintenance timing search uses only tracking pilots, on a
   0.15-sample grid before subgrid refinement, followed by one held-out check.
   A full-band refresh block between coding cycles must pass that check using
   the previous channel estimate before updating the estimate.
   The [OFDM waveform specification](fast-acoustic-ofdm.md) defines these blocks.
   These provisional locks select only already configured, fixed 2,048-bit
   interval coordinates. They do not expose decoded bytes or authorize source
   completion.
   SSB capacity uses a marker at every interval. Its 64-symbol short default
   and 256-symbol unique option are both included in the local profile
   context. Continuing channel fits use excluded marker witnesses. The
   terminator supplies separate positive evidence at an interval boundary,
   followed by independently scored physical absence.
2. Before the codec retains any source area, its first complete fixed coding
   cycle must decode and pass the bootstrap check. Public modes retain their
   configured 32-byte salt, public bootstrap checksum, or first-source layout.
   Private mode uses a standalone opening with a 32-byte salt, 16-byte
   cryptoshredding key, keyfile-authenticated credential, and canonical zero
   fill. The credential is at most 32 bytes and at least 28 bytes in the
   smallest supported systematic geometry. Every later fixed cycle must pass a public corruption
   check binding the profile, transfer salt, local cycle ordinal and complete
   area. Public modes use a 32-byte digest. Private mode uses a 16-byte
   truncated SHA-256 of the ciphertext and IV. After a valid bootstrap, an uncorrectable outer-code result,
   noncanonical protected alignment fill or failed cycle digest leaves a hole
   at that fixed source position. The decoder continues checking subsequent
   cycles, using their original physical whitening index and integrity ordinal.
   Failed bootstrap, local quota exhaustion, nonfinite evidence and resource or
   internal processing errors stop decoding. There is no second bootstrap
   attempt, scan through alternate byte offsets or alternate decoded source
   interpretation after a failure.
   The public-zero and AMATEUR-authenticated acoustic-short 1,944-bit
   single-carrier format still carries its first source area beside the salt in
   that first cycle. The public digest covers the salt, profile, source
   encoding, ordinal zero and source area. Private mode uses the standalone
   bootstrap and full source-area layout described in the [capacity codec](fast-capacity-codec.md).
   A failed bootstrap is fatal and cannot start another bootstrap. Later fixed
   headers in public first-source mode are canonical zero, and later source
   failures retain charged holes. See the [public first-source layout](fast-capacity-codec.md#first-source-short-single-carrier-public-layout).
3. Even integrity-confirmed source areas remain opaque and unavailable as a
   completed file until the DSP observes six seconds of fully scored absence.
   Only then does the codec interpret continuation/final flags and padding.
   Every earlier source cycle must have continuation flag zero; the last must
   have final flag one and a canonical `0x80` delimiter followed by zero fill.
   A retained hole prevents whole-file completion; later verified areas never
   slide into the missing area's position. Missing, extra, reordered or
   truncated cycles cannot turn a protected prefix into a completed file. EOF,
   cancellation and a valid final flag do not generate the physical-absence
   event. The continuation fix changes receiver bookkeeping, not the wire
   format, and does not supply retransmission or reconstruct missing data.

The implementation's `ModemProgress::acquired` reports the first decision, not
integrity confirmation. Completed bytes require all three decisions. A checksum
or HMAC does not improve the claimed probability of the raw waveform detector;
it supplies an additional acceptance condition before a putative alignment can
produce accepted bytes. See the [capacity coding format](fast-capacity-codec.md)
for exact source, cryptographic and FEC geometry.

These are separate requirements, not a claim that current DSP revisions meet
the third requirement in every channel. A canonical acquired acoustic echo
case exposed premature physical completion during weaker continuing audio
with an earlier raw-marker cutoff. The revised geometry-normalized criterion
has passed that fixed continuation regression and its matched one-path control.
The codec can correctly withhold an incomplete file while the DSP still
incorrectly stops reception, so these remain separate acceptance conditions.
The [component and continuation evidence](../_ref/algorithms-fastModem/fast-marker-null-screen.md)
preserves that failure. The conditional byte-integrity bound below does not
bound physical false completion or establish complete-receiver CPU capacity.

## Modeled accidental acceptance bound

Under the random-corruption model, an incorrect alignment has conditional
acceptance probability at most `2^-b` for an ideal `b`-bit check. The current
public digest has 256 bits and the private area check has 128 bits. These are
accidental-corruption bounds and assume the check values were not deliberately
constructed to match the altered areas.

For `Q` checks, the union bound is `Q * 2^-b`. Independence between whole
trials is unnecessary if that per-check conditional bound holds; merely counting
checks does not establish the bound when its input assumptions fail.

The actual implementation gives a finite per-decoder budget without adding a
new search counter:

- There is exactly one bootstrap attempt. A failed bootstrap stops decoding;
  subsequent intervals do not initiate another bootstrap or another alignment.
- The retained source-area quota is capped at 256 MiB (`2^28` bytes).
- Across the **64,800-bit LDPC family** at supported rates, depths 1–16 and public/keyed modes, the smallest
  retained source area is 3,984 bytes: keyed 1/2 with one LDPC frame.
- Before decoding each source cycle, the receiver checks its fixed area width
  against the remaining quota, allocates that position and charges its full
  width. An uncorrectable or integrity-rejected cycle retains a zero-filled
  hole with explicit invalid status and consumes the same quota as a good
  cycle. Repeated corruption therefore cannot create unlimited free checks.
- At most `floor(2^28 / 3984) = 67,378` source positions fit. They consume
  268,433,952 bytes, leaving 1,504 bytes, which cannot hold another supported
  area. The next cycle fails its quota check before FEC or source-integrity
  verification. Include the one bootstrap check, but no extra source check.

There are at most **67,379 checks per 64,800-bit-family capacity decoder**,
fewer than `2^17`. Under the stated model, the accidental alignment bound is
below `2^-239` with public digests and below `2^-111` with private area checks.
Both satisfy the requested `2^-80` target for accepted binary alignment.

That historical 64,800-bit calculation does not bound the smaller QC-LDPC
families. Across all current capacity formats the smallest fixed source area
is **16 bytes**, reached by a keyed 648-bit rate-1/2 depth-two profile or a
keyed 1,296-bit rate-1/2 depth-one profile. The quota therefore permits at most
`floor(2^28 / 16) = 2^24` charged source positions. Adding one separate bootstrap
attempt gives at most `2^24 + 1 < 2^25` checks for each decoder. The conditional
accidental-accept bounds are below `2^-231` for public and `2^-103` for private
mode. These conservative bounds cover all supported families.

For the public first-source acoustic-short family, the minimum area is 52 bytes
(rate 1/2, depth one), allowing at most `2^23` positions. The public digest
bound is at most `2^-233`. The corresponding private mode now uses its
standalone opening and source-area layout. Its finite-area integrity bound is
covered by the general private bound above, while its opening credential has
at least 224 bits. The historical calculation retains the original short
private layout and assumptions.
[Theoretical short-source integrity](../_ref/algorithms-fastModem/fast-short-source-integrity.md).

For a separately bounded collection of at most `2^32` checks, the model gives
`2^-224` with 256-bit checks and `2^-96` with 128-bit checks. Those limits are
conditional on the number of checks across receiver restarts.

The budget follows `StreamDecoder::Impl::cycle`, its per-position quota charge,
the terminal `decoding_stopped` state, and `StreamDecoder::finish` in
[`src/fast/codec.cpp`](../src/fast/codec.cpp). DSP EOF only records EOF;
[`src/fast/session.cpp`](../src/fast/session.cpp) passes a true physical-end flag
to the codec only when the DSP has observed physical completion and reception
has not been cancelled. No received length or source flag selects allocation
or coding boundaries.

The snapshot's `failed` flag means that a complete file can no longer be
offered; it does not by itself stop later cycle checks. `decoding_stopped`
identifies a fatal decoder stop. `spool_bytes` counts allocated fixed source
positions including holes, while `verified_bytes` counts only source areas
that passed their corruption check, including their still-opaque flag and padding.
Neither count is a received payload length or permission to interpret source
before physical completion. `coding_cycles` includes the bootstrap and every
complete cycle presented for decoding, including a final quota-rejected
attempt; `failed_cycles` counts cycles rejected for FEC/alignment/integrity
corruption, rather than local resource failures or post-end source syntax.

## What is not established by this bound

The 128 sign bits in a 64-symbol verification aperture do not automatically provide 128 bits of
receiver-wide false-lock evidence. A common phase is fitted; timing and clock
coordinates are selected from the waveform; and payload windows can contain
known pilots and correlated coded bits. The implementation has no separately
certified aggregate probability bound for those raw provisional locks. Neither
the nominal marker length nor an independent-fair-sign calculation should be
quoted as a full-receiver result.

For OFDM acquisition, an illustrative **conditional independent-fair-sign
model** gives `sum(comb(256, k), k=0..16) / 2^256 = 2^-172.8418516` for one
256-sign check. A separately bounded collection of at most `2^64` acquisition
checks would give less than `2^-108.84` by a union bound **if the same conditional
per-check model remained valid for every selected candidate**.

Established-cadence maintenance instead allows 32 errors. Its corresponding
conditional probability is
`sum(comb(256, k), k=0..32) / 2^256 = 2^-120.3608158` **per check**. The older
`2^-108.84` acquisition aggregate calculation does not apply to maintenance.
The residual-energy guard can only reduce acceptance within the stated model.
The wider timing search selects one correction using other pilots before the
held-out check; it does not test the verification signs at every trial delay.
Neither this separation nor the per-check arithmetic establishes a
receiver-wide maintenance probability for real audio. For a separately bounded
number `M` of checks, a union bound would require the same conditional model
to hold for each check and would scale with `M`.

The OFDM receiver now enforces a nonwrapping PCM coordinate limit of
`2^64 - 1 - 8*(FFT_size + prefix_samples)` per instance. Each completed search
advances by at least half an FFT; after acquisition, verification advances by
whole OFDM blocks. With the validated local geometry these together permit
fewer than `2^64` verification checks before the input limit. This is a finite
per-instance accounting bound, not a claim that acquisition and maintenance
share the same per-check probability, nor a bound across unlimited restarts.
This arithmetic is not evidence that real noise, encoded payload, deterministic
pilots and adaptively selected windows satisfy those assumptions. In
particular, training-only selection of strong tones avoids fitting the current
verification block, but does not prove independent verification signs for
every structured waveform or overlapping candidate. The accepted-byte claim
therefore uses the explicit accidental-alignment model above. A finite counter
or search budget by itself does not establish a waveform probability model.

The Auto interleave depth must match between peers because it is bound into
the profile identity. See the
[OFDM recovery diagnosis](fast-acoustic-ofdm-recovery.md) for the receiver and
preset changes and their experimental limits.

Someone who constructs a valid public bootstrap and matching cycle checksums
can transmit accepted AMATEUR zeros text. File acceptance requires whole-source
authentication with a private key or locally trusted AMATEUR verifier. An intact
previously authenticated transfer can be replayed. Replay and encoded transfers
deliberately embedded in another waveform are outside the accidental-corruption
model.

The existing regression tests exercise corrupted digests, wrong keys, spliced
or reordered cycles, malformed protected padding, missing final cycles, memory
quotas and physical-end gating. Continuation regressions verify later retained
areas after one or consecutive corrupt/erased cycles, correct physical ordinals,
and quota exhaustion from holes. Such tests check the acceptance logic. They
cannot experimentally measure probabilities as small as `2^-80` or `2^-239`,
and the numerical bound does not establish successful delivery probability on
a noisy cable or resistance to denial of service through provisional locks.

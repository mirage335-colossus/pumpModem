# Fast short first-source integrity accounting

**Theoretical calculation, 29 November 2026.** This is finite check accounting
under the existing ideal conditional 256-bit verification model. It does not
prove SHA-256/HMAC assumptions, raw waveform acquisition probabilities or a
measured packet error rate. The [maintained integrity guide](../../docs/fast-capacity-integrity.md)
states the scope of that model.

The decoder charges every locally fixed source area, including corruption
holes, against a maximum `Q = 2^28`-byte quota before FEC or tag verification.
A failed bootstrap is fatal and cannot initiate another bootstrap. Capacity
geometries with a separate bootstrap add one integrity check; the revised
acoustic-short 1,944-bit single-carrier family carries source with its first
salt and charges that first check as an ordinary source position.
Its locally fixed profile context is `datapump/fast/v5/source-bootstrap/v1`;
SSB's v6 marker revision does not change these source-area widths or counts.

| Family | Minimum charged area | Maximum checks at maximum quota | Conditional union bound |
| --- | ---: | ---: | --- |
| 64,800-bit LDPC | 3,984 bytes | 67,379, including bootstrap | `< 2^-239` |
| All current capacity families, conservative | 16 bytes | `2^24 + 1` | `< 2^-231` |
| First-source short family | 32 bytes | `2^23` | `<= 2^-233` |
| First-source short, keyed rate 2/3 depth one | 64 bytes | `2^22` | `<= 2^-234` |

The 16-byte minimum is attained by the existing keyed 648-bit rate-1/2,
depth-two or 1,296-bit rate-1/2, depth-one profiles. Each supplies 80 usable
information bytes before outer RS; 76 systematic bytes after parity leave
16 ciphertext bytes after its 16-byte IV and 32-byte tag. The revised
1,944-bit rate-1/2 depth-one profile has 116 systematic bytes; reserving its
32-byte header leaves 84 bytes, hence 32 ciphertext bytes. At rate 2/3,
158 systematic bytes leave 126 body bytes and 64 ciphertext bytes.

For each permitted integrity check the model assumes that an incorrect
protected value passes its full tag with conditional probability at most
`2^-256`. The union bound then multiplies by the maximum check count; checks
need not be independent if that conditional premise holds. Canonical fill,
source syntax and completion checks can reject additional cases but do not
increase this bound. No lifetime bound over unlimited newly created decoders
is asserted.

Reproduce the integer accounting without modem simulation:

```python
from fractions import Fraction
Q = 1 << 28
assert Q // 3984 + 1 == 67379
assert Q // 16 + 1 == (1 << 24) + 1
assert Fraction(Q // 16 + 1, 1 << 256) < Fraction(1, 1 << 231)
assert Q // 32 == 1 << 23
assert Q // 64 == 1 << 22
```

Source provenance: `capacity_information_bytes`, `capacity_parity_symbols`,
`ciphertext_bytes`, `source_bytes_per_group` and `StreamDecoder::Impl::cycle`
in [the canonical codec](../../src/fast/codec.cpp); profile admission and
`source_bootstrap_framing` in [the local profile contract](../../include/datapump/fast/profile.hpp).
The first-source contract test covers quota rejection before the first LDPC
decode, fatal first corruption, later charged holes and preserved ordinals.
These are codec acceptance bounds conditional on the stated verification
model. They neither certify a DSP absence event nor resolve the canonical
premature-completion regression in the
[separate quiet investigation](fast-marker-null-screen.md).

Later DSP correction: the geometry-normalized marker criterion passed the
fixed seed-431 canonical continuation controls at 920 and 1,000 baud, including
the echo case that failed the earlier raw cutoff. This updates that specific
regression's status without changing the conditional codec calculation above.
The original failure remains relevant evidence; these bounded controls do not
establish a physical false-completion probability or complete-receiver CPU
capacity.

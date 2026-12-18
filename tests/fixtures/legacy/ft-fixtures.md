# Independent FT8 and FT4 captures

These two raw little-endian signed-16 PCM fixtures have an 8000 Hz mono rate.
They are derived from the WSJT-X sample directory at revision
`967c85a6119110788b0df3782cf796485b2cee14`, fetched on 2026-12-18.
The WSJT-X [license](ft-wsjtx-COPYING) accompanies them. The fixture purpose is
independent interoperability assurance for the native Legacy FT receiver.
Retain them while that decoder is maintained. Replacing either requires
equivalent independent audio coverage and updated provenance.

| Fixture | Original source | Original SHA-256 |
| --- | --- | --- |
| `ft8-wsjtx-210703_133430.s16le` | [FT8 capture](https://github.com/WSJTX/wsjtx/blob/967c85a6119110788b0df3782cf796485b2cee14/samples/FT8/210703_133430.wav) | `9feb99c275770a6618538026da7decc6b09eb6cf63121e5168fa86dcdf00c2f5` |
| `ft4-wsjtx-000000_000002.s16le` | [FT4 capture](https://github.com/WSJTX/wsjtx/blob/967c85a6119110788b0df3782cf796485b2cee14/samples/FT4/000000_000002.wav) | `d9e91fa04ba138a7b9f41b4103823c77ca1c3a9775101f6b14d60935bcd3813b` |

Both originals contain mono signed-16 PCM at 12000 Hz. Conversion uses linear
interpolation at input coordinate `k*12000/8000`, rounds to the nearest integer
with ties to even, and writes 8000 Hz signed-16 samples. No added noise, gain,
frequency shift or selected-signal extraction was applied. The FT8 source is
15 seconds long. The FT4 source contains 72576 input samples, producing 48384
output samples. This offline fixture conversion is independent of the operating
native decoder.

The converted FT8 SHA-256 is
`5b50dcd40910b815095f44287c8f23dfecf5b55aee61f0a66331c3fc00b3b27b`.
The converted FT4 SHA-256 is
`a39fb99ed016686200a0b922370a23f80bb54c4d7a3fa1164030042382570109`.

The regression checks three FT8 messages and six FT4 messages, including
three ARRL RTTY Roundup exchanges. Normal search found eight FT8 and 14 FT4
messages. The first version of the receiver discarded seven CRC-valid FT4
Roundup messages at source unpacking. The receive-only type 3 parser follows
the [WSJT-X field widths and exchange numbering](https://github.com/WSJTX/wsjtx/blob/967c85a6119110788b0df3782cf796485b2cee14/lib/77bit/packjt77.f90).
The historical pass found two additional FT4 messages, `CQ RU W0FRC DM79`
and `W9JA PY2APK RRR`, and no additional FT8 message. These are decoder
observations, not a verified count of transmitting stations. A separate
synthetic type 0.3 codeword checks that a recognized but unsupported format
stays visible at its own frequency without a guessed source message.

The deterministic historical-search regressions combine two native standard
transmitters whose base carriers differ by 3 Hz for FT8 and 5 Hz for FT4.
The weak amplitude is respectively 0.10 and 0.08 times the strong amplitude.
With fixed added Gaussian noise, normal search finds the strong message and
retained-waveform subtraction additionally recovers the weak message. Those
bounded regressions establish a useful overlapping-signal case. They do not
measure communication probability, long-run false-decode rate, propagation
distance, or equivalence to the full WSJT-X receiver.

The waveform tests also check the standard endpoint envelopes directly from
emitted PCM. They place the first ramp on a known 1000 Hz carrier and compare
its peaks with the published raised-cosine amplitudes, then check the trailing
ramp energy. FT8 uses 160 samples at 8000 Hz, or 20 ms. FT4 uses its complete
384-sample R symbol, or 48 ms. The previous 6 ms FT4 taper fails this check even
though ordinary receive/decode tests still pass. The duration follows QEX
2020 p.10 and WSJT-X `gen_ft4wave.f90` at the pinned revision above.

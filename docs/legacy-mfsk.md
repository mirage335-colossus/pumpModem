# Olivia and Contestia profiles

Choose a profile in the Legacy Modem mode selector. **Carrier** is the center
of the occupied audio band. The entire band must fit inside the selected
audio device's usable passband. The bandwidth and number of tones both matter.
The user interface uses tones/bandwidth for Olivia and bandwidth/tones for
Contestia, matching the names requested for this application.

| Profile | Tones | Bandwidth, Hz | Symbols/s | Characters per code block | Code block, seconds |
| --- | ---: | ---: | ---: | ---: | ---: |
| Olivia-4/2k | 4 | 2000 | 500 | 2 | 0.128 |
| Olivia 8/250 | 8 | 250 | 31.25 | 3 | 2.048 |
| Olivia 16/1000 | 16 | 1000 | 62.5 | 4 | 1.024 |
| Olivia 32/1000 | 32 | 1000 | 31.25 | 5 | 2.048 |
| Contestia 125/4 | 4 | 125 | 31.25 | 2 | 1.024 |
| Contestia 250/8 | 8 | 250 | 31.25 | 3 | 1.024 |
| Contestia 500/16 | 16 | 500 | 31.25 | 4 | 1.024 |
| Contestia 1000/32 | 32 | 1000 | 31.25 | 5 | 1.024 |
| Contestia 2000/64 | 64 | 2000 | 31.25 | 6 | 1.024 |

The [ARRL draft specification](https://www.arrl.org/olivia) describes the
Olivia waveform and its scaling. A tone lasts one symbol interval with a
two-symbol raised-cosine envelope. Adjacent pulses overlap, and a random
quarter-turn phase change prevents repeated tones from becoming an
unmodulated carrier. Tone indices use Gray coding. Each character is a
scrambled, interleaved Walsh codeword across 64 symbols.

Contestia uses a 32-symbol codeword and a six-bit character repertoire.
[FLDigi's manual](https://www.w1hkj.org/FldigiHelp/contestia_page.html)
describes the requested profiles and the corresponding speed and robustness
tradeoff. Its shorter codeword changes the correction available on an
impaired path. The retained [MFSK comparison](../_ref/algorithms-matrixModem/Sol-6.2/mfsk-alternatives-practice-and-computation.md)
also warns that different paths, message lengths and noise definitions limit
comparisons between modes. Adding these profiles does not establish a
universal sensitivity ranking.

## Text and signatures

Olivia preserves case and supports the existing extended-byte escape.
Endpoints need the same text encoding for non-ASCII text. Reserved idle
and control bytes remain unavailable for ordinary transmission. All four
Olivia profiles can carry Legacy signatures and public-key announcements.
At narrow bandwidth their coded attachments take appreciably longer to send.

Contestia uppercases letters. It supports digits, spaces, line breaks and
the punctuation between ASCII `!` and `@`. Transmitted LF and CR each become
one on-air carriage-return character, shown as LF in chat. Text outside the
supported repertoire is rejected before transmission. The transmit echo
shows the actual uppercase text. Contestia's repertoire cannot preserve
the mixed-case Legacy signature armor, so its signature controls are disabled.
A checked Signature request must be cleared explicitly before using Contestia.

The native code implements the protocol equations directly. The standard
Contestia scrambler and alphabet were checked against the separately obtained
[pinned FLDigi reference](https://github.com/w1hkj/fldigi/blob/61b97f4133c488063f3de1795c894d22d5032e8a/src/include/jalocha/pj_mfsk.h).
The reference implementation is used only in optional verification tools.

## Reception and validation limits

Reception compares four symbol timing phases using bounded soft symbol
histories. Every character lane must have a strong, distinct Walsh hypothesis.
This prevents a partial onset or a steady tone from becoming a complete
character. The additional profiles transmit four idle code blocks before
and after text to support synchronization. That adds 4.096 to 8.192 seconds
at each end, depending on the profile. Olivia-4/2k keeps its previous eight
short idle blocks. Successful local playback cannot establish remote copy.

Independent transmit recordings from installed FLDigi 4.2.06 cover all eight
added profiles. See the [fixture provenance](../tests/fixtures/legacy/mfsk-fixtures.md).
Tests also cover independently generated tone vectors, arbitrary callback
sizes and sample alignment, a five-hertz carrier mismatch, limited additive
noise, the complete supported repertoire, the Olivia byte escape, pure tones,
silence and shutdown tails. Wrong-family and one-tone-displaced receivers
emitted no text in the focused controls. These controls establish particular
rejection cases rather than a field false-alarm rate.
The same native transmitter was checked through the independent reference
receiver. All three added Olivia messages were exact. Contestia messages
were recovered completely with four-block integration and threshold four,
followed by extra characters at shutdown. The same reference receiver
also produced shutdown extras from its own transmitter. Threshold eight,
which worked for Olivia, suppressed some or all Contestia text. These
observations describe the particular reference settings and require no
receiver-specific changes to the transmitted format.

On 18 December 2026 the expanded native test passed with GCC 14.2.0 at
`-O2` on the local Ryzen 5 PRO 5650U, taking 3.060 seconds wall time and
3.041 seconds user CPU time during concurrent development. The changed
waveform, codec and test also passed AddressSanitizer and
UndefinedBehaviorSanitizer at `-O1`. Leak checking was disabled on this
ptraced host. These checks used no GPU or cloud instance.

These sampled checks do not qualify propagation sensitivity, overlapping
stations, clock drift or every external implementation. Select the exact
mode and refine the carrier when the automatic browser cannot identify it.

A separate bounded comparison used Olivia 32/1000 at 1500 Hz and a repeated
58-byte test exchange. Noise variance was the complete native waveform's
mean sample power divided by the linear S/N ratio. The same waveform,
including its idle blocks, received Gaussian noise from seed 119382, then
two seconds of zero samples. At 0, -5 and -10 dB relative to white noise
across 0-4000 Hz, native Low and Normal both returned the exact text. The
pinned independent receiver recovered the body at all three levels with
four, five and five extra shutdown characters respectively. A fixed
-10 dB native case is retained as a regression. This is a small constructed
comparison, without fading, clock error or a success probability estimate.

## Separating PSK leakage from Contestia

The first expanded browser trial decoded the two intended PSK messages
but also labelled unrelated frequencies as Contestia. The tuned 4-tone
decoder reproduced short strings such as `N:O:` hundreds of hertz away from
a BPSK31 to QPSK31 transition at 1512 Hz. A large Walsh peak relative to
the sum of absolute soft bits can come from tiny signed differences between
almost equal tone powers.

An initial guard tightened confidence whenever the matched tone energy
divided by symbol period in samples and summed input-window energy fell
below `1e-7`. It still produced extras near 3101 Hz and lost the beginning
of a genuine weak transmission near 1144 Hz. The receiver instead checks
the average absolute normalized soft bit *before* Walsh normalization
for 4-tone Contestia. The floor of 0.30 rejects low-support matches in
this regression without depending on unrelated full-band input power.
It is an empirical rejection rule. It can discard useful weak blocks.

Shorter Contestia blocks also gave isolated false characters on independent
FLDigi BPSK31 and BPSK125 recordings, including the 8-tone and 32-tone
profiles. Contestia now holds the first valid block until another valid
block arrives one block interval later, within half a symbol. The same
requirement applies to blind Olivia acquisition. Idle blocks count. Once
confirmed, the receiver releases held data in order, including the first
characters. An isolated block at a late join can be lost. Explicitly tuned
Olivia keeps its existing acquisition latency.

The regression superposes a real 4-tone message on successive PSK signals
at 1512 Hz. It tests four receive centers, 1087.52, 1143.54, 2167.97 and
3101 Hz, with desired waveform amplitude factors 0.001 and 0.0001.
All eight mixtures returned the full body once, without the original
false tail. PSK-only controls returned no text. The desired and competing
signals are spectrally separated, noiseless software waveforms. These
amplitude factors do not describe an in-band S/N threshold or a radio's
dynamic range.

A subsequent independent Olivia 16/1000 onset also generated `^5/;` from
a 4-tone Contestia listener at 1067.6 Hz. The first apparent block ended at
sample 20864, only 4864 samples after the fixture's leading quiet. Normalized
Walsh confidence was 0.753, but too few symbols supported that decision.
For each lane with soft values x the fraction of effective observations
is `sum(abs(x))^2 / (32 * sum(x^2))`. Equal nonzero weights on k symbols
and zeros elsewhere give k/32. This block had fractions 0.448 and 0.423.
Four-tone Contestia now requires at least half a block of effective support
in each lane during acquisition. This rejects partial onsets but can also
delay acquisition during a deep fade. Both 1067.58 and 1067.60 Hz are
regression cases. The statistic measures weight concentration, without
assuming independent errors or proving a message genuine.

## Automatic discovery

The search shares current and averaged spectra for all nine profiles. A
16-frame average is recomputed from positive powers after every hop. A
rolling sum with subtraction risks leaving residual power after a loud
signal disappears. Only four unconfirmed tracks per profile are retained.
A recently observed guess can keep collecting evidence for three hops
before another guess in the same mode replaces it. The search considers
up to 32 MFSK proposals per observation, subject to the common 48-track
limit. Reaching that overall capacity, including a forced eviction,
latches a visible warning. A track that has produced text is protected
from speculative eviction.

New receivers replay at most six seconds in small increments, recording
observation time during replay. This prevents an older alphabet from
appearing current when the other alphabet begins using the same tones.
Competing decoders within half a tone of the same grid cannot each publish
the same transmission. Tests switch immediately between Olivia 8/250 and
Contestia 250/8 in both directions. An earlier attempt dropped the first
C in `CQ SECOND 73` because it suppressed the new alphabet before testing
whether the previous decoder was still active.

The blind regression also covers all eight independent files and six
mixed cases. The native signal at 1821.3 Hz sends `CQ ALPHA 73`. A
BPSK31 signal at 495.7 Hz enters two seconds later at amplitude factor
0.6 and sends `CQ BRAVO 42`. Early searches missed or truncated the PSK
message in four mixtures. The current receiver returned both complete
messages once in each mixture. These are separated synthetic carriers
with distinct start times. Co-channel mixtures remain unqualified.

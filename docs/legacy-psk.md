# PSK31 sample compatibility

The audio embedded in the [Wikipedia PSK31 article](https://en.wikipedia.org/wiki/PSK31)
is **QPSK31**. Select QPSK31 or click its decoded waterfall label. The carrier
in this recording is approximately 1006.6 Hz. BPSK31 uses a different phase
alphabet and cannot decode that coded transmission. The sample produces
`Welcome to Wikipedia, the free encyclopedia that anyone can edit.`

The two variants share 31.25 symbols per second and varicode. QPSK31 applies
the standard five-bit convolutional code before differential quarter-turn
modulation. Its native receiver uses soft phase distances and 16 trellis
states with 32 symbols of traceback, which adds about one second of decoding
delay. Reception compares both sideband polarities against the code and
waits for a consistent path before displaying characters. The transmitter
sends coded-zero tail symbols so the receiver can finish the last character.
The [ARRL specification](https://www.arrl.org/psk31-spec) and
[ITU-R M.2034-0](https://www.itu.int/rec/R-REC-M.2034-0-201211-I/en)
define the modulation and coding. Coding benefits depend on the channel.
The ARRL discussion records cases where QPSK improves a burst-impaired path
and cases where BPSK performs better under weak Gaussian-noise reception.
No universal power or throughput gain follows from this compatibility fix.

The browser tests both variants against their shared idle preamble. During
ongoing QPSK text it uses the fourth-harmonic carrier line, sharing one FFT
per observation across all QPSK hypotheses and reusing the existing transform
workspace. At exactly 1000, 2000 and 3000 Hz the fourth harmonic folds to DC
or Nyquist. Three additional narrow proposals use the original spectrum
and require the same native code checks. A carrier-concentration veto could
also reject legitimate ongoing QPSK at 1500 Hz. The coded receiver now
tests quarter-turn evidence directly. A coded postamble can resemble another baud's idle. A decoder
that has just produced text keeps its track while its delayed characters
finish. Search admission remains bounded. Fourth-power acquisition is more
vulnerable to noise and interacting signals than tuned decoding, so a missing
annotation does not establish a quiet channel.

A previously admitted BPSK31 decoder could suppress QPSK31 at the same
frequency and vice versa. A returning shared idle now rearms both candidates
after output stops, replaying only the retained portion after the last
published text. Both directions passed with zero, 0.25 and one second of
silence between transmitted waveforms. Additional late joins recovered the
native message suffix at all four frequencies above.

Long printable signed records exposed a different failure. Some legal
quarter-turns had a positive real projection and were counted as a steady
carrier. Four of 18 clean QPSK31 records lost characters before the
correction. The receiver now compares the real projection with the absolute
imaginary projection to recognize an actual hold. Four short deterministic
reproductions passed after the fix, as did another 18 fresh records.
The two batches used different randomized signatures. A fixed regression
reproduces the five-character loss independently of key generation.

## Simultaneous PSK preambles

Squaring a sum of signals produces cross terms between stations. An
individual doubled carrier can be hard to find even without noise. The
browser now also checks the original shared FFT for strong pairs of idle
tones one symbol rate apart. Each additional pair must match that spacing
within 0.35 Hz. The weaker peak must exceed half the stronger peak's power
and 0.5% of the largest spectral peak's power (about 23 dB down). The sum
of the powers within 3 Hz of the two peaks must exceed 90% of the power
within two symbol rates of their midpoint. These empirical limits apply
only to the additional path. The doubled-carrier and 2 kHz fold paths
remain available, as do the half-symbol phase and native decoder checks.

With Normal squelch, 16 native BPSK31 stations beginning within 200 ms of
one another, equally spaced by 232.5 Hz from 163 Hz, originally gave seven
exact messages. The additional search recovered all 16. Limiting the scan
to the first 16 pairs then gave 16/20 and 16/18 complete messages, plus
two and one unrelated outputs respectively, in denser cases. The browser
now tries up to 24 additional pairs, rotating through larger lists. BPSK31
and QPSK31 can both need the same idle pair. The common bound remains 48
decoders. The two denser checks gave 20/20 and 18/18 with no extras. These
examples do not establish reception of 48 stations.

Separate mixtures used staggered native transmissions at amplitude factors
0.032 to 0.052, with up to 3.9 Hz of displacement from a regular grid.
The 16- and 12-station BPSK31 cases, ten BPSK63 stations and six BPSK125
stations initially yielded 1, 4, 1 and 5 exact messages. The additional
search recovered all four sets without extra text, both for float samples
and for the same samples rounded to multiples of 1/4096. The two versions
share the same signals. No fading, external noise or clock drift was added.

Pairs of Morse senders can resemble PSK idle tones. Two native CW senders
at 1447.65 and 1572.65 Hz both decoded exactly with aligned starts and
with a 425 ms delay on the second sender. At 31.25 and 62.5 Hz separation
neither timing gave both complete messages. The output was unchanged in
all six cases with the new PSK route enabled. See the separate
[Morse interference trials](legacy-morse.md#independent-recording-and-overlapping-stations).

## Rejecting hopping tones

An early automatic search printed false BPSK31 from the independent
Contestia 125/4 recording at about 1539 Hz. The ordinary doubled carrier
and character checks accepted the false track. A carrier displaced by
one quarter of a tone spacing accumulates a quarter turn per symbol,
so that quarter-turn changes from the transmitter can appear as binary
phase reversals at symbol boundaries. The [JPL discussion of modulation
classification](https://descanso.jpl.nasa.gov/monograph/series9/Descanso9_09_rev.pdf)
describes related ambiguities of finite symbol observations under unknown
carrier phase. Its PSK analysis does not calibrate this MFSK rejection rule.

The browser mixes a 4096-sample observation to the proposed carrier,
sums complex samples over each half-symbol to obtain values z and checks
`abs(sum(z*z))/sum(abs(z)^2)`. A fixed binary phase axis gives one in
the ideal case. For the false track near 1539 Hz the measured statistic
at first publication was 0.959 with full symbols and 0.082 with half
symbols. The independent FLDigi BPSK31 control gave approximately one
for both. The empirical half-symbol threshold of 0.55 applies to BPSK
proposals. Drift, noise and overlapping stations can reduce the value
for genuine BPSK. An adjacent-band power check alone still accepted the
false track. These observations give neither a universal rejection rate
nor a threshold for tuned PSK reception.

## Distant carrier leakage

One live controller test verified a clean BPSK125 message transmitted
at 2731.4 Hz but its displayed attachment contained an extra `e` at byte
294. The original randomized signature was ephemeral. The display trace
established the insertion but did not isolate its source. Four subsequent
trials instrumented by source did not repeat it.

A deterministic test separately reproduced spurious tuned characters
on the same two frequencies. The station sends a signed-style prefix,
720 printable characters and a line break. With `mt19937` seed 49531
and successive groups of 720 draws modulo 64, cases 11 and 17 (zero based)
opened a BPSK125 receiver at 1500 Hz. One emitted spaces and the other
included an `e`. A receiver at the station frequency copied both exactly.
The regression retains these cases. They demonstrate one mechanism that
can insert characters into a shared transcript.

The rectangular half-symbol integrator passes some distant energy.
Such leakage can appear coherent at the symbol clock while rotating
rapidly within a symbol. For BPSK acquisition the smoothed real part of
the product of a complex sample and the conjugate of its predecessor at
16 samples per symbol must be positive. Each new product has weight 0.02.
This check avoids setting a minimum power relative to the entire passband.
It can still be affected by adjacent interference. Both matched and
distant receivers were replayed over 48 cases. Matched messages remained
exact and no distant text appeared after the change.

An independent presentation fix keeps concurrent records separated by
local receive identity. This matters even with perfect demodulation when
both stations are genuine. The interleaving regression verifies that the
ordinary and expanded display filters retain both messages intact.

## Independent recording

The maintained fixture is
[`qpsk31-wikipedia-44100.s16le`](../tests/fixtures/legacy/qpsk31-wikipedia-44100.s16le).
It derives from [Qpsk31wiki.wav by Whateverowo](https://commons.wikimedia.org/wiki/File:Qpsk31wiki.wav),
dated 16 September 2023, downloaded on 18 December 2026. The audio is licensed
under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
Attribution and the same license apply to this transformed recording.
Retain it while the reported interoperability regression is maintained.
The [fixture attribution notice](../tests/fixtures/legacy/WIKIMEDIA.md)
also records the license and conversion details.

The original is 735572 stereo frames at 44100 Hz with signed 32-bit PCM,
lasting about 16.68 seconds. Its SHA-256 is
`ef16146cced19f806adb4d4728efb81fe93d3230921fbeb8d2c6260c97d971a3`.
The fixture preserves every frame at the original rate, averages the two
channels, rounds to signed 16-bit PCM with ties to even and saturates to its
representable range. It has no gain adjustment, filtering, frequency shift,
timing change or added noise. Its SHA-256 is
`975a2bd8ee26076b9cddbbe2bdc93815a53c0ecb47b7946da4684d1416fed0db`.

Tests convert that recording through the application's native 44100-to-8000
Hz capture resampler, using uneven input blocks. Before this change, a tuned
BPSK receiver emitted no text from it. The QPSK receiver and automatic browser
now recover all 65 bytes. Additional regressions use independent published
phase rotations, both sideband polarities, an ongoing-message join, off-grid
carriers, postamble completion, noise-only input and the retained independent
FLDigi BPSK recordings. A second temporary recording from installed FLDigi
4.2.06 also decoded its complete 27-byte text through the native QPSK receiver.
Those are sampled interoperability checks. They do not qualify an acoustic
path, radio sensitivity or every QPSK31 implementation.

In a separate local playback on 18 December 2026 the same fixture was sent
through the laptop speaker at application gain 0.12 and received through
its internal microphone. The tuned 1006.6 Hz receiver and the independent
waterfall track (rounded to 1007 Hz) both produced the complete sentence.
The 8000 Hz session received 160600 samples including surrounding room
audio, with absolute peak 0.488495. No microphone audio was saved. This
single playback used the laptop and device settings in the
[Morse checks](legacy-morse.md#checks-on-18-december-2026).

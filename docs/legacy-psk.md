# Legacy PSK interoperability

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

## QPSK63 and QPSK125

QPSK63 uses 62.5 symbols/s and QPSK125 uses 125 symbols/s. They use the
same varicode, K=5 rate-1/2 convolutional code and differential phase
mapping as QPSK31. The symbol durations are respectively 128 and 64 samples
at 8000 Hz. [FLDigi's PSK implementation](https://github.com/w1hkj/fldigi/blob/master/src/psk/psk.cxx)
configures those durations and the common code. The native implementation
scales its existing equations without incorporating FLDigi source.
The 32-symbol traceback contributes 512 ms at QPSK63 and 256 ms at QPSK125.
Both modes support Legacy signed text and use the usual coded-zero tail.
The native duration estimate includes that tail, both idle intervals and
the exact varicode length of every byte.

The browser proposes both alphabets at each of the three rates from the
shared idle pairs. One fourth-power transform supplies ongoing QPSK carrier
proposals for all rates. Each retains its own symbol clock and code checks.
The 1, 2 and 3 kHz fold controls and same-frequency BPSK/QPSK changes
exercise all three rates. A list entry for an unsupported rate never becomes
a successful decode merely because another decoder copied the signal.

The [independent QPSK captures](../tests/fixtures/legacy/qpsk-fast-fixtures.md)
from installed FLDigi 4.2.06 return the exact 27-byte test message through
the tuned receivers and automatic browser. Independent phase vectors check
both sideband polarities and small tuning errors. These sampled controls
establish reception for their recorded geometry. A reciprocal attempt with
FLDigi as receiver crashed even on its own recording. That test did not
establish external reception of Data Pump's transmissions. These checks
do not measure radio sensitivity or fading-channel coding gain. The
[FLDigi mode guidance](https://www.w1hkj.org/FldigiHelp/psk_page.html)
notes QPSK's lack of an interleaver and its limited burst-error protection.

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

## Rejecting an incorrect symbol rate

A signed-style BPSK125 signal at the selected BPSK31 carrier also exposed
an error within the tuned decoder. Independent review reproduced 192
unwanted bytes from a 905-byte record at 1500 Hz, with further failures
at 562.5 and 437.5 Hz. The correct BPSK125 browser observation remained
complete. A pre-decimation frequency guard alone cannot distinguish those
same-carrier rates.

Each native PSK receiver now maintains sixteen slow envelope-power averages
at its trial symbol phases. New observations have weight 0.02. Once per
trial symbol it measures the fundamental, second and fourth harmonics of
that power profile. Acquisition needs four consecutive observations whose
fundamental exceeds 4% of total phase-bin power and four times the sum of
the second and fourth harmonic magnitudes. Character decisions also require
that clock support. After BPSK locks, its fundamental/total-power floor
falls to 1.5%, while the harmonic comparison remains unchanged. A faster
symbol rate can leave a repeated pattern in
these higher harmonics. A keyed Morse carrier lacks the persistent envelope
line expected of the trial PSK clock. These thresholds are empirical and
can reject reception with distorted pulse shaping or inadequate local S/N.
They add no condition on total audio-band power.

Independent review found that applying the 4% floor throughout BPSK
reception lost part of a legal sparse-transition message. Of 38 repeated
exclamation marks after `CQ `, BPSK31, BPSK63 and BPSK125 retained only
15, 16 and 17. Exclamation has nine consecutive one bits followed by two
zero delimiter bits, giving a weaker clock line than mixed text. Locked
continuation now uses the lower floor above. The retained regression
recovers all 38 marks at all six PSK profiles. The original mismatched-rate
and distant-carrier checks remain silent with this hysteresis.

[Gardner's introduction](https://cyclostationarity.com/wp-content/uploads/2021/08/An-Introduction-to-Cyclostationary-Signals.pdf)
explains how nonlinear operations reveal periodic statistical structure. It
also gives a rectangular-pulse example whose square has no nonzero clock
line. The measured clock shape therefore depends on pulse shaping.
[Zhu et al., IEICE, June 2026](https://doi.org/10.1587/transfun.2025EAP1157)
address envelope-spectrum ambiguity using an adaptive deconvolution method.
Their comparisons use root-raised-cosine QPSK, including 500–1000-symbol
observations, and show that multipath and pink noise can weaken or confuse
the relevant lines. Those experiments do not set the native thresholds.
A longer deconvolution-based estimator merits reconsideration if independent
impaired-path tests expose useful receptions rejected by this smaller check,
with its additional computational cost included.

The three-carrier reproduction then emitted no BPSK31 text at eleven
selected offsets per carrier, including the exact source frequency. The
maintained tuned regression also checks BPSK63 against the faster waveform.
A new QPSK125 hypothesis had displaced an independent BPSK31 station at
2500 Hz with garbage. With the clock check the BPSK125 signal at 1500 Hz
and the 14 dB weaker BPSK31 neighbor are both exact. Controls at 1800 and
2100 Hz remain exact. Neighbors at 1650 and 1750 Hz remain undetected as in
the preceding implementation. The retained overlapping CW recording again
publishes only Morse observations while preserving its required fragments.

A coded postamble can also leave one unadmitted space in a BPSK candidate.
The browser drops pending whitespace after more than half a second without
new text when another idle preamble is observed. Continuous leading line
breaks remain visible. Tests change between both alphabets at every rate,
with zero, 250 ms and one-second gaps, and preserve all message bytes.

A matched independent-file holdout used the two FLDigi recordings, receiver
frequency 1501.25 Hz, Gaussian generator seed 3812, and the same samples
before and after the clock check. Input was converted with the fixture's
32760 scale, multiplied by the listed gain, then given the listed noise
standard deviation. Results were unchanged in these six cases.

| Gain | Noise standard deviation | QPSK63 | QPSK125 |
| ---: | ---: | --- | --- |
| 0.1 | 0.02 | Exact 27 bytes | Exact 27 bytes |
| 0.03 | 0.015 | Exact 27 bytes | No text |
| 0.015 | 0.015 | No text | No text |

No fading or clock drift was added. Reusing each recording and noise seed
supports the comparison, without providing independent success trials.

## Pre-decimation frequency support

A 1,586-byte signed-style BPSK125 waveform at 928.62 Hz also opened a
BPSK31 browser track at 62.5025 Hz. That false track emitted 236 bytes
while the correct track copied the complete record. The fixed seed is
11474, with 1,400 draws modulo 64 from the printable signature alphabet
and a marker every 128 draws. This uses authentication-like text without
consulting the intended message during reception.

The half-symbol rectangular integrator passes distant sidelobes. Sampling
its output at a sixteenth of a symbol can alias a remote residual into a
plausible BPSK clock. The receiver now additionally compares adjacent
complex integrator outputs at the original 8000 Hz. It exponentially
averages their real correlation and the mean of their two powers, giving
each observation weight 0.002. Before BPSK clock acquisition, correlation
must exceed 0.90 times that mean power. The earlier decimated phase check
still applies. This is an empirical frequency-support guard.

The false low-frequency track disappeared in this case and seven other
carrier/record checks while each intended message remained exact. Adding
an independent BPSK31 station at 287.35 Hz, starting three seconds later
at amplitude factor 0.2, recovered both messages exactly without extra
tracks. An initial amplitude-factor-0.05 control gave incomplete BPSK31
copy before this correction and no complete copy after it. That noiseless
near–far observation supplies no minimum-S/N claim. The guard can still
reject a wanted signal whose integrator output is dominated by a stronger
remote signal. Separate stations retain their own acquisition and text records.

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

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

## Independent recording

The maintained fixture is
[`qpsk31-wikipedia-44100.s16le`](../tests/fixtures/legacy/qpsk31-wikipedia-44100.s16le).
It derives from [Qpsk31wiki.wav by Whateverowo](https://commons.wikimedia.org/wiki/File:Qpsk31wiki.wav),
dated 16 September 2023, downloaded on 18 December 2026. The audio is licensed
under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
Attribution and the same license apply to this transformed recording.
Retain it while the reported interoperability regression is maintained.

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

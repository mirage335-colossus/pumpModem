# Strong WSPR signals in the Legacy waterfall

A WSPR transmission uses four closely spaced tones. For example, the
[SIW LowFER schedule](https://lwca.net/mb/msg/13704.htm) lists WSPR-15,
Opera-32 and visual Morse on 185.185 kHz. Check the current station
schedule. A published schedule does not guarantee that a station is on air.

Use an SSB audio beat within 80–3900 Hz, leaving passband margin for all
four tones. Both sidebands are recognized. The displayed frequency is
the measured center of the four-tone channel at the middle of the
observation, in audio Hz. The receiver uses the capture sample timeline.
It does not require a synchronized system clock.

* **WSPR-2 sync only** or **WSPR-15 sync only** is an early activity
  indication based on the first 64 sync symbols, after roughly 44 or
  350 seconds of reception. An incomplete frame or damaged data can leave
  only this indication. A constant carrier can also appear earlier as a
  generic [slow-carrier observation](legacy-lowfer.md).
* A full standard type 1 label such as **WSPR-15 K3SIW EN51 30 dBm**
  gives the decoded callsign, four-character locator and stated power.
  Reception needs roughly 111 seconds for WSPR-2 or 885 seconds for
  WSPR-15. Reception starting partway through a frame may need to wait
  for the next transmission. Compound or hashed messages can trigger a
  coded-frame indication without a callsign.
* WSPR has forward error correction but no payload CRC or station
  authentication. An apparently valid label can be wrong. These are
  receive-only observations for listening before talking. A payload can
  be recovered through the code even when some symbols are missing.
  These reports never
  authorize a clock adjustment, select a transmit mode or establish trust.
  A blank waterfall does not establish that a channel is idle.

## Signal and computation

The [WSJT-X guide](https://wsjtx.github.io/wsjtx/guide-full.html),
[WSPR coding notes](https://swharden.com/software/FSKview/wspr/) and
[QRP Labs 3.07 §3.13](https://www.qrp-labs.com/images/ultimate3/operation3.07.pdf#page=30)
describe the ordinary message, channel coding and slower mode. Both
formats use 162 symbols with the same public sync sequence and a
constraint-length 32, rate 1/2 convolutional code. The four tones are
spaced by 12000/8192 Hz or 12000/65536 Hz respectively. Symbol duration
is the reciprocal of spacing.

The receiver reuses the two [LowFER](legacy-lowfer.md) Hann spectra at
4096 and 65536 samples. The hops of 1024 and 8192 samples at 8000 Hz
each give exactly 16/3 observations per symbol. There is no extra FFT,
raw-audio archive, UTC-slot search or external decoder process. It keeps
864 peak sets per rate and at most 12 strong peaks per set. It fits a
straight-line frequency track using either of two pairs of sync-constrained
observations inside the frame. It chooses the strongest peak in the resulting channel before
checking that symbol's sync parity. At least three observations of each
tone are required. Up to three of 64 or ten of 162 sync observations
can be missing or incorrect, including unobserved edge symbols. The newest
measured peak supplies the last symbol one hop before the expected center.
The 0.40-spacing residual gate and maximum slope of 0.025 spacings per
symbol are engineering choices for strong signals.

Full decoding reverses the public interleaver and uses a beam of at most
32 candidate paths. The final 31 inputs are constrained to zero. An
ambiguous minimum or more than six mismatches in the non-erased coded
data yields no payload. This limited search can miss weak, drifting or
overlapping transmissions. The retained [WSPR drift census](../_appraisal/oscillator/Fable-5.2/wspr-drift/README.md)
and [oscillator review](../_ref/oscillator/Fable-5.2/40-statistics-standards-and-search-practice.md#what-the-wspr-decoder-does-and-what-the-network-data-show)
show why a decoder's drift limit cannot establish a physical stability
bound. They report WSPR-2, with selection effects from successful decodes.
A [2026 WSPR station-density study](https://doi.org/10.3389/fspas.2026.1946062)
also identifies sampling and geometry biases in network observations.
Neither source qualifies sensitivity or timing for the local WSPR-15 path.

## Checks on 18 December 2026

The independent reference was Debian WSJT-X `2.7.0+repack-1` for amd64.
The stock `wsprcode` executable had SHA-256
`2f49aabd805d1afe49144a3618f050cd40f32cbed73e7a3b60dbbc28d1bd9689`.
The test retains the channel symbols for the three input messages
`K1ABC FN42 37`, `K3SIW EN51 30` and `G4JNT IO90 23`. These are test
vectors generated with the public protocol, with no external executable
or copied implementation in the application.

* Synthetic continuous-phase audio at 8 kHz used a 0.3 peak sinusoid and
  Gaussian noise of standard deviation 0.018, delivered in 1237-sample
  callbacks. A WSPR-2 signal at 1152.72 Hz with +1.9 Hz total drift
  and an inverted WSPR-15 signal at 1537.29 Hz with −0.21 Hz total drift
  each produced one sync label and one exact message. The first test
  incorrectly compared the early label with the full-frame midpoint.
  With the positive drift, the two observed centers were 1152.14 and
  1152.70 Hz. The test now compares each with its own physical midpoint.
* A separate peak-level test recovered two overlapping stations on
  different carriers, including two flipped coded bits and a reversed
  sideband. A heavily damaged data sequence with intact sync yielded
  only the sync label. Constant, alternating and unrelated four-tone
  peaks yielded no WSPR report.
* The first acquisition used one anchor pair. Independent review showed
  that erasing symbol 5 lost both labels, 58 lost the early label and
  156 lost the payload. The second pair removes this single-symbol
  dependency. Both rates recovered both labels with any one of positions
  5, 7, 56, 58, 154 or 156 missing in the K1ABC peak fixture. Positions
  are zero based. Losing one anchor from each pair can still prevent a fit.
* The optimized native check covering both waveforms and the peak tests
  took 12.5 seconds wall time locally. This includes synthetic generation
  and the shared LowFER front end. It is not a complete receiver capacity
  measurement. No over-the-air WSPR recording or physical IC-7100 capture
  was qualified.
* An independent eight-station synthetic WSPR-2 test recovered the two
  pairs at 8 and 10 Hz separation and two isolated controls. Both stations
  of the 6.4 Hz pair were missed. No incorrect payload appeared. This
  geometry illustrates a near-neighbor limit, without establishing a
  universal minimum channel spacing.

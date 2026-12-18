# Legacy LowFER observations

The Legacy monitor recognizes slow on/off Morse (**QRSS**), frequency-shifted
slow Morse (**FSK/CW**), and equal-element dual-frequency Morse (**DFCW**).
Decoded observations appear on the waterfall. They are unauthenticated
observations, and do not select a chat transmitter. Ordinary Morse and the
supported PSK modes continue through their existing receivers.

The same spectral peaks also feed the [WSPR receiver](legacy-wspr.md).
Each short-aperture carrier gate feeds the [Opera-32 receiver](legacy-opera.md),
including quiet observations. These decoders have their own format checks.

The [ARRL LF guide](https://www.arrl.org/lf-low-frequency) distinguishes
LowFER activity around 160–190 kHz from the amateur LF allocations.
The [LWCA beacon list](https://www.lwca.net/sitepage/part15/beacons.html)
and [March 2026 listener report](https://www.lwca.net/mb/msg/14971.htm)
provide operating context. Listings and station schedules can change. The
monitor analyzes audio between approximately 80 and 3900 Hz. It has no RF
identity information and applies the same signal tests on other bands.

## Read the labels

* `QRSS3 CQ` indicates recovered Morse with an estimated three-second dot.
  QRSS keeps ordinary one-dot and three-dot marks and one-, three- and
  seven-dot gaps. The decoder requires both dot and dash evidence. A series
  of equal isolated marks cannot establish whether each is an E or a T.
* `FSK/CW3 high=key CQ` indicates ordinary Morse timing with a rest carrier
  between marks. The label names the keyed frequency in the received audio.
* `DFCW3 high=dash CQ` indicates equal-duration marks whose tone determines
  dot or dash. This receiver supports the common gapped form, with about
  one third of a mark between elements, one mark between letters and a
  longer word gap. Gapless DFCW is outside its text-decoding coverage.
* `high=dot` or `low=key` gives the alternative polarity where applicable.
  Both readings are shown when their Morse sequences differ. Unknown
  sequences are shown as `_` on the waterfall. LSB reception can reverse the audio polarity.
* `Slow carrier - unclassified` and `Slow keyed carrier - unclassified`
  establish measured activity. They provide no recovered text or format
  identification. Generic notices need current energy or a just-completed
  mark, and are limited to one per 250 Hz audio band per minute, with at
  least two seconds between notices globally. Decoded text bypasses this
  generic-activity limit.

[ON7YD's operating guidance](https://www.qsl.net/on7yd/136narro_old.htm)
describes three-second dots, 2–5 Hz DFCW separation, and much slower
sub-Hz experiments. The [QRP Labs Ultimate3 manual, sections 3.1–3.3](https://www.qrp-labs.com/images/ultimate3/operation3.04.pdf)
specifies the distinction between FSK/CW and DFCW. It also warns that fading
interfering carriers can resemble QRSS. These formats have no message
checksum or station authentication. A plausible Morse string is not proof
of a particular beacon or operator.

## Bounded native processing

Three Hann-window spectra share one PCM ring and one transform workspace
across all slow-carrier hypotheses. The sample rate is 8000 Hz.

| Aperture | Update interval | Bin spacing | Minimum fitted dot | Two-tone search separation |
| --- | --- | --- | --- | --- |
| 0.512 s | 0.128 s | 1.953125 Hz | 0.75 s | 3–12 Hz |
| 1.024 s | 0.256 s | 0.9765625 Hz | 2 s | 1.5–3.5 Hz |
| 8.192 s | 1.024 s | 0.1220703125 Hz | 20 s | 0.25–1.6 Hz |

Each aperture admits at most 16 tone tracks, with 128 completed marks per
track. There are at most 120 two-tone combinations in an aperture. PCM
storage is fixed at 65,536 floats. Text labels keep at most 48 characters
per polarity. Repeated text from different apertures is coalesced. A long
observed pause permits acquisition of a new dot clock. Missing input resets
the decoder through the shared monitor's continuity handling.
Carrier ownership with a recent train of plausible Opera-32 marks and
gaps survives its ordinary 16.384-second gap. This uses an 18-second grace
for those candidates, while other speculative tracks remain replaceable.

Acquisition compares a peak with a median spectral background, neighboring
power and the estimated tone level. The numerical thresholds are empirical
guards. They do not establish a field false-alarm rate or a universal
sensitivity. Strong interference, drift, fading, short messages, slow
keying with unusual spacing and the track limit can hide a station.
Unlabelled spectrum still requires operator attention before transmission.

The [retained Morse window study](../_ref/decoder-Morse_code/Astra-6.3/12-window-selectivity.md)
explains why overlapping observations cannot be counted as independent
confirmations. Houston's [2025 study of a narrowband detection pipeline](https://www.sciencedirect.com/science/article/pii/S0094576525005259)
examines sensitivity losses from normalization and averaging under drift.
Its astronomical observing geometry does not qualify LF reception here.
The [2026 adaptive-threshold study](https://www.mdpi.com/1424-8220/26/14/4468)
derives a threshold under an additive white Gaussian noise assumption.
Its measured detection and throughput results concern a separate SDR
system. This receiver's median threshold is not a calibrated CFAR result.

## Validation and limits

The native tests use independently specified mark durations and tones,
without Data Pump's transmit encoder. They cover QRSS at 1, 3, 10 and
30 seconds per dot, DFCW at 3, 10 and 30 seconds including 0.5 Hz separation,
FSK/CW, polarity reversal, irregular callback sizes, added Gaussian noise,
two nearby simultaneous QRSS senders, and a later change of sending speed.
Silence, white noise, ordinary-speed Morse, steady carriers, irregular
keying, FSK without Morse gaps and nonfinite samples are negative controls.
These sampled cases do not qualify every dot length in the search bounds.
A separate three-second-dot check recovers `CQ` at 733.27 Hz with peak
amplitude 0.03 and Gaussian noise standard deviation 0.1, using seed 731992.
During a mark the nominal input power ratio is `0.03^2 / (2 * 0.1^2)`,
about −13.47 dB relative to white noise across 0–4000 Hz. It uses one
constructed waveform without fading, drift or a success-rate estimate.

An early close-carrier check recovered one of two simultaneous QRSS messages
at 4.2 Hz separation. The 1.024-second aperture now participates in slow
Morse decoding, with confirmation shared only through observed labels.
The initial single-peak concentration rule was also relaxed for the two
shorter apertures. The longer aperture retains its stricter concentration
rule. A later 0.5 Hz DFCW trial exposed transient sidelobes filling its
track slots. A substantially stronger new peak can now replace a weaker
unconfirmed track even while that track is recent.

Independent review found that three completed one-second marks caused
generic notices to recur during subsequent silence. The regression now
requires one notice across the full three-mark signal and 91 seconds of
following quiet. A separate 13-line signal between 880 and 1100 Hz checks
the generic-activity limit across 216.6 seconds.

A separate review exposed a stale gain reference. A 128 ms gate-state
test used 100 observations at power 1, eight quiet observations, then
constant power 1/9, 1/25 or 1/100 above background `1e-9`. Reception stayed
closed for approximately 616, 1924 and 3698 seconds respectively. An actual
Opera handoff with a 3:1 amplitude drop also failed. Three consecutive
matched peaks above 40 times the background, stable within 15%, now restart
the level and timing state. The gate reopens after 256 ms in those direct
tests. The two earlier observed peaks are replayed into the fresh Opera
owner so delayed confirmation preserves their onset. This restart can
discard an incomplete frame during a substantial gain change.

The matched 2204-second, 8000 Hz Opera replay then recovered each of four
`K3SIW` observations exactly once, within 0.04 Hz. It covers a one-second
gap, a gapless transition, a 3:1 amplitude reduction with a one-second gap,
and a signal without a preceding carrier. Before the repairs only the
first and last cases passed. The first repair preserved the gapless case
but still lost the lower-amplitude case. The final backfill passed all
four, with no unrelated decoded messages. The separate retained Opera
regression preserves the original gain-drop failure.

On 18 December 2026 the complete slow-mode test, linked to the real WSPR
and Opera implementations, passed with GCC 14.2.0 at `-O2` on the local
Ryzen 5 PRO 5650U in 24.16 seconds before the three new gain cases. The
expanded test passed with libstdc++ assertions enabled in 37.15 seconds.
The changed native implementation, including WSPR and Opera, also passed
AddressSanitizer and UndefinedBehaviorSanitizer with assertions enabled.
Leak detection was disabled on the ptraced host.
A separate timing pass before the gain repair pushed two
216-second synthetic streams through that same compiled front end in
2048-sample blocks. Sixteen separated steady tones took 0.00413 wall seconds
per audio second, with 2.79 ms at the 95th percentile and a 3.38 ms maximum
push. Sixteen closely spaced keyed tones took 0.00498 s/s, with 3.14 ms at
the 95th percentile and a 4.51 ms maximum. Input generation and the other
Legacy monitor decoders were excluded. These checks used one local CPU
thread and no cloud instance. They do not qualify the complete receiver's
service under all simultaneous modes or a busier input.

The [January 2026 operating report from K3SIW](https://www.lwca.net/mb/msg/14591.htm)
documents use of WSPR-15 and Opera-32, earlier experiments with WOLF and
EbNaut, and a proposal to use FST4 or FST4W. It provides no evidence of
regular FST4W transmission on LowFER. Reports from one station cannot
establish the absence of another mode. Revisit those formats when a
transmission schedule or a recording establishes current use.
The current scope excludes payload decoding of FST4/FST4W, WOLF, EbNaut,
Jason, Hellschreiber and arbitrary telemetry. The [WOLF description](https://www.qsl.net/dl4yhf/wolf/wolf_info.html)
documents why its reference sequence and coded messages require a dedicated
receiver. Unclassified activity can accompany such transmissions, but its
absence does not establish an idle channel. No off-air LowFER recording,
IC-7100 RF path or very weak propagation path has been qualified by these
constructed checks.

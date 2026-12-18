# Legacy squelch signaling observations

The Legacy monitor observes CTCSS, DCS and the IC-7100's 1750 Hz tone burst
in the available 8000 Hz mono audio. These observations do not identify a
station, authorize a transmission or establish that a channel is free. The
radio must deliver the relevant audio to the input. Receiver filtering,
de-emphasis, squelch muting and sound-device high-pass filters can remove
subaudible signaling entirely. In that case the monitor cannot recover it.

## What the labels mean

* **CTCSS** identifies a tone from the IC-7100 frequency list. The decoder
  checks frequency and coherent energy over 600 ms and confirms successive
  observations. It also requires the weakest of twelve 100 ms narrowband
  measurements over 1.2 seconds to have at least 36% of the strongest
  measurement's power. This rejects keyed subcarriers such as WWV's
  periodically changing 100 Hz signal. The empirical stability and purity
  thresholds can reject a tone under fading or strong interference. Neighboring standard frequencies can become
  indistinguishable near their tolerance boundaries.
* **DCS** identifies a repeating 23-bit, 134.4 bit/s Golay code. It checks
  three consecutive words, allowing at most one differing bit per word,
  over a small range of clock rates and phases. The label is positioned
  at 100 Hz, the center of the analysis band, and does not represent a
  transmitted 100 Hz tone. A code and its inverted, cyclically rotated
  counterpart can produce the same observed bits. For example, 023N and
  047I are indistinguishable without an external polarity reference. Both
  interpretations appear in the label. The N/I notation describes the
  polarity of the sampled baseband, which can be reversed by the audio path.
* **1750 Hz tone burst** identifies a sustained narrow tone over two
  successive 200 ms observations. A continuous test tone can produce the
  same label. A tone alone cannot establish its purpose.

Confirmed observations repeat approximately every five seconds while present
so the waterfall can keep a label visible. Two misses release the current
observation. A capture discontinuity requires a fresh decoder. No audio or
clock state is changed by the detector.

## References

* [ETSI TS 103 236 V1.1.1, sections 4 and 5.7](https://www.etsi.org/deliver/etsi_ts/103200_103299/103236/01.01.01_60/ts_103236v010101p.pdf)
  specifies the CTCSS frequencies, DCS bit order, nominal rate and ±2%
  encoder rate tolerance. Its code table is broader than this implementation.
* [Icom IC-7100 full manual](https://www.icomamerica.com/api/download.php?fl=JTJGdXBsb2FkcyUyRnN1cHBvcnQlMkZtYW51YWwlMkZJQy03MTAwX0VOR19GTV81LnBkZg%3D%3D&post_id=2288)
  section 4 lists the supported DTCS codes and polarity settings, and
  describes the 1750 Hz burst. This decoder uses the radio's code list.
* [A recorded DCS word and its rotations](https://ambientmemory.com/2017/02/26/manually-decoding-dcs-tone/)
  illustrate the on-air order and polarity ambiguity. The 023 test word
  is 0x763813 with bit zero sent first.

## Checks and limits

The native test generates all 104 IC-7100 codes in both polarities using
the reciprocal Golay polynomial and checks an independently published 023
word. It also exercises code-rate offsets from 131.8 to 137.0 bit/s, all
50 CTCSS frequencies at nominal and ±0.5%, arbitrary callback boundaries,
1750 Hz, silence, Gaussian noise, a voice-like harmonic mixture and a
keyed 100 Hz subcarrier with a 3.3:1 amplitude change.
These are synthetic baseband tests. No radio, RF link or microphone
measurement establishes sensitivity or a false-alarm rate. The strict
three-word check intentionally sacrifices some noisy reception.

An optimized local 60-second 123 Hz tone plus 880 Hz harmonic test took
about 0.049 seconds of wall time in the decoder on the Ryzen 5 PRO 5650U.
This single measurement excludes the other monitor decoders and GUI.
The focused native test also passed AddressSanitizer and
UndefinedBehaviorSanitizer with leak detection disabled.

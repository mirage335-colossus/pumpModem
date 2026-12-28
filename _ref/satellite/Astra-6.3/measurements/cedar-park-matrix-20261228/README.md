# Cedar Park Matrix FSK field observations, 28 December 2026 UTC

**JO-97 delivered a complete native replay after offline tuning. TO-108
remains unconfirmed. Two SO-131 recordings yielded the correct word in a
separate experimental analysis.** The live application did not report
these as completed messages. These recordings let a receiver developer
test acquisition, interference rejection, gaps and tone distortion on
the same input, including cases in which the desired transmission may
be entirely absent. Keep the originals even when a later decoder improves.

The station was in Cedar Park, Texas, on the evening of 27 December CST.
All times below are UTC. The predicted site was 30.5052° N, 97.8203° W,
240 m, an approximate location. The operator supervised an IC-7100 with
vertical antennas and no external amplifier. A temporary station driver used
the native Data Pump waveform, UTC address, radio and mixer components.
The lower-case Public Amateur text **`ab3pi`** encoded as the single
10-bit word **1004**, FEC channel 0. Each trial used a new scheduled
address, 32 positions, 62.5 Hz spacing, keyed adaptive transitions and
full RF setting without courtesy reduction. The station followed predicted
Doppler. A short Morse ID followed DATA after 0.20 s of silence. The
[station logs](station/) distinguish playback, CI-V keying, meter reads,
return to receive and restoration. No RF wattmeter or continuous
measurement of transmitted RF was available.

## Transmissions and reception

| DATA start UTC | Route and nominal MHz up / down | DATA s | Bd × copies | Evidence |
|---|---|---:|---:|---|
| 03:40:19.840 | Local 432.235 test | 2.560 | 62.5 × 5 | Drive and PTT check only |
| 03:45:56.736 | JO-97 435.104 / 145.871 | 61.440 | 3.125 × 6 | [KD5OH word](analysis/early-timed.native), short replay |
| 03:48:01.664 | JO-97 435.104 / 145.871 | 61.440 | 3.125 × 6 | [KD5OH complete](analysis/jo-full.native), five quiet slots |
| 03:54:30.784 | TO-108 435.275 / 145.930 | 57.344 | 15.625 × 28 | No confirmed word at FW, NM or WV |
| 03:56:15.232 | TO-108 435.275 / 145.930 | 57.344 | 15.625 × 28 | No confirmed word at FW, NM or WV |
| 04:05:46.624 | SO-131 145.925 / 436.888 | 20.480 | 6.25 × 4 | Pre-existing two-tone signal at NG5P |
| 04:07:06.496 | SO-131 145.925 / 436.888 | 20.480 | 6.25 × 4 | [Experimental recovery](analysis/SO-131-offline-results.txt), 48 retained intervals |
| 04:08:07.936 | SO-131 145.925 / 436.888 | 20.480 | 6.25 × 4 | Same experimental result, only 16 retained intervals |

SO-50 was monitored locally without a transmission. The other two-meter
downlink experiments used USB-D reception and LSB-D uplink. SO-131 used
USB-D both ways. Its [operator description](https://www.amsat-ea.org/app/download/14192756/AMSAT%2BEA%2B-%2BTransmissions%2Boverview%2Bfor%2BUNNE-1B.pdf)
distinguishes non-regenerative and regenerative operation. No telemetry
decode established the operating mode here. The experiment tested whether
direct Matrix tones survived. It did not establish linearity.

## Why the two bright lines look alike

![JO-97 and TO-108 at KD5OH](figures/Matrix-downlinks.png)

The waterfall subtracts a moving Doppler prediction. A carrier that holds
still at the receiver therefore slopes upward when the predicted downlink
falls. We checked the original KD5OH USB audio independently by adding
the measured audio peak to the logged SDR dial. Both lines were already
present before DATA and persisted after it. Their medians differ by
**61,087 Hz** on that receiver, whereas the nominal channels differ by
59,000 Hz. This rules out a single unchanged carrier at the same frequency.
Two products of a common interference source, unrelated stations and
receiver artifacts remain possible. No source was identified.

The [paired interference study](interference.md) holds the second JO-97
input, timing and tuning constant across seven treatments. It includes
the past-only background estimate, a ground-frequency rejection test,
the windows where the line crosses the wanted tones and comparisons
with other satellite and terrestrial recordings.

| Pass | Median before / during / after DATA (Hz) | Middle 50% during DATA (Hz) | Predicted change over sampled DATA |
|---|---|---|---:|
| [JO-97](analysis/JO97-stripe.tsv) | 145870365 / 145870365 / 145870365 | 145870359–145870369 | −1,014 Hz |
| [TO-108](analysis/TO108-stripe.tsv) | 145931451 / 145931452 / 145931455 | 145931449–145931456 | −841 Hz |

The survey used adjacent 0.5 s Hann windows in the interval from 10 s
before DATA to about 10 s after it. It skipped centers within 0.32 s
of a modeled retune, used 12,000-point transforms at 12 kHz and picked
the largest 250–4,550 Hz audio bin. A retune was modeled 115 ms after
its log timestamp. The nominal first sample times were 1798429647.2238
for NMjo-01 and 1798429056.5783 for NM-01 in these two checks.
Individual peaks can instead fall on the message. The digits report
replay bin locations, with no absolute frequency calibration implied.

![Fixed frequency comparison and SO-131 forward power](figures/carriers-and-power.png)

**JO-97.** The short horizontal marks carried the information. Both
transmissions ranked 1004 first out of 1,024 words. The unadjusted narrow
search missed the signal. After orbital correction the offsets were about
−1,711 Hz and −1,668 Hz. Neither value is a universal spacecraft trim.
The first replay scored 11.54 and stopped before quiet confirmation.
The second used a separate stream at the same site, 400 real seconds
starting at 1798429676, −1,711 Hz coarse adjustment, spectral whitening,
a further +43 Hz adjustment and +155 ms epoch adjustment. It scored
13.46 against a cutoff of 9.06. The fifth quiet interval completed
`ab3pi` with zero reported input gaps. The [adjacent UTC schedules](analysis/jo-schedule-check.txt)
lost decisively. [First clip](captures/JO-97-KD5OH-034556-UTC.wav)
and [second clip](captures/JO-97-KD5OH-034801-UTC.wav).

**TO-108.** Neither full-word nor intermittent searches yielded a
corroborated return, including a two-seconds-on, five-seconds-off search
with multiple phases, offset and drift checks, interference suppression
and a separate CW envelope test. The 145.910 and 145.890 MHz listening
periods gave no confirmed beacon. At the second opening Cedar Park and
Fort Worth had about 38° elevation, New Mexico 15° and West Virginia
16°. Both JO-97 and TO-108 were modeled in eclipse at the sampled times
([shadow checks](orbits/shadow.txt)). Eclipse alone cannot explain this
difference. Neither the stripe nor a failed decode establishes whether
the relay activated. Preserve both attempts as field controls alongside
the [previous TO-108 study](../to108-matrix-20261227/README.md).

## SO-131 reception and transmitter dips

![Arkansas waterfall and frequency correlations](figures/SO-131-downlinks.png)

The [follow-up chirp measurements](SO-131-chirps.md) track the strongest
frequency nine times per tone at all three sites. In the second Arkansas
recording, 20 adjacent frequency jumps correlated 0.996 with the sent
sequence. A separate first-attempt control produced a wrong word with
0.983 correlation from five jumps. Preserve both when testing receiver
compensation or transmitter precompensation.

NG5P in Arkansas provided the useful SO-131 evidence. W2NDG in New York
and the West Virginia receiver captured each attempt without confirming a
word. The first Arkansas recording had a dominant two-tone signal before,
during and after the message. The second had two separated groups of
short swept tones. The third had only a small fraction of visible tones.
[Second clip](captures/SO-131-NG5P-040706-UTC.wav) and
[third clip](captures/SO-131-NG5P-040807-UTC.wav).

The normal receiver missed all three. The [long second](analysis/so2-full.native)
and [long third](analysis/so3-full.native) replays each contained 134 s
of input. A wider constant-spacing search put 1004 first in Arkansas on
the second attempt, near −656 Hz. Correcting that offset alone still
failed. The third did not win that search. Strong peaks shifted within
tone intervals. A receiver should test tolerance of frequency compression,
slew and interruptions against these captures before assuming that a wider
constant offset search is sufficient. No measurement isolates a particular
relay circuit or verifies its instantaneous operating mode.

An exploratory offline test used the known UTC openings, public schedules
and a presumed single word. The analyst knew the sent text. Peak selection
did not depend on it. The test compared **every** ten-bit value by Pearson
correlation of expected tone position with measured peak frequency. This is
insensitive to a constant bias or a positive linear rescaling. It identified
word 1004, which the native dictionary rendered as `ab3pi`, on both retries.
The result is evidence of returned content, without standard receiver
acceptance or an independently authenticated delivery report.

| Arkansas window | Retained / 128 | Winning word | Correlation | Second best | Best of 200 alternate schedules |
|---|---:|---:|---:|---:|---:|
| 04:05:46 | 112 | 831 | 0.339 | 0.294 | 0.391 |
| 04:07:06 | 48 | 1004 | 0.850 | 0.555 | 0.614 |
| 04:08:07 | 16 | 1004 | 0.915 | 0.837 | 0.876 |

The second transmission is stronger evidence. Both halves independently
ranked 1004 first, with 24 retained intervals apiece. The third had only
two retained intervals in its latter half. Varying the peak gate over
14, 16 and 18 dB and the alignment from −140 to −60 ms in 20 ms steps
gave 0/15, 15/15 and 8/15 first places respectively. Five third-attempt
settings had insufficient evidence. These are correlated checks chosen
after inspection. They do not measure false-alarm probability. The
exploratory display threshold of 0.8 was never a validated acceptance rule.
See [scores](analysis/word-tracks.tsv), [rendered words](analysis/SO-131-offline-results.txt)
and [sensitivity checks](analysis/recheck.txt).

### Po and ALC observations

**The supervising operator saw significant apparent Po dips during the
third transmission.** Preserve this observation alongside the sparse
meter record. The radio was set to 255/255, nominally 50 W on VHF and
35 W on UHF. USB MOD was 44/255 and the USB mixer read 120/128 (−8 dB)
during preparation. The meter scale is uncalibrated. No conversion of
Po counts to watts or proportional power is warranted.

| SO-131 DATA | Readings | Po min / median / max | First two Po readings | Median ALC |
|---|---:|---|---|---:|
| First | 24 | 197 / 216.5 / 221 | 197, 217 | 44 |
| Second | 24 | 201 / 216 / 221 | 210, 219 | 41 |
| Third | 24 | 179 / 213 / 220 | 179, 192 | 35 |

On the [third attempt](station/so131-third.log) the first two reads
occurred 0.438 and 1.267 s into DATA. Subsequent DATA samples ranged
from 203 to 220. The gap between successive reads reached 1.052 s,
more than six 160 ms tones. The 20.48 s DATA interval contained no
logged zero. Zeros after DATA fall in the keyed ID or release period.
The field driver also represented an unavailable meter read as zero.
The record cannot resolve short dips, estimate their duty cycle or
attribute the downlink fades to the transmitter. For another trial,
preserve individual timestamped reads with missing values explicit,
and compare a time-resolved external RF envelope with the audio and
downlink. Do not infer a protection event from these data.

An offline render using each public UTC opening, the same profile and
native waveform generator, unit gain, 1531.25 Hz audio reference and
32,500 PCM peak scaling examined consecutive complete blocks at 48 kHz.
The third train's mean-square power span was 1.375 dB at 10 ms, 0.249 dB
at 50 ms, 0.122 dB at 100 ms and 0.074 dB per 160 ms tone. The first
two spans at 100 ms were 0.119 and 0.123 dB. The render found no
exceptional loss in the commanded third waveform. It cannot measure
the actual USB, filter, ALC, RF or antenna path.
[All samples](analysis/power.tsv) · [DATA summary](analysis/power-summary.tsv)
· [rendered levels](analysis/rendered-levels.tsv).

## Archive and replay

* [Station](station/) contains all fourteen original IC-7100 mono,
  signed 16-bit little-endian 48 kHz raw audio files, including the
  seven-second pretest, all eight five-second channel checks and five
  listening periods. These are receiver recordings. The station did
  not capture its outgoing RF. The `.ear` and `to.carriers` rows give
  Unix UTC seconds, commanded receiver dial in Hz and elevation in
  degrees, followed by release status. The JO and TO wide listening
  captures were stopped early for transmission. The `so` prefix here
  denotes SO-50. The unnumbered `so131-before.pcm` is the final check.
  The logs include the planned start, UTC address, duration, tuning,
  power and actual playback timestamps.
* [Remote streams](captures/) contain seven unmodified OpenWebRX ADPCM
  streams and one signed little-endian PCM stream (`.s16`). All are
  12 kHz mono USB audio, requested 90–4,800 Hz, without raw RF IQ.
  Names ending in `.tsv` paired with audio give packet arrival Unix ms,
  cumulative byte count and requested dial Hz. The `-dial.tsv` records
  give command Unix ms, new dial Hz and bytes received so far. Arrival
  times include buffering and network jitter. [Profile events](captures/profiles.tsv)
  preserve center, sample rate, codec, recording permission and closure
  information. Four short WAV clips make the successful evidence directly
  audible. Use the complete streams and timing records for tests.
* [Orbit data](orbits/) contain the actual 03:35 UTC
  [AMSAT GP snapshot](https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn)
  in KVN and TLE, plus the per-site predictions. The `.tsv.pred` rows
  give Unix second, downlink Hz, elevation degrees and compensated
  uplink Hz. Catalog numbers are 43803, 44881, 27607 and 101101 for
  JO-97, TO-108, SO-50 and SO-131. The `.orbit` tables align per-second
  receive frequencies for replay. NM, FW, WV and NY have JO and TO
  columns. The 131 tables repeat the SO-131 downlink. NB includes the
  auxiliary 145.890 MHz track. These are historical inputs only.
* [Analysis](analysis/) preserves timing estimates, peaks, rankings,
  search controls, CW envelope diagnostics, receiver decisions and
  power measurements. Aggregated tables keep the original measurement
  name in column one and its records in order. Labels `early`, `jo`,
  `rise`, `to` identify the two JO and two TO attempts chronologically.
  The SO-131 searches use `so`, `so2`, `so3`. Scores from different
  methods have different units. The stored ranking statistics are
  diagnostics, not probabilities.

| Capture stem | Site and input |
|---|---|
| NM-01 | KD5OH, Alamogordo, New Mexico. JO-97 followed by TO-108 |
| NMjo-01 | KD5OH on the JO-97 track longer, including the five quiet intervals |
| NMbeacon-01 | KD5OH alternating TO-108 145.910 and 145.890 MHz searches |
| FW-01 | Ham Encounters in Fort Worth, Texas. JO-97 and TO-108 |
| WV-01 | Wellsburg, West Virginia. JO-97 and TO-108 |
| AR131-01 | NG5P in Arkansas. SO-131 |
| NY131-01 | W2NDG in Highland, New York. SO-131 until another user changed the band after the tests |
| WV131-01 | Wellsburg, West Virginia. SO-131 |

Missouri and Indiana 70 cm profiles did not cover 436.888 MHz. Neither
provided audio. A band label alone is insufficient when selecting a
remote witness. Arkansas had about 59°, 57° and 30° elevation at the
three SO-131 openings. Its recording proved more useful than the other
two. Simultaneous sites and negative controls matter.

### Reproducing the results

1. Check the archive from this directory with `sha256sum -c SHA256SUMS`.
   Preserve all original sample times. Use the project's [field ADPCM
   convention](../../../../../tests/matrix_rs44_replay.cpp) for the 1,009-byte
   SYNC blocks. Only demodulated audio was captured. Mix the difference
   between the logged dial and the interpolated orbital track, then
   low-pass at ±1,925 Hz and resample to 8 kHz complex. The original
   conversion used a 96-tap Blackman-windowed sinc at two fractional
   phases, then normalized the complex RMS.
2. For exact JO-97 reproduction use the first 6,915 packet rows and
   2,614,561 bytes of NMjo-01 available at the original replay. The
   first percentile of arrival minus accumulated audio duration less
   170 ms gives epoch 1798429647.2378. Use the tuning adjustments above.
   Whitening used a 512-sample Hann transform, hop 128, reciprocal local
   mean magnitude over ±60 frames with 0.4 floor, taper from bin 102 to
   116, normalized overlap-add. The archived prefix reproduced the
   complete native log byte for byte. Using the finished capture to
   estimate arrival moved the epoch 1 ms and the score to 13.475,
   with the same word and completion. This distinction matters for
   comparing detectors.
3. For SO-131, use the [measured interval table](analysis/SO-131-tones.tsv).
   The original replay used first sample epoch estimates in
   [timing](analysis/timing.tsv), with 130 ms assumed buffering and a
   further −100 ms interval alignment. Center an 800-sample window on
   each 160 ms interval, weight sample j by 0.7 − 0.3 cos(2πj/800),
   zero-pad to 1,024, and find the largest power among bins −225…225.
   Select peaks at least 16 dB above the median of those bins. For
   each retained interval i compare the observed frequency with column
   i+2 (one-based) of every row in the relevant
   [first](analysis/so-positions.tsv), [second](analysis/so2-positions.tsv)
   or [third](analysis/so3-positions.tsv) public schedule table. The first
   column is the candidate word. The other 128 entries are positions
   0–31, with offsets (position − 16) × 62.5 Hz. Rank all rows by
   correlation, requiring at least eight peaks. Ignore the sent-offset
   and difference columns during selection. They are plot annotations.
   The stored per-interval measurements and public schedules reproduced
   the reported winners. In the control table, the first two fields
   after the source are the alternate UTC opening index (−100…100)
   and section (0 whole, 1 first half, 2 second half), followed by
   count and the best three word/score pairs. Controls change only
   the schedule on the same audio. No missing reception was synthesized.

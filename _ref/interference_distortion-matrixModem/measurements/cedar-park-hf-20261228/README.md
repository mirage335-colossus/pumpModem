# Cedar Park HF field recordings · 28 December 2026 UTC

**Two 30 m transmissions from Cedar Park, Texas, yielded the complete
10-bit text `ab3pi` at W3HFU in Westminster, Maryland, about 2,147 km away.**
The short call decoded under normal acquisition with the receiver profile
and a four-second start window supplied. The longer call required additional
offline timing trials. Both results include a scored quiet interval.

[Short call](air/B-MD.flac) · [Long call](air/C-MD.flac) ·
[Minimum-setting comparison](air/D-MD.flac) · [Crowded 40 m IF](if/110451.127-7075500.flac) ·
[Replay instructions](replay.md) · [Results](analysis/native-replay.tsv) ·
[Recording manifest](recordings.tsv) · [Checksums](SHA256SUMS)

## What happened on air

AB3PI used an IC-7100 over USB in USB-D, a vertical intended for 10 m,
and no external amplifier. The operator reported a substantial mismatch on
the lower bands. The receive sites were independent public KiwiSDRs. The
Maryland receiver advertised a 400-foot south Beverage. A native test
harness generated the Public Amateur waveform. The native Matrix receiver
processed the recordings offline. No GUI end-to-end test, remote operator
acknowledgement or automatic reply is implied.

| Run | Start UTC | Dial MHz | RF request | Raw Po peak /255 | Matrix duration | Outcome |
|---|---|---:|---:|---:|---:|---|
| A | 11:12:39.241 | 7.116000 | 100 W | 58 | 8.192 s | No complete call in LA, OH or VA, including 51 overlapping windows |
| B | 11:36:46.752 | 10.131200 | 100 W | 61 | 16.384 s | MD decoded with suppression off and on |
| C | 11:41:16.633 | 10.131200 | 100 W | 62 | 40.960 s | MD decoded at two configured start times. Normal acquisition missed |
| D | 11:46:36.813 | 10.131200 | 2 W | 0 | 40.960 s | No confirmed decode. Same audio as C |
| E | 11:56:47.128 | 10.131200 | 25 W | 58 | 81.920 s | No confirmed decode. Ambiguous Oregon correlation |
| F | 12:01:49.084 | 10.131200 | 50 W | 61 | 81.920 s | No confirmed decode. Stronger timing agreement in Oregon. Same audio as E |

[Playback and PTT times](timing/runs.tsv) link each run to its exact playback
samples. The [meter traces](meters/) include CI-V settings, successful
keying, playback and return to receive. The [preceding busy check](meters/B-skip.txt)
stopped before keying and belongs to [this local recording](local/B-skip.flac).
It was not a seventh transmission. The station clock reported NTP synchronization
and approximately 4 ms offset during the survey. The SDR clocks and streaming
latencies were independent.

## Receiver priorities supported by these recordings

1. **Recover weak words across timing boundaries.** In C-MD the best
   known-waveform arrival was about 25.202 s into the capture. With no
   text supplied to the receiver, +224 and +256 ms relative to the initial
   estimate produced word 1004. The intervening +240 ms trial missed.
   A single nearby hypothesis or greedy score refinement can overlook a
   real call. Compare neighbouring start phases, acquisition candidate
   retention and final decisions at fixed false-alarm and processing budgets.
   Preserve the normal B-MD decode and verify real quiet completion.
2. **Keep a strong-signal path through interference rejection.** In two
   windows of real 40 m FT8 traffic, only the filtered receiver completed
   the injected word at −15, −18, −21 and −24 dB. Only the unfiltered
   receiver completed it at −3, 0, +3 and +6 dB. At −27 dB only one
   filtered window succeeded. See the IF rows in the [paired replay](analysis/native-replay.tsv).
   Test whether the suppressor learns wanted tones or changes acquisition
   ranking. Compare the same samples with and without filtering, including
   no-injection controls. A wide improvement at low levels can conceal a
   strong-signal failure. The cause is unresolved.
3. **Retain failed receptions and controls.** The B-MD signal was marginal.
   Adding just 0.5 dB of effective loss in [three noise mixtures](analysis/margin.tsv)
   left 3/3 raw and 2/3 filtered decodes. At 1 dB one raw result survived.
   At 1.5 dB and above none survived. Mixing in a different crowded band
   also [hurt some filtered trials](analysis/crowded-mixture.tsv). These
   are correlated replays of one reception. Score quiet slots, unexpected
   words, timing, interference treatment and compute backlog alongside hits.
4. **Separate waveform detection from message delivery.** In [F-OR](air/F-OR.flac)
   alternating sets of 640 ms blocks independently favoured +155.0 and
   +155.5 ms at −0.75 Hz. A [1 ms timing sweep](analysis/oregon-fine.tsv)
   recovered no text. In D-MD a high correlation peak lacked consistent
   timing across disjoint block sets and the Morse suffix. Keep both cases
   unresolved. A failed decode does not establish that the signal was absent.
5. **Measure the front end.** In the IC-7100 USB IF profile tested, an RF
   carrier at the dial mapped to 12 kHz in a 48 ksample/s real stream.
   The [5 MHz sweep](analysis/if-sweep.tsv) and [noise spectra](analysis/if-noise.tsv)
   show useful response over roughly 3.5–20.5 kHz, about 17 kHz wide,
   with asymmetric skirts. This is a practical observation in FM filter 1,
   not a calibrated −3 dB specification or the USB-D audio bandwidth.
   Preserve the exact sample rate, sideband, front-end response and
   headroom when comparing narrow and wide acquisition.

## Signal levels and uncertainty

The [known-waveform diagnostic](analysis/template-snr.tsv) gives about
−21 dB for B-MD and −26 to −27 dB for C-MD in a 2,500 Hz noise reference.
The longer result used additional timing hypotheses and a single 10-bit
payload. Neither establishes a general detection threshold or an advantage
over a different mode at equal information, latency and false-alarm rate.
The [Maryland meter samples](timing/levels.tsv) in the 20 to 1 seconds
before C had median −112.65 dBm in the requested 3.4 kHz passband.
Assuming flat noise and accurate site calibration, this implies about
−148 dBm/Hz and −140 to −141 dBm received for C. The
[KiwiSDR meter](https://github.com/jks-prv/Beagle_SDR_GPS/blob/master/rx/rx_sound.cpp#L673-L705)
uses filtered samples before AGC. Site gain, calibration and local RFI
remain uncertain.

**No absolute path loss or minimum usable power was established.** The
control value, Po, SWR and ALC were uncalibrated. SWR reached the meter
ceiling at high settings. The operator saw TX but no visible Po on D.
Antenna efficiency, mismatch, direction, fading and receive gain were
unmeasured. For C, assuming 10 mW, 100 mW or 1 W EIRP toward Maryland
would imply approximately 150–151, 160–161 or 170–171 dB respectively
from EIRP to receiver input, including the receive antenna. None of those
EIRPs was measured. Do not infer free-space attenuation, choose an Auto
preset or calibrate the IC-7100 power curve from these runs.

## FT8 context

The [42-second local IF recording](if/110451.127-7075500.flac) yielded
[43 native FT8 decodes](analysis/ft8-native.txt) across two 40 m slots.
Separate [WSJT-X decoder output](analysis/ft8-jt9.txt) includes KB3DQI
(FM18, −11 dB), WB3FME (FM19, −9 dB) and NA3M (FM19, −4 dB).
These are incoming signals in Texas, around 11:05 UTC. The 30 m FT8
survey clips were only six and seven seconds long. No simultaneous
calibrated 30 m report for AB3PI was obtained.

A [2025 multiple-choice community poll](https://static.qrz.com/w7dk/May2025-QRZ.pdf#page=89)
had 25–50 W as its most selected range. [Solbach's report analysis](https://www.uni-due.de/imperia/md/content/hft/papers/ft8_reports_engl.pdf#page=6)
suggests 20–50 W as a plausible average. Neither identifies these
operators' actual powers. As an illustration, assuming 40 W at each
transmitter and −132 dBm/Hz at the Texas receiver gives −98 dBm in the
[2,500 Hz reference](https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.7.0.html).
The three signals would imply transmitter-output to receiver-input losses
of 155, 153 and 148 dB respectively. A 10 dB lower assumed noise density
raises each inferred loss by 10 dB. Receiver noise and antenna gains
differ at the two ends. Applying those examples to the reverse 30 m path
would conflate two bands, different stations and different times.

## Why retain the samples

This is a research measurement set for unresolved weak acquisition,
interference rejection and false-positive checks. It preserves the
original pre-processing inputs, off-message audio, separate TX references,
local controls and per-site timing needed to test a changed receiver.
The tables alone cannot recover time-varying fades, transients, tone
phases or acquisition history. Temporary replay buffers, converted copies,
radio-control helpers and whole receiver builds are excluded.

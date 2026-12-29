# SO-50 field test · 29 December 2026 · Cedar Park, Texas

**Both bursts returned through SO-50.** The native Matrix receiver recovered
the single word `ab3pi` twice from NG5P's Arkansas recording. Each reception
had the correct public ordinal, five scored quiet intervals, one completion
and zero reported input gaps. These were **guided offline replays**. The
initial searches at 436.795 and 436.800 MHz with site Doppler both missed.

[Individual receiver decisions](receipts.txt) · [IC-7100 trace](radio.txt) ·
[Orbital elements](SO-50.kvn) · [Local evidence hashes](local-sha256.txt)

[Upper-sideband waterfall and tone schedule](so50-tone-detail.png) ·
[Both complete bursts and Morse intervals](so50-both-bursts.png)

**Archived inputs.** The [original SDR audio, timing and references](recordings/)
are in Git with a [checksum manifest](recordings/SHA256SUMS).
The [maintenance guide](../README.md) compares these clipped recordings
with the [next pass](../20261229-1807/README.md), when all 16 positions
were captured in Arkansas.

| Trial | DATA start CST | DATA start UTC | Ordinal | Arkansas correction | Score / cutoff |
|---|---|---|---:|---:|---:|
| A | 10:33:45.472 | 16:33:45.472 | 878204114 | −3265.625 Hz | 9.526 / 9.295 |
| B | 10:36:35.456 | 16:36:35.456 | 878204197 | −3093.750 Hz | 14.235 / 9.295 |

Corrections are relative to the predicted, site-specific 436.795 MHz
downlink. They include receiver calibration, tuning, timing, orbital error
and spacecraft behavior. They are replay settings, with more digits than
the accuracy of the carrier estimate. The corresponding apparent centers
after removing Doppler were approximately 436.79173 and 436.79191 MHz.
Keep the catalog frequency. For future wide recordings allow at least
4 kHz **below** nominal and retain the +5 kHz alternative and its upper
sideband. The original 2.5 kHz lower allowance cut off part of both returns.

## Station and pass

The [AMSAT GP feed](https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn)
and [CelesTrak](https://celestrak.org/NORAD/elements/gp.php?CATNR=27607&FORMAT=KVN)
were checked again at 16:24 UTC. Each source matched its rehearsal download.
The common NORAD 27607 epoch was 01:52:20.440704 UTC. The KVN here is the
CelesTrak record with normalized whitespace. Native SGP4 at a representative
30.5052° N, 97.8203° W, 240 m put the horizon crossings at 10:27:43 and
10:40:52 CST, with a 28.9° peak at 10:34:15. At A and B the transmitter
elevations were 28.3° and 19.2°, Arkansas 25.8° and 38.1°, and New York
4.8° and 22.2°. The host NTP offset before the pass was −5.787 ms with
28.159 ms jitter. The kernel clock was synchronized at the station checks.
Remote packet arrival times and USB latency have separate uncertainties.

The supervised IC-7100 used the 2 m vertical without an amplifier.
[AMSAT's SO-50 instructions](https://www.amsat.org/two-way-satellites/so-50-satellite-information/)
specify a two-second 74.4 Hz activation for the ten-minute timer and
67.0 Hz for access. The operator keyed the separate 74.4 Hz setup before
each trial. CI-V saw approximately 5.64 and 5.02 seconds of physical PTT.
The timer state before each attempt is unknown. This pass cannot identify
whether either activation was necessary or confirm CTCSS deviation.

The data split tracked 145.850 MHz FM-D FIL2 with radio-generated
67.0 Hz, USB MOD 44, paired 48 kHz CODEC playback at −12 dB and peak PCM
0.84. RF POWER was 255/255, nominally 50 W on 2 m. Raw Po was 224–227,
ALC 112–119 for A and 110–115 for B. There was no calibrated RF power
or deviation measurement. Logged TX dials ran 145849426–145849920 Hz for
A and 145852106–145852317 Hz for B. Each PTT lasted about 26 seconds.
Public Amateur, FEC 0, word 1004 occupied 640 × 32 ms on the compact
16-position 62.5 Hz grid. A 200 ms gap and 900 Hz Morse AB3PI followed.
There was no noise test. The controller confirmed RX and restoration at
16:34:11.602 and 16:37:01.607 UTC. Both recorders stopped at 16:39:55.

## Evidence and limits

The NG5P Sherwood, AR and W2NDG Highland, NY OpenWebRX streams recorded
48 kHz ADPCM in USB, requested 80–11500 Hz, tuning 2500 Hz below the
site prediction. The nominal and +5 kHz scans with ±2 kHz residual
searches missed the signal. A wider search compared each 32 ms Hann
spectrum with the known public tone sequence, including hypotheses with
only partial sideband coverage. The score averaged the log power ratio
to four adjacent bins, clipped to [−3, 2], over visible placements.
It used 31.25 Hz frequency steps and 8 ms timing steps. Only even
placements were needed to select the same three successful alignments.

| Recording | Coarse residual | Fitted lag | Rank of 1004 out of 1024 | Rank at −28 s / +28 s |
|---|---:|---:|---:|---:|
| Arkansas A | −3281.25 Hz | 56 ms | 1 | 996 / 337 |
| Arkansas B | −3093.75 Hz | 56 ms | 1 | 464 / 587 |
| New York B | −2906.25 Hz | 96 ms | 1 | 500 / 472 |

At each of these three fixed alignments the correct word also ranked first
on odd placements, even placements and each half separately. Timing and
frequency were selected using the known transmission. These comparisons
are supporting diagnostics. No complete native decode was obtained in
New York, and A there had no convincing sequence match. The B Morse
envelope at the predicted 306.25 Hz in Arkansas had 3.19 dB more power on
marks than spaces, versus −0.70 and +0.23 dB with nonoverlapping −5 and
+5 s timing shifts. In New York at 493.75 Hz the contrast was 1.49 dB,
versus −0.73 and −0.13 dB. The message evidence comes from the DATA
decisions, independent of any reading of Morse.

The original wide real-audio projection at the coarse center also failed.
The corrected projection rejects the negative-frequency image using a
complex 865-tap Blackman-windowed filter before 6:1 decimation. It keeps
the positive audio from 40 Hz to the fitted carrier plus 900 + 550 Hz
and tracks the recorded dial and interpolated site prediction. Lost
low tones remain missing. With the standard ±291.53 Hz receiver search
B passed at −3109.375 Hz with score 9.01717 against 9.01508, but nearby
settings −3100 and −3118.75 Hz failed. A failed at its coarse center.

For the two listed receipts the native search used ±31.25 Hz after
recentering, two spread bins and no extra offset windows, with an
acquisition floor at least as high as the original full-search cutoff.
The receiver searched the payloads on recorded samples. It checked the
output against the expected word and ordinal only after the decision.
At the coarse alignment A scored 8.957, below 9.295. Of the two
half-bin refinements only +15.625 Hz passed. B passed at all three
settings, with scores 13.253, 14.235 and 13.581 in increasing frequency
order. Both selected receipts repeated in full with 146.36 seconds of
input per replay. This establishes reception on one pass with guided
centering. It supplies neither a calibrated sensitivity in dB nor an
automatic discovery rate. Receiver scores have no dB units.

## Waterfall measurements

The [detail view](so50-tone-detail.png) compares a selected strong second
of B with the transmit schedule. Time runs down. The left panel uses
only received NG5P audio. The right panel locates the requested tones,
including six intervals in the hatched region. The horizontal coordinate
adds 593.75 Hz to the received USB audio frequency to express offset
above the fitted FM carrier. The requested 80 Hz low cut therefore
corresponds to 673.75 Hz on this axis. At this tuning just 11 of the 16
nominal first-order positions were in band.

The [full recordings around each burst](so50-both-bursts.png) use recorded
audio frequency directly. The dashed lines delimit scheduled DATA and
Morse, including the final spacing. The two plots use a common digital
scale. Neither uses per-row normalization, noise subtraction or injected
tones. The short-time transform used the original 48 kHz ADPCM stream,
a 1536-sample Hann window, 192-sample hop and zero padding to 12288 points.
The sampled frequency grid is 3.90625 Hz. The 32 ms window sets the actual
frequency resolution. The amplitude reference is a full-scale sinusoid
centered on an FFT bin, with the window gain removed. The overview averages
linear power for each 25 ms display row.

At each 32 ms interval midpoint, find the strongest bin in the USB audio
range from 80 Hz to 634.375 Hz for A or 806.25 Hz for B. The upper
limit is 1400 Hz above each fitted carrier. Compare the peak frequency
with the scheduled frequency. Count a match within half the tone spacing
(31.25 Hz). Exclude scheduled positions below the requested USB low cut.
These approximate band limits use fixed carrier fits and the same 56 ms
packet-time correction as replay. A 28-second time shift in either direction
puts the same test outside the burst.

| Recorded section | In-band intervals | Peak matches | Matches 28 s early / late |
|---|---:|---:|---:|
| A, all 640 intervals | 341 | 145 | 32 / 43 |
| B, all 640 intervals | 446 | 312 | 34 / 35 |
| B, 2.048–3.072 s | 26 | 26 | 0 / 2 |
| B, first 12.288 s | 263 | 249 | 24 / 22 |
| B, last 8.192 s | 183 | 63 | 10 / 13 |

The sharp decline in B shows how much the selected detail overstates
the consistency of the full return. Peak matches measure the recorded
path through the FM repeater, fading, SDR filter and codec together.
They cannot measure the IC-7100's tone purity or CTCSS deviation in isolation.

## SO-50 receive placement

For this 48 kHz OpenWebRX setup, place the USB dial **4000 Hz below the
predicted, Doppler-corrected 436.795 MHz carrier**. Keep the 80–11500 Hz
audio window and the transmitted 400–1337.5 Hz grid. This is a recording
offset. It leaves the uplink, catalog frequency and narrow USB tuning
instructions unchanged.

The predicted audio frequency equals the dial allowance plus the apparent
carrier error plus the transmitted tone offset. The fixed fits give the
following ranges. A negative value falls on the opposite side of the USB
dial. The recorder also excludes positive audio below 80 Hz.

| Arkansas fit | Original 2500 Hz allowance | In-band positions | Proposed 4000 Hz allowance | In-band positions |
|---|---:|---:|---:|---:|
| A | −366 to +572 Hz | 8 / 16 | 1134–2072 Hz | 16 / 16 |
| B | −194 to +744 Hz | 11 / 16 | 1306–2244 Hz | 16 / 16 |

A separate calculation interpolated the orbit at all 1280 interval
midpoints and used the last recorded dial step at each time. Moving those
dials down 1500 Hz would put the entire first-order grid within 1129–2268 Hz
across the two fitted returns. With zero carrier error the nominal and
+5 kHz alternative would also fit, with the highest tone below 10362 Hz.
Packet timestamps approximate when the SDR applied its tuning steps.
The calculation establishes passband coverage only. It cannot restore
the filtered samples or predict whether each tone would have been audible.

At the time of the pass the production wide IF profile already had an
SO-50 entry. With no manual trim or learned correction, its digital
search spanned −10 to +2 kHz around the predicted Matrix reference,
initially −4 kHz. The separate OpenWebRX recorder did not use that
profile. The +5 kHz alternative was outside this initial search.

Two offline checks fed the native `SatelliteIf` tracker and the ordinary
±291.53 Hz fine search. Both used the standard profile, scheduled UTC,
146.36 s of samples and no fitted carrier hint at the receiver.

- **Complete modeled sideband.** The native FM model used the two saved
  DATA waveforms at their fitted frequency errors, 68 dB-Hz uplink,
  100 Hz uplink error, additive noise and no fading. Both decoded word
  1004 at the correct ordinal with five quiet intervals and completion.
- **Clipped field sideband.** Placement used the recorded dial, orbit
  and 56 ms fitted packet lag. From two seconds into DATA until its
  end, the coarse estimate fell within the fine radius of the fit on
  0 of 217 block checks for A and 217 of 217 for B. Neither automatic
  replay decoded a word. The guided successes above used different
  filtering and centering. The modeled and recorded signals also differ
  in fading and noise, so their comparison cannot isolate the cost of
  clipping or establish live automatic acquisition.

### Wider automatic search after the pass

The [revised WideIF plan](../../../../docs/matrix-satellite.md#automatic-matrix-reception)
uses −7500 to +5500 Hz with the initial estimate at nominal. Repeating
the same checks on that plan recovered both modeled words at their
fitted offsets. The two clipped USB replays still produced no automatic
word. Their counts within the fine radius were 0/217 and 127/217.
Changing where a future receiver listens cannot restore rejected RF.

For a separate coverage check, the same model translated each complete
DATA waveform to −7500, −7000, 0, +5000 and +5500 Hz instead. Both words
decoded at all five offsets with the expected address, five quiet
intervals, one completion and no input gaps.
The lower edge showed weaker acquisition for A. The first in-range
check was 7.57 s into DATA and 152/217 checks were in range, compared
with 217/217 for B. These are deterministic model checks after the
first mixer. They establish neither sensitivity at the IF shoulders
nor a probability of live reception.

## Reproduction and retention

Use the [archive verification](../README.md#offline-verification) for the
versioned inputs. The following historical commands describe the guided
analysis. They depend on pass-specific local tools outside the repository.

Rehearsal at `e397705f` generated the DATA samples. The controller checked
both actual DATA buffers byte for byte. B used a separate physical activation
window after A's five quiet intervals. The final offline replay used the
native Matrix implementation at `8bcf52ee` with the CPU backend and the
original 8 kHz public calendar, 200 ms arrival uncertainty and five quiet
slots. In the local `local-evidence/so50-20261229` working directory the
following commands read recordings only.

```sh
sha256sum -c ../../_ref/satellites/SO-50/20261229-1629/local-sha256.txt
stem=so50-AR-2026-12-29T16-30-04-823Z-a1
./receipts --replay AR "$stem" A 56 -3265.625 nominal
./receipts --replay AR "$stem" B 56 -3093.75 nominal
```

From the same local directory, `bash plot-saved-so50` regenerates both
waterfalls and the peak comparisons in `waterfall-quality.txt`. Two
independent runs on this host produced byte-identical PNGs. The script
uses the native ADPCM reader, FFTW and Cairo. The local hashes cover
the capture, schedule, plotting sources and comparison output.

The local `coverage-so50.cpp` and `so50-if-check.cpp` probes reproduce the
original placement and acquisition checks against the pre-change source
at `c7cd4cda`. The historical placement calculation takes its 4000 Hz
USB margin from that version's IF displacement. Build each with `bash compile NAME`
using the basename without its extension, then run `./coverage-so50` or
`./so50-if-check` in the same directory. Both are offline. With the
revised source, `so50-if-check` uses the new plan. To repeat the additional
model offsets, change only the synthetic input's `residual` in Hz, leaving
the receiver plan untouched, and run the probe with `A model` or `B model`.

The archived recordings, packet timing, site orbits and reference audio
preserve the unresolved acquisition question. Can an unaided receiver
find both clipped returns without prior knowledge of the word or fitted
offsets while rejecting the time controls? The recorded fits and receipts
provide comparisons for that test. The original samples survive retirement
of the temporary working files and executables.

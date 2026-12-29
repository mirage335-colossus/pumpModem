# SO-50 scheduled Matrix test · 29 December 2026 · 18:07 UTC pass

**One scheduled AB3PI burst returned through SO-50.** The production
two-calendar Matrix receiver decoded the Arkansas recording without a
frequency hint when started 24 s before DATA. Two other start times
missed. The test demonstrates end-to-end reception in replay and a
remaining acquisition problem. It does not establish reliable automatic
reception on a continuous pass.

[Radio trace](radio.txt) · [Receiver decisions](receipts.txt) ·
[Waterfall](so50-return.png) · [Measured and scheduled tones](so50-tones.png) ·
[Peak measurements](spectral-check.txt) · [Downlink carrier checks](access.txt) ·
[Local hashes](local-sha256.txt) ·
[Follow-up sensitivity and airtime study](sensitivity/README.md)

**Later results.** The [current replay](../README.md#offline-verification)
uses the [recordings in Git](recordings/) and [recorded hashes](recordings/SHA256SUMS).
The [four-schedule receiver](../../../../docs/validation.md#so-50-automatic-sensitivity)
decoded this same return from the beginning of the recording and at all
three original start times. The misses and manual GUI procedure below
describe the pass-day software. The [current scheduled path](../../../../docs/matrix-satellite.md#matrix-fm-repeater-experiment)
automates activation.

## Station, orbit and signal

For this second Cedar Park pass the operator confirmed the band was clear,
supervised the IC-7100 and requested one or a few brief full-power tests.
The plan compared A near the transmitter's best elevation with B near the
Arkansas receiver's peak. The slots left time for the receiver to observe
all five quiet intervals before the next activation. **B was cancelled
during its activation. Only A sent DATA.**

| Trial | DATA start CST | UTC | Public ordinal | Cedar Park | Arkansas | New York |
|---|---|---|---:|---:|---:|---:|
| A | 12:13:46.112 | 18:13:46.112 | 878207044 | 24.2° | 15.9° | −2.6° |
| B, unused | 12:16:15.616 | 18:16:15.616 | 878207117 | 17.9° | 21.1° | 4.1° |

The [AMSAT feed](https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn)
retrieved at 17:51:31 UTC supplied the [SO-50 elements](SO-50.kvn) with
epoch 01:52:20.440704 UTC. A new CelesTrak request returned HTTP 500.
The earlier 16:24 UTC CelesTrak elements agreed with the fresh AMSAT
prediction. Native propagation for 30.5052° N, 97.8203° W, 240 m gave
18:07:37–18:20:40 UTC, with 24.42° maximum elevation at 18:14:06.
The station reported synchronization, +6.681 ms last NTP offset and
23.898 ms jitter at 17:52 UTC. The controller checked the kernel's
synchronization flag before keying and during DATA. Remote packet
timestamps include additional receiver, network and buffering delay.

[AMSAT specifies](https://www.amsat.org/two-way-satellites/so-50-satellite-information/)
two seconds of 74.4 Hz to start the ten-minute timer, then 67.0 Hz for
access. The [first pass](../20261229-1629/README.md) used microphone
PTT for activation. Here a pass-specific native controller uses the
verified IC-7100 FM-D split and CI-V PTT for a dedicated 74.4 Hz carrier,
then returns to receive before setting up the Matrix 67.0 Hz FM-D FIL2
split. The nominal 145.850 MHz uplink follows Cedar Park Doppler. The
radio generates CTCSS. Its RF POWER control is 255/255, nominally 50 W
on 2 m. The station uses a vertical without an external amplifier.
Power setting, meter response and tone readback cannot establish actual
watts, CTCSS deviation or the prior state of the spacecraft timer.

The controller calls the production `matrix::transmit` UTC scheduler
with the public amateur key, FEC 0 and one word, `ab3pi` = 1004.
The requested profile uses 20 copies and two looks, with 640 placements
of 32 ms on 16 positions spaced 62.5 Hz apart. The 20.480 s payload is
983,040 frames at 48 ksample/s. A separate audio Morse AB3PI identification
follows it while 67 Hz remains enabled. The pass controller supplies the
wake and identification steps. The standard GUI's **SO-50 · arm tone**
operation still requires manual activation and excludes simultaneous
Matrix scheduling. This experiment exercises the native UTC transmitter
and receiver without driving the GUI queue.

## Observed radio operation

The rising IC-7100 WideIF check tracked from 436801488 to 436800933 Hz
before an audio cancellation after about 19 s of the planned 65 s.
Its cause was not isolated. An immediate unkeyed repeat verified the
paired 48 ksample/s audio, WideIF and both tone profiles. Immediately
before A the radio acknowledged 436798242 Hz for a predicted carrier of
436797642.35 Hz. Before B it acknowledged 436791301 Hz for 436790701.35 Hz.
Both returned over 48,000 nonzero-stream samples with a 24 kHz host
passband. The short check does not qualify sustained local tracking.

* **A** started a 74.4 Hz FM-D carrier at 145849377 Hz. PTT was
  confirmed at 18:13:26.839 UTC, with RX confirmed 2.058 s later.
  The 67 Hz split keyed at 18:13:44.485. Matrix reported its UTC
  start at 18:13:46.112 and drained all 983,040 frames at 18:14:06.649.
  The paired playback controls were −12 dB and USB MOD 44. The requested
  PCM envelope peaked at 0.84. The logged Doppler dials spanned
  145849649–145850084 Hz through identification. Raw Po was 207–214
  and ALC 90–95. The controller confirmed restoration at 18:14:12.269.
  These timestamps measure software and radio acknowledgments.
* **B** encountered persistent activity near the moving downlink before
  activation. A stop signal reached the controller after PTT started.
  CI-V confirmed PTT at 18:15:56.345 and RX at 18:15:57.243, a 0.898 s
  partial 74.4 Hz carrier. The radio returned to RX, the session closed
  and there was no DATA key attempt or retry. Cancellation relied on
  best-effort radio restoration. The USB serial and audio devices were
  free after exit. Both remote streams closed at 18:17 UTC.

The Arkansas carrier within 70 Hz of the schedule fit exceeded the
local comparison floor by 14 dB in 12/14 100 ms windows on A's 67 Hz
lead and 168/205 during DATA. It also appeared intermittently before A.
The wake interval gave 0/18 such windows. Neither tone emerged as a
repeatable, unique discriminator line in the downlink. No nearby
direct uplink monitor was available. The CI-V sequence and actual relay
return support successful access. No observation here proves a cold
start, timer reset or a particular transmitted tone deviation.

## Receiver test method

The [automatic WideIF plan](../../../../docs/matrix-satellite.md#automatic-matrix-reception)
places the IC-7100 VFO 600 Hz above the Doppler-corrected 436.795 MHz
carrier, rounded to hertz. The first mixer uses the actual dial relative
to the digital model. The receiver starts at nominal and searches
−7500 to +5500 Hz, including the reported alternate downlink. The
wanted first upper sideband lies 400–1337.5 Hz above the actual carrier.
A 48 ksample/s USB receiver can retain different spectrum from the
IC-7100. Neither the host sample rate nor a CI-V acknowledgment
measures the UHF filter shoulders.

The radio cannot provide an independent downlink during its own PTT.
Two offline tests separate the remote recording from the modem's
acquisition and decoding.

1. The single-calendar check uses the receiver-site orbit and recorded
   dial history to translate the captured USB spectrum. It runs the
   production coarse tracker, resampler and 20.48 s receiver. Only
   subsequent diagnostic runs may use a fitted offset or lag.
2. The full test translates the recorded positive USB spectrum into a
   real 12 kHz IF using the nominal orbit, recorded remote dial and
   rounded automatic receiver dial held for 200 ms. The mixer tracks
   interpolated Doppler against that same dial. It supplies dated 48 ksample/s PCM
   to the GUI's native `matrix::listen` path. Both public calendars
   (20.48 s and 5.12 s) compete. CPU replay uses two workers, nominal
   rate and estimated 200 ms UTC uncertainty. No fitted frequency, timing
   correction or expected word enters acquisition. The recording origin
   uses the first percentile of packet arrival minus sample time.
   The test requires the correct word and UTC ordinal, five scored quiet
   intervals, completion and zero reported input gaps. It cannot recover
   any RF outside the original recording or simulate the IC-7100's analog
   response. Re-dating the same audio by +28 s tests UTC discrimination.

Both full-receiver synthetic controls passed before the pass. After
matching dial timing in the test provider and mixer, a repeat at
−7400 Hz and +5000 Hz yielded 13.36 and 13.87 against 9.02,
respectively. The +28 s date control yielded no word. These modeled
returns do not establish a sensitivity or probability of reception.

## What the wider recording retained

NG5P in Sherwood, Arkansas, recorded 48 ksample/s USB ADPCM with a
requested audio passband of 80–11500 Hz, 5 kHz below the local Doppler
prediction. W2NDG in Highland, New York, joined for B with 80–16000 Hz
and an 8 kHz lower allowance. The streams delivered 21,971,900 and
6,953,900 samples, respectively, with no detected ADPCM synchronization
errors. The New York site was below the horizon at A. The Arkansas
receiver used a separate 70 cm device. The New York receiver returned
to its original broadcast FM preset when recording stopped.

The independent schedule comparison chose a carrier displacement of
**−3187.5 Hz** and an apparent delay of 64 ms on even intervals in A.
The fitted displacement includes spacecraft, orbit, local oscillator
and recording errors. It is an approximate site-specific observation.
The receiver used the nominal catalog frequency throughout the
automatic tests. The fit placed the carrier at about 1806–1826 Hz
in the recording, with all **640/640** expected first-order positions
inside the requested passband at 2208–3161 Hz. All 16 different tones
appeared. The first pass had lost the low end of this same grid.

Using the fit, the held-out odd intervals ranked word 1004 first of
1024 by local spectral contrast. The strongest line across the wanted
band was within 31.25 Hz of the expected tone in 225/320 held-out
intervals. Repeating the peak comparison 28 s earlier and later gave
20/320 and 19/320. Across the whole burst it matched in 443/640.
The waterfall uses 32 ms Hann windows at 4 ms steps. The overview
averages power over 25 ms per row. Levels refer to the recording's
full scale. The detail interval selected on even rows at 7.168–8.192 s
matched 32/32. A strong line crossed the carrier and the FSK faded
around 14.3–17.4 s. The strongest second cannot represent the whole
burst or isolate transmitter distortion.

## Automatic receiver results

The following checks use the same frozen Arkansas recording. All
automatic runs left the nominal frequency, fine radius and decision
thresholds alone. Only the input interval was changed between the
three two-calendar rows.

| Path | Lead before DATA | Peak against 9.015 | Outcome |
|---|---:|---:|---|
| One calendar, translated complex samples | 2.5 s | 10.438 | 1004 and completion |
| Two calendars, real IF | 2.5 s | 8.191 | Miss |
| Two calendars, real IF including wake | 24 s | 9.782 | 1004 and completion |
| Two calendars, real IF from Arkansas 10° rise | 86.112 s | 6.615 | Miss |

Both successful runs returned ordinal 878207044, five scored quiet
intervals ending at 878207094, one completion and zero receiver input
gaps. The full audio session decoded the text `ab3pi`. Re-dating the
24 s lead recording by +28 s produced no word. Neither remote site
produced a word during the cancelled B opening. These are controls
on a single transmission. The rows do not estimate a success rate.

The initial test provider rounded a synthetic VFO every sample and
updated the mixer every 50 ms. That mismatch was corrected by holding
the same rounded VFO for 200 ms in both paths and tracking the
continuous model within each block. The 2.5 s lead miss persisted.
Disabling the alternative calendar on that 29 s excerpt also missed.
Single-calendar and real-IF paths differ in the front end and filtering,
so they cannot isolate a calendar effect.

On the first path, disabling coarse steering and staying at nominal
scored 5.888. Moving only the receiver's UTC stamp by −64 ms retained
the 10.438 score. Moving the sample boundary by 64 ms changed the coarse
trajectory and missed at 6.038. Holding the independently fitted carrier
instead gave 10.535 and 10.785 at the two alignments. Those last two
are guided results. The time controls and visible spurs suggest a
tracker issue worth testing across block alignments. They do not
establish a general minimum lead time, a specific interfering source,
or a new permanent downlink correction.

## Reproduction and retention

The [maintenance guide](../README.md#recorded-inputs) identifies all
versioned inputs. The commands below document the original two-calendar
experiments and require their historical local tools. Use the
[maintained native replay](../../../../docs/matrix-satellite.md#checking-the-wide-receiver)
for checks from a fresh checkout.

The experimental build uses the tree at `88706abc` with the WideIF
changes identified by [local hashes](local-sha256.txt). From the
ignored `local-evidence/so50-20261229b` directory the following checks
use only saved audio and the existing native development libraries.

```sh
sha256sum -c ../../_ref/satellites/SO-50/20261229-1807/local-sha256.txt
stem=so50-AR-2026-12-29T18-09-21-454Z-a1
bash build-replay
bash build-native native-if
./auto-replay AR "$stem" A
PREROLL=24 ./native-if AR "$stem" A 0 152
./native-if AR "$stem" A 0 128
PREROLL=86.112 ./native-if AR "$stem" A 0 214
PREROLL=24 ./native-if AR "$stem" A 28 152
./so50-scan AR "$stem" A
bash view-build view-waterfall
./view-waterfall "$stem" 64 -3187.5 -44 -14
```

The two misses intentionally return status 1. The positive controls
check the payload and ordinal after the receiver decides. The archived
packet streams and site timelines preserve the block-alignment comparison
and the cancelled window with nearby activity. The local IF recording
and its dial log document the early monitoring stop. The maintained
replay no longer depends on the temporary working copies or executables.

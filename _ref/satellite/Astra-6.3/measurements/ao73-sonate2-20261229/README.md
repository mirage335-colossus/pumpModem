# Cedar Park satellite field observations, December 29, 2026 UTC

The [web-radio inventory](captures/inventory.tsv) and [replay archive](evidence/README.md)
preserve the recordings and timing data from both morning passes.
See also the [AO-73 receiver comparison](../../../../satellites/AO-73/README.md)
for the later analysis of Fort Worth’s weaker reception.

## AO-73

**Two of four single-word transmissions produced complete `ab3pi` messages
in offline replay of W2NDG's Highland, New York, wide receiver.** Both
messages used the same receive center. Each needed a correction for the
web recording's sample clock relative to UTC.

| DATA opening UTC | Cedar Park elevation | Initial Auto setting | Raw Po during first three DATA readings | New York word 1004 rank of 1,024 | Result |
|---|---:|---:|---|---:|---|
| 09:56:44.160 | 3.95° | 35 W | 181, 155, 107 | 1 | Candidate only |
| 09:58:31.680 | 10.34° | 24.5 W | 157, 135, 100 | 1 | Complete |
| 10:00:00.768 | 14.53° | 20.3 W | 83, 77, 85 | 1 | Complete |
| 10:02:22.080 | 12.30° | 22.4 W | 95, 125, 127 | 657 | No verified return |

The supervised IC-7100 transmitted LSB-D, nominal 435.142 MHz at the
spacecraft, and tracked Doppler throughout. Each call used one public
10-bit word, channel 0, 32 positions spaced 62.5 Hz, 31.25 baud, three
copies, 3.072 s of DATA and a Morse identification. The inverting
[FUNcube transponder](https://funcube.org.uk/overview/) gives a nominal
145.958 MHz downlink for that uplink. The maximum local elevation was
15.18° at 10:00:45 UTC. New York's peak was earlier at 09:56:55 UTC,
42.61°. The last call began only 23 seconds before New York's predicted
horizon crossing. These geometries do not give a power threshold.

The operating harness used the native Auto RF curve, full envelope, USB
MOD 44/255 and leased −8 dB paired PCM for **all four** openings, including
reduced RF settings. This last choice differs from normal GUI drive selection.
At 09:55:24.288 UTC the identified 432.250 MHz test used a 100% RF setting
and returned raw Po 185, 159, 189 and 184 on DATA. Each operation verified
PTT, returned to RX and restored the rig and mixer. The meter readings
establish forward-power indication only. There was no calibrated wattmeter.

### Frequency and timing

The independently Doppler-corrected 48 ksample/s OpenWebRX USB stream
used an approximately 5 kHz nominal downlink audio center. Native projection
to 8 ksample/s complex audio used a **fixed +2,200 Hz** displacement chosen
before the first call. The 28 s records begin five seconds before DATA.
Morse timing provided a separate estimate of the web audio epoch. Both
original uncorrected timestamps failed to deliver the message.

| Opening | Morse offset from nominal | Morse-derived epoch adjustment | Native DATA carrier relative to nominal | Score / cutoff |
|---|---:|---:|---:|---:|
| 09:56:44 | +1,695 Hz | +100 ms | No admission | — |
| 09:58:31 | +2,142 Hz | +100 ms | +2,137.50 Hz | 10.733 / 9.107 |
| 10:00:00 | +2,539 Hz | +233 ms | +2,543.75 Hz | 9.463 / 9.107 |

The last two rows each admitted word 1004, observed all five quiet
intervals, rendered `ab3pi` and reported zero input gaps. The fixed-window
receiver had to absorb −62.5 and +343.75 Hz on its own. Shifting the
receive frequency away by 1,000 Hz suppressed both decodes. The observed
carrier includes station, remote oscillator, spacecraft and prediction
errors. A correct all-word rank alone is insufficient evidence of delivery.
The first opening remained below normal admission in the timing and
frequency checks. The narrow Highland receiver and Fort Worth produced
no corresponding complete decode. North Texas retuned away after the first
opening. A line near 145.93758 MHz in Fort Worth was visible before rise,
so it cannot identify the beacon by itself.

A separate replay tried centers every 500 Hz from −6 to +6 kHz, with
no measured frequency supplied. For 09:58:31, the +2,000 and +2,500 Hz
centers completed at +104 ms. For 10:00:00, none of those 25 centers
completed at +233 ms although the original +2,200 Hz center did.
A separate 48 kHz test of the native IF acquisition helper moved its
estimate from −4,300 to −3,046.875 Hz relative to the +5,300 Hz IF center.
The standalone conversion into the 8 kHz decoder did not deliver a
message. Its equivalence to the live IF chain is unresolved. These tests
establish reception inside a suitable search window, without qualifying
automatic acquisition across the full transponder.

### Replay margin and interference

The native noise test used the spectrum measured 23–27 s into each clip,
within ±1,400 Hz, and three complex Gaussian noise realizations with seeds
39444, 50003 and 7100. The table shows complete messages at each target
increase in total quiet-band noise. The stronger clip used the closely
matching +104 ms epoch estimate. The other used +233 ms.

| Opening | +1 dB | +3 dB | +6 dB | +9 dB |
|---|---:|---:|---:|---:|
| 09:58:31 | 3/3 | 3/3 | 3/3 | 0/3 |
| 10:00:00 | 2/3 | 0/3 | — | — |

In a separate interference test the other Highland and Fort Worth
recordings were placed on the same nominal channel, each with its own
Doppler correction. The two additional streams contributed equal
background power measured over seconds 23–27. Both messages survived a
roughly 3 dB total background increase. Only the stronger survived the
4.75 and 6.96 dB increases. This sum did not align the different receivers'
RF phases or optimize their delays. It tests tolerance to those recordings
and establishes no diversity gain or computational ceiling.

On the local Ryzen 5 PRO 5650U, combining three preprojected inputs and
replaying one 28 s channel took 0.117–0.217 s wall time. The CPU decoder
used two workers. These 12 process launches covered both clips, two
relative interference levels (0 and +6 dB), and three timings each.
Capture, resampling, orbit correction, wide acquisition and multiple
receive calendars are outside this measurement.

These are conditional replays of two physical receptions. A 61.44 s
word at the same mean received power would collect 20 times as much
energy as 3.072 s, or 13.01 dB. That energy ratio is theoretical.
Time-varying gain, drift, noncoherent combining and receiver thresholds
determine how much becomes usable sensitivity. The two admitted carrier
estimates moved about 406 Hz over 89 s, making a fixed-frequency
extrapolation particularly uncertain.

## SONATE-2

The [recordings and maintenance guide](../../../../satellites/SONATE-2/README.md)
links the three local audio streams, selected remote inputs, timing
maps, checksums and the native scheduled replay.

The [22:55 UTC scheduled experiment](scheduled96/field.md) verified
the unsigned `ab3pi` page at the moving Cedar Park station. It used
25 earlier observations plus 29 of the 31 new strong repair bytes.
The two passes together supplied enough data. Neither did on its own.

The [11:47 UTC packet-length experiment](lengths/README.md)
recovered 25 protected bytes from 59 attempts across eleven field
lengths. A 128-byte waveform matched through its end. No complete
protected page verified. The next paragraphs describe the earlier pass.

The [short-reply study](short-pages.md) follows the original observations
below. It compares the end of the recorded burst with a continuation of
the pilot and measures the sensitivity and pass time of two offline
alternatives. Nine of the ten original candidate cycles showed support
for the known prefix after a common post-FM tone correction.

**A gateway confirmed a repeated packet. The complete Tunnel message was
not recovered.** The published [SONATE-2 service](https://www.informatik.uni-wuerzburg.de/en/space-technology/projects/active/sonate-2/information-for-radio-amateurs/)
is half-duplex 1,200-baud AFSK on 145.825 MHz with the DP0SNX route.
The native 25× page uses that ordinary AX.25 uplink and a lower-rate
structure inside the information field. This experiment transmitted a
public channel 0 page with ten source bits for `ab3pi`. It did not send
unframed FSK to a packet repeater.

The station's predicted visibility was 10:12:53–10:20:52 UTC with a
14.39° maximum at 10:16:51. The stationary vertical and foliage limit
generalization. The station selected one centered sweep. The live
application used its Auto 50 W setting for FM-D and USB-D for listening.
Before the session, unkeyed checks read back 255/255 RF power and 44/255
USB MOD. A temporary lease raised paired PCM from −23 to −12 dB. Actual
deviation and RF watts were not measured. All 20 playback cycles completed.
Transmit requests spanned 10:15:30.648–10:17:44.357 UTC. After the final
packet and listen interval, the application reported 0 stripes and
unconfirmed delivery, closed the session and restored the mixer to −23 dB.
The radio was released. No further sends were scheduled.

### Independent evidence

* The control operator heard some replies. The pre-pass public check at
  10:13 UTC did not list AB3PI. The [SpaceAPRS station record](https://spaceaprs.com/sonate-2/station/AB3PI)
  and [packet feed](https://spaceaprs.com/api/packets?platform=sonate-2&station=AB3PI&limit=100)
  subsequently showed packet 64755, received 10:16:46.060 UTC,
  `AB3PI>APZDP1,DP0SNX*,qAO,KD4ADC-2`. The used hop is the evidence
  of repetition. The gateway timestamp aligns with cycle 11. The greeting
  heard by that gateway at 10:16:50 was a separate transmission.
* The reported 17 information bytes exactly match the first 17 of the
  native 24-byte page synchronization sequence. The transmitted information
  field should contain 256 bytes. Byte 18 of the expected sequence is
  ASCII Y. The received prefix cannot by itself convey even one complete
  page stripe. A modeled repeat of just those 17 bytes lasts 0.428 s with
  18 leading flags and four trailing flags. A complete 256-byte information
  field alone requires at least 1.707 s at 1,200 baud, before any overhead.
* Fort Worth and West Virginia captured demodulated FM and 48 ksample/s
  wide USB, and Highland captured wide USB. North Texas was occupied.
  At Fort Worth, the near-carrier energy rose during cycles 1, 2, 3, 4,
  7, 11 and 19. At Highland it rose during cycles 3, 4, 7, 11, 13, 17,
  18 and 19. Five coincide at both sites. This yields ten **candidates**,
  not ten independently decoded frames. A separate Highland event around
  10:16:49.5 aligns with the greeting and is excluded.
* The screen averaged four 40 ms spectra per bin and selected peaks
  above 10.5 dB over the median in ±4.7 kHz. For this retrospective test,
  the peak had to be within ±200 Hz of the predicted carrier and the
  cluster midpoint between 630 ms before and 50 ms after the local
  audio callback resumed. The earliest selected bin centers preceded
  those callbacks by 0.27–0.43 s. The remote epochs were inferred from
  network audio. Local timestamps are callback arrivals **after** capture
  buffering and processing. The difference cannot establish when the
  radio physically regained reception.

### Was the reply short on the air?

The strongest New York burst in cycle 19 allowed a separate check against
the gateway-reported frame. After tracking Doppler, the 48 ksample/s
recording placed the carrier near 12,050 Hz. The diagnostic tried 3, 4
and 4.9 kHz low-pass cutoffs, chose timing and tone orientation on the first
184 header symbols, and checked the rest against a native regenerated
reference. The 3 kHz result agreed on 309 of 338 transmitted tone choices
from address through FCS. None of the 20 controls offset by +2 s exceeded
211. Of 24 differing tone choices at the end, 18 favored the short frame
with its checksum and flags over a continuation of the native sync.

This is a reference-assisted comparison using a different cycle from
the gateway report. It supports a short on-air reply. It is neither a
blind FCS recovery nor proof of a fixed spacecraft length limit. The
gateway alone cannot identify where shortening occurred. The application
reported complete playback, but no independent nearby receiver recorded
the uplink. Longer on-air content and a receiver timing limitation remain
separate questions. No additional transmission was used to infer a limit.

### Decoder checks

The full five recordings produced no FCS-valid AX.25 frame with the
diagnostic Bell 202 decoder. Synthetic raw audio and OpenWebRX-style
ADPCM tests did recover a valid frame. The independent gateway provides
the decoded repeated path. Its packet count can differ from the number
of RF events.

Native replay of 147.08 s of local receiver output, with discontinuities
at all 20 transmit requests, again gave zero stripes and zero messages.
The wide SDRs placed the nominal carrier at 12 kHz audio. A native
synthetic page at 12 kHz plus 125 Hz went through the IF projector and
recovered all 20 stripes and one complete message. The projected New York
four-second interval starting at 10:17:40 UTC and the adjacent interval
at 10:17:44 both gave zero stripes. An 80 s Fort Worth projection also
gave zero. Directly shifting that wide recording by 550 Hz instead of
projecting its 12 kHz carrier produced 11 low-score indications that
did not match reply timing. That geometry cannot support a reception
claim.

The [48 kHz captures](captures/README.md), packet timestamps, dial logs,
native replay inputs and gateway record support the unresolved shortening
and timing questions. The [per-cycle measurements](evidence/cycle-results.csv)
use Unix seconds. The original timestamps and category labels
are also preserved in the [cycle table](sonate-cycles.csv).

## Prediction and evidence

The station site was approximated in Cedar Park, Texas, at 240 m.
The native orbit updater validated the December 29 CelesTrak records for
[39444](https://celestrak.org/NORAD/elements/gp.php?CATNR=39444&FORMAT=KVN)
and [59112](https://celestrak.org/NORAD/elements/gp.php?CATNR=59112&FORMAT=KVN).
Their respective epochs on December 28 were 22:13:27.930 and 17:26:16.650 UTC.
The installed prediction file and operational copy matched. System NTP
was enabled. Independent checks just before AO-73 put all responding
servers within 6 ms of the station clock, and within 9 ms at 09:59 UTC.
The network sample timing above is a separate source of uncertainty.
The four responding servers were within 22 ms before the SONATE-2
transmission and within 5 ms at 10:18:21 UTC. No manual step was made.

Native application revision `e397705f244ad417a52ad910b9b6741442e3ab80`.
The current waveform uses the satellite identifier for addressing.
The [archive verifier](evidence/verify.py) checks the original local input
hashes below. The [replay notes](evidence/README.md) explain how to restore
the streams, reproduce the projections and locate the per-slot and per-seed
observations. These inputs remain necessary to distinguish alignment
failures from low signal and to compare future receiver changes.

| Local input | SHA-256 |
|---|---|
| newest.kvn | `e1cdbd72248a488dc26fa9e5b1220890bed96e412705adf5cfc2eb0a49733410` |
| NY3-AO-1.adpcm | `a29f9d504820ded04d67a37a203ac4b52786e048eb2073e6fd6db72ff3439633` |
| search-1798538311.680/NY3-2200.cf32 | `3d76a7661259bdb525fff8927bcac0caf751af10a72965827f26c6e65c37bc8e` |
| search-1798538400.768/NY3-2200.cf32 | `1cb5a155526fc39e2e283463f56762ac15fd549db67edb122128a7d45eafc2c4` |
| sn-AB3PI.json | `b135347f4809d34961ad1e7650b5479c750096dc0892b2d5a08f5ef53f52dcd3` |
| tunnel/live/rx-48k-f32le.raw | `2f9664ce603c7ccaa43e37f936c2459b88723ea5e0e3ab70a7a6b747f671b73d` |
| tunnel/live/events.tsv | `cc45429be41bfef24b3aa2c535cddec6d01b82f466a58da14cb0ba2619718d55` |
| NY-SNif-1.adpcm | `ee3cccbda3924221050d00340094cf3b33c5cebb9b97611885bbfa78ca3da1f4` |
| FW-SNif-1.s16 | `7ef9ac4011e84858a856ddf89da9ce63de016e1ee72799de1b82c533f717c75c` |

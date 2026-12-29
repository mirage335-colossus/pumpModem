# Cedar Park satellite field lessons

**Later pass, 22 December 2026.** [Four stations replied to AB3PI
through RS-44 and a fifth posted a spot](second-pass.md). N2YZH sent −09 and KK7MNC
sent R−01 after calls at the 4 W setting. Both exchanges reached a
closing acknowledgment. The radio's Po indication was only 16–19 on
the 0–255 scale for those 4 W transmissions. A low meter reading or
an absent public spot alone is a poor reason to raise power.

**Update, 22 December 2026 in Texas.** [Two FT4 exchanges](rs44-morning-pass.md)
reached RR73. A [third station's recording](rs44-remote-check.md) confirms
AB3PI's uplink. Compare the receive dial and the actual returned tone
before treating silence as a power problem. The earlier negative results
below apply to their own trials. The new result does not verify FT8 or
Matrix reception of this station.

The [implementation and replay checks](contact-planning.md) cover
the two-station Matrix forecast, independent RX trim and the Legacy
reply selector. The 17.7 dB adverse example there applies to one
particular receiver, frequency and frame.

**Earlier campaigns, 20–21 December 2026 in Texas · 21–22 December UTC**

The station used one IC-7100, vertical antennas for 10 m, 2 m and
70 cm, and no external amplifier. The studies below record individual
setups. Software references describe revision `2894c3cf` unless dated
otherwise. All times in the evidence tables are UTC.

**The station decoded FT4 during predicted satellite passes and recovered
the LASARsat Morse identifier using vertical antennas. No independent
reception of AB3PI through a satellite was confirmed.** A CQ identifies
a reported caller. Even convincing geometry and Doppler leave the
particular relay an inference. There
was no verified local FT8 reception, two-way Matrix delivery, measured
spacecraft power share or demonstrated recovery of new orbital elements
from these live signals.

For a quiet pass, start with [radio setup](#before-attributing-silence-to-the-satellite)
and [the receive window](#find-a-signal-and-decide-what-it-means).
For an unanswered CQ, check [reply timing](rs44-auto-field.md#choosing-a-reply-slot)
and [audio drive](#how-far-the-power-evidence-goes). For a drifting track,
check [which correction can transfer](#what-to-change-in-a-forecast).

**After the trials.** Legacy Satellite now shows sample-derived FT
periods, accepts an explicit even or odd transmit period and distinguishes
completed local playback from an echo. The [offline D3 replay](rs44-auto-field.md#reply-timing-in-legacy-satellite)
recovered five ordinary FT4 messages and one additional historical result.
The radio handoff now distinguishes restored, skipped and uncertain
settings. These are software and replay results. They leave the field
conclusions above unchanged.

## What each trial established

| Observation | What to carry forward |
|---|---|
| [21 Dec, JO-97 candidates](jo97-live-reception.md) | AI4LL decoded on one pass and KJ5PKU four times on another. An independent decoder needed timing or drift hypotheses. Four repeats of one grid can give one map location. |
| [21 Dec, RS-44](rs44-live-reception.md) | Three WM6Y calls decoded in native replay with predicted drift, zero in the flat comparison. The preceding [one-percent test](ic7100-field-log.md#rs-44-observation-and-attended-station-test) had zero indicated Po. The subsequent CQs were general calls, with no acknowledgement of this station. |
| [LASARsat across passes](lasarsat-live-reception.md#held-out-pass-0602-utc) | A roughly +290 Hz correction helped on another pass about 98 minutes later, with a +288 Hz peak and `DE OK0LSR`. A [later low pass](rs44-legacy-field.md#independent-beacon-check) put recognizable CW about 50–55 Hz below the target audio frequency. Keep a search interval around the learned center. |
| [22 Dec, first RS-44 pass](rs44-legacy-field.md) | 82 tracked FT4 events included repeated senders. Seven FT4 and one FT8 local plays had zero Po. Two more requests failed before PTT. A subsequent terrestrial comparison isolated a useful playback setting. |
| [22 Dec, RS-44 return](rs44-auto-field.md) | 40 inbound FT4 transcript lines represented 11 texts and four apparent senders. All 17 local FT4 plays had positive Po. The three nominal 30 W CQs came **after** the nine public reports from one receiver. They tell us little about what it could hear at that time. |
| [22 Dec, TO-108 and JO-97](jo97-to108-field.md) | 3 and 26 individually requested FT4 plays respectively had verified PTT, completed local audio and a return to listening. The raw Po indication rose with the settings. No inbound FT message was decoded. The [29 rows](measurements/jo97-to108-20261222/calls.csv) preserve local timing and dial samples. Only regenerated, clean audio was tested independently at all four tone positions. |
| [27 Dec UTC, TO-108 Matrix](measurements/to108-matrix-20261227/README.md) | One 131.072 s interleaved transmission at nominal 35 W produced zero decoded words at both sites. The operator saw rapid Po variation. Running peaks cannot establish mean RF power. Keep this as a failed operating point with unknown relay availability. |
| [28 Dec UTC, AO-73 Matrix](measurements/ao73-matrix-20261228/README.md) | Both New York recordings yielded word 1004 on aligned replay. Only the second covered five quiet slots and completed `ab3pi`. Reusing the first frequency correction or omitting the recording time adjustment lost the second detection. Check both independently. |
| [29 Dec UTC, TO-108 Matrix](measurements/to108-matrix-20261229/README.md) | At nominal 35 W, the 55-copy word completed local playback on 435.280 MHz. Three sites recorded the pass. None decoded the word or confirmed the two-tone step. Matching each probe against silence at the same frequency removed an apparent +11 kHz lead. Treat intermittent openings and link strength as unresolved. |

These counts have different meanings. A tracked event, a replay match,
a transcript line, a unique grid, a public spot and a completed contact
are different units. Keep unsuccessful passes, rejected requests and
intervals spent tuned elsewhere in the record. Pooling these trials
into a success percentage would obscure changes in equipment settings,
traffic, range, relay and coverage.

## Before attributing silence to the satellite

1. **Establish one controller and one radio.** Check for another tracker,
   a repeater memory, duplex offset or unexpected VFO change. Port A
   answered CI-V at 19200 baud and address `88h`. Its ttyUSB number
   changed after disconnection. Pair by USB identity and physical hub
   with the built-in codec. Legacy Monitor must follow that capture.
   A room microphone could supply plausible noise even when the radio
   is missing. See the [device and VFO observations](ic-7100.md#later-device-and-routing-checks)
   and [pairing implementation](../../../src/gui/matrix/ic7100_usb.hpp).
2. **Separate permission from device identity.** Data Pump on Linux tries a scoped
   `sudo -n` ACL repair on denial for a verified control port. An ACL can
   disappear with the device node. An inherited `no_new_privs` restriction
   prevented elevation in this environment. The [optional persistent
   setup](../../../docs/matrix-satellite.md#transmitting-under-direct-control)
   is a separate administrator action. Automatic repair cannot guarantee
   access. Keep orbital files and radio control local. Public reporting,
   time-service checks and research downloads were external to Data Pump.
3. **Check the audio path in both directions.** For linear data, verify
   USB-D receive, the matched DATA transmit sideband, actual filter width,
   RIT, noise blanker, noise reduction, both notches, USB AF output and
   squelch, DATA MOD source and USB MOD level. Ordinary USB yielded
   comparable receive audio in a short check. That tells us nothing
   about its transmit source. Voice uses the speaker and microphone.
   See the [CI-V settings](ic-7100.md#21-december-2026-utc--direct-usb-station-checks)
   and [Legacy operating modes](../../../docs/legacy-modem.md#live-satellite-operation).
4. **Check UTC, geometry and mode separately.** Save the element epoch,
   station position, [altitude reference](geoid.md), site radius and
   measured clock uncertainty. A synchronized host clock leaves unknown
   sound-device and radio delays. A high pass can bring rapid Doppler,
   [a vertical antenna null or local blockage](antennas-and-local-channel.md).
   Check the [mode and operator evidence](operational-ssb-satellites.md)
   for the particular pass. An illuminated AO-7 can be in a different
   mode, JO-97 can relay without telemetry, and the reported TO-108
   interruptions could break a complete FT4 burst. FO-29's SSB/CW
   guidance and [QO-100's separate station requirements](qo100-matrix.md)
   still matter when software offers a selection. Check the actual
   station and [operating constraints](operating-boundaries.md) separately.
5. **Verify release.** During a gap, active Legacy tracking requests
   440 MHz FM simplex with 254.1 Hz tone squelch. Closing it attempts
   to restore the previous unchanged state. On the last pass PTT was
   confirmed off twice and the mixer restored, but the saved state was
   435.605013 MHz USB-D split. USB disappeared before a separate park.
   After a fault, verify RX, both VFOs, modes, filters, split, power and
   audio again. Reconnection can resume listening. It grants no new send.

## Find a signal and decide what it means

* **Start inside the filter.** The LEO FT8 search presets reuse FT4
  windows. The FT8 label does not imply verified traffic. Legacy's
  [blank and zero offsets](legacy-satellite-presets.md#translating-a-search-window-to-a-moving-radio-dial)
  differ on RS-44 and JO-97. Of 82 tracked RS-44 events, 79 had a first
  tone below 1,700 Hz in the lowered window. At the nominal USB dial
  those tones would have been below zero audio frequency under ideal
  correction. Changing the search window can lose other callers. On
  inverting relays use the opposite uplink trim and LSB-D transmit.
  [RS-44 return measurements](rs44-morning-pass.md#operating-adjustment-in-legacy)
  additionally support adjusting the inversion sum when the offset box
  is blank. The numeric overrides retain the earlier catalog pairing.
  Keep the search trim separate from Doppler, oscillator error and orbit
  corrections. Audio processing cannot recover a signal outside the filter.
* **Keep both searches.** [RS-44 raw and tracked comparisons](rs44-legacy-field.md#tracked-reception-and-raw-replay)
  found 74 matches, eight tracked-only events, five ordinary replay-only
  events and one extra history result. Raw replay still included radio
  tuning. The [short reproducible excerpt](rs44-legacy-field.md#reproducing-the-short-comparison)
  preserves a case unique to each of tracking and history. A missing audio
  block can break a window. Record gaps and retunes. Merge duplicates
  without discarding separate bursts from the same caller.
* **Challenge a moving line.** Compare fixed audio, fixed RF and the
  predicted spacecraft track. During a [TO-108 survey](ic7100-field-log.md#later-beacon-surveys-with-the-revised-usb-d-profile)
  the strongest fixed-RF bin had 48 hits against five in the spacecraft
  frame. Even a fixed audio tone can follow commanded tuning when
  reconstructed as RF. A short dial hold helps distinguish those cases.
  A narrow SSB sweep can also miss an active [FM repeater](fm-receive-targets.md).
* **Protect the reply interval.** Use recent sample times to determine
  which alternating slots the caller uses. One caller changed parity
  during a pass. A [timing reconstruction](rs44-auto-field.md#choosing-a-reply-slot)
  found one possible same-parity reply. The tested revision took the
  earliest feasible slot. The [current control](../../../docs/legacy-modem.md#live-satellite-operation)
  can reserve an opposite period explicitly. The ideal gap from the end of the incoming waveform to the
  selection deadline is only 210 ms for FT4 or 110 ms for FT8.
  Decoding and display can consume all of it. A later
  opposite slot can be more useful. The single radio cannot hear its
  own downlink while keyed.
* **Separate independent evidence.** The local transcript echoes generated
  text. Look for a remote addressed reply, matched time and frequency
  at an independent station, or an independently recorded return.
  Compare [local activity and volunteer reporting](rs44-auto-field.md)
  over the same interval. The [last delayed check](jo97-to108-field.md#independent-checks-and-limits)
  used the default locator filter. A missing report leaves coverage,
  receiver availability and relay behavior unresolved.

## What to change in a forecast

| Evidence | Appropriate use | Limit |
|---|---|---|
| Repeated direct-beacon peaks | A frozen [LASARsat center](passive-tuning.md) reduced later RMS error from 305.20 to 3.00 Hz at the city preset. Try the same receiver and beacon first. | Receiver, spacecraft, station and timing errors remain mixed. Applying the same offset to another band or the uplink lacks support. |
| Repeated FT4 from one caller | WM6Y's reconstructed RS-44 tones spanned 2 Hz in 30 s. Test relative motion against both compensated and fixed-ground uplinks. | [KJ5PKU on JO-97](jo97-live-reception.md#second-pass-on-21-december-044947045850-utc) spanned about 420 Hz in two minutes. A valid message can be a bad frequency reference. |
| Many callers across passes | [Matrix listening](../../../docs/matrix-satellite.md#learn-from-other-stations-without-a-beacon) tests at least three training passes and two later passes, including new caller support. A validated relay correction affects listening only and expires within 24 h. | A [synthetic comparison](relay-slope-tracking.md#native-audio-replay-at-cedar-park) cut RMS error from 226.9 to 40.6 Hz but decoded 9 of 13 versus 10 of 13 without tracking. Score actual messages as well as frequency error. |
| Several identified beacon arcs | Test phase and rate against the unchanged orbit. The [beacon fit](../../../docs/matrix-satellite.md#import-and-save-local-predictions) needs at least three training passes plus one validation pass for Exact site or two for an area, including 5 miles. | A [measured VHF replay](passive-replay.md) found a fitted TLE by itself worse on later observations. Preserve the original elements, fitted bias and validation dates separately. |

In the [older-element replay](calculations/beacon-holdout.csv) all 14
later LASARsat reference peaks fit the modeled USB window with elements
aged 0.66 and 2.01 days at the first clip. None fit with the tested
4.95–24.93 day sets above the required horizon. This is a failure to
acquire before fitting can begin. It gives no general expiry age.

For stale predictions, [Search bands](recovery-implementation.md#listening-schedule)
rotates narrow windows even outside predicted passes. A single receiver
can miss recurring traffic while it visits another window. Compare with
a pinned pass and collect both sides of closest approach. Save local
predictions only with the correct station, clock and receiver. The
[snapshot](../../../docs/matrix-satellite.md#import-and-save-local-predictions)
keeps the parent epoch. Reset learning after an undetected calibration
change and save the clean state. Reopening a file cannot make old
elements younger or validate a month-long recovery.

## How far the power evidence goes

**Check drive before revising the link budget.** At nominal 8 W, USB MOD
44/255 and unchanged 0.78 digital peak, changing the paired mixer from
−23 to −12 dB moved Po from 0 to 50/255 with ALC still 13/255.
Increasing digital peak alone at −23 dB had left Po at zero. The
[terrestrial comparison](rs44-legacy-field.md#the-terrestrial-drive-check)
supports checking modulation and the whole playback path. It did not
isolate stereo duplication or measure noise and distortion. The [bounded
Legacy adjustment](../../../docs/legacy-modem.md#live-satellite-operation)
is specific to recognized devices and levels. Matrix [PEP calibration](ic7100-power.md#calibrated-audio-must-match-the-rf-power-setting)
has its own RF setting and device context. A percentage readback,
nonzero ALC, zero SWR scale or increasing Po cannot calibrate watts.
The RS-44 return table uses first observed peaks and the JO-97 table
uses final displayed peaks. Avoid fitting one transfer curve across
different bands and polling conventions.

**Keep the two legs separate.** [Native FT4 estimates](ft4-received-levels.md)
of −3.23 and −6.33 dB in 2,500 Hz at about 6° and 9° support strong
low-elevation cases. Neighboring noise selection alone moved estimates
by several dB. The unknown remote uplink, satellite sensitivity, gain,
available shared output, antenna pattern and local noise can trade off.
The [cross-relay comparison](relay-envelope.md) transfers the mechanism
of linear gain, forwarded noise and shared compression. It cannot transfer
a measured gain to every satellite. Keep quiet, busy, faded and
[unpowered cases](spacecraft-health.md). A larger spacecraft transmitter
cannot restore information already lost to uplink noise.

**Separate a requested load from protection.** The [20% mean LEO demand](automatic-demand.md)
is an operating choice before compression. The former 1% comparison
still informs five provisional gain slopes. It is neither a universal
per-carrier cap nor a count of other users. At 0 dBi, Auto's 1.75 W floor
rounds to 2 W on 2 m and 1.75 W on 70 cm, with 0.35 W for AO-7 B.
Explicit limits through 4 W take priority. Check the [one-percent
interpretation](ic7100-power.md#station-output-at-the-minimum-setting)
when external attenuation is involved. No experiment here establishes a
universally safe floor, 20% or 85% actual load, or justification for
raising drive solely because a spot is missing.

Matrix [Auto courtesy](courtesy-operators.md) uses one 20% power envelope
for potential overlap with any of AO-7, AO-73 or FO-29, including
deselected targets. Otherwise it uses full drive. If Auto can raise the
RF setting fivefold, it offsets a sustained 20% envelope's mean reduction.
The [revised ripple](courtesy-operators.md#revised-envelope-and-drive)
does not establish lower spacecraft supply surges. Legacy FT4, CW and
voice do not exercise this Matrix feature.

## Read the map and simulation cautiously

Legacy rings show geometric visibility. Matrix [coverage](matrix-coverage.md)
estimates a reference FSK link between comparable stations. The
[destination area](reception-area.md) separately constrains scheduling
over the common window. Check the entire message and closing quiet
time at both ends. Legacy is for current-pass operation. Matrix
[future scheduling](../../../docs/matrix-satellite.md#schedule-a-live-message-for-a-future-pass)
was not tested on air by these FT4 trials. A 62.5 Hz spacing alone
does not diagnose bad Doppler. The [matched comparison](matched-spacing.md)
found cases where narrower spacing reduced total airtime through
fewer copies even at lower baud.

The Matrix [evidence markers](../../../docs/matrix-satellite.md#select-a-relay)
distinguish unconfirmed (red ×), excess power or tentative Morse (yellow +)
and a nearby FT decode or expected CW identifier (green +). A red × can
mean the receiver was elsewhere. [Grid dots](../../../docs/matrix-satellite.md#read-the-map-and-the-list)
merge repeats in the last 24 hours. Many exchanges lack a grid, and
run totals can include older calls. A negative dB estimate is a modeled
[downlink sensitivity shortfall](pass-deficit.md), not a power command.

Compare complete bursts on a two-ended path, bursts inside the filter,
decodes, distinct reported grids and power hits separately. Start with
Exact site, then vary [radius and dwell](region-replay-update.md),
prediction age, RF assumptions and spacecraft condition one at a time.
A wider station area can consume the filter allowance. Simulation speed
is a target. [Recorded throughput](regional-simulation.md#replay-and-limits)
varies with processing. Moving back on the map cannot replay lost audio.
Traffic schedules and health scenarios test sensitivity to assumptions.
They do not predict pass reliability or establish emergency service.

## What to record

The last passes preserved local event rows but no replayable receive
audio. The most discriminating missing evidence is independently timed
RF at both ends. For a future authorized measurement, retain the
smallest record that can answer the question.

| Question | Useful evidence |
|---|---|
| Did the radio produce the intended RF? | Calibrated power into a suitable load, instrument and band, RF setting and readback, codec channels and dB, USB MOD, tone level, PTT, ALC, RF onset, spectrum and settling. Vary one setting at a time. |
| Was a complete reply observable? | Continuous receive samples around the slot, UTC and monotonic anchors, sample rate and block counts, retune acknowledgements, gaps, clipping, actual passband, station and element reference. Preserve the caller's slot and uncertainty separately from decode display time. |
| Was it relayed and heard? | Independent receiver site and clock, station geometry, raw downlink excerpt, mode, message, frequency trajectory, noise reference and competing relay or terrestrial explanations. Include negative intervals and which windows were actually monitored. |
| Did a correction help? | Freeze the prior, candidate and bias before the next pass. Compare later acquisition, false associations, residuals and decoded messages on the same samples, including misses. Keep a rollback path. |

Use the [short RS-44 sample, block and event records](rs44-legacy-field.md#reproducing-the-short-comparison)
as a model. Keep private station and device identifiers out of shared
examples. Preserve the result, provenance and any indispensable replay
excerpt under the [research retention rules](../../../docs/development.md#research-material).

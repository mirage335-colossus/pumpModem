# Received time review

A decoded broadcast time is a received observation. The map page displays
the proposed correction in signed milliseconds. `+125 ms` means the system
clock would advance by 125 milliseconds. `-125 ms` means it would move back.
The source, observation age and whether the value is held appear alongside
the correction. **RX** identifies the decoded UTC instant at its measured
sample boundary. The signed correction advances that reference to the
time of review. The RX instant can consequently be almost a minute old
even on a live signal. Long error messages take priority over the timestamp.

The [World map receiver](legacy-world-map.md#review-a-radio-time-correction)
also shows acquisition before a calendar is available. Elapsed audio,
marker patterns, provisional frames and unverified partial time codes
cannot authorize a correction. A capture gap or a new preset discards
the unheld reading. A separately held observation remains subject to the
normal age, clock-step and live-input checks.

**Hold latest time** copies the current observation for review. Later
decodes continue updating the latest value while the held value stays
selected. Holding has no effect on the system clock. **Sync system clock**
projects the held reference forward by elapsed steady time and applies that
current target. Reviewing it for several seconds therefore does not set
the clock to an instant several seconds in the past. Release the hold to
return to the latest received value.

The application compares elapsed wall and steady time after Hold. A change
over 50 ms, plus the measured local clock-read interval, requires holding
again. This covers a clock adjustment by another application while the
operator is reviewing the preview. Successful application consumes that
hold so repeated button presses cannot apply it again. Failure remains
visible. The hold is consumed once the platform setter is invoked. An
error can occur after a write, so **Hold latest time** starts a fresh review
before retrying an unsuccessful attempt.

Clock application runs in a cancellable native task. The GUI continues
receiving signals and updating the latest observation during that work.
Completing the task updates the held attempt's result without replacing a
newer received observation. Hold, release and another sync stay unavailable
while the task is running. Closing requests cancellation. A clock update
already completed by the operating system cannot be undone by cancellation.

Observations older than one hour cannot be held or applied. This is the
same age bound used by the existing Fast clock helper. It limits reliance
on an old local clock rate while allowing time for an operator to inspect
the result. A future steady-clock reference, invalid source, nonfinite
uncertainty or out-of-range calendar value is rejected. A large correction
alone does not reject a valid signal, since the system date may be wrong.
Historical recordings can be held and inspected when the capture owner
marks them as historical. They cannot enable clock synchronization.

## Automatic satellite clock adjustments

**Auto clock** on Screensaver starts checked. Leave Screensaver with it
checked to allow Matrix and Legacy satellite tabs to use live FT4 and FT8
already received during normal operation. Satellite Tunnel uses terrestrial
time signals during idle periods of live listening. An application launched directly into
a modem first needs a visit to Screensaver. The preference is independent
of automatic prediction saving. It includes permission to record the UTC
and signed milliseconds of an adjustment. Uncheck it on Screensaver to
cancel. No automatic clock scan interrupts Console or Fast Modem operation.

The status on each live satellite page shows the proposed signed change
and minutes left to review. Positive values advance the system clock.
Only live satellite operation counts toward the three-hour notice.
A material change in the proposal, loss of agreement or a clock step
requires a fresh review. An armed transmission or protected Matrix
reception defers the adjustment. Returning to Screensaver clears the
pending proposal. Simulations, replays and Screensaver cannot adjust time.

To reject a pending proposal during its review period, click **Clear
received**. This clears received messages and spots along with the shared
timing evidence and its pending notice. Save any messages you want to
keep first. Auto clock stays enabled, so new observations can start a new
proposal with a fresh three-hour review. The daily limit and any clock
adjustment already completed are unchanged. Satellite receivers return to
the system clock as it currently stands.

- [Satellite Tunnel](satellite-tunnel.md#inter-pass-clock-maintenance) scans
  HF and LF between satellite visits. It uses only bounded numeric dated
  fixes within the 4.32-second limit. A decoded edge can be up to 90 seconds
  old because some calendars report a prior minute boundary. Multiple
  frequencies of one service count once. At least two services and a strict
  majority must agree within 200 ms. Isolated readings age out after ten
  minutes. Repeated observations can support a bounded drift estimate with
  a recent fix within four hours. The receiver fits phase and drift from
  the median of separated sample pairs and favors longer baselines.
  A conflicting calendar suspends the service's vote on that frequency
  for system time. The previous estimate can briefly support RX with
  independent corroboration. Repeated conflicts quarantine the fit until
  agreement returns or it expires. After a system adjustment, all old
  votes expire. Two agreeing service fits spanning an hour or more can
  still supply an RX drift estimate bounded by the prior observation age
  and 250 ms uncertainty. Two compatible VLF tick estimates on the
  same converter and frequency can refine the fractional phase without
  choosing the whole second. Source agreement cannot authenticate a signal.
  Leaving Tunnel clears its observations before switching to FT timing.
- Automatic changes require at least **1 second** of estimated drift.
  The outer limit is **4.32 seconds** in either direction, the drift of
  a 50 ppm oscillator in 24 hours. FT4 repeats every 7.5 seconds. On
  acquisition the receiver rejects FT4 offsets beyond ±3 seconds. Once
  it has a recent group estimate or a completed clock adjustment, it can
  follow drift across a slot boundary if only one slot fits the elapsed
  drift allowance and 200 ms tolerance. If a long gap makes two slots
  possible, it waits for unambiguous evidence. FT8 can cover the full
  allowance, but a long enough outage can lose even the 15-second
  slot count. Check the host UTC against an independent source after a
  long interruption. Start with the computer clock within a few seconds of UTC.
- The receiver compares fitted burst midpoints with the local slot
  schedule and estimates both propagation legs using the local slant
  range. It needs at least three distinct callers and two different
  slots. Each caller has one median vote. A strict majority must fit
  within 200 ms and competing well-supported groups can block a change.
  Repeated search results for the same caller and slot cannot add votes.
  At most 32 caller identifiers and five numeric samples per caller stay
  in memory. Votes expire after six hours. At least one agreeing sample
  must be no more than four hours old when the update runs.
- Short groups of agreeing callers can establish drift. The receiver
  keeps up to 16 estimates from ten-minute intervals at least 30 minutes
  apart. It takes the median slope between pairs spanning at least
  30 minutes, requires at least three points and checks agreement with
  at least two thirds of them. A fit projects the votes to now at up to
  50 ppm. This keeps an ordinary slow change from repeatedly restarting
  the notice. An abrupt revision still starts a fresh notice.
- With too few callers in one pass, the receiver also compares each
  returning caller's measurements at least an hour apart. Within-caller
  differences cancel a constant transmitter delay. Each caller contributes
  one median drift estimate. At least three and at least two thirds of
  the returning callers must agree within 6 ppm of the fitted rate.
  When the five readings for a caller fill up, repeated CQs within ten
  minutes give way to observations from separate passes. The normal
  independent caller, phase, slot and age checks still apply. No single
  transmitter can set the clock.
- The limit is one successful adjustment per rolling 24 hours. Data Pump
  can display the three-hour notice during the daily waiting period.
  A slow clock can reach the daily limit a few seconds late. If only
  extrapolation puts the estimate up to 5 ms outside the limit, a new
  in-range quorum in the last 15 minutes within 50 ms of that forecast
  can support the maximum 4.32-second step. When callers arrive on
  separate passes, their independently checked rates can instead support
  an estimate with at most 50 ms of spread and an agreeing observation
  within two hours. The estimate at the mean observation time must be
  in range. Only the extrapolation can straddle the limit, by at most
  half the spread plus 6 ppm of elapsed time and 1 ms of rounding,
  capped at 20 ms. Larger measured offsets never qualify. Neither
  allowance increases the step. Data Pump rechecks the latest receipt immediately
  before requesting the change.
  The timestamped `-clock.txt` file in the predictions directory contains
  only the adjusted UTC in Unix milliseconds and signed change in
  milliseconds. Keep receipts in place for the limit to survive restarts.
  The clock service needs local clock-setting permission and a writable
  directory with hard-link support. A failure calls for checking the
  system clock and file permissions. The OS clock and a file cannot be
  changed atomically together.

**While waiting**, a usable estimate can already help receive a page.
With Auto clock enabled, the passive survey dates each received signal
and calculates its expected motion on the same estimated UTC. Matrix
also centers its receive time search on that estimate for a new tuning
stream. The mapping stays fixed through the message and its quiet slots.
The one-second threshold and notice govern changes to the system clock.
The receive estimate does not move a scheduled launch, set the radio's
transmit frequency or generate a reply.

**RX only** can appear during gaps between passes. A corroborated
drift estimate and agreeing observations within 100 ms can keep the
receiver aligned for up to eight hours after the last supporting sample.
The estimate expires sooner if the measured spread plus 6 ppm of
elapsed time exceeds 250 ms or the projected correction exceeds six
seconds. These are engineering bounds. A temperature change can alter
the actual drift sooner. A successful clock step removes all old votes
and can retain only the rate for the remainder of the original interval.
This projection alone can never authorize a system adjustment. **Clear
received** also discards it.

The native `test_matrix_audio --live-satellite-tuning` check sends two
simulated pages through one open audio stream. It changes the receive
timing between pages, then separately models the host clock taking over
a four-second correction. Both pages decoded in each case and completed
after five quiet slots. Keeping the stale correction on the second page
failed the corresponding single-page control. This tests timing handoff
with generated audio. It does not establish reception through a real relay.

The native `satellite_clock` test advances a simulated station by seven
days with a fake clock setter. The ±50 ppm cases use four regularly
heard callers. The ±35 ppm cases use 97-minute opportunities, varying
caller errors and a fifth caller 650 ms off time. Both include daily
reception gaps. All four cases made seven adjustments with less than
15 ms residual error immediately after each step. This is a test of the
estimator under those assumptions. A second ±35 ppm test alternates two
pairs of callers every 97 minutes with two hours of silence each day.
Each sign produced seven adjustments, within 7 ms immediately after each
step. Before cross-pass drift estimation, the slow-clock trial produced
none. Buffered signals from before a clock step cannot vote on the new
time base.

At 50 ppm the entire daily allowance is already consumed. The original
alternating-caller test with jitter stalled after two updates at +50 ppm
and one at −50 ppm. With the separate-pass check both signs produced
seven steps in seven days, each within 8 ms immediately after adjustment.
In a separate ±40 ppm test the receiver projected the time through
seven silent hours within 8 ms, without permitting a system adjustment.
The clock error can still cross 4.32 seconds before another change
is permitted. Longer outages, delays for protected radio work or an
incorrect initial clock can likewise leave the station outside the allowed
range. Check UTC independently in this case. A beacon's Doppler curve alone
cannot supply the missing UTC slot count.

FT timing is unauthenticated. It estimates the nearest slot using the
host's date and time. Whole-slot errors, correlated sender errors,
buffering and unequal path lengths can bias the result. Several forged
callsigns can imitate agreement. Use an independent time source when
you cannot tolerate those risks.

## Scan and review several references

For an operator-tuned ATS Mini V4 use the [WWV guide](#ats-mini-v4-wwv-guide).
The following automatic radio controls apply to the IC-7100.

On **Legacy Modem → World map**, choose a scope and a precision target,
then **Scan time · IC-7100**. The scan uses direct USB control and the
paired codec for a receive-only scan. **Stop time scan** or leaving
World map ends it early. The **Time** and **Frequency** panels show the
two sets of results. Switching between them keeps the scan running.
Check the site shown below the map before starting. Change it
by applying the local station on Legacy Satellite. A saved station is
used when available, otherwise the initial location is Cedar Park, Texas.

* **Regional** ranks supported calendar services by
  [estimated station distance](legacy-time-geography.md). It lists three
  to six presets, favoring nearby LF and USB references. It prefers USB
  over a duplicate filtered WWV AM path.
* **WWV USB** covers six off-carrier USB presets from 2.5 to 25 MHz.
* **All supported** includes the 24 distinct supported IC-7100
  dial and mode combinations, including AM and marker services.
  Where several services share a setting the closest plausible service
  supplies the decoder profile. Select an alternate service directly if
  needed. The ordinary Frequencies scan queue remains unchanged.

Choose **Quick** for routine frequency calibration. Choose **Quick + time**
when you also want a clock correction. Either can stop before covering
the entire scope. For a full survey or to compare several dated readings,
choose **Standard** or **Fine**.

| Precision target | Listening per visit | Time evidence sought | Beat stability during dwell |
| --- | --- | --- | ---: |
| Quick (default) | Adaptive | Keeps any cue received during calibration | 15 mHz |
| Quick + time | Adaptive | First reviewable broadcast phase or full UTC reading | 15 mHz |
| Standard | 245–300 s on the first sweep | 2 dated observations within 50 ms of the expected interval | 10 mHz |
| Fine | 365–540 s on the first sweep | 4 dated observations with adjacent intervals within 10 ms of expected | 5 mHz |

The [scan controller](../src/gui/legacy/time_scan.hpp) starts a visit
after tuning is acknowledged and fresh audio arrives. A capture break
restarts that visit's timer. Physical PTT pauses scanning. **There is
no overall timeout.** If the signals never qualify, scanning can
continue indefinitely. Use **Stop time scan** to release the radio
and review partial evidence. Scanning leaves stored calibration and the
system clock unchanged.

### Local 10 MHz reference

Check **10 MHz ref** at the bottom left of **World map** before starting
**Scan time · IC-7100** if a locked GPS-disciplined oscillator (GPSDO) or
atomic standard supplies a dominant, unmodulated 10 MHz signal at the
receiver. The box starts off. It also works when a scan borrows the IC-7100
from Manual. The manual ATS guide cannot perform these retunes.

The checkbox declares the source. A receiver cannot identify a clock by
signal strength. A sufficiently stable WWV carrier, another generator or
a spur following the dial could masquerade as your standard. Verify that
the reference is locked and dominates the channel without clipping.
Leave the box clear when using the 10 MHz time broadcast itself.

1. **Quick** tries the local reference first. Open **Frequency** to see
   one checked reference, the proposed RF and baseband errors and their
   estimated bounds. A complete result needs no other broadcast.
2. **Quick + time** also waits for an independent timing cue. **Standard**
   and **Fine** retain their full survey and dated time requirements.
   With the checkbox enabled, the broadcast queue omits 10 MHz so that
   the same source cannot vote again. A missing or inconsistent standard
   leaves the ordinary broadcast estimates available. Review the
   **10 MHz unconfirmed** indication before relying on those estimates.
3. **Apply calibration** accepts the useful receiver changes. If one clock
   is already within the estimated error, only the other clock needs a
   change. If both are within their bounds, the scan can finish with no
   change to apply. For an existing calibration, **Apply calibration**
   can renew a fresh confirmation without adjusting the stored values.
   Its bound includes the difference from the retained correction.
   Reusing an earlier scale does not renew its age. Time review and
   **Sync system clock** remain separate.

The IC-7100 uses receive-only USB-D. The [sweep](../src/gui/legacy/reference_sweep.hpp)
checks the commanded dial using the existing CI-V path and starts a
fresh, uncompensated capture for every visit.

| USB dial (MHz) | Expected beat (Hz) | Visit |
| ---: | ---: | --- |
| 9.998500 | 1,500 | First and last |
| 9.999500 | 500 | Second and fourth |
| 9.997500 | 2,500 | Middle |

Let `a` be expected audio in Hz, `D = 10,000,000 − a` the dial, and
`r` and `b` the fractional RF and sample clock errors. The measured beat
is `m = (a − D × r) / (1 + b)`. The slope of `m − a` across the audio
positions measures `(r − b) / (1 + b)`. The central beat then separates
the two errors. A 6 ppm scale error makes only about 12 mHz difference
across 2 kHz. The return visits let the fit interpolate to a common
instant even when retunes take unequal times. It checks the two measured
drifts and the center against both edges. It never counts the retunes
as independent sources.

The [tone estimator](../include/datapump/legacy/reference_tone.hpp) skips
250 ms after each retune, searches ±25 Hz for the strongest coherent
line and checks for competing peaks, phase instability and clipping.
The first fit needs four seconds of clean audio. Five clean visits
therefore need at least 21.25 seconds of input plus radio and device
handoffs. This is an implementation budget, not a theoretical accuracy
limit. An empty input can release a visit after 1.25 seconds. For a
usable line, the per-visit error targets are 1 mHz for Quick, 0.5 mHz
for Standard and 0.25 mHz for Fine. A visit can use up to ten seconds
after settling. Fits retain a 0.2 mHz floor, propagate residual error
and allow for measured inter-visit drift. The baseband bound includes
a 0.25 ppm floor. If the filter cuts off the 2,500 Hz beat, the two
repeated positions can still resolve both clocks with a wider bound
and no third-point check for curvature. A conflicting third point
fails the fit. Poorly resolved spacing can still constrain RF over
the declared audio clock range. Compatible, recent baseband calibration
on that receiver or a separate WWV modulation measurement can then
supply the missing scale.

During a longer scan, a qualified local estimate temporarily centers
subsequent broadcast audio. The scanner records the exact transform for
each capture and converts residual observations back to receiver
coordinates. A better compatible WWV modulation estimate can refine the
scale. HF carrier offsets cannot pull the selected local standard.
A pure tone supplies no date, second boundary or absolute phase of UTC.

These bounds describe repeatability under a linear tuning model.
A fixed IF or BFO bias can look like RF error, and nonlinear tuning
steps or a changing source can bias the slope. Single-band measurements
cannot prove accuracy across other bands or GPSDO stability of the radio.
See [Lombardi on short GPSDO measurements](https://tf.nist.gov/general/pdf/2683.pdf)
and [NIST SP 250-67 on broadcast beat measurements and propagation](https://www.nist.gov/system/files/documents/calibrations/sp250-67.pdf#page=146).
The current checks use generated tones and simulated CI-V and USB
capture. A physical standard and receiver still need verification.

### How the short scans decide when to move on

Both short scans prioritize USB. If the nearest preset is the shared
60 kHz service, they try nearby WWV USB outlets through 10 MHz first
when listed within 4,000 km. These dials offer more RF leverage and can
also give a second boundary. The shortlist retains the LF service.
Automatic completion requires a cross-check of the **RF shift**. The usual evidence is
three agreeing carriers on distinct frequencies or two plus a compatible
WWV audio scale. Both Quick modes also support a
[cross-checked RF estimate](#short-scan-rf-cross-check) when separating
the clocks would be unreliable. They can also finish with
[evidence for keeping the current settings](#when-to-leave-the-clocks-unchanged).
Audio alone, a two-point line through unverified carriers and a coarse
RF suggestion at Stop cannot finish a scan.

* On the first sweep, a quiet [half-second screen](../include/datapump/legacy/time_activity.hpp)
  releases the dial. Activity without a coherent carrier or code gets
  about 10 seconds on most dials. On WWV USB the first sweep can move
  on after three stable updates, normally at 10 seconds. It allows
  16 seconds for intermittent lines while looking for RF. A recovering
  5–7 second lock or a late carrier still awaiting the requested time
  cue can extend that visit through second 19. Other stable
  beats can qualify in 17 seconds. The ordinary visit limit is 25 seconds.
* Every retry round ranks modulation and code markers ahead of bare
  carriers, other activity and quiet settings. Each setting remains
  eligible as propagation changes. Quiet retries get eight seconds.
  WWV USB activity gets up to 22 seconds to show an initial lock.
  An intermittent carrier can get up to 45 seconds to stabilize.
  A steady carrier awaiting late modulation gets up to 25 seconds.
* Promising WWV USB modulation can get 50 seconds for an audio scale.
  WWV AM gets up to 32 seconds. A repeating envelope helps schedule
  listening. It cannot supply a calibration or a clock reading.
  If the RF cross-check already supports the current setting and a
  band lacks evidence about audio stability, Quick can extend that
  visit or recheck that band once before completing the first sweep.
  The remaining queue is preserved.
* **Quick** can finish on frequency agreement alone. **Quick + time**
  also needs a fresh clock correction eligible for automatic review.
  It can use a [fractional-second cue](#partial-time) at the nearest
  second. The whole-second count can still be wrong. A promising WWV
  signal gets up to 65 seconds for phase. Other calendar services
  can get up to 190 seconds when code evidence appears.
* When only time is missing, retries skip settings without a calendar
  decoder. A disputed date or clock phase needs corroboration on
  another frequency. Earlier scans, FT8 and alternative hour offsets
  derived from a calendar cannot satisfy this goal.

**Standard** and **Fine** first survey every setting in scope. After
the minimum dwell, the requested count of consistent dates and ten
stable carrier updates allow early advance. These modes require RF
agreement and a checked group including a dated correction. On retries,
they check quiet dials for eight seconds and can finish between visits
as soon as both goals are met. A long sweep may need to refresh results
from the first few dials. These targets measure repeatability and cannot
guarantee accuracy, reception or authenticity.

Full calendars can take much longer than a carrier or phase measurement.
WWV can require a preceding marker and two consecutive frames. Changing
dials starts a fresh decoder and carrier fit. For the minute formats, see
the [WWV and WWVH format](https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwv/wwv-and-wwvh-digital-time-code),
[WWVB format](https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwvb/wwvb-time-code-format),
[MSF format](https://www.npl.co.uk/getattachment/2afd4c3b-fc8d-486c-b2b9-fc9a5a66394c/msf-time-date-code-2019.pdf#page=1),
[JJY format](https://www.nict.go.jp/en/sts/jjy_signal.html) and
[PTB description of DCF77](https://www.ptb.de/cms/fileadmin/internet/fachabteilungen/abteilung_4/4.4_zeit_und_frequenz/pdf/2011_PTBMitt_50a_DCF77_engl.pdf#page=11).

### Review the suggestions

**Stop time scan** collects results already published on the current
dial and reviews the available readings before restoring the radio.
The status shows how many time and frequency rows were checked.
A new scan requests fresh suggestions in both lists. Earlier rows stay
available for manual review. Your changes to a list during the scan take
precedence for that list. Once you take over the frequency list or a
required time list, use **Stop time scan** to review it manually.

The time list retains up to 16 numeric corrections. It normally checks
the largest untied strict majority within 100 ms, requiring at least two
distinct RF frequencies. Each frequency supplies at most one vote,
preferably its latest full calendar. With two regional readings, those more than
3,000 km farther away than the nearest reference are left for manual
review. Distance is a heuristic for propagation conditions. Many outlets
can share a reference clock. Vote counts do not establish independence,
authenticity or a propagation delay. There is no automatic time-zone
shift. Stations with a valid date that differs by an hour or day may
still provide a **1 h** alternative using the nearest hour.

At the end of either short scan, including a manual stop, one fresh
broadcast frequency can be enough for a time suggestion. The scan checks
a single eligible reading of at most **5 seconds** in either direction
and labels it **single source · unconfirmed**. Larger single corrections
remain available for manual review. This exception never breaks a split
between frequencies or changes the separate frequency fit.

Click a row to take over selection. **Hold correction** freezes one
checked target for review. **Hold average** freezes the arithmetic
mean of the checked corrections at a common instant, rounded to
microseconds. The rows retain the original signed readings for comparison.
The preview accounts for changes of the wall clock relative to the steady
clock since each reading. If a signal called for +10 ms and the clock
subsequently advanced an extra 35 ms, the remaining adjustment is −25 ms.
Applying the original +10 ms again would overshoot by 35 ms. The same
projection is used for cross-frequency agreement. Check the
count, range, sign and any ambiguity before **Sync system clock**. With
nothing checked, **Hold latest time** still reviews an individual full
reading. A capture gap invalidates the current decoder, while recent
numeric choices remain available across retunes. Stale choices and
choices invalidated by a local clock step expire. **Clear received** clears
the lists and restores automatic selection. A new scan also restores
automatic selection while keeping earlier readings visible. Release an existing hold
separately. A change in selection never initiates a clock write.

### Partial time

An early [WWV check](../src/legacy/wwv.cpp) can report phase after
10 seconds of audio. Two separate four-second folds must give leading
edges within 20 ms. At least seven of eight pulses must pass the
contrast, width and symbol checks, with a mix of short and longer pulses.
A steady carrier or uniform periodic gate is insufficient. Failed windows
slide by one second. Longer observations retain the minute fold, the
separate half-minute agreement test and the original calendar validation.
An early cue does not establish a date, identify the sender securely or
compensate for propagation delay.

The WWV detector can supply the nearest second, minute or hour when the
date is unresolved. A nearest-second correction cannot recover whole
seconds lost or gained by the computer clock. Live WWV
phase readings from distinct frequencies can be checked together when
their actual signed corrections agree within 100 ms. A dated reading
takes priority on the same frequency. A phase estimate can supplement
a dated consensus, or corroborate a single matching dated reading.
Ambiguous splits and conflicting dates require review. Standard and Fine
still require dated observations for early advance. Check the assumed cycle
before holding a phase correction or average. FT8 and the nearest-hour
alternatives derived from a conflicting calendar remain manual.

The ordinary listening FT8 cue uses three to five distinct recent live slots with corrections within
one second of the expected starts and no more than 250 ms total spread.
The median slot offset assumes the nearest 15-second cycle. It is affected
by the transmitting clock and path. FT4, archived searches, an isolated
FT8 decode and an unresolved tick do not contribute. Check the local
cycle before selecting any relative estimate. A wrong cycle can look
precise. Only explicit Time presets enable broadcast time decoding.

## FT time and FT frequency

Open **Legacy Modem → World map** with **Satellite Tuning** on **Auto**.
Check **Satellite FT4** if you want to prioritize usable passes, then click
**Scan FT8/FT4**. Terrestrial FT8 and FT4 are always included. No Console
profile, frequency list, active tracking session or manual radio change is
needed. The scan temporarily uses a paired IC-7100 and its USB input, even
from Manual. A forced tuning owner must release control first. Stop with
the same button or leave World map to restore the previous setup.

The scan only receives. Decoded activity affects the order of local
presets. A message cannot specify a tuning command, request a reply,
set the clock or change the calibration. The ordinary **Frequencies** scan
can also contribute live observations on matching presets. Review the two
FT panels independently of broadcast and local references. Stop scanning
before applying a correction.

* **FT time** estimates the correction to the nearest slot. Positive
  means advance the local clock. Review the selected rows, choose **Hold
  FT average**, then use **Sync system clock** only if the cycle is
  independently plausible. A slot gives no date or whole-cycle count.
  The allowed offset is at most one second. A mistimed transmitter,
  receiver latency and propagation can all bias the result.
* **FT frequency** estimates the receive **baseband sample clock**, in
  ppm. Positive means the clock runs fast. The receiver fits the decoded
  modulation while allowing for unknown carrier frequency and drift.
  Operators choose their own transmit audio offsets. Even a large group
  of stations on a common dial supplies no known absolute RF carrier.
  **Apply baseband** preserves the same radio's existing shift correction.
  Use **Frequency** with a known reference such as the local 10 MHz
  input for absolute RF calibration. Applied oscillator corrections
  stay in memory. The optional [GNSS snapshot](legacy-world-map.md#optional-gnss-community-file)
  exports a position, slot time and optional motion estimate independently.
  [Record parked](legacy-world-map.md#parked-reference-and-motion) temporarily
  prioritizes local FT dials. Its short-term carrier differences never
  adjust the oscillators or the system clock.
* Each row identifies a numeric standard sender, its contributing slot
  count and an estimated error allowance. Click a row to override its
  checkmark and hold that sender's observations for review. Copy either
  list for diagnostics. **Clear received** clears the FT evidence.
  **Reset calibration** clears applied receive corrections.

Each list holds up to 16 distinct senders and the last five accepted
slots per sender for 15 minutes. A new receiver identity starts a new set.
Only recent live decodes on a verified scan dial or a tracked Legacy
Satellite FT4 search preset contribute. Repeated
messages, multiple bands and the raw and Doppler-corrected versions of
a slot cannot give one station extra votes. A **grid match** identifies
agreement with the [historical call/grid catalog](legacy-world-map.md#historical-callsign-and-grid-checks).
Automatic selection uses all eligible callers first. A separate pool
with the same limits retains explicit matches for comparison. Unknown,
relocated and gridless callers can contribute to the ordinary solution.
A matching grid supplies no clock measurement by itself.

A qualified comparison can supply a missing estimate. To replace a
usable ordinary estimate it needs five matching senders across at least
three grids, including two slots each with at least two senders. Its
error allowance must be no larger than the ordinary one. The difference
must exceed both 1.5 times the sum of the allowances and a minimum of
500 ms for slot time or 32 ppm for audio scale. Competing separated
matching groups disqualify the comparison alone. A gross timing split
from one sender on the same dial, mode, relay and slot instead excludes
that sender for 15 minutes under the same timing separation test.
A manual selection stays on the list being reviewed. Community GNSS
always recomputes the automatic estimates independently.

Within the population under consideration, we use each station's median,
then look for a unique group of at least three senders from at least two
slot times that includes more than half the eligible senders. The full span may
be at most 200 ms for time or 16 ppm for baseband. The proposed average
gives those stations equal weight. Once three terrestrial baseband
references are present, the automatic frequency comparison uses those
senders, keeping the less certain relay estimates available for review.
A terrestrial scale measurement supersedes a relay estimate for the same
sender. If equally large groups overlap, only their shared senders
can qualify and they must still form a strict majority. Disjoint ties
and small samples stay unchecked. For automatic timing, each sender's
measurement allowance plus its distance from the proposed mean must
stay within 250 ms. Data Pump removes all failing senders together,
recalculates the mean and repeats until stable. The remaining senders
still need two slots and a strict majority of the original population.
These are engineering screens. A valid check sequence and sender number
cannot authenticate a station or rule out shared clock errors or spoofing.

The slot reference follows the [FT4 and FT8 protocol description](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf)
and [WSJT-X guide](https://wsjt.sourceforge.io/wsjtx-main_en.html).
FT8 starts 500 ms into a 15 s slot. The FT4 leading ramp begins 452 ms
into a 7.5 s slot. A decoded standard sender can still contribute coarse
slot timing if the waveform fit fails. For a finer estimate the native
receiver fits delay, phase, carrier, linear frequency drift and sample
scale to the known waveform. It checks residuals and agreement between
the two halves and limits processing to eight fits per mode per decoder
window. The first valid decode can precede the final symbols, so the fit
can use an observed prefix covering at least 90% of the burst.

For sample scale, a fit must have a positive error estimate no larger
than 20 ppm and a corrected magnitude within 50 ppm. The estimate removes
any receive resampling already in effect. A safety allowance covers
sender and path uncertainty. It is larger for relayed FT4, where the
predicted downlink rate can be removed but the other station's uplink
velocity is unknown. A manual baseband update still needs three selected
senders and two slots, must exceed the estimated error and must improve
on an active calibration. The result can be useful when the receiver
clock is substantially off. Small errors may remain unresolved.

### Which frequencies get listening time

The first terrestrial full visits are normally 14.074 MHz FT8 and 14.080
MHz FT4. Discovery rotates through the entire terrestrial preset list.
At least every other full visit advances that rotation. The intervening
visits favor recent successful decodes, with a ten-minute expiry and
progressively less weight after unsuccessful visits. Each full visit
allows a complete scheduled waveform plus decoder time. A useful decode
earns another slot to hear stations on the other parity. Even channels
that sounded empty keep getting full visits for weak signals. If two
quiet visits would start on the same parity, the second stays for the
opposite slot too. A short check, interrupted visit or failed tune
cannot satisfy that obligation.

If the receiver missed the start of a burst, it can check up to six other
dials before returning for the next start. It allows for a sender up to
one second late, measures radio and audio setup time, budgets for both
retunes and keeps 0.9 s in reserve. A slow radio can leave no room for
extra checks, especially on FT4. A wall-clock jump ends the excursion.
The scan does not depart again if the return itself misses a start.

Each short look uses 512 ms of fresh audio. Narrow peaks in at least three
of four 128 ms spectra from 300 to 2900 Hz can raise a dial's priority
for up to two minutes. The peaks must move by at least two FFT bins
within a 78 Hz neighborhood. This reduces the influence of steady tones.
Other signals can produce the same peaks. These checks confer
no timing, calibration or location evidence. They leave the full-visit
rotation intact. Decoder state and partial audio never cross a retune.

**Satellite FT4** takes priority over both kinds of terrestrial visit.
While listening on Earth the scan checks for eligible passes once a
second. It stays on a lone eligible satellite across slots, rotates
overlapping passes after full listening intervals and resumes terrestrial
listening when none qualifies. A failed tune gets a short cooldown.
Physical PTT pauses advancement. The scan never enables split or sets
transmit power for a satellite. Ordinary tracking can remain stopped and
pending station edits stay unapplied.

Only direct LEO FT4 presets qualify. The scanner checks visibility and modeled downlink
Doppler uncertainty at both ends of a 7.5 s interval, including a 250 Hz
maximum uncertainty screen. The elements can be at most a day in the
future. Without a validated local correction covering the whole slot,
the [estimated displacement](matrix-satellite.md#offline-forecast-uncertainty)
must stay within 8 km at both ends. This preserves the original seven-day
budget for generic elements. With matching orbital parameters it allows
up to about 23 days for AO-7, 17 for RS-44 and 14 for FO-29. Recent
disagreement or fast orbital changes can shorten the interval. For
example, the higher-variability JO-97 and AO-73 scenarios reach the
limit after about two days. This screen governs receive-only calibration.
It does not change the general pass list or authorize any transmission.
The receiver repeats the check at the observed transmission before admission. This screening
cannot establish satellite identity, relay stability or actual accuracy.
It does not download orbital elements.

### Location used for FT passes

The scan starts with the most recently applied **local** Matrix or Legacy
satellite station. A remote destination, draft edit or preview does not
move the receiver. Without a session choice it loads the shared saved
station, falling back to Cedar Park, TX. The progress line identifies the
source and radius. A different site or radius cannot reuse the original
station's local Doppler fit. Changes to the search area happen between
captures and never change a stored station or a transmission plan.

The optional geographic estimate is experimental. A [Maidenhead
locator](https://www.arrl.org/grid-squares) describes the sender. A
receiver can hear a distant cluster across an [HF skip
zone](https://www.sws.bom.gov.au/Educational/5/2/2). **FT time** can
show an HF sender region for a unique majority of at least 12 stations
within 1800 km of a common reported grid, spanning six grids, three
bands and three slots. It is advisory only. Relayed grids do not locate
the receiver.

Starting the scan from **GNSS**, enabling its file output or checking
**Satellite FT4** puts 2 m FT8, 70 cm FT8 and 2 m FT4 immediately after
the first two terrestrial discovery visits. This gives the scanner
an early chance to check your position. For direct terrestrial signals
from 144 MHz to below 1 GHz, a majority of
at least five senders within 250 km of a common grid, across three grids
and two slots, can replace the unconfirmed default for this scan. The
estimated radius is at least 200 miles. To supersede an applied or saved
station, the cluster must also include at least eight senders, three
quarters of the local votes, three slots and at least three senders on
each of two bands.

* **VHF estimate overrides** means the two areas do not overlap. The
  scanner uses the received estimate even if the original station was
  entered with a five-mile radius.
* **VHF estimate refines** means the areas overlap and the received
  estimate has a smaller radius. Partial overlap is sufficient. If the
  declared area is equally precise or narrower, it stays in use.

The active center and radius drive pass selection, tuning and Doppler
correction. The scanner uses the [projected velocity across the estimated
area](../_ref/satellite/Astra-6.3/orbit-forecasts.md#doppler-across-an-estimated-receive-area)
to check the same 250 Hz limit. A broad area can still exclude a pass,
especially near culmination. The estimate is a search aid. Unusual
propagation and incorrect grids can mislead it.

The scanner keeps one vote per sender for 15 minutes on the same
receiver. Up to 64 senders share a fixed pool so a burst of HF traffic
cannot evict all local evidence. When support expires, is cleared or
becomes ambiguous, the next location check returns to the original
declaration. The scan never writes the inferred location to disk.

### FT scan checks

The native paced scan test uses a simulated CI-V radio and three concurrent
FT8 callers, each with a different chosen audio frequency and a relative
clock error of +17, +18 or +19 ppm. It checks selection across two slots,
prohibits keying, restores the dial on Stop, and recovers the +18 ppm mean
to within 2 ppm after an explicit Apply. A second paced check starts
in Manual, passes a quiet FT8 channel and obtains agreement on terrestrial
FT4. A virtual pass checks preemption and return to terrestrial audio.
Separate waveform tests cover FT4 drift and the slot-only fallback.
The RS-44 geometry check uses the
built-in orbit at its epoch, a receiver under the spacecraft and a second
look half an orbit later. These tests exercise controlled conditions.

The [Cedar Park recordings](../_ref/satellite/Astra-6.3/hf-ft8-replay.md#reproduction-and-limits)
show how the scan handles actual HF propagation and overlapping signals.
In the native replay each file starts with an empty list, an 8 kHz
stream, and its recorded first-sample time. No file can set the live
clock. The results below are relative slot estimates for those recordings.

| IC-7100 recording | Live-search FT8 decodes | Identified frames with timing | Senders selected for time | Proposed phase correction |
| --- | ---: | ---: | ---: | ---: |
| 3.573 MHz | 13 | 13 | 6 | −78 ms |
| 7.074 MHz | 21 | 21 | 10 | −88 ms |
| 3.573 MHz repeat | 8 | 8 | 7 | −99 ms |
| 7.074 MHz repeat | 55 | 44 | 0 | No unique majority |
| 10.131 and 432.174 MHz backgrounds | 0 | 0 | 0 | None |

The short activity check uses the same recordings in non-overlapping
512 ms blocks. An earlier check based on a single noise floor and
persistent peaks flagged 94 of 124 background blocks despite passing
synthetic noise tests. With a local noise estimate and a requirement
that peaks move, the check flagged 0 of 124 background blocks and
311 of 372 blocks from the four busy recordings. The [background
study](../_ref/satellite/Astra-6.3/hf-background.md) describes the
uneven spectrum and interfering carrier. These blocks share propagation
and equipment conditions. The counts measure scheduling hints on these
files only. They do not estimate weak-signal decode rates.

The receiver identified 86 frames across the six recordings. Only two
yielded a finer phase fit. None met the baseband frequency screen. Strong
agreement on a slot boundary does not establish clock accuracy at the ppm
level. Short-window phase jumps were the most common obstacle in this test.
Longer coherent projections and a local quadratic phase fit over 0.96 s
also yielded no qualifying estimate. Reconsider them if new measurements
show an advantage on known clock errors under representative fading.
Use a known time station or local reference when no clear improvement
is available.

A second check uses six [RS-44 downlink slots](../_ref/satellite/Astra-6.3/rs44-morning-pass.md)
from Cedar Park and Highland, with Doppler correction already applied.
The live decoder branch recovered 14 sender observations with starts
408–495 ms into those slots. All yielded coarse timing only. This checks
the FT4 measurement path independently of the live orbit and radio
checks. It does not establish absolute clock accuracy, successful on-air
frequency calibration or the accuracy of the current predictions.

Run the paced and retained-input checks with
`ctest --test-dir build/dev -R '^gui_legacy_ft(4)?_(cal_(scan|replay)|pass_scan)$' --output-on-failure`.
The replay needs the source-tree recordings and a little-endian host.
The tests do not require radio access, time-setting privileges or a network.

## Session frequency calibration

The separate frequency list offers measured audio scale and USB carrier
observations. Use one radio and one audio device throughout. Verify the
references before accepting them. Select **Apply calibration** to compensate
Legacy live receive audio and Matrix live FSK on the paired radio.
**Reset calibration** restores both values to zero and clears any prior
declaration. The applied pair survives Clear received, tuning changes and
audio restarts in the same process. Closing the application discards it.
Direct control matches the radio serial, while manual Legacy audio uses
the configured device name. Reset if different hardware reuses that name.

The measurements are oscillator error estimates in parts per million.
Positive baseband means a fast sampling clock. Positive shift means a high
local oscillator. Data Pump compensates sample rate first, then translates
the sideband in the appropriate direction, upward for USB and downward for
LSB. It leaves AM and FM untranslated. Unknown dials and translations
outside ±2 kHz also omit RF translation. The correction applies to
Legacy-owned receive PCM before its decoders and observers. A new capture timestamp
anchors the input sample position at the corrected rate. Output time
advances at 8 kHz, subtracting the translation filter's 64-sample delay
where active. This avoids applying the same ppm twice to elapsed time.

Matrix applies the paired calibration as live audio enters the FSK
receiver, using the capture sample rate and sideband mixer. Its raw PCM
observer still sees the original audio. A borrowed capture is processed
only once. At zero the ordinary signal path is unchanged. Applying the
correction leaves Fast audio, transmit audio, the radio dial, physical
oscillators and system clock alone.

### Oscillator declarations

The station row allows a wider search for a less stable peer. Under
direct IC-7100 control the native limits are **Free-run** for baseband
and **IC-7100** for shift. An RF reference by itself cannot qualify
the audio clock. The registry uses the combined allowance for two ends,
so a local ±0.5 ppm class corresponds to a 1 ppm pair. **Off** assumes
zero error and stays unavailable under direct control.

The IC-7100 sets the tightest supported hardware limits. A successful
calibration on that receiver can still improve centering. The ATS Mini V4
starts with a wider RF allowance and can qualify for the IC-7100 limits
under the [separate checks below](#ats-mini-v4-wwv-guide). Choose a tighter
model only if the peer supports it too. A clock sync or a small correction
by itself provides no accuracy evidence. The two clocks qualify separately.

The ordinary receiver fit uses the following checks.

* Two USB beats alone can determine a correction exactly. For tighter
  declarations the fit needs at least two beats and a third reference.
  The estimate uses twice the fit's sensitivity to beat errors times
  the largest of 5 mHz, carrier RMS and retained carrier scatter.
* With at least two WWV audio scales, the audio check uses the largest
  retained scatter plus phase-fit uncertainty and disagreement with
  the final estimate. A single scale can weaken the joint grade.
* The scan uses a provisional 0.1 ppm minimum uncertainty. These are
  engineering screens for a receiver search, without a confidence or
  holdover guarantee. Shared propagation can make several readings agree
  even when biased. See [NIST SP 250-67](https://www.nist.gov/system/files/documents/calibrations/sp250-67.pdf#page=145).
  Routine scans cannot establish the much tighter GPSDO model or prove
  that two oscillators share a reference.

In **Developer mode**, open **Legacy Modem → World map → Prior calibration**
to declare independently established accuracy. Choose **IC-7100** for
the same Free-run baseband and IC-7100 shift limits that selecting that
radio loads. **No declaration** withdraws the claim. This control leaves
the numerical corrections alone. IC-7100 is the sole prior class.
The operator is responsible for verifying any prior declaration.

The review heading shows the remaining minutes. Permission lasts up to
30 minutes from the oldest contributing observation or from declaring
prior calibration. Measured ATS qualification uses a shorter five-minute
limit from the oldest supporting observation. Applying the same readings again cannot renew them.
This provisional limit includes suspend time on Linux. Retuning, warm-up
and temperature changes can invalidate a calibration sooner. On expiry
an unsupported choice returns to the native model when station controls
are free. A wider peer allowance survives. The measured ppm corrections
remain in memory until reset or exit, even when marked stale.

### ATS Mini V4 WWV guide

1. Enable **Developer mode** and select **ATS Mini V4 (unsupported)**
   under **Radio control**. Connect the
   receiver's headphone output to a suitable computer audio input and
   select that device and channel. Use the same input, sample settings and
   receiver throughout. Leave enough headroom to avoid clipping. This is
   a manually tuned receive profile. It does not open a radio control port.
   Turning Developer mode off ends the guide and returns the profile to **Manual**.
2. On **Legacy Modem → World map**, select **Quick + time** and click
   **Guide WWV**. Use **ALL** band and **USB** (upper sideband) on the
   radio. Tune the **dial shown**, initially 4,999,000 Hz for 5 MHz WWV.
   Keep a wide SSB passband, squelch open, and leave fine tuning and
   SSB calibration unchanged. Do not center the beat by ear.
3. Click **Tuned · listen** once settled at each requested dial. The
   receiver ignores unconfirmed dials. **Skip dial** advances early.
   **Time scan → Stop guide** keeps partial results for review. A lost
   stream needs fresh confirmation. Changing the capture input, leaving
   the page or handing off radio control interrupts the guide.
4. Review the selected rows. **Apply calibration** changes live receive
   processing for the associated input. It leaves the radio and system
   clock alone. With sufficient evidence, select **IC-7100** under
   **Shift osc.** for USB inside the indicated interval. Retune both
   the physical receiver and the RF shift field to the working dial.
   **Free-run** remains the baseband model. A phase-only time proposal
   can correct a fraction of a second if the computer already has the
   right second. Review and hold it separately before any clock change.

The [community firmware manual](https://esp32-si4732.github.io/ats-mini/manual.html)
lists the ALL band from 150 kHz to 30 MHz, with SSB calibration stored
by mode and band. Check that your version supports these settings. The
guide uses the six [WWV frequencies](https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwv)
and omits 60 kHz. It starts at 5, 10 and 15 MHz for frequency separation,
then tries 2.5, 20 and 25 MHz. Quiet dials can advance after two seconds.
Clear signals can qualify after about ten seconds per dial. A retry
prioritizes the best previous signals. A useful dial can get 50 seconds
to resolve the audio clock once RF has enough support. Weak signals can
need longer or never qualify. See the [replay and simulated guide
results](legacy-time-survey.md#ats-mini-v4-receiver-tests).

**What qualifies.** The wider search is limited to explicitly selected
WWV USB outlets on this profile. It allows the modeled ±20 ppm RF error
plus 5 Hz, then recenters the signal for the usual ±25 Hz tracker. For
each RF vote the guide needs an eight-second coherent beat, a separate
spectral check over at least ten seconds and a WWV seconds cue from the
same capture. The cues must agree within 50 ms modulo one second. These
signals are unauthenticated. A different station, common propagation bias,
receiver processing or a mistuned dial can still fool the checks.

Two supported dials at least 2.5 MHz apart can yield a provisional RF
correction. To narrow the search, require three agreeing dials or repeat
both on separate visits with an intervening dial. Restarting capture at
one frequency cannot supply a second visit. An inconsistent identified
band or manual subset prevents qualification. Evidence ages out after
five minutes. The RF error estimate includes the full ±50 ppm sampling
allowance, observed scatter and a ±0.5 Hz path allowance on every beat.
The entire range across bands plus 0.1 ppm for drift must fit ±0.5 ppm
after correction. These are engineering assumptions. Shared bias,
temperature changes, different band memories or a large fixed BFO offset
can violate them. A checked zero adjustment can be useful when the
receiver already meets the tighter bound.

**When to stop.** Quick requires the RF check and either a usable WWV
modulation scale or evidence of variable tone spacing and variable
carrier on at least two supported bands. In the latter case it retains
the current audio correction. Silence, a carrier alone or a missing audio
measurement cannot prove that more listening is futile. Quick + time
also needs a reviewable clock proposal. While the guide is collecting
evidence, stop it before changing the selected rows or applying a result.

The stored RF correction and measured class apply only within the USB
dial interval checked on this input. The audio-rate correction follows
the input. Legacy uses raw samples during a fresh time comparison.
Matrix Console uses the correction for matching live receive audio.
Fast keeps the uncorrected allowance. No transmit or satellite settings
are calibrated. Recheck after warming up, retuning into another receiver
memory, changing inputs, or moving the receiver. Reset if the configured
input name now points to another physical device.

### What the scan proposes

A steady carrier is enough to start measuring frequency. Decoding its
date or second markers may take longer or fail altogether. For example,
the [60 kHz survey](legacy-time-survey.md) found a strong tone but no
reliable code. A single carrier also leaves two oscillator errors unknown.
Two separated beats can give a **Provisional** result. Neither row is
automatically checked until corroboration arrives. You can still select
them manually. Check station identity and use the same receiver and
audio device throughout.

The [frequency list](../src/gui/legacy/frequency_choices.hpp) has 32
fixed slots, enough for the full catalog. Each RF frequency gets at most
one USB carrier and one WWV audio-scale entry. AM and USB observations
of the same modulation share a vote. A new scan starts fresh automatic
comparisons. Earlier rows remain available for manual review. Clicking
a row takes over selection and freezes checked readings. **Clear received**
restores automatic selection and discards observations, keeping the
active corrections.

The [history](../src/gui/legacy/frequency_history.hpp) retains up to 24
minute summaries per entry. It keeps the longest eligible fit each
minute of capture, taking the latest on ties. A fresh capture starts
a separate summary. The mean uses readings within 15 mHz of the carrier
median or 10 ppm of the modulation median, requiring more than half to
agree. Repeated display updates of one overlapping fit cannot manufacture
support from multiple frequencies. During automatic scanning, individual
frequency readings older than 30 minutes expire, even within a row that
was just updated. The remaining observations are reassessed. This does
not reset a correction already applied. Clock evidence retains its
separate one-hour limit and wall-clock discontinuity checks.

**Direct WWV measurement.** A clear measurement of the keyed 100 Hz
modulation or the spacing of standard-tone sidebands gives the audio
clock its own reference. Automatic selection
prefers a phase fit whose reported error allowance plus retained scatter
is at most 10 ppm. Within a minute, a later fit that loses this quality
cannot displace an earlier qualifying one. One such estimate is enough
for **Apply audio only** when it resolves a change. The stand-alone
scale preview identifies a single source. Applying it
preserves any existing RF adjustment and its age. Quick keeps looking for
RF evidence until it has agreement or the operator stops the scan.

When several qualifying frequencies are available, the largest untied
group spanning at most 10 ppm must contain a strict majority of those
frequencies. A split leaves the choice to the operator. Weaker estimates
cannot outvote that group. Its weighted audio estimate stays fixed while
the scanner checks the RF carriers. Even a plausible carrier-only result
can give a biased audio estimate when extrapolated back to zero RF.

**Carrier agreement.** Automatic selection considers carrier pairs,
WWV scales against beats and the combined fit. The largest untied
carrier group must contain a strict majority of usable carriers and
agree with a candidate to within 15 mHz. Three agreeing carriers can
support a proposal by themselves. With a qualified direct scale, two
agreeing carriers can establish RF even when their separation makes
the carrier-only audio estimate unreliable. A disagreement leaves
the direct audio estimate available on its own.

Without a qualified direct measurement, a single weaker WWV scale needs
a separate carrier-only estimate agreeing within 10 ppm. Two or more
weaker scales need their own untied majority for audio-only review.
In this lower-quality group an independently corroborated carrier fit
can help resolve a split. An isolated pair cannot do so.

**Plausibility.** For automatic suggestions the IC-7100 limits are the
local receiver model's ±50 ppm for audio and ±0.5 ppm for RF. Manual
radio control uses the free-running audio allowance and the general
±20 ppm RF range. A carrier-only audio estimate must also pass a
sensitivity check against the audio allowance, using the same factor
of two and beat errors as the oscillator declaration check. These
limits guide recommendations. Readings remain visible for diagnosis
and explicit review within the wider native fit limits. No estimate
is clipped to a preferred value. See the
[parked IC-7100 check](legacy-time-survey.md#parked-ic-7100-cross-check).

### Short-scan RF cross-check

This fallback leaves the joint fit and its 15 mHz residual gate intact.
It uses only fresh WWV USB carriers with coherent fits of at least eight
seconds. If an older phase history fails, the [carrier tracker](../include/datapump/legacy/time_carrier.hpp)
can retry its latest eight seconds with the same coherence and alias
checks plus a check on the newest second. It credits only that interval.
A failed retry cannot extend a stale lock.

The [RF calculation](../src/gui/legacy/rf_cross_check.hpp) tests all
subsets of at most six dials. A unique largest group must include more
than half of the observed WWV carrier frequencies, span 2.5 MHz or more
and reach at least 5 MHz. The following provide corroboration.

* With three or more agreeing carriers, at least two need a 16-second
  lock or consistent repeat visits.
* A pair can qualify with separate repeat visits on both dials, or
  with a WWV second cue and a matching spectral measurement on each
  of the same two captures. For the latter the phases must agree
  within 50 ms modulo one second. The two individual RF estimates
  at zero audio error must agree within 0.025 ppm, or there must be
  a common RF setting keeping both residuals within ±0.15 Hz across
  the **entire** allowed audio range. The latter check accommodates
  the larger fractional effect of a given number of Hz at 2.5 MHz.
* With only two coherent frequencies a higher, distinct frequency of
  at least 10 MHz can independently check the estimate. The
  [fading-line detector](../include/datapump/legacy/time_rf_support.hpp)
  combines isolated one-second peaks over 10–16 seconds. It checks both
  halves, dispersion, recent signal and competing peaks. A strict
  majority of eligible higher lines must agree. These measurements
  cannot generate a time cue or baseband fit. A single spur can still
  resemble a carrier.

Each dial keeps one vote. Its RF-only history allows 15 mHz plus
0.02 ppm of RF scatter around the median, requires a majority and
requires the latest visit to agree. Three successive separate visits
within that tolerance can establish a new stable interval after motion.
The stricter audio and joint histories remain separate. The time and
carrier analyses can share the same samples and propagation errors.

The RF projection allows a common audio error anywhere in the receiver
class and ±0.15 Hz of path error per coherent beat. A second calculation
uses ±0.25 Hz per beat. The respective interval widths must be at most
0.081 and 0.121 ppm, and the second interval must fit the radio model.
A higher supporting line intersects the second interval using at least
±0.25 Hz or its own larger allowance plus the audio uncertainty.
The starting estimate is the first interval midpoint or the midpoint
of the all-audio intersection when that alternative was needed.
Even with matching timing cues, any proposed change is limited to
1.5 times the distance to the nearest edge of the second interval and
must reach 0.005 ppm. This reduces the modeled error at both edges.
A small step can therefore be quite different from the estimated center.

These are engineering screens with no specified coverage probability.
The operator can review the assumed range and any supporting line.
The RF calculation cannot infer an audio correction or unlock a
tighter oscillator class. A separately qualified direct WWV scale
can still be offered with it. See the
[parked receiver results](legacy-time-survey.md#quick-scan-under-fading).

### When to leave the clocks unchanged

Quick checks the **currently applied** RF correction for this receiver,
including zero on an uncalibrated radio. If two matching, spectrally
supported WWV cues corroborate an RF range containing that setting,
the operator can still review a separately qualified WWV audio scale.
When the current audio setting lies within that scale's uncertainty,
the cross-check leaves it unchanged too.
In the absence of such a scale, stopping with both settings unchanged
requires positive evidence of variability on two distinct bands.

* For each band the median peak location must change by more than
  15 mHz between halves, or the upper quartile of absolute departures
  from the median must exceed 15 mHz. This uses actual one-second
  peak estimates before the 150 mHz uncertainty floor.
* The [sideband detector](../include/datapump/legacy/wwv_spacing.hpp)
  must also see inconsistent spacing. It checks disjoint intervals for
  apparent slopes beyond +50 and −50 ppm with more than 0.10 radians
  of residual phase RMS. When a standard tone is present it takes
  priority. Variation in the keyed code can also corroborate a standard
  tone with that residual and a half-window slope difference over 20 ppm.
  A missing tone or an unidentified carrier supplies no such evidence.

For a fading lower band only, a 5–7 second lock within 75 mHz of its
10–16 second spectral estimate can corroborate a **hold**. Both bands
still need timing cues and spectral checks within their respective
captures. The higher band needs a full lock, at least 5 MHz and at least
2.5 MHz separation. The lower line has to match the higher band's RF
estimate within 0.15 Hz. Both must fit the current setting within the
path and audio allowances. The higher band alone supplies the displayed
range. The lower one never votes for a frequency adjustment.

**Reference limited** describes the resolution of this short observation.
It cannot demonstrate oscillator stability in isolation. A common path
bias can imitate an RF error, and selective fading or receiver noise can
disturb the sideband phases. The thresholds are engineering choices.
Silence, insufficient independent evidence and unresolved disagreements
leave the scan running. No hold changes a correction, renews its age or
unlocks an oscillator class. **Quick + time** still requires a reviewable
time cue. See the [quiet-site trials](legacy-time-survey.md#quiet-site-quick-scans).

### RF-only review

**No calibration applied** means the operator has yet to apply a
correction in this session, or has reset it. A stored correction is
associated with its receiver. The IC-7100 scan can return to Manual
while retaining suggestions for the paired radio. A failed joint fit can
now report the reason, including an out-of-range inferred sample rate,
insufficient frequency separation or carrier mismatch. The inferred
value can include propagation error.

On **Stop**, if the ordinary automatic fit has no suggestion, Data Pump
checks whether an RF adjustment alone could help. All current rows must
be stable carriers. The WWV USB frequencies must span at least 5 MHz.
Every row constrains the result, including LF measurements. A WWV
audio-scale row, a conflicting carrier or manual selection can prevent
this fallback.

The [RF calculation](../include/datapump/legacy/frequency_fit.hpp)
intersects the possible combinations of one common audio error and
one RF error across all readings. It then projects that set onto the
RF axis. With at least three WWV USB frequencies it takes the midpoint
for an assumed ±0.15 Hz per beat and ±200 ppm audio error.

With **only two WWV USB carriers**, at least one fit must span 16 seconds,
twice the minimum lock. Both must admit a common fit within ±0.15 Hz
per beat using the receiver's audio model (±50 ppm for the IC-7100).
For this pair the proposal moves only to the nearest edge of the wider
range below. Each beat must independently support the direction and size
of the step across the entire local audio allowance. The wider RF range
must also lie inside the receiver model.

Both methods repeat the projection allowing ±0.5 Hz per beat and ±200 ppm
audio error. The proposal must reduce absolute RF error throughout this
wider interval relative to the current correction. A range reaching the
supported RF limit is rejected. **Apply RF only** leaves the same
receiver's audio correction and its age intact. It cannot unlock a
tighter oscillator declaration. See the [two-carrier measurements and
replay](legacy-time-survey.md#two-carrier-wwv-retry).

These allowances are engineering choices. The displayed interval is
conditional on the model. HF propagation can exceed it, and several
frequencies can share a bias. [Lombardi's WWV measurements](https://www.arrl.org/files/file/QST/This%20Month%20in%20QST/2023/03%20mar%2023/QST%202023-03%20Lombardi.pdf#page=4)
show short-term skywave changes even with independently disciplined
receivers. [Fernandes and colleagues](https://www.frontiersin.org/journals/astronomy-and-space-sciences/articles/10.3389/fspas.2026.1713968/pdf#page=15)
reported heavy-tailed daytime Doppler residuals on a different 10 MHz
path. Neither study establishes a Cedar Park error bound. See the
[partial three-frequency case](legacy-time-survey.md#partial-wwv-scan)
for the distinction between a possible RF improvement and a measured
sample-clock calibration.

### How the measurements combine

For nominal USB beat `N`, dial `D`, fractional audio error `a` and fractional
RF error `b`, the raw beat is `F = (N − D b)/(1 + a)`. Re-observation
reverses existing corrections first. The [WWV estimator](../include/datapump/legacy/time_scale.hpp)
uses the keyed 100 Hz modulation in AM or the phase difference of the
two translated sidebands in USB. It checks pulse structure and phase
consistency over 30–60 seconds. The [NIST broadcast reference](https://www.nist.gov/calibrations/upload/sp250-67.pdf#page=55)
describes this modulation.

On WWV USB, after a live WWV timing cue, a second estimator can also
use the [standard audio tones](https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwv/wwv-and-wwvh-digital-time-code)
at 440, 500 and 600 Hz. A 1 kHz beat places the sidebands at 1000 ±
the tone frequency. Their phase difference cancels common carrier
rotation. Half-second groups of 50 ms Hann projections must cover at
least nine seconds within a 10–12 second window. The whole and both
half fits must each have at most 0.08 radians RMS residual. The error
allowance adds the half-slope disagreement, twice the residual divided
by the baseline (both converted to ppm) and a 1 ppm floor. An allowance
over 10 ppm fails this fast route. The longer qualified 100 Hz scale
takes precedence. All estimates on one RF share one audio vote.

With qualified direct measurements the scanner first averages the selected
audio scales using the row weights below. It holds that fractional error
`a` fixed and estimates `b = Σ w D (N − F (1 + a)) / Σ w D²`.
The RF error allowance includes the audio error allowance multiplied
by `|Σ w D F / Σ w D²|`. RF scatter is checked in observed beat Hz.
The displayed audio allowance includes retained scatter, phase-fit
uncertainty and disagreement with the chosen mean. The 10 ppm quality
threshold is an engineering screen and supplies no guarantee of absolute
frequency accuracy.

Without a qualified direct scale, the [joint estimator](../include/datapump/legacy/frequency_fit.hpp)
fits `F − N = N x + D y` with `x = −a/(1+a)` and `y = −b/(1+a)`.
Each selected scale contributes a constraint equivalent to a 1 kHz
reference with zero RF term.
It combines every selected pair with weight
`w_i w_j (N_i D_j − N_j D_i)²` in those linear coordinates before
converting back to ppm. Nearly identical dial geometry carries little
weight. Two scales alone supply no RF information. This two-column
determinant identity produces the same result as
[weighted least squares](https://www.itl.nist.gov/div898/handbook/pmd/section1/pmd143.htm)
on the original rows. See also [Dereziński and Warmuth](https://arxiv.org/abs/1705.06908)
on determinant-weighted subsets. Data Pump enumerates the pairs directly.
For example, four carriers and three scales give six carrier pairs and
twelve carrier–scale comparisons. The displayed 18 pairs still come
from only seven observations, possibly from fewer transmitter sites.

Row weight increases with coherent duration up to 30 seconds. References
more than 3,000 km beyond the nearest selected site receive a quarter
weight. These are practical preferences. The geometry screen assumes
5 mHz per full-weight beat and approximately 5 ppm per WWV scale.
The fit rejects insufficient separation, more than 15 mHz RMS or
30 mHz worst carrier residual, conflicting scale estimates and errors
outside ±200 ppm audio or ±20 ppm RF. The RF checks remain unweighted
so neither low weight nor extra modulation rows can hide an incompatible
carrier. Residual RMS measures agreement, not physical accuracy. Fading,
propagation and common station errors remain possible. See the
[Cedar Park comparison](legacy-time-survey.md#comparing-frequency-references)
for a precise-looking pair contradicted by other evidence.

## Numeric boundary for radio time

An unauthenticated transmitter can send a plausible but false date. Verify
the proposed correction independently before applying it. Parity, repeated
frames and a steady audio clock establish consistency only. **No reception
automatically sets the system clock.**

The receiver follows the [early validation and allowlist guidance](https://cheatsheetseries.owasp.org/cheatsheets/Input_Validation_Cheat_Sheet.html)
at three stages.

1. Each decoder checks its own protocol and emits only numbers. A complete
   calendar has a [fixed source ID](../include/datapump/legacy/radio_time.hpp),
   UTC milliseconds and a measured sample position. The audio carrier is a
   local setting. The [capture check](../include/datapump/legacy/time_admission.hpp)
   requires an allowed preset and source, the encoded year range, the
   source's exact second boundary and an edge within processed audio.
   For example, WWV reports second 59, BPC uses 20-second boundaries and
   PCSK225 uses three-second boundaries. Local calendar offsets can move
   the UTC date across the end of a year.
2. The monitor keeps one latest [numeric fix](../include/datapump/legacy/clock.hpp)
   for the current capture. A gap or retune revokes it. Only local capture
   logic supplies pacing and the steady-clock timestamp. UTC and this
   timestamp let review recompute a correction after a delay. An invalid
   observation at review clears the latest value and leaves a local reason
   code. It cannot change a value the operator has already held.
3. Review rechecks the held value, clock continuity, age and pacing before
   the operator's explicit write. The platform setter receives a numeric
   UTC target and local timing and cancellation information. No radio
   label, broadcast character, buffer length or station identifier is
   passed to it.

[Display observations](../include/datapump/legacy/time_observation.hpp)
have a separate fixed-size history of the latest 16 events between polls.
Older annotations can roll off without affecting the latest fix. A time
of day, tick sequence, HLA or BPL candidate, or extended WWVB symbol
cannot supply a clock adjustment. The GUI renders its own labels from
numeric fields for the World map and waterfall. They bypass chat, command,
station and message processing.

The native monitor tests check source and preset pairs, unsupported numeric
IDs, date and cadence limits, sample bounds, discontinuities and bounded
history. The review tests use fake setters for clock changes and check
that the worker receives only the held observation. These tests establish
data handling for those cases. They cannot determine whether a station
is honest or the receiver path is calibrated.

## Timing accuracy

**Copy time list** includes the local clock's UTC reading to milliseconds.
For a dated broadcast this corresponds to the decoded edge. For a WWV
phase cue it dates the block used to measure the correction. The first
line may include one of the following audio timing indications.

- **lag 125 ms** means the provider dated the end of that audio block
  about 125 ms before the callback. Data Pump has already accounted for
  this interval. Do not subtract it again. This is a local estimate, and
  can include driver buffering and scheduling.
- **callback only** means no provider date was available. Unmeasured
  buffering can make the proposed clock run slow.
- **extrapolated** means the sample calendar continued without a fresh
  provider date. Its starting point may itself have used callback time.

A provider timestamp cannot measure the radio's complete internal delay.
Multiple frequencies received through the same path can agree while
sharing a bias. The audio and review paths bracket wall readings with two
steady clock readings. They use the midpoint and retry up to twice if the
bracket exceeds 2 ms. A repeatedly delayed pairing cannot provide a live
clock target for that block. This limit controls local clock-read skew
only.

On Linux, **Host vs raw** flags a large measured rate difference between
the local steady clock and the raw hardware clock over roughly 5–30 s.
The advisory appears at an absolute difference of 100 ppm or more, an
engineering threshold. A positive value means the steady clock advanced
faster. Linux can adjust both wall and monotonic clock rates together
while [the raw clock runs without those corrections](https://man7.org/linux/man-pages/man3/clock_gettime.3.html).
That adjustment may be appropriate. The difference cannot establish
either clock's UTC error or identify which service is running. It has
no weight in the correction and does not change synchronization settings.
Recheck against a fresh radio observation after a sync. The
[December comparison](legacy-time-survey.md#quick-time-and-the-host-clock)
explains what can be established without a calibrated input.

Millisecond display units describe the adjustment's representation. They
do not establish millisecond accuracy. Each decoder identifies a UTC
reference and its sample count. The capture owner maps that sample count
to the steady clock. Legacy capture asks for a provider timestamp at the
first logical sample of each block. Where available, this date is mapped
to steady time at capture and advanced to the end of the block. Undated
audio, including detached observations of another modem, uses the callback
arrival time. Decoder positions are measured back from that boundary so
worker and display queues do not add a further time offset. Gaps and dial
changes invalidate the latest reading but preserve an explicit hold.
Propagation, receiver filters, USB audio buffering,
resampling, capture timestamps and local clock drift can contribute error.
Unknown complete receive-path uncertainty is displayed as **UNCALIBRATED**.
An explicit supplied uncertainty is rounded up when shown.
The preview uses three or four lines, each at most 68 characters. Important
errors appear first. **Paced input** means that the capture owner observed
plausible real-time sample delivery. A recording played at normal speed
can satisfy that condition, so it supplies no proof of a live RF source.

[NIST's radio broadcast FAQ](https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwv/nist-radio-broadcasts-frequently)
distinguishes transmitter accuracy from propagation delay at the receiver.
Its ordinary reception figures do not calibrate Data Pump's audio path.
The more detailed
[NIST SP 250-67 discussion](https://www.nist.gov/system/files/documents/calibrations/sp250-67.pdf)
also distinguishes path-corrected uncertainty from casual reception.
Its approximately one-millisecond discussion assumes propagation work
beyond the present decoder tests. Time broadcast formats supply no Legacy
signature. A format-valid decode does not prove the source's identity or
that captured audio is a current radio broadcast.

## Operating-system support

The application injects its existing Linux or Windows clock service into
the Legacy clock job. This shares the supported operating-system path and
its error handling. A dated target supplies UTC microseconds together with
the corresponding steady-clock instant. The service advances that target
through its own permission and execution delay before applying it.

The shared Linux service uses the running Data Pump executable's existing
noninteractive privileged clock command through `sudo -n`, with an
eight-second deadline and cancellation. Its native command calls
[`clock_settime(CLOCK_REALTIME)`](https://man7.org/linux/man-pages/man2/clock_settime.2.html).
The operating system must already grant the required permission. Linux
uses the system-time permission described under
[`CAP_SYS_TIME`](https://man7.org/linux/man-pages/man7/capabilities.7.html).
The helper is launched with fixed argument fields through the existing
service. It runs no shell. See the maintained
[platform clock support](fast-mode.md#receive-time) for installation details.

Windows converts UTC milliseconds to `SYSTEMTIME` and calls
[`SetSystemTime`](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-setsystemtime).
The process must already hold the Windows system-time privilege. The
function's documented temporary privilege enabling is part of that API.
Browser builds have no clock setter and keep synchronization unavailable
while still showing the preview. A standalone review without an injected
setter also keeps synchronization unavailable.

## Checks on 18 December 2026

The standalone native C++ checks use injected wall and steady clocks and
an injected setter. They exercise positive and negative corrections,
elapsed review time, a new source arriving during Hold, external clock
steps in both directions, stale and historical observations, calendar
limits, malformed metadata, unsupported platforms, permission failure,
readback error, repeated application and a one-year date correction.
The native GUI clock-job tests additionally delay an injected permission
service, receive a new station during application, invalidate latest time
without losing the hold, check cancellation and verify the four-line view.
An additional test passes paced, synthetic PCSK225 PCM through the live
monitor and controller, holds its correction, then initiates sync against
an injected permission failure. No other action in that sequence requests
a write. The failed attempt remains visible.
The default readers are inspected without invoking their setter. No test
changes the host clock. These checks establish the calculation and action
boundary. They do not qualify physical time-transfer accuracy or prove
that a particular installation has clock-setting permission.

## Reception and calibration checks on 23 December 2026

The [recorded survey](legacy-time-survey.md) covers the original
hardware observations and native replay. The GUI tests use a simulated
radio, injected elapsed time and fake clock setters. They exercise all six
WWV USB settings, repeated quiet sweeps beyond the former deadlines,
manual Stop, page exit and restoration of the prior scan queue and radio state.
The live-paced [scan fixture](../tests/test_gui_legacy_live.cpp) stops
after one manually selected 1 kHz beat. A fresh scan makes an empty
first sweep. Three matching beats on distinct frequencies during the
retry let Quick finish without a second Start. The test
checks the restored dial, automatic frequency selection and absence of
a clock proposal or an applied correction. Another case retains a
synthetic PCSK225 calendar while checking a USB carrier on the DCF77
dial. It does not establish DCF77 reception or physical tuning latency.
Separate [decision tests](../tests/test_gui_quick_timing.inc) cover
single-source review, conflicting readings, stale evidence and scan
termination. The half-second screen needs 4,000 samples.
Synthetic silence, noise, stray tones and weak references exercise that
decision separately from full calendar validation.

Receive calendar tests compare the physical time of corrected PCM after
300 and 540 seconds with positive and negative 200 ppm input errors.
They exercise loss and replacement of hardware timing anchors. Without
separate input and output rates an extra ppm factor would produce 60
and 108 ms error at those durations. These arithmetic and integration
tests cannot bound the delay of an actual sound card or receiver.

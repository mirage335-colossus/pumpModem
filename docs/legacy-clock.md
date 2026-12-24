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

## Scan and review several references

On **Legacy Modem → World map**, choose a scope and a precision target,
then **Scan time · IC-7100**. The scan uses direct USB control and the
paired codec for a receive-only scan. **Stop time scan** or leaving
World map ends it early. Check the site shown above the map. Change it
by applying the local station on Legacy Satellite. A saved station is
used when available, otherwise the initial location is Cedar Park, Texas.

* **Regional** ranks supported calendar services by
  [estimated station distance](legacy-time-geography.md). It visits three
  to six presets, favoring nearby LF and USB references. It prefers USB
  over a duplicate filtered WWV AM path.
* **WWV USB** covers six off-carrier USB presets from 2.5 to 25 MHz.
* **All supported** includes the 24 distinct supported IC-7100
  dial and mode combinations, including AM and marker services.
  Where several services share a setting the closest plausible service
  supplies the decoder profile. Select an alternate service directly if
  needed. The ordinary Frequencies scan queue remains unchanged.

The [scan controller](../src/gui/legacy/time_scan.hpp) starts dwell with
acknowledged tuning and fresh capture. A capture break restarts dwell.
Physical PTT pauses scanning. These targets describe **repeatability**.
They cannot guarantee accuracy or even reception.

| Target | Continuous listening per setting | Dated observations | Adjacent time tolerance | Beat tolerance |
| --- | --- | ---: | ---: | ---: |
| Quick | Adaptive, up to 210 s on first visit or 300 s on retry | 1 per useful dial | No comparison with one frame | 15 mHz |
| Standard | 245–300 s | 2 | 50 ms | 10 mHz |
| Fine | 365–540 s | 4 | 10 ms | 5 mHz |

**Quick** is the default. It looks for useful corrections across
frequencies. A time code and a carrier estimate can mature at different
times. Tuning, capture startup and GUI polling add to the listening times.

* A quiet [half-second screen](../include/datapump/legacy/time_activity.hpp)
  moves on immediately. A narrow line without further evidence can take
  about 10 seconds to rule out. The screen cannot identify a station.
* A steady carrier can finish after 20 seconds of audio with ten stable
  updates. A fading signal can take longer. The stability test governs
  when to move on. Only the separate fit can propose a correction.
* While seeking a date, an active WWV setting gets at least 65 seconds
  to reveal markers, phase or an audio scale. A developing code on a
  calendar service gets time to finish, up to the visit limit. Waiting
  for a second calendar on the same dial cannot establish agreement
  across frequencies.
* Quick ends after a visit with both goals met. It needs at least
  two agreeing full UTC readings on distinct frequencies and a
  corroborated two-oscillator estimate. The latter usually takes three
  agreeing USB carriers or two with corroborating WWV modulation.
  Relative phase can still be selected for review.
* Otherwise Quick can revisit inconclusive dials once, prioritizing
  timing evidence and carriers over quiet settings. A second quiet
  check uses eight seconds of audio. The longer budget gives a weak
  or intermittently modulated signal another chance. When only time
  evidence is missing, Quick skips services without a calendar decoder
  and settings where this scan has already decoded a date on the same RF.

**Standard** and **Fine** visit every setting in scope. After the minimum,
both the stated number of consistent dated observations and ten stable
carrier updates are required for early advance. Use these modes to look
for weaker signals or check for conflicting stations. A long sweep can
exceed the one-hour review lifetime. Neither mode authenticates a signal.

**Stop time scan** collects already published results from the current
dial and reviews the available readings before restoring the radio.
The status shows how many time and frequency rows were checked. Starting
a new scan requests fresh suggestions in both lists. Earlier rows remain
available for manual review. A manual change during the current scan
takes precedence for that list, including at Stop. A lone time reading,
an uncorroborated frequency pair or a split vote can still leave a list
unchecked. Stopping never applies calibration or writes the clock.

### How Quick budgets extra readings

Quick estimates how much each dated frequency influences the mean.
For example, two readings 12 ms apart move the average by 6 ms if either
one is dropped. Quick can move on to just the frequency measurements.
For a 40 ms difference, that change is 20 ms. Quick then looks for
additional dates during the first sweep. A third reading halfway between
the first two brings the largest change down to 10 ms.

The **dates** count in scan progress compares the checked full dates
with the current target. The target uses the observed range divided by
10 ms, rounded up and limited to two through four frequencies. It can
drop once omitting any one reading moves the mean by at most 10 ms.
Four is a listening budget. Quick may finish with more scatter, and
won't launch another sweep just to refine an agreeing pair. Partial
phase cues remain available separately. This heuristic estimates
repeatability only. Frequencies from the same broadcaster can share
clock and path errors, and a biased group may agree very closely.

### Carrier checks before a minute frame

**Carrier gap** means Quick is measuring a USB carrier on another
frequency before starting the next time-code observation. The relevant
codes repeat on minute boundaries. See the
[WWV and WWVH format](https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwv/wwv-and-wwvh-digital-time-code),
[WWVB format](https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwvb/wwvb-time-code-format),
[MSF format](https://www.npl.co.uk/getattachment/2afd4c3b-fc8d-486c-b2b9-fc9a5a66394c/msf-time-date-code-2019.pdf#page=1),
[JJY format](https://www.nict.go.jp/en/sts/jjy_signal.html) and
[PTB description of DCF77](https://www.ptb.de/cms/fileadmin/internet/fachabteilungen/abteilung_4/4.4_zeit_und_frequenz/pdf/2011_PTBMitt_50a_DCF77_engl.pdf#page=11).
Quick uses this opportunity only before an unstarted WWV, WWVH, shared
60 kHz, JJY or DCF77 visit. Once started, acquisition stays on that dial
through the usual dwell decision. For example, WWV can need a preceding
marker and two consecutive frames.

A full dated observation from this scan supplies the minute phase.
Quick advances it from the sample timestamp by monotonic elapsed time.
The computer's date can be wrong. A clock step, conflicting minute
phases, a possible midnight transition, manual selection or a lack
of dated evidence within five minutes rules out this scheduling hint.
No observation authorizes a clock or calibration change.

Quick requires at least 48 seconds of lead time. It allows 12 seconds
per handover, 20 seconds for a beat and four seconds of pre-roll.
It favors an unmeasured USB carrier well separated from both the next
RF and existing beats. It probes at most one later setting per opening
and each candidate at most once per first sweep. The return deadline
includes device startup and remains fixed across capture interruptions.
Each retune starts a new decoder and coherent fit. The regular visit
stays available if a date is still needed or the carrier failed to
settle. Device delays, physical PTT or an incorrect phase estimate can
still cost a frame. Standard and Fine keep their uninterrupted sweeps.

The [mock-radio check](../tests/test_gui_legacy_live.cpp) uses a
synthetic PCSK225 calendar, a separate USB tone and a return to the
DCF77 dial. It advances the dwell clock to exercise the deadline. It
checks for a fresh capture on return and retains the first date. It
doesn't measure physical tuning latency or demonstrate a DCF77 decode.

The time list retains up to 16 numeric corrections. It initially checks
the largest untied strict majority within 100 ms, requiring at least two
distinct RF frequencies. Each frequency supplies at most one vote,
preferably its latest full calendar. With two regional readings, those more than
3,000 km farther away than the nearest reference are left for manual
review. Distance is a heuristic for propagation conditions. Many outlets
can share a reference clock. Vote counts do not establish independence,
authenticity or a propagation delay. There is no automatic time-zone
shift. Stations with a valid date that differs by an hour or day may
still provide a **1 h** alternative using the nearest hour.

Click a row to take over selection. **Hold average** freezes the arithmetic
mean of the checked signed offsets, rounded once to microseconds. Check the
count, range, sign and any ambiguity before **Sync system clock**. With
nothing checked, **Hold latest time** still reviews an individual full
reading. A capture gap invalidates the current decoder, while recent
numeric choices remain available across retunes. Stale choices and
choices invalidated by a local clock step expire. **Clear received** clears
the lists and restores automatic selection. A new scan also restores
automatic selection while keeping earlier readings visible. Release an existing hold
separately. A change in selection never initiates a clock write.

### Partial time

The WWV detector can supply the nearest second, minute or hour when the
date is unresolved. A single phase observation stays unchecked. Live WWV
phase readings from distinct frequencies can be checked together when
their actual signed corrections agree within 100 ms. A dated reading
takes priority on the same frequency. A phase estimate can supplement
a dated consensus, or corroborate a single matching dated reading.
Ambiguous splits and conflicting dates require review. Phase readings
cannot satisfy the scan's requirement for two full calendars. Always
check the assumed cycle before holding the average. FT8 and the nearest
hour alternatives derived from a conflicting calendar remain manual.

The FT8 cue uses three to five distinct recent live slots with corrections within
one second of the expected starts and no more than 250 ms total spread.
The median slot offset assumes the nearest 15-second cycle. It is affected
by the transmitting clock and path. FT4, archived searches, an isolated
FT8 decode and an unresolved tick do not contribute. Check the local
cycle before selecting any relative estimate. A wrong cycle can look
precise. Only explicit Time presets enable broadcast time decoding.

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

Only classes in the **Radio control** menu can qualify. The IC-7100 is
currently the sole supported hardware class, so even an excellent
measurement on that radio leaves the same two limits in place.
**Apply calibration** still corrects measured offsets. A less stable
radio added later could qualify for the IC-7100 limits. Choose a tighter
model only if the peer supports it too. A clock sync or a small correction by itself
provides no accuracy evidence. The two clocks qualify separately.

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
the numerical corrections alone. ATS Mini V4 remains a wider RF allowance
for a peer. Neither ATS nor GPSDO is currently a selectable hardware
class or a prior calibration.

The review heading shows the remaining minutes. Permission lasts up to
30 minutes from the oldest contributing observation or from declaring
prior calibration. Applying the same readings again cannot renew them.
This provisional limit includes suspend time on Linux. Retuning, warm-up
and temperature changes can invalidate a calibration sooner. On expiry
an unsupported choice returns to the native model when station controls
are free. A wider peer allowance survives. The measured ppm corrections
remain in memory until reset or exit, even when marked stale.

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
support from multiple frequencies.

The automatic selection considers each carrier pair, each candidate
WWV scale against each beat, and the joint fit. The largest untied
carrier group must contain a strict majority of usable carriers and
agree with a candidate to within 15 mHz. Three agreeing carriers can
support a proposal by themselves. Two require corroboration as described
in [scan and review](#scan-and-review-several-references). A single
WWV scale must agree with the carrier-only audio estimate within 10 ppm.
Two or more scales in an untied majority spanning at most 10 ppm can
suggest audio calibration alone. A corroborated carrier group can
resolve a split between competing scale estimates. A lone pair cannot.
Audio-only calibration leaves the active RF correction unchanged.

### How the measurements combine

For nominal USB beat `N`, dial `D`, fractional audio error `a` and fractional
RF error `b`, the raw beat is `F = (N − D b)/(1 + a)`. Re-observation
reverses existing corrections first. The [WWV estimator](../include/datapump/legacy/time_scale.hpp)
uses the keyed 100 Hz modulation in AM or the phase difference of the
two translated sidebands in USB. It checks pulse structure and phase
consistency over 30–60 seconds. The [NIST broadcast reference](https://www.nist.gov/calibrations/upload/sp250-67.pdf#page=55)
describes this modulation. Each scale observation contributes a constraint
equivalent to a 1 kHz reference with zero RF term.

The [joint estimator](../include/datapump/legacy/frequency_fit.hpp)
fits `F − N = N x + D y` with `x = −a/(1+a)` and `y = −b/(1+a)`.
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
WWV USB settings, the single deeper pass after an inconclusive sweep,
page exit and restoration of the prior scan queue and radio state.
The live-paced [scan fixture](../tests/test_gui_legacy_live.cpp) stops
after one manually selected 1 kHz beat and then stops a new scan after
three matching beats on distinct RF settings. It checks the restored
dial, automatic frequency selection and absence of a clock proposal
or an applied correction. Separate [decision tests](../tests/test_gui_legacy_clock.cpp)
cover missing activity, stale polls, partial phase, late dates and a
fresh two-list agreement that suppresses the second pass. The half-second screen needs 4,000 samples.
Synthetic silence, noise, stray tones and weak references exercise that
decision separately from full calendar validation.

Receive calendar tests compare the physical time of corrected PCM after
300 and 540 seconds with positive and negative 200 ppm input errors.
They exercise loss and replacement of hardware timing anchors. Without
separate input and output rates an extra ppm factor would produce 60
and 108 ms error at those durations. These arithmetic and integration
tests cannot bound the delay of an actual sound card or receiver.

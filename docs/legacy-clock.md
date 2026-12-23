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

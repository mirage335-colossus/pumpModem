# Legacy longwave time reception

Legacy receives the amplitude time codes of WWVB, DCF77, MSF and JJY from
a 1000 Hz audio beat carrier. The 60 kHz and 77.5 kHz presets also run
WWVB and DCF77 phase receivers respectively. This monitoring frequency is independent of
the chat carrier setting. The decoder supplies a received UTC reference
and its sample position to the time observation display. A valid code remains
an unauthenticated radio observation. Decoding never sets the system clock.
The explicitly selected MIKES preset uses the same calendar and pulse engine
for its HF broadcast in UTC.

| Service | RF carrier | Time represented by a normal frame |
| --- | --- | --- |
| WWVB | 60 kHz | UTC at the beginning of the transmitted minute |
| DCF77 | 77.5 kHz | Following minute in CET or CEST |
| MSF | 60 kHz | Following minute in UK civil time |
| JJY | 40 or 60 kHz | Japan Standard Time at the beginning of the minute |
| MIKES, explicit preset | 25 MHz | Following minute in UTC |

The [NIST format](https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwvb/wwvb-time-code-format),
[PTB description](https://www.ptb.de/cms/fileadmin/internet/publikationen/broschueren/About_Time_2019en.pdf),
[NPL format](https://www.npl.co.uk/getattachment/2afd4c3b-fc8d-486c-b2b9-fc9a5a66394c/msf-time-date-code-2019.pdf)
and [NICT definition](https://www2.nict.go.jp/sts/jst/jjy/trans/index-e.html)
provide the protocol references. NICT's [current illustrated guide](https://www.nict.go.jp/en/sts/jjy_signal.html)
also describes JJY's reserved fields and its special callsign minutes.
These frequencies identify transmissions. Local reception depends on the
antenna, interference and propagation.

## MIKES station selection

[BIPM's 2024 time-signal table](https://webtai.bipm.org/ftp/pub/tai/annual-reports/bipm-annual-report/TIMESIGNALS/timesignals_2024.pdf)
lists MIKES at **25,000 kHz**, which is **25 MHz**. It specifies DCF77-like
modulation, additional 1 kHz AM and a UTC calendar. VTT's
[2020 calibration-services brochure](https://www.vttresearch.com/sites/default/files/2020-06/vtt-mikes-calibration-services-brochure.pdf)
independently confirms the 25 MHz service for the Helsinki area. The
[original transmitter paper](https://publications.vtt.fi/pdf/symposiums/2004/S235.pdf)
describes its development on pages 95–97. Its early experiments considered
both IRIG-B and DCF77. The historical proposal leaves the current IRIG-B
broadcast status unqualified. The 2017 BIPM report listed an interruption,
while later tables list the service again. Local reception remains dependent
on the station's current operation and the radio path.

Select the MIKES preset explicitly and set the radio to AM at **25,000,000 Hz**.
The receiver follows the positive 100/200 ms beeps around 1000 Hz. Its
DCF77-compatible minute, date, weekday and parity fields are interpreted
directly as UTC. Zone flags cannot apply a CET or CEST correction. The
preset disables the ordinary WWVB, DCF77, MSF and JJY hypotheses. The
station choice is required because the time code alone leaves its UTC
variant ambiguous.

An expert USB setup can place the carrier at 1000 Hz using a dial setting
of **24,999,000 Hz**. The decoder also accepts the corresponding DCF77-like
carrier reductions. Added 1 kHz AM produces sidebands, so the audio filter
must pass the intended carrier and its changing amplitude. The constructed
USB test includes that added modulation. The exact IC-7100 RF-to-audio
envelope for this station remains unmeasured.

## Audio setup

Choose the matching entry in **World Map PNT → Time signal** or **Frequencies
→ Time**. With manual radio control, tune the receiver separately while
keeping that preset selected in Legacy. Typing a dial in the application
or choosing **Current dial** turns off time decoding.

The IC-7100's published receiver range begins at 30 kHz, with qualifications
depending on band and version. Its [specification](https://www.icomjapan.com/lineup/products/129/?open=1)
does not provide a guaranteed sensitivity for these particular LF frequencies.
Use a suitable LF antenna and select USB, LSB or CW so the RF carrier becomes
an audible tone. For a 1000 Hz beat in USB, the dial is 1000 Hz below the
carrier. In LSB it is 1000 Hz above. CW dial conventions depend on the radio's
pitch and carrier display settings. Bring the observed tone to 1000 Hz for
the app's LF time receiver. Changing the Legacy chat carrier does not retune
this detector. The standalone decoder API also accepts other beat frequencies
between 100 and 3500 Hz for native callers.

The [IC-7100 AGC controls](https://www.icomjapan.com/lineup/products/129/)
include adjustable time constants and AGC off. Amplitude equalization can
erase the information this decoder needs. Use AGC off or check that a slow
setting preserves the reductions. Disable processing that removes or fills
carrier reductions, including squelch that closes during a pulse. Provide
enough receive bandwidth to retain pulse edges. Very narrow CW filters can
delay and round those edges. The application measures the resulting audio
and has no calibration for those radio settings.

## Validation and timing

An exact 10 ms coherent measurement can cancel a carrier 100 Hz off tune.
The receiver looks for the beat in 49 bins spaced 10 Hz apart over
±240 Hz. It forms 40 ms coherent measurements every 10 ms and compares
non-overlapping windows to distinguish repeatable phase from noise.
Hysteresis limits switching between adjacent bins. A separate tapered
10 ms envelope measurement and three-block triangular smoothing retain
short reductions and limit the effect of phase reversals. The readout
uses inter-block phase to refine the beat estimate.
The beat indicator has no veto over decoding. The envelope detector
can follow a clean signal with only 10% contrast. It still needs
recognizable pulse widths and valid consecutive calendars.
Recent amplitude percentiles provide a common level estimate. Short
confirmations reject single-block amplitude glitches. Edge times use an
interpolation between successive measurement centers. Storage is fixed or
bounded, including 3.2 seconds of envelope history and at most 62 pulses
per polarity. No host clock value is used to guess the date or minute.

A time observation requires two complete valid frames in consecutive
minutes, with consistent UTC and sample intervals. Acquisition from an
arbitrary point therefore generally takes two to three minutes. All
decimal digits, calendar ranges and protocol marker positions are checked.
The weekday is checked where transmitted. DCF77, MSF and JJY parity checks
apply to their respective fields. WWVB's original amplitude code has no
equivalent full-frame parity, so reserved fields and consecutive minutes
provide additional rejection. None of these checks authenticates a station.

WWVB's leap-year indicator must agree with the decoded year. An unset
indicator remains permissible before February 29 of a leap year because
[NIST SP 250-67](https://www.nist.gov/sites/default/files/documents/calibrations/sp250-67.pdf)
allows its assertion during the preceding weeks. The indicator is required
from February 29 onward and must be clear in non-leap years. This rejects
repeated year-digit damage that otherwise produces consecutive plausible
times.

DCF77's transmitted zone bits select the CET or CEST offset. MSF's summer
flag selects its UTC offset. JJY uses UTC+9. The result is always UTC.
The two-digit year is interpreted as 2000–2099. Leap days are checked with
the Gregorian calendar. A warned WWVB final minute of a UTC month supplies
no new reference. Its repeated position marker could resemble the next
minute before the inserted second ends. Exceptional minute lengths are
rejected, and reception must reacquire consecutive ordinary minutes. JJY minutes 15
and 45 replace the year fields with the callsign, so they do not supply a
complete new clock reference.

## Phase reception

The [NIST enhanced WWVB format, revision 1.01](https://www.nist.gov/system/files/documents/2017/05/09/NIST-Enhanced-WWVB-Broadcast-Format-1_01-2013-11-06.pdf)
describes two phase formats alongside the legacy amplitude code.

* For a normal minute, the receiver estimates carrier error from
  squared phasors, resolves polarity from the 13-symbol sync word and
  samples in the high-power part of each second. The nominal phase
  transition is 100 ms after the amplitude edge. It checks the repeated
  low bit, five parity equations, DST/leap status and two consecutive
  minute counts since 2000. Bit positions 29 and 39 are unassigned.
  The summer status follows table 4 and the corrected example in §6.
  A leap warning at the last minute of a UTC month suppresses a fix
  across that edge. The 10 ms phase estimator has an unambiguous
  frequency interval of ±25 Hz. The amplitude search covers a wider
  range. Severe phase distortion or an unstable oscillator can prevent
  this receiver from locking even when the carrier is audible.
* The published six-minute symbols starting at :10 and :40 UTC use
  a fixed 106-bit timing word between a 127-bit sequence and its reverse.
  The receiver checks the timing word and both halves against the 124
  allowed choices. This supplies a time-of-day and DST **candidate**.
  It supplies no date. A phase-only listener may need the remainder
  of the six-minute sequence plus two ordinary minutes to see a full
  calendar. The amplitude receiver continues throughout.

The [PTB technical description, §4.3 and figure 8](https://www.ptb.de/cms/fileadmin/internet/fachabteilungen/abteilung_4/4.4_zeit_und_frequenz/4.42/dcf77.pdf)
defines DCF77's 512-chip phase sequence. The phase receiver estimates
the residual beat using a 10 ms lag, searches for the code beginning
200 ms into each second and tracks its timing. Both polarities are
tested. It validates the phase minute marker before using the common
DCF77 calendar and parity checks. A2 at a prospective UTC leap boundary
prevents extrapolating an ordinary minute. Preserve the sidebands in
the receiver passband. A narrow CW filter can remove the phase code.

## Reading the result

The emitted UTC milliseconds refer to a measured minute edge, even if the
callback arrives later while confirming its pulse. The caller must associate
that sample with monotonic capture time and advance it during operator
review. The 10 ms measurement grid and interpolation do not establish
millisecond clock-setting accuracy. Audio buffering, sound-card rate error,
radio group delay and propagation contribute to the complete uncertainty.

The retained [audio-clock review](../_ref/oscillator/Fable-5.2/reviews/review-free-running-computer-audio-clocks.md)
already records PC sample-clock drift and environmental dependence. The
[2023 time-of-flight paper](https://events.gnuradio.org/event/21/contributions/506/attachments/116/343/grcon2023_proc_jmfriedt.pdf)
demonstrates finer timing through phase-code correlation and independent
references. Its instrument arrangement differs from this amplitude path.
The [2026 BPC monitoring study](https://doi.org/10.1016/j.measurement.2025.118803)
reports different uncertainty in ground-wave and night-time interference
conditions. Only its public abstract and introduction were consulted.
Its measurements neither calibrate these four formats nor this radio path.

## Checks

The World Map PNT controls are checked against every row in the Time group.
The capture regression selects the 60 kHz preset, injects 182 seconds
of synthetic WWVB with a 1003.7 Hz beat and phase reversals, and checks
the acquisition readout, UTC date and invalidation on retune. Accelerated
input remains historical and cannot authorize clock application. A separate
virtual IC-7100 test verifies 59,000 Hz USB-D, AM recall, slow AGC, audio
filter handling, absence of keying and restoration. These tests do not
measure LF sensitivity at the operator's site.

The [Cedar Park survey](legacy-time-survey.md#longer-recordings) found
a steady beat near 1000.016 Hz at the 60 kHz setting and strong interference
near 559 Hz. The 188-second recording did not establish a pulse code,
phase code or station identity. The revised detector reports a beat
without contrast on that recording. A separate synthetic check adds 559
and 573.4 Hz interferers to WWVB at 1003.7 Hz and verifies date and
timing recovery. Another adds 559 Hz to an unmodulated 1000.016 Hz
tone and requires the no-contrast indication with no time fix.

Native signal tests cover all four amplitude formats with partial starts,
detuning, shallow modulation and gain changes. A DCF77 signal on the
60 kHz preset and a WWVB signal on the 40 kHz preset must not advance
their respective frame indicators. Phase tests include the NIST counter
example, reserved marker values, both leap warning directions at a month
boundary, alternate six-minute symbols, DCF77 detuning, parity errors and
continuous carrier controls.
The synthetic parameter values are regression cases and do not establish
the minimum usable signal level in interference.

`tests/test_legacy_lf_time.cpp` generates native specification-based audio
for all four services without calling the production encoders or calendar
parser. It covers partial initial minutes, irregular callback sizes, a
3.7 Hz carrier mismatch, Gaussian noise, date rollovers, leap days in 2000
and 2024, civil-time offsets, parity errors, invalid decimal digits and
nonconsecutive valid minutes. The checked UTC edges remain within 12 ms
of their constructed audio positions. Noise, silence, an unmodulated
carrier and nonfinite samples produce no clock observation in their controls.

Review found two WWVB counterexamples. Repeating damage to year bit 52
changed 2024 to 2026 while retaining the leap-year flag, resulting in a
731-day error. A repeated second-59 marker during a warned leap minute
also produced the following UTC minute one second early. Regressions now
reject the contradictory year and defer the leap minute. A 2016-12-31
leap-second waveform verifies reacquisition with the original sample timeline.
Early-year delayed indicator assertion remains accepted.

MIKES tests cover both positive audio beeps and reduced-carrier audio with
added 1 kHz modulation. All four zone-flag combinations retain UTC under
the explicit preset. Corrupt parity and incomplete frames produce no time.
The preset also rejects the other three LF pulse families in the controls.

A separate data check used the [2014 MIKES AM recording by Pracchia-78](https://commons.wikimedia.org/wiki/File:Tempo_campione_25_Mhz_stazione_MIKES_-_Finlandia_20141024%E2%80%941240UTC.ogg).
The author released the recording into the public domain. Its original
Ogg SHA-256 is `c4efbdd32647a5ef4577dc47d6e2131ee2e26ef2c4ab411ecb9c8aba3fd1d603`.
The temporary analysis decoded the full 44.1 kHz mono file using libsndfile
and converted it to 8000 Hz using the native application resampler. This
confirmed positive 100/200 ms audio beeps and a missing second. The 142.3 s
recording has substantial fading and interference. Neither inspected full
calendar frame passed all checks, and the receiver emitted no UTC reference.
The filename and description disagree on recording time, so they were not
used as a time oracle. Full MIKES reception remains unverified by this data.
No audio derivative is distributed.

On 18 December 2026 the initial standalone GCC C++20 test passed at `-O2`
in 3.064 seconds wall time on the Ryzen 5 PRO 5650U. The expanded WWVB
regressions passed in 3.575 seconds with `_GLIBCXX_ASSERTIONS` and conversion,
shadow and pedantic warnings treated as errors. The added MIKES controls
passed the same strict build in 5.070 seconds. The changed source and test also passed
AddressSanitizer and UndefinedBehaviorSanitizer at `-O1`, with leak detection
disabled on the ptraced host. A separate 240-second WWVB decode-only pass
used 2048-sample pushes and took 0.000594 wall seconds per audio second.
Its longest push took 0.876 ms. Generation and loading were outside that
timing. Concurrent development was active. This measures one native LF
decoder, independently of GUI, audio capture and other modem work.

The original checks established pulse and calendar logic on the specified
cases. The later IC-7100 recording exercises carrier acquisition. Recovery
of a complete LF calendar on this physical path and calibrated clock-setting
accuracy remain unverified.

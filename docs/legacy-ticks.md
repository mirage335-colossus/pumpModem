# Radio time ticks

The Legacy monitor can show repeated one-second and tenth-second audio pulses
and longer markers. These observations indicate a possible time service
on the audio channel. They contain no date or time of day and cannot be used
to set the clock. Several stations and ordinary keyed signals can have the
same pulse pattern.

The [NIST WWV and WWVH broadcast format](https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwv/wwv-and-wwvh-digital-time-code)
specifies 5 ms second pulses at 1000 Hz for WWV and 1200 Hz for WWVH.
Minute pulses last 800 ms and hour pulses use 1500 Hz. Some second pulses
are omitted. The separate WWV/WWVH decoder handles the 100 Hz BCD subcarrier
when the receiver's AM audio preserves it.

The [BIPM 2025 survey](https://webtai.bipm.org/ftp/pub/tai/annual-reports/bipm-annual-report/TIMESIGNALS/timesignals_2025.pdf#page=5)
lists HLA at 5 MHz with nine cycles of 1800 Hz per second and an
800 ms minute marker at the same frequency. Its hour marker uses 1500 Hz.
HLA's 100 Hz BCD subcarrier is also listed
in the survey. The separate [IRIG-H detector](legacy-wwv.md#hla-frequency-reference)
checks partial day and time fields on the HLA preset.

WWV, WWVH and HLA can omit the second immediately before the minute.
The detector accepts a two-second gap before an 800 ms marker in a
short-pulse train, then requires the next second's pulse to confirm it.
For a 1500 Hz hour marker the receiver requires five prior short ticks
on the original frequency and a return to that frequency after the marker.

[ITU-R TF.2487-0](https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-TF.2487-2021-PDF-E.pdf)
sections 7.3 and 8.2 describe BPM and RWM. BPM UTC seconds use 10 ms
1000 Hz modulation, UT1 seconds use 100 ms, and minute markers last
300 ms. RWM A1X uses 100 ms carrier pulses and 500 ms minute pulses.
With a suitable SSB dial offset the latter appear as audio bursts.
RWM also sends 10 Hz pulses during other parts of the hour. With a 1000 Hz
beat the receiver looks for at least 20 pulses about 100 ms apart. It accepts
20 ms pulses with a longer 40 ms pulse on the second. The
[BIPM RWM entry](https://webtai.bipm.org/ftp/pub/tai/annual-reports/bipm-annual-report/TIMESIGNALS/timesignals_2025.pdf#page=7)
lists a prolonged minute pulse of 0.5 ms, shorter than a regular pulse.
[Venghaus's 2023 RWM schedule](https://www.venghaus.eu/nautisch/Zeitzeichensender_RWM.pdf)
instead gives 500 ms. The receiver reports a 500 ms marker only when it
actually observes that duration between groups of tenths. RWM also sends
additional pulses carrying UT1 corrections. During the one-second service,
the detector checks the full pulse pattern for positive, negative or zero
DUT1 in 0.1 s steps and the additional dUT1 in 0.02 s steps. It reports
their sum as a candidate UT1–UTC difference. Missing pulses cannot silently
turn a partially heard correction into a zero correction.

The [ITU station tables](https://www.itu.int/dms_pubrec/itu-r/rec/tf/R-REC-TF.768-5-200202-S%21%21PDF-E.pdf#page=6)
describe lengthened LOL ticks. The decoder also tests for HLA-like
doubled 1800 Hz ticks. The 100 ms double-pulse separation is a working
assumption for HLA. Both interpretations remain provisional. For the
scheduled RAB/RJH VLF services the receiver recognizes a 40 Hz acquisition
burst of approximately 12.5 ms pulses. A suitable receiver or converter
must supply that signal. These patterns provide no full calendar and
the software does not infer one from a schedule.

## Receiver limits

The detector observes 1000, 1200, 1500 and 1800 Hz audio using 5 ms sinusoid
measurements at 1 ms intervals. Six suitably spaced pulses of a consistent
duration establish a provisional one-second pattern. A long marker is
reported only after preceding and following seconds agree. Reports are
limited to one per 30 seconds, with an additional report for a confirmed
marker. The marker duration is an approximate classification.

Tune for a 1000 Hz beat when listening to an unmodulated carrier in USB or
CW, or preserve the broadcast audio in AM. A radio's filter, noise blanker,
AGC and audio processing can distort or remove ticks. The detector does not
search other beat frequencies, infer the RF frequency, identify a station
from the audio, or decode speech. A short recording, weak signal, overlapping
stations, clock drift, or missed pulses can prevent a report.

The native tests use synthetic spec-shaped pulses at arbitrary block
boundaries, with noise, carrier offset and timing error. The short-pulse
cases include omissions at seconds 29 and 59. Tests cover hour markers with
and without the omitted second, and reject a recording cut before the
confirming pulse. Tenth-second checks distinguish the 20/40/500 ms pattern
from a uniform series of 5 ms or 40 ms pulses. Other negative controls
include continuous tones, white noise, silence and wrong frequencies.
These checks establish specific waveform behavior. They do not qualify
reception from a physical radio or a general false-alarm rate.

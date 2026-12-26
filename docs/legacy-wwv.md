# WWV and WWVH time-code reception

The native Legacy monitor can decode the 100 Hz subcarrier in AM-demodulated
WWV/WWVH audio. Their date code is identical, so the observation identifies
the format as **WWV/WWVH**. It supplies a received time for the operator's
clock preview. The code has no cryptographic authentication.

The [NIST format](https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwv/wwv-and-wwvh-digital-time-code)
and [SP 250-67, pages 46–48](https://www.nist.gov/system/files/documents/calibrations/sp250-67.pdf#page=55)
specify 170, 470 and 770 ms high pulses starting 30 ms after their UTC
second. The minute begins with no subcarrier pulse. Six long markers
separate the date fields. The transmitted date describes the minute's
beginning, even though its full code is received almost a minute later.

Choose a WWV/WWVH entry in **World Map PNT → Time signal** or **Frequencies →
Time** to enable this receiver. Entering the same frequency manually leaves
broadcast time decoding off. For the AM entry, use AM or AM-D on the
IC-7100 and send AF audio to the application. Select
the lowest available RX high-pass setting and ensure the 100 Hz component
reaches capture. Set **USB Audio SQL** to **OFF (OPEN)**. The
[Icom connector instructions](https://www.manualowl.com/m/Icom/IC-7100/Manual/366347?page=331)
distinguish AF output from the DRM IF output and describe the squelch gate.

If the 100 Hz component is missing, select the station's **USB** entry.
Its dial is 1000 Hz below the carrier, so both AM sidebands lie in the
SSB passband. The native receiver uses the carrier beat to recenter the
900 and 1100 Hz projections and consolidates duplicate calendar reports.
This route was exercised with synthetic beats including ±10 Hz errors.
In the [IC-7100 survey](legacy-time-survey.md#longer-recordings) USB-D
recordings yielded validated WWV/WWVH times on 5 and 2.5 MHz and a
repeatable second boundary on 10 MHz. The AM checks were too short for
a comparable calendar test.
A weak carrier, incompatible audio filter or selective fade can prevent lock.
The modulation follows [NIST SP 559](https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication559r1.pdf#page=90).

## Timing and validation

The decoder processes 8000 Hz mono capture in 80-sample coherent intervals.
The pulse-edge path measures the 100 Hz envelope, classifies pulse widths
and checks plateau phase advance. The latter requires a coherent carrier within approximately
3 Hz of nominal. An early width-only implementation also accepted valid
date keying on a 90 Hz carrier. The phase check rejects that case and the
retained 110, 150 and 200 Hz controls.

The second path handles abrupt gain changes that make a common peak
threshold unreliable. On USB it follows the carrier phase, aligns the
conjugate sidebands and combines them. It stores 63 seconds of complex
projections. For each candidate alignment it folds 60 seconds onto a
one-second grid, normalizing and limiting each second's contribution
before locating the common leading edge. Each pulse is compared with
its own early and quiet levels. Integration in blocks of at most 80 ms
limits cancellation when phase changes. For ambiguous pulses the receiver
also tests the component in phase with the start of that pulse. It uses
neither the computer's time nor a guessed date to supply missing digits.

A received marker followed by the missing-second gap establishes a candidate
minute. All 59 transmitted elements, six markers, fixed zero positions,
decimal digits and calendar ranges must agree. Two complete valid frames
must advance by exactly one minute, with matching sample separation. A new
observation then appears once per valid minute. Initial capture can require
almost three minutes. Missing or inconsistent elements discard confirmation.
This follows the repeated-frame check discussed in the
[NIST users' manual](https://tf.nist.gov/general/pdf/1792.pdf#page=110).

The receiver can retain **relative phase** when a date is unavailable.
If the two 30-second halves locate the leading edge within 20 ms of
each other, it can report the nearest one-second boundary. When two
individually valid frames arrive a minute apart but disagree on the date
or hour, the decoder can keep minutes and seconds within the hour if
those fields advanced correctly. If even the minutes conflict, it keeps
only the second within the minute. The [clock review](legacy-clock.md)
uses the nearest cycle for such a cue. A wrong local cycle, interfering
signal or propagation delay can still give a misleading correction.
No disputed calendar supplies a UTC fix.

The calendar callback pairs UTC milliseconds for the most recently decoded
second 59 with that second's native sample count. The edge path removes
the known 30 ms transmitter offset and the envelope interval's half-window
delay. The folded path includes the transmitter offset in its edge search.
Neither path reads the host clock. Calendar years are interpreted as
2000–2099. A warned June or December leap-second minute is withheld until subsequent ordinary
frames agree. The decoder never interprets 23:59:60 as a POSIX timestamp.

Millisecond display units do not establish millisecond accuracy. These
envelope observations include radio filtering and propagation delays.
[Mills's WWV clock study](https://www.ntp.org/reflib/reports/wwv/wwv.pdf)
uses separate second-tick filters and sample-clock discipline for its much
finer measured timing. Its reported precision does not apply to this
implementation. The retained
[HF propagation analysis](../_ref/algorithms-matrixModem/fsk-long-duration.md)
and [Fernandes et al. 2026](https://doi.org/10.3389/fspas.2026.1713968)
also show why one stationary, noise-free path cannot qualify HF reception.
The application must anchor this sample count to actual capture time and
advance a held observation by elapsed monotonic time before clock adjustment.

## Folded reception checks

The native regression uses a USB beat at 1002.75 Hz with additive noise
and a repeating fivefold amplitude change. It requires both a full fix
and a phase cue. Separate cases preserve the lower-order time fields
through hour and minute conflicts, reject a disputed UTC date and withhold
phase suggestions on the noise control. The [recorded results](legacy-time-survey.md)
also include a carrier with no recoverable calendar. The tests do not
measure the absolute delay through the antenna, radio and audio path.

## Checks on 18 December 2026

The standalone C++ checks use specification-derived audio, independent of
the receiver. They cover partial-minute joins, arbitrary callback sizes,
gain changes, 98–102 Hz subcarriers, 100 ppm sample-clock error, 500 Hz
audio and 1000 Hz ticks, additive noise, leap-year rollover, invalid digits,
missing markers, fixed-bit errors, inconsistent minutes and interruption
recovery. Their accepted sample epochs stay within 15 ms of the constructed
reference. Noise, continuous 100 Hz, silence and unrelated keyed carriers
produce no observations. These checks provide no field error probability.

GCC 14.2 with `-O2` passed in approximately 1.5 seconds on the local
Ryzen 5 PRO 5650U. AddressSanitizer and UndefinedBehaviorSanitizer also
passed with leak detection disabled on this ptraced host. A separate
`-O3` decoder-only pass processed 239.963 seconds of generated audio in
0.0050 seconds. That timing excludes generation, resampling, monitoring,
GUI work and other decoders. It is a small CPU sample, with no GPU or
cloud expenditure. Temporary compiled probes can be removed after their
results are incorporated into maintained validation.

## HLA frequency reference

[BIPM's station table](https://webtai.bipm.org/ftp/pub/tai/annual-reports/bipm-annual-report/TIMESIGNALS/timesignals.pdf)
lists HLA at 5 MHz with 1800 Hz ticks and a 100 Hz BCD subcarrier.
A [KRISS-assigned patent](https://patents.google.com/patent/KR101465160B1/en)
describes its AM IRIG-H service and an IRIG-B FSK alternative. Neither
retrieved source specifies all current calendar-bit positions and the
UTC-versus-Korean-Standard-Time conversion. Matching subcarrier frequency
alone cannot qualify WWV's date interpretation for HLA.

On the HLA preset a separate parser looks for a standard IRIG-H reference
marker pair, checks position markers and BCD, and requires consecutive
minutes before reporting day of year, hour and minute. It uses [IRIG
200, table 7](https://www2.nict.go.jp/sts/stmg/ivstdc/ivs/vsi/irig.pdf)
as a candidate layout. [Historical Korean documentation](https://patents.google.com/patent/KR20140055388A/en)
describes KST. There is no independently verified year or current
time-scale mapping. These values stay in the acquisition display and
observation log. HLA never borrows WWV's UTC interpretation. Synthetic
tests include calendar rollover and a malformed position marker.

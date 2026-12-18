# ALS162 time-code reception

The Legacy monitor receives the French ALS162 phase code from a translated
audio carrier, normally a 1000 Hz beat. The broadcast's RF carrier is
162 kHz. It needs a phase-preserving USB, LSB or CW receiver path. AM audio
does not preserve this phase code. Configure the radio's dial, passband and
audio output so the carrier and its close sidebands reach the application.
The IC-7100 receive path has not been measured for this decoder.

[ANFR's current service description](https://www.anfr.fr/proteger/le-signal-horaire)
confirms that time distribution continued after France Inter's audio
programmes stopped at the end of 2016. The
[LNE-SYRTE service page](https://syrte.obspm.fr/spip/en/services/ref-temps/article/mise-a-disposition-du-temps-legal-par-le-signal-als162.html)
identifies the transmitter's reference and monitoring. A transmitter's
reported timing quality does not establish the accuracy of an application
receiving through an uncalibrated radio, sound device and propagation path.

Each ordinary second has a triangular phase excursion with slopes of
40, −40 and 40 radians per second for 25, 50 and 25 milliseconds. A second
excursion immediately afterward encodes one. The final second has no
excursion. The UTC second boundary is the first triangle's downward zero
crossing, 50 milliseconds after its beginning. The
[published TDF waveform description](https://www.eecis.udel.edu/~mills/ntp/tdf.html)
gives this epoch and the derivative interpretation. Its historical power
and maintenance schedule are not used as current operating information.

The calendar fields announce the next minute of French legal time. The
native decoder reuses DCF77 calendar validation for the compatible fields
at seconds 15 through 18 and 20 through 58. It checks BCD digits, three
even-parity groups, Gregorian date, weekday, exclusive CET/CEST flags and
the abnormal-operation flag. Two complete consecutive valid calendars
must advance by exactly one minute with matching received timing. The
supported year range is 2000 through 2099, without consulting the system
clock. Leap-second or interrupted minutes require fresh acquisition.

The receiver mixes to the configured beat and forms complex observations
every 5 milliseconds. It compares phase derivatives with the two phase
waveforms and requires the preceding quiet interval. It accepts opposite
phase polarity for either sideband. The callback identifies the observed
UTC boundary by its original 8000 Hz sample count, including the 50 ms
epoch offset. That count allows the host to account for elapsed time
before an operator holds or applies a correction.

The [2023 GNU Radio conference paper](https://events.gnuradio.org/event/21/contributions/415/attachments/139/319/ALS162_paper_henningM1r_GRcon23.pdf)
also describes additional position data after the time bit. The native
decoder ignores that interval and does not assume it is quiet. It uses
the documented minute gap for framing. The auxiliary position messages
are outside this decoder's output. The
[2026 analysis of those messages](https://reverseengineering.stackexchange.com/questions/33684/als162-signal-format-take-two/33694)
further shows why a quiet assumption for the entire remainder of each
second would be inappropriate.

Specification-derived tests generate audio independently from piecewise
phase equations. They cover both sideband polarities, irregular input
blocks, acquisition after a partial minute, winter and summer UTC offsets,
year and leap-day rollover, moderate carrier error and fixed additive
noise. Invalid parity, weekday, zone or abnormal flags, silence, a steady
carrier, noise and an interrupted confirmation sequence emit no time.
These are bounded software compatibility checks. No independent ALS162
recording, RF sensitivity, radio path or calibrated timing accuracy has
been qualified. The broadcast has no cryptographic authentication.

An initial noisy, partially captured frame at a 7.25 Hz beat mismatch
failed because derivative measurements at the quiet and time-field
endpoints included neighboring auxiliary data. Excluding those straddling
measurements restored the UTC and epoch controls. The selected receiver
also passed a −13.7 Hz mismatch with fixed noise. These sampled offsets
do not establish a complete frequency-error or sensitivity envelope.

Independent review then cropped the same clean waveform by 20 and 21
samples and recovered no time. Some small sample-clock offsets also lost
one or both reported minutes. The single phase template assumed its
triangle edges aligned with the 5 ms observation grid. A second template
at half that spacing resolves the ambiguity without relaxing the waveform
error threshold. The regression now checks all 40 sample positions within
one observation block and clock errors of +35, +50, +60, +85, +100 and
−90 ppm. Each case recovers both expected UTC minutes with sample epochs
within 3 ms of the constructed signal. This is detector alignment evidence
for those signals, with receiver and propagation delays excluded.

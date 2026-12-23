# RBU and RTZ time reception

The native receiver recognizes the DXXXW code shared by RBU at
66⅔ kHz and RTZ at 50 kHz. The [BIPM station list](https://webtai.bipm.org/ftp/pub/tai/annual-reports/bipm-annual-report/TIMESIGNALS/timesignals_2024.pdf)
records both services. Its station information was collected in early 2025.
The decoder identifies its output as **RBU/RTZ** because their common audio
code carries no distinct transmitter identity.

[ITU-R TF.2487-0, section 8.1](https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-TF.2487-2021-PDF-E.pdf)
describes the modulation and code. Each tenth of a second contains 80 ms
of phase modulation at either 100 Hz or 312.5 Hz and a 5 ms carrier gap.
The time information occupies the first two tenths of each second.
The civil calendar, UTC offset, truncated modified Julian date and parity
groups follow [GOST 8.515-2016](https://internet-law.ru/documents/prod/gost_gosudarstvennyj-standart/35/gost_59935.html).
The calendar announces the following minute. The signed broadcast offset
converts Moscow civil time to UTC. DUT1 and dUT1 describe Earth rotation
and are excluded from the UTC clock correction.

## Audio and validation

Use a beat near 1000 Hz and preserve both modulation sidebands out to
312.5 Hz on either side. A receiver passband that removes a sideband or
fills the carrier gaps can prevent reception. Disable noise blanking and
fast automatic gain changes when they distort this structure. RF tuning
and the IC-7100 audio output still determine which signal reaches the app.

Correlators measure the paired sidebands during each modulation interval.
An 80 ms coherent sum can vanish at just 12.5 Hz of detuning. Trials
at 10 Hz intervals cover ±60 Hz and require energy in both sidebands to
reduce confusion with a strong carrier. Synthetic tests include offsets
between 37 and 46 Hz in magnitude. The carrier gaps provide an independent sample clock. The
decoder retains 1024 audio samples, a 600-bit frame and one prior valid
calendar. It accepts two consecutive coherent frames with every fixed
position intact, eight parity groups correct, legal decimal digits, a
valid calendar, matching weekday and matching truncated Julian date.
The supported year interval is 2000–2099. An invalid sample, missing
carrier gap or malformed frame revokes the prior confirmation. Leap
second minutes must be followed by two ordinary valid frames.

The callback gives UTC milliseconds and the corresponding sample count at
the next minute boundary. It never reads or writes the computer clock.
Propagation, radio filters and capture buffering remain outside that
sample reference. Millisecond units do not establish millisecond accuracy.

## Checks on 18 December 2026

The standalone optimized C++ test exercises specification-derived PM
waveforms with irregular input chunks and a join 23.417 seconds into a
transmission. It crosses Moscow midnight, a leap day and a negative
broadcast UTC offset. A separate case uses a 1512.7 Hz carrier with a
1510 Hz decoder, inverted phase modulation and additive noise. Confirmed
boundaries in the exact-carrier case were within eight input samples of
their construction times.

Parity damage, conflicting weekday or Julian date, incorrect fixed
symbols, an insufficient number of complete frames, noise and a steady
carrier produced no valid time. A non-finite input revokes the in-progress
observation and permits a fresh result only after two more complete
valid frames. These generated controls provide functional coverage.
Independent RF recordings and an actual IC-7100 reception remain untested.

An independent review then exposed a clock-rate assumption. Four-minute
clean captures stretched by +60, +85, +100 or −90 ppm produced no fixes.
The same 24-sample tolerance had been applied to adjacent tenths and to
the accumulated minute. The decoder now retains that adjacent check and
allows 120 samples over a minute, corresponding to 250 ppm of nominal
frame length. UTC is anchored to the actual final carrier recovery.
Additional controls recover both fixes at +60, +85, +100, −90, +200 and
−200 ppm, with sample references within 1.1 ms of the constructed boundary.
Both ±400 ppm cases exceed the frame allowance and produce no fixes.
These checks include linear sample interpolation and do not qualify clock
drift, receiver noise or propagation beyond the tested waveforms.

The [SDRangel radio-clock implementation](https://github.com/f4exb/sdrangel/blob/master/plugins/channelrx/radioclock/radioclocksink.cpp)
provides a separately maintained comparison of calendar semantics. No
implementation source or media from that project is included here.

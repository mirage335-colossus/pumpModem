# Legacy PCSK225 reception

Poland's [GUM e-Czas Radio service](https://e-czas.gum.gov.pl/e-czas-radio/)
uses phase modulation of the 225 kHz broadcast carrier. Select USB and a
224 kHz radio dial for a nominal 1000 Hz beat. Preserve approximately
100 Hz on either side of that beat. Ordinary AM envelope audio discards
the phase information. Radio filtering, oscillator error and audio timing
remain part of the measurement.

The [GUM frame specification](https://e-czas.gum.gov.pl/wp-content/uploads/2024/06/e-CzasPL-Opis-ramki-czasu-e-Czas-Radio.pdf)
defines 50 bit/s transmission, three-second slots, a 96-bit time packet,
and a 30-bit count of three-second periods from 1 January 2000. The
time marker is 500 ms after the synchronization word starts. The native
decoder reports that marker's sample count. UTC is decoded before applying
the separately transmitted Polish civil-time offset. An ordinary time
packet needs no local date or computer clock to resolve its calendar.

[PA3FWM's independent observations](https://pa3fwm.nl/signals/poland225kHz/)
resolve several differences from the early documentation. Timestamp bits
are sent most significant first, the UTC offset is least significant first,
and elapsed seconds exclude leap seconds. His September 2026 measurements
found 10–25 ms received lateness, including about 3 ms of path delay, after
larger earlier timing errors. These are measurements of his path and
reference. They do not calibrate the IC-7100 or this application's audio
latency. Millisecond display units provide no equivalent accuracy guarantee.

The decoder mixes the configured beat and uses two 64-sample complex moving
averages before retaining 500 observations per second. The filter's combined
63-sample delay is removed from the reported anchor. Alternating synchronization
symbols estimate carrier error and the two phase states. The first two symbols
are excluded from that fit to avoid the preceding start sequence's filter tail.
The alternating preamble makes slope estimates ambiguous at 25 Hz intervals.
Acquisition tries the nearby aliases within ±20 Hz and resolves either phase
polarity. The header, CRC and parity checks still apply to each candidate.
Synthetic packets at ±17 Hz exercise acquisition beyond the former ±8 Hz limit.
It retains 1024 complex observations, independent of received content.

Only the time header, fixed marker, CRC and all six RS syndromes can admit a
frame. CRC-8 uses polynomial 0x07, initial zero, over the five scrambled payload
bytes. RS(15,9) uses GF(16), polynomial x^4+x+1, and roots alpha through alpha^6.
The final status bit is outside RS and inside CRC. These conventions were
cross-checked against the separately published
[SP5WWP decoder](https://github.com/sp5wwp/e-Czas). The production implementation
computes the protocol equations directly and contains no copied third-party
implementation. It checks parity without correcting damaged words.

Two valid timestamps must agree with elapsed input samples and distinct
three-second slots, at most two minutes apart. Invalid, incomplete, repeated
or conflicting frames cannot establish time. A capture discontinuity starts
fresh acquisition. This validation supplies error detection. The broadcast
does not authenticate the transmitter.

On 18 December 2026, standalone C++20 tests passed with GCC at `-O2`,
`-Wall -Wextra -Wpedantic -Werror`. The specification-derived waveforms cover
36° and 45° phase excursions, both polarities, nonaligned callbacks,
−2.3 to +3.7 Hz carrier errors, late acquisition, one-minute packet spacing,
and marker anchors within 6 ms. Independent polynomial equations generate
the test parity. Bad CRC, bad parity, conflicting timestamps, a single
frame, unmodulated carrier, noise and nonfinite input are rejection controls.
The initial test generator's CRC polynomial division was incorrect and was
repaired before those checks passed.
The final focused suite took 0.442 seconds in one local run. The changed
decoder and tests also passed AddressSanitizer and UndefinedBehaviorSanitizer
at `-O1`, with leak detection disabled on this ptraced host.

Two independent public recordings from
[SP5WWP's sample collection](https://github.com/sp5wwp/e-Czas/tree/main/samples)
were inspected temporarily. `224k_2102.wav` contains 1,208.864 seconds of mono
8 kHz signed 16-bit audio. Its SHA-256 is
`7a7ca51415cf3a0e83008680b6d64ce0bf730eba81390e0608ba3643bb1e18cb`.
The native receiver reported 14 coherent validated timestamps with a 1008 Hz
reference, or 11 with 1000 Hz. Its measured carrier was about 1004 Hz.
These are decoded payloads, without an independent capture-clock truth.
A timed repeat at 1000 Hz processed the entire file in 0.775 wall seconds
(0.000641 wall seconds per audio second) on the local Ryzen 5 PRO 5650U.
That bounded check includes file reads and callbacks. It excludes audio
devices, the GUI and the rest of the signal browser.

The 258.709333-second `224k_1836.wav`, mono 48 kHz, SHA-256
`a757b1208348005aec6ce11c9b1bb1b4d9e0af415db0b2b5f2ddcd84e21c2a16`,
produced no confirmed time. Published data for that example predominantly
contain other message types. Narrow native filtering was added during this
comparison and retained the specification tests. The recordings were checked
after FFmpeg 7.1.6 conversion to 8 kHz mono float PCM. They and external source
downloads remain outside the repository and are removed after validation.
Their presence establishes neither a fixture license nor permission to
redistribute them. No field sensitivity or physical clock adjustment was tested.

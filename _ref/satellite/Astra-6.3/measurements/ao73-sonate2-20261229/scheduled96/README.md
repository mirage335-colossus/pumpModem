# Scheduled 96-byte SONATE-2 experiment, December 29, 2026

**The [live field result](field.md) verified `ab3pi` across two passes.**
The local receiver recovered 31 new repair bytes on the moving station.
It verified at opportunity 81 using 25 earlier observations. This pass
alone fell short of the 54-byte minimum. The web streams missed the
intervals that produced the strong local observations.

The [earlier length comparison](../lengths/README.md) favored 96 bytes
for recovered DATA energy at Cedar Park. It used actual transmitter return
times for local acquisition. This experiment tests a receiver given only
its own timestamped audio, a channel and the public [calendar](schedule.tsv).
The primary outcome is an integrity-verified protected page. A second test
allows the same receiver to retain earlier analog decisions for that page.

## Before the pass

The [JMU amateur service description](https://www.informatik.uni-wuerzburg.de/en/space-technology/projects/active/sonate-2/information-for-radio-amateurs/)
specifies half-duplex 1,200-baud AFSK on 145.825 MHz via DP0SNX.
A fresh [CelesTrak query](https://celestrak.org/NORAD/elements/gp.php?CATNR=59112&FORMAT=KVN)
at 22:13:59 UTC returned the December 28 17:26:16.650 UTC epoch.
[AMSAT](https://www.amsat.org/tle/current/nasabare.txt), [SatNOGS](https://db.satnogs.org/api/tle/?norad_cat_id=59112)
and the local OMM agreed. No newer element was available from those checks.
Native propagation at 30.5052° N, 97.8203° W, 240 m gave a 15.36° peak at
22:55:30 UTC. The 3° window was 22:52:14–22:58:44 and the 5° window was
22:52:43–22:58:15. At 22:15:36, five NTP comparisons estimated offsets
of −8.6 to −19.6 ms. The OS reported synchronization with active NTP.

The fixed plan has 96 opportunities from 22:52:18 through 22:58:38 UTC,
four seconds apart. The final receive guard ends at 22:58:42. The first
column is zero based. The UTC column is the scheduled software check just
before keying, in Unix seconds. Each field has a different predetermined
ordinal pattern. Prepared uplink audio totals 108.256 s. The IC-7100
plan uses FM-D, paired USB, the same automatic flat 50 W Tunnel profile,
and separate predicted transmit and receive frequencies for each exchange.
The transmitter can skip an expired opportunity. It may never move later
slots forward or add a catch-up burst. Actual RF output and deviation
require independent instrumentation.

## Receiver design

The current native implementation is in
[`sonate_signal.cpp`](../../../../../../src/tunnel/sonate_signal.cpp),
[`sonate_page.cpp`](../../../../../../src/tunnel/sonate_page.cpp) and
[`sonate_receiver.cpp`](../../../../../../src/tunnel/sonate_receiver.cpp).
Historical command-line measurements remain in test helpers adapted to the
production waveform, detector, calendar and page verifier. The detector
integrates 7,670 real post-FM samples at 12 ksample/s, or 639.17 ms.
One 96-character waveform carries one 8-bit decision. The final 86
characters use the measured long-tone sign sequence. Two projection
components per character and a Walsh transform score all 256 candidates
coherently for each time, tone and polarity. A public time coordinate
fixes the field geometry. No AX.25 headers, lengths, flags or checksums
are decoded. No incoming text or nested waveform can change the extent,
choose a new coordinate, initiate another block or select an allocation.

The station path scans starts 1.33–1.65 s after scheduled key time,
subject to a complete contiguous recording. The initial common audio
correction scan covers −20 to −8 Hz in 1 Hz increments and zero. It keeps
the coarse hypotheses and refines around the strongest at 0.5 Hz spacing.
Three sufficiently consistent observations allow a local ±60 ms and
±0.5 Hz search about recent medians. Misses reopen the wider search.
A missing window contributes no observation. Sample time and receiver
gaps are the only inputs from the local audio stream. The modem receives
neither actual key or return times nor the transmit manifest.

### Production integration note

The current application uses the same native 96-character waveform and
fixed page verifier for eligible unsigned SONATE-2 messages. Its receiver
uses the sample timestamp and a bounded start search through 1.85 s after
the public key, covering later regenerated replies while retaining the next
four-second boundary. USB-D projection and post-FM audio feed the same
detector. The scheduler checks fixed four-second opportunities against
pass edges and prediction validity. Live samples can contribute decisions
across passes. The earlier 1.33–1.65 s interval above describes the
recorded station experiment and its replay inputs, not the full current
acquisition window.

### Independent delivery and continuation

The [existing protected page](../../../../../../tests/tunnel_slow_page.hpp)
for the ten-bit source token `ab3pi` has a minimal interleave of 54 bytes.
A systematic outer [Reed–Solomon code](../../../../../../include/datapump/stream_codec.hpp)
extends these to 150 byte coordinates. Positions 0–53 are the original
interleaved bytes. Slots 0–95 transmit positions 54–149, one new repair
byte each. Any 54 correct distinct positions can reconstruct the minimal
interleave. The native page verifier still checks the protected record.
It alone permits delivery. Public unsigned pages are read-only and do
not authenticate the sender.

The first decoder starts empty. The second uses the 25 decisions from
the earlier [site combiner](../lengths/diversity.csv) at their original
positions. It needs at least 29 more correct observations. The same
protected record is intentionally retained, including its 11:44:48 UTC
message timestamp. Simulation uses a fresh sealed record with correct
values at the same earlier coordinates. No plaintext match contributes
to decoding. The test compares the verified result to the intended
message and checks its trust attributes afterwards.

For each branch a strong decision needs a vote above 65 and a power
ratio above 1.055 to the next byte. A second recovery path retains
votes above 24 and ratios above 1.002. It orders these by the difference
between best and runner-up votes. It attempts bounded sets of reliable
observations, starting with exactly enough to recover and adding pairs for
error correction. It tries up to five smallest such sets and the final
eligible sets. Every result still needs page integrity. An individual
candidate or a frequency lock does not demonstrate delivery.

## Offline qualification

The [trial table](sensitivity.csv) records the first successful position
count for each branch, with zero meaning no verified page. Every row
contains 96 opportunities. The three seeds 279, 556 and 809 select
−17.35, −12.15 and −14.55 Hz post-FM shifts. Initial phase and onset
vary by opportunity. Real Gaussian variance is 0.245 × 6000 / 10^(C/N₀/10)
at 12 ksample/s. The model assumes nominal audio sample rate, a common
tone error within each train and no RF threshold, timing jumps or fading.

| Post-FM C/N₀ | Standalone first verification, ranked | With 25 earlier positions, ranked |
|---|---|---|
| −17 dB-Hz | None in three trains | None in three trains |
| +15 dB-Hz | 79, 69, 61 | 46, 33, 34 |
| +15.8 dB-Hz | 57, 59, 63 | 31, 34, 34 |
| +17 dB-Hz | 54, 54, 55 | 29, 29, 30 |
| +17 dB-Hz, 24 missing replies | 72, 74, 73 | 37, 39, 38 |

The strong-only branch delivered no standalone page at these levels.
Three blank and three shortened-field trains gave no verified page.
Some controls produced a temporary apparent lock. Small samples provide
a sensitivity check, with no calibrated RF threshold or success-rate
claim. The +15 dB-Hz result uses up to 96 scheduled intervals. It does
not establish equivalent performance in the earlier 60-slot window.

A separate 48 ksample/s native station replay withheld 34 replies and
recovered all 62 remaining symbols. Standalone verification came at
opportunity 84 and continuation at 44. The five earlier 96-byte IC-7100
audio segments were also placed on a synthetic calendar relative to
their first available sample. The three earlier strong recoveries
remained correct. This checks real audio at known positions. It cannot
independently establish UTC acquisition on the earlier irregular train.

To repeat a bounded simulation after building the Tunnel tests, run
`build/dev/test_tunnel_short_page --scheduled96 15.8 279 regular`.
Available cases include `regular`, `missing`, `patchy`, `blank` and
`short`. Seeds control simulated noise and timing. Fresh initialization
changes the encoded byte sequence on each run.

A [second set of trains](holdout.csv) used new seeds 480, 502 and 827
and fresh page initialization. For the sparse case, repeat the earlier
25-of-59 observation mask and cut it at 96 positions. That leaves 46
replies, too few to reach 54 without earlier observations. This is an
example of clustered losses. It makes no prediction about relay duty
cycle or about whether the same losses will recur.

| Post-FM C/N₀ | Replies present | Ranked standalone | Ranked with prior |
|---|---:|---|---|
| +14 dB-Hz | 96 | None | Miss, 78, 94 |
| +14.5 dB-Hz | 96 | 81, 81, 86 | 52, 52, 48 |
| +15 dB-Hz | 96 | 74, 95, 76 | 36, 58, 44 |
| +15 dB-Hz | 46 | None | 94, miss, miss |
| +15.8 dB-Hz | 46 | None | 83, 83, 81 |
| +17 dB-Hz | 46 | None | 77, 74, 72 |

There were no strong-only deliveries on these 18 trains. The second
set used the in-tree optional trial. Its longest measured interval
for deciding one symbol and checking the page was 0.167 s rounded up.
This is local elapsed time under concurrent work. It excludes audio I/O
and does not qualify a processing ceiling.

## Independent checks planned before acquisition

Replay each available web receiver against the same calendar after
fitting sample rate and epoch from its transport cursor and callback
times. Subtract 180 ms of assumed delivery latency. For a wide stream
isolate the tracked 12 kHz IF with a 3 kHz low-pass response and FM
demodulate. For narrow FM, use the clock-corrected audio. Search for
starts 1.180–1.750 s after the public time with the same tone hypotheses.
Use windows shifted 1.10 s later for a control. For local controls,
use overlapping excerpts from the longest continuous pre-pass recording.
The controls cannot be counted as independent false-alarm trials.

For site diversity, take each site's highest merit for a given value
across its receiver modes, then sum that merit over sites for the
same value. Add 30 if two distinct sites give that value votes over
40 and ratios over 1.025. Retain the winning value and the decision
from its strongest path. Run the same page checks on remote sites
alone and with the local receiver. Site fusion uses neither the
transmitted values nor a gateway's packet data. An after-the-fact
comparison with transmitted values measures errors separately.

A check using the five earlier 96-byte Alamogordo recordings placed
the actual pre-key times on a synthetic calendar. With the new search,
the wide-IF path recovered all three previously confirmed bytes as
strong decisions. The shifted control had none. Narrow FM recovered
one correctly among five strong decisions and made two strong errors
on the control. These are two paths at a single site. The weak path
demonstrates why a large vote alone does not justify delivery.

### Whole-recording refinement

A second, offline branch in the production
[`sonate_receiver.cpp`](../../../../../../src/tunnel/sonate_receiver.cpp)
takes the 20 strongest candidates above 38 and a ratio of 1.10, at
most one per scheduled position. Find the largest cluster within 50 ms
and 0.75 Hz of one member. At least five must agree. Average their tone
corrections and center the search on the midrange after trimming 10%
of the times from either end. Revisit each original field within ±34 ms
of that center at one-sample steps and the shared correction. A missing
fit or incomplete field supplies no data. The fit never uses candidate
byte identities. A shared offset may fail during rapid drift or clock
discontinuities. Keep the independent streaming result.

In the [paired sparse trials](paired.csv), the first pass and the
refinement saw identical samples within each pair. At +15 dB-Hz,
correct decisions improved from 217 to 252 of 276 physically present
symbols. With 25 previous positions, verified pages improved from
two to six of six. Each of the original and new three-seed subsets
went from one to three. Neither branch delivered a sparse page alone.
The one full train verified on both branches. The blank and short
controls did not verify. The additional score pass took 0.637–0.683
seconds per sparse train on this host, excluding page checks. A page
from this fit is a retrospective result, even if its final evidence
comes from an early slot. The paired trials use fresh record
initializations, so the first-pass results can differ from those in
the earlier tables.

The [final receiver holdout](refit_holdout.csv) used the compiled test
entry point with three unused seeds per condition. With 46 present
replies and the earlier positions, the +15 dB-Hz results were one of
three streaming and three of three after refinement. At +14.5 dB-Hz,
they were zero and one of three. With all 96 replies at +14 dB-Hz,
standalone verification improved from zero to one of three. Both paths
delivered all three continuations. Neither delivered at −17 dB-Hz,
on empty windows or on only 17-character fields. Check the final
`replay` line on standard error for the whole-train result. Standard
output has the original streaming decisions.

## Sensitivity before demodulation

The [USB-D trial](../../../../../../tests/tunnel_scheduled96_usb.hpp)
tests a different receiver path from the station's FM-D recording.
It applies the existing native RF model to a digitally regenerated
frame with a random initial phase, 15–21 opening flags, 31 opening and
closing flags in total, and a 4 kHz audio roll-off. The tone offset
is applied to the quadrature audio pair before FM. Deviation is 2 kHz.
The RF carrier varies from 430 to 665 Hz across slots with alternating
±1 Hz/s drift. There is no multipath. The nominal 27 dBm relay and
167 dB loss give −140 dBm in the +24 dB-Hz case at a noise density of
−164 dBm/Hz. Complex RF noise precedes the modeled USB filter.

Each recording starts at the beginning of the regenerated waveform.
This is a timing assumption. Its extent is 46,272 samples at 48 ksample/s.
Take a 65,536-point FFT. Find the strongest carrier line over 350–750 Hz
and translate its upper sideband from 500–2,800 Hz above the line.
Convert to 12 ksample/s and scan 247–324 ms for the field start with
the normal audio-frequency grid, independently per slot. Multiply the
vote by 2300/6000 for approximate noise bandwidth normalization. The
receiver has no access to the loss mask or transmitted values. The
first and last ten intervals and every sixth among the remainder
carry noise alone in the blocked trials. The short control fills the
recording with consecutive short frames. No trial uses previous bytes.

The [initial RF trials](rf_first.csv) used an explicit search grid.
The [holdout](rf_holdout.csv) uses the common scheduled detector. In
both tables, zero in the first-delivery columns means no verified
page. The frequency diagnostic compares each combined carrier and
audio shift estimate to the simulated carrier at 0.6 seconds plus
the applied shift. The holdout results are as follows.

| RF C/N₀ | Full replies available | Regenerated shift | Ranked page verification |
|---|---:|---|---|
| +24 dB-Hz | 96 | −14 Hz | At slot count 66 |
| +24 dB-Hz | 64 | 0 Hz | 82, 82, 80 |
| +24 dB-Hz | 64 | −14 Hz | 83, 83, 86 |
| +24 dB-Hz | 64 | −12.15, −17.35, −14.55 Hz | None, despite 54, 56, 54 correct bytes |
| +22 dB-Hz | 64 | 0, −14, −17.35 Hz | None |
| +24 dB-Hz | 0 | Empty or short control | None |

The exact count of correct guesses cannot replace a reliable selection
of their coordinates. No strong-only branch delivered in the holdout.
This is limited evidence at the prior USB-D research target. It does
not measure an indoor link, hardware noise figure, or the sensitivity
of the FM-D station. To run one example use
`build/dev/test_tunnel_short_page --scheduled96-usb 24 1453 blocked -14`.

For a second attempt, remove each window's estimated carrier frequency
from its decision and apply the shared tone and timing fit to the
original USB projections. Retain the same vote normalization and full
verification. The [first eight pairs](rf_paired.csv) at +24 dB-Hz
improved from two to seven verified. The [fresh pairs](rf_verify.csv)
improved from three to eight of eight at +24 dB-Hz and still gave zero
of three at +22 dB-Hz. These are separate trials from the earlier RF
table. Each group of eight includes two cases apiece at −12.15, −17.35
and −14.55 Hz, one at −14 Hz and one at zero. All used 64 of 96 replies.
The two additional controls delivered nothing. The optional USB command
prints the per-slot streaming observations to standard output and a
summary with the five replay columns first to standard error. A true
`refit_verified` applies only after the full train has been observed.
These small controlled checks do not establish a success probability.

### Direct use of the web IF

Also test a synchronous sideband projection before wideband FM
discrimination. Each fixed 1.5 s window begins 1.0 s after the public
time. Locate the strongest line in 12 kHz ±1.4 kHz over the central
900 ms starting 320 ms into that window. Form a ±45 Hz carrier reference.
Multiply both 500–2,800 Hz sidebands by the conjugate reference divided
by its magnitude with a floor at 0.4 times its RMS. Score the imaginary
component at 12 ksample/s with the same bandwidth normalization, on
the same web timing grid independently for each slot.

On the [earlier recording](prior-side.csv), a single carrier bin with
the upper sideband recovered only one of the three previously confirmed
middle slots at Alamogordo. The changing phase reference and paired
sidebands recovered all three at Alamogordo and Fort Worth, none at
Muenster, and no strong decisions across 15 shifted controls. The
selection was made on the earlier data. These projections share the
same sampling and site errors as their respective IF recordings.
Group them by site and retain the original FM analysis separately.

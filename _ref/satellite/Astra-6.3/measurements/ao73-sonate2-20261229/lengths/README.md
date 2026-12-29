# SONATE-2 packet lengths and analog sensitivity, December 29, 2026

The [subsequent pass](../scheduled96/field.md) retained the 25 analog
decisions below and completed the same protected page with new repair
positions using only 96-byte fields.

This experiment follows the [earlier 17-byte observation](../short-pages.md).
The [operator](https://www.informatik.uni-wuerzburg.de/en/space-technology/projects/active/sonate-2/information-for-radio-amateurs/)
describes a 1,200-baud half-duplex APRS service on 145.825 MHz via DP0SNX.
The [gateway archive](https://spaceaprs.com/sonate-2/packets) contains
longer reports, including 54 and 80 characters. Its sample lacks the
denominator of attempted uplinks.

## What came back on the 11:47 UTC pass

**25 of 59 scheduled analog symbols matched the transmitted protected
bytes. No protected page verified.** Sixteen symbols had support from
two or more sites. The IC-7100 completed 59 transmit and receive cycles
from 11:44:48 through 11:49:07 UTC, with 56.987 seconds of scheduled audio.
Slot 59, the final 54-byte trial, could not fit before cutoff. The station
stopped and restored the mixer at 11:49:14 UTC. The last remote streams
closed at 11:53:30. SpaceAPRS showed no new AB3PI relay by the last poll
at 11:52:42. Its 10:16:46 entry belongs to the preceding pass.

**96 bytes is the strongest candidate for sensitivity.** All three
middle-of-pass attempts matched at both the IC-7100 and Alamogordo. The
72-byte fields supplied slightly more recovered DATA time per elapsed
second. Neither size establishes a universal optimum. A 128-byte field
matched through its end on its one middle opportunity. Neither 256-byte
attempt yielded a full-field decision. The underlying observations are
in the [individual slots](slots.csv) and [size totals](field.csv).

| Field | Matches / attempts | Middle of pass | Multiple sites | DATA ms per elapsed second |
|---:|---:|---:|---:|---:|
| 17 B | 2/5 | 2/2 | 0 | 5.89 |
| 32 B | 3/5 | 3/3 | 3 | 23.02 |
| 48 B | 2/5 | 2/4 | 2 | 25.02 |
| 54 B | 5/9 | 5/6 | 3 | 36.86 |
| 64 B | 2/5 | 2/2 | 2 | 33.20 |
| 72 B | 4/5 | 4/4 | 1 | 75.81 |
| 80 B | 1/10 | 1/6 | 0 | 10.34 |
| 81 B | 2/5 | 2/4 | 1 | 41.31 |
| 96 B | 3/5 | 3/3 | 3 | 72.27 |
| 128 B | 1/3 | 1/1 | 1 | 51.40 |
| 256 B | 0/2 | 0/1 | 0 | 0.00 |

The middle column uses slots 8–43 inclusive, chosen after observation
from the first and last retained matches. All attempts remain in the main
denominators. A match is one recovered byte using the entire scheduled
waveform. It cannot certify every transmitted character. A miss combines
uplink, relay, downlink and detection failures. The poor 80-byte sample
alongside successful longer fields argues against inferring a simple
cutoff from it. The two edge attempts at 128 bytes are a particular
confounder. There were too few trials to isolate length from fading.

For the last column, credit (L−10)/150 seconds for each matched DATA
waveform, or (L−9)/150 at 17 bytes. Divide by the sum of request-to-request
times for that size, including misses. The last exchange uses actual
request to return plus its audio duration and the 1.2-second guard.
Credited time approximates useful energy if downlink power stays fixed.

The separate [local audio projection](energy.csv) measures recovered
DATA energy in the recorded IC-7100 audio. On the 22 correct strict
decisions, take the template at the detector's time, polarity and tone
offset, omit the fixed opening, and compute twice the squared complex
dot magnitude divided by DATA sample count and 12,000 samples/s. Include
zero for all other attempts and divide by total exchange time for that
size. Relative to 96 bytes, the 128-byte trials gave −1.22 dB and the
72-byte trials −3.57 dB. The table includes projections on corresponding
pre-pass controls. These are uncalibrated post-FM sample units. Receiver
gain, fading and the different opportunities affect the comparison. The
remote-only recoveries contribute to the duration column above.

### What the individual receivers established

The [eight audio paths](streams.csv) cover Cedar Park, Alamogordo NM,
Muenster TX, Fort Worth TX and Hyde Park UT. The four remote sites
recorded 48 ksample/s wide audio with a tracked 12 kHz IF. All except
Utah also recorded 12 ksample/s narrow FM. Stations were Doppler tracked
separately. For IF, isolate the carrier with a 3 kHz low-pass filter,
take sample phase differences and project to 12 ksample/s. Alamogordo
needed its own recording clock correction. The in-window cursor estimates
were 47,831.62 and 11,944.85 samples/s. Other sites used nominal rates.
Local 48 ksample/s FM-D used groups of four averaged audio samples within
each contiguous receive interval. Timestamps reflect callbacks and
software events. They do not measure physical relay delay.

An initial wide time search with −14 and 0 Hz gave 23 distinct matches
including local reception. After studying the offset cluster, search
local times 190–330 ms after return using −15 through −13 Hz in 0.5 Hz
steps and zero. For remote recordings use 120–280 ms on the fitted clock,
including a 180 ms arrival adjustment. Search −19 through −15 Hz in New
Mexico and −16 through −12 Hz elsewhere at 0.5 Hz spacing. These are
post-FM audio shifts. The corrected New Mexico reception includes slots
39 and 43, missed locally. A preliminary wider audio grid also admitted
a wrong-time match at +29.5 Hz. These were exploratory choices on this
recording.

Each path scores all 256 values without the transmitted byte. The strict
gate below gave the expected value in 28 different slots on at least
one path. The same procedure also matched three expected values by chance
in controls, and admitted many other wrong values. Controls used pre-pass
local segments and remote searches shifted 1.8 seconds earlier. The
local control segments start one second apart and can overlap for long
fields. The remote controls can contain uplinks or other traffic.

For [site combination](diversity.csv), require the same strict choice
at two geographically distinct sites or a strict single-site vote of
at least 100. Rank by site count then highest vote. The rule was chosen
after inspecting these recordings. Neither the decision nor the join
uses the transmitted byte. The resulting 25 decisions all matched in
the subsequent comparison. Slots 0, 52 and 56 were weak single-site
coincidences excluded by this rule. The same combiner admitted one
incorrect byte on the shifted control at slot 49. Neither train verified
a page. The protected format needs at least 54 correct byte positions
with suitable pair coverage. There is no claim of a measured false-alarm
rate, a live automatic decoder or packet delivery.

### Partial responses

As a separate diagnostic, project the known emitted analog field over
the full scheduled interval, its opening 17 characters, and its final
17 characters or half the interval, whichever is shorter. The last
projection uses the full fit's timing. The vote is twice the squared
complex dot magnitude divided by input sum of squares. The largest
local pre-pass votes were 26.40, 22.40 and 23.83 respectively. An
earlier three-point timing check was inconclusive. It missed the
sample-scale alignment needed for this comparison.

* Slot 32 at 128 bytes gave a full vote of 1,172.62 and a tail vote
  of 135.21. Cedar Park, Fort Worth and Alamogordo all chose the same
  protected byte. The three 96-byte local tail votes were 137.72,
  128.40 and 236.86.
* Slot 22 at 256 bytes gave 262.56 on the first 17 characters, then
  only 2.32 on the next 17 at that alignment. The full vote was 16.81.
  Slot 44 had a weak 23.26 opening and 12.45 full vote. The first case
  supports early loss of the useful waveform. The second is inconclusive.
  No satellite-specific truncation byte or mechanism was established.

The [independent Alamogordo check](continuation.csv) uses a separate
47,827.8 sample/s time fit and searches −0.3 to +1.1 s around return or
pre-key. For each predetermined prefix the table takes the maximum
normalized projection over time, polarity and tone for each window
separately. The grid includes −19 to −9 Hz in 0.5 Hz steps, zero and
+34 Hz. The next eight characters use the same fitted time, polarity
and tone. An earlier diagnostic omitted that tone rotation on the
continuation. The table uses corrected reruns of all three cases.

At slot 43 the 54-character waveform scored 0.459 against a control
maximum of 0.0133. The first 17 and next eight scored 0.655 and 0.516.
At slot 22 the first 17 scored 0.0924 against 0.0189. The full 256
scored only 0.00155 against 0.00173. At slot 44 both the opening and
the full field fell below their control maxima. These known-waveform
fits are descriptive and never supply data to the page receiver.

## Noise added to the live recordings

Replay the 22 strict correct local slots with original decisions hidden
from the detector and independent Gaussian draws for seeds 731, 557 and
991 plus 10,000 times the slot index. For each draw, reuse the same
noise shape across levels. With original window mean square P, add
variance P × (10^(rise/10)−1). The dB scale is expected total
signal-plus-noise power relative to the original recording. It is
neither an RF C/N₀ measurement nor a noise-only level. Selection of
already successful windows makes these conditional results.

| Expected rise | Strict correct / 66 | Strict correct on 96 B / 9 | Strict wrong / 66 |
|---:|---:|---:|---:|
| 3 dB | 62 | 9 | 0 |
| 6 dB | 50 | 9 | 0 |
| 9 dB | 37 | 9 | 0 |
| 12 dB | 19 | 7 | 0 |
| 15 dB | 7 | 3 | 0 |
| 18 dB | 0 | 0 | 1 |

The [per-length replay results](noise.csv) count three replays per
original, with 66 trials per level. The actual number of independently
observed 96-byte returns here is three.

## Experiment design

The [local transmit plan](transmit-plan.tsv) interleaves 11 lengths across
five blocks. Each information field carries one byte of a protected channel
0 page for the ten-bit dictionary token `ab3pi`. The source is AB3PI, the
destination is APZDP1 and the single hop is DP0SNX. The 54-byte and 80-byte
fields each have ten planned opportunities. The 80/81 pair tests a possible
cutoff. The two 256-byte cases revisit the previous shortening. The station
uses the Tunnel automatic flat 50 W profile in FM-D with a fixed vertical
at Cedar Park. RF read back 255/255 and USB MOD 44/255. The USB PCM path
used −12 dB and returned to −23 dB. Actual radiated
power and FM deviation were not instrumented.

The fresh [CelesTrak elements](https://celestrak.org/NORAD/elements/gp.php?CATNR=59112&FORMAT=KVN)
had epoch December 28 at 17:26:16.650 UTC. The forecast from 30.5052° N,
97.8203° W, 240 m, gave a maximum of 9.94° at 11:47:00 UTC and a 5°
interval of 11:44:47.4–11:49:13.1. The transmit window was bounded to
11:44:48–11:49:12. The system reported synchronized NTP with a last
offset of +13.685 ms. The early timer was cancelled before device access
to load the improved sign sequence. Only the replacement could transmit.

### Receiver boundary

The local schedule specifies a fixed number of analog samples and one
protected byte position for every opportunity. Each time window yields
at most one candidate byte with confidence or an erasure. Each missing
window leaves its coordinate empty. The next slot keeps its original
identity. No AX.25 address, flag, packet length, FCS, nested frame or
received text controls detection, framing, allocation, or completion.
The source callsign exists in the uplink for the digipeater and station
identification. Public gateway metadata serves only as independent evidence.
An early simulation using address waveforms was dropped from qualification.

For an information field of length L, integrate the last 8L−1 native bit
periods. This skips a potentially stuffed boundary. After the three fixed
characters, six or seven binary characters label the slot, leaving L−9
or L−10 characters for a single data waveform. Each long-hold character
retains five consecutive intervals of the same Bell 202 tone. There is
one complex sum per entire waveform for each timing and polarity trial.
At 12 ksample/s, search every two samples. Sum and difference projections
of the two character templates carry the entering and leaving phase signs.
A 256-point Walsh transform evaluates the byte choices.

The first sign pattern yielded near competitors at integer-character
time shifts. In the replacement, start with mask 1 and sign sequence
state 10511. Advance the unsigned 32-bit state by multiplying by 1664525
and adding 1013904223 modulo 2³². XOR its high bit with the parity of
the protected byte AND the mask. Advance the mask with a left shift and
XOR 0x11d on overflow of bit 7. The character selects the change in sign
from the last sign, including the last ordinal sign. This sequence is a
fixed public modulation choice. It has no security role. The protected
record, native integrity verification and unsigned read-only policy stay
unchanged. The production application has no automatic switch to this
experimental waveform.

The [fixed-window checks](geometry.csv) use the synthetic IF fixture
below with everything outside the scheduled 8L−1 bits zeroed. The
receiver recovered 60/60 and verified at position 54. Erasing zero-based
slots 22 and 37 left 58 correct and verified at position 58. Inserting
a complete 17-character analog field from slot 5 at the center of each
erased block delayed verification to position 60. The intact blocks
kept their coordinates. A train containing only these short decoys
inside slots of at least 64 bytes gave no page, despite individual
candidate admissions. This tests the fixed boundaries and integrity
check. It does not guarantee sender authenticity for unsigned traffic.
An initial run misindexed the synthetic recording origin and skipped
slot 0. Regeneration with an explicit 1005 s origin and 1010 s first
slot restored all 60 windows for each check.

## Sensitivity in post-FM white noise

The [native trials](sensitivity.csv) use three seeds per point and up to
60 scheduled slots per seed. Each cell below counts verified complete
pages, with the improved sign sequence on fresh pages. Timing is unknown
over 100 ms. The trials include unknown starting phase, both tone states,
and additive real Gaussian noise with variance 0.245 × 6000 / 10^(C/N₀/10).
They assume the common tone correction has been resolved. They omit RF
threshold effects, fading, overlapping transmissions, clock error, and
uplink losses. Zero in the first-delivery columns means no delivery.

| Fixed field | +15.8 dB-Hz | +17 dB-Hz | +19 dB-Hz | +21 dB-Hz | Planned seconds for 54 / 60 |
|---|---:|---:|---:|---:|---:|
| 54 B | 0/3 | 0/3 | 3/3 | 3/3 | 215.28 / 239.20 |
| 64 B | 0/3 | 0/3 | 3/3 | 3/3 | 222.48 / 247.20 |
| 72 B | 0/3 | 0/3 | 3/3 | 3/3 | 228.24 / 253.60 |
| 80 B | 0/3 | 2/3 | 3/3 | 3/3 | 234.00 / 260.00 |
| 81 B | 0/3 | 3/3 | 3/3 | 3/3 | 234.72 / 260.80 |
| 96 B | 2/3 | 3/3 | 3/3 | 3/3 | 245.52 / 272.80 |
| 128 B | 3/3 | 3/3 | 3/3 | 3/3 | 268.56 / 298.40 |
| Mixed plan | 0/3 | 0/3 | 0/3 | 1/3 | 228.55 / 253.15 |

At **−17 dB-Hz**, the separate 96-byte control delivered 0/3 pages.
The sign matters. In the 96-byte +15.8 case, first delivery took 54 and
56 slots. With slots 22 and 37 removed, the two successes took 60 slots
each. That would exceed this pass's 264-second allowance. Even 54 clean
128-byte exchanges exceed it. The nominal slot model includes both legs
and 2.2 seconds of setup, turnaround and receiver time. Successful positions
matter because initialization and body pairs have different roles.
Actual inter-request times exceeded that model by a median 0.146 s,
with 1.973 s extra on the first. At those overheads 56 exchanges of
96 bytes would take roughly 265 seconds, already beyond this window.

The CSV compares `paired-runs` and `alt-runs` on the same protected
record and noise seeds 251, 477 and 841. At +17 dB-Hz, 80-byte nearest
word recovery rose from 163/180 to 178/180. At +15.8, 96-byte recovery
rose from 149/180 to 174/180. The table uses separate `confirmed` trials
with seeds 191, 613 and 953. Length zero denotes the mixed schedule.
The sample sizes do not establish probability of success.

The strict decision requires normalized projection power times sample
count above 40 and a winning power ratio above 1.025. The weighted join
requires ten strict observations across the train before using weaker
fixed-slot decisions above 24 and 1.002. Each weighted decision supplies
confidence to the native page joiner. Only a verified protected message
counts. Some alternate-waveform controls passed individual symbol gates.
No blank or alternate control delivered a page in these trials. The
96-byte and 80-byte results depend on retaining the weaker observations.

A separate synthetic 48 kHz IF replay used the exact 60-slot manifest,
a 47,824 sample/s recording time base, −14 Hz common audio error, and
a 1.1-second timing search. The analog-only detector recovered all 60
bytes, with the first verified message at 54. The wider search in real
recordings exposes more competing hypotheses than the noise trials.

## Few-byte sensitivity

One 96-character information field takes 640 ms at 1,200 baud. Its
waveform conveys one of 256 choices, or **8 protected bits at 12.5 bit/s**
during the field. The detector integrates 7,670 samples (639.17 ms).
Framing, turnaround, missed repeats and page protection reduce the
delivered user rate. The ten-bit token in this experiment still needs
54 protected byte positions for a complete verified message.

The [individual decision trains](few-byte-trains.csv) preserve the
96-byte `confirmed` runs above. Each row holds 60 signal decisions in
slot order with the SHA-256 of the original simulation output. Uppercase
means the strict gate admitted the winner. `C` and `c` are correct,
`W` and `w` incorrect. For width *n*, divide each row independently into
nonoverlapping groups starting at slots 0, *n*, 2*n* and so on. Count
groups with all winners correct, then those with all winners correct
and admitted. Pool the three seeds without crossing train boundaries.

| Post-FM C/N₀ | 1 byte, best / strict | 2 bytes, best / strict | 3 bytes, best / strict | 4 bytes, best / strict |
|---|---:|---:|---:|---:|
| Groups tested per level | 180 | 90 | 60 | 45 |
| −17 dB-Hz | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| +15.8 dB-Hz | 176 / 144 | 86 / 57 | 56 / 31 | 41 / 20 |
| +17 dB-Hz | 180 / 171 | 90 / 81 | 60 / 51 | 45 / 36 |
| +19 dB-Hz | 180 / 180 | 90 / 90 | 60 / 60 | 45 / 45 |
| +21 dB-Hz | 180 / 180 | 90 / 90 | 60 / 60 | 45 / 45 |

The four columns reuse the same decisions. The strict gate here is
vote > 40 and ratio > 1.025. The [later receiver](../scheduled96/README.md)
uses > 65 and > 1.055 for its strong branch. The two control counts per
row measure strict admissions in blank noise and a different 25× waveform
clipped to the selected length. Two alternate decisions passed at +21
dB-Hz. No blank decision passed and neither control produced a page.

The [recorded trials](few-byte-recordings.csv) group three **previously
successful**, nonadjacent local replies by seed and added power. Compare
`got` with [slots](slots.csv) 15, 27 and 37 (222, 17 and 145). At each
of +3, +6 and +9 dB all nine winners passed correctly. At +12 dB all
nine were correct, seven passed and only one seed admitted the entire
triple. At +15 dB five were correct and three passed correctly. At
+18 dB one was correct and none passed correctly. The last two levels
had no fully correct triples. This checks conditional demodulation on
three real replies. It excludes the two missing 96-byte replies and
does not represent a contiguous three-byte delivery.

For a few scheduled bytes with resolved common tone, **+17 dB-Hz** is
a provisional post-FM design point and **+19 dB-Hz** a more conservative
test point. +17 dB-Hz corresponds to about −17 dB SNR in 2,500 Hz of
flat noise (subtract 10 log₁₀ 2500). The −17 dB-Hz control failed.
Neither calculation calibrates RF sensitivity. A future compact format
would still need fixed public geometry, initialization, freshness and
replay handling, integrity and trust checks before delivery. Raw
decisions cannot authorize content. The [later verified continuation](../scheduled96/field.md)
used the original protected format across two passes.

## Reproduction and retention

The experiment used native C++ with the existing Tunnel transmitter,
protected page joiner and project build at base
`e397705f244ad417a52ad910b9b6741442e3ab80` plus the in-tree short-page
test work. [Input hashes](inputs.sha256) are relative to
`local-evidence/sonate-rapid-20261229/`. The transmit plan has 60 rows.
The final row was synthetic only. The [versioned recordings](../../../../../satellites/SONATE-2/README.md)
include the original local recording and the Alamogordo wide IF covering
the three additional remote-only positions. Keep the remaining local
working copies of receiver audio, clock maps, event log, local C++
measurement sources and tested record
while the 256-byte shortening and station-specific acquisition questions
remain unresolved. Retire regenerable outputs and temporary probes once
the measurements are checked. Retain this research summary and its tables.

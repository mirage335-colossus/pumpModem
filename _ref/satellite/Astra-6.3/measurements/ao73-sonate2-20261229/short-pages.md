# How much of a SONATE-2 reply can carry a page?

**A whole 17-byte information field can act as a single coherent symbol.**
On the strongest December 29 return, a known 112.5 ms template fit the
recording well after a common −14 Hz audio correction. The 17-byte
experimental format recovered `ab3pi` in 54 clean replies when each
waveform represented eight bits. It took 188.64 seconds on the planner.
The normal 256-byte page retained a clear sensitivity advantage in noise.

There was no new RF activity. The [field record](README.md#sonate-2)
covers the actual transmissions. The [C++ experiment](../../../../../tests/test_tunnel_short_page.cpp)
has no radio entry point. The deployed formats, rate selections and
transmit scheduling are unchanged.

## What the recordings support

[Packet 64755](https://spaceaprs.com/api/packets?platform=sonate-2&station=AB3PI&limit=100)
in the saved gateway response contains exactly the first 17 characters of
the 24-character 25× page pilot. A **24-byte** prefix would still carry
only synchronization. At **64 bytes** the 40-character stripe identity
would just be complete. The remaining 192 characters of the standard
**256-byte** packet are the three identical rows of data. The radio
application reported complete playback and no verified page.

The [operator's description](https://www.informatik.uni-wuerzburg.de/en/space-technology/projects/active/sonate-2/information-for-radio-amateurs/)
specifies half-duplex APRS. It gives no 17-byte ceiling. The
[SpaceAPRS packet list](https://spaceaprs.com/sonate-2/packets)
shows S51HF via `DP0SNX*` and OH1FOL-11 on December 26 at 15:52:08 and
15:53:15 UTC with 54 printable information characters. These are other
stations' gateway records. They give no guarantee for a specific Tunnel
field, message type, firmware configuration or length.

### Coherent replay of the known prefix

The [replay tool](prefix-fit.cpp) independently demodulates the three
48 ksample/s IF recordings using a 3 kHz low-pass filter and 12 ksample/s
phase discriminator. It searches both line polarities and a full second
of possible placements, keeping the complete field inside that second.
Each window is centered 3.70 s after the local transmit request, or
5.78 s for the first request. Controls use the same windows shifted by
two seconds. The first bit of the first brace and its adjacent stuffed
bit are excluded. The other 135 native bit periods are matched at once,
allowing arbitrary common starting phase. The score is twice the squared
complex projection divided by template length and observed window energy.

An exploratory −60 to +60 Hz scan at 2 Hz spacing around the header-derived
arrival in Highland cycle 19 favored **−14 Hz**. The shift applies to both
AFSK tones after FM demodulation. It does not specify an RF dial correction.
At zero shift the best unrestricted score was 0.0514. With −14 Hz fixed
it rose to 0.5650. The ratio of the magnitude of the coherent sum to the
sum of the 17 individual character magnitudes was 0.988 on this burst.
This supports coherent integration over this particular field. It cannot
measure delay spread or establish phase continuity between separate replies.

In the [120 search windows](coherent-prefix.csv), the largest −14 Hz
score in 60 offset controls was 0.02420. Of the ten cycles selected in
the [earlier power screen](sonate-cycles.csv), nine exceeded this value
at one or both sites. Highland matched cycles 3, 4, 11, 13, 17 and 19.
Fort Worth matched 1, 2, 3, 4 and 7. Cycle 18 did not clear it.
Wellsburg cycle 15 also reached 0.02530, outside the earlier set, with a
different time and polarity. This marginal extra peak illustrates why the
control maximum is a descriptive comparison, not a declaration threshold.

After fixing timing on the shared prefix, the next 48 bit periods
favored the 17-byte frame's FCS and four flags over the continuing sync
in ten of the eleven Highland and Fort Worth matches. The scores were
0.1702 versus 0.0128 in Highland cycle 19 and 0.0292 versus 0.0018 in
cycle 11. The suffix gets its own phase fit without further timing search.
Where fewer than 48 bit periods remain, the CSV leaves both cells empty.
A separate fixed-timing check found only 158/320 tone matches for the
expected cycle 19 identity, versus 169/320 in the offset control. From
0.60 to 1.85 seconds after address start the IF power relative to the two
flanking bands was +0.421 dB versus +0.409 dB in the control. There was
some tone energy for the first 47 ms past the modeled short end, which
could include extra flags. The long data portion remains unsupported.

The prefix, timing model and shift were chosen using these recordings.
The two sites can observe the same event. These are reference-assisted
comparisons. Blind FCS recovery still failed and no independent local
uplink recording locates the shortening. No experimental waveform was
present in these recordings.

## Keeping the long holds

Both experiments use the ordinary 1,200-baud AX.25 builder with AB3PI as
source, APZDP1 as destination and one DP0SNX hop. Regeneration changes
the used-hop bit and flag padding. The three-character experimental
introducer stays `{{D`. The source is the ten-bit dictionary token for
lowercase `ab3pi` in a native unsigned channel 0 page. All initialization,
UTC, erasure protection, integrity checks and read-only restrictions stay
in place. A successful integrity check gives no sender authentication.
Older receivers do not understand these new fields. There is no automatic
fallback or in-band switch to a different geometry.

* **Repeated FSK** uses the [short-fragment fixture](../../../../../tests/tunnel_slow_page.hpp)
  and the production 25× coherent combiner. Each protected bit gets the
  original three rows of eight Bell intervals. Each character contains a
  five-interval hold on one of the two tones. Pilot and identity length
  vary with the locally selected profile. A 17-byte field leaves only five
  characters for acquisition when carrying four such bits. A discarded
  dense alternative packed eight bytes into thirteen data characters.
  At equal power it would spend 11.69 dB less energy on those bits than
  the original 192 data characters.
* **Whole-field matching** uses [one coherent decision](../../../../../tests/tunnel_packet_symbol.hpp)
  over the 17-byte information field. Two possible repeated characters
  give a binary control. For 16, 64 and 256 choices, fourteen long-hold
  characters encode punctured phase sequences. The receiver sums complex
  character projections with their expected phase advances, then compares
  waveform energies. The strongest different waveform and the ordinary
  clipped pilot compete. A single-sinusoid check rejects steady tones that
  otherwise matched a periodic pattern. There is no uninterrupted
  112.5 ms tone and no use of the AX.25 addresses or FCS for reception.

Both prototypes assume a known public time slot for each reply. Actual
arrival samples, phase and polarity within the window are unknown.
A missing reply leaves that coordinate erased. A lost slot counter,
unscheduled traffic or a train arriving without that calendar remains
unqualified. Complete bytes enter the native page joiner with zero weight
for all absent bytes. The experimental order places eight initialization
pairs and nineteen data pairs in the first 54 bytes. This is the clean
minimum of 432 protected bits. The ordinary 25× page sends an entire
eight-byte stripe per reply and needs eight distinct clean stripes. The
results below assume the required positions survive. Arbitrary sets of
the same count need not suffice.

## Time and sensitivity

The model budgets both directions and the [same guard times](../../../../../include/datapump/tunnel/simulation.hpp)
as the live planner. For equal uplink and downlink information length
`L`, each slot takes `2 × (L + 80) / 150 + 1.00 + 0.35 + 0.85` seconds.
This includes setup, an assumed 350 ms relay delay and receiver/drain
time. The native 17-byte waveform is about 0.601 s up and 0.428 s down,
including flags, addresses and stuffing. The full one is about 2.195 s
up and 2.022 s down. Shortening only the downlink leaves the original
uplink airtime and receive reservation in place.

| Information field | Protected bits per reply | Clean replies | Seconds per slot | Minimum planned seconds | With observed station overhead, estimated seconds |
|---|---:|---:|---:|---:|---:|
| 17 B, binary whole field | 1 | 432 | 3.493 | 1,509.12 | 1,621.9 |
| 17 B, four-bit whole field or repeated FSK | 4 | 108 | 3.493 | 377.28 | 407.0 |
| 17 B, six-bit whole field | 6 | 72 | 3.493 | 251.52 | 272.0 |
| 17 B, eight-bit whole field | 8 | 54 | 3.493 | 188.64 | 204.5 |
| 32 B, repeated FSK | 8 | 54 | 3.693 | 199.44 | 215.3 |
| 54 B, repeated FSK | 16 | 27 | 3.987 | 107.64 | 116.6 |
| 64 B, repeated FSK | 16 | 27 | 4.120 | 111.24 | 120.2 |
| 112 B, repeated FSK | 16 | 27 | 4.760 | 128.52 | 137.5 |
| 128 B, repeated FSK | 32 | 14 | 4.973 | 69.63 | 75.2 |
| 160 B, repeated FSK | 32 | 14 | 5.400 | 75.60 | 81.2 |
| 256 B, existing 25× | 64 | 8 | 6.680 | 53.44 | 57.5 |

The original centered allocation was 133.6 s in a 323.164 s eligible
interval. Twenty requests used 140.63 s from first request to final audio
callback. The first request gap was 8.969 s and the other 18 had median
6.9364 s. The last column adds the median excess over 6.68 s per slot
and the first-gap excess over that median once. It assumes only the two
printable airtimes change. This is a sensitivity check on scheduling.
Callback arrivals do not timestamp physical PTT release, first sample or
satellite turnaround. The 17-byte eight-bit choice fits 92 attempts by
the nominal model in the longer interval, about 85 with that overhead.
Even 54 clean replies would not fit in the original centered allocation.
A one-way sender cannot stop on a remote receiver's success.

### Complete pages in simulated additive noise

The [trial table](short-page-trials.csv) records one fresh sealed page
shared across profiles and three noise seeds per point. Entries below give
completions **by 133.6 s / by 323.164 s**, each out of three. Times use
the planner. A zero in the CSV's `first` and `seconds` fields means no
completion. Tests ran a complete sweep or the eligible number of attempts,
whichever was shorter, with at least the clean minimum to test long cases.
One 25× sweep has 20 slots. The original 17-byte prefix has zero usable
data bits and is excluded from the experimental rows.

| Field | 30 dB-Hz | 27 dB-Hz | 24 dB-Hz | 21 dB-Hz |
|---|---:|---:|---:|---:|
| 17 B, repeated FSK, 4 bits | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| 17 B, whole field, 4 bits | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| 17 B, whole field, 6 bits | 0 / 3 | 0 / 3 | 0 / 0 | 0 / 0 |
| 17 B, whole field, 8 bits | 0 / 3 | 0 / 3 | 0 / 2 | 0 / 0 |
| 32 B, repeated FSK | 0 / 3 | 0 / 3 | 0 / 0 | 0 / 0 |
| 54 B, repeated FSK | 3 / 3 | 0 / 3 | 0 / 0 | 0 / 0 |
| 64 B, repeated FSK | 3 / 3 | 3 / 3 | 1 / 3 | 0 / 0 |
| 112 B, repeated FSK | 3 / 3 | 3 / 3 | 1 / 3 | 0 / 3 |
| 128 B, repeated FSK | 3 / 3 | 3 / 3 | 3 / 3 | 1 / 3 |
| 160 B, repeated FSK | 3 / 3 | 3 / 3 | 3 / 3 | 1 / 3 |
| 256 B, existing 25× | 3 / 3 | 3 / 3 | 3 / 3 | 3 / 3 |

At 27 dB-Hz, whole-field matching recovered 322/324 four-bit fragments
versus 144/324 for scheduled short-pilot acquisition at the same field
length and bits per slot. For eight-bit symbols it recovered 274/276, finishing in 56, 54
and 54 slots. At 24 dB-Hz the two completions needed 81 and 88 slots.
Those are 283.0 and 307.4 s nominally. Only the first fits the station
overhead estimate. The 64-byte and 128-byte profiles are stronger options
if those lengths pass intact. At 21 dB-Hz in the centered window the
ordinary 256-byte format still won.

These trials use independent regenerated audio bursts with randomized
leading noise, a fixed phase sequence and real post-FM white noise.
The noise variance is `0.245 × 24000 / 10^(C/N₀ / 10)`. The simulation
uses no fading, tone offset, spread, clock mismatch, missed uplinks or
greetings. The separate clean FM front-end tests include +125 Hz RF
offset, varied arrival timing and 350 ms delay. A separate synthetic
−14 Hz common audio shift passes with an explicitly supplied correction.
The prototype has no blind audio-offset estimator. These small paired
tests do not establish sensitivity equivalence, RF range, USB-D acquisition,
a success probability or compatibility with a live spacecraft.

### Binary control, audio offset and two paths

A [second batch](short-page-stress.csv) used a fresh sealed page.
For the one-bit control, the receiver recognized 1,296, 1,161, 221 and
10 of 1,296 symbols at 27, 24, 21 and 18 dB-Hz respectively. Other
symbols were erasures. Only the 27 dB-Hz case completed the three
minimum-length pages. Even there each needed 432 slots, or 25 minutes
9 seconds. The count includes the protected page overhead, even though
the source token itself takes only ten bits.

For a second comparison, both audio tones were shifted by −14 Hz.
The table counts correct symbols in three 92-slot trials at each level.
The last column applies the same correction with the native HF Best
channel, two fading paths spaced by 0.5 ms with 0.1 Hz Doppler width.
This synthetic stress includes changes in received power. It does not
estimate the spacecraft link's delay spread or isolate delay from fading.

| Bits per field | C/N₀ | Uncorrected | Corrected | Corrected with two paths |
|---|---:|---:|---:|---:|
| 1 | 27 dB-Hz | 0 | 276 | 217 |
| 1 | 24 dB-Hz | 0 | 253 | 144 |
| 8 | 27 dB-Hz | 0 | 276 | 204 |
| 8 | 24 dB-Hz | 0 | 240 | 122 |

For eight-bit symbols the uncorrected detector also accepted 89 wrong
values at 27 dB-Hz and 36 at 24 dB-Hz. No incorrect page passed the
verifier. Supplying the correction gave three complete pages at 27 and
two at 24. With two paths this fell to one and zero. At 27 dB-Hz the
one two-path success took 89 slots, beyond the station-overhead estimate
for the pass. A known or estimated audio offset is essential to this long
integration. A default correction for other spacecraft or dates would
require additional evidence.

### How much sensitivity did the decision threshold cost?

The [paired threshold trials](short-page-gates.csv) reused each window
with different minimum normalized projection powers. The winning score
still had to beat the runner-up by 10%, beat the clipped legacy pilot
and pass the steady-tone check. At 21 dB-Hz, the original 0.0075 floor
rejected 958 of the 1,296 binary signal windows for low score alone.

| Binary threshold at 21 dB-Hz | Correct of 1,296 | Wrong | Blank accepted of 276 | Clipped pilot accepted of 276 |
|---:|---:|---:|---:|---:|
| 0.0075 | 245 | 0 | 0 | 0 |
| 0.005 | 821 | 6 | 2 | 0 |
| 0.004 | 1,009 | 17 | 19 | 5 |

No binary trial completed a page in 432 slots at 24, 21 or 18 dB-Hz
at these thresholds. Rescoring the 21 dB-Hz binary cases at 0.006
gave 561 correct and no wrong symbols or control admissions. I tested
that intermediate choice on a [fresh page and three new noise seeds](short-page-holdout.csv).
Across 276 signal windows at each level, 0.006 raised the correct count
from 249 to 270 at 24 dB-Hz, 57 to 130 at 21 and 4 to 18 at 18.
There was one wrong symbol at 21 and no blank or clipped-pilot admissions.
This supports 0.006 as a binary candidate for further experiments.
At 92 slots per seed the holdout could only test individual symbols.

With 256 choices at 24 dB-Hz, lowering the floor from 0.0075 to 0.005
raised correct decisions from 229 to 238 of 276. Both settings made five
wrong decisions and recovered two of three pages. Blank admissions rose
from 3 to 65 of 276 and clipped-pilot admissions from 2 to 4 of 276.
Neither setting completed a page at 21 or 18 dB-Hz. At 21, even with
the lower floor, 165 windows had two contenders too close to separate.
The prototype keeps 0.0075 as its default.

In both tables only signal trials feed the page verifier. The zero page
counts for controls are placeholders. Control admissions count symbols.
The same noise scales across levels, so the blank sets cannot be pooled
as independent trials to infer a false-alarm rate.

## Reproduction

From the project root, run the following with the retained local captures.
The comparison creates a new random page, so scores near threshold can vary.

```sh
./build.sh test tunnel
build/dev/test_tunnel_short_page --compare
build/dev/test_tunnel_short_page --stress
build/dev/test_tunnel_short_page --gates
build/dev/test_tunnel_short_page --binary-holdout
D=local-evidence/ao73-sonate-20261229
R=_ref/satellite/Astra-6.3/measurements/ao73-sonate2-20261229
g++ -std=c++20 -O2 -ffp-contract=off -Itests -Iinclude -Isrc "$R/prefix-fit.cpp" \
    build/dev/libdatapump_tunnel.a build/dev/libdatapump_fft.a -o "$D/prefix-fit"
cd "$D"
./prefix-fit NY -14
./prefix-fit FW -14
./prefix-fit WV2 -14
```

Use 0 in place of −14 to reproduce the uncorrected comparison.
The [original hashes](README.md#prediction-and-evidence) identify the
gateway record, New York and Fort Worth recordings and event log. The
Wellsburg `WV2-SNif-1.adpcm` SHA-256 is
`2e9fd9e7efbe59f7c10b3f21d60bfe5fc075fad90bffb01badb20842486697ec`.
Keep the original inputs for unresolved timing and shortening work.
The compact result tables and replay source preserve this measurement.
Transient build logs and generated waveforms can go after verification.

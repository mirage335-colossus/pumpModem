# RS-44 Wide IF and GUI reconstruction, 1 January 2027 UTC

The [field record](../20270101-0125/pass/RECORDING.md) covers a simplex
Cedar Park transmission heard by the Loveland web receiver. This follow-up
asks whether the current app can schedule the same public word and recover
it without being handed the measured frequency offset.

## Follow-up with Doppler tracking on both VFOs

The original experiments below used the earlier pass-end warning and
held the receive dial between IF placements. Their results remain useful
as controls. The current receiver moves the dial with predicted Doppler.
Its mixer removes the difference between the continuous RF prediction
and the most recent confirmed physical dial at each sample time. It
uses the same one wide IF scout and the same five public calendars.
An unknown transponder offset is left for the scout. It does not drive
the radio around in search of a signal.

At Loveland the modeled whole-Hz dial falls from 435,635,356 to
435,625,241 Hz across DATA. This keeps roughly 12 kHz at IF with room
for the ±3 kHz acquisition interval, ±1 kHz tones and a 500 Hz guard.
The [station rehearsal](TX.md#doppler-readbacks-during-keyed-playback)
independently checks both split VFOs at Cedar Park. The two locations,
and the split AF and receive-only IF modes, have different dial values.
Simplex operation still precludes local reception while keyed.

The [pass-end decision](../../../../docs/matrix-satellite.md#completion-at-pass-end)
uses the calendar that recovered DATA, even when Auto has shorter options.
The address grid is 2.048 s and one 160-look word advances 240 addresses.

| Event | UTC on 1 January 2027 |
|---|---|
| DATA starts at 878304252 | 01:31:48.096 |
| Word 1004 ends at 878304492 | 01:39:59.616 |
| Recorded local boundary including the setting allowance | 01:44:07.305536 |
| Earliest end of a second full word | 01:48:11.136 |

With 247.689536 s remaining, another 491.52 s word cannot fit. The intact
word can therefore be shown as **Pass ended · message complete**.
The unmodified Loveland samples scored 12.891069 against 8.850935 on
the native 160-look replay. Word 1004 at 878304252 was the only DATA
decision. The dated boundary closed that word without any fabricated
quiet decisions. A full interval ending exactly at set would be enough
room to keep the partial warning. Gaps and ordinary EOF cannot supply
the boundary. This inference is local and cannot establish what a
transmitter beyond the receiver's horizon did.

### Moving IF and displaced signals

The [desktop replay](desktop/README.md) first used the original fixed-dial
web audio. It displayed [the complete text](desktop/raw-complete-gui.png)
and [the reason for completion](desktop/raw-complete-info.png) with five
public calendars. A fresh five-calendar desktop run also displayed
[the same text](desktop/tracked-complete-gui.png) and
[completion reason](desktop/tracked-complete-info.png) on the modeled IF.
The [moving IF model](source/README.md#comparison-using-doppler-tracked-downlink-tuning)
then projects that same audio through a moving LO and the measured HF
FM FIL1 response. This is an engineering model of a UHF front end.
The original recording's own residual remains in place. All five
RF displacements use identical tuning metadata and public calendars.
The following native trials each ran just the 160-look receiver with
two workers and cutoff 8.850935. No added noise or time shift was used.

| Added RF shift before filtering | Added first-mixer offset | Peak score | DATA | Wall s | User CPU s | System CPU s |
|---:|---:|---:|---|---:|---:|---:|
| −3000 Hz | 0 | 9.909707 | 1004 | 73.17 | 85.75 | 0.85 |
| −2500 Hz | 0 | 12.037506 | 1004 | 60.11 | 72.66 | 0.69 |
| 0 | 0 | 11.939351 | 1004 | 75.98 | 89.01 | 0.93 |
| +2500 Hz | 0 | 11.245338 | 1004 | 78.04 | 91.14 | 1.03 |
| +3000 Hz | 0 | 10.129011 | 1004 | 73.37 | 85.73 | 0.84 |
| 0 | +6000 Hz | 4.799002 | None | 79.43 | 99.72 | 1.15 |

Each positive run returned one word at 878304252 and a single pass
closure at 878304492 with no room for another word. The native scout
selected −2812.5, −328.125 and +2179.6875 Hz for the middle three
displacements around IQ sample 1,207,000. At +3000 Hz it selected
+2671.875 Hz. At −3000 Hz it reached its −3000 Hz limit at sample
1,387,400. The fine search still recovered the word with a carrier
estimate of −312.5 Hz relative to that edge. This illustrates how the
ordinary fine search can accommodate the recording's additional residual
without another historical pass search. The last row misplaces the receiver
beyond its ±3 kHz search. It produced neither DATA nor completion.
The five positive runs had 1,962,802 IQ samples of peak backlog.
The negative control had 60,416. All six reported one input gap
including the post-boundary stream reset. These unpaced replays
overlapped other work on a Ryzen 5 PRO 5650U. The timings are not
measurements of maximum service rate.

The [source identities and tone checks](source/tracked-provenance.txt)
cover 41,759,999 real samples at 48 kHz per projection. The two additional
edge cases used identical maps and manifests. Their float audio SHA-256
digests were `513538b48becd678037a3ccd7f950608cc34e753acf36c300f716d92348eb739`
at −3000 Hz and `8ff02ee8ec8741ccf96e79869548d96b6caea2f8ca2f8ad958347fa6234411a4`
at +3000 Hz. Across 16 accessible synthetic tones the largest absolute
response error was under 0.0024 dB. The seven in-band mirror checks
were at least 62.8 dB below the wanted tone. A preliminary
builder mixed real USB audio directly into the wrong filter coordinates.
It was discarded before receiver scoring. The checked path suppresses
the negative mirror before conversion, filters at baseband and returns
to the 12 kHz IF exactly once. The analog magnitude approximation
colors recorded interference and noise along with the signal. It
does not model physical retune transients, serial latency or the
IC-7100's own UHF noise. Scores are detector statistics. They cannot
be interpreted as link margins in dB.
The tested points establish acquisition on this recording, without
establishing a probability of success across a continuous frequency range.

The [reproduction commands](../../../../docs/building.md#rs-44-recorded-receive-checks)
use the Linux Release build based on `b8a00390`. The native capture
test SHA-256 was `0996fe6aa69a3a703fb98a0dfe473afb12e766274e383f02b6ffec5c6a2bc562`.
The dated TX test SHA-256 was `2992a36aeb5824c6b4579a0869804f9df8022d3f44c058cf45b0d829d5104a67`.
The original archived web recording and the reproducible builder supply
the data. Retire projected audio once verified against the recorded hashes.

## Keep the measurements separate

* [TX control and PCM](TX.md) use the production GUI controller with a private
  station clock and fake serial and audio providers. The archived tone table
  is used only to score the output. It does not generate the audio.
* [Desktop RX](desktop/README.md) uses the ordinary Linux `datapump-gui`
  executable, its file chooser and **Replay pass** on a private display.
  The user enters no expected message, UTC address or fitted correction.
  The [native source builder](source/README.md) preserves the original
  OpenWebRX mono samples on the web receiver's single 435.622 MHz USB dial.
  The orbit column already includes the catalog −2600 Hz correction.
* The [matched controls](#matched-controls) change one replay parameter at a
  time in the compiled receiver. These trials separate dial feasibility,
  residual acquisition, timing and noise. They are distinct from the
  desktop observations.

Success means one DATA decision for word 1004, bits `1111101100`, at UTC
address 878304252, subsequently displayed as `ab3pi`. The archive ends
too soon to establish five quiet slots. The earlier GUI therefore
showed **Pass ended · possibly partial text**. There is no invented tail,
and neither file EOF nor PTT proves complete delivery. The original station
could not monitor its own downlink while keyed.

## One fixed web receiver and a narrower radio

The nominal center moved from 13,355.97 to 3,241.02 Hz in the raw Loveland
USB audio over the 491.52 s word. A nominal 1 kHz half-grid and 500 Hz guard
around an additional ±3 kHz center search need 19,114.95 Hz including that
motion. The [IC-7100 engineering estimate](source/geometry-3000.txt) allows
15,300 Hz. A single optimized dial over this interval would leave room
for only ±1,092.53 Hz of center uncertainty. The [320 Hz case](source/geometry-320.txt)
fits in retrospect. Using the observed offset to narrow the live search
would risk missing another receiver or another pass.

The signed IF relation is `IF = 12000 + RF − physical dial` in Hz.
The first version of the separate geometry audit omitted the 12 kHz term
when printing both physical dial bounds. The
[corrected limits](source/README.md#fixed-hardware-dial-geometry)
include it. The required bandwidth,
available travel and production GUI placement are unchanged.

In this earlier comparison Track held a receive-only VFO while the whole
guarded search fit. It followed the orbit digitally. The continuous
model and the timestamped acknowledged dial feed one mixer and one coarse
IF scout. The scout keeps 2.048 s of complex samples and up to 65.536 s of
long-tone peak history here. Its output goes to the same five public schedules.
No separate pass histories, extra decoding calendars, increased per-word
trial counts or reduced cutoffs are used to search frequency offsets.
This does not eliminate the ordinary cost of the five simultaneous calendars.

The monitor tests cover the delayed ACK history, capture generation, tuning
mismatch, stale models, mode boundaries and receive-only interlock. With a
held dial, refreshing an audio-frequency trajectory for each new Doppler
slope originally triggered an unrelated 350 ms settling interval after
1.5 kHz accumulated movement. A matched control retaining that refresh failed
the 200 s, 2.2 kHz changing-slope regression. The corrected monitor passed.
Physical switching near CI-V acknowledgements and actual UHF filter loss
remain unmeasured.

## Matched controls

The recorded-signal tests use the production 48 ksample/s converter,
coarse tracker, public UTC acquisition and DATA decisions. One-calendar
checks select the 160-look public waveform. Auto checks add 80, 40, 20
and 10 looks. Both reserve the same public-family threshold. The receiver
learns neither the desired UTC opening nor the answer. The harness rejects
any wrong address or payload and checks exactly one pass-end closure for
positives. The [reproduction commands](../../../../docs/building.md#rs-44-recorded-receive-checks)
use the same executable for positives and negatives.

| Source and change | DATA score | Outcome |
|---|---:|---|
| Raw fixed USB, packet clock, no fitted trim | 12.891069 | Correct |
| Same input, [modeled IF and two VFO moves](source/held-provenance.txt) | 12.891076 | Correct |
| Archived calibrated GUI PCM, unchanged | 9.496254 | Correct |
| Same calibrated PCM, +320 Hz first mixer, five calendars | 9.125322 | Correct |
| Same calibrated PCM, +60 s UTC | 5.706754 | No DATA |
| Same calibrated PCM, +6000 Hz first mixer, outside this search | 5.229178 | No DATA |
| Same calibrated PCM, centered, added noise RMS 0.26 | 6.558058 | No DATA |

For the last three rows the number is the largest rejected score. The cutoff
was 8.850935. The fixed web and modeled IF rows use the same receiver,
orbit and input clock. Comparing them measures the effect of this particular
front-end model. The archived GUI PCM has different timing, gain and radio
history. A score difference between those captures cannot be attributed to
a single change. The web recording's absolute transport delay is unknown.

### Measured IF response

The first modeled radio above uses a flat 3.5–18.8 kHz window with finite
filter transitions. The [29 December measurements](../../../interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/README.md)
found a contiguous 10.98 kHz within 3 dB of center in FM FIL1. The loss
near 18.8 kHz was about 5 dB. A second comparison applies the measured
relative amplitude across the IF to the same original recording.
The orbit model, sample clock, VFO placements and receiver stay fixed.
The incoming spectrum moves by −2500, 0 or +2500 Hz **before** IF
filtering. The displaced cases leave 500 Hz of the nominal search for
the recording's own residual error. They move the interferers too.

| Added RF shift before the filter | Single-calendar DATA score | Result |
|---|---:|---|
| −2500 Hz | 9.138215 | 1004 at 878304252 |
| 0 Hz | 11.635746 | 1004 at 878304252 |
| +2500 Hz | 10.144729 | 1004 at 878304252 |

All three exceeded the same 8.850935 cutoff. The weakest result cleared
it by 0.287 score units. This is a small difference in the decision
statistic. It is not 0.287 dB of fade margin. The first mixer receives
no shift in these [rows](replay.tsv). The displacement is part of the
input named `measured-minus2500` or `measured-plus2500`. The timing and
VFO indexes are byte-identical to the flat-window comparison.

The five-calendar GUI controller repeated the unshifted case and the
lowest-scoring case (−2500 Hz). Both returned `ab3pi` at 878304252
with the expected possibly-partial status and no device access. The
unshifted case took 256.318 s wall and 1042.967 s process CPU. The
−2500 Hz case took 230.651 s wall and 1006.510 s process CPU. The runs
overlapped. These were controller checks with the production receiver,
separate from the three [desktop observations](desktop/README.md).

The measured response shapes the captured signal and its background
together. It cannot determine the SNR penalty from noise introduced
later in the IC-7100, or the actual UHF response. The original measured
curve came from 5 and 10 MHz. The stronger signal at some IF frequencies
does not by itself improve the link budget.

The [filter checks](source/README.md#realized-response-check) used 126
synthetic tones across the three added shifts and three dial placements.
At those positions the modeled magnitude differed from the measured
table by at most 0.005511 dB. The implemented FFT convolution and mixer
agreed with the FIR transfer calculation to within 0.000133 dB. These
numbers check the numerical implementation of the assumed response.

### Displacement and additional noise

These tests use the calibrated GUI PCM. A positive change to the first mixer
moves the received signal in the negative direction. It moves interferers
along with the signal. It is a test of reference error, distinct from
moving only the spacecraft signal. The search remains the dated recorded
band of about ±3.04 kHz. A separate +320 Hz run cancels the receiver-specific
part of the recorded correction.

| Added white noise RMS | −3000 Hz mixer | Center | +3000 Hz mixer |
|---|---:|---:|---:|
| 0 | 9.441 | 9.496 | 13.140 |
| 0.032 | 12.026 | 13.497 | 12.746 |
| 0.065 | 10.755 | 12.415 | 11.018 |

Each cell is one full single-calendar decode of the same word, with Gaussian
noise added before the scout and the same seed (44909) across displacements.
The median one-second broadband RMS of the archived 48 kHz input is 0.06484.
The largest noise in this table therefore adds approximately the original
broadband power. This does not measure the increase in the local noise
floor at every tone. Scores can rise with added noise because scout placement,
interference treatment and the winning hypothesis can change. A score
is neither an SNR in dB nor a calibrated probability of recovery.

The [field analysis](../20270101-0125/pass/snr/README.md#complete-data-results)
estimated −10.14 dB in 2.5 kHz over the Loveland word using known tone
locations and a frozen 20 Hz aperture. That analysis never supplies a
template to this receiver. The tests establish useful sensitivity on this
faded word and at the sampled offsets. They cannot prove the same result
throughout the continuous range, on every spacecraft or under a different
interference environment. The Highland and other web recordings remain
separate observations. This work adds no confirmed DATA from those sites.

### Complete Auto comparisons and processing cost

The five-calendar bank repeated both ±3000 Hz tests with noise RMS 0.065.
It chose calendar 0 and returned exactly the same scores as the
single-calendar tests, one correct word and a geometric closure each.
The −3000 Hz and +3000 Hz runs took 695.96 and 700.61 s wall time for
832.2 s of audio, with 971.51 and 971.83 process CPU seconds. Both ran
concurrently with other work on a Ryzen 5 PRO 5650U. They used explicit
two-worker CPU test settings. The desktop used its ordinary CPU allocation.
The two displacements had similar costs and used one pipeline each. These
data do not estimate the maximum sustainable input rate or offer a guarantee
against live backlog. A replay can block its input provider.

The separate `test_matrix_gui_replay --recorded` controller check recovered
the same address and text from the five-calendar fixed USB recording in
157.33 s wall time and from the single-calendar calibrated recording in
44.98 s. Both cases reported pass-end closure without scored completion.
This test uses the normal application receiver allocation. It checks the
public file service, the displayed result and absence of device discovery.
The original single-calendar limit remains 120 s. The full five-calendar
fixture allows up to its 870 s duration.

[All native rows](replay.tsv) include elapsed and CPU seconds, input gaps,
peak unpaced backlog in IQ samples, calendar count, receiver decision and
cutoff. The two input gaps in the calibrated source and one in the fixed
web and modeled sources are receiver transport counts. No samples were
inserted to conceal gaps. These runs overlapped other tests and compilation.
Different rows are not controlled speed comparisons. The original and
noise-capable harnesses used the same native receiver. Their respective
SHA-256 identities are `85bb089a145860976547c61e7c560f2afab5228f78eab323c292d99850c3ca27`
and `870122d07fffd345206ee6ef8ff7303a27239c5adfc7dbf97bd458faaba1123c`.
The base revision was `4cb54f09` with the changes described here, Linux
x86-64, CMake Release and GNU C++.

### Other receiver checks and limits

The native `matrix_satellite_if` group passed, including dated IF
injections at −6000 and +6000 Hz with a 3 dB signal reduction, a
stronger CW interferer and a no-DATA control. That fixture declares the
wider ±6000 Hz search. The 6000 Hz negative control above uses the
narrower RS-44 recording-specific band.

Three additional [field replays](../../../../tests/test_matrix_satellite_recordings.cpp)
used the existing band-limited IF reconstruction of each site's recorded
USB passband. All positive rows closed with five scored quiet slots.

| Native selector | Recording | UTC address | Score / cutoff |
|---|---|---:|---:|
| `--ao73-if` | AO-73 NY | 585433792 | 11.1748 / 9.10737 |
| `--jo97-if` | JO-97 NM | 878139493 | 18.4186 / 9.2528 |
| `--so131-if` | SO-131 AR2, jump recovery on | 878140052 | 12.1896 / 9.47028 |

The SO-131 control without jump recovery produced no DATA, preserving
the distinction between a displaced return and a discontinuity within a
word. These are receiver controls from other recordings. They do not
establish the IC-7100 passband at their operating frequencies.

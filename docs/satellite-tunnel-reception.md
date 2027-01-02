# Satellite Tunnel receiver evidence

This guide records what the SONATE-2 field material establishes about the
Satellite Tunnel receive path and its limits. It complements the
[operating guide](satellite-tunnel.md#replay-a-recorded-sonate-2-pass),
[transmit waveform findings](satellite-tunnel-waveforms.md), and the dated
[validation record](validation.md#rapid-wide-if-sensitivity-and-payload-energy).
The source captures and their detailed analyses remain in
[`_ref/satellites/SONATE-2/`](../_ref/satellites/SONATE-2/README.md). This
summary does not replace those records.

## What the receiver can do

**On 1 January at 23:43 UTC, the ordinary GUI verified a Rapid message
live from the transmitting IC-7100's own Wide IF audio.** Earlier that
day at 11:05 UTC, local FM-D audio yielded no page. The GUI subsequently
verified that earlier message from each of two remote IF recordings.

| Question | Evidence | What remains uncertain |
|---|---|---|
| Can the sending station decode its own echoes in one pass? | [Live GUI and isolated replay](../_ref/satellites/SONATE-2/20270101-2343/README.md) each verified `ab3pi` with 114 strong Rapid positions at 23:43 UTC. | The local noise spectrum, RF levels and reliability on other passes. |
| Did the satellite relay the uplink? | [13 reported packets](../_ref/satellites/SONATE-2/20270101-1105/README.md#evidence-by-scheduled-time) matched all 96 information characters after independent page recovery. | The number of unreported returns and why individual replies were missed. |
| Can the GUI recover the page from those web radios? | [Desktop screenshots and inputs](../_ref/satellites/SONATE-2/20270101-1105/replay/README.md#later-desktop-replays-of-wide-if) show 118 strong Rapid positions at Alamogordo and 104 at Fort Worth, one verification per site. | Live network latency, interference and the local signal at Round Rock. |
| Can it tolerate frequency error in addition to Doppler? | [Tracked replays](validation.md#doppler-tracked-wide-if-on-the-round-rock-pass) verified both signs of 4 kHz added error with added noise and local listening times. The +9.5 kHz control failed. | The actual IC-7100 transfer function and the error at which a particular pass will fail. |
| Would the application schedule the same transmission? | The [archive test](../tests/test_tunnel_sonate_archive_tx.cpp) reproduced the physical Auto plan. The [two-application test](../tests/test_virtual_gui.cpp) armed the same UTC window with Rapid selected and delivered to the guest. | Playback and simulated reception cannot establish antenna power, deviation or reception on a future pass. |

The standard Rapid field is unchanged. [Payload experiments](satellite-tunnel-waveforms.md#energy-and-receiver-implications)
found no demonstrated end-to-end advantage to changing the wire format.
The [unified IF receiver](#unified-reception) improved weak-page recovery
without queuing another pass-length search.

## Evidence boundary

“Strong position” is a receiver decision for one scheduled byte coordinate,
not proof that a satellite supplied it. A page is a successful decode only
when the native receiver's page integrity check succeeds. Even that does not
authenticate the sender. Site merges, gateway reports, fitted timing and
post-capture rankings are useful analyses, but they are not equivalent to the
GUI receiving a page live. Comparisons below distinguish the live station,
the ordinary GUI Replay pass handler, and offline branches using the same
recorded samples.

No archived field recording has calibrated RF input power or noise density.
Noise added to a recording is relative to that recording's RMS and is not
absolute receiver sensitivity, C/N₀, Eb/N₀, or a link-margin measurement.
These are individual pass and receiver observations, not independent
population trials.

## Dated field record

| UTC pass and site | What the receiver evidence says | Limits |
| --- | --- | --- |
| 29 Dec 2026, 10:16, Cedar Park | Twenty 256-byte cycles gave no local stripe. A gateway showed 17 sync characters. | The Highland recording supports an early ending. No uplink recording established the cause. |
| 29 Dec, 11:47, Cedar Park | Across 59 exchanges and 11 lengths, offline combining found 25 correct protected bytes. Three of five 96-byte trials succeeded at two sites. | No complete page. A time-shifted control admitted one wrong byte. |
| 29 Dec, 22:55, Cedar Park | The IC-7100 recovered 31 strong repair bytes. Combined with the earlier evidence, the page verified with two positions to spare. | Remote outages missed all 31. A gateway independently confirmed one relay. See the [three original pass records](../_ref/satellites/SONATE-2/README.md#what-happened-at-cedar-park). |
| 31 Dec, 10:48 UTC, Cedar Park | Normal GUI retained 53 strong positions. Four web captures contributed 26 more strong choices. All 26 were wrong in the eventual offline reference. A weak local choice and a shifted-audio control also completed the unsigned page in retrospective analysis. | A strong count or eventual page alone cannot establish the provenance of a marginal final byte. The [pass record](../_ref/satellites/SONATE-2/20261231-1048/README.md) documents the ambiguity. |
| 31 Dec, 23:26 UTC, Cedar Park | Of 62 played fields, 25 yielded two strong local positions. The GUI replay also reported 50 strong positions and no verified page. Alamogordo added four, leaving 54 distinct strong choices against 56 correct positions needed. | Weaker alternatives did not produce a page. This is a field failure, not a receiver sensitivity threshold. |
| 1 Jan 2027, 11:05 UTC, Round Rock Public Library parking garage | The GUI was armed for a 52.1° modeled peak. Its station clock reported synchronized. The IC-7100 live echo path produced no strong position. Gateway records later showed 13 relays, and all 13 local receive windows covered their expected reply interval. The operator reported more local RF noise than at Cedar Park. | There were no internal breaks in those covered windows, but this cannot identify whether interference, propagation, antenna, receiver, or another cause prevented local decoding. Gateway reports are incomplete and cannot establish a spacecraft duty limit. See the [station timeline](../_ref/satellites/SONATE-2/20270101-1105/README.md#station-and-pass). |
| 1 Jan 2027, 23:43 UTC, same deck | The [live GUI](../_ref/satellites/SONATE-2/20270101-2343/station/station-result.png) verified the message about 187 s into the 384 s window. All 64 played keys had tracked IF capture. No strong hits appeared in 128 controls. | A separate AX.25 packet from W0JW-6 fits the report of an extra burst on a quiet key. The [recording](../_ref/satellites/SONATE-2/20270101-2343/PASS.md#unexpected-reply-in-a-quiet-slot) cannot explain earlier misses. |

On the 11:05 UTC pass, the Alamogordo KD5OH RTL-2 Wide USB stream yielded
98 strong Rapid positions and the normal GUI Replay pass handler verified
`ab3pi` from FM-demodulated audio alone. Fort Worth yielded 47 strong
positions but no page. Muenster and Hyde Park yielded none. The position
table and receiver results are in the [field archive](../_ref/satellites/SONATE-2/20270101-1105/README.md#analog-evidence).
Those four independent streams had their own Doppler tracking, transport,
clock and site conditions. They are not four observations of identical RF
input.

## Why FM audio decoded when the initial IF path failed

On the Alamogordo recording, the unmodified GUI Auto replay of the nominal
12 kHz IF produced zero strong Rapid positions and no message, even when
given the full-window clock. The FM-D audio replay produced 97–98 strong
positions and one verified page. The normal GUI performed scheduled FSK
search, ranking, error correction and integrity checking in both cases. An
external discriminator produced the FM audio. Thus the archive demonstrates
that this recording contained enough information for the GUI's analog
decoder after FM demodulation, while the original IF-to-USB GUI route failed.
It does not establish the same result for other radios, live streams, or
signal levels. See the exact [GUI inputs, counts and build identity](../_ref/satellites/SONATE-2/20270101-1105/replay/README.md#normal-application).

The follow-up retained the same original IF samples and separately replayed
each experimental projection through the unmodified production `PageReceiver`
and page verifier. A carrier-referenced quadrature projection, corrected
center and both sidebands verified the page from Fort Worth alone. Centered
FM and the initial IF path comparisons changed substantially with tuning,
phase reference, sideband and filter response. Consequently the original
FM/IF contrast did not isolate a fundamental sensitivity advantage of FM
demodulation. The original IF path had a frequency and phase-reference problem.
In matched noisy trials the IF
reference outperformed centered FM at +12 dB added recording noise, but
other shared-timing experiments found the FM discriminator could also
recover pages when given improved pilot acquisition and candidate ordering.
All such dB values are recording-relative. The [receiver study](../_ref/satellites/SONATE-2/20270101-1105/receiver/README.md)
contains the filters, counts, controls and negative results.

A short carrier reference can preserve quadrature evidence
over more of a tone interval than a noisy adjacent-phase difference. Useful
energy can occur on both sides of the carrier. But there is no demonstrated
fixed 3 dB benefit, and an IF projection's improved byte count is not by
itself a page decode. The compared methods and branch conditions are
described in the [two-sided projection analysis](../_ref/satellites/SONATE-2/20270101-1105/receiver/README.md#how-much-does-the-second-side-help)
and its [matched-timing follow-up](../_ref/satellites/SONATE-2/20270101-1105/receiver/matched.md).

## Timing, gaps and local setup

The 1 January 11:05 UTC Round Rock record preserves pre-pass synchronization status,
estimated site coordinates, a five-mile GUI location uncertainty, and the
operator's parking-garage location. These support reproducibility of that
run's prediction and replay alignment, not a measurement of remote SDR
latency or time error. A fixed web callback delay can shift a pass outcome.
Packet arrival timestamps include unknown buffering and oscillator error.
The archive explicitly retained arrival-based mappings and tested clock
variants. Use the input-specific timing provenance in the
[replay instructions](../_ref/satellites/SONATE-2/20270101-1105/replay/README.md#reproduce-the-inputs)
when reproducing a result.

The [31 December morning operator report](../_ref/satellites/SONATE-2/20261231-1048/station/operator.txt)
describes a quiet open lot, little vegetation, distant buildings and some
fog. The operator heard many clear replies and thought most sends were
answered. Three durations describe the middle interruption on that pass.

* The operator reported losing and regaining audible replies around
  10:50:46 and 10:51:40 UTC, about 54 seconds apart.
* The last and next strong local decisions correspond to keys at
  10:50:30 and 10:51:30, 60 seconds apart.
* The [14 intervening keys](../_ref/satellites/SONATE-2/20261231-1048/combine/README.md#the-two-gaps)
  occupy 56 seconds. All 14 showed playback. The later gap followed
  the strong run ending at 10:52:54 and included one missed transmit
  key. No local audio was recorded on that pass.

At Round Rock for the 11:05 pass the operator reported a clear view for transmitting and
more RF noise than at Cedar Park. The journal shows 64 active fields
played, 32 scheduled quiet keys and no missed key. The local FM-D file
contains 212.93 seconds of reception in 64 intervals separated by 63
half-duplex gaps. Those gaps mark breaks in listening.
They do not count unanswered uplinks.

The operator later estimated about S5 at the Cedar Park lot and S9 at
the deck, with matching FM settings and the preamp on. The
[site comparison and native downlink experiment](../research/sonate-2-site-noise/README.md)
found much less FM quieting in the deck's gateway-confirmed windows.
With the recorded per-reply dial and modeled orbital frequency motion,
Rapid Wide IF missed the page on all three nominal S9 noise draws.
Lowering the noise by 3 dB yielded two verified pages in two trials.
An ideal control that removed all geometric Doppler within each reply
also succeeded on all three S9 draws. This difference is a reason to
test orbital correction before the raw IF history search. The station IF
files in that study cover only the intervals after sending. The meter
readings cannot identify the interference spectrum or calibrate
the deck's actual link margin.

The [first-scan IF comparison](../_ref/satellites/SONATE-2/20270101-1105/receiver/README.md#what-happened-during-the-apparent-silences)
found at least three correct strong lanes in eight of the first 20
played fields that looked silent in the original FM analysis. Five
played keys near the peak still yielded no correct strong first-scan
lane at either site. This check compared against the recovered word
after decoding. The site reports and the unresolved gaps cannot isolate
spacecraft duty limiting, missed uplinks, fading or interference.

The Round Rock web streams and station use different receive sites and
independent clocks. Recorded wide audio was transport-processed (including
Alamogordo ADPCM). No raw RF IQ, calibrated receiver noise density, or common
station clock exists. The archive's TLE/SGP4 and site inputs establish
prediction provenance, not received carrier accuracy. Keep corrected mixer
center, local phase, filter response, sideband and packet timing as separate
possible explanations when an IF replay misses a decode.

### Scheduled echo reception

On 1 January at 11:05 UTC, the local FM-D transmitter recording produced zero strong
positions at Round Rock. The sender's 64 played keys place median
application playback completion at about key + 1.201 s and receive
resumption at +1.249 s. A nominal reply field near +1.50 s would leave
about 250 ms. The timing estimate combines different stations and
clocks. It does not establish when RF, USB audio or the receiver settled.

The [scheduled Wide IF echo path](satellite-tunnel.md#wide-if-echoes-on-a-scheduled-sonate-2-send)
keeps IF output selected across PTT. For a reproducible timing check, the
[native recording test](../tests/test_tunnel_sonate_if_recording.cpp)
retains the original Alamogordo IF from key + 1.25 to +2.58 s on each of
64 active Rapid keys. At each of the 32 quiet keys, capture continues
uninterrupted for another four seconds through that key + 2.58 s.
The 213.12 s retained have 63 explicit gaps between listening intervals.
At the archive's original alignment the Auto replay verified the unsigned
`ab3pi` page once in Rapid with **110 strong positions**. The intact
Alamogordo capture produced 118 in the reference replay. Moving the
sample window 1.10 s late during fixture development missed the page.
See the [timing and tracking checks](validation.md#scheduled-wide-if-echoes)
for the live receiver workload and the limits of this model.

A second test uses all 10,874 actual Round Rock capture blocks and
the remotely recorded IF at the matching times. With a modeled
Doppler-tracked receive dial, both stations verified independently
(108 strong Rapid positions at Alamogordo and 104 at Fort Worth).
Alamogordo still verified with an extra +4 or −4 kHz of error and
+9 dB of added noise. See the [tracked tests and limits](validation.md#doppler-tracked-wide-if-on-the-round-rock-pass)
and [reproduction commands](building.md#reproduce-the-doppler-tracked-wide-if-pass).

In the earlier fixed-dial comparison, restoring the web radios’
predicted Doppler, filtering at a fixed nominal dial and then applying the
station gaps yielded **105** Rapid strong positions at Alamogordo and
**104** at Fort Worth. Each independently verified the page. With an
additional ±5.5 kHz frequency error on top of the restored motion, the
Alamogordo results were **60** (+) and **87** (−), both verified. This is
pass-level recovery. Some replies move entirely outside the filter.
See the [GUI, timing and noise results](validation.md#fixed-wide-if-on-the-round-rock-pass)
and [reproduction commands](building.md#reproduce-the-fixed-wide-if-pass).

These comparisons use remote IF with the earlier pass's half-duplex
timing. There is no corresponding local IF capture during the 11:05 send.

**The [23:43 pass](../_ref/satellites/SONATE-2/20270101-2343/README.md#what-the-recording-establishes)
supplies a physical check.** Median playback completion was key +1.190 s
and the median first matching IF block began at +1.239 s. Every active
key covered at least 1.301 s of the interval from +1.25 to +2.58 s.
The GUI verified the page live. A fresh [native replay](../_ref/satellites/SONATE-2/20270101-2343/station/offline-replay.txt)
using only station IF and its time map reproduced the same five bytes,
timestamp and 114 strong Rapid positions. A second check with **Replay pass**
in the [ordinary desktop GUI](../_ref/satellites/SONATE-2/20270101-2343/README.md#ordinary-desktop-confirmation-on-2-january)
reproduced that result from the same pair. The 29 paired carrier estimates
were about +102 to +116 Hz relative to their tracked dials. The multi-kHz
tests above remain separate injected-error experiments. The later success
cannot quantify the change in sensitivity or reconstruct the earlier local
signal. No calibrated S9 condition was established for this send.

## Receiver improvements and evidence limits

The IF follow-up isolated three effects. The GUI's
stock IF mix was over 1 kHz away from the productive line. Its two-lobed
translated filter attenuated one upper tone heavily. Carrier phase
movement within useful windows made a fixed real projection fragile. The
carrier-referenced quadrature experiment and a flatter filter rescued
decoding, but flattening by itself selected many wrong positions. Wider
bandwidth alone is therefore not an adequate remedy. Both sides can add
useful evidence, while one side still decoded in some clean branches.

The historical receiver at `e92661b3` used a longer public-pilot carrier
reference and finer frequency fitting on the original complex IF. It then
tried distinct candidate orderings through bounded production verification.
It retained the transmitted waveform and performed no FM demodulation.
See the [historical conditions and results](validation.md#rapid-wide-if-sensitivity-and-payload-energy)
and the [current receiver](satellite-tunnel.md#unified-rapid-if-search).

On the simulator's complete regenerated page, the long-reference retry
recovered the known 28 dB-Hz
shortfall, 4/5 draws at 27 dB-Hz, 3/4 held-out draws at 27, and 1/2 at
26 dB-Hz. The remaining misses were 9833 at 27, 12401 held out at 27, and
12373 at 26. The GUI-path regression called ordinary Auto
`replay_pass` on a simulated IF recording and verified the 28 dB-Hz/9833
sample once. Its 84 tentative positions were not 84 strong votes. These are
bounded simulator fixtures, not a population curve or physical radio
qualification. The [energy accounting and limitations](validation.md#rapid-wide-if-sensitivity-and-payload-energy)
should be read with those successes.

Branch comparisons on the Alamogordo recording likewise have a finite
envelope. The initial clean-data projections verified but varied in strong
and wrong-position counts. Some deceptively high counts contained errors.
At +9 dB added noise, the original six paired production trials favored the
two-sided carrier reference (5 verified versus 0 for centered FM). With
pilot acquisition and ranking held common, the FM discriminator also
verified all three +9 dB trials. At +12 dB, both IF branches verified all
three fresh trials while centered FM verified none. These small, reused
same-pass noise trials support investigation of IF references, but do not
rank receiver methods universally. The later known-alignment lane test is
not a blind decode and must not be presented as one.

## Unified reception

The [new IF measurements](validation.md#unified-rapid-if-acquisition)
distinguish three causes of a missed page. Too few accepted pilots leave
too few coordinates. A noisy Bell-frequency estimate can make byte
decisions unreliable even with enough coordinates. Finally, an incorrect
choice early in the ranking can consume the available correction budget.
The [receiver](satellite-tunnel.md#unified-rapid-if-search) uses measured
pilot coverage to choose a single timing solution, profiles character
energy over nearby Bell rates, then weights the ordering by the agreement
of the known pilot with a regenerated RF model. Payload data and the
verified word never participate in choosing a pilot view.

On the three development draws at +15 dB added noise, the previous
receiver missed all three. The unified receiver verified `ab3pi` on all
three. Two other draws at the same level failed. Reusing the same
recording limits what can be inferred even with new noise seeds. The
receiver spends extra work as the pilots arrive and runs one detailed
waveform search on the selected timing solution. Live input pressure can
curtail this work. Only compact evidence from completed searches can
contribute to a later pass.

## Controls and revisit criteria

These controls distinguish a new result from a change in test conditions.

* Use fresh receivers and the same original samples, public calendar, key,
  and receiver entry point. Do not supply expected text, gateway packets,
  stored decisions, or post-hoc erased coordinates to the decoder.
* Preserve pass timing, raw IF orientation, sample gaps, clock provenance,
  capture hashes and tuning corrections. A fixed latency change can alter
  selected fields. Do not call these inputs matched when the clocks differ.
* Keep a displaced-time or off-window control, quiet controls, and a
  noise-only check. A page must pass the native integrity verifier. Report
  strong positions, wrong values after independent reference comparison,
  tentative candidates, and verified pages separately.
* Compare full production paths and separately controlled branches. Label
  known-clock or known-position tests as aided. Do not mix their outcomes
  with blind, live, or ordinary GUI replay results.
* Report noise levels as added power relative to the stated recording or
  simulator quantity. Do not translate them to RF sensitivity or dB of
  link margin without calibrated RF input and noise measurements.

Revisit an operating FM path only if matched IF/FM recordings show a repeatable
page-level advantage after equal tuning, clock, pilot and ranking conditions,
and the proposed implementation is measured in the normal GUI path. Revisit
the IF design if controlled captures demonstrate further page-level gains
from a specific phase, filter or sideband change without raising false
verification or losing required operating coverage. Revisit satellite
reply-duty claims only with independent transmit observation or another
measurement that distinguishes spacecraft silence from local reception loss.
Revisit predicted link margins only with calibrated site, antenna, receiver
and received-power evidence. Until then, preserve both successful and failed
branches and their stated conditions.

## Reproducing and finding evidence

The source-of-record archive is the dated pass material, not this summary.
Start with the records below.

* [All field-pass chronology and interpretations](../_ref/satellites/SONATE-2/README.md)
* [Round Rock 1 January 23:43 UTC local Wide IF and web archive](../_ref/satellites/SONATE-2/20270101-2343/README.md)
* [Round Rock 1 January 11:05 UTC station and gateway timeline](../_ref/satellites/SONATE-2/20270101-1105/README.md)
* [Normal GUI FM/IF replay and paced receiver results](../_ref/satellites/SONATE-2/20270101-1105/replay/README.md)
* [IF receiver branch study and matched comparisons](../_ref/satellites/SONATE-2/20270101-1105/receiver/README.md)
* [Native test commands](building.md#satellite-tunnel)

To repeat the desktop results, use the [Doppler-tracked](building.md#reproduce-the-doppler-tracked-wide-if-pass)
and [original or fixed-dial](building.md#reproduce-the-fixed-wide-if-pass)
recipes. The archive's [normal application record](../_ref/satellites/SONATE-2/20270101-1105/replay/README.md#normal-application)
identifies the earlier binary for the original IF failure and FM success.

For the recorded-data comparison, start from the commands in
[`docs/building.md`](building.md#satellite-tunnel), which use
`build/dev/test_tunnel_sonate_if_recording`. The commands `compare nm -inf 7201`
and `compare fw -inf 7201` replay the original nominal recordings.
`compare nm 9 7101` and `compare nm 12 7111` are noise-added branches. Use
`match` only when intentionally isolating the candidate ordering branches.
It is not equivalent to a full Auto decode.

# SONATE-2 field recordings and Satellite Tunnel maintenance

**The receiver verified `ab3pi` live across two passes on 29 December
2026.** It retained 25 earlier byte decisions and needed 29 more. The
29th arrived on the 81st scheduled exchange of the evening pass, at
about 22:57:40 UTC. The [station log](20261229-2255/station.log) first
shows `combined_page=1` and `weighted_combined=1` at zero-based slot 80.
The independent branch never verified. The message retained its original
11:44:48 UTC timestamp. It was unsigned, read-only and ineligible for export.

[Satellite Tunnel guide](../../../docs/satellite-tunnel.md#tone-duration-and-interruption-tolerance) ·
[Validation](../../../docs/validation.md#satellite-tunnel-short-replies-29-december-2026-utc) ·
[Native recording test](../../../tests/test_tunnel_sonate_recording.cpp)

## Round Rock, 1 January 2027

**At [23:43 UTC](20270101-2343/README.md), the ordinary GUI verified
`ab3pi` live from the transmitting IC-7100's own Wide IF capture.**
The [96 scheduled slots](20270101-2343/timeline.md) include 64 played
fields and 32 quiet slots. Both the [live result](20270101-2343/station/preclose/status.txt)
and [isolated IF replay](20270101-2343/station/offline-replay.txt) gave
114 strong Rapid positions and one verified page. On 2 January the
[ordinary desktop replay](20270101-2343/README.md#ordinary-desktop-confirmation-on-2-january)
repeated the result using the capture pair alone. The [transmit check](20270101-2343/gateway.md#automated-check-of-the-evening-pass)
matched the information fields in all 23 reports via DP0SNX. The
[ISS UHF attempt](../ISS/20270102-1102/README.md) used a separate
stripe receiver and supplies no SONATE-2 performance measurements.

A [separate AX.25 packet](20270101-2343/PASS.md#unexpected-reply-in-a-quiet-slot)
from W0JW-6 fits the report of an extra reply in a quiet slot. The
subsequent receive session ended with restoration unconfirmed.

The [11:05 UTC Rapid pass](20270101-1105/README.md) delivered `ab3pi`
from Alamogordo alone in the normal GUI's [FM-D replay](20270101-1105/replay/gui-fm-result.png).
The receiver also verified it during [paced Manual reception](20270101-1105/replay/manual-fm-1x.log).
The equivalent [nominal IF replay](20270101-1105/replay/gui-if-result.png)
and live Round Rock echo receiver did not verify. The [position table](20270101-1105/replay/positions.tsv)
shows 98 strong positions for Alamogordo with the full-window clock and
eight additional positions from Fort Worth. Preserve the [timing controls](20270101-1105/replay/README.md)
when comparing radio input modes. A fixed web latency can change the outcome.

The [subsequent IF study](20270101-1105/receiver/README.md) preserves
that failure and compares corrected tuning, carrier phase, one or both
sidebands, FM audio and direct waveform matching. With offline carrier
referencing, even Fort Worth alone supplied a verified page. That
offline study left the application unchanged.

**Later receiver result.** The [desktop Wide IF replays](20270101-1105/replay/README.md#later-desktop-replays-of-wide-if)
verified the page from each original web IF independently, with 118
strong Rapid positions at Alamogordo and 104 at Fort Worth. The
[controlled receiver](../../../docs/satellite-tunnel.md#wide-if-echoes-on-a-scheduled-sonate-2-send)
tracks predicted downlink Doppler and searches the remaining frequency
error in the captured IF. The [tracked comparison](../../../docs/validation.md#doppler-tracked-wide-if-on-the-round-rock-pass)
tests that separation with added error, noise and the actual local
listening intervals. Round Rock recorded FM-D during transmission and
only a short passive IF tail afterward. No replay reconstructs the
missing local Wide IF signal.

The [96-slot timeline](20270101-1105/field-timeline.tsv) connects playback,
local decisions, web observations and gateway reports. The [field audit](20270101-1105/README.md#evidence-by-scheduled-time)
found strong lanes in 31 of 64 played fields, including all 13 reported
relays. The archive retains [six original streams from four receivers](20270101-1105/web/README.md)
and the [station GUI record](20270101-1105/preclose/README.md).

## What happened at Cedar Park

These were supervised IC-7100 tests via DP0SNX on 145.825 MHz. The first
three directories name the approximate peak on 29 December 2026 UTC. The
two 31 December directories use the first scheduled minute of each pass.

| Pass and detailed record | Live evidence | Interpretation |
|---|---|---|
| [10:16, standard 25×](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/README.md#sonate-2) | 20 cycles sent with 256-byte fields. [Gateway packet 64755](20261229-1016/sn-AB3PI.json) showed 17 characters of sync. Local reception yielded zero stripes. | The [Highland waveform](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/short-pages.md) supports an early ending. No uplink recording established the cause or a universal relay limit. |
| [11:47, interleaved lengths](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/lengths/README.md) | 59 exchanges, 11 lengths. Offline combining found 25 correct protected bytes, 22 locally and 16 at multiple sites. | Three of five 96-byte attempts succeeded at two sites. No complete page. The control shifted in time also admitted one wrong byte. |
| [22:55, scheduled 96-byte fields](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/scheduled96/field.md) | 96 exchanges at four-second intervals. The IC-7100 recovered 31 strong repair bytes. [Gateway packet 64849](20261229-2255/relays.jsonl) independently confirmed one 96-character relay. | The combined page verified with two positions to spare by the end. Remote outages missed all 31 strong local receptions. Gateway sightings cannot count all repeats. |
| [31 Dec, 10:48 pass start, scheduled 96-byte fields](20261231-1048/README.md) | The normal GUI retained 53 strong local positions. All 53 matched the subsequently verified offline page. The final displayed zero covered only the current segment. Four web captures contained 26 additional strong positions after combining sources. | All 26 additional choices were wrong. Continuous replays and automatic merging did not verify a page. An isolated weak local choice at one missing coordinate did verify unsigned `ab3pi`, but a shifted-audio control and a missed uplink slot also completed it. This cannot establish the last coordinate came from a spacecraft reply. The 56 s gap does not establish a duty limit. |
| [31 Dec, 23:26 pass start, Balanced](20261231-2326/README.md) | Of 62 played fields, 25 yielded two strong positions locally. The GUI and its recording replay both reported 50 strong positions and no verified message. | Alamogordo added four positions. The 54 distinct strong choices across sites fell short of the 56 correct positions needed. Trying weaker choices also failed. |

The 31 December [10:48 station archive](20261231-1048/README.md) preserves
the local GUI evidence, four raw web-radio recordings and their timing maps,
public gateway snapshot, orbit data, recordings inventory, and replay details.
The [combined analysis](20261231-1048/combine/README.md) includes all
strong choices and source conflicts. Its [96-slot table](20261231-1048/combine/strong-positions.tsv)
shows slot-by-slot decisions and matches against the page reconstructed only
after verification. The [dated manifest](20261231-1048/SHA256SUMS) covers the
pass files. Its hash appears in the [SONATE-2 manifest](SHA256SUMS).
The [recording hashes](20261231-1048/recordings.sha256) include the seven
listening copies that the replay can regenerate.

The [23:26 archive](20261231-2326/README.md) includes the IC-7100 audio,
six overlapping web streams, the [pre-close export](20261231-2326/preclose/README.md),
[GUI replay results](20261231-2326/replay/README.md) and
[per-slot comparison](20261231-2326/diagnosis/by-slot.tsv). The evening
experiment used two byte decisions per active field. Keep its counts
separate from the morning's single-byte results.

## Lessons for changes to the receiver

* **Preserve the field geometry for each profile.** The relay regenerates
  1,200-baud AFSK. The experimental receiver integrates 639.17 ms
  coherently for one protected byte in Sensitive, about 12.5 bit/s
  during the field. Balanced uses a shared marker and two 43-character
  lanes in the same interval. Rapid splits that body into four lanes
  of 22, 21, 22 and 21 characters with its own shared marker.
  The [public calendar](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/scheduled96/schedule.tsv) fixes time, extent
  and coordinate. Blindly score all 256 values or leave an erasure.
  Never use received addresses, flags, lengths, nested data or gateway
  reports to change block boundaries or allocate storage. Only the
  protected page verifier can deliver content.
* **Compare energy and usable time separately.** At 96 bytes the measured
  local DATA energy per elapsed second was highest. At 72 bytes the
  matched DATA duration per elapsed second was slightly higher across
  sites. One 128-byte return had a strong tail. The poor 80-byte sample,
  81-byte successes and two inconclusive or incomplete 256-byte attempts
  do not identify a hard length cutoff. Recheck with interleaved lengths
  and independent uplink monitoring if investigating the shortening.
* **Keep strong and ranked decisions separate.** The [few-byte trials](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/lengths/README.md#few-byte-sensitivity)
  test winners and confidence gates. In the later [recording replay](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/scheduled96/field.md#noise-added-to-the-recording),
  the ranked continuation verified in 3/3 trials at +9 dB expected total
  post-FM power rise, 1/3 at +10 and 0/3 at +11 and +12. Strong-only
  continuation failed at +9. These tests reused the earlier 25 bytes.
  Absolute RF sensitivity remains unmeasured. Keep a separate empty
  decoder and distinguish streaming completion from retrospective fits.
* **Measure local time and tone again on each setup.** Local strong
  replies on 29 December at 22:55 started about 1.502 s after the scheduled
  boundary. The common −14 Hz correction applies to demodulated audio.
  Keep the wider acquisition search and reopen it after misses. A tight
  arrival cluster alone cannot establish physical delay spread. The
  [receiver study](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/scheduled96/README.md) separates post-FM and
  USB-D simulations and records their controls and failures.
* **Keep local reception independent.** Fit the sample clock separately
  for each remote stream, including reconnects. Group overlapping IF
  and FM projections by site. Web-only combining failed on 29 December at 22:55
  and introduced false strong choices into the mixed branch. Keep outage
  intervals distinct from observed windows with no matching reply.
* **Verify strong choices independently.** In the 31 December
  10:48 pass, each of 53 strong local choices matched the later verified page, but
  26 additional strong web choices were all wrong. The application verifier
  did recover the unsigned page from the local choices plus one actual weak
  observation. A delayed control and the slot with a missed uplink also
  yielded accepted pages. Preserve candidate provenance and controls before
  attributing a byte to a real spacecraft transmission.
* **Measure the whole pass.** At 23:26 the IC-7100 got 21 strong pairs
  in 23 transmissions during the best stretch, yet only 25 in 62 overall.
  [Independent packet matches](20261231-2326/diagnosis/field-checks.tsv)
  confirm a relay that the local receiver missed. Count distinct positions,
  preserve quiet and missed keys separately, and keep the per-site clocks.

## Planning and station checks

The [CelesTrak elements](59112.kvn) have epoch 2026-12-28 17:26:16.650240
UTC, NORAD 59112. Native one-second predictions at 30.5052° N,
97.8203° W, 240 m gave peak ranges of 1,256.31 km at 9.94° (11:47:00)
and 983.00 km at 15.36° (22:55:30). The free-space difference is
20 log₁₀(1256.31 / 983.00) ≈ 2.13 dB per Cedar Park leg under otherwise
identical conditions. The [evening prediction](20261229-2255/prediction.txt)
gave 201 s above 10°. Even with all replies present, 54 four-second
slots occupy 216 s. The earlier five 96-byte request intervals had a
4.7045 s median, about 254 s for 54 slots at that pace. The evening
plan used 384 s of the window above 3° and sent new repair coordinates.

The [mixed trial](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/lengths/slots.csv) had 0/15 matches at 5–7°,
4/10 at 7–8°, 4/11 at 8–9° and 17/23 at 9–10° (lower bound included).
In the evening, [slots 41–63](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/scheduled96/slots.csv) around the
higher peak yielded **zero** strong local decisions. The operator drove
to maintain replies and reported that other Cedar Park sites work
better. No route was logged. Site, motion, antenna pattern, obstructions,
interference and relay availability remain confounded. Avoid hard-coding
an elevation threshold or budgeting that geometric gain as measured margin.

After a vehicle restart, rediscover the radio and paired USB codec.
Verify mode, power readback, USB modulation and playback gain unkeyed.
The evening run used automatic FM-D 50 W, 255/255 RF, USB MOD 44 and
−12 dB paired playback, restored to −23 dB on release. Actual watts
and deviation were unmeasured. Check [UTC synchronization](20261229-2255/clock.txt)
separately from capture buffering and RF turnaround. Keep scheduled
positions fixed, skip expired ones and never queue catch-up traffic.
Avoid editing an active launcher. Check each stream's stop record
and the final radio release independently.

## Recording inventory

On 1 January at 23:43 UTC, the [station](20270101-2343/station/pass-1798847014828474-0/capture.tsv)
recorded 212.934 seconds of Wide IF during the send. A separate
3.436 seconds came from later listening. The [ten web files](20270101-2343/web/README.md)
contain 179,535,033 original audio bytes from Fort Worth, Hyde Park
and Alamogordo. Only the first two sites covered the full window.

At 11:05 UTC, the [Round Rock station](20270101-1105/station/pass-1798801510807815-0/capture.tsv)
recorded 212.93 seconds of FM-D across 64 listening intervals. Preserve
the [separate passive IF tail](20270101-1105/station/pass-1798801897954974-1/capture.tsv).
The [four web receivers](20270101-1105/web/README.md) supplied six
nonempty recordings totaling 170,385,906 original audio bytes. Use the
first Alamogordo RTL-2 segment and the Hyde Park retry for the pass.

For 31 December at 10:48, see the [four original web-radio streams](20261231-1048/remote/README.md)
and [local receiver decisions](20261231-1048/station/preclose/README.md).
No local PCM was saved on that pass. At 23:26 the GUI recorded
[FM-D audio with UTC and gap markers](20261231-2326/station/pass-1798759602810273-0/capture.tsv)
and a short passive IF tail. The [web inventory](20261231-2326/sdr/README.md)
separates three full-length views from three partial ones.

All three 29 December local streams are original mono 48 ksample/s little-endian
IEEE float32 receiver output. Preserve the gaps. Concatenated samples
alone do not form a continuous UTC timeline.

* **10:16** — [USB-D event map](20261229-1016/tunnel/live/events.tsv)
  and `tunnel/live/rx-48k-f32le.raw` contain 147.08 s of RX. Map only
  RX rows by sample offset and count. Separate discontinuities at TX
  and use the callback times, modes and dials. The complete Highland NY
  `NY-SNif-1.adpcm` plus [cursor map](20261229-1016/NY-SNif-1.packets.tsv)
  support the strongest prefix and tail comparison, including time-shifted
  controls. For the [known-prefix diagnostic](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/short-pages.md#reproduction)
  run the compiled probe in `20261229-1016` with `NY -14` and `NY 0`.
  Cycle 19 yielded 0.56501 and 0.05142 respectively. The other sites'
  comparison rows are in the [original table](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/coherent-prefix.csv).
* **11:47 and 22:55** — FM-D `rx.f32` is indexed by `rx.tsv` with Unix
  seconds for the sample block, zero-based float offset, count, receive
  dial in Hz, gap flag and station slot annotation. The separate
  `events.tsv` records radio operations and both dials. The later
  detector ignores the annotation and events. The earlier
  [transmit plan](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/lengths/transmit-plan.tsv) and `20261229-1147/record.bin`
  (the 600-byte public channel 0 record shared across passes) are
  transmitter references for subsequent checks.
* **11:47 remote contribution** — Alamogordo wide IF supplied slots
  31, 39 and 43 (values 201, 23 and 76) absent from local recovery.
  `NM-SNif-1.adpcm` is the unmodified byte range [24571168, 33493755)
  of the [original input](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/lengths/inputs.sha256), 8,843 complete
  SYNC blocks. Its [cursor map](20261229-1147/NM-SNif-1.packets.tsv)
  retains original arrival milliseconds, cumulative byte cursors and
  commanded dials. Subtract 24,571,168 from cursors for this excerpt.
  Both remote streams use [OpenWebRX ADPCM decoding](../../../tests/matrix_field_capture.hpp),
  2,002 samples per 1,009 bytes, nominal 48 ksample/s and a 12 kHz IF.
  The first block provides warm-up. The original Alamogordo fit used
  47,831.618716 samples/s with origin 1798543580.486227 Unix seconds
  including the 180 ms adjustment. Add 48,752,704 samples to excerpt
  indices to use that fit. Other web streams are represented by their
  site results and historical hashes, without copies of every stream.
* **22:55 continuation** — [prior.csv](20261229-2255/prior.csv) contains
  whitespace-separated coordinate and byte pairs from [diversity.csv](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/lengths/diversity.csv)
  with window zero, slot below 54 and value ≥ 0. The
  [live decisions](20261229-2255/observations.csv) are checked only
  after acquisition. Neither the expected text nor the reference
  record supplies missing decisions.

## Replay from the repository

For both 1 January passes, open the station's `capture.tsv` directly in
Replay pass. The [23:43 replay instructions](20270101-2343/README.md#replay-the-local-if)
give the settings and expected verification. For 11:05 UTC, use the
[Alamogordo instructions](20270101-1105/replay/README.md#reproduce-the-inputs)
to regenerate all four GUI input pairs with known digests. Check the
[original web streams](20270101-1105/web/README.md#integrity) before
conversion. Only the Fort Worth PCM requires reassembly on that date.

The [31 December 10:48 replay](20261231-1048/README.md#offline-replay) can
regenerate the listening copies and check the scheduled and shifted audio.
For 23:26 use [Replay pass](20261231-2326/README.md#open-a-recorded-pass)
directly on the local capture. Only the two largest Fort Worth streams
need [reassembly](20261231-2326/README.md#verify-and-reassemble).
For the earlier passes, the native recording test uses the 29 December inputs.

From the repository root, verify the [SHA-256 manifest](SHA256SUMS)
and run the native tests. No network, radio or ignored files are needed
for the recording test. The last command measures a noisy replay.

```sh
A=_ref/satellites/SONATE-2
(cd "$A" && sha256sum -c SHA256SUMS)
(cd "$A/20261231-1048" && sha256sum -c SHA256SUMS)
(cd "$A/20261231-2326" && sha256sum -c SHA256SUMS)
(cd "$A/20270101-1105" && sha256sum -c SHA256SUMS)
(cd "$A/20270101-1105/web" && sha256sum -c SHA256SUMS)
(cd "$A/20270101-2343" && sha256sum -c SHA256SUMS)
./build.sh test tunnel
ctest --test-dir build/dev -V -R '^tunnel_sonate_(archive_tx|echo_replay)$'
python3 "$A/20261231-1048/reproduce.py" decisions
build/dev/test_tunnel_sonate_recording
build/dev/test_tunnel_sonate_recording "$A/20261229-2255" 9 731
```

Expected clean output is `positions=96 prior=25 strong=31 strict_first=81 ranked_first=81 replay_verified=1`.
The two first-verification counts are one-based, with zero for no delivery.
`replay_verified` reports the ranked whole-recording fit. The test
reacquires the evening audio with the earlier decisions frozen. It
does not rerun the exploratory multi-site selection. The optional noise
mode reports measurements and permits failed deliveries. See the
[field method](../../satellite/Astra-6.3/measurements/ao73-sonate2-20261229/scheduled96/field.md#noise-added-to-the-recording)
for window power, seed handling and limitations.

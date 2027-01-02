# Could the Round Rock deck hear SONATE-2 on Wide IF?

**Later field result.** On [1 January at 23:43 UTC](../../_ref/satellites/SONATE-2/20270101-2343/README.md)
the IC-7100 at the deck supplied a whole verified Rapid message live,
reproduced from the original local IF recording. This establishes that
reception there was possible on that pass. No simultaneous calibrated
noise measurement links it to an S9 trial. The estimate below concerns
the earlier 11:05 UTC pass and retains its original assumptions.

**Partial reception of Rapid data looks plausible. I would not count on
a whole message at S9.** With the IC-7100 dial held through each reply, lowering
the modeled noise by 3 dB changed the outcome. The IC-7100 saved only FM-D
during the relevant exchanges. The experiment below estimates what a
different receiver could have done. Neither RF signal level nor in-band
noise density was measured at the deck.

## What the IC-7100 actually captured

The operator recalls roughly S5 at the open Cedar Park lot and S9 at the
Round Rock Public Library garage, both in FM with the same RF settings
and preamp on. These are approximate idle readings. There is no
time-stamped S-meter series. Do not assume all Cedar Park passes used the
same parking spot or had identical noise.

* **Cedar Park, 31 December 2026, 10:48 UTC.** The operator heard many
  clear replies with long interruptions. The [station record](../../_ref/satellites/SONATE-2/20261231-1048/README.md)
  preserves 53 correct strong positions. No local PCM survived, and the
  running GUI did not verify the page.
* **Cedar Park, 23:26 UTC.** This [second pass](../../_ref/satellites/SONATE-2/20261231-2326/diagnosis/README.md)
  has paired local audio and decisions. The IC-7100 yielded 25 strong
  Balanced pairs in 62 played fields. Five of six reported relays matched
  the local strong pairs. The best stretch gave 21 pairs in 23 attempts.
* **Round Rock, 1 January 2027, 11:05 UTC.** The [timeline](../../_ref/satellites/SONATE-2/20270101-1105/field-timeline.tsv)
  shows all 64 scheduled fields played. Thirteen distinct gateway reports
  and additional web-radio observations independently establish replies.
  [Alamogordo and Fort Worth](../../_ref/satellites/SONATE-2/20270101-1105/replay/README.md#later-desktop-replays-of-wide-if)
  each verified the message on Wide IF. Those are different receive sites.
  A good uplink cannot raise a regenerated downlink's transmitter power.

I reran both local `station/pass-*-0/capture.tsv` files with the native
[GUI replay](../../src/gui/tunnel/pass_replay.cpp), Auto and no prior
positions. With receiver sources at `4cb54f09`, Cedar Park gave 18 Sensitive,
50 Balanced and 5 Rapid strong positions. Round Rock gave 0, 0 and 0.
Both recordings contained 63 gaps. Neither page verified. Compare the
transmitted profile only. Positions from different profiles cannot be added.

For a second check, take the 28,800 FM-D float samples starting 1.51 s
after each four-second key. Locate the nearest indexed block start and
advance its sample offset by the rounded UTC difference at 48 kHz.
All 192 windows were present without a break. Compute
`10 log10(mean(sample²))` per window, then take medians by
[Cedar Park labels](../../_ref/satellites/SONATE-2/20261231-2326/diagnosis/by-slot.tsv) or Round Rock
timeline. The first UTC keys were 1798759606 and 1798801514 respectively.

| Local FM-D windows | Cedar Park, dBFS (count) | Round Rock, dBFS (count) |
|---|---:|---:|
| Scheduled quiet | −27.12 (32) | −26.79 (32) |
| Strong on the transmitted profile | −31.59 (25) | none |
| Played without local strong evidence | −27.04 (37) | −26.94 (64) |
| Gateway-confirmed subset | −32.19 (6) | −27.15 (13) |
| At least one web FM lane on the original timeline | — | −27.08 (31) |
| No such web lane | — | −26.81 (33) |

Cedar Park's strong windows had 4.48 dB less audio power than its quiet
windows. Round Rock's gateway windows showed only a 0.36 dB difference.
These are descriptive comparisons of discriminator audio, including
noise. FM limiting, filtering, deviation and gain prevent conversion
of those differences to RF signal strength or a Wide IF advantage.

**Can the known data be recognized below the FM decoder threshold?**
As an aided check, compare each [Cedar Park gateway field](../../_ref/satellites/SONATE-2/20261231-2326/station/relayed-packets.jsonl)
or [deck gateway field](../../_ref/satellites/SONATE-2/20270101-1105/station/gateway-fields.tsv)
with every other gateway field from the same pass in the same recorded
window. Use all 96 bytes in least-significant-bit order, NRZI flip on
zero, and both initial tone states. For each 40-sample cell take the
squared complex tone sums at 1200 and 2200 Hz. Average
`(expected − other)/(expected + other + 1e−20)` over the 768 cells.
Maximize for each candidate over both states, common tone shifts
−200 to +200 Hz by 20 Hz and start offsets −600 to +200 samples by 10
relative to key +1.50 s. This approximate alignment permits the first
bit to be imperfect at an HDLC stuffing boundary.

The correct field ranked first in **5 of 6** Cedar Park windows
(scores 0.379–0.850 for the five, 0.079 for missed slot 35).
At Round Rock it ranked first in **1 of 13**, slot 71, scoring
0.142 against 0.123 for the strongest wrong field. The initial
±80 Hz search had the same winners, with slot 71 scoring 0.133
against 0.123. One win is the
nominal chance expectation for 13 equally likely candidates across
13 windows. This small, dependent comparison supplies no convincing
local payload identification. It is a diagnostic with known answers,
separate from blind decoding.

The separate `pass-*-1` IF files start at 23:33:10.477 and 11:11:38.593,
**after** the final exchanges. They hold 559,056 and 478,752 samples
(11.647 and 9.974 s). Neither clips. Overall RMS was 0.03144 and
0.03315 of full scale. With a 32,768-point Hann spectrum, half overlap
and one-sided power normalized by window energy, median integrated
6–12 kHz levels were −32.71 and −32.31 dBFS. The similar output levels
cannot establish similar antenna noise or recover an earlier reply.
Receiver gain, AGC and the signal content of these short tails are unknown.

## From the meter to a conditional link budget

[ARRL's IC-7100 bench test](https://www.arrl.org/files/file/ProductReviewsForDeb/2014/pr072014.pdf#page=4)
reports VHF S9 at 3.12 µV with preamp on, about −97.1 dBm in 50 Ω.
The [service adjustment](https://www.f1nqp.fr/fichier/IC-7100/ic-7100_service_manual.pdf#page=31)
uses a −97 dBm VHF test carrier. This is a signal calibration. Treating
an idle FM indication as that much broadband noise in 15 kHz is an
assumption. The [IARU recommendation](https://www.iaru-r1.org/wp-content/uploads/2024/11/VHF_Handbook_V10_02.pdf#page=107)
of 6 dB per S unit makes S5 to S9 a nominal 24 dB increase. The actual
IC-7100 scale below S9 and its response to noise are uncalibrated here.

For a **15 kHz broadband** S9 example, the noise density is
−97.1 − 10 log₁₀(15000) = **−138.86 dBm/Hz**. A 27 dB-Hz target
then needs **−111.86 dBm** at the receiver. At 30 dB-Hz it needs
−108.86 dBm. The [current Rapid trials](../../docs/validation.md#unified-rapid-if-acquisition)
verified 5/5 and 3/4 generated pages at 27 dB-Hz with 26 full replies.
That operating point is a useful reference, never a hard cutoff for
individual replies or a forecast of decoder success.

For scale, [Icom](https://www.icomjapan.com/lineup/products/131/?open=1)
specifies 0.18 µV FM sensitivity at 12 dB SINAD in 15 kHz on 144 MHz.
[ARRL measured](https://www.arrl.org/files/file/ProductReviewsForDeb/2014/pr072014.pdf#page=3)
0.16 µV at 146 MHz and a 4 dB VHF noise figure with the
preamp on. The latter figures give roughly −122.9 dBm against a
290 K input-referred floor near −170 dBm/Hz, or 47 dB-Hz. The roughly
20 dB separation from 27 dB-Hz compares a conventional FM quality test
with a modeled page recovery point. It is **not** a measured modem gain.
An audible FM reply can lie above or below the bench quality criterion.

## Replaying the geometry with a generated downlink

The [native calculation](deck.cpp) uses the [archived orbit and site](../../_ref/satellites/SONATE-2/20270101-1105/orbit/README.md)
and the [mission's stated 500 mW](https://www.informatik.uni-wuerzburg.de/en/space-technology/projects/active/sonate-2/information-for-radio-amateurs/)
at 145.825 MHz. At the 52.1° peak, range is about 412 km, giving
128.0 dB free-space loss and −101.0 dBm for isotropic antennas.
The [path model](../../include/datapump/satellite/path_loss.hpp)
adds 3 dB polarization loss and up to 6 dB low-angle loss. The
[installed vertical](../../include/datapump/satellite/station_loss.hpp)
adds 3 dB installation loss and an elevation-dependent projection loss
of about 4.2 dB at the peak. With 0 dBi broadside gain and 0 dBi assumed
spacecraft gain toward Texas this gives approximately **−111.3 dBm**
at culmination. The vertical's pattern makes the best modeled returns
slightly away from culmination. Actual orientation, polarization, feed
loss, reflections, obstructions, impulsive interference, receiver
overload and a changing noise floor could move the result either way.

The source reconstructs the sealed page from the Alamogordo observations.
For a concrete reply schedule it uses the 38 played keys with at least
three correct strong lanes in the archived [two-sided first scan](../../_ref/satellites/SONATE-2/20270101-1105/receiver/README.md#what-happened-during-the-apparent-silences).
This retrospective selection favors returns heard in New Mexico.
It includes 12 of the 13 confirmed gateway keys and omits slot 74.
The full set of actual relays is unknown.

For each of 96 keys the calculation propagates the orbit at key +1.8 s,
renders three seconds of receiver noise and gates an independently
regenerated AX.25 frame only at the selected keys. It uses the native
[RF renderer](../../src/tunnel/simulation.cpp) with matched noise
draws, 12 kHz channel filtering and either direct real IF or conventional
FM discrimination. Both comparisons inject a hypothetical frequency
error of +1070 Hz plus 2 Hz per slot and −2 Hz/s inside the window.
The deck frequency error was never measured.

* **Held dial** approximates the [scheduled GUI](../../src/gui/tunnel/session.cpp).
  The [archived index](../../_ref/satellites/SONATE-2/20270101-1105/station/pass-1798801510807815-0/capture.tsv)
  shows a single dial in each of the 64 active receive windows. Use
  that dial and add the predicted downlink Doppler relative to it. The
  slope is the difference of instantaneous Doppler at key +2.3 s
  and +1.3 s divided by one second, anchored at +1.8 s. It reaches
  67.12 Hz/s in magnitude among the 38 returns. On a 10 ms grid over
  +1.00 to +2.56 s the maximum difference between the linear model
  and direct orbital evaluation was 0.343 Hz or less. The geometric
  difference from the dial alone reached 64.16 Hz. This comparison
  includes frequency slew on the raw samples. It does not reproduce
  tuning transients or actual transmitter frequency instability.
* **Ideal tracking** removes all geometric motion, leaving only the
  hypothetical frequency error. This was the original control.

Bell launch phase varies, peak deviations cycle across 1250, 1650 and 1875 Hz and
the information field starts near key +1.50 s. These are test assumptions.
It uses the local index to bound the available listening time within
each key. All 64 played slots cover key +2.56 s, and quiet slot 78
ends early at +2.546 s. Each window has a fresh break and a uniform
sample clock, unlike the original continuous stretches across quiet
keys. It does not feed any local FM samples into the IF model.

The resulting PCM, public UTC, breaks and input type go to a fresh
[Rapid PageReceiver](../../src/tunnel/sonate_receiver.cpp) with
the normal channel and amateur keys. The echo check below additionally
offers the ordinary projection callback. This is the compiled decoder
used for scheduled echoes, run offline without GUI load or queue
pressure. No sent byte, known payload timing, injected oscillator
offset or reply mask enters acquisition. Successful delivery must match the original
unsigned text, timestamp and save restrictions. Ranked choices can
verify a page with fewer than 54 **strong** positions.

### Held dial and the practical estimate

The radio sets a Doppler-corrected dial **between** replies. That
still leaves frequency motion **during** the reply. The Rapid receiver
stores the original real IF for history before trying an optional
projected audio view. An error that stays well inside the passband
can still cost sensitivity in a long integration.

The main held-dial comparison supplies raw IF or discriminator audio.
The separate `echo` check also runs the GUI's [packet carrier estimator](../../src/gui/tunnel/packet_carrier.cpp)
on the raw blocks in echo mode. It offers the receiver the live
[field projection](../../src/gui/tunnel/field_search.hpp) using only
the estimator's measured hit and the predicted orbital frequencies.
It allows every request regardless of processing headroom. An empty
projection cannot change the decoder input. The real GUI can defer
pilot work or skip an alternate view under load.

| Input | Noise relative to S9 | Returned C/N₀, dB-Hz | Seeds | Strong positions | Verified |
|---|---:|---:|---|---|---:|
| FM | 0 dB | 17.0–28.0 | 5711 | 0 | 0/1 |
| Wide IF | −6 dB | 23.0–34.0 | 5711, 5783 | 107, 108 | 2/2 |
| Wide IF | −3 dB | 20.0–31.0 | 5711, 5783 | 69, 62 | 2/2 |
| Wide IF | 0 dB | 17.0–28.0 | 5711, 5783, 5849 | 6, 4, 11 | 0/3 |
| Wide IF | +3 dB | 14.0–25.0 | 5711 | 0 | 0/1 |

The nominal 5711 trace explains what partial reception can mean. Of
six strong scheduled positions, **four were correct**. One matched in
slot 35 and three in slot 56. Two scheduled decisions were wrong, as
were three strong decisions in the separate coherent history. All
these slots had a simulated reply. Lanes and branches cannot be pooled
or treated as independently decoded packets. No message verified.

The **echo** repeat at S9 on seed 5711 produced 9 nonempty alternate
projections for 96 requests. The strong-decision trace was identical
to the raw held-dial run, again six strong scheduled positions and
no page. This checks one draw, without claiming that the projection
cannot help a different recording. The [GUI input path](../../src/gui/tunnel/session.cpp)
passes the raw block to Rapid alongside the optional view.

### Ideal tracking control

The first nominal Wide IF run used noise seed 5711. After that success,
the two additional nominal draws were 5783 and 5849. The other rows
are paired comparisons at the listed seeds. Each number under strong
is the final single-pass count for that seed.

| Input | Noise relative to S9 | Returned C/N₀, dB-Hz | Returns ≥27 of 38 | Seeds | Strong | Verified |
|---|---:|---:|---:|---|---|---:|
| FM | −24 dB | 41.0–52.0 | 38 | 5711 | 118 | 1/1 |
| FM | 0 dB | 17.0–28.0 | 13 | 5711 | 0 | 0/1 |
| Wide IF | −6 dB | 23.0–34.0 | 31 | 5711 | 102 | 1/1 |
| Wide IF | −3 dB | 20.0–31.0 | 24 | 5711, 5783 | 79, 63 | 2/2 |
| Wide IF | 0 dB | 17.0–28.0 | 13 | 5711, 5783, 5849 | 22, 22, 20 | 3/3 |
| Wide IF | +3 dB | 14.0–25.0 | 0 | 5711, 5783 | 1, 1 | 0/2 |

The two 13s in this study are different. The count of modeled returns
at or above 27 dB-Hz has no selection relationship to the count of
gateway reports. The −24 dB row holds the **deck** geometry and reply
set fixed and changes the assumed noise. It does not simulate the
earlier Cedar Park pass.

### Limits and a useful field check

These comparisons show that a few decibels can change the outcome.
The ideal tracking result motivates investigating orbital correction
of **raw IF before the existing history search**. It does not demonstrate
that a practical correction removes all motion or performs as well as
the ideal control. This small study gives no success
probability. A 3 dB weaker downlink has the same C/N₀ effect as 3 dB
more broadband noise. A meter dominated by a narrow interfering line
could overstate the noise across most of the useful band. A line on the
carrier, receiver overload, time-varying polarization or a narrower
meter bandwidth could make this example optimistic.

For a repeat on the IC-7100, arm with both **Decode echoes** and
**Record pass**, confirm the [Wide IF echo preview](../../docs/satellite-tunnel.md#wide-if-echoes-on-a-scheduled-sonate-2-send),
and retain local IF during both replies and quiet slots. Note the meter,
preamp, RF gain, attenuation and filter. Compare gateway-confirmed keys
with the same local quiet intervals. A simultaneous independent web
recording helps establish that replies existed. It cannot replace the
local recording. A calibrated noise or test signal would separately
improve the mapping from meter units to antenna power.

### Reproduce

The local recordings, indexes, labels, orbital record and web position
tables checked against their dated SHA-256 manifests. For the FM-D
replay use [Replay pass](../../docs/satellite-tunnel.md#replay-a-recorded-sonate-2-pass)
on the two station indexes with empty history. For the conditional
experiment, use the repository's native developer build. From the
project root with Bash, GCC 14.2 and the Linux libraries in `build/dev`:

```bash
root=$PWD
archive="$root/_ref/satellites/SONATE-2/20270101-1105"
scratch="$root/local-evidence/sonate-site"
mkdir -p "$scratch"
cd build/dev
c++ -std=c++20 -O2 -Wall -Wextra -I../../tests -I../../src -I../../include \
  -c ../../research/sonate-2-site-noise/deck.cpp -o "$scratch/deck.o"
c++ "$scratch/deck.o" -o "$scratch/deck" -Wl,--start-group \
  libdatapump{_gui_application,_tunnel,_fast,_fast_signatures,_legacy_sqi,_sqisign_i,_satellite,_orbital_files,_fft,,_helper,_background_noise,_local_access}.a \
  -Wl,--end-group third_party/xz/liblzma.a -lcrypto -ldl -lpthread
"$scratch/deck" "$archive" if 0 5711 held
"$scratch/deck" "$archive" fm 0 5711 held
"$scratch/deck" "$archive" if 0 5711 echo --trace
```

The arguments after the archive are the receiver, noise offset in dB,
seed and receiver configuration (`held`, `ideal` or `echo`). Substitute
the other table entries to repeat the comparisons. Optional `--trace`
prints diagnostic candidates after verification, with the stage, one-based
slot, position, strong flag, modeled return flag and value-match flag.
Count positions only within a single receiver branch. A candidate in the
trace can be rejected later, repeated, or only tentatively ranked.
The calculation needs no radio or network connection. Its binary and
temporary outputs are disposable after checking the table.

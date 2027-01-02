# ISS FM · Cedar Park · 2 January 2027 UTC

**The ordinary GUI completed the scheduled IC-7100 playback. The North
Texas recording contains strong evidence of the expected pattern late in
the word. The same GUI did not decode that recording.** Controlled
replays of synthetic ISS signals in recorded Oregon background did
complete at both signs of a 2.3 kHz error and at a weaker centered level.

[Station record](station/README.md) · [Field notes](station/field-notes.md) ·
[Original recordings](web/README.md) · [Ordinary GUI](desktop/README.md) ·
[Measurement graph](analysis/contrast.svg) · [Reproduction guide](REPRODUCE.md)

## What was sent

The station operator had already [armed the GUI](station/armed.png).
The session was Public Amateur, FEC 0, text `ab3pi`, 10-bit value 1004.
The radio used FM-D on 145.990 MHz with 67 Hz access. The downlink
reference was 437.800 MHz. The predicted upper sideband was centered
900 Hz above the moving FM carrier. The [reservation](station/settings-6.png)
allowed 20.48 s of DATA, 20 copies, two looks and 640 holds of 32 ms on
a 16-position grid. The station used Auto power with a 100% target
and 6 dB reserve.

| UTC | Independent record |
|---|---|
| 04:21:28 | The [freshest of two orbit services](predictions/preflight.md) supplied NORAD 25544 with epoch 1 January 19:04:00.901632. |
| 04:31:38 | [Three NTP probes](station/recheck-ntp.tsv) placed servers 5.8–11.5 ms ahead of the synchronized host. Network asymmetry remains unmeasured. |
| 04:32:35.328 | [Reservation opened](station/post-1.png). The GUI committed the following public opening, 2.048 s later, within the deadline. |
| 04:32:37.376 | [Verified CI-V PTT](station/043237.png) and opening **878351737**. The [audio trigger](station/playback-check.txt) mapped to the same host clock 2.371 ms later. |
| 04:32:57.856 | Nominal DATA end. The device entered drain after **983,040 stereo frames** submitted at 48 kHz. The left mixer returned from −12 dB to −23 dB. |
| 04:32:59 | [Receive tracking resumed](station/043259.png). The simplex station had no simultaneous capture. The [last view](station/043358.png) showed no queued TX. |
| 04:38:21 | The checked orbit was [saved in the station cache](predictions/publication.txt) after set. Both published files matched the isolated native import. |

The [displayed uplink reference](station/dials.tsv) rose from
145989486 to 145990155 Hz across playback. The [last TX pane](station/post-16.png)
reported 50 W nominal, USB MOD 44/255, peak PO 227/255, peak ALC 98/255,
SWR maximum 0/255 and minimum Vd 106/255 from twelve samples per meter.
No calibrated RF power, deviation or airtime measurement was available.
The [armed application](station/settings-12.png) showed a 1.7-day element age,
consistent with its existing cache. We left the reservation intact.
The exact loaded epoch is unknown. Fresh predictions drove the orbit check,
[site-specific replay](geometry/README.md) and tone analysis. The difference
from the station cache was at most 4.565 Hz up and 13.690 Hz down on the
comparison grid. Cedar Park peaked at 32.007° at 04:32:53 UTC.

## What the receivers heard

[Four original streams](web/packets.tsv) contain 81,163,336 ADPCM bytes
and 65,070 arrival records. The first North Texas segment stopped when
the shared receiver changed profile. The second segment and both Oregon
streams covered the full word independently. All three used USB on
437.788 MHz. No segments were joined or filled.

| Receiver | Approximate elevation during DATA | Longest packet interval across DATA | Finding |
|---|---:|---:|---|
| [Muenster, North Texas](web/central/Ntx2-ISS-1.adpcm) | 36–42° | 141 ms | Moving carrier, expected pattern strongest in final quarter, no GUI message |
| [K7OLI, Oregon](web/west/OR-ISS-1.adpcm) | 1.1–1.3° | 184 ms | No strong carrier near prediction or native DATA |
| [Westy RX, Oregon](web/west/OR2-ISS-1.adpcm) | 1.2–1.3° | 237 ms | No strong carrier near prediction or native DATA |

Packet intervals describe delivery over the network. They do not
measure missing radio samples. Site elevations are geometric estimates.
The operator's [local voice observations](station/field-notes.md) support
intermittent omnidirectional reception. Sparse traffic limits any elevation
claim. The [preflight status sources](predictions/iss-status.md) were
inconclusive about the specific slot.

**Carrier.** The [independent survey](carrier/README.md) compared the
strongest lines in 160 consecutive 128 ms windows at North Texas.
Of 57 strong peaks, 54 fit a 100 Hz interval moving with ISS Doppler.
At most eight fit any fixed 100 Hz interval. Median residual was about
+107 Hz. Activity also occurred before and after DATA. A repeater
carrier alone does not establish whose modulation was present.

**Modulation.** The [primary alignment test](analysis/README.md)
failed at every site. The two North Texas fits differed by 50 Hz and
both cross-check scores failed. A supplemental check used the timing
assumption from the [earlier SO-131 test](../../SO-131/20270102-0404/analysis/README.md).
All 1,024 candidate words got separate frequency estimates using the
first 480 positions. Holding each estimate fixed, **1004 ranked first
on the final 160** with a mean log ratio of 0.921 versus 0.202 for
the runner-up. Full-word ranks 35 s earlier and later were 902 and 893.
The candidate ranking always produces a winner. It uses a known opening
and cannot establish blind acquisition, authentication or error probability.

![North Texas late rise and the two Oregon comparisons](analysis/contrast.svg)

The [supplemental power estimate](analysis/summary.tsv) in 112.5 Hz
was about −0.95 dB for the entire word. Across successive 5.12 s
quarters there was no positive excess in the first, then −6.38,
−0.15 and +3.31 dB. The graph shows signal plus noise relative to
background, which stays finite in noise-only windows. The quoted SNR
subtracts the background in linear power before taking the logarithm.
The last quarter alone substantially overstates what was available
across the interleaved word.

## What the application recovered

The [normal desktop executable](desktop/status.tsv) processed the
original 195 s North Texas excerpt through **Replay pass** with both
public Auto calendars and zero corrections. It [reported no received
signal](desktop/Ntx-raw-gui.png) and no scored completion. The
[native replay](trials.tsv) likewise found no DATA. Its global maximum
was 5.889 on raw audio and 6.255 on the modeled moving IF, below 9.015
in each run. The 90 s, one-calendar pilot gave 6.404. The maxima are
dimensionless search statistics. They are neither SNR nor scores
specifically for the expected word. Both Oregon trials missed, as did
the North Texas +60 s clock control.

The [diagnostic replays](diagnosis/README.md) separately tested the
scout, a −46 ms clock adjustment and fitted frequency. None recovered
DATA. Three [alternative front ends](demod/README.md) also missed.
A single frequency trim or clock correction has no demonstrated remedy
here. The [planned 14 dB margin](station/settings-3.png) assumed successful
capture, a particular station model, a shared repeater with the assumed
power and only a short gap. The web receivers have different paths, gains
and noise. These data cannot assign the deficit to one link, establish
missing RF watts or calibrate a universal satellite penalty.

### Controlled frequency and sensitivity checks

The [controlled experiment](injection/README.md) placed a modeled FM
transmission in pre-transmission Oregon background. Its address was
**878351611**, distinct from the real word. Displacement was applied
before the modeled tracking filter. A fixed 0.5 amplitude pad covered
signal and background together. No fitted correction entered the GUI.

| Ordinary desktop input | Requested total FM level relative to broadband background before IF | GUI outcome |
|---|---:|---|
| [−2300 Hz](desktop/sim-minus-gui.png) | −8 dB | `ab3pi`, scored completion |
| [+2300 Hz](desktop/sim-plus-gui.png) | −8 dB | `ab3pi`, scored completion |
| [Centered, weaker](desktop/sim-weaker-gui.png) | −16 dB | `ab3pi`, scored completion |

The [same-bandwidth comparison](analysis/controls/README.md) put the
weaker synthetic success at +0.70 dB in 112.5 Hz, about 1.65 dB above
the North Texas whole-word estimate. At 187.5 Hz the corresponding
estimates were −1.31 and −2.24 dB. These are two different waveforms,
backgrounds and fade histories. Neither difference measures the additional
uplink power needed to turn this miss into a decode.

The native checks also recovered the centered −8 dB case. Background
alone, the −50 dB control and an incorrect UTC gave no DATA.
The [unexpected −16 dB recovery](injection/weaker.log) failed the
initial expectation of silence and was confirmed on the same input.
Each positive example used the ordinary search and five scored quiet
intervals. The [baseline acquisition radius](geometry/if_placement.csv)
was ±2500 Hz. The live receiver can add prediction uncertainty.

These discrete examples show that the software can tolerate a substantial
displacement in this model. They do not qualify every offset, a physical
IC-7100 UHF IF response, a calibrated receiver sensitivity, or the live ISS
word. In particular, the control assumes successful access and a steady
uplink. The timing, carrier and modulation evidence from this pass warrant
testing a late-rising return, with all blind hypotheses and false-alarm
controls intact, before changing receiver thresholds.

# JO-97 · Cedar Park to Virginia · 2 January 2027 UTC

**The ordinary Data Pump GUI sent one scheduled Matrix FSK word. The same
executable recovered `ab3pi` from the Virginia web recording and marked
the message complete at the local pass end.** It also succeeded with
2.02 dB of added degradation in the measured 20 Hz aperture. Replaying
the recording through a modeled tracking IF exposed a failure. Changing
only the model's gain curve to an ideal flat passband restored reception.

[Station evidence](station/README.md) · [Desktop outcomes](desktop/status.tsv) ·
[Original recordings](web/README.md) · [All 20 native trials](trials.tsv) ·
[Offline reproduction](REPRODUCE.md)

## Transmission and timing

The operator had already armed the IC-7100 in `datapump-gui`. The
[reservation](station/pre-restored.png) used the inverting JO-97 U/v
channel, 435.104 MHz up and 145.871 MHz down, Public Amateur, FEC 0,
Auto elevation power, 100% courtesy factor and 6 dB reserve. The
[receipt](station/post-2.png) distinguishes the original window at
03:51:56.160 from DATA at **03:51:58.208**, one 2.048 s opening later.
The latter was 9:51:58.208 pm CST on January 1. The cause of that shift
was not established. The [audio audit](station/playback-check.txt)
places the host trigger 0.569 ms after the committed opening. The
11,796,480 submitted frames at 48 kHz cover 245.760 s through
03:56:03.968, comprising [192 holds](analysis/observed-tones.tsv) of
1.28 s. The GUI verified CI-V PTT. Its local playback receipt alone
could not establish delivery.

The [displayed uplink dial](station/dials.tsv) rose 17,651 Hz across
eleven retained views. [Last TX](station/last-tx/detail-32.png) shows
155 readings each, with raw PO peak 173/255, ALC peak 64/255, maximum
SWR indication 81/255 and minimum Vd 114/255. The 20.30 W opening
setting and these uncalibrated readings cannot establish antenna power.
The station was simplex. Record pass and Log TX were unchecked. The
remote recordings supply the receive evidence.

The [clock checks](station/README.md#prediction-and-clock) found active
synchronization and external estimates within 38 ms just before playback.
[Fresh CelesTrak elements](predictions/preflight.md) were fetched at
03:41:28 and used for the independent check and all [site geometry](geometry/README.md).
The running GUI's 2.0-day age display fits the older cache. Its exact
in-memory record is unknown. The fresh record was [published locally](predictions/publication.txt)
at 04:00:08, after the pass. The two forecasts differed by at most
0.092 s at station pass events, 3.471 Hz down and 10.353 Hz up on the
[preflight grid](predictions/orbit-check.txt), far smaller than the
observed Virginia residual. The comparison does not measure absolute
orbit error.

## What the desktop actually decoded

The [station executable](station/binary.sha256) and the isolated
[desktop replays](desktop/README.md) had the same SHA-256. Only the
recording path was supplied through **Replay pass**. The [public
manifest](replay/session.txt) carries six Auto calendars, the native
80-look profile first. No measured residual, expected text, opening
or fitted time correction entered reception. Successful runs displayed
`ab3pi` at UTC address **878350546** and **Pass ended · message complete**.

| Full Virginia input | Ordinary GUI | Isolated 80-look maximum |
| --- | --- | ---: |
| [Original fixed USB](desktop/VA-raw-gui.png) | Complete | 10.0673 |
| [Original plus noise, RMS 0.20](desktop/VA-raw-n20-gui.png) | Complete | 9.0320 |
| [Tracked IF with measured gain curve](desktop/VA-0-gui.png) | No scored message | 5.7566 |
| [Tracked IF with flat passband](desktop/VA-flat-gui.png) | Complete | 10.0673 |

The last column is from separate native CPU checks against an 8.9462
cutoff. It is a detector statistic, not dB. Virginia's [local boundary](geometry/events.log)
at 03:59:52.964 left no room for the next 245.76 s word, which would
have ended at 04:00:09.728. Full successful native checks recorded
`pass_end=1` and `no_room=1` without five scored quiet receipts. The
[early replay](early/results/VA-raw.log) recovered the word but remained
pending. Neither end of file nor invented silence completed it.

## Signal strength and planning lessons

Seven web radios supplied [13 segments](web/packets.tsv), totaling
280,274,444 bytes. Five sessions bracketed DATA. Only Lynchburg,
Virginia completed a blind decode. In [known-pattern analysis](analysis/README.md),
Virginia's first 90 seconds gave −1,868 Hz on both tone parities.
Freezing that estimate yielded +5.13 dB in 20 Hz over the word and
+6.67 dB across 989 later windows. The [wrong-tone and pre-pass controls](analysis/protocol.md)
support attribution. A [paired noise check](if-snr/README.md) put the
successful degraded recording at +3.11 dB in 20 Hz. These are overlapping
measurements on a single transmission, with no calibrated sensitivity
threshold or probability of success.

![Downlink estimates with the early frequency fit frozen](analysis/snr.svg)

The [supplementary minute fits](analysis/snr-tracked.svg) show why a
fading trace needs interpretation. Fort Worth moved roughly 50 Hz.
Its pooled 20 Hz result changed from −1.12 dB frozen to +5.80 dB tracked.
[Disabling the scout](explain/README.md) and substituting either the
catalog prior or the fitted track still failed to recover DATA. New
Mexico lost 23.738 s between packet receipts during the word. A
[separate restart check](analysis/NM2-restart-fixed.tsv) measured
+7.23 dB in 20 Hz over 46 later tone indices. No join or whole-word
estimate bridges that gap. Muenster, Wellsburg and Naples did not pass
the alignment criteria. Indiana stopped before DATA.

The [area forecast](station/pre-1.png) reported 9.5 dB word margin,
7.0 dB weakest sample and a [28.4 dB-Hz limiting forecast](station/pre-13.png).
It used a broadcast area reference, not Virginia's receiver. Virginia
began below the 5° planning floor and peaked at 11.36°. Fort Worth
peaked above 51° and missed. Virginia's frozen 20 and 48 Hz estimates
imply [18.14 and 21.95 dB-Hz](analysis/summary.tsv) under flat-noise and
signal-containment assumptions. Their bandwidth dependence, drift,
local noise and unknown receiver gains preclude assigning the difference
to one path or reducing every satellite's budget by a fixed amount.
Use integrated word energy, preserve coverage and fade checks, and
account separately for acquisition and filter failures.

## What WideIF demonstrated

The raw recording demonstrates reception with about −1.87 kHz total
residual using the public ±3.5 kHz search and −1.7 kHz prior. For the
moving-dial trials, added offsets of −1,620, −650, 0, +4,350 and
+5,350 Hz put the approximate initial residuals at −3,488, −2,518,
−1,868, +2,482 and +3,482 Hz. **All five measured-curve trials missed.**
The [paired SNR](if-snr/README.md) changed by under 0.097 dB in the
frozen apertures. [Phase checks](coherence/README.md) retained coherent
correlation above 0.999996 in the five tested bands for three projections.
[Flat controls](coherence/flat.md) then recovered DATA on both excerpts
with the same moving dial and zero added shift.

This isolates a consequential dependence on the modeled response.
The proxy came from an HF sweep. The experiment neither measures the
actual IC-7100 VHF IF nor identifies the precise receiver decision that
lost the word. A general several-kilohertz tolerance claim remains
unproven. The [plan](plan.md) also called for an outside-window control.
The edge cases remained nominally inside the window at the fitted initial
offset. The displaced-UTC test is a separate negative control.

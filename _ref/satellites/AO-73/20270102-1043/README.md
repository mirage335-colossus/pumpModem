# AO-73 through a near-overhead pass · 2 January 2027

**The ordinary Data Pump GUI recovered `ab3pi` from the unmodified
Fort Worth web-radio samples and marked it complete at satellite set.**
The [station receipt](station/receipt/proof-1.png) and the
[receiver’s Info view](desktop/FW-raw-info.png) agree on the public
opening, 878362836. The 10 bits are `1111101100` (1004). This is
evidence of end-to-end reception, including the large changing frequency
error on this pass. It does not establish a reliable 3 dB reserve.

[![Normal GUI after Fort Worth replay](desktop/FW-raw-gui.png)](desktop/README.md)

## Chronology and independence

All dates here are 2 January 2027 UTC. Central Standard Time is six
hours earlier. The operator started the normal program and armed it.
The existing GUI was the only controller of the IC-7100.

1. At 10:44:12 the [CelesTrak elements](orbit/README.md) for NORAD
   39444 agreed across the individual and group sources. At 10:46:23
   the native updater installed the AO-73 prediction pair. The GUI
   [remained armed](station/updated.png). The files and subsequent
   readout are consistent with the current prediction. The running
   GUI did not expose an in-memory element hash. The previous cached
   orbit differed by at most 4.071 Hz up and 1.366 Hz down at the
   station in the preflight comparison.
2. The [clock checks](clock/README.md) found NTP active. Independent
   preflight and postflight exchanges placed the host roughly 7–19 ms
   behind the servers, subject to network delay asymmetry. No clock
   step was made. Packet receipt time is a separate uncertainty.
3. [CI-V PTT and playback](station/README.md) were observed. The actual
   word ran 10:51:28.128–10:56:14.848, one 2.048 s opening later than
   the preview. The predicted Cedar Park peak was 80.95° at
   10:53:56.856. A simplex transmitter could not supply its own
   downlink evidence.
4. The [offline desktop tests](desktop/README.md) used the exact
   transmitting binary and all five public Auto calendars. The
   [saved-pass conversion](fixture/README.md) used packet timing,
   nominal RF, predicted Doppler and the ordinary untrimmed AO-73
   acquisition plan. It supplied neither the known text, its opening,
   nor a fitted tone track. The [final explanation](desktop/FW-raw-reason.png)
   says no full additional interval remained. The recorded tail covers
   the local qualified end. File exhaustion alone cannot prove completion.

## Downlink measurements

[![Downlink SNR, carrier residual and station elevation](strength/fine/downlink.svg)](strength/README.md)

The [per-visit measurements](strength/fine/visits.csv) and
[10.24 s bins](strength/fine/bins.csv) use a known waveform for
measurement only. The fit on one set of alternating visits predicts
where to measure the other. The initial 7.68 s fit could not follow
all the variation. Its Fort Worth estimate was +1.44 dB in 20 Hz. The
secondary 2.56 s fit gave **+4.28 dB in 20 Hz** and **+1.76 dB in
48 Hz** over all 224 visits. The latter corresponds to roughly
**−15.4 dB in 2.5 kHz** if local noise is flat. These are bandwidth-
and method-dependent ratios in the web audio, with neither absolute
RF calibration nor a separate uplink measurement.

Fort Worth's first and last eight-visit bins placed the signal about
**+1.89 to +3.17 kHz** above orbital prediction. Web receiver error,
transmitter timing and tuning, propagation and translator error all
contribute. It would be incorrect to give the decoder that path or to
identify all of it as oscillator error aboard the satellite.

Near maximum Cedar Park elevation, the Fort Worth and Loveland 48 Hz
ratios fell to −6.63 and −4.69 dB in the matching bin. A simultaneous
dip is consistent with a common uplink or relay change. A single
pass cannot separate antenna pattern, trees, polarization and relay
loading. [Spacecraft housekeeping](telemetry/README.md) indicates
eclipse and no safe mode. The shared PA was also active before this
word. Its telemetry cannot be assigned to this station.

## Recordings and provenance

| Web receiver | What the archived recording supports |
|---|---|
| [Fort Worth and Dallas](web/texas/README.md) | Uncompressed Fort Worth samples and Dallas ADPCM. Both continuous through playback and site-specific set. |
| [Loveland, Phoenix, Fullerton and Alamogordo](web/west/capture-notes.md) | Three continuous streams. New Mexico had particularly strong partial signals but dropped sessions. About 52 s were unbracketed. Preserve the gaps. |
| [Blumenort and Milwaukee](web/central/receiver.log) | Both streams run through the word. The predicted horizons cut off approximately 83 and 8 s of the final transmission. See the [timing table](web/central/timing.tsv). |
| [Wellsburg](web/east/README.md) | Continuous recording, geometric set about 28 s before the end. Other eastern receivers were occupied or unavailable. |

The nine sites used 145.947 MHz USB and 48 ksample/s. Recorder coverage
does not imply visibility or successful communication. The original
packet sequences, timing maps, telemetry and station screenshots are kept
to support independent blind replay and analysis of the observed failures.
Only the large PCM files are split. The [restore instructions](fixture/README.md)
rebuild the GUI inputs from original audio. Working projections and temporary
desktops are disposable after verification. Keep the measured data, controls,
source, hashes and conclusions together.

## Frequency tolerance and usable margin

The GUI **did** acquire and finish the full, naturally drifting Fort Worth
signal on the original audio. Its nominal orbit and moving digital IF
search were unchanged. The actual web tuner remained fixed. Replaying
the same observation through a moving dial and a flat modeled response
also succeeded. Substituting a prior IC-7100 HF filter measurement
caused a miss. With that response and −2 kHz of added displacement,
the GUI again recovered the word. This displacement partly cancels
the observed positive offset. It does not extend the demonstrated
range by another 2 kHz. The [additional one-calendar tests](trials/README.md)
missed at +2 and +5 kHz. A configured search span is not a guaranteed
range of recoverable offsets. The HF sweep is a proxy, not a measurement
of the IC-7100 VHF IF on this pass.

The ordinary desktop missed on both noisy copies, with paired 20 Hz
penalties **0.112 and 0.269 dB**. Reducing amplitude alone to one eighth
left the [native score](trials/results/FW-raw-gain.log) unchanged. A
60 s error in the public UTC calendar produced no DATA. These checks
separate added noise from scale and validate the importance of time.
One recording and one noise realization cannot locate a threshold. The
native scores were nonmonotonic, so a failure at 0.112 dB is not an upper
confidence bound. **No positive extra noise margin was demonstrated.**

The GUI planned 6.7 dB against a 3 dB requirement at its broadcast
reference. The web receivers have other antenna gains, interference,
filters, AGC and timing. Neither the link forecast nor an in-band SNR
should be read as the measured additional decoder tolerance. This pass
does not establish the requested headroom at Fort Worth or identify a
specific extra uplink or downlink loss to add to all future plans.
Retain both the passing and failing cases for receiver work. In
particular, the [flat/filtered comparison](trials/README.md) changed the
decision with little change in mean tone SNR. Average energy is important
but acquisition and interference rejection can still decide a marginal word.

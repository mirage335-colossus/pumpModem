# From RS-44 FT4 contacts to a two-station Matrix forecast

**Later implementation.** See [one-way link margin](one-way-link-margin.md)
for the expanded two-radio search, current duration examples and the
conditional preflight targets above 20%. Earlier comparisons below retain
their original assumptions.

**22 December 2026 · Cedar Park field evidence and offline tests.** The
[local record](rs44-morning-pass.md) and [Highland recording](rs44-remote-check.md)
establish a working FT4 uplink during one pass. They support changes to
receive tuning, reply timing and the range of conditions worth testing.
They do not independently identify the spacecraft's gain, a universal
uplink power, a successful FT8 uplink or over-the-air Matrix delivery.

## Shared visibility for half-pass DATA

**Theoretical comparison, 25 December 2026 UTC.** How much of a typical
single-site pass can both ends see? The [native calculation](calculations/pass-overlap.cpp)
uses the [fixed Auto targets](../../../docs/matrix-satellite.md#pass-duration-and-matching)
and the application's propagator. It counts each of 2,070 rises once,
including complete passes straddling a seven-day search boundary. For
each rise it places twelve potential receivers 30° apart in bearing on
each of three circles around the transmitting site. The circles use a
6,371 km sphere for site placement and the orbit model uses geodetic
coordinates for both stations. Each site must see at least 5° elevation.
The two AO-7 modes count once. These are geometric comparisons even for
relays with operating restrictions.

Each distance has 24,840 site-pass pairs. Percentages are conditional
on **any** common visibility and count a pair once. T is the relay's
fixed target, roughly half the median duration. The first three timing
columns allow the sender to place the interval anywhere in the shared
window. The last centers T on the transmitter's own rise-to-set midpoint.

| Separation | Any overlap | 0.5 T fits | T fits | 1.5 T fits | Centered T fits |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 500 km | 23,224 | 97.1% | 87.8% | 70.5% | 83.4% |
| 1,500 km | 20,242 | 94.9% | 80.9% | 47.0% | 52.2% |
| 3,000 km | 15,175 | 80.6% | 47.7% | 11.1% | 15.2% |

The [per-orbit counts](calculations/pass-overlap.csv) show why one
range assumption cannot serve every relay. At 3,000 km, T fits 2,065
of 3,203 overlapping RS-44 pairs but just 51 of 1,324 JO-97 pairs.
Use the intended destination to schedule. Shorter public choices can
serve some marginal windows. Longer transmissions improve fade diversity
but leave fewer opportunities for complete reception.

These figures put an upper bound on time available in this sample.
They omit waveform quantization, RF margin, release and launch guards,
illumination, relay health, terrain, interference and the need for
actual physical quiet after reception. They cannot be interpreted as
population coverage or delivery rates. A receiver starting halfway
through a message may miss whole words.

To reproduce the December snapshot with the Linux Ninja dev build,
build `test_satellite_transfer` and run the following in `build/dev`.
New orbital elements can change the sample without changing the shared
waveform choices.

```sh
libs=$(grep -A6 '^build test_satellite_transfer:' build.ninja | sed -n 's/^  LINK_LIBRARIES = //p')
g++ -std=c++20 -O2 -I../../include -I../../src/gui/matrix \
    ../../_ref/satellite/Astra-6.3/calculations/pass-overlap.cpp \
    CMakeFiles/datapump_audio_native.dir/src/*.o $libs -pthread -o pass-overlap
./pass-overlap
```

## Separate the two radio paths

Geometric free-space loss on each leg depends on its frequency and
slant range. Power and receiver sensitivity determine what survives
those losses. The application reports an equivalent loss for the modem
as well as the physical terms. Keep their reference planes separate.

1. Start from measured station power where available. Add net antenna
   gain toward the relay and the mean-to-peak ratio of the active signal.
   Subtract the uplink propagation and allowance terms. Add spacecraft
   receive gain. The result is signal power at the spacecraft receiver.
   Its system temperature sets the uplink noise density.
2. Apply the relay's small-signal gain to obtain requested output EIRP.
   Forwarded passband noise, competing traffic, electrical availability
   and common compression can reduce the actual carrier. A shared
   nameplate power does not determine the small-signal gain.
3. Subtract the downlink loss to the destination. Add its net antenna
   gain. Compute downlink noise density with the receiving site's elevation,
   RF band and assumed noise environment. This station can be far from
   the transmitter and have very different equipment.

For independent additive noises in a transparent relay, combine the
two **linear** carrier-to-noise-density ratios as
`1/R = 1/R_up + 1/R_down`. Equal ratios cost 3.01 dB and the combined
ratio cannot exceed the weaker leg. A quieter receiver cannot rescue
an uplink already below its own limit. This model follows the
[ITU satellite communications handbook](https://www.itu.int/dms_pub/itu-r/opb/hdb/R-HDB-42-2002-PDF-E.pdf#page=104)
and the [two-leg noise calculation](thermal-model.md). The
[implementation](../../../include/datapump/satellite/noise.hpp)
also estimates shared limiting. Intermodulation, oscillator pulling,
antenna nulls and interference can violate the independent-noise
approximation. No extra gain is credited just for an idle passband.

For the 14:00 UTC FT4 transmission using a **20 W setting**, the
[fixed reconstruction](calculations/rs44-morning.cpp) estimated 66.5 dB-Hz
on the uplink and +3.7 dB combined in 2500 Hz. The independent audio
gave −14 dB, approximately 20 dB-Hz under the
[FT convention](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf). The
**17.7 dB discrepancy** is a useful adverse test case. Multiple combinations
of receiver bandwidth, tuning near a filter edge, antenna gain, loading,
station calibration and relay state could produce it. The +22 and +07
messages were reports from two other stations on earlier transmissions.
Even the independently heard text `R-11` describes a different direction.
Do not average those numbers, increase every relay's gain, subtract
17.7 dB from all links or raise the nominal drive target on this basis.

For a repeatable adverse comparison, the [link test](../../../tests/test_satellite_link.cpp)
uses the reported 2230.4 and 1457.2 km ranges and 24.29° and 51.54°
elevations, with 1250 km as an approximate altitude for the noise model.
The station setting is 20 W. Compare **Peer RX gain** of 0 and −18 dBi
at a shared reference of 35 dB-Hz and 13 dB reserve. The latter absorbs
the entire discrepancy into an equivalent receive penalty for this test.
It is not a measurement of the New York antenna. It should bring the
estimated level near −14 dB in 2500 Hz and prevent the same profile
from qualifying for transmission. The spacecraft input, emitted carrier
and transmitter setting must remain constant. The experiment deliberately
does not distinguish attenuation from other additive or multiplicative
effects. Different waveform bandwidths can experience different losses.

## Correct the receive frequency before increasing power

The [nominal RS-44 plan](https://www.amsat.org/two-way-satellites/rs-44/)
is inverting. The comparison of both sites gave approximately −2642 Hz
on the Cedar Park scale. Two keyed lines were near −2600 Hz relative to
the published CW frequency. For Matrix **Track Matrix**, use the rounded
value as an overridable initial RX estimate. With positive receding
range rate and `q = 1 − v/c`, the receiving center for this relay is
`(downlink − uplink_offset + RX_trim) × q`. The transmitting center is
`(uplink + uplink_offset) / q` using the transmitting site's range rate.
The nominal uplink still identifies the Matrix channel. Neither station
should silently move that identifier when it adjusts its local receiver.

Simulation uses an independent rounded reference case and a −2642 Hz
case in variable health scenarios, with the existing changing path and
health terms. Entering zero leaves a roughly 2.6 kHz miss in the reference
case. The difference of 42 Hz between the two estimates is a stress
example, without a measured distribution. These values are specific to
the evidence for RS-44. Other relays do not inherit them.

**Listen only** examines traffic in a separate slice. For each row of
[the Cedar Park log](measurements/rs44-20261222-am/cedar-ft4.csv), form
`first_audio = 435610300 + jt9_hz − candidate_USB_dial`. Count the row
when `first_audio >= 400` and `first_audio + 85 <= 2600`, all in Hz.
This engineering interval includes the four FT4 tone centers plus a small
rounding allowance. It does not model the skirts of every SSB filter.

| Doppler-free USB dial | First tone range | Logged rows in the interval |
|---|---:|---:|
| 435.610850 MHz | −235 to 974 Hz | 17 of 33 |
| 435.610500 MHz | 115 to 1324 Hz | 32 of 33 |

The second choice also keeps the earlier 435.613 MHz activity inside
the interval. The two reports to AB3PI fall near 513 and 751 Hz. One
low-frequency row is still outside. These are repeated transmissions
selected by the original decoder. Counts measure placement only. They
cannot estimate the fraction of all transmissions that would decode.

The [Matrix detector test](../../../tests/test_satellite_detector.cpp)
uses three existing 7.5-second, 12 kHz WAVs, four seconds of flush and
the native intensive search. At 13:59:07.5 it expects both addressed
reports and a CQ. The 14:00 Highland recording contains AB3PI's reply
and 14:05:22.5 contains four simultaneous signals. All eight texts were
recovered once each. The files already include Doppler correction. This
does not test fresh over-the-air acquisition or the IC-7100's filter
response at a different dial.

In Legacy Satellite select a recent **Tune / reply** item in **FT TX slot
(UTC)** to reuse the received audio position and choose the opposite
period. The [selector](../../../src/gui/legacy/ft_reply.hpp) excludes
historical, interrupted and stale observations, and expires entries after
two periods. This saves operator time without trusting decoded text as an
instruction, drafting a reply or keying the radio. Check the intended
recipient and split. The other station can change periods or retune.

## Learning a beacon without changing its catalog frequency

A receiver following a −2600 Hz offset could previously find the right
signal and still fail the original ±500 Hz centering or ±1000 Hz fitting
gate. For NORAD 44909 at 435605000 Hz only, allow two disjoint windows
with those same half-widths, centered on 0 and −2600 Hz. Retain the
gap between them. Bind saved and live measurements to the same receiver
and reference. A measured center replaces the initial cue. Keep the
original absolute received frequency for fitting. A disputed center
loses preference and an input or catalog identity change retires stale
evidence.

The [tracker tests](../../../tests/test_satellite_beacon_track.cpp)
cover stationary RF, competition, wrong identities, offsets in the gap
and saved arcs. The [recovery test](../../../tests/test_satellite_recovery.cpp)
adds a constant offset to synthetic passes with an imposed trajectory
error. The fitting code must freeze the training bias through validation
and preserve the future trajectory. This demonstrates a synthetic
recovery path. The two short keyed lines from the morning pass do not
constitute independent orbital holdouts. FT callers have their own
uplink errors and remain separate from the direct CW fit.

## Message duration, drive and remote reception

The [transfer planner](../../../src/gui/matrix/satellite_transfer.cpp)
uses a fixed RF setting across the complete LEO transmission. It checks
the UTC opening, acquisition, all words, closing silence and possible
launch delay. It samples 32 intervals and refines a bracketed closest
approach by bisection. Changes in drive, courtesy, duration or alignment
can require another iteration. Drive only decreases during refinement.
The conservative remaining-pass setting stays available as a fallback
and for a radio without a known message duration. The old
[power targets, limits and caveats](automatic-demand.md) still apply.
Changing the destination's gain affects the downlink. It cannot relax
uplink limits or reshape equal-station coverage rings.

Reproduce the comparison in [the transfer checks](../../../tests/test_satellite_transfer.cpp)
with the [frozen elements](../../../tests/satellite_fixture_elements.cpp),
RS-44, station (30.5129, −97.8187), receiver (27.5129, −97.8187),
zero heights, typical noise, 13 dB reserve, full drive, Auto, zero
passband offset, six words and two closing slots. Seek an immediate
conditional opening 300 s before the common peak at Unix 1797778984.552,
with 15 s launch allowance. For the older comparison hold the nominal
radio setting at the remaining-pass minimum before choosing a waveform.
These are modeled RF settings and unrounded physical C/N₀ estimates.

| Local TX / peer RX gain | Drive before → after | C/N₀ before → after, dB-Hz | Train before → after |
|---|---|---|---|
| 3 / 0 dBi | 29 → 50 W | 37.27 → 39.64 | 40.96 → 20.48 s |
| 6 / 0 dBi | 14.5 → 50 W | 37.26 → 42.64 | 40.96 → 12.29 s |
| 6 / 0 dBi, at the peak | 14.5 → 14.5 W | 48.55 → 48.55 | 8.19 → 8.19 s |

The 5.38 dB change in the second row is signal density improvement.
A faster waveform spends some of it. It is not a measured extra margin
or a recommendation to radiate 50 W. In particular, a station already
at its radio ceiling has no corresponding drive gain.

A separate fixture uses 0 dBi at both ends, the same transmitter,
a point at (41.7, −74), 48 words and a 15 s launch allowance. Searching
only around the maximum common elevation failed. Testing other starts
found a 256 s train beginning near Unix 1797778908, early enough to
finish before that maximum. This is one-way modeled feasibility.
The bounded search tries up to eight extra aligned starts and may
miss better solutions, especially across abrupt outages.

## Avoid different waveforms at opposite ends

Two local Auto plans can differ even with the same key and clocks.
The sender knows the complete message length and chooses a fixed
profile. The listener may have a different antenna, reverse path and
instantaneous estimate. A common LEO **Shared C/N₀** reference selects
an existing UTC waveform and search configuration deterministically.
Both stations must agree on that level, reserve, relay, offset, version,
key, epoch, FEC channel and closing rule. Each still needs correct
capture and clock settings. Auto is unchanged when this option is off.

The [link code](../../../src/gui/matrix/satellite_link.cpp) uses a
canonical reference pair only for waveform selection. It retains the
physical station power, actual two-leg C/N₀, thermal noise and demand.
The [controller](../../../src/gui/matrix/controller.cpp) can receive
that profile despite an inadequate reverse link. Scheduling requires
the forward path to sustain the declared level over the full train.
A reference above the physical estimate cannot create sensitivity.
An excessively low reference can select a waveform too slow to fit.
The setting is local and introduces no handshake or change to Matrix
FSK framing. Consult the [operating procedure](../../../docs/matrix-satellite.md#matching-two-matrix-stations).

The [native transfer fixture](../../../tests/test_satellite_transfer.cpp)
uses the agreed 40 dB-Hz profile with a 500 Hz uplink offset and a
reverse link too weak to schedule. The receive side knows the agreed
profile and UTC, without borrowing the sender's RF level. It recovers
two independently generated ten-bit words, 173 and 841, and reports
completion after scored quiet. This isolates profile agreement on clean
IQ. The [mock-radio checks](../../../tests/test_satellite_live.cpp)
exercise the actual GUI controller with 4 W and 2 mW station declarations.
Switching both from 36 to 48 dB-Hz changes their waveforms consistently
and leaves each station's output declaration intact.

During a receding pass, an automatic power step can change the local
radio declaration while the agreed receive waveform stays fixed. Restarting
the decoder on every step would break a long reception. A separate fixture
moves from 35 to 200 seconds after the test orbit passes over the station,
with 6 dBi local gain, Auto and a 40 dB-Hz agreement. It observed a higher
requested and verified radio setting, one uninterrupted capture, and no
playback or keying. A change of satellite, waveform, pilot requirement or
actual capture device can still require reacquisition. The test checks
software state and mock CI-V readback, without measuring analog transients.

The decisive field test remains two independently configured Matrix
stations receiving a complete transmission and its physical closure.
Record measured RF at the feed point, antenna and filter response,
station-specific frequency residuals, UTC and the entire receiver log,
including failed opportunities. Compare like-for-like at fixed geometry
and loading where feasible. Neither this planning model nor a decoded
FT4 contact alone establishes the probability of Matrix delivery.

## Local validation record

On 22 December, against the working changes based on `546b96ac`,
the native development build passed the contract group (28/28) and
Legacy group (46/46). The first Matrix run passed 36/42. It spanned
edits to shared structures. The panel, its maps and application tests,
live radio fixture and Matrix duplex test crashed or aborted. Transfer
reported a missing scheduled train. A rebuild also caught a type error
in the new optional FEC channel handling, subsequently fixed. After
rebuilding the affected targets together, all six failures passed in a
46/46 targeted rerun. The results are consistent with mixed build
objects in the earlier run, without isolating every original cause.

After the Auto receiver-continuity change and the adverse-level test,
the final selection passed **35/35**, including the full Matrix GUI
test. This selection was narrower than a second run of the whole Matrix
group. Reproduce it after building the named Matrix and Legacy test
groups plus the layout and native offline targets.

```sh
ctest --test-dir build/dev -j 4 --output-on-failure \
  -R '^(satellite_.*|gui_matrix_duplex|gui_matrix|gui_legacy_stations|gui_legacy_satellite|native_offline|gui_layout)$'
```

The sandbox prevented creation of inherited IP descriptors in the
ordinary offline test. Running the same isolated policy test outside
that restriction verified closure for both IPv4 and IPv6 and denial
of new network sockets. These tests used local fixtures, with no
radio transmission or external reporting service in Data Pump.

# Matrix FSK channel choices for linear transponders

Reviewed 23 December 2026. These are reproducible **shared starting
frequencies** for attended operation. I found no LEO reservation for
Matrix or generally available automatic traffic in the sources below.
Even on QO-100 the digital segment is shared. No occupancy survey here
establishes the least used frequency or the probability of a collision.
Check the [operating requirements](operating-requirements.md) and current
spacecraft instructions before considering a transmission.

## Nominal pairs

**28 December 2026 update.** The operator requested the three changes
below. They supersede the corresponding 23 December defaults. All other
linear pairs are unchanged. These choices are shared starting frequencies,
without any claim to a reservation or a measured collision rate.

| Mode | Uplink Δ Hz | Up MHz | Down MHz | Clearance kHz | Remaining considerations |
|---|---:|---:|---:|---:|---|
| RS-44 V/u | +4000 | 145.969 | 435.636 | 24.8 | SSB can be present. The uplink still overlaps FO-29. |
| AO-73 U/v | +2000 | 435.142 | 145.958 | 6.8 | Above the lower FT window, within AO-7 B's output band. Check cold operation. |
| AO-7 B | −15000 | 432.135 | 145.965 | 8.8 | Above the historical busy region, within AO-73's output band. Listen for SSB. |

For the same ±1.2 kHz envelope defined below, AO-73's new **lower**
uplink clearance is 10.8 kHz, up from 2.8 kHz. Its nearer edge is
now the upper one. A 15 kHz cold shift can still move the input beyond
reach without trim. See the [frequency stability review](satellite-frequency-stability.md#ao-73).
RS-44's nominal pair still sums to 581.605 MHz. With the observed
−2.6 kHz correction the expected return is now 435.6334 MHz before
ground Doppler. Replay the older recordings at their original frequencies.
The [operator guide](../../../docs/matrix-satellite.md#choosing-a-matrix-frequency)
gives the signs for the tuning bar and earlier versions.

## 23 December 2026 baseline

All RF values are in the spacecraft frame before trim, Doppler and
conversion. Δ is from the catalog **uplink** center. Clearance is the
smaller distance from the edge of a ±1.2 kHz envelope to a nominal
passband edge, or to the chosen digital segment edge for QO-100. It
allows a little extra around a roughly 2.2 kHz signal. It says nothing
about other users inside that passband.

| Mode | Δ Hz | Up MHz | Down MHz | Clearance kHz | Main compromise |
|---|---:|---:|---:|---:|---|
| RS-44 V/u | +16000 | 145.981 | 435.624 | 12.8 | Above the lower FT cluster and below center. Avoids the AO-7 A input. CW remains possible. |
| JO-97 U/v | −6000 | 435.104 | 145.871 | 2.8 | Upper part of a narrow relay. Leaves the lower FT window and center clear but can meet SSB. |
| QO-100 NB | −150000 | 2400.100 | 10489.600 | 18.8 | Within the 2700 Hz digital segment, away from the narrow digital segment, image calling near .625 and reserved beacons. |
| AO-7 A | −13000 | 145.887 | 29.437 | 35.8 | Below center and above the low edge, with the input below FO-29. No stable FT convention established. |
| AO-7 B | +12000 | 432.162 | 145.938 | 11.8 | Just below historically busy 145.940–.960. Can encounter CW. Avoids AO-73's nominal downlink. |
| AO-73 U/v | −6000 | 435.134 | 145.966 | 2.8 | Away from lower FT search and center. A cold relay can move the input out of reach without trim. |
| FO-29 V/u | −22000 | 145.928 | 435.872 | 26.8 | **Reference for simulation and tuning only. Published SSB/CW restriction excludes digital operation.** |
| TO-108 U/v | −5000 | 435.275 | 145.930 | 3.8 | Above the historical FT window. The downlink overlaps the wider AO-7 B passband. Verify uninterrupted service. |

The [implementation](../../../src/gui/matrix/satellite_link.cpp) is
keyed by spacecraft and distinguishes AO-7's two modes. The three
receive-only entries have no Matrix channel. The
[panel](../../../src/gui/matrix/satellite_panel.cpp) applies the same
offset to tracking, coverage, pass comparisons, simulation and scheduling.
An explicit number, including zero, replaces the offset. Both ends
must agree. With an earlier binary, either enter the table value there
or set both ends to the same numeric offset. Older LEO Auto used zero.
QO-100 retains its digital pair.

## What the reports support

- [AMSAT's linear transponder table](https://www.amsat.org/live-linear-satellites/)
  gives the passbands and sense of translation. [AMSAT-UK's operating
  guide](https://amsat-uk.org/beginners/how-to-work-ssb-satellites/)
  describes CW toward the lower downlink and SSB elsewhere. An
  [AMSAT-BB operator discussion](https://mail.amsat.org/archives/pipermail/amsat-bb/2020-May/077328.html)
  reports pileups at the center. These are broad tendencies. Moving
  upward to avoid FT can move into a voice contact. I found no dependable
  separate Olivia, PSK31 or wide automatic-data channels on these LEO
  relays. Neither a quiet local waterfall nor a missing public spot
  excludes a weak or highly directional user.
- An [operator's FT4 dial list](https://klop.solutions/ft4-via-satellite-using-mac-software/)
  includes RS-44 at 435.612, JO-97 at 145.857 and TO-108 at 145.917 MHz.
  A [later field account](https://ericaslab.dev/post/ft4_on_sats/)
  places RS-44 activity toward the bottom and reports more dispersed
  JO-97 calls. Compare the [Cedar Park RS-44](rs44-live-reception.md)
  and [JO-97](jo97-live-reception.md) recordings and the
  [limitations of spot counts](automatic-traffic-reports.md). A USB
  dial is below the transmitted tones. FT8 search on these dials
  does not imply a second established activity center.
- For [AO-73](https://funcube.org.uk/overview/), an
  [FT4 demonstration](https://amsat-uk.org/2021/08/15/guide-to-using-ft4-on-satellites/)
  establishes feasibility. The 145.952 MHz search dial is an analogy
  to other low-edge windows, as detailed in the
  [preset study](legacy-satellite-presets.md). A
  [cold uplink shift](https://amsat-uk.org/2023/12/13/ao-73-back-in-transponder-mode/)
  of over 2.8 kHz can cut into the assumed envelope at the default
  uplink. A shift of 15 kHz would require a correspondingly higher
  input for the same downlink. Check the actual relay and use measured
  TX trim. Moving the common channel to the top of the nominal input
  instead would put the warm downlink in the lower FT search region.
- [AO-7 frequencies](https://www.amsat.org/two-way-satellites/ao-7/)
  and a [2009 operating account](https://www.eham.net/article/22859)
  support distinguishing its modes. The latter's busy region is
  historical evidence only. On either mode watch for chirp and use
  low drive. For [TO-108](operational-ssb-satellites.md#intermittent-or-unconfirmed-linear-payloads),
  frequency placement cannot solve intermittent service. For
  [FO-29](https://www.amsat.org/ans-081-amsat-news-service-bulletins/),
  the SSB/CW limitation takes precedence over historical FT reports.
  The software starts that relay deselected and displays a warning.
- [AMSAT-DL's QO-100 plan](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/)
  assigns 10489.580–.650 MHz to digital emissions up to 2700 Hz.
  The adjacent .540–.580 MHz digital segment permits only 500 Hz.
  A [community discussion](https://forum.amsat-dl.org/index.php?postID=26084&thread%2F4742-band-plan-claficiations-and-standard-frequencies%2F=)
  describes KG-STV and SSTV at .625. Keep the [attended GEO workflow](qo100-matrix.md),
  monitor the return simultaneously and stay below beacon strength.

## Checks and unresolved risks

For a displacement x, the nominal uplink is U + x. An inverting relay
returns D − x, while a non-inverting one returns D + x. At RS-44 the
nominal pair sums to 581.605 MHz. The [observed translation
offset](rs44-morning-pass.md) of about −2.6 kHz puts the expected
downlink near 435.6214 MHz before ground Doppler. This correction
does not change the agreed Matrix carrier. The 145.981 MHz input
can also reach FO-29. Its entire nominal input covers the RS-44
uplink, so changing channels cannot remove that risk. Existing
overlap courtesy still checks disabled modes.

The FT overlap advisory covers the bottom 5 kHz on JO-97, AO-73 and
TO-108, allowing 2 kHz to the dial and 3 kHz above it. On RS-44 the
lower 8 kHz allows another 3 kHz for translation uncertainty. These
are engineering guards. With a profile, the estimate spans every DATA
position, tone skirt and configured hops. The comparison covers both
the nominal mapping and any TX trim, including partial compensation.
Without a fit the preview uses ±1.2 kHz. The estimate excludes optional
Helper and cover emissions, actual transmitter skirts and unmodeled drift.
Check the complete transmitted spectrum. A nominally safe pair can
still fail the bandwidth or access requirements.

The [link checks](../../../tests/test_satellite_link.cpp) exercise
both Doppler signs, inverting and non-inverting dials, wide DATA, edge
clearances and partial overlap. The [live fixture](../../../tests/test_satellite_live.cpp)
uses a simulated radio. There is no field validation of these new
channel choices. A better allocation would need comparable passband
measurements across passes, locations and antenna patterns, including
undecoded traffic. A new published reservation would take priority.
Unilateral retuning based on local energy would separate the two ends
of a one-way link. Coordinate another offset explicitly if needed.

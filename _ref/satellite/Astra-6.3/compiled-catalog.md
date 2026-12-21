# Compiled linear satellite catalog

The native [catalog](../../../src/satellite/catalog.cpp) provides eight linear frequency plans for seven relay candidates, plus three receive-only targets. Six spacecraft had evidence of working service in the [17 December survey](operational-ssb-satellites.md). The seventh, TO-108, has a published intermittent relay and uncertain recent service. It is included for discovery with that caveat. AO-7 A and B are different modes of the same spacecraft and cannot be assumed active simultaneously.

| Mode | Catalog number | Uplink center MHz | Downlink center MHz | Width kHz | Inverting |
|---|---:|---:|---:|---:|---|
| RS-44 V/u | 44909 | 145.965 | 435.640 | 60 | Yes |
| JO-97 U/v | 43803 | 435.110 | 145.865 | 20 | Yes |
| QO-100 NB | 43700 | 2400.250 | 10489.750 | 500 | No |
| AO-7 A | 7530 | 145.900 | 29.450 | 100 | No |
| AO-7 B | 7530 | 432.150 | 145.950 | 50 | Yes |
| AO-73 U/v | 39444 | 435.140 | 145.960 | 20 | Yes |
| FO-29 V/u | 24278 | 145.950 | 435.850 | 100 | Yes |
| TO-108 U/v | 44881 | 435.280 | 145.925 | 20 | Yes |

TO-108 has two diagnostic targets. [AMSAT](https://www.amsat.org/live-linear-satellites/)
lists 145.910 MHz CW and 145.890 MHz telemetry, with carrier-only
operation reported. The [station log](ic7100-field-log.md#later-beacon-surveys-with-the-revised-usb-d-profile)
illustrates why the current receiver tests each track separately.
Neither is an absolute orbit reference in this implementation.

### Separate receive-only targets

**LASARsat** (62391) adds an eighth orbit for a direct CW reference at
436.925 MHz. The [reception study](lasarsat-live-reception.md) describes the
identification and its limits. This target contributes no additional linear
transponder, uplink, link budget or shared Matrix path. The default map shows
the linear plans only. **All satellites** includes this reference.

**SO-50** (27607) and **ISS** (25544) add 436.795 MHz and 437.800 MHz FM
activity checks respectively. Neither has a documented current linear SSB
service. See the [operator reports and reception caveats](fm-receive-targets.md).
They are deliberately excluded from the relay count and the orbit fitter.
A narrow SSB receiver can indicate power from a moving FM signal, but its
changing modulation is a poor single-frequency reference. The three extra
entries bring the total to ten distinct orbits. They appear below the
linear plans in the list even when the map is set to linear SSB only.

### Applying the linear plans

The centers and widths describe the spacecraft-frame passband envelope. For an uplink offset `x` from center, the downlink offset is `-x` for an inverting mode and `+x` otherwise. The complete occupied bandwidth, uncertainty and Doppler correction must fit within the relevant filters and allocation. These are not radio dial settings.

**QO-100 requires special care.** The nominal center is in the PSK beacon segment. The [AMSAT-DL band plan](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/) specifies separate segments, guard bands, maximum bandwidth and mandatory full-duplex monitoring. One candidate for a narrow digital signal is around 2400.100 MHz uplink and 10489.600 MHz downlink, subject to the occupied bandwidth, current plan and station authorization. The station needs suitable microwave conversion and receive equipment. Do not infer that the whole 500 kHz envelope is available to a digital waveform.

**Other operating limits.** JO-97's telemetry was reported unavailable and its beacon field is zero. A beacon on AO-73 does not prove its transponder is active. AO-7 depends on sunlight and mode. FO-29's original Japanese license permits SSB and CW only according to the [AMSAT licensing notice](https://www.amsat.org/ans-081-amsat-news-service-bulletins/). A technically possible digital waveform does not establish permission. TO-108's reported two-second-on, five-second-off operation and identity remain uncertain. The operator must review current local permissions and payload restrictions. Consult the [AMSAT linear list](https://www.amsat.org/live-linear-satellites/) and individual references in the survey for current changes.

## Offline element snapshot

The [current compiled fallback](../../../src/satellite/elements.cpp) uses seven relay orbits and three direct listening targets from the [AMSAT bare elements](https://www.amsat.org/tle/current/nasabare.txt) retrieved on 21 December 2026 at 03:05:53 UTC (server Last-Modified 00:18:03 UTC). All have epochs on 20 December, day 354. SHA-256 of the entire downloaded source was `d57645b4e21bd5c5a9cc135b8c4a8a542be27e977a9f7bd49045ad96eca53e1f`. The [CelesTrak amateur group](https://celestrak.org/NORAD/elements/gp.php?GROUP=amateur&FORMAT=tle) at 03:06:08 UTC (SHA-256 `c7a4a85cbfeb409b2eeca841fbb83f0a8ca36d46206338433d8287b88a67afcf`) gave matching epochs. There were minor differences in reported digits, including JO-97 eccentricity 0.0004219 versus AMSAT 0.0004220. Retain each complete AMSAT pair with original checksum. These feeds are related orbital products and agreement cannot serve as independent truth. The comparison was performed during development. The running program uses compiled data and local operator files only.

The [previous day-353 relay snapshot](../../../tests/satellite_fixture_elements.cpp) remains confined to fixed-date regression cases so a routine refresh cannot silently change their geometry. The three new receive-only fixtures use day-354 pairs. The production catalog test separately exercises the current fallback. [JO-97 field evidence](jo97-live-reception.md) uses the refreshed set.

### Earlier snapshot

The preceding two-line sets were selected from the [AMSAT bare elements](https://www.amsat.org/tle/current/nasabare.txt) on 20 December 2026 around 11:07 UTC. The seven epochs are day 353 of 2026, 19 December UTC. The [AMSAT elements page](https://www.amsat.org/keplerian-elements-resources/) explains the distribution and links the current and historical bulletins. The current URL changes over time. Each included line is 69 characters with its original checksum. The snapshot includes one orbit per catalog number, including both AO-7 modes. No automatic download is needed or performed.

These elements are a dated fallback. They are mean elements for SGP4, not a timeless orbit or a guarantee of accurate Doppler. A new user-supplied element set may improve tracking. Drag, maneuvers, age, station coordinates, oscillator errors and payload offsets affect different parts of the prediction. An apparent signal alone cannot establish a unique orbit. See [passive orbit estimation](passive-orbit-estimation.md) and [single-radio recovery](single-radio-recovery.md) for limits and validation methods.

AMSAT's website identifies its material as copyrighted and states that the bare sets derive from its bulletin. The orbital values and identifiers are factual records. This is attribution and provenance, not a blanket license for the website or its articles. The elements are derived from public orbital data; review the applicable provider terms before redistributing a refreshed data collection. The project does not incorporate website prose or automate provider access.

## Checks and maintenance

`tests/test_satellite_catalog.cpp` verifies the expected modes and identities, centers, inversion and complete checksums. It does not verify that a payload is transmitting today, or that radio hardware can access it. Compare a future catalog revision with dated operator notices, current mode reports, independent observations and reentry evidence. Distinguish scheduled or intermittent operation from confirmed regular service. Update the snapshot epoch and attribution when replacing the values, preserve historical research, and run the catalog and orbit tests.

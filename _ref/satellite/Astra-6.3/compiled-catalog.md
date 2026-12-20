# Compiled linear satellite catalog

The native [catalog](../../../src/satellite/catalog.cpp) provides eight frequency plans for seven tracked objects. Six spacecraft had evidence of working service in the [17 December survey](operational-ssb-satellites.md). The seventh, TO-108, has a published intermittent relay and uncertain recent service. It is included for discovery with that caveat. AO-7 A and B are different modes of the same spacecraft and cannot be assumed active simultaneously.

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

The centers and widths describe the spacecraft-frame passband envelope. For an uplink offset `x` from center, the downlink offset is `-x` for an inverting mode and `+x` otherwise. The complete occupied bandwidth, uncertainty and Doppler correction must fit within the relevant filters and allocation. These are not radio dial settings.

**QO-100 requires special care.** The nominal center is in the PSK beacon segment. The [AMSAT-DL band plan](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/) specifies separate segments, guard bands, maximum bandwidth and mandatory full-duplex monitoring. One candidate for a narrow digital signal is around 2400.100 MHz uplink and 10489.600 MHz downlink, subject to the occupied bandwidth, current plan and station authorization. The station needs suitable microwave conversion and receive equipment. Do not infer that the whole 500 kHz envelope is available to a digital waveform.

**Other operating limits.** JO-97's telemetry was reported unavailable and its beacon field is zero. A beacon on AO-73 does not prove its transponder is active. AO-7 depends on sunlight and mode. FO-29's original Japanese license permits SSB and CW only according to the [AMSAT licensing notice](https://www.amsat.org/ans-081-amsat-news-service-bulletins/). A technically possible digital waveform does not establish permission. TO-108's reported two-second-on, five-second-off operation and identity remain uncertain. The operator must review current local permissions and payload restrictions. Consult the [AMSAT linear list](https://www.amsat.org/live-linear-satellites/) and individual references in the survey for current changes.

## Offline element snapshot

The bundled two-line sets were selected from the [AMSAT bare elements](https://www.amsat.org/tle/current/nasabare.txt) on 20 December 2026 around 11:07 UTC. The seven epochs are day 353 of 2026, 19 December UTC. The [AMSAT elements page](https://www.amsat.org/keplerian-elements-resources/) explains the distribution and links the current and historical bulletins. The current URL changes over time. Each included line is 69 characters with its original checksum. The snapshot includes one orbit per catalog number, including both AO-7 modes. No automatic download is needed or performed.

These elements are a dated fallback. They are mean elements for SGP4, not a timeless orbit or a guarantee of accurate Doppler. A new user-supplied element set may improve tracking. Drag, maneuvers, age, station coordinates, oscillator errors and payload offsets affect different parts of the prediction. An apparent signal alone cannot establish a unique orbit. See [passive orbit estimation](passive-orbit-estimation.md) and [single-radio recovery](single-radio-recovery.md) for limits and validation methods.

AMSAT's website identifies its material as copyrighted and states that the bare sets derive from its bulletin. The orbital values and identifiers are factual records. This is attribution and provenance, not a blanket license for the website or its articles. The elements are derived from public orbital data; review the applicable provider terms before redistributing a refreshed data collection. The project does not incorporate website prose or automate provider access.

## Checks and maintenance

`tests/test_satellite_catalog.cpp` verifies the expected modes and identities, centers, inversion and complete checksums. It does not verify that a payload is transmitting today, or that radio hardware can access it. Compare a future catalog revision with dated operator notices, current mode reports, independent observations and reentry evidence. Distinguish scheduled or intermittent operation from confirmed regular service. Update the snapshot epoch and attribution when replacing the values, preserve historical research, and run the catalog and orbit tests.

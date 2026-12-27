# Compiled satellite catalog

This note records the compiled orbit and frequency-plan provenance. The
Matrix-specific FM exception added after the original research is summarized
in [Matrix Satellite operation](../../../docs/matrix-satellite.md#matrix-fm-repeater-experiment).
The older [FM receive targets study](fm-receive-targets.md) remains valid for
its stated scope: passive USB-D survey observations are not FM voice decoding,
nor do they establish Matrix-waveform compatibility or a working repeater.

The [operating checklist](operating-requirements.md) predates the FM entries.
The current native catalog has twelve radio-plan entries: eight linear plans,
one CW reference, and three conditional FM plans. The primary beacon field drives automatic searches. JO-97 retains
a zero primary and now exposes its historical 145.840 MHz BPSK channel
as a manual diagnostic. TO-108 has two telemetry frequencies for alternating
visits. None of these three frequencies can supply a direct CW orbit fit.

The native [catalog](../../../src/satellite/catalog.cpp) provides eight linear frequency plans for seven relay candidates, one direct-CW reference and three conditional FM-repeater plans. Six spacecraft had evidence of working service in the [17 December survey](operational-ssb-satellites.md). The seventh, TO-108, has a published intermittent relay and uncertain recent service. It is included for discovery with that caveat. AO-7 A and B are different modes of the same spacecraft and cannot be assumed active simultaneously.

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

### Separate reference and FM-repeater targets

**LASARsat** (62391) adds an eighth orbit for a direct CW reference at
436.925 MHz. The [reception study](lasarsat-live-reception.md) describes the
identification and its limits. This target contributes no additional linear
transponder, uplink, link budget or shared Matrix path. The default map shows
the linear plans only. **All satellites** includes this reference.

**SO-50** (27607) and **ISS** (25544) are catalogued at their conventional
145.850 / 436.795 MHz and 145.990 / 437.800 MHz pairs. Those are FM
repeater frequencies, not linear passbands. Their `bandwidth_hz=0` records
keep the linear-transponder passband and link model from being applied. The
Matrix modem now has a separate experimental, manually selected path for
these FM repeaters. This does not change the shared `receive_only()` meaning
used by other modems or passive surveys. Their operation, timing, and access
state can change; consult the [AMSAT FM satellite list](https://www.amsat.org/live-fm-satellites/),
the [ARISS contact and radio information](https://www.ariss.org/contact-the-iss.html),
and the [operator reports and reception caveats](fm-receive-targets.md).

**SO-131 / UNNE-1B** (101101) has a nominal 145.925 / 436.888 MHz pair from
the [AMSAT-EA transmission overview, version 1.04](https://www.amsat-ea.org/app/download/14192756/AMSAT%2BEA%2B-%2BTransmissions%2Boverview%2Bfor%2BUNNE-1B.pdf).
It describes Mode 1 as a non-regenerative repeater for FM voice, FSK/AFSK
and AX.25/APRS, and separately describes a regenerative FSK Mode 2. The
catalog's Matrix FM experiment is not evidence that arbitrary Matrix FSK is
compatible with either mode. Verify the active mode and current operator
guidance before selecting it. The published guidance requests FSK-derived
signals only on Wednesdays; because a catalog entry cannot establish the
live schedule, this target is unselected by default and needs deliberate
operator selection and review.

These three entries remain excluded from the linear-relay count and from
linear orbit fitting. A narrow SSB receiver can show moving FM energy, but
that observation is not an FM voice decode, a reliable one-tone orbit
reference, or proof of end-to-end Matrix reception. See the [AMSAT-F
designation notice](https://site.amsat-f.org/2026/11/15/unne-1b-et-hades-l-recoivent-les-designations-so-131-et-so-132-premiers-contacts-confirmes-via-le-relais-de-unne-1b/).
The old ten-orbit description above is a historical snapshot; with SO-131
the catalog has eleven distinct orbits.

### Applying the linear plans

The centers and widths describe the spacecraft-frame passband envelope. For an uplink offset `x` from center, the downlink offset is `-x` for an inverting mode and `+x` otherwise. The complete occupied bandwidth, uncertainty and Doppler correction must fit within the relevant filters and allocation. These are not radio dial settings.

**QO-100 requires special care.** The nominal center is in the PSK beacon segment. The [AMSAT-DL band plan](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/) specifies separate segments, guard bands, maximum bandwidth and mandatory full-duplex monitoring. One candidate for a narrow digital signal is around 2400.100 MHz uplink and 10489.600 MHz downlink, subject to the occupied bandwidth, current plan and station authorization. The station needs suitable microwave conversion and receive equipment. Do not infer that the whole 500 kHz envelope is available to a digital waveform.

**Other operating limits.** JO-97's telemetry was reported unavailable and its beacon field is zero. A beacon on AO-73 does not prove its transponder is active. AO-7 depends on sunlight and mode. FO-29's original Japanese license permits SSB and CW only according to the [AMSAT licensing notice](https://www.amsat.org/ans-081-amsat-news-service-bulletins/). A technically possible digital waveform does not establish permission. TO-108's reported two-second-on, five-second-off operation and identity remain uncertain. The operator must review current local permissions and payload restrictions. Consult the [AMSAT linear list](https://www.amsat.org/live-linear-satellites/) and individual references in the survey for current changes.

## Offline element snapshot

### 25 December 2026 shared GP refresh

The [built-in records](../../../src/satellite/elements.cpp) now cover 12
spacecraft. The ten spacecraft in the linear and listening catalog share
the ISS orbit with Satellite Tunnel, which also uses SONATE-2 and AO-129.
No extra radio mode is implied by an orbital record.

The [AMSAT GP bulletin](https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn)
provided eleven numerical records. The [publisher](https://orbdata.amsat.org/)
reported retrieval from Space-Track at 23:46 UTC on 25 December. Its KVN
included the six-digit AO-129 entry, NORAD 101098 (Alpha-5 A1098). LASARsat
was absent, so the [individual CelesTrak GP query](https://celestrak.org/NORAD/elements/gp.php?CATNR=62391&FORMAT=KVN)
provided that record. The latter declares ordinary type-0
`SGP/SGP4` in its [KVN format](https://celestrak.org/NORAD/documentation/gp-data-formats.php).
The downloaded KVN SHA-256 values in that order were
`cae4407d1163efb62e4a2e56f999aa2821b8f7f15b78683387df1ac7c33f8e08`
and `44a2f1e9e5314e356c7d233759f87a06070776d787b9793cec391bc45723b411`.
These are rotating feeds. The application uses compiled and local data only.

The new epochs fall on 24–25 December UTC. SONATE-2 retained its previous
epoch and the other eleven advanced. The native parser verified every GP
value against the downloaded records and every TLE's numerical fields
against a locally regenerated rounded companion. The compiled TLEs retain
the international designator, element set and revolution number. For
AO-7, ISS, TO-108 and RS-44, the companion alone already represents every
published numerical value exactly at native precision. For the remaining
spacecraft the additional numeric fields avoid any loss, including small
differences due to decimal conversion. For example, SONATE-2 has eccentricity
0.00037793 and BSTAR 0.00039162726, rounded to 0.0003779 and 0.00039163
in the TLE. Extra digits alone cannot justify extending the forecast.

#### Publication disagreement

The [native GP test](../../../tests/test_satellite_gp.cpp) keeps three
fixed comparisons independent of future snapshot refreshes. The earlier
December TLEs came from the [AMSAT bare elements](https://www.amsat.org/tle/current/nasabare.txt)
retrieved on 20 December (SHA-256
`6efdb79f23caaaaa4dd5f6f68ab129ed1d9791bd0e1a5a9f76634dfad35b7d2e`).
Their epochs are on 19 December. The January ISS pair comes from the
[historical archive](measurements/forecast-aging.tle). Each comparison
uses a station at zero height directly under the later orbit at its epoch.
The rise error is the earlier forecast's 5° crossing minus the later one.
Doppler RMS compares seven samples centered on that epoch, one minute apart,
at 145.825 MHz.

| Earlier and later publications by epoch | Age (days) | Position separation (km) | Rise error (s) | Doppler RMS (Hz) |
|---|---:|---:|---:|---:|
| ISS, 19–25 Dec 2026 | 6.125 | 13.398 | +1.704 | 44.578 |
| SONATE-2, 19–24 Dec 2026 | 5.002 | 48.468 | +6.125 | 203.711 |
| ISS, 8–15 Jan 2024 | 7.035 | 1,109.662 | −150.101 | 3,055.532 |

This measures disagreement between publications. It cannot identify
the cause of a particular change or establish the true RF error. The
large January excursion illustrates why a narrow search derived solely
from a recent quiet week can miss an entire pass.

### 23 December 2026 refresh

#### 14:15–14:30 UTC · Cedar Park pass

See the [paired Cedar Park and Highland observations](rs44-highland-reception.md)
for the tracking geometry and what the receiver recovered.

The [standalone updater](../../../update-satellite-predictions.sh) retrieved
the [AMSAT General Perturbations TLE bulletin](https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.tle)
outside the application. Its local `2026-12-23-14_15.satpred` file contained
91 distinct TLE pairs. All 182 lines passed the 69-column, catalog number
and checksum checks. SHA-256 of the **converted prediction file**, which
omits the bulletin's spacecraft names, was
`e3d8a3470535fe1e4f680f9c62a95bd3cf4febdef2432ba5ba7b7a5c5ad514ad`.

AMSAT supplied eight newer [compiled orbits](../../../src/satellite/elements.cpp)
with matching international designators and an unchanged JO-97 pair.
This bulletin included AO-7 and omitted LASARsat.

At 14:30 UTC the [CelesTrak amateur group](https://celestrak.org/NORAD/elements/gp.php?GROUP=amateur&FORMAT=tle)
and [individual LASARsat query](https://celestrak.org/NORAD/elements/gp.php?CATNR=62391&FORMAT=tle)
supplied the same newer pair for LASARsat. All 94 group pairs and the
individual pair passed the line length, identity and checksum checks.
The SHA-256 hashes of the group and individual downloads were
`e3c661c1fcbc4e379fe3179d8ba9a46211cd260de9232c52a9bb94f89bb88428`
and `aa178679830cc392c8f3f1e10b392ffb2124ab075fa4e7ae2fd480ca44bc60da`
respectively.

The nine common objects had the same epochs in both feeds. Differences
included the exponent sign for zero terms and a one-unit change in the last
eccentricity digit for FO-29, ISS and QO-100. We retained the complete
AMSAT pairs on ties. The feeds share orbital data, so matching epochs
cannot establish independent orbit accuracy.
Epochs below are rounded to the nearest second. The bulletin indicates
orbital parameters only. Doppler residuals and transponder availability
require separate observations.

| Spacecraft | NORAD ID | Epoch in UTC | Change since the preceding bundle |
| --- | ---: | --- | --- |
| RS-44 | 44909 | 23 Dec 01:04:08 | Newer AMSAT pair |
| JO-97 | 43803 | 22 Dec 10:24:29 | Identical AMSAT pair |
| QO-100 | 43700 | 23 Dec 05:21:22 | Newer AMSAT pair |
| AO-7 | 7530 | 23 Dec 07:58:26 | Newer AMSAT pair |
| AO-73 | 39444 | 22 Dec 20:05:04 | Newer AMSAT pair |
| FO-29 | 24278 | 23 Dec 06:50:39 | Newer AMSAT pair |
| TO-108 | 44881 | 23 Dec 07:30:05 | Newer AMSAT pair |
| LASARsat | 62391 | 23 Dec 03:28:03 | Newer CelesTrak pair |
| SO-50 | 27607 | 23 Dec 00:15:16 | Newer AMSAT pair |
| ISS | 25544 | 23 Dec 06:03:41 | Newer AMSAT pair |

#### Earlier bulletin · 00:00 UTC

The compiled fallback was refreshed from the current
[AMSAT General Perturbations TLE bulletin](https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.tle)
and individual CelesTrak GP records for
[AO-7](https://celestrak.org/NORAD/elements/gp.php?CATNR=7530&FORMAT=tle)
and [LASARsat](https://celestrak.org/NORAD/elements/gp.php?CATNR=62391&FORMAT=tle).
AMSAT reported retrieval of current source elements at 23:46 UTC on
22 December, with publication by 00:00 UTC on 23 December. Its TLE
distribution contains current records for eight of the ten compiled
objects. It omits AO-7 (NORAD 7530) and LASARsat (NORAD 62391), so those
two records were retrieved individually from CelesTrak. The downloaded
source file, individual records and the strings compiled into the program
were checked for 69-column TLE lines, checksums, matching catalog
identities and international designators. All three downloaded files
passed. The downloaded AMSAT bulletin SHA-256 is
`b6bc8d8ef6f024d8edbc94ade3b8e4c3a3969e50a064d8bad1b245e4368b0ecb`.
The AO-7 and LASARsat individual records' SHA-256 hashes are
`1afa9d70d931097738870beb94f8b36986c667f5bae080e8f6585dc0475423ea`
and `65c608ea16129dc2da75b4e9024ca9528d8c8d5400b1684b3b1164580942af43`
respectively.

| Compiled spacecraft | NORAD ID | Element source | Epoch in UTC |
| --- | ---: | --- | --- |
| RS-44 | 44909 | AMSAT · Space-Track GP | 22 Dec 08:10:56 |
| JO-97 | 43803 | AMSAT · Space-Track GP | 22 Dec 10:24:29 |
| QO-100 | 43700 | AMSAT · Space-Track GP | 22 Dec 13:49:47 |
| AO-7 | 7530 | CelesTrak individual GP | 22 Dec 07:04:26 |
| AO-73 | 39444 | AMSAT · Space-Track GP | 22 Dec 08:57:54 |
| FO-29 | 24278 | AMSAT · Space-Track GP | 22 Dec 11:19:35 |
| TO-108 | 44881 | AMSAT · Space-Track GP | 22 Dec 15:20:56 |
| LASARsat | 62391 | CelesTrak individual GP | 22 Dec 02:54:19 |
| SO-50 | 27607 | AMSAT · Space-Track GP | 22 Dec 04:50:19 |
| ISS | 25544 | AMSAT · Space-Track GP | 22 Dec 13:02:24 |

The TLE epochs in this table describe each object's orbit-fit time,
which can precede the bulletin retrieval by several hours. AO-7's
published current set has the same epoch and orbital terms as the
preceding compiled set. LASARsat and SO-50 also retain their epochs,
with final-digit changes to eccentricity and mean motion respectively.
The other seven records have later element epochs than the
previous snapshot. An epoch is not a claim about payload availability
or frequency accuracy. This dated bundle is a local fallback only.
The application does not connect to AMSAT, CelesTrak or any network
source to update it.

### Previous compiled snapshot · 22 December 2026

The [compiled fallback](../../../src/satellite/elements.cpp) contains ten
distinct orbits covering seven relay spacecraft and three listening targets.
Both AO-7 modes use one orbit. All ten pairs in the
[AMSAT bare elements](https://www.amsat.org/tle/current/nasabare.txt)
retrieved at 13:49:36 UTC were newer than the 20 December epochs. The
server reported a last modification at 12:18:03 UTC. SHA-256 of the
decompressed source was
`4507382a2f15add665e63de8eb3e3486738e0e8355ad0ff1ffe5499dc90bc7f1`.

| Spacecraft | NORAD ID | Epoch in UTC, rounded to the nearest second |
| --- | ---: | --- |
| RS-44 | 44909 | 22 Dec 00:40:37 |
| JO-97 | 43803 | 21 Dec 21:55:44 |
| QO-100 | 43700 | 22 Dec 06:58:27 |
| AO-7 | 7530 | 22 Dec 07:04:26 |
| AO-73 | 39444 | 21 Dec 09:08:15 |
| FO-29 | 24278 | 22 Dec 06:00:12 |
| TO-108 | 44881 | 22 Dec 05:39:27 |
| LASARsat | 62391 | 22 Dec 02:54:19 |
| SO-50 | 27607 | 22 Dec 04:50:19 |
| ISS | 25544 | 22 Dec 05:18:11 |

The [CelesTrak amateur group](https://celestrak.org/NORAD/elements/gp.php?GROUP=amateur&FORMAT=tle)
retrieved at 13:49:56 UTC (SHA-256
`1d2c1519cb97cfcd30fcbda77348c09db2c017250dda680e76c906d60f313299`)
matched all ten epochs and international designators. Each source passed the
69-column, catalog identity and checksum checks for all 20 lines. FO-29,
TO-108 and LASARsat had eccentricities 0.0000001 higher in the AMSAT
rendering. Zero exponent signs also differed. The compiled snapshot keeps
each AMSAT pair intact. These related data products cannot independently
validate a pass, payload activity or actual frequency error.

The comparison used external tools during development. Data Pump reads
compiled and local records only. For future manual refreshes, the
[AMSAT publication guide](https://orbdata.amsat.org/) now marks the bare
file as deprecated and offers a
[bulletin with header](https://orbdata.amsat.org/tle/current/daily-bulletin.txt).
Extract the relevant complete pairs by catalog number and check their
individual epochs before replacing any records.

### 21 December 2026

The previous compiled fallback used seven relay orbits and three direct listening targets from the [AMSAT bare elements](https://www.amsat.org/tle/current/nasabare.txt) retrieved on 21 December 2026 at 03:05:53 UTC (server Last-Modified 00:18:03 UTC). All have epochs on 20 December, day 354. SHA-256 of the entire downloaded source was `d57645b4e21bd5c5a9cc135b8c4a8a542be27e977a9f7bd49045ad96eca53e1f`. The [CelesTrak amateur group](https://celestrak.org/NORAD/elements/gp.php?GROUP=amateur&FORMAT=tle) at 03:06:08 UTC (SHA-256 `c7a4a85cbfeb409b2eeca841fbb83f0a8ca36d46206338433d8287b88a67afcf`) gave matching epochs. There were minor differences in reported digits, including JO-97 eccentricity 0.0004219 versus AMSAT 0.0004220. Retain each complete AMSAT pair with original checksum. These feeds are related orbital products and agreement cannot serve as independent truth. The comparison was performed during development. The running program uses compiled data and local operator files only.

The [previous day-353 relay snapshot](../../../tests/satellite_fixture_elements.cpp) remains confined to fixed-date regression cases so a routine refresh cannot silently change their geometry. The three new receive-only fixtures use day-354 pairs. The production catalog test separately exercises the current fallback. [JO-97 field evidence](jo97-live-reception.md) used this day-354 set.

### Earlier snapshot

The preceding two-line sets were selected from the [AMSAT bare elements](https://www.amsat.org/tle/current/nasabare.txt) on 20 December 2026 around 11:07 UTC. The seven epochs are day 353 of 2026, 19 December UTC. The [AMSAT elements page](https://www.amsat.org/keplerian-elements-resources/) explains the distribution and links the current and historical bulletins. The current URL changes over time. Each included line is 69 characters with its original checksum. The snapshot includes one orbit per catalog number, including both AO-7 modes. No automatic download is needed or performed.

These elements are a dated fallback. They are mean elements for SGP4, not a timeless orbit or a guarantee of accurate Doppler. A new user-supplied element set may improve tracking. Drag, maneuvers, age, station coordinates, oscillator errors and payload offsets affect different parts of the prediction. An apparent signal alone cannot establish a unique orbit. See [passive orbit estimation](passive-orbit-estimation.md) and [single-radio recovery](single-radio-recovery.md) for limits and validation methods.

### SO-131 / UNNE-1B conditional FM entry

The current catalog adds one orbit and a nominal frequency pair for **SO-131
/ UNNE-1B** (NORAD 101101): 145.925 MHz uplink and 436.888 MHz downlink.
The [AMSAT-EA transmission overview, version 1.04](https://www.amsat-ea.org/app/download/14192756/AMSAT%2BEA%2B-%2BTransmissions%2Boverview%2Bfor%2BUNNE-1B.pdf)
is the operator source for the published mode distinction. It describes
Mode 1 as a non-regenerative relay for FM voice, FSK/AFSK and AX.25/APRS,
and Mode 2 as regenerative FSK. It also documents scheduled limitations,
including FSK-derived signals only on Wednesdays. These reports do not by
themselves establish which mode is active at a later time or whether a
particular Matrix waveform is compatible. See the [AMSAT-F designation
notice](https://site.amsat-f.org/2026/11/15/unne-1b-et-hades-l-recoivent-les-designations-so-131-et-so-132-premiers-contacts-confirmes-via-le-relais-de-unne-1b/).

The orbit snapshot is from the [SatNOGS database entry](https://db.satnogs.org/satellite/FYNV-9729-7478-1321-6829/),
which attributes its GP record to Space-Track. Its OMM epoch is 2026-12-26
18:46:36 UTC, BSTAR is 0.00031767, and revolution number is 1306. The
companion interoperable TLE carries the matching epoch, BSTAR and revolution
fields in Alpha-5 catalog form. This is an element provenance record, not
confirmation of current service. Frequency/mode operation and the Matrix
single-channel experiment remain conditional. Matrix defaults this target
to unselected; other modem code retains the shared receive-only classification
for FM catalog entries. Details and limitations are in the [Matrix Satellite
guide](../../../docs/matrix-satellite.md#matrix-fm-repeater-experiment).

AMSAT's website identifies its material as copyrighted and states that the bare sets derive from its bulletin. The orbital values and identifiers are factual records. This is attribution and provenance, not a blanket license for the website or its articles. The elements are derived from public orbital data; review the applicable provider terms before redistributing a refreshed data collection. The project does not incorporate website prose or automate provider access.

## Checks and maintenance

`tests/test_satellite_catalog.cpp` verifies the expected modes and identities, centers, inversion and complete checksums. It does not verify that a payload is transmitting today, or that radio hardware can access it. Compare a future catalog revision with dated operator notices, current mode reports, independent observations and reentry evidence. Distinguish scheduled or intermittent operation from confirmed regular service. Update the snapshot epoch and attribution when replacing the values, preserve historical research, and run the catalog and orbit tests.

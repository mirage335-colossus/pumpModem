# Orbital data sources and update practice

This guide covers acquisition and stewardship of orbit data for a possible Data Pump satellite feature. The provider descriptions were checked on 17 December 2026 in US Central time. The observations are time sensitive and should be checked against the linked documentation before shipping. Request examples illustrate formats and are not instructions to poll continuously. See [TLE and OMM](tle-and-omm.md) for field interpretation, [orbit forecasts](orbit-forecasts.md) for propagation limits, and [operational SSB satellites](operational-ssb-satellites.md) for the separate question of transponder availability.

## What a source supplies

A GP record is a model input fitted to observations. A recent download can contain old elements. A recent element epoch does not guarantee a particular Doppler error for an upcoming pass. Capture the source, element epoch, retrieval time, object number and any publication time independently. The provider may publish several representations of the same underlying fit. Agreement between them is useful for parser checks, but provides little independent evidence of orbit accuracy. See [CelesTrak's GP explanation](https://celestrak.org/NORAD/documentation/gp-data-formats.php) and [Space-Track's GP class description](https://www.space-track.org/documentation).

| Source | Appropriate role | Constraints |
| --- | --- | --- |
| CelesTrak GP | Public current GP for a selected catalog number or group | Rate and format policy applies. Group membership does not certify radio operation. |
| AMSAT GP | Amateur-focused current subset and a convenient manual import source | Modern feed announced as beta on a test host. Coverage and freshness vary by object. |
| Space-Track GP | Registered-user current GP, with explicit metadata and selection options | Requires an account and usage agreement. Manage credentials separately from application releases. |
| Space-Track GP_HISTORY | Historical replay or investigation | Retrieval once per history according to its policy. Keep permitted local copies. |
| CelesTrak SupGP | Supplemental fits from particular operator or other inputs | Separate source and potentially different validity, release cadence and fitting assumptions. |
| Operator ephemeris | Potentially useful for maneuvers or specialized missions | May be state vectors, predictions or another format and frame. Requires an appropriate propagator or a validated fit. |
| AMSAT status API | Community reports of radio activity | Observation and submission times differ. Reports are mode-specific and do not define orbital elements or a frequency plan. |

## CelesTrak current GP

The [GP query documentation](https://celestrak.org/NORAD/documentation/gp-data-formats.php) specifies uppercase query keys, including CATNR for one numeric catalog ID, INTDES for a launch designator, GROUP for a named group, NAME for a name search, and SPECIAL for supported special sets. Names can match multiple objects. Resolve identity against numeric ID before accepting a record. The supported output formats include XML and KVN OMM, JSON and CSV using OMM keywords, and legacy TLE/3LE and 2LE for supported objects. The documented default became CSV on 9 May 2026. Always request an explicit format.

Illustrative requests using the documented forms

```text
https://celestrak.org/NORAD/elements/gp.php?CATNR=44909&FORMAT=CSV
https://celestrak.org/NORAD/elements/gp.php?GROUP=AMATEUR&FORMAT=CSV
https://celestrak.org/NORAD/elements/gp.php?CATNR=44909&FORMAT=JSON
```

The first requests RS-44's current element set, the second the amateur group, and the third an alternative representation. They are alternatives for illustration. A real client should choose the smallest useful query and avoid fetching multiple formats. Querying an arbitrary object or group can return no data. Treat provider error text and empty sets explicitly.

CelesTrak says five-digit catalog numbers ran out on 11 July 2026 and warns that its newly cataloged objects do not have GP data in legacy TLE format. Its recommended migration is to extensible formats. Its [usage policy](https://celestrak.org/usage-policy.php), updated 16 November 2026, calls for compressed transfers where possible, a download only when needed and once per update, GP updates at two-hour intervals, and at least two hours between SupGP requests. It asks clients to prefer CSV over the larger JSON representation. Directory checks should occur no more than hourly. The policy asks automated clients to stop querying on any non-200 response and report it for human investigation. In particular, 500 and 503 require stopping all requests for at least 15 minutes. Old URLs and TLE queries can return errors. Avoid automatic redirect chains and repeated probes after 301, 403 or 404. Recheck policy before resuming.

The catalog transition matters even if all current selected satellites have shorter numbers. Persist the numeric catalog ID without truncation and keep names as aliases. Space-Track documents an Alpha-5 bridge in its legacy TLE/3LE output for 100000 through 339999. CelesTrak's warning describes its own policy and availability. Do not assume every provider supports Alpha-5 or that it solves arbitrary nine-digit IDs. See [Space-Track's Alpha-5 FAQ](https://www.space-track.org/documentation) and the [CelesTrak GP page](https://celestrak.org/NORAD/documentation/gp-data-formats.php).

## AMSAT amateur elements

The [AMSAT element resources page](https://www.amsat.org/keplerian-elements-resources/) links a daily [bulletin](https://www.amsat.org/tle/daily-bulletin.txt) and [bare TLE file](https://www.amsat.org/tle/dailytle.txt). The bulletin contains human-readable headers and satellite names, so importers must recognize complete pairs and tolerate bulletin text. The bare file avoids the header and footer. The resources page says weekly updates are generally adequate for amateur satellites, with more frequent ISS updates useful because of drag and orbit changes. This is qualitative operating guidance. A narrow tracking or Doppler budget may call for a different decision.

[AMSAT News Service ANS-340](https://www.amsat.org/ans-340-amsat-news-service-weekly-bulletins/) announces modern GP formats and states that the test host may experience outages or errors. The [current test directory](https://newark192.amsat.org/gpdata/current/) lists these files

| File | Use |
| --- | --- |
| [daily-bulletin.json](https://newark192.amsat.org/gpdata/current/daily-bulletin.json) | Structured array suitable for a provider-specific JSON adapter. |
| [daily-bulletin.kvn](https://newark192.amsat.org/gpdata/current/daily-bulletin.kvn) | Human-readable OMM-style key/value records. |
| [daily-bulletin.xml](https://newark192.amsat.org/gpdata/current/daily-bulletin.xml) | XML representation. |
| [daily-bulletinPC32.xml](https://newark192.amsat.org/gpdata/current/daily-bulletinPC32.xml) | Separate listed file. Inspect its intended schema before interpreting it. |

The observed JSON contained AMSAT_NAME, OBJECT_NAME, OBJECT_ID, EPOCH, NORAD_CAT_ID, orbital fields and ancillary PERIOD, APOAPSIS and PERIAPSIS. For example, its AO-07 object carried catalog ID 7530 and international designator 1974-089B. The sample contained an unqualified ISO-like EPOCH and omitted CENTER_NAME, REF_FRAME, TIME_SYSTEM and MEAN_ELEMENT_THEORY. The KVN sample began each record with CCSDS_OMM_VERS and blank CREATION_DATE and ORIGINATOR. Do not blindly require the shape of a canonical OMM for this provider, or infer missing values for arbitrary inputs. Validate conventions against the provider and independently checked fixtures. Preserve unknown fields and original text when permitted. The two feeds may reflect different element sets or publication times.

AMSAT says legacy bulletins will continue for older satellites. The test directory and AMSAT's older linked directory can differ in freshness. Check the epoch per record, even when the HTTP request succeeds. The modern host may change when promoted to production. A manual paste path provides useful offline recovery when automatic retrieval is unavailable.

## Space-Track registered access

[Space-Track documentation and user agreement](https://www.space-track.org/documentation) describe authenticated API access with an individual account and a session. The GP class returns the newest GP element set per tracked object. GP_HISTORY provides historical sets. Space-Track recommends GP and GP_HISTORY for flexible OMM XML/KVN, JSON or CSV and documents legacy TLE limits. Its older TLE and OMM API class names are distinct from output formats. Consult the live documentation for account and access requirements.

Examples of documented query syntax, shown without credentials

```text
https://www.space-track.org/basicspacedata/query/class/gp/norad_cat_id/25544,44909/format/json
https://www.space-track.org/basicspacedata/query/class/gp/norad_cat_id/44909/format/kvn
https://www.space-track.org/basicspacedata/query/class/gp_history/norad_cat_id/44909/CREATION_DATE/%3Enow-10/format/json
```

The last filter selects by creation date. The element epoch can differ. Restrict history by relevant object and range for an investigation, obey the historical retrieval policy, and retain authorized results to avoid repeated downloads. Do not place passwords in URLs, logs, source control or bundled presets. A native integration would need explicit user-controlled authentication and protected session handling. Avoid automatic account creation.

The published API guidelines specify fewer than 30 requests per minute and 300 per hour, with GP at most once per hour and GP_HISTORY once per lifetime for an object's history. They request batching IDs, spreading scheduled queries away from hour boundaries, and avoiding multiple accounts to bypass limits. A stricter per-class limit takes precedence over aggregate limits. The user agreement and redistribution guidance both matter. The documentation describes blanket approval for transfer or redistribution of basic SSA data and services subject to appropriate citation, while the agreement restricts other transfers absent approval. Review the current terms for each data product and intended distribution before shipping, and preserve the required attribution.

## Supplemental and operator data

[CelesTrak SupGP queries](https://celestrak.org/NORAD/documentation/sup-gp-queries.php) document a separate endpoint, with CATNR, INTDES, NAME, SOURCE and FILE among the selectors. The [current SupGP page](https://celestrak.org/NORAD/elements/supplemental/) identifies source types and comparison information. An illustrative single-object request is

```text
https://celestrak.org/NORAD/elements/supplemental/sup-gp.php?CATNR=25544&FORMAT=CSV
```

Availability depends on whether supplemental data exist for that object. Source-specific input can include operator ephemeris, state vectors or other predictions. SupGP is a fitted representation and its performance must be checked over the intended time interval, especially around maneuvers. See [SupGP versus GP comparisons](https://celestrak.org/NORAD/elements/supplemental/table-rms.php?UNIQUE=&WORSE-THAN=25) and the [SupGP query documentation](https://celestrak.org/NORAD/documentation/sup-gp-queries.php). The comparison link and specific products can change. Preserve DATA_SOURCE and the originator where available. Do not silently combine coordinates from a state-vector file with SGP4 mean elements. Obtain its frame, time system, units, validity and source license first.

A future station may support an operator's mission-specific ephemeris through a separate adapter. A higher-fidelity model can improve some cases and can also introduce new conversion and validation requirements. Compare predicted range rate at the stations and times of interest against independent evidence before relying on any claimed improvement.

## SatNOGS and transmitter records

The [SatNOGS DB API index](https://db.satnogs.org/api/) separates satellites, transmitters, modes, TLEs and orbital data. The [TLE endpoint](https://db.satnogs.org/api/tle/) describes its rows as the most recent two-line elements. The inspected response carried `tle0`, `tle1`, `tle2`, `tle_source`, `sat_id`, `norad_cat_id` and `updated`. Check the catalog ID against both orbital lines and retain the upstream source. An update to that database need not indicate an orbit refit. Do not count two mirrors of one fit as independent observations. Inspect current schemas and pagination before depending on a bulk query.

The [earlier SatNOGS transmitter review](../Fable-5.2/reviews/review-software-and-data-sources.md#6-transponder-metadata) inspected multiple records for AO-7. A useful join retains the provider's satellite identifier, the numeric NORAD ID and the transmitter UUID. Preserve the record type, low and high frequencies on each leg, mode and uplink mode, inversion, status, update time, confirmation state and citation. A beacon, a one-way telemetry transmitter and multiple transponder modes can share the same spacecraft. Missing bounds and unclear drift units must stay unresolved until checked. Verify whether the evidence describes a working relay and compare its map with the operator's plan. A catalog's activity flag alone cannot do this.

The [Gpredict updater](https://github.com/csete/gpredict/blob/22593781b5fc922aa7064c8665d40ef8b3f98ddb/src/trsp-update.c) illustrates one conversion to a smaller local format. Retain the original semantics and attribution if importing into another application. [SatNOGS DB](https://db.satnogs.org/about/) identifies its data license as CC BY-SA 4.0. Check the terms on the actual material, including upstream orbital data, before shipping or adapting a snapshot. [The API wiki](https://wiki.satnogs.org/SatNOGS_DB/API) says certain functions need a key. Public reading of one endpoint implies no permission or quota for others.

## Status and frequency data

The [AMSAT Satellite Status API](https://status.amsat.org/api/v1/overview.php) documents catalog, reports and summary endpoints. Catalog entries have a nullable norad_cat_id, and modes of one spacecraft share the ID. Observation time is distinct from submission time. Reports are community observations, including Heard, Telemetry Only, Not Heard and Crew Active. A missing report is inconclusive. This API does not provide an orbit solution or a full transponder frequency mapping.

For a display, the documented summary request form is

```text
https://status.amsat.org/api/v1/summary.php?hours=24
```

Use a descriptive User-Agent with a contact URL or address. The API asks for no more frequent than five-minute polling, aggregate requests rather than one per satellite, and backoff on errors. Reports are CC BY 4.0 with the attribution specified in the API guide. Callsigns and grid squares are personal observations. Do not profile individuals or combine data to locate them more precisely. Reporting must remain a deliberate operator action using the actual observation time. Consult the API rules before any automated submission.

Maintain transponder plans separately from both orbit records and status reports. A plan needs a verified spacecraft identity, uplink and downlink bands, mapping direction, mode restrictions and source. Operational reports can change while the nominal plan remains unchanged. See [spacecraft](spacecraft.md) and [operational SSB satellites](operational-ssb-satellites.md) for the evidence and its limits.

## Suggested Data Pump update design

The following is a possible implementation. It needs qualification against real feeds and station requirements. Simpler manual import or a user-managed Gpredict update may meet the first release's needs.

1. Keep an explicit provider profile with endpoint, format, rate policy and attribution. Fetch only for selected objects or a needed amateur subset. Share a cache across views and avoid requesting on every map repaint or pass calculation. Schedule eligible requests with jitter and a single in-flight request per resource.
2. Bound response sizes and timeouts. Verify HTTPS and reject unexpected redirects or non-success responses according to provider policy. Parse by declared format, validate complete records and identity, check finite values and physical ranges, and reject an HTML error page served as 200. Preserve raw input or its hash under the applicable data terms.
3. Stage a candidate dataset before publishing it. Record provider, URL or query without secrets, retrieval UTC, element epoch, publication time if supplied, numeric ID, format, source metadata and validation result. Keep an immutable last-known-good record and an atomic switch to the accepted version. A newer fetch with older elements is a rollback candidate. Require an explicit reason or user choice before replacing a newer accepted solution.
4. Resolve competing sources by ID and provenance. Compare propagated positions and range rates over the upcoming pass. A newer epoch is one useful signal. Conflicts, maneuvers, discontinuities and uncertain identity warrant warnings and an explicit selection. A source change must invalidate cached pass predictions and any derived tuning trajectory.
5. Keep offline data available with visible age and source. Show separate states for unavailable, malformed, stale, unknown identity and rejected updates. Define stale thresholds from orbit regime, required prediction horizon and allowed RF error. Avoid a universal age limit. If the forecast no longer satisfies a defensible error budget, suppress automatic tuning or require explicit operator action while retaining a clearly marked map preview.
6. On a failure, retain the last valid record, display the failure and follow the provider's stop or backoff rules. Persist next-eligible time and manual intervention state across restarts. Do not retry aggressively or rotate endpoints to evade a block. The manual import box should validate a pasted TLE or OMM, show the identified object and epoch, and retain the previous valid record until accepted.
7. Snapshot the selected orbit and transponder versions for each tuning plan. Recalculate under controlled ownership when a new accepted solution arrives. Prevent a competing external tracker from applying the same Doppler correction twice. Record which solution and station location produced each forecast.

The [satellite tab proposal](satellite-tab.md) discusses the user interaction. Source age alone cannot quantify RF error. Include station position, time and propagation uncertainties in the decision. The [historical replay](historical-replay.md) shows how two real element sets can be compared at a common epoch and time. A meaningful check samples the pass, including high range-rate curvature, and reports differences in Hz and Hz/s for the chosen link. Differences between predictions reveal sensitivity to inputs, while independent measurements are needed to establish accuracy.

## Failure and regression cases

Use small offline fixtures to test multiple named satellites, duplicate IDs, mismatched TLE lines, missing OMM conventions, invalid checksums, non-finite values, six- and nine-digit IDs, truncated XML/JSON, HTML errors and empty results. Include an older element set arriving after a newer one, an unchanged download, a future epoch, a source change and a successful request containing stale elements. Test a blocked provider, offline restart, and a pasted correction for the wrong spacecraft. Include at least one synthetic counterexample where two aliases refer to different catalog objects.

An integration check can feed saved provider responses through the same native parser and compare propagated states against known reference vectors. For an actual service, test request cadence with a local fake transport and simulated clock. Validate RF predictions against observations with known station coordinates, time and oscillator uncertainties. These checks remain proposed until implemented and measured. No live radio transmission is needed to validate parsing, cache policy or offline propagation.

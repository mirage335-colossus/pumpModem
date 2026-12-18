# A satellite tab: data sources, formats, propagators and precedents

17 December 2026 · Survey of options and caveats from the evidence reviews, their script outputs and the repository's documents; no new web research · research only: no modem code changed

The user imagines a satellite tab for the Matrix Modem: a satellite list, a world map, a text box into which the latest corrections for the selected satellite can be pasted, and a selection that greys out the Console tab's dropdowns and sets them to match (the user's outline is in [`FURTHER-agents.txt`][further]). This note collects what the tab would have to know, where each item can come from and on what terms, and what existing trackers do. It is a survey, not a design: nothing is implemented or tested, and better options than any listed may exist. Licence statements are the [software review][sw]'s reading, not legal advice. Compensation routes and implementation options are in notes [70](70-compensation-routes-against-the-evidence.md) and [90](90-possible-implementations.md).

Labels are the reviews' own; `[derived here]` marks a reading made in this note. *Timing error* (δt) is how early or late a predicted Doppler curve is; laser ranging calls it a *time bias*. The *translation oscillator* is the transponder's frequency-conversion oscillator.

## What the tab would have to know for each satellite

| Item | Where it can come from |
| --- | --- |
| Identity | The catalogue number, the only common key: CelesTrak lists RS-44 as "RS-44 & BREEZE-KM R/B", and sources disagree on TO-108's number |
| Orbital elements | The public catalogue, through CelesTrak, Space-Track, SatNOGS DB or AMSAT |
| Bands, sense (inverting or not), beacon | AMSAT's summary (31 October 2026), SatNOGS DB, JE9PEL's list (9 December 2026); circulated records contain errors |
| Translation calibration | The station's own measurement; no published table was found |
| Schedule | Prose bulletins and status reports; eclipse computed locally |
| Restrictions | Operator and AMSAT notices |

`[documentation]`; `[measured]` for the names ([§4][sw4], [§6][sw6], [§7][sw7]; [satellite review §1][sat1], [§7][sat7]).

A list written today would hold the six satellites reported in use on 14–17 December 2026 (RS-44, QO-100, JO-97, AO-7, AO-73 and FO-29) `[operator report]` (261 reports, four days; [summary][sat-sum]). Twenty transponder satellites re-entered between March 2023 and November 2026 `[documentation]`, so the list itself goes stale. More than frequencies must be carried: AO-7 works only in sunlight and alternates an inverting and a non-inverting mode at irregular hours `[operator report]`, and FO-29's licence covers CW and SSB only, so data modes are not permitted (AMSAT, 22 March 2026) `[documentation]` ([§3][sat3]). See [satellites and transponders](30-satellites-and-transponders.md) and [link budget, coexistence and rules](50-link-budget-coexistence-and-rules.md).

## What "corrections to paste" could mean

| Correction | Precedent | Size | How perishable | What could go wrong |
| --- | --- | --- | --- | --- |
| Newer elements | Universal; AMSAT publishes a bulletin meant for copying | Sets δt for the pass: 0.15–0.35 s at one day and 0.8–1.6 s at seven above 700 km; 0.25–0.65 s and 2–5 s at 450–600 km `[review inference]`, few satellites | Hours to days. Newest sets were 3.2–61.8 h old, median 11.5 h `[measured]` (97 objects, one snapshot) | The wrong object after a shared launch; an older set pasted over a newer; a misread format |
| Translation calibration | SatPC32's per-satellite pair in `Doppler.SQF`, circulated between operators; SkyRoof's stored correction; a Gpredict request open since 6 June 2018 | Kilohertz. FO-29: +1.0 and +1.5 kHz in two operators' 2018 files `[operator report]`, `[derived]`; beacon 3.6 kHz and a transponded signal 4.2 kHz high `[measured]` (one pass, 2017). AO-73: up to 15 kHz when cold. QO-100: 144 Hz `[measured]` (one station, 2019) | A few retouches a year on a steady transponder `[operator report]`. Within a pass on others: AO-73's beacon moved 600–800 Hz (two passes), FO-29 about 0.1 Hz/s in eclipse (one pass) `[measured]` | It contains the calibrating station's reference error: up to 291 Hz between two ±0.5 ppm stations on a 145.9/435.6 MHz transponder `[derived]` |
| Time bias (δt for one element set) | Laser ranging: shared daily from about 1997, on request since 2002, forecast since November 2017; also fitted to two-line elements from Doppler | −1 to +28 ms with current predictions, +2371 ms with an old set (one moment, 2002); −1.95 to +1.90 s, median magnitude 0.19 s (one poorly tracked satellite, 52 passes) `[measured]` | Grows between element updates; belongs to one element set | Station clock and latency errors cannot be told apart from it (1 s and up to 8 s reported) |
| Schedule note | AO-7's mode changes, FO-29's commanded activations, AMSAT's status page | On or off | Days | Prose, with no structure to parse |

Precedents are `[documentation]`; element age is treated in [orbit prediction and timing error](20-orbit-prediction-and-timing-error.md). Trails: [software review §7][sw7]; [prediction review §2.3][op23], [§4][op4]; [practice review §2.1][pr21], [§6][pr61]; [satellite review §7][sat7]; [refinement review §3][rf3], [§5.3][rf53], [§9][rf9]; [format-check output][fmt-out].

The FO-29 figures are three stations, radios and days; their spread is why a calibration cannot be assumed to transfer. The software review found no primary source for time-bias practice; the refinement review did ([Wood and Gurtner 2002][wood], [Kim et al. 2015][kim]). No amateur tracker examined exposes a time bias, and no precedent was found for amateur stations exchanging one as short text `[review inference]`; one developer proposed publishing δt without implementing it `[operator report]` ([§9.2][pr92]).

## Element formats in December 2026

Five-digit catalogue numbers ran out on 11 July 2026 at 69999 (70000–99999 were reserved); new objects start at 100000 `[documentation]` ([prediction review §6][op6], [§5][sw5]). Three objects in CelesTrak's amateur group are already six-digit, among them AO-129 and AO-130 `[measured]` (one download).

| Source | What it serves for six-digit objects |
| --- | --- |
| CelesTrak | OMM keywords as CSV (default since 9 May 2026), XML, KVN or JSON; no two-line (TLE) output. A TLE query for 101095 returned HTTP 404, the KVN query a normal message `[measured]` (one object) |
| Space-Track | OMM; TLE with "Alpha-5", a letter as the first of five characters (A = 10 to Z = 33, no I or O), reaching 339999 `[documentation]` |
| SatNOGS DB | An Alpha-5 TLE for 101095, attributed to Space-Track `[measured]` (one object) |
| AMSAT | TLE bulletins only for satellites catalogued before the change; JSON, XML and KVN in beta in July 2026 `[documentation]` |

A parser written now must accept OMM (the CCSDS Orbit Mean-Elements Message) as primary input and Alpha-5 TLE as legacy, with a catalogue number of up to nine digits `[standard]` ([CCSDS 502.0-B-3][ccsds]). It must also tolerate OMM that lags the standard (CelesTrak's KVN declared version 2.0 against 3.0) `[measured]`, the same set in different bytes (two sources' copies of one AO-7 line differ in a sign character and checksum, both valid) `[derived]`, and the ephemeris-type field, since type 4 sets need SGP4-XP `[documentation]`. Parsers elsewhere have read Alpha-5 as number 0 or dropped such sets silently `[operator report]`; that yields the wrong satellite, an unbounded timing error `[review inference]`.

**Rejecting stale or malformed input.** Checks seen in existing parsers, as options `[review inference]`: bounded length and a fixed grammar; no locale-dependent numbers; a catalogue number matching the selected satellite; the TLE checksum (single-digit errors only; OMM has none); range checks; an epoch neither in the future nor older than the set replaced; a position jump flagged for confirmation. Age thresholds elsewhere run from one day to two weeks `[documentation]`.

**The character-set clash.** Received text is restricted to ASCII letters and digits, comma, period, at sign, space, hyphen, underscore, slash, equals and line feed; any other byte becomes an underscore `[documentation]` ([`docs/security.md`][sec-rx]). Of four samples, a CelesTrak TLE contains a plus sign, and CelesTrak's KVN and CSV contain a colon (ISO epoch) and parentheses (name); the SatNOGS Alpha-5 TLE contains nothing outside the set `[derived]` ([output][fmt-out]). The RS-44 name above adds an ampersand `[derived here]`. A box the operator fills from a web page is local input, outside the rule `[review inference]` ([§1][sw1]). Element text that arrived as a Matrix message would already have those characters replaced, and the TLE checksum, which counts plus (since 1992) and underscore both as zero, would not notice `[derived here]`. Whether corrections should travel through the modem, and in what alphabet, is left open.

## Element sources and their terms

| Source | Automatic fetching | Redistribution | What could go wrong |
| --- | --- | --- | --- |
| CelesTrak | No account. Policy of 15 May 2026 (updated 16 November): one download per update (about two hours; repeats get 403); stop on any non-200 response; repeated errors lead to a firewall block | No licence statement; free by tradition, with charging possible | Many installations on a timer must each obey exactly |
| Space-Track | Personal account; under 30 requests a minute and 300 an hour | Blanket approval for basic elements, with citation | Credentials cannot be embedded |
| SatNOGS DB | Open; no limits stated | CC BY-SA 4.0 | A bundled snapshot stays share-alike inside a CC0 project |
| AMSAT files | No stated limits; daily | "All Rights Reserved", no terms | TLE files omit six-digit objects |
| AMSAT status | One poll per 5 minutes; contact requested in the User-Agent | CC BY 4.0 | Conflicts with sending nothing about the user |

`[documentation]`; last column `[review inference]` ([§4][sw4], [policy][ct-policy]).

All fit manual paste, the one route needing no account, fetch policy or network; the amateur group as CSV was 14.9 kB `[measured]`. Only SatNOGS DB's terms clearly permit bundling `[review inference]`. Age at use adds the user's refresh interval: 0.5–2 days for a daily refresh, 7–8 for a weekly bulletin `[derived]` ([§4][op4]). The build downloads nothing `[documentation]`, so offline is the existing shape.

## Propagators usable from native C++

Two amateur-group orbits need the deep-space branch (AO-10, Es'hail 2), and every row has it; none needs SGP4-XP `[measured]`. Rows are `[documentation]` ([§2][sw2]).

| Implementation | Licence as stated | Version, last change | Validation stated |
| --- | --- | --- | --- |
| Vallado et al. reference code ([AIAA 2006-6753][aiaa]) | No licence; any use (page of 1 July 2022). The [repository][vallado]'s `NOTICE` exempts its C++ SGP4 directory from the "GNU Affero General Public License v3.0" covering the rest | Header 12 March 2020; repository commit 14 December 2026 | The paper's verification set |
| `perturb`; python-sgp4's core (wrappers of it) | "MIT License" | v1.0.0, 3 May 2022 (commit 9 September 2024); 2.27, 3 July 2026 | Tests, no tolerance stated; python-sgp4 says it passes the August 2010 reference tests |
| [`dnwrnr/sgp4`][dnwrnr] | "Apache License 2.0" | v3.0, 26 September 2026 | Test program, no tolerance stated |
| `aholinch/sgp4` | "The Unlicense" | Commit 3 October 2025 | Says based on the CSSI code and tests |
| `Bill-Gray/sat_code` | "MIT License" | Commit 21 October 2026 | Not described |
| libpredict | GNU General Public License, version 2 or later | v2.0.0, 9 December 2017; commit 16 May 2022 | Not described |
| Gpredict `sgpsdp` | "GNU General Public License v2.0" | 2.7, 1 November 2026 | Not described; pre-2006 code line |

**Licence.** The repository is under CC0 1.0 Universal and third-party components keep their licences; it already vendors MIT and BSD-2-Clause code and links FLTK under the LGPL with a static-linking exception `[documentation]` ([`LICENSE`][lic], [§1][sw1]). On the review's reading `[review inference]` ([table][sw-lic]): unrestricted, Unlicense, MIT and BSD code can be vendored with notices; Apache License 2.0 code with its licence text, `NOTICE` and change notices; GPL or Affero code linked in-process puts the distributed binary under those terms; the non-commercial cppOrbitTools Public Edition (22 April 2021) does not fit; SGP4-XP, a per-user binary behind a Space-Track login, could not be bundled on the evidence seen (its licence text was not opened; only third-party descriptions were read). This is one reviewer's reading: the reference code's "no licence" status rests on a web page and a `NOTICE`, not on a licence text.

**Numerical differences.** The 2006 paper finds its corrected code within a few metres of NASA Goddard's and sub-kilometre from the original Report 3 code near Earth, worse in deep space; the GPL family descends from that older line `[documentation]`. WGS-72 constants are the default; WGS-84 changes the ephemeris without improving it `[documentation]`. One kilometre along the track is 0.13 s, or 2.7–25 Hz at 435 MHz `[derived]` ([§3][sw3]). No tolerance is published for `dnwrnr/sgp4`, nothing was built or run, and a from-scratch implementation tested against the public vectors is feasible `[review inference]`.

## From propagator output to a Doppler prediction

Largest one-way error over a pass at 435.1 MHz, in hertz (×0.335 for 145.9 MHz; the shift itself is in [Doppler over a pass](10-doppler-over-a-pass.md)). Moderate is a 21° pass of a 1450 km orbit, severe an overhead pass at 800 km, worst an overhead pass at 400 km `[derived]` ([sensitivity output][sens-out]; circular two-body orbits, one station at 45° N).

| Shortcut or input error | Moderate | Severe | Worst |
| --- | ---: | ---: | ---: |
| Spherical Earth for the station | 82 | 294 | 324 |
| Timing error of 1 s (clock or along-track) | 20 | 89 | 187 |
| Prediction held for 1 s | 20 | 90 | 180 |
| Range rate by backward difference over 1 s | 10 | 45 | 90 |
| Station position wrong by 5 km | 19 | 65 | 65 |
| Timing error of 100 ms | 2.0 | 8.9 | 19 |
| Equation of the equinoxes wrongly applied (1.15 s) | 0.56 | 1.3 | 8.5 |
| UT1−UTC ignored at 0.9 s | 0.44 | 1.0 | 6.7 |
| Station position wrong by 100 m | 0.38 | 1.3 | 1.3 |
| UT1−UTC ignored at 0.1 s (today's value) | 0.05 | 0.11 | 0.74 |
| Range rate by central difference over ±1 s | 0.007 | 0.11 | 0.45 |
| Light time neglected | 0.19 | 0.24 | 0.26 |
| Polar motion neglected | 0.06 | 0.20 | 0.20 |
| Cubic interpolation through 1 s samples | <0.001 | <0.001 | 0.003 |

Against a quarter of the 6.25 Hz spacing (1.5 Hz), the rows from a 100 m position error downwards stay under it in every case; each row above exceeds it at least in the worst case. The large one is the spherical-Earth station position (23.9 km at 45°) `[derived]`. Analytic range rate, as existing trackers use, avoids the difference rows `[documentation]` ([§3][sw3]).

Sources differ for stated reasons. Peak rate is 180 Hz/s here (45° N, ellipsoid), 185 Hz/s in the [theoretical calculation][calc] (40° N) and 201 Hz/s at 435.6 MHz on a spherical, non-rotating Earth ([§2.2][op22]). On UT1−UTC the software review cites a 2022 resolution (limit raised by 2035) and the prediction review a 2026 one (UTC continuous from 20 May 2027; adoption date second-hand) `[standard]` ([§7][op7]); either way 0.9 s is no permanent ceiling.

## Transponder metadata

| Source | Terms | Currency and accuracy |
| --- | --- | --- |
| SatNOGS DB transmitters (band edges, mode, `invert` flag, status) | CC BY-SA 4.0 | Crowd-sourced; AO-7's seven records date from 2019 to 2022 `[measured]` |
| AMSAT linear frequency summary | None stated | 31 October 2026; nine entries, one (CatSat) re-entered a month later `[derived here]` |
| JE9PEL list | "(C) JE9PEL since 1993", no licence | 9 December 2026; one maintainer; flags QO-100 and JO-97 inactive against 72 positive reports in four days `[derived here]` |
| SatPC32 `Doppler.SQF` (frequencies, modes, `NOR` or `REV`, two offsets) | Informal circulation | Depends on the operator |

`[documentation]` unless marked ([§6][sw6], [satellite review §1][sat1]).

The sense flag is wrong or disputed in three records found: RS-44 in a circulated `Doppler.SQF` `[operator report]`, AO-7 mode A in JE9PEL's SatPC32 file, and Ten-Koh 2 between AMSAT and SatNOGS `[documentation]`. A wrong flag reverses tuning `[operator report]`.

## Pass prediction, shared visibility, eclipse and map data

- **Rise, set, closest approach.** PREDICT's stepping method survives in libpredict and Gpredict; libpredict's comments suggest bisection or Brent's method `[documentation]` ([§8][sw8]).
- **Shared visibility.** No documented algorithm was opened; intersecting two stations' above-mask intervals is the obvious construction `[review inference]`. Stations 2,000 km apart at 45° N share about 3.4 windows a day on RS-44 and 1.1 on JO-97 `[derived]` ([§8][sat8]); the longest wait for one satellite is mostly 10–13 hours `[modelled]` ([calculation][calc]).
- **Eclipse.** A low-accuracy Sun suffices: one arcminute moves shadow entry about 0.3 s `[derived]`.
- **Map data.** Natural Earth is public domain, with a coastline of 83 KB at 1:110m and 445 KB at 1:50m as zipped shapefiles; GSHHG 2.3.7 (15 June 2017) is LGPL `[documentation]`. Every frontend, the terminal included, draws from shared code, so a map would be a software-rendered bitmap that degrades to a character grid `[review inference]` ([§9][sw9]).

## User-interface precedents

| Program (version, date) | Shows |
| --- | --- |
| Gpredict 2.7 (1 November 2026) | List, map, polar views; Doppler read-outs, transponder selector |
| SatPC32 12.10 (September 2023) | Map with audibility areas; choosing a satellite sets frequencies and modes |
| SkyRoof 1.60 (24 November 2026) | Pass list, sky view, waterfall with Doppler-following passband edges, nominal and corrected frequencies |
| MacDoppler 2.48; SDR Console | Assisted tuning; world map and satellite list |
| Look4Sat 4.4.9 (11 October 2026) | Pass list, polar view, map with footprint; works offline |

`[documentation]`, from the programs' own pages ([§10][sw10]).

None of the programs shows the quality of its clock; SkyRoof and SatPC32 ask for one-second accuracy `[documentation]` ([§12][sw12], [§2.1][pr21]). Holding 1.5 Hz at 435 MHz needs about 8 ms on the worst pass and 75 ms on the moderate one `[derived]`. The modem reads the system clock and takes its accuracy as an operator declaration `[documentation]` ([context review §5][ctx5]); operating systems can report a synchronisation state and error bound `[documentation]`.

Evidence of what users find confusing is thin: one forum thread each on "inverting" confused with the radio's reverse-tracking setting and on a calibration stored in the wrong field for weeks, plus open Gpredict issues about the tracker fighting the dial and lacking calibration `[operator report]`. Nothing was gathered for MacDoppler, SDR Console or Look4Sat.

## Radio control

The application has none today: no CAT, CI-V, Hamlib or serial-port code `[documentation]` ([context review §8][ctx8]). Options, with the review's licence reading `[review inference]` ([§11][sw11]):

| Option | Licence effect | What could go wrong |
| --- | --- | --- |
| A user-run `rigctld` over TCP | None: no linking (the daemon is GPL, version 2 or later) | A second program with no authentication, listening on all addresses by default; version-sensitive (SkyRoof asks for Hamlib 4.5.5; Hamlib 5 will be incompatible) `[documentation]` |
| Linking Hamlib (4.7.2, 21 June 2026) | LGPL 2.1 or later; static linking brings relinking obligations | An unvendored dependency |
| A small direct CI-V implementation | The project's own code | One radio only |
| No control inside a tone; correction in the audio path | None | One-way shift reaches ±10 kHz at 435.1 MHz `[derived]`, beyond the audio passband, so radio steps between transmissions remain |

The station review establishes what the software review could not: the IC-7100 is a single-receiver, half-duplex radio with no satellite mode `[documentation]` ([summary][ic-sum]; see [station, radio, clock and control](60-station-radio-clock-and-control.md)).

## How the tab would relate to the Console contract

Controls are declared once in [`src/gui/ui_contract.hpp`][uic] and appear in every frontend. A preset is a stored link-command string, after which the selector returns to **Select preset**; controls that cannot apply are shown disabled with a reason, as **RF env.** is `[documentation]` ([§8][ctx8], [`docs/gui-contract.md`][gui-pres]). Setting several rows and showing a row as held both exist; no preset is described that then holds the rows it set.

| Row | Declares today | A satellite would ask |
| --- | --- | --- |
| **RF shift** | One RF translation; no satellite band in its list | Two bands; in a loop through an inverting transponder, reference error scales with their sum `[derived]` |
| **Shift osc.** | Pairwise oscillator class (default IC-7100), setting the carrier-offset radius | Also the translation oscillator, which has no row |
| **Doppler / delay** | Diffuse width and excess delay; 13 options, none for a satellite | A spread declaration; it does not describe the common shift |
| **Fixed Doppler** | One constant radial velocity; stated to be neither precompensation nor tracking | A shift moving at up to 185 Hz/s at 435.1 MHz `[modelled]` ([calculation][calc]) |
| **Tuned RX error**, **Slew override** (developer) | A residual bound after external tuning (to 3,500 Hz); a rate limit (to 1,000 Hz/s) | The residual after prediction; a known trajectory with a small error is not a described case |
| **Clock sync**, **Offset** | Declared timing allowances | Delay of 1.4–15 ms `[modelled]`; a clock bound that also sets δt |
| **FEC Channels** | Both stations agree on the nominal dial, which Doppler correction does not change | A nominal channel per transponder |

What a receiver can do with a residual is in [receiving under residual Doppler](65-receiving-under-residual-doppler.md). Facts with no row today `[documentation]` ([gaps 6, 7, 9, 12][ctx-gaps]): station location; transponder sense; a second frequency; a trajectory; a translation offset; an element set and its age; a time bias; a schedule; a measured, as opposed to declared, clock quality; radio control. This describes the gap and proposes no controls.

## Security

Pasted text is untrusted input here. The link command, the existing pasted object, is parsed without shell expansion or process execution, is bounded (24,576 bytes) and rejects repeated options `[documentation]` ([§8][ctx8]). Received data never chooses a file path, network endpoint or command, and parsers must validate lengths, indices and allocation extents `[documentation]` ([`docs/security.md`][sec-bounds]).

Parsers for this data have had memory-safety bugs elsewhere. Gpredict's `NEWS` records a crash at eccentricity exactly zero (fixed in 2.4, December 2025), a potential buffer overflow in its transponder update (2.5, March 2026), and an out-of-bounds read and null dereference in transponder JSON loading (2.7, November 2026) `[documentation]` ([summary][sw-sum]). In a tab that configures the modem, a wrong sense flag or catalogue number becomes a configuration error (this note's reading).

## What this note does not establish

- Nothing was built or run: no propagator checked against the published vectors, no parser, no radio control, no map; SGP4's cost in C++ was not measured.
- The error table is for circular two-body orbits at one latitude; the licence table is one reviewer's reading.
- Whether CelesTrak's amateur-group TLE address still answers, and whether type-4 sets are distributed.
- RS-44's translation offset and drift (not documented), and how a time bias grows with prediction age (paper behind a login).
- What users find essential: a few threads, nothing for three of six programs.
- Not opened: an Icom CI-V reference, the Gpredict manual, other element mirrors. The reviewers' searches were cut short by a shared limit.

## Open questions

1. Is the paste box only operator input, like a link command, or could it hold text that arrived over the air? That decides whether the received-text alphabet applies.
2. Which correction matters most for which satellite, and can a translation calibration be shared when it contains its author's reference error?
3. Would a time bias be typed, measured by the modem from its own decodes, or both, and what ties it to one element set?
4. Should a selection hold the rows it sets, or set them as a preset does?
5. Where would station position come from, and how would a displayed clock quality relate to the declared **Clock sync** allowance?

[further]: ../../../FURTHER-agents.txt
[lic]: ../../../LICENSE
[uic]: ../../../src/gui/ui_contract.hpp
[sec-rx]: ../../../docs/security.md#received-content-presentation
[sec-bounds]: ../../../docs/security.md#input-bounds-and-host-boundary
[gui-pres]: ../../../docs/gui-contract.md#presentation-and-native-adapters
[calc]: calc/README.md#headline-values
[fmt-out]: reviews/scripts/review-software-and-data-sources-format-checks.out.txt
[sens-out]: reviews/scripts/review-software-and-data-sources-doppler-sensitivity.out.txt
[sw]: reviews/review-software-and-data-sources.md
[sw-sum]: reviews/review-software-and-data-sources.md#summary-of-the-most-important-findings
[sw1]: reviews/review-software-and-data-sources.md#1-repository-context-that-constrains-the-options
[sw2]: reviews/review-software-and-data-sources.md#2-sgp4sdp4-implementations-usable-from-c
[sw-lic]: reviews/review-software-and-data-sources.md#licence-fit-with-cc0-10-universal
[sw3]: reviews/review-software-and-data-sources.md#3-from-propagator-output-to-a-doppler-prediction
[sw4]: reviews/review-software-and-data-sources.md#4-orbital-element-sources-and-their-terms-december-2026
[sw5]: reviews/review-software-and-data-sources.md#5-formats-the-catalogue-number-change-and-safe-parsing
[sw6]: reviews/review-software-and-data-sources.md#6-transponder-metadata
[sw7]: reviews/review-software-and-data-sources.md#7-what-corrections-to-paste-could-be-from-existing-practice
[sw8]: reviews/review-software-and-data-sources.md#8-pass-prediction-and-geometry-algorithms
[sw9]: reviews/review-software-and-data-sources.md#9-world-map-data-and-rendering
[sw10]: reviews/review-software-and-data-sources.md#10-user-interface-precedents
[sw11]: reviews/review-software-and-data-sources.md#11-radio-control-options
[sw12]: reviews/review-software-and-data-sources.md#12-time-knowing-and-showing-the-quality-of-utc
[ctx5]: reviews/review-matrix-modem-repository-context.md#5-timing
[ctx8]: reviews/review-matrix-modem-repository-context.md#8-gui
[ctx-gaps]: reviews/review-matrix-modem-repository-context.md#gaps-and-ambiguities-found
[sat-sum]: reviews/review-linear-transponder-satellites.md#summary-of-the-most-important-findings
[sat1]: reviews/review-linear-transponder-satellites.md#1-how-status-was-established-and-where-sources-disagree
[sat3]: reviews/review-linear-transponder-satellites.md#3-notes-on-each-satellite
[sat7]: reviews/review-linear-transponder-satellites.md#7-what-is-documented-about-translation-error
[sat8]: reviews/review-linear-transponder-satellites.md#8-pass-statistics
[op22]: reviews/review-orbit-prediction-accuracy.md#22-from-kilometres-to-seconds
[op23]: reviews/review-orbit-prediction-accuracy.md#23-planning-ranges-against-element-age
[op4]: reviews/review-orbit-prediction-accuracy.md#4-element-sources-and-cadence
[op6]: reviews/review-orbit-prediction-accuracy.md#6-formats-and-their-limits
[op7]: reviews/review-orbit-prediction-accuracy.md#7-frames-and-time
[rf3]: reviews/review-orbit-refinement-from-measurements.md#3-the-laser-ranging-time-bias
[rf53]: reviews/review-orbit-refinement-from-measurements.md#53-separating-oscillator-behaviour-from-orbital-doppler
[rf9]: reviews/review-orbit-refinement-from-measurements.md#9-decision-directed-refinement-and-shared-corrections
[pr21]: reviews/review-doppler-compensation-practice.md#21-satpc32
[pr61]: reviews/review-doppler-compensation-practice.md#6-accuracy-achieved-in-practice
[pr92]: reviews/review-doppler-compensation-practice.md#92-the-transponders-own-beacon-on-leo-satellites
[ic-sum]: reviews/review-ic7100-and-station-hardware.md#summary
[wood]: https://ilrs.gsfc.nasa.gov/lw13/docs/papers/auto_wood_1m.pdf
[kim]: https://ilrs.gsfc.nasa.gov/2015_Technical_Workshop/docs/papers/P4.1_KimYoungRok_paper.pdf
[ccsds]: https://ccsds.org/Pubs/502x0b3e1.pdf
[ct-policy]: https://celestrak.org/usage-policy.php
[aiaa]: https://celestrak.org/publications/AIAA/2006-6753/AIAA-2006-6753-Rev3.pdf
[vallado]: https://github.com/CelesTrak/fundamentals-of-astrodynamics
[dnwrnr]: https://github.com/dnwrnr/sgp4

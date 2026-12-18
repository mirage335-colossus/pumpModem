# Review: software building blocks and data sources for an in-application satellite tab

17 December 2026 (page fetches ran into 18 December UTC). Scope: orbit
propagators and their licences, element and transponder data sources and their
terms, data formats, map data, pass and coverage computations, user-interface
precedents, radio control and time quality, for a satellite tab inside a native
C++ modem application that must work offline once data has been pasted in. This
is a survey of options with caveats, not a design, and it contains no
application code.

How the search was done: 7 web searches succeeded before the session's shared
search allowance ran out; everything after that came from direct fetches of
known primary addresses: about 75 pages, about 55 raw source, licence and data
files read directly, and 2 PDFs converted to text (the AIAA 2006-6753 Rev 3
paper and CCSDS 502.0-B-3). Repository files were read locally, read-only.
"Opened" in the source list means the relevant part was read; where a page was
read only through the fetch tool's extract and not as raw text, the entry says
"extract". Two stdlib scripts reproduce every number marked `[derived]`:
`scripts/review-software-and-data-sources-doppler-sensitivity.py` and
`scripts/review-software-and-data-sources-format-checks.py`, each with an
`.out.txt`.

Nothing here is legal advice; licence statements are a reading of the licence
files and project pages cited.

## Summary of the most important findings

1. **The element-set format changed under everyone's feet in 2026.** The
   public catalogue left five digits on 11 July 2026 (first object 100000),
   after 69999, because the 70000 to 99999 blocks were already reserved
   `[documentation]` (CelesTrak notices, ANS-200 of 19 July 2026, KeepTrack
   article of 16 July 2026). On 17 December 2026 the CelesTrak amateur group
   held 97 objects, 3 of them numbered 100000 or above, including two with
   OSCAR designations (AO-129 and AO-130) `[measured]` (one download). CelesTrak
   returned HTTP 404 for one of them in TLE format and a normal OMM in KVN
   format `[measured]` (one object, one query each). SatNOGS DB served the same
   object as an Alpha-5 TLE attributed to Space-Track `[measured]` (one object).
   A parser written now therefore needs OMM (KVN, CSV, XML or JSON) as the
   primary input and TLE with Alpha-5 as a legacy input, and an integer
   catalogue number of up to nine digits `[standard]` (CCSDS 502.0-B-3).
2. **A permissively usable, validated C++ SGP4/SDP4 exists in several forms.**
   The reference code of Vallado, Crawford, Hujsak and Kelso carries no licence
   and may be used for any purpose according to its distribution page, and its
   C++ SGP4 directory is expressly exempted from the AGPL that now covers the
   rest of Vallado's repository `[documentation]`. `dnwrnr/sgp4` (Apache
   License 2.0, v3.0 of 26 September 2026, last changed November 2026) and
   `perturb` (MIT License, last changed September 2024) are separate C++
   packagings `[documentation]`. The GPL family (libpredict,
   Gpredict's `sgpsdp`) descends from the pre-2006 Spacetrack Report 3 code
   line, which the 2006 paper shows differing from the corrected code by up to
   sub-kilometre amounts near Earth and more in deep space `[documentation]`.
3. **Implementation shortcuts matter more than the fine points of Earth
   orientation.** For a one-way 435 MHz link, treating geodetic latitude as
   geocentric (spherical Earth) costs 82 to 324 Hz, a backward range
   difference over one second costs 10 to 90 Hz, and holding the prediction
   for one second costs 20 to 180 Hz, while neglecting polar motion costs 0.06
   to 0.20 Hz, neglecting light time 0.19 to 0.26 Hz, and ignoring the present
   UT1−UTC of −0.10 s costs 0.05 to 0.74 Hz `[derived]` (script; circular
   orbits at 400, 800 and 1450 km, station at 45° N; range is low pass of the
   highest orbit to overhead pass of the lowest).
4. **Clock quality is a first-order input.** A time error of 10 ms shifts the
   435 MHz prediction by 0.2 to 1.9 Hz at the worst instant of a pass, 100 ms
   by 2 to 19 Hz, and 1 s by 20 to 187 Hz `[derived]`. One existing tracker's
   manual asks only for one-second accuracy `[documentation]` (SkyRoof 1.60),
   which is not enough for hertz-level open-loop work at 70 cm.
5. **Per-satellite frequency calibration is established practice and is of
   kilohertz size.** SatPC32 stores calibrated uplink and downlink frequencies
   in `Doppler.SQF`, operators circulate those files, SkyRoof stores a manual
   correction per satellite, and Gpredict has had an open request for the same
   since June 2018 `[documentation]`, `[operator report]`. One circulated file
   implies translation sums 1.5 kHz and 1.7 kHz above nominal for FO-29 and
   AO-7 Mode B `[derived]` (one operator, one file, 2018). A calibration made
   on one radio includes that radio's own error `[operator report]`.
6. **Data terms differ sharply.** CelesTrak allows unauthenticated access but
   enforces one download per data update and blocks clients that ignore error
   codes (policy of 15 May 2026, updated 16 November 2026) `[documentation]`.
   Space-Track needs a personal account but gives blanket approval to
   redistribute basic elements with citation `[documentation]`. SatNOGS DB is
   open and CC BY-SA 4.0 `[documentation]`. AMSAT's files carry an "All Rights
   Reserved" footer and no stated terms `[documentation]`. For an
   offline-first application all of them fit manual paste; only SatNOGS DB
   states terms that clearly permit bundling, with share-alike attached.
7. **Parsers for this data are a demonstrated bug surface.** Gpredict fixed a
   potential buffer overflow in its transponder update (2.5, March 2026), an
   out-of-bounds read and null dereference in transponder JSON loading and a
   misread mean-motion field (2.7, November 2026), and a crash at eccentricity
   exactly zero (2.4, December 2025) `[documentation]` (Gpredict `NEWS`).

## 1. Repository context that constrains the options

- The repository licence is **CC0 1.0 Universal**, with the note that
  third-party components keep their own licences `[documentation]`
  (`LICENSE`, opened).
- The native GUI statically links FLTK 1.4.5 under the LGPL with FLTK's
  static-linking exceptions; OpenGL, Cairo, Pango, SVG loading and printing are
  disabled in the build `[documentation]` (`third_party/FLTK-SOURCE.md`).
  Other vendored components are under MIT and BSD-2-Clause terms, and CMake
  downloads nothing `[documentation]` (`third_party/README.md`).
- One shared `Application` serves several frontends: FLTK, Rev, a terminal
  (ncurses) frontend that samples plots into coloured ASCII, an SDL2
  framebuffer frontend and an HTML desktop. New views are built from record
  cells, generic document nodes and bitmap producers, with no per-toolkit code
  `[documentation]` (`docs/gui-architecture.md`, `docs/frontend-interfaces.md`).
  A world map would therefore most naturally be a software-rendered bitmap
  from shared code, and it must degrade to a character grid
  `[review inference]`.
- The application does not use received data to choose a file path, network
  endpoint or command, and restricts received text to ASCII letters and
  digits, comma, period, at sign, space, hyphen, underscore, slash, equals and
  line feed `[documentation]` (`docs/security.md`). Of the element formats
  sampled, a CelesTrak TLE contains a plus sign and CelesTrak OMM KVN and CSV
  contain a colon (in the ISO epoch) and parentheses (in names), all outside
  that set `[derived]` (format-checks script, four samples). This matters only
  if element sets were ever to arrive through the modem's own received-text
  path; a local paste box is local input.
- No radio-control code was found under `src/`; the only Icom reference is an
  oscillator preset for the IC-7100 `[documentation]` (repository search,
  17 December 2026).
- The project rule that intensive signal processing stays in the native
  application and that no Python or helper process owns modem algorithms
  `[documentation]` (`AGENTS.md`) bears on propagator choice: an in-process
  C or C++ propagator fits; a Java library or a helper daemon does not fit the
  signal path `[review inference]`.

## 2. SGP4/SDP4 implementations usable from C++

Two orbits in the CelesTrak amateur group need the deep-space branch (period
of 225 minutes or more): AO-10 (2.06 rev/day, eccentricity 0.596) and
Es'hail 2 (1.00 rev/day) `[measured]` (one download, 17 December 2026). Every
object in that download had `EPHEMERIS_TYPE` 0 `[measured]`, so none needs
SGP4-XP.

| Implementation | Language | Licence as stated | Version and date | Deep space | Validation evidence | Caveats |
| --- | --- | --- | --- | --- | --- | --- |
| Vallado et al. reference code (AIAA 2006-6753) | C++ (also other languages) | No licence; usable for any purpose, personal or commercial, with a request for citation (CelesTrak FAQ, page of 1 July 2022). In `CelesTrak/fundamentals-of-astrodynamics`, `NOTICE` keeps `software/cpp/SGP4/` on those unrestricted terms; the rest is "GNU Affero General Public License v3.0" `[documentation]` | Source header's last change 12 March 2020 (catalogue number as string for Alpha-5 or nine digits); python-sgp4 says it builds the 9 May 2023 release; README notes a 29 August 2024 check for XP data; repository last commit 14 December 2026 `[documentation]` | Yes | The paper's own verification set, grouped by effect, including deep-space, resonant and decaying cases `[documentation]` | README says a full C++ update is planned and that C++'s long-term role in the repository is uncertain `[documentation]`. Default constants are WGS-72 `[documentation]` |
| `dnwrnr/sgp4` (libsgp4) | C++17, CMake | "Apache License 2.0" `[documentation]` (GitHub licence field) | v3.0, 26 September 2026 (release note: merge of a branch named alpha; the current parser decodes Alpha-5); last commit 2 November 2026 `[documentation]` | Yes (`Period() >= 225` selects it) `[documentation]` | README lists a `runtest` program checked against `SGP4-VER.TLE`; no tolerance stated `[documentation]` | TLE parser checks length, line numbers, digits and matching numbers but contains no checksum test `[documentation]` (source read). Includes a CelesTrak CSV loader, geodetic observer, range rate and a solar position class `[documentation]` |
| python-sgp4 C++ core | C++ wrapped for Python | "MIT License" for the package; the core is Vallado's code `[documentation]` | 2.27, 3 July 2026 `[documentation]` | Yes | States it passes the tests of the August 2010 reference release; pure-Python fallback agrees within 0.1 mm `[documentation]` | For a C++ application the useful part is Vallado's code itself. OMM support is labelled experimental; Alpha-5 limited to 339999 `[documentation]` |
| `perturb` | C++11 wrapper of Vallado's code | "MIT License" `[documentation]` | v1.0.0, 3 May 2022; last commit 9 September 2024 `[documentation]` | Yes (inherits) | README says tests and CI exist; no tolerance stated `[documentation]` | No heap, exceptions or RTTI; no frame conversions; output in TEME `[documentation]` |
| libpredict | C | GNU General Public License, version 2 or any later version `[documentation]` (README) | v2.0.0, 9 December 2017; last commit 16 May 2022 `[documentation]` | Yes (SDP4; squint angle for SDP4 objects) | Not described `[documentation]` | Derived from KD2BD's PREDICT; has Doppler, AOS/LOS, maximum elevation, Sun, Moon and eclipse flags `[documentation]` |
| Gpredict `sgpsdp` | C | "GNU General Public License v2.0" `[documentation]` (GitHub licence field) | Gpredict 2.7, 1 November 2026 `[documentation]` | Yes | Not described | File header: Kelso's Pascal unit version 1.50 of 3 September 1992, ported to C by Kyriazis on 10 April 2001 `[documentation]`; that is the pre-2006 code line. Alpha-5 support is on the development branch for 2.8 only `[documentation]` |
| cppOrbitTools (Public Edition) | C++ | Free of charge for non-commercial applications only; commercial use needs a paid edition `[documentation]` | Archive updated 22 April 2021 `[documentation]` | Yes | Not described | The 2006 corrections, WGS-84 and Earth-fixed coordinates exist only in paid editions `[documentation]` |
| `Bill-Gray/sat_code` | C/C++ | "MIT License" `[documentation]` | Last commit 21 October 2026 `[documentation]` | Yes (SDP4, SDP8) | Not described | Descends from Kyriazis's port; depends on the author's `lunar` library `[documentation]` |
| `aholinch/sgp4` | C, C++ and others | "The Unlicense" `[documentation]` | Last commit 3 October 2025 `[documentation]` | Yes | Says it is based on the CSSI code and its test cases `[documentation]` | Author declines pull requests `[documentation]` |
| satellite.js (comparison) | JavaScript/TypeScript | "MIT License" `[documentation]` | 7.2.0, 11 November 2026 `[documentation]` | Yes | Follows python-sgp4 closely by design `[documentation]` | Recommends OMM JSON for new applications; has Doppler-factor and shadow helpers `[documentation]` |
| Orekit (comparison) | Java | "Apache License 2.0" `[documentation]` | 14.0, 9 December 2026 `[documentation]` | Yes (TLE-based propagation) | Not examined | Needs a Java runtime, so it is not an in-process option for this application `[review inference]` |
| SGP4-XP (US Space Force) | Binary libraries with wrappers | Obtained by each user from Space-Track after login and acceptance of a licence; a licence file is checked at run time `[documentation]` (third-party README; the licence text itself was not opened) | Sgp4Prop 8.3 and 9.0 mentioned `[documentation]` | Yes (aimed at high orbits) | Not examined | Needed only for element sets of ephemeris type 4 `[standard]` (CCSDS 502.0-B-3 note); ordinary SGP4 cannot propagate XP data `[documentation]` (Vallado README) |

### Numerical differences between code lines

- The 2006 paper compares its corrected code with the NASA Goddard code:
  differences are usually a few metres and appear in resonant orbits (718 and
  1436 minute periods) when stepping backwards in time; against the original
  Report 3 code, near-Earth agreement is sub-kilometre and deep-space
  agreement is worse `[documentation]` (AIAA 2006-6753 Rev 3, section on
  full-catalogue comparisons, opened as text).
- The same paper documents specific faults in older code: an incomplete
  Kepler-equation fix, the "Lyddane" quadrant bug and choice, negative
  inclination and integrator direction problems, each tied to named test
  satellites `[documentation]`.
- Constants: the paper uses WGS-72 by default because the element sets are
  believed to be generated with it; switching to WGS-84 changes the ephemeris
  without improving accuracy `[documentation]`. python-sgp4 repeats this
  advice `[documentation]`.
- Skyfield's documentation warns that different implementations may not agree
  and says it uses the corrected version `[documentation]`.
- No published comparison was found in this pass between the current
  `dnwrnr/sgp4` and the reference vectors with a stated tolerance.

### Licence fit with CC0 1.0 Universal

| Component licence | Fit with a CC0 project that ships a binary | Label |
| --- | --- | --- |
| Unrestricted (Vallado SGP4), The Unlicense, MIT License, BSD | Can be vendored like the existing MIT and BSD components; notices retained | `[review inference]` |
| Apache License 2.0 | Can be vendored; licence text, `NOTICE` and change notices must be carried | `[review inference]` |
| LGPL 2.1 or later (Hamlib library) | Possible as a dynamically linked system library; static linking brings relinking obligations; adds a non-vendored dependency | `[review inference]` |
| GPL 2.0 or later (libpredict, Gpredict code) | Linking in-process puts the distributed binary under GPL terms, which changes the project's distribution posture | `[review inference]` |
| GNU Affero General Public License v3.0 (Vallado's non-SGP4 code, SkyRoof) | As GPL, with the network clause | `[review inference]` |
| Non-commercial only (cppOrbitTools Public Edition) | Not compatible with unrestricted redistribution | `[review inference]` |
| Per-user licensed binary (SGP4-XP) | Cannot be bundled on the evidence seen; each user would obtain it | `[review inference]` |

Better options may exist: a from-scratch implementation tested against the
published vectors is feasible because the test set is public, and Vallado's
repository may publish an updated C++ version.

## 3. From propagator output to a Doppler prediction

### Frame conversion

- SGP4 outputs position and velocity in the "true equator, mean equinox"
  (TEME) frame, which has no official definition `[documentation]` (AIAA
  2006-6753 Rev 3; CelesTrak FAQ). CCSDS 502.0-B-3 restricts TEME to OMMs
  based on two-line elements and prefers TEME of date `[standard]`.
- The paper's recommended route is one rotation about the pole by Greenwich
  mean sidereal time (1982 model, argument UT1) to the pseudo-Earth-fixed
  frame, then polar motion if wanted. It notes that polar motion has
  historically been neglected for general-perturbations work and that the
  error from using UTC in place of UT1 is within the uncertainty of the
  theory `[documentation]`.
- Using apparent instead of mean sidereal time adds the equation of the
  equinoxes, at most about 1.1 s of time `[documentation]` (US Naval
  Observatory sidereal-time page, extract). That is a mistake, not a
  simplification, and is sized below.
- UT1−UTC was −0.10 s on 17 December 2026, polar motion x = 0.09″ and
  y = 0.34″, TAI−UTC 37 s, and no leap second is scheduled for the end of
  December 2026 `[measured]` (IERS Bulletin A, volume XXXIX number 51, read
  directly). The General Conference on Weights and Measures decided in 2022
  that the permitted UT1−UTC will be increased in or before 2035
  `[standard]` (CGPM 2022 Resolution 4, extract), so "UT1 is within 0.9 s of
  UTC" is not a permanent bound.

### Station position

- Kelso's worked example gives a 22.8 km position error and a 3.17° pointing
  error from assuming a spherical Earth at mid latitude, and states the
  geodetic to geocentric latitude difference as at most about 0.2°
  `[documentation]` (Orbital Coordinate Systems, Part III, 1996, extract).
  The script finds 23.9 km at 45° `[derived]`.
- Gpredict's observer code uses the WGS-72 spheroid with flattening and adds
  the station's rotational velocity `[documentation]` (source read);
  `dnwrnr/sgp4` likewise accounts for flattening `[documentation]`.

### Sizes of the error from each shortcut

One-way Doppler, largest difference over the visible part of the pass, in
hertz at 145.9 MHz / 435.1 MHz `[derived]` (sensitivity script; circular
two-body orbits, not SGP4; station at 45° N; values scale with carrier
frequency). "Moderate" is a 21° pass of a 1450 km orbit, "severe" an overhead
pass at 800 km, "worst" an overhead pass at 400 km.

| Quantity or shortcut | Moderate | Severe | Worst case |
| --- | --- | --- | --- |
| Peak Doppler | 2334 / 6959 | 3257 / 9714 | 3368 / 10043 |
| Peak Doppler rate, Hz/s | 6.8 / 20.2 | 30.3 / 90.3 | 60.4 / 180.0 |
| Peak second derivative, Hz/s² | 0.014 / 0.041 | 0.23 / 0.68 | 0.90 / 2.69 |
| Time or along-track error 10 ms | 0.07 / 0.20 | 0.30 / 0.89 | 0.63 / 1.87 |
| Time or along-track error 100 ms | 0.68 / 2.0 | 3.0 / 8.9 | 6.3 / 18.7 |
| Time or along-track error 1 s | 6.8 / 20.2 | 29.9 / 89.1 | 62.8 / 187.4 |
| UT1−UTC ignored at 0.1 s (today's size) | 0.02 / 0.05 | 0.04 / 0.11 | 0.25 / 0.74 |
| UT1−UTC ignored at 0.9 s | 0.15 / 0.44 | 0.35 / 1.03 | 2.2 / 6.7 |
| Equation of the equinoxes wrongly applied (1.15 s) | 0.19 / 0.56 | 0.44 / 1.32 | 2.9 / 8.5 |
| Polar motion neglected (0.5″, 15.5 m) | 0.02 / 0.06 | 0.07 / 0.20 | 0.07 / 0.20 |
| Station position wrong by 100 m | 0.13 / 0.38 | 0.44 / 1.30 | 0.44 / 1.31 |
| Station position wrong by 1 km | 1.3 / 3.8 | 4.4 / 13.0 | 4.4 / 13.1 |
| Station position wrong by 5 km | 6.3 / 18.8 | 21.8 / 65.1 | 21.9 / 65.4 |
| Station height wrong by 100 m | 0.04 / 0.12 | 0.19 / 0.57 | 0.35 / 1.05 |
| Spherical Earth for the station | 27.5 / 82.1 | 98.6 / 294 | 108.5 / 324 |
| Light time neglected | 0.06 / 0.19 | 0.08 / 0.24 | 0.09 / 0.26 |
| Range rate by central difference, ±1 s | 0.002 / 0.007 | 0.04 / 0.11 | 0.15 / 0.45 |
| Range rate by backward difference, 1 s | 3.4 / 10.1 | 15.1 / 45.1 | 30.2 / 90.0 |
| Prediction held for 0.1 s | 0.68 / 2.0 | 3.0 / 9.0 | 6.0 / 18.0 |
| Prediction held for 1 s | 6.8 / 20.2 | 30.3 / 90.3 | 60.4 / 180.0 |
| Linear interpolation of 1 s samples | 0.002 / 0.005 | 0.03 / 0.09 | 0.11 / 0.34 |
| Linear interpolation of 5 s samples | 0.04 / 0.13 | 0.72 / 2.1 | 2.8 / 8.4 |
| Cubic through 1 s samples | below 0.001 | below 0.001 | 0.001 / 0.003 |
| Cubic through 10 s samples | 0.002 / 0.005 | 0.11 / 0.34 | 0.94 / 2.8 |
| Cubic through 30 s samples | 0.05 / 0.14 | 3.5 / 10.4 | 33.5 / 99.9 |

Readings of the table `[review inference]`:

- **Station coordinates.** A six-character grid locator is not enough for
  hertz-level work at 70 cm; 100 m of horizontal error is already about 1 Hz
  on a high pass. A WGS-84 geodetic position with height is needed.
- **Earth orientation.** At today's UT1−UTC the effect is below 1 Hz at
  435 MHz; polar motion is below 0.25 Hz. Both are far smaller than a
  kilometre of along-track orbit error, which at 7.5 km/s equals about 0.13 s
  and therefore 2.7 to 25 Hz at 435 MHz `[derived]` (0.13 s times the rate
  row). Skyfield's manual, quoting the 2006 report, puts element-set accuracy
  at about a kilometre at epoch, degrading quickly `[documentation]`
  (second-hand for the report's wording).
- **Range rate.** Gpredict, libpredict and `dnwrnr/sgp4` all form range rate
  analytically as the relative velocity projected on the line of sight
  `[documentation]` (sources read). A central difference over ±1 s is within
  0.5 Hz at 435 MHz; a backward difference lags by half its step and is not
  usable.
- **Light time.** One-way neglect is 0.2 to 0.3 Hz at 435 MHz and under
  0.1 Hz at 146 MHz. It matters only if the target is sub-hertz; it is the
  same size as evaluating an uplink pre-correction at transmit time rather
  than at arrival time at the satellite. Skyfield's manual calls the
  correction unnecessary for position work and reports a 0.087 km change in
  its example `[documentation]`.
- **Second-order terms.** Transverse Doppler is about 3 parts in 10¹⁰
  (0.14 Hz at 435 MHz) and the gravitational term smaller `[derived]`; both
  are near constant over a pass and would be absorbed by a frequency
  calibration.
- **Evaluation rate.** Stepped tuning is the dominant self-inflicted error:
  even a 100 ms update leaves 2 to 18 Hz steps at 435 MHz. One prediction per
  second with cubic interpolation, or direct evaluation at the correction
  rate, keeps interpolation error below 0.01 Hz; one per ten seconds with a
  cubic keeps it below 3 Hz. Within a single 160 ms tone the uncorrected
  drift at the worst instant is 180 Hz/s × 0.16 s ≈ 29 Hz at 435 MHz
  `[derived]`, several tone spacings of 6.25 Hz, so the correction has to be
  continuous in phase, not a sequence of retunes.
- For comparison, SkyRoof sends radio commands every 100 ms by default
  `[documentation]`, Gpredict's cycle is user-set between 10 ms and 30 s
  `[documentation]` (source read), and SatPC32 recomputes in one-second steps
  `[documentation]`.

## 4. Orbital element sources and their terms (December 2026)

| Source | Access | Automatic-fetch terms | Redistribution terms | Formats | Fit |
| --- | --- | --- | --- | --- | --- |
| CelesTrak GP | No account | Usage policy written 15 May 2026, updated 16 November 2026: download once per update (GP updates every 2 hours), request compression, prefer CSV, stop on any non-200 response and tell a human, wait 15 minutes after 500 or 503; repeated ignored errors lead to the firewall `[documentation]`. Since 26 March 2026 a repeat request inside one update cycle receives 403 `[documentation]` | No copyright or licence statement; the policy says the data have traditionally been free to all and that charging may become necessary if usage cannot be managed `[documentation]` | CSV (default since 9 May 2026), OMM XML, KVN, JSON; TLE, 3LE, 2LE only for five-digit numbers `[documentation]` | Manual paste of a few satellites is light use. Automatic fetching by many installations would have to implement the policy exactly `[review inference]` |
| CelesTrak SupGP | No account | Same policy; 2-hour minimum `[documentation]` | As above | Same | Fitted forward from operator ephemerides and from laser-ranging predictions; several sets per object. Source groups listed include ISS, GPS, SpaceX and CPF, not amateur satellites generally `[documentation]` |
| Space-Track | Personal account; agreement current as of 1 August 2019 `[documentation]` | Under 30 requests a minute and 300 an hour; GP once an hour at an off-peak minute `[documentation]` | No transfer without approval, but blanket approval for basic data (TLE or OMM, catalogue, decay) with citation `[documentation]` | OMM XML, KVN, JSON, CSV, HTML; TLE and 3LE with Alpha-5 `[documentation]` | Credentials are personal, so an application cannot embed them; suits manual paste `[review inference]` |
| AMSAT | No account | No stated limits for the files `[documentation]` | Site footer "All Rights Reserved"; no terms stated `[documentation]` | Daily bulletin and bare TLE (`dailytle.txt`), updated at least every 24 hours; JSON, XML and KVN in beta on a test server in July 2026 with a move to the main server planned; TLE bulletins continue only for satellites catalogued before the rollover `[documentation]` (resources page, ANS-200) | Manual paste; the older `nasabare.txt` address is still Gpredict's default but its state was not tested `[documentation]` |
| SatNOGS DB | Open API `[documentation]`; a wiki statement that some functions need a key was seen only in a search extract (second-hand) | No rate limits stated `[documentation]` | CC BY-SA 4.0 `[documentation]` | JSON; `tle` endpoint returns three lines per object with a source field `[measured]` | Bundling a snapshot is permitted with attribution and share-alike; the snapshot stays CC BY-SA inside a CC0 project `[review inference]` |
| AMSAT status API (activity reports, not elements) | Open, v1.5 | Poll at most every 5 minutes; descriptive User-Agent with contact requested `[documentation]` | CC BY 4.0 with a stated credit line `[documentation]` | JSON | The contact request conflicts with sending nothing about the user; manual or user-configured only `[review inference]` |

Details worth keeping:

- CelesTrak query forms: `gp.php?{CATNR|INTDES|GROUP|NAME|SPECIAL}=…&FORMAT=…`,
  with `CATNR` accepting one to nine digits; relevant groups are `amateur`,
  `satnogs` and `cubesat` `[documentation]`.
- CelesTrak's FAQ addendum (updated 26 March 2026) adds numbers the policy
  page omits: 50 redirect, forbidden or not-found errors within two hours can
  put an address behind the firewall, and usage of 100 MB a day is flagged
  `[documentation]`. The amateur group in CSV was 14.9 kB uncompressed
  `[measured]` (one download).
- Currency: in the one amateur-group download the element epochs were 0.13 to
  2.57 days old, median 0.48 days `[measured]` (97 objects, one download).
- Names are not a safe key: CelesTrak lists RS-44 as "RS-44 & BREEZE-KM R/B"
  and SatNOGS lists AO-7 as "OSCAR 7" `[measured]`. The catalogue number is
  the only common key `[review inference]`.
- The same element set can differ textually between sources: the CelesTrak and
  SatNOGS copies of the AO-7 line 1 differ in the sign character of the unused
  second-derivative field and hence in checksum, and both pass the checksum
  `[derived]` (format-checks script).
- CelesTrak's CSV carried eight decimal places of eccentricity for 58 of 97
  objects, one more than a TLE can hold `[measured]`, so CSV and TLE are not
  interchangeable byte for byte.
- Skyfield's manual suggests re-downloading after about a week and treats
  elements as useful for roughly two weeks either side of epoch
  `[documentation]`; AMSAT says weekly updates suit most amateur satellites
  but not the ISS `[documentation]`; SkyRoof says weekly is not enough for
  manoeuvring satellites and fetches daily `[documentation]`.
- Not examined: N2YO, R4UAB, other public TLE mirrors and visual-observer
  element sources.

## 5. Formats, the catalogue-number change, and safe parsing

### What exists

- **TLE and 3LE.** Two 69-character lines, optionally preceded by a name line
  of up to 24 characters; columns as in CelesTrak's format page (page of
  1 July 2022); checksum modulo 10 in column 69 where digits count their
  value, a minus sign counts 1 and everything else 0 `[documentation]`. The
  plus sign was historically ambiguous (2 in old NASA documents, 0 by NORAD
  convention since 1992) `[documentation]`. The two-digit epoch year needs a
  pivot rule that the 2006 paper describes as varying between
  implementations `[documentation]`.
- **Alpha-5.** Space-Track's stopgap: the first character of the five-character
  number becomes a letter, A = 10 to Z = 33 with I and O skipped, covering
  100000 to 339999 `[documentation]`; the checksum is unaffected because
  letters count 0 `[derived]`. Space-Track's documentation contradicts itself
  on whether six-digit objects are served as TLE `[documentation]`; SatNOGS DB
  did serve one on 17 December 2026 with Space-Track named as its source
  `[measured]`. CelesTrak's FAQ rejects the scheme and its server returned
  "No GP data found" `[measured]`. A JE9PEL-hosted note says both services
  offer Alpha-5 `[operator report]`, which the measurement contradicts for
  CelesTrak.
- **CCSDS OMM.** CCSDS 502.0-B-3 (Issue 3, April 2023) defines the Orbit Mean-
  Elements Message in KVN and XML; `NORAD_CAT_ID` is an integer of up to nine
  digits; `MEAN_ELEMENT_THEORY` may be SGP, SGP4, SGP4-XP, DSST or USM;
  `REF_FRAME` must be TEME for TLE-based messages; the Blue Book version is
  3.0 `[standard]`. CelesTrak's KVN output on 17 December 2026 declared
  version 2.0 with empty creation date and originator `[measured]`.
- **JSON and CSV.** CelesTrak's JSON and CSV use the OMM keywords but are not
  part of the standard; redundant fixed fields are omitted `[documentation]`.
  The CSV header seen had 17 columns: `OBJECT_NAME, OBJECT_ID, EPOCH,
  MEAN_MOTION, ECCENTRICITY, INCLINATION, RA_OF_ASC_NODE, ARG_OF_PERICENTER,
  MEAN_ANOMALY, EPHEMERIS_TYPE, CLASSIFICATION_TYPE, NORAD_CAT_ID,
  ELEMENT_SET_NO, REV_AT_EPOCH, BSTAR, MEAN_MOTION_DOT, MEAN_MOTION_DDOT`
  `[measured]`.
- The standard warns that mean-motion derivative fields taken from a TLE carry
  the TLE's factors of 2 and 6 `[standard]`; SGP4 itself does not use those
  two fields `[review inference]`.

### What other software did about the change

- SatPC32 12.10 (September 2023) added CSV, KVN and XML element files
  `[documentation]`. MacDoppler 2.48 imports CelesTrak and AMSAT JSON OMM and
  its 2.49 beta converts Alpha-5 on TLE import `[documentation]` (extract).
  python-sgp4 reads Alpha-5 and OMM `[documentation]`. `dnwrnr/sgp4` 3.0
  decodes Alpha-5 and reads CelesTrak CSV `[documentation]`.
- Gpredict 2.7 still ships TLE-only default addresses and reads the number
  field as a plain number; Alpha-5 decoding is on the development branch
  `[documentation]`. The JE9PEL-hosted note says earlier Gpredict decoded
  Alpha-5 numbers as zero `[operator report]`.

### Options for rejecting stale or malformed input

All `[review inference]` unless marked; these are checks seen in the sources,
collected, not a design.

- Treat the pasted text as untrusted: bounded length, ASCII only, a fixed
  grammar per format, no locale-dependent number parsing, no use of names as
  identifiers or paths.
- Structural checks that existing parsers apply: line length and line numbers,
  equal catalogue numbers on both lines, digits only where digits belong
  (`dnwrnr/sgp4`), checksum (Gpredict, python-sgp4's optional
  `verify_checksum`) `[documentation]`. The checksum catches single-digit
  errors only and is absent from OMM.
- Range checks before propagation: inclination 0 to 180°, eccentricity in
  [0, 1), positive mean motion; CelesTrak applies such checks before
  publishing `[documentation]` (paper footnote). After initialisation, the
  reference code's error codes report eccentricity out of range, negative mean
  motion or semi-latus rectum, and decay `[documentation]` (python-sgp4).
- Identity check: the catalogue number in the pasted set should equal the
  selected satellite's.
- Epoch plausibility: not in the future beyond a small allowance, not older
  than the set it replaces, and flagged by age (thresholds seen in other
  software range from one day to two weeks, see section 4).
- Continuity check: compare the new set's position with the old set's at the
  present time and flag a large jump for confirmation.
- Refuse ephemeris type 4 unless an XP propagator is present
  `[documentation]` (Vallado README's check).

## 6. Transponder metadata

| Source | What a record holds | Licence or terms | Currency evidence | Caveats |
| --- | --- | --- | --- | --- |
| SatNOGS DB transmitters | 30 fields seen, including `uuid`, `description`, `alive`, `type` (Transmitter or Transponder), `uplink_low/high`, `downlink_low/high`, drift fields, `mode`, `uplink_mode`, `invert`, `baud`, `norad_cat_id`, `status`, `updated`, `citation`, `service`, coordination fields, `unconfirmed` `[measured]` (AO-7, 7 records) | CC BY-SA 4.0 `[documentation]` | AO-7 records last updated between 2019 and 2022 `[measured]` | Crowd-sourced; nominal integer hertz; units of the drift fields not verified here; an invert flag that is wrong reverses tuning `[operator report]` (2020 forum thread) |
| AMSAT linear satellite frequency summary | Uplink and downlink passbands, inverting or not, beacon, notes | None stated | Page updated 31 October 2026 `[documentation]` | Nine linear entries seen; human-readable only |
| JE9PEL list | Name, catalogue number, uplink, downlink, beacon, mode, callsign, status code | "(C) JE9PEL since 1993"; no licence `[documentation]` | CSV updated 9 December 2026 `[documentation]` | One maintainer; not redistributable without permission `[review inference]` |
| Gpredict `.trsp` | Key file per satellite with `UP_LOW`, `UP_HIGH`, `DOWN_LOW`, `DOWN_HIGH`, `INVERT`, `MODE`, `BAUD` `[documentation]` (source read) | Follows SatNOGS data | Regenerated from SatNOGS DB | No calibration field |
| SatPC32 `Doppler.SQF` | One comma-separated line per satellite and mode: name, downlink kHz, uplink kHz, downlink mode, uplink mode, NOR or REV, two offset fields, comment `[documentation]` (gist; list posts) | Informal circulation | Depends on the operator | A circulated file had a wrong NOR/REV entry for RS-44 `[operator report]` (list post opened), and for CAS-4 according to a search extract (second-hand); the two offset fields were described as converter and transverter offsets in a list post seen only through a search extract (second-hand) |

- The AMSAT summary's nine linear entries on 31 October 2026: AO-7 Mode A
  (145.850 to 145.950 up, 29.400 to 29.500 down, non-inverting) and Mode B
  (432.125 to 432.175 up, 145.925 to 145.975 down, inverting), AO-73, CatSat,
  FO-29 (145.900 to 146.000 up, 435.800 to 435.900 down, inverting, beacon
  435.795), JO-97, RS-44 (145.935 to 145.995 up, 435.610 to 435.670 down,
  inverting, beacon 435.605), TO-108 and QO-100 `[documentation]`.
- SatNOGS's AO-7 records agree with those passbands and carry `invert` true
  for Mode B and false for Mode A `[measured]`.
- In `Doppler.SQF`, NOR or REV tells the program whether the uplink moves with
  or against the downlink when the operator tunes; the program's author
  advised REV for all linear satellites except AO-7 Mode A `[operator report]`
  (list post of 2 December 2020 quoting DK1TB).

## 7. What "corrections to paste" could be, from existing practice

| Candidate | Precedent | What it corrects | Caveats |
| --- | --- | --- | --- |
| Fresh elements | Universal. Look4Sat imports three-line text files; SkyRoof loads SatNOGS JSON or three-line text for existing satellites only; AMSAT publishes a bulletin meant for copying `[documentation]` | Position and timing of the whole pass | Format must now include OMM (section 5) |
| Per-satellite translation calibration | SatPC32 calibration stored into `Doppler.SQF` and circulated; SkyRoof's per-satellite manual correction and its UUID-keyed `transmitters-override.json`; Gpredict issue 127, open since 6 June 2018 `[documentation]` | Satellite local-oscillator offset plus the operator's own radio errors | One circulated file implies +1.5 kHz (FO-29) and +1.7 kHz (AO-7 Mode B) on the translation sum `[derived]`; SkyRoof says transmitters can be off by up to a few kilohertz `[documentation]`; offsets differ by rig and mode, and one operator had to recalibrate on every pass `[operator report]` |
| Along-track time bias | No amateur tracker examined exposes one. The script shows that an along-track error is equivalent to a time shift of the prediction `[derived]` | The dominant element-set error component | The laser-ranging community's time-bias practice was not found on the two pages opened (ILRS predictions page, EDC tools page); this is a gap, not evidence of absence |
| Several element sets with epochs | CelesTrak SupGP gives several sets per object and asks the user to choose by epoch `[documentation]` | Manoeuvres and segments | Not offered for amateur satellites generally |
| Operating schedule or status | AO-7 alternates modes every 24 hours when in continuous sunlight and is unusable in eclipse; FO-29 is activated by schedule; AO-73's transponder is active in eclipse; CatSat is activated on request `[documentation]`. AMSAT's status service aggregates operator reports `[documentation]` | Whether the transponder is on at all | Schedules are announced in prose on mailing lists; eclipse state is computable locally |
| Corrected transponder record | SkyRoof's override file; SatNOGS suggestions `[documentation]` | Wrong passband or invert flag | Share-alike terms if redistributed |
| Earth orientation (UT1−UTC) | CelesTrak and IERS publish it daily `[documentation]` | Under 1 Hz at 435 MHz today `[derived]` | May grow after the 2035 change |
| Orbit refined from radio measurements | STRF is a toolkit that uses Doppler curves to identify satellites and determine orbits `[documentation]` (README) | Elements themselves | Precedent for routes 2 and 3; needs a calibrated receiver frequency |

## 8. Pass prediction and geometry algorithms

- **Rise, set and closest approach.** PREDICT's method, kept in both
  libpredict and Gpredict, steps time by an empirical function of elevation
  and altitude until the elevation crosses zero; libpredict's own comments
  call the steps weird and suggest replacing them with bisection or Brent's
  method `[documentation]` (sources read). libpredict finds maximum elevation
  from the sign of the elevation derivative `[documentation]`. Skyfield's
  `find_events` returns rise, culmination and set for a chosen altitude, with
  culmination good to about a second, and warns that a pass can have several
  culminations `[documentation]`. A coarse scan followed by bracketing and
  root-finding on elevation, and on range rate for closest approach, is the
  generic alternative `[review inference]`.
- **Mutual visibility.** No documented algorithm was opened; intersecting the
  two stations' above-mask intervals for the same pass is the obvious
  construction `[review inference]`. SkyRoof has a QSO scheduler panel
  `[documentation]`.
- **Footprint.** Gpredict uses diameter = 12756.33 km × arccos(R / (R + h))
  `[documentation]` (source read). That gives 4404 km at 400 km altitude,
  6080 km at 800 km and 7889 km at 1450 km, with horizon slant ranges of
  2294, 3293 and 4539 km `[derived]` (format-checks script, spherical Earth).
  An elevation mask shrinks these.
- **Ground track and sub-point.** Longitude from sidereal time; geodetic
  latitude by a short iteration that converged in three steps in Kelso's
  example `[documentation]`. SatPC32 marks the track every two minutes
  `[documentation]`.
- **Eclipse.** Kelso's method compares the apparent semidiameters of Earth and
  Sun and their angular separation as seen from the satellite, giving umbra
  and penumbra conditions, with a low-accuracy Sun good to 0.01°
  `[documentation]` (extract). The Naval Observatory's approximate Sun is good
  to about one arcminute within two centuries of 2000 `[documentation]`
  (extract). One arcminute of Sun-direction error moves shadow entry by 0.26
  to 0.32 s, and the penumbra lasts roughly 8 to 10 s for the three altitudes
  `[derived]`, so either Sun model is adequate and element-set timing error
  dominates `[review inference]`. libpredict, `dnwrnr/sgp4`, satellite.js and
  Skyfield all ship a sunlit or shadow function `[documentation]`.
- Eclipse state is operationally relevant: AO-7 works only in sunlight and
  AO-73's transponder is on in eclipse `[documentation]`.

## 9. World map data and rendering

- **Natural Earth** is in the public domain; credit is optional; a few
  third-party themes (not coastlines) carry base-map-only terms
  `[documentation]` (terms page, extract). Download sizes: 1:110m coastline
  83 KB (theme version 4.1.0) and land 68 KB (4.0.0); 1:50m coastline 445 KB
  and land 446 KB (4.0.0) `[documentation]`. These are zipped shapefiles;
  embedding would need a one-time conversion with recorded provenance, since
  the build downloads nothing `[review inference]`. Vertex counts were not
  measured.
- **GSHHG** 2.3.7 (15 June 2017) is under the GNU Lesser General Public
  License, with five resolutions from crude to full, built from World Vector
  Shorelines and World Data Bank II `[documentation]` (extract).
- **NASA Blue Marble** imagery is used by SatPC32, whose author states that
  NASA's Earth Observatory permits it `[documentation]`; the current NASA
  image policy page was not reached.
- **Precedent rendering.** Gpredict's map can be centred on any longitude,
  draws footprints (with a past fix near the poles) and, since 2.4
  (27 December 2025), an optional solar terminator `[documentation]`.
  SatPC32 switches between physical and political maps and shows audibility
  areas `[documentation]`. SkyRoof's "Earth View" is the view from the
  satellite, not a flat map `[documentation]`.
- A flat latitude and longitude (equirectangular) map makes ground tracks,
  footprints and the terminator simple to draw as polylines from the Sun's
  sub-point and the footprint half-angle `[review inference]`; no source was
  opened that compares projections for this use.

## 10. User-interface precedents

| Program | Version and date | Licence or model | What it shows | Data it uses |
| --- | --- | --- | --- | --- |
| Gpredict | 2.7, 1 November 2026 | GNU General Public License v2.0 | Modules with list, map, polar and single-satellite views; radio window with Doppler read-outs for both directions, a tracking toggle, a transponder lock and a transponder selector `[documentation]` | CelesTrak and AMSAT addresses for elements; SatNOGS DB for transponders `[documentation]` |
| SatPC32 | 12.10, September 2023 | Registration through AMSAT organisations | World map with audibility areas and text lines, countdown window; choosing a satellite sets both frequencies and modes; the dial then tunes the passband without further correction `[documentation]` | Element files in TLE, CSV, KVN, XML; `Doppler.SQF` |
| MacDoppler | 2.48 stable, 2.49 beta | Commercial | Assisted Doppler tuning and antenna pointing; recommends full-duplex radios `[documentation]` (extract) | TLE or OMM download; CelesTrak and AMSAT JSON |
| SkyRoof | 1.60, 24 November 2026 | GNU Affero General Public License v3.0 (repository licence file) | Satellite groups and selector, pass list, time line, sky view, Earth view, SDR waterfall with labels and passband edges that follow Doppler, frequency panel with nominal and corrected values, Doppler and manual-correction toggles `[documentation]` | SatNOGS DB (elements daily, list weekly), JE9PEL, gr-satellites, AMSAT status every 15 minutes `[documentation]` |
| SDR Console | Not dated on the page | Proprietary | World map by default, list of common satellites, Doppler correction, external radio for transmit `[documentation]` (extract) | Element files; sources not named |
| Look4Sat | 4.4.9, 11 October 2026 | GNU General Public License v3.0 | Pass list for up to 10 days, polar pass view, map with footprint and track, transceiver list; calculations run offline `[documentation]` | CelesTrak and SatNOGS; three-line text import |

What users report as essential or confusing:

- Automatic setting of frequencies and modes on selecting a satellite, and
  hearing one's own signal at the right pitch without hunting, is the feature
  SatPC32's author leads with `[documentation]`.
- "Inverting" is ambiguous in practice: a 2020 Gpredict thread shows a user
  and the maintainer needing several exchanges to separate transponder
  inversion from the radio's own reverse-tracking setting, and SatPC32 users
  confuse NOR/REV in the data file with the radio's switch `[operator report]`
  (one thread each).
- Calibration controls are easy to misuse: in the SatPC32 thread the operator
  stored the wrong field for weeks `[operator report]`.
- Open Gpredict issues record the tracker fighting the operator's dial (235,
  260), always defaulting to the first transponder (191), and no way to
  calibrate (127) `[operator report]` (issue list read 17 December 2026).
- No program examined shows the quality of its clock; SkyRoof's clock widget
  shows only local or UTC time `[documentation]`.
- SkyRoof's manual claims Doppler within tens of hertz for low orbits given
  accurate location, time, receiver calibration and fresh elements
  `[documentation]`; no measurement behind that figure was found.

## 11. Radio control options

- **Hamlib.** 4.7.2 was released 21 June 2026. The library is under the GNU
  Lesser General Public License version 2.1 or later; the bundled programs,
  including `rigctld`, are under the GNU General Public License version 2 or
  later `[documentation]` (`LICENSE` read). The README warns that Hamlib 5 on
  the main branch will be incompatible with existing software and tells
  applications to stay on the 4.7 branch `[documentation]`.
- **`rigctld`.** A TCP daemon, default port 4532, line-based text commands for
  frequency, mode, PTT, split and functions; it has no authentication and
  listens on all addresses by default `[documentation]` (manual page,
  extract).
- **Version sensitivity.** SkyRoof's manual tells users to use Hamlib 4.5.5
  specifically and says some commands do not work properly through `rigctld`
  `[documentation]`; Gpredict has open reports of partly working Doppler
  control with the IC-910 on current Hamlib (issues 347, 367)
  `[operator report]`.
- **IC-7100 in Hamlib.** The backend is marked stable and its source contains
  no satellite-mode function, unlike the IC-9700 backend `[documentation]`
  (sources read). SatPC32's author states that the program puts radios into
  satellite mode to obtain full duplex and that this needs different bands
  for up and down `[documentation]`. Whether the IC-7100 can receive while
  transmitting was not established from an Icom source in this pass.
- **Direct CI-V.** Gpredict's issue list shows a request for native CI-V
  control closed in October 2017 (outcome not read) `[operator report]`.
  SkyRoof ships its own CAT daemon with per-radio command files and offers
  `rigctld` as the fallback `[documentation]`. No Icom CI-V reference was
  opened here.

Licence interplay with a CC0 repository `[review inference]`: talking to a
user-run `rigctld` over TCP involves no linking and no licence effect on the
application, at the cost of a second program and an unauthenticated socket;
linking the LGPL library is permissible but adds a dependency the build does
not vendor; a small direct CI-V implementation for one radio would be the
project's own code. A fourth option is no radio control during a tone: the
peak one-way Doppler is about ±0.7 kHz at 29.45 MHz, ±3.4 kHz at 145.9 MHz and
±10 kHz at 435.1 MHz `[derived]`, so correction inside the audio passband alone
cannot cover a 70 cm pass, but coarse radio steps between transmissions with a
continuous audio-domain correction inside them would avoid the step sizes
shown in section 3.

## 12. Time: knowing and showing the quality of UTC

- The repository already separates PC UTC, audio sample rate and RF
  oscillator, treats clock accuracy as a declared worst-case allowance per
  station, and forbids promoting estimated timestamps to bounded ones
  `[documentation]` (`docs/clock-sync.md`).
- **Linux.** `adjtimex` returns estimated and maximum error in microseconds,
  an unsynchronised status bit, and `TIME_ERROR` when the clock is not
  synchronised `[documentation]` (man-pages 6.20, extract). chrony's
  `tracking` report gives a bound: absolute system-time offset plus root
  dispersion plus half the root delay `[documentation]` (chrony 4.6 manual,
  extract).
- **Windows.** Microsoft states that Windows 10 and Server 2016 or later can
  reach 1 s, 50 ms or 1 ms under stated network and configuration conditions,
  and that earlier versions made no such guarantee; `w32tm /query /status`
  reports the state `[documentation]` (article updated 18 February 2026).
- **Practice elsewhere.** SkyRoof asks for one-second accuracy and suggests a
  time-sync utility; STRF's README tells users to run NTP `[documentation]`.
- **Need.** From section 3, a 1.5 Hz budget (a quarter of the 6.25 Hz spacing)
  at 435 MHz corresponds to about 8 ms on an overhead 400 km pass and about
  75 ms on the 21° pass of the 1450 km orbit `[derived]` (1.5 Hz divided by
  180 and 20 Hz/s). At 145.9 MHz the allowances are three times larger.
- An application can therefore show, per platform, whether the operating
  system reports synchronisation and what error bound it reports, and convert
  that bound into hertz for the selected satellite and band
  `[review inference]`. Measuring the clock against the satellite itself (a
  beacon's time of closest approach) cannot separate clock error from
  along-track orbit error `[review inference]`.

## Implications for the four compensation routes

1. **Open-loop prediction.** The building blocks exist under terms compatible
   with CC0. Implementation error can be held under about 1 Hz at 435 MHz with
   a geodetic station position good to tens of metres, a single
   mean-sidereal-time rotation, analytic range rate, and a phase-continuous
   correction fed at one prediction per second or faster `[derived]`,
   `[review inference]`. What remains is outside this review's scope: the
   element set's along-track error, the transponder's translation offset
   (kilohertz-sized and calibratable) and the radios. The clock needs to be
   good to roughly 10 to 75 ms for 70 cm, depending on the pass.
2. **Beacon Doppler.** Transponder records list beacons for several linear
   satellites (FO-29, RS-44, AO-7) `[documentation]`. A measured beacon offset
   mixes Doppler residual with the beacon's own frequency error, so it informs
   a time bias only together with a calibration. No source seen says whether a
   given beacon shares the transponder's oscillator.
3. **Radar-like probing with model update.** STRF shows that orbits can be
   determined from Doppler curves `[documentation]`. The natural product of an
   occasional probe is a small correction (a time bias and a translation
   offset) that others could paste, which is the same shape as the calibration
   files operators already circulate. Whether a single low-power probe
   constrains both was not examined here.
4. **Other users' signals.** SkyRoof draws Doppler-following passband edges
   over a waterfall `[documentation]`, which shows the idea is usable for
   locating the passband; other users' transmit frequencies are unknown, so
   they constrain rate more than offset `[review inference]`.

A paste box that accepts fresh elements (OMM KVN, CSV or TLE with Alpha-5) and
a per-satellite calibration covers the two corrections with the strongest
precedents. Schedule and status are a third kind with weaker structure.
Selecting a satellite to configure the modem follows SatPC32's long-standing
behaviour. None of this establishes that hertz-level open-loop prediction is
achievable in practice; that depends on the element-accuracy and hardware
reviews.

## What this review could not establish

- The text of the SGP4-XP licence and its redistribution terms (only
  third-party descriptions were read).
- A stated numerical tolerance for `dnwrnr/sgp4`, `perturb`, libpredict or
  Gpredict against the published test vectors; no implementation was built or
  run here.
- Whether CelesTrak still answers `GROUP=amateur&FORMAT=tle` (Gpredict's
  default address) with the five-digit subset or with an error; it was not
  tested, to stay within the one-download-per-update rule.
- Whether AMSAT's JSON, XML and KVN service has moved to the main server, and
  the state of the old `nasabare.txt` address.
- Units and meaning of SatNOGS's drift fields; SatNOGS API rate limits.
- An authoritative specification of the two offset fields in `Doppler.SQF`;
  the SatPC32 manual was not opened.
- Any primary source for along-track time-bias practice (laser ranging or
  amateur). The two pages tried did not mention it.
- Whether the IC-7100 can monitor a downlink while transmitting, its tuning
  step under CAT, and its CI-V command set (no Icom document opened).
- Vertex counts and embedded sizes of coastline data; no projection
  comparison.
- User reports for MacDoppler, SDR Console and Look4Sat beyond their own
  pages; the search allowance ran out before forum searches.
- SGP4 evaluation cost in a C++ build (not measured).
- The FSF licence-compatibility list did not load; the licence-fit table is
  this review's reading.
- The sensitivity numbers come from circular two-body orbits at one station
  latitude; eccentric orbits (AO-10) and high latitudes were not run.

## Sources

Accessed 17 December 2026 (18 December UTC for some) unless dated otherwise.

### Standards and agency documents

- CCSDS 502.0-B-3, Orbit Data Messages, Issue 3, April 2023 —
  <https://ccsds.org/Pubs/502x0b3e1.pdf> — **opened** (PDF text, OMM section).
- IERS Bulletin A, Vol. XXXIX No. 051, 17 December 2026 —
  <https://maia.usno.navy.mil/ser7/ser7.dat> and
  <https://datacenter.iers.org/data/latestVersion/bulletinA.txt> — **opened**.
- CGPM 2022 Resolution 4 — <https://www.bipm.org/en/cgpm-2022/resolution-4> —
  **opened** (extract).
- US Naval Observatory, Computing Approximate Sidereal Time —
  <https://aa.usno.navy.mil/faq/GAST> — **opened** (extract).
- US Naval Observatory, Computing Approximate Solar Coordinates —
  <https://aa.usno.navy.mil/faq/sun_approx> — **opened** (extract).
- ILRS, Predictions (page of 11 March 2024) —
  <https://ilrs.gsfc.nasa.gov/data_and_products/predictions/index.html> —
  **opened** (extract).
- EUROLAS Data Center, home and tools pages — <https://edc.dgfi.tum.de/en/>,
  <https://edc.dgfi.tum.de/en/tools/> — **opened** (extract).

### Papers and technical columns

- Vallado, Crawford, Hujsak, Kelso, "Revisiting Spacetrack Report #3: Rev 3",
  AIAA 2006-6753 —
  <https://celestrak.org/publications/AIAA/2006-6753/AIAA-2006-6753-Rev3.pdf>
  — **opened** (PDF text).
- Distribution page and FAQ for the above —
  <https://celestrak.org/publications/AIAA/2006-6753/>,
  <https://celestrak.org/publications/AIAA/2006-6753/faq.php> (1 July 2022) —
  **opened** (extract).
- T.S. Kelso, "Orbital Coordinate Systems, Part II" (1995) —
  <https://celestrak.org/columns/v02n02/> — **opened** (extract).
- T.S. Kelso, "Orbital Coordinate Systems, Part III" (1996) —
  <https://celestrak.org/columns/v02n03/> — **opened** (extract).
- T.S. Kelso, "Visually Observing Earth Satellites" (1996) —
  <https://celestrak.org/columns/v03n01/> — **opened** (extract).
- Vallado, "Fundamentals of Astrodynamics and Applications" — **second-hand**,
  cited through the paper and repository above.

### Element and status services

- CelesTrak, "A New Way to Obtain GP Data" (updated 23 June 2026; FAQ updated
  26 March 2026) —
  <https://celestrak.org/NORAD/documentation/gp-data-formats.php> — **opened**
  (extract).
- CelesTrak usage policy (15 May 2026, updated 16 November 2026) —
  <https://celestrak.org/usage-policy.php> — **opened** (extract).
- CelesTrak current data page — <https://celestrak.org/NORAD/elements/> —
  **opened** (extract).
- CelesTrak SupGP queries (updated 9 May 2026) —
  <https://celestrak.org/NORAD/documentation/sup-gp-queries.php> — **opened**
  (extract).
- CelesTrak TLE format and checksum pages (1 July 2022) —
  <https://celestrak.org/NORAD/documentation/tle-fmt.php>,
  <https://celestrak.org/NORAD/documentation/checksum.php> — **opened**
  (extract).
- CelesTrak data, read directly: `gp.php?GROUP=amateur&FORMAT=csv`,
  `gp.php?CATNR=7530&FORMAT=tle`, `gp.php?CATNR=101095&FORMAT=tle` and
  `&FORMAT=kvn` under <https://celestrak.org/NORAD/elements/> — **opened**.
- Space-Track documentation, including user agreement and Alpha-5 —
  <https://www.space-track.org/documentation> — **opened** (extract; sections
  behind login not seen).
- AMSAT, Keplerian elements resources —
  <https://www.amsat.org/keplerian-elements-resources/> — **opened**
  (extract).
- AMSAT News Service ANS-200, 19 July 2026 —
  <https://www.amsat.org/ans-200-amsat-news-service-weekly-bulletins/> —
  **opened** (extract).
- AMSAT linear satellite frequency summary (31 October 2026) —
  <https://www.amsat.org/linear-satellite-frequency-summary/> — **opened**
  (extract).
- AMSAT AO-7 page — <https://www.amsat.org/two-way-satellites/ao-7/> —
  **opened** (extract).
- AMSAT status page and API v1.5 — <https://status.amsat.org/>,
  <https://status.amsat.org/api/v1/overview.php> — **opened** (extract).
- SatNOGS DB API root, About page and API documentation —
  <https://db.satnogs.org/api/>, <https://db.satnogs.org/about>,
  <https://docs.satnogs.org/projects/satnogs-db/en/latest/api.html> —
  **opened** (extract).
- SatNOGS DB data, read directly:
  `transmitters/?format=json&satellite__norad_cat_id=7530` (extract),
  `tle/?format=json&norad_cat_id=7530`, `…=101095`, `…=100000` under
  <https://db.satnogs.org/api/> — **opened**.
- JE9PEL satellite list (9 December 2026) —
  <https://www.ne.jp/asahi/hamradio/je9pel/satslist.htm> — **opened**
  (extract, first 100,000 characters).
- JE9PEL-hosted Alpha-5 note with AMSAT distribution text (31 July 2026) —
  <https://www.ne.jp/asahi/hamradio/je9pel/alpha5fm.htm> — **opened**
  (extract).
- KeepTrack, "satellite 100000" article (16 July 2026) —
  <https://keeptrack.space/deep-dive/satellite-100000-saramago> — **opened**
  (extract).

### Software: repositories, licence files and manuals

- Vallado code repository: `README.md`, `NOTICE` —
  <https://github.com/CelesTrak/fundamentals-of-astrodynamics> — **opened**.
- `dnwrnr/sgp4`: README, releases, `Tle.cpp`, `SGP4.cpp`, `Observer.cpp`,
  `Eci.cpp` — <https://github.com/dnwrnr/sgp4> — **opened**.
- python-sgp4: PyPI page (2.27), `extension/SGP4.cpp`, `sgp4/io.py`,
  `sgp4/alpha5.py`, `LICENSE` — <https://pypi.org/project/sgp4/>,
  <https://github.com/brandon-rhodes/python-sgp4> — **opened**.
- libpredict: README, `predict.h.in`, `src/sgp4.c`, `src/observer.c` —
  <https://github.com/la1k/libpredict> — **opened**.
- Gpredict: `NEWS`, releases page, `src/sgpsdp/sgp4sdp4.c`, `sgp_obs.c`,
  `sgp_in.c`, `sgp_time.c`, `src/predict-tools.c`, `src/gtk-rig-ctrl.c`,
  `src/trsp-conf.c`, `src/sat-cfg.c`, `src/tle-update.c`; issue list and
  issue 127 — <https://github.com/csete/gpredict> — **opened**.
- `perturb`: README, changelog — <https://github.com/gunvirranu/perturb> —
  **opened**.
- OrbitTools — <http://www.zeptomoby.com/satellites/> — **opened**.
- `sat_code` — <https://github.com/Bill-Gray/sat_code>,
  <http://www.projectpluto.com/sat_code.htm> — **opened**.
- `aholinch/sgp4` README — <https://github.com/aholinch/sgp4> — **opened**.
- `aholinch/orekit-sgp4-xp` README (on SGP4-XP) —
  <https://github.com/aholinch/orekit-sgp4-xp> — **opened** (extract).
- satellite.js README — <https://github.com/shashwatak/satellite-js> —
  **opened**.
- Orekit README — <https://github.com/CS-SI/Orekit> — **opened**.
- Skyfield, Earth satellites chapter —
  <https://rhodesmill.org/skyfield/earth-satellites.html> — **opened**
  (extract).
- STRF README — <https://github.com/cbassa/strf> — **opened**.
- Hamlib: `LICENSE`, `README.md`, `NEWS`, `rigs/icom/ic7100.c`, `ic9700.c`,
  `icom.c` — <https://github.com/Hamlib/Hamlib> — **opened**; `rigctld`
  manual — <https://hamlib.sourceforge.net/html/rigctld.1.html> — **opened**
  (extract).
- SatPC32: programme and download pages —
  <http://www.dk1tb.de/programmeeng.htm>,
  <http://www.dk1tb.de/downloadeng.htm> — **opened**.
- MacDoppler — <https://www.dogparksoftware.com/MacDoppler.html> — **opened**
  (extract).
- SkyRoof 1.60: site and user's guide pages (satellite data, Doppler tracking,
  frequency control, clock, CAT control, system requirements), licence file —
  <https://ve3nea.github.io/SkyRoof/>, <https://github.com/VE3NEA/SkyRoof> —
  **opened** (extract; licence file read directly).
- SDR Console satellites page — <https://www.sdr-radio.com/satellites> —
  **opened** (extract).
- Look4Sat — <https://github.com/rt-bishop/Look4Sat> — **opened** (extract).
- Repository metadata (licence field, last commit, latest release) for the
  above from the public GitHub API, 17 December 2026 — **opened**.
- chrony 4.6 `chronyc` manual —
  <https://chrony-project.org/doc/4.6/chronyc.html> — **opened** (extract).
- Linux man-pages 6.20, `adjtimex(2)` —
  <https://man7.org/linux/man-pages/man2/adjtimex.2.html> — **opened**
  (extract).
- Microsoft, support boundary for high-accuracy time (18 February 2026) —
  <https://learn.microsoft.com/en-us/windows-server/networking/windows-time-service/support-boundary>
  — **opened**.

### Map data

- Natural Earth terms of use and download pages —
  <https://www.naturalearthdata.com/about/terms-of-use/>,
  <https://www.naturalearthdata.com/downloads/110m-physical-vectors/>,
  <https://www.naturalearthdata.com/downloads/50m-physical-vectors/> —
  **opened** (extract).
- GSHHG 2.3.7 — <https://www.soest.hawaii.edu/pwessel/gshhg/> — **opened**
  (extract).

### Operator reports

- AMSAT-BB, "SatPC32 - need help with configuration of Doppler.SQX file",
  2 December 2020 —
  <https://mail.amsat.org/archives/pipermail/amsat-bb/2020-December/080436.html>
  — **opened** (extract).
- Gist "SatPC32 Files used by 2M0SQL" (last active 30 November 2018) —
  <https://gist.github.com/magicbug/a0eaa67b8afa188d400bc482f7fe90f4> —
  **opened** (extract).
- Libre Space community, Gpredict normal and reverse mode thread, April 2020 —
  <https://community.libre.space/t/normal-and-reverse-mode-on-ft847-wthit-gpredict/5913>
  — **opened** (extract).

### Repository files (local, read-only)

- `LICENSE`, `AGENTS.md`, `third_party/README.md`,
  `third_party/FLTK-SOURCE.md`, `docs/gui-architecture.md`,
  `docs/frontend-interfaces.md`, `docs/security.md`,
  `docs/receive-processing-hardening.md`, `docs/clock-sync.md` — **opened**.

### Not opened

- SGP4-XP licence text and Space-Track's SGP4 download section (login needed).
- SatPC32 manual and the AMSAT-BB 2018 post describing the `Doppler.SQF`
  offset fields (seen only in a search extract).
- Gpredict user manual (source code was read instead).
- Icom IC-7100 manuals and CI-V reference.
- FSF licence list — <https://www.gnu.org/licenses/license-list.html> (did not
  respond).
- NASA image-use policy (address redirected to a general page).
- EDC address guessed for a time-bias service (HTTP 404).
- `https://www.celestrak.org/…` addresses (expired certificate; the same pages
  were read at `celestrak.org`).
- Forum and review material on MacDoppler, SDR Console and Look4Sat; N2YO and
  other element mirrors (search allowance exhausted).

## Brief

Research the software building blocks and data sources that an in-application
satellite tab for a native C++ modem would need: orbit propagators and their
licences, element and transponder data sources and their terms, data formats,
map data, pass and coverage computations, and user-interface precedents. A
survey of options with caveats, not a design.

Context: the user imagines a satellite tab with a list of satellites, a world
map, and, for the selected satellite, an editable text box into which the
latest corrections can be pasted; selecting a satellite would configure the
modem's other settings automatically. The application is native C++ and must
work offline once data has been pasted in.

Key questions:

- SGP4/SDP4 implementations usable from C++: David Vallado's reference code
  distributed with "Revisiting Spacetrack Report #3" (and its licence status),
  dnwrnr/sgp4 (libsgp4), the C++ core inside python-sgp4, libpredict,
  Gpredict's sgpsdp, perturb, cppOrbitTools, satellite.js for comparison,
  Orekit, and the US Space Force SGP4-XP binary. For each: licence,
  maintenance state, deep-space support (needed for HEO/GEO), validation
  against the published test vectors, known numerical differences. Which
  licences are compatible with the repository's licence?
- From propagator output to a Doppler prediction: TEME to Earth-fixed
  conversion (GMST, polar motion, UT1−UTC) and the size of the error from each
  simplification; WGS-84 geodetic station position; range-rate analytically
  versus by finite difference; light-time correction and whether it matters at
  the hertz level; how often the prediction must be evaluated to drive a
  smooth correction (a polynomial or spline per second?).
- Orbital element sources and their terms of use as of December 2026:
  CelesTrak GP API (query forms, formats, the amateur group, usage limits and
  blocking policy, SupGP), Space-Track (account, rate limits, redistribution
  terms), AMSAT's distributed elements (nasabare.txt and bulletins), SatNOGS DB
  API (TLEs and transmitters; licence), others. Which permit redistribution
  inside an application or automatic fetching, and which are best used by
  manual paste?
- Formats: TLE/3LE; CCSDS OMM (XML, KVN, JSON) and CelesTrak's CSV; Alpha-5;
  what has happened to 5-digit catalogue numbers by December 2026 and what
  that means for a parser written now; checksum and validation rules; how to
  reject stale or malformed input safely (the project treats received or
  pasted content as untrusted).
- Transponder metadata: SatNOGS DB transmitter records (fields, invert flag,
  status, licence), AMSAT frequency lists, JE9PEL's list, Gpredict .trsp
  files, the SatPC32 Doppler.SQF line format (which operators already
  circulate with per-satellite calibration offsets). Accuracy and currency of
  each.
- What "corrections to paste" could be, drawn from existing practice: fresh
  elements; a per-satellite translation-frequency calibration; an along-track
  time bias; operating schedule. Cite the precedents for each.
- Pass prediction and geometry algorithms: rise/set and closest-approach
  finding, mutual visibility between two stations, footprint circle, ground
  track, satellite eclipse (sunlit or not) and Sun position algorithms
  adequate for that.
- World map data and rendering: Natural Earth (terms), other public-domain
  coastlines, projections, day/night terminator; size of data.
- User-interface precedents: Gpredict, SatPC32, MacDoppler, SkyRoof (VE3NEA),
  SDR Console's satellite features, Look4Sat. What do they show, and what do
  users report as essential or confusing?
- Radio control options: Hamlib (licence, rigctld versus linked library)
  versus direct CI-V; licence interplay with the repository.
- Time: how the application could know and show the quality of its UTC (the
  repository's docs/clock-sync.md may be relevant).

Constraints: give the version and date for every software or policy statement;
quote licence names exactly; this is a survey of options and must say where
better options may exist; do not write code for the application.

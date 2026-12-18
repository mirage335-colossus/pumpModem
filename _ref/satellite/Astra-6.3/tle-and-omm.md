# Reading two-line elements and modern orbit records

**Implementation research, 17 December 2026.** For an offline start, use the two lines below or the accompanying CSV. They describe the same historical satellite orbit. A predictor should produce the [same signed range rates](tracking-comparison.md) from either input. The coordinates, clocks, transponder map, radio settings and evidence of activity come from elsewhere. Never use these old elements to tune a live station.

A **general perturbations (GP)** product supplies *mean* elements fitted for a particular propagation theory. A **two-line element set (TLE)** is a compact legacy encoding. The **Orbit Mean-Elements Message (OMM)** is a CCSDS interchange standard supporting multiple theories. A provider can also publish GP data using OMM field names in CSV or JSON. A newer container can fix identification and timestamp problems without improving an underlying orbit fit. The [provider guide](orbit-data-sources.md) explains how to obtain current data. The [forecast study](orbit-forecasts.md) examines what the age of a fit does and does not say about future error.

## One record all the way through

The two lines are the second RS-44 pair in the [historical replay](historical-replay.md#what-a-remote-recipient-would-hear), from [Joseph Fitzgerald's AMSAT-BB post of 30 April 2020](https://mail.amsat.org/archives/pipermail/amsat-bb/2020-April/077237.html). Keep all internal spaces. The optional name line in a three-line display is absent.

```text
1 44909U 19096E   20121.19801016  .00000010  00000-0  00000+0 0  9993
2 44909  82.5240  27.3787 0217431 339.6534  19.6000 12.79706684 16018
```

Use one-based inclusive columns below. In a zero-based language the starting index is one less and the length is end minus start plus one. For example, mean motion occupies `substr(52, 11)` on the second line. A field may abut the next number without a space. Splitting on whitespace loses the revolution counter or even digits of mean motion. See the [CelesTrak column specification](https://celestrak.org/NORAD/documentation/tle-fmt.php) and [Kelso's detailed FAQ](https://celestrak.org/columns/v04n03/) for the format, conventions and exceptions.

| Line | Columns | OMM field or function | Value and interpretation |
|---|---|---|---|
| Both | 1 | Line number | `1` then `2` |
| Both | 3–7 | `NORAD_CAT_ID` | 44909 on both lines |
| 1 | 8 | `CLASSIFICATION_TYPE` | U, unclassified |
| 1 | 10–11, 12–14, 15–17 | `OBJECT_ID` | `19`, `096`, `E` → 2019-096E. Launch year, launch sequence, piece. Distinct from the catalog ID. |
| 1 | 19–20, 21–32 | `EPOCH` | 20 and 121.19801016 → 2020-04-30 04:45:08.077824 UTC |
| 1 | 34–43 | `MEAN_MOTION_DOT` in the TLE convention | $10^{-7}$ rev/day², the stored $\dot n/2$ |
| 1 | 45–52 | `MEAN_MOTION_DDOT` in the TLE convention | ` 00000-0` → zero, the stored $\ddot n/6$ in rev/day³ |
| 1 | 54–61 | `BSTAR` | ` 00000+0` → zero inverse Earth radii |
| 1 | 63 | `EPHEMERIS_TYPE` | 0 in this ordinary public GP record |
| 1 | 65–68 | `ELEMENT_SET_NO` | 999, an identifier that may be reused |
| 2 | 9–16 | `INCLINATION` | 82.5240° |
| 2 | 18–25 | `RA_OF_ASC_NODE` | 27.3787°, right ascension of the ascending node |
| 2 | 27–33 | `ECCENTRICITY` | `0217431` → 0.0217431 |
| 2 | 35–42 | `ARG_OF_PERICENTER` | 339.6534°, argument of perigee for Earth |
| 2 | 44–51 | `MEAN_ANOMALY` | 19.6000°, distinct from true anomaly |
| 2 | 53–63 | `MEAN_MOTION` | 12.79706684 revolutions per mean solar day |
| 2 | 64–68 | `REV_AT_EPOCH` | 1601. A wrapping count, unsuitable for ordering updates. |
| Both | 69 | Check digit | 3 on line 1 and 8 on line 2 |

**Checksums.** Independently sum columns 1–68. A decimal digit contributes its value, a minus sign contributes one and a plus sign, space, letter or decimal point contributes zero. Compare the remainder modulo ten with the last **digit**. The sums here are 113 and 208. A zero changed to a letter or two transposed digits can pass. Enforce the character grammar, ranges, identity and source separately. Preserve the bytes and declared source of an accepted record where the terms permit.

**Epoch.** Use the conventional 57–99 → 1957–1999 and 00–56 → 2000–2056 mapping. Do not guess the century of a future ambiguous record. Interpret 001 as 1 January at 00:00, with the fraction in units of 86,400 seconds for this conversion. The example is in a leap year. Its fraction amounts to 17,108.077824 seconds. Eight fractional day places represent steps of 864 microseconds. Preserve the fractional day separately from the large Julian day until needed. A formatted floating-point date may be off by a microsecond. A TLE day of 000 is a documented historical convention for the previous 31 December. A restricted importer could require explicit legacy handling for that case. Reject day 366 in a non-leap year, out-of-range days and unsupported time scales. An element epoch, message creation time, provider publication time and the moment the station obtained it are four different facts.

**Exponent and drag fields.** The eight-character compact form has a mantissa sign or space, five digits with an implied decimal before them, then a signed one-digit exponent. The [LilacSat-1 fixture](calculations/historical_geometry.py) has `+16628-3`, or $+0.16628\times 10^{-3}=0.00016628$. The FO-29 example has `-99197-5` or $-0.0000099197$. A wholly blank compact field has a legacy zero interpretation. A partially unreadable one should fail. Negative BSTAR is possible in a fit. Neither its sign nor a zero value establishes a physical drag history. Carry it to the appropriate propagator. It is different from a spacecraft's measured area-to-mass ratio.

**Derivative trap.** The TLE stores Taylor coefficients. Twice the first field here gives $\dot n=0.00000020$ rev/day². Kelso explains that ordinary SGP4/SDP4 propagation uses neither TLE derivative term to advance the orbit. Preserve the terms for interchange. [CCSDS 502.0-B-3, §4.2.4.7 note 2](https://ccsds.org/Pubs/502x0b3e1.pdf#page=37) discusses the factors 2 and 6 for TLE treatment. Record explicitly whether each source carries TLE-scaled terms or actual derivatives, and what the receiving API expects. The comparison CSV deliberately retains the **printed TLE values**, as used by the [sgp4 2.25 OMM adapter](https://pypi.org/project/sgp4/2.25/). A cross-check of propagated positions alone would miss wrong derivative scaling. The [fixture check](calculations/tracking_comparison.py) therefore also compares initialized fields. A second test with a nonzero second derivative is advisable for an importer. Adding an independent polynomial drift to SGP4 from these fields is unjustified.

## Numeric identities and the five-column boundary

Keep the numeric catalog identifier through every layer, including persistence, map selection, spacecraft aliases, transponder joins and exports. Retain its original text as provenance. The international designator can be missing or provisional. The year, launch number and piece can be absent as a group. Name-only matches and a target name repeated on another payload do not resolve conflicts. Keep provisional identifiers in their own namespace until an authoritative association is available.

* Ordinary numeric TLE IDs fit five columns. A left-padded `00730` denotes decimal 730. Never use language-specific octal inference. Test `07530` for AO-7 and `44909` for RS-44.
* In [Space-Track's Alpha-5 convention](https://www.space-track.org/documentation#/tle-alpha5), an uppercase first letter replaces the two leading decimal digits. Index into `ABCDEFGHJKLMNPQRSTUVWXYZ` starting at ten, multiply by 10,000 and add the four decimal suffix digits. Thus A0000 → 100000, A1102 → 101102, H9999 → 179999, J0000 → 180000 and Z9999 → 339999. Reject I, O and any nondecimal suffix. The letter contributes zero to the checksum. Space-Track queries use the decimal ID. Decode an Alpha-5 field only under a supported format.
* Numeric GP products support up to nine digits. Test 340000 and 999999999 through the complete chain. Neither fits Alpha-5. Do not truncate, take a modulus, use a float as a key, widen the TLE columns or invent a replacement ID. A five-character library label can be isolated from the real identity only if it is demonstrably inert and no selection, logging or writeback uses it.
* [CelesTrak's transition notice](https://celestrak.org/NORAD/documentation/gp-data-formats.php) dates five-digit exhaustion to 11 July 2026 and says the new objects lack TLE output there. Alpha-5 availability elsewhere does not fix that feed. [Gpredict versions](gpredict-reference.md#element-updates-and-provenance) also differ in their handling of letters. The [inventory](operational-ssb-satellites.md) includes a useful high-ID exclusion case, HADES-L / SO-132 at 101102. A valid ID alone cannot qualify a linear SSB payload. The [compiled Alpha-5 comparison](tracking-comparison.md#an-identity-check-that-geometry-misses) demonstrates a separate failure in which the parser accepts the elements and loses the ID.

## OMM and provider profiles

The [CCSDS Orbit Data Messages standard, §4, tables 4-1 to 4-3 and annex G](https://ccsds.org/Pubs/502x0b3e1.pdf#page=30) describes the header, metadata, data blocks and examples. A standard message carries its version, creation information and originator. Check the version, structure and conditional fields of the actual representation. Key-value notation (KVN) and XML are standard encodings. CelesTrak's [GP CSV and JSON](https://celestrak.org/NORAD/documentation/gp-data-formats.php) use related keywords and may omit shared defaults or unavailable fields. Other publishers can send strings for numbers, different subsets, nulls, extra columns, multiple records, or an older OMM version. Do not accept arbitrary JSON as an OMM.

The [worked CSV](calculations/rs44-mean-elements.csv) is an explicitly constructed **research profile**, derived from the TLE above. It includes the six descriptive fields below, the epoch, all six mean elements and the TLE-related data in the table. It is neither a provider download nor a full standard message. The illustrative label RS-44 and the following declarations explain how to interpret it. No publication time or orbit accuracy is fabricated.

```text
OBJECT_NAME = RS-44
OBJECT_ID = 2019-096E
CENTER_NAME = EARTH
REF_FRAME = TEME
TIME_SYSTEM = UTC
MEAN_ELEMENT_THEORY = SGP4
```

A complete KVN message requires the header and data blocks as well as these metadata. The standard's TLE-based conventions in [§4.2.4.6](https://ccsds.org/Pubs/502x0b3e1.pdf#page=37) prescribe Earth, TEME, UTC and mean motion. Read the declared theory and provider contract together. Recognize a documented equivalent spelling such as `SGP/SGP4` only under a known compatible profile. Treat a zero ephemeris flag in the ordinary public SGP4 feed according to that feed. A legacy integer alone cannot disambiguate every theory. Special perturbations, incompatible centers, unknown epochs, `BTERM` or `AGOM` associated with SGP4-XP, and an unsupported theory should leave this predictor unavailable. A mean motion in rev/day is not interchangeable with a semimajor axis. A Cartesian state or an OEM ephemeris needs a different path.

For a restricted **Earth SGP4 profile**, a reader could proceed as follows.

1. Select the grammar and a named source profile before binding defaults. Parse CSV with quoted fields, escaped quotes, empty cells and a header map. Require one value for each mandatory field. Reject duplicate names. For JSON distinguish numbers, integer strings, missing values and nulls. For XML disable external entities and external resource resolution. Bound total bytes, record count, field lengths, nesting and decompression. Support only specified versions, delimiters, time forms, arities and units. Unknown extensions should never override a required value.
2. Require an unambiguous catalog ID for this use, compatible metadata, a precise epoch, the six numeric mean elements and BSTAR. Only a documented provider convention can supply omitted common metadata. Mark it as inferred and reject contradictory explicit metadata. A paste of unknown provenance has no such privilege. Preserve optional metadata and unknown fields separately. Do not turn absent covariance into zero uncertainty.
3. Parse locale-independently to finite values. Positive mean motion, $0\le e<1$ and $0°\le i\le180°$ are necessary checks for this branch. Apply the supported angular ranges and canonical wrap rules at the adapter. Do not silently take the modulus of corrupt input. A physically implausible perigee or a model reporting decay requires review even if a parser accepts the record.
4. Initialize directly from numbers where possible. As a unit check for a Vallado-style API, day zero is JD 2433281.5, angles become radians, and $n_{\rm API}=2\pi n/1440$ rad/min. RS-44 gives 0.05583773773895 rad/min. If the interface carries the printed first and second TLE terms, multiply them respectively by $2\pi/1440^2$ and $2\pi/1440^3$ to change units, with **no further** factorial scaling. Confirm argument order, gravity constants and operation mode against the [specific native API](satellite-integration.md#native-propagation-choices). Avoid squeezing a high-precision OMM back into a TLE.
5. Propagate at epoch and representative requested times. Check result codes, finite position and velocity, coordinate conventions and apparent continuity. Present the new versus old pass times, rates, predicted RF changes and uncertainty before adopting a revision. A plausible orbit can still be for the wrong spacecraft. Keep the previous revision intact on any failed validation.

## A small importer test set

These are suggested acceptance cases for a future reader. The executed numerical comparisons have their own [results and scope](tracking-comparison.md).

| Input or change | Expected behavior |
|---|---|
| Both RS-44 forms above, bare or with a permitted name, LF or CRLF | Preserve identity, epoch and elements. Remove line endings only. Reproduce the reference states to the declared numerical precision. |
| Whitespace loss, wrapped line, embedded tab, typographic minus, swapped lines, altered check digit or extra trailing fields | Reject ordinary paste. In a *separate* verification reader the Vallado sweep suffix after column 69 can have a specified meaning. |
| A zero in the epoch changed to capital O, or valid checksums for two different IDs | Reject even though the arithmetic check can pass. |
| `57001`, `56001`, `00060` as year and day prefixes | 1957-01-01, 2056-01-01, 2000-02-29. Exercise year-end rollover and explicit day-zero policy separately. |
| Nonzero compact derivatives and signed BSTAR, valid zero eccentricity, high inclination and deep-space record | Check every stored quantity, initialization path, branch and status, then compare propagated states. Zero eccentricity is a valid limiting case. |
| Equal epoch, same ID, different orbital fields from two sources | Display a conflict and retain provenance, even if both claim element number 999. |
| Multiple objects returned for one selected ID, missing ID, stale replay, HTML error with success status, unsupported model or mismatched UTC declaration | Resolve exactly one permitted match or reject. Never move the selection to the first row. Never replace the last valid model with an error page. |

A valid record belongs in the orbit store. Applying it to a forecast, to a running receiver and to actual hardware are different decisions. See [manual corrections and revision changes](satellite-tab.md#what-goes-in-the-correction-box) and [station control](station-control.md).

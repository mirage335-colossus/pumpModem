# SONATE-2 publication-history sample

This file records dated public NORAD 59112 (SONATE-2) two-line element sets
returned with SatNOGS Network and IAU CPS SatChecker metadata. The TLEs are
inputs for chronological offline prediction studies. A later publication is a
consistency reference with its own tracking and fit errors. It is not absolute
orbit truth and cannot establish the probability of successful radio contact.

## Source and reuse

SatNOGS Network describes observation results as public and distributed under
[Creative Commons Attribution-ShareAlike](https://network.satnogs.org/about/).
The linked terms identify the license as [CC BY-SA 4.0 International](https://creativecommons.org/licenses/by-sa/4.0/).
The source is the [SatNOGS observations API](https://network.satnogs.org/api/observations/),
queried by NORAD number and UTC observation-start day. Credit SatNOGS Network
and the Libre Space Foundation when redistributing these records, link the
license, and identify modifications.

The later records come from the [IAU CPS SatChecker historical TLE endpoint](https://satchecker.cps.iau.org/tools/get-tle-data/?id=59112&id_type=catalog&start_date_jd=2461261.5&end_date_jd=2461405.5).
SatChecker identifies the original provider for each set as `spacetrack` or
`celestrak`. Space-Track explicitly permits redistribution of its basic GP
TLE and OMM data with appropriate citation in its [data documentation](https://www.space-track.org/documentation).
CelesTrak describes its GP data as freely available and publishes a [usage
policy](https://celestrak.org/usage-policy.php) for retrieving its data. The
official CelesTrak pages reviewed here did not state a redistribution license.
This archive preserves the provider labels and SatChecker acknowledgement.
Those sources do not establish a separate CelesTrak license grant.

The SatChecker acknowledgement is recorded here in paraphrased form. This
work used orbital data or services from the IAU CPS SatHub. SatChecker is
hosted at NSF NOIRLab and its development has NSF support under grants AST
2332735 and AST 2332736. The findings and conclusions are the authors' and do
not necessarily represent the views of the NSF, IAU, NOIRLab, SKAO, ESO, or
IAU CPS host or member institutions. See the [requested acknowledgement](https://satchecker.readthedocs.io/en/latest/acknowledgements.html).
This sample contains numeric TLE metadata and source/observation identifiers.
It includes no recordings, station coordinates, or decoded traffic.

## File layout and selection

[`sonate-aging.tle`](sonate-aging.tle) uses repeated three-line records. The
first line is `YYYY-MM-DD source-id`. For SatNOGS, the date is the UTC
observation day and `source-id` is the numeric observation ID. For SatChecker,
the date is the UTC day of `date_collected` and `source-id` is
`satchecker-spacetrack` or `satchecker-celestrak`. The next two lines are the
standard 69-character TLE lines. Records are sorted by encoded TLE epoch. The
first line preserves the selected row's available source provenance.

The archive contains 503 distinct element epochs from TLE epochs 29 September
2025 through 30 December 2026. The first 210 were returned with SatNOGS
observations on selected days from 1 October through 28 December 2025, every
four days, and 1 May through 8 August 2026, every three days. Daily queries
used `norad_cat_id=59112` and a half-open UTC interval `[start, end)`. Retrieval
stopped after 8 August when SatNOGS began rate limiting requests. The SatNOGS
API results were limited to the first page, at most 25 observations per query,
so the sample can omit available sets.

The remaining 293 epochs came from the SatChecker query above, covering
collection timestamps from 9 August up to 31 December 2026 UTC. Its rows
were validated for NORAD 59112, name SONATE-2, international designator
`24043Q`, 69-character line lengths, and checksums. Across the combined 713
source rows there were 503 unique encoded TLE epochs. For a repeated epoch,
the row with the earliest available collection/observation time was kept. Nine
SatChecker epoch groups had differing printed orbital fields at the same
encoded epoch. The earliest collected row was retained for each. The
alternatives are not present in the compact archive. The data is therefore a
frozen, sampled publication history, not a complete source database.

The [offline study](../sonate-aging.md) splits by element epoch. The 2025
records and May through August 2026 are development history. September
through December 2026 formed the first chronological test set. No pair
spans the split. The first replay prompted a larger spatial allowance.
Subsequent replays on these dates are development evidence. The separate
winter interval below was acquired after that decision. A later publication
can establish consistency only.

## Provenance and reproducibility

The source and license pages were checked on 31 December 2026. The SatNOGS
query shape was
`/api/observations/?norad_cat_id=59112&start=YYYY-MM-DDT00:00:00Z&end=NEXT-DAYT00:00:00Z`.
SatChecker was queried with NORAD 59112 and Julian dates 2461261.5 through
2461405.5. Because both APIs are live, they may return different rows later.
The checked-in archive freezes the selected response values. Its SHA-256 is
`16f7507ace6d59535ed370fb99ef21594d512e3df4a848a075da52f6e6d404bd`.

## Separate winter control sample

[`sonate-winter.tle`](sonate-winter.tle) is a separate SatChecker sample
covering the 2026 winter and spring interval. It uses the same three-line
record layout and validity checks described above. Its first line gives the
UTC day of `date_collected`, followed by the source label
`satchecker-spacetrack` or `satchecker-celestrak`. The query requested NORAD
59112 over Julian dates 2461041.5 through 2461158.5. It returned 472 valid
rows and 303 distinct encoded TLE epochs, spanning TLE epochs 1 January through
27 April 2026. For each repeated encoded epoch, the earliest `date_collected`
row was retained. There were 169 repeated-epoch groups with differing printed
orbital fields between source rows. The earliest collected variant is kept.
The selected records include 129 Space-Track and 174 CelesTrak rows.

The sample was retrieved through IAU CPS SatChecker on 31 December 2026. The
SatChecker acknowledgement and source-specific redistribution qualifications
above apply. Its SHA-256 is
`9d4ecdecaeab39d9f747a5f05942da1873df5213ac454941feeb2ee84351830b`.

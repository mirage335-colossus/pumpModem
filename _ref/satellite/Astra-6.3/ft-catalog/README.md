# FT4 and FT8 callsign and grid evidence

**24 December 2026, Cedar Park date.** This is a sample of past contest
observations. It answers whether a received station has previously been
reported in that four-character Maidenhead square. It cannot establish
the operator's identity, current transmitter site, receiver coordinates
or clock accuracy. The [operator guide](../../../../docs/legacy-world-map.md#historical-callsign-and-grid-checks)
describes what happens during a scan.

## Source selection and provenance

* The [World Wide Digi DX Contest rules](https://ww-digi.com/rules/)
  specify FT4 and FT8 on six HF bands and a four-character grid exchange.
  The [public logs](https://ww-digi.com/publiclogs/) for
  [2025](https://ww-digi.com/publiclogs/2025/) and
  [2026](https://ww-digi.com/publiclogs/2026/) include the exchange as
  logged by the other station. A DG record alone need not distinguish
  which of FT4 and FT8 was used. No mode-specific reputation is inferred.
  I selected high-contact observers from the first 500
  [2025 scores](https://ww-digi.com/scores.htm?page=1&yr=2025&order=qso&size=500)
  and [2026 scores](https://ww-digi.com/scores.htm?page=1&yr=2026&order=qso&size=500)
  ordered by QSO count, using alphanumeric filenames and up to five
  per results QTH label. The sample included 64 and 96 logs respectively.
  Two 2025 files had inconsistent filename and on-air identifier and
  were excluded. The remaining 158 logs yielded 116,667 usable contacts.
* The [VHFdx activity rules](https://www.vhfdx.ro/index.php/vhf-uhf-ft8-activity/)
  specify FT8/FT4 on two metres and 70 cm and describe log checking.
  I used the public monthly results for January through December 2026,
  [144 MHz example](https://ft8activity.vhfdx.ro/results?month=12&band=144&year=2026)
  and [432 MHz example](https://ft8activity.vhfdx.ro/results?month=12&band=432&year=2026).
  There were 3,169 eligible station-round observations. These are repeated
  result entries with scored contacts. They do not expose independent
  measurements of the transmitter position.
* The facts were collected separately from the application. The snapshot
  contains independently reduced numeric station/grid/date associations.
  No original log, result page, name, address, equipment description, raw
  transmission or locator subsquare is included. The source organizations
  retain rights in their publications. Public access does not imply an open
  license for the original publications. Treat the packed identifiers as
  reversible and potentially identifying.

## Filters and coverage

[The offline reducer](build.py) accepts standard calls encodable without
hashes, aliases or slash suffixes. It requires valid four- or six-character
locators, reduces to four characters and rejects RR73. For HF it checks
the reporting call and its grid, the 24-hour contest interval, a contest
band, DG mode and a distinct worked call. Each reporting callsign counts
once toward the three-observer minimum, across bands and years. Two of
those observers must report in the same edition from different squares.
The date is the end day of the latest such edition. One late isolated
report cannot renew an old consensus.

For VHF/UHF the results link and displayed callsign must agree, with
at least five valid contacts in the round. Three distinct qualifying
months are required. Two bands in the same month cannot supply two months.
The date is the last qualifying round, using its scheduled Wednesday.
For either path, conflicting valid four-character squares anywhere in
the retained input exclude the call across both sources, even when one
square dominates. The newest qualifying date wins.

Of 12,834 candidate calls, 265 had competing squares. **4,689** met the
filters across **1,133** squares. Of these, 4,443 qualified on the HF
criterion alone, 209 on the VHF/UHF criterion alone and 37 on both.
This sample favors contest operators and particular regions. For example,
597 records are in JO, 556 in JN, 352 in PM, 342 in EM and 208 in FN.
Participation, scoring and the observer sample bias these proportions.
An absent station is ordinary. A move, club station or remote operating
site can produce an honest disagreement.

## Reproduction

The [input manifest](sources.sha256) identifies the exact source responses
collected on 24 December 2026 Central. To reproduce offline, place each
file under a temporary root using the relative path in the manifest.

| Manifest path | Source URL pattern |
|---|---|
| `YEAR/call.log` | `https://ww-digi.com/publiclogs/YEAR/call.log` |
| `vhf/BAND-MM.html` | `https://ft8activity.vhfdx.ro/results?month=M&band=BAND&year=2026` with unpadded month M |

Use the unmodified response bytes. Results pages may change. On digest
mismatch review the new source before revising the manifest. Never accept
an unchecked refresh. From the repository root, with the temporary input
root in `INPUT`, run

```bash
d=_ref/satellite/Astra-6.3/ft-catalog
python3 -B "$d/test_build.py"
python3 -B "$d/build.py" "$INPUT" "$INPUT/check.inc"
cmp "$INPUT/check.inc" src/gui/legacy/ft_catalog_data.inc
```

The [compiled array](../../../../src/gui/legacy/ft_catalog_data.inc) is
ordered by the native FT sender field. Each eight-byte record holds the
28-bit standard call in a 32-bit word, the one-based grid ordinal and the
UTC day since 1970 as 16-bit words. Source text SHA-256 is
`a5ce57582bf9affd09f4852c3cdb25ea2013fa59bf81b50b1d04f766a089c80a`.
The read-only table symbol in the local release GUI was 0x9288 bytes
(37,512 bytes). A compile-time check limits the whole array to 1 MiB,
requires sorted unique keys and checks field ranges. The native test
round-trips every key through the linked FT codec. The reducer has no
runtime role. No downloads, runtime database, profile reads or lookup
service are needed.

## Threat model and evidence

The following records the first implementation at `7b3ac95e`. The
[revised comparison](#live-traffic-first) below supersedes its preference
rules, conflict handling and replay results.

The [WSJT-X guide](https://wsjt.sourceforge.io/wsjtx-main_en.html)
describes operator-entered grids and standard messages. A valid
[FT codeword](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf) supplies a
decodable claim. Nothing in the comparison authenticates that claim.
An attacker who guesses a listed callsign but sends a different grid
loses that vote. A flood of unlisted identities competes in the ordinary
population, while matching reports can qualify separately. The
730-day horizon, 15-minute dispute memory, 250 km uplink horizon pad
and conflict thresholds are engineering choices without measured false
acceptance probabilities. The comparison uses the host-derived slot
date, so a badly set host clock can disable or mis-age the prior.

The [adversarial cases](../../../../tests/test_gui_legacy_ft_catalog.cpp)
synthesize receiver observations using real catalog keys. Six matching
senders over two slots at +40 ms beat 36 unlisted senders at −600 ms
reporting a distant region. Adding a second qualifying set of five
matching senders in that distant region with the other timing withheld
both estimates. A same-slot timing split exceeding 200 ms on one dial
also removes that sender's votes. The tests check stale data, portable
calls, missing grids, receiver change, a relay outside a claimed uplink's
horizon, withdrawal of an already computed footprint and unchanged
numeric export. [Motion tests](../../../../tests/test_gui_legacy_ft_motion.cpp)
check independent parked qualification and loss of a disputed contributor.

A coordinated set copying several valid pairs **can** produce a false
answer. The synthetic copied-pair case deliberately gets a +300 ms
answer. A false conflict can suppress a real caller, and flooding can
exhaust the fixed observation pools. Relaying, remote operation, ducting,
poor clock discipline or a misleading satellite identification can
also upset the model. Geographic agreement supplies no information about
whole FT cycles or embedded receiver latency. Keep independent checks
for consequential decisions.

### Retained radio replay

The local build ran `test_gui_legacy_stations --ft-captures` against
the [IC-7100 recordings](../measurements/hf-ft8-20261222/) from
22 December 2026. The first three counts are per burst, including
repeats. Selected timing votes are per caller after all checks.

| FT8 input | Explicit grids | Matched | Different grid | Selected timing votes | Estimated add to host |
|---|---:|---:|---:|---:|---:|
| 3.573 MHz | 10 | 7 | 0 | 6 | −78 ms |
| 7.074 MHz | 13 | 4 | 1 | 9 | −86 ms |
| 3.573 MHz holdout | 6 | 3 | 0 | 7 | −99 ms |
| 7.074 MHz holdout | 31 | 15 | 0 | 12 | −152 ms |

All four active files yielded phase suggestions. The two background
files yielded none. The reported discrepancy has no independently
established cause. The RS-44 FT4 replay yielded 14 timing frames in
six slots, without a known receiver-position truth test. These checks
demonstrate overlap with real traffic and continued decoding. They do
not measure spoof rejection rates or an improvement in absolute UTC,
position or speed accuracy.


## Live traffic first

**24 December 2026 revision.** The hypothesis to test is whether a
separate set of live callers with historical grid matches can identify
a grossly misleading result. The alternative is a robust estimate
from everyone heard, including those same callers. These samples overlap.
Their difference cannot be interpreted as the difference between two
independent Gaussian observations. The comparison uses deliberately
large engineering allowances and counts of distinct senders, grids
and slots. It provides no probability that a particular signal is false.

The [operating rules](../../../../docs/legacy-world-map.md#historical-callsign-and-grid-checks)
and [clock thresholds](../../../../docs/legacy-clock.md#ft-time-and-ft-frequency)
describe the current decisions. The comparison cannot fill in missing
measurements. It can rescue a component that does not have a usable
ordinary estimate. Replacing a usable component takes stronger evidence.
Separate, equally bounded histories keep catalog membership out of
ordinary timing, sample-scale and terrestrial position admission. Timing
and scale have 16 callers per population, with five frames per caller.
The two terrestrial region histories each hold up to 64 callers.
Motion and satellite geometry use common bounded observations, with
independent qualification of the subset. Slot repetition by one station
does not demonstrate geographic diversity.

### Why location is a limited check on time

The [WSJT-X guide](https://wsjt.sourceforge.io/wsjtx-main_en.html)
describes operator-entered locations and synchronized transmit periods.
A grid does not establish when the remote radio actually keyed. As a
scale check, half Earth's circumference at 6,371 km radius divided by
299,792 km/s gives about 67 ms. This is a geometric reference for a
short path along Earth's surface, **not** a bound on RF propagation,
long paths, station timing or processing delay. An FT slot phase cannot
locate the receiver from these calls. The 500 ms minimum separation for
a phase override allows much larger errors. Even a 600 ms difference
does not qualify if each allowance is 235 ms, since 1.5 × (235 + 235)
is 705 ms. For relayed FT4 we can separately check whether a sender
could see the satellite, given the predicted subpoint and orbital height.
Received signal strength alone cannot establish transmitter power,
antenna pattern, the number of physical transmitters or their distribution.

### Decision and replay checks

The [synthetic cases](../../../../tests/test_gui_legacy_ft_catalog.cpp)
include the previous six versus 36 example. The large phase and
geographic discrepancies still trigger the comparison. A second
disjoint qualifying group of listed stations now makes the comparison
ambiguous and leaves the ordinary majorities available. Smaller gaps,
a noisier reference, weak diversity, a corroborated multi-band area,
a relocated station and an unlisted majority with compatible timing
exercise different reasons to keep the ordinary estimate. A copied
identity can still pass. False same-slot collisions can suppress real
callers. Neither an empty list nor an arbitrarily crowded one is
evidence that the model is correct.

Replaying the same retained recordings with the revised estimator gave
the following results. The allowance is the largest retained caller's
fit allowance plus its own absolute residual, maximized over callers.
It is not a confidence interval.

| FT8 input | Population used | Callers | Add to host | Allowance |
|---|---|---:|---:|---:|
| 3.573 MHz | All eligible | 5 | −59 ms | 208 ms |
| 7.074 MHz | All eligible | 9 | −104 ms | 244 ms |
| 3.573 MHz holdout | All eligible | 7 | −99 ms | 206 ms |
| 7.074 MHz holdout | Matching subset | 9 | −119 ms | 240 ms |

The crowded 7.074 MHz holdout initially lost its estimate. Some coarse
160 ms measurements near the edge of the phase cluster exceeded the
250 ms total allowance. Removing all failing edges together and
rechecking the original majority and slot requirements recovered a
usable subset. The 250 ms limit stayed fixed. Both background captures
again supplied no calibration. The six RS-44 FT4 slots again yielded 14
timing frames. These recordings contain no independently labeled spoofing
or navigation truth. None supplied a qualified audio-scale correction.

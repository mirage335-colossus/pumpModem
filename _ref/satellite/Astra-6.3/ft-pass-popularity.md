# Public FT4 activity and satellite ratings

**Dated evidence · 26 December 2026 · Astra-6.3**

The compact **FT/run** column (FT in Matrix) shows mean completed contacts per
publicly reported FT4 activity run where the data support a number. Other
entries use Low, Rare, or V low for sparse or interrupted service, a dash for
inapplicable modes and ? for an unassessed satellite. The labels summarize public FT4 reporting volume,
observed activity and mode compatibility. They are an operator-oriented
popularity cue, not a prediction that a particular pass will work or a link
margin measurement. A low label can reflect rare availability or inconvenient
operation and should prompt conservative planning. It cannot, by itself,
separate those causes.

## Recent public FT4 pass sample

The [OscarWatch pass table](https://oscarwatch.org/spots/passes) groups FT4
activity into reporting runs. Its [spot documentation](https://www.oscarwatch.org/docs/satellite-spots)
describes the reporting records and distinctions between stations and
contacts. Two dated first-page snapshots were counted, with all 25 rows
in each snapshot retained, including runs with no listed completed contact.
The windows do not overlap:

| Snapshot window (UTC) | Rows represented | RS-44 runs with contact | JO-97 runs with contact | QO-100 runs with contact |
|---|---:|---:|---:|---:|
| 18 Dec 13:00–19 Dec 12:48, 2026 | 1–25 of 1,323 | 15/17; 172 contacts | 5/6; 14 contacts | 2/2; 511 contacts |
| 21 Dec 11:33–22 Dec 12:26, 2026 | 1–25 of 1,388 | 12/14; 230 contacts | 4/9; 8 contacts | 2/2; 277 contacts |
| **Pooled sample** | **50 displayed rows** | **27/31 (87%); 402 contacts; 13.0/run** | **9/15 (60%); 22 contacts; 1.5/run** | **4/4 (100%); 788 contacts; 197/run** |

The percentage is the fraction of the **reported active FT4 runs in this
sample** with at least one listed completed contact. It is not the fraction of
all predicted passes that produced a contact: silent passes are absent from
this view. The count also depends on reporters, grouping, and the database
snapshot. OscarWatch groups can split after a gap of more than 20 minutes, so a
run is not necessarily one local pass or one continuous transmission.
Contacts per run is a rough public-volume indicator, not unique-user count,
signal quality or receiver sensitivity. The source supports FT4 activity
counts here, not an FT8-specific denominator. The [traffic-report review](automatic-traffic-reports.md)
describes further source and interpretation limits.

QO-100 is geostationary and its reported runs can last much longer than a
single LEO pass. Its 4/4 result and 197 contacts per run are therefore shown
separately from the LEO comparison; they must not be interpreted as a
per-pass advantage. The four observations are also too few to establish a
stable long-term rate. The [QO-100 narrowband guidance](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/)
and current operator instructions remain controlling for any operation.

## Qualitative labels for the bundled satellites

The app's satellite catalog contains the following spacecraft or separately
named operating entries. Tunnel-only acquisition targets are included too.
AO-7 A and B are two modes on one spacecraft. ISS packet, voice and SSTV
entries likewise refer to one spacecraft.

| Satellite / entry | Suggested label | Basis and limit |
|---|---|---|
| **RS-44** | **High** | Highest recent LEO FT4 volume in this sample: 402 contacts across 31 reported active runs. Independent operator reports and the [dated reception studies](rs44-live-reception.md) document FT4 use, while also showing deep fading and uncertain individual uplinks. Popularity is not a guarantee of an easy omnidirectional path. |
| **JO-97** | **Moderate** | Recent activity is present but much lower than RS-44: 22 contacts across 15 reported runs. Reports describe successful FT4 operation, while telemetry loss and changing availability complicate passive verification. See the [JO-97 field evidence](jo97-live-reception.md) and [operator FT4 account](https://ericaslab.dev/post/ft4_on_sats/). |
| **QO-100 NB** | **High (GEO, separate)** | All four sampled activity runs included contacts and public volume was high. Its GEO geometry, long runs, microwave ground equipment, continuous transponder and different access constraints make this rating incomparable to LEO per-pass labels. |
| **AO-73 U/v** | **Low / sparse evidence** | Operator evidence establishes occasional FT4 use, but the sample is too limited for a pass success percentage. Deep fading and temperature-dependent frequency displacement are operational complications. Preserve “sparse evidence” rather than treating an incomplete survey as a measured zero. |
| **AO-7 A and B** | **Low / intermittent** | Sunlight-dependent mode changes and oscillator drift make usable opportunities intermittent and frequency acquisition inconvenient. Historical reports of FT4 or other digital activity do not establish regular current use. A zero in a short sample would be absence of evidence, not proof of no historical contacts. |
| **FO-29 V/u** | **Not currently FT4/FT8 eligible** | The bundled operating guidance says SSB/CW only. Historical digital decodes do not override the current operator restriction. Keep this distinct from popularity and from a measured zero. See [operating requirements](operating-requirements.md) and [AMSAT's current service notices](https://www.amsat.org/ans-081-amsat-news-service-bulletins/). |
| **TO-108 U/v** | **Very low compatibility in short-on state** | The [AMSAT transponder description](https://www.amsat.org/two-way-satellites/to-108/) reports an intermittent relay with roughly 2-second-on / 5-second-off behavior. A complete ordinary FT4 transmission lasts longer than that short on-window, making complete-frame use incompatible during that state. However, [AMSAT's April 2021 bulletin](https://www.amsat.org/ans-108-amsat-news-service-weekly-bulletins-for-april-18-2021/) records longer operating windows. Do not call its historical contact rate zero: short-window compatibility and historical activity are different questions. |
| **LASARsat CW** | **Not applicable** | The catalog entry is a CW beacon/telemetry receiver, not an FT4/FT8 linear relay. No FT popularity percentage is meaningful. |
| **SO-50 FM** | **Not applicable** | FM repeater service does not provide the linear SSB transponder path assumed by satellite FT4/FT8 reports. |
| **ISS / ARISS** | **Not applicable to listed packet/voice entries** | These catalog entries are FM packet and voice services, not FT4/FT8 linear-transponder routes. No comparable FT activity denominator is available. |
| **SONATE-2** | **Not applicable** | Tunnel's listed APRS digipeater and CW telemetry are distinct from a linear FT4/FT8 transponder. Its mode and activation windows require their own evidence. |
| **AO-129** | **Not applicable** | Tunnel lists the 9,600-baud GMSK/CCSDS carrier as track-only. This is not an FT4/FT8 service. |

“Not applicable” is not a low popularity score. It means the currently listed
service is not a comparable FT4/FT8 path. Where a satellite has a compatible
path but the survey is thin, “sparse evidence” is preferable to zero. The
qualitative categories are intended to orient operators; they do not establish
population-wide probabilities or an automatic transmit-power setting.

## Source and date limits

The reported counts come from two OscarWatch pass-table views covering
dates between 18 and 22 December 2026. The first displayed 1–25 of 1,323 rows for
18 December 13:00 through 19 December 12:48 UTC. The later view displayed
1–25 of 1,388 for 21 December 11:33 through 22 December 12:26 UTC. Rows were
counted as rendered, including entries with zero contacts. The query, page
ordering, grouping rules and future edits to the public service can change
these results. This is a small, report-active sample, not a random selection
of satellite passes or stations.

The [FT4 satellite evidence](ft4-satellite-evidence.md),
[worldwide operating survey](operational-ssb-satellites.md),
[operating requirements](operating-requirements.md), and dated field studies
retain broader mode, service and reception context. Those reports span
different dates, regions, hardware and selection methods. They support
qualitative context but do not supply a uniform fleet-wide FT4/FT8 denominator.
Revisit these labels when a larger, dated sample is available, and keep the
sample period in the forecast help and this table.

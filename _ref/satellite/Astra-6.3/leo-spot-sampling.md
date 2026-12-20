# What reported LEO contacts can tell the simulator

Evidence reviewed 20 December 2026. This note supplements the [survey of automatic reporting](automatic-traffic-reports.md), [FT4 evidence](ft4-satellite-evidence.md), [antenna discussion](antennas-and-local-channel.md) and [GEO spot study](spot-sampling.md). All lookups were part of this research. Data Pump needs no account, reporting client, internet connection, remote decoder, or downloadable traffic feed.

**The most defensible conclusion is that RS-44 and JO-97 can have both sparse and busy FT4 activity.** Some operators have logged contacts using verticals or eggbeaters. The data do not measure the fraction of passes audible at a particular location with a 0 dBi antenna and an IC-7100. They also do not establish that a satellite was silent when nobody reported it.

## One dated sample of activity

The [OscarWatch pass table](https://www.oscarwatch.org/spots/passes) grouped FT4 activity on one spacecraft until a gap longer than 20 minutes. I used all 25 consecutive rows shown as 1–25 of 1,340, with group starts from 2026-12-19 05:45 through 2026-12-20 11:19 UTC inclusive. I excluded one QO-100 row from the LEO calculation. The remaining 24 rows contained only the two satellites below. The sample is short, includes a weekend, and can change as the site ingests more reports. For instance, the RS-44 group at 12:48 UTC on 19 December was reported as 42 minutes in an earlier view and 48 in the sample used here.

| Satellite | Groups | Duration in minutes | Stations heard | Reporting stations | Grid squares | Completed / attempted contacts |
|---|---:|---:|---:|---:|---:|---:|
| RS-44 | 17 | 4 / 18 / 48 | 1 / 14 / 37 | 1 / 5 / 14 | 2 / 16 / 34 | 207 / 439 |
| JO-97 | 7 | 5 / 10 / 13 | 2 / 7 / 8 | 1 / 4 / 7 | 3 / 7 / 10 | 30 / 43 |

Each triple is the minimum, median and maximum of that column over the groups for that satellite. Sort each column independently and take the central observation. Contact columns are sums of the site's inferences, including zeroes. The [spot documentation](https://www.oscarwatch.org/docs/satellite-spots) counts grids of reporters as well as heard stations. Contact reconstruction depends on which parts of the exchange reached participants in the reporting service. The denominators omit unreported attempts, so dividing the last two numbers would misrepresent the success probability.

One group may follow activity across several ground stations and span successive local windows of visibility. A 48-minute group cannot be substituted for the length of a local pass. Likewise the aggregate count of stations is not a count of simultaneous carriers. No single station could be expected to see all of the reported grids.

### Selected groups with level information

The following are contrasting **examples**, selected for the availability of detailed summaries. These come from the search-indexed content of the linked individual pages. Direct detail-page retrieval was inconsistent. The first-page sample above was independently available, and these examples extend outside its date range. All times are UTC in December 2026.

| Start and source | Minutes | Stations / reporters | Reports | CQ | Peak reports/minute | Median reported SNR |
|---|---:|---:|---:|---:|---:|---:|
| [RS-44, 7th 04:11](https://oscarwatch.org/spots/passes/1072) | 13 | 11 / 1 | 181 | 68 | 23 | −2 dB |
| [RS-44, 11th 19:04](https://oscarwatch.org/spots/passes/1158) | 38 | 22 / 7 | 566 | 219 | 56 | −10 dB |
| [RS-44, 18th 13:00](https://oscarwatch.org/spots/passes/1302) | 8 | 26 / 1 | 240 | 43 | 40 | −10 dB |
| [JO-97, 16th 09:55](https://oscarwatch.org/spots/passes/1257) | 4 | 1 / 2 | 10 | 10 | 3 | −9 dB |
| [JO-97, 19th 09:34](https://oscarwatch.org/spots/passes/1323) | 13 | 7 / 6 | 231 | 42 | 40 | −8 dB |

The 18 December RS-44 entry averages 30 reports per displayed minute from a single reporter. There are eight 7.5-second FT4 slots per minute. If each report represents one distinct decoded signal in a slot, that is about 3.75 decoded signals per slot, with rounding at group boundaries. This supports testing simultaneous signals. Raw timestamps and identities are needed to rule out duplication. The JO-97 entry on the 16th recorded ten CQ reports without any inferred contact. A simulator that created traffic only for completed QSOs would omit it entirely.

## Which antenna heard it?

* [ON8NT's notes](https://www.pennineham.org.uk/members-blogs-and-reports/on8nt-notes) explicitly pair a Diamond V2000 vertical, IC-9700, no preamp and a 5 W setting with two JO-97 FT4 entries on 10 and 18 May 2026. The listed separations are 321 and 376 km. The April RS-44 vertical log includes a 6,770 km entry on the 14th. These are terrestrial station separations. They are not slant ranges. The August JO-97 log used a five-element log-periodic directional antenna for seven entries on six dates. September permits either antenna and cannot be assigned to either group per contact. The published vertical entries provide evidence of feasibility, with no count of failed attempts and no matched directional comparison.
* [AG7NR, slides 13–24](https://www.bester.com/ag7nr/AG7NR%20-%20Experimenting%20with%20Digital%20Mode%20FT4%20via%20Satellite%2020211020.pdf#page=20) describes three indoor RS-44 FT4 contacts on 2 September 2021 with 2.4 W uplink, eggbeater antennas and a station using preamplifiers, frequency reference and computer-controlled tracking. An indoor setup, a later tilted attic installation and the clock-reference experiment constitute different conditions. Do not collapse them into a single omnidirectional receiver calibration.
* [One RS-44 FT8 contact](https://ericaslab.dev/post/ft4_on_sats/) and [reported difficulty reproducing LEO FT8](https://www.minikits.com.au/leo-satellite) justify an occasional FT8 scenario alongside the much better evidenced FT4 scenario. [A50QO's expedition](https://www.qsl.net/a50qo/operating.html) listed FT4, CW and SSB on RS-44, with no RS-44 FT8 in its mode table. Neither the expedition nor the FT4-only group list measures an FT8 fraction.
* [An AO-73 demonstration](https://amsat-uk.org/2021/08/15/guide-to-using-ft4-on-satellites/) and unsuccessful AO-73 trials in both cited operator accounts support a conditional experimental case. They do not establish routine AO-73 traffic. For AO-7, TO-108 and FO-29 retain the [mode-specific operational, evidence and historical limits](automatic-traffic-reports.md). Sparse reporting cannot justify filling every pass with digital calls.

An antenna may be approximately omnidirectional in azimuth yet have substantial gain at low elevation and a deep null overhead. Record realized gain in the actual satellite direction and polarization, obstruction, pointing, preamp, feed loss, receiver noise and AGC state where available. A directional antenna pointed away can perform worse than a vertical. Preserve an **unknown** antenna class and a separate class for mixed or ambiguous equipment. Inferring antenna type solely from SNR and then using that type to explain SNR would be circular.

## Moving one report to a different receiver

[OscarWatch's FT4 documentation](https://www.oscarwatch.org/docs/ft4) gives the WSJT-X reference bandwidth of 2,500 Hz. Under a flat noise spectrum, add \(10\log_{10}(2500)=33.98\) dB to obtain an approximate carrier-to-noise-density ratio in dB-Hz. A reported −8 dB corresponds to about 25.98 dB-Hz. Do not use the width of a displayed FFT bin or the occupied modulation bandwidth in that conversion. A decoded message may also contain the **other** station's report. Preserve direction and use the decoder's own estimate for its receive path.

For the same carrier, same time and a downlink dominated by local receiver noise, a first-order receiver change in dB is

\[
\Delta S \approx (G_2-G_1) - (L_2-L_1)
  - 10\log_{10}(T_2/T_1) - 20\log_{10}(\rho_2/\rho_1).
\]

Here \(G\) is receive gain toward the spacecraft, \(L\) includes remaining propagation and polarization losses, \(T\) is system noise temperature at the same reference plane and \(\rho\) is downlink range. Count feed loss once. This assumes equal spacecraft EIRP in both directions. At the same range and temperature, −8 dB measured at +10 dBi would become approximately −18 dB at 0 dBi under those assumptions. Doubling noise temperature costs another 3.01 dB. Neither number establishes a decoder cutoff.

If uplink or forwarded noise matters, vary only the downlink term of the [two-leg model](pass-link-budget.md). In linear units, \(1/x_{\rm end}=1/x_u+1/x_d\). An end-to-end SNR by itself cannot determine the two terms. For a change of −10 dB on the downlink, the end-to-end change approaches −10 dB in the downlink-limited case and approaches zero in the uplink-limited case. Keep the interval when the split is unknown. Applying the entire gain correction to a forwarded-noise-limited report would overstate the penalty.

## A power consistency check for suspect reports

The [RS-44 example in the link study](pass-link-budget.md) uses 5 W reported total output, also listed in [AG7NR's comparison, slide 5](https://www.bester.com/ag7nr/AG7NR%20-%20Experimenting%20with%20Digital%20Mode%20FT4%20via%20Satellite%2020211020.pdf#page=5). [AMSAT](https://www.amsat.org/two-way-satellites/rs-44/) describes deep rotation-related fades. The following **conditional** upper envelope assumes the full 5 W is available, 0 dBi spacecraft directional gain, 435.640 MHz downlink, 3 dB total additional loss, 500 K ground system temperature and 2,500 Hz reference bandwidth. It ignores uplink noise, interference, compression and backoff to make the allocation generous. Use free-space loss \(L_f=20\log_{10}(4\pi f\rho/c)\), in SI units. For ground receive gain \(G_r\) in dBi, a share \(a\) of total output and Boltzmann's constant \(k\),

\[
 S_{\rm max}=10\log_{10}(5a)+G_r-L_f-3-10\log_{10}(k\cdot500\cdot2500).
\]

The thermal noise is −167.63 dBW. Four equal carriers cost 6.02 dB each relative to one. For a 500 Hz actual noise measurement the same carrier would have 6.99 dB higher C/N, but a WSJT-X report already referred to 2,500 Hz keeps the original convention.

| Slant range | Free-space loss | 0 dBi, one carrier | 0 dBi, four equal carriers | +10 dBi, one carrier | +10 dBi, four equal carriers |
|---|---:|---:|---:|---:|---:|
| 1,300 km | 147.51 dB | +24.11 dB | +18.09 dB | +34.11 dB | +28.09 dB |
| 3,307 km | 155.62 dB | +16.00 dB | +9.98 dB | +26.00 dB | +19.98 dB |

For a hypothetical +20 dB report at 1,300 km and 0 dBi, the least required output under this model is \(5\,10^{(20-24.11)/10}=1.94\) W. One such signal fits. Four **distinct simultaneous** signals each at +20 dB would require 7.76 W in total. The same four at +10 dBi receive gain need only 0.776 W. At 3,307 km the single +20 dB report at 0 dBi already needs 12.56 W. A −10 dB report at 1,300 km requires only about 1.94 mW at 0 dBi under the same idealizations. These are illustrative inverse calculations, not actual radiated powers of the listed stations.

The [power consistency study](spot-power-check.md) provides a [standalone calculation](calculations/spot-power-check.cpp). With that program, the arguments `435.64 1300 5 0 0 500 3 2500 0 20 20 20 20` reproduce the four-carrier example without an uncertainty allowance. Change the fifth argument to `10` for the directional comparison. A zero allowance is suitable for checking arithmetic only.

Only sum **linear** minimum powers for distinct emissions known to overlap at the relay. Separate receiver sightings of one emission are repeated measurements. Use the most demanding credible lower bound for that emission, with receiver and satellite pattern uncertainties propagated. A group peak per minute or a count of callers over a pass cannot establish concurrency. Equal sharing is one scenario, not a rule. When comparing unequal signals, infer each required power separately. A PEP rating, beacon power, uncertain equipment, estimated range or unknown satellite pattern may preclude a hard screen entirely.

Flag a report for review only if the most favorable supported combination of gain, temperature, EIRP, range, bandwidth convention, SNR error and timing still fails. Preserve the raw value and reasons. First check units, local receiver gain, translated frequency, direct terrestrial reception, duplicated decodes, another satellite and incorrect satellite selection. A plausible power only supports consistency. It cannot identify the relay or prove that a QSO occurred. This research check is not a transmit veto or an automatic rejection of real received messages.

## Consequences for the offline simulator

The [native generator](../../../src/gui/satellite_traffic.cpp) constructs waveform samples for an illustrative active pass. The nominal sinusoidal peak of 0.02671 against 0.06 RMS white noise over 4 kHz gives \(10\log_{10}[(0.02671^2/2)/(0.06^2\cdot2500/4000)]\approx-8\) dB before geometry, fades and finite relay noise. This value falls inside the example medians. Assigning that reference to a 1,000 km, 0 dBi LEO receiver is an explicit **scenario choice**. There is no evidence that the anonymous reporting stations shared that geometry or receiver gain. The simulated range dependence, activity cadence, simultaneous callers, gain ceiling, individual levels and approximate FT8 frequency of occurrence should be stress-tested separately. Receiver gain in dB changes sample amplitude by \(10^{G/20}\) before the relay-noise limit. Strong station reports cannot justify an unlimited gain improvement.

Exercise sparse CQ-only periods, overlapping stations, absent users, an inactive relay, antenna nulls and terrestrial interference as well as active passes. Only a decode of actual generated audio with a valid transmitted grid belongs on the coverage map. A grid identifies a reported cell, with no precision beyond its encoding. Power alone has no transmitter location. Do not copy a skimmer's own grid, a synthetic sender location hidden from the decoder, a cached callsign location or a guessed contact partner into a decode.

For a better empirical model, retain one row per receiver, slot, frequency and decoded message, with uncertainty in time and RF reference. Associate duplicates across receivers only when mode, timing, frequency translation and content agree. Preserve separate paths for estimating level variation. Group by satellite, transmitter and receiver hardware, gain class, elevation, local time and region. Train on complete passes and hold out other passes and entire receivers. Weight an outage or weak pass only when the receiver actually covered that frequency, time and mode. Record off-pass and adjacent-channel controls. Report decoder misses separately from unavailable opportunities. Without monitored silent windows, a detection-censored spot list cannot determine an absolute activity probability or recover the missing weak-signal tail.

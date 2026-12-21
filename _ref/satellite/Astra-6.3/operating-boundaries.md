# Operating boundaries for satellite paging

This note examines the proposed use of Matrix Modem through a shared amateur
linear transponder. The intended country, licence privileges, satellite,
traffic purpose and control arrangement are unspecified. The United States and
United Kingdom examples illustrate how to examine a deployment. They do not
establish permission for it. The source material was checked in December 2026.
Rules, permits, operator terms and band plans can change. Consult the relevant
administration and satellite operator before any over-the-air use.

## Separate the decisions

A technically decodable waveform can still be unsuitable for a particular
service. Five questions each need an answer.

| Question | Evidence needed | Why it matters |
|---|---|---|
| Who operates and why? | Station licence, control operator, location, purpose, counterparties and regularity | Personal intercommunication, commercial paging and emergency support can have different treatment. |
| Which station and frequencies? | Earth-to-space assignment, actual uplink including Doppler, equipment privileges, satellite authorisation and operating notices | A satellite downlink observed by a receiver does not establish a lawful uplink. |
| What emission and content? | Modulation and occupied bandwidth, actual coding, key use, identification and any third-party traffic | Feeding digital audio into an SSB transmitter does not make its emission a voice contact. |
| How is the station controlled? | Local, remote or automatic control, ability to interrupt, failure behavior and any specific authorisation | A computer scheduling transmission is not by itself an authorisation for unattended operation. |
| What does the shared operator allow? | Current mode, band plan, power limits, monitoring instructions, operating schedule and explicit restrictions | The operator may impose stricter conditions than national rules or a broad band allocation. |

The amateur service definition in ITU Radio Regulations Nos. 1.56 and 1.57
centres on self-training, intercommunication and technical investigations with
a personal aim and without pecuniary interest. The [ITU Radio Regulations
publication page](https://www.itu.int/pub/R-REG-RR) identifies the 2024
edition and revisions. The [ITU small-satellite handbook, section
3.5.1.10](https://www.itu.int/dms_pub/itu-r/opb/hdb/R-HDB-65-2023-PDF-E.pdf#page=47)
explains why amateur-satellite use must meet those definitions and discusses
administrative notification. An amateur allocation alone is insufficient.
Article 25 addresses international communications and obscuring meaning. The
[2024 text of Article 25](https://search.itu.int/history/HistoryDigitalCollectionDocLibrary/1.49.48.en.101.pdf#page=334)
sets out Nos. 25.1, 25.2, 25.2A and 25.3, including the space-command exception
to the cross-border obscuring provision. Check applicable national implementation and subsequent revisions for the
intended use. The international provisions and national permissions operate
at different levels.

## What Matrix actually sends

The [Matrix guide](../../../docs/matrix-modem.md) and
[waveform specification](../../../_appraisal/matrixModem-FSK.md) describe a
coded M-FSK waveform, one DATA tone at a time in the ordinary schedule, with
optional Helper, Auxiliary and transmitted noise cover. The complete occupied
spectrum includes ramps, tone changes, hopping, optional components, transmitter
nonlinearity and frequency error. A single-tone spacing or nominal channel
width does not establish measured occupied bandwidth. The planner has
substantially different profiles, including long-duration modes. No satellite
suitability or emission authorisation follows from the HF or terrestrial
simulation results.

The Console offers a public Amateur key and a private keyfile. The public
key is a known zero-root configuration with normal waveform behavior and
no confidentiality. The source implements a confidentiality stream and
payload mask even in that configuration. Private key material supports
confidential operation. The distinction matters because a publicly known
transform, a private transform used to hide meaning, a keyed placement
schedule, and an authentication tag serve different purposes. The actual
intent and accessibility of the message and technique need examination.
The source alone cannot settle how an administration would classify the
modem's published waveform, keyed hopping or particular use. Inspect
[Crypto::amateur and confidentiality_stream](../../../src/crypto.cpp),
[the key interface](../../../include/datapump/crypto.hpp) and
[the Matrix schedule and payload mask](../../../src/matrix/modem.cpp).
A public key cannot provide privacy. A private key intended to hide content
raises a direct regulatory concern. Publishing software does not by itself
prove that every waveform and code is permitted.

The optional Auxiliary can carry callsign metadata alongside the Helper
or on its own. Both can be disabled. Two different playback modes matter.

* For ordinary DATA, [PlaybackCarrier and the calibrated path](../../../src/matrix/audio.cpp)
  pass the selected key to [CarrierWaveform](../../../src/matrix/carrier.cpp).
  Its record preparation supplies this key to
  [metadata_packet](../../../src/helper_metadata.cpp), which masks the
  character fields. See also the [keyed Auxiliary fixture](../../../tests/test_matrix_auxiliary.cpp#L543).
  A listener with only the Amateur key should not be assumed to read a
  private-key callsign. The time phase alone does not identify the operator.
* For **Transmit noise**, the [manual](../../../docs/matrix-modem.md#transmit-noise)
  and [noise help](../../../src/gui/matrix/screen.cpp#L10) specifically
  describe a public Auxiliary even when a private configuration is selected.
  The [playback selection](../../../src/matrix/audio.cpp#L1329) uses a temporary
  DATA key and the public Amateur key for that Auxiliary. This exception
  does not apply to ordinary private DATA. The [guarded experiment](../../../src/matrix/helper.cpp#L163)
  with an empty public callsign is another distinct case.

These are source observations. A callsign can be empty, incorrectly decoded
or absent during a fade. Verify the actual build and capture before relying
on identification. No demonstrated property of this metadata establishes
that it meets a jurisdiction's specified method or interval. A public
callsign also has privacy implications. Noise cover and apparently random
symbols do not by themselves establish an authorised propagation beacon.

## United States example

The [official 2025 edition of 47 CFR Part
97](https://www.govinfo.gov/content/pkg/CFR-2025-title47-vol5/xhtml/CFR-2025-title47-vol5-part97.html)
is the primary text used here. Consult the [current eCFR Part
97](https://www.ecfr.gov/current/title-47/chapter-I/subchapter-D/part-97)
for later changes. The following is a research checklist and interpretation
of those provisions.

| Provision | Relevant issue for this proposal |
|---|---|
| §§97.3, 97.209 | Any amateur station may be an Earth station subject to the control operator's privileges. §97.209 lists, among others, 144–146 and 435–438 MHz for Earth stations. Check the actual frequency, allocation, sharing restrictions and licence privileges. |
| §§97.101, 97.109 | Control operator duties and control modes remain applicable. §97.109 permits automatic control only for stations specifically designated. Local and remote control require the operator at the control point. |
| §97.221(a)–(c) | The automatically controlled digital station rule excludes Earth stations. Its provisions for other stations therefore cannot by themselves authorise automatic Earth-station paging. An automatically controlled spacecraft does not confer that authority on a ground station. |
| §§97.111, 97.113(b) | Two-way message exchange and specified one-way uses have distinct provisions. Examples include brief station adjustments, establishing contact, emergency communications, information bulletins and telemetry. A one-way private page does not automatically become a bulletin or a two-way exchange. Examine the purpose and actual exchange. |
| §97.113(a)(2)–(5) | Compensation, pecuniary interest, messages encoded to obscure meaning and regular communications reasonably furnished by other radio services raise separate issues. Private encrypted message content is particularly problematic. Whether a publicly keyed waveform is considered obscuring depends on its actual purpose and use. |
| §§97.115, 97.117 | Third-party and international communications have separate conditions. A page created on behalf of another person, or exchanged across borders, needs its own review. |
| §97.119 | The assigned call sign is ordinarily required at the end of each communication and at least every ten minutes during it. The specified means include CW, English phone and RTTY using a specified digital code under the stated conditions. The optional Matrix metadata is not established as a permitted identification method. |
| §§97.305, 97.307, 97.309 | Check authorised emission types, frequency, code and technical limits together. §97.309(a) lists Baudot, AMTOR and ASCII and publicly documented techniques facilitating communications with specified codes. §97.309(b) permits unspecified codes subject to conditions including international agreements, no obscuring purpose and possible FCC restrictions or record requirements. Public source alone does not establish classification. |
| §§97.307, 97.313 | Necessary bandwidth and spurious emissions matter. Use minimum power necessary. §97.307(f)(5) and (6) give particular symbol-rate and bandwidth limits on 2 m and 70 cm respectively, while other paragraphs and the satellite operator may impose additional constraints. |

The 2025 text of §97.307(f)(5) specifies up to 19.6 kilobaud and 20 kHz on
the relevant 2 m data frequencies, and (f)(6) specifies up to 56 kilobaud
and 100 kHz on the 70 cm band. These are regulatory limits for the stated
categories. They do not allocate a channel to Matrix or replace the satellite
and operator band plan. Check §97.305(c), §97.309 and §97.209 together.
The 145.8–146 MHz satellite range also requires careful attention to
applicable allocations and operating practice. §97.303 and the frequency
allocation table contain sharing obligations, including conditions on 70 cm.
Power, geography and service status can matter. The US definition of
bandwidth in §97.3(a)(8) uses 26 dB attenuation outside the band relative
to the mean power inside it. Record the measurement method and check its
applicability to the actual emission. A 99% occupied-bandwidth figure alone
does not establish that definition.

A short test is potentially relevant to §97.111(b)(1) or §97.305(b), subject
to their terms and emission restrictions. A periodic sounding or an
unsolicited page needs a separate analysis of purpose, frequency, control and
operator restrictions. A repeating signal described as telemetry or a beacon
does not acquire those statuses through its label. §97.203 permits beacon
one-way transmissions, but its automatic-control segments in paragraph (d)
do not include the 144–146 or 435–438 MHz satellite segments. §97.213 concerns
telecommand of a terrestrial amateur station and has control-link and failure
conditions. It is not a general grant for unattended paging.

## United Kingdom comparison

[Ofcom's licence conditions booklet OFW611](https://www.ofcom.org.uk/__data/assets/pdf_file/0027/62991/amateur-terms.pdf)
provides the primary UK example. Condition 6 paragraphs 19–21 address
encryption for obscuring meaning, transmissions for general reception and
identification. The general-reception exceptions include initial calls,
specified groups with separately established communication, and messages
from a beacon or data station for reception by amateurs. Their conditions
matter when considering a broadcast-like page. Paragraphs 10–11 address
remote and unattended operation, including prompt termination. Paragraphs
12–18 provide additional conditions for beacons, repeaters, gateways and
data stations. A transponder user does not automatically become one of those
station types. Condition 6 and the individual licence schedules need to be
read together.

[Ofcom's guidance, sections 3.6.3.3 and
3.6.3.4](https://www.ofcom.org.uk/siteassets/resources/documents/manage-your-licence/amateur/amateur_radio_licence_guidance_for_licensees.pdf)
explains encryption and general-reception messages, including the separate
User Service provision. Ofcom's
[licensing-framework statement, paragraphs
3.205–3.208](https://www.ofcom.org.uk/siteassets/resources/documents/consultations/category-2-6-weeks/263174-amateur-radio-licensing-framework/associated-documents/statement-updating-the-amateur-radio-licensing-framework?v=330563#page=53)
explains that codecs and modes are not automatically encryption merely
because their specification is commercially available. This helps distinguish
technical coding from an intent to conceal. It does not decide the status of
Matrix's private confidentiality or every keyed waveform. The [Ofcom licence
information page](https://www.ofcom.org.uk/spectrum/radio-equipment/amateur-radio-info)
links the applicable conditions, coordination notice and guidance. The
[licensing update record](https://www.ofcom.org.uk/spectrum/radio-equipment/licensing-updates)
notes completion of later implementation phases in October 2025.
Requirements depend on the station and circumstances. Cross-border links
also raise the ITU Article 25 questions above.

## Operator instructions and coexistence

The [IARU Region 2 band-plan page](https://www.iaru-r2.org/en/reference/band-plans/)
explains that observance is generally voluntary, with some administrations
incorporating plans into national regulation. Region and satellite
specificity matter. The [IARU Region 1 VHF
handbook](https://www.iaru-r1.org/wp-content/uploads/2024/11/VHF_Handbook_V10_02.pdf#page=103)
recommends monitoring one's own downlink and other users, avoiding occupied
frequencies, reducing power when blocking is apparent and adhering to the
satellite band plan. These operating recommendations are not a universal
statute. Operators can impose their own conditions.

* [AMSAT's March 2026 FO-29 notice](https://www.amsat.org/ans-081-amsat-news-service-bulletins/)
  reports that the Japanese licence authorises A1A and J3E on its linear
  downlink and excludes digital modes. It specifically names FT8, FT4, PSK31
  and Olivia. The satellite's ability to pass an audio waveform does not
  establish authorisation. Confirm any later change with the operator.
* [AMSAT-DL's QO-100 narrowband guidelines](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/)
  specify full-duplex monitoring, passband and beacon limits, a 2.7 kHz
  maximum and minimum necessary power. The guidelines limit unmanned or
  automatic use to special humanitarian disaster circumstances with operator
  and national authority permission. QO-100 is geostationary and is a
  different geometry from LEO. Its explicitly supported digital modes do not
  imply permission on another satellite.
* [AMSAT-DL's QO-100 multimedia
  beacon](https://amsat-dl.org/en/qo-100-high-speed-multi-media-beacon/)
  is an example of operator-supported digital transmission within 2.7 kHz.
  Its operator-specific arrangement does not grant an arbitrary unattended
  user the same privileges.
* The [ITU-R M.1732-1 sharing
  study](https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1732-1-201203-S%21%21PDF-E.pdf)
  describes listen-before-talk and voluntary coordination. It is a technical
  reference for sharing studies, not a station licence.

An omni receiver can hear a quiet downlink poorly while another station
receives it strongly. Low transmit power, a narrow instantaneous tone or a
signal below one observer's noise floor does not establish noninterference.
Consider aggregate power, passband occupancy, long dwell time, shared
transponder compression, interference to narrowband listeners, and Doppler
movement into occupied channels. Intentional transmitted noise cover consumes
power and bandwidth even when the DATA is weak. The receiver's own detection
threshold is independent of another operator's tolerance. The
[link and coexistence analysis](../Fable-5.2/50-link-budget-coexistence-and-rules.md) in
the earlier study is a useful conditional model, with unmeasured low-orbit
transponder parameters and uncertain omni gains.

## Consequences for possible implementations

The following are design candidates requiring review against the actual
station licence and satellite instructions.

1. Begin with offline channel simulation and a shielded or otherwise
   appropriately authorised conducted test. Record occupied bandwidth,
   spectral regrowth, PEP, duty cycle, tuning excursions and unwanted
   emissions for the complete composite, including optional signals.
2. Make the intended traffic type and control operator explicit. A
   bidirectional exchange, an information bulletin, telemetry and a
   one-way addressed page are different use cases. A recipient's
   acknowledgement can be evidence of an exchange, but does not by itself
   establish every other condition.
3. Provide an independently usable identification procedure. Include it in
   airtime, power, delivery and completion calculations. Where the modem's
   optional callsign metadata is unsuitable, an operator may need a separate
   authorised identification method. Do not count a private DATA word as
   identification by assumption.
4. Make transmission an explicit operator action for an initial supervised
   experiment. Show the selected satellite, mode, measured occupied bandwidth,
   source of rules, and last update. Provide immediate stop and a fail-closed
   response to lost control, invalid ephemeris or stale passband information.
   A design for automatic operation needs its own jurisdiction-specific review.
5. For self-return sounding, distinguish a brief adjustment from recurring
   probes used as a continuing ranging service. Prefer passive observation
   when it provides the needed evidence. Any actual probe needs a justified
   purpose, minimum power, monitorable downlink, limits and operator consent
   where required. The IC-7100 alone does not provide simultaneous transmit
   and receive monitoring. Separate receive hardware does not itself confer
   permission.
6. Treat a satellite catalog entry as information with provenance, not a
   permission token. Record operator terms, source date, expiry, allowed modes,
   frequency limits and uncertainty. Warn or inhibit transmission when the
   selected use cannot be established. Unknown jurisdiction or service
   purpose requires an explicit operator decision and appropriate advice.

## Evidence limits

This is a documentary comparison. No radio transmission, emissions measurement,
regulatory ruling on Matrix, or authorisation for a particular station was
obtained. The public Amateur configuration has no confidentiality, while
private confidentiality and the intent to obscure meaning require separate assessment. The
public waveform's legal classification and whether the optional Auxiliary
can meet a particular identification rule remain open. The ITU provisions and operator notices require rechecking before operation.
No blanket conclusion about all countries or all amateur satellites follows.

## 21 December 2026 UTC US station update

### Geographic power limits and antenna elevation

The rule **originated as a geographic power exception**. In
[FCC 81-56, 46 FR 15146, paragraphs 4–6](https://www.govinfo.gov/content/pkg/FR-1981-03-04/pdf/FR-1981-03-04.pdf#page=24),
the FCC described relaxing the regional power ceiling for satellite use
subject to the antenna condition. The [original §§97.421(c) and 97.422,
46 FR 15147](https://www.govinfo.gov/content/pkg/FR-1981-03-04/pdf/FR-1981-03-04.pdf#page=25)
explicitly referred to operation inside designated military areas.
This is direct support for the geographic interpretation of the original
rule. The text used the radiation pattern as the test. It did not name
beams or exempt omnidirectional antennas by construction.

The [1989 reorganization, 54 FR 25871](https://www.govinfo.gov/content/pkg/FR-1989-06-20/pdf/FR-1989-06-20.pdf#page=45)
placed the regional 50 W rule first in §97.313(f), then described an
exception to the authorization otherwise required, followed by the
elevation sentence. See also the [2025 edition of Part 97](https://www.govinfo.gov/content/pkg/CFR-2025-title47-vol5/xhtml/CFR-2025-title47-vol5-part97.html).
The [September 2023 proposed amendment, pages 9 and 29](https://www.govinfo.gov/content/pkg/FR-2023-09-29/pdf/2023-19383.pdf#page=29)
retained this sequence. The FCC's
[January 2026 publication, “Amateur Service in the 420-450 MHz Band” and final rule text](https://www.govinfo.gov/content/pkg/FR-2026-01-14/html/2026-00587.htm)
discusses updating coordination contacts and correcting the US270 cross
reference. Its rationale does not announce a new antenna restriction.
The ordering and phrasing of the adopted sentences nevertheless matter.

* The [definition of an Earth station](https://www.ecfr.gov/current/title-47/section-97.3#p-97.3(a)(16))
  turns on location and intended space communication. It does not require
  a directional antenna.
* In [§97.313(f)](https://www.ecfr.gov/current/title-47/section-97.313#p-97.313(f))
  the Earth-station and telecommand-station power and antenna sentences
  come first. The geographic cross-reference occurs in the following
  sentence governing other stations. The text does not expressly limit the
  antenna sentence to high gain, a particular antenna design, operation
  above 50 W, or the US270 areas.
* [US270, table 1](https://www.ecfr.gov/current/title-47/section-2.106#p-2.106(c)(270)(i))
  includes Texas west of 104° W and a circle of radius 200 km around
  31°25′ N, 100°24′ W. Cedar Park is east of that meridian and about
  268 km from the circle's center by great-circle distance. The separate
  33 cm White Sands provision in §97.313(g) does not settle a 70 cm
  question.

Azimuthally omnidirectional describes horizontal coverage. A vertical
can still have a strong lobe near the horizon in elevation. Neither an
assumed 0 dBi link gain nor a satellite at high elevation supplies the
installed antenna's lower half-power elevation. The history weighs
against assuming an intentional nationwide expansion. The changed
operative wording weighs against promising that the old geographic
scope still controls. I found no subsequent FCC interpretation resolving
this point for low-power omnidirectional operation. This is a
conservative field decision in the face of that uncertainty, not an FCC
ruling or an application-wide transmission interlock.

Check the current [47 CFR §97.313(f)](https://www.ecfr.gov/current/title-47/chapter-I/subchapter-D/part-97/subpart-D/section-97.313) alongside the earlier edition above. The [January 2026 Federal Register publication](https://www.govinfo.gov/content/pkg/FR-2026-01-14/html/2026-00587.htm) includes a 435–438 MHz Earth-station provision and a criterion for the transmitting antenna's lower half-power point to be more than 10° above the horizon. A prediction putting the **spacecraft** above 10° cannot establish the **antenna pattern** criterion. The text does not give a specific low-power exemption from that sentence. Check the applicable text, antenna pattern and installation before treating an ordinary fixed vertical as suitable. For the field investigation the 70 cm vertical was used for reception and the 2 m uplink selected for an attended test. This is a station-specific operating choice. There is no new software ban based on a satellite name.

[§97.209](https://www.ecfr.gov/current/title-47/chapter-I/subchapter-D/part-97/subpart-C/section-97.209) lists 144–146 and 435–438 MHz, among others. The published uplink of [AO-7 Mode B](https://www.amsat.org/two-way-satellites/ao-7/) is near **432.15 MHz**, outside that listed UHF segment. Do not infer authority for that uplink from the existence of a frequency plan. The Mode A 2 m input and 10 m output are the relevant combination here. Both modes remain protected by automatic average-power courtesy. It reduces the contribution to a shared linear relay and cannot establish permission, peak loading, or the operating mode in sunlight.

For [FO-29](https://www.amsat.org/ans-081-amsat-news-service-bulletins/) the operator guidance identifies CW and SSB. Avoid targeting it with FT4, FT8, PSK or Matrix digital signals. Genuine keyed Morse CW is a separate case. Confirm activity, keep the downlink below the beacon and take account of a half-duplex radio's inability to observe its own signal. A [JARL forecast](https://www.jarl.org/Japanese/3_Fuji/fuji3-202210.htm) of continuous sunlight beginning around December 19 is not a guarantee of active service.

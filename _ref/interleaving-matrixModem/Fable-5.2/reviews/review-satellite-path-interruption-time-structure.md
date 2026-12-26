# Low-orbit satellite paths: the time structure of interruptions

26 December 2026 · evidence review for the interleaving research pass · research only: no modem code, interface or planner value is changed

This review asks how a narrowband signal is lost *in time* during one pass of a low-orbit satellite at 145 and 435 MHz through a linear transponder to a simple ground station: how long each loss lasts, how deep it is, how often it returns, how regular it is, and how much of the pass it removes. It extends the depth figures of the earlier satellite pass ([note 40][n40], built on [its propagation review][pf]) with durations, patch structure and the items that pass could not find. It follows the [research brief][brief]; arithmetic is in [the script][script] and [its output][out].

**Summary.** Losses on these paths span nearly six orders of magnitude in duration, from milliseconds to half an hour, and the long ones are the ones the evidence supports best. Individual scintillation fades last 10–500 ms `[derived; one measured pass behind it]`. Rotation nulls of small satellites recur every 1 s to 45 s, and each lasts from a fraction of a second to about 20 s `[derived from documented and measured periods]`. A measured set of ten passes at 437 MHz shows rotation fading with periods of 20 s to 1.5 min and 1–10 dB of swing, and local-site suppressions of up to about 10 dB `[measured; one site, 2009]` that last one to six minutes `[review inference from the tabulated ranges]`. RS-44, the satellite of the recent tests, has no published rotation period; two operator accounts and one repository recording agree on fades of roughly 20 dB that last from 10–20 s up to a minute or more `[operator report; measured, one pass, uncalibrated]`. TO-108 is documented as switching about 2 s on and 5 s off, which removes 71 % of the time `[documentation; derived]`. The horizon removes more than any fade: 45–59 % of all the time a satellite spends above the horizon is spent below 10° elevation, and 44–57 % of passes never rise above 20° `[derived]`. The only measured availability statistic found for a low-orbit VHF link to simple stations is a protocol-level one: a Swarm terminal at 137/148 MHz was connected in 14 % of one-minute windows on average `[measured; system-level, not propagation alone]`. No measured distribution of fade duration was found for any amateur linear transponder.

## 1. Scope, method and reading rules

### 1.1 Scope

The path is: ground transmitter, 145 or 435 MHz uplink, a linear transponder on a satellite at 500–1,500 km, the other band down, an omnidirectional or simple ground antenna. One pass lasts 5–21 minutes. The review covers three groups of cause:

- the space segment: rotation and tumble, antenna pattern and polarisation, gating, gain sharing with other users, power and thermal behaviour (section 3);
- the geometry: range, elevation, the horizon and masks, the ground reflection (sections 2 and 5);
- the propagation path: the troposphere at low elevation and patches of ionospheric disturbance (sections 5 and 6).

Terrain and building blockage statistics, vegetation and the human body belong to other reviews of this pass. Depth of scintillation, Faraday rotation and ground reflection is in [note 40][n40] and is cited, not repeated. Noise and interference, including the pulsed interference measured in orbit at 435–438 MHz, are also there and are outside this review.

### 1.2 Labels and terms

- Labels follow the brief: `[measured]`, `[derived]`, `[modelled]`, `[standard]`, `[documentation]`, `[operator report]`, `[simulated]`, `[review inference]`. A label covers the figures before it in its sentence, bullet or table cell. "Second-hand" names the intermediary. `[derived]` without a source means this review's script, with the section of [its output][out].
- A *pass* is the time a satellite is above the geometric horizon of a station. *Elevation* is the angle of the satellite above the horizon. A *mask* is an elevation below which the station cannot use the satellite.
- A *null* is a minimum of a regular fade. *Null spacing* is the time between two nulls.
- A *patch* is a region of disturbed ionosphere; the *pierce point* is where the line of sight crosses a thin shell at 350 km height.
- *S4* is the scintillation index of received power (1 for Rayleigh fading). *One-sigma width* is the standard deviation of a Gaussian Doppler spectrum.
- *Moderate, severe, worst* are this review's ordering of cases by what they do to a 5–123 s coded word. They are not probabilities.

### 1.3 How sources were read

"Opened" means the text was fetched and read for the stated questions. For archive.org scans the fetch tool returns answers from the first 100,000 characters of OCR text unless an offset is stated; OCR numerals can be wrong and are flagged where they looked doubtful. Four documents were read directly as extracted PDF text (Voormansik 2009, Ren et al. 2024, Baker 2023, Fernandez et al. 2020). Figures in every source were unreadable; only captions, axes and text were used. Direct quotation is avoided; one short phrase is quoted in section 3.4.

## 2. Geometry: what a pass offers before anything fails

All of this section is `[derived]`: spherical Earth, circular orbit, Earth rotation ignored (a few per cent on durations). Heights of 500, 800 and 1,340 km stand for the CubeSat transponders, FO-29-class orbits and RS-44 (1,175 × 1,511 km `[documentation; second-hand in the earlier pass, repeated by Baker 2023]`).

### 2.1 How long a pass is and how much of it is low

| Pass | 500 km | 800 km | 1,340 km |
|---|---|---|---|
| Overhead pass: minutes above 0° / 5° / 10° / 20° / 30° | 11.5 / 9.2 / 7.4 / 4.9 / 3.5 | 15.3 / 12.7 / 10.6 / 7.5 / 5.4 | 21.4 / 18.5 / 15.9 / 11.9 / 8.9 |
| Overhead pass: share of time below 5° / 10° / 20° | 20 / 36 / 57 % | 17 / 31 / 51 % | 14 / 26 / 44 % |
| Pass peaking at 30°: minutes above 0° / 10° / 20° | 11.0 / 6.5 / 3.5 | 14.4 / 9.2 / 5.2 | 19.7 / 13.3 / 7.9 |
| Pass peaking at 30°: share below 10° / 20° | 41 / 68 % | 36 / 64 % | 32 / 60 % |
| Pass peaking at 20°: minutes above 0° / 10° | 10.5 / 5.5 | 13.4 / 7.6 | 18.1 / 10.8 |
| Pass peaking at 10°: minutes above 0° / 5° | 9.0 / 5.6 | 11.2 / 7.2 | 14.8 / 9.7 |

`[derived; output §2]`. The overhead rows reproduce the earlier pass's 11.5/7.4, 15.3/10.6 and 21.4/15.9 minutes.

### 2.2 Most passes are low passes

If ground tracks cross a station's neighbourhood evenly, the closest approach of a pass is uniformly distributed out to the horizon distance. On that assumption:

| Over all passes | 500 km | 800 km | 1,340 km |
|---|---|---|---|
| Share of passes whose highest elevation is below 10° / 20° / 30° / 45° | 36 / 57 / 70 / 82 % | 31 / 51 / 65 / 78 % | 26 / 44 / 58 / 73 % |
| Share of all above-horizon time spent below 5° / 10° / 20° / 30° | 37 / 59 / 82 / 91 % | 31 / 52 / 76 / 88 % | 26 / 45 / 69 / 83 % |
| Mean pass length above 0° | 9.1 min | 12.1 min | 17.1 min |
| Mean length above 10° of the passes that reach 10° | 5.8 min | 8.4 min | 12.6 min |

`[derived; output §3]`. The assumption is fair at latitudes well below the orbit's inclination; near the inclination limit low passes are more common still. One outside cross-check exists: a per-day pass-count table for a 530 km satellite in Zhao et al. 2025 puts 57–62 % of passes below 20° at four cities `[the source's table, probably computed from the orbit; percentage worked out by the fetch tool, not stated by the paper]`, against 57 % here for 500 km.

The consequence for time structure: a high pass is the exception. A design sized on overhead passes describes about one pass in six to one in nine (the share peaking above 60° is 11–16 %) `[derived]`.

### 2.3 Clearing a mask: rising over terrain

The time from geometric rise to a given elevation is the time a satellite spends behind a ridge, roofline or tree line of that angular height, and the same again at setting.

| Seconds from 0° to the mask | 500 km | 800 km | 1,340 km |
|---|---|---|---|
| Overhead pass, mask 2° / 5° / 10° / 20° / 30° | 30 / 70 / 125 / 198 / 243 | 32 / 77 / 140 / 234 / 296 | 36 / 88 / 164 / 285 / 374 |
| Pass peaking at 30°, mask 5° / 10° / 20° | 75 / 135 / 225 | 84 / 156 / 275 | 99 / 189 / 351 |
| Pass peaking at 20°, mask 5° / 10° / 15° | 80 / 149 / 212 | 92 / 176 / 259 | 112 / 220 / 332 |
| Pass peaking at 12°, mask 5° / 10° | 95 / 194 | 111 / 238 | 139 / 307 |

`[derived; output §4]`. A 10° obstruction therefore costs two to five minutes at each end of the pass, and a 20° obstruction three to six minutes or the whole pass. These are single, continuous, one-sided losses: the signal is absent, then present, with no recurrence.

### 2.4 The slow swing of path loss

Free-space loss at 10° elevation is 10.6, 9.4 and 8.0 dB above the zenith value at 500, 800 and 1,340 km, and its fastest change, near 40° elevation on an overhead pass, is 3.8, 2.3 and 1.3 dB per minute `[derived; output §5]`. That is 0.4–1.3 dB across a 20.48 s word and 2.6–7.8 dB across a 122.88 s word. The swing is smooth, monotonic on each side of closest approach, and predictable from the orbit.

### 2.5 Eclipse

The longest eclipse of a circular orbit is 34.8–35.7 minutes at every height from 500 to 1,511 km (30–38 % of the orbit) `[derived; output §1; cylindrical shadow, Sun in the orbit plane]`. It matters only for transponders that stop in eclipse (section 3.6).

## 3. The space segment

### 3.1 Measured rotation fading at 437 MHz: Voormansik 2009

This is the only source found that publishes received-power records of small satellites with numbers for both the period and the depth of the fading.

**What was measured.** Voormansik recorded the 70 cm CW beacons of four 1U CubeSats (Cute-1, XI-IV, XI-V, Compass-1; beacon power stated as 100 mW; a quarter-wave monopole on Cute-1 and half-wave dipoles on the others) at the International Space University ground station in Strasbourg on 1 and 7 April 2009. The antenna was a pair of stacked crossed Yagis (about 19 dBic) on azimuth and elevation rotators, with a mast-head preamplifier and an Icom IC-910H in CW mode. The S-meter value was read over the serial port about once a second and calibrated against a signal generator in 1 dB steps; the thesis puts the accuracy at about ±1 dB above −110 dBm, where the receiver noise begins. Because the beacons are keyed, the envelope was formed as the maximum over seven neighbouring samples and then smoothed over seven samples. Ten passes are presented (three of Cute-1, three of Compass-1, three of XI-V, one of XI-IV) `[measured; set-up as described in the thesis]`.

**Fluctuation period and swing** (the thesis's Table 4.1):

| Satellite | Period of the fluctuation | Swing | Attitude control, as the teams told the author |
|---|---|---|---|
| XI-IV | 1–1.5 min | 5–10 dB | Detumbling reported working in November 2008; the author doubts it |
| Cute-1 | about 1 min; slightly under a minute and nearly constant on one pass | 5–10 dB | None |
| Compass-1 | about 30 s | 1–3 dB | Working; the author attributes the small fluctuation to another cause |
| XI-V | about 20 s | 2–3 dB | Reported working |

`[measured; 10 passes, one site, 2009, 437 MHz; periods read by the author from peak spacing]`. The thesis describes the Cute-1 and XI-IV fluctuations as deeper, slower and more regular, and the other two as smaller and more irregular.

**Limits that bear on depth** `[review inference]`:

- The ground antenna was circularly polarised and tracked the satellite, so the polarisation part of a rotation fade was largely removed and only the pattern part remained. A linear or mixed-polarisation omni would see more.
- The floor was −110 dBm and the plotted levels lay within some 10–20 dB of it (figure axes; the curves were not readable), so a null much deeper than 10–15 dB could not be registered.
- The one-second sampling and seven-sample envelope fill in any null shorter than several seconds.
- The 5–10 dB figures are therefore lower bounds on null depth for the slow tumblers, and say nothing about nulls shorter than a few seconds.

**Other within-pass structure in the same records** `[measured; same set]`:

- *Minute-scale suppressions tied to direction.* On six of the ten passes the approaching side was weaker than the receding side, by up to about 10 dB. The thesis tabulates the suppressed regions by slant range; converted with circular orbits of 650–800 km they last roughly one to six minutes `[review inference from the tabulated ranges]`. They cluster at azimuths of 40–100° and 300–340° with elevation above about 17°, and the author suspects reflections from the building roof.
- *Low-elevation enhancement.* On an overhead Cute-1 pass the signal at 2–6° elevation was up to 7 dB above the calculated level at both ends of the pass; the thesis reports the same on some other passes and does not explain it.
- *A transmitter's own duty cycle.* Compass-1 normally sent its beacon in bursts separated by three-minute pauses; on one pass it transmitted continuously and on another only one burst appeared in twelve minutes.
- *Level against prediction.* Peaks usually lay within 3 dB of the link calculation; earlier manual readings on XI-V were 3–8 dB low for most of a pass and at times 18 dB low at high elevation.
- *145 MHz.* Reception at 145.9 MHz failed at this site because of local noise.

### 3.2 Other records of rotation and tumble

- **Dascal et al. 2014** (Technical University of Cluj-Napoca) monitored university CubeSats in the UHF amateur band and report periodic deep fluctuations of the received signal on one of them over several passes, attributed to tumbling `[measured; abstract only; no period or depth in the abstract]`.
- **Huang, Hong and Juang 2018** combined magnetometer telemetry with analysis of recorded UHF signal samples to establish the tumbling rate of the PHOENIX CubeSat in early orbit `[measured; abstract only]`. A search summary of the companion IAC paper gives a rate near 80°/s, which is one turn in 4.5 s `[second-hand; derived]`.
- **Documented spin states carried from the earlier pass** ([note 40][n40] and [its review][pf]): AO-7 about 20 minutes per turn (2023, telemetry); FO-29 10.7 s and 16.3 s per turn (June 1999, nothing later); AO-73 2–5 s per turn (November 2022) and about 30 rpm (December 2023); LUME-1 about 1 rpm `[documentation]`. No amplitude record accompanies any of them.
- **A counter-example.** The IDCSP satellites tracked at 401 MHz by Crane (1976) spun at 150 rpm, and spin together with thermal noise limited the measurable fluctuation of the principal-polarisation channel to about 0.07 dB `[measured]`. A satellite spinning about the axis of a symmetric antenna pattern does not fade with rotation; the fading belongs to tumble and to asymmetric patterns `[review inference]`.
- **Aspect dependence on an older transponder.** GM4IHJ (1996) reported that fading on RS-15 was slight when the satellite receded tail-on, often serious and apparently cyclic at other aspects, and unlike the pattern he expected from Faraday rotation `[operator report; no period or depth]`.
- **SatNOGS.** A 2018 forum thread proposes inferring a satellite's attitude from one packet received at several stations; it reports no result `[documentation of a method only]`. No published analysis of SatNOGS amplitude records was found by the searches run.

### 3.3 What one rotation null looks like in time

Three mechanisms share one law. A linear antenna turning about the line of sight and received on a linear antenna, a dipole tumbling end over end through the line of sight, and Faraday rotation between linear antennas all give received power proportional to cos² of a steadily advancing angle, with two nulls per turn `[derived; standard antenna theory]`. For that law:

| More than this far below the peak | 3 dB | 6 dB | 10 dB | 15 dB | 20 dB | 30 dB |
|---|---|---|---|---|---|---|
| Share of the time | 50 % | 33 % | 20.5 % | 11.4 % | 6.4 % | 2.0 % |

The mean power is 3 dB below the peak `[derived; output §6]`. The time spent in one null is that share of the null spacing:

| Null spacing | Case it stands for | Below −3 dB | Below −10 dB | Below −20 dB |
|---|---|---|---|---|
| 1 s | AO-73 at about 30 rpm | 0.5 s | 0.2 s | 0.06 s |
| 2.5 s | AO-73 at 5 s per turn; PHOENIX at 80°/s | 1.3 s | 0.5 s | 0.16 s |
| 5–8 s | FO-29 at its 1999 rate | 2.5–4.0 s | 1.0–1.6 s | 0.3–0.5 s |
| 10 s | XI-V (20 s fluctuation period) | 5 s | 2.1 s | 0.6 s |
| 30–45 s | Cute-1 and XI-IV (1–1.5 min) | 15–23 s | 6–9 s | 1.9–2.9 s |
| 600 s | AO-7 (20 min per turn) | 300 s | 123 s | 38 s |

`[derived; output §6; the mapping of a measured fluctuation period onto a null spacing assumes one null per fluctuation, which the sources do not establish]`.

Real patterns depart from the law in both directions `[review inference]`. A circular ground antenna removes the polarisation nulls and leaves pattern nulls, as in Voormansik's records. A satellite body or attached stage that shadows the antenna gives a flat-bottomed loss whose duration is set by the shadowing angle, not by the cos² law. Two fading legs through one spacecraft multiply: if the uplink and downlink nulls coincide, the product is more than 20 dB below its peak for 20.5 % of the time instead of 6.4 %; if they interleave at 60° of phase, for 11 % `[derived; output §6]`.

### 3.4 RS-44: everything found on the time structure

**Documentation.** AMSAT's page (updated 27 April 2025) says the satellite never separated from its Briz-KM upper stage, that the gravity-gradient boom faces the stage and cannot deploy, that the antennas and solar arrays face outward, and that operators should expect "strong signals with short, deep fading" as the stage rotates. It gives no period, depth or duration `[documentation]`. Gunter's Space Page gives a Yubileyniy-class hexagonal prism with body-mounted cells and no figure for attitude or antennas `[documentation]`.

**Operator accounts.**

- Meade (KB3WFQ; article dated 15 May 2022, written up 7 December 2026) describes fades of about 20 dB that come from time to time, last 10–20 s and perhaps a minute, and then clear, on omnidirectional eggbeater antennas, and attributes them to the slowly turning stack `[operator report; no interval, no instrument]`.
- Baker (VA3KSF/KB1SF; The Canadian Amateur, November/December 2023) describes very deep downlink fades even on close overhead passes, calls them periodic without giving a period, suggests the rocket body shadows both the uplink and downlink antennas, reports that raising uplink power during a fade has little or no effect on the downlink, and observes that the receiver's gain control appears to act separately across parts of the passband, with a stronger return from the less busy parts `[operator report]`.

**One repository recording.** On 24 December 2026 a seven-word Matrix train (20.48 s per word, 62.5 baud) was sent through RS-44 from Texas and recorded in New Mexico; the note gives a known-tone excess ratio for each word, which the repository itself treats as proportional to signal power ([measurement note][m24]). Relative to the strongest word:

| Word | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---|---|---|---|---|---|---|
| Starts (s) | 0 | 20.5 | 41.0 | 61.4 | 81.9 | 102.4 | 122.9 |
| Level (dB) | −2.5 | 0 | −2.0 | −14.6 | −9.8 | −6.1 | −21.2 |

`[measured; one pass, one receiver, 20.48 s resolution, uncalibrated audio chain; decibels derived here, output §11]`. The note warns that the values for words 4 and 7 may be noise, so those two levels are upper bounds on the signal. Read as a time record: about 60 s of steady signal, a fall of at least 12 dB between one word and the next, at least 60 s below −6 dB with a partial recovery, and a second fall of at least 15 dB at the end of the record. Three of seven words are within 3 dB of the best, four are more than 6 dB down, and the mean power over the 143 s is 4.3 dB below the best word. Both stations were at high elevation (about 81° at the transmitter at word 4), and range change alone would have raised the level by about 0.5 dB. The note states that the recording cannot separate satellite rotation from a ground antenna null near the zenith, polarisation, uplink drive, other users or relay behaviour.

**A second recording.** On 26 December 2026 four 122.88 s words were all recovered in New Mexico ([measurement note][m26]). The note gives per-word scores without power units, so no fade record can be taken from it `[measured; no level scale]`.

**Reading the three together** `[review inference]`. The operator figure of 10–20 s and the recording's 20–60 s-plus agree within the resolution of either. The word short in AMSAT's sentence means short against a voice contact, not against a 20 s word. The losses are tens of seconds long and at least 12–21 dB deep at their bottom; in the one record two began within 143 s. Whether they are periodic is not established by any source.

### 3.5 Gating: TO-108

AMSAT's satellite page (updated 27 April 2025) says the transponder presently operates about 2 s on and 5 s off and that the cause is under investigation; its live list (updated 31 October 2026) repeats the cycle, calls the transponder intermittent and says the beacons are carrier only `[documentation]`. An operator report cited in the repository describes an opening of about 6 s followed by minutes without service, which need not be the same state ([relay-interruptions note][ri]) `[operator report; second-hand]`. Whether the cycle is a stable clock, and its phase, are not documented.

For an ideal 2 s / 5 s gate the long-run share of time on is 28.6 %, a mean energy penalty of 5.44 dB. A word of 5.12 s can receive as little as 0.12 s of signal; words of 20.48 s and 122.88 s receive 26.8–29.3 % and 27.7–29.3 % whatever the phase `[derived; output §10; same bound as the repository note]`.

### 3.6 Gain sharing, undervoltage, eclipse and mode switching

**Gain sharing with other users.**

- *Mechanism.* Miller (G3RUH, 1986) describes the root of the problem for a wideband flat transponder: the strongest signal sets the spacecraft's level control, which lowers every other signal, and weaker users then raise their power and lower it further. He gives no decibel figure or time constant `[documentation of a mechanism]`.
- *Operator evidence.* Stoetzer (N8HM, 2015) reports that his 5 W signal through FO-29 was normally about S8 at 5–10° elevation, but that on Field Day signals were hard to copy even above 40–50° because of high-power stations in the passband; he adds that a CW signal is at full power whenever the key is down `[operator report; no decibels]`. Baker's observation that RS-44's gain control seems to act by part of the passband is above.
- *Arithmetic.* In a transponder whose output is held at a fixed total, a new signal that multiplies the total input by k lowers every other signal by 10·log10(k): 3 dB for a newcomer equal to everything already present, 10.4 dB for one 10 dB stronger, 20 dB for one 20 dB stronger `[derived; ideal power-limited model, not a measured transfer curve]`. The repository's relay model reaches a 3 dB common reduction for one fully driving carrier on AO-7 Mode B ([relay-gain note][rg]) `[modelled]`.
- *Time structure.* The loss follows the other users' keying: an FT4 transmission occupies 5.04 s of each 7.5 s sequence and an FT8 transmission 12.64 s of each 15 s ([FT4 signal note][ft4]) `[documentation]`; CW elements last tens to hundreds of milliseconds and a voice transmission several seconds to a minute `[review inference; no source measured these on a transponder]`. No attack or release time of any amateur transponder's gain control was found. A search summary of an AMSAT list post, which could not be opened, describes one transponder's control as fast to attack and slow to decay `[second-hand; satellite not named]`.

**Power and mode.** AO-7 runs from its solar panels only, is off in eclipse and alternates modes on a daily timer in continuous sunlight; too strong a signal can pull its supply down far enough to switch mode `[documentation; AMSAT pages and King et al. 2024 through the earlier pass; the supply effect is an operator report, N8HM 2015]`. FO-29's transponder is switched on by schedule and stays on until the bus voltage falls below a safe threshold `[documentation; AMSAT live list, 31 October 2026]`; strong passband signals in eclipse can bring that about `[operator report; N8HM 2015]`. JO-97 has been reported to jump in frequency during an apparent eclipse restart ([relay-interruptions note][ri]) `[operator report; second-hand]`. For a user these are single events that remove the rest of the pass, or the rest of an eclipse of up to 35 minutes `[derived]`; none of the sources gives how often they happen.

## 4. Measured loss statistics on low-orbit VHF and UHF links to simple stations

The searches found no published burst-length or fade-duration statistics for Orbcomm subscriber links, Argos or other 401 MHz data-collection uplinks, or AIS received in orbit; NOAA APT reception at 137 MHz was not searched (section 13). What they found is below. All of it is system-level: the loss counted includes the modem's sensitivity, the protocol's schedule and interference as well as propagation.

### 4.1 Swarm at 137 and 148 MHz: Ren et al. 2024

Four Swarm evaluation kits (M138 modem; uplink 148–150 MHz, downlink 137–138 MHz) ran for 120 hours at twelve places on a farm, with traffic always queued, and logged about 3,000 packets `[measured]`. The authors divide each satellite's passing time into one-minute windows and call a window connected if a packet was delivered in it.

- The share of connected windows averaged 14.1 %, with a median of 11.9 %; it stayed below 20 % in 80 % of passes and never exceeded 40 %; it did not depend visibly on the pass's maximum elevation or duration `[measured]`.
- Delivery came in short runs: only 2 % of transmission periods lasted longer than 120 s `[measured]`.
- In 71 % of cases every one-minute transmission window of the pass showed uplink loss after a received data beacon `[measured; the paper's lossy-link ratio at 100 %]`.
- The satellite sends data beacons 20–52 s apart (median 33 s), and a terminal may transmit only after one; the terminal also refrains when its background noise exceeds −88 dBm `[measured; protocol behaviour]`.
- Terminals 500–800 m apart were mostly connected at different minutes, and one of two terminals 2.3 km apart began delivering 20 minutes after the other `[measured]`.

Read as an energy share, 11.9–14.1 % is 8.5–9.2 dB `[derived; output §12]`. The authors name weather, satellite orientation and antenna geometry as causes without separating them. See section 15 for two doubts about this source.

### 4.2 LoRa at 503 MHz: Zhao et al. 2025

One nanosatellite at about 530 km sent a LoRa beacon every 30 s at 5 W from a 0 dBi antenna; 60 passes (about 720 minutes of recorded samples) were collected between August 2023 and June 2024 with commodity receivers and a software radio `[measured; as extracted from the HTML version]`. The paper reports a packet loss of up to 90 % for the repeated downlink beacons, without stating the conditions; fewer than 40 % of devices detected even one packet on passes peaking above 80°; detection improved with the pass's maximum elevation; and packet strength rose and fell over a pass with the weakest packets at its ends `[measured]`. It gives no statistics of consecutive losses.

### 4.3 A TinyGS station at 400–438 MHz: VSB – Technical University of Ostrava, 2026

Over 48 hours (16–18 April 2026) three co-sited receivers logged LoRa frames from 34 satellites: 1,298 confirmed frames from 389 observable passes, of which 243 passes (62.5 %) were heard by at least one receiver `[measured; diploma-project web page]`. The untracked linear whip logged the most frames (563), the tracked circular helix 404 and a quadrifilar helix 329; 86 %, 77 % and 65 % of their frames came from elevations of 0–30°. At 0–10° the median levels were −124 dBm on the helix and −131 to −132 dBm on the two fixed antennas `[measured]`.

The share of frames from below 30° is close to the share of above-horizon time spent there, 91 % at 500 km `[derived]`. On that comparison reception per unit time on the whip did not depend strongly on elevation `[review inference; the satellites' heights and frame schedules were not checked]`.

### 4.4 Twenty-seven stations and the Tianqi constellation: Chai et al. 2025

The abstract reports 27 low-cost ground stations at eight locations measuring several constellations passively, a significant gap between the effective and theoretical duration of direct-to-satellite connectivity, and intermittent connections as the result `[measured; abstract only; no numbers in the abstract]`. The full text could not be fetched.

### 4.5 LoRa under simulated scintillation: Fernandez et al. 2020

A recorded 915 MHz LoRa signal was passed through a simulated scintillation channel (the Cornell model with a decorrelation time of 0.4 s and S4 from 0.1 to 0.9) and decoded by commodity hardware `[simulated]`. Packets of 82–98 ms were mostly received up to S4 of about 0.4, where on average one fade met each packet; above that two or more fades met each packet, delivery fell, and the stronger code rate, with its longer packet, did worse. The paper tabulates the duration of fades and the time between them at 4 and 15 dB, but the tables are images and were not extracted. It is a 915 MHz simulation with one assumed time scale and is no evidence for 145 or 435 MHz durations.

## 5. Low elevation: ground, site and troposphere

### 5.1 Ground reflection

The earlier pass derived the lobing geometry: at 10° elevation the fade period is 23–421 s depending on antenna height, band and orbit ([note 40][n40]) `[derived]`. It found no measured depth. This review adds the time spent in a lobing fade, from a two-ray model with a reflected ray of relative amplitude G:

| G | Peak | Null | Share of a lobe cycle more than 3 / 6 / 10 / 20 dB below the direct ray |
|---|---|---|---|
| 0.3 | +2.3 dB | −3.1 dB | 6 / 0 / 0 / 0 % |
| 0.5 | +3.5 dB | −6.0 dB | 23 / 2 / 0 / 0 % |
| 0.7 | +4.6 dB | −10.5 dB | 25 / 15 / 4 / 0 % |
| 0.9 | +5.6 dB | −20.0 dB | 24 / 17 / 10 / 0 % |
| 1.0 | +6.0 dB | unbounded | 23 / 16 / 10 / 3 % |

`[derived; output §7]`. With G of 0.9 a lobe period of 23, 68, 137 or 421 s spends 2.3, 6.9, 14 or 43 s more than 10 dB down in each cycle. G itself is not measured for any station of interest: it depends on the ground, the polarisation, the antenna's pattern below the horizon and the roughness of the surface.

Measured hints at 437 MHz, all from Voormansik's one site with a tracking Yagi: an enhancement of up to 7 dB at 2–6° elevation, and suppressions of up to about 10 dB lasting minutes that the author attributes to roof reflections (section 3.1) `[measured]`. The thesis cites a range of up to 6 dB of enhancement and down to 20 dB of loss for VHF and UHF multipath from McLarnon (1997) `[second-hand]`.

### 5.2 Troposphere

Crane (1976) tracked 401 MHz and 7.3 GHz beacons on slowly drifting satellites from Millstone Hill and Haystack for 458 hours on 37 days in 1975, from 43° down to the horizon `[measured]`.

- The abstract gives fluctuations of received power of 1–10 dB rms below 2° elevation and under 0.1 dB above 10°, without separating the two bands; the body gives five-minute rms values of 0.5–14 dB below 1° and under 0.2 dB above 10°, again without naming the band in the sentence extracted `[measured; band attribution not verified]`.
- At 401 MHz, with a 2.5° beam, the slow fluctuations below 1° were mainly interference from ground reflections, and the UHF data were judged consistent with the expected frequency dependence of tropospheric scintillation `[measured; author's reading]`.
- At 7.3 GHz the peak-to-peak fluctuation fell from 11 dB at 2° to 3 dB at 3° and 1.5 dB at 5°, with quasi-periodic variations of 2–4 minutes and occasional deep multipath fades between 1° and 2° `[measured; 7.3 GHz; near-stationary path]`.

The source moved about 1.75° per hour, so its minutes-long time scales do not transfer to a low orbit `[review inference; rate computed by the fetch tool from the report's beam-width statement]`. A low-orbit satellite spends 30–55 s below 2° and 70–139 s below 5° at each end of a pass `[derived; output §4]`, so strong tropospheric fading is confined to the first and last minute or two.

Recommendation ITU-R P.618-14, as read by the earlier pass, warns of severe multipath fading below about 4° inland and 5° over water, and its scintillation method starts at 4 GHz ([note 40][n40]) `[standard; not re-opened]`. No measurement of tropospheric fading or ducting on a low-orbit path at 145 or 435 MHz was found.

### 5.3 What the scintillation campaigns discarded

The ionospheric data sets themselves avoided low elevation: Crane's 1974 statistics dropped data below 2° ([note 40][n40]), and the HiLat study at Tromsø used data above an elevation cutoff that the OCR text gives as 20° `[measured practice; cutoff value read from poor OCR]`. Low-elevation behaviour is therefore missing from the best scintillation statistics as well.

## 6. Ionospheric disturbance: patches along a pass

### 6.1 Two time scales

Inside a scintillating region the signal fades many times a second; the region itself is crossed in seconds to minutes. A design for interruption needs both.

**The fades.** For Rayleigh fading with a Gaussian Doppler spectrum of one-sigma width σ, Rice's level-crossing result gives:

| σ | Case from the earlier pass | Mean fade below −3 dB; fades per second | Below −10 dB | Below −20 dB |
|---|---|---|---|---|
| 0.2 Hz | weak scatter, moderate rows | 1.3 s; 0.30 | 0.47 s; 0.20 | 0.14 s; 0.07 |
| 0.5 Hz | weak scatter, upper end | 0.52 s; 0.76 | 0.19 s; 0.51 | 57 ms; 0.18 |
| 1.6 Hz | 413 MHz, Kwajalein 1979, 95th percentile | 0.16 s; 2.4 | 59 ms; 1.6 | 18 ms; 0.56 |
| 2.6 Hz | 150 MHz, 1972 storm pass, lower bound | 0.10 s; 4.0 | 36 ms; 2.6 | 11 ms; 0.91 |
| 4.9 Hz | 137.67 MHz, Kwajalein 1979, 95th percentile | 53 ms; 7.5 | 19 ms; 5.0 | 6 ms; 1.7 |
| 7.5 Hz | 137.67 MHz, 99th percentile | 35 ms; 11.4 | 13 ms; 7.6 | 4 ms; 2.6 |

`[derived; output §8; Rayleigh statistics assumed, so the weak-scatter rows overstate fading]`. Run backwards, the one measured pass of the earlier review (mean time more than 3 dB below the mean of 0.05 s at 150 MHz and 0.08 s at 400 MHz) corresponds to σ of 5.2 and 3.2 Hz, above that review's lower bounds of 2.6–3.5 and 2.0–2.2 Hz and consistent with them `[derived]`.

**The patch.** On an overhead pass the pierce point moves along the 350 km shell at 5.3–7.1 km/s for a 500 km satellite, 3.3–6.3 km/s at 800 km and 1.9–5.4 km/s at 1,340 km, fastest at low elevation `[derived; output §9]`. This is not the scan speed across the line of sight (1.5–5.3 km/s) that the earlier pass tabulates and that sets the fading rate. A patch of horizontal extent X is crossed in X divided by that speed: 100 km in 14–50 s, 400 km in 57–200 s, 1,000 km in 143–500 s (speeds of 2–7 km/s) `[derived]`. Patch drift of 0.1–1 km/s changes these little.

### 6.2 Auroral and sub-auroral passes

**Wideband at Poker Flat, 138 MHz: Fremouw, Lansinger and Miller 1981.**

- A pass crosses a scintillation boundary between a weaker trough on the equatorward side and a region of modest but sustained activity poleward of it. The report models the boundary as a circle of quiet-time radius 19° about a centre displaced 5.5° from the geomagnetic pole, expanding by 1.5° for each unit of Kp `[measured fit; direction of the displacement not verified in the extract]`.
- Superposed on this there is a sharp enhancement where the line of sight lies within the plane of sheet-like irregularities aligned with the local L shell, and in the night-time trough another near the magnetic zenith, where it lies along rod-like ones `[measured]`.
- The enhancement is brief. The angle between the line of sight and the L shell changes by 3–7° in 20 s, and in the pass examined at high resolution the visibly enhanced phase variation lasted no more than 10 s `[measured; one pass in detail]`.
- The indices are 20 s standard deviations, so the published statistics cannot resolve anything shorter `[measured practice]`.

**Wideband at Goose Bay and Anchorage, 138 MHz: Basu et al. 1981.** Using 20 s values from January to August 1979, the report places the enhancement at 63–64° invariant latitude at Goose Bay and 60–61° at Anchorage; near it the worst-case rms phase reached about 20 rad while medians elsewhere stayed below about 1 rad; a prominent enhancement appeared in almost half of the daytime passes in Anchorage's western corridor `[measured; OCR partly garbled; pass count not stated]`.

**HiLat at Tromsø, 137 MHz: Basu et al. 1988.** At night the rms phase exceeded 5 rad in a narrow band of invariant latitude, 65–67.5°, with a much weaker rise in S4; indices are 30 s values, which at a projected scan speed of 3 km/s cover structure up to 90 km `[measured]`. A band 2.5° wide is about 280 km, crossed in 40–140 s `[derived]`.

**The boundary seen from lower latitude.** Aarons (1975) places the equatorward edge of the irregularity zone 3–7° equatorward of the auroral oval, and notes patches that recur or persist for two to three days `[measured; second-hand within a review]`. For a mid-latitude station the disturbed region lies poleward, and the line of sight is inside it only while the pierce point is poleward of the boundary:

| Boundary this far poleward of the station (along the shell) | 500 km | 800 km | 1,340 km |
|---|---|---|---|
| 300 km | 40 % of the pass above 5° (220 s; elevation below 49°) | 38 % (292 s) | 36 % (400 s) |
| 555 km (5° of latitude) | 32 % (174 s; below 31°) | 29 % (222 s) | 26 % (290 s) |
| 1,110 km (10°) | 15 % (82 s; below 13°) | 13 % (97 s) | 11 % (119 s) |
| 1,400 km | 7 % (38 s; below 8°) | 6 % (44 s) | 5 % (53 s) |

`[derived; output §9; overhead pass along the magnetic meridian]`. The scintillating segment is one continuous stretch at the poleward, low-elevation end of the pass, lasting from under a minute to about seven minutes; a station under the disturbed region sees it for the whole pass.

### 6.3 Equatorial passes

**Basu et al. 1981** (a collection of reprints) gives the patch scale for the post-sunset equatorial ionosphere: patches about 400 km wide east to west, lasting at least three hours, and drifting past a fixed path in a few tens of minutes at 110–160 m/s `[measured; as extracted]`. Two Wideband passes are described `[measured; one pass each]`:

- at Huancayo on 16–17 October 1976 (137 MHz, a transit of about 12 minutes) scintillation was present over part of the track, between 66° and 72° W on the 400 km track, a stretch the text calls about 20° of latitude; the authors note that at low elevation the path meets several discrete patches;
- at Ancon on 19–20 March 1977 scintillation in amplitude and phase was recorded throughout the one-minute record examined.

**Mokole 1991.** The eleven Kwajalein passes of 1979 behind the earlier pass's Doppler-spread figures each lasted about 15–18 minutes; the report does not say how much of each pass scintillated, nor describe quiet gaps `[measured; durations computed from the report's table by the fetch tool]`.

**Reading** `[review inference]`. Equatorial bubbles are elongated along the magnetic field, so a polar-orbit satellite moving roughly along the field can stay inside one for most of a pass or miss it. The sources read give examples of both a partial and a complete pass and no distribution.

### 6.4 Faraday nulls in time

The earlier pass derived null spacings of 25–506 s at 145.9 MHz for linear antennas (100 to 5 TECU, 1,340 km) ([note 40][n40]). With the cos² law of section 3.3 each null is more than 10 dB deep for 20.5 % of the spacing and more than 20 dB deep for 6.4 %: 5–104 s and 1.6–32 s `[derived]`. The nulls are regular over a few cycles and bunch towards the ends of the pass. Circular polarisation at either end removes them ([note 40][n40]).

### 6.5 Not found

No within-pass patch statistics were found from C/NOFS, COSMIC-2, CERTO or e-POP beacons; the search returned only artificial (HAARP) irregularity results and abstracts. Fremouw et al. 1978, Rino 1979 and Aarons 1982 could not be opened (section 14).

## 7. Compound cases within one pass

Each is a combination of findings above. The products assume the causes are independent, which no source establishes `[review inference throughout]`.

1. **A rotating satellite on a low pass with a zenith-favouring antenna.** A 1,340 km pass peaking at 20° is above the horizon for 18.1 minutes and above 10° for 10.8 (60 %) `[derived]`. Operators report S0–S2 below 10° on eggbeater antennas ([note 40][n40]) `[operator report]`. If rotation then leaves the signal within 10 dB of its peak 80 % of the time (cos² law), about 48 % of the pass carries signal; at the rate of the one RS-44 recording (three intervals in seven within 3 dB) about 26 %, or 4.7 minutes in pieces of tens of seconds.
2. **A gated transponder.** TO-108's cycle leaves 28.6 % of the 7.4–10.6 minutes that a 500–800 km overhead pass spends above 10°: 2.1–3.0 minutes of signal in 2 s pieces `[derived]`.
3. **A poleward pass in a storm at mid-latitude.** The scintillating segment is the last 5–40 % of the pass on the poleward side (section 6.2), where path loss is 8–11 dB above its zenith value, a zenith-favouring antenna is weakest and ground lobing is deepest ([note 40][n40]). Inside it fades last 10–100 ms and come several times a second (section 6.1).
4. **A transponder that stops.** AO-7 entering eclipse, or FO-29 reaching its voltage threshold, removes everything after that instant; nothing sent later in the pass arrives `[documentation]`.
5. **An equatorial evening.** The pass may lie inside one bubble from horizon to horizon with saturated fading at 145 MHz ([note 40][n40]); the time structure is then the 10–100 ms fade for the whole pass, with about 21–42 Faraday nulls on linear antennas at 50–100 TECU `[derived in the earlier pass]`.
6. **A shared, scheduled system.** The Swarm measurement is a compound case observed directly: 14 % of minutes connected, in runs rarely longer than two minutes `[measured]`.

## 8. Table of losses by cause

"n.m." marks a cell for which no measurement was found; a figure beside it is derived or reported, as labelled. Tiers are this review's.

| Cause | Depth (dB) | Duration of one loss | Time between losses | Regular or irregular | Fraction of the pass lost | Tier | Evidence and source |
|---|---|---|---|---|---|---|---|
| Fast tumble, linear antennas (AO-73 class) | n.m.; law gives more than 10 dB for 20 % of time | n.m.; 0.2–0.5 s below −10 dB | 1–2.5 s | Near-periodic; rate drifts over months | n.m.; 20 % of time more than 10 dB down, mean −3 dB | Moderate | Periods `[documentation]`; rest `[derived]` §3.3 |
| Slow tumble, 1U CubeSats at 437 MHz | 5–10 swing (Cute-1, XI-IV); 2–3 (XI-V); 1–3 (Compass-1); lower bounds on null depth | n.m. directly; about half the period: 10–45 s | 20 s to 1.5 min | Near-constant period on one pass; irregular for the small swings | n.m. | Moderate to severe | `[measured; 10 passes, one site, circular tracking antenna]` Voormansik 2009 |
| RS-44 with attached stage | about 20 `[operator report]`; at least 14.6 and 21.2 below the best word `[measured, one pass]` | 10–20 s, perhaps a minute `[operator report]`; at least 20–60 s `[measured, one pass]` | Occasional by one account, periodic by another `[operator reports]`; n.m. | Not established | n.m.; 4 of 7 words more than 6 dB down in one 143 s record | Severe to worst | AMSAT; Meade 2022; Baker 2023; repository recording of 24 December 2026 |
| TO-108 gate | Complete | about 5 s | about 2 s of signal | Described as regular; clock and phase not verified | 71 % `[derived]` | Severe | `[documentation]` AMSAT 2025, 2026 |
| Gain sharing with stronger users | n.m.; 10·log10 of the rise in total input `[derived]` | n.m.; follows others' keying: 5.04 s (FT4), 12.64 s (FT8), voice overs | n.m.; 7.5 s and 15 s sequences when those modes are in use | Irregular; worst in contests | n.m. | Moderate to severe | Mechanism `[documentation]` Miller 1986; `[operator report]` Stoetzer 2015, Baker 2023 |
| Undervoltage, eclipse or mode switch | Complete | Rest of the pass; up to 35 min of eclipse `[derived]` | n.m. | Eclipse predictable; shutdown not | Up to all of the remainder | Worst | `[documentation]` AMSAT pages; `[operator report]` |
| Beacon's own duty cycle (Compass-1) | Complete | 3 min pauses | Bursts | Regular, with exceptions on 2 of 3 passes | Most of the pass | (not a transponder) | `[measured]` Voormansik 2009 |
| Horizon and elevation mask | Complete below the mask | 70–139 s to clear 5°; 125–307 s to clear 10°; 198–351 s to clear 20° | Once at each end | Predictable from orbit and mask | 26–36 % of an overhead pass below 10°; 45–59 % of all visible time | Moderate if planned for; worst if not | `[derived]` §2 |
| Path-loss swing | 8.0–10.6 between 10° and zenith | Whole pass | — | Smooth | — | Moderate | `[derived]` §2.4 |
| Ground-reflection lobing | n.m.; −6 to −20 for G of 0.5–0.9; +7 measured as an enhancement at 2–6° | n.m.; 10 % of a lobe cycle more than 10 dB down at G = 0.9: 2–43 s | 23–421 s at 10° | Regular, lengthening with elevation | n.m.; 10 % of the low part of the pass at G = 0.9 | Moderate to severe | `[derived]` §5.1; one `[measured]` enhancement |
| Site reflections and obstructions by direction | up to about 10 | about 1–6 min `[review inference from ranges]` | One or two per pass | Repeats at fixed azimuths | n.m.; present on 6 of 10 passes | Severe | `[measured; one site, 437 MHz]` Voormansik 2009 |
| Troposphere below 2–5° | 1–10 rms below 2° (bands not separated; near-stationary source) | n.m. for a low orbit; confined to 30–139 s at each end | Once at each end | Irregular | n.m. | Moderate | `[measured]` Crane 1976; confinement `[derived]` |
| Faraday nulls, linear antennas, 145 MHz | n.m.; law as for rotation | 5–104 s below −10 dB | 25–506 s | Regular over a few cycles | 20 % of time more than 10 dB down | Moderate to severe | `[derived]`; fade counts `[operator report]` in the earlier pass |
| Auroral plateau or boundary crossing | S4 0.15–0.47 as night means; Rayleigh at worst (earlier pass) | 38–400 s for a mid-latitude station `[derived]`; whole pass under the oval | Once per pass | Irregular in strength; position follows Kp | 5–40 % of an overhead pass; up to 100 % | Severe | Structure `[measured]` Fremouw 1981, Basu 1981, 1988; durations `[derived]` |
| Localized L-shell enhancement | Phase to about 20 rad at worst; amplitude n.m. here | no more than 10 s (one pass) | Once per pass | Position predictable from geometry | Under 2 % | Moderate | `[measured]` Fremouw 1981; Basu 1981 |
| Equatorial bubble | Saturated at 145 MHz (earlier pass) | 57–200 s per 400 km patch `[derived]`; whole pass when aligned | n.m. | Irregular | Part of a pass to all of it; no distribution | Severe to worst | Patch size `[measured]` Basu 1981; two passes |
| Single scintillation fades | 10 and more | 13–470 ms below −10 dB; 0.05–0.08 s measured below −3 dB | 0.1–5 s | Random | 9.5 % of time more than 10 dB down in Rayleigh fading (earlier pass) | Moderate within a patch | `[derived]` §6.1; `[measured; one pass]` Crane 1974 through the earlier pass |
| Whole-system intermittency (Swarm, 137/148 MHz) | Packet delivered or not | Gaps of minutes | Runs of delivery under 2 min in 98 % of cases | Irregular | 86 % of one-minute windows | Worst | `[measured; system-level]` Ren et al. 2024 |

## 9. What the evidence favours and rules out

All of this section is `[review inference]`. It states what the time structure implies, not how to build anything.

1. **Losses longer than a short word are ordinary.** A 5–20 s word lies wholly inside an RS-44 fade of 10–60 s, a slow CubeSat null of 10–45 s, a lobing or Faraday null, a mask of minutes or a patch crossing. Margin in decibels does not help a word that receives nothing: the 24 December recording lost words that were 15–21 dB down while its neighbours were within 2.5 dB of the best.
2. **Losses are concentrated, not spread.** Apart from the 10–500 ms scintillation fades and the fast tumble, every cause in the table removes one or a few contiguous stretches of seconds to minutes. Protection that spans only a few seconds, or only one word, meets these as total erasures.
3. **The share of a pass lost is often well above one half.** Seventy-one per cent for the TO-108 gate, 57 % of the one RS-44 record more than 6 dB down, 86 % of minutes in the Swarm study, and half or more of a typical pass below 10–20°. Expressed as energy these are 3–9 dB; a reserve of that size is used up by absence alone before any noise margin remains.
4. **Two regular losses exist, and they can alias.** The TO-108 gate (7 s) and a fast tumble (1–8 s) are near-periodic. Any placement of a word's copies that repeats at a commensurate interval could put the same copies in the off time on every repeat. The sources give no stable period to design against, so the placement would have to be safe against a range of periods.
5. **Some losses cannot be bridged within the pass.** A transponder that stops, a satellite that sets, or a mask that hides the rest of the pass removes everything after it. Only what was already sent can count, which favours arrangements in which an early part of the transmission is useful by itself.
6. **The fast fades are the easy part.** Inside a scintillating patch a word of seconds contains tens to hundreds of independent fades; what matters there is the patch's duration and the Doppler width, not the single fade.
7. **Nothing found measures the uplink separately.** Every amplitude record is of a downlink or of the two legs together. For a 145 MHz uplink and 435 MHz downlink the legs can fade differently, and their product is deeper and longer in the null than either (section 3.3).

## 10. What remains unmeasured for RS-44

No source found gives any of the following, and the searches run are listed in section 11.2:

1. The rotation period or periods of the satellite and stage, the axis, and whether the motion is a steady spin or a tumble; whether the period has changed since 2020.
2. Whether the fades are periodic at all. One operator says periodic, one says from time to time; the repository record is too short and too coarse to tell.
3. The distribution of fade depth. The figure of about 20 dB is one operator's estimate; the recording gives two lower bounds.
4. The distribution of fade duration and of the time between fades, on any time scale shorter than 20 s or longer than 143 s.
5. The share of a pass in a fade, and how it varies with the aspect of the pass (GM4IHJ's RS-15 note suggests aspect matters).
6. Uplink and downlink separately: the antenna types, their polarisation and position, and whether the stage shadows one, both or neither. Baker's observation that more uplink power does not help suggests the downlink or the pair, but is not a measurement.
7. The transponder's gain control: whether it acts by sub-band as Baker suspects, its range in decibels, and its attack and release times.
8. Behaviour in eclipse and at low bus voltage. The repository's health note found no battery or power data.
9. Whether the fade is the same across the 60 kHz passband and on the 435.605 MHz beacon, which would allow the beacon to serve as a fade monitor.
10. The contribution of the ground station. The 24 December fall happened near 81° elevation at the transmitter, where a vertical or eggbeater antenna has its own null; no recording separates the two.

A calibrated record of the beacon's amplitude over several whole passes at more than one site, together with a station's own carrier through the transponder, would address items 1–6 and 9 `[review inference]`. The beacon is keyed, so its envelope needs the kind of peak-holding that Voormansik used.

## 11. Sources

### 11.1 Reading status

All web sources were read on 26 December 2026.

**Measured signal records and loss statistics**

- Voormansik, K. (2009), "Satellite Signal Strength Measurements with the International Space University Ground Station and the University of Tartu Ground Station", Master's thesis, University of Tartu (work done at ISU, Strasbourg). <https://portia.astrophysik.uni-kiel.de/~koeppen/GENSO/docs/VoormansikThesis.pdf> — **opened** (extracted PDF text, chapters 3–6; figures not readable).
- Ren, Y., Gamage, A., Liu, L., Li, M., Chen, S., Dong, Y. and Cao, Z. (2024), "SateRIoT: High-performance Ground-Space Networking for Rural IoT", ACM MobiCom '24. <https://par.nsf.gov/servlets/purl/10578570> — **opened** (extracted PDF text; figures not readable).
- Zhao, Y., Wang, W., Wang, X., Kong, L., Yu, J., Zhu, Y., Li, S., He, C. and Chen, G. (2025), "B2LoRa: Boosting LoRa Transmission for Satellite-IoT Systems with Blind Coherent Combining", arXiv:2505.24140 (listed as ACM MobiCom 2025). <https://arxiv.org/abs/2505.24140>, <https://arxiv.org/html/2505.24140v2> — **opened** (HTML version, questioned for its measurement sections).
- LoRa@VSB, VSB – Technical University of Ostrava (2026), "Satellite LoRa Receive Station with Automatic Antenna Tracking" (web page, updated 27 April 2026; author not named). <https://lora.vsb.cz/?p=9075> — **opened**.
- Chai, W., Liu, J., Zhang, Z., Xia, X., Zheng, Y., Hou, N., Yang, Q., Chen, W. and Gu, T. (2025), "Satellite IoT in Practice: A First Measurement Study on Network Availability, Performance, and Costs", Proceedings of the 2025 ACM Internet Measurement Conference, pp. 891–899, doi:10.1145/3730567.3764496 (DOI as given in the OpenAlex record). <https://api.openalex.org/works/doi:10.1145/3730567.3764496> — **abstract only**; the publisher PDF returned "forbidden" and the repository copy a server error.
- Fernandez, L., Ruiz-de-Azua, J. A., Calveras, A. and Camps, A. (2020), "Assessing LoRa for Satellite-to-Earth Communications Considering the Impact of Ionospheric Scintillation", IEEE Access 8, 165570–165582, doi:10.1109/ACCESS.2020.3022433 (DOI as printed on the paper). <https://upcommons.upc.edu/bitstream/handle/2117/335069/09187602.pdf;sequence=3> — **opened** (extracted PDF text; Tables 5 and 6 are images).
- Dascal, P.-V., Palade, T., Dolea, P. and Cristea, O. (2014), "Aspects regarding the characterization of in-orbit satellites using radio observations", 10th International Conference on Communications (COMM), Bucharest. <https://manuscript.isc.ac/Inventory/49/1770576.htm> — **abstract only** (index record; it shows a DOI that was not checked at a registry and is not recorded here).
- Huang, M.-X., Hong, M.-Y. and Juang, J.-C. (2018), "Analysis of Tumbling Motions by Combining Telemetry Data and Radio Signal", 32nd Small Satellite Conference. <https://digitalcommons.usu.edu/smallsat/2018/all2018/478> — **abstract only**; the 80°/s figure is **second-hand** from a search summary of the companion IAC-18 abstract.

**Troposphere and ionosphere**

- Crane, R. K. (1976), "Low Elevation Angle Measurement Limitations Imposed by the Troposphere: An Analysis of Scintillation Observations Made at Haystack and Millstone", MIT Lincoln Laboratory Technical Report 518, DTIC ADA031575. <https://archive.org/stream/DTIC_ADA031575/DTIC_ADA031575_djvu.txt> — **opened** (OCR; first 100,000 characters, questioned twice).
- Fremouw, E. J., Lansinger, J. M. and Miller, D. A. (1981), "Geophysical Analysis of Coherent Satellite Scintillation Data", DTIC ADA110773. <https://archive.org/stream/DTIC_ADA110773/DTIC_ADA110773_djvu.txt> — **opened** (first 100,000 of 127,016 characters; the earlier pass also opened it).
- Basu, Su., Basu, S., Livingston, R. C., Whitney, H. E. and MacKenzie, E. (1981), "Comparison of Ionospheric Scintillation Statistics From the North Atlantic and Alaskan Sectors of the Auroral Oval Using the Wideband Satellite", AFGL-TR-81-0266, DTIC ADA111871. <https://archive.org/stream/DTIC_ADA111871/DTIC_ADA111871_djvu.txt> — **opened** (first 100,000 of 140,699 characters; OCR partly garbled).
- Basu, S., Basu, Su., MacKenzie, E., Hagan, M. P. and others (1981), "Analyze and Study Ionospheric Scintillation and Total Electron Content Variability", AFGL-TR-81-0087, Emmanuel College, DTIC ADA103898 (author list partly garbled in the OCR). <https://archive.org/stream/DTIC_ADA103898/DTIC_ADA103898_djvu.txt> — **opened** (first 100,000 of 410,580 characters).
- Basu, S., Basu, Su., MacKenzie, E. and Weimer, D. (1988), "Ionospheric Scintillations and In-Situ Measurements at an Auroral Location in the European Sector", DTIC ADA200761. <https://archive.org/stream/DTIC_ADA200761/DTIC_ADA200761_djvu.txt> — **opened** (again, for within-pass structure).
- Aarons, J. (1975), "Global Morphology of Ionospheric Scintillations II", AFCRL-TR-75-0135, DTIC ADA013785. <https://archive.org/stream/DTIC_ADA013785/DTIC_ADA013785_djvu.txt> — **opened** (first 100,000 characters). This is the 1975 report, not the 1982 paper of similar title.
- Livingston, R. C., Rino, C. L., Cousins, M. D., Fremouw, E. J. and Fair, B. C. (1977), "Wideband Satellite Observations", DTIC ADA048801. <https://archive.org/stream/DTIC_ADA048801/DTIC_ADA048801_djvu.txt> — **opened** from character 100,000 (conclusions only; nothing on within-pass timing).
- Mokole, E. L. (1991), NRL Report 9343, DTIC ADA239534. <https://archive.org/stream/DTIC_ADA239534/DTIC_ADA239534_djvu.txt> — **opened** (again, for pass durations).
- Vogel, W. J. and Goldhirsh, J. (1988), "Fade measurements at L-band and UHF in mountainous terrain for land mobile satellite systems", IEEE Transactions on Antennas and Propagation 36. <https://ntrs.nasa.gov/citations/19880046272> — **abstract only**; 870 and 1,502 MHz at 45° elevation, outside this review's scope and not used.

**Satellites: documentation and operator reports**

- AMSAT, RS-44 page (updated 27 April 2025). <https://www.amsat.org/two-way-satellites/rs-44/> — **opened**.
- AMSAT, TO-108 page (updated 27 April 2025). <https://www.amsat.org/two-way-satellites/to-108/> — **opened**.
- AMSAT, "Live linear satellites" (updated 31 October 2026). <https://www.amsat.org/live-linear-satellites/> — **opened**.
- Baker, K. (VA3KSF/KB1SF) (2023), "Amateur Radio Satellites: Spotlight on DOSAAF-85 (RS-44)", The Canadian Amateur, November/December 2023, pp. 23–24. <https://www.rac.ca/mivahih/2023/10/November2023TCA_small.pdf> — **opened** (extracted PDF text).
- Meade, R. (KB3WFQ), "FT4 Satellite Operations: My Setup and an RS-44 Demo", R3 Radio Research (15 May 2022; written up 7 December 2026). <https://r3radioresearch.com/p/ft4-satellite-operations/> — **opened**.
- Gunter's Space Page, "DOSAAF-85 (RS 44)". <https://space.skyrocket.de/doc_sdat/dosaaf-85.htm> — **opened**.
- Miller, J. (G3RUH) (1986), "Phase 5 Satellites", Oscar News 58, p. 29. <https://amsat.org/articles/g3ruh/102.html> — **opened**.
- Stoetzer, P. (N8HM) (26 July 2015), AMSAT-BB, "Why too much uplink power is bad". <https://mail.amsat.org/archives/pipermail/amsat-bb/2015-July/054255.html> — **opened**.
- G3PLX (18 January 2014), comments on the PCSAT2 PSK31 transponder's gain control. <https://www.aprs.org/PSK31/G3PLX-AGC-18Jan.txt> — **opened**; no time constants or decibels, not used.
- GM4IHJ, Satgen 402 (7 December 1996) and 637 (9 June 2001). <https://www.amsat.org/amsat/ftp/articles/satgen/sgen402.txt>, <https://www.amsat.org/amsat/ftp/articles/satgen/sgen637.txt> — **opened**.
- Libre Space community forum, thread on observations 316643, 316642 and 316639 (November 2018). <https://community.libre.space/t/obs-316643-316642-316639/2846> — **opened**; a proposed method, no results.
- Deng, J., Benkhelifa, F. and Alouini, M.-S. (2025), arXiv:2502.16179 — **abstract only**; analytical, not used.
- McLarnon (1997) on VHF/UHF multipath and Ippolito (1986) on atmospheric loss — **second-hand** through Voormansik 2009.

**Repository documents used**

- [Note 40][n40] and [its review][pf] (earlier satellite pass); [relay-interruptions note][ri]; [RS-44 and QO-100 health note][health]; [relay-gain note][rg]; [FT4 signal note][ft4]; the [24 December][m24] and [26 December][m26] 2026 RS-44 measurement notes.

### 11.2 Searches run

Fourteen web searches, in this order: (1) RS-44 fading period and rotation; (2) CubeSat tumble rate from received signal strength at UHF; (3) LoRa satellite packet loss against elevation (TinyGS, FOSSASAT, Norby); (4) linear transponder gain control and power sharing; (5) RS-44 fade duration in operator reports; (6) Wideband, HiLat and Polar BEAR patch duration within a pass; (7) low-orbit satellite IoT measurement campaigns with packet delivery against elevation; (8) low-elevation fading at VHF and UHF from satellite beacons; (9) Orbcomm, Argos and AIS fade-duration and burst statistics; (10) the Tianqi constellation measurement study; (11) RS-44 fading period on the SatNOGS and AMSAT lists; (12) transponder gain-control range and time constants; (13) CERTO, COSMIC-2 and C/NOFS beacon scintillation within a pass; (14) SatNOGS observation analyses against elevation. In addition, three title queries were sent to the Internet Archive's catalogue to locate DTIC scans of named reports.

## 12. What this review does not establish

- **No measured distribution of fade duration, interval or depth for any amateur linear transponder.** Section 3.4 is all that was found for RS-44; nothing comparable was found for AO-7, FO-29, JO-97, AO-73 or TO-108.
- **The 437 MHz rotation records do not transfer directly.** They are one site, ten passes, 2009, 1U CubeSats, a circular tracking antenna, one-second sampling and a 10–15 dB usable range. They do not describe an omnidirectional station, 145 MHz, a transponder, or a satellite joined to a rocket stage.
- **The cos² tables are a law, not a measurement.** Real satellite patterns, shadowing and mixed polarisation were not measured in any source read.
- **Gain sharing is unquantified.** No source gives the decibels a weak user loses, how often, or a time constant.
- **Whether TO-108's cycle is a stable clock** and how long it has persisted in that form.
- **How often transponders stop in mid-pass** from undervoltage, eclipse or mode change.
- **Burst statistics for Orbcomm, Argos and AIS links.** One search did not find them; that is not evidence that none exist. NOAA APT was not searched.
- **The Swarm and LoRa figures are system-level.** They include protocol schedule, modem threshold, interference and satellite attitude, and cannot be divided among causes.
- **Tropospheric fading and ducting at 145 and 435 MHz on a low-orbit path.** Crane 1976 used a nearly stationary source and its band attribution was not verified in the extract.
- **Reflection coefficient and null depth of ground lobing** for omnidirectional antennas at either band.
- **The share of a pass that scintillates**, as a distribution, for any region. Sections 6.2 and 6.3 rest on geometry, two reports of where enhancements lie and two described equatorial passes.
- **Anything from Solar Cycle 25.** All ionospheric sources here date from 1975–1991.
- **The geometry ignores Earth rotation, orbit eccentricity and station latitude.** RS-44's 1,175 × 1,511 km orbit is treated as 1,340 km circular.
- **The modem's response.** No source tested the modem, or any comparable weak-signal code, against these time structures; section 9 is inference.

## 13. Searches not run

- NOAA APT and other 137 MHz weather-satellite reception studies against elevation.
- Argos and other 401 MHz data-collection uplinks by name, beyond the one combined query.
- Lacuna Space and FOSSA Systems measurement reports by name.
- SatNOGS observation data for RS-44 (the database page was returned by a search but its waterfalls are images and were not opened).
- Rocket-body rotation literature (optical light curves of Briz-KM stages), which might bound RS-44's rotation period independently of radio data.
- AO-73, JO-97, FO-29 and AO-7 status updates later than those in the earlier pass and the repository notes.
- The cause and history of TO-108's cycle.
- Rino and Owen (1980) and Rino and Matthews (1980) on localized auroral enhancements, by title.
- Equatorial bubble size and spacing statistics from recent literature (GNSS and in-situ), and polar-cap patch sizes.
- VHF and UHF ducting on Earth-space paths.
- Measured two-ray reflection coefficients for amateur satellite antennas.

## 14. Sources named but not opened

- AMSAT-BB list archive (current system): the RS-44 threads and the messages on transponder gain control returned by searches all refused the fetch, including <https://mailman.amsat.org/hyperkitty/list/amsat-bb@amsat.org/message/YF2N2BCKQ6IVHZB47RWGYQHA6QRBAZ2P/>, <https://mailman.amsat.org/hyperkitty/list/amsat-bb@amsat.org/thread/2HH56ULYEZ7UT5DEA3RKTUWV6ZUE6PG7>, <https://mailman.amsat.org/hyperkitty/list/amsat-bb@amsat.org/thread/TWKQBBCA646VB6ICN4QGI6CSJQNN56BV> and <https://mailman.amsat.org/hyperkitty/list/amsat-bb@amsat.org/message/DUWSDSCFX4OWFDDD75EZ3NSUBMJ43PSR>.
- Full texts refused by the host: <https://core.ac.uk/download/220135982.pdf> (believed to be Huang et al. 2018), <https://core.ac.uk/download/60439184.pdf> (described by a search summary as an AAUSAT-II beacon study sampled at 8 Hz; not identified), <https://core.ac.uk/download/161911012.pdf> (150 and 400 MHz beacon scintillation in the October 2003 storm, per a search summary).
- Chai et al. 2025, full text (above).
- A 2023 Earth, Planets and Space paper using S4 from a 400 MHz low-orbit beacon at Bangkok: <https://earth-planets-space.springeropen.com/articles/10.1186/s40623-023-01877-6> (service unavailable; also not opened by the earlier pass).
- Fremouw et al. (1978), Radio Science 13, 167–187; Rino (1979); Aarons (1982), Proceedings of the IEEE; Kintner et al. (2007) — still not opened.
- Rino and Owen (1980) and Rino and Matthews (1980), Journal of Geophysical Research, on auroral enhancements and morphology — known from the reports above, not opened.
- Beacon results returned by search and not opened: Bernhardt et al. and Siefring et al. on CERTO at 150 and 400 MHz over HAARP (artificial irregularities); a 2014 URSI paper (GH2-3); a 2010 Beacon Satellite Symposium abstract on C/NOFS decorrelation distances; an Instituto Geofísico del Perú repository item; <https://par.nsf.gov/servlets/purl/10520217>.
- Goldhirsh and Vogel's handbook of propagation effects for mobile satellite systems (<https://courses.ece.ubc.ca/571s/MobSatSysHandbook.pdf>) and several NASA NTRS land-mobile reports returned by searches: at 870 MHz and above, and in other reviewers' scope.
- King et al. (2024) on AO-7, Davidoff (1978), the JARL FO-29 notice of March 2026 and the AMSAT-UK FUNcube pages: used through the earlier pass and the repository notes, not re-opened.
- Recommendation ITU-R P.618-14: used through [note 40][n40], not re-opened.
- The remainder of ADA103898 (characters 100,000 to 410,580), which contains its high-latitude papers, and of ADA111871 and ADA110773.

## 15. Contradictions and doubts

**Between sources**

- *RS-44's fades: short or long, periodic or not.* AMSAT calls them short; Meade gives 10–20 s and perhaps a minute; the repository record shows at least 20–60 s. Baker calls them periodic; Meade says from time to time. None gives a period.
- *RS-44's cause.* AMSAT attributes the fading to rotation of the stage; Baker to the rocket body blocking both antennas. Both may be true; no source measured either.
- *RS-44's transponder width.* Baker's article gives 30 kHz; AMSAT's page gives 60 kHz.
- *Measured rotation swing against the planning figures.* Voormansik's 2–10 dB is well below the 10–20 dB allowed in the earlier pass and the roughly 20 dB reported for RS-44. The measurement used a circular tracking antenna and could not register deep or brief nulls (section 3.1), so the figures are not in direct conflict.
- *Voormansik's text and table.* The running text assigns the 1–1.5 minute period to XI-V under a figure captioned XI-IV; Table 4.1 assigns it to XI-IV and 20 s to XI-V. The table is followed here.
- *Compass-1.* Its team reported working attitude control, yet the thesis lists a 30 s, 1–3 dB fluctuation; the author leaves the cause open.
- *Swarm pass durations.* Ren et al. quote passes of 14–45 minutes (for example 31 minutes at 71° maximum elevation). A single satellite at 500–1,340 km is above the horizon for at most 11.5–21.4 minutes `[derived]`. Their "pass" is therefore not one geometric pass of one satellite, or is defined differently, and the 14 % connection share is not a share of a geometric pass.
- *Swarm causes.* The same paper lists precipitation and cloud among the causes of VHF link variation. The ITU-R texts read by the earlier pass treat tropospheric attenuation below 1 GHz as negligible except at low elevation. The paper offers no measurement separating weather from other causes.
- *Zhao et al.'s campaign.* The paper's text as extracted describes 60 passes over ten months; a search summary of the same paper speaks of a 90-day campaign. The loss of up to 90 % has no stated conditions.
- *Elevation dependence.* Zhao et al. find detection improving with maximum elevation yet poor even above 80°; Ren et al. find no dependence of connection share on maximum elevation; the Ostrava station received most frames below 30°. The three systems differ in protocol, band and antenna, and none isolates elevation.
- *Crane 1976.* The abstract and the body give different pairs of figures (1–10 dB below 2°; 0.5–14 dB below 1°) and neither sentence, as extracted, names the band.
- *Basu et al. 1981 (Huancayo).* The scintillating stretch is given both as 66–72° W and as about 20° of latitude; the two were not reconciled from the text extracted.
- *Fremouw et al. 1981.* The direction of the 5.5° displacement of the boundary circle was returned by the fetch tool as towards the dayside, which would put the night-time boundary at higher latitude than the day-time one, the reverse of the usual auroral geometry. The OCR or the extraction is suspect.

**Between a source and the brief**

- The brief describes repeated fading that obstructs much of many ten-bit intervals. The RS-44 evidence supports this for 20 s words. For 123 s words the single test of 26 December recovered all four words at one site, which neither supports nor refutes it.
- The brief treats a quiet frequency as no assurance against interruption. Every cause in section 8 except gain sharing acts on a channel with no other user, which agrees with the brief.
- The brief's hope that a reserve of X dB should cover the loss of the corresponding share of a message can be compared with the shares found: 71 % (5.4 dB) for the TO-108 gate, 86 % (8.5 dB) for the Swarm system, and half or more of most passes for a 10–20° mask. These are shares of time, and whether a code can turn a decibel reserve into tolerance of that share of erasure is the subject of other reviews.
- The brief describes stations with mostly omnidirectional antennas. The only measured amplitude records found used a tracking Yagi; the evidence for omnidirectional stations is operator report and geometry.

[brief]: research-brief.md
[script]: scripts/review-satellite-path-interruption-time-structure.py
[out]: scripts/review-satellite-path-interruption-time-structure.out.txt
[n40]: ../../../satellite/Fable-5.2/40-propagation-fading-and-noise.md
[pf]: ../../../satellite/Fable-5.2/reviews/review-propagation-fading-scintillation.md
[ri]: ../../../satellite/Astra-6.3/relay-interruptions.md
[health]: ../../../satellite/Astra-6.3/health-rs44-qo100.md
[rg]: ../../../satellite/Astra-6.3/relay-gain.md
[ft4]: ../../../satellite/Astra-6.3/ft4-signals.md
[m24]: ../../../satellite/Astra-6.3/measurements/rs44-matrix-20261224/README.md
[m26]: ../../../satellite/Astra-6.3/measurements/rs44-matrix-20261226/README.md

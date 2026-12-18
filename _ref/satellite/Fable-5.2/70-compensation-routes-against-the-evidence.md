# The four compensation routes against the evidence

17 December 2026 · synthesis of evidence reviews and theoretical calculations, with no new web research · research only: no modem code changed

Built from the reviews of [orbit refinement][or] (OR) and [compensation practice][dc] (DC) in full; the findings of [orbit prediction][op] (OP), [kinematics][dk] (DK), [satellites][lt] (LT), [link budget][lb] (LB), [estimation][es] (ES), [station hardware][ic] (IC), [software][sw] (SW) and [propagation][pf] (PF); and the theoretical [pass calculation][calc-dpk].

The user named four ways to hold a weak signal on frequency through a low-orbit amateur linear transponder, in order of preference: (1) open-loop prediction from station location and orbital elements issued hours or days earlier; (2) the measured Doppler of the satellite's beacon; (3) a sparing radar-like transmission through the satellite, whose result updates the prediction; (4) other users' transmissions. **Prediction removes the orbital Doppler to within one timing error per pass: a few tenths of a second with day-old elements on the prediction review's planning ranges (a review inference for the moderate case, up to 2 s in the severe one, and not measured on any amateur transponder satellite). Neither prediction nor a separate beacon removes the transponder's own frequency error, hundreds of hertz to kilohertz where measured; only a signal that has passed through the transponder shows it.** Measuring one time correction and passing it on is demonstrated in laser ranging and navigation research, and on no amateur transponder. This note recommends no design; options are in [note 90][n90].

## How to read the figures

- **Labels** such as `[measured]` and `[review inference]` are the reviews' own; `calc/` figures are `[modelled]` and theoretical. *Derived here* marks this note's arithmetic.
- **Terms.** A *loop* is a station's own signal returned through the transponder. The *translation oscillator* sets the transponder's frequency shift. The *timing error* δt is the time by which a prediction is early or late, whatever the cause (OR's time bias). The *residual* is what a correction leaves; f₀ is its constant part, a carrier offset in the modem's terms. The *pedestal* is the transponder's noise floor across its passband. A *word* is the modem's ten-bit unit, 5.12–12.8 s at the reference profile ([repository context][ctx]).

## What has to be removed

After a correction the residual is close to δt × (Doppler rate) + f₀, to 0.004 Hz for δt = 1 s on a 500 km overhead pass `[derived]` ([ES §7.1][es-71]).

| Error term | Size | Evidence |
|---|---|---|
| Orbit timing error δt | 0.1 s leaves 15.9 Hz and 1 s leaves 159 Hz (500 km overhead, 435.1 MHz); 5.3 and 53 Hz on the RS-44-like 87° pass, 2.5 and 24.5 Hz on its 30° pass | `[modelled]` ([calc Table 3][calc-dpk]; [note 10][n10]) |
| Station references | ±0.5 ppm rating: ±73 Hz at 145.9 MHz, ±218 Hz at 435 MHz; up to 291 Hz in a loop or between two stations through an inverting 145.9/435.6 MHz transponder | `[documentation]`; `[derived]` ([IC §3][ic-3]; [DC §6.3][dc-63]) |
| Translation offset | QO-100 144 Hz (one station, 2019); FO-29 about 4.2 kHz (one pass, 2017); AO-73 up to 15 kHz with temperature; RS-44 not documented | `[measured]`, `[measured]`, `[documentation]` ([DC §9.1][dc-91], [§6.1][dc-61]; [LT §7][lt-7]; [note 30][n30]) |
| Translation drift within a pass | FO-29: 111 mHz/s, about 100 Hz over one eclipse pass; nothing else measured on a transponded signal | `[measured]` ([DC §6.1][dc-61]) |
| Clock, latency, ionosphere | 30 ms of clock or latency is 1.6–4.8 Hz at 435.1 MHz at the calculation's 53–159 Hz/s (RS-44-like and 500 km overhead passes); the hardware review's simpler straight-line range of 100–300 Hz/s reads 3–9 Hz at 435.6 MHz, and its upper end is reached by no amateur transponder orbit ([note 60][n60]); the ionosphere adds 0.2–5 Hz at 145.9 MHz and 0.1–1.6 Hz at 435.6 MHz | `[derived]` ([calc Table 3][calc-dpk]; [IC §14][ic-14]; [PF §3.5][pf-35]) |

AO-73's 600–800 Hz per pass is its telemetry beacon, from the transmit chain, and RS-44's 200–350 Hz is a beacon residual of unestablished cause; neither is translation drift ([OR §5.3][or-53]; [DC §6.1][dc-61]).

Under the "One True Rule" each station tunes both its hops so that its signal is constant at the satellite, using only its own range-rate `[documentation]` `[review inference]` ([DC §1.1][dc-11]; [DK §6][dk-6]; [Williamson 1994][src-otr]). It works only if every station follows it, and a receiving station that does still does not know the transponder's offset. The modem's present reach is ±31.25 Hz in ordinary search and ±1,650 Hz in the wide-offset profile `[documentation]` ([repository context][ctx]; [note 65][n65]).

## Route 1: open-loop prediction

**Removes** the orbital Doppler of a station's own hops, including the curvature inside a word. **Leaves** δt, both references, and the translation offset and drift: mostly a slowly varying common offset, plus a small timing term. DC judges that a design relying on route 1 alone "would seem to need" a carrier-offset search of some kilohertz or a separate calibration from routes 2 or 3; DK, counting tens to hundreds of hertz for each of the radio's reference and the transponder oscillator, that an offset search or calibration is needed whatever the orbit accuracy `[review inference]` ([DC routes][dc-routes]; [DK routes][dk-routes]).

**Demonstrated.** Element error lies almost wholly along the track, where 1 km is 0.13 s. At epoch it is 0.3–0.9 km for 14 of 16 laser-ranged satellites; above 700 km it grows about 1.5 km a day (4 satellites) `[measured]` `[derived]` ([OP §2.1][op-21]). One pass with elements six days old needed a 7.38 s shift, leaving a few hertz `[modelled]` (one satellite, 420 km; [DC §6.2][dc-62]). RS-44's beacon, after computer correction with the newest elements, wandered up to 350 Hz (85° pass) and 200 Hz (9° pass) `[measured]` (two passes, 2020; [AMSAT Journal][src-ft4]); timing alone would need about 9 s, so DC thinks a satellite or receiver drift as likely `[review inference]` ([DC §6.1][dc-61]).

**Derived only.** OP's planning ranges for δt `[review inference]` ([OP §2.3][op-23]; [note 20][n20]):

| Orbit | Elements 1 day old: moderate / severe | 7 days old: moderate / severe |
|---|---|---|
| 700 km and above (RS-44, AO-7, FO-29) | 0.15–0.35 s / about 0.5 s | 0.8–1.6 s / about 3 s |
| 450–600 km | 0.25–0.65 s / 0.65–2 s | 2–5 s / 10–13 s |

**Needs.** Elements, whose median age in the CelesTrak amateur group was 11.5 h and maximum 61.8 h `[measured]` (97 objects, one snapshot; [OP §4][op-4]); a clock good to tens of milliseconds; position better than a six-character locator, which costs 0.46–0.73 s `[derived]` ([OP §8][op-8]; [note 60][n60]).

**Failure.** Moderate: tenths of a second. Severe: a geomagnetic storm; in May 2024 one satellite's decay rose from 38 to 180 m a day `[measured]`, 5.3 s unmodelled after two days `[derived]` ([OP §3.2][op-32]). Worst: a new launch, whose first elements came 9–29 days later `[measured]`, with a wrong object tens of seconds away `[review inference]` ([OP §5][op-5]).

**Precedents and cost.** Every amateur tracking program predicts and adds a per-satellite calibration found by listening `[documentation]` ([DC §2.1][dc-21]). Professional open-loop systems budget ±0.1 ppm (±0.2 ppm for narrowband terminals at or below 1 GHz), with broadcast ephemeris valid for 5 to 900 s and not for hours or days (the validity figure was read from a search excerpt), and leave the satellite's error to the network `[standard]` ([DC §8.1][dc-81]). The precedent therefore covers prediction from elements minutes old, not day-old ones. No comparison of public elements with a precise orbit was found for any amateur transponder satellite ([OP limits][op-limits]). Predicting costs others nothing, but transmitting without hearing one's own downlink runs against the IARU Region 1 recommendation and is forbidden on QO-100 `[standard]` `[documentation]` ([LB routes][lb-routes]; [note 50][n50]).

## Route 2: the beacon's measured Doppler

**Removes** δt and the constant offset of the beacon as this station hears it. That constant mixes the beacon's error with the station's own reference error, so the shape against time is the measurement ([IC routes][ic-routes]). It says nothing of the uplink hop, the other station, or the f₀ of a transponded signal ([ES routes][es-routes]).

**Which beacons.** Only RS-44 and QO-100 pair a continuous transponder with a working beacon ([note 30][n30]). A beacon reveals translation error only if it passes through the transponder, as QO-100's ground-uplinked beacons do, or shares its oscillator. The FUNcube telemetry carrier does neither: it comes from the transmit chain, and the documented drift is in the receiver `[review inference]` ([LT §6][lt-6]). For RS-44, FO-29 and AO-7 the relation is undocumented; the one hint is an FO-29 pass on which transponded signal and beacon drifted in the ratio 1.306, against 1.335 for one oscillator `[measured]` ([DC §9.2][dc-92]; [Estévez 2017][src-fo29]).

**What one pass determines** `[derived]` (Fisher bound; spherical non-rotating Earth; no ionosphere; random error only; [OR §1.2][or-12]): δt and f₀ well; cross-track offset, height and linear drift hardly at all. How much of the pass is needed, over 500–1,400 km and 15–80° passes ([OR §5.4][or-54]; [script Table 2][or-out]):

| Data used | Solved for | δt uncertainty at 435.65 MHz, seconds per hertz of noise |
|---|---|---|
| Whole pass | δt, f₀ | 0.001–0.011 |
| Acquisition to closest approach | δt, f₀, cross-track, drift | 0.003–0.26 |
| ±60 s around closest approach | δt, f₀ | 0.003–0.72 |
| First 120 s, rest frequency known | δt | 0.003–0.053 |
| First 120 s, all free | | not practical |

A correction therefore arrives late unless the rest frequency is already known (to 0.5–16 Hz for 0.1 s), and OR judges it most useful for the next passes `[review inference]` ([OR routes][or-routes]).

**Demonstrated.** One CubeSat near 840 km, a keyed CW beacon near 436.8 MHz, one amateur station, January 2008: epoch corrections of 2 s (elements three weeks old) and 7 s (four months), no uncertainty stated `[measured]` ([OR §2][or-2]; [Oda 2008][src-oda]). One pass of a new CubeSat at 437.37 MHz, 2017: 223 Hz RMS, 102 Hz after a 4 s shift (`[operator report]` in OR, `[measured]` in DC; [Estévez 2019][src-strf]). Amateur fits leave 15–220 Hz RMS `[operator report]`, far above the thermal bound ([OR §5.1][or-51]). No published example reaches ±0.1 s from an amateur beacon with a stated reference ([OR §5.5][or-55]).

**Needs.** A beacon that is on and audible: beacon-level downlinks reach an omni at roughly 26–47 dB-Hz (FO-29) and 33–51 dB-Hz (AO-7) `[derived]`; RS-44's beacon power is unpublished ([LB routes][lb-routes]). Time tags good to tens of milliseconds, since a clock error cannot be told from δt ([OR §5.6][or-56]).

**Failure.** Moderate: fades leave gaps of seconds to tens of seconds `[review inference]` ([PF routes][pf-routes]). Severe: the beacon's oscillator moves; AO-73's carrier fell about 600 Hz in a sunlit pass and rose 800 Hz in an eclipse pass `[measured]` (two passes, 2013), and curved or stepped drift corrupts δt `[review inference]` ([OR §5.3][or-53]). Worst: steps of 1.0–1.5 kHz `[operator report]`; no beacon (JO-97); a beacon on another oscillator taken as the transponder's.

**Precedents and cost.** Beacon lock is routine on QO-100 ([DC §9.1][dc-91]). One unimplemented proposal would publish a beacon-measured time shift for worldwide use `[operator report]` ([DC §9.2][dc-92]). Receiving loads nothing and no rule bears on it.

## Route 3: sparing radar-like sounding

**Loop Doppler.** Through an inverting transponder the loop shifts like a one-way carrier at the difference of the two frequencies, plus the translation error `[derived]` ([OR §6.3][or-63]): 289.2 MHz for 145.9/435.1 MHz `[modelled]` ([calc README][calc-readme]), 289.675 MHz for RS-44's mid-band in OR. It exposes the translation offset, which a beacon on another oscillator cannot. It carries the same single-pass orbit information as a beacon and separates oscillator from orbit no better `[review inference]`. The station's own reference enters as its error times the sum of the frequencies, ±290 Hz (OR) or ±291 Hz (DC, IC; rounding) at ±0.5 ppm `[derived]`, inseparable from the satellite's error without an external standard. A zero crossing alone cannot separate timing from offset: 100 Hz mimics 1.7 s at 800 km `[derived]` ([DK routes][dk-routes]).

**Range.** Delay is untouched by any oscillator. One range good to 1 km fixes δt to 0.14–0.27 s at acquisition `[derived]` ([OR §6.4][or-64]). Noise allows 0.22 km in 60 s with a 1 kHz tone at 20 dB-Hz `[derived]`. Calibration is the limit: 1 ms is 150 km, against a station latency of 35–60 ms each way, expected but unmeasured `[review inference]` ([IC §6][ic-6]).

**Needs.** Full duplex. One IC-7100 cannot hear its own echo: turnaround is 30 ms `[measured]` (one unit, same band; [QST 2014][src-qst]) and the echo returns in 3–31 ms `[derived]` ([IC §5][ic-5]). OR's 3.3–26 ms and DC's 3–20 ms use other elevation limits and heights. A second receiver needs at least 60 dB of diplexer isolation `[operator report]` ([AA2TX][src-desense]) and brings its own reference error ([IC §10][ic-10]; [note 60][n60]). A pedestal-level probe needs tens of milliwatts EIRP and reaches an omni at 12–31 dB-Hz with no other users `[derived]`, on a model perhaps 2–13 dB optimistic ([LB routes][lb-routes]).

**Failure.** Moderate: the probe falls in a rotation null, or a strong user's gain-control action removes 3.45 dB (`[measured]`, QO-100 wideband transponder) to 16 dB or more (worked examples). Severe: the uplink desensitises the station's own receiver, as one operator found on FO-29 `[operator report]` ([OR §6.5][or-65]). Worst: an uncalibrated delay gives a wrong range, and the measured offset mixes two receivers' references unless they are calibrated ([IC routes][ic-routes]).

**Precedents.** Listening to one's own downlink is the standard amateur calibration and the only documented way to fix the uplink offset `[documentation]` ([DC routes][dc-routes]). Command stations ranged the Phase 3 satellites to about 30 m resolution `[documentation]`; two weeks of it at 145 MHz left 5 km RMS `[measured]` ([OR §6.1][or-61]; [Miller 1997][src-g3ruh]). On QO-100 one operator ranged to about 1 m RMS code noise with 100 W and a dish `[operator report]` ([Estévez 2020][src-ranging]). **No ranging or echo-delay measurement by a user on a low-orbit linear transponder was found** in 28 searches before the shared allowance ended ([OR limits][or-limits]).

**Cost to others.** Only this route loads the transponder, whose gain control and power are shared ([LT routes][lt-routes]). Guidance found: hear your own downlink, minimum power, no swept carriers; short keyed test signals are accepted `[documentation]` ([OR §7][or-7]). QO-100 is explicit: nothing above the beacon, full duplex mandatory, unattended stations only for disaster communication with permission ([AMSAT-DL][src-dl]). For low orbits no text was found on below-noise probes, duty cycle or unattended operation, which OR calls a gap, not a permission ([note 50][n50]). A result holds about a day at 450–600 km in quiet conditions, a week or more at 1,200 km and above, and hours in a storm `[review inference]` ([OP routes][op-routes]).

## Route 4: other users' transmissions

**Shared and not shared.** All passband signals share the translation oscillator and the downlink path to the listener `[review inference]` ([OR §8][or-8]). Each has its own uplink frequency, uplink Doppler, reference and tuning history. A computer-tuned station looks like a beacon of unknown rest frequency. A hand-tuned one walks 4.5–6.9 kHz over a pass if it tunes only the higher band and 13–21 kHz if it holds that band fixed `[derived]` ([DC §1.4][dc-14]). About half of stations tuned by computer in the one survey `[operator report]` (one author, 2010; [DC §1.3][dc-13]).

**What it can give.** LT, IC and SW say such signals give rate more readily than absolute offset. LB says they show translation offset, passband edges and gain-control state better than Doppler at the precision of a 6.25 Hz lattice ([LB routes][lb-routes]). OR finds the common rate weak for δt. These fit if kilohertz placement of the passband is separated from hertz-level δt or f₀; that reading is this note's, not a finding.

**Needs and failure.** Reception only, which one IC-7100 can do; ordinary users reach an omni at 32–51 dB-Hz `[derived]`. There must be users: four days gave 100 reports for RS-44 and 11 for AO-73 `[operator report]` ([LT routes][lt-routes]). Moderate: signals last seconds to tens of seconds, too short for δt with a free offset. Severe: SSB voice has no carrier. Worst: a walking signal is taken as a reference and the error is kilohertz.

**Precedents and cost.** Blind Doppler tracking is demonstrated on satellites' own emissions (six Starlink satellites, 11.325 GHz, about 800 s `[measured]`; [OR §4][or-4]). **Not found:** any report of a common drift rate across transponder users, of pedestal-edge tracking, or of third-party signals correcting an amateur satellite's orbit; the search for blind methods could not be run ([OR limits][or-limits]). It costs other users nothing.

## What the reviews raise beyond the four routes

Reported as the evidence presents it, not as a recommendation.

**The modem's own decodes as measurements.** Each decode has a frequency, drift and arrival time. δt leaves δt times the Doppler rate, and translation or reference error leaves a constant `[derived]`; a run of decodes samples the curve a beacon would `[review inference]` ([OR §9][or-9]). Per-word estimates good to 0.5 Hz on a 500 km overhead pass give δt to 28 ms from a 60 s arc (4 words), 5.9 ms from 120 s (9 words) and 1.6 ms from 600 s (46 words) `[derived]` ([ES §7.3][es-73]); OR's bound agrees once sample counts are matched (*derived here*). Over 60 s δt and f₀ correlate above 0.999. No source fits this two-parameter form to a communications signal ([ES §7.2][es-72]).

**Corrections shared as text.** Laser-ranging stations have shared a per-satellite time bias since about 1997 `[documentation]` ([OR §3][or-3]; [Wood and Gurtner][src-tb]). One satellite's element-based predictions over 52 passes were off by −1.95 to +1.90 s, median magnitude 0.19 s `[measured]` `[derived]` ([Kim et al.][src-kim]); independent estimates of the same pass agreed within about 10–110 ms (11 passes) `[measured]`. In navigation research an ephemeris refined at one receiver cut another's position error from 6.85 km to 343 m `[measured]` (one satellite, one pass; [OR §4][or-4]). Amateur calibration files circulate, each including its maker's radio error `[operator report]` ([SW §7][sw-7]). **No precedent was found** for amateur stations exchanging a time bias or translation offset as text. OR infers that a shared correction must name the element set, the bias, its time and a quality figure, and that a translation offset can be shared only between stations that know their own reference errors `[review inference]`.

## How the routes combine

The reviews converge on prediction for the curve's shape and one measurement per pass for δt and the common offset.

| Combination | Standing |
|---|---|
| Prediction plus one time shift per pass | Supported: Oda (one CubeSat); a −902 ms shift from ten seconds of carrier phase took over 7.1 km to about 700 m (one satellite; [Hayek and co-authors][src-hayek]); laser-ranging practice `[measured]` `[documentation]`. None used a communications signal through a transponder |
| Prediction plus a loop calibration per satellite | Supported as amateur practice `[documentation]`; needs one's own downlink |
| δt from one pass carried to later passes | Inference, marked by OP as not tested in any source opened ([OP routes][op-routes]) |
| A low-level probe on a shared low-orbit transponder | Inference: noise permits it; no source demonstrates it ([OR §7][or-7]) |
| One short probe fixing both δt and f₀ | Not examined ([SW routes][sw-routes]); a short arc near closest approach does not separate them without range ([ES routes][es-routes]) |
| Decodes as measurements; text corrections | Inference from patterns demonstrated elsewhere ([OR routes][or-routes]) |

## Which route removes which error

| Error term | 1 Prediction | 2 Beacon | 3 Sounding | 4 Other users |
|---|---|---|---|---|
| Orbit timing error | Partly: 0.15–0.65 s (moderate) to 0.5–2 s (severe) left at one day `[review inference]`; not measured on an amateur transponder satellite | Bounds below 0.1 s over a whole pass, in random error only and arriving late in the pass unless the beacon's rest frequency is already known `[derived]`; seconds-size corrections on one satellite `[measured]`; ±0.1 s not shown | Bounds: by Doppler as the beacon does; one range good to 1 km gives 0.14–0.27 s at acquisition and 0.15–0.44 s midway, 5 km gives 0.7–2.2 s `[derived]`, limited by delay calibration; no low-orbit precedent | Does not `[review inference]` |
| Own reference error | Does not | Does not: absorbed in the beacon's constant `[review inference]` | Does not: ±290 Hz, inseparable `[derived]`; range unaffected | Does not |
| Other station's reference error | Does not | Does not | Does not | Does not |
| Translation offset | Does not | Does not, unless the beacon passes through the transponder (QO-100 `[measured]`) or shares its oscillator (not established) | Removes for this station's two hops, mixed with its own reference `[derived]` `[documentation]` | Partly: coarse `[review inference]` |
| Translation drift within a pass | Does not | Does not, same exception | Partly: only while sounding `[review inference]` | Partly: common to all, masked by each user's tuning `[review inference]` |
| Clock and latency | Does not: needs tens of milliseconds `[derived]` | Partly: the fitted δt includes this station's clock and latency error, which any shared value would carry unless the whole chain's timing is known to a few tens of milliseconds `[review inference]` | Doppler as the beacon; range needs delay known to tens of microseconds `[derived]` | Does not |
| Ionosphere and small terms | Does not: 0.1–5 Hz `[derived]` | Partly: beacon band only; scaling to the uplink errs 0.2–4 Hz `[derived]` | Partly: net of both hops, 0.2–3.2 Hz `[derived]` | Does not |

No route removes the other station's reference error, and the uplink is the hop none observes directly; the loop sees only its sum with the downlink ([PF routes][pf-routes]). Each "removes" or "bounds" is a calculated bound or a single case, not a demonstration on a low-orbit amateur transponder with a weak data signal.

## What this note does not establish

- **RS-44:** translation error, drift, whether its beacon tracks its transponder, and the cause of the 200–350 Hz wander. **Any shared reference** on a low-orbit satellite; the FO-29 ratio is one pass.
- **Residual Doppler after prediction, against element age:** no systematic multi-satellite measurement at 145 or 435 MHz was found. The figures are one two-pass test, one modelled pass and planning ranges scaled from element-to-element differences ([DC limits][dc-limits]).
- **Growth of time bias with age** (the study is behind a login), and the Delft tracking results (abstracts only) ([OR limits][or-limits]).
- **A keyed beacon as a frequency reference:** carrier-recovery losses and the threshold of the frequency bound were not found; the planned search could not run ([OR limits][or-limits]).
- **Any user sounding of a low-orbit amateur transponder**, written guidance on probes, whether a probe below the pedestal goes unnoticed, and methods using third-party signals (not searched). "Not found" is an absence in the pages reached.
- **How often each failure occurs.** Counts exist only for element age (one snapshot) and activity (four days).
- **Whether δt and f₀ suffice:** the cross-track and radial residual was not computed ([ES limits][es-limits]).
- **Station facts:** the IC-7100's cross-band turnaround and audio latency, any second receiver beside it, and consumer network-time accuracy, where sources range from 1 ms to ±100 ms ([IC limits][ic-limits]).
- **Limits of the reviews:** a shared search allowance ran out, pages arrived as machine summaries, and this note opened no primary source.

## Open questions

1. What is RS-44's translation error through a pass and an eclipse, and does its beacon track it?
2. Does a δt measured on one pass hold for the next passes, and for how long at each height?
3. Can ±0.1 s be reached from a keyed, fading beacon with a consumer clock?
4. Can a station with a second receiver calibrate loop delay well enough for range?
5. What probe level and duty cycle do the satellites' operators accept?
6. Do decodes over a two-station link determine anything one station's loop does not?

[or]: reviews/review-orbit-refinement-from-measurements.md
[or-out]: reviews/scripts/review-orbit-refinement-from-measurements-doppler-observability.out.txt
[or-12]: reviews/review-orbit-refinement-from-measurements.md#12-what-one-pass-determines-a-linearised-calculation
[or-2]: reviews/review-orbit-refinement-from-measurements.md#2-single-station-doppler-work-in-the-cubesat-era
[or-3]: reviews/review-orbit-refinement-from-measurements.md#3-the-laser-ranging-time-bias
[or-4]: reviews/review-orbit-refinement-from-measurements.md#4-signals-of-opportunity-literature
[or-51]: reviews/review-orbit-refinement-from-measurements.md#51-thermal-noise-bound
[or-53]: reviews/review-orbit-refinement-from-measurements.md#53-separating-oscillator-behaviour-from-orbital-doppler
[or-54]: reviews/review-orbit-refinement-from-measurements.md#54-how-much-of-a-pass-is-needed-for-01-s
[or-55]: reviews/review-orbit-refinement-from-measurements.md#55-published-examples-against-this-calculation
[or-56]: reviews/review-orbit-refinement-from-measurements.md#56-station-timing
[or-61]: reviews/review-orbit-refinement-from-measurements.md#61-amateur-precedents
[or-63]: reviews/review-orbit-refinement-from-measurements.md#63-what-two-way-doppler-through-a-transponder-measures
[or-64]: reviews/review-orbit-refinement-from-measurements.md#64-what-range-adds
[or-65]: reviews/review-orbit-refinement-from-measurements.md#65-full-duplex-delay-and-desensitisation
[or-7]: reviews/review-orbit-refinement-from-measurements.md#7-low-impact-probing-and-etiquette
[or-8]: reviews/review-orbit-refinement-from-measurements.md#8-other-users-signals
[or-9]: reviews/review-orbit-refinement-from-measurements.md#9-decision-directed-refinement-and-shared-corrections
[or-routes]: reviews/review-orbit-refinement-from-measurements.md#implications-for-the-four-compensation-routes
[or-limits]: reviews/review-orbit-refinement-from-measurements.md#what-this-review-could-not-establish
[dc]: reviews/review-doppler-compensation-practice.md
[dc-11]: reviews/review-doppler-compensation-practice.md#11-the-rule
[dc-13]: reviews/review-doppler-compensation-practice.md#13-who-follows-which-today
[dc-14]: reviews/review-doppler-compensation-practice.md#14-what-a-third-station-sees
[dc-21]: reviews/review-doppler-compensation-practice.md#21-satpc32
[dc-61]: reviews/review-doppler-compensation-practice.md#61-measurements-found
[dc-62]: reviews/review-doppler-compensation-practice.md#62-the-time-shift-model-and-element-age
[dc-63]: reviews/review-doppler-compensation-practice.md#63-moderate-severe-and-worst-case
[dc-81]: reviews/review-doppler-compensation-practice.md#81-3gpp-non-terrestrial-networks
[dc-91]: reviews/review-doppler-compensation-practice.md#91-qo-100-beacon-lock
[dc-92]: reviews/review-doppler-compensation-practice.md#92-the-transponders-own-beacon-on-leo-satellites
[dc-routes]: reviews/review-doppler-compensation-practice.md#implications-for-the-four-compensation-routes
[dc-limits]: reviews/review-doppler-compensation-practice.md#what-this-review-could-not-establish
[op]: reviews/review-orbit-prediction-accuracy.md
[op-21]: reviews/review-orbit-prediction-accuracy.md#21-evidence-table
[op-23]: reviews/review-orbit-prediction-accuracy.md#23-planning-ranges-against-element-age
[op-32]: reviews/review-orbit-prediction-accuracy.md#32-geomagnetic-storms
[op-4]: reviews/review-orbit-prediction-accuracy.md#4-element-sources-and-cadence
[op-5]: reviews/review-orbit-prediction-accuracy.md#5-newly-launched-satellites-delay-misidentification-cross-tagging
[op-8]: reviews/review-orbit-prediction-accuracy.md#8-the-observer-side
[op-routes]: reviews/review-orbit-prediction-accuracy.md#implications-for-the-four-compensation-routes
[op-limits]: reviews/review-orbit-prediction-accuracy.md#what-this-review-could-not-establish
[dk]: reviews/review-doppler-kinematics.md
[dk-6]: reviews/review-doppler-kinematics.md#6-bent-pipe-linear-transponders
[dk-routes]: reviews/review-doppler-kinematics.md#implications-for-the-four-compensation-routes
[lt]: reviews/review-linear-transponder-satellites.md
[lt-6]: reviews/review-linear-transponder-satellites.md#6-beacons-as-a-continuous-doppler-reference
[lt-routes]: reviews/review-linear-transponder-satellites.md#implications-for-the-four-compensation-routes
[lt-7]: reviews/review-linear-transponder-satellites.md#7-what-is-documented-about-translation-error
[lb]: reviews/review-link-budget-and-operating-rules.md
[lb-routes]: reviews/review-link-budget-and-operating-rules.md#implications-for-the-four-compensation-routes
[es]: reviews/review-doppler-estimation-signal-processing.md
[es-71]: reviews/review-doppler-estimation-signal-processing.md#71-the-model
[es-72]: reviews/review-doppler-estimation-signal-processing.md#72-what-the-literature-uses
[es-73]: reviews/review-doppler-estimation-signal-processing.md#73-magnitudes
[es-routes]: reviews/review-doppler-estimation-signal-processing.md#implications-for-the-four-compensation-routes
[es-limits]: reviews/review-doppler-estimation-signal-processing.md#what-this-review-could-not-establish
[ic]: reviews/review-ic7100-and-station-hardware.md
[ic-3]: reviews/review-ic7100-and-station-hardware.md#3-frequency-accuracy-and-drift-at-145-and-435-mhz
[ic-5]: reviews/review-ic7100-and-station-hardware.md#5-turnaround-steps-and-the-stations-own-echo
[ic-6]: reviews/review-ic7100-and-station-hardware.md#6-audio-path-and-sample-clocks
[ic-10]: reviews/review-ic7100-and-station-hardware.md#10-hearing-the-downlink-while-transmitting-a-second-receiver
[ic-14]: reviews/review-ic7100-and-station-hardware.md#14-error-contributions-side-by-side
[ic-routes]: reviews/review-ic7100-and-station-hardware.md#implications-for-the-four-compensation-routes
[ic-limits]: reviews/review-ic7100-and-station-hardware.md#what-this-review-could-not-establish
[sw]: reviews/review-software-and-data-sources.md
[sw-7]: reviews/review-software-and-data-sources.md#7-what-corrections-to-paste-could-be-from-existing-practice
[sw-routes]: reviews/review-software-and-data-sources.md#implications-for-the-four-compensation-routes
[pf]: reviews/review-propagation-fading-scintillation.md
[pf-35]: reviews/review-propagation-fading-scintillation.md#35-ionospheric-doppler
[pf-routes]: reviews/review-propagation-fading-scintillation.md#implications-for-the-four-compensation-routes
[ctx]: reviews/review-matrix-modem-repository-context.md#summary
[calc-dpk]: calc/doppler_pass_kinematics.out.txt
[calc-readme]: calc/README.md
[n10]: 10-doppler-over-a-pass.md
[n20]: 20-orbit-prediction-and-timing-error.md
[n30]: 30-satellites-and-transponders.md
[n50]: 50-link-budget-coexistence-and-rules.md
[n60]: 60-station-radio-clock-and-control.md
[n65]: 65-receiving-under-residual-doppler.md
[n90]: 90-possible-implementations.md
[src-otr]: https://www.amsat.org/?p=1084
[src-ft4]: https://edge.flexradio.com/www/uploads/20200818232601/The-AMSAT-Journal-May-June-2020-FT4.pdf
[src-fo29]: https://destevez.net/2017/11/first-ft8-test-through-fo-29/
[src-oda]: https://www.jstage.jst.go.jp/article/stj/7/0/7_0_33/_article/-char/en
[src-strf]: https://destevez.net/2019/01/an-strf-crash-course/
[src-qst]: https://www.randl.com/rev/icom/ic7100.pdf
[src-desense]: https://www.amsat.org/a-simple-desense-filter-for-mode-j-satellites/
[src-g3ruh]: https://amsat.org/articles/g3ruh/123.html
[src-ranging]: https://destevez.net/?p=8334
[src-dl]: https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/
[src-tb]: https://ilrs.gsfc.nasa.gov/lw13/docs/papers/auto_wood_1m.pdf
[src-kim]: https://ilrs.gsfc.nasa.gov/2015_Technical_Workshop/docs/papers/P4.1_KimYoungRok_paper.pdf
[src-hayek]: https://people.engineering.osu.edu/sites/default/files/2023-10/Kassas_Ephemeris_error_modeling_in_opportunistic_LEO_satellite_tracking_with_pseudorange_and_Doppler_measurements.pdf
